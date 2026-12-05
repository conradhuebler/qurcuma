// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// scenefiller — pack N copies of builder fragments into a container (sphere or
// box) at random positions and orientations, keeping a minimum distance to
// everything already there. Used to set up gas-phase reaction scenes (N2 + H2
// for ammonia synthesis, a mixture of small molecules for prebiotic chemistry)
// and liquid boxes at a target density.
//
// Two stages. Random sequential insertion places what it can; that is all a
// gas-phase fill needs, and it cannot reach liquid density for anything much
// larger than water. With FillOptions::relax the copies it could not place are
// set down anyway and a rigid-body relaxation pushes everything apart until the
// minimum distance holds (the overlap objective of Packmol: Martinez et al.,
// J. Comput. Chem. 30, 2157 (2009)).
//
// Free functions over plain data, no Qt widgets, so the packing is testable
// without a GUI (test_scenefiller). Claude Generated 2026.
#pragma once

#include "fragmentlibrary.h"
#include "view.h"

#include <QQuaternion>
#include <QRandomGenerator>
#include <QVector>
#include <QVector3D>

namespace build {

/** @brief One entry of a fill request: how many copies of which fragment. */
struct FillRequest {
    const Fragment* fragment = nullptr;
    int count = 0;
};

/** @brief The volume the copies are packed into. Coordinates are the viewer's
 *  intrinsic frame, which is also curcuma's wall frame: a spherical wall is
 *  measured from the origin. */
struct Container {
    enum Kind { Sphere,
        Box };
    Kind kind = Sphere;
    float radius = 6.0f;                        // Sphere: radius in Angstrom
    QVector3D min { -6, -6, -6 }, max { 6, 6, 6 }; // Box: bounds in Angstrom
    /// Every atom stays this far inside the boundary, so a molecule does not start
    /// out already pressed against the wall potential. Not used by a periodic box.
    float margin = 0.6f;
    /// Box only: pack for periodic boundaries, as for curcuma's pbc wall. A copy's
    /// centre lies in the box, its atoms may reach over a face, and distances are
    /// taken to the nearest periodic image, so a face is no wall and the packing
    /// continues across it.
    bool periodic = false;
};

/** @brief How to pack. The defaults of minDistance, maxAttemptsPerCopy and seed
 *  are those of the plain fillContainer() overload. */
struct FillOptions {
    float minDistance = 2.2f;      ///< closest approach between atoms of different molecules [A]
    int maxAttemptsPerCopy = 2000; ///< random insertion tries before a copy is left to the relaxation
    quint32 seed = 0;              ///< 0 draws from the global generator
    /// Copies that random insertion could not place are set down at the least crowded
    /// of a few trial positions and the scene is relaxed until the minimum distance
    /// holds. Off: those copies are skipped (placed < requested).
    bool relax = true;
    /// During the relaxation, molecules already in the scene may give way as rigid
    /// bodies. The largest one (the solute) never moves, and two existing molecules
    /// never come closer than they already were.
    bool moveExisting = true;
    int maxRelaxSteps = 5000;
};

/** @brief Outcome of a fill. @c placed may fall short of @c requested when the
 *  container is too small for the requested number of copies. */
struct FillResult {
    QVector<MoleculeViewer::Atom> atoms;
    QVector<MoleculeViewer::Bond> bonds;
    int placed = 0;
    int requested = 0;
    /// New positions of the atoms that were already in the scene, in their order,
    /// when the relaxation moved any of them; empty when none moved.
    QVector<QVector3D> existingPositions;
    int movedExisting = 0;        ///< existing molecules that gave way
    int relaxedCopies = 0;        ///< placed copies that random insertion could not place
    /// Smallest distance between a new atom and an atom of another molecule [A]; 0
    /// when nothing was placed or no other atom lies within twice the minimum distance.
    float closestContact = 0.0f;
};

/// Most copies one fill packs (dialog and fill_container alike).
constexpr int kMaxFillCopies = 5000;

/** @brief True when @p p lies inside the container, keeping @c margin clear. A
 *  periodic box has no margin. */
bool insideContainer(const Container& c, const QVector3D& p);

/** @brief Uniformly distributed random rotation (Shoemake's method). */
QQuaternion randomRotation(QRandomGenerator& rng);

/** @brief Uniformly distributed random point inside the container (rejection
 *  sampling in the bounding box; the margin is already respected). */
QVector3D randomPointIn(const Container& c, QRandomGenerator& rng);

/** @brief Bonds of a molecule read without any (xyz): pairs closer than 1.25 x the
 *  sum of covalent radii, the viewer's criterion at load. A fill hands complete
 *  bond lists to the viewer, which would otherwise detect bonds across copies. */
QVector<MoleculeViewer::Bond> templateBonds(const QVector<MoleculeViewer::Atom>& atoms);

/**
 * @brief Pack the requested fragment copies into the container.
 *
 * Each copy is randomly rotated about its centroid and placed at a random point.
 * A copy is rejected and retried when any of its atoms would leave the container
 * or come closer than @p minDistance to an atom already present (either from
 * @p existing or from a copy placed earlier in this call). After
 * @p maxAttemptsPerCopy failures that copy is skipped, so a container that is
 * too small yields @c placed < @c requested rather than looping forever.
 *
 * Fragment bonds are carried over with re-indexed atom numbers, so bond orders
 * (N2 triple, O2 double) survive into the scene.
 *
 * @param seed 0 draws from the global generator; any other value makes the
 *        packing reproducible.
 */
FillResult fillContainer(const QVector<FillRequest>& requests,
    const Container& container,
    const QVector<MoleculeViewer::Atom>& existing = {},
    float minDistance = 2.2f,
    int maxAttemptsPerCopy = 2000,
    quint32 seed = 0);

/**
 * @brief Pack with the options above: random insertion first (the same draws as
 * the plain overload, so a fill that fits gives the same result for the same
 * seed), then, with @c relax, the relaxation for what did not fit.
 *
 * @param existingBonds bonds of @p existing; they define the molecules that may
 *        give way. Without them every existing atom stays where it is.
 */
FillResult fillContainer(const QVector<FillRequest>& requests,
    const Container& container,
    const QVector<MoleculeViewer::Atom>& existing,
    const QVector<MoleculeViewer::Bond>& existingBonds,
    const FillOptions& options);

/** @brief True when the container has room: a positive radius or extent beyond the
 *  margin. A fill into anything else places nothing. */
bool containerUsable(const Container& c);

// --- Density ----------------------------------------------------------------
// Density here is the whole content of the container over its volume, the number
// curcuma's MD reports (Molecule::Density over SimpleMD::containerVolume).

/** @brief Atomic mass [g/mol] from curcuma's table; 1.0 for an unknown symbol
 *  (a coarse-grained bead), the rule Molecule::Density uses. */
double atomicMass(const QString& element);

/** @brief Summed atomic masses [g/mol]. */
double totalMass(const QVector<MoleculeViewer::Atom>& atoms);

/** @brief Nominal volume of the container [A^3]: the wall, margin not deducted. */
double containerVolume(const Container& c);

/** @brief Density [g/cm^3] of @p mass [g/mol] in @p volume [A^3]; 0 for no volume. */
double densityOf(double mass, double volume);

/** @brief Copies of mass @p copyMass that bring @p massPresent in @p volume to
 *  @p targetDensity, rounded to the nearest whole copy; 0 when the content is
 *  already at or above the target. */
int copiesForDensity(double targetDensity, double volume, double massPresent, double copyMass);

/** @brief Edge [A] of the cube in which @p mass [g/mol] has @p targetDensity. */
double cubeEdgeForDensity(double targetDensity, double mass);

} // namespace build
