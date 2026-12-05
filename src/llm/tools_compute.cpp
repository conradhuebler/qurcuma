// tools_compute.cpp - Tools that let the model have something calculated.
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Claude Generated 2026

#include "tools_compute.h"

#include "atomselection.h"
#include <cutechat/tooldispatcher.h>
#include <cutechat/toolregistry.h>
#include "curcumajob.h"
#include "curcuma_schemas.h"
#include "moleculefileloader.h"
#include "tools_files.h"         // resolveToolPath, cifOptionsFromArgs
#include "view.h"

#include <QFileInfo>

#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QWaitCondition>
#include <QJsonArray>
#include <QJsonDocument>

namespace {

/// Finished jobs, so job_status can answer after the fact. A calculation is
/// asynchronous by necessity, and a model that asked for one has to be able to
/// come back for the answer.
///
/// It is written on the GUI thread (where CurcumaJob lives) and read from the
/// agent loop's thread, so it carries its own lock. The wait condition is what
/// turns job_status into a single call instead of a polling loop: the model asks
/// once with wait_seconds and is woken when the result lands.
struct JobStore {
    QMutex mutex;
    QWaitCondition arrived;
    QHash<QString, CurcumaJobResult> finished;
    QStringList order;
};

/// The two keys run_single_point adds on top of curcuma's own parameters. They are
/// qurcuma's, not the engine's, so they are named once here and stripped out again
/// before the controller is handed over.
const QLatin1String kSelection("atoms");
const QLatin1String kSelectionIndices("atom_indices");
/// Claude Generated 2026 - Read the atoms from a cif instead of the scene. With the
/// disorder group chosen per call, two calls and a subtraction compare two
/// conformations of one crystal without touching what the viewer shows.
const QLatin1String kCifPath("cif_path");
const QLatin1String kCifContent("cif_content");
const QLatin1String kDisorderGroup("disorder_group");
const QLatin1String kCompleteMolecules("complete_molecules");

/// curcuma's generated schema plus the selection keys. The registry rejects
/// unknown keys, so a parameter the tool understands has to be in the schema.
QJsonObject withSelection(QJsonObject schema)
{
    QJsonObject properties = schema.value(QStringLiteral("properties")).toObject();

    QJsonObject selection;
    selection.insert(QStringLiteral("type"), QStringLiteral("string"));
    selection.insert(QStringLiteral("description"), QStringLiteral(
        "Restrict the calculation to part of the structure, in curcuma's selection grammar: "
        "\"F1\" for the first fragment (get_fragments lists them), \"1:20\" for a one-based "
        "atom range. Omitted means the whole structure."));
    properties.insert(kSelection, selection);

    // No "items": the validator honours only the keys it can enforce, so the
    // element type is stated where a model will actually read it.
    QJsonObject explicitIndices;
    explicitIndices.insert(QStringLiteral("type"), QStringLiteral("array"));
    explicitIndices.insert(QStringLiteral("description"), QStringLiteral(
        "Zero-based atom indices, as an alternative to atoms. Not both."));
    properties.insert(kSelectionIndices, explicitIndices);

    QJsonObject cifPath;
    cifPath.insert(QStringLiteral("type"), QStringLiteral("string"));
    cifPath.insert(QStringLiteral("description"), QStringLiteral(
        "Calculate a structure read from this cif (relative to the working directory) "
        "instead of the scene; the scene is left alone. atoms/atom_indices then select "
        "within the cif's atoms."));
    properties.insert(kCifPath, cifPath);

    QJsonObject cifContent;
    cifContent.insert(QStringLiteral("type"), QStringLiteral("string"));
    cifContent.insert(QStringLiteral("enum"), QJsonArray { QStringLiteral("asymmetric_unit"),
                                                           QStringLiteral("unit_cell") });
    cifContent.insert(QStringLiteral("description"), QStringLiteral(
        "With cif_path: the sites as written (default; one formula unit when Z' = 1) or "
        "the unit cell. A unit cell is calculated as a cluster, without periodicity."));
    properties.insert(kCifContent, cifContent);

    QJsonObject disorder;
    disorder.insert(QStringLiteral("type"), QStringLiteral("integer"));
    disorder.insert(QStringLiteral("minimum"), 0);
    disorder.insert(QStringLiteral("description"), QStringLiteral(
        "With cif_path: which disorder group (SHELX PART) to use; 0 = all alternatives "
        "at once (overlapping atoms, not a real structure). Default: the major group. "
        "describe_cif lists the groups."));
    properties.insert(kDisorderGroup, disorder);

    QJsonObject complete;
    complete.insert(QStringLiteral("type"), QStringLiteral("boolean"));
    complete.insert(QStringLiteral("description"), QStringLiteral(
        "With cif_path and cif_content unit_cell: reassemble molecules cut by the cell faces."));
    properties.insert(kCompleteMolecules, complete);

    schema.insert(QStringLiteral("properties"), properties);
    return schema;
}

/// The arguments curcuma should see: everything except qurcuma's selection and cif keys.
QJsonObject withoutSelection(QJsonObject args)
{
    args.remove(kSelection);
    args.remove(kSelectionIndices);
    args.remove(kCifPath);
    args.remove(kCifContent);
    args.remove(kDisorderGroup);
    args.remove(kCompleteMolecules);
    return args;
}

QJsonObject schemaFromJson(const char* json)
{
    return QJsonDocument::fromJson(QByteArray(json)).object();
}

QJsonObject resultToJson(const CurcumaJobResult& result)
{
    QJsonObject o;
    o.insert(QStringLiteral("job_id"), result.jobId);
    o.insert(QStringLiteral("command"), result.command);
    o.insert(QStringLiteral("status"), result.ok ? QStringLiteral("finished")
                                                 : QStringLiteral("failed"));
    o.insert(QStringLiteral("elapsed_ms"), static_cast<double>(result.elapsedMs));
    if (result.ok)
        o.insert(QStringLiteral("results"), result.results);
    else
        o.insert(QStringLiteral("error"), result.error);
    return o;
}

}  // namespace

int registerComputeTools(ToolRegistry& registry, const ComputeToolContext& context)
{
    MoleculeViewer* const viewer = context.viewer;
    CurcumaJob* const job = context.job;
    ToolDispatcher* const dispatcher = context.dispatcher;
    if (!viewer || !job)
        return 0;

    auto store = std::make_shared<JobStore>();
    QObject::connect(job, &CurcumaJob::finished, job, [store](const CurcumaJobResult& result) {
        {
            QMutexLocker lock(&store->mutex);
            // Claude Generated 2026 - the parsed wavefunction (MB for large systems) is the
            // Orbitals dock's; the store keeps only what a tool reports.
            CurcumaJobResult kept = result;
            kept.wavefunction.reset();
            store->finished.insert(result.jobId, kept);
            store->order.append(result.jobId);
        }
        store->arrived.wakeAll();
    });

    int added = 0;
    const auto add = [&registry, &added](const ToolSpec& spec) {
        if (registry.add(spec))
            ++added;
    };

    // --- run_single_point ---------------------------------------------------
    {
        ToolSpec spec;
        spec.name = QStringLiteral("run_single_point");
        spec.category = QStringLiteral("compute");
        spec.description = QStringLiteral(
            "Calculate the energy of the loaded structure, or of part of it, with curcuma, "
            "in process. Returns immediately with a job_id; ask job_status for the answer. "
            "For an interaction energy, run it three times -- whole, \"F1\", \"F2\" -- and "
            "subtract. With cif_path it reads the atoms from a cif instead, built as asked "
            "(disorder_group picks one conformation), and leaves the scene alone. Note that "
            "X-ray hydrogens sit on riding positions with C-H near 0.96 A: compare conformations "
            "after an optimisation with the heavy atoms held (run_simulation hold_atoms), not "
            "as read. The parameters come from curcuma's own registry; describe_job(\"sp\") "
            "lists all of them.");
        spec.effect = ToolEffect::Compute;   // asks before it runs
        spec.affinity = ToolAffinity::Gui;   // reads the viewer's atoms
        spec.paramSchema = withSelection(curcumaJobSchema(QStringLiteral("sp")));

        const std::function<QString()> workingDirectory = context.workingDirectory;
        spec.handler = [viewer, job, workingDirectory](const QJsonObject& args) {
            // The atoms: the scene's, or a cif's built as asked.
            QVector<moldata::Atom> all;
            QString cifSource;
            const QString cifArgument = args.value(kCifPath).toString();
            if (!cifArgument.isEmpty()) {
                cifSource = resolveToolPath(cifArgument, workingDirectory);
                if (!cifSource.endsWith(QLatin1String(".cif"), Qt::CaseInsensitive))
                    return ToolResult::failure(QStringLiteral("cif_path is not a .cif file: %1").arg(cifSource));
                if (!QFileInfo::exists(cifSource))
                    return ToolResult::failure(QStringLiteral("no such file: %1").arg(cifSource));
                const MoleculeFileLoader::CifOptions options = cifOptionsFromArgs(args, /*unitCellByDefault=*/false);
                const MoleculeFileLoader::Result loaded = MoleculeFileLoader::load(cifSource, options);
                if (!loaded.ok || loaded.frames.isEmpty())
                    return ToolResult::failure(loaded.error.isEmpty()
                            ? QStringLiteral("could not read %1").arg(cifSource) : loaded.error);
                all = loaded.frames.first();
            } else {
                if (args.contains(kCifContent) || args.contains(kDisorderGroup) || args.contains(kCompleteMolecules))
                    return ToolResult::failure(QStringLiteral(
                        "cif_content, disorder_group and complete_molecules need cif_path"));
                all = viewer->getCurrentFrameAtoms();
            }
            if (all.isEmpty())
                return ToolResult::failure(cifSource.isEmpty() ? QStringLiteral("no structure is loaded")
                                                               : QStringLiteral("the cif built no atoms"));

            QVector<moldata::Atom> atoms = all;
            int severed = 0;
            const QString expression = args.value(kSelection).toString();
            const QJsonArray indices = args.value(kSelectionIndices).toArray();
            const bool restricted = !expression.isEmpty() || !indices.isEmpty();
            if (restricted) {
                QVector<int> wanted;
                QString error;
                if (!resolveAtomSet(all, expression, indices, wanted, error))
                    return ToolResult::failure(error);
                atoms = subsetAtoms(all, wanted);
                severed = severedBondCount(all, wanted);
            }

            CurcumaJobRequest request;
            request.command = QStringLiteral("sp");
            request.atoms = atoms;
            request.controller = withoutSelection(args);

            QString error;
            int position = 0;
            const QString jobId = job->start(request, &error, &position);
            if (jobId.isEmpty())
                return ToolResult::failure(error);

            QJsonObject data;
            data.insert(QStringLiteral("status"),
                position == 0 ? QStringLiteral("started") : QStringLiteral("queued"));
            data.insert(QStringLiteral("job_id"), jobId);
            data.insert(QStringLiteral("atom_count"), atoms.size());
            if (!cifSource.isEmpty()) {
                const MoleculeFileLoader::CifOptions options = cifOptionsFromArgs(args, false);
                data.insert(QStringLiteral("source"), cifSource);
                data.insert(kCifContent, options.unitCell ? QStringLiteral("unit_cell")
                                                          : QStringLiteral("asymmetric_unit"));
                data.insert(kDisorderGroup, options.disorderGroup == MoleculeFileLoader::CifOptions::kMajorGroup
                        ? QJsonValue(QStringLiteral("major")) : QJsonValue(options.disorderGroup));
            }
            if (position > 0)
                data.insert(QStringLiteral("queue_position"), position);

            QString note = position == 0
                ? QStringLiteral("Started; ask job_status with job_id \"%1\" and wait_seconds "
                                 "to be given the answer rather than polling for it.").arg(jobId)
                : QStringLiteral("Queued as number %1; one calculation runs at a time. Ask "
                                 "job_status with job_id \"%2\" and wait_seconds.")
                      .arg(position).arg(jobId);
            if (restricted) {
                data.insert(QStringLiteral("of_total"), all.size());
                data.insert(QStringLiteral("severed_bonds"), severed);
                // A subset that cuts covalent bonds leaves open valences behind, and
                // curcuma will happily compute an energy for the radical fragment.
                // Say so rather than letting the number be subtracted from a complex.
                note += severed == 0
                    ? QStringLiteral(" %1 of %2 atoms, no bond cut.").arg(atoms.size()).arg(all.size())
                    : QStringLiteral(" %1 of %2 atoms, but the selection cuts %3 covalent bond(s): "
                                     "the fragment has open valences and its energy is not "
                                     "comparable to the whole.")
                          .arg(atoms.size()).arg(all.size()).arg(severed);
            }
            return ToolResult::success(data, note);
        };
        add(spec);
    }

    // --- analyze_trajectory --------------------------------------------------
    //
    // A trajectory from a long run -- possibly from a cluster -- is read frame by
    // frame in curcuma (TrajectoryProperties), never loaded into the scene, so a
    // solvated polymer of tens of thousands of atoms and thousands of frames is no
    // problem for memory. Claude Generated 2026.
    {
        ToolSpec spec;
        spec.name = QStringLiteral("analyze_trajectory");
        spec.category = QStringLiteral("compute");
        spec.description = QStringLiteral(
            "Compute a property of a trajectory FILE (xyz, vtf) without loading it into the scene: "
            "frame by frame, one frame in memory. quantity gyration: radius of gyration (mass-weighted "
            "about the centre of mass) of the atoms in selection, e.g. \"F1\" for the polymer chain. "
            "quantity hbonds: geometric hydrogen bonds D-H...A (donor to acceptor distance at most "
            "hb_distance, angle D-H...A at least hb_angle; defaults 3.5 A and 150 deg), between "
            "selection and selection_b counted per direction (\"!F1\" means everything except F1), or "
            "inside selection when selection_b is empty. Statistics: mean, standard deviation over "
            "frames and a block standard error of the mean (frames of an MD run are correlated, so the "
            "standard deviation divided by sqrt(frames) understates the uncertainty). last_fraction "
            "0.3333 takes the last third of the file, e.g. the last 10 ns of 30 ns. Coordinates are used "
            "as stored: a chain wrapped around a periodic boundary gives a wrong gyration radius, and no "
            "hydrogen bond is found across a boundary. quantity rdf: radial distribution function g(r) and "
            "running coordination number n(r) between selection and selection_b (identical groups when "
            "selection_b and rdf_elements_b are empty), optionally narrowed by element; it needs the cell "
            "(cell \"Lx,Ly,Lz\" in Angstrom, orthorhombic, minimum image) or rdf_volume, because an xyz "
            "file has none. quantity sasa: solvent-accessible surface area (Shrake-Rupley, probe sphere "
            "1.4 A = water, Bondi radii) of the atoms in selection; sasa_occluders group (default) lets only "
            "those atoms cover each other, all lets every atom cover. hb_criterion energy counts GFN-FF hydrogen-bond "
            "triples whose energy is below hb_energy_limit (kJ/mol, negative) instead; it needs the total "
            "charge of the system, costs a full GFN-FF evaluation per frame (use stride; memory grows steeply "
            "with atom count) and writes a histogram of the triple energies to calibrate the limit. Returns a job_id; ask job_status. The per-frame "
            "series is written as CSV next to the trajectory.");
        spec.effect = ToolEffect::Compute;
        spec.affinity = ToolAffinity::Any;
        spec.paramSchema = schemaFromJson(R"JSON({
          "type": "object",
          "properties": {
            "path":          { "type": "string", "description": "trajectory file, relative to the working directory" },
            "quantity":      { "type": "string", "enum": ["gyration", "hbonds", "rdf", "sasa"] },
            "selection":     { "type": "string",
                               "description": "atoms in curcuma's selection grammar, resolved once on the first frame used: \"F1\" first fragment, \"1:780\" one-based range, a leading ! for all atoms except the rest; empty = all atoms" },
            "selection_b":   { "type": "string", "description": "hbonds: the second group; empty counts bonds inside selection" },
            "hb_distance":   { "type": "number", "minimum": 0, "description": "hbonds: largest donor-acceptor distance in Angstrom (default 3.5)" },
            "hb_angle":      { "type": "number", "minimum": 0, "maximum": 180, "description": "hbonds: smallest D-H...A angle in degrees (default 150)" },
            "hb_bond_length": { "type": "number", "minimum": 0, "description": "hbonds: a hydrogen within this distance of a donor atom belongs to it (default 1.3 A)" },
            "rdf_elements_a": { "type": "string", "description": "rdf: keep only these elements of the first group (symbols, comma separated)" },
            "rdf_elements_b": { "type": "string", "description": "rdf: keep only these elements of the second group" },
            "rdf_r_max":     { "type": "number", "minimum": 0, "description": "rdf: largest distance in Angstrom (default 10; at most half the shortest cell edge)" },
            "rdf_bin_width": { "type": "number", "minimum": 0, "description": "rdf: bin width in Angstrom (default 0.05)" },
            "cell":          { "type": "string", "description": "rdf: orthorhombic cell \"Lx,Ly,Lz\" in Angstrom" },
            "rdf_volume":    { "type": "number", "minimum": 0, "description": "rdf without a cell: volume in A^3 for the density" },
            "sasa_probe":    { "type": "number", "minimum": 0, "description": "sasa: probe sphere radius in Angstrom (default 1.4)" },
            "sasa_points":   { "type": "integer", "minimum": 10, "description": "sasa: test points per atom (default 960)" },
            "sasa_radii":    { "type": "string", "description": "sasa: radius overrides \"Na:2.27,Cl:1.75\"; the default set covers H C N O F P S Cl Br I" },
            "sasa_occluders": { "type": "string", "enum": ["group", "all"], "description": "sasa: what covers the surface atoms (default group)" },
            "hb_criterion":  { "type": "string", "enum": ["geometric", "energy"], "description": "hbonds: distance and angle (default) or GFN-FF triple energy" },
            "hb_energy_limit": { "type": "number", "description": "hbonds, energy: a triple counts when its energy is below this, kJ/mol (default 0 = every attractive triple)" },
            "hb_hist_bins":  { "type": "integer", "minimum": 1, "description": "hbonds, energy: bins of the triple-energy histogram (default 40)" },
            "hb_hist_max":   { "type": "number", "minimum": 0, "description": "hbonds, energy: histogram covers 0 down to minus this, kJ/mol (default 20)" },
            "charge":        { "type": "integer", "description": "hbonds, energy: total charge of the system (default 0; a protonated polymer needs its charge)" },
            "threads":       { "type": "integer", "minimum": 1, "description": "hbonds, energy: threads of the GFN-FF evaluation (default 1)" },
            "hb_elements":   { "type": "string", "description": "hbonds: element symbols of donors and acceptors, comma separated (default N,O)" },
            "mass_weighted": { "type": "boolean", "description": "default true" },
            "first_frame":   { "type": "integer", "minimum": 0 },
            "last_frame":    { "type": "integer", "description": "-1 = to the end (default)" },
            "stride":        { "type": "integer", "minimum": 1, "description": "every N-th frame (default 1)" },
            "last_fraction": { "type": "number", "minimum": 0, "maximum": 1,
                               "description": "only the last fraction of the file; overrides first_frame and last_frame" },
            "blocks":        { "type": "integer", "minimum": 1, "description": "blocks for the block error (default 5)" }
          },
          "required": ["path"]
        })JSON");

        const std::function<QString()> workingDirectory = context.workingDirectory;
        spec.handler = [job, workingDirectory](const QJsonObject& args) {
            const QString path = resolveToolPath(args.value(QStringLiteral("path")).toString(), workingDirectory);
            if (!QFileInfo::exists(path))
                return ToolResult::failure(QStringLiteral("no such file: %1").arg(path));

            CurcumaJobRequest request;
            request.command = QStringLiteral("trajprops");
            request.file = path;
            QJsonObject controller = args;
            controller.remove(QStringLiteral("path"));
            request.controller = controller;

            QString error;
            int position = 0;
            const QString jobId = job->start(request, &error, &position);
            if (jobId.isEmpty())
                return ToolResult::failure(error);

            QJsonObject data;
            data.insert(QStringLiteral("status"), position == 0 ? QStringLiteral("started") : QStringLiteral("queued"));
            data.insert(QStringLiteral("job_id"), jobId);
            data.insert(QStringLiteral("file"), path);
            return ToolResult::success(data, QStringLiteral(
                "Started; a long trajectory takes minutes. Ask job_status with job_id \"%1\" and "
                "wait_seconds rather than polling.").arg(jobId));
        };
        add(spec);
    }

    // --- job_status ---------------------------------------------------------
    {
        ToolSpec spec;
        spec.name = QStringLiteral("job_status");
        spec.category = QStringLiteral("compute");
        spec.description = QStringLiteral(
            "Where a calculation stands. With wait_seconds it waits for the answer instead "
            "of returning at once, which is one call rather than a poll every second. "
            "Without a job_id it reports what is running and what is queued.");
        spec.effect = ToolEffect::Read;
        spec.affinity = ToolAffinity::Any;
        spec.paramSchema = schemaFromJson(R"JSON({
          "type": "object",
          "properties": {
            "job_id": { "type": "string", "description": "the job to ask about" },
            "wait_seconds": { "type": "integer", "minimum": 0, "maximum": 300,
                              "description": "wait up to this long for the job to finish (default 0). Waiting once for long costs one round; asking again every minute costs one each time." }
          }
        })JSON");

        spec.handler = [job, store, dispatcher](const QJsonObject& args) {
            const QString wanted = args.value(QStringLiteral("job_id")).toString();
            const int waitSeconds = qBound(0, args.value(QStringLiteral("wait_seconds")).toInt(), 300);

            if (!wanted.isEmpty()) {
                QElapsedTimer clock;
                clock.start();
                QMutexLocker lock(&store->mutex);
                forever {
                    if (store->finished.contains(wanted))
                        return ToolResult::success(resultToJson(store->finished.value(wanted)));

                    // Asked outside the store's lock would be a race with the job
                    // finishing between the two questions; CurcumaJob has its own
                    // lock and never reaches back here, so nesting is safe.
                    const CurcumaJobState state = job->state();
                    const bool running = state.running == wanted;
                    const int queuePosition = state.queued.indexOf(wanted) + 1;
                    if (!running && queuePosition == 0)
                        return ToolResult::failure(QStringLiteral("no job called \"%1\"").arg(wanted));

                    const qint64 left = qint64(waitSeconds) * 1000 - clock.elapsed();
                    if (left <= 0 || (dispatcher && dispatcher->isInterrupted())) {
                        QJsonObject data;
                        data.insert(QStringLiteral("job_id"), wanted);
                        data.insert(QStringLiteral("status"),
                            running ? QStringLiteral("running") : QStringLiteral("queued"));
                        if (!running)
                            data.insert(QStringLiteral("queue_position"), queuePosition);
                        return ToolResult::success(data, running
                                ? QStringLiteral("Still running.")
                                : QStringLiteral("Still queued, number %1.").arg(queuePosition));
                    }
                    // Woken by the finished handler, or by the timeout to re-check
                    // that the job is still there at all.
                    store->arrived.wait(&store->mutex, qMin<qint64>(left, 500));
                }
            }

            const CurcumaJobState state = job->state();
            QJsonObject data;
            data.insert(QStringLiteral("running"), !state.running.isEmpty());
            if (!state.running.isEmpty())
                data.insert(QStringLiteral("job_id"), state.running);
            QJsonArray queued;
            for (const QString& id : state.queued)
                queued.append(id);
            data.insert(QStringLiteral("queued_jobs"), queued);
            QJsonArray done;
            {
                QMutexLocker lock(&store->mutex);
                for (const QString& id : store->order)
                    done.append(id);
            }
            data.insert(QStringLiteral("finished_jobs"), done);
            return ToolResult::success(data);
        };
        add(spec);
    }

    // --- describe_job -------------------------------------------------------
    {
        ToolSpec spec;
        spec.name = QStringLiteral("describe_job");
        spec.category = QStringLiteral("compute");
        spec.description = QStringLiteral(
            "Everything curcuma knows about a command: which modules configure it and every "
            "parameter with its type, default, unit and permitted values. The schema of "
            "run_single_point shows only the handful marked primary; this is the long tail.");
        spec.effect = ToolEffect::Read;
        spec.affinity = ToolAffinity::Any;
        spec.paramSchema = schemaFromJson(R"JSON({
          "type": "object",
          "properties": {
            "command": { "type": "string", "description": "e.g. sp, opt, md, rmsd, analysis" }
          },
          "required": ["command"]
        })JSON");

        spec.handler = [](const QJsonObject& args) {
            const QString command = args.value(QStringLiteral("command")).toString();
            const QJsonObject details = curcumaJobDetails(command);
            if (details.value(QStringLiteral("modules")).toArray().isEmpty()) {
                return ToolResult::failure(
                    QStringLiteral("curcuma has no module registered for \"%1\"; commands with "
                                   "parameters include sp, opt, md, rmsd, analysis, confscan, "
                                   "dock, hessian").arg(command));
            }
            ToolResult result = ToolResult::success(details);
            result.truncated = true;   // it is a listing, not the whole engine
            return result;
        };
        add(spec);
    }

    return added;
}
