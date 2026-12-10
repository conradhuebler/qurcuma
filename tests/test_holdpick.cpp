// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated (Dec 2026) - bond hit testing on projected segments and the hold toggles (src/holdpick.h).
#include "holdpick.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what)
{
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}

int main()
{
    using holdpick::ScreenBond;
    // distance to a segment
    check(std::abs(holdpick::distanceToSegment({ 5, 3 }, { 0, 0 }, { 10, 0 }) - 3.0) < 1e-12, "perpendicular distance 3 px");
    check(std::abs(holdpick::distanceToSegment({ -4, 3 }, { 0, 0 }, { 10, 0 }) - 5.0) < 1e-12, "beyond end a: distance to a (5 px)");
    check(std::abs(holdpick::distanceToSegment({ 2, 2 }, { 1, 1 }, { 1, 1 }) - std::sqrt(2.0)) < 1e-12, "zero-length segment");
    double t = -1;
    holdpick::distanceToSegment({ 7.5, 1 }, { 0, 0 }, { 10, 0 }, &t);
    check(std::abs(t - 0.75) < 1e-12, "parameter of the closest point");

    // picking among bonds
    QVector<ScreenBond> bonds;
    bonds.append({ { 0, 0 }, { 100, 0 }, 10.0, 0, 1 });    // horizontal
    bonds.append({ { 50, -50 }, { 50, 50 }, 12.0, 2, 3 }); // vertical, crosses at (50,0), further back
    bonds.append({ { 0, 40 }, { 100, 40 }, 10.0, 4, 5 });
    check(holdpick::pickBond(bonds, { 30, 4 }, 6) == 0, "near the horizontal bond");
    check(holdpick::pickBond(bonds, { 30, 20 }, 6) == -1, "between bonds, nothing within 6 px");
    check(holdpick::pickBond(bonds, { 50, 0.2 }, 6) == 0, "at a crossing the bond in front wins");
    bonds[1].depth = 8.0;
    check(holdpick::pickBond(bonds, { 50, 0.2 }, 6) == 1, "... and the other one when it is in front");
    check(holdpick::pickBond(bonds, { 52, -20 }, 6) == 1, "clearly nearer the vertical bond");
    check(holdpick::pickBond(bonds, { 5, 0 }, 6) == -1, "the outer 15 % of a bond belong to the atom");
    check(holdpick::pickBond(bonds, { 30, 37 }, 6) == 2, "the third bond");
    check(holdpick::pickBond({}, { 0, 0 }, 6) == -1, "no bonds");

    // toggles
    QVector<int> held = { 4, 1 };
    check(holdpick::toggleAtom(held, 7) && held == QVector<int>({ 1, 4, 7 }), "atom added, list sorted");
    check(!holdpick::toggleAtom(held, 4) && held == QVector<int>({ 1, 7 }), "held atom released");
    QVector<QPair<int, int>> pairs = { { 10, 7 } };
    check(!holdpick::toggleBond(pairs, 7, 10) && pairs.isEmpty(), "bond released in either order");
    check(holdpick::toggleBond(pairs, 2, 5) && pairs == QVector<QPair<int, int>>({ { 5, 2 } }), "bond added, larger index first");
    check(!holdpick::toggleBond(pairs, 3, 3) && pairs.size() == 1, "an atom with itself is no bond");

    std::printf("%s\n", failures == 0 ? "ALL PASSED" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
