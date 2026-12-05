// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// OrbitalDock - molecular orbitals and electron density of a loaded wavefunction (curcuma state
// file, `-wf_save`). Lists the MOs (energy, occupation, HOMO/LUMO), chooses orbital or density,
// isovalue, grid spacing, colours and opacity. Holds no data of its own beyond the list it shows:
// MainWindow owns the wavefunction, the worker and the scene, and acts on the signals here.
//
// Claude Generated 2026.
#pragma once

#include "dockconfig.h"

#include <QColor>
#include <QDockWidget>

namespace wfn {
struct Wavefunction;
}

class QCheckBox;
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

    int currentOrbital() const;          ///< -1 = electron density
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

private:
    void updateModeControls();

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
