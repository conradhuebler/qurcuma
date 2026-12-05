// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// fillcontainerdialog — pick fragments and copy counts, and the container they
// go into, for build::fillContainer; optionally a solvent (library or file) that
// tops the container up to a target density. Pre-fills the container from the
// current confinement-wall settings so the packed scene matches the wall the
// simulation will use. Claude Generated 2026.
#pragma once

#include "scenefiller.h"
#include "simulationworker.h"  // SimulationConfig (wall settings)

#include <QDialog>
#include <QVector>

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QTableWidget;
class QStackedWidget;

class FillContainerDialog : public QDialog {
    Q_OBJECT
public:
    /** @param cfg supplies the container pre-fill (wall type, radius, bounds). */
    explicit FillContainerDialog(const SimulationConfig& cfg, QWidget* parent = nullptr);

    /** @brief Fragment/count rows with a count > 0. Pointers into the fragment library. */
    QVector<build::FillRequest> requests() const;
    build::Container container() const;
    float minDistance() const;
    quint32 seed() const;

    /** @brief True when the user wants the confinement wall set to this container. */
    bool applyToWall() const;

    /** @brief True when the container is topped up with a solvent to a target density,
     *  after the rows with fixed counts. Claude Generated 2026. */
    bool fillToDensity() const;
    /** @brief The solvent that fills up: a library molecule or one read from a file
     *  (owned by the dialog). Null when none is chosen. */
    const build::Fragment* fillMolecule() const;
    /** @brief Target density of the whole container content [g/cm^3]. */
    double targetDensity() const;

private:
    void addRow(const QString& fragmentName = QString(), int count = 1);
    void onSolventChosen(int index);

    QTableWidget* m_table = nullptr;
    QComboBox* m_shapeCombo = nullptr;
    QStackedWidget* m_shapeStack = nullptr;
    QDoubleSpinBox* m_radiusSpin = nullptr;
    QDoubleSpinBox* m_boxSpin[3][2] {};   // [axis][min,max]
    QDoubleSpinBox* m_minDistSpin = nullptr;
    QSpinBox* m_seedSpin = nullptr;
    class QCheckBox* m_applyWallCheck = nullptr;
    class QCheckBox* m_densityCheck = nullptr;
    QComboBox* m_solventCombo = nullptr;
    QDoubleSpinBox* m_densitySpin = nullptr;
    build::Fragment m_fileFragment;   // solvent read from a file
    int m_fileItem = -1;              // combo index of the file entry, -1 = none yet
    int m_solventIndex = 0;           // last valid solvent choice, restored on a cancelled file pick
    int m_wallPotential = 0;          // the dock's wall potential (2 = periodic)
};
