# TODO

Open code tasks only, at most 3 lines each. Feature wishes: `docs/ROADMAP.md`. Plans: `docs/WP-*.md`.

## Viewer / performance
- Performance WP P1/P2/P5/P4 open: bond detection still O(N^2) on the GUI thread every MD step; then position-only instancing, adaptive GPU quality, NCI/collisions off-thread. `docs/WP-performance.md`
- "By Charge" colouring: charges only arrive as a side product of the NCI analysis (current frame). Decide source: GFN-FF EEQ directly, or from calculation/files.

## VR
- VR usability (docs/WP-vr-usability.md): try on the headset; tune `Style.walkSpeeds`, `vignetteMaxOpacity`, `zoomRate`, console pitches; check the vignette with both eyes (stereo indexing in `src/qml/VrVignette.vert` is assumed).
- Idle hint `vr.simulation.hintIdle` ("MD or Opt starts with the Simulation dock's settings.", `src/qml/VrPanelSimulation.qml`) is outdated once the Calculation panel (branch feature/wavefunction-display) is in main: update the text and both `.ts` files there.

## Simulation
- Periodic container (`wallPotential` pbc) is a stopgap: no minimum image in the non-bonded terms, occupied target is reflected elastically. Curcuma side: `external/curcuma/docs/WP-PERIODIC-NONBONDED.md`.
- Lessons: result/target fields reserved in the schema, not implemented; no barostat, "pressure" is wall volume only.

## LLM assistant
- Solvent boxes: check the liquid densities in `src/fragmentlibrary.cpp` against a source; `fill_container` and the Fill Container dialog are untested in the GUI.
- Remembered models are stored under `llm/models/<profile>` (was `llm/model/<profile>`); the model is chosen once again after the update.

## Remote
- Remote compute (A controls/visualizes, B computes) and VR: plan in `docs/WP-remote-compute-vr.md`; R0 to R4 are in, next R5 (VR). Open: server method list not shown in the dock; old session directories on B are not cleaned up; reconnect over a real link and "Show results in Remote" are not exercised (real ssh runs between two machines work, Oct 2026).

- Trajectory name: the worker's molecule has no basename, so curcuma writes `.snapshots/.trj.xyz` (hidden) in the working directory, also for local runs with "write trajectory". Give the molecule a name or set the basename.
- Periodic step stalls of GPU GFN-FF MD on the server (urea-water: every 10th step 720 to 840 ms): cause open, work package for the GPU machine in `docs/WP-remote-step-stalls.md`.

## Docs / repository
- Qt3D-era docs in `docs/architecture/` (rendering-pipeline, performance-optimization, file-parsers) describe removed code; rewrite or archive.
- 14 test sources lie in the repository root; move to `tests/` together with the CMake paths (one configure, curcuma rebuilds ~10 min).
- `.claude/plan.md` (view presets) is untracked; decide: move to `docs/WP-view-presets.md` or drop.
