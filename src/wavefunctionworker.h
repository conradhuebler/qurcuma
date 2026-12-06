// wavefunctionworker.h - Off-thread orbital/density grids and isosurfaces
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Lives on its own QThread (MainWindow::setupWavefunction). One request =
// one orbital (or a density: total, alpha, beta, spin) on a grid plus its isosurface(s). A newer request cancels the one
// running (the grid loops poll an atomic flag) and queued older ones return at once. The last field
// is kept, so a new isovalue or a colour change of the same orbital only re-runs marching
// tetrahedra.
#pragma once

#include "wavefunction/orbitalgrid.h"
#include "wavefunction/wavefunction.h"

#include <QByteArray>
#include <QObject>
#include <QVector3D>

#include <atomic>
#include <memory>
#include <vector>

class WavefunctionWorker : public QObject
{
    Q_OBJECT
public:
    struct Request {
        quint64 id = 0;
        std::shared_ptr<const wfn::Wavefunction> wavefunction;
        int orbital = -1;            ///< MO index, -1 = electron density
        bool beta = false;           ///< orbital of the beta channel (open shell only)
        wfn::DensityKind density = wfn::DensityKind::Total;  ///< which density for orbital -1
        double isovalue = 0.05;      ///< psi (1/Bohr^1.5) or rho (e/Bohr^3)
        double spacingAngstrom = 0.15;
        double marginAngstrom = 4.0;
        QVector3D offset;            ///< viewer frame minus file frame, Angstrom
    };
    /// Two meshes in SurfaceGeometry layout (6 floats per vertex, uint32 indices).
    struct Result {
        quint64 id = 0;
        QByteArray verticesA, indicesA, verticesB, indicesB;
        QVector3D minA, maxA, minB, maxB;
        int gridPoints = 0;
        int triangles = 0;
        qint64 milliseconds = 0;
        double fieldMin = 0.0, fieldMax = 0.0;
    };

    explicit WavefunctionWorker(QObject* parent = nullptr);

    /// GUI thread: announce @p id as the newest request and stop the one running.
    void supersede(quint64 id);

public slots:
    void compute(WavefunctionWorker::Request request);

signals:
    void finished(const WavefunctionWorker::Result& result);
    void failed(quint64 id, const QString& message);

private:
    std::atomic<quint64> m_latest{ 0 };
    std::atomic<bool> m_cancel{ false };

    // Cache of the last evaluated field.
    std::shared_ptr<const wfn::Wavefunction> m_fieldSource;
    int m_fieldOrbital = -2;
    bool m_fieldBeta = false;
    wfn::DensityKind m_fieldDensity = wfn::DensityKind::Total;
    double m_fieldSpacing = 0.0;
    double m_fieldMargin = 0.0;
    std::vector<float> m_field;
};

Q_DECLARE_METATYPE(WavefunctionWorker::Request)
Q_DECLARE_METATYPE(WavefunctionWorker::Result)
