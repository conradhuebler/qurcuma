// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated 2026 — see scenefiller.h.

#include "scenefiller.h"

#include "elementdata.h"
#include "src/core/elements.h"  // curcuma Z-indexed tables (header-only)

#include <Eigen/Dense>
#include <Eigen/Geometry>

#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace build {

namespace {

using Vec = Eigen::Vector3d;

// 1 amu/A^3 in g/cm^3; the constant of curcuma's Molecule::Density.
constexpr double kAmuPerCubicAngstromToGramPerCubicCentimetre = 1.66053906660;

Vec toVec(const QVector3D& p) { return Vec(p.x(), p.y(), p.z()); }
QVector3D toQ(const Vec& v) { return QVector3D(float(v.x()), float(v.y()), float(v.z())); }

// Differences between positions: plain, or to the nearest periodic image.
struct Metric {
    bool periodic = false;
    Vec length = Vec::Zero();

    Vec delta(const Vec& a, const Vec& b) const
    {
        Vec d = a - b;
        if (periodic) {
            for (int k = 0; k < 3; ++k)
                d[k] -= length[k] * std::round(d[k] / length[k]);
        }
        return d;
    }
};

// Uniform cell grid for "who is within `cell` of p". A non-periodic grid spans a
// bounding box; points outside it are clamped into the border cells, and since the
// clamping is monotone, two points closer than `cell` still land in the same or in
// adjacent cells. A periodic grid wraps; an axis too short for three cells
// collapses to one, so no cell is visited twice.
class CellGrid {
public:
    void reset(const Vec& lo, const Vec& hi, double cell, bool periodic)
    {
        m_lo = lo;
        m_periodic = periodic;
        std::size_t total = 1;
        for (int k = 0; k < 3; ++k) {
            const double span = std::max(hi[k] - lo[k], 1e-6);
            int n = int(std::floor(span / cell));
            n = std::clamp(n, 1, 128);
            if (periodic && n < 3)
                n = 1;
            m_n[k] = n;
            m_width[k] = span / n;  // >= cell by construction
            total *= std::size_t(n);
        }
        // Keep the cells' storage when the shape repeats (every relaxation step).
        if (m_cells.size() == total) {
            for (std::vector<int>& cellEntries : m_cells)
                cellEntries.clear();
        } else {
            m_cells.assign(total, {});
        }
    }

    void insert(int id, const Vec& p) { m_cells[flat(coords(p))].push_back(id); }

    // Calls f(id) for every entry in the 27 cells around p; f returns true to stop.
    template <typename F>
    bool forNeighbours(const Vec& p, F&& f) const
    {
        const std::array<int, 3> c = coords(p);
        std::array<int, 3> lo, hi;
        for (int k = 0; k < 3; ++k) {
            if (m_n[k] == 1) {
                lo[k] = hi[k] = 0;
            } else if (m_periodic) {
                lo[k] = c[k] - 1;
                hi[k] = c[k] + 1;
            } else {
                lo[k] = std::max(c[k] - 1, 0);
                hi[k] = std::min(c[k] + 1, m_n[k] - 1);
            }
        }
        for (int x = lo[0]; x <= hi[0]; ++x)
            for (int y = lo[1]; y <= hi[1]; ++y)
                for (int z = lo[2]; z <= hi[2]; ++z)
                    for (int id : m_cells[flat({ wrap(x, 0), wrap(y, 1), wrap(z, 2) })])
                        if (f(id))
                            return true;
        return false;
    }

private:
    int wrap(int i, int axis) const
    {
        const int n = m_n[axis];
        return ((i % n) + n) % n;
    }
    std::array<int, 3> coords(const Vec& p) const
    {
        std::array<int, 3> c;
        for (int k = 0; k < 3; ++k) {
            const int i = int(std::floor((p[k] - m_lo[k]) / m_width[k]));
            c[k] = m_periodic ? wrap(i, k) : std::clamp(i, 0, m_n[k] - 1);
        }
        return c;
    }
    std::size_t flat(const std::array<int, 3>& c) const
    {
        return (std::size_t(c[0]) * m_n[1] + c[1]) * m_n[2] + c[2];
    }

    Vec m_lo = Vec::Zero();
    Vec m_width = Vec::Ones();
    std::array<int, 3> m_n { 1, 1, 1 };
    bool m_periodic = false;
    std::vector<std::vector<int>> m_cells;
};

// How far an atom sits outside the allowed region, per axis for a box (component
// k is the excess along axis k) and radially for a sphere (component 0). A
// periodic box has no such region.
Vec wallExcess(const Container& c, const Vec& p)
{
    Vec e = Vec::Zero();
    if (c.kind == Container::Sphere) {
        e[0] = std::max(0.0, p.norm() - (double(c.radius) - c.margin));
    } else if (!c.periodic) {
        for (int k = 0; k < 3; ++k) {
            const double lo = double(c.min[k]) + c.margin;
            const double hi = double(c.max[k]) - c.margin;
            e[k] = std::max(0.0, lo - p[k]) + std::max(0.0, p[k] - hi);
        }
    }
    return e;
}

// Gradient of the excess components with respect to the position, one row per
// component, applied as sum_k w_k * d(e_k)/dp.
Vec wallExcessGradient(const Container& c, const Vec& p, const Vec& weights)
{
    Vec g = Vec::Zero();
    if (c.kind == Container::Sphere) {
        const double r = p.norm();
        if (r > 1e-12)
            g = weights[0] * p / r;
    } else if (!c.periodic) {
        for (int k = 0; k < 3; ++k) {
            const double lo = double(c.min[k]) + c.margin;
            const double hi = double(c.max[k]) - c.margin;
            if (p[k] < lo)
                g[k] = -weights[k];
            else if (p[k] > hi)
                g[k] = weights[k];
        }
    }
    return g;
}

// One rigid molecule of the relaxation: atom positions = centre + R * local.
struct Body {
    std::vector<int> atoms;  // indices into the scene arrays
    std::vector<Vec> local;
    Vec centre = Vec::Zero();
    Eigen::Quaterniond orientation = Eigen::Quaterniond::Identity();
    double radiusSq = 1.0;   // mean squared |local|, scales the rotation step
    bool isNew = false;
    int copy = -1;           // index into the copy list for new bodies
};

// The scene the relaxation works on: every atom (existing first, then the copies),
// which body moves it (-1 = held in place), and the reference data for the rule
// that existing molecules do not come closer to each other or push further out of
// the wall than they started.
struct Scene {
    std::vector<Vec> pos;
    std::vector<Vec> pos0;        // start positions, for the existing-pair threshold
    std::vector<int> owner;       // body index, -1 = fixed
    std::vector<char> isNew;
    std::vector<Vec> excess0;     // wall excess at the start (0 for new atoms)
    std::vector<Body> bodies;
};

struct Evaluation {
    double value = 0.0;
    double maxViolation = 0.0;    // largest shortfall below a threshold [A]
};

class Relaxation {
public:
    Relaxation(Scene& scene, const Container& container, double minDistance)
        : m_scene(scene)
        , m_container(container)
        , m_d(minDistance)
    {
        m_metric.periodic = container.kind == Container::Box && container.periodic;
        if (m_metric.periodic)
            m_metric.length = toVec(container.max) - toVec(container.min);
        // The wall term is weighted so that a small excess costs what an overlap of
        // the same depth costs: (d^2 - r^2)^2 ~ (2 d delta)^2 = 4 d^2 delta^2.
        m_wallWeight = 4.0 * m_d * m_d;
    }

    // Distance two atoms of different molecules must keep. New atoms keep d to
    // everything; two existing atoms keep d or, when they already started closer
    // (a hydrogen bond in an equilibrated liquid), their starting distance.
    double threshold(int a, int b) const
    {
        if (m_scene.isNew[a] || m_scene.isNew[b])
            return m_d;
        const double r0 = m_metric.delta(m_scene.pos0[a], m_scene.pos0[b]).norm();
        return std::min(m_d, r0);
    }

    // Packmol's objective: sum over close pairs of (t^2 - r^2)^2, plus the wall term
    // for movable atoms. Gradients per atom when @p grad is given.
    Evaluation evaluate(const std::vector<Vec>& pos, std::vector<Vec>* grad)
    {
        Evaluation ev;
        rebuildGrid(pos);
        if (grad)
            grad->assign(pos.size(), Vec::Zero());
        const std::vector<int>& owner = m_scene.owner;
        for (int a = 0; a < int(pos.size()); ++a) {
            if (owner[a] < 0)
                continue;
            m_grid.forNeighbours(pos[a], [&](int b) {
                if (b == a || owner[b] == owner[a] || (owner[b] >= 0 && b < a))
                    return false;
                const double t = threshold(a, b);
                const Vec delta = m_metric.delta(pos[a], pos[b]);
                const double r2 = delta.squaredNorm();
                if (r2 >= t * t)
                    return false;
                const double h = t * t - r2;
                ev.value += h * h;
                ev.maxViolation = std::max(ev.maxViolation, t - std::sqrt(r2));
                if (grad) {
                    const Vec g = -4.0 * h * delta;
                    (*grad)[a] += g;
                    if (owner[b] >= 0)
                        (*grad)[b] -= g;
                }
                return false;
            });
            const Vec over = (wallExcess(m_container, pos[a]) - m_scene.excess0[a]).cwiseMax(0.0);
            if (over.squaredNorm() > 0.0) {
                ev.value += m_wallWeight * over.squaredNorm();
                ev.maxViolation = std::max(ev.maxViolation, over.maxCoeff());
                if (grad)
                    (*grad)[a] += wallExcessGradient(m_container, pos[a], 2.0 * m_wallWeight * over);
            }
        }
        return ev;
    }

    // Steepest descent over the rigid-body coordinates (centre, rotation vector)
    // with a global step that grows after a successful step and halves after a
    // failed one; each body's step is capped so no atom moves more than 0.3 A.
    // Returns the number of steps taken.
    int run(int maxSteps, double tolerance)
    {
        std::vector<Vec> grad;
        Evaluation current = evaluate(m_scene.pos, &grad);
        double alpha = 0.0;
        int step = 0;
        std::vector<Body> trial;
        std::vector<Vec> trialPos;
        std::vector<Vec> trialGrad;
        for (; step < maxSteps && current.maxViolation > tolerance; ++step) {
            // Body forces and torques.
            std::vector<Vec> force(m_scene.bodies.size(), Vec::Zero());
            std::vector<Vec> torque(m_scene.bodies.size(), Vec::Zero());
            double largest = 0.0;
            for (std::size_t i = 0; i < m_scene.bodies.size(); ++i) {
                const Body& body = m_scene.bodies[i];
                for (std::size_t j = 0; j < body.atoms.size(); ++j) {
                    const Vec& g = grad[body.atoms[j]];
                    force[i] += g;
                    torque[i] += (body.orientation * body.local[j]).cross(g);
                }
                largest = std::max(largest, force[i].norm());
            }
            if (largest <= 0.0)
                break;
            if (alpha <= 0.0)
                alpha = 0.1 / largest;  // first step moves the most pushed body ~0.1 A

            bool accepted = false;
            for (int attempt = 0; attempt < 40 && !accepted; ++attempt) {
                trial = m_scene.bodies;
                for (std::size_t i = 0; i < trial.size(); ++i) {
                    Body& body = trial[i];
                    Vec shift = -alpha * force[i];
                    if (shift.norm() > kMaxShift)
                        shift *= kMaxShift / shift.norm();
                    Vec turn = -(alpha / body.radiusSq) * torque[i];
                    const double maxTurn = kMaxShift / std::sqrt(body.radiusSq);
                    if (turn.norm() > maxTurn)
                        turn *= maxTurn / turn.norm();
                    body.centre += shift;
                    const double angle = turn.norm();
                    if (angle > 1e-12) {
                        body.orientation = (Eigen::Quaterniond(Eigen::AngleAxisd(angle, turn / angle))
                            * body.orientation).normalized();
                    }
                    wrapCentre(body);
                }
                trialPos = m_scene.pos;
                for (const Body& body : trial)
                    place(body, trialPos);
                const Evaluation next = evaluate(trialPos, &trialGrad);
                if (next.value < current.value) {
                    m_scene.bodies.swap(trial);
                    m_scene.pos.swap(trialPos);
                    grad.swap(trialGrad);
                    current = next;
                    alpha *= 1.2;
                    accepted = true;
                } else {
                    alpha *= 0.5;
                }
            }
            if (!accepted)
                break;  // no descent left at any step size: a local minimum
        }
        m_finalViolation = current.maxViolation;
        return step;
    }

    double finalViolation() const { return m_finalViolation; }

    // Positions of a body's atoms from its centre and orientation.
    static void place(const Body& body, std::vector<Vec>& pos)
    {
        for (std::size_t j = 0; j < body.atoms.size(); ++j)
            pos[body.atoms[j]] = body.centre + body.orientation * body.local[j];
    }

    // A periodic box keeps every centre inside it; the atoms follow, and the
    // minimum image makes the jump invisible to the objective.
    void wrapCentre(Body& body) const
    {
        // Only copies: a molecule that was already there and gives way a little
        // must not jump by a box length because its centre started outside.
        if (!m_metric.periodic || !body.isNew)
            return;
        for (int k = 0; k < 3; ++k) {
            const double lo = m_container.min[k];
            const double length = m_metric.length[k];
            body.centre[k] = lo + (body.centre[k] - lo) - length * std::floor((body.centre[k] - lo) / length);
        }
    }

    const Metric& metric() const { return m_metric; }
    CellGrid& grid() { return m_grid; }
    void rebuildGrid(const std::vector<Vec>& pos)
    {
        Vec lo, hi;
        bounds(pos, lo, hi);
        m_grid.reset(lo, hi, m_d, m_metric.periodic);
        for (int i = 0; i < int(pos.size()); ++i)
            m_grid.insert(i, pos[i]);
    }

private:
    void bounds(const std::vector<Vec>& pos, Vec& lo, Vec& hi) const
    {
        if (m_metric.periodic) {
            lo = toVec(m_container.min);
            hi = toVec(m_container.max);
            return;
        }
        lo = Vec::Constant(std::numeric_limits<double>::max());
        hi = Vec::Constant(std::numeric_limits<double>::lowest());
        for (const Vec& p : pos) {
            lo = lo.cwiseMin(p);
            hi = hi.cwiseMax(p);
        }
        if (pos.empty()) {
            lo = Vec::Zero();
            hi = Vec::Ones();
        }
    }

    static constexpr double kMaxShift = 0.3;
    Scene& m_scene;
    Container m_container;
    double m_d;
    double m_wallWeight = 1.0;
    Metric m_metric;
    CellGrid m_grid;
    double m_finalViolation = 0.0;
};

// Connected components of the bond graph; a lone atom is its own component.
std::vector<std::vector<int>> components(int count, const QVector<MoleculeViewer::Bond>& bonds)
{
    std::vector<int> parent(count);
    for (int i = 0; i < count; ++i)
        parent[i] = i;
    auto find = [&](int i) {
        while (parent[i] != i)
            i = parent[i] = parent[parent[i]];
        return i;
    };
    for (const MoleculeViewer::Bond& b : bonds) {
        if (b.atom1 < 0 || b.atom2 < 0 || b.atom1 >= count || b.atom2 >= count)
            continue;
        parent[find(b.atom1)] = find(b.atom2);
    }
    std::vector<int> label(count, -1);
    std::vector<std::vector<int>> out;
    for (int i = 0; i < count; ++i) {
        const int root = find(i);
        if (label[root] < 0) {
            label[root] = int(out.size());
            out.emplace_back();
        }
        out[label[root]].push_back(i);
    }
    return out;
}

} // namespace

bool insideContainer(const Container& c, const QVector3D& p)
{
    if (c.kind == Container::Sphere)
        return p.length() <= c.radius - c.margin;
    const float m = c.periodic ? 0.0f : c.margin;
    return p.x() >= c.min.x() + m && p.x() <= c.max.x() - m
        && p.y() >= c.min.y() + m && p.y() <= c.max.y() - m
        && p.z() >= c.min.z() + m && p.z() <= c.max.z() - m;
}

// Shoemake, "Uniform Random Rotations", Graphics Gems III (1992): three uniform
// deviates map to a quaternion drawn evenly over SO(3). Sampling Euler angles
// uniformly instead would clump orientations near the poles.
QQuaternion randomRotation(QRandomGenerator& rng)
{
    const double u1 = rng.generateDouble();
    const double u2 = rng.generateDouble();
    const double u3 = rng.generateDouble();
    const double s1 = std::sqrt(1.0 - u1), s2 = std::sqrt(u1);
    const double t1 = 2.0 * M_PI * u2, t2 = 2.0 * M_PI * u3;
    return QQuaternion(float(s2 * std::cos(t2)),   // w
        float(s1 * std::sin(t1)),                  // x
        float(s1 * std::cos(t1)),                  // y
        float(s2 * std::sin(t2)));                 // z
}

QVector3D randomPointIn(const Container& c, QRandomGenerator& rng)
{
    QVector3D lo, hi;
    if (c.kind == Container::Sphere) {
        lo = QVector3D(-c.radius, -c.radius, -c.radius);
        hi = QVector3D(c.radius, c.radius, c.radius);
    } else {
        lo = c.min;
        hi = c.max;
    }
    // Rejection sampling keeps the distribution uniform over the volume; for a
    // sphere it accepts ~52 % of draws, which is cheap enough here.
    for (int attempt = 0; attempt < 1000; ++attempt) {
        const QVector3D p(
            float(lo.x() + rng.generateDouble() * (hi.x() - lo.x())),
            float(lo.y() + rng.generateDouble() * (hi.y() - lo.y())),
            float(lo.z() + rng.generateDouble() * (hi.z() - lo.z())));
        if (insideContainer(c, p))
            return p;
    }
    return QVector3D(0, 0, 0);
}

FillResult fillContainer(const QVector<FillRequest>& requests,
    const Container& container,
    const QVector<MoleculeViewer::Atom>& existing,
    float minDistance,
    int maxAttemptsPerCopy,
    quint32 seed)
{
    FillOptions options;
    options.minDistance = minDistance;
    options.maxAttemptsPerCopy = maxAttemptsPerCopy;
    options.seed = seed;
    options.relax = false;
    options.moveExisting = false;
    return fillContainer(requests, container, existing, {}, options);
}

FillResult fillContainer(const QVector<FillRequest>& requests,
    const Container& container,
    const QVector<MoleculeViewer::Atom>& existing,
    const QVector<MoleculeViewer::Bond>& existingBonds,
    const FillOptions& options)
{
    FillResult result;
    QRandomGenerator local(options.seed);
    QRandomGenerator& rng = (options.seed == 0) ? *QRandomGenerator::global() : local;

    const double d = options.minDistance;
    const double minDistSq = d * d;
    const bool periodic = container.kind == Container::Box && container.periodic;

    // One entry per requested copy, in request order: the fragment, its template
    // offsets from the centroid, and where it ended up.
    struct Copy {
        const Fragment* fragment = nullptr;
        std::vector<Vec> local;
        std::vector<Vec> atoms;  // placed positions
        bool placed = false;
        bool viaRelax = false;   // set down by stage 2, not by random insertion
        int slot = -1;           // first index in `occupied`
    };
    std::vector<Copy> copies;
    for (const FillRequest& req : requests) {
        if (!req.fragment || req.count <= 0)
            continue;
        result.requested += req.count;
        // Centroid of the template, so the random rotation turns the fragment
        // about its own centre rather than swinging it around the origin. In float,
        // as the filler always computed it.
        QVector3D centroid;
        for (const MoleculeViewer::Atom& a : req.fragment->atoms)
            centroid += a.position;
        if (!req.fragment->atoms.isEmpty())
            centroid /= float(req.fragment->atoms.size());
        std::vector<Vec> offsets;
        for (const MoleculeViewer::Atom& a : req.fragment->atoms)
            offsets.push_back(toVec(a.position - centroid));
        for (int i = 0; i < req.count; ++i)
            copies.push_back({ req.fragment, offsets, {}, false, false, -1 });
    }
    if (!containerUsable(container))
        return result;

    // Occupied positions and a grid over them: everything already in the scene plus
    // what is placed here.
    Metric metric;
    metric.periodic = periodic;
    if (periodic)
        metric.length = toVec(container.max) - toVec(container.min);
    std::vector<Vec> occupied;
    occupied.reserve(existing.size() + 64);
    for (const MoleculeViewer::Atom& a : existing)
        occupied.push_back(toVec(a.position));

    Vec lo, hi;
    if (container.kind == Container::Sphere) {
        lo = Vec::Constant(-container.radius);
        hi = Vec::Constant(container.radius);
    } else {
        lo = toVec(container.min);
        hi = toVec(container.max);
    }
    if (!periodic) {
        for (const Vec& p : occupied) {
            lo = lo.cwiseMin(p);
            hi = hi.cwiseMax(p);
        }
    }
    CellGrid grid;
    grid.reset(lo, hi, d, periodic);
    for (int i = 0; i < int(occupied.size()); ++i)
        grid.insert(i, occupied[i]);

    const auto clashes = [&](const Vec& p) {
        return grid.forNeighbours(p, [&](int id) {
            return metric.delta(p, occupied[id]).squaredNorm() < minDistSq;
        });
    };

    // --- Stage 1: random sequential insertion ----------------------------------
    // The draws (rotation, then point) and the accept rule are those the filler
    // always used, so a fill that fits is unchanged for a given seed.
    for (Copy& copy : copies) {
        std::vector<Vec> candidate;
        for (int attempt = 0; attempt < options.maxAttemptsPerCopy && !copy.placed; ++attempt) {
            const QQuaternion rot = randomRotation(rng);
            const QVector3D centre = randomPointIn(container, rng);
            candidate.clear();
            bool ok = true;
            for (const Vec& offset : copy.local) {
                const QVector3D q = centre + rot.rotatedVector(toQ(offset));
                // A periodic box only needs the centre inside; atoms may reach over a face.
                if (!periodic && !insideContainer(container, q)) {
                    ok = false;
                    break;
                }
                const Vec p = toVec(q);
                if (clashes(p)) {
                    ok = false;
                    break;
                }
                candidate.push_back(p);
            }
            if (!ok)
                continue;
            copy.atoms = candidate;
            copy.placed = true;
            copy.slot = int(occupied.size());
            for (const Vec& p : candidate) {
                grid.insert(int(occupied.size()), p);
                occupied.push_back(p);
            }
        }
    }

    const bool needsRelax = options.relax
        && std::any_of(copies.begin(), copies.end(), [](const Copy& c) { return !c.placed; });

    if (needsRelax) {
        // --- Stage 2: set the rest down where it is least crowded ----------------
        // Best of a few random poses by overlap with what is there, so the
        // relaxation starts from as little overlap as a cheap search finds.
        constexpr int kTrials = 32;
        const double wallWeight = 4.0 * minDistSq;
        for (Copy& copy : copies) {
            if (copy.placed)
                continue;
            double best = std::numeric_limits<double>::max();
            std::vector<Vec> bestAtoms;
            for (int trial = 0; trial < kTrials; ++trial) {
                const QQuaternion rot = randomRotation(rng);
                const QVector3D centre = randomPointIn(container, rng);
                std::vector<Vec> atoms;
                double penalty = 0.0;
                for (const Vec& offset : copy.local) {
                    const Vec p = toVec(centre + rot.rotatedVector(toQ(offset)));
                    atoms.push_back(p);
                    grid.forNeighbours(p, [&](int id) {
                        const double r2 = metric.delta(p, occupied[id]).squaredNorm();
                        if (r2 < minDistSq)
                            penalty += (minDistSq - r2) * (minDistSq - r2);
                        return false;
                    });
                    penalty += wallWeight * wallExcess(container, p).squaredNorm();
                }
                if (penalty < best) {
                    best = penalty;
                    bestAtoms = atoms;
                }
            }
            copy.atoms = bestAtoms;
            copy.placed = true;
            copy.viaRelax = true;
            copy.slot = int(occupied.size());
            for (const Vec& p : copy.atoms) {
                grid.insert(int(occupied.size()), p);
                occupied.push_back(p);
            }
        }

        // --- Stage 3: rigid-body relaxation ---------------------------------------
        Scene scene;
        const int nExisting = existing.size();
        scene.pos = occupied;
        scene.pos0 = occupied;
        scene.owner.assign(occupied.size(), -1);
        scene.isNew.assign(occupied.size(), 0);
        scene.excess0.assign(occupied.size(), Vec::Zero());
        for (int i = nExisting; i < int(occupied.size()); ++i)
            scene.isNew[i] = 1;

        const auto addBody = [&](const std::vector<int>& atoms, bool isNew, int copyIndex) {
            Body body;
            body.atoms = atoms;
            body.isNew = isNew;
            body.copy = copyIndex;
            for (int a : atoms)
                body.centre += scene.pos[a];
            body.centre /= double(atoms.size());
            double sum = 0.0;
            for (int a : atoms) {
                body.local.push_back(scene.pos[a] - body.centre);
                sum += body.local.back().squaredNorm();
            }
            body.radiusSq = std::max(sum / double(atoms.size()), 0.25);
            const int index = int(scene.bodies.size());
            for (int a : atoms) {
                scene.owner[a] = index;
                if (!isNew)
                    scene.excess0[a] = wallExcess(container, scene.pos[a]);
            }
            scene.bodies.push_back(std::move(body));
        };

        // Existing molecules that may give way: every bonded component but the
        // largest. Without bonds there are no molecules to tell apart, so nothing
        // existing moves.
        if (options.moveExisting && nExisting > 1 && !existingBonds.isEmpty()) {
            std::vector<std::vector<int>> parts = components(nExisting, existingBonds);
            std::size_t largest = 0;
            for (std::size_t i = 1; i < parts.size(); ++i)
                if (parts[i].size() > parts[largest].size())
                    largest = i;
            for (std::size_t i = 0; i < parts.size(); ++i)
                if (i != largest)
                    addBody(parts[i], false, -1);
        }
        const int firstNewBody = int(scene.bodies.size());
        for (int c = 0; c < int(copies.size()); ++c) {
            // The copy's own slots: stage 1 and stage 2 appended in different order.
            std::vector<int> atoms;
            for (std::size_t j = 0; j < copies[c].atoms.size(); ++j)
                atoms.push_back(copies[c].slot + int(j));
            // The template offsets, not the placed ones: a copy stays exactly the
            // library geometry however often it is turned.
            addBody(atoms, true, c);
            Body& body = scene.bodies.back();
            Eigen::Matrix3d h = Eigen::Matrix3d::Zero();
            for (std::size_t j = 0; j < atoms.size(); ++j)
                h += copies[c].local[j] * body.local[j].transpose();
            // Rotation that maps the template onto the placed pose (Kabsch).
            Eigen::JacobiSVD<Eigen::Matrix3d> svd(h, Eigen::ComputeFullU | Eigen::ComputeFullV);
            Eigen::Matrix3d r = svd.matrixV() * svd.matrixU().transpose();
            if (r.determinant() < 0) {
                Eigen::Matrix3d v = svd.matrixV();
                v.col(2) *= -1.0;
                r = v * svd.matrixU().transpose();
            }
            body.local = copies[c].local;
            body.orientation = Eigen::Quaterniond(r).normalized();
        }

        Relaxation relaxation(scene, container, d);
        relaxation.run(options.maxRelaxSteps, 0.01);

        // Copies still short of the minimum distance by more than a tenth of an
        // Angstrom did not fit: drop them (the later of two new ones), as the plain
        // fill drops a copy it cannot place.
        std::vector<char> dropped(scene.bodies.size(), 0);
        relaxation.rebuildGrid(scene.pos);
        for (int a = 0; a < int(scene.pos.size()); ++a) {
            const int ownerA = scene.owner[a];
            if (ownerA < firstNewBody)
                continue;
            if (dropped[ownerA])
                continue;  // already out: it condemns no one else
            if ((wallExcess(container, scene.pos[a]).array() > 0.1).any()) {
                dropped[ownerA] = 1;
                continue;
            }
            relaxation.grid().forNeighbours(scene.pos[a], [&](int b) {
                const int ownerB = scene.owner[b];
                if (b == a || ownerB == ownerA)
                    return false;
                if (ownerB >= 0 && dropped[ownerB])
                    return false;
                const double t = relaxation.threshold(a, b);
                if (relaxation.metric().delta(scene.pos[a], scene.pos[b]).norm() < t - 0.1) {
                    const int victim = ownerB >= firstNewBody ? std::max(ownerA, ownerB) : ownerA;
                    dropped[victim] = 1;
                    return victim == ownerA;  // stop once this copy itself is out
                }
                return false;
            });
        }

        for (std::size_t i = 0; i < scene.bodies.size(); ++i) {
            const Body& body = scene.bodies[i];
            if (body.isNew) {
                Copy& copy = copies[body.copy];
                copy.placed = !dropped[i];
                for (std::size_t j = 0; j < body.atoms.size(); ++j)
                    copy.atoms[j] = scene.pos[body.atoms[j]];
            }
        }

        // Existing molecules that moved.
        bool anyMoved = false;
        for (const Body& body : scene.bodies) {
            if (body.isNew)
                continue;
            bool moved = false;
            for (int a : body.atoms)
                moved = moved || (scene.pos[a] - scene.pos0[a]).norm() > 1e-3;
            if (moved) {
                ++result.movedExisting;
                anyMoved = true;
            }
        }
        if (anyMoved) {
            for (int i = 0; i < nExisting; ++i)
                result.existingPositions.append(toQ(scene.pos[i]));
        }
        occupied.assign(scene.pos.begin(), scene.pos.begin() + nExisting);
    } else {
        occupied.resize(existing.size());
    }

    // Assemble the placed copies in request order.
    for (const Copy& copy : copies) {
        if (!copy.placed)
            continue;
        const int base = result.atoms.size();
        for (int i = 0; i < copy.fragment->atoms.size(); ++i) {
            MoleculeViewer::Atom a = copy.fragment->atoms[i];
            a.position = toQ(copy.atoms[i]);
            result.atoms.append(a);
        }
        for (const MoleculeViewer::Bond& b : copy.fragment->bonds)
            result.bonds.append({ base + b.atom1, base + b.atom2, b.bondOrder });
        ++result.placed;
        if (copy.viaRelax)
            ++result.relaxedCopies;
    }

    // Closest contact of a new atom to an atom of another molecule, searched out to
    // twice the minimum distance.
    if (!result.atoms.isEmpty()) {
        std::vector<Vec> all = occupied;           // existing, possibly moved
        std::vector<int> molecule(all.size(), -1); // -1 = existing
        int copyIndex = 0;
        for (const Copy& copy : copies) {
            if (!copy.placed)
                continue;
            for (const Vec& p : copy.atoms) {
                all.push_back(p);
                molecule.push_back(copyIndex);
            }
            ++copyIndex;
        }
        Vec glo = periodic ? toVec(container.min) : Vec::Constant(std::numeric_limits<double>::max());
        Vec ghi = periodic ? toVec(container.max) : Vec::Constant(std::numeric_limits<double>::lowest());
        if (!periodic) {
            for (const Vec& p : all) {
                glo = glo.cwiseMin(p);
                ghi = ghi.cwiseMax(p);
            }
        }
        CellGrid contact;
        contact.reset(glo, ghi, 2.0 * d, periodic);
        for (int i = 0; i < int(all.size()); ++i)
            contact.insert(i, all[i]);
        double closest = std::numeric_limits<double>::max();
        for (int a = int(occupied.size()); a < int(all.size()); ++a) {
            contact.forNeighbours(all[a], [&](int b) {
                if (b != a && molecule[b] != molecule[a])
                    closest = std::min(closest, metric.delta(all[a], all[b]).norm());
                return false;
            });
        }
        result.closestContact = closest < std::numeric_limits<double>::max() ? float(closest) : 0.0f;
    }
    return result;
}

QVector<MoleculeViewer::Bond> templateBonds(const QVector<MoleculeViewer::Atom>& atoms)
{
    QVector<MoleculeViewer::Bond> bonds;
    for (int i = 0; i < atoms.size(); ++i) {
        for (int j = i + 1; j < atoms.size(); ++j) {
            const float threshold = (elem::covalentRadius(atoms[i].element)
                                        + elem::covalentRadius(atoms[j].element)) * 1.25f;
            if ((atoms[i].position - atoms[j].position).length() <= threshold)
                bonds.append({ i, j, 1 });
        }
    }
    return bonds;
}

bool containerUsable(const Container& c)
{
    if (c.kind == Container::Sphere)
        return c.radius > c.margin;
    const float margin = c.periodic ? 0.0f : c.margin;
    const QVector3D extent = c.max - c.min;
    return extent.x() > 2.0f * margin && extent.y() > 2.0f * margin && extent.z() > 2.0f * margin;
}

double atomicMass(const QString& element)
{
    const int z = elem::atomicNumber(element);
    if (z > 0 && z < int(Elements::AtomicMass.size()) && Elements::AtomicMass[z] > 1e-6)
        return Elements::AtomicMass[z];
    return 1.0;
}

double totalMass(const QVector<MoleculeViewer::Atom>& atoms)
{
    double mass = 0.0;
    for (const MoleculeViewer::Atom& a : atoms)
        mass += atomicMass(a.element);
    return mass;
}

double containerVolume(const Container& c)
{
    if (c.kind == Container::Sphere)
        return c.radius > 0.0f ? 4.0 / 3.0 * M_PI * double(c.radius) * c.radius * c.radius : 0.0;
    const QVector3D extent = c.max - c.min;
    if (extent.x() <= 0.0f || extent.y() <= 0.0f || extent.z() <= 0.0f)
        return 0.0;
    return double(extent.x()) * extent.y() * extent.z();
}

double densityOf(double mass, double volume)
{
    return volume > 0.0 ? mass / volume * kAmuPerCubicAngstromToGramPerCubicCentimetre : 0.0;
}

int copiesForDensity(double targetDensity, double volume, double massPresent, double copyMass)
{
    if (targetDensity <= 0.0 || volume <= 0.0 || copyMass <= 0.0)
        return 0;
    const double targetMass = targetDensity * volume / kAmuPerCubicAngstromToGramPerCubicCentimetre;
    return std::max(0, int(std::lround((targetMass - massPresent) / copyMass)));
}

double cubeEdgeForDensity(double targetDensity, double mass)
{
    if (targetDensity <= 0.0 || mass <= 0.0)
        return 0.0;
    return std::cbrt(mass * kAmuPerCubicAngstromToGramPerCubicCentimetre / targetDensity);
}

} // namespace build
