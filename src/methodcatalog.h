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

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace methodcatalog {

/// Does curcuma use the value the panel passes? "Unclear" = one test said no (GFN-FF with
/// charge +1 gave the neutral energy, WP section 2), not settled in curcuma yet.
enum class Honoured { Yes, No, Unclear };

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
        // Only present when curcuma was built with TBLite / Ulysses / the xtb library.
        { "xtb-gfn2", "GFN2-xTB (xtb library)", true, false, H::Yes, H::Yes, false, QString() },
        { "xtb-gfn1", "GFN1-xTB (xtb library)", true, false, H::Yes, H::Yes, false, QString() },
        { "tblite-gfn2", "GFN2-xTB (TBLite)", true, false, H::Yes, H::Yes, false, QString() },
        { "tblite-gfn1", "GFN1-xTB (TBLite)", true, false, H::Yes, H::Yes, false, QString() },
        { "ipea1", "IPEA1-xTB (TBLite)", true, false, H::Yes, H::Yes, false, QString() },
        // Only when an orca executable is found at run time; not tried from qurcuma.
        { "hf-3c", "HF-3c (ORCA)", true, false, H::Unclear, H::Unclear, true, QString() },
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
        return !m.externalProcess;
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
