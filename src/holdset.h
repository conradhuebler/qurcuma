// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated (Dec 2026) - held atoms and held bond lengths of a SimulationConfig.
//
// The texts are curcuma's own grammar (one-based): SimulationConfig::freezeMode none|heavy|hydrogens|selection
// with freezeSelection "1:4,7,F2", and SimulationConfig::holdBonds "8-11,1-2". Parsing is curcuma's
// HoldSelection (src/capabilities/hold_selection.h), the same code SimpleMD and OptimizerDriver run, so the
// panel's count, the viewer's markers and the run agree on what is held. Header-only: used by the worker,
// the Calculation panel, MainWindow and the assistant tool.
#pragma once

#include "moleculetypes.h"
#include "simulationworker.h"

#include "src/capabilities/hold_selection.h"
#include "src/core/elements.h"
#include "src/core/molecule.h"

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <algorithm>

namespace holdset {

/// curcuma molecule of the atoms (elements and positions; fragments come from distances).
inline curcuma::Molecule toMolecule(const QVector<MolAtom>& atoms)
{
    curcuma::Molecule mol;
    for (const MolAtom& atom : atoms)
        mol.addPair({ Elements::String2Element(atom.element.toStdString()),
            Position(atom.position.x(), atom.position.y(), atom.position.z()) });
    return mol;
}

/// The curcuma hold_atoms text of a config ("" = none).
inline QString atomSpec(const SimulationConfig& cfg)
{
    if (cfg.freezeMode == QLatin1String("heavy") || cfg.freezeMode == QLatin1String("hydrogens"))
        return cfg.freezeMode;
    if (cfg.freezeMode == QLatin1String("selection"))
        return cfg.freezeSelection.trimmed();
    return QString();
}

/// Held atoms, zero-based and sorted. On a malformed selection @p error is set and the list is empty.
inline QVector<int> heldAtoms(const SimulationConfig& cfg, const QVector<MolAtom>& atoms, QString* error = nullptr)
{
    std::string why;
    const std::vector<int> held = HoldSelection::resolveAtoms(toMolecule(atoms), atomSpec(cfg).toStdString(), &why);
    if (error)
        *error = QString::fromStdString(why);
    return QVector<int>(held.begin(), held.end());
}

/// Held bonds, zero-based pairs (first > second). On a malformed list @p error is set and the list is empty.
inline QVector<QPair<int, int>> heldBonds(const QString& spec, int atomCount, QString* error = nullptr)
{
    std::string why;
    const auto pairs = HoldSelection::parseBonds(spec.toStdString(), atomCount, &why);
    if (error)
        *error = QString::fromStdString(why);
    QVector<QPair<int, int>> out;
    for (const auto& p : pairs)
        out.append({ p.first, p.second });
    return out;
}

/// One-based selection text of zero-based indices, consecutive runs as ranges: {0,1,2,6} -> "1:3,7".
inline QString formatSelection(QVector<int> zeroBased)
{
    std::sort(zeroBased.begin(), zeroBased.end());
    zeroBased.erase(std::unique(zeroBased.begin(), zeroBased.end()), zeroBased.end());
    QStringList parts;
    for (int k = 0; k < zeroBased.size();) {
        int end = k;
        while (end + 1 < zeroBased.size() && zeroBased[end + 1] == zeroBased[end] + 1)
            ++end;
        parts << (end > k ? QStringLiteral("%1:%2").arg(zeroBased[k] + 1).arg(zeroBased[end] + 1)
                          : QString::number(zeroBased[k] + 1));
        k = end + 1;
    }
    return parts.join(QLatin1Char(','));
}

/// One-based bond text of zero-based pairs: {(10,7)} -> "8-11" (smaller index first).
inline QString formatBonds(const QVector<QPair<int, int>>& pairs)
{
    QStringList parts;
    for (const auto& p : pairs)
        parts << QStringLiteral("%1-%2").arg(std::min(p.first, p.second) + 1).arg(std::max(p.first, p.second) + 1);
    return parts.join(QLatin1Char(','));
}

/// Set the held atoms of @p cfg to @p zeroBased (an empty list releases all).
inline void setHeldAtoms(SimulationConfig& cfg, const QVector<int>& zeroBased)
{
    if (zeroBased.isEmpty()) {
        cfg.freezeMode = QStringLiteral("none");
        cfg.freezeSelection.clear();
    } else {
        cfg.freezeMode = QStringLiteral("selection");
        cfg.freezeSelection = formatSelection(zeroBased);
    }
}

/// True when the config holds anything (atoms or bonds).
inline bool holdsAnything(const SimulationConfig& cfg)
{
    return !atomSpec(cfg).isEmpty() || !cfg.holdBonds.trimmed().isEmpty();
}

} // namespace holdset
