// orbitalgrid.cpp - Molecular orbitals and electron density on a cubic grid
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Formulas in orbitalgrid.h.

#include "orbitalgrid.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>

namespace wfn {

namespace {

constexpr double kSqrt3 = 1.7320508075688772935;

/// Cutoff radius^2 of a shell: beyond it every |c_k| r^l exp(-a_k r^2) < kScreenThreshold.
double shellCutoff2(int l, const std::vector<double>& a, const std::vector<double>& c)
{
    double rmax = 0.0;
    for (size_t k = 0; k < a.size(); ++k) {
        // Walk outwards from the maximum of r^l exp(-a r^2) until the primitive is negligible.
        double r = std::max(std::sqrt(l / (2.0 * a[k])), 0.0);
        const double step = 0.05;
        while (r < 60.0 && std::abs(c[k]) * std::pow(r, l) * std::exp(-a[k] * r * r) > kScreenThreshold)
            r += step;
        rmax = std::max(rmax, r);
    }
    return rmax * rmax;
}

/// Run @p body(k) for every z plane k on @p threads workers; stops early on @p cancel.
void forPlanes(int nz, int threads, const std::atomic<bool>* cancel, const std::function<void(int)>& body)
{
    if (threads <= 0)
        threads = int(std::max(1u, std::thread::hardware_concurrency()));
    threads = std::min(threads, std::max(1, nz));
    std::atomic<int> next{ 0 };
    auto worker = [&]() {
        for (int k = next++; k < nz; k = next++) {
            if (cancel && cancel->load(std::memory_order_relaxed))
                return;
            body(k);
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t)
        pool.emplace_back(worker);
    worker();
    for (std::thread& t : pool)
        t.join();
}

}  // namespace

Grid makeGrid(const Wavefunction& wf, double spacingBohr, double marginBohr)
{
    Grid g;
    g.spacing = spacingBohr;
    if (wf.positionsAngstrom.empty() || spacingBohr <= 0.0)
        return g;
    std::array<double, 3> lo{ 1e30, 1e30, 1e30 }, hi{ -1e30, -1e30, -1e30 };
    for (const auto& p : wf.positionsAngstrom)
        for (int d = 0; d < 3; ++d) {
            lo[size_t(d)] = std::min(lo[size_t(d)], p[size_t(d)] / kAngstromPerBohr);
            hi[size_t(d)] = std::max(hi[size_t(d)], p[size_t(d)] / kAngstromPerBohr);
        }
    int n[3];
    for (int d = 0; d < 3; ++d) {
        const double len = hi[size_t(d)] - lo[size_t(d)] + 2.0 * marginBohr;
        n[d] = int(std::ceil(len / spacingBohr)) + 1;
        // Centre the grid on the box so the margin is the same on both sides.
        g.origin[size_t(d)] = 0.5 * (lo[size_t(d)] + hi[size_t(d)]) - 0.5 * (n[d] - 1) * spacingBohr;
    }
    g.nx = n[0];
    g.ny = n[1];
    g.nz = n[2];
    return g;
}

BasisEvaluator::BasisEvaluator(const Wavefunction& wf)
{
    m_shells.reserve(wf.shells.size());
    int offset = 0;
    for (const Shell& s : wf.shells) {
        ShellData d;
        const auto& p = wf.positionsAngstrom[size_t(s.atom)];
        d.centre = { p[0] / kAngstromPerBohr, p[1] / kAngstromPerBohr, p[2] / kAngstromPerBohr };
        d.l = s.l;
        d.aoOffset = offset;
        d.exponents = s.exponents;
        d.coefficients = s.coefficients;
        d.cutoff2 = shellCutoff2(s.l, s.exponents, s.coefficients);
        offset += 2 * s.l + 1;
        m_shells.push_back(std::move(d));
    }
    m_nao = offset;
}

void BasisEvaluator::evaluate(const double r[3], std::vector<double>& ao, std::vector<int>& active) const
{
    active.clear();
    for (const ShellData& s : m_shells) {
        const double x = r[0] - s.centre[0], y = r[1] - s.centre[1], z = r[2] - s.centre[2];
        const double r2 = x * x + y * y + z * z;
        if (r2 > s.cutoff2)
            continue;
        double radial = 0.0;
        for (size_t k = 0; k < s.exponents.size(); ++k)
            radial += s.coefficients[k] * std::exp(-s.exponents[k] * r2);
        double* out = ao.data() + s.aoOffset;
        switch (s.l) {
        case 0:
            out[0] = radial;
            break;
        case 1:  // p: y, z, x
            out[0] = radial * y;
            out[1] = radial * z;
            out[2] = radial * x;
            break;
        default:  // d: m = -2, -1, 0, +1, +2
            out[0] = radial * kSqrt3 * x * y;
            out[1] = radial * kSqrt3 * y * z;
            out[2] = radial * (z * z - 0.5 * (x * x + y * y));
            out[3] = radial * kSqrt3 * x * z;
            out[4] = radial * 0.5 * kSqrt3 * (x * x - y * y);
            break;
        }
        for (int m = 0; m < 2 * s.l + 1; ++m)
            active.push_back(s.aoOffset + m);
    }
}

std::vector<float> evaluateOrbital(const Wavefunction& wf, const Grid& grid, int mo,
    const std::atomic<bool>* cancel, int threads)
{
    if (mo < 0 || mo >= int(wf.coefficients.size()) || grid.size() == 0)
        return {};
    const BasisEvaluator basis(wf);
    const std::vector<double>& c = wf.coefficients[size_t(mo)];
    std::vector<float> out(grid.size(), 0.0f);
    forPlanes(grid.nz, threads, cancel, [&](int k) {
        std::vector<double> ao(size_t(basis.aoCount()), 0.0);
        std::vector<int> active;
        double r[3];
        r[2] = grid.origin[2] + k * grid.spacing;
        for (int j = 0; j < grid.ny; ++j) {
            r[1] = grid.origin[1] + j * grid.spacing;
            for (int i = 0; i < grid.nx; ++i) {
                r[0] = grid.origin[0] + i * grid.spacing;
                basis.evaluate(r, ao, active);
                double psi = 0.0;
                for (int mu : active)
                    psi += c[size_t(mu)] * ao[size_t(mu)];
                out[grid.index(i, j, k)] = float(psi);
            }
        }
    });
    if (cancel && cancel->load())
        return {};
    return out;
}

std::vector<float> evaluateDensity(const Wavefunction& wf, const Grid& grid,
    const std::atomic<bool>* cancel, int threads)
{
    if (!wf.hasOrbitals() || grid.size() == 0)
        return {};
    const BasisEvaluator basis(wf);
    const int nao = basis.aoCount();

    // Occupied MOs only, transposed to [ao][occ] so the inner loop runs over contiguous memory.
    std::vector<int> occ;
    for (int i = 0; i < int(wf.occupations.size()); ++i)
        if (wf.occupations[size_t(i)] > 1e-8)
            occ.push_back(i);
    const size_t nocc = occ.size();
    std::vector<double> cT(size_t(nao) * nocc);
    std::vector<double> f(nocc);
    for (size_t o = 0; o < nocc; ++o) {
        f[o] = wf.occupations[size_t(occ[o])];
        for (int mu = 0; mu < nao; ++mu)
            cT[size_t(mu) * nocc + o] = wf.coefficients[size_t(occ[o])][size_t(mu)];
    }

    std::vector<float> out(grid.size(), 0.0f);
    forPlanes(grid.nz, threads, cancel, [&](int k) {
        std::vector<double> ao(size_t(nao), 0.0);
        std::vector<double> psi(nocc);
        std::vector<int> active;
        double r[3];
        r[2] = grid.origin[2] + k * grid.spacing;
        for (int j = 0; j < grid.ny; ++j) {
            r[1] = grid.origin[1] + j * grid.spacing;
            for (int i = 0; i < grid.nx; ++i) {
                r[0] = grid.origin[0] + i * grid.spacing;
                basis.evaluate(r, ao, active);
                std::fill(psi.begin(), psi.end(), 0.0);
                for (int mu : active) {
                    const double phi = ao[size_t(mu)];
                    const double* row = cT.data() + size_t(mu) * nocc;
                    for (size_t o = 0; o < nocc; ++o)
                        psi[o] += row[o] * phi;
                }
                double rho = 0.0;
                for (size_t o = 0; o < nocc; ++o)
                    rho += f[o] * psi[o] * psi[o];
                out[grid.index(i, j, k)] = float(rho);
            }
        }
    });
    if (cancel && cancel->load())
        return {};
    return out;
}

}  // namespace wfn
