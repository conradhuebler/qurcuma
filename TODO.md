# TODO

Open code tasks only, at most 3 lines each. Feature wishes: `docs/ROADMAP.md`. Plans: `docs/WP-*.md`.

## Viewer / performance
- Performance WP P1/P2/P5/P4 open: bond detection still O(N^2) on the GUI thread every MD step; then position-only instancing, adaptive GPU quality, NCI/collisions off-thread. `docs/WP-performance.md`
- Native QM orbitals: not tried on the GPU, above 24 atoms, with ECP elements in the GUI, or for a reopened QM state file; Stop cannot end the QM SCF (minutes for TZVP on 24 atoms). WP-wavefunction phase 3.
- Native QM in MD/Opt (WP-compute-unification section 8): not run over ssh, on the GPU, with ECP elements, above 24 atoms, or with lda/pbe/tpss/scan/-d4 in MD (hf, hf-3c, b3lyp only); the Auto thread rule was tuned before the OpenMP team of the calculating thread was set (`src/blasthreads.h`) and should be re-measured.
- Orbital/density surfaces and the "By Charge" legend: look on screen and in the headset not confirmed by the operator; molecular charge is always 0 for the computed charges.

- Accelerated wavefunction display: fast update on another orbital, another isovalue and structure changes (SCF `-gpu cuda` + `wf_restart` from the last state file, which the job already passes through; grid/mesh on GPU, cache orbitals).
  CPU today: 309 atoms SCF 1.27 s, HOMO grid 0.42 s, density 0.75 s (8.0M points); Cancel cannot stop a running SCF (no in-process stop in curcuma).

## VR
- VR usability (docs/WP-vr-usability.md): try on the headset; tune `Style.walkSpeeds`, `vignetteMaxOpacity`, `zoomRate`, console pitches; check the vignette with both eyes (stereo indexing in `src/qml/VrVignette.vert` is assumed).
- VR Simulation panel (`VrPanelSimulation.qml`) still offers only the four old methods and MD/Opt: no single point, no native QM methods, no hold controls (held atoms are drawn in the headset). Decide whether it follows the Calculation panel. The idle hint names the Calculation panel since Dec 10.

## Simulation
- Periodic container (`wallPotential` pbc) is a stopgap: no minimum image in the non-bonded terms, occupied target is reflected elastically. Curcuma side: `external/curcuma/docs/WP-PERIODIC-NONBONDED.md`.
- Lessons: result/target fields reserved in the schema, not implemented; no barostat, "pressure" is wall volume only.

- Hold atoms and bond lengths (WP-hold-atoms-bonds): look in the GUI and in the headset not confirmed by the operator; checked on butane/GFN-FF only, not with QM, a real ssh server, or a lesson file that carries a hold. Click-to-hold (Ctrl+Alt) not tried by the operator; a live hold change on a remote run needs a protocol message (now: next start).

## Calculation panel (docs/WP-compute-unification.md)
- U4 (host method list, curcuma version in `welcome`), U5 (remote single point/orbitals), U6 (Monte Carlo, needs a curcuma step API), U7 (Hessian) open; the method list ignores the remote host's build.
- Calculation panel: in 2 of 13 headless runs the first GFN2 single point never reported back (panel busy, all threads idle; not reproduced in 8 later runs). ■ cannot clear it when MainWindow holds no job id (`cancelSinglePoint` returns early). WP section 7.
- curcuma (not here): RFO optimiser segfaults; NDDO/EHT ignore charge and spin, GFN-FF gave the neutral energy for water +1; `wf_save` with a method without wavefunction writes nothing silently; `opt.optimizer` has no `enum=`.

## LLM assistant
- Solvent boxes: check the liquid densities in `src/fragmentlibrary.cpp` against a source; `fill_container` and the Fill Container dialog are untested in the GUI.
- Remembered models are stored under `llm/models/<profile>` (was `llm/model/<profile>`); the model is chosen once again after the update.

## Remote
- Remote compute (A controls/visualizes, B computes) and VR: plan in `docs/WP-remote-compute-vr.md`; R0 to R4 are in, next R5 (VR). Open: server method list not shown in the dock; old session directories on B are not cleaned up; reconnect over a real link and "Show results in Remote" are not exercised (real ssh runs between two machines work, Oct 2026).

- Trajectory name: the worker's molecule has no basename, so curcuma writes `.snapshots/.trj.xyz` (hidden) in the working directory, also for local runs with "write trajectory". Give the molecule a name or set the basename.
- Periodic step stalls of GPU GFN-FF MD on the server (urea-water: every 10th step 720 to 840 ms): cause open, work package for the GPU machine in `docs/WP-remote-step-stalls.md`.

## Build / CI
- BLAS in the CI packages (docs/architecture/blas.md): AppImage 283 -> 436 MB with oneMKL; MKL on AMD CPUs runs its generic kernels; all three packages were only started in CI (test binary, not the GUI). Operator: start them on real machines.
- Windows package (Qt DLLs, VC++ runtime) and the macOS build of qurcuma were built in CI but never started on a real machine; the macOS CI job was cancelled without a runner twice (Dec 8).

## Docs / repository
- Qt3D-era docs in `docs/architecture/` (rendering-pipeline, performance-optimization, file-parsers) describe removed code; rewrite or archive.
- 14 test sources lie in the repository root; move to `tests/` together with the CMake paths (one configure, curcuma rebuilds ~10 min).
- `.claude/plan.md` (view presets) is untracked; decide: move to `docs/WP-view-presets.md` or drop.
