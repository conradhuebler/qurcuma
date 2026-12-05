// test_wavefunction.cpp - Reader, orbital evaluation and isosurfaces of curcuma state files
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Test data in tests/data/wavefunction/, written by curcuma branch
// feature/wavefunction-restart (443df79f) with `curcuma -sp <mol>.xyz -method gfn2|gfn1
// -wf_save <file>` from curcuma test_cases/structures (water, hydrogen-sulfide.d-shell-validation,
// caffeine, pt-cluster-7). Covers s, p, d (S 3d, Pt 5d with 6s/6p), GFN1 (orthogonalised H 2s), CBOR.
//
// Checks per file:
//  1. analytic overlap S of the exported basis: diag(S) = 1, C^T S C = 1, tr(P S) = electrons
//     (independent of the grid code; tests the export itself)
//  2. grid: int |psi_i|^2 = 1, int psi_i psi_j = 0 for HOMO-1, HOMO, LUMO; int rho = electrons
//  3. isosurface of a Gaussian sphere: enclosed volume, closed (every edge in two triangles)
// Further files can be passed on the command line; they get checks 1 and 2.

#include "wavefunction/isosurface.h"
#include "wavefunction/orbitalgrid.h"
#include "wavefunction/wavefunction.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>

#include <cmath>
#include <cstdio>
#include <map>

using namespace wfn;

namespace {

int g_failures = 0;

void check(bool ok, const char* what, double value, double limit)
{
    std::printf("  %-44s %12.3e  (limit %.1e)  %s\n", what, value, limit, ok ? "ok" : "FAIL");
    if (!ok)
        ++g_failures;
}

// ---- analytic overlap of contracted Cartesian Gaussians (Obara-Saika style 1D moments) ----

double moment1d(int la, int lb, double pa, double pb, double gamma)
{
    // int (u+pa)^la (u+pb)^lb exp(-gamma u^2) du, la, lb <= 2
    static const int binom[3][3] = { { 1, 0, 0 }, { 1, 1, 0 }, { 1, 2, 1 } };
    double a[3] = { 0, 0, 0 }, b[3] = { 0, 0, 0 }, c[5] = { 0, 0, 0, 0, 0 };
    for (int k = 0; k <= la; ++k) a[k] = binom[la][k] * std::pow(pa, la - k);
    for (int k = 0; k <= lb; ++k) b[k] = binom[lb][k] * std::pow(pb, lb - k);
    for (int i = 0; i <= la; ++i)
        for (int j = 0; j <= lb; ++j)
            c[i + j] += a[i] * b[j];
    const double m0 = std::sqrt(M_PI / gamma), w = 1.0 / (2.0 * gamma);
    const double dfac[3] = { 1.0, 1.0, 3.0 };
    double s = 0.0;
    for (int k = 0; k <= 2; ++k)
        s += c[2 * k] * m0 * dfac[k] * std::pow(w, k);
    return s;
}

// Cartesian powers and the spherical transform, same order as orbitalgrid.h.
const int kCart[3][6][3] = { { { 0, 0, 0 } }, { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
    { { 2, 0, 0 }, { 0, 2, 0 }, { 0, 0, 2 }, { 1, 1, 0 }, { 1, 0, 1 }, { 0, 1, 1 } } };
const int kNCart[3] = { 1, 3, 6 };
double sphCart(int l, int s, int c)
{
    const double s3 = std::sqrt(3.0);
    if (l == 0) return 1.0;
    if (l == 1) { const int map[3] = { 1, 2, 0 }; return map[s] == c ? 1.0 : 0.0; }
    const double t[5][6] = { { 0, 0, 0, s3, 0, 0 }, { 0, 0, 0, 0, 0, s3 }, { -0.5, -0.5, 1, 0, 0, 0 },
        { 0, 0, 0, 0, s3, 0 }, { s3 / 2, -s3 / 2, 0, 0, 0, 0 } };
    return t[s][c];
}

std::vector<std::vector<double>> overlapMatrix(const Wavefunction& wf)
{
    const int nao = wf.aoCount();
    std::vector<std::vector<double>> S(size_t(nao), std::vector<double>(size_t(nao), 0.0));
    int oa = 0;
    for (const Shell& A : wf.shells) {
        const auto& pa = wf.positionsAngstrom[size_t(A.atom)];
        const double ra[3] = { pa[0] / kAngstromPerBohr, pa[1] / kAngstromPerBohr, pa[2] / kAngstromPerBohr };
        int ob = 0;
        for (const Shell& B : wf.shells) {
            const auto& pb = wf.positionsAngstrom[size_t(B.atom)];
            const double rb[3] = { pb[0] / kAngstromPerBohr, pb[1] / kAngstromPerBohr, pb[2] / kAngstromPerBohr };
            double cart[6][6] = {};
            for (int ca = 0; ca < kNCart[A.l]; ++ca)
                for (int cb = 0; cb < kNCart[B.l]; ++cb) {
                    double v = 0.0;
                    for (size_t i = 0; i < A.exponents.size(); ++i)
                        for (size_t j = 0; j < B.exponents.size(); ++j) {
                            const double ai = A.exponents[i], aj = B.exponents[j], g = ai + aj;
                            double r2 = 0.0, m = 1.0;
                            for (int d = 0; d < 3; ++d) {
                                r2 += (ra[d] - rb[d]) * (ra[d] - rb[d]);
                                const double p = (ai * ra[d] + aj * rb[d]) / g;
                                m *= moment1d(kCart[A.l][ca][d], kCart[B.l][cb][d], p - ra[d], p - rb[d], g);
                            }
                            v += A.coefficients[i] * B.coefficients[j] * std::exp(-ai * aj / g * r2) * m;
                        }
                    cart[ca][cb] = v;
                }
            for (int sa = 0; sa < 2 * A.l + 1; ++sa)
                for (int sb = 0; sb < 2 * B.l + 1; ++sb) {
                    double v = 0.0;
                    for (int ca = 0; ca < kNCart[A.l]; ++ca)
                        for (int cb = 0; cb < kNCart[B.l]; ++cb)
                            v += sphCart(A.l, sa, ca) * sphCart(B.l, sb, cb) * cart[ca][cb];
                    S[size_t(oa + sa)][size_t(ob + sb)] = v;
                }
            ob += 2 * B.l + 1;
        }
        oa += 2 * A.l + 1;
    }
    return S;
}

void checkExport(const Wavefunction& wf)
{
    const auto S = overlapMatrix(wf);
    const int nao = wf.aoCount(), nmo = int(wf.coefficients.size());
    double diag = 0.0;
    for (int m = 0; m < nao; ++m)
        diag = std::max(diag, std::abs(S[size_t(m)][size_t(m)] - 1.0));
    double ortho = 0.0, trPS = 0.0;
    std::vector<double> sc(static_cast<size_t>(nao));
    for (int j = 0; j < nmo; ++j) {
        const auto& cj = wf.coefficients[size_t(j)];
        for (int m = 0; m < nao; ++m) {
            double v = 0.0;
            for (int n = 0; n < nao; ++n)
                v += S[size_t(m)][size_t(n)] * cj[size_t(n)];
            sc[size_t(m)] = v;
        }
        for (int i = 0; i < nmo; ++i) {
            double v = 0.0;
            for (int m = 0; m < nao; ++m)
                v += wf.coefficients[size_t(i)][size_t(m)] * sc[size_t(m)];
            ortho = std::max(ortho, std::abs(v - (i == j ? 1.0 : 0.0)));
            if (i == j)
                trPS += wf.occupations[size_t(j)] * v;
        }
    }
    check(diag < 1e-8, "analytic |S_mumu - 1| max", diag, 1e-8);
    check(ortho < 1e-7, "analytic |C^T S C - 1| max", ortho, 1e-7);
    check(std::abs(trPS - wf.electrons) < 1e-6, "|tr(PS) - electrons|", std::abs(trPS - wf.electrons), 1e-6);
}

void checkGrid(const Wavefunction& wf)
{
    QElapsedTimer timer;
    timer.start();
    const Grid grid = makeGrid(wf, 0.12, 7.0);
    const double dv = grid.volumeElement();
    const int homo = wf.homoIndex();
    std::map<int, std::vector<float>> psi;
    for (int mo : { homo - 1, homo, homo + 1 })
        if (mo >= 0 && mo < int(wf.coefficients.size()))
            psi[mo] = evaluateOrbital(wf, grid, mo);
    auto integral = [&](const std::vector<float>& a, const std::vector<float>& b) {
        double s = 0.0;
        for (size_t p = 0; p < a.size(); ++p)
            s += double(a[p]) * double(b[p]);
        return s * dv;
    };
    double normDev = 0.0, overlap = 0.0;
    for (const auto& [i, a] : psi)
        for (const auto& [j, b] : psi) {
            if (j < i) continue;
            const double v = integral(a, b);
            if (i == j) normDev = std::max(normDev, std::abs(v - 1.0));
            else overlap = std::max(overlap, std::abs(v));
        }
    std::printf("  grid %d x %d x %d, spacing %.2f Bohr, %zu MOs on the grid\n", grid.nx, grid.ny, grid.nz,
        grid.spacing, psi.size());
    check(normDev < 1e-3, "grid |int psi_i^2 - 1| max (HOMO-1..LUMO)", normDev, 1e-3);
    check(overlap < 1e-3, "grid |int psi_i psi_j| max (i != j)", overlap, 1e-3);

    const std::vector<float> rho = evaluateDensity(wf, grid);
    double n = 0.0;
    for (float v : rho)
        n += v;
    n *= dv;
    std::printf("  int rho = %.6f, electrons %.1f\n", n, wf.electrons);
    check(std::abs(n - wf.electrons) / wf.electrons < 1e-3, "grid |int rho - N| / N", std::abs(n - wf.electrons) / wf.electrons, 1e-3);
    std::printf("  grid checks took %lld ms\n", static_cast<long long>(timer.elapsed()));
}

void checkFile(const QString& path, bool withMesh)
{
    std::printf("\n%s\n", qPrintable(QDir::current().relativeFilePath(path)));
    Wavefunction wf;
    QString error;
    const bool ok = readStateFile(path, wf, error);
    if (!ok) {
        std::printf("  read failed: %s  FAIL\n", qPrintable(error));
        ++g_failures;
        return;
    }
    std::printf("  %s, %d atoms, %d shells, %d AOs, %zu MOs, HOMO %d, %.1f electrons, %zu charges\n",
        qPrintable(wf.method), wf.atomCount(), int(wf.shells.size()), wf.aoCount(), wf.coefficients.size(),
        wf.homoIndex(), wf.electrons, wf.atomicCharges.size());
    check(wf.hasOrbitals(), "file has orbitals (1 = yes)", wf.hasOrbitals() ? 1.0 : 0.0, 1.0);
    if (!wf.hasOrbitals())
        return;
    double qsum = 0.0;
    for (double q : wf.atomicCharges) qsum += q;
    check(std::abs(qsum) < 1e-6, "|sum of Mulliken charges| (neutral)", std::abs(qsum), 1e-6);
    checkExport(wf);
    checkGrid(wf);

    if (withMesh) {
        const Grid grid = makeGrid(wf, 0.25, 5.0);
        const std::vector<float> f = evaluateOrbital(wf, grid, wf.homoIndex());
        const float zero[3] = { 0, 0, 0 };
        const Mesh plus = extractIsosurface(f, grid, 0.05f, 1.0f, zero);
        const Mesh minus = extractIsosurface(f, grid, 0.05f, -1.0f, zero);
        std::printf("  HOMO isosurface 0.05: %d + %d triangles\n", plus.triangleCount(), minus.triangleCount());
        check(!plus.isEmpty() && !minus.isEmpty(), "HOMO has both lobes (1 = yes)", (!plus.isEmpty() && !minus.isEmpty()) ? 1.0 : 0.0, 1.0);
    }
}

/// Isosurface of exp(-r^2) (Bohr) at e^-1: a sphere of radius 1 Bohr.
void checkSphere()
{
    std::printf("\nisosurface of a Gaussian sphere\n");
    Grid g;
    g.spacing = 0.05;
    g.nx = g.ny = g.nz = 61;
    g.origin = { -1.5, -1.5, -1.5 };
    std::vector<float> f(g.size());
    for (int k = 0; k < g.nz; ++k)
        for (int j = 0; j < g.ny; ++j)
            for (int i = 0; i < g.nx; ++i) {
                const double x = g.origin[0] + i * g.spacing, y = g.origin[1] + j * g.spacing, z = g.origin[2] + k * g.spacing;
                f[g.index(i, j, k)] = float(std::exp(-(x * x + y * y + z * z)));
            }
    const float zero[3] = { 0, 0, 0 };
    const Mesh m = extractIsosurface(f, g, float(std::exp(-1.0)), 1.0f, zero);
    const double r = kAngstromPerBohr, exact = 4.0 / 3.0 * M_PI * r * r * r;
    const double vol = meshVolume(m);
    std::printf("  %d vertices, %d triangles\n", m.vertexCount(), m.triangleCount());
    check(std::abs(vol - exact) / exact < 5e-3, "|V - 4/3 pi r^3| / V (outward winding)", std::abs(vol - exact) / exact, 5e-3);

    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t t = 0; t < m.indices.size(); t += 3)
        for (int e = 0; e < 3; ++e) {
            const uint32_t a = m.indices[t + size_t(e)], b = m.indices[t + size_t((e + 1) % 3)];
            ++edges[{ std::min(a, b), std::max(a, b) }];
        }
    int open = 0;
    for (const auto& [key, count] : edges)
        if (count != 2) ++open;
    check(open == 0, "edges not shared by exactly 2 triangles", open, 0.5);

    double nDot = 0.0;  // normals must point away from the centre
    int bad = 0;
    for (int v = 0; v < m.vertexCount(); ++v) {
        const float* p = &m.vertices[size_t(v) * 6];
        nDot = p[0] * p[3] + p[1] * p[4] + p[2] * p[5];
        if (nDot <= 0) ++bad;
    }
    check(bad == 0, "vertex normals pointing inwards", bad, 0.5);
}

}  // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QDir data(QStringLiteral(QURCUMA_WAVEFUNCTION_DATA));
    QStringList files;
    for (int i = 1; i < argc; ++i)
        files << QString::fromLocal8Bit(argv[i]);
    const bool defaults = files.isEmpty();
    if (defaults)
        for (const char* name : { "water.gfn2.json", "water.gfn1.json", "hydrogen-sulfide.gfn2.json",
                 "caffeine.gfn2.cbor", "pt-cluster-7.gfn2.cbor" })
            files << data.filePath(QString::fromLatin1(name));

    for (const QString& f : files)
        checkFile(f, defaults && f.contains(QLatin1String("caffeine")));

    if (defaults) {
        std::printf("\nnot a state file\n");
        Wavefunction wf;
        QString error;
        const bool rejected = !readStateFile(data.filePath("missing.json"), wf, error)
            && !isStateFile(QStringLiteral(QURCUMA_WAVEFUNCTION_DATA "/../../test_wavefunction.cpp"));
        check(rejected, "missing / foreign file rejected (1 = yes)", rejected ? 1.0 : 0.0, 1.0);
        checkSphere();
    }

    std::printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
