// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// OrbitalDock implementation.
//
// Claude Generated 2026.

#include "orbitaldock.h"

#include "../wavefunction/wavefunction.h"
#include "../widgets/colorswatch.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

constexpr double kEvPerHartree = 27.211386245988;  // CODATA 2018

/// "HOMO", "HOMO-2", "LUMO+1" relative to the HOMO index, empty farther away than 5.
QString frontierLabel(int mo, int homo)
{
    if (homo < 0)
        return QString();
    if (mo <= homo && homo - mo <= 5)
        return mo == homo ? QStringLiteral("HOMO") : QStringLiteral("HOMO-%1").arg(homo - mo);
    if (mo > homo && mo - homo - 1 <= 5)
        return mo == homo + 1 ? QStringLiteral("LUMO") : QStringLiteral("LUMO+%1").arg(mo - homo - 1);
    return QString();
}

}  // namespace

OrbitalDock::OrbitalDock(QWidget* parent)
    : QDockWidget(DockConfig::OrbitalDockTitle, parent)
{
    setObjectName(DockConfig::OrbitalDockObjectName);
    setAllowedAreas(Qt::RightDockWidgetArea | Qt::LeftDockWidgetArea);

    auto* root = new QWidget(this);
    auto* rootColumn = new QVBoxLayout(root);
    rootColumn->setContentsMargins(0, 0, 0, 0);

    // --- calculation (always visible, also with nothing loaded) ------------
    // Claude Generated 2026 - phase 2: compute the shown structure in process.
    auto* calcBox = new QGroupBox(tr("Calculate for the shown structure"), root);
    auto* calcColumn = new QVBoxLayout(calcBox);
    auto* calcRow = new QHBoxLayout;
    m_methodCombo = new QComboBox(calcBox);
    m_methodCombo->addItem(QStringLiteral("GFN2-xTB"), QStringLiteral("gfn2"));
    m_methodCombo->addItem(QStringLiteral("GFN1-xTB"), QStringLiteral("gfn1"));
    m_methodCombo->setToolTip(tr("Semi-empirical tight-binding method of the SCF (curcuma, native)."));
    calcRow->addWidget(m_methodCombo);
    m_calcButton = new QPushButton(tr("Calculate"), calcBox);
    m_calcButton->setToolTip(tr("Run the SCF for the structure shown now and show its orbitals and "
                                "electron density. Runs in the background; the structure is not changed."));
    calcRow->addWidget(m_calcButton);
    m_saveButton = new QPushButton(tr("Save State File..."), calcBox);
    m_saveButton->setToolTip(tr("Save the wavefunction (curcuma state file, JSON or CBOR) to a file "
                                "of your choice; curcuma -wf_restart and qurcuma can read it."));
    m_saveButton->setEnabled(false);
    calcRow->addWidget(m_saveButton);
    calcRow->addStretch();
    calcColumn->addLayout(calcRow);
    m_chargeSpinLabel = new QLabel(calcBox);
    m_chargeSpinLabel->setWordWrap(true);
    m_chargeSpinLabel->setToolTip(tr("Set charge and unpaired electrons in the Simulation panel "
                                     "(Method section); MD, optimisation and orbitals use the same values."));
    calcColumn->addWidget(m_chargeSpinLabel);
    m_calcStatusLabel = new QLabel(calcBox);
    m_calcStatusLabel->setWordWrap(true);
    m_calcStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_calcStatusLabel->hide();
    calcColumn->addWidget(m_calcStatusLabel);
    rootColumn->addWidget(calcBox);
    setChargeSpin(0, 0);

    m_pages = new QStackedWidget(root);
    rootColumn->addWidget(m_pages, 1);

    // --- page 0: nothing loaded -------------------------------------------
    auto* empty = new QLabel(tr("No wavefunction yet.\n\nPress Calculate above, or open a state file "
                                "written by curcuma -wf_save (File > Open Wavefunction...)."), m_pages);
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    empty->setEnabled(false);
    m_pages->addWidget(empty);

    // --- page 1: a wavefunction -------------------------------------------
    auto* page = new QWidget(m_pages);
    auto* column = new QVBoxLayout(page);

    m_fileLabel = new QLabel(page);
    m_fileLabel->setWordWrap(true);
    QFont bold = m_fileLabel->font();
    bold.setBold(true);
    m_fileLabel->setFont(bold);
    column->addWidget(m_fileLabel);
    m_infoLabel = new QLabel(page);
    m_infoLabel->setWordWrap(true);
    m_infoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    column->addWidget(m_infoLabel);

    m_mismatchLabel = new QLabel(tr("The structure shown is not the one of this file; "
                                    "the surfaces were removed. They return when the structure "
                                    "is the file's again (undo, or open the file again)."), page);
    m_mismatchLabel->setWordWrap(true);
    m_mismatchLabel->setStyleSheet(QStringLiteral("color: #c05000;"));
    m_mismatchLabel->hide();
    column->addWidget(m_mismatchLabel);

    m_controls = new QWidget(page);
    auto* controls = new QVBoxLayout(m_controls);
    controls->setContentsMargins(0, 0, 0, 0);

    auto* modeRow = new QHBoxLayout;
    m_orbitalRadio = new QRadioButton(tr("Orbital"), m_controls);
    m_densityRadio = new QRadioButton(tr("Electron density"), m_controls);
    m_orbitalRadio->setToolTip(tr("Show the orbital selected in the list: two lobes, one per sign."));
    m_densityRadio->setToolTip(tr("Show the valence electron density, the sum of f_i |psi_i|^2 "
                                  "over the occupied orbitals."));
    m_orbitalRadio->setChecked(true);
    auto* group = new QButtonGroup(this);
    group->addButton(m_orbitalRadio);
    group->addButton(m_densityRadio);
    modeRow->addWidget(m_orbitalRadio);
    modeRow->addWidget(m_densityRadio);
    modeRow->addStretch();
    controls->addLayout(modeRow);

    m_table = new QTableWidget(0, 4, m_controls);
    m_table->setHorizontalHeaderLabels({ tr("#"), tr("Orbital"), tr("Energy (eV)"), tr("Occ.") });
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setMinimumHeight(160);
    controls->addWidget(m_table, 1);

    auto* form = new QFormLayout;
    m_isoSpin = new QDoubleSpinBox(m_controls);
    m_isoSpin->setDecimals(4);
    m_isoSpin->setRange(0.0005, 1.0);
    m_isoSpin->setSingleStep(0.005);
    m_isoSpin->setValue(m_orbitalIso);
    m_isoSpin->setToolTip(tr("Surface value: |psi| in Bohr^-3/2 for an orbital, rho in electrons "
                             "per Bohr^3 for the density. Smaller values give larger surfaces."));
    form->addRow(tr("Isovalue:"), m_isoSpin);

    m_spacingSpin = new QDoubleSpinBox(m_controls);
    m_spacingSpin->setDecimals(2);
    m_spacingSpin->setRange(0.05, 0.6);
    m_spacingSpin->setSingleStep(0.05);
    m_spacingSpin->setValue(0.15);
    m_spacingSpin->setSuffix(QStringLiteral(" Å"));
    m_spacingSpin->setToolTip(tr("Distance between grid points. Finer grids give smoother "
                                 "surfaces and take longer to compute."));
    form->addRow(tr("Grid spacing:"), m_spacingSpin);

    m_colorAButton = new QPushButton(m_controls);
    m_colorBButton = new QPushButton(m_controls);
    swatch::apply(m_colorAButton, m_colorA);
    swatch::apply(m_colorBButton, m_colorB);
    form->addRow(tr("Positive / density:"), m_colorAButton);
    m_colorBLabel = new QLabel(tr("Negative:"), m_controls);
    form->addRow(m_colorBLabel, m_colorBButton);

    m_opacitySlider = new QSlider(Qt::Horizontal, m_controls);
    m_opacitySlider->setRange(10, 100);
    m_opacitySlider->setValue(75);
    form->addRow(tr("Opacity:"), m_opacitySlider);

    m_showCheck = new QCheckBox(tr("Show surfaces"), m_controls);
    m_showCheck->setChecked(true);
    form->addRow(QString(), m_showCheck);
    controls->addLayout(form);
    column->addWidget(m_controls, 1);

    m_statusLabel = new QLabel(page);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setEnabled(false);
    column->addWidget(m_statusLabel);

    m_pages->addWidget(page);
    setWidget(root);

    // --- wiring -----------------------------------------------------------
    connect(m_calcButton, &QPushButton::clicked, this, [this]() {
        if (m_calcRunning)
            emit cancelRequested();
        else
            emit calculateRequested(calculationMethod());
    });
    connect(m_saveButton, &QPushButton::clicked, this, &OrbitalDock::saveRequested);
    connect(m_orbitalRadio, &QRadioButton::toggled, this, [this](bool orbital) {
        // Each mode keeps its own isovalue: orbitals and densities live on different scales.
        if (orbital)
            m_densityIso = m_isoSpin->value();
        else
            m_orbitalIso = m_isoSpin->value();
        {
            const QSignalBlocker block(m_isoSpin);
            m_isoSpin->setValue(orbital ? m_orbitalIso : m_densityIso);
        }
        updateModeControls();
        emit surfaceRequested();
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
        if (m_orbitalRadio->isChecked())
            emit surfaceRequested();
    });
    // Spin boxes: on Enter / focus out, not on every keystroke (each value costs a recompute).
    m_isoSpin->setKeyboardTracking(false);
    m_spacingSpin->setKeyboardTracking(false);
    connect(m_isoSpin, &QDoubleSpinBox::valueChanged, this, [this]() { emit surfaceRequested(); });
    connect(m_spacingSpin, &QDoubleSpinBox::valueChanged, this, [this]() { emit surfaceRequested(); });
    connect(m_showCheck, &QCheckBox::toggled, this, &OrbitalDock::surfacesShownChanged);
    auto pick = [this](QColor& color, QPushButton* button) {
        const QColor c = QColorDialog::getColor(color, this, tr("Surface Colour"));
        if (!c.isValid())
            return;
        color = c;
        swatch::apply(button, c);
        emit styleChanged(m_colorA, m_colorB, opacity());
    };
    connect(m_colorAButton, &QPushButton::clicked, this, [this, pick]() { pick(m_colorA, m_colorAButton); });
    connect(m_colorBButton, &QPushButton::clicked, this, [this, pick]() { pick(m_colorB, m_colorBButton); });
    connect(m_opacitySlider, &QSlider::valueChanged, this,
        [this]() { emit styleChanged(m_colorA, m_colorB, opacity()); });
}

void OrbitalDock::setWavefunction(const wfn::Wavefunction& wf, const QString& name)
{
    m_fileLabel->setText(name);
    QStringList info;
    info << tr("%1, %2 atoms, %3 valence electrons").arg(wf.method.toUpper()).arg(wf.atomCount()).arg(wf.electrons, 0, 'f', 0);
    if (wf.hasEnergy)
        info << tr("E = %1 Eh").arg(wf.totalEnergy, 0, 'f', 8);
    info << (wf.converged ? tr("SCF converged (%1 iterations)").arg(wf.scfIterations)
                          : tr("SCF not converged (%1 iterations)").arg(wf.scfIterations));
    const int homo = wf.homoIndex();
    if (homo >= 0 && homo + 1 < int(wf.energies.size()))
        info << tr("HOMO-LUMO gap %1 eV")
                    .arg((wf.energies[size_t(homo + 1)] - wf.energies[size_t(homo)]) * kEvPerHartree, 0, 'f', 3);
    if (!wf.hasOrbitals())
        info << tr("The file has no orbitals (unconverged or spin-polarised SCF, or -wf_orbitals false); "
                   "only its charges can be used.");
    m_infoLabel->setText(info.join(QStringLiteral("\n")));

    {
        const QSignalBlocker block(m_table);
        m_table->setRowCount(int(wf.energies.size()));
        for (int i = 0; i < int(wf.energies.size()); ++i) {
            auto cell = [](const QString& text, Qt::Alignment align) {
                auto* item = new QTableWidgetItem(text);
                item->setTextAlignment(align | Qt::AlignVCenter);
                return item;
            };
            m_table->setItem(i, 0, cell(QString::number(i + 1), Qt::AlignRight));
            m_table->setItem(i, 1, cell(frontierLabel(i, homo), Qt::AlignLeft));
            m_table->setItem(i, 2, cell(QString::number(wf.energies[size_t(i)] * kEvPerHartree, 'f', 3), Qt::AlignRight));
            m_table->setItem(i, 3, cell(QString::number(wf.occupations[size_t(i)], 'f', 3), Qt::AlignRight));
        }
        if (homo >= 0) {
            m_table->selectRow(homo);
            m_table->scrollToItem(m_table->item(homo, 0), QAbstractItemView::PositionAtCenter);
        }
    }
    m_controls->setEnabled(wf.hasOrbitals());
    m_mismatchLabel->hide();
    m_statusLabel->clear();
    updateModeControls();
    m_pages->setCurrentIndex(1);
}

void OrbitalDock::clearWavefunction()
{
    const QSignalBlocker block(m_table);
    m_table->setRowCount(0);
    m_pages->setCurrentIndex(0);
}

void OrbitalDock::setStatus(const QString& text)
{
    m_statusLabel->setText(text);
}

void OrbitalDock::setStructureMatches(bool matches)
{
    m_mismatchLabel->setVisible(!matches);
    m_controls->setEnabled(matches && m_table->rowCount() > 0);
    if (!matches)
        m_statusLabel->clear();
}

int OrbitalDock::currentOrbital() const
{
    if (m_densityRadio->isChecked())
        return -1;
    const QList<QTableWidgetItem*> sel = m_table->selectedItems();
    return sel.isEmpty() ? -2 : sel.first()->row();
}

double OrbitalDock::isovalue() const { return m_isoSpin->value(); }
double OrbitalDock::spacingAngstrom() const { return m_spacingSpin->value(); }
bool OrbitalDock::surfacesShown() const { return m_showCheck->isChecked(); }
float OrbitalDock::opacity() const { return m_opacitySlider->value() / 100.0f; }

void OrbitalDock::updateModeControls()
{
    const bool orbital = m_orbitalRadio->isChecked();
    m_table->setEnabled(orbital);
    m_colorBButton->setEnabled(orbital);
    m_colorBLabel->setEnabled(orbital);
}

// Claude Generated 2026 - in-process calculation (phase 2).
QString OrbitalDock::calculationMethod() const
{
    return m_methodCombo->currentData().toString();
}

void OrbitalDock::setCalculationMethod(const QString& method)
{
    const int i = m_methodCombo->findData(method.toLower());
    if (i >= 0)
        m_methodCombo->setCurrentIndex(i);
}

void OrbitalDock::setChargeSpin(int charge, int spin)
{
    m_chargeSpinLabel->setText(tr("Charge %1, unpaired electrons %2 (from the Simulation panel)")
                                   .arg(charge > 0 ? QStringLiteral("+%1").arg(charge) : QString::number(charge))
                                   .arg(spin));
}

void OrbitalDock::setCalculationRunning(bool running)
{
    m_calcRunning = running;
    m_calcButton->setText(running ? tr("Cancel") : tr("Calculate"));
    m_methodCombo->setEnabled(!running);
}

void OrbitalDock::setCalculationStatus(const QString& text, bool error)
{
    m_calcStatusLabel->setText(text);
    m_calcStatusLabel->setStyleSheet(error ? QStringLiteral("color: #c03030;") : QString());
    m_calcStatusLabel->setVisible(!text.isEmpty());
}

void OrbitalDock::setCanSave(bool canSave)
{
    m_saveButton->setEnabled(canSave);
}
