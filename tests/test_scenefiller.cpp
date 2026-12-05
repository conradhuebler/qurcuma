// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated 2026 — packing rules of build::fillContainer, without a GUI.

#include "scenefiller.h"

#include <QCoreApplication>
#include <QMap>
#include <QPair>
#include <QtMath>
#include <cmath>
#include <cstdio>

static int g_failed = 0;
static void check(bool ok, const QString& what)
{
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok)
        ++g_failed;
}

static const build::Fragment* byName(const QString& name)
{
    for (const build::Fragment& f : build::fragmentLibrary())
        if (f.name.compare(name, Qt::CaseInsensitive) == 0)
            return &f;
    return nullptr;
}

// Smallest distance between any two atoms of DIFFERENT copies. Atoms inside one
// copy keep their template geometry (a bond is shorter than minDistance), so the
// packing rule only applies across copies.
static float minInterCopyDistance(const build::FillResult& r, int atomsPerCopy)
{
    float best = 1e9f;
    for (int i = 0; i < r.atoms.size(); ++i) {
        for (int j = i + 1; j < r.atoms.size(); ++j) {
            if (i / atomsPerCopy == j / atomsPerCopy)
                continue;
            best = std::min(best, (r.atoms[i].position - r.atoms[j].position).length());
        }
    }
    return best;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    const build::Fragment* n2 = byName("N2");
    const build::Fragment* h2 = byName("H2");
    if (!n2 || !h2) {
        std::printf("  FAIL  fragment library must provide N2 and H2\n");
        return 1;
    }
    check(n2->atoms.size() == 2 && n2->bonds.size() == 1 && n2->bonds[0].bondOrder == 3,
        "N2 template: 2 atoms, one triple bond");

    // --- Haber-Bosch scene: 2 N2 + 6 H2 in a 4.5 A sphere -------------------
    build::Container sphere;
    sphere.kind = build::Container::Sphere;
    sphere.radius = 4.5f;
    const QVector<build::FillRequest> req { { n2, 2 }, { h2, 6 } };

    const build::FillResult r = build::fillContainer(req, sphere, {}, 2.2f, 4000, 42);
    check(r.requested == 8, QString("8 copies requested (got %1)").arg(r.requested));
    check(r.placed == 8, QString("all 8 copies placed (got %1)").arg(r.placed));
    check(r.atoms.size() == 16, QString("16 atoms (got %1)").arg(r.atoms.size()));
    check(r.bonds.size() == 8, QString("8 bonds (got %1)").arg(r.bonds.size()));

    bool inside = true, indices_ok = true, order3 = false;
    for (const MoleculeViewer::Atom& a : r.atoms)
        inside = inside && (a.position.length() <= sphere.radius - sphere.margin + 1e-4f);
    check(inside, "every atom lies inside the sphere, margin respected");

    for (const MoleculeViewer::Bond& b : r.bonds) {
        indices_ok = indices_ok && b.atom1 >= 0 && b.atom2 >= 0
            && b.atom1 < r.atoms.size() && b.atom2 < r.atoms.size() && b.atom1 != b.atom2;
        if (b.bondOrder == 3)
            order3 = true;
    }
    check(indices_ok, "bond indices are re-based into the merged atom list");
    check(order3, "the N2 triple bond order survives the fill");

    const float dmin = minInterCopyDistance(r, 2);
    check(dmin >= 2.2f - 1e-3f,
        QString("copies keep the 2.2 A minimum distance (closest %1 A)").arg(dmin, 0, 'f', 2));

    // --- Reproducibility ----------------------------------------------------
    const build::FillResult r2 = build::fillContainer(req, sphere, {}, 2.2f, 4000, 42);
    bool same = (r2.atoms.size() == r.atoms.size());
    for (int i = 0; same && i < r.atoms.size(); ++i)
        same = (r.atoms[i].position - r2.atoms[i].position).length() < 1e-6f;
    check(same, "the same seed reproduces the same packing");

    const build::FillResult r3 = build::fillContainer(req, sphere, {}, 2.2f, 4000, 7);
    bool differs = (r3.atoms.size() != r.atoms.size());
    for (int i = 0; !differs && i < r.atoms.size(); ++i)
        differs = (r.atoms[i].position - r3.atoms[i].position).length() > 1e-3f;
    check(differs, "a different seed gives a different packing");

    // --- Existing atoms are respected --------------------------------------
    QVector<MoleculeViewer::Atom> existing;
    MoleculeViewer::Atom centre;
    centre.element = "C";
    centre.position = QVector3D(0, 0, 0);
    existing.append(centre);
    const build::FillResult r4 = build::fillContainer({ { h2, 4 } }, sphere, existing, 2.2f, 4000, 3);
    bool clearsExisting = true;
    for (const MoleculeViewer::Atom& a : r4.atoms)
        clearsExisting = clearsExisting && (a.position - centre.position).length() >= 2.2f - 1e-3f;
    check(clearsExisting, "placed atoms keep their distance to atoms already in the scene");

    // --- Over-full container terminates ------------------------------------
    build::Container tiny;
    tiny.kind = build::Container::Sphere;
    tiny.radius = 3.0f;
    const build::FillResult r5 = build::fillContainer({ { h2, 200 } }, tiny, {}, 2.2f, 200, 11);
    check(r5.placed < r5.requested,
        QString("an over-full container terminates with placed < requested (%1 of %2)")
            .arg(r5.placed).arg(r5.requested));
    check(r5.placed > 0, "and still places what fits");

    // --- Box container ------------------------------------------------------
    build::Container box;
    box.kind = build::Container::Box;
    box.min = QVector3D(-5, -5, -5);
    box.max = QVector3D(5, 5, 5);
    const build::FillResult r6 = build::fillContainer({ { n2, 4 } }, box, {}, 2.2f, 4000, 5);
    bool inBox = (r6.placed == 4);
    for (const MoleculeViewer::Atom& a : r6.atoms) {
        inBox = inBox && a.position.x() >= box.min.x() + box.margin - 1e-4f
            && a.position.x() <= box.max.x() - box.margin + 1e-4f
            && a.position.y() >= box.min.y() + box.margin - 1e-4f
            && a.position.y() <= box.max.y() - box.margin + 1e-4f
            && a.position.z() >= box.min.z() + box.margin - 1e-4f
            && a.position.z() <= box.max.z() - box.margin + 1e-4f;
    }
    check(inBox, "box container: all 4 copies placed within the bounds");

    // --- Density arithmetic -------------------------------------------------
    // Claude Generated 2026. 0.997 g/cm^3 of water (18.015 g/mol) in 8000 A^3 is
    // 266.6 molecules; the density is the MD's (1 amu/A^3 = 1.66053906660 g/cm^3).
    const build::Fragment* water = byName("Water");
    const build::Fragment* benzene = byName("Benzene");
    const build::Fragment* cyclohexane = byName("Cyclohexane (chair)");
    check(water && benzene && cyclohexane, "library provides water, benzene and cyclohexane");
    if (!water || !benzene || !cyclohexane)
        return 1;
    const double waterMass = build::totalMass(water->atoms);
    check(std::fabs(waterMass - 18.015) < 0.01, QString("water mass 18.015 g/mol (got %1)").arg(waterMass, 0, 'f', 3));
    build::Container cube;
    cube.kind = build::Container::Box;
    cube.min = QVector3D(-10, -10, -10);
    cube.max = QVector3D(10, 10, 10);
    check(std::fabs(build::containerVolume(cube) - 8000.0) < 1e-6, "container volume of a 20 A cube");
    const int nWater = build::copiesForDensity(0.997, 8000.0, 0.0, waterMass);
    check(nWater == 267, QString("copies for 0.997 g/cm^3 in 8000 A^3: 267 (got %1)").arg(nWater));
    check(build::copiesForDensity(0.997, 8000.0, 1e6, waterMass) == 0, "no copies when the content is already denser");
    const double edge = build::cubeEdgeForDensity(0.997, nWater * waterMass);
    check(std::fabs(build::densityOf(nWater * waterMass, edge * edge * edge) - 0.997) < 1e-9,
        "cubeEdgeForDensity inverts densityOf");

    // --- Liquid density with the relaxation --------------------------------
    // Random insertion alone stops short of liquid benzene (about 3/4 of the copies
    // at 2.2 A in a 20 A box); the relaxation places all of them.
    const auto minContact = [](const build::FillResult& r, int atomsPerCopy, const build::Container& c) {
        const QVector3D length = c.max - c.min;
        float best = 1e9f;
        for (int i = 0; i < r.atoms.size(); ++i)
            for (int j = i + 1; j < r.atoms.size(); ++j) {
                if (i / atomsPerCopy == j / atomsPerCopy)
                    continue;
                QVector3D d = r.atoms[i].position - r.atoms[j].position;
                if (c.periodic)
                    for (int k = 0; k < 3; ++k)
                        d[k] -= length[k] * std::round(d[k] / length[k]);
                best = std::min(best, d.length());
            }
        return best;
    };
    for (bool periodic : { false, true }) {
        build::Container c = cube;
        c.periodic = periodic;
        const int n = build::copiesForDensity(0.874, 8000.0, 0.0, build::totalMass(benzene->atoms));
        build::FillOptions options;
        options.seed = 21;
        const build::FillResult r = build::fillContainer({ { benzene, n } }, c, {}, {}, options);
        const QString where = periodic ? QStringLiteral("periodic box") : QStringLiteral("walled box");
        check(r.placed == n, QString("%1: all %2 benzene copies at 0.874 g/cm^3 placed (got %3)")
                .arg(where).arg(n).arg(r.placed));
        check(r.relaxedCopies > 0, QString("%1: the relaxation placed %2 of them").arg(where).arg(r.relaxedCopies));
        const float contact = minContact(r, benzene->atoms.size(), c);
        check(contact >= 2.2f - 0.011f, QString("%1: closest contact %2 A >= 2.2 A (0.01 tolerance)")
                .arg(where).arg(contact, 0, 'f', 3));
        check(std::fabs(r.closestContact - contact) < 1e-3, QString("%1: closestContact reports it").arg(where));
        const double rho = build::densityOf(build::totalMass(r.atoms), 8000.0);
        check(std::fabs(rho - 0.874) < 0.5 * build::densityOf(build::totalMass(benzene->atoms), 8000.0),
            QString("%1: density %2 within half a molecule of 0.874").arg(where).arg(rho, 0, 'f', 3));
        bool inside = true;
        for (int copy = 0; copy < r.placed; ++copy) {
            QVector3D centre;
            for (int k = 0; k < benzene->atoms.size(); ++k)
                centre += r.atoms[copy * benzene->atoms.size() + k].position;
            centre /= float(benzene->atoms.size());
            if (periodic) {
                inside = inside && build::insideContainer(c, centre);
            } else {
                for (int k = 0; k < benzene->atoms.size(); ++k) {
                    const QVector3D p = r.atoms[copy * benzene->atoms.size() + k].position;
                    for (int a = 0; a < 3; ++a)
                        inside = inside && p[a] >= c.min[a] + c.margin - 0.02f && p[a] <= c.max[a] - c.margin + 0.02f;
                }
            }
        }
        check(inside, periodic ? QString("periodic box: every copy's centre lies in the box")
                               : QString("walled box: every atom keeps the margin (0.02 tolerance)"));
        // The copies stay rigid: the first copy's C-C bond is the template's.
        const float templateBond = (benzene->atoms[0].position - benzene->atoms[1].position).length();
        const float placedBond = (r.atoms[0].position - r.atoms[1].position).length();
        check(std::fabs(templateBond - placedBond) < 1e-3, QString("%1: copies keep the template geometry").arg(where));
        const build::FillResult again = build::fillContainer({ { benzene, n } }, c, {}, {}, options);
        bool same = again.atoms.size() == r.atoms.size();
        for (int i = 0; same && i < r.atoms.size(); ++i)
            same = (again.atoms[i].position - r.atoms[i].position).length() < 1e-5f;
        check(same, QString("%1: the same seed repeats the relaxed packing").arg(where));
    }

    // --- Adding to a full box: neighbours give way, the solute does not ----
    {
        // Cyclohexane (the largest molecule, 18 atoms) in water at liquid density.
        QVector<MoleculeViewer::Atom> scene = cyclohexane->atoms;
        QVector<MoleculeViewer::Bond> sceneBonds = cyclohexane->bonds;
        build::FillOptions options;
        options.seed = 5;
        const double solute = build::totalMass(scene);
        const int n = build::copiesForDensity(0.997, 8000.0, solute, waterMass);
        const build::FillResult box = build::fillContainer({ { water, n } }, cube, scene, sceneBonds, options);
        check(box.placed == n, QString("cyclohexane in water: all %1 waters placed (got %2)").arg(n).arg(box.placed));
        const int base = scene.size();
        scene += box.atoms;
        for (const MoleculeViewer::Bond& b : box.bonds)
            sceneBonds.append({ b.atom1 + base, b.atom2 + base, b.bondOrder });

        options.seed = 6;
        const build::FillResult more = build::fillContainer({ { water, 3 } }, cube, scene, sceneBonds, options);
        check(more.placed == 3, QString("three more waters fit into the full box (got %1)").arg(more.placed));
        check(more.movedExisting > 0, QString("%1 waters already there made room").arg(more.movedExisting));
        check(more.existingPositions.size() == scene.size(), "the moved scene is returned atom for atom");
        bool soluteStill = true;
        for (int i = 0; i < cyclohexane->atoms.size() && more.existingPositions.size() == scene.size(); ++i)
            soluteStill = soluteStill && (more.existingPositions[i] - scene[i].position).length() < 1e-5f;
        check(soluteStill, "the largest molecule (the solute) does not move");
        // Existing molecules never come closer than min(d, where they started).
        float worst = 0.0f;
        const auto moleculeOf = [&](int i) { return i < base ? -1 : (i - base) / 3; };
        for (int i = 0; i < scene.size() && more.existingPositions.size() == scene.size(); ++i)
            for (int j = i + 1; j < scene.size(); ++j) {
                if (moleculeOf(i) == moleculeOf(j))
                    continue;
                const float r0 = (scene[i].position - scene[j].position).length();
                const float r1 = (more.existingPositions[i] - more.existingPositions[j]).length();
                worst = std::max(worst, std::min(2.2f, r0) - r1);
            }
        check(worst <= 0.011f, QString("existing molecules keep min(2.2 A, their start distance), "
                                       "worst shortfall %1 A").arg(worst, 0, 'f', 4));
    }

    // --- Mixed species through the relaxation ------------------------------
    // Benzene fails random insertion in a crowded box while later N2 copies still
    // fit, so the two stages append in different orders; every copy must come out
    // as its own template, element for element and distance for distance.
    {
        build::Container tight = cube;
        tight.min = QVector3D(-7, -7, -7);
        tight.max = QVector3D(7, 7, 7);
        build::FillOptions options;
        options.seed = 17;
        options.maxAttemptsPerCopy = 50;
        const build::FillResult r = build::fillContainer({ { benzene, 18 }, { n2, 10 } }, tight, {}, {}, options);
        check(r.relaxedCopies > 0, QString("mixed fill: the relaxation placed %1 copies").arg(r.relaxedCopies));
        bool intact = true;
        int at = 0;
        for (int copy = 0; copy < r.placed && intact; ++copy) {
            const build::Fragment* f = (at < r.atoms.size() && r.atoms[at].element == QLatin1String("C")) ? benzene : n2;
            for (int i = 0; i < f->atoms.size() && intact; ++i) {
                intact = r.atoms[at + i].element == f->atoms[i].element;
                for (int j = i + 1; j < f->atoms.size() && intact; ++j) {
                    const float want = (f->atoms[i].position - f->atoms[j].position).length();
                    const float got = (r.atoms[at + i].position - r.atoms[at + j].position).length();
                    intact = std::fabs(want - got) < 1e-3f;
                }
            }
            at += f->atoms.size();
        }
        check(intact && at == r.atoms.size(), "mixed fill: every copy keeps its own template geometry");
    }

    // --- Guards ---------------------------------------------------------------
    {
        build::Container flat = cube;
        flat.max.setZ(flat.min.z());
        flat.periodic = true;
        check(!build::containerUsable(flat), "a box without extent is not usable");
        const build::FillResult r = build::fillContainer({ { water, 5 } }, flat, {}, {}, build::FillOptions());
        check(r.placed == 0 && r.atoms.isEmpty(), "and a fill into it places nothing");
        const QVector<MoleculeViewer::Bond> b = build::templateBonds(water->atoms);
        check(b.size() == 2, QString("templateBonds finds water's two O-H bonds (got %1)").arg(b.size()));
    }

    // --- Solvent library -----------------------------------------------------
    {
        const auto formula = [](const build::Fragment* f) {
            QMap<QString, int> n;
            for (const MoleculeViewer::Atom& a : f->atoms)
                ++n[a.element];
            QString out;
            for (auto it = n.cbegin(); it != n.cend(); ++it)
                out += it.key() + (it.value() > 1 ? QString::number(it.value()) : QString());
            return out;
        };
        const QVector<QPair<QString, QString>> expected = {
            { "Water", "H2O" }, { "Benzene", "C6H6" }, { "Cyclohexane (chair)", "C6H12" },
            { "Methanol", "CH4O" }, { "Ethanol", "C2H6O" }, { "Acetonitrile", "C2H3N" },
            { "Acetone", "C3H6O" }, { "DMSO", "C2H6OS" }, { "Chloroform", "CCl3H" },
            { "Dichloromethane", "CCl2H2" }, { "THF", "C4H8O" }, { "Toluene", "C7H8" } };
        for (const auto& entry : expected) {
            const build::Fragment* f = byName(entry.first);
            if (!f) {
                check(false, QString("library provides %1").arg(entry.first));
                continue;
            }
            // Symbols in alphabetical order (QMap), not Hill order.
            const QString got = formula(f);
            const QString want = entry.second;
            check(got == want && f->liquidDensity > 0.0,
                QString("%1: %2 with a liquid density (got %3, %4 g/cm^3)")
                    .arg(entry.first, want, got).arg(f->liquidDensity, 0, 'f', 3));
            // No two non-bonded atoms closer than 1.4 A: the skeleton and its
            // generated hydrogens do not collide.
            float closest = 1e9f;
            for (int i = 0; i < f->atoms.size(); ++i)
                for (int j = i + 1; j < f->atoms.size(); ++j) {
                    bool bonded = false;
                    for (const MoleculeViewer::Bond& b : f->bonds)
                        bonded = bonded || (b.atom1 == i && b.atom2 == j) || (b.atom1 == j && b.atom2 == i);
                    if (!bonded)
                        closest = std::min(closest, (f->atoms[i].position - f->atoms[j].position).length());
                }
            check(closest >= 1.4f, QString("%1: closest non-bonded pair %2 A >= 1.4 A").arg(entry.first).arg(closest, 0, 'f', 2));
        }
    }

    std::printf("%s (%d failed)\n", g_failed == 0 ? "PASS" : "FAIL", g_failed);
    return g_failed == 0 ? 0 : 1;
}
