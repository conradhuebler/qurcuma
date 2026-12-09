// curcumajob.cpp - One curcuma calculation, in process, on a worker thread.
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated 2026

#include "curcumajob.h"

#include "blasthreads.h"  // Claude Generated 2026 - OpenMP team size of the job thread
#include "core/loghub.h"
#include "methodcatalog.h"
#include "moleculebridge.h"
#include "wavefunction/wavefunction.h"

#include <src/capabilities/rmsd.h>
#include <src/capabilities/trajprops.h>
#include <src/core/curcuma_logger.h>
#include <src/core/energycalculator.h>
#include <src/core/molecule.h>
#include <src/core/parameter_registry.h>

#include "generated/parameter_registry.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QThread>
#include <QUuid>

#include <atomic>

namespace {

/// Make sure curcuma's parameter registry is populated.
///
/// Claude Generated 2026 - ConfigManager throws when a module has no defaults, and
/// the registry is filled by a generated function that only qurcuma's main() used
/// to call. Anything else embedding curcuma -- a test, a headless run -- got a
/// throw from deep inside a driver instead. Checking for content rather than
/// keeping a flag makes this idempotent next to main()'s own call.
void ensureParameterRegistry()
{
    if (ParameterRegistry::getInstance().getForModule("rmsd").empty())
        initialize_generated_registry();
}

/// Convert qurcuma's render records into what curcuma computes with.
curcuma::Molecule toMolecule(const QVector<moldata::Atom>& atoms)
{
    return atomsToMolecule(atoms);
}

LogLevel toLogLevel(CurcumaLogger::SinkLevel level)
{
    switch (level) {
    case CurcumaLogger::SinkLevel::Debug:   return LogLevel::Debug;
    case CurcumaLogger::SinkLevel::Info:    return LogLevel::Info;
    case CurcumaLogger::SinkLevel::Warning: return LogLevel::Warning;
    case CurcumaLogger::SinkLevel::Error:   return LogLevel::Error;
    }
    return LogLevel::Info;
}

}  // namespace

/// Runs on its own thread and owns the stop flag.
class CurcumaJob::Runner : public QThread {
public:
    Runner(CurcumaJob* owner, LogHub* hub, CurcumaJobRequest request, QString jobId)
        : QThread(owner)
        , m_owner(owner)
        , m_hub(hub)
        , m_request(std::move(request))
        , m_jobId(std::move(jobId))
    {
    }

    void requestStop()
    {
        m_stopRequested.store(true);
        if (m_driver)
            m_driver->requestStop();
    }

    /// The owner is going away and will not be there to receive the result. Called
    /// only when shutdown could not wait the run out; after this the thread finishes
    /// its work, writes its last lines to the hub (which outlives everything) and
    /// emits nothing.
    void detachFromOwner() { m_ownerGone.store(true); }

    QString jobId() const { return m_jobId; }

protected:
    void run() override
    {
        CurcumaJobResult result;
        result.jobId = m_jobId;
        result.command = m_request.command;

        QElapsedTimer timer;
        timer.start();

        // Everything curcuma logs on THIS thread, for as long as this scope lives,
        // lands in the hub tagged with the job. That is the whole reason the sink
        // is per-thread: the interactive MD is logging at the same time.
        const QString jobId = m_jobId;
        LogHub* hub = m_hub;
        CurcumaLogger::SinkScope capture(
            [hub, jobId](CurcumaLogger::SinkLevel level, const std::string& text) {
                if (hub)
                    hub->append(QStringLiteral("curcuma"), toLogLevel(level),
                        QString::fromStdString(text), jobId);
            });
        // Loud enough to be worth capturing. The process default stays untouched --
        // this is the thread's own override.
        CurcumaLogger::set_thread_verbosity(2);

        try {
            ensureParameterRegistry();
            if (m_request.command == QLatin1String("sp"))
                runSinglePoint(result);
            else if (m_request.command == QLatin1String("rmsd"))
                runRmsd(result);
            else if (m_request.command == QLatin1String("wavefunction"))
                runWavefunction(result);
            else if (m_request.command == QLatin1String("trajprops"))
                runTrajprops(result);
            else
                result.error = QStringLiteral("no in-process runner for \"%1\"").arg(m_request.command);
        } catch (const std::exception& e) {
            // curcuma throws on a missing parameter, among other things. A GUI must
            // not die because a model asked for something odd.
            result.error = QStringLiteral("curcuma raised: %1").arg(QString::fromUtf8(e.what()));
        } catch (...) {
            result.error = QStringLiteral("curcuma raised an unknown exception");
        }

        if (m_stopRequested.load() && result.error.isEmpty() && !result.ok)
            result.error = QStringLiteral("stopped on request");

        result.elapsedMs = timer.elapsed();
        CurcumaLogger::set_thread_verbosity(-1);
        if (!m_ownerGone.load())
            emit m_owner->finished(result);
    }

private:
    void runSinglePoint(CurcumaJobResult& result)
    {
        if (m_request.atoms.isEmpty()) {
            result.error = QStringLiteral("no structure given");
            return;
        }
        const QJsonObject global = m_request.controller;
        const QString method = global.value(QStringLiteral("method")).toString(QStringLiteral("gfnff"));

        json controller = json::object();
        controller["method"] = method.toStdString();
        controller["verbosity"] = 2;
        controller["gpu"] = global.value(QStringLiteral("gpu")).toString(QStringLiteral("none")).toStdString();
        // Claude Generated 2026 - thread count (Calculation panel, Do > Advanced); curcuma's default is 1.
        if (global.contains(QStringLiteral("threads")))
            controller["threads"] = qMax(1, global.value(QStringLiteral("threads")).toInt(1));
        qurcuma::setComputeThreads(global.value(QStringLiteral("threads")).toInt(1));  // this job thread

        // Claude Generated 2026 - charge and unpaired electrons travel on the molecule, as for the
        // wavefunction job; a "charge"/"spin" key of the controller (the assistant's schema)
        // wins over the request fields (the Calculation panel). Before Dec 2026 both were ignored.
        const int charge = global.value(QStringLiteral("charge")).toInt(m_request.charge);
        const int spin = global.value(QStringLiteral("spin")).toInt(m_request.spin);
        curcuma::Molecule molecule = toMolecule(m_request.atoms);
        molecule.setCharge(charge);
        molecule.setSpin(spin);
        QElapsedTimer phase;
        phase.start();
        EnergyCalculator calculator(method.toStdString(), controller);
        calculator.setMolecule(molecule.getMolInfo());
        const double energy = calculator.CalculateEnergy(false);
        const qint64 energyMs = phase.elapsed();

        // An energy calculator that failed still returns a number; asking it
        // outright is the difference between a result and a plausible-looking zero.
        if (calculator.Error()) {
            result.error = QStringLiteral("energy calculation failed: %1")
                               .arg(QString::fromStdString(calculator.ErrorMessage()));
            return;
        }

        QJsonObject data;
        data.insert(QStringLiteral("energy"), energy);
        data.insert(QStringLiteral("unit"), QStringLiteral("Eh"));
        data.insert(QStringLiteral("method"), method);
        data.insert(QStringLiteral("atom_count"), m_request.atoms.size());
        data.insert(QStringLiteral("charge"), charge);
        data.insert(QStringLiteral("spin"), spin);
        data.insert(QStringLiteral("energy_ms"), double(energyMs));
        // Claude Generated 2026 - what the method has beyond the energy, for the Calculation
        // panel's result block: atomic charges (EEQ for GFN-FF, Mulliken for xTB; force fields
        // without charges give none or zeros) and the HOMO-LUMO gap of a QM method.
        const Vector q = calculator.Charges();
        if (q.size() == m_request.atoms.size()) {
            QJsonArray charges;
            for (int i = 0; i < q.size(); ++i)
                charges.append(q(i));
            data.insert(QStringLiteral("charges"), charges);
        }
        const Vector e = calculator.Energies();
        const Vector occ = calculator.OrbitalOccuptations();
        if (e.size() > 1 && occ.size() == e.size()) {
            int homo = -1;
            for (int i = 0; i < occ.size(); ++i)
                if (occ(i) > 1e-3)
                    homo = i;
            if (homo >= 0 && homo + 1 < e.size()) {
                constexpr double kEvPerHartree = 27.211386245988;  // CODATA 2018
                data.insert(QStringLiteral("homo_lumo_gap_ev"), (e(homo + 1) - e(homo)) * kEvPerHartree);
            }
        }
        result.results = data;
        result.ok = true;
    }

    /// GFN1/GFN2 single point that writes curcuma's SCF state file (orbitals, density matrix,
    /// charges) and reads it back on this thread.
    ///
    /// Claude Generated 2026. The path must be absolute: a relative wf_save goes into curcuma's
    /// BMT output directory, i.e. a timestamped folder in the user's project. Controller keys
    /// read: method (gfn1|gfn2, or a native ab-initio QM method: hf, hf-3c, lda, pbe, b3lyp, tpss,
    /// scan and the -d4 names, methodcatalog::writesWavefunction), wf_save (absolute path, .json or
    /// .cbor), wf_restart (optional, an earlier state file as the start guess -- the hook for warm
    /// starts), scf_max_iterations; native QM also basis (default curcuma's def2-SVP) and threads
    /// (default 1 in curcuma's qm module, so the caller passes the core count). Charge and spin
    /// travel on the molecule, as for the interactive MD; for native QM spin > 0 means UHF/UKS.
    void runWavefunction(CurcumaJobResult& result)
    {
        if (m_request.atoms.isEmpty()) {
            result.error = QStringLiteral("no structure given");
            return;
        }
        const QJsonObject global = m_request.controller;
        const QString method = global.value(QStringLiteral("method")).toString(QStringLiteral("gfn2")).toLower();
        if (!methodcatalog::writesWavefunction(method)) {
            result.error = QStringLiteral("orbitals need a method that writes a wavefunction (gfn1, gfn2, hf, "
                                         "hf-3c, lda, pbe, b3lyp, tpss, scan, -d4 variants), not \"%1\"").arg(method);
            return;
        }
        const bool nativeQm = method != QLatin1String("gfn2") && method != QLatin1String("gfn1");
        const QString path = global.value(QStringLiteral("wf_save")).toString();
        if (path.isEmpty() || !QFileInfo(path).isAbsolute()) {
            result.error = QStringLiteral("wf_save needs an absolute path (a relative one lands in a "
                                          "BMT folder of the working directory)");
            return;
        }
        // A file from an earlier run under the same name must not pass for this run's result.
        QFile::remove(path);

        // With wf_save set, the native SCF polls a file named "stop" in the process CWD after
        // every iteration. A stale one from a curcuma CLI run would end this SCF after one
        // iteration; same rule as SimulationWorker::run (only a pre-existing file is removed).
        QFile::remove(QDir::currentPath() + QStringLiteral("/stop"));

        json controller = json::object();
        controller["method"] = method.toStdString();
        controller["verbosity"] = 2;
        controller["wf_save"] = path.toStdString();
        controller["gpu"] = global.value(QStringLiteral("gpu")).toString(QStringLiteral("none")).toStdString();
        if (global.contains(QStringLiteral("scf_max_iterations")))
            controller["scf_max_iterations"] = global.value(QStringLiteral("scf_max_iterations")).toInt();
        const QString restart = global.value(QStringLiteral("wf_restart")).toString();
        if (!restart.isEmpty())
            controller["wf_restart"] = restart.toStdString();
        QString basis;
        if (nativeQm) {
            // QMMethod::engineConfig merges the top level below the "qm" scope, so flat keys reach the engine.
            basis = global.value(QStringLiteral("basis")).toString();
            if (!basis.isEmpty() && method != QLatin1String("hf-3c"))   // HF-3c is defined with MINIX
                controller["basis"] = basis.toStdString();
            controller["threads"] = global.value(QStringLiteral("threads")).toInt(1);
        }
        qurcuma::setComputeThreads(global.value(QStringLiteral("threads")).toInt(1));  // this job thread

        curcuma::Molecule molecule = toMolecule(m_request.atoms);
        molecule.setCharge(m_request.charge);
        molecule.setSpin(m_request.spin);

        QElapsedTimer phase;
        phase.start();
        EnergyCalculator calculator(method.toStdString(), controller);
        calculator.setMolecule(molecule.getMolInfo());
        const double energy = calculator.CalculateEnergy(false);
        const qint64 scfMs = phase.elapsed();

        QJsonObject data;
        data.insert(QStringLiteral("method"), method);
        if (nativeQm)
            data.insert(QStringLiteral("basis"), method == QLatin1String("hf-3c") ? QStringLiteral("MINIX")
                                                 : basis.isEmpty() ? QStringLiteral("def2-SVP") : basis);
        data.insert(QStringLiteral("atom_count"), m_request.atoms.size());
        data.insert(QStringLiteral("charge"), m_request.charge);
        data.insert(QStringLiteral("spin"), m_request.spin);
        data.insert(QStringLiteral("scf_ms"), double(scfMs));
        // An unconverged SCF is a hard error in curcuma; its file (state at the iteration limit,
        // no orbitals) is still written and could be continued with wf_restart.
        if (QFileInfo::exists(path))
            data.insert(QStringLiteral("state_file"), path);
        result.results = data;

        if (m_stopRequested.load()) {
            result.error = QStringLiteral("cancelled (the SCF ran to its end; its result was dropped)");
            return;
        }
        if (calculator.Error()) {
            result.error = QStringLiteral("%1 failed: %2")
                               .arg(method.toUpper(), QString::fromStdString(calculator.ErrorMessage()));
            return;
        }
        if (!QFileInfo::exists(path)) {
            result.error = QStringLiteral("%1 finished (E = %2 Eh), but curcuma wrote no wavefunction "
                                          "file to %3; this curcuma probably lacks wf_save for it "
                                          "(GFN: feature/wavefunction-restart, native QM: devel/methods 18141b7c or later)")
                               .arg(method.toUpper()).arg(energy, 0, 'f', 8).arg(path);
            return;
        }

        phase.restart();
        auto wf = std::make_shared<wfn::Wavefunction>();
        QString readError;
        if (!wfn::readStateFile(path, *wf, readError)) {
            result.error = QStringLiteral("state file %1 could not be read: %2").arg(path, readError);
            return;
        }
        data.insert(QStringLiteral("read_ms"), double(phase.elapsed()));
        data.insert(QStringLiteral("energy"), energy);
        data.insert(QStringLiteral("unit"), QStringLiteral("Eh"));
        data.insert(QStringLiteral("converged"), wf->converged);
        data.insert(QStringLiteral("scf_iterations"), wf->scfIterations);
        data.insert(QStringLiteral("has_orbitals"), wf->hasOrbitals());
        data.insert(QStringLiteral("electrons"), wf->electrons);
        data.insert(QStringLiteral("basis_functions"), wf->aoCount());
        data.insert(QStringLiteral("restricted"), wf->restricted);
        result.results = data;
        result.wavefunction = std::move(wf);
        result.ok = true;
    }

    void runRmsd(CurcumaJobResult& result)
    {
        if (m_request.atoms.isEmpty() || m_request.secondAtoms.isEmpty()) {
            result.error = QStringLiteral("rmsd needs two structures");
            return;
        }

        json controller = json::object();
        const QJsonObject rmsdConfig = m_request.controller.value(QStringLiteral("rmsd")).toObject();
        for (auto it = rmsdConfig.begin(); it != rmsdConfig.end(); ++it) {
            const QJsonValue value = it.value();
            if (value.isBool())
                controller[it.key().toStdString()] = value.toBool();
            else if (value.isDouble())
                controller[it.key().toStdString()] = value.toDouble();
            else
                controller[it.key().toStdString()] = value.toString().toStdString();
        }

        RMSDDriver driver(controller, true);
        m_driver = &driver;
        // No BMT directory: a GUI asking for a number must not leave a timestamped
        // folder in the user's project.
        driver.pinOutputDir(QString().toStdString());
        driver.setReference(toMolecule(m_request.atoms));
        driver.setTarget(toMolecule(m_request.secondAtoms));
        driver.start();
        m_driver = nullptr;

        result.results = QJsonDocument::fromJson(
            QByteArray::fromStdString(driver.Results().dump())).object();
        result.ok = true;
    }

    /// Claude Generated 2026 - Streams a trajectory file frame by frame (curcuma
    /// TrajectoryProperties), so a 30 ns run of a solvated polymer is no problem for
    /// memory. The per-frame CSV goes next to the trajectory.
    void runTrajprops(CurcumaJobResult& result)
    {
        if (m_request.file.isEmpty()) {
            result.error = QStringLiteral("trajprops needs a trajectory file");
            return;
        }
        json module = json::object();
        const QJsonObject& args = m_request.controller;
        for (auto it = args.begin(); it != args.end(); ++it) {
            const QJsonValue value = it.value();
            if (value.isBool())
                module[it.key().toStdString()] = value.toBool();
            else if (value.isDouble())
                module[it.key().toStdString()] = value.toDouble();
            else
                module[it.key().toStdString()] = value.toString().toStdString();
        }
        json controller = json::object();
        controller["trajprops"] = module;

        curcuma::TrajectoryProperties props(controller, true);
        m_driver = &props;
        props.pinOutputDir(QFileInfo(m_request.file).absolutePath().toStdString());
        props.setFile(m_request.file.toStdString());
        props.start();
        m_driver = nullptr;

        if (!props.error().empty()) {
            result.error = QString::fromStdString(props.error());
            return;
        }
        result.results = QJsonDocument::fromJson(
            QByteArray::fromStdString(props.Results().dump())).object();
        result.ok = true;
    }

    CurcumaJob* m_owner = nullptr;
    LogHub* m_hub = nullptr;
    CurcumaJobRequest m_request;
    QString m_jobId;
    std::atomic<bool> m_stopRequested { false };
    std::atomic<bool> m_ownerGone { false };
    CurcumaMethod* m_driver = nullptr;   ///< only while a driver is alive
};

CurcumaJob::CurcumaJob(LogHub* hub, QObject* parent)
    : QObject(parent)
    , m_hub(hub)
{
}

CurcumaJob::~CurcumaJob()
{
    m_queue.clear();
    if (!m_runner || !m_runner->isRunning())
        return;

    // The stop request is only looked at between driver steps. Setting up a force
    // field reaches none for seconds -- long enough that closing the window during
    // one used to destroy a running QThread, which is a qFatal and came out as
    // SIGABRT in the middle of curcuma's own output.
    m_runner->requestStop();
    if (m_runner->wait(15000))
        return;

    // Still going. A running QThread must not be destroyed, so it is released from
    // this parent and left to the process exit: the thread object leaks for the few
    // seconds the program still exists, which is the better of the two.
    m_runner->detachFromOwner();
    // Its finished handler is keyed to the runner, which now outlives this object.
    disconnect(m_runner, &QThread::finished, nullptr, nullptr);
    m_runner->setParent(nullptr);
    m_runner = nullptr;
}

QStringList CurcumaJob::supportedCommands()
{
    return { QStringLiteral("sp"), QStringLiteral("rmsd"), QStringLiteral("wavefunction"),
             QStringLiteral("trajprops") };
}

bool CurcumaJob::isRunning() const
{
    return m_runner && m_runner->isRunning();
}

QString CurcumaJob::runningJobId() const
{
    return isRunning() ? m_runner->jobId() : QString();
}

CurcumaJobState CurcumaJob::state() const
{
    QMutexLocker lock(&m_stateMutex);
    return { m_runningId, m_queuedIds };
}

QString CurcumaJob::start(const CurcumaJobRequest& request, QString* error, int* position)
{
    if (!supportedCommands().contains(request.command)) {
        if (error) {
            *error = QStringLiteral("\"%1\" cannot run in process; supported: %2")
                         .arg(request.command, supportedCommands().join(QStringLiteral(", ")));
        }
        return QString();
    }

    const QString jobId = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);

    // Only one job computes at a time -- curcuma_core is OpenMP-parallel and the
    // interactive MD already owns a pool -- but a further request waits its turn
    // instead of being thrown away. It gets its id straight away, so the caller can
    // ask after it before it has run.
    // A runner whose thread has ended but whose queued runnerDone() has not run yet is reaped
    // here, so a job started straight after another one starts at once (and the queue, if any,
    // moves first). The late finished handler then sees a different m_runner and only deletes.
    if (m_runner && m_runner->isFinished())
        runnerDone();

    // Busy until runnerDone() has dropped the runner, not only while its thread runs: between the
    // end of run() and the queued runnerDone() a second runner would overwrite m_runner, and the
    // late runnerDone() then deleted that new, running thread (qFatal "QThread: Destroyed while
    // thread is still running"; seen about once in 20-60 runs of test_curcumajob). Claude Generated 2026.
    if (m_runner) {
        m_queue.append({ request, jobId });
        {
            QMutexLocker lock(&m_stateMutex);
            m_queuedIds.append(jobId);
        }
        if (position)
            *position = m_queue.size();
        if (m_hub) {
            m_hub->append(QStringLiteral("curcuma"), LogLevel::Info,
                QStringLiteral("queued %1 behind %2").arg(request.command, m_runner->jobId()),
                jobId);
        }
        if (error)
            error->clear();
        return jobId;
    }

    if (position)
        *position = 0;
    launch(request, jobId);
    if (error)
        error->clear();
    return jobId;
}

void CurcumaJob::launch(const CurcumaJobRequest& request, const QString& jobId)
{
    m_runner = new Runner(this, m_hub, request, jobId);
    // One connection, not two: the runner is dropped and the next one taken from
    // the queue in the same place, so there is no window in which m_runner points
    // at a thread that has already stopped.
    Runner* runner = m_runner;
    // The runner is the context object: if start() has reaped and deleted it already, Qt drops
    // this queued call instead of running it on a dangling pointer (a SIGSEGV seen once in 60
    // parallel ctest rounds when the context was `this`).
    connect(m_runner, &QThread::finished, runner, [this, runner]() {
        // Only the runner that finished is dropped, never a newer one.
        if (runner != m_runner) {
            runner->deleteLater();
            return;
        }
        runnerDone();
    });
    {
        QMutexLocker lock(&m_stateMutex);
        m_runningId = jobId;
        m_queuedIds.removeAll(jobId);
    }
    m_runner->start();

    if (m_hub) {
        m_hub->append(QStringLiteral("curcuma"), LogLevel::Info,
            QStringLiteral("started %1").arg(request.command), jobId);
    }
    emit started(jobId);
}

void CurcumaJob::runnerDone()
{
    if (m_runner) {
        m_runner->deleteLater();
        m_runner = nullptr;
    }
    {
        QMutexLocker lock(&m_stateMutex);
        m_runningId.clear();
    }
    startNext();
}

void CurcumaJob::startNext()
{
    if (m_runner || m_queue.isEmpty())
        return;
    const Pending next = m_queue.takeFirst();
    launch(next.request, next.jobId);
}

void CurcumaJob::requestStop()
{
    // Everything still queued was asked for under the assumption that the first job
    // was wanted; dropping the lot is the honest reading of "stop".
    const QList<Pending> dropped = m_queue;
    m_queue.clear();
    {
        QMutexLocker lock(&m_stateMutex);
        m_queuedIds.clear();
    }
    for (const Pending& pending : dropped) {
        CurcumaJobResult result;
        result.jobId = pending.jobId;
        result.command = pending.request.command;
        result.error = QStringLiteral("dropped from the queue when the running job was stopped");
        emit finished(result);
    }
    if (m_runner)
        m_runner->requestStop();
}

void CurcumaJob::cancel(const QString& jobId)
{
    // Claude Generated 2026 - One job only; the rest of the queue (e.g. the assistant's) stays.
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue.at(i).jobId != jobId)
            continue;
        const Pending pending = m_queue.takeAt(i);
        {
            QMutexLocker lock(&m_stateMutex);
            m_queuedIds.removeAll(jobId);
        }
        CurcumaJobResult result;
        result.jobId = jobId;
        result.command = pending.request.command;
        result.error = QStringLiteral("cancelled before it started");
        emit finished(result);
        return;
    }
    if (m_runner && m_runner->jobId() == jobId)
        m_runner->requestStop();
}
