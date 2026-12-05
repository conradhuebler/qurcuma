// surfacegeometry.h - Triangle mesh for Qt Quick 3D (isosurfaces of orbitals and densities)
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. One SurfaceGeometry holds one indexed mesh, interleaved position + normal
// (6 floats per vertex, model-local Angstrom, like the instance tables). The desktop scene uses the
// SceneController's geometries directly; the headset scene is a second window, and Qt Quick 3D does
// not let one item serve two windows (see tableinstancing.h), so XrSceneBridge creates a mirror per
// geometry that copies the source's buffers whenever the source changes (meshChanged).
#pragma once

#include <QByteArray>
#include <QPointer>
#include <QQuick3DGeometry>
#include <QVector3D>

class SurfaceGeometry : public QQuick3DGeometry
{
    Q_OBJECT
public:
    explicit SurfaceGeometry(QQuick3DObject* parent = nullptr);

    /// Replace the mesh: @p vertices 6 floats per vertex (x y z nx ny nz), @p indices uint32 triples.
    void setMesh(const QByteArray& vertices, const QByteArray& indices, const QVector3D& minimum,
        const QVector3D& maximum);
    void clearMesh();

    QByteArray vertexBytes() const { return m_vertices; }
    QByteArray indexBytes() const { return m_indices; }
    QVector3D boundsMinimum() const { return m_min; }
    QVector3D boundsMaximum() const { return m_max; }
    int triangleCount() const { return int(m_indices.size() / (3 * sizeof(quint32))); }

    /// Follow @p source: copy its mesh now and after every change (headset mirror).
    void mirror(SurfaceGeometry* source);

signals:
    void meshChanged();

private:
    void upload();

    QByteArray m_vertices;
    QByteArray m_indices;
    QVector3D m_min;
    QVector3D m_max;
    QPointer<SurfaceGeometry> m_source;
};
