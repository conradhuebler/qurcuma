// test_simworker.cpp - SimulationWorker with native ab-initio QM and the thread setting.
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026 (docs/WP-compute-unification.md, "QM in MD/Opt and threads").
//
// Without arguments (ctest "simworker"): water with HF-3c runs 3 MD steps and an optimisation in the
// worker, the basis set reaches the QM engine in MD (HF/def2-SVP and HF/def2-SV(P) give different
// energies), the thread count is in the controller, and a meta-GGA with unpaired electrons is refused
// before curcuma starts.
//
// Bench mode, for the timings in the WP:
//   test_simworker bench <file.xyz> <method> <md|opt> <steps> <threads> [basis]
// prints seconds per step (wall), and the process CPU time over wall time (cores busy on average).
//   test_simworker raw <file.xyz> <method> <steps> <threads> [basis]
// times curcuma's SimpleMD::step() with the worker's controller, without the worker's pacing timer.
#include "simulationworker.h"
#include "blasthreads.h"
#include "methodcatalog.h"
#include "generated/parameter_registry.h"  // initialize_generated_registry(), as main.cpp

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include "external/json.hpp"
#include <src/capabilities/simplemd.h>
#include <src/core/elements.h>
#include <src/core/molecule.h>
#include <QTextStream>
#include <QTimer>

#ifndef _WIN32
#include <sys/resource.h>  // getrusage: CPU time of the process (POSIX only)
#endif

#include <algorithm>
#include <atomic>
#include <tuple>
#include <chrono>
#include <clocale>
#include <thread>
#include <cmath>
#include <cstdio>

#ifndef QURCUMA_SIMWORKER_NO_THREADS
#define HAVE_THREADS 1
#endif

namespace {

int failures = 0;

void check(bool ok, const QString& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", qPrintable(what));
    if (!ok)
        ++failures;
}

QVector<MolAtom> readXyz(const QString& path)
{
    QVector<MolAtom> atoms;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return atoms;
    QTextStream in(&f);
    const int n = in.readLine().trimmed().toInt();
    in.readLine();
    for (int i = 0; i < n && !in.atEnd(); ++i) {
        const QStringList p = in.readLine().simplified().split(QLatin1Char(' '));
        if (p.size() < 4)
            break;
        MolAtom a;
        a.element = p[0];
        a.position = QVector3D(p[1].toFloat(), p[2].toFloat(), p[3].toFloat());
        atoms << a;
    }
    return atoms;
}

QVector<MolAtom> water()
{
    QVector<MolAtom> atoms(3);
    atoms[0].element = "O";
    atoms[0].position = QVector3D(0.0f, 0.0f, 0.1173f);
    atoms[1].element = "H";
    atoms[1].position = QVector3D(0.0f, 0.7572f, -0.4692f);
    atoms[2].element = "H";
    atoms[2].position = QVector3D(0.0f, -0.7572f, -0.4692f);
    return atoms;
}

double cpuSeconds()
{
#ifdef _WIN32
    return 0.0;  // no getrusage: the bench modes then print cpu/wall = 0 (the ctest does not use it)
#else
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return u.ru_utime.tv_sec + u.ru_stime.tv_sec + 1e-6 * (u.ru_utime.tv_usec + u.ru_stime.tv_usec);
#endif
}

struct Run {
    QVector<double> energies;
    QVector<qint64> frameMs;   // wall time of each frame since start
    QString error;
    QString reason;
    bool aborted = false;
    double wall = 0, cpu = 0;
};

/// Runs @p cfg on @p atoms in a SimulationWorker on this thread (its event loop drives the MD timer).
Run runWorker(const QVector<MolAtom>& atoms, const SimulationConfig& cfg, int timeoutMs = 600000)
{
    Run r;
    SimulationWorker worker;
    worker.setMolecule(atoms);
    worker.setConfig(cfg);
    QEventLoop loop;
    QElapsedTimer clock;
    QObject::connect(&worker, &SimulationWorker::frameReady, [&](SimulationFramePtr f) {
        r.energies << f->energy;
        r.frameMs << clock.elapsed();
        // A keep-alive optimisation or an endless MD: stop after the wanted number of frames.
        if (cfg.mode == SimulationConfig::Mode::MolecularDynamics && f->step >= cfg.steps)
            worker.requestStop();
    });
    QObject::connect(&worker, &SimulationWorker::errorOccurred, [&](const QString& e) { r.error = e; });
    QObject::connect(&worker, &SimulationWorker::finished, [&](const QString& reason, bool aborted) {
        r.reason = reason;
        r.aborted = aborted;
        loop.quit();
    });
    // The stop comes from another thread, as in the application: a solver that converges without an
    // iteration never reaches the step callback that pumps this thread's events, so a QTimer would
    // not be delivered. requestStop() is an atomic store.
    std::atomic<bool> done { false };
    std::thread stopper([&] {
        for (int waited = 0; waited < timeoutMs && !done.load(); waited += 20)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        worker.requestStop();
    });
    const double cpu0 = cpuSeconds();
    clock.start();
    QTimer::singleShot(0, &worker, &SimulationWorker::run);
    loop.exec();
    done = true;
    stopper.join();
    r.wall = clock.elapsed() / 1000.0;
    r.cpu = cpuSeconds() - cpu0;
    return r;
}

int bench(const QStringList& args)
{
    if (args.size() < 7) {
        std::printf("usage: test_simworker bench <file.xyz> <method> <md|opt> <steps> <threads> [basis]\n");
        return 2;
    }
    const QVector<MolAtom> atoms = readXyz(args[2]);
    SimulationConfig cfg;
    cfg.method = args[3];
    cfg.mode = args[4] == QLatin1String("opt") ? SimulationConfig::Mode::GeometryOptimization
                                               : SimulationConfig::Mode::MolecularDynamics;
    cfg.steps = args[5].toInt();
#ifdef HAVE_THREADS
    cfg.threads = args[6].toInt();
#endif
    if (args.size() > 7)
        cfg.basis = args[7];
    cfg.fpsLimit = 100000;          // no pacing: the step time is what is measured
    cfg.optSingleShot = true;       // one optimisation, no keep-alive restarts
    cfg.writeTrajectory = false;
    // QURCUMA_BENCH_KEEPALIVE=<seconds>, QURCUMA_BENCH_OPTIMIZER=<name>: the interactive optimisation,
    // which restarts itself after convergence until stopped (the path a grab needs).
    int timeoutMs = 600000;
    if (qEnvironmentVariableIsSet("QURCUMA_BENCH_KEEPALIVE")) {
        cfg.optSingleShot = false;
        timeoutMs = qEnvironmentVariableIntValue("QURCUMA_BENCH_KEEPALIVE") * 1000;
    }
    if (qEnvironmentVariableIsSet("QURCUMA_BENCH_OPTIMIZER"))
        cfg.optimizer = qEnvironmentVariable("QURCUMA_BENCH_OPTIMIZER");
    const Run r = runWorker(atoms, cfg, timeoutMs);
    // MD: frames are steps 1..n. Opt: frame 0 is the start geometry, then one frame per iteration
    // plus a final one; the first frame includes the set-up (topology, first SCF).
    const int n = r.frameMs.size();
    const double first = n > 0 ? r.frameMs[0] / 1000.0 : 0;
    const double perStep = n > 2 ? (r.frameMs[n - 1] - r.frameMs[0]) / 1000.0 / (n - 1) : 0;
    std::printf("bench %s %s %s atoms=%d threads=%s basis=%s frames=%d first=%.3fs per_step=%.4fs wall=%.2fs "
                "cpu/wall=%.2f E_last=%.8f %s%s\n",
                qPrintable(QFileInfo(args[2]).fileName()), qPrintable(cfg.method), qPrintable(args[4]), int(atoms.size()),
                qPrintable(args[6]), qPrintable(cfg.basis), n, first, perStep, r.wall, r.wall > 0 ? r.cpu / r.wall : 0.0,
                r.energies.isEmpty() ? 0.0 : r.energies.last(), qPrintable(r.reason),
                r.error.isEmpty() ? "" : qPrintable(QStringLiteral(" ERROR: ") + r.error));
    return r.error.isEmpty() ? 0 : 1;
}

/// Raw step time: curcuma SimpleMD driven directly with the worker's controller (no pacing timer).
/// test_simworker raw <file.xyz> <method> <steps> <threads> [basis]
int rawBench(const QStringList& args)
{
    if (args.size() < 6)
        return 2;
    const QVector<MolAtom> atoms = readXyz(args[2]);
    SimulationConfig cfg;
    cfg.method = args[3];
    cfg.writeTrajectory = false;
    if (args.size() > 6)
        cfg.basis = args[6];
    const int steps = args[4].toInt();
    const int threads = args[5].toInt();
    qurcuma::setComputeThreads(threads);  // what the worker does on its thread
    const QJsonObject c = SimulationWorker::mdController(cfg, threads);
    nlohmann::json controller = nlohmann::json::parse(QJsonDocument(c).toJson(QJsonDocument::Compact).toStdString());
    // SIMWORKER_EXTRA='{"scf_warm_start":false}' adds top-level keys (comparisons only).
    if (qEnvironmentVariableIsSet("SIMWORKER_EXTRA"))
        controller.merge_patch(nlohmann::json::parse(qgetenv("SIMWORKER_EXTRA").toStdString()));
    SimpleMD md(controller, true);
    Molecule mol;
    for (const MolAtom& a : atoms)
        mol.addPair({ Elements::String2Element(a.element.toStdString()), Position(a.position.x(), a.position.y(), a.position.z()) });
    md.setMolecule(mol);
    QElapsedTimer t;
    t.start();
    if (!md.Initialise())
        return 1;
    md.prepareRun();
    const double setup = t.elapsed() / 1000.0;
    const double cpu0 = cpuSeconds();
    t.restart();
    int done = 0;
    while (done < steps && md.step())
        ++done;
    const double wall = t.elapsed() / 1000.0;
    std::printf("raw %s %s atoms=%d threads=%d steps=%d setup=%.3fs per_step=%.5fs cpu/wall=%.2f\n",
                qPrintable(QFileInfo(args[2]).fileName()), qPrintable(cfg.method), int(atoms.size()), threads, done, setup,
                done ? wall / done : 0.0, wall > 0 ? (cpuSeconds() - cpu0) / wall : 0.0);
    md.finalizeRun();
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    initialize_generated_registry();
    if (!qEnvironmentVariableIsSet("QURCUMA_TEST_KEEP_MKL_THREADS"))
        qurcuma::limitBlasThreads();  // as main.cpp; the variable restores the old behaviour for comparisons
    QCoreApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");  // curcuma parses numbers through the C locale (main.cpp)
    const QStringList args = app.arguments();
    if (args.size() > 1 && args[1] == QLatin1String("bench"))
        return bench(args);
    if (args.size() > 1 && args[1] == QLatin1String("raw"))
        return rawBench(args);
    using M = SimulationConfig::Mode;

    // --- controllers: basis and threads reach curcuma ------------------------------------
    {
        SimulationConfig c;
        c.method = QStringLiteral("hf");
        c.basis = QStringLiteral("def2-TZVP");
        const QJsonObject md = SimulationWorker::mdController(c, 8);
        check(md.value("basis").toString() == QLatin1String("def2-TZVP") && md.value("threads").toInt() == 8
                && md.value("simplemd").toObject().value("threads").toInt() == 8
                && md.value("global").toObject().value("threads").toInt() == 8,
            "MD controller: HF basis at the top level, threads at the top level, in global and in simplemd");
        const QJsonObject e = SimulationWorker::energyController(c, 8);
        check(e.value("basis").toString() == QLatin1String("def2-TZVP") && e.value("threads").toInt() == 8,
            "optimisation energy controller: basis and threads");
        c.method = QStringLiteral("hf-3c");
        check(!SimulationWorker::mdController(c, 4).contains("basis"), "HF-3c gets no basis (MINIX is part of it)");
        c.method = QStringLiteral("gfnff");
        const QJsonObject ff = SimulationWorker::energyController(c, 4);
        check(!ff.contains("basis") && ff.value("threads").toInt() == 4, "GFN-FF: threads, no basis");
    }

    const QVector<MolAtom> w = water();

    // --- HF-3c MD and optimisation in the worker -----------------------------------------
    {
        SimulationConfig c;
        c.method = QStringLiteral("hf-3c");
        c.steps = 3;
        c.fpsLimit = 1000;
        c.writeTrajectory = false;
        const Run r = runWorker(w, c, 120000);
        bool finite = r.energies.size() >= 3;
        for (double e : r.energies)
            finite = finite && std::isfinite(e) && e < -70.0 && e > -80.0;
        check(r.error.isEmpty() && finite, QStringLiteral("HF-3c water MD: %1 frames, E = %2 Eh %3")
                                               .arg(r.energies.size()).arg(r.energies.value(r.energies.size() - 1), 0, 'f', 6).arg(r.error));

        // A one-shot pass (the builder's clean-up) ends by itself ...
        c.mode = M::GeometryOptimization;
        c.steps = 50;
        c.optSingleShot = true;
        const Run o = runWorker(w, c, 120000);
        check(o.error.isEmpty() && o.energies.size() >= 2 && !o.reason.contains(QLatin1String("stopped by the user"))
                && o.energies.last() < -75.0,
            QStringLiteral("HF-3c water one-shot optimisation ends by itself: %1, E = %2 Eh %3")
                .arg(o.reason).arg(o.energies.value(o.energies.size() - 1), 0, 'f', 6).arg(o.error));

        // ... the interactive one converges, then WAITS (no restart loop re-running SCFs) and goes on
        // when an atom is dragged. Frames are counted: none while it waits, new ones after the grab.
        c.optSingleShot = false;
        SimulationWorker worker;
        worker.setMolecule(w);
        worker.setConfig(c);
        QEventLoop loop;
        int frames = 0, atWait = -1, afterWait = -1;
        QObject::connect(&worker, &SimulationWorker::frameReady, [&](SimulationFramePtr) { ++frames; });
        QObject::connect(&worker, &SimulationWorker::finished, [&](const QString&, bool) { loop.quit(); });
        QTimer::singleShot(4000, &loop, [&] { atWait = frames; });          // converged and waiting by now
        QTimer::singleShot(5000, &loop, [&] { afterWait = frames; worker.injectForce(0, 0, QVector3D(0.05f, 0, 0), 0.5, 2); });
        QTimer::singleShot(9000, &loop, [&] { worker.requestStop(); });
        QTimer::singleShot(0, &worker, &SimulationWorker::run);
        loop.exec();
        check(atWait > 0 && afterWait == atWait && frames > afterWait,
            QStringLiteral("interactive QM optimisation waits after convergence (frames %1 -> %2) and continues after a grab (%3 frames in all)")
                .arg(atWait).arg(afterWait).arg(frames));
    }

    // --- interactive (keep-alive) optimisation with every offered solver, force field -------------
    // ANCOpt released its coordinate object at the end of a run and the restart after convergence
    // dereferenced it (SIGSEGV; curcuma fix/ancopt-reinit, Dec 9, 2026). Each solver converges, restarts a
    // few times and is stopped.
    for (const QString& solver : methodcatalog::offeredSolvers()) {
        SimulationConfig c;
        c.method = QStringLiteral("gfnff");
        c.mode = M::GeometryOptimization;
        c.optimizer = solver;
        c.steps = 200;
        c.fpsLimit = 1000;
        c.optSingleShot = false;
        c.writeTrajectory = false;
        const Run r = runWorker(w, c, 2500);
        check(r.error.isEmpty() && r.energies.size() >= 3 && r.reason.contains(QLatin1String("stopped by the user")),
            QStringLiteral("keep-alive optimisation with %1 converges, restarts and stops on request: %2 frames %3")
                .arg(solver).arg(r.energies.size()).arg(r.error));
    }

    // --- held atoms and held bond lengths (Claude Generated, Dec 2026) -----------------------
    {
        // Butane (anti), curcuma test_cases/structures/medium/butane.anti.xyz; C1, C5, C8, C11 one-based.
        const float xyz[14][3] = { { 0.0f, 0.0f, 0.0f }, { 1.094f, 0.0f, 0.0f }, { -0.364667f, 1.031415f, 0.0f },
            { -0.364667f, -0.515707f, 0.893354f }, { -0.512822f, -0.774708f, -1.248827f },
            { -0.148154f, -0.259001f, -2.142181f }, { -0.148154f, -1.806123f, -1.248827f },
            { -2.042822f, -0.774708f, -1.248827f }, { -2.407489f, -1.806123f, -1.248827f },
            { -2.407489f, -0.259001f, -0.355473f }, { -2.555644f, 0.0f, -2.497654f }, { -3.649644f, 0.0f, -2.497654f },
            { -2.190977f, -0.515707f, -3.391008f }, { -2.190977f, 1.031415f, -2.497654f } };
        const char* el = "CHHHCHHCHHCHHH";
        QVector<MolAtom> butane(14);
        for (int i = 0; i < 14; ++i) {
            butane[i].element = QString(QLatin1Char(el[i]));
            butane[i].position = QVector3D(xyz[i][0], xyz[i][1], xyz[i][2]);
        }
        SimulationConfig c;
        c.method = QStringLiteral("gfnff");
        c.fpsLimit = 1000;
        c.writeTrajectory = false;
        c.freezeMode = QStringLiteral("selection");
        c.freezeSelection = QStringLiteral("1,5");
        c.holdBonds = QStringLiteral("8-11");
        const QJsonObject sd = SimulationWorker::mdController(c, 1).value("simplemd").toObject();
        check(sd.value("hold_atoms").toString() == QLatin1String("1,5") && sd.value("hold_bonds").toString() == QLatin1String("8-11"),
            "MD controller carries hold_atoms and hold_bonds");
        SimulationConfig plain;
        check(!SimulationWorker::mdController(plain, 1).value("simplemd").toObject().contains("hold_atoms"),
            "no hold: no hold key (curcuma default)");

        // MD: held atoms stay (float-exact in the frames), the held bond within 2e-4 A
        auto runFrames = [&](const SimulationConfig& cfg, QVector<MolAtom> atoms, int frames,
                             std::vector<QVector3D>& first, std::vector<QVector3D>& last, QString& error) {
            SimulationWorker worker;
            worker.setMolecule(atoms);
            worker.setConfig(cfg);
            QEventLoop loop;
            int n = 0;
            double maxBondDev = 0.0, maxHeld = 0.0;
            const double d0 = (atoms[7].position - atoms[10].position).length();
            QObject::connect(&worker, &SimulationWorker::frameReady, [&](SimulationFramePtr f) {
                if (f->positions.size() != size_t(atoms.size()))
                    return;
                if (n == 0)
                    first = f->positions;
                last = f->positions;
                maxBondDev = std::max(maxBondDev, double(std::abs((f->positions[7] - f->positions[10]).length() - d0)));
                maxHeld = std::max({ maxHeld, double((f->positions[0] - atoms[0].position).length()),
                    double((f->positions[4] - atoms[4].position).length()) });
                if (++n >= frames)
                    worker.requestStop();
            });
            QObject::connect(&worker, &SimulationWorker::errorOccurred, [&](const QString& e) { error = e; });
            QObject::connect(&worker, &SimulationWorker::finished, [&](const QString&, bool) { loop.quit(); });
            std::atomic<bool> done { false };
            std::thread stopper([&] {
                for (int waited = 0; waited < 60000 && !done.load(); waited += 20)
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                worker.requestStop();
            });
            QTimer::singleShot(0, &worker, &SimulationWorker::run);
            loop.exec();
            done = true;
            stopper.join();
            return std::make_tuple(n, maxHeld, maxBondDev);
        };
        std::vector<QVector3D> first, last;
        QString error;
        c.steps = 400;
        c.timestep = 0.5;
        const auto [mdFrames, mdHeld, mdBond] = runFrames(c, butane, 400, first, last, error);
        double moved = 0.0;
        for (size_t i = 0; i < last.size(); ++i)
            moved = std::max(moved, double((last[i] - butane[int(i)].position).length()));
        std::printf("     MD 400 steps: %d frames, held atoms moved %.3g A, |d(8,11) - d0| <= %.3g A, mobile atoms up to %.3f A\n",
            mdFrames, mdHeld, mdBond, moved);
        check(error.isEmpty() && mdFrames >= 300 && mdHeld == 0.0 && mdBond < 2e-4 && moved > 0.05,
            "MD: atoms 1 and 5 in place in every frame, bond 8-11 held, the rest moves");

        // Opt: bond 8-11 stretched by 0.1 A, held as a spring of k = 10 Eh/A^2; atoms 1 and 5 held
        QVector<MolAtom> stretched = butane;
        const QVector3D u = (butane[10].position - butane[7].position).normalized();
        for (int a : { 10, 11, 12, 13 })
            stretched[a].position += 0.1f * u;
        SimulationConfig o = c;
        o.mode = M::GeometryOptimization;
        o.steps = 300;
        o.optSingleShot = true;
        o.holdBondForce = 10.0;
        error.clear();
        first.clear();
        last.clear();
        {
            SimulationWorker worker;
            worker.setMolecule(stretched);
            worker.setConfig(o);
            QEventLoop loop;
            QObject::connect(&worker, &SimulationWorker::frameReady, [&](SimulationFramePtr f) { last = f->positions; });
            QObject::connect(&worker, &SimulationWorker::errorOccurred, [&](const QString& e) { error = e; });
            QObject::connect(&worker, &SimulationWorker::finished, [&](const QString&, bool) { loop.quit(); });
            QTimer::singleShot(0, &worker, &SimulationWorker::run);
            loop.exec();
        }
        const double dStart = (stretched[7].position - stretched[10].position).length();
        const double dEnd = last.size() == 14 ? (last[7] - last[10]).length() : 0.0;
        const double heldOpt = last.size() == 14
            ? std::max((last[0] - stretched[0].position).length(), (last[4] - stretched[4].position).length()) : 1.0;
        std::printf("     Opt: d(8,11) %.4f -> %.4f A (spring k = 10 Eh/A^2, deviation %.4f A), held atoms moved %.3g A\n",
            dStart, dEnd, dEnd - dStart, heldOpt);
        check(error.isEmpty() && std::abs(dEnd - dStart) < 0.01 && heldOpt == 0.0,
            "Opt: the held bond stays within 0.01 A of its start (a spring), held atoms in place");

        // interactive (keep-alive) optimisation of the unstretched structure: the spring keeps its first target
        for (const QString& solver : methodcatalog::offeredSolvers()) {
            SimulationConfig k = c;
            k.optimizer = solver;
            k.mode = M::GeometryOptimization;
            k.steps = 300;
            k.optSingleShot = false;
            std::vector<QVector3D> f0, f1;
            QString kerr;
            const auto [kFrames, kHeld, kBond] = runFrames(k, butane, 60, f0, f1, kerr);
            const double dLast = f1.size() == 14 ? std::abs((f1[7] - f1[10]).length() - (butane[7].position - butane[10].position).length()) : 1.0;
            std::printf("     keep-alive Opt (%s): %d frames, held atoms moved %.3g A, |d(8,11) - d0| last frame %.4f A, largest in any frame %.4f A\n",
                qPrintable(k.optimizer), kFrames, kHeld, dLast, kBond);
            check(kerr.isEmpty() && kHeld == 0.0 && dLast < 0.01,
                QStringLiteral("keep-alive Opt with %1: held atoms in place, held bond within 0.01 A").arg(solver));
        }

        // --- live hold change (Claude Generated, Dec 2026): SimulationWorker::setHolds during a run --------
        {
            // MD without hold; at frame 50 pause, hold C1, C5 and bond C8-C11 while paused, resume; at 250
            // frames after the change release everything; held atoms must be float-exact from the change on.
            SimulationConfig live = c;
            live.freezeMode = QStringLiteral("none");
            live.freezeSelection.clear();
            live.holdBonds.clear();
            live.steps = 100000;
            SimulationWorker worker;
            worker.setMolecule(butane);
            worker.setConfig(live);
            QEventLoop loop;
            int n = 0, afterHold = -1, afterRelease = -1, appliedWhilePaused = 0;
            bool paused = false;
            std::vector<QVector3D> ref, relRef;
            double dRef = 0.0, maxHeld = 0.0, maxDev = 0.0, releasedMove = 0.0;
            QStringList messages;
            QString lerr;
            QObject::connect(&worker, &SimulationWorker::holdsApplied, [&](const QString& m, bool ok) {
                messages << m;
                if (!ok)
                    lerr = m;
                if (paused) {
                    ++appliedWhilePaused;
                    paused = false;
                    worker.requestResume();
                }
                if (afterHold < 0)
                    afterHold = 0;
                else
                    afterRelease = 0;
            });
            QObject::connect(&worker, &SimulationWorker::frameReady, [&](SimulationFramePtr f) {
                if (f->positions.size() != 14)
                    return;
                ++n;
                if (n == 50) {
                    worker.requestPause();
                    paused = true;
                    worker.setHolds({ 0, 4 }, { { 10, 7 } });
                }
                if (afterHold >= 0 && afterRelease < 0) {
                    if (afterHold == 0) {
                        ref = f->positions;  // first step after the change: held atoms where they were
                        dRef = (ref[7] - ref[10]).length();
                    }
                    for (int a : { 0, 4 })
                        maxHeld = std::max(maxHeld, double((f->positions[a] - ref[a]).length()));
                    maxDev = std::max(maxDev, std::abs(double((f->positions[7] - f->positions[10]).length()) - dRef));
                    if (++afterHold == 250)
                        worker.setHolds({}, {});
                } else if (afterRelease >= 0) {
                    if (afterRelease == 0)
                        relRef = f->positions;
                    releasedMove = std::max(releasedMove, double((f->positions[0] - relRef[0]).length()));
                    if (++afterRelease >= 200)
                        worker.requestStop();
                }
            });
            QObject::connect(&worker, &SimulationWorker::errorOccurred, [&](const QString& e) { lerr = e; });
            QObject::connect(&worker, &SimulationWorker::finished, [&](const QString&, bool) { loop.quit(); });
            QTimer::singleShot(120000, &worker, [&] { worker.requestResume(); worker.requestStop(); });
            QTimer::singleShot(0, &worker, &SimulationWorker::run);
            loop.exec();
            std::printf("     live MD hold: applied while paused %d, %d frames held: atoms moved %.3g A, |d(8,11) - d_change| <= %.3g A;"
                        " released atom moved %.3f A in 200 frames\n     %s\n",
                appliedWhilePaused, afterHold, maxHeld, maxDev, releasedMove, qPrintable(messages.join(QLatin1String(" | "))));
            check(lerr.isEmpty() && appliedWhilePaused == 1 && afterHold >= 250 && maxHeld == 0.0 && maxDev < 2e-4,
                "live MD hold (set while paused): atoms 1, 5 in place from the change on, bond 8-11 held at its length then");
            check(afterRelease >= 200 && releasedMove > 1e-3, "live MD release: atom 1 moves again");
            check(!messages.isEmpty() && messages.first().contains(QLatin1String("degrees of freedom")),
                "the worker reports the live change (DOF, removed kinetic energy)");
        }
        {
            // keep-alive optimisation of the stretched structure, no hold at the start; after 3 frames hold
            // C1, C5 and C8-C11 at the geometry reached; the bond must stay near that length (spring k = 10).
            SimulationConfig live = c;
            live.mode = M::GeometryOptimization;
            live.optimizer = QStringLiteral("lbfgspp");
            live.freezeMode = QStringLiteral("none");
            live.freezeSelection.clear();
            live.holdBonds.clear();
            live.steps = 300;
            live.optSingleShot = false;
            SimulationWorker worker;
            worker.setMolecule(stretched);
            worker.setConfig(live);
            QEventLoop loop;
            int n = 0, afterHold = -1;
            std::vector<QVector3D> lastFrame, ref, finalFrame;
            QString lerr;
            QObject::connect(&worker, &SimulationWorker::holdsApplied, [&](const QString& m, bool ok) {
                if (!ok)
                    lerr = m;
                ref = lastFrame;  // the optimiser restarts from the last geometry it reported
                afterHold = 0;
            });
            QObject::connect(&worker, &SimulationWorker::frameReady, [&](SimulationFramePtr f) {
                if (f->positions.size() != 14)
                    return;
                lastFrame = f->positions;
                if (++n == 3)
                    worker.setHolds({ 0, 4 }, { { 10, 7 } });
                if (afterHold >= 0) {
                    finalFrame = f->positions;
                    if (++afterHold >= 40)
                        worker.requestStop();
                }
            });
            QObject::connect(&worker, &SimulationWorker::errorOccurred, [&](const QString& e) { lerr = e; });
            QObject::connect(&worker, &SimulationWorker::finished, [&](const QString&, bool) { loop.quit(); });
            QTimer::singleShot(0, &worker, &SimulationWorker::run);
            std::atomic<bool> done { false };
            std::thread stopper([&] {
                for (int waited = 0; waited < 60000 && !done.load(); waited += 20)
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                worker.requestStop();
            });
            loop.exec();
            done = true;
            stopper.join();
            const bool okFrames = ref.size() == 14 && finalFrame.size() == 14;
            const double dRef = okFrames ? (ref[7] - ref[10]).length() : 0.0;
            const double dEnd = okFrames ? (finalFrame[7] - finalFrame[10]).length() : 0.0;
            const double moved = okFrames
                ? std::max((finalFrame[0] - ref[0]).length(), (finalFrame[4] - ref[4]).length()) : 1.0;
            std::printf("     live Opt hold after 3 frames: d(8,11) at the change %.4f A (free optimum ~1.521), last %.4f A, held atoms moved %.3g A\n",
                dRef, dEnd, moved);
            check(lerr.isEmpty() && okFrames && std::abs(dEnd - dRef) < 0.01 && moved == 0.0,
                "live Opt hold: bond kept near its length at the change (spring), atoms 1, 5 in place");
        }

        // refusals before anything runs
        SimulationConfig bad = c;
        bad.freezeSelection = QStringLiteral("1,99");
        check(!SimulationWorker::holdRefusal(bad, butane).isEmpty(), "hold of atom 99 in a 14-atom structure is refused");
        bad = c;
        bad.topologyMode = QStringLiteral("react");
        check(!SimulationWorker::holdRefusal(bad, butane).isEmpty(), "held bonds with reactive GFN-FF are refused");
        bad.mode = M::GeometryOptimization;
        check(SimulationWorker::holdRefusal(bad, butane).isEmpty(), "... but not in an optimisation (springs)");
        bad = c;
        bad.freezeSelection = QStringLiteral("1:14");
        bad.holdBonds.clear();
        const Run refused = runWorker(butane, bad, 10000);
        check(refused.aborted && refused.error.contains(QLatin1String("every atom")),
            QStringLiteral("a run holding every atom is refused with a message: %1").arg(refused.error));
    }

    // --- the basis set reaches the QM engine in MD ----------------------------------------
    {
        SimulationConfig c;
        c.method = QStringLiteral("hf");
        c.steps = 1;
        c.fpsLimit = 1000;
        c.writeTrajectory = false;
        c.basis = QStringLiteral("def2-SVP");
        const Run a = runWorker(w, c, 120000);
        c.basis = QStringLiteral("def2-SV(P)");
        const Run b = runWorker(w, c, 120000);
        const double ea = a.energies.value(0), eb = b.energies.value(0);
        check(a.error.isEmpty() && b.error.isEmpty() && std::isfinite(ea) && std::isfinite(eb) && std::abs(ea - eb) > 1e-4,
            QStringLiteral("HF water MD step: def2-SVP %1 vs def2-SV(P) %2 Eh differ").arg(ea, 0, 'f', 6).arg(eb, 0, 'f', 6));
    }

    // --- open shell: UHF gradient for the water cation; a meta-GGA is refused -----------------
    {
        SimulationConfig c;
        c.method = QStringLiteral("hf");
        c.charge = 1;
        c.spin = 1;
        c.steps = 2;
        c.fpsLimit = 1000;
        c.writeTrajectory = false;
        const Run r = runWorker(w, c, 120000);
        check(r.error.isEmpty() && r.energies.size() >= 2 && std::isfinite(r.energies.last()) && r.energies.last() < -75.0,
            QStringLiteral("UHF water cation MD: E = %1 Eh %2").arg(r.energies.value(r.energies.size() - 1), 0, 'f', 6).arg(r.error));

        c.method = QStringLiteral("tpss");
        const Run t = runWorker(w, c, 60000);
        check(t.energies.isEmpty() && t.aborted && t.error.contains(QLatin1String("closed shell only")),
            QStringLiteral("TPSS with an unpaired electron is refused before the start: %1").arg(t.error));
        c.mode = M::GeometryOptimization;
        const Run t2 = runWorker(w, c, 60000);
        check(t2.energies.isEmpty() && t2.error.contains(QLatin1String("closed shell only")), "... also for the optimisation");
    }

    std::printf(failures == 0 ? "All checks passed.\n" : "%d check(s) failed.\n", failures);
    return failures == 0 ? 0 : 1;
}
