// isosurface.cpp - Marching tetrahedra on a regular grid
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Method in isosurface.h.

#include "isosurface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace wfn {

namespace {

// Cube corners (dx, dy, dz) and the six tetrahedra around the diagonal 0-6.
constexpr int kCorner[8][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 },
    { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } };
constexpr int kTet[6][4] = { { 0, 6, 1, 2 }, { 0, 6, 2, 3 }, { 0, 6, 3, 7 },
    { 0, 6, 7, 4 }, { 0, 6, 4, 5 }, { 0, 6, 5, 1 } };

struct Builder {
    const std::vector<float>& field;
    const Grid& grid;
    float iso;
    float sign;
    const float* offset;
    Mesh mesh;
    std::unordered_map<uint64_t, uint32_t> edgeVertex;

    float value(size_t idx) const { return sign * field[idx]; }

    /// -grad(sign * f) at grid point (i,j,k), central differences (one-sided at the border).
    std::array<float, 3> normalAt(int i, int j, int k) const
    {
        const int n[3] = { grid.nx, grid.ny, grid.nz };
        const int p[3] = { i, j, k };
        std::array<float, 3> g{};
        for (int d = 0; d < 3; ++d) {
            int lo[3] = { i, j, k }, hi[3] = { i, j, k };
            lo[d] = std::max(0, p[d] - 1);
            hi[d] = std::min(n[d] - 1, p[d] + 1);
            const float span = float(hi[d] - lo[d]);
            g[size_t(d)] = span > 0 ? -(value(grid.index(hi[0], hi[1], hi[2])) - value(grid.index(lo[0], lo[1], lo[2]))) / span
                                    : 0.0f;
        }
        return g;
    }

    /// Vertex on the edge between grid points a and b (corner coordinates ca, cb).
    uint32_t vertexOnEdge(size_t a, const int ca[3], size_t b, const int cb[3])
    {
        const uint64_t key = a < b ? (uint64_t(a) << 32) | uint64_t(b) : (uint64_t(b) << 32) | uint64_t(a);
        const auto it = edgeVertex.find(key);
        if (it != edgeVertex.end())
            return it->second;
        const float fa = value(a), fb = value(b);
        const float t = (fb != fa) ? std::clamp((iso - fa) / (fb - fa), 0.0f, 1.0f) : 0.5f;
        const auto na = normalAt(ca[0], ca[1], ca[2]);
        const auto nb = normalAt(cb[0], cb[1], cb[2]);
        float nrm[3], len = 0.0f;
        for (int d = 0; d < 3; ++d) {
            nrm[d] = na[size_t(d)] + t * (nb[size_t(d)] - na[size_t(d)]);
            len += nrm[d] * nrm[d];
        }
        len = len > 0 ? std::sqrt(len) : 1.0f;
        const uint32_t id = uint32_t(mesh.vertices.size() / 6);
        for (int d = 0; d < 3; ++d) {
            const double bohr = grid.origin[size_t(d)] + grid.spacing * (ca[d] + t * (cb[d] - ca[d]));
            const float x = float(bohr * kAngstromPerBohr) + offset[d];
            mesh.vertices.push_back(x);
            if (id == 0 || x < mesh.minimum[d]) mesh.minimum[d] = x;
            if (id == 0 || x > mesh.maximum[d]) mesh.maximum[d] = x;
        }
        for (int d = 0; d < 3; ++d)
            mesh.vertices.push_back(nrm[d] / len);
        edgeVertex.emplace(key, id);
        return id;
    }

    /// Append a triangle, wound counter-clockwise seen along its vertex normals.
    void triangle(uint32_t a, uint32_t b, uint32_t c)
    {
        if (a == b || b == c || a == c)
            return;
        const float* va = &mesh.vertices[size_t(a) * 6];
        const float* vb = &mesh.vertices[size_t(b) * 6];
        const float* vc = &mesh.vertices[size_t(c) * 6];
        const float e1[3] = { vb[0] - va[0], vb[1] - va[1], vb[2] - va[2] };
        const float e2[3] = { vc[0] - va[0], vc[1] - va[1], vc[2] - va[2] };
        const float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
        float dot = 0.0f;
        for (int d = 0; d < 3; ++d)
            dot += n[d] * (va[3 + d] + vb[3 + d] + vc[3 + d]);
        mesh.indices.push_back(a);
        if (dot >= 0) {
            mesh.indices.push_back(b);
            mesh.indices.push_back(c);
        } else {
            mesh.indices.push_back(c);
            mesh.indices.push_back(b);
        }
    }
};

}  // namespace

Mesh extractIsosurface(const std::vector<float>& field, const Grid& grid, float iso, float sign,
    const float offsetAngstrom[3])
{
    Builder b{ field, grid, iso, sign, offsetAngstrom, {}, {} };
    if (field.size() != grid.size() || grid.nx < 2 || grid.ny < 2 || grid.nz < 2)
        return b.mesh;

    for (int k = 0; k + 1 < grid.nz; ++k)
        for (int j = 0; j + 1 < grid.ny; ++j)
            for (int i = 0; i + 1 < grid.nx; ++i) {
                int c[8][3];
                size_t idx[8];
                bool any = false, all = true;
                for (int v = 0; v < 8; ++v) {
                    c[v][0] = i + kCorner[v][0];
                    c[v][1] = j + kCorner[v][1];
                    c[v][2] = k + kCorner[v][2];
                    idx[v] = grid.index(c[v][0], c[v][1], c[v][2]);
                    const bool in = b.value(idx[v]) > iso;
                    any = any || in;
                    all = all && in;
                }
                if (!any || all)
                    continue;
                for (const auto& t : kTet) {
                    int in[4], out[4], nin = 0, nout = 0;
                    for (int v : t)
                        (b.value(idx[v]) > iso ? in[nin++] : out[nout++]) = v;
                    auto edge = [&](int p, int q) { return b.vertexOnEdge(idx[p], c[p], idx[q], c[q]); };
                    if (nin == 1 || nin == 3) {
                        // One corner apart: a triangle on the three edges leaving it.
                        const int lone = nin == 1 ? in[0] : out[0];
                        const int* rest = nin == 1 ? out : in;
                        b.triangle(edge(lone, rest[0]), edge(lone, rest[1]), edge(lone, rest[2]));
                    } else if (nin == 2) {
                        // Two and two: the quad in0-out0, in0-out1, in1-out1, in1-out0.
                        const uint32_t q0 = edge(in[0], out[0]), q1 = edge(in[0], out[1]);
                        const uint32_t q2 = edge(in[1], out[1]), q3 = edge(in[1], out[0]);
                        b.triangle(q0, q1, q2);
                        b.triangle(q0, q2, q3);
                    }
                }
            }
    return std::move(b.mesh);
}

double meshVolume(const Mesh& mesh)
{
    double v = 0.0;
    for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        const float* a = &mesh.vertices[size_t(mesh.indices[t]) * 6];
        const float* b = &mesh.vertices[size_t(mesh.indices[t + 1]) * 6];
        const float* c = &mesh.vertices[size_t(mesh.indices[t + 2]) * 6];
        v += (double(a[0]) * (double(b[1]) * c[2] - double(b[2]) * c[1])
                 - double(a[1]) * (double(b[0]) * c[2] - double(b[2]) * c[0])
                 + double(a[2]) * (double(b[0]) * c[1] - double(b[1]) * c[0]))
            / 6.0;
    }
    return v;
}

}  // namespace wfn
