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

#include <sys/resource.h>

#include <clocale>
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
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return u.ru_utime.tv_sec + u.ru_stime.tv_sec + 1e-6 * (u.ru_utime.tv_usec + u.ru_stime.tv_usec);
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
    QTimer::singleShot(timeoutMs, &loop, [&] { worker.requestStop(); });
    const double cpu0 = cpuSeconds();
    clock.start();
    QTimer::singleShot(0, &worker, &SimulationWorker::run);
    loop.exec();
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
    const Run r = runWorker(atoms, cfg);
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

        c.mode = M::GeometryOptimization;
        c.steps = 50;
        const Run o = runWorker(w, c, 120000);
        check(o.error.isEmpty() && o.energies.size() >= 2 && !o.reason.contains(QLatin1String("stopped by the user"))
                && o.energies.last() < -75.0,
            QStringLiteral("HF-3c water optimisation ends by itself (no keep-alive loop for QM): %1, E = %2 Eh %3")
                .arg(o.reason).arg(o.energies.value(o.energies.size() - 1), 0, 'f', 6).arg(o.error));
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
