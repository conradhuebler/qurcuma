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

}  // namespace

int Wavefunction::aoCount() const
{
    int n = 0;
    for (const Shell& s : shells)
        n += 2 * s.l + 1;
    return n;
}

int Wavefunction::homoIndex() const
{
    int homo = -1;
    for (int i = 0; i < int(occupations.size()); ++i)
        if (occupations[size_t(i)] > 1.0)
            homo = i;
    return homo;
}

double Wavefunction::occupationSum() const
{
    double s = 0.0;
    for (double f : occupations)
        s += f;
    return s;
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
    wf.unpairedElectrons = mol.value("unpaired_electrons").toInt();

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
        error = QStringLiteral("orbitals block: only restricted orbitals are supported");
        wf.shells.clear();
        return false;
    }
    wf.energies = toDoubles(orb.value("energies_eh"));
    wf.occupations = toDoubles(orb.value("occupations"));
    const int nao = wf.aoCount();
    for (const QJsonValue& cv : orb.value("coefficients").toArray()) {
        std::vector<double> c = toDoubles(cv);
        if (int(c.size()) != nao) {
            error = QStringLiteral("orbitals block: MO %1 has %2 coefficients, the basis %3 AOs")
                        .arg(wf.coefficients.size()).arg(c.size()).arg(nao);
            wf.shells.clear();
            wf.coefficients.clear();
            return false;
        }
        wf.coefficients.push_back(std::move(c));
    }
    if (wf.energies.size() != wf.coefficients.size() || wf.occupations.size() != wf.coefficients.size()) {
        error = QStringLiteral("orbitals block: %1 energies, %2 occupations, %3 MOs")
                    .arg(wf.energies.size()).arg(wf.occupations.size()).arg(wf.coefficients.size());
        wf.shells.clear();
        wf.coefficients.clear();
        return false;
    }
    return true;
}

}  // namespace wfn
