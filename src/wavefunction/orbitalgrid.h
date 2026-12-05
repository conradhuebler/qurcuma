// orbitalgrid.h - Molecular orbitals and electron density on a cubic grid
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Evaluates the LCAO orbitals of a wfn::Wavefunction:
//
//   phi_mu(r)  = Y_lm(r - R_A) * sum_k c_k exp(-a_k |r - R_A|^2)       (AO on atom A, Bohr)
//   psi_i(r)   = sum_mu C_mu,i phi_mu(r)                                (MO i)
//   rho(r)     = sum_i f_i |psi_i(r)|^2                                 (valence density, e/Bohr^3)
//
// Angular parts (real, unnormalised Cartesian forms; the radial coefficients carry the
// normalisation of x^l exp(-a r^2), so these combinations are unit-normalised, curcuma
// xtb_ao_utils.hpp dtrafo):
//   s: 1;  p: y, z, x;  d: sqrt3 xy, sqrt3 yz, z^2 - (x^2 + y^2)/2, sqrt3 xz, sqrt3/2 (x^2 - y^2)
//
// Screening: a shell is skipped at points farther than its cutoff radius, where every primitive
// times r^l has dropped below kScreenThreshold. Work is split over z planes on std::threads.
#pragma once

#include "wavefunction.h"

#include <array>
#include <atomic>
#include <vector>

namespace wfn {

/// Bohr radius in Angstrom (CODATA 2014 value curcuma's global.h uses).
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

/// Box around all atoms plus @p marginBohr on each side, spacing @p spacingBohr.
Grid makeGrid(const Wavefunction& wf, double spacingBohr, double marginBohr);

/**
 * @brief AO values at a point with distance screening (Claude Generated 2026).
 *
 * Construction precomputes the atom centres in Bohr, the AO offset and the cutoff radius of each
 * shell. evaluate() is const and thread-safe.
 */
class BasisEvaluator
{
public:
    explicit BasisEvaluator(const Wavefunction& wf);

    int aoCount() const { return m_nao; }
    /// Fill @p ao (size aoCount) with phi_mu(r) for r in Bohr; @p active receives the indices of
    /// the AOs that were not screened out (the others are left untouched, callers read only active).
    void evaluate(const double r[3], std::vector<double>& ao, std::vector<int>& active) const;

private:
    struct ShellData {
        std::array<double, 3> centre;
        double cutoff2 = 0.0;
        int l = 0;
        int aoOffset = 0;
        std::vector<double> exponents;
        std::vector<double> coefficients;
    };
    std::vector<ShellData> m_shells;
    int m_nao = 0;
};

/// psi_mo on @p grid (1/Bohr^1.5). Empty result when cancelled or @p mo is out of range.
std::vector<float> evaluateOrbital(const Wavefunction& wf, const Grid& grid, int mo,
    const std::atomic<bool>* cancel = nullptr, int threads = 0);

/// rho = sum_i f_i |psi_i|^2 on @p grid (e/Bohr^3). Empty result when cancelled.
std::vector<float> evaluateDensity(const Wavefunction& wf, const Grid& grid,
    const std::atomic<bool>* cancel = nullptr, int threads = 0);

}  // namespace wfn
