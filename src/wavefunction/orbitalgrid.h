// orbitalgrid.h - Molecular orbitals and electron density on a cubic grid
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Evaluates the LCAO orbitals of a wfn::Wavefunction in its general form
// (wavefunction.h): cartesian Gaussians of any angular momentum plus the file's transform T,
//
//   phi_i(r)   = (x-X)^lx (y-Y)^ly (z-Z)^lz sum_k c_k exp(-a_k |r - R|^2)   (cartesian function, Bohr)
//   psi_m(r)   = sum_j C_jm AO_j(r) = sum_i C'_im phi_i(r),  C' = T C       (MO m, one spin channel)
//   rho(r)     = sum_m f_m |psi_m(r)|^2                                    (e/Bohr^3)
//
// T carries the angular combinations: for GFN files the spherical d forms of curcuma's
// xtb_ao_utils.hpp (built by the reader), for native QM files the file's cartesian-to-spherical
// transform (real solid harmonics of curcuma qm_integrals.cpp buildSphericalTransform).
// Open shell: rho_alpha, rho_beta, the total density rho_alpha + rho_beta and the spin density
// rho_alpha - rho_beta.
//
// Cost: cartesian functions that share centre, exponents and contraction shape (the components of
// one shell) share one radial sum. A group is skipped at points farther than its cutoff radius, where
// every primitive times r^L has dropped below kScreenThreshold. Work is split over z planes on
// std::threads.
#pragma once

#include "wavefunction.h"

#include <array>
#include <atomic>
#include <vector>

namespace wfn {

/// Bohr radius in Angstrom (CODATA 2014 value curcuma's global.h uses for GFN; native QM converts
/// with CODATA 2018 0.529177210903 Angstrom, units.h: a relative difference of 2e-11, below every
/// tolerance here).
constexpr double kAngstromPerBohr = 0.52917721092;
/// Value below which a primitive is treated as zero for screening.
constexpr double kScreenThreshold = 1e-10;

/// A regular grid, point (i,j,k) at origin + spacing * (i,j,k); x runs fastest. Bohr.
struct Grid {
    std::array<double, 3> origin{ 0.0, 0.0, 0.0 };
    double spacing = 0.3;
    int nx = 0, ny = 0, nz = 0;

    size_t size() const { return size_t(nx) * size_t(ny) * size_t(nz); }
    size_t index(int i, int j, int k) const { return (size_t(k) * size_t(ny) + size_t(j)) * size_t(nx) + size_t(i); }
    double volumeElement() const { return spacing * spacing * spacing; }
};

/// Which density evaluateDensity computes. Restricted files: Alpha and Beta are half the total,
/// Spin is zero.
enum class DensityKind { Total, Alpha, Beta, Spin };

/// Box around all atoms plus @p marginBohr on each side, spacing @p spacingBohr.
Grid makeGrid(const Wavefunction& wf, double spacingBohr, double marginBohr);

/**
 * @brief Values of the cartesian functions at a point, with distance screening (Claude Generated 2026).
 *
 * Construction groups the cartesian functions by shared radial part and precomputes centres in
 * Bohr and cutoff radii. evaluate() is const and thread-safe.
 */
class BasisEvaluator
{
public:
    explicit BasisEvaluator(const Wavefunction& wf);

    int functionCount() const { return m_count; }
    int groupCount() const { return int(m_groups.size()); }
    /// Fill @p values (size functionCount) with phi_i(r) for r in Bohr; @p active receives the
    /// indices that were not screened out (the others are left untouched, callers read only active).
    void evaluate(const double r[3], std::vector<double>& values, std::vector<int>& active) const;

private:
    struct Member {
        int index = 0;
        int lx = 0, ly = 0, lz = 0;
        double scale = 1.0;   ///< coefficients of this function = scale * the group's
    };
    struct Group {
        std::array<double, 3> centre;
        double cutoff2 = 0.0;
        int lmax = 0;
        std::vector<double> exponents;
        std::vector<double> coefficients;
        std::vector<Member> members;
    };
    std::vector<Group> m_groups;
    int m_count = 0;
};

/// C'_i = sum_j T_ij C_j of MO @p mo of a channel: its coefficients over the cartesian functions.
/// Empty when @p mo is out of range.
std::vector<double> cartesianCoefficients(const Wavefunction& wf, int mo, bool beta = false);

/// psi_mo at one point (Bohr), for checks; 0 when @p mo is out of range.
double orbitalValue(const Wavefunction& wf, int mo, bool beta, const double r[3]);

/// psi_mo of a channel (@p beta false: restricted or alpha) on @p grid (1/Bohr^1.5). Empty result
/// when cancelled or @p mo is out of range.
std::vector<float> evaluateOrbital(const Wavefunction& wf, const Grid& grid, int mo,
    const std::atomic<bool>* cancel = nullptr, int threads = 0, bool beta = false);

/// rho of @p kind (sum f_m |psi_m|^2 over the occupied MOs of the channels) on @p grid
/// (e/Bohr^3). Empty result when cancelled.
std::vector<float> evaluateDensity(const Wavefunction& wf, const Grid& grid,
    const std::atomic<bool>* cancel = nullptr, int threads = 0, DensityKind kind = DensityKind::Total);

}  // namespace wfn
