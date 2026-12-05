// tools_edit.cpp - Tools that change the structure.
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated 2026

#include "tools_edit.h"

#include "atomselection.h"
#include <cutechat/toolregistry.h>
#include <src/capabilities/ionize.h>
#include "fragmentlibrary.h"
#include "moleculebridge.h"
#include "moleculefileloader.h"
#include "scenefiller.h"
#include "tools_files.h"  // resolveToolPath
#include "view.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

#include <cmath>

namespace {

QJsonObject schema(const char* json)
{
    return QJsonDocument::fromJson(QByteArray(json)).object();
}

/// One message for the one reason an edit is refused, rather than each tool
/// inventing its own wording.
ToolResult refusedIfNotEditable(MoleculeViewer* viewer)
{
    if (viewer->simulationActive()) {
        return ToolResult::failure(QStringLiteral(
            "not while a simulation is running: the next frame would overwrite the change, "
            "and a changed atom count would drop the bond graph. Stop the run first."));
    }
    if (!viewer->canEditStructure()) {
        return ToolResult::failure(QStringLiteral(
            "only single-frame structures can be edited, not a trajectory"));
    }
    return ToolResult::success();
}

ToolSpec base(const QString& name, const QString& description, ToolEffect effect,
              const char* schemaJson)
{
    ToolSpec spec;
    spec.name = name;
    spec.category = QStringLiteral("build");
    spec.description = description;
    spec.effect = effect;
    spec.affinity = ToolAffinity::Gui;
    spec.paramSchema = schema(schemaJson);
    return spec;
}

/// True while the structure can actually be edited. All of these refuse during a
/// run and on a trajectory anyway; leaving them out of the catalogue then saves
/// the tokens AND stops a model spending a round being told no.
/// Claude Generated 2026.
std::function<bool()> whenEditable(MoleculeViewer* viewer)
{
    return [viewer] { return viewer && viewer->canEditStructure(); };
}

}  // namespace

namespace {

/// Shared by transform_atoms: the set to move, from a selection expression, from
/// explicit indices, or -- when neither is given -- whatever is selected in the
/// viewer, which is what a follow-up to select_atoms means.
bool setToMove(MoleculeViewer* viewer, const QJsonObject& args, QVector<int>& out, QString& error)
{
    const QString expression = args.value(QStringLiteral("atoms")).toString();
    const QJsonArray indices = args.value(QStringLiteral("atom_indices")).toArray();
    if (expression.isEmpty() && indices.isEmpty()) {
        out = viewer->getSelectedAtoms();
        if (out.isEmpty()) {
            error = QStringLiteral("nothing to move: pass atoms or atom_indices, or select "
                                   "something first");
            return false;
        }
        return true;
    }
    return resolveAtomSet(viewer->getCurrentFrameAtoms(), expression, indices, out, error);
}

}  // namespace

int registerEditTools(ToolRegistry& registry, const EditToolContext& context)
{
    MoleculeViewer* const viewer = context.viewer;
    const auto setContainerWall = context.setContainerWall;
    const auto containerWall = context.containerWall;
    const auto clearContainerWall = context.clearContainerWall;
    const auto workingDirectory = context.workingDirectory;
    if (!viewer)
        return 0;
    int added = 0;
    const auto add = [&registry, &added](const ToolSpec& spec) {
        if (registry.add(spec))
            ++added;
    };

    // --- list_fragments -----------------------------------------------------
    {
        ToolSpec spec = base(QStringLiteral("list_fragments"),
            QStringLiteral("The built-in fragments that add_fragment can insert, with their "
                           "category, whether they attach to an existing atom, and for solvents "
                           "the liquid density at 25 C (g/cm^3) that fill_container fills to."),
            ToolEffect::Read, R"JSON({"type":"object"})JSON");
        spec.affinity = ToolAffinity::Any;
        spec.handler = [](const QJsonObject&) {
            QJsonArray list;
            for (const build::Fragment& fragment : build::fragmentLibrary()) {
                QJsonObject entry;
                entry.insert(QStringLiteral("name"), fragment.name);
                entry.insert(QStringLiteral("category"), fragment.category);
                entry.insert(QStringLiteral("atom_count"), fragment.atoms.size());
                // A substituent carries an open valence and needs a target atom;
                // a standalone molecule is dropped in as it is.
                entry.insert(QStringLiteral("substituent"), fragment.attachAtom >= 0);
                // What fill_container fills to when it gets neither count nor density.
                if (fragment.liquidDensity > 0.0)
                    entry.insert(QStringLiteral("liquid_density"), fragment.liquidDensity);
                list.append(entry);
            }
            QJsonObject data;
            data.insert(QStringLiteral("fragments"), list);
            data.insert(QStringLiteral("count"), list.size());
            return ToolResult::success(data);
        };
        add(spec);
    }

    // --- add_atoms ----------------------------------------------------------
    {
        ToolSpec spec = base(QStringLiteral("add_atoms"),
            QStringLiteral("Add atoms at given positions, in Angstrom. Bonds are detected from "
                           "the geometry afterwards, so place them at sensible distances. "
                           "Undoable with Ctrl+Z like any other edit."),
            ToolEffect::Mutate, R"JSON({
              "type": "object",
              "properties": {
                "atoms": { "type": "array",
                           "description": "objects with element, x, y and z" }
              },
              "required": ["atoms"]
            })JSON");
        spec.handler = [viewer](const QJsonObject& args) {
            const ToolResult blocked = refusedIfNotEditable(viewer);
            if (!blocked.ok)
                return blocked;

            const QJsonArray requested = args.value(QStringLiteral("atoms")).toArray();
            if (requested.isEmpty())
                return ToolResult::failure(QStringLiteral("\"atoms\" is empty"));

            QVector<moldata::Atom> atoms;
            for (const QJsonValue& value : requested) {
                const QJsonObject entry = value.toObject();
                const QString element = entry.value(QStringLiteral("element")).toString();
                if (element.isEmpty())
                    return ToolResult::failure(QStringLiteral("every atom needs an \"element\""));
                moldata::Atom atom;
                atom.element = element;
                atom.position = QVector3D(
                    static_cast<float>(entry.value(QStringLiteral("x")).toDouble()),
                    static_cast<float>(entry.value(QStringLiteral("y")).toDouble()),
                    static_cast<float>(entry.value(QStringLiteral("z")).toDouble()));
                atoms.append(atom);
            }

            const int before = viewer->getCurrentFrameAtoms().size();
            viewer->appendMolecule(atoms, {}, /*startPlacement=*/false);
            const int after = viewer->getCurrentFrameAtoms().size();

            QJsonObject data;
            data.insert(QStringLiteral("added"), after - before);
            data.insert(QStringLiteral("first_index"), before);
            data.insert(QStringLiteral("atom_count"), after);
            return ToolResult::success(data);
        };
        spec.available = whenEditable(viewer);
        add(spec);
    }

    // --- add_fragment -------------------------------------------------------
    {
        // The names come from the library, so the model is offered exactly what
        // exists rather than guessing at a spelling.
        QStringList names;
        for (const build::Fragment& fragment : build::fragmentLibrary())
            names << fragment.name;

        QJsonArray enumeration;
        for (const QString& name : names)
            enumeration.append(name);

        ToolSpec spec = base(QStringLiteral("add_fragment"),
            QStringLiteral("Insert one of the built-in fragments. A substituent needs "
                           "\"attach_to\": the atom it should replace a hydrogen on. A standalone "
                           "molecule is placed next to the structure. See list_fragments."),
            ToolEffect::Mutate, R"JSON({
              "type": "object",
              "properties": {
                "name":      { "type": "string" },
                "attach_to": { "type": "integer", "minimum": 0,
                               "description": "atom index for a substituent" }
              },
              "required": ["name"]
            })JSON");
        // Fill the enum in after the fact: it is data, not a literal.
        QJsonObject properties = spec.paramSchema.value(QStringLiteral("properties")).toObject();
        QJsonObject nameProperty = properties.value(QStringLiteral("name")).toObject();
        nameProperty.insert(QStringLiteral("enum"), enumeration);
        properties.insert(QStringLiteral("name"), nameProperty);
        spec.paramSchema.insert(QStringLiteral("properties"), properties);

        spec.handler = [viewer](const QJsonObject& args) {
            const ToolResult blocked = refusedIfNotEditable(viewer);
            if (!blocked.ok)
                return blocked;

            const QString wanted = args.value(QStringLiteral("name")).toString();
            const build::Fragment* found = nullptr;
            for (const build::Fragment& fragment : build::fragmentLibrary()) {
                if (fragment.name == wanted)
                    found = &fragment;
            }
            if (!found)
                return ToolResult::failure(QStringLiteral("no fragment called \"%1\"").arg(wanted));

            const int atomCount = viewer->getCurrentFrameAtoms().size();
            const bool hasTarget = args.contains(QStringLiteral("attach_to"));
            const int target = args.value(QStringLiteral("attach_to")).toInt(-1);

            if (found->attachAtom >= 0 && !hasTarget) {
                return ToolResult::failure(
                    QStringLiteral("\"%1\" is a substituent and needs \"attach_to\"").arg(wanted));
            }
            if (hasTarget && (target < 0 || target >= atomCount)) {
                return ToolResult::failure(QStringLiteral("atom index %1 is outside 0..%2")
                                               .arg(target).arg(atomCount - 1));
            }

            const int before = atomCount;
            if (hasTarget && found->attachAtom >= 0)
                viewer->attachFragment(*found, target);
            else
                viewer->insertFragment(*found);
            const int after = viewer->getCurrentFrameAtoms().size();

            QJsonObject data;
            data.insert(QStringLiteral("fragment"), wanted);
            data.insert(QStringLiteral("atom_count"), after);
            data.insert(QStringLiteral("change"), after - before);
            return ToolResult::success(data);
        };
        spec.available = whenEditable(viewer);
        add(spec);
    }

    // --- add_hydrogens ------------------------------------------------------
    {
        ToolSpec spec = base(QStringLiteral("add_hydrogens"),
            QStringLiteral("Saturate open valences with hydrogens, placed by VSEPR. Without "
                           "\"atoms\" it treats every atom that has an open valence."),
            ToolEffect::Mutate, R"JSON({
              "type": "object",
              "properties": {
                "atoms": { "type": "array", "description": "0-based indices; omit for all" }
              }
            })JSON");
        spec.handler = [viewer](const QJsonObject& args) {
            const ToolResult blocked = refusedIfNotEditable(viewer);
            if (!blocked.ok)
                return blocked;

            const int atomCount = viewer->getCurrentFrameAtoms().size();
            QVector<int> targets;
            for (const QJsonValue& value : args.value(QStringLiteral("atoms")).toArray()) {
                const int index = value.toInt(-1);
                if (index < 0 || index >= atomCount) {
                    return ToolResult::failure(QStringLiteral("atom index %1 is outside 0..%2")
                                                   .arg(index).arg(atomCount - 1));
                }
                targets.append(index);
            }

            viewer->addHydrogens(targets);
            const int after = viewer->getCurrentFrameAtoms().size();

            QJsonObject data;
            data.insert(QStringLiteral("added"), after - atomCount);
            data.insert(QStringLiteral("atom_count"), after);
            return ToolResult::success(data);
        };
        spec.available = whenEditable(viewer);
        add(spec);
    }

    // --- delete_atoms -------------------------------------------------------
    {
        ToolSpec spec = base(QStringLiteral("delete_atoms"),
            QStringLiteral("Remove atoms and the bonds that touched them. Give either 0-based "
                           "indices or a selection expression (ONE-based grammar: \"1:10\", \"F2\"). "
                           "To empty the whole scene use clear_scene. Undoable with Ctrl+Z."),
            ToolEffect::Mutate, R"JSON({
              "type": "object",
              "properties": {
                "atoms":     { "type": "array", "description": "0-based indices" },
                "selection": { "type": "string",
                               "description": "ONE-based selection grammar, as an alternative to atoms" }
              }
            })JSON");
        spec.handler = [viewer](const QJsonObject& args) {
            const ToolResult blocked = refusedIfNotEditable(viewer);
            if (!blocked.ok)
                return blocked;

            const QVector<moldata::Atom> atoms = viewer->getCurrentFrameAtoms();
            const int atomCount = atoms.size();
            QVector<int> indices;
            QString error;
            if (!resolveAtomSet(atoms, args.value(QStringLiteral("selection")).toString(),
                    args.value(QStringLiteral("atoms")).toArray(), indices, error))
                return ToolResult::failure(error);
            if (indices.isEmpty())
                return ToolResult::failure(QStringLiteral("pass \"atoms\" or \"selection\""));

            viewer->selectAtoms(indices, /*append=*/false);
            viewer->deleteSelection();

            // Say what is left in words as well: a model that deletes a slice of a
            // large scene has more than once reported the scene as empty.
            const int remaining = viewer->getCurrentFrameAtoms().size();
            QJsonObject data;
            data.insert(QStringLiteral("removed"), atomCount - remaining);
            data.insert(QStringLiteral("atom_count"), remaining);
            return ToolResult::success(data,
                QStringLiteral("Removed %1 atoms; %2 remain.").arg(atomCount - remaining).arg(remaining));
        };
        spec.available = whenEditable(viewer);
        add(spec);
    }

    // --- clear_scene --------------------------------------------------------
    //
    // "Empty the scene" has to be one call. Without it a model deletes by index
    // lists, which for a few thousand atoms it can neither write out nor page
    // through. Goes straight to MoleculeViewer::newScene(), not to File > New
    // Scene: that one asks a modal question and switches to Build mode, neither
    // of which a tool may do. Claude Generated 2026.
    {
        ToolSpec spec = base(QStringLiteral("clear_scene"),
            QStringLiteral("Remove every atom, trajectory frames included, and the simulation's "
                           "container wall, leaving an empty scene to build in. The atoms are kept "
                           "as a snapshot (Ctrl+Z restores them, not the wall)."),
            ToolEffect::Mutate, R"JSON({"type":"object"})JSON");
        spec.handler = [viewer, containerWall, clearContainerWall](const QJsonObject&) {
            if (viewer->simulationActive()) {
                return ToolResult::failure(QStringLiteral(
                    "not while a simulation is running: stop it first"));
            }
            const int before = viewer->getCurrentFrameAtoms().size();
            viewer->newScene();

            // The box belongs to what was in it: left standing, the next
            // fill_container with keep_container would pack into the old volume.
            // Switched off even when it is auto-sized (no explicit size, so
            // containerWall() does not report it); it is only named if it had one.
            ToolContainer wall;
            const bool hadWall = containerWall && containerWall(&wall);
            QString wallError;
            const bool cleared = clearContainerWall && clearContainerWall(&wallError);
            const bool wallRemoved = hadWall && cleared;

            QJsonObject data;
            data.insert(QStringLiteral("removed"), before);
            data.insert(QStringLiteral("atom_count"), viewer->getCurrentFrameAtoms().size());
            data.insert(QStringLiteral("wall_removed"), wallRemoved);
            QString note = QStringLiteral("Scene cleared: %1 atoms removed, 0 remain.").arg(before);
            if (wallRemoved)
                note += QStringLiteral(" The container wall is removed as well.");
            else if (hadWall)
                note += QStringLiteral(" The container wall could not be removed: %1").arg(wallError);
            return ToolResult::success(data, note);
        };
        spec.available = [viewer] { return viewer && !viewer->simulationActive(); };
        add(spec);
    }

    // --- transform_atoms ----------------------------------------------------
    {
        ToolSpec spec = base(QStringLiteral("transform_atoms"),
            QStringLiteral(
                "Move a set of atoms rigidly: rotate it about its own centroid, then shift it. "
                "This is how a guest is placed in a cavity -- rotate to the right orientation, "
                "translate into the pocket, then check with get_contacts. Not available while a "
                "simulation runs; pull on the atoms instead."),
            ToolEffect::Mutate, R"JSON({
              "type": "object",
              "properties": {
                "atoms":        { "type": "string",
                                  "description": "selection grammar, e.g. \"F2\" for the second fragment" },
                "atom_indices": { "type": "array",
                                  "description": "explicit 0-based indices, as an alternative to atoms" },
                "translate":    { "type": "array",
                                  "description": "[dx, dy, dz] in Angstrom; omitted means no shift" },
                "rotate_axis":  { "type": "array",
                                  "description": "[x, y, z] axis through the set's centroid" },
                "rotate_degrees": { "type": "number", "minimum": -360, "maximum": 360,
                                    "description": "rotation about rotate_axis, applied before the shift" }
              }
            })JSON");

        spec.handler = [viewer](const QJsonObject& args) {
            const ToolResult blocked = refusedIfNotEditable(viewer);
            if (!blocked.ok)
                return blocked;

            QVector<int> wanted;
            QString error;
            if (!setToMove(viewer, args, wanted, error))
                return ToolResult::failure(error);

            const auto vector3 = [](const QJsonArray& a) {
                return a.size() == 3
                    ? QVector3D(float(a.at(0).toDouble()), float(a.at(1).toDouble()),
                          float(a.at(2).toDouble()))
                    : QVector3D();
            };
            const QJsonArray translateArray = args.value(QStringLiteral("translate")).toArray();
            const QJsonArray axisArray = args.value(QStringLiteral("rotate_axis")).toArray();
            if (!translateArray.isEmpty() && translateArray.size() != 3)
                return ToolResult::failure(QStringLiteral("translate needs three numbers"));
            if (!axisArray.isEmpty() && axisArray.size() != 3)
                return ToolResult::failure(QStringLiteral("rotate_axis needs three numbers"));

            const QVector3D translation = vector3(translateArray);
            const QVector3D axis = vector3(axisArray);
            const double degrees = args.value(QStringLiteral("rotate_degrees")).toDouble();
            if (!qFuzzyIsNull(degrees) && axis.isNull())
                return ToolResult::failure(QStringLiteral("a rotation needs rotate_axis as well"));
            if (translation.isNull() && qFuzzyIsNull(degrees))
                return ToolResult::failure(QStringLiteral("nothing to do: give translate, a "
                                                          "rotation, or both"));

            if (!viewer->transformAtoms(wanted, translation, axis, degrees, &error))
                return ToolResult::failure(error);

            QJsonObject data;
            data.insert(QStringLiteral("moved_atoms"), wanted.size());
            data.insert(QStringLiteral("clashes"), viewer->getCollisionCount());
            return ToolResult::success(data,
                QStringLiteral("Moved %1 atoms; %2 clash(es) now.")
                    .arg(wanted.size()).arg(viewer->getCollisionCount()));
        };
        spec.available = whenEditable(viewer);
        add(spec);
    }

    // --- fill_container -----------------------------------------------------
    //
    // Packs randomly oriented copies into a volume with a minimum separation; what
    // random insertion cannot place is squeezed in by a rigid-body relaxation
    // (scenefiller.h), so a box reaches liquid density. What it still is NOT: an
    // equilibrated liquid, and periodic in the energy. curcuma's pbc wall only
    // puts a molecule that leaves back in; the force field has no minimum image
    // (curcuma's WP-PERIODIC-NONBONDED). Claude Generated 2026.
    {
        QJsonArray enumeration;
        for (const build::Fragment& fragment : build::fragmentLibrary()) {
            if (fragment.attachAtom < 0)
                enumeration.append(fragment.name);
        }

        ToolSpec spec = base(QStringLiteral("fill_container"),
            QStringLiteral(
                "Pack copies of a molecule into a container at random positions and "
                "orientations, keeping a minimum distance between molecules; what does not fit "
                "at random is squeezed in by a rigid-body relaxation, so liquid densities are "
                "reached. The amount: a count, a target density (g/cm^3 of everything in the "
                "container, the number the simulation reports), or neither for a solvent, which "
                "then fills to its liquid density at 25 C (list_fragments shows it). Count and "
                "density together size a new cube. The volume: the simulation's current "
                "container when one is set (it keeps its size; neighbours give way, so 'add one "
                "more water' works in a full box), otherwise a box around the structure plus "
                "padding, box_edge, or a sphere. A new container becomes the simulation's wall "
                "for a density fill. The result is a random packing, not an equilibrated liquid, "
                "and the force field has no periodic images (a pbc wall only puts leaving "
                "molecules back in): optimise and run it before reading anything out of it."),
            ToolEffect::Mutate, R"JSON({
              "type": "object",
              "properties": {
                "molecule":     { "type": "string",
                                  "description": "library molecule; or give molecule_file" },
                "molecule_file": { "type": "string",
                                  "description": "structure file whose first frame is the molecule to pack (relative = working directory); a density or count is then required" },
                "count":        { "type": "integer", "minimum": 1, "maximum": 5000,
                                  "description": "how many copies" },
                "density":      { "type": "number", "minimum": 0.01, "maximum": 5,
                                  "description": "target density of the whole container content in g/cm^3; the copy count follows from the volume" },
                "shape":        { "type": "string", "enum": ["box", "sphere"],
                                  "description": "shape of a new container; default box around the structure" },
                "padding":      { "type": "number", "minimum": 0, "maximum": 50,
                                  "description": "new box: Angstrom added around the structure's own extent (default 6)" },
                "box_edge":     { "type": "number", "minimum": 3, "maximum": 200,
                                  "description": "new cubic box of this edge in Angstrom, centred on the structure" },
                "radius":       { "type": "number", "minimum": 1, "maximum": 200,
                                  "description": "new sphere of this radius about the origin" },
                "keep_container": { "type": "boolean",
                                  "description": "fill the simulation's current container (default: yes when one is set and no new volume is given)" },
                "min_distance": { "type": "number", "minimum": 1, "maximum": 10,
                                  "description": "closest approach between atoms of different molecules, Angstrom (default 2.2)" },
                "move_existing": { "type": "boolean",
                                  "description": "molecules already there may shift and turn a little to make room; the largest never moves (default true)" },
                "seed":         { "type": "integer", "minimum": 0,
                                  "description": "0 draws fresh each time; anything else repeats exactly" },
                "set_wall":     { "type": "boolean",
                                  "description": "make a new container the simulation's wall (default: true for a density fill, false otherwise)" },
                "wall_potential": { "type": "string", "enum": ["harmonic", "logfermi", "pbc"],
                                  "description": "with set_wall: how the container acts. pbc puts a molecule that leaves back in on the opposite side and does no work on it, and the box is packed periodically; the other two push it back. Default pbc" }
              }
            })JSON");
        {
            QJsonObject properties = spec.paramSchema.value(QStringLiteral("properties")).toObject();
            QJsonObject moleculeProperty = properties.value(QStringLiteral("molecule")).toObject();
            moleculeProperty.insert(QStringLiteral("enum"), enumeration);
            properties.insert(QStringLiteral("molecule"), moleculeProperty);
            spec.paramSchema.insert(QStringLiteral("properties"), properties);
        }

        spec.handler = [viewer, setContainerWall, containerWall, workingDirectory](const QJsonObject& args) {
            const ToolResult blocked = refusedIfNotEditable(viewer);
            if (!blocked.ok)
                return blocked;

            // --- What to pack ---------------------------------------------------
            const QString wanted = args.value(QStringLiteral("molecule")).toString();
            const QString file = args.value(QStringLiteral("molecule_file")).toString();
            if (wanted.isEmpty() == file.isEmpty())
                return ToolResult::failure(QStringLiteral("give exactly one of molecule and molecule_file"));
            build::Fragment fromFile;
            const build::Fragment* found = nullptr;
            if (!wanted.isEmpty()) {
                for (const build::Fragment& fragment : build::fragmentLibrary()) {
                    if (fragment.name == wanted)
                        found = &fragment;
                }
                if (!found)
                    return ToolResult::failure(QStringLiteral("no molecule called \"%1\"").arg(wanted));
                if (found->attachAtom >= 0) {
                    return ToolResult::failure(QStringLiteral(
                        "\"%1\" is a substituent with an open valence, not a free molecule; "
                        "packing copies of it would leave dangling bonds").arg(wanted));
                }
            } else {
                const QString path = resolveToolPath(file, workingDirectory);
                const MoleculeFileLoader::Result loaded = MoleculeFileLoader::load(path);
                if (!loaded.ok || loaded.frames.isEmpty() || loaded.frames.first().isEmpty()) {
                    return ToolResult::failure(QStringLiteral("could not read a structure from %1%2")
                            .arg(path, loaded.error.isEmpty() ? QString() : QStringLiteral(": ") + loaded.error));
                }
                fromFile.name = QFileInfo(path).completeBaseName();
                fromFile.category = QStringLiteral("File");
                fromFile.atoms = loaded.frames.first();
                // Bonds from the file, else from distances within the one molecule; the
                // copies go to the viewer as a complete list (no detection across copies).
                fromFile.bonds = loaded.frameBonds.isEmpty() ? QVector<moldata::Bond>() : loaded.frameBonds.first();
                if (fromFile.bonds.isEmpty())
                    fromFile.bonds = build::templateBonds(fromFile.atoms);
                found = &fromFile;
            }
            const QString moleculeName = found->name;
            const double copyMass = build::totalMass(found->atoms);

            const QVector<moldata::Atom> existing = viewer->getCurrentFrameAtoms();
            const QVector<moldata::Bond> existingBonds = viewer->getCurrentFrameBonds();
            const double massPresent = build::totalMass(existing);

            // --- How much -------------------------------------------------------
            const bool hasCount = args.contains(QStringLiteral("count"));
            bool hasDensity = args.contains(QStringLiteral("density"));
            int count = args.value(QStringLiteral("count")).toInt();
            double targetDensity = args.value(QStringLiteral("density")).toDouble();
            if (hasCount && count < 1)
                return ToolResult::failure(QStringLiteral("count must be at least 1"));
            if (hasDensity && targetDensity <= 0.0)
                return ToolResult::failure(QStringLiteral("density must be positive (g/cm^3)"));
            if (!hasCount && !hasDensity) {
                if (found->liquidDensity <= 0.0) {
                    return ToolResult::failure(QStringLiteral(
                        "give count or density: %1 has no liquid density to fill to").arg(moleculeName));
                }
                targetDensity = found->liquidDensity;
                hasDensity = true;
            }

            // --- Which volume ---------------------------------------------------
            const bool newVolumeGiven = args.contains(QStringLiteral("shape"))
                || args.contains(QStringLiteral("padding")) || args.contains(QStringLiteral("box_edge"))
                || args.contains(QStringLiteral("radius"));
            ToolContainer current;
            const bool haveContainer = containerWall && containerWall(&current);
            const bool cubeFromDensity = hasCount && hasDensity;
            bool keepContainer = args.contains(QStringLiteral("keep_container"))
                ? args.value(QStringLiteral("keep_container")).toBool()
                : haveContainer && !newVolumeGiven && !cubeFromDensity;
            if (cubeFromDensity && (keepContainer || newVolumeGiven)) {
                return ToolResult::failure(QStringLiteral(
                    "count and density together size a new cube, so they leave no room for a given "
                    "volume: drop one of them, or drop the volume arguments and keep_container"));
            }
            if (keepContainer && newVolumeGiven) {
                return ToolResult::failure(QStringLiteral(
                    "keep_container fills the existing container, so shape, padding, box_edge and "
                    "radius have nothing to size; leave them out or set keep_container false"));
            }
            if (args.value(QStringLiteral("shape")).toString() == QLatin1String("box")
                && args.contains(QStringLiteral("radius"))) {
                return ToolResult::failure(QStringLiteral(
                    "radius sizes a sphere; a box takes box_edge or padding"));
            }
            if (keepContainer && !haveContainer) {
                return ToolResult::failure(QStringLiteral(
                    "keep_container needs a container with an explicit size, and none is set. "
                    "Give a volume (padding, box_edge, radius) or set_wall on a first fill."));
            }

            // The structure's extent, for boxes built around it.
            QVector3D lower, upper;
            if (!existing.isEmpty()) {
                lower = upper = existing.first().position;
                for (const moldata::Atom& atom : existing) {
                    lower.setX(qMin(lower.x(), atom.position.x()));
                    lower.setY(qMin(lower.y(), atom.position.y()));
                    lower.setZ(qMin(lower.z(), atom.position.z()));
                    upper.setX(qMax(upper.x(), atom.position.x()));
                    upper.setY(qMax(upper.y(), atom.position.y()));
                    upper.setZ(qMax(upper.z(), atom.position.z()));
                }
            }
            const QVector3D middle = (lower + upper) / 2.0f;

            build::Container container;
            QString shape = args.value(QStringLiteral("shape")).toString(QStringLiteral("box"));
            int potential = -1;  // -1 = no wall involved
            if (keepContainer) {
                potential = current.potential;
                if (current.sphere) {
                    container.kind = build::Container::Sphere;
                    container.radius = current.radius;
                    shape = QStringLiteral("sphere");
                } else {
                    container.kind = build::Container::Box;
                    container.min = current.min;
                    container.max = current.max;
                    shape = QStringLiteral("box");
                }
            } else if (cubeFromDensity) {
                const double edge = build::cubeEdgeForDensity(targetDensity, massPresent + count * copyMass);
                const QVector3D half(float(edge / 2), float(edge / 2), float(edge / 2));
                container.kind = build::Container::Box;
                container.min = middle - half;
                container.max = middle + half;
                shape = QStringLiteral("box");
            } else if (shape == QLatin1String("sphere") || args.contains(QStringLiteral("radius"))) {
                container.kind = build::Container::Sphere;
                container.radius = float(args.value(QStringLiteral("radius")).toDouble(12.0));
                shape = QStringLiteral("sphere");
            } else if (args.contains(QStringLiteral("box_edge"))) {
                const float half = float(args.value(QStringLiteral("box_edge")).toDouble()) / 2.0f;
                container.kind = build::Container::Box;
                container.min = middle - QVector3D(half, half, half);
                container.max = middle + QVector3D(half, half, half);
            } else {
                const float padding = float(args.value(QStringLiteral("padding")).toDouble(6.0));
                const QVector3D pad(padding, padding, padding);
                container.kind = build::Container::Box;
                container.min = lower - pad;
                container.max = upper + pad;
            }

            // A new container becomes the wall by default when it holds a liquid:
            // without the wall a dense box flies apart on the first step.
            const bool setWall = !keepContainer
                && args.value(QStringLiteral("set_wall")).toBool(hasDensity);
            if (setWall) {
                const QString wallName = args.value(QStringLiteral("wall_potential")).toString(QStringLiteral("pbc"));
                potential = wallName == QLatin1String("pbc") ? 2 : wallName == QLatin1String("logfermi") ? 1 : 0;
            }
            // Periodic packing where the wall wraps; a sphere has no periodic image.
            container.periodic = container.kind == build::Container::Box && potential == 2;

            const double volume = build::containerVolume(container);
            if (hasDensity && !cubeFromDensity) {
                count = build::copiesForDensity(targetDensity, volume, massPresent, copyMass);
                if (count > build::kMaxFillCopies) {
                    return ToolResult::failure(QStringLiteral(
                        "%1 copies would be needed for %2 g/cm^3 in %3 A^3; at most %4 are packed "
                        "in one call. Use a smaller volume.")
                            .arg(count).arg(targetDensity, 0, 'f', 3).arg(volume, 0, 'f', 0)
                            .arg(build::kMaxFillCopies));
                }
            }
            if (count <= 0) {
                QJsonObject data;
                data.insert(QStringLiteral("placed"), 0);
                data.insert(QStringLiteral("density"), build::densityOf(massPresent, volume));
                data.insert(QStringLiteral("target_density"), targetDensity);
                return ToolResult::success(data, QStringLiteral(
                    "Nothing added: the container already holds %1 g/cm^3, at or above the target %2.")
                        .arg(build::densityOf(massPresent, volume), 0, 'f', 3)
                        .arg(targetDensity, 0, 'f', 3));
            }

            // --- Pack -----------------------------------------------------------
            build::FillOptions options;
            options.minDistance = float(args.value(QStringLiteral("min_distance")).toDouble(2.2));
            options.seed = quint32(args.value(QStringLiteral("seed")).toInt(0));
            options.moveExisting = args.value(QStringLiteral("move_existing")).toBool(true);
            const build::FillResult result = build::fillContainer(
                { { found, count } }, container, existing, existingBonds, options);
            if (result.atoms.isEmpty()) {
                return ToolResult::failure(QStringLiteral(
                    "nothing fitted: the volume is too small for even one copy at a %1 A "
                    "separation").arg(options.minDistance));
            }

            viewer->appendMolecule(result.atoms, result.bonds, false, result.existingPositions,
                /*bondsComplete=*/true);

            QJsonObject data;
            data.insert(QStringLiteral("molecule"), moleculeName);
            data.insert(QStringLiteral("placed"), result.placed);
            data.insert(QStringLiteral("requested"), result.requested);
            data.insert(QStringLiteral("added_atoms"), result.atoms.size());
            data.insert(QStringLiteral("total_atoms"), existing.size() + result.atoms.size());
            data.insert(QStringLiteral("relaxed_copies"), result.relaxedCopies);
            data.insert(QStringLiteral("moved_existing"), result.movedExisting);
            if (result.closestContact > 0.0f)  // 0: no other atom within 2 x min_distance
                data.insert(QStringLiteral("closest_contact"), result.closestContact);
            data.insert(QStringLiteral("shape"), shape);
            data.insert(QStringLiteral("periodic_packing"), container.periodic);
            if (container.kind == build::Container::Sphere) {
                data.insert(QStringLiteral("radius"), container.radius);
            } else {
                data.insert(QStringLiteral("bounds_min"),
                    QJsonArray { container.min.x(), container.min.y(), container.min.z() });
                data.insert(QStringLiteral("bounds_max"),
                    QJsonArray { container.max.x(), container.max.y(), container.max.z() });
            }
            data.insert(QStringLiteral("container_kept"), keepContainer);

            // Density of the whole scene in the container, as the simulation will
            // report it (curcuma's Molecule::Density over the container volume).
            const double density = build::densityOf(massPresent + build::totalMass(result.atoms), volume);
            if (volume > 0.0) {
                data.insert(QStringLiteral("container_volume"), volume);
                data.insert(QStringLiteral("density"), density);
                data.insert(QStringLiteral("density_unit"), QStringLiteral("g/cm^3"));
            }
            if (hasDensity)
                data.insert(QStringLiteral("target_density"), targetDensity);

            if (setWall) {
                ToolContainer wall;
                wall.sphere = container.kind == build::Container::Sphere;
                wall.radius = container.radius;
                wall.min = container.min;
                wall.max = container.max;
                wall.potential = potential;
                QString wallError;
                if (setContainerWall && setContainerWall(wall, &wallError)) {
                    data.insert(QStringLiteral("wall_set"), true);
                    data.insert(QStringLiteral("wall_potential"),
                        potential == 2 ? QStringLiteral("pbc") : potential == 1 ? QStringLiteral("logfermi")
                                                                                : QStringLiteral("harmonic"));
                } else {
                    data.insert(QStringLiteral("wall_set"), false);
                    data.insert(QStringLiteral("wall_error"), wallError.isEmpty()
                            ? QStringLiteral("no simulation dock to set it on")
                            : wallError);
                }
            }

            QString note = QStringLiteral("Placed %1 of %2 copies of %3 (%4 atoms, %5 in the scene now).")
                               .arg(result.placed).arg(result.requested).arg(moleculeName)
                               .arg(result.atoms.size())
                               .arg(existing.size() + result.atoms.size());
            if (result.placed < result.requested) {
                note += QStringLiteral(" The rest did not fit at a %1 A separation; a larger "
                                       "volume or a smaller min_distance takes more.")
                            .arg(options.minDistance);
            }
            if (result.movedExisting > 0)
                note += QStringLiteral(" %1 molecule(s) already there shifted to make room.").arg(result.movedExisting);
            if (keepContainer) {
                note += QStringLiteral(" Packed into the existing container, which kept its size.");
                if (args.contains(QStringLiteral("set_wall")) || args.contains(QStringLiteral("wall_potential")))
                    note += QStringLiteral(" It already is the wall; set_wall and wall_potential were not applied.");
            }
            else if (data.value(QStringLiteral("wall_set")).toBool())
                note += QStringLiteral(" The container is now the simulation's wall.");
            if (volume > 0.0) {
                note += QStringLiteral(" Density of the whole scene in the container: %1 g/cm^3 (%2 A^3)")
                            .arg(density, 0, 'f', 3).arg(volume, 0, 'f', 0);
                note += hasDensity ? QStringLiteral(", target %1.").arg(targetDensity, 0, 'f', 3)
                                   : QStringLiteral(".");
            }
            if (cubeFromDensity && !existing.isEmpty()) {
                const QVector3D extent = upper - lower;
                const float edge = container.max.x() - container.min.x();
                if (extent.x() > edge || extent.y() > edge || extent.z() > edge)
                    note += QStringLiteral(" The structure is larger than the cube and reaches out of it.");
            }
            note += QStringLiteral(" This is a random packing, not an equilibrated liquid: optimise, "
                                   "then run and watch the energy settle before reading anything out of it.");
            return ToolResult::success(data, note);
        };
        spec.available = whenEditable(viewer);
        add(spec);
    }

    // --- add_counterions ----------------------------------------------------
    //
    // curcuma's ionize() is a pure function and fast, so it runs inside the call
    // rather than through the job queue. It replaces solvent molecules (default
    // water) by monovalent ions; the charge is stated by the caller, it is not
    // read off the geometry. A periodic wall (wall_potential pbc) gives the cell
    // for the minimum image convention. Claude Generated 2026.
    {
        ToolSpec spec = base(QStringLiteral("add_counterions"),
            QStringLiteral("Neutralise a solvated structure: replace solvent molecules by monovalent "
                           "counter-ions (anions for a positive system, cations for a negative one) "
                           "until the total charge is target_charge. 'charge' is the total charge of "
                           "the structure as it is now and must be given -- it cannot be read off the "
                           "geometry (a protonated amine looks like an amine). Only ions far from the "
                           "solute and from each other are placed; if fewer fit than needed the call "
                           "fails and changes nothing. Undoable with Ctrl+Z."),
            ToolEffect::Mutate, R"JSON({
              "type": "object",
              "properties": {
                "charge":        { "type": "integer",
                                   "description": "total charge of the structure now, e.g. 15 for a 30-mer protonated on every second unit" },
                "target_charge": { "type": "integer", "description": "wanted total charge afterwards (default 0)" },
                "anion":         { "type": "string", "description": "element of the negative ion (default Cl)" },
                "cation":        { "type": "string", "description": "element of the positive ion (default Na)" },
                "solvent":       { "type": "string", "description": "formula of the solvent molecule that is replaced (default H2O)" },
                "min_solute_distance": { "type": "number", "minimum": 0,
                                         "description": "Angstrom, replaced solvent to nearest solute atom (default 6)" },
                "min_ion_distance":    { "type": "number", "minimum": 0,
                                         "description": "Angstrom, between two added ions (default 7)" },
                "seed":          { "type": "integer", "minimum": 0, "description": "same seed, same ions (default 1)" }
              },
              "required": ["charge"]
            })JSON");
        spec.handler = [viewer, containerWall](const QJsonObject& args) {
            const ToolResult blocked = refusedIfNotEditable(viewer);
            if (!blocked.ok)
                return blocked;

            const QVector<moldata::Atom> existing = viewer->getCurrentFrameAtoms();
            if (existing.isEmpty())
                return ToolResult::failure(QStringLiteral("no structure is loaded"));

            curcuma::IonizeOptions options;
            options.charge = args.value(QStringLiteral("charge")).toInt();
            options.target_charge = args.value(QStringLiteral("target_charge")).toInt(0);
            options.anion = args.value(QStringLiteral("anion")).toString(QStringLiteral("Cl")).toStdString();
            options.cation = args.value(QStringLiteral("cation")).toString(QStringLiteral("Na")).toStdString();
            options.solvent = args.value(QStringLiteral("solvent")).toString(QStringLiteral("H2O")).toStdString();
            options.min_solute_distance = args.value(QStringLiteral("min_solute_distance")).toDouble(6.0);
            options.min_ion_distance = args.value(QStringLiteral("min_ion_distance")).toDouble(7.0);
            options.seed = quint32(args.value(QStringLiteral("seed")).toInt(1));

            curcuma::Molecule molecule = atomsToMolecule(existing);
            bool periodic = false;
            ToolContainer wall;
            if (containerWall && containerWall(&wall) && !wall.sphere && wall.potential == 2) {
                const QVector3D extent = wall.max - wall.min;
                Eigen::Matrix3d cell = Eigen::Matrix3d::Zero();
                cell(0, 0) = extent.x();
                cell(1, 1) = extent.y();
                cell(2, 2) = extent.z();
                // The cell starts at the origin in curcuma; move the atoms with the box corner.
                molecule = curcuma::Molecule();
                for (const moldata::Atom& atom : existing) {
                    const QVector3D p = atom.position - wall.min;
                    molecule.addPair({ Elements::String2Element(atom.element.toStdString()),
                        Position(p.x(), p.y(), p.z()) });
                }
                molecule.setUnitCell(cell, true);
                periodic = true;
            }

            const curcuma::IonizeResult result = curcuma::ionize(molecule, options);
            if (!result.ok)
                return ToolResult::failure(QString::fromStdString(result.error));

            QJsonObject data;
            data.insert(QStringLiteral("ions_added"), result.ions_added);
            data.insert(QStringLiteral("ion"), QString::fromStdString(result.ion));
            data.insert(QStringLiteral("final_charge"), result.final_charge);
            data.insert(QStringLiteral("solvent_molecules"), result.solvent_molecules);
            data.insert(QStringLiteral("candidates"), result.candidates);
            data.insert(QStringLiteral("periodic"), periodic);
            if (result.ions_added == 0) {
                data.insert(QStringLiteral("atom_count"), existing.size());
                return ToolResult::success(data, QStringLiteral("Already at the target charge; nothing added."));
            }

            // Remove the replaced solvent, then append the ions: they come last, as in
            // the curcuma result. Positions are taken back out of the box frame.
            QVector<int> replaced;
            for (int index : result.replaced_atoms)
                replaced.append(index);
            const curcuma::Molecule& out = result.molecule;
            const int total = int(out.AtomCount());
            QVector<moldata::Atom> ions;
            for (int i = total - result.ions_added; i < total; ++i) {
                const std::pair<int, Position> a = out.Atom(i);
                moldata::Atom ion;
                ion.element = QString::fromStdString(Elements::ElementAbbr[a.first]);
                ion.position = QVector3D(float(a.second.x()), float(a.second.y()), float(a.second.z()));
                if (periodic)
                    ion.position += wall.min;
                ions.append(ion);
            }
            viewer->selectAtoms(replaced, /*append=*/false);
            viewer->deleteSelection();
            viewer->appendMolecule(ions, {}, /*startPlacement=*/false);

            const int now = viewer->getCurrentFrameAtoms().size();
            data.insert(QStringLiteral("atom_count"), now);
            return ToolResult::success(data,
                QStringLiteral("Replaced %1 %2 molecule(s) by %3 %4 ion(s); total charge %5, %6 atoms. "
                               "The ions sit where the solvent oxygen was and are not equilibrated: "
                               "minimise or run briefly before reading anything out of the system.")
                    .arg(result.ions_added).arg(QString::fromStdString(options.solvent))
                    .arg(result.ions_added).arg(QString::fromStdString(result.ion))
                    .arg(result.final_charge).arg(now));
        };
        spec.available = whenEditable(viewer);
        add(spec);
    }

    return added;
}
