# src/: parsers, 3D viewer, simulation GUI, editing

Detail per topic lives in `docs/architecture/`; this file keeps rules and entry points only. Sub-directories: `docks/`, `dialogs/`, `widgets/`, `qml/` (each with its own CLAUDE.md where present).

## Parsing
- VTF (periodic boundary conditions, coarse-grained beads) and XYZ parsers; the VTF `atom` record is parsed keyword-based, not by column. [file-parsers.md](../docs/architecture/file-parsers.md)
- CIF is read by curcuma (`MoleculeFileLoader::load(path, CifOptions)`, `isSupported()` is the one format list); unit cell wireframe and thermal ellipsoids live in `SceneController`. [file-parsers.md](../docs/architecture/file-parsers.md)

## 3D viewer
- Renderer is Qt Quick 3D on the Vulkan RHI (OpenGL fallback). `MoleculeViewer` (`view.*`) is a `QWidget` wrapping a `QQuickWidget` + `SceneController` (`scenecontroller.*`) + `qml/viewer3d.qml`.
- Quick3D `Viewport`/`Camera` are private headers: the camera is axis-aligned, the molecule rotates under `moleculeRoot`, and C++ replicates the projection for picking. [[quick3d-private-headers]]
- `SceneController::schemeColor` is the single colour source for atoms, bonds and overlays; the viewer is the single source of truth for display state, panels only read (`syncFromViewer()`).
- Looks (`look.h`) set colour/material/fog/effects only, never quick toggles.
- VR output (OpenXR, `vrsession.*`, `QURCUMA_HAS_XR`): the headset draws the desktop `SceneController` through mirrored instance tables; not yet tried on the headset. [vr.md](../docs/architecture/vr.md)
- Performance plan: [WP-performance.md](../docs/WP-performance.md). Details: [viewer-scenecontroller.md](../docs/architecture/viewer-scenecontroller.md).
- "By Charge": source EEQ (curcuma GFN-FF) or GFN2 Mulliken (`MoleculeViewer::chargeSource()`), computed by `ChargeWorker` (`chargeworker.*`, own thread, neutral structure) or taken from a matching wavefunction file or the NCI analysis. A composition change drops them, moved atoms keep them until the new ones arrive (`MainWindow::onStructureMaybeChanged`, 1 s poll for MD).

## Analysis overlays
- NCI overlay: free functions in `ncianalysis.*` (`namespace nci`), worker on its own thread, contacts drawn as dashed segments. Tests `test_nci`, `test_nci_gfnff`. [nci-overlay.md](../docs/architecture/nci-overlay.md)
- Wavefunction (curcuma `-wf_save` state file, JSON/CBOR): reader, grid evaluation and marching tetrahedra in `wavefunction/` (no curcuma API; test `test_wavefunction`), `WavefunctionWorker` on its own thread, meshes as `SurfaceGeometry` in `MoleculeModels.qml`. `MainWindow::showWavefunction()` is the one entry point (file, or an in-app run) and only attaches to the shown structure (no reload, camera kept). [WP-wavefunction.md](../docs/WP-wavefunction.md)
- GFN and native-QM files share one in-memory form: cartesian Gaussians of any l plus a sparse transform to the file's AOs (`wfn::CartesianFunction`, `TransformEntry`); the grid code evaluates only that, open shell as `alpha`/`beta` `OrbitalSet`s. A new layout is a reader change only.
- In-app orbitals: task "Single point" with GFN1/GFN2 or a native QM method (`methodcatalog::writesWavefunction`; basis in How ▸ Advanced, threads from Do ▸ Advanced) → `CurcumaJob` command `wavefunction` (`wf_save` to an absolute path in a per-session `QTemporaryDir`, parsed on the job thread); a result for a structure that changed meanwhile is dropped. Stop/Cancel only drops the result: curcuma's SCF (GFN and QM) stops only via a `stop` file in the CWD, which would end an MD too.
- RMSD workspace (`rmsdwidget.*`): reference plus tinted overlays, curcuma `RMSDDriver`. [rmsd-workspace.md](../docs/architecture/rmsd-workspace.md)
- Tracked quantities in the chart (`measurements.*`) are a Qt adapter over curcuma geometry functions; no second implementation here. Test `test_measurements`.

## Interactive simulation
- Calculation panel layout: rows What (task + main setting) / How (method, charge, spin) / Do (▶ ⏸ ⏭ ■ on computer), each with an Advanced toggle; Do sits outside the scroll area and must stay reachable; task kept in `ui/calculation/task` (default SP). [simulation-gui.md](../docs/architecture/simulation-gui.md)
- Calculation panel (`SimulationControlWidget`, tab "Calculation"): one Task combo = `SimulationConfig::Mode` {MD, Opt, SP, MC(disabled)}, JSON `mode` "md"/"opt"/"sp"/"mc" (append only). MD/Opt → `SimulationBackend`; SP → `singlePointRequested` → `MainWindow::startSinglePoint` (`CurcumaJob` "sp" or "wavefunction", local only). [WP-compute-unification.md](../docs/WP-compute-unification.md)
- Methods and solvers per task come from `methodcatalog.h` (capabilities written down once) × curcuma's `MethodFactory::isMethodAvailable`; RFO is not offered (crashes curcuma). A method a task does not offer falls back to GFN-FF with a note. Test `test_recipes`.
- `SimulationWorker` runs curcuma `SimpleMD`/optimizers on its own thread; the GUI sends only parameters that differ from curcuma defaults (run log, `runlog.h`). Recipes (`recipe.h`) never change the system or the thread count. Test `test_recipes`.
- Native ab-initio QM (hf, hf-3c, DFT) runs MD/Opt too: basis and threads go into the controller (`applyQmParams`), `methodcatalog::refusal` stops what curcuma would refuse (meta-GGA open shell) before the start, an interactive QM optimisation converges, then waits (no restart loop of SCFs) until an atom is dragged or Stop is pressed, Stop acts between steps. Test `test_simworker`. [WP section 8](../docs/WP-compute-unification.md)
- One thread setting for in-process work (`SimulationConfig::threads`, 0 = Auto, `methodcatalog::resolvedThreads`, resolved where it runs): MD, Opt, SP/orbitals, charges, NCI. The toolbar's "External threads" only sets `OMP_NUM_THREADS` of an external program. A `threads` key in the `simplemd` block wins over the top-level one, so both are set.
- A stale `stop` file in the CWD aborts curcuma runs at step 0 (and a `wf_save` SCF after one iteration); `SimulationWorker` and the `wavefunction` job remove it at run start.
- Grab force is sticky (held until mouse release, re-read every MD step / Opt iteration).
- Held atoms and bond lengths (MD and Opt), changeable during a local run (`SimulationBackend::setHolds`: MD before the next step, also paused; Opt at a keep-alive restart): one-based texts in `SimulationConfig` (`freezeSelection`, `holdBonds`), parsed only by curcuma's `HoldSelection` via `holdset.h`; MD bonds are exact RATTLE, Opt bonds are springs; a hold set by atom number is dropped when the atom count changes (`SimulationControlWidget::setMolecule`). [WP-hold-atoms-bonds.md](../docs/WP-hold-atoms-bonds.md)
- Reactive GFN-FF (`topology_mode=react`): the viewer draws curcuma's own bond list, the geometric hysteresis is only the fallback.
- Details, walls, thermostat, temperature ramps, charts: [simulation-gui.md](../docs/architecture/simulation-gui.md).

## Lessons
- `*.qlesson.json` bundles structures plus one `SimulationConfig` each; `simConfigToJson/FromJson` is the only lossless round trip. [lessons.md](../docs/architecture/lessons.md)
- Not implemented: pressure as a barostat (Haber-Bosch scenarios use wall volume only).

## Interaction and editing
- Left-drag rotate, right-drag pan, wheel zoom, middle-click reset, click picks, Ctrl/Shift+drag on empty space box-selects (all modes but Measure/Bond-edit), Ctrl+Alt+click on an atom or bond toggles holding it (plain Alt+click is taken by KWin with Alt as window-action key). Interaction modes are one exclusive enum (`None/Edit/Measure/BondEdit/Build`) switched in `setInteractionMode()`; Esc steps back one level.
- WASD/QE rotate the scene (filter in `MainWindow::eventFilter`); active in Edit, in a running simulation, and in View/Measure while the viewport has focus.
- Count-changing edits are single-frame only (`canEditStructure`); undo goes through snapshots.
- [interaction-editing.md](../docs/architecture/interaction-editing.md), [builder.md](../docs/architecture/builder.md) (`buildtools.*`, `fragmentlibrary.*`, `scenefiller.*`; tests `test_buildtools`, `test_scenefiller`).

## Structure sync and UI
- Viewer is the canonical store; atom table and structure editor mirror it, `m_structSyncing` breaks feedback loops, the text mirror pauses during MD.
- One shared `QAction` set serves menu, bar, context menu and command palette. Dock layout and app modes: `docks/CLAUDE.md`. [viewer-ui.md](../docs/architecture/viewer-ui.md)
- Release builds match curcuma's `-march=native` on the qurcuma target (Eigen alignment mismatch caused a double free).

## Status
- All entries in `docs/architecture/` were moved unchanged from this file and are 🤖 AI-generated and ⚙️ machine-tested where a test is named; none is marked operator-tested here.
