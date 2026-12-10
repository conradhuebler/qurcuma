// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated 2026 — a real curcuma calculation, in process.
//
// This is where the four things a child process would have given for free are
// checked together: the output is captured rather than lost to a terminal, the
// per-run state does not leak, the result comes back without a file, and nothing
// is left behind in the working directory.

#include "blasthreads.h"
#include "core/loghub.h"
#include "llm/curcumajob.h"
#include "wavefunction/wavefunction.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <cmath>
#include <cstdio>

static int g_failed = 0;

static void check(bool ok, const QString& what)
{
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok)
        ++g_failed;
}

/// Water, roughly.
static QVector<moldata::Atom> water(float dx = 0.0f)
{
    QVector<moldata::Atom> atoms;
    moldata::Atom o;
    o.element = QStringLiteral("O");
    o.position = QVector3D(0.0f + dx, 0.0f, 0.0f);
    moldata::Atom h1;
    h1.element = QStringLiteral("H");
    h1.position = QVector3D(0.758f + dx, 0.587f, 0.0f);
    moldata::Atom h2;
    h2.element = QStringLiteral("H");
    h2.position = QVector3D(-0.758f + dx, 0.587f, 0.0f);
    return { o, h1, h2 };
}

/// Run one job to completion.
static CurcumaJobResult runJob(CurcumaJob& job, const CurcumaJobRequest& request, QString& error)
{
    CurcumaJobResult out;
    QEventLoop loop;
    QObject::connect(&job, &CurcumaJob::finished, &loop, [&](const CurcumaJobResult& r) {
        out = r;
        loop.quit();
    });
    QTimer::singleShot(120000, &loop, [&loop] { loop.quit(); });
    const QString id = job.start(request, &error);
    if (id.isEmpty())
        return out;
    loop.exec();
    return out;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    // Claude Generated 2026 - the CI smoke test reads this line: which BLAS/LAPACK the process resolved.
    std::printf("BLAS: %s\n", qurcuma::blasDescription().c_str());

    const QString workDir = QDir::currentPath();
    const QStringList before = QDir(workDir).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);

    LogHub hub(2000);
    CurcumaJob job(&hub);

    check(!job.isRunning(), "nothing is running to begin with");
    check(CurcumaJob::supportedCommands().contains(QStringLiteral("sp")),
        "single point is offered in process");

    // --- an unknown command is refused by name ------------------------------
    {
        CurcumaJobRequest request;
        request.command = QStringLiteral("confscan");
        request.atoms = water();
        QString error;
        const QString id = job.start(request, &error);
        check(id.isEmpty() && error.contains(QStringLiteral("cannot run in process")),
            "an unsupported command is refused up front, not attempted and failed halfway");
    }

    // --- a real single point ------------------------------------------------
    {
        CurcumaJobRequest request;
        request.command = QStringLiteral("sp");
        request.atoms = water();
        request.controller.insert(QStringLiteral("method"), QStringLiteral("uff"));

        QString error;
        const CurcumaJobResult result = runJob(job, request, error);
        check(result.ok, QStringLiteral("a single point runs") + (result.ok ? QString() : QStringLiteral(" [%1]").arg(result.error)));
        check(result.results.contains(QStringLiteral("energy")),
            "and hands the energy back directly -- no file to read");
        check(result.results.value(QStringLiteral("unit")).toString() == QLatin1String("Eh"),
            "with its unit stated");
        check(!result.jobId.isEmpty(), "the run has an id");
        check(result.elapsedMs >= 0, "and a duration");
    }

    // --- the output was captured, and tagged with the run -------------------
    {
        LogQuery q;
        q.source = QStringLiteral("curcuma");
        q.limit = LogHub::kMaxQueryLimit;
        const QVector<LogRecord> records = hub.query(q);
        check(!records.isEmpty(),
            QStringLiteral("curcuma's own output reached the hub (%1 lines) instead of a terminal")
                .arg(records.size()));
        bool tagged = false;
        for (const LogRecord& r : records) {
            if (!r.jobId.isEmpty())
                tagged = true;
        }
        check(tagged, "and carries the job id, so two runs stay apart");
    }

    // --- a real RMSD, through the driver's own Results() --------------------
    {
        CurcumaJobRequest request;
        request.command = QStringLiteral("rmsd");
        request.atoms = water();
        request.secondAtoms = water(1.5f);   // same molecule, displaced

        QString error;
        const CurcumaJobResult result = runJob(job, request, error);
        check(result.ok, QStringLiteral("an RMSD runs") + (result.ok ? QString() : QStringLiteral(" [%1]").arg(result.error)));
        check(result.results.contains(QStringLiteral("rmsd")), "and returns the value");
        check(result.results.value(QStringLiteral("rmsd")).toDouble() < 1e-3,
            "which is ~0 for a rigid displacement of the same molecule");
        check(result.results.contains(QStringLiteral("permutation")),
            "the whole document comes from the driver, permutation included");
    }

    // --- one runs, the next waits its turn ----------------------------------
    //
    // Only one calculation may compute at a time (curcuma_core is OpenMP-parallel),
    // but refusing the second request was the actual failure in use: a model asks
    // for the complex and both fragments in a single turn, and two of the three
    // answers were thrown away.
    {
        CurcumaJobRequest request;
        request.command = QStringLiteral("sp");
        request.atoms = water();
        request.controller.insert(QStringLiteral("method"), QStringLiteral("uff"));

        // The previous run has reported, but its thread may still be winding down; a job started
        // then is queued behind it (correctly). Let it end so "starts at once" is what is tested.
        // Claude Generated 2026.
        for (int i = 0; i < 500 && job.isRunning(); ++i)
            QThread::msleep(2);
        QCoreApplication::processEvents();

        QString firstError;
        QString secondError;
        int firstPosition = -1;
        int secondPosition = -1;
        const QString first = job.start(request, &firstError, &firstPosition);
        const QString second = job.start(request, &secondError, &secondPosition);

        check(!first.isEmpty() && firstPosition == 0, "the first job starts at once");
        check(!second.isEmpty() && secondPosition == 1,
            "and the second is queued behind it rather than refused");
        check(first != second,
            "each request carries its own id from the moment it is accepted, so it can "
            "be asked after before it has run");
        check(job.state().queued == QStringList { second },
            "and the queue names what is waiting");

        QStringList completed;
        QEventLoop loop;
        QObject::connect(&job, &CurcumaJob::finished, &loop,
            [&completed, &loop](const CurcumaJobResult& result) {
                completed << result.jobId;
                if (completed.size() == 2)
                    loop.quit();
            });
        QTimer::singleShot(120000, &loop, [&loop] { loop.quit(); });
        loop.exec();

        check(completed == QStringList({ first, second }),
            "both ran, in the order they were asked for");
    }

    // --- wavefunction: GFN2/GFN1 state file into a session directory ----------
    // Claude Generated 2026 - the Orbitals dock's "Calculate" path (docs/WP-wavefunction.md).
    {
        QTemporaryDir session;
        check(session.isValid(), "a session directory for the state files");
        for (const QString method : { QStringLiteral("gfn2"), QStringLiteral("gfn1") }) {
            CurcumaJobRequest request;
            request.command = QStringLiteral("wavefunction");
            request.atoms = water();
            const QString path = session.filePath(QStringLiteral("water-%1.cbor").arg(method));
            request.controller.insert(QStringLiteral("method"), method);
            request.controller.insert(QStringLiteral("wf_save"), path);
            QString error;
            const CurcumaJobResult result = runJob(job, request, error);
            check(result.ok, QStringLiteral("%1 water with wf_save runs").arg(method)
                    + (result.ok ? QString() : QStringLiteral(" [%1]").arg(result.error)));
            check(QFileInfo::exists(path), QStringLiteral("and writes the state file to the absolute path"));
            const wfn::Wavefunction* wf = result.wavefunction.get();
            check(wf && wf->converged && wf->hasOrbitals(), "the parsed result is converged and has orbitals");
            if (wf) {
                check(std::abs(wf->electrons - 8.0) < 1e-9, QStringLiteral("8 valence electrons (file: %1)").arg(wf->electrons));
                check(std::abs(wf->occupationSum() - 8.0) < 1e-6,
                    QStringLiteral("occupations sum to 8 (%1)").arg(wf->occupationSum(), 0, 'f', 6));
                check(wf->method == method, QStringLiteral("method %1 in the file").arg(wf->method));
                check(wf->atomCount() == 3 && wf->atomicCharges.size() == 3, "three atoms with charges");
                check(std::abs(wf->positionsAngstrom[1][0] - 0.758) < 1e-5, "geometry as sent (Angstrom)");
            }
            std::printf("    %s: SCF %.0f ms, read %.0f ms\n", qPrintable(method),
                result.results.value(QStringLiteral("scf_ms")).toDouble(),
                result.results.value(QStringLiteral("read_ms")).toDouble());
        }

        // Claude Generated 2026 - native ab-initio QM: all electrons, basis and threads passed through,
        // open shell (UHF/UKS) through the molecule's spin, the meta-GGAs refuse an open shell.
        {
            auto qm = [&](const QString& method, const QString& basis, int charge, int spin, const QString& file) {
                CurcumaJobRequest request;
                request.command = QStringLiteral("wavefunction");
                request.atoms = water();
                request.charge = charge;
                request.spin = spin;
                request.controller.insert(QStringLiteral("method"), method);
                if (!basis.isEmpty())
                    request.controller.insert(QStringLiteral("basis"), basis);
                request.controller.insert(QStringLiteral("threads"), 4);
                request.controller.insert(QStringLiteral("wf_save"), session.filePath(file));
                QString error;
                return runJob(job, request, error);
            };
            const CurcumaJobResult rhf = qm(QStringLiteral("hf"), QString(), 0, 0, QStringLiteral("water-hf.cbor"));
            const wfn::Wavefunction* wf = rhf.wavefunction.get();
            check(rhf.ok && wf && wf->isQm() && wf->restricted && wf->hasOrbitals(),
                QStringLiteral("hf water: native QM state file with restricted orbitals")
                    + (rhf.ok ? QString() : QStringLiteral(" [%1]").arg(rhf.error)));
            if (wf) {
                check(std::abs(wf->electrons - 10.0) < 1e-9 && wf->basisName == QLatin1String("def2-SVP") && wf->aoCount() == 24,
                    QStringLiteral("10 electrons (all-electron), curcuma's default def2-SVP, 24 AOs (%1, %2)")
                        .arg(wf->basisName).arg(wf->aoCount()));
                std::printf("    hf/def2-SVP water: E = %.8f Eh, SCF %.0f ms\n", rhf.results.value(QStringLiteral("energy")).toDouble(),
                    rhf.results.value(QStringLiteral("scf_ms")).toDouble());
            }
            const CurcumaJobResult uks = qm(QStringLiteral("b3lyp"), QStringLiteral("def2-TZVP"), 1, 1, QStringLiteral("water-cation.cbor"));
            wf = uks.wavefunction.get();
            check(uks.ok && wf && !wf->restricted && wf->alpha.count() == wf->beta.count(),
                QStringLiteral("b3lyp water cation (+1, 1 unpaired): alpha and beta orbitals")
                    + (uks.ok ? QString() : QStringLiteral(" [%1]").arg(uks.error)));
            if (wf) {
                check(std::abs(wf->electrons - 9.0) < 1e-9 && wf->unpairedElectrons == 1 && wf->basisName == QLatin1String("def2-TZVP")
                          && wf->aoCount() == 43,
                    QStringLiteral("9 electrons, 1 unpaired, def2-TZVP reached curcuma (%1 AOs)").arg(wf->aoCount()));
                check(wf->homoIndex(false) == 4 && wf->homoIndex(true) == 3, "alpha HOMO 5th, beta HOMO 4th orbital");
            }
            const CurcumaJobResult tpss = qm(QStringLiteral("tpss"), QString(), 1, 1, QStringLiteral("tpss.cbor"));
            check(!tpss.ok && !tpss.wavefunction,
                QStringLiteral("tpss open shell is refused by curcuma [%1]").arg(tpss.error.left(140)));
        }

        // Charge travels on the molecule: H3O+ has 8 valence electrons, as water.
        {
            CurcumaJobRequest request;
            request.command = QStringLiteral("wavefunction");
            request.atoms = water();
            moldata::Atom h3;
            h3.element = QStringLiteral("H");
            h3.position = QVector3D(0.0f, -0.4f, 0.9f);
            request.atoms.append(h3);
            request.charge = 1;
            request.controller.insert(QStringLiteral("wf_save"), session.filePath(QStringLiteral("h3o.json")));
            QString error;
            const CurcumaJobResult result = runJob(job, request, error);
            check(result.ok && result.wavefunction && std::abs(result.wavefunction->electrons - 8.0) < 1e-9,
                QStringLiteral("charge +1 reaches curcuma (H3O+: 8 electrons)")
                    + (result.ok ? QString() : QStringLiteral(" [%1]").arg(result.error)));
        }

        // Claude Generated 2026 - the plain single point honours the charge too (Calculation
        // panel, task "Single point"): GFN2 H3O+ with charge +1 differs from the same atoms
        // computed neutral (9 electrons), and the charge is reported back.
        {
            auto h3o = [] {
                QVector<moldata::Atom> atoms = water();
                moldata::Atom h3;
                h3.element = QStringLiteral("H");
                h3.position = QVector3D(0.0f, -0.4f, 0.9f);
                atoms.append(h3);
                return atoms;
            };
            CurcumaJobRequest request;
            request.command = QStringLiteral("sp");
            request.atoms = h3o();
            request.controller.insert(QStringLiteral("method"), QStringLiteral("gfn2"));
            QString error;
            const CurcumaJobResult neutral = runJob(job, request, error);
            request.charge = 1;
            const CurcumaJobResult cation = runJob(job, request, error);
            const double eN = neutral.results.value(QStringLiteral("energy")).toDouble();
            const double eC = cation.results.value(QStringLiteral("energy")).toDouble();
            std::printf("    sp gfn2 H3O+: gap %.3f eV, %d charges\n", cation.results.value(QStringLiteral("homo_lumo_gap_ev")).toDouble(),
                int(cation.results.value(QStringLiteral("charges")).toArray().size()));
            check(neutral.ok && cation.ok && std::abs(eN - eC) > 1e-3
                      && cation.results.value(QStringLiteral("charge")).toInt() == 1,
                QStringLiteral("sp: GFN2 charge +1 reaches curcuma (E0 = %1, E+ = %2 Eh)").arg(eN, 0, 'f', 6).arg(eC, 0, 'f', 6));
        }

        // Non-convergence is an error with curcuma's reason; the state at the limit is still written.
        {
            CurcumaJobRequest request;
            request.command = QStringLiteral("wavefunction");
            request.atoms = water();
            const QString path = session.filePath(QStringLiteral("unconverged.json"));
            request.controller.insert(QStringLiteral("wf_save"), path);
            request.controller.insert(QStringLiteral("scf_max_iterations"), 2);
            QString error;
            const CurcumaJobResult result = runJob(job, request, error);
            check(!result.ok && result.error.contains(QStringLiteral("converge")) && !result.wavefunction,
                QStringLiteral("an unconverged SCF is reported as such [%1]").arg(result.error.left(120)));
            check(result.results.value(QStringLiteral("state_file")).toString() == path,
                "and its state file (for wf_restart) is named in the result");
        }

        // A relative path would land in a BMT folder of the working directory: refused.
        {
            CurcumaJobRequest request;
            request.command = QStringLiteral("wavefunction");
            request.atoms = water();
            request.controller.insert(QStringLiteral("wf_save"), QStringLiteral("state.json"));
            QString error;
            const CurcumaJobResult result = runJob(job, request, error);
            check(!result.ok && result.error.contains(QStringLiteral("absolute")),
                "a relative wf_save is refused");
        }

        // Cancelling a queued job removes only that job.
        {
            CurcumaJobRequest request;
            request.command = QStringLiteral("wavefunction");
            request.atoms = water();
            request.controller.insert(QStringLiteral("wf_save"), session.filePath(QStringLiteral("a.cbor")));
            CurcumaJobRequest second = request;
            second.controller.insert(QStringLiteral("wf_save"), session.filePath(QStringLiteral("b.cbor")));
            QStringList done;
            QHash<QString, CurcumaJobResult> results;
            QEventLoop loop;
            auto conn = QObject::connect(&job, &CurcumaJob::finished, &loop, [&](const CurcumaJobResult& r) {
                done << r.jobId;
                results.insert(r.jobId, r);
                if (done.size() == 2)
                    loop.quit();
            });
            QTimer::singleShot(120000, &loop, [&loop] { loop.quit(); });
            const QString a = job.start(request);
            const QString b = job.start(second);
            job.cancel(b);
            loop.exec();
            QObject::disconnect(conn);
            check(results.value(b).error.contains(QStringLiteral("cancelled")) && !QFileInfo::exists(session.filePath(QStringLiteral("b.cbor"))),
                "a cancelled queued job never runs");
            check(results.value(a).ok, "the running one is not affected");
        }
    }

    // --- nothing was left behind --------------------------------------------
    {
        const QStringList after = QDir(workDir).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
        QStringList added;
        for (const QString& entry : after) {
            if (!before.contains(entry))
                added << entry;
        }
        check(added.isEmpty(),
            QStringLiteral("the working directory is untouched -- no BMT folder, no stray files%1")
                .arg(added.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(added.join(", "))));
    }

    // The jobs ran with "threads" 1 (setComputeThreads): MKL and a pthread OpenBLAS have to report 1 here.
    std::printf("BLAS after the jobs: %s\n", qurcuma::blasDescription().c_str());
    std::printf("%s (%d failed)\n", g_failed ? "FAIL" : "PASS", g_failed);
    return g_failed ? 1 : 0;
}
