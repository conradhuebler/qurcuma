# WP: Wavefunction, electron density and charge colouring

Status: phases 1, 2 and 3 ADDED (🤖 AI-generated, ⚙️ machine-tested; look on screen not confirmed by the operator). Scope: curcuma only (native GFN1/GFN2 and, since phase 3, native ab-initio QM: HF, DFT, HF-3c). No Molden, ORCA or cube.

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
Molden/ORCA, cube export, ESP mapping, GFN spin-polarised orbitals (the GFN file has none), molecular charge for the computed "By Charge" charges (always 0).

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

## Phase 3: native ab-initio QM (Dec 2026)

Wish: orbitals and density for curcuma's own QM methods, not only GFN. Input: curcuma `devel/methods` at `18141b7c` (`external/curcuma`), file spec `docs/WAVEFUNCTION_IO.md` section "Native ab-initio QM", writer `qm_wavefunction_io.cpp`.

### File and conventions (read from curcuma's code)
- `method` "qm"; `basis_set.cartesian_functions`: one entry per cartesian function (atom, type code 0-34 of `GTO::OrbitalType`: s; px py pz; xx yy zz xy xz yz; f and g lexicographic xxx, xxy, xxz, ...), exponents and coefficients. The coefficients hold the primitive norm and the renormalisation of the whole contraction to <phi|phi> = 1 per cartesian function (`basissetparser.hpp` makeOrbital, `qm_integrals.cpp` primitiveNorm/normalizeOrbitalSelfOverlap); centres from the geometry (Angstrom).
- `cartesian_to_spherical`: Q as triplets (rows cartesian, cols the nbf AOs); absent for `-qm.cartesian_d true` or a basis without d. `orbitals`: restricted (occupations 2/0) or `alpha`/`beta` blocks (1/0). No charges. `energy.scf_total_eh` is the SCF energy (D4 and the HF-3c corrections are not in it).

### Reader and evaluation (`src/wavefunction/`)
- Both layouts go into one general form: `CartesianFunction` (powers lx, ly, lz) plus a sparse transform T to the file's AOs; the GFN reader builds T from its spherical d forms. psi = sum_i (T C)_i phi_i, so the grid code knows no angular momentum limit (powers up to 7; curcuma stops at g).
- Cartesian functions with the same centre, exponents and contraction shape (one shell) share one radial sum; screening per group as before.
- Open shell: `OrbitalSet alpha, beta`; densities total, alpha, beta and spin (alpha - beta, drawn with both signs). Restricted: alpha = beta = rho/2, spin 0.
- ECP (def2-ECP from Rb, MINIX-ECP): the core electrons replaced by the ECP are not in the file; `missingCoreElectrons()` = sum Z - charge - electrons, the dock names them. No core density is added (decision: the file holds no core functions, and a model core density would be a second, unchecked source).
- Errors name the missing or wrong piece (no orbitals block, type code out of 0-34, transform shape or entry, missing beta block, unknown method).

### Panel and job
- Methods (single point only, `methodcatalog.h`): hf, hf-3c, lda, pbe, pbe-d4, b3lyp, b3lyp-d4, tpss, tpss-d4, scan, scan-d4. Not offered for MD/Opt (seconds per step, and SimulationWorker passes no basis/threads). The old row "HF-3c (ORCA)" was wrong for this curcuma: `hf-3c` is native, ORCA's is `orca-hf-3c`.
- Charge and spin: honoured; spin > 0 gives UHF/UKS (curcuma `-qm.reference auto`). tpss/scan (and -d4) refuse an open shell (`Honoured::Refused`: field shown, warning, curcuma's error shown).
- Basis: How ▸ Advanced, the 14 built-in names of curcuma's `-basis` PARAM, default def2-SVP; `SimulationConfig::basis` (JSON key `basis`, a recipe keeps it). HF-3c always MINIX.
- Job `wavefunction`: any `methodcatalog::writesWavefunction` method; passes `basis` and `threads` = ideal thread count (curcuma's qm module defaults to 1 thread). Result names basis and basis-function count.
- Size warning at start from `methodcatalog::estimatedBasisFunctions` (rounded def2 counts per element row): above 350 "may take a minute or more", above 1000 "many minutes or hours"; both say that Stop only drops the result.
- Stop: as for GFN. curcuma's QM SCF has no in-process hook either; it polls a `stop` file in the CWD only with `wf_save` (`QMEngine::wfStopRequested`), which would also end an interactive MD, so it is not used.

### Checked (Dec 6, 2026, release build, CPU)
- curcuma CLI built in the scratchpad from `external/curcuma/src/main.cpp` against `release/_deps/curcuma-build/libcurcuma_{core,cap}.a`. 15 files: water RHF/RKS def2-SVP, RHF def2-TZVP (also cartesian, no transform), B3LYP def2-QZVP (f, g), PBE-D4, TPSS, water cation UHF def2-SVP and UB3LYP def2-TZVP, NO radical UHF, HI RHF def2-SVP (def2-ECP, 28 core electrons), caffeine HF, B3LYP def2-SVP and def2-TZVP (494 AOs), HF-3c.
- Independent numpy script (own overlap from 1D Gaussian moments, the file's Q): max |C^T S C - 1| <= 1.2e-12 (caffeine B3LYP/def2-TZVP), <= 2.7e-13 elsewhere; tr(PS) = electrons within 3e-12; stored `scf.density` = sum f C C^T within 4.4e-16 (alpha and beta for open shell); diag(S) = 1 within 9e-16. No inconsistency in curcuma's export found.
- `test_wavefunction` (5 GFN + 5 QM files in `tests/data/wavefunction/`, 515 KB new): analytic export checks per channel (C^T S C <= 4.3e-10 with qurcuma's CODATA-2014 Bohr; the script, with CODATA 2018 as curcuma's QM, gives 1e-14); psi at 40 points (core MO, HOMO, LUMO, both spins) against `<file>.psi.json` from the numpy script <= 2e-11 relative; rho total/alpha/beta <= 6e-8 (float); grid norms of HOMO/LUMO (0.08 Bohr) <= 2.8e-4; spin density integral 1.000000 (water cation); damaged files refused with a naming message. The GFN numbers are those of phase 1.
- Grid integral of the all-electron density is not a check: a uniform grid does not resolve core primitives (O 1s up to 2266 Bohr^-2): 9.990 of 10 electrons on 0.08 Bohr. The isosurfaces at the default values lie far outside the cores.
- `test_curcumajob`: hf water (default def2-SVP, 24 AOs, 10 electrons), UB3LYP water cation def2-TZVP (alpha HOMO 5, beta HOMO 4), tpss open shell refused.
- Headless GUI (kwin_wayland, LD_PRELOAD driver, 32 threads): SP methods list with the eleven QM rows, MD/Opt without; caffeine HF/def2-SVP 3.4 s SCF, E = -675.82477879 Eh, B3LYP 5.6 s, -679.50032781 Eh (both = CLI), HOMO 21 ms (24960 / 26440 triangles), density 27 ms, LUMO; B3LYP/def2-TZVP start shows "About 494 basis functions" (curcuma: 494), Stop dropped it, the next run queued behind it (56 s); water cation UB3LYP/def2-TZVP 0.34 s, E = -75.96693090 Eh (= CLI), alpha/beta gaps, beta list, spin density, TPSS +1/1 warning and refusal; GFN2 caffeine unchanged (27596 / 57672 triangles). Screenshots looked at: caffeine HF and B3LYP HOMO (pi, two signs), density envelope, water cation spin density on O.
- Not checked: the look by the operator; GPU (`-gpu cuda` with wf_save is a counted fallback to the host SCF loop in curcuma); systems above 24 atoms; memory and grid time for def2-QZVP on large molecules; ECP elements in the GUI (only in the test); a saved QM state file reopened in the GUI (the reader is the same as for the job); remote runs; CI (clones curcuma master without the QM writer).
