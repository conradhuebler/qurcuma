// test_wavefunction.cpp - Reader, orbital evaluation and isosurfaces of curcuma state files
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Test data in tests/data/wavefunction/ from curcuma test_cases/structures.
// GFN: branch feature/wavefunction-restart (443df79f), `curcuma -sp <mol>.xyz -method gfn2|gfn1
// -wf_save <file>` (water, hydrogen-sulfide.d-shell-validation, caffeine, pt-cluster-7): s, p, d
// (S 3d, Pt 5d with 6s/6p), GFN1 (orthogonalised H 2s), CBOR.
// Native QM: devel/methods 18141b7c, `curcuma -sp <mol>.xyz -method hf|b3lyp [-basis ...]
// [-charge 1 -spin 1] [-qm.cartesian_d true] -wf_save <file>`: RHF/def2-SVP, RHF/def2-TZVP with
// cartesian functions (no transform), B3LYP/def2-QZVP (f and g), UB3LYP/def2-TZVP of the water cation
// (alpha and beta), HI RHF/def2-SVP with the def2-ECP on iodine (28 core electrons not in the file).
// Each QM file has a <name>.psi.json with psi and rho at 40 points from an independent numpy
// evaluation of the same file.
//
// Checks per file:
//  1. analytic overlap S of the exported basis (cartesian Gaussians of any l, the file's transform):
//     diag(S) = 1, C^T S C = 1 per spin channel, tr(P S) = electrons (tests the export itself)
//  2. QM: psi and rho at the reference points against the numpy values
//  3. grid: int |psi_i|^2 = 1, int psi_i psi_j = 0 (GFN HOMO-1..LUMO, QM HOMO and LUMO per channel);
//     GFN: int rho = electrons; open shell: int (rho_alpha - rho_beta) = unpaired electrons
//  3. isosurface of a Gaussian sphere: enclosed volume, closed (every edge in two triangles)
// Further files can be passed on the command line; they get the same checks.

#include "wavefunction/isosurface.h"
#include "wavefunction/orbitalgrid.h"
#include "wavefunction/wavefunction.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>
#include <cstdio>
#include <functional>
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

// ---- analytic overlap of contracted Cartesian Gaussians (1D Gaussian moments, any l) ----

double doubleFactorial(int n)   // n!! for odd n; (-1)!! = 1
{
    double r = 1.0;
    for (int k = n; k > 1; k -= 2)
        r *= k;
    return r;
}

double moment1d(int la, int lb, double pa, double pb, double gamma)
{
    // int (u+pa)^la (u+pb)^lb exp(-gamma u^2) du by binomial expansion of both factors
    std::vector<double> c(size_t(la + lb + 1), 0.0);
    double ba = 1.0;
    for (int i = 0; i <= la; ++i) {
        double bb = 1.0;
        for (int j = 0; j <= lb; ++j) {
            c[size_t(i + j)] += ba * bb * std::pow(pa, la - i) * std::pow(pb, lb - j);
            bb = bb * (lb - j) / (j + 1);
        }
        ba = ba * (la - i) / (i + 1);
    }
    double s = 0.0;
    for (int k = 0; 2 * k <= la + lb; ++k)
        s += c[size_t(2 * k)] * std::sqrt(M_PI / gamma) * doubleFactorial(2 * k - 1) / std::pow(2.0 * gamma, k);
    return s;
}

/// S over the file's AOs: T^T S_cart T from the cartesian functions (independent of orbitalgrid.cpp).
std::vector<std::vector<double>> overlapMatrix(const Wavefunction& wf)
{
    const size_t nc = wf.cartesian.size();
    std::vector<std::vector<double>> Sc(nc, std::vector<double>(nc, 0.0));
    for (size_t i = 0; i < nc; ++i)
        for (size_t j = i; j < nc; ++j) {
            const CartesianFunction& A = wf.cartesian[i];
            const CartesianFunction& B = wf.cartesian[j];
            const auto& pa = wf.positionsAngstrom[size_t(A.atom)];
            const auto& pb = wf.positionsAngstrom[size_t(B.atom)];
            const double ra[3] = { pa[0] / kAngstromPerBohr, pa[1] / kAngstromPerBohr, pa[2] / kAngstromPerBohr };
            const double rb[3] = { pb[0] / kAngstromPerBohr, pb[1] / kAngstromPerBohr, pb[2] / kAngstromPerBohr };
            const int la[3] = { A.lx, A.ly, A.lz }, lb[3] = { B.lx, B.ly, B.lz };
            double v = 0.0;
            for (size_t p = 0; p < A.exponents.size(); ++p)
                for (size_t q = 0; q < B.exponents.size(); ++q) {
                    const double ai = A.exponents[p], aj = B.exponents[q], g = ai + aj;
                    double r2 = 0.0, m = 1.0;
                    for (int d = 0; d < 3; ++d) {
                        r2 += (ra[d] - rb[d]) * (ra[d] - rb[d]);
                        const double c = (ai * ra[d] + aj * rb[d]) / g;
                        m *= moment1d(la[d], lb[d], c - ra[d], c - rb[d], g);
                    }
                    v += A.coefficients[p] * B.coefficients[q] * std::exp(-ai * aj / g * r2) * m;
                }
            Sc[i][j] = Sc[j][i] = v;
        }
    const int nao = wf.aoCount();
    // T as columns of (cartesian, value) per AO
    std::vector<std::vector<std::pair<int, double>>> cols(static_cast<size_t>(nao));
    for (const TransformEntry& t : wf.transform)
        cols[size_t(t.ao)].push_back({ t.cartesian, t.value });
    std::vector<std::vector<double>> S(static_cast<size_t>(nao), std::vector<double>(static_cast<size_t>(nao), 0.0));
    for (int a = 0; a < nao; ++a)
        for (int b = a; b < nao; ++b) {
            double v = 0.0;
            for (const auto& [i, ti] : cols[size_t(a)])
                for (const auto& [j, tj] : cols[size_t(b)])
                    v += ti * tj * Sc[size_t(i)][size_t(j)];
            S[size_t(a)][size_t(b)] = S[size_t(b)][size_t(a)] = v;
        }
    return S;
}

void checkExport(const Wavefunction& wf)
{
    const auto S = overlapMatrix(wf);
    const int nao = wf.aoCount();
    double diag = 0.0;
    for (int m = 0; m < nao; ++m)
        diag = std::max(diag, std::abs(S[size_t(m)][size_t(m)] - 1.0));
    check(diag < 1e-8, "analytic |S_mumu - 1| max", diag, 1e-8);
    double trPS = 0.0;
    for (bool beta : { false, true }) {
        if (beta && wf.restricted)
            continue;
        const OrbitalSet& set = wf.channel(beta);
        const int nmo = set.count();
        double ortho = 0.0;
        std::vector<double> sc(static_cast<size_t>(nao));
        for (int j = 0; j < nmo; ++j) {
            const auto& cj = set.coefficients[size_t(j)];
            for (int m = 0; m < nao; ++m) {
                double v = 0.0;
                for (int n = 0; n < nao; ++n)
                    v += S[size_t(m)][size_t(n)] * cj[size_t(n)];
                sc[size_t(m)] = v;
            }
            for (int i = 0; i < nmo; ++i) {
                double v = 0.0;
                for (int m = 0; m < nao; ++m)
                    v += set.coefficients[size_t(i)][size_t(m)] * sc[size_t(m)];
                ortho = std::max(ortho, std::abs(v - (i == j ? 1.0 : 0.0)));
                if (i == j)
                    trPS += set.occupations[size_t(j)] * v;
            }
        }
        check(ortho < 1e-7, wf.restricted ? "analytic |C^T S C - 1| max" : beta ? "analytic |C^T S C - 1| max (beta)"
                                                                              : "analytic |C^T S C - 1| max (alpha)",
            ortho, 1e-7);
    }
    check(std::abs(trPS - wf.electrons) < 1e-6, "|tr(PS) - electrons|", std::abs(trPS - wf.electrons), 1e-6);
}

/// Grid integrals. GFN (valence STO-nG, diffuse): norms of HOMO-1..LUMO and int rho = N. Native QM
/// (all-electron, core primitives up to ~1e4 / Bohr^2 that no uniform grid resolves): norms of HOMO and
/// LUMO on a finer grid; int rho is printed for information, the density itself is checked point by
/// point in checkReference.
void checkGrid(const Wavefunction& wf)
{
    QElapsedTimer timer;
    timer.start();
    const bool qm = wf.isQm();
    const Grid grid = makeGrid(wf, qm ? 0.08 : 0.12, 7.0);
    const double dv = grid.volumeElement();
    auto integral = [&](const std::vector<float>& a, const std::vector<float>& b) {
        double s = 0.0;
        for (size_t p = 0; p < a.size(); ++p)
            s += double(a[p]) * double(b[p]);
        return s * dv;
    };
    double normDev = 0.0, overlap = 0.0;
    size_t count = 0;
    for (bool beta : { false, true }) {
        if (beta && wf.restricted)
            continue;
        const int homo = wf.homoIndex(beta);
        std::map<int, std::vector<float>> psi;
        for (int mo : { homo - 1, homo, homo + 1 })
            if (mo >= 0 && mo < wf.channel(beta).count() && (!qm || mo >= homo))
                psi[mo] = evaluateOrbital(wf, grid, mo, nullptr, 0, beta);
        count += psi.size();
        for (const auto& [i, a] : psi)
            for (const auto& [j, b] : psi) {
                if (j < i) continue;
                const double v = integral(a, b);
                if (i == j) normDev = std::max(normDev, std::abs(v - 1.0));
                else overlap = std::max(overlap, std::abs(v));
            }
    }
    std::printf("  grid %d x %d x %d, spacing %.2f Bohr, %zu MOs on the grid\n", grid.nx, grid.ny, grid.nz,
        grid.spacing, count);
    check(normDev < 1e-3, qm ? "grid |int psi_i^2 - 1| max (HOMO, LUMO)" : "grid |int psi_i^2 - 1| max (HOMO-1..LUMO)",
        normDev, 1e-3);
    check(overlap < 1e-3, "grid |int psi_i psi_j| max (i != j)", overlap, 1e-3);

    auto sum = [&](const std::vector<float>& f) {
        double n = 0.0;
        for (float v : f)
            n += v;
        return n * dv;
    };
    const double n = sum(evaluateDensity(wf, grid));
    if (qm) {
        std::printf("  int rho = %.6f on the grid, electrons %.1f (core cusps not resolved by a uniform grid)\n", n,
            wf.electrons);
    } else {
        std::printf("  int rho = %.6f, electrons %.1f\n", n, wf.electrons);
        check(std::abs(n - wf.electrons) / wf.electrons < 1e-3, "grid |int rho - N| / N", std::abs(n - wf.electrons) / wf.electrons, 1e-3);
    }
    if (!wf.restricted) {
        // the spin density of the unpaired electrons is a valence quantity: its integral is resolved
        const double s = sum(evaluateDensity(wf, grid, nullptr, 0, DensityKind::Spin));
        std::printf("  int (rho_alpha - rho_beta) = %.6f, unpaired electrons %d\n", s, wf.unpairedElectrons);
        check(std::abs(s - wf.unpairedElectrons) < 1e-3, "grid |int spin density - unpaired|", std::abs(s - wf.unpairedElectrons), 1e-3);
    }
    std::printf("  grid checks took %lld ms\n", static_cast<long long>(timer.elapsed()));
}

/// psi and rho at the points of <file>.psi.json, written by an independent numpy evaluation of the
/// same file (cartesian primitives and transform from the file, nothing from qurcuma).
void checkReference(const Wavefunction& wf, const QString& refPath)
{
    QFile f(refPath);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject ref = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonArray pts = ref.value("points_bohr").toArray();
    auto point = [&](int p, double r[3]) {
        const QJsonArray a = pts.at(p).toArray();
        for (int d = 0; d < 3; ++d)
            r[d] = a.at(d).toDouble();
    };
    double psiDev = 0.0;
    for (const QJsonValue& ov : ref.value("orbitals").toArray()) {
        const QJsonObject o = ov.toObject();
        const QJsonArray vals = o.value("psi").toArray();
        for (int p = 0; p < pts.size(); ++p) {
            double r[3];
            point(p, r);
            const double want = vals.at(p).toDouble();
            const double got = orbitalValue(wf, o.value("mo").toInt(), o.value("beta").toBool(), r);
            psiDev = std::max(psiDev, std::abs(got - want) / std::max(1.0, std::abs(want)));
        }
    }
    check(psiDev < 1e-9, "psi vs numpy at the reference points (rel.)", psiDev, 1e-9);
    // density at a point = a 1 x 1 x 1 grid there (float result: relative 1e-6)
    const QJsonObject rho = ref.value("rho").toObject();
    double rhoDev = 0.0;
    const std::pair<const char*, DensityKind> kinds[] = { { "total", DensityKind::Total },
        { "alpha", DensityKind::Alpha }, { "beta", DensityKind::Beta } };
    for (const auto& [key, kind] : kinds) {
        const QJsonArray vals = rho.value(QLatin1String(key)).toArray();
        for (int p = 0; p < pts.size() && p < vals.size(); ++p) {
            Grid g;
            g.nx = g.ny = g.nz = 1;
            double r[3];
            point(p, r);
            g.origin = { r[0], r[1], r[2] };
            const std::vector<float> v = evaluateDensity(wf, g, nullptr, 1, kind);
            const double want = vals.at(p).toDouble();
            rhoDev = std::max(rhoDev, std::abs(double(v.at(0)) - want) / std::max(1e-3, std::abs(want)));
        }
    }
    check(rhoDev < 1e-6, "rho total/alpha/beta vs numpy (rel., float)", rhoDev, 1e-6);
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
    std::printf("  %s%s%s, %d atoms, %zu cartesian functions, %d AOs, %d MOs%s, HOMO %d, %.1f electrons "
                "(%d missing core), %zu charges\n",
        qPrintable(wf.method), wf.isQm() ? " " : "", qPrintable(wf.functional + (wf.basisName.isEmpty() ? QString() : "/" + wf.basisName)),
        wf.atomCount(), wf.cartesian.size(), wf.aoCount(), wf.alpha.count(), wf.restricted ? "" : " per spin",
        wf.homoIndex(), wf.electrons, wf.missingCoreElectrons(), wf.atomicCharges.size());
    check(wf.hasOrbitals(), "file has orbitals (1 = yes)", wf.hasOrbitals() ? 1.0 : 0.0, 1.0);
    if (!wf.hasOrbitals())
        return;
    if (!wf.atomicCharges.empty()) {
        double qsum = 0.0;
        for (double q : wf.atomicCharges) qsum += q;
        check(std::abs(qsum) < 1e-6, "|sum of Mulliken charges| (neutral)", std::abs(qsum), 1e-6);
    }
    check(std::abs(wf.occupationSum() - wf.electrons) < 1e-9, "|sum of occupations - electrons|",
        std::abs(wf.occupationSum() - wf.electrons), 1e-9);
    checkExport(wf);
    checkReference(wf, QFileInfo(path).path() + "/" + QFileInfo(path).completeBaseName() + ".psi.json");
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

/// Damaged native QM documents are refused with a message that names what is missing.
void checkErrors(const QString& path)
{
    std::printf("\ndamaged native QM files\n");
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        std::printf("  cannot open %s  FAIL\n", qPrintable(path));
        ++g_failures;
        return;
    }
    const QJsonObject good = QJsonDocument::fromJson(f.readAll()).object();
    auto expect = [&](const char* what, const std::function<void(QJsonObject&)>& damage, const char* needle) {
        QJsonObject doc = good;
        damage(doc);
        Wavefunction wf;
        QString error;
        const bool ok = parseStateDocument(QJsonDocument(doc).toJson(), false, wf, error);
        const bool named = !ok && error.contains(QLatin1String(needle));
        std::printf("  %-44s %s  -> \"%s\"\n", what, named ? "ok" : "FAIL", qPrintable(error));
        if (!named)
            ++g_failures;
    };
    auto basisSet = [](QJsonObject& d, const std::function<void(QJsonObject&)>& change) {
        QJsonObject b = d.value("basis_set").toObject();
        change(b);
        d.insert("basis_set", b);
    };
    expect("orbitals block removed", [](QJsonObject& d) { d.remove("orbitals"); }, "no orbitals block");
    expect("type code 40 (h function)", [&](QJsonObject& d) {
        basisSet(d, [](QJsonObject& b) {
            QJsonArray fn = b.value("cartesian_functions").toArray();
            QJsonObject f0 = fn.at(0).toObject();
            f0.insert("type", 40);
            fn.replace(0, f0);
            b.insert("cartesian_functions", fn);
        });
    }, "type code 40");
    expect("transform with a wrong column count", [&](QJsonObject& d) {
        basisSet(d, [](QJsonObject& b) {
            QJsonObject t = b.value("cartesian_to_spherical").toObject();
            t.insert("cols", 23);
            b.insert("cartesian_to_spherical", t);
        });
    }, "transform entry 26 is out of range");
    expect("unrestricted without beta block", [](QJsonObject& d) {
        QJsonObject o = d.value("orbitals").toObject();
        QJsonObject alpha = o;
        o = QJsonObject{ { "restricted", false }, { "alpha", alpha } };
        d.insert("orbitals", o);
    }, "beta block is missing");
    expect("unknown method", [](QJsonObject& d) { d.insert("method", "mp2"); }, "\"mp2\" is not supported");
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
                 "caffeine.gfn2.cbor", "pt-cluster-7.gfn2.cbor", "water.hf.def2-svp.json",
                 "water.hf.def2-tzvp-cartesian.json", "water.b3lyp.def2-qzvp.cbor",
                 "water-cation.ub3lyp.def2-tzvp.cbor", "hydrogen-iodide.hf.def2-svp.json" })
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
        checkErrors(data.filePath(QStringLiteral("water.hf.def2-svp.json")));
        checkSphere();
    }

    std::printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
