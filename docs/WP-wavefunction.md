# WP: Wavefunction, electron density and charge colouring

Status: phase 1 ADDED (🤖 AI-generated, ⚙️ machine-tested; look on screen not confirmed by the operator). Scope: curcuma only (native GFN1/GFN2). No Molden, ORCA or cube.

## Goal
1. Run GFN2 with curcuma (`-wf_save state.json`), open the file in qurcuma, see molecular orbitals and the electron density.
2. In the "By Charge" colour scheme, colour atoms by EEQ or SQM (GFN Mulliken) charges, selectable by the user.

## Input
- State file v1: curcuma branch `feature/wavefunction-restart`, `docs/WAVEFUNCTION_IO.md`, writer `xtb_wavefunction_io.cpp`, JSON or CBOR.
- qurcuma parses the file itself (no curcuma API), so reading builds against any `external/curcuma`.

## Use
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

## Phase 2 (next): run from inside qurcuma
Start the GFN2 calculation in qurcuma and show orbitals/density without the CLI. What is needed:
- An `external/curcuma` with the state file (`feature/wavefunction-restart`, now checked out locally at `443df79f`). CI still clones curcuma `master` (CMake `GIT_TAG master`), so code that uses the branch's API breaks CI until the branch is merged; phase 1 does not use it.
- A job that runs `-sp` with `wf_save` into the session directory, like `src/llm/curcumajob.cpp` (in process, own thread) or the calculation runner, then reads the written file with `wfn::readStateFile` and calls `MainWindow::showWavefunction()`. Alternative without a file: `wfn::parseStateDocument` on the JSON that curcuma builds in memory (needs a curcuma call that returns it instead of writing).
- UI entry point: Compute mode (calculation toolbar) or the Orbital dock ("Calculate GFN2 orbitals" for the shown structure), with charge and spin from the simulation settings.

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
- Not checked: the look by the operator, the Display panel's charge rows on screen (the panel was closed in the run), the headset, structures above ~100 atoms (grid time), files written on the GPU, a charge calculation during a running MD.
