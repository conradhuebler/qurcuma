// methodcatalog.h - Which curcuma method and solver the Calculation panel offers for which task.
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026 (docs/WP-compute-unification.md, U0 and U2). Header-only and Qt-only,
// so the rules are testable without curcuma (test_recipes). What a method can do is written
// down here once, from what was run or read in curcuma 443df79f (WP section 2); whether it is
// compiled in is asked from curcuma at run time (MethodFactory::isMethodAvailable, passed in as
// a predicate), so a build with TBLite or ORCA shows more rows without a change here.
#pragma once

#include "simulationworker.h"  // SimulationConfig::Mode

#include <QFile>
#include <QString>
#include <QThread>
#include <QStringList>
#include <QVector>

#include <functional>

namespace methodcatalog {

/// Does curcuma use the value the panel passes? "Unclear" = one test said no (GFN-FF with
/// charge +1 gave the neutral energy, WP section 2), not settled in curcuma yet. "Refused" = curcuma
/// stops with an error for a non-zero value (the meta-GGAs are closed shell only).
enum class Honoured { Yes, No, Unclear, Refused };

/// One energy method as the panel sees it.
struct MethodInfo {
    QString key;               ///< curcuma method name (SimulationConfig::method)
    QString label;             ///< text in the Method combo
    bool gradient = true;      ///< analytic forces: needed for MD and optimisation
    bool orbitals = false;     ///< writes a wavefunction state file (wf_save)
    Honoured charge = Honoured::Yes;
    Honoured spin = Honoured::Yes;
    bool externalProcess = false;  ///< runs another program per call (ORCA): not for interactive MD
    QString note;              ///< one line for the tooltip, empty when nothing to add
    bool abInitio = false;     ///< native ab-initio QM (curcuma QMEngine): every MD step or optimisation
                               ///< iteration is a full SCF with gradient (seconds per step); takes basis
                               ///< and threads; Stop acts between steps only
    bool basis = false;        ///< takes a basis set (curcuma -basis; native QM except hf-3c)
};

/// Every method the panel may offer, in display order. cg/cg-lj (coarse-grained beads),
/// deltaml (needs a model file) and d3/d4 (dispersion only) are left out on purpose.
inline const QVector<MethodInfo>& table()
{
    using H = Honoured;
    static const QVector<MethodInfo> rows = {
        { "gfnff", "GFN-FF", true, false, H::Unclear, H::No, false,
          QStringLiteral("Force field. A charged system gave the neutral energy in one curcuma test.") },
        { "uff", "UFF", true, false, H::No, H::No, false, QString() },
        { "gfn2", "GFN2-xTB", true, true, H::Yes, H::Yes, false, QString() },
        { "gfn1", "GFN1-xTB", true, true, H::Yes, H::Yes, false, QString() },
        { "uff-d3", "UFF-D3", true, false, H::No, H::No, false, QString() },
        { "qmdff", "QMDFF", true, false, H::No, H::No, false,
          QStringLiteral("Needs QMDFF parameters fitted for this molecule (curcuma qmdfffit).") },
        { "pm3", "PM3", true, false, H::No, H::No, false,
          QStringLiteral("NDDO; curcuma ignores charge and unpaired electrons.") },
        { "am1", "AM1", true, false, H::No, H::No, false,
          QStringLiteral("NDDO; curcuma ignores charge and unpaired electrons.") },
        { "mndo", "MNDO", true, false, H::No, H::No, false,
          QStringLiteral("NDDO; curcuma ignores charge and unpaired electrons.") },
        { "pm6", "PM6", true, false, H::No, H::No, false,
          QStringLiteral("NDDO; curcuma ignores charge and unpaired electrons.") },
        { "eht", "Extended Hückel (EHT)", false, false, H::No, H::No, false,
          QStringLiteral("No gradient: single point only.") },
        // Native ab-initio QM (curcuma QMMethod / HF3CMethod, master 767e7093): all electrons (def2-ECP
        // from Rb on), state file with orbitals; -spin > 0 runs UHF/UKS, except the meta-GGAs, which
        // curcuma refuses for open shells. Every one has an analytic gradient (QMEngine::computeGradient,
        // computeGradientUHF, buildXCGradientMeta for tau; D4 and the HF-3c D3/gCP/SRB terms with their
        // gradients), so all are offered for MD and optimisation too ("for testing"; seconds per step).
        // Not offered: MP2, double hybrids, CCSD (not in this table; RI-MP2/CCSD have no gradient).
        { "hf", "Hartree-Fock (HF)", true, true, H::Yes, H::Yes, false,
          QStringLiteral("Ab initio, all electrons; unpaired electrons give UHF. Basis set: How > Advanced."), true, true },
        { "hf-3c", "HF-3c", true, true, H::Yes, H::Yes, false,
          QStringLiteral("HF/MINIX with D3(BJ), gCP and SRB corrections (H-Ne in the reference); fixed basis."), true, false },
        { "lda", "LDA (SVWN5)", true, true, H::Yes, H::Yes, false,
          QStringLiteral("Kohn-Sham DFT, local density; unpaired electrons give UKS."), true, true },
        { "pbe", "PBE", true, true, H::Yes, H::Yes, false,
          QStringLiteral("Kohn-Sham DFT, GGA; unpaired electrons give UKS."), true, true },
        { "pbe-d4", "PBE-D4", true, true, H::Yes, H::Yes, false,
          QStringLiteral("PBE plus the D4 dispersion correction (orbitals are those of PBE)."), true, true },
        { "b3lyp", "B3LYP", true, true, H::Yes, H::Yes, false,
          QStringLiteral("Hybrid Kohn-Sham DFT (VWN5, as ORCA); unpaired electrons give UKS."), true, true },
        { "b3lyp-d4", "B3LYP-D4", true, true, H::Yes, H::Yes, false,
          QStringLiteral("B3LYP plus the D4 dispersion correction (orbitals are those of B3LYP)."), true, true },
        { "tpss", "TPSS", true, true, H::Yes, H::Refused, false,
          QStringLiteral("Meta-GGA, closed shell only (no UKS in curcuma)."), true, true },
        { "tpss-d4", "TPSS-D4", true, true, H::Yes, H::Refused, false,
          QStringLiteral("Meta-GGA with D4, closed shell only (no UKS in curcuma)."), true, true },
        { "scan", "SCAN", true, true, H::Yes, H::Refused, false,
          QStringLiteral("Meta-GGA, closed shell only; sensitive to the integration grid (noisy forces in MD)."), true, true },
        { "scan-d4", "SCAN-D4", true, true, H::Yes, H::Refused, false,
          QStringLiteral("Meta-GGA with D4, closed shell only; sensitive to the integration grid."), true, true },
        // Only present when curcuma was built with TBLite / Ulysses / the xtb library.
        { "xtb-gfn2", "GFN2-xTB (xtb library)", true, false, H::Yes, H::Yes, false, QString() },
        { "xtb-gfn1", "GFN1-xTB (xtb library)", true, false, H::Yes, H::Yes, false, QString() },
        { "tblite-gfn2", "GFN2-xTB (TBLite)", true, false, H::Yes, H::Yes, false, QString() },
        { "tblite-gfn1", "GFN1-xTB (TBLite)", true, false, H::Yes, H::Yes, false, QString() },
        { "ipea1", "IPEA1-xTB (TBLite)", true, false, H::Yes, H::Yes, false, QString() },
        // Only when an orca executable is found at run time; not tried from qurcuma.
        { "b97-3c", "B97-3c (ORCA)", true, false, H::Unclear, H::Unclear, true, QString() },
        { "r2scan-3c", "r2SCAN-3c (ORCA)", true, false, H::Unclear, H::Unclear, true, QString() },
        { "pbeh-3c", "PBEh-3c (ORCA)", true, false, H::Unclear, H::Unclear, true, QString() },
    };
    return rows;
}

inline const MethodInfo* find(const QString& key)
{
    const QString k = key.toLower();
    for (const MethodInfo& m : table())
        if (m.key == k)
            return &m;
    return nullptr;
}

/// The method a remembered one that is not allowed falls back to.
inline QString fallbackMethod() { return QStringLiteral("gfnff"); }

/// Can @p m serve @p task? MD and optimisation need a gradient (MD also no external program
/// per step); a single point takes any method. Monte Carlo needs energies only.
inline bool suits(const MethodInfo& m, SimulationConfig::Mode task)
{
    switch (task) {
    case SimulationConfig::Mode::MolecularDynamics:
        return m.gradient && !m.externalProcess;
    case SimulationConfig::Mode::GeometryOptimization:
        return m.gradient;
    case SimulationConfig::Mode::SinglePoint:
        return true;
    case SimulationConfig::Mode::MonteCarlo:
        return !m.externalProcess && !m.abInitio;  // an SCF per trial move: not for MC
    }
    return false;
}

/// Keys offered for @p task: compiled in (@p compiled, curcuma's MethodFactory) and suitable.
inline QStringList offered(SimulationConfig::Mode task,
                           const std::function<bool(const QString&)>& compiled)
{
    QStringList keys;
    for (const MethodInfo& m : table())
        if (suits(m, task) && (!compiled || compiled(m.key)))
            keys << m.key;
    return keys;
}

/// Does the panel show the charge / unpaired-electron field for @p method? Hidden only where
/// curcuma ignores the value for sure (Honoured::No); "Unclear" stays visible with the warning.
/// An unknown key shows both. Claude Generated 2026 (Calculation panel redesign).
inline bool usesCharge(const QString& method)
{
    const MethodInfo* m = find(method);
    return !m || m->charge != Honoured::No;
}
inline bool usesSpin(const QString& method)
{
    const MethodInfo* m = find(method);
    return !m || m->spin != Honoured::No;
}

/// One warning line when @p method ignores (or may ignore) the charge or the unpaired
/// electrons the panel would pass; empty for a neutral closed-shell system or a method that
/// uses both.
inline QString chargeSpinWarning(const QString& method, int charge, int spin)
{
    const MethodInfo* m = find(method);
    if (!m)
        return QString();
    QStringList ignored, unclear;
    auto sort = [&](Honoured h, bool set, const QString& what) {
        if (!set)
            return;
        if (h == Honoured::No)
            ignored << what;
        else if (h == Honoured::Unclear)
            unclear << what;
    };
    if (m->spin == Honoured::Refused && spin != 0)
        return QStringLiteral("%1 is closed shell only: a run with unpaired electrons is refused.")
            .arg(m->label);
    sort(m->charge, charge != 0, QStringLiteral("the charge"));
    sort(m->spin, spin != 0, QStringLiteral("the unpaired electrons"));
    if (!ignored.isEmpty())
        return QStringLiteral("%1 ignores %2: the result is that of the neutral closed-shell system.")
            .arg(m->label, ignored.join(QStringLiteral(" and ")));
    if (!unclear.isEmpty())
        return QStringLiteral("%1 may ignore %2 (not settled in curcuma).")
            .arg(m->label, unclear.join(QStringLiteral(" and ")));
    return QString();
}

/// Does @p method write a wavefunction state file (wf_save) that qurcuma can show? Claude Generated 2026.
inline bool writesWavefunction(const QString& method)
{
    const MethodInfo* m = find(method);
    return m && m->orbitals;
}

/// Basis sets of curcuma's native QM (qm_engine.h PARAM basis, built in from the Basis Set Exchange),
/// in the order of the panel's combo. Claude Generated 2026.
inline const QStringList& basisSets()
{
    static const QStringList names = {
        "def2-SV(P)", "def2-SVP", "def2-SVPD", "def2-TZVP", "def2-TZVPP", "def2-TZVPD", "def2-TZVPPD",
        "def2-mTZVP", "def2-mTZVPP", "def2-QZVP", "def2-QZVPP", "def2-QZVPD", "def2-QZVPPD", "MINIX",
    };
    return names;
}

/// curcuma's default basis (qm_engine.h, PARAM basis).
inline QString defaultBasis() { return QStringLiteral("def2-SVP"); }

/**
 * @brief Rough number of spherical basis functions of @p basis for atoms with @p atomicNumbers.
 *
 * Only for the size warning before a native QM single point: per-element counts of the def2 families
 * for H, Li-Ne, Na-Ar and heavier (def2-ECP) atoms, rounded (e.g. def2-SVP: H 5, C 14; def2-TZVP:
 * H 6, C 31; def2-QZVP: H 30, C 57). Not curcuma's count. Claude Generated 2026.
 */
inline int estimatedBasisFunctions(const QString& basis, const QVector<int>& atomicNumbers)
{
    struct Row { const char* name; int h, second, third, heavy; };
    static const Row rows[] = {
        { "minix", 2, 9, 13, 18 },        { "def2-sv(p)", 2, 14, 18, 30 },   { "def2-svp", 5, 14, 18, 30 },
        { "def2-svpd", 7, 18, 22, 35 },   { "def2-tzvp", 6, 31, 37, 50 },    { "def2-tzvpp", 14, 31, 37, 55 },
        { "def2-tzvpd", 9, 36, 42, 58 },  { "def2-tzvppd", 17, 36, 42, 62 }, { "def2-mtzvp", 6, 26, 32, 45 },
        { "def2-mtzvpp", 14, 26, 32, 50 }, { "def2-qzvp", 30, 57, 70, 90 },  { "def2-qzvpp", 30, 57, 70, 90 },
        { "def2-qzvpd", 33, 62, 75, 95 }, { "def2-qzvppd", 33, 62, 75, 95 },
    };
    const QString key = basis.toLower();
    const Row* row = &rows[2];
    for (const Row& r : rows)
        if (key == QLatin1String(r.name))
            row = &r;
    int n = 0;
    for (int z : atomicNumbers)
        n += z <= 2 ? row->h : z <= 10 ? row->second : z <= 18 ? row->third : row->heavy;
    return n;
}

/// Is @p method one of curcuma's native ab-initio QM methods (an SCF with gradient per step)? Claude Generated 2026.
inline bool isAbInitio(const QString& method)
{
    const MethodInfo* m = find(method);
    return m && m->abInitio;
}

/**
 * @brief Threads for one in-process calculation (curcuma "threads").
 *
 * @p setting > 0 is taken as given (at most max(@p cores, @p logicalCores)). 0 = Auto, from MD step timings on a 16-core /
 * 32-thread machine (docs/WP-compute-unification.md section 8):
 * - native ab-initio QM: every core @p cores (physical cores, autoCores; caffeine B3LYP/def2-SVP 14.3 s
 *   per step on 8 threads, 7.6 s on 16, 7.5 s on 32; water HF-3c 3.4 ms on 1, 1.4 ms on 16, 21.5 ms on 32);
 * - GFN1/GFN2: 1 thread below 50 atoms, 4 below 150, else 8 (caffeine 6.4 ms on any count; complex,
 *   231 atoms: 667 ms on 1, 232 on 4, 185 on 8, 208 on 16);
 * - force fields and the rest: 1 thread below 200 atoms, 4 below 1000, else 8 (caffeine GFN-FF 0.19 ms
 *   on 1, 0.17 on 4; polymer, 1410 atoms: 52 ms on 1, 20 on 8, 23 on 16; 32 threads were ten times
 *   slower than 1 on 231 atoms).
 * Below those sizes more threads buy nothing (an interactive MD is paced to the frame rate anyway) and
 * keep cores busy. @p atoms may be 0 when unknown (the smallest band then). Claude Generated 2026.
 */
inline int resolvedThreads(int setting, const QString& method, int atoms, int cores, int logicalCores = 0)
{
    cores = qMax(1, cores);
    if (setting > 0)
        return qMin(setting, qMax(cores, logicalCores));
    if (isAbInitio(method))
        return cores;
    const QString k = method.toLower();
    const bool tightBinding = k == QLatin1String("gfn2") || k == QLatin1String("gfn1") || k.contains(QLatin1String("gfn2"))
                              || k.contains(QLatin1String("gfn1")) || k == QLatin1String("ipea1");
    const int want = tightBinding ? (atoms < 50 ? 1 : atoms < 150 ? 4 : 8)
                                  : (atoms < 200 ? 1 : atoms < 1000 ? 4 : 8);
    return qMin(want, cores);
}

/**
 * @brief Cores Auto may use: the physical cores where the OS says SMT is on (Linux
 * /sys/devices/system/cpu/smt/active), else @p logical. Measured: on 16 cores / 32 hardware threads
 * every count up to 16 helped and 32 hurt (water HF-3c MD step 1.4 ms on 16, 21.5 ms on 32; GFN-FF
 * on 231 atoms ten times slower on 32). Claude Generated 2026.
 */
inline int autoCores(int logical)
{
    logical = qMax(1, logical);
#ifdef Q_OS_LINUX
    QFile smt(QStringLiteral("/sys/devices/system/cpu/smt/active"));
    if (smt.open(QIODevice::ReadOnly) && smt.readAll().trimmed() == "1" && logical >= 2)
        return logical / 2;
#endif
    return logical;
}

/// resolvedThreads for this machine: Auto within autoCores(), a set value up to the logical count.
inline int resolvedThreadsHere(int setting, const QString& method, int atoms)
{
    const int logical = qMax(1, QThread::idealThreadCount());
    return resolvedThreads(setting, method, atoms, autoCores(logical), logical);
}

/// The Auto rule of resolvedThreads in words, for the tooltip. Claude Generated 2026.
inline QString autoThreadsRule()
{
    return QStringLiteral("ab-initio methods (HF, DFT) use every physical core; GFN1/GFN2 1 thread below 50 atoms, "
                          "4 below 150, else 8; force fields 1 thread below 200 atoms, 4 below 1000, else 8 "
                          "(at most the cores of the computer). More threads do not speed up small molecules.");
}

/**
 * @brief The note under the method for a native QM method: basis size and what one step costs.
 *
 * Bands from timings on this development machine (docs/WP-compute-unification.md section 8, CPU),
 * as orders of magnitude only. Claude Generated 2026.
 */
inline QString qmCostNote(SimulationConfig::Mode task, const QString& basis, int nbf, int threads)
{
    const bool sp = task == SimulationConfig::Mode::SinglePoint;
    const QString step = task == SimulationConfig::Mode::MolecularDynamics ? QStringLiteral("Every MD step is")
                       : task == SimulationConfig::Mode::GeometryOptimization ? QStringLiteral("Every optimisation step is")
                       : QStringLiteral("This is");
    // Anchors (16 threads, CPU, MD step incl. gradient): water ~25 functions a few ms; caffeine HF-3c ~146
    // functions 0.5 s, B3LYP/def2-SVP ~246 functions 7.6 s (8 threads: 14 s); B3LYP/def2-TZVP ~494 functions
    // 61 s for the single point alone. The cost grows with about the third to fourth power of the size.
    QString cost;
    if (nbf <= 60)
        cost = QStringLiteral("well under a second per step.");
    else if (nbf <= 160)
        cost = QStringLiteral("about a second per step on 16 threads.");
    else if (nbf <= 350)
        cost = QStringLiteral("several seconds per step on 16 threads (hybrid DFT: tens of seconds on few threads).");
    else if (nbf <= 1000)
        cost = QStringLiteral("a minute or more per step.");
    else
        cost = QStringLiteral("many minutes per step; not practical for MD.");
    if (sp)
        cost.replace(QStringLiteral(" per step"), QString());
    QString text = QStringLiteral("About %1 basis functions (%2), %3 thread(s). %4 one SCF%5: %6")
                       .arg(nbf).arg(basis).arg(threads).arg(step, sp ? QString() : QStringLiteral(" with gradient"), cost);
    text += sp ? QStringLiteral(" Stop only drops the result.")
               : QStringLiteral(" Stop takes effect after the current step.");
    return text;
}

/// Why curcuma cannot run @p method for @p task with this charge and spin, or empty. Checked
/// before the start so the panel says it at once instead of curcuma failing after the set-up.
/// Claude Generated 2026.
inline QString refusal(const QString& method, SimulationConfig::Mode task, int spin)
{
    const MethodInfo* m = find(method);
    if (!m)
        return QString();
    if (!suits(*m, task))
        return QStringLiteral("%1 cannot run this task (%2).")
            .arg(m->label, m->gradient ? QStringLiteral("not offered for it") : QStringLiteral("no analytic gradient"));
    if (m->spin == Honoured::Refused && spin != 0)
        return QStringLiteral("%1 is closed shell only: curcuma has no open-shell (UKS) form of it. "
                              "Set the unpaired electrons to 0 or use B3LYP, PBE or HF.").arg(m->label);
    return QString();
}

/// One geometry optimiser (curcuma opt.optimizer).
struct SolverInfo {
    QString key;     ///< value of SimulationConfig::optimizer
    QString label;
    bool offered;    ///< false: known but kept out of the panel
};

/// curcuma's optimisers (OptimizerFactory, optimizer_factory.cpp). ANCOpt comes first and is the
/// default: better suited to interactive optimisation (operator decision). RFO is not offered: it
/// ends with signal 11 on GFN-FF and GFN2 (WP section 2). A stored "auto" or "native_rfo" falls
/// back to ANCOpt.
inline const QVector<SolverInfo>& solvers()
{
    static const QVector<SolverInfo> rows = {
        { "ancopt", "ANCOpt", true },
        { "lbfgspp", "L-BFGS++", true },
        { "native_lbfgs", "L-BFGS (native)", true },
        { "native_diis", "DIIS", true },
        { "native_rfo", "RFO", false },
    };
    return rows;
}

inline QStringList offeredSolvers()
{
    QStringList keys;
    for (const SolverInfo& s : solvers())
        if (s.offered)
            keys << s.key;
    return keys;
}

/// curcuma verbs for the free-text command line of the Calculation toolbar: the keys of
/// CAPABILITY_REGISTRY in external/curcuma/src/main.cpp (443df79f), written with one leading
/// dash (curcuma strips every leading dash). Not readable at run time: the registry lives in
/// curcuma's main.cpp, not in the library.
inline QStringList curcumaVerbs()
{
    static const QStringList verbs = {
        "sp", "opt", "md", "casino", "hessian", "confsearch", "confscan", "confstat", "confgen",
        "rmsd", "compare", "rmsdtraj", "dock", "interaction", "analysis", "traj", "trajprops",
        "hbonds", "nci", "led", "hmap", "gyration", "dipole", "distance", "angle", "bond",
        "torsion", "center", "centroid", "reorder", "split", "block", "stride", "ionize",
        "polymerbuild", "nebprep", "nebmd", "activelearn", "qmdfffit", "orca",
    };
    QStringList out;
    for (const QString& v : verbs)
        out << QStringLiteral("-") + v;
    return out;
}

} // namespace methodcatalog
