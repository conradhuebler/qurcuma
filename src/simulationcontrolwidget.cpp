// simulationcontrolwidget.cpp - Full inline simulation controls
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated - Interactive Simulation Integration (Phase 6)

#include "simulationcontrolwidget.h"

#include "remote/remotelog.h"

#ifdef QURCUMA_REMOTE
#include "remote/remotebackend.h"
#include "dialogs/addcomputerdialog.h"
#include "widgets/themeicon.h"
#include "core/energy_calculators/gpu_plugin.h"
#include <QJsonArray>
#endif

#include "methodcatalog.h"
#include "elementdata.h"  // Claude Generated 2026 - atomic numbers for the QM basis size
#include <QThread>
#include "widgets/collapsiblesection.h"
#include "widgets/temperatureslider.h"

#include <src/core/energy_calculators/gpu_plugin.h>
#include <src/core/energy_calculators/method_factory.h>

#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QToolButton>
#include <QMessageBox>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include "holdset.h"  // Claude Generated (Dec 2026)

#include <cmath>

SimulationControlWidget::SimulationControlWidget(QWidget* parent)
    : QWidget(parent)
{
    // Claude Generated 2026 (WP compute unification U2) - which catalogue methods this build of
    // curcuma can create; asked once (the ORCA rows look for an executable in the PATH).
    for (const methodcatalog::MethodInfo& m : methodcatalog::table()) {
        try {
            if (MethodFactory::isMethodAvailable(m.key.toStdString()))
                m_compiledMethods.insert(m.key);
        } catch (...) {
        }
    }
    setupUI();
}

SimulationControlWidget::~SimulationControlWidget()
{
    teardownBackend();
}

void SimulationControlWidget::setMolecule(
    const QVector<MolAtom>& atoms,
    const QVector<MolBond>& bonds)
{
    // Claude Generated (Dec 2026) - held atoms by number and held bonds belong to the structure they were
    // set on: an edit that changes the atom count drops them (heavy/hydrogens are by element and stay).
    const bool numbered = (m_freezeCombo && m_freezeCombo->currentData().toString() == QLatin1String("selection")
                              && !m_freezeEdit->text().trimmed().isEmpty())
        || !m_holdBonds.trimmed().isEmpty();
    bool dropHold = false;
    if (numbered && !atoms.isEmpty()) {
        if (m_holdAtomCount >= 0) {
            dropHold = atoms.size() != m_holdAtomCount;
        } else {
            SimulationConfig probe;
            probe.freezeMode = m_freezeCombo->currentData().toString();
            probe.freezeSelection = m_freezeEdit->text().trimmed();
            probe.holdBonds = m_holdBonds;
            dropHold = !SimulationWorker::holdRefusal(probe, atoms).isEmpty();
        }
    }
    if (!atoms.isEmpty())
        m_holdAtomCount = int(atoms.size());
    m_atoms = atoms;
    m_bonds = bonds;
    updateQmCostNote();   // Claude Generated 2026 - basis size follows the structure
    if (dropHold) {
        {
            const QSignalBlocker blockCombo(m_freezeCombo), blockEdit(m_freezeEdit);
            if (m_freezeCombo->currentData().toString() == QLatin1String("selection")) {
                m_freezeCombo->setCurrentIndex(m_freezeCombo->findData(QStringLiteral("none")));
                m_freezeEdit->clear();
                m_freezeEdit->setEnabled(false);
            }
        }
        m_holdBonds.clear();
        refreshHoldBondRows();
        emit holdDropped(tr("The structure now has %n atom(s); the held atoms and bond lengths, which "
                            "were set by atom number, were released.", nullptr, int(atoms.size())));
        emit configChanged(buildConfig());
    } else {
        refreshHoldBondRows();   // lengths and the held-atom count follow the structure
    }
}

// Claude Generated 2026 (Calculation panel redesign) - MD: the thermometer and the run length
// stand next to the task (m_mdMain); thermostat, time step, H mass and the optional MD features
// (ramp, regions, RATTLE, RMSD-MTD, walls) are the task's advanced part (m_mdAdvanced).
void SimulationControlWidget::createMdWidgets()
{
    m_mdMain = new QWidget(this);
    auto* mdOuter = new QHBoxLayout(m_mdMain);
    mdOuter->setContentsMargins(0, 0, 0, 0);
    mdOuter->setSpacing(8);

    // Vertical temperature-colored slider, live-adjustable during a run. Claude Generated 2026.
    m_tempSlider = new TemperatureSlider(this);
    m_tempSlider->setRange(1.0, 1000.0);
    m_tempSlider->setValue(298.15);  // curcuma's default temperature
    m_tempSlider->setToolTip(tr("Thermostat target temperature. Editable min/max; the handle stays\n"
                                "live during a run — drag it to change the temperature on the fly\n"
                                "(a drag cancels an active global ramp)."));
    m_tempSlider->setMaximumHeight(190);  // the What row stays compact; the track scales
    auto* tempCol = new QVBoxLayout;
    tempCol->setSpacing(2);
    auto* tempCaption = new QLabel(tr("Temperature"), this);
    tempCaption->setAlignment(Qt::AlignHCenter);
    tempCol->addWidget(tempCaption);
    tempCol->addWidget(m_tempSlider, 1);
    mdOuter->addLayout(tempCol);

    auto* rightCol = new QVBoxLayout;
    rightCol->setContentsMargins(0, 0, 0, 0);
    auto* stepsForm = new QFormLayout;
    stepsForm->setContentsMargins(0, 0, 0, 0);
    m_stepsSpin = new QSpinBox(this);
    m_stepsSpin->setRange(10, 10000000);
    m_stepsSpin->setValue(10000);
    m_stepsSpin->setSuffix(tr(" steps"));
    stepsForm->addRow(tr("Total steps:"), m_stepsSpin);
    rightCol->addLayout(stepsForm);
    m_mdSummary = new QLabel(this);
    rightCol->addWidget(m_mdSummary);
    rightCol->addStretch(1);
    mdOuter->addLayout(rightCol, 1);

    m_mdAdvanced = new QWidget(this);
    auto* advLayout = new QVBoxLayout(m_mdAdvanced);
    advLayout->setContentsMargins(0, 0, 0, 0);
    advLayout->setSpacing(6);
    auto* mdForm = new QFormLayout;
    m_mdForm = mdForm;
    mdForm->setContentsMargins(0, 0, 0, 0);
    advLayout->addLayout(mdForm);

    // Thermostat selection (Claude Generated 2026 - curcuma SimpleMD "Thermostat" PARAMs).
    m_thermostatCombo = new QComboBox(this);
    m_thermostatCombo->addItem(tr("CSVR (velocity rescaling)"), "csvr");
    m_thermostatCombo->addItem(tr("Berendsen"), "berendsen");
    m_thermostatCombo->addItem(tr("Andersen (stochastic)"), "andersen");
    m_thermostatCombo->addItem(tr("Nosé-Hoover"), "nosehover");
    m_thermostatCombo->addItem(tr("None (NVE)"), "none");
    m_thermostatCombo->setToolTip(tr("Thermostat algorithm. CSVR is a solid default for molecules;\n"
                                     "Andersen (stochastic velocity reassignment) thermalizes single\n"
                                     "atoms / gas-phase systems better than CSVR."));
    mdForm->addRow(tr("Thermostat:"), m_thermostatCombo);

    m_couplingSpin = new QDoubleSpinBox(this);
    m_couplingSpin->setRange(0.1, 10000.0);
    m_couplingSpin->setDecimals(1);
    m_couplingSpin->setValue(10.0);
    m_couplingSpin->setSuffix(" fs");
    m_couplingSpin->setToolTip(tr("Thermostat coupling time τ (fs). Larger = weaker/looser coupling."));
    mdForm->addRow(tr("Coupling:"), m_couplingSpin);

    m_andersenProbSpin = new QDoubleSpinBox(this);
    m_andersenProbSpin->setRange(0.0, 1.0);
    m_andersenProbSpin->setDecimals(4);
    m_andersenProbSpin->setSingleStep(0.001);
    m_andersenProbSpin->setValue(0.001);
    m_andersenProbSpin->setToolTip(tr("Andersen thermostat: per-step probability that an atom's velocity\n"
                                      "is redrawn from the Maxwell-Boltzmann distribution at the target T."));
    mdForm->addRow(tr("Andersen p:"), m_andersenProbSpin);

    m_noseChainSpin = new QSpinBox(this);
    m_noseChainSpin->setRange(1, 10);
    m_noseChainSpin->setValue(3);
    m_noseChainSpin->setToolTip(tr("Nosé-Hoover thermostat chain length."));
    mdForm->addRow(tr("NH chain:"), m_noseChainSpin);

    m_timestepSpin = new QDoubleSpinBox(this);
    m_timestepSpin->setRange(0.1, 10.0);
    m_timestepSpin->setValue(1.0);
    m_timestepSpin->setSuffix(" fs");
    m_timestepSpin->setDecimals(1);
    mdForm->addRow(tr("Time step:"), m_timestepSpin);

    // curcuma reads hydrogen_mass as an integer factor, so the control only offers those.
    m_hmassSpin = new QDoubleSpinBox(this);
    m_hmassSpin->setRange(1.0, 5.0);
    m_hmassSpin->setValue(1.0);
    m_hmassSpin->setDecimals(0);
    m_hmassSpin->setSingleStep(1.0);
    m_hmassSpin->setSuffix(QStringLiteral(" ×"));
    m_hmassSpin->setToolTip(tr("Hydrogen mass repartitioning (curcuma hydrogen_mass): scales the "
                               "H mass so larger time steps stay stable. 1 = normal mass, 2-3 are "
                               "common for faster MD."));
    mdForm->addRow(tr("H mass factor:"), m_hmassSpin);

    // Optional MD features: one section each, switched in its header.
    advLayout->addWidget(createTempRampSection());     // curcuma temp_ramp/temp_schedule
    advLayout->addWidget(createTempRegionSection());   // curcuma temp_regions
    advLayout->addWidget(createRattleSection());       // curcuma rattle
    advLayout->addWidget(createRmsdMtdSection());      // curcuma rmsd_mtd
    advLayout->addWidget(createWallSection());         // curcuma wall_*
}

// Claude Generated 2026 (Calculation panel redesign) - optimisation: the solver stands next to
// the task (m_optMain); iteration limit, convergence, held atoms and the drag option are the
// task's advanced part (m_optAdvanced).
void SimulationControlWidget::createOptWidgets()
{
    m_optMain = new QWidget(this);
    auto* mainForm = new QFormLayout(m_optMain);
    mainForm->setContentsMargins(0, 0, 0, 0);
    // Values from methodcatalog::solvers(): ANCOpt first (default), RFO kept out (signal 11 in
    // curcuma 443df79f).
    m_optimizerCombo = new QComboBox(this);
    for (const methodcatalog::SolverInfo& solver : methodcatalog::solvers())
        if (solver.offered)
            m_optimizerCombo->addItem(solver.label, solver.key);
    m_optimizerCombo->setToolTip(tr("Optimisation algorithm (geometry optimisation only). "
                                    "ANCOpt is the default. RFO is not offered: it crashes curcuma."));
    mainForm->addRow(tr("Solver:"), m_optimizerCombo);
    m_optSummary = new QLabel(this);
    mainForm->addRow(m_optSummary);

    m_optAdvanced = new QWidget(this);
    auto* form = new QFormLayout(m_optAdvanced);
    form->setContentsMargins(0, 0, 0, 0);

    // The optimizer's iteration limit. It shares cfg.steps with the MD step count; buildConfig
    // reads the field of the current mode.
    m_maxIterSpin = new QSpinBox(this);
    m_maxIterSpin->setRange(1, 10000000);
    m_maxIterSpin->setValue(10000);
    m_maxIterSpin->setToolTip(tr("Maximum number of optimizer iterations per run "
                                 "(curcuma max_iterations)."));
    form->addRow(tr("Max iterations:"), m_maxIterSpin);

    m_convergenceSpin = new QDoubleSpinBox(this);
    m_convergenceSpin->setRange(1e-8, 1e-1);
    m_convergenceSpin->setDecimals(8);
    m_convergenceSpin->setSingleStep(1e-4);
    m_convergenceSpin->setValue(5e-4);   // curcuma's own default
    m_convergenceSpin->setToolTip(tr("Gradient norm below which the optimisation is converged. "
                                     "curcuma's own default is 5e-4; markedly tighter values are "
                                     "below what the methods resolve, and the run then goes to "
                                     "its iteration ceiling with the energy long flat."));
    form->addRow(tr("Gradient tol [Eh/Bohr]:"), m_convergenceSpin);

    // Claude Generated 2026 - The criterion that matches "nothing is changing any
    // more". It was never written into the controller at all, so it sat at the
    // engine's fallback where nobody could see or adjust it.
    m_energyConvergenceSpin = new QDoubleSpinBox(this);
    m_energyConvergenceSpin->setRange(1e-4, 10.0);
    m_energyConvergenceSpin->setDecimals(4);
    m_energyConvergenceSpin->setSingleStep(0.05);
    m_energyConvergenceSpin->setValue(0.1);   // curcuma's own default
    m_energyConvergenceSpin->setToolTip(tr("Energy change between iterations below which the "
                                           "optimisation is converged."));
    form->addRow(tr("Energy tol [kJ/mol]:"), m_energyConvergenceSpin);

    // Claude Generated 2026 - Opt-in: keep the force-field parameters/topology
    // fixed while interactively dragging atoms during a geometry optimization.
    // When on (default), keep-alive restarts reuse the existing FF and only move
    // atoms (no rebuild from the grab-distorted geometry — faster, crash-free).
    // When off, each restart rebuilds the FF from the current geometry (adaptive).
    m_optKeepParamsCheck = new QCheckBox(tr("Keep parameters while dragging"), this);
    m_optKeepParamsCheck->setChecked(true);
    m_optKeepParamsCheck->setToolTip(tr("Interactive Opt: keep the force-field parameters/topology fixed "
                                        "across keep-alive restarts instead of rebuilding them from the "
                                        "(grab-distorted) geometry. Recommended on."));
    form->addRow(QString(), m_optKeepParamsCheck);
}

// Claude Generated (Dec 2026) - held atoms and held bond lengths, shared by MD and Opt (What ▸
// Advanced, below the task's own part). Atoms: none / heavy / hydrogens / a selection in curcuma's
// one-based grammar, also set from the viewer (Simulation ▸ Hold Selected Atoms). Bonds: a list of
// one-based pairs, set from the viewer (Hold Bond Length); MD keeps them exactly (RATTLE), the
// optimisation with a stiff spring of the chosen force constant. docs/WP-hold-atoms-bonds.md.
CollapsibleSection* SimulationControlWidget::createHoldSection()
{
    m_holdSection = new CollapsibleSection(tr("Hold atoms and bonds"), this);
    auto* form = new QFormLayout;
    m_holdForm = form;

    // "Heavy atoms" relaxes only the hydrogens: the usual way to bring an X-ray structure to a
    // method's minimum without moving what the diffraction determined.
    m_freezeCombo = new QComboBox(this);
    m_freezeCombo->addItem(tr("None"), QStringLiteral("none"));
    m_freezeCombo->addItem(tr("Heavy atoms (move H only)"), QStringLiteral("heavy"));
    m_freezeCombo->addItem(tr("Hydrogens"), QStringLiteral("hydrogens"));
    m_freezeCombo->addItem(tr("Selection"), QStringLiteral("selection"));
    m_freezeCombo->setToolTip(tr("Atoms that keep their position. MD: zero velocity, no thermostat, "
                                 "3 degrees of freedom fewer each. Optimisation: their gradient is zeroed. "
                                 "Select atoms in the viewer and use Simulation ▸ Hold Selected Atoms."));
    form->addRow(tr("Atoms:"), m_freezeCombo);
    m_freezeEdit = new QLineEdit(this);
    m_freezeEdit->setPlaceholderText(tr("e.g. 1:20,F2 (one-based)"));
    m_freezeEdit->setToolTip(tr("Atoms to hold, in curcuma's selection grammar: 1:20 is the first "
                                "twenty atoms, F2 the second fragment"));
    m_freezeEdit->setEnabled(false);
    form->addRow(QString(), m_freezeEdit);
    m_holdCountLabel = new QLabel(this);
    m_holdCountLabel->setWordWrap(true);
    m_holdCountLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    form->addRow(QString(), m_holdCountLabel);
    connect(m_freezeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        m_freezeEdit->setEnabled(m_freezeCombo->currentData().toString() == QLatin1String("selection"));
        updateHoldInfo();
    });
    connect(m_freezeEdit, &QLineEdit::textChanged, this, [this] {
        m_holdAtomCount = m_atoms.isEmpty() ? -1 : int(m_atoms.size());   // typed for the shown structure
        updateHoldInfo();
    });

    // Held bond lengths: one row per pair with a remove button.
    m_holdBondBox = new QWidget(this);
    m_holdBondRows = new QVBoxLayout(m_holdBondBox);
    m_holdBondRows->setContentsMargins(0, 0, 0, 0);
    m_holdBondRows->setSpacing(2);
    form->addRow(tr("Bond lengths:"), m_holdBondBox);
    m_holdBondForceCombo = new QComboBox(this);
    m_holdBondForceCombo->addItem(tr("Soft (1 Eh/Å²)"), 1.0);
    m_holdBondForceCombo->addItem(tr("Stiff (10 Eh/Å²)"), 10.0);
    m_holdBondForceCombo->addItem(tr("Very stiff (100 Eh/Å²)"), 100.0);
    m_holdBondForceCombo->setCurrentIndex(1);
    m_holdBondForceCombo->setToolTip(tr("Optimisation only: force constant k of the spring E = ½ k (r − r₀)² "
                                        "that holds each bond near its start length r₀. A C-C bond itself is "
                                        "about 0.7 Eh/Å²; stiffer springs hold closer but slow the optimiser. "
                                        "ANCOpt follows at most Stiff (10 Eh/Å²)."));
    form->addRow(tr("Spring:"), m_holdBondForceCombo);
    m_holdNoteLabel = new QLabel(this);
    m_holdNoteLabel->setWordWrap(true);
    m_holdNoteLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    form->addRow(m_holdNoteLabel);
    connect(m_holdBondForceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        [this](int) { emit configChanged(buildConfig()); });

    m_holdSection->setContentLayout(form);
    refreshHoldBondRows();
    return m_holdSection;
}

// Claude Generated (Dec 2026) - one row per held bond: "C8–C11  1.524 Å" and a remove button.
void SimulationControlWidget::refreshHoldBondRows()
{
    if (!m_holdBondRows)
        return;
    while (QLayoutItem* item = m_holdBondRows->takeAt(0)) {
        if (QWidget* w = item->widget())
            w->deleteLater();
        delete item;
    }
    QString error;
    const QVector<QPair<int, int>> pairs = holdset::heldBonds(m_holdBonds, m_atoms.size(), &error);
    if (pairs.isEmpty()) {
        auto* none = new QLabel(error.isEmpty()
                ? tr("none — select two bonded atoms, then Simulation ▸ Hold Bond Length")
                : error, m_holdBondBox);
        none->setWordWrap(true);
        none->setStyleSheet(error.isEmpty() ? QStringLiteral("color: gray; font-size: 11px;")
                                            : QStringLiteral("color: #c0392b; font-size: 11px;"));
        m_holdBondRows->addWidget(none);
    }
    for (const auto& p : pairs) {
        const int a = std::min(p.first, p.second), b = std::max(p.first, p.second);
        auto* row = new QWidget(m_holdBondBox);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        const double d = (m_atoms[a].position - m_atoms[b].position).length();
        auto* label = new QLabel(QStringLiteral("%1%2–%3%4  %5 Å")
                .arg(m_atoms[a].element).arg(a + 1).arg(m_atoms[b].element).arg(b + 1)
                .arg(d, 0, 'f', 3), row);
        label->setToolTip(tr("Length of the shown structure; the run holds the length at its start."));
        auto* remove = new QToolButton(row);
        remove->setText(QStringLiteral("✕"));
        remove->setAutoRaise(true);
        remove->setToolTip(tr("Release this bond length"));
        connect(remove, &QToolButton::clicked, this, [this, a, b] { releaseHeldBond(a, b); });
        h->addWidget(label, 1);
        h->addWidget(remove);
        m_holdBondRows->addWidget(row);
    }
    updateHoldInfo();
}

void SimulationControlWidget::releaseHeldBond(int a, int b)
{
    QVector<QPair<int, int>> pairs = holdset::heldBonds(m_holdBonds, m_atoms.size());
    pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [a, b](const QPair<int, int>& p) {
        return (p.first == a && p.second == b) || (p.first == b && p.second == a);
    }), pairs.end());
    m_holdBonds = holdset::formatBonds(pairs);
    refreshHoldBondRows();
    emit configChanged(buildConfig());
}

// Claude Generated (Dec 2026) - count line of the held atoms and the MD/Opt note on what a held bond is.
void SimulationControlWidget::updateHoldInfo()
{
    if (!m_holdCountLabel)
        return;
    // Only the hold widgets: this also runs while the panel is still being built.
    SimulationConfig cfg;
    cfg.freezeMode = m_freezeCombo->currentData().toString();
    cfg.freezeSelection = m_freezeEdit->text().trimmed();
    QString error;
    const int held = holdset::heldAtoms(cfg, m_atoms, &error).size();
    if (!error.isEmpty()) {
        m_holdCountLabel->setStyleSheet(QStringLiteral("color: #c0392b; font-size: 11px;"));
        m_holdCountLabel->setText(error);
    } else {
        m_holdCountLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
        m_holdCountLabel->setText(holdset::atomSpec(cfg).isEmpty()
                ? tr("no atom held")
                : tr("%n atom(s) held of %1", nullptr, held).arg(m_atoms.size()));
    }
    const bool isMD = m_modeCombo && currentTask() == SimulationConfig::Mode::MolecularDynamics;
    m_holdForm->setRowVisible(m_holdBondForceCombo, !isMD);
    m_holdNoteLabel->setText(isMD
            ? tr("MD: a held bond length is exact (RATTLE constraint, one degree of freedom less each); "
                 "not with the reactive GFN-FF topology.")
            : tr("Optimisation: a held bond is a stiff spring, not an exact constraint; it gives by about "
                 "force / k (a few thousandths of an Å at 10 Eh/Å²)."));
}

// Claude Generated 2026 - RMSD Metadynamics group (extracted from setupUI).
// Exposes curcuma's RMSD-MTD bias (external/curcuma/src/capabilities/simplemd.h,
// "RMSD-MTD" PARAM category). Shown only in MD mode; the header switch enables it.
CollapsibleSection* SimulationControlWidget::createRmsdMtdSection()
{
    m_rmsdMtdSection = new CollapsibleSection(tr("RMSD Metadynamics"), this);
    m_rmsdMtdEnableCheck = m_rmsdMtdSection->addSwitch(tr("Add a bias potential in "
        "RMSD-to-reference space during the MD run, driving exploration away from "
        "already-sampled geometries (curcuma SimpleMD rmsd_mtd)."));
    auto* rmsdForm = new QFormLayout;

    m_rmsdMtdKSpin = new QDoubleSpinBox(this);
    m_rmsdMtdKSpin->setRange(0.0, 1000.0);
    m_rmsdMtdKSpin->setDecimals(4);
    m_rmsdMtdKSpin->setSingleStep(0.01);
    m_rmsdMtdKSpin->setValue(0.01);
    m_rmsdMtdKSpin->setSuffix(" Eh");
    m_rmsdMtdKSpin->setToolTip(tr("Hill height constant: W_i = k · counter_i (Eh). "
        "The bias force is the exact gradient of the bias."));
    rmsdForm->addRow(tr("k (height):"), m_rmsdMtdKSpin);

    m_rmsdMtdAlphaSpin = new QDoubleSpinBox(this);
    m_rmsdMtdAlphaSpin->setRange(0.0, 1e6);
    m_rmsdMtdAlphaSpin->setDecimals(2);
    m_rmsdMtdAlphaSpin->setSingleStep(1.0);
    m_rmsdMtdAlphaSpin->setValue(10.0);
    m_rmsdMtdAlphaSpin->setToolTip(tr("Width parameter for the RMSD Gaussians."));
    rmsdForm->addRow(tr("α (width):"), m_rmsdMtdAlphaSpin);

    m_rmsdMtdAtomsEdit = new QLineEdit(QStringLiteral("-1"), this);
    m_rmsdMtdAtomsEdit->setToolTip(tr("Atom indices used for the RMSD calculation, "
        "e.g. \"1-50\". \"-1\" = all atoms."));
    rmsdForm->addRow(tr("RMSD atoms:"), m_rmsdMtdAtomsEdit);

    // Reference structures file: line edit + browse button in a row.
    auto* refRow = new QWidget(this);
    auto* refRowLayout = new QHBoxLayout(refRow);
    refRowLayout->setContentsMargins(0, 0, 0, 0);
    m_rmsdMtdRefFileEdit = new QLineEdit(QStringLiteral("none"), refRow);
    m_rmsdMtdRefFileEdit->setToolTip(tr("File with reference structures for RMSD-MTD. "
        "\"none\" = derive bias structures from the running geometry."));
    auto* refBrowseBtn = new QPushButton(tr("…"), refRow);
    refBrowseBtn->setMaximumWidth(30);
    refBrowseBtn->setToolTip(tr("Browse for a reference structures file"));
    refRowLayout->addWidget(m_rmsdMtdRefFileEdit, 1);
    refRowLayout->addWidget(refBrowseBtn);
    rmsdForm->addRow(tr("Ref. file:"), refRow);
    connect(refBrowseBtn, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this,
            tr("RMSD-MTD reference structures"),
            QString(), tr("Molecular structures (*.xyz *.pdb *.mol2 *.vtf);;All files (*)"));
        if (!path.isEmpty())
            m_rmsdMtdRefFileEdit->setText(path);
    });

    m_rmsdMtdMaxGaussiansSpin = new QSpinBox(this);
    m_rmsdMtdMaxGaussiansSpin->setRange(-1, 1000000);
    m_rmsdMtdMaxGaussiansSpin->setValue(-1);
    m_rmsdMtdMaxGaussiansSpin->setToolTip(tr("Maximum number of stored bias structures. "
        "-1 = unlimited."));
    rmsdForm->addRow(tr("Max Gaussians:"), m_rmsdMtdMaxGaussiansSpin);

    m_rmsdMtdMaxHeightSpin = new QSpinBox(this);
    m_rmsdMtdMaxHeightSpin->setRange(0, 1000000);
    m_rmsdMtdMaxHeightSpin->setValue(0);
    m_rmsdMtdMaxHeightSpin->setToolTip(tr("Cap on per-structure hill counter: "
        "W_i = k · min(counter_i, cap). 0 = unbounded."));
    rmsdForm->addRow(tr("Max height cap:"), m_rmsdMtdMaxHeightSpin);

    // Claude Generated 2026 - curcuma's default deposition scheme (rmsd_mtd_scheme=strided):
    // a hill may be deposited every deposit_stride fs, spaced r_dep apart in RMSD space.
    m_rmsdMtdStrideSpin = new QDoubleSpinBox(this);
    m_rmsdMtdStrideSpin->setRange(0.1, 1e6);
    m_rmsdMtdStrideSpin->setDecimals(1);
    m_rmsdMtdStrideSpin->setSingleStep(5.0);
    m_rmsdMtdStrideSpin->setValue(10.0);
    m_rmsdMtdStrideSpin->setSuffix(" fs");
    m_rmsdMtdStrideSpin->setToolTip(tr("Deposition cadence (rmsd_mtd_deposit_stride): a new hill "
        "can be deposited every this many fs, converted to steps with the time step. "
        "The bias force acts every step."));
    rmsdForm->addRow(tr("Deposit every:"), m_rmsdMtdStrideSpin);

    m_rmsdMtdRdepSpin = new QDoubleSpinBox(this);
    m_rmsdMtdRdepSpin->setRange(-1.0, 100.0);
    m_rmsdMtdRdepSpin->setDecimals(3);
    m_rmsdMtdRdepSpin->setSingleStep(0.05);
    m_rmsdMtdRdepSpin->setValue(-1.0);
    m_rmsdMtdRdepSpin->setSuffix(QStringLiteral(" Å"));
    m_rmsdMtdRdepSpin->setSpecialValueText(tr("auto"));
    m_rmsdMtdRdepSpin->setToolTip(tr("Hill spacing in RMSD space (rmsd_mtd_r_dep). It sets the "
        "smallest hill height V_min = k · exp(−α · r_dep²). auto = full width at half maximum "
        "of the Gaussian, 2.3548 / √(2α), about 0.53 Å at α = 10."));
    rmsdForm->addRow(tr("Hill spacing:"), m_rmsdMtdRdepSpin);

    m_rmsdMtdWtmtdCheck = new QCheckBox(tr("Well-tempered reporting"), this);
    m_rmsdMtdWtmtdCheck->setToolTip(tr("Switch on well-tempered reporting. Only then "
        "does ΔT below take effect (it only affects the reported well-tempered "
        "energy, not the force or exploration)."));
    rmsdForm->addRow(QString(), m_rmsdMtdWtmtdCheck);

    m_rmsdMtdDtSpin = new QDoubleSpinBox(this);
    m_rmsdMtdDtSpin->setRange(0.0, 1e9);
    m_rmsdMtdDtSpin->setDecimals(1);
    m_rmsdMtdDtSpin->setSingleStep(100.0);
    m_rmsdMtdDtSpin->setValue(2000.0);
    m_rmsdMtdDtSpin->setSuffix(" K");
    m_rmsdMtdDtSpin->setEnabled(false);
    m_rmsdMtdDtSpin->setToolTip(tr("Well-tempered bias temperature ΔT (K). "
        "Only used when well-tempered reporting is on."));
    rmsdForm->addRow(tr("ΔT (wtmtd):"), m_rmsdMtdDtSpin);

    m_rmsdMtdFreezeCheck = new QCheckBox(tr("Freeze inherited hills"), this);
    m_rmsdMtdFreezeCheck->setToolTip(tr("Freeze hill heights of bias structures present "
        "at MD run start; only structures deposited during this run gain height. "
        "Bounds cumulative bias force across successive shared-pool runs."));
    rmsdForm->addRow(QString(), m_rmsdMtdFreezeCheck);

    m_rmsdMtdSection->setContentLayout(rmsdForm);
    return m_rmsdMtdSection;
}

// Claude Generated 2026 - Confinement Walls group (extracted from setupUI).
// Exposes curcuma's confinement walls (wall_type/wall_potential/wall_*_min|max/
// wall_radius, "Walls" PARAM category). MD only; the header switch enables it. The
// box wireframe is drawn live in the 3D viewer as bounds are typed (MainWindow
// forwards configChanged to MoleculeViewer::setConfinementBox).
CollapsibleSection* SimulationControlWidget::createWallSection()
{
    m_wallSection = new CollapsibleSection(tr("Confinement Walls"), this);
    m_wallEnableCheck = m_wallSection->addSwitch(tr("Add a harmonic/logfermi confinement "
        "potential that pushes atoms back inside the defined region during MD. The wall "
        "geometry is drawn live in the 3D viewer; explicit bounds are required for "
        "the preview (zeros = curcuma auto-size, not previewable)."));
    auto* wallForm = new QFormLayout;

    m_wallTypeCombo = new QComboBox(this);
    m_wallTypeCombo->addItem(tr("None"), 0);
    m_wallTypeCombo->addItem(tr("Spherical"), 1);
    m_wallTypeCombo->addItem(tr("Rectangular"), 2);
    m_wallTypeCombo->setToolTip(tr("Wall geometry. Spherical is origin-centred; "
        "rectangular is the axis-aligned cuboid [x/y/z min .. max]."));
    wallForm->addRow(tr("Geometry:"), m_wallTypeCombo);

    m_wallPotentialCombo = new QComboBox(this);
    m_wallPotentialCombo->addItem(tr("Harmonic"), 0);
    m_wallPotentialCombo->addItem(tr("LogFermi"), 1);
    m_wallPotentialCombo->addItem(tr("Periodic (wrap around)"), 2);
    m_wallPotentialCombo->setToolTip(tr("How the container holds its content. "
        "Harmonic: V = ½k·d², with k = wall temperature × k_B — at the default 298 K "
        "too soft to hold a hot gas. LogFermi: steeper, holds reliably. Both push atoms "
        "back and do work on them. Periodic: no force at all — a molecule that leaves is "
        "moved back in on the opposite side, so nothing is heated. A sphere wraps to the "
        "antipodal point; note that interactions are not continued across the boundary."));
    wallForm->addRow(tr("Potential:"), m_wallPotentialCombo);

    // Claude Generated 2026 - wall_temp (force/energy scale) + wall_beta (steepness).
    // Both sliders stay live during the run (wallTempChanged / wallBetaChanged signals).
    {
        m_wallTempSlider = new TemperatureSlider(this);
        m_wallTempSlider->setRange(1.0, 5000.0);
        m_wallTempSlider->setValue(298.15);
        m_wallTempSlider->setToolTip(tr(
            "Wall potential energy scale (wall_temp, K).\n"
            "Harmonic: spring constant k = wall_temp × kB.\n"
            "LogFermi: thermal energy kBT for the Fermi function.\n"
            "Draggable during the run."));

        m_wallBetaSlider = new TemperatureSlider(this);
        m_wallBetaSlider->setRange(0.1, 50.0);
        m_wallBetaSlider->setValue(6.0);
        m_wallBetaSlider->setToolTip(tr(
            "Wall steepness β (wall_beta).\n"
            "LogFermi: Å⁻¹ — larger = sharper wall.\n"
            "Harmonic: secondary scaling of the gradient correction.\n"
            "Draggable during the run."));

        auto* wallSliderRow = new QHBoxLayout;
        auto* twCol = new QVBoxLayout;
        auto* twCap = new QLabel(tr("Strength (K)"), this);
        twCap->setAlignment(Qt::AlignHCenter);
        twCol->addWidget(twCap);
        twCol->addWidget(m_wallTempSlider, 1);

        auto* bCol = new QVBoxLayout;
        auto* bCap = new QLabel(tr("Steepness β"), this);
        bCap->setAlignment(Qt::AlignHCenter);
        bCol->addWidget(bCap);
        bCol->addWidget(m_wallBetaSlider, 1);

        wallSliderRow->addLayout(twCol);
        wallSliderRow->addLayout(bCol);
        wallForm->addRow(wallSliderRow);
    }

    auto makeBoundSpin = [this](const QString& suffix) {
        auto* s = new QDoubleSpinBox(this);
        s->setRange(-1e5, 1e5);
        s->setDecimals(3);
        s->setSingleStep(0.1);
        s->setSuffix(suffix);
        s->setValue(0.0);
        return s;
    };
    // Pack two spin boxes side by side into a single QWidget for a QFormLayout row.
    auto makeRowPair = [](QWidget* a, QWidget* b) {
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(a);
        h->addWidget(b);
        return row;
    };
    const QString angstrom = QStringLiteral(" Å");
    m_wallXminSpin = makeBoundSpin(angstrom);
    m_wallXmaxSpin = makeBoundSpin(angstrom);
    m_wallYminSpin = makeBoundSpin(angstrom);
    m_wallYmaxSpin = makeBoundSpin(angstrom);
    m_wallZminSpin = makeBoundSpin(angstrom);
    m_wallZmaxSpin = makeBoundSpin(angstrom);
    // Sane symmetric ±10 Å default so the rectangular preview is visible immediately.
    m_wallXminSpin->setValue(-10.0);  m_wallXmaxSpin->setValue(10.0);
    m_wallYminSpin->setValue(-10.0);  m_wallYmaxSpin->setValue(10.0);
    m_wallZminSpin->setValue(-10.0);  m_wallZmaxSpin->setValue(10.0);
    wallForm->addRow(tr("x min / max:"), makeRowPair(m_wallXminSpin, m_wallXmaxSpin));
    wallForm->addRow(tr("y min / max:"), makeRowPair(m_wallYminSpin, m_wallYmaxSpin));
    wallForm->addRow(tr("z min / max:"), makeRowPair(m_wallZminSpin, m_wallZmaxSpin));

    m_wallRadiusSpin = new QDoubleSpinBox(this);
    m_wallRadiusSpin->setRange(0.0, 1e5);
    m_wallRadiusSpin->setDecimals(3);
    m_wallRadiusSpin->setSingleStep(0.1);
    m_wallRadiusSpin->setSuffix(angstrom);
    m_wallRadiusSpin->setValue(8.0);
    m_wallRadiusSpin->setToolTip(tr("Spherical wall radius (origin-centred). "
        "0 = curcuma auto-size from molecule geometry (not previewable)."));
    wallForm->addRow(tr("Sphere radius:"), m_wallRadiusSpin);

    // Claude Generated 2026 - Live boundary-violation feedback, updated from
    // MoleculeViewer::wallViolationChanged via MainWindow. The 3D wireframe also
    // turns red when any atom is outside.
    m_wallStatusLabel = new QLabel(this);
    m_wallStatusLabel->setWordWrap(true);
    wallForm->addRow(m_wallStatusLabel);

    m_wallSection->setContentLayout(wallForm);
    return m_wallSection;
}

// Claude Generated 2026 (Calculation panel redesign) - How: the method, then charge and unpaired
// electrons where the method uses them; GFN-FF topology and the reactive parameters behind the
// row's Advanced toggle.
QWidget* SimulationControlWidget::createHowBlock()
{
    auto* block = new QWidget(this);
    auto* column = new QVBoxLayout(block);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);

    // Filled per task by rebuildMethodCombo(): every method this curcuma has compiled in that
    // suits the task (methodcatalog.h).
    m_methodCombo = new QComboBox(this);
    m_methodCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_methodCombo->setMinimumContentsLength(8);
    m_methodCombo->setToolTip(tr("Energy method. Only methods this build of curcuma provides and that "
                                 "suit the task are listed: MD and optimisation need forces. A single "
                                 "point with GFN1/GFN2 or an ab-initio method (HF, DFT) also gives "
                                 "orbitals and electron density; the ab-initio methods are offered for "
                                 "the single point only."));
    auto* methodLabel = new QLabel(tr("Method:"), this);
    methodLabel->setObjectName(QStringLiteral("calcRowLabel"));
    auto* methodRow = new QHBoxLayout;
    methodRow->setContentsMargins(0, 0, 0, 0);
    methodRow->addWidget(methodLabel);
    methodRow->addWidget(m_methodCombo, 1);
    column->addLayout(methodRow);

    // curcuma primary parameters. Each field is shown only for a method that uses it.
    m_chargeSpin = new QSpinBox(this);
    m_chargeSpin->setRange(-20, 20);
    m_chargeSpin->setToolTip(tr("Total charge of the system (curcuma charge)."));
    m_spinSpin = new QSpinBox(this);
    m_spinSpin->setRange(0, 20);
    m_spinSpin->setToolTip(tr("Number of unpaired electrons (curcuma spin): 0 = singlet, "
                              "1 = doublet, 2 = triplet."));
    auto labelled = [this](const QString& text, QSpinBox* spin) {
        auto* box = new QWidget(this);
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(4);
        auto* label = new QLabel(text, box);
        label->setToolTip(spin->toolTip());
        row->addWidget(label);
        row->addWidget(spin);
        return box;
    };
    m_chargeBox = labelled(tr("Charge:"), m_chargeSpin);
    m_spinBox = labelled(tr("Unpaired electrons:"), m_spinSpin);
    auto* chargeRow = new QHBoxLayout;
    chargeRow->setContentsMargins(0, 0, 0, 0);
    chargeRow->addWidget(m_chargeBox);
    chargeRow->addSpacing(8);
    chargeRow->addWidget(m_spinBox);
    chargeRow->addStretch(1);
    column->addLayout(chargeRow);

    // One line when the method ignores what is set (the field may be hidden then); "set to 0"
    // clears the ignored values.
    m_chargeSpinWarning = new QLabel(this);
    m_chargeSpinWarning->setWordWrap(true);
    m_chargeSpinWarning->setStyleSheet(QStringLiteral("color: #c05000;"));
    m_chargeSpinWarning->setVisible(false);
    connect(m_chargeSpinWarning, &QLabel::linkActivated, this, [this](const QString&) {
        if (m_chargeBox->isHidden())
            m_chargeSpin->setValue(0);
        if (m_spinBox->isHidden())
            m_spinSpin->setValue(0);
    });
    column->addWidget(m_chargeSpinWarning);

    // Claude Generated 2026 - native ab-initio QM: size of the basis and what one step costs, shown
    // before the run (updateQmCostNote).
    m_qmCostNote = new QLabel(this);
    m_qmCostNote->setWordWrap(true);
    m_qmCostNote->setStyleSheet(QStringLiteral("color: #707070;"));
    m_qmCostNote->setVisible(false);
    column->addWidget(m_qmCostNote);

    m_howAdvanced = new QWidget(this);
    auto* advColumn = new QVBoxLayout(m_howAdvanced);
    advColumn->setContentsMargins(0, 0, 0, 0);
    m_howAdvancedForm = new QFormLayout;
    m_howAdvancedForm->setContentsMargins(0, 0, 0, 0);
    // GFN-FF topology mode selector
    m_topologyModeCombo = new QComboBox(this);
    m_topologyModeCombo->addItem(tr("Default (adaptive)"), "auto");
    m_topologyModeCombo->addItem(tr("Constant (fixed)"), "constant");
    m_topologyModeCombo->addItem(tr("Reactive (bonds form and break)"), "react");
    m_topologyModeCombo->setToolTip(tr("GFN-FF topology mode: Default recalculates topology when needed, "
                                       "Constant keeps the initial topology fixed (faster for MD), "
                                       "Reactive re-detects bonds during MD and rebuilds the bonded terms "
                                       "when bonds form or break (NVT only)"));
    m_howAdvancedForm->addRow(tr("Topology:"), m_topologyModeCombo);
    // Claude Generated 2026 - basis set of the native ab-initio QM methods (methodcatalog::basisSets,
    // the names curcuma's -basis accepts; default curcuma's def2-SVP).
    m_basisCombo = new QComboBox(this);
    for (const QString& name : methodcatalog::basisSets())
        m_basisCombo->addItem(name, name);
    m_basisCombo->setCurrentIndex(m_basisCombo->findData(methodcatalog::defaultBasis()));
    m_basisCombo->setToolTip(tr("Basis set of the ab-initio method (curcuma -basis). Larger sets "
                                "(TZVP, QZVP) give more accurate orbitals and take much longer: the "
                                "cost grows with about the third to fourth power of the number of "
                                "basis functions. D suffix: diffuse functions (anions)."));
    m_howAdvancedForm->addRow(tr("Basis set:"), m_basisCombo);
    advColumn->addLayout(m_howAdvancedForm);
    advColumn->addWidget(createReactiveGroup());   // MD, GFN-FF, Topology = Reactive
    m_howToggle = makeAdvancedToggle(m_howAdvanced, QStringLiteral("howAdvanced"));
    methodRow->addWidget(m_howToggle);
    column->addWidget(m_howAdvanced);
    return block;
}

// Claude Generated 2026 (Calculation panel redesign) - Do: ▶ ⏸ ⏭ ■ and the computer the run
// happens on; the computer moves to a line of its own when the dock is narrow (layoutDoRow).
// Run options, GPU, output files, server rows and the grab force are the row's advanced part.
QWidget* SimulationControlWidget::createDoBar()
{
    auto* bar = new QWidget(this);
    bar->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto* column = new QVBoxLayout(bar);
    column->setContentsMargins(0, 2, 0, 2);
    column->setSpacing(2);
    m_doRow1 = new QHBoxLayout;
    m_doRow1->setContentsMargins(0, 0, 0, 0);
    m_doRow1->setSpacing(2);

    auto makeToolButton = [this](const QString& text, const QString& tooltip) {
        auto* b = new QToolButton(this);
        b->setText(text);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        b->setAutoRaise(false);
        b->setFixedWidth(34);
        b->setFixedHeight(28);
        b->setToolTip(tooltip);
        return b;
    };
    m_startBtn = makeToolButton(QStringLiteral("▶"), tr("Start auto-run (Space)"));
    m_pauseBtn = makeToolButton(QStringLiteral("⏸"), tr("Pause / resume auto-run"));
    m_stepBtn = makeToolButton(QStringLiteral("⏭"), tr("Step once (one MD step / one Opt iteration)"));
    m_stopBtn = makeToolButton(QStringLiteral("■"), tr("Stop"));
    m_pauseBtn->setEnabled(false);
    m_stopBtn->setEnabled(false);
    m_stepBtn->setEnabled(false);  // enabled only when no run is in progress
    m_doRow1->addWidget(m_startBtn);
    m_doRow1->addWidget(m_pauseBtn);
    m_doRow1->addWidget(m_stepBtn);
    m_doRow1->addWidget(m_stopBtn);
    m_doRow1->addSpacing(6);

    m_doRow2Host = new QWidget(bar);
    m_doRow2 = new QHBoxLayout(m_doRow2Host);
    m_doRow2->setContentsMargins(0, 0, 0, 0);
    m_doRow2Host->setVisible(false);

    // "using [CPU|CUDA|ROCm]" follows the computer; it applies to every task.
    auto* usingLabel = new QLabel(tr("using"), bar);
    m_gpuCombo = new QComboBox(this);
    m_gpuCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_gpuCombo->setAccessibleName(tr("Compute using"));

#ifdef QURCUMA_REMOTE
    m_computeHost = new QWidget(bar);
    auto* computerRow = new QHBoxLayout(m_computeHost);
    computerRow->setContentsMargins(0, 0, 0, 0);
    computerRow->setSpacing(2);
    auto* onLabel = new QLabel(tr("on"), m_computeHost);
    computerRow->addWidget(onLabel);
    computerRow->addSpacing(2);
    // Claude Generated 2026 (WP remote compute R2) - where the run happens. A computer is one
    // saved in qurcuma (the + button) with qurcuma-server installed on it; ~/.ssh/config is not
    // read. There is no fallback to this computer when the connection fails.
    m_computeCombo = new QComboBox(this);
    AddComputerDialog::fillHostCombo(m_computeCombo, true, QSettings().value(QStringLiteral("remote/host")).toString());
    m_computeCombo->setToolTip(tr("Where simulations run. Another computer is reached over ssh "
                                  "(key or agent, no password prompt) and needs qurcuma-server."));
    auto* addComputer = new QToolButton(this);
    addComputer->setIcon(themeIcon(QStringLiteral("list-add"), QStyle::SP_FileDialogNewFolder));
    addComputer->setAccessibleName(tr("Add computer"));
    addComputer->setToolTip(tr("Add a computer (address, key, test of the connection and of qurcuma-server)."));
    m_editComputer = new QToolButton(this);
    m_editComputer->setIcon(themeIcon(QStringLiteral("document-edit"), QStyle::SP_FileDialogContentsView));
    m_editComputer->setAccessibleName(tr("Edit computer"));
    m_removeComputer = new QToolButton(this);
    m_removeComputer->setIcon(themeIcon(QStringLiteral("list-remove"), QStyle::SP_TrashIcon));
    m_removeComputer->setAccessibleName(tr("Remove computer"));
    m_computeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_computeCombo->setMinimumContentsLength(10);
    m_computeCombo->setAccessibleName(tr("Compute on"));
    computerRow->addWidget(m_computeCombo, 1);
    computerRow->addWidget(addComputer);
    computerRow->addWidget(m_editComputer);
    computerRow->addWidget(m_removeComputer);
    computerRow->addSpacing(4);
    computerRow->addWidget(usingLabel);
    computerRow->addWidget(m_gpuCombo);
    // An explicit small minimum: the dock may get narrower than buttons + computer, and
    // layoutDoRow() then puts the computer on a line of its own instead of holding the width.
    m_computeHost->setMinimumWidth(80);
    m_doRow1->addWidget(m_computeHost, 1);
    // Test, edit and remove work on a computer of the list; "This computer" needs none of them.
    auto updateComputerButtons = [this] {
        const QString host = m_computeCombo->currentData().toString();
        const bool remote = !host.isEmpty();
        m_editComputer->setEnabled(remote);
        m_removeComputer->setEnabled(remote);
        const QString none = tr("This computer needs no setup.");
        m_editComputer->setToolTip(remote ? tr("Change this computer and test it: address, port, key, server command, and a check of the connection and of qurcuma-server.") : none);
        m_removeComputer->setToolTip(remote ? tr("Remove this computer from the list.") : none);
    };
    m_updateComputerButtons = updateComputerButtons;
    m_serverCommandEdit = new QLineEdit(QStringLiteral("qurcuma-server"), this);
    m_serverCommandEdit->setToolTip(tr("Command that starts qurcuma-server on the remote computer "
                                       "(full path, optionally with --root <directory>)."));
    m_doForm->addRow(tr("Server command:"), m_serverCommandEdit);
    m_serverTrajectoryCheck = new QCheckBox(tr("Also write the full trajectory on the server"), this);
    m_serverTrajectoryCheck->setToolTip(tr("The trajectory file on this computer is made from the frames that arrive "
                                           "and can have gaps on a slow connection. This also keeps a complete file in "
                                           "the server's session directory. With an SFTP build, \"Show results in Remote\" "
                                           "opens that directory in the Project panel, Remote segment, where the file can be "
                                           "opened or downloaded."));
    m_doForm->addRow(QString(), m_serverTrajectoryCheck);
    {
        QSettings settings;
        const QString host = settings.value(QStringLiteral("remote/host")).toString();
        const int idx = m_computeCombo->findData(host);
        m_computeCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        m_serverCommandEdit->setText(AddComputerDialog::defaultServerCommand(host));
        m_serverCommandEdit->setEnabled(!m_computeCombo->currentData().toString().isEmpty());
        m_updateComputerButtons();
        m_serverTrajectoryCheck->setEnabled(!m_computeCombo->currentData().toString().isEmpty());
    }
    connect(m_computeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        const QString host = m_computeCombo->currentData().toString();
        QSettings settings;
        settings.setValue(QStringLiteral("remote/host"), host);
        m_serverCommandEdit->setText(AddComputerDialog::defaultServerCommand(host));
        m_serverCommandEdit->setEnabled(!host.isEmpty());
        m_updateComputerButtons();
        m_serverTrajectoryCheck->setEnabled(!host.isEmpty());
        refreshGpuChoices();
        updateAdvancedToggles();   // server rows only for another computer
        layoutDoRow();
    });
    connect(addComputer, &QToolButton::clicked, this, [this] {
        AddComputerDialog dialog(this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        const remote::HostProfile p = dialog.profile();
        // the server command found by the test is the one to start with; later edits are stored per host
        QSettings().setValue(QStringLiteral("remote/serverCommand/") + p.name, p.effectiveServerCommand());
        AddComputerDialog::fillHostCombo(m_computeCombo, true, p.name);
        m_computeCombo->currentIndexChanged(m_computeCombo->currentIndex());
    });
    connect(m_editComputer, &QToolButton::clicked, this, [this] {
        const QString host = m_computeCombo->currentData().toString();
        const auto current = remote::HostProfiles::find(host);
        if (!current || !AddComputerDialog::isSavedComputer(host))
            return;
        AddComputerDialog dialog(this, current);
        if (dialog.exec() != QDialog::Accepted)
            return;
        const remote::HostProfile p = dialog.profile();
        // a server command typed or found in the dialog replaces the one stored for this computer
        QSettings().setValue(QStringLiteral("remote/serverCommand/") + p.name, p.effectiveServerCommand());
        AddComputerDialog::fillHostCombo(m_computeCombo, true, p.name);
        m_computeCombo->currentIndexChanged(m_computeCombo->currentIndex());
    });
    connect(m_removeComputer, &QToolButton::clicked, this, [this] {
        const QString host = m_computeCombo->currentData().toString();
        if (!AddComputerDialog::isSavedComputer(host))
            return;
        if (QMessageBox::question(this, tr("Remove computer"), tr("Remove '%1' from the list?").arg(host)) != QMessageBox::Yes)
            return;
        remote::HostProfiles::remove(host);
        QSettings().remove(QStringLiteral("remote/serverCommand/") + host);
        AddComputerDialog::fillHostCombo(m_computeCombo, true, QString());
        m_computeCombo->currentIndexChanged(m_computeCombo->currentIndex());
    });
    connect(m_serverCommandEdit, &QLineEdit::editingFinished, this, [this] {
        QSettings().setValue(QStringLiteral("remote/serverCommand/") + m_computeCombo->currentData().toString(),
            m_serverCommandEdit->text().trimmed());
    });
#else
    m_doRow1->addWidget(usingLabel);
    m_doRow1->addWidget(m_gpuCombo);
    m_doRow1->addStretch(1);
#endif
    m_doToggle = makeAdvancedToggle(m_doAdvanced, QStringLiteral("doAdvanced"));
    m_doRow1->addWidget(m_doToggle);
    column->addLayout(m_doRow1);
    column->addWidget(m_doRow2Host);
    refreshGpuChoices();  // local plugins, or the remembered computer's backends
    return bar;
}

// Claude Generated 2026 - Reactive GFN-FF parameters (curcuma "Reactive" PARAM
// category). Visible only for an MD run with GFN-FF in react mode; the values reach
// curcuma through controller["gfnff"]. The hysteresis defaults are deliberately
// asymmetric — formation is optimistic because a colliding pair must reach the
// formation radius against the non-bonded repulsion wall, retention is conservative
// because the bond's Gaussian well decays slowly. See
// external/curcuma/docs/GFNFF_REACT_TOPOLOGY.md.
QGroupBox* SimulationControlWidget::createReactiveGroup()
{
    m_reactGroup = new QGroupBox(tr("Reactive Topology"), this);
    auto* form = new QFormLayout(m_reactGroup);
    form->setContentsMargins(4, 4, 4, 4);
    form->setSpacing(4);

    m_reactFormSpin = new QDoubleSpinBox(this);
    m_reactFormSpin->setRange(1.0, 2.5);
    m_reactFormSpin->setSingleStep(0.05);
    m_reactFormSpin->setDecimals(2);
    m_reactFormSpin->setValue(1.6);
    m_reactFormSpin->setToolTip(tr("A non-bonded pair becomes a bond below this factor times the "
                                   "fat-scaled covalent radius sum. Optimistic on purpose: the pair "
                                   "must reach this radius against the non-bonded repulsion wall. "
                                   "Raising it much further turns strong hydrogen bonds into covalent bonds."));
    form->addRow(tr("Form factor:"), m_reactFormSpin);

    m_reactBreakSpin = new QDoubleSpinBox(this);
    m_reactBreakSpin->setRange(1.1, 4.0);
    m_reactBreakSpin->setSingleStep(0.1);
    m_reactBreakSpin->setDecimals(2);
    m_reactBreakSpin->setValue(2.6);
    m_reactBreakSpin->setToolTip(tr("An existing bond survives until it stretches past this factor. "
                                    "Conservative on purpose: the Gaussian bond well decays slowly, so "
                                    "breaking earlier deletes energy the pair still has. The gap to the "
                                    "form factor is the hysteresis that prevents flicker."));
    form->addRow(tr("Break factor:"), m_reactBreakSpin);

    m_reactCheckEverySpin = new QSpinBox(this);
    m_reactCheckEverySpin->setRange(1, 100);
    m_reactCheckEverySpin->setValue(5);
    m_reactCheckEverySpin->setToolTip(tr("Run the bond scan every N steps. The scan is O(N²) over atom pairs."));
    form->addRow(tr("Scan every:"), m_reactCheckEverySpin);

    m_reactRefractorySpin = new QSpinBox(this);
    m_reactRefractorySpin->setRange(0, 1000);
    m_reactRefractorySpin->setValue(10);
    m_reactRefractorySpin->setToolTip(tr("A pair whose bond just broke may not re-form for this many scans "
                                         "(0 = off). Interrupts the form/break cycle that otherwise pumps "
                                         "recombination energy through the thermostat."));
    form->addRow(tr("Refractory scans:"), m_reactRefractorySpin);

    m_reactValenceCapCheck = new QCheckBox(tr("Valence cap and neighbour limits"), this);
    m_reactValenceCapCheck->setChecked(true);
    m_reactValenceCapCheck->setToolTip(tr("Refuse a new bond once an atom has used its element valence plus "
                                          "one exchange slack, counting bond orders, and apply the per-element "
                                          "neighbour limits (N at most 1 N, O at most 1 O, C at most 3 C). "
                                          "Empirical, and it suppresses real chemistry too (azide, ozone, "
                                          "quaternary carbon); switch off to sample unconstrained formation."));
    form->addRow(QString(), m_reactValenceCapCheck);

    m_reactExchangeSpin = new QSpinBox(this);
    m_reactExchangeSpin->setRange(0, 1000);
    m_reactExchangeSpin->setValue(20);
    m_reactExchangeSpin->setToolTip(tr("An atom may stay above its nominal valence for this many scans before "
                                       "its weakest bond is broken (0 = off). Forces exchange intermediates, "
                                       "such as a hydrogen bridging two heavy atoms, to resolve instead of "
                                       "staying geometrically locked."));
    form->addRow(tr("Exchange scans:"), m_reactExchangeSpin);

    // The break radius must stay above the form radius, otherwise curcuma warns and
    // resets BOTH to its defaults — the silent loss of a user setting is worse than
    // a spin box that refuses the value.
    connect(m_reactFormSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
        [this](double form_factor) {
            m_reactBreakSpin->setMinimum(form_factor + 0.1);
        });
    m_reactBreakSpin->setMinimum(m_reactFormSpin->value() + 0.1);

    m_reactGroup->setVisible(false);
    return m_reactGroup;
}

// Claude Generated 2026 - Temperature Ramp group (extracted from setupUI). Drives
// the global setpoint through a multi-stage schedule; owns its +/- segment wiring.
CollapsibleSection* SimulationControlWidget::createTempRampSection()
{
    m_tempRampSection = new CollapsibleSection(tr("Temperature Ramp"), this);
    m_tempRampEnableCheck = m_tempRampSection->addSwitch(tr("Drive the global thermostat setpoint "
        "through a multi-stage schedule. Each segment ramps to a target either over N steps or "
        "until the measured temperature reaches it. Dragging the temperature slider during a run "
        "overrides the ramp."));
    auto* rampLay = new QVBoxLayout;
    rampLay->setSpacing(4);

    m_tempRampTable = new QTableWidget(0, 3, this);
    m_tempRampTable->setHorizontalHeaderLabels({ tr("Target (K)"), tr("Mode"), tr("Value") });
    m_tempRampTable->horizontalHeader()->setStretchLastSection(true);
    m_tempRampTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_tempRampTable->verticalHeader()->setVisible(false);
    m_tempRampTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tempRampTable->setMaximumHeight(150);
    m_tempRampTable->setToolTip(tr("Mode 'steps': ramp the setpoint to Target over <Value> integration steps.\n"
                                   "Mode 'reach': hold the setpoint at Target, advance once |<T>-Target| < Value K."));
    rampLay->addWidget(m_tempRampTable);

    auto* rampBtnRow = new QHBoxLayout;
    auto* rampAddBtn = new QPushButton(tr("+ Segment"), this);
    auto* rampDelBtn = new QPushButton(tr("− Segment"), this);
    rampBtnRow->addWidget(rampAddBtn);
    rampBtnRow->addWidget(rampDelBtn);
    rampBtnRow->addStretch(1);
    rampLay->addLayout(rampBtnRow);

    m_tempOverrideLabel = new QLabel(tr("⚠ ramp overridden by manual temperature"), this);
    m_tempOverrideLabel->setStyleSheet(QStringLiteral("color:#c47f00;"));
    m_tempOverrideLabel->setVisible(false);
    rampLay->addWidget(m_tempOverrideLabel);

    m_tempRampSection->setContentLayout(rampLay);

    connect(rampAddBtn, &QPushButton::clicked, this, [this]() {
        addRampSegmentRow(500.0, QStringLiteral("steps"), 5000.0);
        emit configChanged(buildConfig());
    });
    connect(rampDelBtn, &QPushButton::clicked, this, [this]() {
        const int row = m_tempRampTable->currentRow() >= 0
            ? m_tempRampTable->currentRow() : m_tempRampTable->rowCount() - 1;
        if (row >= 0)
            m_tempRampTable->removeRow(row);
        emit configChanged(buildConfig());
    });
    connect(m_tempRampEnableCheck, &QCheckBox::toggled, this,
        [this](bool on) {
            if (on && m_tempRampTable->rowCount() == 0)
                addRampSegmentRow(500.0, QStringLiteral("steps"), 5000.0);
        });
    connect(m_tempRampTable, &QTableWidget::cellChanged, this,
        [this](int, int) { emit configChanged(buildConfig()); });

    return m_tempRampSection;
}

// Claude Generated 2026 - Temperature Regions group (extracted from setupUI).
// Per-atom-subset thermostats; owns its +/- region wiring.
CollapsibleSection* SimulationControlWidget::createTempRegionSection()
{
    m_tempRegionSection = new CollapsibleSection(tr("Temperature Regions"), this);
    m_tempRegionEnableCheck = m_tempRegionSection->addSwitch(tr("Give atom subsets their own "
        "thermostat temperature. Off: every atom follows the global temperature."));
    auto* regOuter = new QVBoxLayout;
    regOuter->setSpacing(4);

    auto* regHelp = new QLabel(tr("Atom subsets with their own temperature. Atoms in no region "
        "follow the global temperature."), this);
    regHelp->setWordWrap(true);
    regOuter->addWidget(regHelp);

    m_tempRegionTable = new QTableWidget(0, 3, this);
    m_tempRegionTable->setHorizontalHeaderLabels({ tr("Atoms"), tr("Start T (K)"), tr("Schedule") });
    m_tempRegionTable->horizontalHeader()->setStretchLastSection(true);
    m_tempRegionTable->verticalHeader()->setVisible(false);
    m_tempRegionTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tempRegionTable->setMaximumHeight(150);
    m_tempRegionTable->setToolTip(tr("Atoms: selection like \"1:10,15\", \"F2\" (fragment), or \"-1\" (all).\n"
                                     "Schedule (optional): same grammar as the global ramp, e.g. \"800:steps:5000;300:reach:10\"."));
    regOuter->addWidget(m_tempRegionTable);

    auto* regBtnRow = new QHBoxLayout;
    auto* regAddBtn = new QPushButton(tr("+ Region"), this);
    auto* regDelBtn = new QPushButton(tr("− Region"), this);
    regBtnRow->addWidget(regAddBtn);
    regBtnRow->addWidget(regDelBtn);
    regBtnRow->addStretch(1);
    regOuter->addLayout(regBtnRow);

    connect(regAddBtn, &QPushButton::clicked, this, [this]() {
        addRegionRow(QStringLiteral("-1"), 300.0, QString());
        emit configChanged(buildConfig());
    });
    connect(regDelBtn, &QPushButton::clicked, this, [this]() {
        const int row = m_tempRegionTable->currentRow() >= 0
            ? m_tempRegionTable->currentRow() : m_tempRegionTable->rowCount() - 1;
        if (row >= 0)
            m_tempRegionTable->removeRow(row);
        emit configChanged(buildConfig());
    });
    connect(m_tempRegionTable, &QTableWidget::cellChanged, this,
        [this](int, int) { emit configChanged(buildConfig()); });
    connect(m_tempRegionEnableCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (on && m_tempRegionTable->rowCount() == 0)
            addRegionRow(QStringLiteral("-1"), 300.0, QString());
        emit configChanged(buildConfig());
    });

    m_tempRegionSection->setContentLayout(regOuter);
    return m_tempRegionSection;
}

// Claude Generated 2026 - RATTLE constraints (curcuma rattle: 0 off, 1 all bonds,
// 2 bonds to hydrogen only). The header switch is "off"; the combo picks 1 or 2.
CollapsibleSection* SimulationControlWidget::createRattleSection()
{
    m_rattleSection = new CollapsibleSection(tr("RATTLE Constraints"), this);
    m_rattleEnableCheck = m_rattleSection->addSwitch(tr("Constrain bond lengths (and optionally "
        "1-3 distances) with the RATTLE algorithm."));
    auto* rattleForm = new QFormLayout;

    m_rattleCombo = new QComboBox(this);
    m_rattleCombo->addItem(tr("All bonds"), 1);
    m_rattleCombo->addItem(tr("Bonds to hydrogen only"), 2);
    m_rattleCombo->setToolTip(tr("Which bonds are constrained (curcuma rattle 1 or 2)."));
    rattleForm->addRow(tr("Bonds:"), m_rattleCombo);

    m_rattle12Check = new QCheckBox(tr("Constrain 1-2 bonds"), this);
    m_rattle12Check->setChecked(true);
    rattleForm->addRow("", m_rattle12Check);

    m_rattle13Check = new QCheckBox(tr("Constrain 1-3 angles"), this);
    m_rattle13Check->setChecked(false);
    rattleForm->addRow("", m_rattle13Check);

    m_rattleTol12Spin = new QDoubleSpinBox(this);
    m_rattleTol12Spin->setRange(1e-10, 1e-1);
    m_rattleTol12Spin->setDecimals(8);
    m_rattleTol12Spin->setSingleStep(1e-5);
    m_rattleTol12Spin->setValue(1e-4);
    m_rattleTol12Spin->setToolTip(tr("Tolerance for 1-2 bond constraints (Bohr²)"));
    rattleForm->addRow(tr("Tol 1-2:"), m_rattleTol12Spin);

    m_rattleTol13Spin = new QDoubleSpinBox(this);
    m_rattleTol13Spin->setRange(1e-10, 1e-1);
    m_rattleTol13Spin->setDecimals(8);
    m_rattleTol13Spin->setSingleStep(1e-4);
    m_rattleTol13Spin->setValue(1e-3);
    m_rattleTol13Spin->setToolTip(tr("Tolerance for 1-3 angle constraints (Bohr²)"));
    rattleForm->addRow(tr("Tol 1-3:"), m_rattleTol13Spin);

    m_rattleMaxIterSpin = new QSpinBox(this);
    m_rattleMaxIterSpin->setRange(1, 1000);
    m_rattleMaxIterSpin->setValue(100);
    m_rattleMaxIterSpin->setToolTip(tr("Maximum RATTLE iterations per MD step"));
    rattleForm->addRow(tr("Max iter:"), m_rattleMaxIterSpin);

    m_rattleSection->setContentLayout(rattleForm);
    return m_rattleSection;
}

// Claude Generated 2026 (Calculation panel redesign) - Do advanced: how a run is paced and what
// it writes (speed, snapshot stride, GPU, trajectory, timing), the server rows of a remote
// computer (added by createDoBar) and the interactive grab. Collapsed by default.
QWidget* SimulationControlWidget::createDoAdvanced()
{
    m_doAdvanced = new QWidget(this);
    auto* column = new QVBoxLayout(m_doAdvanced);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(6);

    m_doForm = new QFormLayout;
    m_doForm->setContentsMargins(0, 0, 0, 0);
    // Claude Generated 2026 - threads of the calculation qurcuma runs itself (MD, optimisation, single
    // point with orbitals, charges, NCI analysis). Not the toolbar's "External threads", which only sets
    // OMP_NUM_THREADS of an external program. Auto: methodcatalog::resolvedThreads.
    m_threadsSpin = new QSpinBox(this);
    m_threadsSpin->setRange(0, qMax(1, QThread::idealThreadCount()));
    m_threadsSpin->setValue(0);
    m_threadsSpin->setSpecialValueText(tr("Auto"));
    m_threadsSpin->setToolTip(tr("CPU threads for the calculations qurcuma runs itself: MD, optimisation, "
                                 "single point and orbitals, charge colouring, interaction analysis.\n"
                                 "Auto: %1\n"
                                 "On another computer the server applies the value to its own cores.\n"
                                 "The toolbar's \"External threads\" is a different setting: it only applies "
                                 "to an external program started there.").arg(methodcatalog::autoThreadsRule()));
    m_doForm->addRow(tr("Threads:"), m_threadsSpin);
    // Speed and stride (MD/Opt only). For MD the speed throttles the auto-run emit cadence; for
    // Opt also the Step button's re-arm rate, so "max XXX FPS" holds for click-driven steps.
    m_fpsLimitSpin = new QSpinBox(this);
    m_fpsLimitSpin->setRange(1, 240);
    m_fpsLimitSpin->setValue(30);
    m_fpsLimitSpin->setSuffix(tr(" fps"));
    m_fpsLimitSpin->setToolTip(tr("Maximum steps/iterations emitted per second "
                                  "(throttles the auto-run cadence and the Step button rate)"));
    m_doForm->addRow(tr("Speed:"), m_fpsLimitSpin);
    // Auto-snapshot stride: 0 = off, N > 0 = every N steps. Lives here (not in the Snapshots
    // tab) because it controls how the run produces snapshots.
    m_strideSpin = new QSpinBox(this);
    m_strideSpin->setRange(0, 10000);
    m_strideSpin->setValue(0);
    m_strideSpin->setSuffix(tr(" steps"));
    m_strideSpin->setSpecialValueText(tr("off"));
    m_strideSpin->setToolTip(tr("Automatically take a snapshot every N simulation steps/iterations. 0 = off."));
    m_doForm->addRow(tr("Snapshot every:"), m_strideSpin);
    m_writeTrjCheck = new QCheckBox(tr("Write .trj.xyz"), this);
    m_doForm->addRow(QString(), m_writeTrjCheck);
    m_perfCheck = new QCheckBox(tr("Performance analysis"), this);
    m_doForm->addRow(QString(), m_perfCheck);
    column->addLayout(m_doForm);

    m_grabSection = createGrabSection();
    column->addWidget(m_grabSection);
    return m_doAdvanced;
}

QToolButton* SimulationControlWidget::makeAdvancedToggle(QWidget* content, const QString& key)
{
    auto* toggle = new QToolButton(this);
    toggle->setText(tr("Advanced"));
    toggle->setCheckable(true);
    toggle->setAutoRaise(true);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setToolTip(tr("Advanced: show or hide the further settings of this row."));
    const QString settingsKey = QStringLiteral("ui/calculation/") + key;
    const bool open = QSettings().value(settingsKey, false).toBool();
    toggle->setChecked(open);
    toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    content->setVisible(open);
    connect(toggle, &QToolButton::toggled, this, [this, toggle, content, settingsKey](bool on) {
        toggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        content->setVisible(on && !toggle->isHidden());
        QSettings().setValue(settingsKey, on);
        if (on && content->parentWidget()) {
            // Bring the opened part into view inside its scroll area.
            QTimer::singleShot(0, content, [content] {
                for (QWidget* w = content->parentWidget(); w; w = w->parentWidget())
                    if (auto* area = qobject_cast<QScrollArea*>(w)) {
                        area->ensureWidgetVisible(content, 0, 0);
                        break;
                    }
            });
        }
    });
    return toggle;
}

// Claude Generated 2026 - Interactive grab (viewer-side force on dragged atoms).
// Collapsed by default; the stiffness preset sets α and the shell depth.
CollapsibleSection* SimulationControlWidget::createGrabSection()
{
    auto* section = new CollapsibleSection(tr("Interactive Grab"), this);
    auto* grabForm = new QFormLayout;

    m_grabStrengthSpin = new QDoubleSpinBox(this);
    m_grabStrengthSpin->setRange(1e-4, 10.0);
    m_grabStrengthSpin->setDecimals(4);
    m_grabStrengthSpin->setSingleStep(0.01);
    m_grabStrengthSpin->setValue(0.1);
    m_grabStrengthSpin->setToolTip(tr("World-space force per screen pixel (Eh/Bohr), Angstrom-to-Bohr corrected"));
    grabForm->addRow(tr("Strength:"), m_grabStrengthSpin);

    // Stiffness presets — map coupled α + maxShells to physical behaviour
    m_grabPresetCombo = new QComboBox(this);
    m_grabPresetCombo->addItem(tr("Soft (local drag)"), 0);   // α=0.2, shells=unlimited
    m_grabPresetCombo->addItem(tr("Balanced"), 1);           // α=0.4, shells=3
    m_grabPresetCombo->addItem(tr("Stiff (rigid pull)"), 2);  // α=0.8, shells=1
    m_grabPresetCombo->setCurrentIndex(1);  // Balanced default
    m_grabPresetCombo->setToolTip(tr("Force propagation: Soft affects only nearest neighbours, "
                                     "Stiff pulls the whole fragment as a unit"));
    grabForm->addRow(tr("Stiffness:"), m_grabPresetCombo);

    m_grabAlphaSpin = new QDoubleSpinBox(this);
    m_grabAlphaSpin->setRange(0.0, 1.0);
    m_grabAlphaSpin->setDecimals(2);
    m_grabAlphaSpin->setSingleStep(0.05);
    m_grabAlphaSpin->setValue(0.4);
    m_grabAlphaSpin->setToolTip(tr("Shell decay factor α^depth (0 = only grabbed atom, 1 = uniform)"));
    grabForm->addRow(tr("α decay:"), m_grabAlphaSpin);

    m_grabMaxShellsSpin = new QSpinBox(this);
    m_grabMaxShellsSpin->setRange(-1, 20);
    m_grabMaxShellsSpin->setValue(3);
    m_grabMaxShellsSpin->setSpecialValueText(tr("∞"));
    m_grabMaxShellsSpin->setToolTip(tr("Max BFS depth for force propagation (-1 = unlimited)"));
    grabForm->addRow(tr("Max shells:"), m_grabMaxShellsSpin);

    section->setContentLayout(grabForm);
    section->setExpanded(false);
    return section;
}

namespace {
/// Scroll area whose preferred height is that of its content, so the result area below the Do
/// row takes only the room it needs and shrinks (and scrolls) when the dock is short.
/// Claude Generated 2026 (Calculation panel redesign).
class FitScrollArea : public QScrollArea {
public:
    using QScrollArea::QScrollArea;
    QSize sizeHint() const override
    {
        const QSize base = QScrollArea::sizeHint();
        if (!widget())
            return base;
        // Word-wrapped labels: the height at the current width, not at the preferred width.
        const int w = viewport()->width();
        const int h = (w > 0 && widget()->hasHeightForWidth()) ? widget()->heightForWidth(w)
                                                               : widget()->sizeHint().height();
        return QSize(base.width(), h + 2 * frameWidth());
    }
    QSize minimumSizeHint() const override
    {
        return QSize(QScrollArea::minimumSizeHint().width(), qMin(sizeHint().height(), 3 * fontMetrics().height()));
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QScrollArea::resizeEvent(event);
        if (event->oldSize().width() != event->size().width())
            updateGeometry();   // the wrapped height changes with the width
    }
};
}

// Claude Generated 2026 (Calculation panel redesign) - What: the task and its main setting
// (Opt: solver; MD: temperature and steps; SP: what it gives), the rest behind Advanced.
QWidget* SimulationControlWidget::createWhatBlock()
{
    auto* block = new QWidget(this);
    auto* column = new QVBoxLayout(block);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);

    // One Task combo for every calculation of the panel. Monte Carlo is listed but disabled
    // until curcuma's Casino has a step API (WP compute unification U1).
    m_modeCombo = new QComboBox(this);
    m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_modeCombo->setMinimumContentsLength(8);
    m_modeCombo->addItem(tr("Molecular dynamics"),
        static_cast<int>(SimulationConfig::Mode::MolecularDynamics));
    m_modeCombo->addItem(tr("Geometry optimisation"),
        static_cast<int>(SimulationConfig::Mode::GeometryOptimization));
    m_modeCombo->addItem(tr("Single point"),
        static_cast<int>(SimulationConfig::Mode::SinglePoint));
    m_modeCombo->addItem(tr("Monte Carlo (not available yet)"),
        static_cast<int>(SimulationConfig::Mode::MonteCarlo));
    if (auto* model = qobject_cast<QStandardItemModel*>(m_modeCombo->model())) {
        QStandardItem* mc = model->item(m_modeCombo->count() - 1);
        mc->setEnabled(false);
        mc->setToolTip(tr("curcuma's Monte Carlo (casino) runs as a batch without a step callback; "
                          "qurcuma will offer it once it can be shown live."));
    }
    m_modeCombo->setToolTip(tr("What to calculate: molecular dynamics, a geometry optimisation, or a "
                               "single point (energy, charges and optionally orbitals) of the shown structure."));
    // Recipe ▾ next to the task: named protocols (recipe.h); the menu is MainWindow's
    // (setRecipeMenu), shared with Simulation ▸ Recipe.
    m_recipeButton = new QToolButton(this);
    m_recipeButton->setText(tr("Recipe"));
    m_recipeButton->setPopupMode(QToolButton::InstantPopup);
    m_recipeButton->setToolTip(tr("Apply a named simulation protocol (mode, temperature control, "
                                  "time step, run length, constraints, bias, walls). Method, "
                                  "charge and unpaired electrons stay as they are."));
    auto* taskLabel = new QLabel(tr("Task:"), this);
    taskLabel->setObjectName(QStringLiteral("calcRowLabel"));
    auto* taskRow = new QHBoxLayout;
    taskRow->setContentsMargins(0, 0, 0, 0);
    taskRow->addWidget(taskLabel);
    taskRow->addWidget(m_modeCombo, 1);
    taskRow->addWidget(m_recipeButton);
    column->addLayout(taskRow);

    createMdWidgets();
    createOptWidgets();
    column->addWidget(m_optMain);
    column->addWidget(m_mdMain);
    // Task SP: what it gives with the current method, and where it runs.
    m_spNoteLabel = new QLabel(this);
    m_spNoteLabel->setWordWrap(true);
    m_spNoteLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    column->addWidget(m_spNoteLabel);
    for (QLabel* summary : { m_mdSummary, m_optSummary }) {
        summary->setWordWrap(true);
        summary->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
        summary->setToolTip(tr("Set under Advanced of this row."));
    }

    m_whatAdvanced = new QWidget(this);
    auto* advColumn = new QVBoxLayout(m_whatAdvanced);
    advColumn->setContentsMargins(0, 0, 0, 0);
    advColumn->setSpacing(6);
    advColumn->addWidget(m_mdAdvanced);
    advColumn->addWidget(m_optAdvanced);
    advColumn->addWidget(createHoldSection());   // Claude Generated (Dec 2026) - MD and Opt
    m_whatToggle = makeAdvancedToggle(m_whatAdvanced, QStringLiteral("whatAdvanced"));
    taskRow->addWidget(m_whatToggle);
    column->addWidget(m_whatAdvanced);
    return block;
}

// Claude Generated 2026 (Calculation panel redesign) - below the Do row: run state, the
// modified marker with Save/Reset, the status line, and the results (single point, reaction
// events of a reactive run, the remote session directory).
QWidget* SimulationControlWidget::createResultArea()
{
    auto* area = new QWidget(this);
    auto* column = new QVBoxLayout(area);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);

    auto* stateRow = new QHBoxLayout;
    stateRow->setSpacing(4);
    // State pill: ● Running / ⏸ Paused / ● Finished / ○ Ready
    m_stateLabel = new QLabel(this);
    m_stateLabel->setTextFormat(Qt::RichText);
    m_stateLabel->setStyleSheet("color: gray; font-weight: 600;");
    stateRow->addWidget(m_stateLabel);
    stateRow->addSpacing(8);
    m_modifiedLabel = new QLabel(this);
    m_modifiedLabel->setTextFormat(Qt::RichText);
    m_modifiedLabel->setText(
        QStringLiteral("<span style='color:#d35400; font-weight:600;'>● Modified</span>"));
    m_modifiedLabel->setVisible(false);
    m_modifiedLabel->setToolTip(tr("On-screen structure differs from the source file"));
    stateRow->addWidget(m_modifiedLabel);
    stateRow->addStretch(1);
    auto makeSmallButton = [this](const QString& text, const QString& tooltip) {
        auto* b = new QToolButton(this);
        b->setText(text);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        b->setFixedSize(30, 26);
        b->setToolTip(tooltip);
        return b;
    };
    m_saveBtn = makeSmallButton(QStringLiteral("💾"), tr("Save the modified structure"));
    m_saveBtn->setEnabled(false);  // enabled only when structure is modified
    m_resetBtn = makeSmallButton(QStringLiteral("↩"), tr("Reset to the original structure"));
    m_resetBtn->setEnabled(false); // enabled when at least one snapshot is available
    stateRow->addWidget(m_saveBtn);
    stateRow->addWidget(m_resetBtn);
    column->addLayout(stateRow);

    m_statusLabel = new QLabel(tr("Ready"), this);
    m_statusLabel->setTextFormat(Qt::RichText);
    m_statusLabel->setStyleSheet("color: gray; font-size: 11px;");
    m_statusLabel->setWordWrap(true);
    column->addWidget(m_statusLabel);
#if defined(QURCUMA_REMOTE) && defined(USE_SFTP)
    // After a remote run: open its session directory in the Remote segment of the Project dock
    // (SFTP browser). Hidden until a run reported its session directory.
    m_showResultsButton = new QPushButton(tr("Show results in Remote"), this);
    m_showResultsButton->setFlat(true);
    m_showResultsButton->setIcon(QIcon::fromTheme(QStringLiteral("folder-remote")));
    m_showResultsButton->setVisible(false);
    connect(m_showResultsButton, &QPushButton::clicked, this, [this]() {
        emit showRemoteResultsRequested(m_resultsComputer, m_resultsDir);
    });
    column->addWidget(m_showResultsButton, 0, Qt::AlignLeft);
#endif

    // Single point result (WP compute unification U1).
    m_spResultBox = new QWidget(this);
    auto* spColumn = new QVBoxLayout(m_spResultBox);
    spColumn->setContentsMargins(0, 0, 0, 0);
    m_spResultLabel = new QLabel(m_spResultBox);
    m_spResultLabel->setWordWrap(true);
    m_spResultLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_spResultLabel->hide();
    spColumn->addWidget(m_spResultLabel);
    m_spShowOrbitalsButton = new QPushButton(tr("Show in Orbitals panel"), m_spResultBox);
    m_spShowOrbitalsButton->setFlat(true);
    m_spShowOrbitalsButton->hide();
    connect(m_spShowOrbitalsButton, &QPushButton::clicked, this, &SimulationControlWidget::showOrbitalsRequested);
    spColumn->addWidget(m_spShowOrbitalsButton, 0, Qt::AlignLeft);
    m_spResultBox->setVisible(false);
    column->addWidget(m_spResultBox);

    column->addWidget(createReactEventsGroup());  // MD, GFN-FF, Topology = Reactive
    return area;
}

void SimulationControlWidget::setupUI()
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(4, 4, 4, 4);
    outer->setSpacing(2);

    // What and How scroll; the Do row below them never does, so ▶ stays reachable however much
    // is expanded above.
    // Both scroll areas are as tall as their content, with the free room below everything: the
    // Do row follows the rows above it and only sticks to the bottom when they overflow.
    auto* scroll = new FitScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    m_topScroll = scroll;
    auto* inner = new QWidget(scroll);
    auto* innerLayout = new QVBoxLayout(inner);
    innerLayout->setContentsMargins(0, 0, 0, 0);
    innerLayout->setSpacing(6);
    innerLayout->addWidget(createWhatBlock());
    auto line = [this]() {
        auto* l = new QFrame(this);
        l->setFrameShape(QFrame::HLine);
        l->setFrameShadow(QFrame::Sunken);
        return l;
    };
    innerLayout->addWidget(line());
    innerLayout->addWidget(createHowBlock());
    scroll->setWidget(inner);
    inner->installEventFilter(this);   // a change of its content resizes the area (eventFilter)
    outer->addWidget(scroll, 0);

    // The row labels "Task:" and "Method:" share one width, so the combos line up.
    int labelWidth = 0;
    const auto rowLabels = findChildren<QLabel*>(QStringLiteral("calcRowLabel"));
    for (QLabel* l : rowLabels)
        labelWidth = qMax(labelWidth, l->sizeHint().width());
    for (QLabel* l : rowLabels)
        l->setFixedWidth(labelWidth);

    outer->addWidget(line());
    createDoAdvanced();              // before the bar: its toggle and the server rows need it
    outer->addWidget(createDoBar());

    // Do advanced, then a rule, then state and results: only as tall as the content.
    m_bottomScroll = new FitScrollArea(this);
    m_bottomScroll->setWidgetResizable(true);
    m_bottomScroll->setFrameShape(QFrame::NoFrame);
    m_bottomScroll->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* bottom = new QWidget(m_bottomScroll);
    auto* bottomLayout = new QVBoxLayout(bottom);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(4);
    bottomLayout->addWidget(m_doAdvanced);
    bottomLayout->addWidget(line());
    bottomLayout->addWidget(createResultArea());
    m_bottomScroll->setWidget(bottom);
    bottom->installEventFilter(this);   // a change of its content resizes the area (eventFilter)
    outer->addWidget(m_bottomScroll, 0);
    outer->addStretch(1);

    // Initial state pill
    setState(tr("○ Ready"), "gray");

    // Claude Generated 2026 - wire the in-dock save button to the public signal.
    connect(m_saveBtn, &QToolButton::clicked,
            this, &SimulationControlWidget::saveStructureRequested);
    // Claude Generated 2026 - wire the in-dock reset button to the public signal.
    // Reset always restores the first snapshot (index 0), which is captured
    // automatically when a molecule is loaded.
    connect(m_resetBtn, &QToolButton::clicked,
            this, [this]() { emit resetStructureRequested(0); });

    // The task the operator chose last, else a single point (lessons and recipes bring their own).
    {
        const int remembered = QSettings().value(QStringLiteral("ui/calculation/task"),
            static_cast<int>(SimulationConfig::Mode::SinglePoint)).toInt();
        int index = m_modeCombo->findData(remembered);
        if (index < 0 || remembered == static_cast<int>(SimulationConfig::Mode::MonteCarlo))
            index = m_modeCombo->findData(static_cast<int>(SimulationConfig::Mode::SinglePoint));
        m_modeCombo->setCurrentIndex(index);
    }

    // ---- Connections ----
    setupConnections();
}

bool SimulationControlWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::LayoutRequest) {
        if (m_bottomScroll && watched == m_bottomScroll->widget())
            m_bottomScroll->updateGeometry();
        if (m_topScroll && watched == m_topScroll->widget())
            m_topScroll->updateGeometry();
    }
    return QWidget::eventFilter(watched, event);
}

void SimulationControlWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    layoutDoRow();
}

void SimulationControlWidget::layoutDoRow()
{
    // Narrow dock: the Advanced toggles show their arrow only (the tooltip keeps the name).
    const bool compact = contentsRect().width() < 400;
    for (QToolButton* t : { m_whatToggle, m_howToggle, m_doToggle })
        if (t)
            t->setToolButtonStyle(compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    if (!m_computeHost || !m_doRow1 || !m_doToggle)
        return;
    const int buttons = 4 * 34 + 3 * m_doRow1->spacing() + 6;
    const int need = buttons + m_computeHost->minimumSizeHint().width()
        + m_doToggle->sizeHint().width() + 4 * m_doRow1->spacing() + 8;
    const int avail = contentsRect().width() - 8;
    const bool inRow1 = m_doRow1->indexOf(m_computeHost) >= 0;
    if (need > avail && inRow1) {
        m_doRow1->removeWidget(m_computeHost);
        m_doRow1->insertStretch(m_doRow1->indexOf(m_doToggle), 1);
        m_doRow2->addWidget(m_computeHost, 1);
        m_doRow2Host->setVisible(true);
    } else if (need <= avail && !inRow1) {
        m_doRow2->removeWidget(m_computeHost);
        m_doRow2Host->setVisible(false);
        // drop the stretch that stood in for the computer
        for (int i = 0; i < m_doRow1->count(); ++i)
            if (m_doRow1->itemAt(i)->spacerItem() && m_doRow1->itemAt(i)->spacerItem()->expandingDirections() & Qt::Horizontal) {
                delete m_doRow1->takeAt(i);
                break;
            }
        m_doRow1->insertWidget(m_doRow1->indexOf(m_doToggle), m_computeHost, 1);
    }
}

// Claude Generated 2026 - WP T1 rest: signal wiring extracted from setupUI() so the
// latter stays at composition altitude. All connect() targets are m_* members; the
// helper lambdas (notifyConfig/updateThermostatRows/notifyGrab/markCustom) are local.
void SimulationControlWidget::setupConnections()
{
    connect(m_startBtn, &QToolButton::clicked, this, &SimulationControlWidget::onStartClicked);
    connect(m_pauseBtn, &QToolButton::clicked, this, &SimulationControlWidget::onPauseClicked);
    connect(m_stepBtn, &QToolButton::clicked, this, &SimulationControlWidget::onStepClicked);
    connect(m_stopBtn, &QToolButton::clicked, this, &SimulationControlWidget::onStopClicked);
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, &SimulationControlWidget::onModeChanged);

    auto notifyConfig = [this]() { emit configChanged(buildConfig()); };
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_methodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_basisCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    // Claude Generated 2026 - the QM cost note follows the basis and the thread count.
    connect(m_basisCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SimulationControlWidget::updateQmCostNote);
    connect(m_threadsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_threadsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, &SimulationControlWidget::updateQmCostNote);
    connect(m_chargeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_spinSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_topologyModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    for (QDoubleSpinBox* s : { m_reactFormSpin, m_reactBreakSpin })
        connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    for (QSpinBox* s : { m_reactCheckEverySpin, m_reactRefractorySpin, m_reactExchangeSpin })
        connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_reactValenceCapCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_rattleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_optimizerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    // Temperature slider: stays live during a run. A drag emits temperatureChanged() (forwarded
    // to the worker) and, while running, flags the ramp as overridden. Claude Generated 2026.
    connect(m_tempSlider, &TemperatureSlider::valueChanged, this, [this](double t) {
        emit temperatureChanged(t);
        if (m_running && m_tempOverrideLabel && m_tempRampEnableCheck->isChecked())
            m_tempOverrideLabel->setVisible(true);
        emit configChanged(buildConfig());
    });
    connect(m_tempSlider, &TemperatureSlider::rangeChanged, this, &SimulationControlWidget::temperatureRangeChanged);
    // Thermostat: show only the params the chosen type reads. Claude Generated 2026.
    connect(m_thermostatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        [this](int) { updateThermostatRows(); emit configChanged(buildConfig()); });
    connect(m_couplingSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_andersenProbSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_noseChainSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    updateThermostatRows();
    connect(m_timestepSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_stepsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_maxIterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_fpsLimitSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_hmassSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_gpuCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_writeTrjCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_perfCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_convergenceSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_energyConvergenceSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_optKeepParamsCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_freezeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_freezeEdit, &QLineEdit::editingFinished, this, notifyConfig);
    connect(m_rattleEnableCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_rattleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_rattle12Check, &QCheckBox::toggled, this, notifyConfig);
    connect(m_rattle13Check, &QCheckBox::toggled, this, notifyConfig);
    connect(m_rattleTol12Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_rattleTol13Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_rattleMaxIterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);

    // Claude Generated 2026 - RMSD-MTD: notify on every parameter change.
    connect(m_rmsdMtdEnableCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_rmsdMtdKSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_rmsdMtdAlphaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_rmsdMtdAtomsEdit, &QLineEdit::textChanged, this, notifyConfig);
    connect(m_rmsdMtdRefFileEdit, &QLineEdit::textChanged, this, notifyConfig);
    connect(m_rmsdMtdMaxGaussiansSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_rmsdMtdMaxHeightSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyConfig);
    connect(m_rmsdMtdStrideSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_rmsdMtdRdepSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_rmsdMtdWtmtdCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_rmsdMtdDtSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_rmsdMtdFreezeCheck, &QCheckBox::toggled, this, notifyConfig);

    // Claude Generated 2026 - Confinement walls: notify on every parameter change.
    connect(m_wallEnableCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_tempRampEnableCheck, &QCheckBox::toggled, this, notifyConfig);
    connect(m_wallTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_wallPotentialCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notifyConfig);
    connect(m_wallRadiusSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_wallXminSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_wallXmaxSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_wallYminSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_wallYmaxSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_wallZminSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    connect(m_wallZmaxSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyConfig);
    // Wall temp/beta sliders: emit live signals (forwarded to worker) + notify config.
    connect(m_wallTempSlider, &TemperatureSlider::valueChanged, this, [this](double v) {
        emit wallTempChanged(v);
        emit configChanged(buildConfig());
    });
    connect(m_wallBetaSlider, &TemperatureSlider::valueChanged, this, [this](double v) {
        emit wallBetaChanged(v);
        emit configChanged(buildConfig());
    });

    // Claude Generated 2026 - RMSD-MTD: ΔT only counts with well-tempered reporting.
    connect(m_rmsdMtdWtmtdCheck, &QCheckBox::toggled, this,
        [this](bool on) { m_rmsdMtdDtSpin->setEnabled(on); });

    // Claude Generated 2026 - Confinement walls: all rows stay visible regardless of
    // geometry — the geometry combo decides which curcuma actually uses (rect bounds
    // vs spheric radius) and which the 3D viewer draws. The violation line is only
    // meaningful while walls are on.
    connect(m_wallEnableCheck, &QCheckBox::toggled, this,
        [this](bool on) { if (!on) m_wallStatusLabel->clear(); });

    auto notifyGrab = [this]() {
        emit grabSettingsChanged(m_grabStrengthSpin->value(),
            m_grabAlphaSpin->value(), m_grabMaxShellsSpin->value());
    };
    connect(m_grabStrengthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyGrab);
    connect(m_grabAlphaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notifyGrab);
    connect(m_grabMaxShellsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, notifyGrab);

    // Preset → alpha + maxShells
    connect(m_grabPresetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        [this](int index) {
            static constexpr double alphas[] = { 0.2, 0.4, 0.8 };
            static constexpr int shells[] = { -1, 3, 1 };  // -1 = unlimited
            if (index >= 0 && index < 3) {
                m_grabAlphaSpin->setValue(alphas[index]);
                m_grabMaxShellsSpin->setValue(shells[index]);
            }
        });

    // Spinbox manual change → switch preset to "custom" (deselect)
    auto markCustom = [this]() {
        m_grabPresetCombo->blockSignals(true);
        m_grabPresetCombo->setCurrentIndex(-1);
        m_grabPresetCombo->blockSignals(false);
    };
    connect(m_grabAlphaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, markCustom);
    connect(m_grabMaxShellsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, markCustom);

    // Show the topology mode only for GFN-FF (the row, label included), and the
    // reactive groups only for a reactive GFN-FF MD run.
    connect(m_methodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        [this](int /*index*/) {
            updateMethodRows();
            updateReactEventsVisibility();
        });
    connect(m_topologyModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        &SimulationControlWidget::updateReactEventsVisibility);

    // Claude Generated 2026 (WP compute unification U1/U2) - charge/spin warning
    // and the note on where a single point runs.
    connect(m_methodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        &SimulationControlWidget::updateChargeSpinWarning);
    connect(m_chargeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
        &SimulationControlWidget::updateChargeSpinWarning);
    connect(m_spinSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
        &SimulationControlWidget::updateChargeSpinWarning);
#ifdef QURCUMA_REMOTE
    if (m_computeCombo)
        connect(m_computeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &SimulationControlWidget::updateSinglePointNote);
#endif
    // Claude Generated 2026 (Calculation panel redesign) - what a single point gives depends on
    // the method; the task the operator picks (not one a lesson or recipe sets) is remembered.
    connect(m_methodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        &SimulationControlWidget::updateSinglePointNote);
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        QSettings().setValue(QStringLiteral("ui/calculation/task"), m_modeCombo->currentData().toInt());
    });
    connect(this, &SimulationControlWidget::configChanged, this, &SimulationControlWidget::updateTaskSummary);

    updateThermostatRows();
    updateMethodRows();
    onModeChanged(m_modeCombo->currentIndex());
    updateChargeSpinWarning();
    updateTaskSummary();
}

SimulationConfig::Mode SimulationControlWidget::currentTask() const
{
    return m_modeCombo ? static_cast<SimulationConfig::Mode>(m_modeCombo->currentData().toInt())
                       : SimulationConfig::Mode::MolecularDynamics;
}

bool SimulationControlWidget::rebuildMethodCombo(const QString& wanted)
{
    if (!m_methodCombo)
        return false;
    const QString before = m_methodCombo->currentData().toString();
    const QString want = wanted.isEmpty() ? before : wanted;
    const SimulationConfig::Mode task = currentTask();
    const QStringList keys = methodcatalog::offered(task,
        [this](const QString& key) { return m_compiledMethods.contains(key); });

    const QSignalBlocker block(m_methodCombo);
    m_methodCombo->clear();
    for (const QString& key : keys) {
        const methodcatalog::MethodInfo* m = methodcatalog::find(key);
        m_methodCombo->addItem(m->label, key);
        QStringList tip;
        tip << (m->gradient ? tr("forces: MD and optimisation") : tr("no forces: single point only"));
        if (m->orbitals)
            tip << tr("orbitals and density");
        tip << (m->charge == methodcatalog::Honoured::Yes ? tr("uses charge and unpaired electrons")
                                                          : tr("charge/unpaired electrons: see the warning"));
        if (!m->note.isEmpty())
            tip << m->note;
        m_methodCombo->setItemData(m_methodCombo->count() - 1, tip.join(QStringLiteral("\n")), Qt::ToolTipRole);
    }
    int index = m_methodCombo->findData(want);
    if (index < 0) {
        index = m_methodCombo->findData(methodcatalog::fallbackMethod());
        if (index < 0)
            index = 0;
        if (!want.isEmpty() && m_statusLabel && index < m_methodCombo->count()) {
            const methodcatalog::MethodInfo* w = methodcatalog::find(want);
            m_statusLabel->setText(tr("%1 is not available for this task (or not in this build); using %2.")
                                       .arg(w ? w->label : want, m_methodCombo->itemText(index)));
        }
    }
    m_methodCombo->setCurrentIndex(index);
    return m_methodCombo->currentData().toString() != before;
}

// Claude Generated 2026 (Calculation panel redesign) - a field is shown only when the method uses
// the value (methodcatalog: not Honoured::No); a value that stays set behind a hidden field is
// named in the notice line, with a link that sets it to 0, so it is never ignored silently.
void SimulationControlWidget::updateChargeSpinWarning()
{
    if (!m_chargeSpinWarning || !m_methodCombo)
        return;
    const QString key = m_methodCombo->currentData().toString();
    if (m_chargeBox)
        m_chargeBox->setVisible(methodcatalog::usesCharge(key));
    if (m_spinBox)
        m_spinBox->setVisible(methodcatalog::usesSpin(key));
    const QString text = methodcatalog::chargeSpinWarning(key, m_chargeSpin->value(), m_spinSpin->value());
    QStringList hidden;
    if (m_chargeBox && m_chargeBox->isHidden() && m_chargeSpin->value() != 0)
        hidden << tr("charge %1").arg(m_chargeSpin->value() > 0 ? QStringLiteral("+%1").arg(m_chargeSpin->value())
                                                                : QString::number(m_chargeSpin->value()));
    if (m_spinBox && m_spinBox->isHidden() && m_spinSpin->value() != 0)
        hidden << tr("%n unpaired electron(s)", nullptr, m_spinSpin->value());
    QString html;
    if (!hidden.isEmpty())
        html = tr("Still set: %1. ").arg(hidden.join(tr(" and "))).toHtmlEscaped();
    if (!text.isEmpty())
        html += text.toHtmlEscaped();
    if (!hidden.isEmpty())
        html += QStringLiteral(" <a href=\"reset\">%1</a>").arg(tr("Set to 0"));
    m_chargeSpinWarning->setText(html.isEmpty() ? QString() : QStringLiteral("⚠ ") + html);
    m_chargeSpinWarning->setVisible(!html.isEmpty());
}

void SimulationControlWidget::updateSinglePointNote()
{
    if (!m_spNoteLabel)
        return;
    const methodcatalog::MethodInfo* m = methodcatalog::find(m_methodCombo ? m_methodCombo->currentData().toString() : QString());
    QString note = (m && m->orbitals) ? tr("Energy, charges, orbitals and electron density.")
                                      : tr("Energy and charges.");
    note += QLatin1Char(' ') + tr("The structure is not changed.");
#ifdef QURCUMA_REMOTE
    if (m_computeCombo && !m_computeCombo->currentData().toString().isEmpty())
        note += QLatin1Char(' ') + tr("Single points always run on this computer for now, not on %1.")
                   .arg(m_computeCombo->currentText());
#endif
    m_spNoteLabel->setText(note);
    m_spNoteLabel->setToolTip(tr("Runs on this computer, in the background; the structure is not changed. "
                                 "GFN1-xTB, GFN2-xTB and the ab-initio methods (HF, DFT) also show orbitals "
                                 "and electron density; for these the basis set is under How > Advanced. "
                                 "Stop drops the result (curcuma's SCF cannot be interrupted)."));
}

// Claude Generated 2026 (Calculation panel redesign) - an Advanced toggle is shown only when its
// part holds something for the current task and method; the part follows the toggle.
void SimulationControlWidget::updateAdvancedToggles()
{
    const SimulationConfig::Mode task = currentTask();
    const bool isMD = task == SimulationConfig::Mode::MolecularDynamics;
    const bool isOpt = task == SimulationConfig::Mode::GeometryOptimization;
    const bool dynamic = isMD || isOpt;
    const bool gfnff = m_methodCombo && m_methodCombo->currentData().toString() == QLatin1String("gfnff");
    bool remoteHost = false;
#ifdef QURCUMA_REMOTE
    remoteHost = m_computeCombo && !m_computeCombo->currentData().toString().isEmpty();
    // Server rows only where the task can run on another computer (MD and optimisation).
    if (m_doForm && m_serverCommandEdit) {
        m_doForm->setRowVisible(m_serverCommandEdit, dynamic && remoteHost);
        m_doForm->setRowVisible(m_serverTrajectoryCheck, dynamic && remoteHost);
    }
#endif
    Q_UNUSED(remoteHost);
    auto apply = [](QToolButton* toggle, QWidget* content, bool has) {
        if (!toggle || !content)
            return;
        toggle->setVisible(has);
        content->setVisible(has && toggle->isChecked());
    };
    apply(m_whatToggle, m_whatAdvanced, dynamic);
    apply(m_howToggle, m_howAdvanced, (dynamic && gfnff) || usesBasis());
    // Claude Generated 2026 - the single point shows Do ▸ Advanced for its thread count only.
    const bool singlePoint = task == SimulationConfig::Mode::SinglePoint;
    if (m_doForm) {
        for (QWidget* w : std::initializer_list<QWidget*>{ m_fpsLimitSpin, m_strideSpin, m_writeTrjCheck, m_perfCheck })
            if (w)
                m_doForm->setRowVisible(w, dynamic);
    }
    if (m_grabSection)
        m_grabSection->setVisible(dynamic);
    apply(m_doToggle, m_doAdvanced, dynamic || singlePoint);
}

// Claude Generated 2026 (Calculation panel redesign) - one grey line under the task's main
// setting with what its Advanced part holds, so a setting there is not out of sight.
void SimulationControlWidget::updateTaskSummary()
{
    if (!m_mdSummary || !m_optSummary)
        return;
    const SimulationConfig::Mode task = currentTask();
    QStringList parts;
    if (task == SimulationConfig::Mode::MolecularDynamics) {
        parts << m_thermostatCombo->currentText()
              << tr("time step %1 fs").arg(m_timestepSpin->value(), 0, 'f', 1);
        if (m_hmassSpin->value() > 1.0)
            parts << tr("H mass ×%1").arg(m_hmassSpin->value(), 0, 'f', 0);
        if (m_tempRampEnableCheck->isChecked())
            parts << tr("ramp");
        if (m_tempRegionEnableCheck->isChecked())
            parts << tr("regions");
        if (m_rattleEnableCheck->isChecked() && m_rattleSection->isEnabled())
            parts << tr("RATTLE");
        if (m_rmsdMtdEnableCheck->isChecked())
            parts << tr("RMSD metadynamics");
        if (m_wallEnableCheck->isChecked())
            parts << tr("walls");
    } else if (task == SimulationConfig::Mode::GeometryOptimization) {
        parts << tr("at most %1 iterations").arg(m_maxIterSpin->value())
              << tr("gradient %1 Eh/Bohr").arg(m_convergenceSpin->value(), 0, 'g', 3);
    }
    // Claude Generated (Dec 2026) - held atoms and bonds, both tasks
    if (task == SimulationConfig::Mode::MolecularDynamics || task == SimulationConfig::Mode::GeometryOptimization) {
        const SimulationConfig cfg = buildConfig();
        const int atoms = holdset::heldAtoms(cfg, m_atoms).size();
        const int bonds = holdset::heldBonds(cfg.holdBonds, m_atoms.size()).size();
        if (atoms > 0)
            parts << tr("holds %n atom(s)", nullptr, atoms);
        if (bonds > 0)
            parts << tr("holds %n bond length(s)", nullptr, bonds);
    }
    QLabel* summary = task == SimulationConfig::Mode::MolecularDynamics ? m_mdSummary : m_optSummary;
    summary->setText(parts.join(QStringLiteral(", ")));
}

void SimulationControlWidget::setTask(SimulationConfig::Mode task, const QString& method, const QString& basis)
{
    if (isBusy())
        return;
    SimulationConfig cfg = buildConfig();
    cfg.mode = task;
    if (!method.isEmpty())
        cfg.method = method;
    if (!basis.isEmpty())
        cfg.basis = basis;
    applyConfig(cfg);
}

void SimulationControlWidget::setSinglePointBusy(bool busy, const QString& statusText)
{
    m_spBusy = busy;
    m_startBtn->setEnabled(!busy && !m_backend);
    m_stopBtn->setEnabled(busy || m_backend);
    m_pauseBtn->setEnabled(false);
    m_stepBtn->setEnabled(false);
    if (m_recipeButton)
        m_recipeButton->setEnabled(!busy);
    for (QWidget* w : std::initializer_list<QWidget*>{ m_modeCombo, m_methodCombo, m_chargeSpin, m_spinSpin, m_gpuCombo,
                                                       m_basisCombo, m_threadsSpin })
        if (w)
            w->setEnabled(!busy);
#ifdef QURCUMA_REMOTE
    if (m_computeCombo)
        m_computeCombo->setEnabled(!busy);
#endif
    if (busy) {
        setState(tr("● Calculating"), "#27ae60");
        if (m_spResultLabel)
            m_spResultLabel->hide();
        if (m_spShowOrbitalsButton)
            m_spShowOrbitalsButton->hide();
    }
    if (!statusText.isEmpty())
        m_statusLabel->setText(statusText);
    if (!busy && m_stepBtn)
        onModeChanged(m_modeCombo->currentIndex());  // Step/Pause per task again
    publishLiveState();
}

void SimulationControlWidget::setSinglePointResult(const QString& text, bool error, bool canShowOrbitals)
{
    setState(error ? tr("● Failed") : tr("● Finished"), error ? "#c0392b" : "#7f8c8d");
    if (m_spResultLabel) {
        m_spResultLabel->setText(text);
        m_spResultLabel->setStyleSheet(error ? QStringLiteral("color: #c03030;") : QString());
        m_spResultLabel->setVisible(!text.isEmpty());
    }
    if (m_spShowOrbitalsButton)
        m_spShowOrbitalsButton->setVisible(canShowOrbitals && !error);
    m_statusLabel->setText(error ? tr("Single point failed.") : tr("Single point finished."));
}

// Claude Generated 2026 - Only the fields the chosen thermostat reads are shown:
// coupling time for every thermostat except "none", the collision probability for
// Andersen, the chain length for Nosé-Hoover.
void SimulationControlWidget::updateThermostatRows()
{
    if (!m_mdForm || !m_thermostatCombo)
        return;
    const QString t = m_thermostatCombo->currentData().toString();
    m_mdForm->setRowVisible(m_couplingSpin, t != "none");
    m_mdForm->setRowVisible(m_andersenProbSpin, t == "andersen");
    m_mdForm->setRowVisible(m_noseChainSpin, t == "nosehover");
}

void SimulationControlWidget::updateMethodRows()
{
    const SimulationConfig::Mode task = currentTask();
    const bool dynamic = task == SimulationConfig::Mode::MolecularDynamics
        || task == SimulationConfig::Mode::GeometryOptimization;
    if (m_howAdvancedForm && m_topologyModeCombo)
        m_howAdvancedForm->setRowVisible(m_topologyModeCombo,
                                         dynamic && m_methodCombo->currentData().toString() == "gfnff");
    if (m_howAdvancedForm && m_basisCombo)
        m_howAdvancedForm->setRowVisible(m_basisCombo, usesBasis());
    updateAdvancedToggles();
    updateQmCostNote();
}

// Claude Generated 2026 - native ab-initio QM (MD/Opt since Dec 2026): basis functions of the shown
// structure (methodcatalog::estimatedBasisFunctions) and the cost per step, before the run starts.
void SimulationControlWidget::updateQmCostNote()
{
    if (!m_qmCostNote || !m_methodCombo)
        return;
    const QString key = m_methodCombo->currentData().toString();
    const methodcatalog::MethodInfo* m = methodcatalog::find(key);
    if (!m || !m->abInitio || m_atoms.isEmpty()) {
        m_qmCostNote->setVisible(false);
        return;
    }
    const QString basis = m->basis ? m_basisCombo->currentData().toString() : QStringLiteral("MINIX");
    QVector<int> z;
    for (const MolAtom& a : m_atoms)
        z << elem::atomicNumber(a.element);
    const int nbf = methodcatalog::estimatedBasisFunctions(basis, z);
    const int threads = methodcatalog::resolvedThreadsHere(m_threadsSpin ? m_threadsSpin->value() : 0, key, m_atoms.size());
    m_qmCostNote->setText(methodcatalog::qmCostNote(currentTask(), basis, nbf, threads));
    m_qmCostNote->setVisible(true);
}

bool SimulationControlWidget::usesBasis() const
{
    if (!m_methodCombo)
        return false;
    const methodcatalog::MethodInfo* m = methodcatalog::find(m_methodCombo->currentData().toString());
    return m && m->basis && methodcatalog::suits(*m, currentTask());
}

SimulationConfig SimulationControlWidget::buildConfig() const
{
    SimulationConfig cfg;
    cfg.mode = static_cast<SimulationConfig::Mode>(m_modeCombo->currentData().toInt());
    cfg.method = m_methodCombo->currentData().toString();
    cfg.basis = m_basisCombo->currentData().toString();
    cfg.charge = m_chargeSpin->value();
    cfg.spin = m_spinSpin->value();
    cfg.optimizer = m_optimizerCombo->currentData().toString();
    cfg.temperature = m_tempSlider->value();
    cfg.timestep = m_timestepSpin->value();
    // The optimisation reads its iteration limit, every other task the MD step count (which a
    // single point ignores; kept so a lesson's value survives the round trip).
    cfg.steps = (cfg.mode == SimulationConfig::Mode::GeometryOptimization)
        ? m_maxIterSpin->value() : m_stepsSpin->value();
    cfg.fpsLimit = m_fpsLimitSpin->value();
    cfg.threads = m_threadsSpin->value();
    cfg.hmass = m_hmassSpin->value();
    // Thermostat (Claude Generated 2026)
    cfg.thermostat          = m_thermostatCombo->currentData().toString();
    cfg.thermostatCoupling  = m_couplingSpin->value();
    cfg.andersenProbability = m_andersenProbSpin->value();
    cfg.noseChainLength     = m_noseChainSpin->value();
    cfg.gpu = m_gpuCombo->currentData().toString();
    cfg.writeTrajectory = m_writeTrjCheck->isChecked();
    cfg.performanceAnalysis = m_perfCheck->isChecked();
    cfg.convergence = m_convergenceSpin->value();
    cfg.energyConvergence = m_energyConvergenceSpin->value();
    cfg.optKeepParameters = m_optKeepParamsCheck->isChecked();
    cfg.freezeMode = m_freezeCombo->currentData().toString();
    cfg.freezeSelection = m_freezeEdit->text().trimmed();
    cfg.holdBonds = m_holdBonds;   // Claude Generated (Dec 2026)
    cfg.holdBondForce = m_holdBondForceCombo->currentData().toDouble();
    cfg.rattleMode    = m_rattleEnableCheck->isChecked() ? m_rattleCombo->currentData().toInt() : 0;
    cfg.rattle12      = m_rattle12Check->isChecked();
    cfg.rattle13      = m_rattle13Check->isChecked();
    cfg.rattleTol12   = m_rattleTol12Spin->value();
    cfg.rattleTol13   = m_rattleTol13Spin->value();
    cfg.rattleMaxIter = m_rattleMaxIterSpin->value();

    // GFN-FF topology mode
    cfg.topologyMode = m_topologyModeCombo->currentData().toString();
    if (m_reactFormSpin) {
        cfg.reactFormFactor      = m_reactFormSpin->value();
        cfg.reactBreakFactor     = m_reactBreakSpin->value();
        cfg.reactCheckEvery      = m_reactCheckEverySpin->value();
        cfg.reactRefractoryScans = m_reactRefractorySpin->value();
        cfg.reactValenceCap      = m_reactValenceCapCheck->isChecked();
        cfg.reactExchangeScans   = m_reactExchangeSpin->value();
    }
    // Belt to the UI lock in updateReactEventsVisibility(): a config restored from a
    // lesson file could carry both react mode and RATTLE, which curcuma refuses.
    if (cfg.method == QLatin1String("gfnff") && cfg.topologyMode == QLatin1String("react"))
        cfg.rattleMode = 0;

    // Claude Generated 2026 - RMSD metadynamics (MD bias, curcuma SimpleMD rmsd_mtd).
    cfg.rmsdMtd              = m_rmsdMtdEnableCheck->isChecked();
    cfg.rmsdMtdK             = m_rmsdMtdKSpin->value();
    cfg.rmsdMtdAlpha         = m_rmsdMtdAlphaSpin->value();
    cfg.rmsdMtdAtoms         = m_rmsdMtdAtomsEdit->text().trimmed();
    cfg.rmsdMtdRefFile       = m_rmsdMtdRefFileEdit->text().trimmed();
    cfg.rmsdMtdMaxGaussians  = m_rmsdMtdMaxGaussiansSpin->value();
    cfg.rmsdMtdMaxHeight     = m_rmsdMtdMaxHeightSpin->value();
    cfg.rmsdMtdDepositStride = m_rmsdMtdStrideSpin->value();
    cfg.rmsdMtdRdep          = m_rmsdMtdRdepSpin->value();
    cfg.rmsdMtdWtmtd         = m_rmsdMtdWtmtdCheck->isChecked();
    cfg.rmsdMtdDt            = m_rmsdMtdDtSpin->value();
    cfg.rmsdMtdFreezeInherited = m_rmsdMtdFreezeCheck->isChecked();

    // Claude Generated 2026 - Confinement walls (curcuma SimpleMD wall_* params).
    cfg.wallEnabled  = m_wallEnableCheck->isChecked();
    cfg.wallType      = m_wallTypeCombo->currentData().toInt();
    cfg.wallPotential = m_wallPotentialCombo->currentData().toInt();
    cfg.wallXmin = m_wallXminSpin->value();  cfg.wallXmax = m_wallXmaxSpin->value();
    cfg.wallYmin = m_wallYminSpin->value();  cfg.wallYmax = m_wallYmaxSpin->value();
    cfg.wallZmin = m_wallZminSpin->value();  cfg.wallZmax = m_wallZmaxSpin->value();
    cfg.wallRadius   = m_wallRadiusSpin->value();
    cfg.wallTemp     = m_wallTempSlider ? m_wallTempSlider->value() : 298.15;
    cfg.wallBeta     = m_wallBetaSlider ? m_wallBetaSlider->value() : 6.0;

    // Claude Generated 2026 - Temperature ramp (global) + regions (curcuma SimpleMD temp_* params).
    cfg.tempRamp = m_tempRampEnableCheck->isChecked();
    cfg.tempSchedule.clear();
    if (cfg.tempRamp) {
        QStringList segs;
        for (int r = 0; r < m_tempRampTable->rowCount(); ++r) {
            const QTableWidgetItem* targetItem = m_tempRampTable->item(r, 0);
            const auto* modeCombo = qobject_cast<QComboBox*>(m_tempRampTable->cellWidget(r, 1));
            const QTableWidgetItem* valueItem = m_tempRampTable->item(r, 2);
            const QString target = targetItem ? targetItem->text().trimmed() : QString();
            const QString mode = modeCombo ? modeCombo->currentText() : QStringLiteral("steps");
            const QString value = valueItem ? valueItem->text().trimmed() : QString();
            if (target.isEmpty() || value.isEmpty())
                continue;
            segs << QStringLiteral("%1:%2:%3").arg(target, mode, value);
        }
        cfg.tempSchedule = segs.join(QLatin1Char(';'));
    }

    cfg.mdExtraParams = m_mdExtraParams;  // All parameters tab (UX stage 6 S3)

    cfg.tempRegions.clear();
    const int regionRows = m_tempRegionEnableCheck->isChecked() ? m_tempRegionTable->rowCount() : 0;
    for (int r = 0; r < regionRows; ++r) {
        const QTableWidgetItem* atomsItem = m_tempRegionTable->item(r, 0);
        const QTableWidgetItem* tItem = m_tempRegionTable->item(r, 1);
        const QTableWidgetItem* schedItem = m_tempRegionTable->item(r, 2);
        const QString atoms = atomsItem ? atomsItem->text().trimmed() : QString();
        if (atoms.isEmpty())
            continue;
        TempRegion reg;
        reg.atoms = atoms;
        reg.temperature = tItem ? tItem->text().toDouble() : 300.0;
        reg.schedule = schedItem ? schedItem->text().trimmed() : QString();
        cfg.tempRegions.push_back(reg);
    }

    return cfg;
}

// Claude Generated 2026 - Inverse of buildConfig(): push a stored SimulationConfig
// back into every widget. Used to restore a lesson structure's simulation
// conditions on load. Signals are blocked during the apply (otherwise each
// spin/combo's "emit configChanged(buildConfig())" lambda and the temperature
// slider's live valueChanged would fire ~50 times mid-update); primary group/detail
// visibility is then set directly (replicating the enable-toggle handlers) and a
// single configChanged() is emitted at the end.
void SimulationControlWidget::applyConfig(const SimulationConfig& cfg)
{
    // Select a combo entry by its userData, leaving it unchanged if not found.
    auto selectData = [](QComboBox* c, const QVariant& v) {
        if (!c) return;
        const int i = c->findData(v);
        if (i >= 0) c->setCurrentIndex(i);
    };

    const QList<QWidget*> guarded = {
        m_modeCombo, m_methodCombo, m_basisCombo, m_chargeSpin, m_spinSpin, m_optimizerCombo, m_tempSlider,
        m_timestepSpin, m_stepsSpin, m_maxIterSpin, m_fpsLimitSpin, m_threadsSpin, m_hmassSpin, m_thermostatCombo, m_couplingSpin,
        m_andersenProbSpin, m_noseChainSpin, m_gpuCombo, m_writeTrjCheck, m_perfCheck,
        m_convergenceSpin, m_energyConvergenceSpin, m_optKeepParamsCheck, m_freezeCombo, m_freezeEdit, m_holdBondForceCombo,
        m_rattleCombo, m_rattle12Check,
        m_rattle13Check, m_rattleTol12Spin, m_rattleTol13Spin, m_rattleMaxIterSpin,
        m_topologyModeCombo, m_reactFormSpin, m_reactBreakSpin, m_reactCheckEverySpin,
        m_reactRefractorySpin, m_reactValenceCapCheck, m_reactExchangeSpin,
        m_rmsdMtdEnableCheck, m_rmsdMtdKSpin, m_rmsdMtdAlphaSpin,
        m_rmsdMtdAtomsEdit, m_rmsdMtdRefFileEdit, m_rmsdMtdMaxGaussiansSpin,
        m_rmsdMtdMaxHeightSpin, m_rmsdMtdStrideSpin, m_rmsdMtdRdepSpin, m_rmsdMtdWtmtdCheck,
        m_rmsdMtdDtSpin, m_rmsdMtdFreezeCheck, m_wallEnableCheck, m_wallTypeCombo,
        m_wallPotentialCombo, m_wallRadiusSpin, m_wallXminSpin, m_wallXmaxSpin,
        m_wallYminSpin, m_wallYmaxSpin, m_wallZminSpin, m_wallZmaxSpin, m_wallTempSlider,
        m_wallBetaSlider, m_tempRampEnableCheck, m_tempRampTable, m_tempRegionTable,
        m_rattleEnableCheck, m_tempRegionEnableCheck
    };
    for (QWidget* w : guarded)
        if (w) w->blockSignals(true);

    // Claude Generated 2026 (U1/U2) - task first: it decides which methods the combo offers.
    // Monte Carlo is disabled in the combo, so a stored "mc" is shown as it is but cannot start.
    selectData(m_modeCombo, static_cast<int>(cfg.mode));
    rebuildMethodCombo(cfg.method);
    {
        const QString basis = cfg.basis.isEmpty() ? methodcatalog::defaultBasis() : cfg.basis;
        int b = m_basisCombo->findData(basis);
        if (b < 0) {   // a name this panel does not list (from a newer lesson): keep it selectable
            m_basisCombo->addItem(basis, basis);
            b = m_basisCombo->count() - 1;
        }
        m_basisCombo->setCurrentIndex(b);
    }
    m_chargeSpin->setValue(cfg.charge);
    m_spinSpin->setValue(cfg.spin);
    if (m_optimizerCombo->findData(cfg.optimizer) >= 0)
        selectData(m_optimizerCombo, cfg.optimizer);
    else {
        // "auto" (the former default) or "native_rfo" (crashes curcuma) from an older lesson.
        selectData(m_optimizerCombo, QStringLiteral("ancopt"));
        if (cfg.optimizer != QLatin1String("auto"))
            m_statusLabel->setText(tr("Solver \"%1\" is not offered; using ANCOpt.").arg(cfg.optimizer));
    }
    if (m_tempSlider) m_tempSlider->setValue(cfg.temperature);
    m_timestepSpin->setValue(cfg.timestep);
    if (cfg.mode == SimulationConfig::Mode::GeometryOptimization)
        m_maxIterSpin->setValue(cfg.steps);
    else
        m_stepsSpin->setValue(cfg.steps);
    m_fpsLimitSpin->setValue(cfg.fpsLimit);
    m_threadsSpin->setValue(qBound(0, cfg.threads, m_threadsSpin->maximum()));   // more than this machine has: all
    m_hmassSpin->setValue(cfg.hmass);
    selectData(m_thermostatCombo, cfg.thermostat);
    m_couplingSpin->setValue(cfg.thermostatCoupling);
    m_andersenProbSpin->setValue(cfg.andersenProbability);
    m_noseChainSpin->setValue(cfg.noseChainLength);
    selectData(m_gpuCombo, cfg.gpu);
    m_writeTrjCheck->setChecked(cfg.writeTrajectory);
    m_perfCheck->setChecked(cfg.performanceAnalysis);
    m_convergenceSpin->setValue(cfg.convergence);
    m_energyConvergenceSpin->setValue(cfg.energyConvergence);
    m_optKeepParamsCheck->setChecked(cfg.optKeepParameters);
    selectData(m_freezeCombo, cfg.freezeMode);
    m_freezeEdit->setText(cfg.freezeSelection);
    m_freezeEdit->setEnabled(cfg.freezeMode == QLatin1String("selection"));
    // Claude Generated (Dec 2026) - held bonds; a stiffness outside the three presets gets its own entry
    m_holdBonds = cfg.holdBonds;
    if (m_holdBondForceCombo->findData(cfg.holdBondForce) < 0)
        m_holdBondForceCombo->addItem(tr("Custom (%1 Eh/Å²)").arg(cfg.holdBondForce), cfg.holdBondForce);
    selectData(m_holdBondForceCombo, cfg.holdBondForce);
    refreshHoldBondRows();
    selectData(m_rattleCombo, cfg.rattleMode);
    if (cfg.rattleMode != 0)
        selectData(m_rattleCombo, cfg.rattleMode);
    m_rattle12Check->setChecked(cfg.rattle12);
    m_rattle13Check->setChecked(cfg.rattle13);
    m_rattleTol12Spin->setValue(cfg.rattleTol12);
    m_rattleTol13Spin->setValue(cfg.rattleTol13);
    m_rattleMaxIterSpin->setValue(cfg.rattleMaxIter);
    selectData(m_topologyModeCombo, cfg.topologyMode);
    if (m_reactFormSpin) {
        // Form first: it raises the break spin's minimum.
        m_reactFormSpin->setValue(cfg.reactFormFactor);
        m_reactBreakSpin->setMinimum(cfg.reactFormFactor + 0.1);
        m_reactBreakSpin->setValue(cfg.reactBreakFactor);
        m_reactCheckEverySpin->setValue(cfg.reactCheckEvery);
        m_reactRefractorySpin->setValue(cfg.reactRefractoryScans);
        m_reactValenceCapCheck->setChecked(cfg.reactValenceCap);
        m_reactExchangeSpin->setValue(cfg.reactExchangeScans);
    }

    // RMSD metadynamics
    m_rmsdMtdEnableCheck->setChecked(cfg.rmsdMtd);
    m_rmsdMtdKSpin->setValue(cfg.rmsdMtdK);
    m_rmsdMtdAlphaSpin->setValue(cfg.rmsdMtdAlpha);
    m_rmsdMtdAtomsEdit->setText(cfg.rmsdMtdAtoms);
    m_rmsdMtdRefFileEdit->setText(cfg.rmsdMtdRefFile);
    m_rmsdMtdMaxGaussiansSpin->setValue(cfg.rmsdMtdMaxGaussians);
    m_rmsdMtdMaxHeightSpin->setValue(cfg.rmsdMtdMaxHeight);
    m_rmsdMtdStrideSpin->setValue(cfg.rmsdMtdDepositStride);
    m_rmsdMtdRdepSpin->setValue(cfg.rmsdMtdRdep);
    m_rmsdMtdWtmtdCheck->setChecked(cfg.rmsdMtdWtmtd);
    m_rmsdMtdDtSpin->setValue(cfg.rmsdMtdDt);
    m_rmsdMtdFreezeCheck->setChecked(cfg.rmsdMtdFreezeInherited);

    // Confinement walls
    m_wallEnableCheck->setChecked(cfg.wallEnabled);
    selectData(m_wallTypeCombo, cfg.wallType);
    selectData(m_wallPotentialCombo, cfg.wallPotential);
    m_wallRadiusSpin->setValue(cfg.wallRadius);
    m_wallXminSpin->setValue(cfg.wallXmin);  m_wallXmaxSpin->setValue(cfg.wallXmax);
    m_wallYminSpin->setValue(cfg.wallYmin);  m_wallYmaxSpin->setValue(cfg.wallYmax);
    m_wallZminSpin->setValue(cfg.wallZmin);  m_wallZmaxSpin->setValue(cfg.wallZmax);
    if (m_wallTempSlider) m_wallTempSlider->setValue(cfg.wallTemp);
    if (m_wallBetaSlider) m_wallBetaSlider->setValue(cfg.wallBeta);

    // Temperature ramp + regions: rebuild the tables from the schedule string / list.
    m_tempRampEnableCheck->setChecked(cfg.tempRamp);
    m_tempRampTable->setRowCount(0);
    const QStringList segs = cfg.tempSchedule.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& seg : segs) {
        const QStringList parts = seg.split(QLatin1Char(':'));
        if (parts.size() != 3) continue;
        addRampSegmentRow(parts[0].toDouble(), parts[1].trimmed(), parts[2].toDouble());
    }
    m_tempRegionTable->setRowCount(0);
    for (const TempRegion& r : cfg.tempRegions)
        addRegionRow(r.atoms, r.temperature, r.schedule);

    for (QWidget* w : guarded)
        if (w) w->blockSignals(false);

    // Replicate what the suppressed handlers would have done: row visibility and the
    // section switches (setSwitchedOn also expands/enables the section content).
    onModeChanged(m_modeCombo->currentIndex());
    updateThermostatRows();
    updateMethodRows();
    m_rmsdMtdDtSpin->setEnabled(cfg.rmsdMtdWtmtd && !m_running);
    m_rattleSection->setSwitchedOn(cfg.rattleMode != 0);
    m_wallSection->setSwitchedOn(cfg.wallEnabled);
    m_rmsdMtdSection->setSwitchedOn(cfg.rmsdMtd);
    m_tempRampSection->setSwitchedOn(cfg.tempRamp);
    m_tempRegionSection->setSwitchedOn(!cfg.tempRegions.isEmpty());
    updateReactEventsVisibility();  // after the switches: reactive mode locks RATTLE off
    updateChargeSpinWarning();

    m_mdExtraParams = cfg.mdExtraParams;
    // Claude Generated (Dec 2026) - the hold's atom numbers belong to the shown structure; without one
    // they are bound to the next structure that they fit (setMolecule).
    m_holdAtomCount = m_atoms.isEmpty() ? -1 : int(m_atoms.size());
    // What the panel shows now: a method or solver that was replaced above is not reported back.
    m_config = buildConfig();
    m_config.optSingleShot = cfg.optSingleShot;
    emit configChanged(m_config);
}

void SimulationControlWidget::setMdExtraParams(const QJsonObject& params)
{
    if (params == m_mdExtraParams)
        return;
    m_mdExtraParams = params;
    emit configChanged(buildConfig());
}

// Claude Generated 2026 - append a row to the global ramp table (Target | Mode combo | Value).
void SimulationControlWidget::addRampSegmentRow(double target, const QString& mode, double value)
{
    const QSignalBlocker blocker(m_tempRampTable);  // suppress cellChanged during the build
    const int row = m_tempRampTable->rowCount();
    m_tempRampTable->insertRow(row);
    m_tempRampTable->setItem(row, 0, new QTableWidgetItem(QString::number(target, 'f', 0)));
    auto* modeCombo = new QComboBox(m_tempRampTable);
    modeCombo->addItems({ QStringLiteral("steps"), QStringLiteral("reach") });
    modeCombo->setCurrentText(mode);
    m_tempRampTable->setCellWidget(row, 1, modeCombo);
    m_tempRampTable->setItem(row, 2, new QTableWidgetItem(QString::number(value, 'f', 0)));
    connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        [this](int) { emit configChanged(buildConfig()); });
}

// Claude Generated 2026 - append a row to the regions table (Atoms | Start T | Schedule).
void SimulationControlWidget::addRegionRow(const QString& atoms, double temperature, const QString& schedule)
{
    const QSignalBlocker blocker(m_tempRegionTable);
    const int row = m_tempRegionTable->rowCount();
    m_tempRegionTable->insertRow(row);
    m_tempRegionTable->setItem(row, 0, new QTableWidgetItem(atoms));
    m_tempRegionTable->setItem(row, 1, new QTableWidgetItem(QString::number(temperature, 'f', 0)));
    m_tempRegionTable->setItem(row, 2, new QTableWidgetItem(schedule));
}

void SimulationControlWidget::onStartClicked()
{
    startWithConfig(buildConfig());
}

// Claude Generated 2026 - Bounded geometry optimization for the builder's
// "Clean up" button: optimize with the currently selected method for at most
// @p maxSteps iterations. Refuses while another run is active (the worker
// thread is busy then).
void SimulationControlWidget::startQuickOptimization(int maxSteps)
{
    if (m_backend) {
        m_statusLabel->setText(tr("A simulation is already running — stop it first."));
        return;
    }
    SimulationConfig cfg = buildConfig();
    cfg.mode = SimulationConfig::Mode::GeometryOptimization;
    cfg.steps = maxSteps;
    cfg.optSingleShot = true;      // one bounded pass, no keep-alive restarts
    cfg.writeTrajectory = false;   // a relax should not spray .trj files
    startWithConfig(cfg);
}

// Claude Generated 2026 - Shared worker spawn (was the body of onStartClicked),
// so Start and the quick optimization use one identical lifecycle.
void SimulationControlWidget::startWithConfig(const SimulationConfig& cfg)
{
    if (m_atoms.isEmpty()) {
        m_statusLabel->setText(tr("No molecule loaded."));
        return;
    }
    // Claude Generated 2026 - what curcuma would refuse (a meta-GGA with unpaired electrons) is said
    // here, before anything is set up.
    {
        const QString why = methodcatalog::refusal(cfg.method, cfg.mode, cfg.spin);
        if (!why.isEmpty()) {
            setState(tr("● Refused"), "#c0392b");
            m_statusLabel->setText(why);
            return;
        }
    }
    // Claude Generated 2026 (WP compute unification U1) - one start for every task: MD and
    // optimisation go to a SimulationBackend (here or on another computer), a single point to
    // MainWindow's CurcumaJob (always on this computer until U5), Monte Carlo nowhere yet.
    if (cfg.mode == SimulationConfig::Mode::SinglePoint) {
        if (isBusy()) {
            m_statusLabel->setText(tr("A calculation is already running — stop it first."));
            return;
        }
        m_config = cfg;
        emit singlePointRequested(cfg);
        return;
    }
    if (cfg.mode == SimulationConfig::Mode::MonteCarlo) {
        m_statusLabel->setText(tr("Monte Carlo is not available yet."));
        return;
    }
    if (m_spBusy) {
        m_statusLabel->setText(tr("A single point is still running — wait for it or stop it."));
        return;
    }

    // Tear down any prior backend
    teardownBackend();

    if (m_reactEventTable)
        m_reactEventTable->setRowCount(0);   // fresh event log per run

    m_backend = createBackend();
    // Claude Generated 2026 - Emit workerStarted BEFORE setMolecule so the
    // MainWindow can re-sync m_atoms with the viewer's *current* geometry
    // (e.g. the final coordinates of the previous MD/Opt run) and re-arm
    // the viewer's throttled moleculeUpdated emit. After this signal,
    // m_atoms holds the live viewer state and is what the backend should
    // start from.
    emit workerStarted(m_backend);
    m_backend->setMolecule(m_atoms);
    m_backend->setBonds(m_bonds);
    m_backend->setConfig(cfg);

    connectBackend();
    connect(m_backend, &SimulationBackend::paused, this, [this]() {
        m_pauseBtn->setText(tr("▶"));
        m_paused = true;
        setState(tr("⏸ Paused"), "#d4a017");  // amber
        emit pauseStateChanged(true);
    });

    m_config = cfg;

    // Reset FPS measurement for the new simulation run
    m_frameCount = 0;
    m_actualFps = 0.0;
    m_fpsTimer.invalidate();

    setRunning(true);
    setState(tr("● Running"), "#27ae60");  // green
    if (methodcatalog::isAbInitio(cfg.method))
        m_statusLabel->setText(tr("Starting: the first SCF with gradient takes longest. Stop takes effect "
                                  "after the current step (the SCF cannot be interrupted)."));
    else
        m_statusLabel->setText(tr("Starting..."));
    m_backend->start();
}

// Claude Generated 2026 - Step button: spawn a fresh worker that runs exactly
// one MD step / one Opt iteration and emits one frame, then finishes. We
// re-use the dock's running-state plumbing so the toolbar looks identical to
// the auto-run path (Start greyed, Pause/Stop/Step shown-but-Stop-only-meaningful).
// The Speed knob throttles the click rate so "max XXX FPS" is honoured.
void SimulationControlWidget::onStepClicked()
{
    const SimulationConfig::Mode task = currentTask();
    if (m_spBusy || (task != SimulationConfig::Mode::MolecularDynamics
                     && task != SimulationConfig::Mode::GeometryOptimization))
        return;  // one step exists for MD and optimisation only
    if (m_atoms.isEmpty()) {
        m_statusLabel->setText(tr("No molecule loaded."));
        return;
    }

    // Claude Generated 2026 - Throttle: only allow one Step click per 1000/fpsLimit ms.
    // This is the dock-side enforcement of "max XXX FPS" the user asked for.
    if (m_stepThrottleTimer.isValid() && m_stepThrottleTimer.elapsed() < (1000 / qMax(1, m_fpsLimitSpin->value()))) {
        return;
    }
    m_stepThrottleTimer.restart();

    // Tear down any prior backend (shouldn't exist if Step is only enabled when idle)
    teardownBackend();

    m_backend = createBackend();
    emit workerStarted(m_backend);
    m_backend->setMolecule(m_atoms);
    m_backend->setBonds(m_bonds);
    m_backend->setConfig(buildConfig());
    connectBackend();

    m_config = buildConfig();

    // Reset FPS measurement
    m_frameCount = 0;
    m_actualFps = 0.0;
    m_fpsTimer.invalidate();

    setRunning(true);
    setState(tr("⏭ Stepping"), "#2980b9");  // blue
    m_statusLabel->setText(tr("Stepping once..."));
    m_backend->start(true);
}

// Claude Generated 2026 (WP remote compute R0) - one place that decides where a run
// happens; the remote backend (stage R2) is chosen here.
SimulationBackend* SimulationControlWidget::createBackend()
{
#ifdef QURCUMA_REMOTE
    if (m_computeCombo) {
        const QString host = m_computeCombo->currentData().toString();
        if (!host.isEmpty()) {
            auto* rb = new remote::RemoteBackend(host, m_serverCommandEdit->text().trimmed(), this);
            rb->setServerTrajectory(m_serverTrajectoryCheck->isChecked());
            return rb;
        }
    }
#endif
    return new LocalBackend(this);
}

// Claude Generated 2026 - the computer list was changed in the Settings dialog. The selection is
// taken from "remote/host", which the combo handler writes and HostProfiles::update renames; the
// handler is run again so that server command, buttons and GPU choices follow the new list.
void SimulationControlWidget::refreshComputers()
{
#ifdef QURCUMA_REMOTE
    if (!m_computeCombo)
        return;
    AddComputerDialog::fillHostCombo(m_computeCombo, true, QSettings().value(QStringLiteral("remote/host")).toString());
    emit m_computeCombo->currentIndexChanged(m_computeCombo->currentIndex());
#endif
}

// Claude Generated 2026 (WP remote compute R3) - GPU choices of the machine that computes:
// this build's backends locally; for a host what its server reported on the last connection
// (all three until the host has been connected once).
void SimulationControlWidget::refreshGpuChoices()
{
    if (!m_gpuCombo)
        return;
    QStringList backends;
#ifdef QURCUMA_REMOTE
    const QString host = m_computeCombo ? m_computeCombo->currentData().toString() : QString();
    // A single point always runs here, so it offers this computer's backends.
    if (!host.isEmpty() && currentTask() != SimulationConfig::Mode::SinglePoint) {
        const QVariant known = QSettings().value(QStringLiteral("remote/gpu/") + host);
        backends = known.isValid() ? known.toStringList()
                                   : QStringList{ QStringLiteral("cuda"), QStringLiteral("rocm"), QStringLiteral("vulkan") };
        m_gpuCombo->setToolTip(known.isValid()
            ? tr("GPU backends of %1, as reported by its qurcuma-server.").arg(host)
            : tr("Not known yet: %1 reports its GPU backends when you first run on it.").arg(host));
    } else
#endif
    {
        // curcuma loads GPU backends as plugins (libcurcuma_<backend>.so next to the
        // executable); USE_CUDA etc. are no longer defined for this target, so probe at runtime.
        for (const std::string& b : gpu_plugin::knownBackends())
            if (gpu_plugin::available(b))
                backends << QString::fromStdString(b);
        m_gpuCombo->setToolTip(tr("Compute on the CPU or with a GPU backend of curcuma"));
    }
    const QString current = m_gpuCombo->currentData().toString();
    const QSignalBlocker block(m_gpuCombo);
    m_gpuCombo->clear();
    m_gpuCombo->addItem(tr("CPU"), "none");
    static const QMap<QString, QString> names = { { "cuda", "CUDA" }, { "rocm", "ROCm" }, { "vulkan", "Vulkan" } };
    for (const QString& b : backends)
        m_gpuCombo->addItem(names.value(b, b), b);
    if (!backends.isEmpty())
        m_gpuCombo->addItem(tr("Auto"), "auto");
    const int idx = m_gpuCombo->findData(current);
    m_gpuCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void SimulationControlWidget::teardownBackend()
{
    if (!m_backend)
        return;
    m_backend->requestStop();
    delete m_backend;
    m_backend = nullptr;
}

void SimulationControlWidget::connectBackend()
{
#ifdef QURCUMA_REMOTE
    if (auto* rb = qobject_cast<remote::RemoteBackend*>(m_backend)) {
        connect(rb, &remote::RemoteBackend::statusText, this, [this](const QString& text) {
            m_statusLabel->setText(text);
        });
        connect(rb, &remote::RemoteBackend::logMessage, this, &SimulationControlWidget::remoteLog);
#ifdef USE_SFTP
        if (m_showResultsButton)
            m_showResultsButton->setVisible(false);  // a new run: the old results button goes
        connect(rb, &remote::RemoteBackend::sessionResultsAvailable, this,
                [this](const QString& computer, const QString& dir) {
                    m_resultsComputer = computer;
                    m_resultsDir = dir;
                    if (m_showResultsButton) {
                        m_showResultsButton->setToolTip(tr("Open %1 on %2 in the Project panel, Remote segment (SFTP)").arg(dir, computer));
                        m_showResultsButton->setVisible(true);
                    }
                });
#endif
        connect(rb, &remote::RemoteBackend::capabilities, this, [this](const QJsonObject& welcome) {
            const QString host = m_computeCombo->currentData().toString();
            QStringList gpus;
            for (const QJsonValue& v : welcome.value("gpuBackends").toArray())
                gpus << v.toString();
            QSettings().setValue(QStringLiteral("remote/gpu/") + host, gpus);
            refreshGpuChoices();
        });
    }
#endif
    connect(m_backend, &SimulationBackend::frameReady, this, &SimulationControlWidget::onFrameReady);
    connect(m_backend, &SimulationBackend::finished, this, &SimulationControlWidget::onSimulationFinished);
    connect(m_backend, &SimulationBackend::errorOccurred, this, [this](const QString& msg) {
        m_statusLabel->setText(tr("Error: %1").arg(msg));
        m_statusLabel->setToolTip(msg);
        emit remoteLog(tr("Error: %1").arg(msg));  // the status label is short; the Output panel keeps it
        onSimulationFinished();
    });
}

void SimulationControlWidget::onPauseClicked()
{
    // The button toggles; pauseRun()/resumeRun() are the idempotent halves, which
    // is what a caller that cannot see the button needs. Claude Generated 2026.
    if (m_paused)
        resumeRun();
    else
        pauseRun();
}

void SimulationControlWidget::pauseRun()
{
    if (!m_backend || m_paused)
        return;
    m_backend->requestPause();
    m_pauseBtn->setText(tr("▶"));
    setState(tr("⏸ Paused"), "#d4a017");  // amber
    m_paused = true;
    publishLiveState();
    emit pauseStateChanged(m_paused);
}

void SimulationControlWidget::resumeRun()
{
    if (!m_backend || !m_paused)
        return;
    m_backend->requestResume();
    m_pauseBtn->setText(tr("⏸"));
    setState(tr("● Running"), "#27ae60");  // green
    m_paused = false;
    publishLiveState();
    emit pauseStateChanged(m_paused);
}

bool SimulationControlWidget::isRunning() const
{
    return m_backend != nullptr;
}

/// The userData of every item of @p box, which is what buildConfig() reads.
static QStringList comboValues(const QComboBox* box)
{
    QStringList values;
    if (!box)
        return values;
    for (int i = 0; i < box->count(); ++i) {
        const QString value = box->itemData(i).toString();
        if (!value.isEmpty())
            values << value;
    }
    return values;
}

void SimulationControlWidget::requestExternalForces(const QVector<int>& atoms,
    const QVector<QVector3D>& forces, double alpha, int maxShells)
{
    emit externalForcesRequested(atoms, forces, alpha, maxShells);
}

void SimulationControlWidget::clearExternalForces()
{
    emit externalForcesCleared();
}

void SimulationControlWidget::requestExternalPotentials(const QJsonArray& potentials)
{
    emit externalPotentialsRequested(potentials);
}

// Claude Generated 2026 (U2) - not the combo, which follows the task: the assistant's
// run_simulation (MD/optimisation) gets every compiled-in method with forces; applyConfig falls
// back to GFN-FF (with a note) when MD gets one that needs an external program per step.
QStringList SimulationControlWidget::methodValues() const
{
    return methodcatalog::offered(SimulationConfig::Mode::GeometryOptimization,
        [this](const QString& key) { return m_compiledMethods.contains(key); });
}
QStringList SimulationControlWidget::optimizerValues() const { return comboValues(m_optimizerCombo); }
QStringList SimulationControlWidget::thermostatValues() const { return comboValues(m_thermostatCombo); }
QStringList SimulationControlWidget::gpuValues() const { return comboValues(m_gpuCombo); }
QStringList SimulationControlWidget::topologyValues() const { return comboValues(m_topologyModeCombo); }

void SimulationControlWidget::setLiveTemperature(double kelvin)
{
    if (m_tempSlider)
        m_tempSlider->setValue(kelvin);   // emits valueChanged -> temperatureChanged
}

bool SimulationControlWidget::startRun(const SimulationConfig& cfg, QString* error)
{
    const auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return false;
    };
    if (isBusy())
        return fail(tr("a calculation is already running -- stop it first"));
    if (m_atoms.isEmpty())
        return fail(tr("no structure is loaded"));

    // Drive the controls from the config, then start from the controls, so the
    // operator sees in the dock exactly what was asked for.
    applyConfig(cfg);
    SimulationConfig effective = buildConfig();
    // Fields the dock has no control for do not survive that round trip and have to
    // be carried over by hand. optSingleShot is the one that matters: without it an
    // optimisation started from outside gets the interactive keep-alive loop, which
    // restarts for ever by design and has no reason to when nobody is holding a
    // mouse. Claude Generated 2026.
    effective.optSingleShot = cfg.optSingleShot;
    startWithConfig(effective);
    if (!isBusy())
        return fail(tr("the run did not start; see the Output dock"));
    if (error)
        error->clear();
    return true;
}

void SimulationControlWidget::publishLiveState()
{
    // m_running, not isRunning(). setRunning(true) is called BEFORE the worker
    // thread is started, so asking the thread here reports "not running" for the
    // whole window between the start command and the first frame -- during which a
    // caller was told nothing was going on and gave up on the run it had just
    // asked for. Claude Generated 2026.
    m_liveState.running = m_running || m_spBusy;
    m_liveState.paused = m_paused;
    m_liveState.mode = !m_liveState.running ? QString()
        : m_config.mode == SimulationConfig::Mode::MolecularDynamics ? QStringLiteral("md")
        : m_config.mode == SimulationConfig::Mode::SinglePoint       ? QStringLiteral("sp")
                                                                     : QStringLiteral("opt");
    m_liveState.method = m_config.method;
    m_liveState.totalSteps = m_config.steps;
    m_liveState.targetTemperature = m_tempSlider ? m_tempSlider->value() : m_config.temperature;

    // The container's volume, so a caller can turn the atom masses into a density
    // without reaching into the config from another thread. Auto-sized walls
    // (all bounds zero) have no volume to report -- curcuma picks those at run
    // time. Claude Generated 2026.
    m_liveState.containerVolume = m_config.containerVolume();
    if (!m_liveState.running) {
        m_liveState.paused = false;
    }
    emit liveStateChanged(m_liveState);
}

void SimulationControlWidget::onStopClicked()
{
    if (m_backend) {
        m_backend->requestStop();
        // Claude Generated 2026 - curcuma's QM SCF has no in-process stop: the run ends after the step.
        if (methodcatalog::isAbInitio(m_config.method))
            m_statusLabel->setText(tr("Stopping after the current step (the SCF of this step runs to its end) ..."));
    } else if (m_spBusy)
        emit singlePointCancelRequested();  // drops the result; the SCF runs to its end
}

void SimulationControlWidget::onFrameReady(SimulationFramePtr frame)
{
    if (!frame)
        return;

    // Claude Generated 2026 - hand the frame on before anything else: a watcher
    // reads the geometry that just arrived, and it must not wait for the label
    // formatting below.
    emit frameObserved(frame);

    // Measure actual FPS (update every second)
    m_frameCount++;
    if (!m_fpsTimer.isValid() || m_fpsTimer.elapsed() >= 1000) {
        qint64 elapsed = m_fpsTimer.isValid() ? m_fpsTimer.elapsed() : 1000;
        m_actualFps = 1000.0 * m_frameCount / elapsed;
        m_frameCount = 0;
        m_fpsTimer.restart();
        // Same line for local and remote runs, so the two rates can be compared in remote.log
        // (Claude Generated 2026). A limit of 0 is not unthrottled: SimulationWorker paces it at 60 steps/s.
#ifdef QURCUMA_REMOTE
        const bool remoteRun = qobject_cast<remote::RemoteBackend*>(m_backend) != nullptr;
#else
        const bool remoteRun = false;
#endif
        remote::appendLog(remoteRun ? QStringLiteral("gui remote") : QStringLiteral("gui local"),
            tr("rate: %1 frames/s received, %2 atoms, %3, fps limit %4, step %5")
                .arg(m_actualFps, 0, 'f', 1).arg(m_atoms.size()).arg(m_config.method).arg(m_config.fpsLimit).arg(frame->step));
    }

    // Format FPS string: red when actual < configured limit
    QString fpsText;
    if (m_actualFps < m_config.fpsLimit) {
        fpsText = tr("<span style='color:red'>%1 fps</span>").arg(m_actualFps, 0, 'f', 1);
    } else {
        fpsText = tr("%1 fps").arg(m_actualFps, 0, 'f', 1);
    }

    // Claude Generated 2026 - keep the live record in step with the label, so a
    // caller outside the dock reads the same numbers the operator is looking at.
    m_liveState.step = frame->step;
    m_liveState.energy = frame->energy;
    m_liveState.kineticEnergy = frame->ekin;
    m_liveState.timeFs = frame->step * m_config.timestep;
    m_liveState.externalWork = frame->externalWork;

    if (m_config.mode == SimulationConfig::Mode::MolecularDynamics) {
        const double kB_Eh = 3.1668114e-6;
        double tempK = (frame->ekin > 0 && !m_atoms.isEmpty())
            ? (2.0 * frame->ekin) / (3.0 * m_atoms.size() * kB_Eh)
            : 0.0;
        m_liveState.temperature = tempK;
        m_statusLabel->setText(
            tr("Step %1 | E= %2 Eh | T≈ %3 K | %4")
                .arg(frame->step)
                .arg(frame->energy, 0, 'f', 6)
                .arg(tempK, 0, 'f', 0)
                .arg(fpsText));
    } else {
        m_statusLabel->setText(
            tr("Iter %1 | E= %2 Eh | %3")
                .arg(frame->step)
                .arg(frame->energy, 0, 'f', 8)
                .arg(fpsText));
    }

    // Reaction events (reactive GFN-FF): one table row per formed/broken bond.
    // Claude Generated 2026.
    if (!frame->events.isEmpty() && m_reactEventTable) {
        auto label = [this](int i) {
            const QString el = (i >= 0 && i < m_atoms.size()) ? m_atoms[i].element : QStringLiteral("?");
            return el + QString::number(i + 1);
        };
        for (const ReactEventView& ev : frame->events) {
            const double tFs = ev.step * m_config.timestep;
            const QString dE = std::isfinite(ev.deJumpKJmol)
                ? QString::number(ev.deJumpKJmol, 'f', 1) : QStringLiteral("–");
            bool first = true;
            auto addRow = [&](const QPair<int, int>& p, const QString& what) {
                const QString text = tr("%1–%2 %3").arg(label(p.first), label(p.second), what);
                const int r = m_reactEventTable->rowCount();
                m_reactEventTable->insertRow(r);
                m_reactEventTable->setItem(r, 0, new QTableWidgetItem(QString::number(ev.step)));
                m_reactEventTable->setItem(r, 1, new QTableWidgetItem(QString::number(tFs, 'f', 1)));
                m_reactEventTable->setItem(r, 2, new QTableWidgetItem(text));
                m_reactEventTable->setItem(r, 3, new QTableWidgetItem(first ? dE : QString()));
                m_reactEventTable->scrollToBottom();
                emit reactionEvent(ev.step, tr("REACT step %1 (%2 fs): %3%4")
                    .arg(ev.step).arg(tFs, 0, 'f', 1).arg(text)
                    .arg(first ? tr(", dE_jump = %1 kJ/mol").arg(dE) : QString()));
                first = false;
            };
            for (const auto& p : ev.formed)
                addRow(p, tr("formed"));
            for (const auto& p : ev.broken)
                addRow(p, tr("broken"));
        }
    }

    publishLiveState();
}

// Claude Generated 2026 - Reaction events of a reactive GFN-FF run: one row per
// formed/broken bond with the step, the time and the rebuild's energy discontinuity.
// Lives in this dock because it already receives every frame on the GUI thread and
// holds the element symbols for the atom labels.
QGroupBox* SimulationControlWidget::createReactEventsGroup()
{
    m_reactEventsGroup = new QGroupBox(tr("Reaction Events"), this);
    auto* lay = new QVBoxLayout(m_reactEventsGroup);

    m_reactEventTable = new QTableWidget(0, 4, m_reactEventsGroup);
    m_reactEventTable->setHorizontalHeaderLabels({ tr("Step"), tr("t [fs]"), tr("Event"), tr("ΔE [kJ/mol]") });
    m_reactEventTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_reactEventTable->verticalHeader()->setVisible(false);
    m_reactEventTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_reactEventTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_reactEventTable->setMaximumHeight(160);
    m_reactEventTable->setToolTip(tr("Bonds the force field formed or broke during this run. "
        "ΔE is the potential-energy discontinuity of the topology rebuild: a formation "
        "releases the bond well in one step, a break removes the residual well."));
    lay->addWidget(m_reactEventTable);

    auto* row = new QHBoxLayout;
    m_snapshotOnEventCheck = new QCheckBox(tr("Snapshot on event"), m_reactEventsGroup);
    m_snapshotOnEventCheck->setToolTip(tr("Store a structure snapshot (Snapshots tab) at every reaction event."));
    row->addWidget(m_snapshotOnEventCheck);
    row->addStretch();
    auto* clearBtn = new QPushButton(tr("Clear"), m_reactEventsGroup);
    connect(clearBtn, &QPushButton::clicked, this, [this]() { m_reactEventTable->setRowCount(0); });
    row->addWidget(clearBtn);
    lay->addLayout(row);

    m_reactEventsGroup->setVisible(false);
    return m_reactEventsGroup;
}

void SimulationControlWidget::updateReactEventsVisibility()
{
    if (!m_methodCombo || !m_topologyModeCombo || !m_modeCombo)
        return;
    const bool isMD = (m_modeCombo->currentData().toInt()
        == static_cast<int>(SimulationConfig::Mode::MolecularDynamics));
    const bool isGFNFF = m_methodCombo->currentData().toString() == QLatin1String("gfnff");
    const bool isReact = isGFNFF
        && m_topologyModeCombo->currentData().toString() == QLatin1String("react");

    updateMethodRows();  // the Topology row itself (Advanced, GFN-FF only)
    if (m_reactGroup)
        m_reactGroup->setVisible(isMD && isReact);
    if (m_reactEventsGroup)
        m_reactEventsGroup->setVisible(isMD && isReact);

    // RATTLE builds its constraint list once at initialisation, so it would keep
    // constraining bonds that have since broken; curcuma refuses the combination at
    // start-up. Take the choice away here rather than let the run fail.
    if (m_rattleSection) {
        if (isReact && m_rattleSection->isSwitchedOn()) {
            m_rattleSection->setSwitchedOn(false);
            emit configChanged(buildConfig());
        }
        m_rattleSection->setEnabled(!isReact);
        m_rattleSection->setToolTip(isReact
            ? tr("RATTLE is unavailable in reactive mode: the constraint list is built once at "
                 "initialisation and cannot follow bonds that form or break.")
            : QString());
    }
}

void SimulationControlWidget::onSimulationFinished(const QString& reason, bool aborted)
{
    setRunning(false);
    if (m_backend) {
        m_backend->deleteLater();  // its thread has finished; the backend goes with it
        m_backend = nullptr;
    }
    if (m_paused) {
        m_paused = false;
        emit pauseStateChanged(false);
    }

    // Report WHY the run ended, not just that it did. An abort (unstable dynamics,
    // a runaway temperature, a broken topology) otherwise reads exactly like a
    // completed run, because curcuma's own messages are gated behind verbosity 1
    // and the GUI runs the engine silently. Claude Generated 2026.
    if (aborted) {
        setState(tr("● Aborted"), "#c0392b");  // red
        m_statusLabel->setText(tr("Aborted: %1").arg(reason));
    } else {
        setState(tr("● Finished"), "#7f8c8d");  // grey
        m_statusLabel->setText(reason.isEmpty() ? tr("Finished.") : tr("Finished: %1").arg(reason));
    }
    if (!reason.isEmpty())
        emit runEnded(reason, aborted);
    emit simulationFinished();
}

// Claude Generated 2026 - Mirror MainWindow's modified-state in the dock UI.
void SimulationControlWidget::setStructureModified(bool modified)
{
    m_structureModifiedState = modified;
    if (m_modifiedLabel)
        m_modifiedLabel->setVisible(modified);
    if (m_saveBtn)
        m_saveBtn->setEnabled(!m_running && m_structureModifiedState);
    // Reset availability is driven by setResetEnabled(); do not disable it here.
}

void SimulationControlWidget::setResetEnabled(bool enabled)
{
    if (m_resetBtn)
        m_resetBtn->setEnabled(enabled);
}

void SimulationControlWidget::onModeChanged(int /*index*/)
{
    const SimulationConfig::Mode task = currentTask();
    const bool isMD = task == SimulationConfig::Mode::MolecularDynamics;
    const bool isOpt = task == SimulationConfig::Mode::GeometryOptimization;
    const bool isSP = task == SimulationConfig::Mode::SinglePoint;
    const bool dynamic = isMD || isOpt;  // runs in a SimulationBackend, frame by frame

    // Claude Generated 2026 (Calculation panel redesign) - the task's main setting next to it,
    // its other settings in the What advanced part; a single point has no frames, so no speed,
    // stride, grab, trajectory or timing rows
    // (updateAdvancedToggles hides the Do advanced part).
    m_mdMain->setVisible(isMD);
    m_mdAdvanced->setVisible(isMD);
    m_optMain->setVisible(isOpt);
    m_optAdvanced->setVisible(isOpt);
    if (m_holdSection) {
        m_holdSection->setVisible(dynamic);
        updateHoldInfo();
    }
    m_spNoteLabel->setVisible(isSP);
    if (m_spResultBox)
        m_spResultBox->setVisible(isSP);
    updateAdvancedToggles();
    updateTaskSummary();
    updateSinglePointNote();
    refreshGpuChoices();
    if (!m_running && !m_spBusy) {
        m_stepBtn->setEnabled(dynamic);
        m_startBtn->setEnabled(task != SimulationConfig::Mode::MonteCarlo);
    }
    m_pauseBtn->setToolTip(dynamic ? tr("Pause / resume auto-run") : tr("A single point cannot be paused."));
    m_stepBtn->setToolTip(dynamic ? tr("Step once (one MD step / one Opt iteration)")
                                  : tr("Only MD and optimisation have single steps."));
    if (rebuildMethodCombo())
        updateChargeSpinWarning();
    updateMethodRows();
    updateReactEventsVisibility();        // reactive groups are MD + gfnff + react only
}

// Claude Generated 2026 - Live confinement-wall boundary feedback. count == 0
// => all atoms inside (green check); count > 0 => N atoms outside the wall
// (warning). The 3D wireframe is recoloured red independently by the viewer.
void SimulationControlWidget::setWallViolationCount(int count)
{
    if (!m_wallStatusLabel)
        return;
    if (count <= 0) {
        m_wallStatusLabel->setText(tr("✓ all atoms inside the wall"));
        m_wallStatusLabel->setStyleSheet(QStringLiteral("color: #4caf50;"));
    } else {
        m_wallStatusLabel->setText(tr("⚠ %1 atom(s) outside the wall").arg(count));
        m_wallStatusLabel->setStyleSheet(QStringLiteral("color: #e05757; font-weight: bold;"));
    }
}

// Claude Generated 2026 - Programmatic mode setter for the CLI auto-start
// (-md / -opt). Drives the combo via findData + setCurrentIndex so the existing
// currentIndexChanged -> onModeChanged connection toggles the MD/Opt group
// visibility and buildConfig() picks up the requested mode.
void SimulationControlWidget::setMode(SimulationConfig::Mode mode)
{
    if (!m_modeCombo)
        return;
    const int idx = m_modeCombo->findData(static_cast<int>(mode));
    if (idx < 0) {
        qWarning() << "setMode: unknown mode" << static_cast<int>(mode);
        return;
    }
    m_modeCombo->setCurrentIndex(idx);
}

void SimulationControlWidget::setRecipeMenu(QMenu* menu)
{
    if (m_recipeButton)
        m_recipeButton->setMenu(menu);
}

void SimulationControlWidget::setRunning(bool running)
{
    m_running = running;
    if (!running)
        m_paused = false;
    if (m_recipeButton)
        m_recipeButton->setEnabled(!running);
    m_startBtn->setEnabled(!running);
    m_pauseBtn->setEnabled(running);
    m_stopBtn->setEnabled(running);
    // Step is the inverse: enabled when idle so the user can iterate manually (MD/Opt only).
    {
        const SimulationConfig::Mode task = currentTask();
        m_stepBtn->setEnabled(!running && (task == SimulationConfig::Mode::MolecularDynamics
                                           || task == SimulationConfig::Mode::GeometryOptimization));
    }
    m_saveBtn->setEnabled(!m_running && m_structureModifiedState);
    // Reset stays enabled while running so the user can abort and revert at any
    // time. Its own availability is controlled by setResetEnabled().
    m_modeCombo->setEnabled(!running);
    m_methodCombo->setEnabled(!running);
#ifdef QURCUMA_REMOTE
    if (m_computeCombo) {
        m_computeCombo->setEnabled(!running);
        m_serverCommandEdit->setEnabled(!running && !m_computeCombo->currentData().toString().isEmpty());
        m_serverTrajectoryCheck->setEnabled(!running && !m_computeCombo->currentData().toString().isEmpty());
    }
#endif
    m_chargeSpin->setEnabled(!running);
    m_spinSpin->setEnabled(!running);
    m_optimizerCombo->setEnabled(!running);
    // Temperature slider stays editable during a run — that is the whole point of the live
    // setpoint; a drag is forwarded to the worker (temperatureChanged). Claude Generated 2026.
    // The ramp/region configuration is fixed at start, so those lock while running.
    m_tempRampEnableCheck->setEnabled(!running);
    m_tempRampTable->setEnabled(!running);
    m_tempRegionEnableCheck->setEnabled(!running);
    m_tempRegionTable->setEnabled(!running);
    if (!running && m_tempOverrideLabel)
        m_tempOverrideLabel->setVisible(false);  // clear the override badge on (re)start
    m_timestepSpin->setEnabled(!running);
    m_stepsSpin->setEnabled(!running);
    m_maxIterSpin->setEnabled(!running);
    // Thermostat type/params are fixed for the duration of a run (Claude Generated 2026);
    // which of them are shown is updateThermostatRows' job.
    m_thermostatCombo->setEnabled(!running);
    m_couplingSpin->setEnabled(!running);
    m_andersenProbSpin->setEnabled(!running);
    m_noseChainSpin->setEnabled(!running);
    // Speed stays editable during a run — the user often wants to slow down
    // or speed up a live MD/Opt without stopping it.
    // m_fpsLimitSpin->setEnabled(!running);
    m_hmassSpin->setEnabled(!running);
    m_gpuCombo->setEnabled(!running);
    if (m_threadsSpin)
        m_threadsSpin->setEnabled(!running);   // read at the start of a run
    if (m_basisCombo)
        m_basisCombo->setEnabled(!running);
    m_writeTrjCheck->setEnabled(!running);
    m_perfCheck->setEnabled(!running);
    m_convergenceSpin->setEnabled(!running);
    m_energyConvergenceSpin->setEnabled(!running);
    if (m_optKeepParamsCheck)
        m_optKeepParamsCheck->setEnabled(!running);
    m_rattleEnableCheck->setEnabled(!running);
    m_rattleCombo->setEnabled(!running);
    m_rattle12Check->setEnabled(!running);
    m_rattle13Check->setEnabled(!running);
    m_rattleTol12Spin->setEnabled(!running);
    m_rattleTol13Spin->setEnabled(!running);
    m_rattleMaxIterSpin->setEnabled(!running);

    // Claude Generated 2026 - RMSD-MTD controls lock during a run.
    m_rmsdMtdEnableCheck->setEnabled(!running);
    m_rmsdMtdKSpin->setEnabled(!running);
    m_rmsdMtdAlphaSpin->setEnabled(!running);
    m_rmsdMtdAtomsEdit->setEnabled(!running);
    m_rmsdMtdRefFileEdit->setEnabled(!running);
    m_rmsdMtdMaxGaussiansSpin->setEnabled(!running);
    m_rmsdMtdMaxHeightSpin->setEnabled(!running);
    m_rmsdMtdStrideSpin->setEnabled(!running);
    m_rmsdMtdRdepSpin->setEnabled(!running);
    m_rmsdMtdWtmtdCheck->setEnabled(!running);
    m_rmsdMtdFreezeCheck->setEnabled(!running);
    // ΔT stays gated by wtmtd; re-apply that constraint after the run-state pass.
    m_rmsdMtdDtSpin->setEnabled(!running && m_rmsdMtdWtmtdCheck->isChecked());

    emit simulationRunningChanged(running);

    publishLiveState();
}

// Claude Generated 2026 - Update the state pill (color-coded run-state indicator
// next to the button bar). Pass a plain text + a CSS color name.
void SimulationControlWidget::setState(const QString& label, const QString& color)
{
    if (!m_stateLabel)
        return;
    m_stateLabel->setText(QStringLiteral("<span style='color:%1; font-weight:600;'>%2</span>")
                              .arg(color, label.toHtmlEscaped()));
}

double SimulationControlWidget::temperature() const
{
    return m_tempSlider ? m_tempSlider->value() : 0.0;
}

void SimulationControlWidget::setTemperature(double kelvin)
{
    if (m_tempSlider)
        m_tempSlider->setValue(qBound(m_tempSlider->minimum(), kelvin, m_tempSlider->maximum()));
}

double SimulationControlWidget::temperatureMinimum() const
{
    return m_tempSlider ? m_tempSlider->minimum() : 0.0;
}

double SimulationControlWidget::temperatureMaximum() const
{
    return m_tempSlider ? m_tempSlider->maximum() : 0.0;
}

// The slider keeps its value inside the new range (ThermoTrack::setRange clamps it).
void SimulationControlWidget::setTemperatureRange(double minimum, double maximum)
{
    if (!m_tempSlider)
        return;
    maximum = qMax(maximum, minimum + 1.0);
    m_tempSlider->setRange(minimum, maximum);
}

QString SimulationControlWidget::method() const
{
    return m_methodCombo ? m_methodCombo->currentData().toString() : QString();
}

void SimulationControlWidget::setMethod(const QString& key)
{
    if (!m_methodCombo || !m_methodCombo->isEnabled())  // locked while a run is active
        return;
    const int index = m_methodCombo->findData(key);
    if (index >= 0)
        m_methodCombo->setCurrentIndex(index);
}
