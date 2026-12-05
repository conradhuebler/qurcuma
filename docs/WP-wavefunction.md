# WP: Wavefunction, electron density and charge colouring

Status: phase 1 and phase 2 ADDED (🤖 AI-generated, ⚙️ machine-tested; look on screen not confirmed by the operator). Scope: curcuma only (native GFN1/GFN2). No Molden, ORCA or cube.

## Goal
1. Run GFN2 with curcuma (`-wf_save state.json`), open the file in qurcuma, see molecular orbitals and the electron density.
2. In the "By Charge" colour scheme, colour atoms by EEQ or SQM (GFN Mulliken) charges, selectable by the user.

## Input
- State file v1: curcuma branch `feature/wavefunction-restart`, `docs/WAVEFUNCTION_IO.md`, writer `xtb_wavefunction_io.cpp`, JSON or CBOR.
- qurcuma parses the file itself (no curcuma API). Phase 2 works against the local `external/curcuma` at `443df79f` (operator decision, Dec 2026) and may use that branch's API; CI clones curcuma `master`, which has no `wf_save`, and is expected to lag until the branch is merged. Today the code uses only the controller key `wf_save`, so it should still compile against `master` (not tried); at run time such a build reports "curcuma wrote no wavefunction file", and the wavefunction checks of `test_curcumajob` would fail (CI runs no ctest).

## Use
In qurcuma (since Dec 2026, [WP-compute-unification.md](WP-compute-unification.md) U3): Calculation panel > Task "Single point" > "Orbitals and density" > ▶, or Recalculate in the Orbitals dock, or Tools > Calculate Orbitals and Density (also in the command palette); both set the panel to that task and run it. Charge and unpaired electrons come from the Calculation panel. Save State File... writes the result as CBOR or JSON.
```bash
curcuma -sp mol.xyz -method gfn2 -wf_save state.json    # or state.cbor; a relative name goes into the BMT directory
qurcuma state.json                                       # or File > Open Wavefunction..., or a click in the file list
```
Orbitals need a converged, restricted SCF (`wf_orbitals` not false); otherwise only geometry and charges are shown.

## Steps (phase 1)
1. **Reader and evaluation** (`src/wavefunction/`): `wavefunction.*` (parse, Qt JSON/CBOR), `orbitalgrid.*` (AO values with distance screening, ψ_i and ρ = Σ f_i |ψ_i|² on a grid, std::threads over z planes, cancellable), `isosurface.*`.
   - AO order and d transform as in curcuma `xtb_ao_utils.hpp` (p: y, z, x; d: m = -2..+2 from z^l-normalised Cartesian primitives); positions in Bohr for evaluation.
   - Test `test_wavefunction` (ctest `wavefunction`), data in `tests/data/wavefunction/`.
2. **Isosurfaces**: marching tetrahedra instead of marching cubes (six tetrahedra per cube around the main diagonal: no case tables, no ambiguous faces, no cracks; about twice the triangles). Indexed mesh, normals = -grad f. `SurfaceGeometry` (`QQuick3DGeometry`), two per `SceneController` (A = positive lobe or density, B = negative lobe), drawn in `MoleculeModels.qml`; the headset gets copies through `XrSceneBridge`.
3. **UI**: `OrbitalDock` (MO table with energy in eV, occupation and HOMO/LUMO labels; orbital or density; isovalue, kept per mode, default 0.05 / 0.02; grid spacing, default 0.15 Å with 4 Å margin; colours; opacity; show/hide). File > Open Wavefunction..., the file list and `qurcuma <file>` all go through `MoleculeFileLoader` (state file = .json/.cbor that contains "curcuma-wavefunction"); the structure editor gets the geometry as XYZ. `WavefunctionWorker` on its own thread; a new request cancels the running grid; the last field is cached, so a new isovalue only re-runs the mesh.
   - The surfaces are removed as soon as the shown structure is not the file's (other elements, or atoms moved relative to each other; a common shift such as Center only moves them) and come back when it is again.
4. **Charges**: "Charges:" row under "Colors" in the Display panel plus Look > Colour Scheme > Charges From: EEQ (GFN-FF) or GFN2 (Mulliken). `ChargeWorker` on its own thread runs curcuma `EnergyCalculator` (`gfnff`/`gfn2`, 1 thread, neutral); a matching state file supplies its GFN2 charges without a calculation; the NCI analysis' charges are used for their source. Colour scale -1 blue, 0 white, +1 red (legend under the combo), state line with range and sum.
   - A change of composition or atom order drops the charges at once; moved atoms (MD, edit) keep them until the new ones arrive; a 1 s poll of the structure catches MD, which moves atoms without `moleculeUpdated`.

## Phase 2: run from inside qurcuma
- **Job**: `CurcumaJob` command `wavefunction` (`src/llm/curcumajob.cpp`): `EnergyCalculator` gfn1/gfn2 with `wf_save` = absolute path, charge and spin on the molecule, file parsed with `wfn::readStateFile` on the job thread, result carries the `wfn::Wavefunction`. Passes `wf_restart` and `scf_max_iterations` through (warm start later). One job at a time, queued with the assistant's jobs; output goes to the Output dock (LogHub).
- **Files**: per-session `QTemporaryDir` `<tmp>/qurcuma-wfn-XXXXXX`, `<n>-<name>-<method>.cbor`, removed on exit; nothing in the project or a BMT folder. A stale `stop` in the CWD is removed before the run (the SCF polls it only with `wf_save`).
- **Cancel**: drops the result only. curcuma's SCF has no in-process stop; its `stop` file in the process CWD would also end an interactive MD. A new calculation waits for the abandoned one.
- **Attach**: `MainWindow::onWavefunctionJobFinished` calls `showWavefunction(wf, title)` only if the shown frame still matches the computed geometry (common shift allowed); otherwise "structure changed ... dropped". A running simulation refuses the start (atoms move). Unconverged SCF: curcuma's hard error is shown; its state file (no orbitals) stays in the session directory.
- **UI choice**: charge and spin are read from the Simulation panel (one place for MD, optimisation and orbitals), shown read-only in the dock.
- **Not done (fast updates, TODO)**: warm start from the previous state file, `-gpu cuda`, orbitals kept between geometry changes; curcuma writes the converged file twice (after the SCF and with the energy).

## Not in this package
Molden/ORCA, cube export, ESP mapping, spin-polarised orbitals (the file has none), molecular charge for the computed "By Charge" charges (always 0).

## Risks
- The exported basis was never checked externally; the norm test is that check. A failure is reported, not hidden by renormalising.
- Rendering cannot be checked from a plain shell; see the headless GUI route, the operator confirms the look.

## Checked
- Export of curcuma `443df79f` (built in a scratch clone, CPU), analytic overlap from the file's basis (test and an independent numpy script): max |C^T S C - 1| = 1.0e-10 (water GFN2), 3.5e-10 (water GFN1, orthogonalised H 2s), 2.4e-10 (H2S, S 3d), 1.5e-10 (HCl), 3.0e-10 (SiH4), 3.9e-10 (caffeine GFN2, JSON and CBOR), 3.5e-10 (caffeine GFN1), 1.2e-9 (Pt7, Pt 5d/6s/6p); tr(PS) = number of valence electrons within 3e-9. No problem found in the export.
- Grid (0.12 Bohr, 7 Bohr margin), HOMO-1, HOMO, LUMO: max |∫ψ_i² - 1| 5.4e-6 (Pt7), max |∫ψ_iψ_j| 3.8e-7; ∫ρ = 7.999990 (water, 8), 73.999981 (caffeine, 74), 69.999881 (Pt7, 70), 8.000000 (H2S, HCl, SiH4).
- Mesh: sphere of exp(-r²) at 1/e: volume within 6e-4 of 4/3 π r³, closed (every edge in two triangles), all normals outwards; HOMO of caffeine has both lobes.
- `test_instancing_mirror` section 6 (offscreen OpenGL): a sphere mesh through the headset mirror is drawn 84 x 84 px (expected about 83), hidden by setSurfaceShown(false), gone after clearSurfaces().
- `test_instancing_mirror` failed twice in about 20 runs (both directly after a full rebuild; once with a 216 x 153 px green box in section 6, the other time the sections were not logged); 18 runs after that passed. Cause not found.
- GUI, headless `kwin_wayland --virtual` with an LD_PRELOAD driver (caffeine GFN2 state file opened as `qurcuma caffeine.gfn2.json`): Orbitals dock opens with the file, MO table, HOMO selected; HOMO 27596 triangles, LUMO 25760, density 57672 (0.15 Å, 668928 grid points, 17-20 ms per surface); Center keeps the surfaces (recomputed with the new shift); moving one atom by 0.5 Å removes them and shows the note, restoring the geometry brings them back. Screenshots looked at: HOMO as a π orbital with both lobes, density as one closed envelope, charge colours with negative carbonyl O and positive carbonyl C.
- Charges in the GUI: EEQ computed in process (1-14 ms, -0.470 to 0.349 e); GFN2 from the file (-0.443 to 0.303 e); after opening the plain caffeine.xyz the GFN2 charges were computed in process in 20 ms and equal the file's to three decimals.
- Not checked (phase 1): the look by the operator, the Display panel's charge rows on screen (the panel was closed in the run), the headset, files written on the GPU, a charge calculation during a running MD.

### Phase 2 (Dec 2026, release build, 32 cores, CPU)
- `test_curcumajob`: water GFN2 and GFN1 into a `QTemporaryDir`: converged, orbitals, 8 electrons, occupations 8.000000, geometry as sent; H3O+ with charge +1 has 8 electrons; `scf_max_iterations` 2 gives curcuma's "did not converge" and names the state file; a relative `wf_save` is refused; a cancelled queued job never runs; nothing left in the working directory. 400 direct runs without a failure after the runner race fix (`CurcumaJob::start` reaps a finished runner; the queue check waits for the previous thread to end).
- Headless GUI (`kwin_wayland --virtual`, LD_PRELOAD driver, Tools > Calculate Orbitals and Density): dock reachable with nothing loaded; caffeine (24 atoms) SCF 25 ms, HOMO 17 ms, density 18 ms (668928 grid points); 231 atoms (`complex.xyz`, 598 electrons): SCF 0.68 s, file 2.9 MB CBOR read in 14 ms, HOMO 209 ms, density 369 ms (4476854 points, 583544 triangles); 309 atoms (`pep20-peptide.gfnff-min.xyz`, 878 electrons): SCF 1.27 s, 5.7 MB read in 22 ms, HOMO 416 ms, density 743-755 ms (8032014 points, 728316 triangles).
- In the same runs: atoms and camera (rotation, distance, pan) unchanged after the result was attached; moving an atom during the SCF drops the result with the message; Cancel during the SCF, then Calculate again: queued behind the abandoned run, then shown; Save State File as JSON (24.6 MB for 309 atoms) reads back with the same electrons and coefficients (max |ΔC| = 0). Screenshots looked at: caffeine HOMO in the window and in the export (π orbital, two signs), peptide density as one envelope.
- Not checked (phase 2): the look by the operator, GFN1 and charged/open-shell systems in the GUI (only in the test), a calculation next to a running assistant job, CI against curcuma `master`, memory use for large systems.
