// wavefunctionworker.cpp - Off-thread orbital/density grids and isosurfaces
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026.

#include "wavefunctionworker.h"

#include "wavefunction/isosurface.h"
#include "wavefunction/orbitalgrid.h"

#include <QElapsedTimer>

#include <algorithm>

namespace {

QByteArray bytesOf(const std::vector<float>& v)
{
    return QByteArray(reinterpret_cast<const char*>(v.data()), qsizetype(v.size() * sizeof(float)));
}

QByteArray bytesOf(const std::vector<uint32_t>& v)
{
    return QByteArray(reinterpret_cast<const char*>(v.data()), qsizetype(v.size() * sizeof(uint32_t)));
}

}  // namespace

WavefunctionWorker::WavefunctionWorker(QObject* parent)
    : QObject(parent)
{
}

void WavefunctionWorker::supersede(quint64 id)
{
    m_latest = id;
    m_cancel = true;
}

void WavefunctionWorker::compute(WavefunctionWorker::Request request)
{
    if (request.id != m_latest.load())
        return;  // a newer request is queued behind this one
    m_cancel = false;
    const wfn::Wavefunction* wf = request.wavefunction.get();
    if (!wf || !wf->hasOrbitals()) {
        emit failed(request.id, tr("The file contains no orbitals."));
        return;
    }
    QElapsedTimer timer;
    timer.start();

    const double spacing = request.spacingAngstrom / wfn::kAngstromPerBohr;
    const double margin = request.marginAngstrom / wfn::kAngstromPerBohr;
    const wfn::Grid grid = wfn::makeGrid(*wf, spacing, margin);
    if (grid.size() > size_t(60) * 1000 * 1000) {
        emit failed(request.id, tr("The grid would have %1 million points; choose a coarser spacing.")
                                    .arg(grid.size() / 1000000));
        return;
    }

    const bool cached = m_fieldSource == request.wavefunction && m_fieldOrbital == request.orbital
        && m_fieldBeta == request.beta && m_fieldDensity == request.density
        && m_fieldSpacing == spacing && m_fieldMargin == margin && m_field.size() == grid.size();
    if (!cached) {
        m_field.clear();
        m_fieldSource.reset();
        std::vector<float> field = request.orbital >= 0
            ? wfn::evaluateOrbital(*wf, grid, request.orbital, &m_cancel, 0, request.beta)
            : wfn::evaluateDensity(*wf, grid, &m_cancel, 0, request.density);
        if (field.empty())
            return;  // cancelled: a newer request follows
        m_field = std::move(field);
        m_fieldSource = request.wavefunction;
        m_fieldOrbital = request.orbital;
        m_fieldBeta = request.beta;
        m_fieldDensity = request.density;
        m_fieldSpacing = spacing;
        m_fieldMargin = margin;
    }
    if (m_cancel.load())
        return;

    const float offset[3] = { request.offset.x(), request.offset.y(), request.offset.z() };
    const float iso = float(request.isovalue);
    const wfn::Mesh a = wfn::extractIsosurface(m_field, grid, iso, 1.0f, offset);
    wfn::Mesh b;
    // Signed fields get a second surface for the negative value: orbitals and the spin density.
    if (request.orbital >= 0 || request.density == wfn::DensityKind::Spin)
        b = wfn::extractIsosurface(m_field, grid, iso, -1.0f, offset);

    Result r;
    r.id = request.id;
    r.verticesA = bytesOf(a.vertices);
    r.indicesA = bytesOf(a.indices);
    r.minA = QVector3D(a.minimum[0], a.minimum[1], a.minimum[2]);
    r.maxA = QVector3D(a.maximum[0], a.maximum[1], a.maximum[2]);
    r.verticesB = bytesOf(b.vertices);
    r.indicesB = bytesOf(b.indices);
    r.minB = QVector3D(b.minimum[0], b.minimum[1], b.minimum[2]);
    r.maxB = QVector3D(b.maximum[0], b.maximum[1], b.maximum[2]);
    r.gridPoints = int(grid.size());
    r.triangles = a.triangleCount() + b.triangleCount();
    const auto [lo, hi] = std::minmax_element(m_field.begin(), m_field.end());
    r.fieldMin = *lo;
    r.fieldMax = *hi;
    r.milliseconds = timer.elapsed();
    if (request.id == m_latest.load())
        emit finished(r);
}
