// test_recipes.cpp - Claude Generated 2026 (UX stage 6 S1/S2)
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Simulation settings as JSON (src/lesson.*) and recipes (src/recipe.h):
//  - simConfigToJson/simConfigFromJson round trip with every field moved away from
//    its default, so a field written but not read (or the reverse) shows up here;
//  - the lesson's optional panel list;
//  - recipes: a recipe never changes method, charge, spin or the working
//    preferences, and a built-in switches off every feature it does not use;
//  - the All parameters tab's condition grammar and the per-run parameter log;
//  - the Calculation panel's task in JSON ("sp"/"mc", old files) and the method/solver
//    catalogue (methodcatalog.h): which method is offered for which task, the charge/spin
//    warning, RFO kept out, the curcuma verbs of the toolbar (Claude Generated 2026).

#include <QJsonArray>
#include <QJsonObject>

#include <iostream>
#include <string>

#include "lesson.h"
#include "methodcatalog.h"
#include "recipe.h"
#include "simparameters.h"
#include "runlog.h"

#include <QTemporaryDir>

namespace {

int g_failures = 0;

void check(bool condition, const std::string& what)
{
    std::cout << (condition ? "  PASS  " : "  FAIL  ") << what << std::endl;
    if (!condition)
        ++g_failures;
}

// A configuration with every field away from its default.
SimulationConfig oddConfig()
{
    SimulationConfig c;
    c.mode = SimulationConfig::Mode::GeometryOptimization;
    c.method = QStringLiteral("gfn2");
    c.optimizer = QStringLiteral("ancopt");
    c.charge = -2;
    c.spin = 1;
    c.temperature = 412.5;
    c.timestep = 0.5;
    c.steps = 777;
    c.convergence = 3e-5;
    c.optKeepParameters = false;
    c.freezeMode = QStringLiteral("selection");   // Claude Generated (Dec 2026)
    c.freezeSelection = QStringLiteral("1:3,7");
    c.holdBonds = QStringLiteral("8-11,1-2");
    c.holdBondForce = 37.5;
    c.writeTrajectory = true;
    c.fpsLimit = 12;
    c.performanceAnalysis = true;
    c.performanceInterval = 42;
    c.gpu = QStringLiteral("auto");
    c.rattleMode = 2;
    c.rattle12 = false;
    c.rattle13 = true;
    c.rattleTol12 = 2e-4;
    c.rattleTol13 = 3e-3;
    c.rattleMaxIter = 55;
    c.topologyMode = QStringLiteral("react");
    c.hmass = 3.0;
    c.thermostat = QStringLiteral("nosehover");
    c.thermostatCoupling = 25.0;
    c.andersenProbability = 0.01;
    c.noseChainLength = 5;
    c.rmsdMtd = true;
    c.rmsdMtdK = 0.02;
    c.rmsdMtdAlpha = 7.0;
    c.rmsdMtdAtoms = QStringLiteral("1-10");
    c.rmsdMtdRefFile = QStringLiteral("ref.xyz");
    c.rmsdMtdMaxGaussians = 99;
    c.rmsdMtdMaxHeight = 4;
    c.rmsdMtdDepositStride = 15.0;
    c.rmsdMtdRdep = 0.4;
    c.rmsdMtdWtmtd = true;
    c.rmsdMtdDt = 1500.0;
    c.rmsdMtdFreezeInherited = true;
    c.wallEnabled = true;
    c.wallType = 2;
    c.wallPotential = 1;  // logfermi
    c.wallXmin = -1.0; c.wallXmax = 2.0;
    c.wallYmin = -3.0; c.wallYmax = 4.0;
    c.wallZmin = -5.0; c.wallZmax = 6.0;
    c.wallRadius = 9.0;
    c.wallTemp = 500.0;
    c.wallBeta = 3.0;
    c.tempRamp = true;
    c.tempSchedule = QStringLiteral("600:steps:100;300:reach:5");
    c.tempRegions.push_back({ QStringLiteral("1:3"), 450.0, QStringLiteral("500:steps:10") });
    c.mdExtraParams.insert(QStringLiteral("seed"), 42);
    c.mdExtraParams.insert(QStringLiteral("remove_com_mode"), 3);
    return c;
}

} // namespace

int main()
{
    std::cout << "Simulation JSON and recipe test" << std::endl;
    std::cout << "===============================" << std::endl;

    // --- SimulationConfig JSON round trip -------------------------------------------
    const SimulationConfig odd = oddConfig();
    const QJsonObject oddJson = simConfigToJson(odd);
    check(simConfigToJson(simConfigFromJson(oddJson)) == oddJson,
        "every SimulationConfig field survives JSON and back");
    const SimulationConfig back = simConfigFromJson(oddJson);
    check(back.charge == -2 && back.spin == 1, "charge and unpaired electrons are stored");
    check(back.rmsdMtdDepositStride == 15.0 && back.rmsdMtdRdep == 0.4,
        "the strided RMSD-MTD parameters are stored");
    check(back.mdExtraParams == odd.mdExtraParams, "the All parameters values are stored");
    check(!oddJson.contains(QStringLiteral("rmsdMtdEconv")),
        "the legacy RMSD-MTD convergence threshold is not written");
    const SimulationConfig defaults;
    check(simConfigToJson(simConfigFromJson(QJsonObject())) == simConfigToJson(defaults),
        "missing keys fall back to the defaults");

    // --- Lesson panels -------------------------------------------------------------
    Lesson lesson;
    lesson.meta.title = QStringLiteral("Panels");
    LessonStructure s;
    s.name = QStringLiteral("water");
    s.xyz = QStringLiteral("1\n\nO 0 0 0\n");
    lesson.structures.push_back(s);
    lesson.panels = { QStringLiteral("ProjectDock"), QStringLiteral("SimulationDock") };
    QString error;
    const Lesson lessonBack = lessonFromJson(lessonToJson(lesson, true), &error);
    check(error.isEmpty() && lessonBack.panels == lesson.panels, "a lesson keeps its open panels");
    lesson.panels.clear();
    const QJsonObject noPanels = lessonToJson(lesson, true);
    check(!noPanels.contains(QStringLiteral("layout")) && lessonFromJson(noPanels).panels.isEmpty(),
        "a lesson without panels writes no layout and reads back none");

    // --- Recipes -------------------------------------------------------------------
    const QJsonObject protocol = recipes::protocolOf(odd);
    bool noKept = true;
    for (const QString& key : recipes::keptKeys())
        noKept = noKept && !protocol.contains(key);
    check(noKept, "a recipe's protocol holds none of the kept keys");

    // A stored recipe that (wrongly) carries kept keys must still not change them.
    SimulationRecipe sneaky{ QStringLiteral("Sneaky"), QString(), recipes::protocolOf(defaults) };
    sneaky.protocol.insert(QStringLiteral("method"), QStringLiteral("uff"));
    sneaky.protocol.insert(QStringLiteral("charge"), 0);
    sneaky.protocol.insert(QStringLiteral("writeTrajectory"), false);
    const SimulationConfig kept = recipes::apply(odd, sneaky);
    check(kept.method == odd.method && kept.charge == odd.charge && kept.spin == odd.spin
            && kept.topologyMode == odd.topologyMode && kept.gpu == odd.gpu
            && kept.fpsLimit == odd.fpsLimit && kept.writeTrajectory == odd.writeTrajectory
            && kept.optKeepParameters == odd.optKeepParameters
            && kept.freezeSelection == odd.freezeSelection && kept.holdBonds == odd.holdBonds,
        "applying a recipe keeps method, charge, spin, topology, GPU, working preferences and the held atom numbers");
    // Claude Generated (Dec 2026) - a file written before held bonds existed reads as none held
    QJsonObject oldFile = simConfigToJson(odd);
    oldFile.remove(QStringLiteral("holdBonds"));
    oldFile.remove(QStringLiteral("holdBondForce"));
    const SimulationConfig fromOld = simConfigFromJson(oldFile);
    check(fromOld.holdBonds.isEmpty() && fromOld.holdBondForce == 10.0 && fromOld.freezeSelection == odd.freezeSelection,
        "an older file without holdBonds: no held bond, default spring, held atoms kept");

    const QVector<SimulationRecipe> builtIns = recipes::builtIn();
    auto find = [&builtIns](const QString& name) {
        for (const SimulationRecipe& r : builtIns)
            if (r.name == name)
                return r;
        return SimulationRecipe{};
    };
    const SimulationConfig md = recipes::apply(odd, find(QStringLiteral("MD 300 K")));
    check(md.mode == SimulationConfig::Mode::MolecularDynamics && md.temperature == 300.0
            && md.steps == 10000 && md.timestep == 1.0 && md.thermostat == QStringLiteral("csvr"),
        "MD 300 K sets the MD protocol");
    check(!md.tempRamp && md.tempRegions.isEmpty() && md.rattleMode == 0 && !md.rmsdMtd && !md.wallEnabled,
        "MD 300 K switches off ramp, regions, RATTLE, RMSD-MTD and walls left over from before");
    check(md.mdExtraParams.isEmpty(), "a built-in recipe also clears the All parameters values");
    const SimulationConfig relax = recipes::apply(odd, find(QStringLiteral("Quick relax")));
    check(relax.mode == SimulationConfig::Mode::GeometryOptimization && relax.convergence == 1e-3
            && relax.steps == 1000,
        "Quick relax uses curcuma's loose preset (1e-3 Eh/Bohr, 1000 iterations)");
    const SimulationConfig heat = recipes::apply(defaults, find(QStringLiteral("Heat up")));
    check(heat.tempRamp && heat.temperature == 50.0
            && heat.tempSchedule == QStringLiteral("300:steps:10000;300:reach:10"),
        "Heat up starts at 50 K and ramps to 300 K");
    const SimulationConfig confined = recipes::apply(defaults, find(QStringLiteral("Confined")));
    check(confined.wallEnabled && confined.wallType == 1 && confined.wallRadius == 0.0,
        "Confined adds an automatically sized spherical wall");

    bool distinctNames = true;
    for (int i = 0; i < builtIns.size(); ++i)
        for (int j = i + 1; j < builtIns.size(); ++j)
            distinctNames = distinctNames && builtIns[i].name.compare(builtIns[j].name, Qt::CaseInsensitive) != 0;
    check(builtIns.size() == 4 && distinctNames, "four built-in recipes with distinct names");
    check(recipes::isBuiltInName(QStringLiteral("quick RELAX")) && !recipes::isBuiltInName(QStringLiteral("Sneaky")),
        "built-in recipe names are recognised case-insensitively");

    const SimulationRecipe mine{ QStringLiteral("Mine"), QStringLiteral("d"), protocol };
    const SimulationRecipe mineBack = recipes::fromJson(recipes::toJson(mine));
    check(mineBack.name == mine.name && mineBack.description == mine.description
            && mineBack.protocol == mine.protocol,
        "a user recipe survives JSON and back");

    // --- All parameters tab: curcuma's relevantWhen grammar and value comparison ---
    QJsonObject values;
    values.insert(QStringLiteral("wall_type"), QStringLiteral("rect"));
    values.insert(QStringLiteral("rmsd_mtd"), false);
    values.insert(QStringLiteral("temp_ramp"), true);
    values.insert(QStringLiteral("rmsd_mtd_alpha"), 10.0);
    check(simparams::conditionHolds(QString(), values), "an empty condition holds");
    check(simparams::conditionHolds(QStringLiteral("wall_type=rect"), values)
            && !simparams::conditionHolds(QStringLiteral("wall_type=spheric"), values),
        "key=value compares the text of the value");
    check(simparams::conditionHolds(QStringLiteral("wall_type!=none"), values)
            && !simparams::conditionHolds(QStringLiteral("wall_type!=rect"), values),
        "key!=value is the negation");
    check(simparams::conditionHolds(QStringLiteral("temp_ramp"), values)
            && !simparams::conditionHolds(QStringLiteral("rmsd_mtd"), values)
            && !simparams::conditionHolds(QStringLiteral("wtmtd"), values),
        "a bare key holds when the switch is on, a missing key counts as off");
    check(simparams::conditionHolds(QStringLiteral("rmsd_mtd_alpha=10"), values),
        "numbers compare in their shortest form (10.0 is 10)");
    check(simparams::sameValue(QJsonValue(1), QJsonValue(1.0))
            && !simparams::sameValue(QJsonValue(1), QJsonValue(QStringLiteral("1")))
            && simparams::sameValue(QJsonValue(298.15), QJsonValue(298.15)),
        "values compare as numbers when both are numbers, strictly otherwise");

    // --- Run log (S4) ------------------------------------------------------------------
    auto change = [](const char* name, const QJsonValue& value, const QJsonValue& def, const char* source) {
        QJsonObject c;
        c["name"] = QString::fromLatin1(name);
        c["value"] = value;
        c["default"] = def;
        c["source"] = QString::fromLatin1(source);
        return c;
    };
    QJsonObject run1{ { "mode", "md" }, { "method", "gfnff" }, { "atoms", 3 },
        { "changed", QJsonArray{ change("temperature", 300.0, 298.15, "simulation"),
                                 change("dump_frequency", 1, 50, "qurcuma") } } };
    QJsonObject run2{ { "mode", "md" }, { "method", "gfnff" }, { "atoms", 3 },
        { "changed", QJsonArray{ change("temperature", 350.0, 298.15, "simulation"),
                                 change("seed", 7, -1, "all-parameters"),
                                 change("dump_frequency", 1, 50, "qurcuma") } } };
    QJsonObject run3{ { "mode", "opt" }, { "method", "gfn2" }, { "optimizer", "auto" }, { "atoms", 3 },
        { "changed", QJsonArray{ change("gradient_threshold", 1e-6, 5e-4, "simulation") } } };

    QTemporaryDir tmp;
    const QString logPath = tmp.filePath(QStringLiteral("sub/run-parameters.jsonl"));
    check(runlog::append(logPath, run1) && runlog::append(logPath, run2) && runlog::append(logPath, run3),
        "records are appended (the directory is created)");
    const QVector<QJsonObject> logged = runlog::readAll(logPath);
    check(logged.size() == 3 && logged[1] == run2, "records read back in order, unchanged");

    const QVector<runlog::Count> counts = runlog::tally(logged);
    auto countOf = [&counts](const QString& mode, const QString& name) {
        for (const runlog::Count& c : counts)
            if (c.mode == mode && c.name == name)
                return c;
        return runlog::Count{};
    };
    const runlog::Count t = countOf(QStringLiteral("md"), QStringLiteral("temperature"));
    const runlog::Count seed = countOf(QStringLiteral("md"), QStringLiteral("seed"));
    const runlog::Count grad = countOf(QStringLiteral("opt"), QStringLiteral("gradient_threshold"));
    check(t.changed == 2 && t.runs == 2 && seed.changed == 1 && seed.runs == 2
            && seed.source == QStringLiteral("all-parameters") && grad.changed == 1 && grad.runs == 1,
        "the tally counts changed runs per mode and keeps the source");
    check(!counts.isEmpty() && double(counts.first().changed) / counts.first().runs == 1.0
            && double(counts.last().changed) / counts.last().runs <= 0.5 + 1e-12,
        "the tally lists the most frequently changed parameters first");
    const QString text = runlog::summary(run2);
    check(text.contains(QStringLiteral("MD run (gfnff, 3 atoms): 3 parameter(s)"))
            && text.contains(QStringLiteral("seed = 7 (default -1) [All parameters]"))
            && text.contains(QStringLiteral("dump_frequency = 1 (default 50) [fixed by qurcuma]")),
        "the Output summary names value, default and source");

    // --- Task in JSON (WP compute unification U1) ----------------------------------
    {
        SimulationConfig sp;
        sp.mode = SimulationConfig::Mode::SinglePoint;
        sp.method = QStringLiteral("gfn2");
        const QJsonObject spJson = simConfigToJson(sp);
        check(spJson.value(QStringLiteral("mode")).toString() == QStringLiteral("sp"),
            "a single point is stored as mode \"sp\"");
        const SimulationConfig spBack = simConfigFromJson(spJson);
        check(spBack.mode == SimulationConfig::Mode::SinglePoint
                && simConfigToJson(spBack) == spJson, "and reads back unchanged");
        SimulationConfig mc;
        mc.mode = SimulationConfig::Mode::MonteCarlo;
        check(simConfigFromJson(simConfigToJson(mc)).mode == SimulationConfig::Mode::MonteCarlo,
            "Monte Carlo round-trips as \"mc\"");
        QJsonObject old = simConfigToJson(SimulationConfig());
        old.insert(QStringLiteral("mode"), QStringLiteral("opt"));
        const SimulationConfig oldBack = simConfigFromJson(old);
        check(oldBack.mode == SimulationConfig::Mode::GeometryOptimization,
            "a lesson from before the task key reads as before (opt)");
        old.insert(QStringLiteral("mode"), QStringLiteral("something-new"));
        check(simConfigFromJson(old).mode == SimulationConfig::Mode::MolecularDynamics,
            "an unknown mode reads as MD");
        // A recipe sets the task (its protocol carries mode), but keeps the method.
        const SimulationConfig relaxed = recipes::apply(sp, recipes::builtIn().first());
        check(relaxed.mode == SimulationConfig::Mode::GeometryOptimization && relaxed.method == QStringLiteral("gfn2"),
            "a recipe turns a single point into its own task and keeps the method");
    }

    // --- Method and solver catalogue (U0, U2) ---------------------------------------
    {
        using M = SimulationConfig::Mode;
        const auto all = [](const QString&) { return true; };
        const auto plain = [](const QString& k) {  // this build: no TBLite/xtb/ORCA
            return !k.startsWith(QStringLiteral("xtb-")) && !k.startsWith(QStringLiteral("tblite-"))
                && k != QStringLiteral("ipea1") && (k == QStringLiteral("hf-3c") || !k.endsWith(QStringLiteral("-3c")));
        };
        const QStringList md = methodcatalog::offered(M::MolecularDynamics, plain);
        check(md.mid(0, 4) == QStringList({ "gfnff", "uff", "gfn2", "gfn1" }),
            "MD offers the four former methods first, in their old order");
        check(md.contains(QStringLiteral("pm3")) && !md.contains(QStringLiteral("eht")),
            "MD offers NDDO but not EHT (no gradient)");
        check(methodcatalog::offered(M::SinglePoint, plain).contains(QStringLiteral("eht")),
            "a single point offers EHT");
        check(!methodcatalog::offered(M::MolecularDynamics, all).contains(QStringLiteral("r2scan-3c"))
                && methodcatalog::offered(M::GeometryOptimization, all).contains(QStringLiteral("r2scan-3c")),
            "an ORCA method is offered for optimisation, not for MD");
        check(!md.contains(QStringLiteral("xtb-gfn2")), "methods not compiled in are left out");
        for (const char* hidden : { "cg", "deltaml", "d3" })
            check(!methodcatalog::offered(M::SinglePoint, all).contains(QLatin1String(hidden)),
                std::string("never offered: ") + hidden);
        check(methodcatalog::chargeSpinWarning(QStringLiteral("gfn2"), 1, 1).isEmpty()
                && methodcatalog::chargeSpinWarning(QStringLiteral("pm3"), 0, 0).isEmpty(),
            "no warning for GFN2 or for a neutral singlet");
        check(methodcatalog::chargeSpinWarning(QStringLiteral("pm3"), 1, 0).contains(QStringLiteral("ignores the charge")),
            "PM3 with a charge: ignored");
        check(methodcatalog::chargeSpinWarning(QStringLiteral("gfnff"), 1, 0).contains(QStringLiteral("may ignore")),
            "GFN-FF with a charge: may be ignored");
        // Calculation panel redesign: a field is hidden only where curcuma ignores the value for sure.
        check(methodcatalog::usesCharge(QStringLiteral("gfn2")) && methodcatalog::usesSpin(QStringLiteral("gfn2")),
              "GFN2 shows charge and unpaired electrons");
        check(methodcatalog::usesCharge(QStringLiteral("gfnff")) && !methodcatalog::usesSpin(QStringLiteral("gfnff")),
              "GFN-FF shows the charge (unclear) but not the unpaired electrons");
        check(!methodcatalog::usesCharge(QStringLiteral("pm3")) && !methodcatalog::usesSpin(QStringLiteral("pm3")),
              "PM3 hides both fields");
        check(methodcatalog::usesCharge(QStringLiteral("unknown-method")) && methodcatalog::usesSpin(QStringLiteral("unknown-method")),
              "an unknown method shows both fields");
        check(!methodcatalog::offeredSolvers().contains(QStringLiteral("native_rfo"))
                && methodcatalog::offeredSolvers().first() == QStringLiteral("ancopt")
                && SimulationConfig().optimizer == QStringLiteral("ancopt"),
            "RFO is not offered; ANCOpt comes first and is the default");
        // Claude Generated 2026 - native ab-initio QM: single point only, with orbitals and a basis.
        const QStringList sp = methodcatalog::offered(M::SinglePoint, plain);
        check(sp.contains(QStringLiteral("hf")) && sp.contains(QStringLiteral("b3lyp")) && sp.contains(QStringLiteral("scan-d4")),
            "a single point offers HF and the DFT functionals");
        // Claude Generated 2026 - since Dec 2026 every native QM method (all have an analytic gradient in
        // curcuma) is offered for MD and optimisation too; Monte Carlo (an SCF per move) does not get them.
        for (const char* qm : { "hf", "hf-3c", "lda", "pbe", "pbe-d4", "b3lyp", "b3lyp-d4", "tpss", "tpss-d4", "scan", "scan-d4" }) {
            check(md.contains(QLatin1String(qm)) && methodcatalog::offered(M::GeometryOptimization, plain).contains(QLatin1String(qm))
                    && !methodcatalog::offered(M::MonteCarlo, all).contains(QLatin1String(qm)) && methodcatalog::isAbInitio(QLatin1String(qm)),
                std::string("native QM offered for MD and optimisation, not MC: ") + qm);
        }
        check(methodcatalog::find(QStringLiteral("hf-3c"))->gradient, "HF-3c has a gradient (D3, gCP and SRB included)");
        check(!methodcatalog::isAbInitio(QStringLiteral("gfn2")) && !methodcatalog::isAbInitio(QStringLiteral("gfnff")),
            "GFN methods are not native ab-initio QM");
        check(methodcatalog::refusal(QStringLiteral("tpss"), M::MolecularDynamics, 1).contains(QStringLiteral("closed shell only"))
                && methodcatalog::refusal(QStringLiteral("scan-d4"), M::GeometryOptimization, 2).contains(QStringLiteral("closed shell only"))
                && methodcatalog::refusal(QStringLiteral("tpss"), M::MolecularDynamics, 0).isEmpty()
                && methodcatalog::refusal(QStringLiteral("b3lyp"), M::MolecularDynamics, 1).isEmpty()
                && methodcatalog::refusal(QStringLiteral("hf-3c"), M::GeometryOptimization, 1).isEmpty(),
            "refusal: a meta-GGA with unpaired electrons, nothing else");
        check(methodcatalog::refusal(QStringLiteral("eht"), M::MolecularDynamics, 0).contains(QStringLiteral("no analytic gradient"))
                && methodcatalog::refusal(QStringLiteral("eht"), M::SinglePoint, 0).isEmpty(),
            "refusal: EHT in MD (no gradient), not in a single point");
        check(methodcatalog::qmCostNote(M::MolecularDynamics, QStringLiteral("def2-SVP"), 246, 16).contains(QStringLiteral("246"))
                && methodcatalog::qmCostNote(M::MolecularDynamics, QStringLiteral("def2-SVP"), 246, 16).contains(QStringLiteral("after the current step"))
                && methodcatalog::qmCostNote(M::SinglePoint, QStringLiteral("MINIX"), 20, 1).contains(QStringLiteral("drops the result")),
            "QM cost note names the basis size and when Stop acts");
        check(methodcatalog::writesWavefunction(QStringLiteral("b3lyp-d4")) && methodcatalog::writesWavefunction(QStringLiteral("hf-3c"))
                && methodcatalog::writesWavefunction(QStringLiteral("gfn2")) && !methodcatalog::writesWavefunction(QStringLiteral("pm3")),
            "orbitals: GFN1/GFN2 and the native QM methods, not NDDO");
        check(methodcatalog::find(QStringLiteral("hf"))->basis && !methodcatalog::find(QStringLiteral("hf-3c"))->basis,
            "HF takes a basis set, HF-3c has its own");
        check(methodcatalog::usesSpin(QStringLiteral("tpss"))
                && methodcatalog::chargeSpinWarning(QStringLiteral("tpss"), 0, 1).contains(QStringLiteral("closed shell only"))
                && methodcatalog::chargeSpinWarning(QStringLiteral("b3lyp"), 1, 1).isEmpty(),
            "TPSS with unpaired electrons: refused (field shown, warning); B3LYP takes them");
        check(methodcatalog::basisSets().contains(methodcatalog::defaultBasis()) && SimulationConfig().basis == methodcatalog::defaultBasis(),
            "the default basis is curcuma's def2-SVP and in the list");
        check(methodcatalog::estimatedBasisFunctions(QStringLiteral("def2-SVP"), { 8, 1, 1 }) == 24
                && methodcatalog::estimatedBasisFunctions(QStringLiteral("def2-TZVP"), { 8, 1, 1 }) == 43,
            "basis size estimate for water: def2-SVP 24, def2-TZVP 43 (curcuma's counts)");
        {
            SimulationConfig c;
            c.mode = M::SinglePoint;
            c.method = QStringLiteral("b3lyp");
            c.basis = QStringLiteral("def2-TZVP");
            const SimulationConfig back = simConfigFromJson(simConfigToJson(c));
            check(back.basis == QStringLiteral("def2-TZVP") && back.method == QStringLiteral("b3lyp"),
                "basis survives the JSON round trip");
            check(simConfigFromJson(QJsonObject()).basis == methodcatalog::defaultBasis(), "an old file without basis reads the default");
        }
        // Claude Generated 2026 - thread setting: JSON round trip, old files, recipes, resolution.
        {
            SimulationConfig c;
            c.mode = M::MolecularDynamics;
            c.method = QStringLiteral("b3lyp");
            c.threads = 6;
            const QJsonObject j = simConfigToJson(c);
            check(j.value(QStringLiteral("threads")).toInt() == 6 && simConfigFromJson(j).threads == 6,
                "threads survive the JSON round trip");
            check(simConfigFromJson(simConfigToJson(simConfigFromJson(j))) .threads == 6
                    && simConfigToJson(simConfigFromJson(j)) == j,
                "threads: a second round trip gives the same JSON");
            check(SimulationConfig().threads == 0 && simConfigFromJson(QJsonObject()).threads == 0,
                "default and an old file without the key: Auto (0)");
            QJsonObject bad = j;
            bad.insert(QStringLiteral("threads"), -3);
            check(simConfigFromJson(bad).threads == 0, "a negative stored value reads as Auto");
            check(!recipes::protocolOf(c).contains(QStringLiteral("threads")), "a recipe does not store the thread count");
            SimulationRecipe r;
            r.protocol = recipes::protocolOf(SimulationConfig());
            r.protocol.insert(QStringLiteral("threads"), 2);
            check(recipes::apply(c, r).threads == 6, "a recipe does not change the thread count");
            check(methodcatalog::resolvedThreads(4, QStringLiteral("gfnff"), 100, 32) == 4
                    && methodcatalog::resolvedThreads(64, QStringLiteral("hf"), 3, 16) == 16
                    && methodcatalog::resolvedThreads(0, QStringLiteral("hf"), 3, 16) == 16
                    && methodcatalog::resolvedThreads(0, QStringLiteral("hf"), 3, 16, 32) == 16
                    && methodcatalog::resolvedThreads(32, QStringLiteral("hf"), 3, 16, 32) == 32
                    && methodcatalog::autoCores(1) == 1 && methodcatalog::resolvedThreadsHere(0, QStringLiteral("hf"), 3) >= 1,
                "threads: a set value (at most the logical cores); Auto gives QM every physical core");
            check(methodcatalog::resolvedThreads(0, QStringLiteral("gfnff"), 24, 32) == 1
                    && methodcatalog::resolvedThreads(0, QStringLiteral("gfnff"), 231, 32) == 4
                    && methodcatalog::resolvedThreads(0, QStringLiteral("gfnff"), 1410, 32) == 8
                    && methodcatalog::resolvedThreads(0, QStringLiteral("gfn2"), 24, 32) == 1
                    && methodcatalog::resolvedThreads(0, QStringLiteral("gfn2"), 66, 32) == 4
                    && methodcatalog::resolvedThreads(0, QStringLiteral("gfn2"), 231, 32) == 8
                    && methodcatalog::resolvedThreads(0, QStringLiteral("gfn2"), 231, 2) == 2
                    && methodcatalog::resolvedThreads(0, QStringLiteral("b3lyp"), 24, 1) == 1,
                "threads Auto: by method and size, at most the cores");
        }
        const QStringList verbs = methodcatalog::curcumaVerbs();
        check(verbs.contains(QStringLiteral("-sp")) && verbs.contains(QStringLiteral("-hessian"))
                && verbs.contains(QStringLiteral("-confsearch")) && !verbs.contains(QStringLiteral("--energy")),
            "the toolbar completer has curcuma's verbs");
    }

    std::cout << std::endl;
    if (g_failures == 0) {
        std::cout << "All checks passed." << std::endl;
        return 0;
    }
    std::cout << g_failures << " check(s) failed." << std::endl;
    return 1;
}
