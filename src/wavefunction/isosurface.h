// isosurface.h - Isosurface of a scalar field on a regular grid
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Marching tetrahedra: every grid cube is cut into six tetrahedra around its
// main diagonal (Kuhn triangulation, identical in every cube, so neighbouring cubes share their
// face diagonals and the surface has no cracks). In a tetrahedron the surface f = iso is one
// triangle (one corner on the other side) or a quad (two and two); vertices are linearly
// interpolated on the edges. Unlike marching cubes this needs no case tables and has no ambiguous
// faces; the price is about twice as many triangles.
//
// Normals are -grad f (central differences, interpolated like the positions), so they point from
// the inside (f > iso) to the outside; each triangle is wound counter-clockwise seen from outside.
// Shared edge vertices are merged, so the mesh is indexed.
#pragma once

#include "orbitalgrid.h"

#include <cstdint>
#include <vector>

namespace wfn {

/// Indexed triangle mesh, interleaved (x, y, z, nx, ny, nz) per vertex, Angstrom.
struct Mesh {
    std::vector<float> vertices;     ///< 6 floats per vertex
    std::vector<uint32_t> indices;   ///< 3 per triangle
    float minimum[3]{ 0, 0, 0 };
    float maximum[3]{ 0, 0, 0 };

    int vertexCount() const { return int(vertices.size() / 6); }
    int triangleCount() const { return int(indices.size() / 3); }
    bool isEmpty() const { return indices.empty(); }
};

/**
 * @brief Surface {r : sign * f(r) = iso} with sign * f > iso inside (Claude Generated 2026).
 *
 * @param field   values on @p grid (Bohr), x fastest
 * @param iso     isovalue (> 0 for orbitals and densities)
 * @param sign    +1 for the positive lobe or a density, -1 for the negative lobe of an orbital
 * @param offsetAngstrom  added to every vertex after the Bohr -> Angstrom conversion (the shift
 *                        between the file's frame and the viewer's frame)
 */
Mesh extractIsosurface(const std::vector<float>& field, const Grid& grid, float iso, float sign,
    const float offsetAngstrom[3]);

/// Enclosed volume of a closed mesh (divergence theorem), Angstrom^3; for tests.
double meshVolume(const Mesh& mesh);

}  // namespace wfn
