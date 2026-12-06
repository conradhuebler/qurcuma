// wavefunction.cpp - Reader for the curcuma wavefunction state file
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Format: curcuma docs/WAVEFUNCTION_IO.md (version 1).

#include "wavefunction.h"

#include "elementdata.h"

#include <QCborValue>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>

namespace wfn {

namespace {

constexpr const char* kFormat = "curcuma-wavefunction";
constexpr int kVersion = 1;

std::vector<double> toDoubles(const QJsonValue& v)
{
    std::vector<double> out;
    const QJsonArray a = v.toArray();
    out.reserve(size_t(a.size()));
    for (const QJsonValue& x : a)
        out.push_back(x.toDouble());
    return out;
}

/// The orbitals block of one channel: energies, occupations and nao coefficients per MO.
bool readOrbitalSet(const QJsonObject& o, int nao, const QString& what, OrbitalSet& set, QString& error)
{
    set.energies = toDoubles(o.value("energies_eh"));
    set.occupations = toDoubles(o.value("occupations"));
    for (const QJsonValue& cv : o.value("coefficients").toArray()) {
        std::vector<double> c = toDoubles(cv);
        if (int(c.size()) != nao) {
            error = QStringLiteral("%1: MO %2 has %3 coefficients, the basis %4 AOs")
                        .arg(what).arg(set.coefficients.size()).arg(c.size()).arg(nao);
            return false;
        }
        set.coefficients.push_back(std::move(c));
    }
    if (set.coefficients.empty()) {
        error = QStringLiteral("%1: no coefficients").arg(what);
        return false;
    }
    if (set.energies.size() != set.coefficients.size() || set.occupations.size() != set.coefficients.size()) {
        error = QStringLiteral("%1: %2 energies, %3 occupations, %4 MOs")
                    .arg(what).arg(set.energies.size()).arg(set.occupations.size()).arg(set.coefficients.size());
        return false;
    }
    return true;
}

/// GFN layout: shells (s, p, d spherical, curcuma xtb_ao_utils.hpp order) into the general form.
/// p: AOs y, z, x; d: sqrt3 xy, sqrt3 yz, z^2 - (x^2 + y^2)/2, sqrt3 xz, sqrt3/2 (x^2 - y^2), each from
/// cartesian functions with the shell's coefficients (normalisation of x^l exp(-a r^2), so the
/// combinations are unit-normalised).
void gfnToCartesian(Wavefunction& wf)
{
    static const double s3 = std::sqrt(3.0);
    int ao = 0;
    for (const Shell& sh : wf.shells) {
        auto add = [&](int lx, int ly, int lz) {
            CartesianFunction f;
            f.atom = sh.atom;
            f.lx = lx;
            f.ly = ly;
            f.lz = lz;
            f.exponents = sh.exponents;
            f.coefficients = sh.coefficients;
            wf.cartesian.push_back(std::move(f));
            return int(wf.cartesian.size()) - 1;
        };
        auto put = [&](int cart, int a, double v) { wf.transform.push_back({ cart, a, v }); };
        if (sh.l == 0) {
            put(add(0, 0, 0), ao, 1.0);
        } else if (sh.l == 1) {
            put(add(0, 1, 0), ao + 0, 1.0);
            put(add(0, 0, 1), ao + 1, 1.0);
            put(add(1, 0, 0), ao + 2, 1.0);
        } else {
            const int xx = add(2, 0, 0), yy = add(0, 2, 0), zz = add(0, 0, 2);
            const int xy = add(1, 1, 0), xz = add(1, 0, 1), yz = add(0, 1, 1);
            put(xy, ao + 0, s3);
            put(yz, ao + 1, s3);
            put(zz, ao + 2, 1.0);
            put(xx, ao + 2, -0.5);
            put(yy, ao + 2, -0.5);
            put(xz, ao + 3, s3);
            put(xx, ao + 4, 0.5 * s3);
            put(yy, ao + 4, -0.5 * s3);
        }
        ao += 2 * sh.l + 1;
    }
    wf.nao = ao;
}

bool parseGfn(const QJsonObject& doc, Wavefunction& wf, QString& error)
{
    wf.unpairedElectrons = doc.value("molecule").toObject().value("unpaired_electrons").toInt();
    if (doc.contains("energy")) {
        wf.totalEnergy = doc.value("energy").toObject().value("total_eh").toDouble();
        wf.hasEnergy = true;
    }
    wf.atomicCharges = toDoubles(doc.value("scc").toObject().value("atomic_charges"));
    if (!wf.atomicCharges.empty() && int(wf.atomicCharges.size()) != wf.atomCount()) {
        error = QStringLiteral("scc block: %1 charges for %2 atoms").arg(wf.atomicCharges.size()).arg(wf.atomCount());
        return false;
    }

    // Basis and orbitals are optional (unfinished SCF, spin polarisation, wf_orbitals false).
    if (!doc.contains("basis") || !doc.contains("orbitals"))
        return true;

    const QJsonObject basis = doc.value("basis").toObject();
    if (!basis.value("spherical").toBool(true)) {
        error = QStringLiteral("basis block: only spherical AOs are supported");
        return false;
    }
    for (const QJsonValue& sv : basis.value("shells").toArray()) {
        const QJsonObject so = sv.toObject();
        Shell s;
        s.atom = so.value("atom").toInt();
        s.l = so.value("l").toInt();
        s.exponents = toDoubles(so.value("exponents"));
        s.coefficients = toDoubles(so.value("coefficients"));
        if (s.atom < 0 || s.atom >= wf.atomCount() || s.l < 0 || s.l > 2 || s.exponents.empty()
            || s.exponents.size() != s.coefficients.size()) {
            error = QStringLiteral("basis block: shell %1 is inconsistent (atom %2, l %3)")
                        .arg(wf.shells.size()).arg(s.atom).arg(s.l);
            wf.shells.clear();
            return false;
        }
        wf.shells.push_back(std::move(s));
    }

    const QJsonObject orb = doc.value("orbitals").toObject();
    if (!orb.value("restricted").toBool(true)) {
        error = QStringLiteral("orbitals block: only restricted orbitals are supported for GFN");
        wf.shells.clear();
        return false;
    }
    gfnToCartesian(wf);
    if (!readOrbitalSet(orb, wf.nao, QStringLiteral("orbitals block"), wf.alpha, error)) {
        wf.shells.clear();
        wf.cartesian.clear();
        wf.transform.clear();
        wf.alpha = OrbitalSet();
        return false;
    }
    return true;
}

/// Powers (lx, ly, lz) of curcuma's GTO::OrbitalType code (GTOIntegrals.hpp): 0 s, 1-3 x y z,
/// 4-9 xx yy zz xy xz yz, 10-19 f and 20-34 g lexicographic (a descending, then b descending).
bool powersOfType(int type, int& lx, int& ly, int& lz)
{
    static const int pd[9][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 2, 0, 0 }, { 0, 2, 0 }, { 0, 0, 2 },
        { 1, 1, 0 }, { 1, 0, 1 }, { 0, 1, 1 } };
    if (type == 0) {
        lx = ly = lz = 0;
        return true;
    }
    if (type >= 1 && type <= 9) {
        lx = pd[type - 1][0];
        ly = pd[type - 1][1];
        lz = pd[type - 1][2];
        return true;
    }
    int L = 0, k = 0;
    if (type >= 10 && type <= 19) {
        L = 3;
        k = type - 10;
    } else if (type >= 20 && type <= 34) {
        L = 4;
        k = type - 20;
    } else {
        return false;
    }
    int idx = 0;
    for (int x = L; x >= 0; --x)
        for (int y = L - x; y >= 0; --y) {
            if (idx == k) {
                lx = x;
                ly = y;
                lz = L - x - y;
                return true;
            }
            ++idx;
        }
    return false;
}

bool parseQm(const QJsonObject& doc, Wavefunction& wf, QString& error)
{
    const QJsonObject mol = doc.value("molecule").toObject();
    wf.charge = int(std::lround(mol.value("charge").toDouble()));
    wf.unpairedElectrons = mol.value("n_alpha").toInt() - mol.value("n_beta").toInt();
    const QJsonObject settings = doc.value("settings").toObject();
    wf.functional = settings.value("functional").toString();
    wf.functionalLabel = settings.value("functional_label").toString(wf.functional);
    wf.basisName = settings.value("basis").toString();
    wf.ecp = settings.value("ecp").toString();
    if (doc.contains("energy")) {
        wf.totalEnergy = doc.value("energy").toObject().value("scf_total_eh").toDouble();
        wf.hasEnergy = true;
    }

    // Basis and orbitals are written for a converged SCF only (and not with wf_orbitals false).
    const bool hasBasis = doc.contains("basis_set"), hasOrbitals = doc.contains("orbitals");
    if (!hasBasis && !hasOrbitals)
        return true;
    if (hasBasis != hasOrbitals) {
        error = QStringLiteral("native QM file has %1 but no %2 block")
                    .arg(hasBasis ? QStringLiteral("a basis_set") : QStringLiteral("an orbitals"),
                        hasBasis ? QStringLiteral("orbitals") : QStringLiteral("basis_set"));
        return false;
    }

    auto fail = [&](const QString& why) {
        error = why;
        wf.cartesian.clear();
        wf.transform.clear();
        wf.alpha = OrbitalSet();
        wf.beta = OrbitalSet();
        wf.nao = 0;
        return false;
    };

    const QJsonObject basis = doc.value("basis_set").toObject();
    const QJsonArray functions = basis.value("cartesian_functions").toArray();
    if (functions.isEmpty())
        return fail(QStringLiteral("basis_set block: no cartesian_functions"));
    for (const QJsonValue& fv : functions) {
        const QJsonObject fo = fv.toObject();
        CartesianFunction f;
        f.atom = fo.value("atom").toInt(-1);
        const int type = fo.value("type").toInt(-1);
        f.exponents = toDoubles(fo.value("exponents"));
        f.coefficients = toDoubles(fo.value("coefficients"));
        const int index = int(wf.cartesian.size());
        if (!powersOfType(type, f.lx, f.ly, f.lz))
            return fail(QStringLiteral("basis_set block: cartesian function %1 has type code %2; "
                                       "known are 0-34 (s to g)").arg(index).arg(type));
        if (f.atom < 0 || f.atom >= wf.atomCount())
            return fail(QStringLiteral("basis_set block: cartesian function %1 sits on atom %2 of %3")
                            .arg(index).arg(f.atom).arg(wf.atomCount()));
        if (f.exponents.empty() || f.exponents.size() != f.coefficients.size())
            return fail(QStringLiteral("basis_set block: cartesian function %1 has %2 exponents and %3 coefficients")
                            .arg(index).arg(f.exponents.size()).arg(f.coefficients.size()));
        wf.cartesian.push_back(std::move(f));
    }
    const int ncart = int(wf.cartesian.size());

    if (basis.contains("cartesian_to_spherical")) {
        const QJsonObject t = basis.value("cartesian_to_spherical").toObject();
        const int rows = t.value("rows").toInt(), cols = t.value("cols").toInt();
        if (rows != ncart || cols <= 0 || cols > ncart)
            return fail(QStringLiteral("basis_set block: transform is %1 x %2 for %3 cartesian functions")
                            .arg(rows).arg(cols).arg(ncart));
        for (const QJsonValue& ev : t.value("nonzero").toArray()) {
            const QJsonArray e = ev.toArray();
            const int r = e.at(0).toInt(-1), c = e.at(1).toInt(-1);
            if (e.size() != 3 || r < 0 || r >= rows || c < 0 || c >= cols)
                return fail(QStringLiteral("basis_set block: transform entry %1 is out of range").arg(wf.transform.size()));
            wf.transform.push_back({ r, c, e.at(2).toDouble() });
        }
        wf.nao = cols;
    } else {
        // No transform: the orbitals refer to the cartesian functions (cartesian_d, or no d/f/g shell).
        for (int i = 0; i < ncart; ++i)
            wf.transform.push_back({ i, i, 1.0 });
        wf.nao = ncart;
    }
    const QJsonObject identity = doc.value("identity").toObject();
    if (identity.contains("nbf") && identity.value("nbf").toInt() != wf.nao)
        return fail(QStringLiteral("basis_set block: %1 functions, identity block says nbf = %2")
                        .arg(wf.nao).arg(identity.value("nbf").toInt()));

    const QJsonObject orb = doc.value("orbitals").toObject();
    wf.restricted = orb.value("restricted").toBool(true);
    if (wf.restricted) {
        if (!readOrbitalSet(orb, wf.nao, QStringLiteral("orbitals block"), wf.alpha, error))
            return fail(error);
    } else {
        if (!orb.contains("alpha") || !orb.contains("beta"))
            return fail(QStringLiteral("orbitals block: unrestricted, but the %1 block is missing")
                            .arg(orb.contains("alpha") ? QStringLiteral("beta") : QStringLiteral("alpha")));
        if (!readOrbitalSet(orb.value("alpha").toObject(), wf.nao, QStringLiteral("alpha orbitals"), wf.alpha, error)
            || !readOrbitalSet(orb.value("beta").toObject(), wf.nao, QStringLiteral("beta orbitals"), wf.beta, error))
            return fail(error);
    }
    return true;
}

}  // namespace

int Wavefunction::homoIndex(bool betaChannel) const
{
    const OrbitalSet& set = channel(betaChannel);
    const double threshold = restricted ? 1.0 : 0.5;
    int homo = -1;
    for (int i = 0; i < int(set.occupations.size()); ++i)
        if (set.occupations[size_t(i)] > threshold)
            homo = i;
    return homo;
}

double Wavefunction::occupationSum() const
{
    double s = 0.0;
    for (double f : alpha.occupations)
        s += f;
    if (!restricted)
        for (double f : beta.occupations)
            s += f;
    return s;
}

int Wavefunction::missingCoreElectrons() const
{
    int z = 0;
    for (int zi : atomicNumbers)
        z += zi;
    return z - charge - int(std::lround(electrons));
}

bool isStateFile(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("json") && suffix != QLatin1String("cbor"))
        return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    // The writer (nlohmann::json) sorts the keys, so "format" follows "basis" and may sit far
    // into the file; a byte scan of the whole file is still cheap next to parsing it.
    return f.readAll().contains(kFormat);
}

bool readStateFile(const QString& path, Wavefunction& wf, QString& error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("cannot open %1").arg(path);
        return false;
    }
    const QByteArray data = f.readAll();
    // CBOR by extension, as curcuma writes it; a JSON text always starts with '{' or whitespace.
    const bool cbor = QFileInfo(path).suffix().compare(QLatin1String("cbor"), Qt::CaseInsensitive) == 0
        || (!data.isEmpty() && data.at(0) != '{' && !QChar::isSpace(uchar(data.at(0))));
    if (!parseStateDocument(data, cbor, wf, error))
        return false;
    wf.source = path;
    return true;
}

bool parseStateDocument(const QByteArray& data, bool cbor, Wavefunction& wf, QString& error)
{
    wf = Wavefunction();
    QJsonObject doc;
    if (cbor) {
        QCborParserError perr;
        const QCborValue v = QCborValue::fromCbor(data, &perr);
        if (perr.error != QCborError::NoError || !v.isMap()) {
            error = QStringLiteral("not a CBOR document: %1").arg(perr.errorString());
            return false;
        }
        doc = v.toJsonValue().toObject();
    } else {
        QJsonParseError perr;
        const QJsonDocument d = QJsonDocument::fromJson(data, &perr);
        if (perr.error != QJsonParseError::NoError || !d.isObject()) {
            error = QStringLiteral("not a JSON document: %1").arg(perr.errorString());
            return false;
        }
        doc = d.object();
    }

    if (doc.value("format").toString() != QLatin1String(kFormat)) {
        error = QStringLiteral("not a curcuma wavefunction file");
        return false;
    }
    if (doc.value("version").toInt() != kVersion) {
        error = QStringLiteral("unsupported version %1 (expected %2)")
                    .arg(doc.value("version").toInt())
                    .arg(kVersion);
        return false;
    }

    wf.method = doc.value("method").toString();
    wf.converged = doc.value("converged").toBool();
    wf.scfIterations = doc.value("scf_iterations").toInt();

    const QJsonObject mol = doc.value("molecule").toObject();
    const QJsonArray z = mol.value("elements").toArray();
    const QJsonArray geom = mol.value("geometry_angstrom").toArray();
    if (z.isEmpty() || z.size() != geom.size()) {
        error = QStringLiteral("molecule block: %1 elements, %2 positions").arg(z.size()).arg(geom.size());
        return false;
    }
    for (int i = 0; i < z.size(); ++i) {
        const int zi = z.at(i).toInt();
        const QJsonArray p = geom.at(i).toArray();
        if (p.size() != 3) {
            error = QStringLiteral("molecule block: position %1 has %2 components").arg(i).arg(p.size());
            return false;
        }
        wf.atomicNumbers.push_back(zi);
        wf.elements.append(elem::symbolForZ(zi));
        wf.positionsAngstrom.push_back({ p.at(0).toDouble(), p.at(1).toDouble(), p.at(2).toDouble() });
    }
    wf.electrons = mol.value("electrons").toDouble();

    if (wf.method == QLatin1String("gfn1") || wf.method == QLatin1String("gfn2"))
        return parseGfn(doc, wf, error);
    if (wf.method == QLatin1String("qm"))
        return parseQm(doc, wf, error);
    error = QStringLiteral("method \"%1\" is not supported (gfn1, gfn2 or native QM \"qm\")").arg(wf.method);
    return false;
}

}  // namespace wfn
