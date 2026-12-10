// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated (Dec 2026) - click-based holding: bond hit testing on screen and the hold toggles.
//
// Pure functions, no scene and no curcuma: SceneController projects the bonds with its replicated camera
// projection (projectToScreen) and hands the 2D segments here; MainWindow toggles the held atoms/bonds of
// the SimulationConfig with the toggles below. Tested by test_holdpick.
#pragma once

#include <QPair>
#include <QPointF>
#include <QVector>
#include <algorithm>
#include <cmath>

namespace holdpick {

/// Distance in pixels from @p p to the segment a-b; @p t (optional) gets the parameter of the closest
/// point, 0 at a and 1 at b. A segment of zero length is the point a.
inline double distanceToSegment(const QPointF& p, const QPointF& a, const QPointF& b, double* t = nullptr)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    double s = 0.0;
    if (len2 > 0.0)
        s = std::clamp(((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2, 0.0, 1.0);
    if (t)
        *t = s;
    const QPointF c = a + s * ab;
    return std::hypot(p.x() - c.x(), p.y() - c.y());
}

/// One bond projected to the screen: end points in pixels, mean depth (distance from the camera, smaller =
/// in front) and the atom pair.
struct ScreenBond {
    QPointF a, b;
    double depth = 0.0;
    int atom1 = -1, atom2 = -1;
};

/// Index of the bond under @p p: the one within @p maxPx pixels of the click, the nearest on screen, and
/// among those within 1 px of the nearest the one in front. Clicks on the outer 15 % at either end are not
/// a bond hit (they belong to the atoms; the caller tries atoms first anyway). -1 when nothing is near.
inline int pickBond(const QVector<ScreenBond>& bonds, const QPointF& p, double maxPx)
{
    int best = -1;
    double bestDist = maxPx, bestDepth = 0.0;
    for (int k = 0; k < bonds.size(); ++k) {
        double t = 0.0;
        const double d = distanceToSegment(p, bonds[k].a, bonds[k].b, &t);
        if (d > maxPx || t < 0.15 || t > 0.85)
            continue;
        const bool clearlyNearer = d < bestDist - 1.0;
        const bool sameAndInFront = std::abs(d - bestDist) <= 1.0 && bonds[k].depth < bestDepth;
        if (best < 0 || clearlyNearer || sameAndInFront) {
            best = k;
            bestDist = std::min(d, bestDist);
            bestDepth = bonds[k].depth;
        }
    }
    return best;
}

/// Toggle @p atom in the held list (zero-based); returns true when it is held afterwards.
inline bool toggleAtom(QVector<int>& held, int atom)
{
    if (held.removeAll(atom) > 0)
        return false;
    held.append(atom);
    std::sort(held.begin(), held.end());
    return true;
}

/// Toggle the pair (@p i, @p j) in the held bond list (stored larger index first, as curcuma does); returns
/// true when it is held afterwards. i == j or a negative index does nothing and returns false.
inline bool toggleBond(QVector<QPair<int, int>>& pairs, int i, int j)
{
    if (i == j || i < 0 || j < 0)
        return false;
    const QPair<int, int> q(std::max(i, j), std::min(i, j));
    for (int k = 0; k < pairs.size(); ++k) {
        if ((pairs[k].first == q.first && pairs[k].second == q.second)
            || (pairs[k].first == q.second && pairs[k].second == q.first)) {
            pairs.remove(k);
            return false;
        }
    }
    pairs.append(q);
    return true;
}

} // namespace holdpick
