// simulationworker.h - QThread wrapper for curcuma MD and geometry optimization
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated - Interactive Simulation Integration

#pragma once

#include "forceinjector.h"
#include "simulationframe.h"
#include "moleculetypes.h"

#include <Eigen/Dense>
#include <QAtomicInt>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QVector>
#include <QVector3D>

#include <cmath>
#include <limits>
#include <memory>

class QTimer;
class SimpleMD;  // Full type only in simulationworker.cpp — curcuma headers stay out of this TU.
class GFNFF;     // Same: reached through the running SimpleMD's energy calculator.

/**
 * @brief Configuration struct for a simulation run.
 * Claude Generated - Interactive Simulation Integration
 */
/**
 * @brief One thermal region: an atom subset thermostatted to its own target temperature
 * (and optional ramp). Maps to a curcuma simplemd "temp_regions" array element.
 * Claude Generated 2026.
 */
struct TempRegion {
    QString atoms = "-1";       // selection string (FragString2Indicies grammar: "1:10,15", "F2", "-1"=all)
    double temperature = 300.0; // region start setpoint (K)
    QString schedule;           // optional ramp "T:mode:val;..." (empty = constant)
};

struct SimulationConfig {
    /// The task of the Calculation panel (docs/WP-compute-unification.md). MD and optimisation run
    /// in SimulationWorker / RemoteBackend; a single point runs as a CurcumaJob (MainWindow);
    /// Monte Carlo is not wired yet (shown disabled). Values are persisted as int: append only.
    enum class Mode { MolecularDynamics, GeometryOptimization, SinglePoint, MonteCarlo };

    Mode mode = Mode::MolecularDynamics;
    QString method = "gfnff";     // Energy method: gfnff / uff / gfn2 / gfn1
    QString optimizer = "ancopt";  // Opt algorithm: ancopt / lbfgspp / native_lbfgs / native_diis
    // Claude Generated 2026 - basis set of the native ab-initio QM methods (single point, MD and
    // optimisation; curcuma -basis, default as curcuma's qm module). Ignored by every other method.
    QString basis = "def2-SVP";
    // Claude Generated 2026 - threads of the in-process calculation (curcuma "threads": GFN-FF thread
    // pool, GFN1/GFN2 intra threads, the QM engine's OpenMP loops). 0 = Auto, resolved per method and
    // size by methodcatalog::resolvedThreads on the machine that runs it (a remote server uses its own
    // core count). Not the toolbar's "External threads" (OMP_NUM_THREADS of a started program).
    int threads = 0;
    // Claude Generated 2026 - curcuma primary parameters "charge" and "spin" (MD + Opt).
    // curcuma's spin counts unpaired electrons: 0 = singlet, 1 = doublet, 2 = triplet.
    int charge = 0;
    int spin = 0;
    double temperature = 298.15;  // K (MD only); curcuma's default
    double timestep = 1.0;        // fs (MD only)
    int steps = 1000;             // Total MD steps or max opt iterations
    // Convergence of a geometry optimisation. Both defaults are curcuma's own
    // (optimizer_driver.h / optimizer_interface.cpp); the gradient tolerance used
    // to default to 1e-6 here, 500x tighter than the engine's, which the methods
    // cannot reach -- the energy went flat and the run went on to its iteration
    // ceiling. Units matter and are named: Eh/Bohr and kJ/mol. Claude Generated 2026.
    double convergence = 5e-4;         // gradient norm threshold [Eh/Bohr] (opt only)
    double energyConvergence = 0.1;    // energy change threshold [kJ/mol] (opt only)
    // Interactive Opt: keep the force-field parameters/topology fixed across the
    // keep-alive restarts (no rebuild from grab-distorted geometry). Default ON —
    // rebuilding GFN-FF from a heavily distorted geometry is slow and can crash.
    bool optKeepParameters = true;
    // Claude Generated 2026 - Builder "Relax": run ONE bounded Optimize() and
    // finish, instead of the interactive keep-alive loop that restarts forever.
    bool optSingleShot = false;
    // Claude Generated 2026 - Atoms held in place during an optimisation. "heavy"
    // keeps every non-hydrogen atom and relaxes the hydrogens -- the standard for an
    // X-ray structure, whose heavy atoms are well determined and whose X-H bonds
    // are systematically short; "hydrogens" is the reverse; "selection" takes
    // freezeSelection in curcuma's one-based grammar ("1:20,F2"). Passed to the
    // OptimizerDriver as per-atom constraints (0 = fixed).
    // Since Dec 2026 also for MD (curcuma SimpleMD hold_atoms: infinite mass, zero velocity).
    QString freezeMode = "none";      // none | heavy | hydrogens | selection
    QString freezeSelection;
    // Claude Generated (Dec 2026) - bond lengths held at their start value, one-based pairs in
    // curcuma's grammar "8-11,1-2". MD: exact RATTLE constraints (SimpleMD hold_bonds); Opt: stiff
    // harmonic springs E = 1/2 k (r - r0)^2 with k = holdBondForce [Eh/A^2] (opt hold_bonds).
    QString holdBonds;
    double holdBondForce = 10.0;
    bool writeTrajectory = false; // Also write .trj.xyz file to disk
    int fpsLimit = 30;            // Simulation speed in steps/sec (0 = unlimited)
    bool performanceAnalysis = false; // Per-frame timing stats every N steps
    int performanceInterval = 100;   // Output summary every N frames
    QString gpu = "none";         // GPU acceleration: "none", "cuda", "rocm", "vulkan", "auto"

    // RATTLE constraints (MD only)
    int rattleMode = 0;           // 0=off, 1=RATTLE, 2=RATTLE H-only
    bool rattle12 = true;         // Constrain 1-2 bond distances
    bool rattle13 = false;        // Constrain 1-3 angle distances
    double rattleTol12 = 1e-4;    // Tolerance for 1-2 constraints (Bohr²)
    double rattleTol13 = 1e-3;    // Tolerance for 1-3 constraints (Bohr²)
    int rattleMaxIter = 100;      // Max RATTLE iterations per step

    // GFN-FF topology mode (MD only)
    QString topologyMode = "auto"; // "auto" (two-tier caching), "constant" (never recalculate), "react" (dynamic bond topology)

    // Reactive topology parameters (MD + gfnff + topologyMode=="react" only).
    // Mirror the "Reactive" PARAM category in
    // external/curcuma/src/core/energy_calculators/ff_methods/gfnff.h; written into
    // controller["gfnff"] only in react mode, so curcuma's defaults stay intact
    // otherwise. Documented in external/curcuma/docs/GFNFF_REACT_TOPOLOGY.md.
    double reactFormFactor      = 1.6;  // react_bond_form_factor
    double reactBreakFactor     = 2.6;  // react_bond_break_factor
    int    reactCheckEvery      = 5;    // react_check_every
    int    reactRefractoryScans = 10;   // react_refractory_scans
    bool   reactValenceCap      = true; // react_valence_cap
    int    reactExchangeScans   = 20;   // react_exchange_scans

    // Hydrogen mass scaling (MD only) - increases H mass to allow larger time steps
    double hmass = 1.0; // 1.0 = normal mass, 2.0 or 3.0 = scaled (common values)

    // Thermostat (MD only) - curcuma SimpleMD "Thermostat" PARAM category
    // (external/curcuma/src/capabilities/simplemd.h). CSVR is the default; Andersen
    // (stochastic collisions) samples single atoms / gas-phase better than CSVR.
    QString thermostat          = "csvr";  // csvr | berendsen | andersen | nosehover | none
    double  thermostatCoupling  = 10.0;    // coupling: coupling time (fs)
    double  andersenProbability = 0.001;   // andersen_probability: collision probability/step
    int     noseChainLength     = 3;       // chain_length: Nosé-Hoover chain length

    // RMSD metadynamics (MD only) - curcuma SimpleMD bias mode (rmsd_mtd=true).
    // Adds a bias potential in RMSD-to-reference space during the MD run, driving
    // exploration away from already-sampled geometries. Defaults mirror curcuma's
    // PARAM block (external/curcuma/src/capabilities/simplemd.h, "RMSD-MTD" category).
    bool   rmsdMtd              = false;   // rmsd_mtd: enable the RMSD-MTD bias
    double rmsdMtdK             = 0.01;    // rmsd_mtd_k: hill height W_i = k*counter (Eh)
    double rmsdMtdAlpha         = 10.0;    // rmsd_mtd_alpha: Gaussian width
    QString rmsdMtdAtoms        = "-1";   // rmsd_mtd_atoms: atom indices for RMSD ("-1"=all)
    QString rmsdMtdRefFile      = "none"; // rmsd_mtd_ref_file: reference structures file
    int    rmsdMtdMaxGaussians  = -1;     // rmsd_mtd_max_gaussians: cap stored bias structs (-1=unlimited)
    int    rmsdMtdMaxHeight     = 0;      // rmsd_mtd_max_height: cap per-struct counter (0=unbounded)
    // Claude Generated 2026 - curcuma's default "strided" deposition scheme (UX stage 6 S1).
    double rmsdMtdDepositStride = 10.0;   // rmsd_mtd_deposit_stride: deposition cadence (fs)
    double rmsdMtdRdep          = -1.0;   // rmsd_mtd_r_dep: hill spacing in RMSD space (Å), -1 = auto FWHM(α)
    bool   rmsdMtdWtmtd         = false;  // wtmtd: well-tempered reporting (gates rmsdMtdDt)
    double rmsdMtdDt            = 2000.0; // rmsd_mtd_dt: well-tempered bias temp ΔT (K)
    bool   rmsdMtdFreezeInherited = false;// rmsd_mtd_freeze_inherited: freeze inherited hill heights

    // Harmonic confinement walls (MD only) - curcuma SimpleMD wall_* params
    // (external/curcuma/src/capabilities/simplemd.h "Walls" category). Manually
    // configured in the Simulation dock; visualized live in the 3D viewer.
    bool   wallEnabled  = false; // master switch (writes wall_* to the curcuma config)
    int    wallType      = 0;    // 0=none, 1=spheric, 2=rect (curcuma m_wall_type)
    // wall_potential: 0 = harmonic, 1 = logfermi, 2 = pbc. The first two push an
    // escaping atom back and do work on it; pbc exerts no force and instead moves a
    // whole molecule that left the container back in on the opposite side.
    int    wallPotential = 0;
    /// Convenience for the potential-shell drawing, which only applies to 0/1.
    bool   wallHasPotential() const { return wallPotential != 2; }
    /// Container volume in A^3, or 0 when there is no wall or it is auto-sized
    /// (all bounds zero -- curcuma picks those at run time). Claude Generated 2026.
    double containerVolume() const
    {
        if (!wallEnabled)
            return 0.0;
        if (wallType == 1 && wallRadius > 0.0)
            return 4.0 / 3.0 * M_PI * wallRadius * wallRadius * wallRadius;
        if (wallType == 2) {
            const double dx = wallXmax - wallXmin;
            const double dy = wallYmax - wallYmin;
            const double dz = wallZmax - wallZmin;
            if (dx > 0.0 && dy > 0.0 && dz > 0.0)
                return dx * dy * dz;
        }
        return 0.0;
    }
    double wallXmin = 0.0, wallXmax = 0.0; // Å, rectangular bounds (curcuma auto-sizes when 0/0)
    double wallYmin = 0.0, wallYmax = 0.0;
    double wallZmin = 0.0, wallZmax = 0.0;
    double wallRadius = 0.0; // Å, spheric wall radius (origin-centred; 0 = auto-size)
    double wallTemp = 298.15; // K — energy/force scale for the wall potential (wall_temp)
    double wallBeta = 6.0;   // steepness parameter β (wall_beta; Å⁻¹ for LogFermi)

    // Temperature ramp + regions (MD only) - curcuma SimpleMD temp_* params.
    // The global ramp drives the (live-adjustable) global setpoint over a multi-stage
    // schedule; regions thermostat atom subsets to their own target/ramp. Claude Generated 2026.
    bool    tempRamp = false;        // temp_ramp: enable the global multi-stage ramp
    QString tempSchedule;            // temp_schedule: "T:mode:val;..." (mode=steps|reach)
    QVector<TempRegion> tempRegions; // temp_regions: per-atom-subset thermostats (empty = none)

    // Claude Generated 2026 - UX stage 6 S3: simplemd parameters set in the "All parameters"
    // tab, i.e. those without a control in the Simulation tab. Canonical curcuma names;
    // only values that differ from curcuma's default are kept, so its defaults survive.
    QJsonObject mdExtraParams;
};

/**
 * @brief Worker object that runs curcuma simulations in a QThread.
 *
 * Claude Generated - Interactive Simulation Integration
 *
 * Converts qurcuma Atom geometry → curcuma Molecule, runs SimpleMD or CurcumaOpt
 * with a step callback, and emits frameReady() signals for live viewer updates.
 *
 * Usage:
 * @code
 * SimulationWorker* worker = new SimulationWorker;
 * QThread* thread = new QThread;
 * worker->moveToThread(thread);
 *
 * worker->setMolecule(atoms);
 * worker->setConfig(config);
 *
 * connect(thread, &QThread::started, worker, &SimulationWorker::run);
 * connect(worker, &SimulationWorker::frameReady, this, &MyClass::onFrame);
 * connect(worker, &SimulationWorker::finished, thread, &QThread::quit);
 * connect(worker, &SimulationWorker::finished, worker, &QObject::deleteLater);
 * connect(thread, &QThread::finished, thread, &QObject::deleteLater);
 *
 * thread->start();
 * @endcode
 */
class SimulationWorker : public QObject {
    Q_OBJECT

public:
    explicit SimulationWorker(QObject* parent = nullptr);
    ~SimulationWorker() override;  // non-default: unique_ptr<SimpleMD> needs full type in .cpp

    /** @brief Set the initial molecular geometry from viewer atoms. */
    void setMolecule(const QVector<MolAtom>& atoms);

    /** @brief Set the bond topology used for shell-based force distribution.
     *  Must be called on the GUI thread before the worker is started. */
    void setBonds(const QVector<MolBond>& bonds);

    /** @brief Set simulation parameters before calling run(). */
    void setConfig(const SimulationConfig& config) { m_config = config; }

    /** @brief The simplemd block the Simulation tab and qurcuma's fixed settings produce
     *  for @p cfg (mdExtraParams left out), keyed by canonical curcuma names.
     *  Claude Generated 2026 (UX stage 6 S3, "All parameters" tab). */
    static QJsonObject handSimplemdParams(const SimulationConfig& cfg);
    /** @brief Canonical names of every simplemd parameter that block can contain, with
     *  every feature switched on. The All parameters tab shows them read-only. */
    static QStringList handSimplemdKeys();
    /** @brief The curcuma controller of an MD run / the energy controller of an optimisation for
     *  @p cfg with @p threads (already resolved). Claude Generated 2026, for test_simworker. */
    static QJsonObject mdController(const SimulationConfig& cfg, int threads);
    /// Claude Generated (Dec 2026) - why the held atoms/bonds of @p cfg cannot run on @p atoms ("" = fine).
    static QString holdRefusal(const SimulationConfig& cfg, const QVector<MolAtom>& atoms);
    static QJsonObject energyController(const SimulationConfig& cfg, int threads);
    /** @brief cfg.threads resolved for this machine, method and molecule (Auto = 0). */
    int threadCount() const;

    /** @brief Enable the live non-covalent interaction overlay for this run.
     *
     *  Must be called before run(): it forces GFN-FF to rebuild its hydrogen- and
     *  halogen-bond lists on every gradient step (hb_update_force_every), which
     *  costs simulation speed and is therefore opt-in. Only GFN-FF provides the
     *  lists; for other methods the flag is ignored. Claude Generated 2026. */
    void setLiveNci(bool enabled) { m_liveNci = enabled; }

    /** @brief Request simulation stop after current step completes. Thread-safe. */
    void requestStop() { m_stopRequested.storeRelaxed(1); }

    /** @brief Request pause after current step. Thread-safe. */
    void requestPause() { m_pauseRequested.storeRelaxed(1); }

    /** @brief Resume from pause. Thread-safe. */
    void requestResume() { m_pauseRequested.storeRelaxed(0); }

    /** The source id of forces that come from the tool layer (injectForces); 0 is the desktop mouse,
     *  1 / 2 the right / left VR hand. Claude Generated 2026. */
    static constexpr int ToolForceSource = 3;

public slots:
    /** @brief Start the simulation. Connect to QThread::started. */
    void run();

    /** @brief Run exactly one step and emit a frame, then return. Does not start
     *  or stop the auto-run timer — safe to call from any state. For Opt, runs
     *  one optimizer iteration against the persistent OptimizerDriver. */
    void stepOnce();

    /** @brief Inject an external force on @p atomIndex, spread through the
     *  bond graph with exponential decay (@p alpha per shell, cut at
     *  @p maxShells). The force is in Eh/Bohr and is applied additively to the
     *  gradient of EVERY subsequent MD step / Opt iteration until
     *  clearInjectedForce() is called — i.e. the force is "sticky" and acts for
     *  as long as the user holds the mouse grab, not just on the step that
     *  happens to coincide with a mouse-move event. Thread-safe; may be called
     *  from the GUI thread via QueuedConnection.
     *  @p source names the grab (0 = desktop mouse, 1 / 2 = right / left VR hand or
     *  controller): each source holds its own force and all are summed, so several
     *  grabs act at once, on different atoms or the same one. Claude Generated 2026. */
    void injectForce(int source, int atomIndex, QVector3D force, double alpha, int maxShells);

    /** @brief Replace the whole set of injected forces at once: @p forces[i] acts
     *  on @p atoms[i], each spread through the bond graph the same way injectForce()
     *  spreads one. Same stickiness and the same clearInjectedForce().
     *
     *  Claude Generated 2026 - injectForce() *replaces* what is pending, which is
     *  right for a mouse that can only grab one atom at a time. Pulling on several
     *  atoms at once needs the whole set in one call, or the last one would be the
     *  only one that survived. Parallel plain-type vectors rather than a struct so
     *  the queued cross-thread connection needs no metatype registration. */
    void injectForces(QVector<int> atoms, QVector<QVector3D> forces, double alpha, int maxShells);

    /** @brief Replace the run's configured external potentials.
     *
     *  Claude Generated 2026 - The declarative counterpart to injectForces(). The
     *  list is curcuma's `external_potentials` shape and reaches SimpleMD before
     *  the next step, so a pull stands in the run's own configuration and the run
     *  can be reproduced from it. An empty list clears them. Thread-safe. */
    void setExternalPotentials(QJsonArray potentials);

    /** @brief Drop the sticky force of grab @p source (its release); @p source < 0
     *  drops all. The other grabs keep acting. */
    void clearInjectedForce(int source);

    /** @brief Live-set the global thermostat target temperature (Kelvin). Thread-safe;
     *  called from the GUI thread via QueuedConnection when the user drags the temperature
     *  slider during a run. Stored as a pending value and pushed into the running SimpleMD
     *  before the next step (mirrors the sticky-force pattern). Overriding the setpoint this
     *  way cancels any active global temperature ramp for the rest of the run. */
    void setTargetTemperature(double temperature);

    /** @brief Live-set the wall potential energy/temperature scale (K). Thread-safe;
     *  pushed into the running SimpleMD before the next step. */
    void setWallTemp(double T);
    /** @brief Live-set the wall steepness parameter β. Thread-safe. */
    void setWallBeta(double beta);

    /** @brief Claude Generated (Dec 2026) - replace the held atoms and held bond lengths of the RUNNING run
     *  (complete lists, zero-based). Thread-safe (mutex), callable directly from the GUI thread. MD: applied
     *  before the next step, also while paused (SimpleMD::changeHolds: newly held atoms at rest, bonds held at
     *  their current length, DOF recounted). Opt: the running Optimize() ends at its next iteration and the
     *  keep-alive loop restarts with the new hold (OptimizerDriver::setConstraints/setHeldBonds). The outcome
     *  is reported by holdsApplied(). */
    void setHolds(QVector<int> atoms, QVector<QPair<int, int>> bonds);

signals:
    /**
     * @brief Emitted after each dump step with updated atom positions.
     * Claude Generated - Zero-copy signal: QSharedPointer marshals only the pointer across threads.
     * Consumers read positions/energy/ekin/step from the shared frame without copying atom data.
     */
    void frameReady(SimulationFramePtr frame);

    /** @brief Emitted when the simulation completes normally or is stopped. */
    /** @brief The run ended. @p reason says why in one plain sentence (empty for
     *  paths that report through errorOccurred instead), @p aborted separates a
     *  completed run from one the engine stopped because it fell apart. Existing
     *  connections to argument-less slots keep working. Claude Generated 2026. */
    void finished(const QString& reason = QString(), bool aborted = false);

    /** @brief Emitted on fatal error (method unavailable, convergence failure, etc.). */
    void errorOccurred(QString message);
    /** @brief At the start of an MD run or an optimization: the parameters sent with a
     *  value different from curcuma's default and their source (runlog.h record).
     *  Not emitted for single steps or the builder's clean-up. Claude Generated 2026. */
    void runParameters(const QJsonObject& record);

    /** @brief Emitted when simulation enters paused state. */
    void paused();
    /** @brief Claude Generated (Dec 2026) - result of setHolds() (@p ok false: refused, the old hold stays). */
    void holdsApplied(const QString& message, bool ok);

private slots:
    // Timer-driven MD: fires every 1000/fpsLimit ms. One fire = one md.step() + one emit.
    // If md.step() runs longer than the interval, Qt fires the timer again immediately and
    // the visible rate drops to the actual compute rate — no frames skipped, no accumulation.
    void performMDStep();

private:
    void startMD();             // build SimpleMD, start m_mdTimer; returns so the thread's event loop can drive it
    /// Read the running GFN-FF force field's current hydrogen- and halogen-bond
    /// lists into the next frame (live interaction overlay). No-op unless enabled.
    void collectLiveNci(SimulationFrame& frame) const;
    /// The running GFN-FF instance behind the MD's energy calculator (CPU or GPU
    /// wrapper), or nullptr for any other method. Claude Generated 2026.
    GFNFF* liveGfnff() const;
    /// Reactive GFN-FF: copy the force field's current bond list (with orders) and the
    /// topology events of this step into the frame. No-op unless the run is reactive.
    void collectReactiveTopology(SimulationFrame& frame);
    void finalizeMDRun();       // stop timer, finalizeRun, emit finished with the engine's reason
    bool refuseEarly();         // Claude Generated 2026 - methodcatalog::refusal before the start
    void runOptimization();     // synchronous — drives its own step callback inside Optimizer::Optimize()

    // moleculeToAtoms() is defined in simulationworker.cpp only (uses curcuma Molecule type,
    // which must not be exposed in this header to avoid include pollution).
    // Claude Generated - curcuma types are encapsulated in the .cpp translation unit.

    // Returns the sum of the currently held grab forces (N_atoms × 3), or an
    // empty matrix when none is active. "Sticky": does NOT consume the force, so
    // the same grab keeps biasing every step until clearInjectedForce() drops it.
    Eigen::MatrixXd currentInjectedForces(int atomCount);

    QVector<MolAtom> m_initialAtoms;
    QVector<MolBond> m_bonds;
    forceinjector::Adjacency m_adjacency;
    SimulationConfig m_config;
    QAtomicInt m_stopRequested{ 0 };
    QAtomicInt m_pauseRequested{ 0 };
    QElapsedTimer m_lastEmitTimer;  // FPS throttle for OPT step callback

    // MD state persisted across QTimer fires (lives in the worker thread)
    bool m_liveNci = false;  // live GFN-FF interaction list in each frame
    // Reactive GFN-FF topology export (Claude Generated 2026): the bond list is
    // re-read only when the force field's rebuild counter moved; otherwise the last
    // copy is reused so a quiet step costs one small vector copy.
    bool m_reactLive = false;
    int m_lastTopologyVersion = -1;
    std::vector<FrameBond> m_lastFfBonds;
    std::unique_ptr<SimpleMD> m_md;

    // Claude Generated 2026 - configured external potentials, buffered like the
    // thermostat setpoint and pushed into SimpleMD before the next step.
    QMutex m_potentialMutex;
    QJsonArray m_pendingPotentials;
    bool m_pendingPotentialsValid = false;
    QString m_potentialError;   ///< what SimpleMD said if the last set was refused
    QTimer* m_mdTimer = nullptr;    // parent = this, auto-cleaned
    int m_mdIntervalMs = 33;        // target spacing of MD steps (1000 / fps limit)
    QElapsedTimer m_mdPace;         // start of the current step, for the rest-time wait

    // Performance-analysis accumulators for MD (timer-driven, so counters must persist)
    QElapsedTimer m_mdPerfTimer;
    int m_mdFrameCount = 0;
    qint64 m_mdTotalStepTime = 0;
    qint64 m_mdMinStepTime = std::numeric_limits<qint64>::max();
    qint64 m_mdMaxStepTime = 0;

    // Sticky mouse-grab force: written by the GUI thread (injectForce /
    // clearInjectedForce), read every step by the worker thread. Held until the
    // grab is released so it biases every MD step / Opt iteration in between.
    QMutex m_forceMutex;
    // One entry per grab source (mouse, VR right, VR left; Claude Generated 2026).
    QHash<int, Eigen::MatrixXd> m_pendingForces;

    // Live global temperature: written by the GUI thread (setTargetTemperature), read once per
    // step by the worker thread in performMDStep() and pushed into SimpleMD. Claude Generated 2026.
    // Claude Generated (Dec 2026) - live hold change, buffered like the temperature setpoint
    QMutex m_holdMutex;
    QVector<int> m_pendingHeldAtoms;
    QVector<QPair<int, int>> m_pendingHeldBonds;
    QAtomicInt m_holdChangePending{ 0 };
    void applyPendingHoldsMD();
    QString holdReport(int atoms, int bonds) const;
    QMutex m_tempMutex;
    double m_pendingTemperature = 0.0;
    bool m_pendingTemperatureValid = false;

    // Live wall parameters (setWallTemp / setWallBeta), same mutex-buffered pattern.
    QMutex m_wallParamMutex;
    double m_pendingWallTemp = 0.0;
    bool   m_pendingWallTempValid = false;
    double m_pendingWallBeta = 0.0;
    bool   m_pendingWallBetaValid = false;
};
