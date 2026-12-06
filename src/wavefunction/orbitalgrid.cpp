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

/// Cutoff radius^2 of a group: beyond it every |c_k| r^l exp(-a_k r^2) < kScreenThreshold.
double groupCutoff2(int l, const std::vector<double>& a, const std::vector<double>& c, double scale)
{
    double rmax = 0.0;
    for (size_t k = 0; k < a.size(); ++k) {
        // Walk outwards from the maximum of r^l exp(-a r^2) until the primitive is negligible.
        double r = std::max(std::sqrt(l / (2.0 * a[k])), 0.0);
        const double step = 0.05;
        const double ck = std::abs(c[k]) * scale;
        while (r < 80.0 && ck * std::pow(r, l) * std::exp(-a[k] * r * r) > kScreenThreshold)
            r += step;
        rmax = std::max(rmax, r);
    }
    return rmax * rmax;
}

/// Is @p c a constant multiple of @p ref (the same contraction shape)? @p scale receives the factor.
bool sameShape(const std::vector<double>& ref, const std::vector<double>& c, double& scale)
{
    if (ref.size() != c.size() || ref.empty() || ref[0] == 0.0)
        return false;
    scale = c[0] / ref[0];
    for (size_t k = 1; k < c.size(); ++k)
        if (std::abs(c[k] - scale * ref[k]) > 1e-12 * std::max(std::abs(c[k]), 1e-300) + 1e-300)
            return false;
    return true;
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

/// Orbitals with weights, transposed to [cartesian function][orbital] for the inner loop.
struct WeightedOrbitals {
    size_t count = 0;
    std::vector<double> coefficients;   ///< [function * count + orbital]
    std::vector<double> weights;
};

void addChannel(const Wavefunction& wf, bool beta, double factor, std::vector<std::vector<double>>& cols,
    std::vector<double>& weights)
{
    const OrbitalSet& set = wf.channel(beta);
    for (int m = 0; m < set.count(); ++m) {
        const double f = set.occupations[size_t(m)] * factor;
        if (std::abs(f) < 1e-8)
            continue;
        cols.push_back(cartesianCoefficients(wf, m, beta));
        weights.push_back(f);
    }
}

WeightedOrbitals densityOrbitals(const Wavefunction& wf, DensityKind kind)
{
    std::vector<std::vector<double>> cols;
    std::vector<double> weights;
    if (wf.restricted) {
        // One set of orbitals with occupations 0..2: alpha = beta = rho / 2, spin density 0.
        const double factor = kind == DensityKind::Total ? 1.0 : kind == DensityKind::Spin ? 0.0 : 0.5;
        if (factor != 0.0)
            addChannel(wf, false, factor, cols, weights);
    } else {
        if (kind != DensityKind::Beta)
            addChannel(wf, false, 1.0, cols, weights);
        if (kind != DensityKind::Alpha)
            addChannel(wf, true, kind == DensityKind::Spin ? -1.0 : 1.0, cols, weights);
    }
    WeightedOrbitals w;
    w.count = cols.size();
    w.weights = std::move(weights);
    const size_t n = wf.cartesian.size();
    w.coefficients.assign(n * w.count, 0.0);
    for (size_t o = 0; o < w.count; ++o)
        for (size_t i = 0; i < n; ++i)
            w.coefficients[i * w.count + o] = cols[o][i];
    return w;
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
    m_count = int(wf.cartesian.size());
    for (int i = 0; i < m_count; ++i) {
        const CartesianFunction& f = wf.cartesian[size_t(i)];
        double scale = 1.0;
        // Join the previous group when centre, exponents and contraction shape agree (one shell).
        if (!m_groups.empty()) {
            const CartesianFunction& first = wf.cartesian[size_t(m_groups.back().members.front().index)];
            if (first.atom == f.atom && first.exponents == f.exponents
                && sameShape(m_groups.back().coefficients, f.coefficients, scale)) {
                Group& g = m_groups.back();
                g.members.push_back({ i, f.lx, f.ly, f.lz, scale });
                g.lmax = std::max(g.lmax, f.l());
                continue;
            }
        }
        Group g;
        const auto& p = wf.positionsAngstrom[size_t(f.atom)];
        g.centre = { p[0] / kAngstromPerBohr, p[1] / kAngstromPerBohr, p[2] / kAngstromPerBohr };
        g.lmax = f.l();
        g.exponents = f.exponents;
        g.coefficients = f.coefficients;
        g.members.push_back({ i, f.lx, f.ly, f.lz, 1.0 });
        m_groups.push_back(std::move(g));
    }
    for (Group& g : m_groups) {
        double maxScale = 0.0;
        for (const Member& m : g.members)
            maxScale = std::max(maxScale, std::abs(m.scale));
        g.cutoff2 = groupCutoff2(g.lmax, g.exponents, g.coefficients, maxScale);
    }
}

void BasisEvaluator::evaluate(const double r[3], std::vector<double>& values, std::vector<int>& active) const
{
    active.clear();
    double xp[8], yp[8], zp[8];   // powers up to l = 7 (curcuma's engine stops at g, l = 4)
    for (const Group& g : m_groups) {
        const double x = r[0] - g.centre[0], y = r[1] - g.centre[1], z = r[2] - g.centre[2];
        const double r2 = x * x + y * y + z * z;
        if (r2 > g.cutoff2)
            continue;
        double radial = 0.0;
        for (size_t k = 0; k < g.exponents.size(); ++k)
            radial += g.coefficients[k] * std::exp(-g.exponents[k] * r2);
        xp[0] = yp[0] = zp[0] = 1.0;
        for (int l = 1; l <= g.lmax && l < 8; ++l) {
            xp[l] = xp[l - 1] * x;
            yp[l] = yp[l - 1] * y;
            zp[l] = zp[l - 1] * z;
        }
        for (const Member& m : g.members) {
            values[size_t(m.index)] = m.scale * radial * xp[m.lx] * yp[m.ly] * zp[m.lz];
            active.push_back(m.index);
        }
    }
}

std::vector<double> cartesianCoefficients(const Wavefunction& wf, int mo, bool beta)
{
    const OrbitalSet& set = wf.channel(beta);
    if (mo < 0 || mo >= set.count())
        return {};
    const std::vector<double>& c = set.coefficients[size_t(mo)];
    std::vector<double> out(wf.cartesian.size(), 0.0);
    for (const TransformEntry& t : wf.transform)
        out[size_t(t.cartesian)] += t.value * c[size_t(t.ao)];
    return out;
}

double orbitalValue(const Wavefunction& wf, int mo, bool beta, const double r[3])
{
    const std::vector<double> c = cartesianCoefficients(wf, mo, beta);
    if (c.empty())
        return 0.0;
    const BasisEvaluator basis(wf);
    std::vector<double> values(size_t(basis.functionCount()), 0.0);
    std::vector<int> active;
    basis.evaluate(r, values, active);
    double psi = 0.0;
    for (int i : active)
        psi += c[size_t(i)] * values[size_t(i)];
    return psi;
}

std::vector<float> evaluateOrbital(const Wavefunction& wf, const Grid& grid, int mo,
    const std::atomic<bool>* cancel, int threads, bool beta)
{
    const std::vector<double> c = cartesianCoefficients(wf, mo, beta);
    if (c.empty() || grid.size() == 0)
        return {};
    const BasisEvaluator basis(wf);
    std::vector<float> out(grid.size(), 0.0f);
    forPlanes(grid.nz, threads, cancel, [&](int k) {
        std::vector<double> values(size_t(basis.functionCount()), 0.0);
        std::vector<int> active;
        double r[3];
        r[2] = grid.origin[2] + k * grid.spacing;
        for (int j = 0; j < grid.ny; ++j) {
            r[1] = grid.origin[1] + j * grid.spacing;
            for (int i = 0; i < grid.nx; ++i) {
                r[0] = grid.origin[0] + i * grid.spacing;
                basis.evaluate(r, values, active);
                double psi = 0.0;
                for (int mu : active)
                    psi += c[size_t(mu)] * values[size_t(mu)];
                out[grid.index(i, j, k)] = float(psi);
            }
        }
    });
    if (cancel && cancel->load())
        return {};
    return out;
}

std::vector<float> evaluateDensity(const Wavefunction& wf, const Grid& grid,
    const std::atomic<bool>* cancel, int threads, DensityKind kind)
{
    if (!wf.hasOrbitals() || grid.size() == 0)
        return {};
    const WeightedOrbitals occ = densityOrbitals(wf, kind);
    std::vector<float> out(grid.size(), 0.0f);
    if (occ.count == 0)
        return out;   // e.g. the spin density of a closed shell
    const BasisEvaluator basis(wf);
    const size_t nocc = occ.count;
    forPlanes(grid.nz, threads, cancel, [&](int k) {
        std::vector<double> values(size_t(basis.functionCount()), 0.0);
        std::vector<double> psi(nocc);
        std::vector<int> active;
        double r[3];
        r[2] = grid.origin[2] + k * grid.spacing;
        for (int j = 0; j < grid.ny; ++j) {
            r[1] = grid.origin[1] + j * grid.spacing;
            for (int i = 0; i < grid.nx; ++i) {
                r[0] = grid.origin[0] + i * grid.spacing;
                basis.evaluate(r, values, active);
                std::fill(psi.begin(), psi.end(), 0.0);
                for (int mu : active) {
                    const double phi = values[size_t(mu)];
                    const double* row = occ.coefficients.data() + size_t(mu) * nocc;
                    for (size_t o = 0; o < nocc; ++o)
                        psi[o] += row[o] * phi;
                }
                double rho = 0.0;
                for (size_t o = 0; o < nocc; ++o)
                    rho += occ.weights[o] * psi[o] * psi[o];
                out[grid.index(i, j, k)] = float(rho);
            }
        }
    });
    if (cancel && cancel->load())
        return {};
    return out;
}

}  // namespace wfn
