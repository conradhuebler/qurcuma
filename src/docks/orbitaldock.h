// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// OrbitalDock - viewer for the molecular orbitals and electron density of a loaded wavefunction
// (curcuma state file, `-wf_save`) or of one computed in process. Top box: source and status,
// "Recalculate" (sets the Calculation panel to Single point + Orbitals with the method shown here
// and runs it; the dock has no method choice of its own since Dec 2026), Save State File, charge
// and unpaired electrons as the panel holds them. Lists the MOs (energy, occupation, HOMO/LUMO; open
// shell: alpha or beta), chooses orbital or density (open shell: total, spin, alpha, beta),
// isovalue, grid spacing, colours and opacity. Holds no data of its own beyond the list it shows:
// MainWindow owns the wavefunction, the worker and the scene, and acts on the signals here.
//
// Claude Generated 2026.
#pragma once

#include "dockconfig.h"

#include <QColor>
#include <QDockWidget>

#include <vector>

namespace wfn {
struct Wavefunction;
}

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSlider;
class QStackedWidget;
class QTableWidget;

class OrbitalDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit OrbitalDock(QWidget* parent = nullptr);

    /// Fill the list from @p wf (title @p name) and select the HOMO; emits nothing.
    void setWavefunction(const wfn::Wavefunction& wf, const QString& name);
    /// Back to the "nothing loaded" page.
    void clearWavefunction();
    /// One line under the list: progress, result or why nothing is shown.
    void setStatus(const QString& text);
    /// Disable the controls while the shown structure differs from the file's.
    void setStructureMatches(bool matches);

    // Claude Generated 2026 - In-process calculation (phase 2, docs/WP-wavefunction.md).
    /// Method of the wavefunction shown ("gfn2"/"gfn1"), which Recalculate repeats; empty before one.
    QString calculationMethod() const { return m_method; }
    void setCalculationMethod(const QString& method);
    /// Basis set of the wavefunction shown (native QM), which Recalculate repeats; empty for GFN.
    QString calculationBasis() const { return m_basis; }
    void setCalculationBasis(const QString& basis) { m_basis = basis; }
    /// Charge and unpaired electrons the next calculation uses (read-only here: the Simulation
    /// panel holds them, so MD, optimisation and orbitals see the same system).
    void setChargeSpin(int charge, int spin);
    /// While running, "Recalculate" turns into "Cancel".
    void setCalculationRunning(bool running);
    /// One line for the calculation: what runs, what failed, why a result was dropped.
    void setCalculationStatus(const QString& text, bool error = false);
    /// Is there a state file behind the shown wavefunction that can be saved?
    void setCanSave(bool canSave);

    int currentOrbital() const;          ///< -1 = electron density
    /// Claude Generated 2026 - open shell: the MO list shows the beta orbitals.
    bool currentBeta() const;
    /// Which density: 0 total, 1 alpha, 2 beta, 3 spin (alpha - beta) = wfn::DensityKind order.
    int densityKind() const;
    double isovalue() const;
    double spacingAngstrom() const;
    bool surfacesShown() const;
    QColor colorA() const { return m_colorA; }
    QColor colorB() const { return m_colorB; }
    float opacity() const;

signals:
    /// Orbital (or density, -1), isovalue or grid changed: compute the surfaces again.
    void surfaceRequested();
    void surfacesShownChanged(bool shown);
    void styleChanged(const QColor& a, const QColor& b, float opacity);
    /// Claude Generated 2026 - "Recalculate" pressed: run the Calculation panel as single point with
    /// orbitals for the shown structure, with calculationMethod() (WP compute unification U3).
    void recalculateRequested();
    void cancelRequested();
    /// "Save State File..." pressed.
    void saveRequested();

private:
    void updateModeControls();
    void fillTable(bool beta);

    QString m_method;
    QString m_basis;
    // MO energies and occupations per channel, for the list (alpha = restricted when not open shell)
    std::vector<double> m_energies[2], m_occupations[2];
    int m_homo[2] = { -1, -1 };
    bool m_openShell = false;
    QComboBox* m_channelCombo = nullptr;
    QComboBox* m_densityCombo = nullptr;
    QWidget* m_channelRow = nullptr;
    QLabel* m_chargeSpinLabel = nullptr;
    QPushButton* m_calcButton = nullptr;
    QPushButton* m_saveButton = nullptr;
    QLabel* m_calcStatusLabel = nullptr;
    bool m_calcRunning = false;
    QStackedWidget* m_pages = nullptr;
    QLabel* m_fileLabel = nullptr;
    QLabel* m_infoLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_mismatchLabel = nullptr;
    QWidget* m_controls = nullptr;
    QRadioButton* m_orbitalRadio = nullptr;
    QRadioButton* m_densityRadio = nullptr;
    QCheckBox* m_showCheck = nullptr;
    QTableWidget* m_table = nullptr;
    QDoubleSpinBox* m_isoSpin = nullptr;
    QDoubleSpinBox* m_spacingSpin = nullptr;
    QPushButton* m_colorAButton = nullptr;
    QPushButton* m_colorBButton = nullptr;
    QLabel* m_colorBLabel = nullptr;
    QSlider* m_opacitySlider = nullptr;
    QColor m_colorA{ 40, 110, 230 };
    QColor m_colorB{ 230, 80, 40 };
    double m_orbitalIso = 0.05;   ///< remembered per mode while switching
    double m_densityIso = 0.02;
};
