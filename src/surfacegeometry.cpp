// surfacegeometry.cpp - Triangle mesh for Qt Quick 3D
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026.

#include "surfacegeometry.h"

SurfaceGeometry::SurfaceGeometry(QQuick3DObject* parent)
    : QQuick3DGeometry(parent)
{
    upload();
}

void SurfaceGeometry::setMesh(const QByteArray& vertices, const QByteArray& indices,
    const QVector3D& minimum, const QVector3D& maximum)
{
    m_vertices = vertices;
    m_indices = indices;
    m_min = minimum;
    m_max = maximum;
    upload();
}

void SurfaceGeometry::clearMesh()
{
    if (m_vertices.isEmpty() && m_indices.isEmpty())
        return;
    m_vertices.clear();
    m_indices.clear();
    m_min = m_max = QVector3D();
    upload();
}

void SurfaceGeometry::mirror(SurfaceGeometry* source)
{
    if (m_source)
        disconnect(m_source, nullptr, this, nullptr);
    m_source = source;
    if (!source)
        return;
    auto copy = [this]() {
        if (m_source)
            setMesh(m_source->vertexBytes(), m_source->indexBytes(), m_source->boundsMinimum(),
                m_source->boundsMaximum());
    };
    connect(source, &SurfaceGeometry::meshChanged, this, copy);
    copy();
}

void SurfaceGeometry::upload()
{
    clear();
    setStride(int(6 * sizeof(float)));
    setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
    addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, 0, QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::NormalSemantic, int(3 * sizeof(float)),
        QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::IndexSemantic, 0, QQuick3DGeometry::Attribute::U32Type);
    setVertexData(m_vertices);
    setIndexData(m_indices);
    setBounds(m_min, m_max);
    update();
    emit meshChanged();
}
