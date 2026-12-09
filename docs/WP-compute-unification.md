# WP: One calculation panel (task, method, solver, where)

Status: U0-U3 implemented (🤖 AI-generated, ⚙️ machine-tested, not operator-tested; Dec 2026), panel redesign What/How/Do done (section 7, same labels), native QM in MD/Opt and one thread setting (section 8, same labels), U4-U7 open; see section 6. Basis of the inventory: qurcuma `feature/wavefunction-display` at `5bb4935`, curcuma `external/curcuma` at `443df79f`. Sections 1-5 describe the state before U0.

## Goal
The orbitals got their own Calculate button next to the simulation controls. Replace the separate start paths with one panel: task (MD, OPT, SP, MC), a method list filtered by task, solver for OPT, charge/spin, "Compute on", Run/Stop. Then list what curcuma can do that qurcuma does not offer, locally or remotely.

How it was checked: qurcuma and curcuma code read. curcuma behaviour was **run** with a `curcuma` binary built in a scratch directory from `external/curcuma/src/main.cpp`, linked against qurcuma's own `release/libcurcuma_core.a` (same USE_* options), CUDA plugin from `release/`. The old `release/_deps/curcuma-build/curcuma` (Sep 11) does not start (`libopenblas.so.0` missing). [RUN] = ran, [CODE] = read only.

## 1. Where a calculation starts today

| Entry point | Task | Code that runs it | Local / remote |
|---|---|---|---|
| Simulation dock ▶ / ⏭ (`simulationcontrolwidget.cpp:951` Mode MD/Opt) | MD, OPT | `startWithConfig` → `createBackend()` (`:1704`) → `LocalBackend` = `SimulationWorker` (curcuma `SimpleMD`, `OptimizerFactory`) or `remote::RemoteBackend` | both |
| Builder "Clean up" (`mainwindow.cpp:5310`) | OPT, 50 steps | `startQuickOptimization(50)`, same backend | both |
| Recipes, lessons | MD/OPT config | set the dock config, then ▶ | both |
| Orbitals dock "Calculate", Tools ▸ Calculate Orbitals and Density | SP + `wf_save` (gfn1/gfn2) | `MainWindow::startWavefunctionCalculation` (`mainwindow.cpp:6944`) → `CurcumaJob` `wavefunction` → `WavefunctionWorker` (grid, mesh) | local only |
| "By Charge" colouring (automatic) | SP charges (EEQ via gfnff, GFN2 Mulliken) | `ChargeWorker` (`chargeworker.cpp:34`), neutral, 1 thread | local only |
| Interactions dock "Analyse current frame" | SP + NCI | `NciAnalysisWorker` (`EnergyCalculator` gfnff/gfn2) | local (live HB/XB contacts do stream from a remote MD) |
| RMSD / Align tab | RMSD | curcuma `RMSDDriver` | local only |
| Compute mode toolbar (Program / command / Threads / Start, `mainwindow.cpp:343`) | anything, free text | `CalculationRunner` = `QProcess` of an external curcuma, xtb or ORCA executable | local only |
| Assistant `run_simulation` (`tools_simulation.cpp:399`) and steering tools | MD, OPT | the dock's `startRun` → same backend | both |
| Assistant `run_single_point`, `job_status`, `describe_job` (`tools_compute.cpp:178`) | SP (any method string, curcuma's `sp` schema) | `CurcumaJob` `sp` (`curcumajob.cpp:143`) | local only |
| Script dock | whatever its `tool(...)` lines call | the same tools via `ToolDispatcher` (approval applies) | as the tool |
| File context menu ▸ ORCA vibration | view an ORCA Hessian | `orcaPlotVib` → `orca_pltvib` | local only |

Notes:
- `CurcumaJob` knows `sp`, `rmsd` and `wavefunction` (`curcumajob.cpp:117-121`, `:356`). SP therefore exists in qurcuma, but only the assistant can start it.
- Charge and spin for the orbitals are already read from the Simulation panel (WP-wavefunction phase 2), so in practice that panel already serves three tasks.
- **The OPT solver combo already exists**: `m_optimizerCombo` (`simulationcontrolwidget.cpp:506`) offers Auto, LBFGS++, native L-BFGS, DIIS, RFO and ANCOpt, plus Max iterations. Since `fa7c95f` (Apr 2026) these rows appear only in Optimization mode (`:2193`), at the bottom of the Method group under the Compute-on, server-command and trajectory rows, which makes them easy to miss. Every value reaches a real curcuma optimiser (`parseOptimizerType` accepts `native_diis`/`native_rfo`; all five types are registered in `optimizer_factory.cpp:41`) [CODE].
- The method combo is a fixed list of four: GFN-FF, UFF, GFN2, GFN1 (`:392-396`).
- The compute-toolbar completer offers `align`, `cluster`, `convert`, `docking`, `energy`, `geometry`, `md-analysis`, `reactive` and `traj-rmsd`, none of which is a key of curcuma's `CAPABILITY_REGISTRY` (`main.cpp:2416`). `sp`, `casino`, `hessian` and `confsearch` are missing from it. Leading `--` is fine: curcuma strips every leading dash (`main.cpp:2907`) [RUN `--sp`].

## 2. curcuma inventory (qurcuma's build: USE_XTB/TBLITE/GFNFF/ULYSSES/D3/D4 OFF, USE_CUDA ON)

### Tasks (verbs, `main.cpp:2416-2500`)
| Verb | Class (in `libcurcuma_core`) | State |
|---|---|---|
| sp | `EnergyCalculator` (driver `executeSinglePoint` lives in main.cpp) | complete [RUN] |
| opt | `Optimization::OptimizationDispatcher::optimizeStructure` | complete [RUN], except RFO, see below |
| md | `SimpleMD` | complete [RUN] |
| casino | `Casino` (`src/capabilities/casino.*`) | plain NVT Metropolis MC works with every method [RUN gfnff, uff, gfn2: ethanol, 200 steps, acceptance 0.535 with uff]. Stubs [CODE]: bias/umbrella/metadynamics (`calculateBiasPotential` returns 0, `casino.cpp:888`), pivot/chain moves fall back to single-atom moves (`:710`), and the "local energy update" calls `setMolecule()` on every step (`:598-620`), so GFN-FF rebuilds its topology and gfn2 ran 401 SCFs for 200 steps [RUN]. |
| hessian | `Hessian` | frequencies and thermochemistry [RUN water gfnff: 1674, 3797, 3813 cm⁻¹] |
| confsearch, confscan, confstat, confgen | `ConfSearch`, `ConfScan`, ... | conformer search, filter and statistics [CODE] |
| rmsd, compare, rmsdtraj, dock, nebprep, nebmd, activelearn, analysis/traj/hbonds/nci/... | yes | qurcuma uses only `RMSDDriver` |
| interaction | main.cpp only, no class | E(AB) − E(A) − E(B) |

Not present: a reaction-coordinate scan, an electric field, a `-freq` alias.

### Methods (`MethodFactory::methodTable()`, `method_factory.cpp:635-708`; `curcuma -methods` [RUN])
| Method | MD/OPT (gradient) | SP | Orbitals (`wf_save`) | Charges | Charge/spin honoured | GPU | Solvation |
|---|---|---|---|---|---|---|---|
| gfn2, gfn1 | yes | yes | **only these two** (CPU and CUDA) [RUN] | Mulliken [RUN] | yes; `spin` = unpaired electrons, real UHF only with `xtb.spin_polarization` [RUN] | cuda (rocm/vulkan not built) [RUN cuda] | alpb, gbsa, cosmo, cpcm, cpcmx [RUN alpb, cosmo] |
| gfnff (also gfnff-fast, xtb-gfnff → native) | yes | yes | no | EEQ [RUN] | **water with charge +1 gave the neutral energy plus "Charge sum = 0" warnings** [RUN, one system only] | cuda [RUN] | alpb [RUN] |
| uff, uff-d3, qmdff | yes | yes | no | zeros [CODE] | n/a | no (silently CPU) | no |
| pm3, am1, mndo, pm6 (native NDDO) | yes | yes | no | empty at `-sp` [RUN] | **ignored**: a cation gives the neutral energy (`nddo.cpp:331-374`) [RUN] | no (silently CPU) | **no** (`-solvent` without effect) [RUN] |
| eht | **no gradient** (`eht_method.h:68`) | yes | no (orbital energies only) | zeros | ignored [RUN] | no | no |
| cg, cg-lj, deltaml | coarse-grained beads / needs a ΔML model | — | — | — | — | — | — |
| ipea1, tblite-*, xtb-gfn*, ugfn2 + Ulysses, d3, d4 | **not compiled**: `-method xtb-gfn2` → "not available in this build", exit 1 [RUN] | | | | | | |
| orca, hf-3c, b97-3c, r2scan-3c, pbeh-3c | need an `orca` executable at run time (not found here) | | | | | | |

`wf_save` with pm3, eht or gfnff is accepted without a warning and writes nothing [RUN].

Update Dec 6, 2026 (curcuma `devel/methods` 18141b7c, [WP-wavefunction.md](WP-wavefunction.md) phase 3): the native ab-initio methods (hf, hf-3c, lda, pbe, b3lyp, tpss, scan, -d4 names) write `wf_save` with orbitals too and are offered for the single point; `hf-3c` is native in this curcuma (ORCA's is `orca-hf-3c`).

### Optimisers
- Parameter `opt.optimizer` (flat `-optimizer`), default `auto`. `auto` is **always LBFGS++** (`optimizer_factory.cpp:63`). Unknown names fall back to lbfgspp with a warning. The PARAM has no `enum=`, so the registry cannot fill a combo. `OptimizerFactory::getAvailableOptimizers()` returns the list at run time.
- [RUN] ethanol gfnff:

| Optimiser | Steps | Final gradient norm (Eh/Bohr) |
|---|---|---|
| auto / lbfgspp | 19 | 5.5e-5 |
| lbfgs | 14 | 2.1e-4 |
| ancopt | 8 | 1.9e-4 |
| diis | 28 | 4.2e-3 (stopped above the threshold, reason not checked) |
| **rfo** | — | **signal 11** (gfnff and gfn2); reproduced: curcuma's signal handler exits with 1 |

- Convergence: `convergence_preset` loose|normal|tight|verytight, `energy_threshold` 0.1 kJ/mol, `gradient_threshold` 5e-4, `rmsd_threshold`, `max_iterations` 5000, `convergence_count`. Solver-specific parameters: `lbfgs_*`, `diis_*`, `rfo_lambda`, and the `ancopt` module (`maxdispl`, `hlow`, `model_hessian`, ...) [CODE].

### Parameters useful to a GUI
- Global (`global_params.h:34-58`): `charge`, `spin` (unpaired electrons), `threads`, `gpu` none|cuda|rocm|vulkan, `gpu_device`, `gpu_strict`.
- SCF (`scf`): `scf_threshold`, `scf_max_iterations`, `scf_damping`, `scf_allow_unconverged`. xTB: `wf_save`, `wf_restart`, `wf_orbitals`, `solvent`, `solvent_model`, `spin_polarization`, `scf_guess`.
- Registry: `ParameterRegistry` has tier, `allowed`, unit, min/max and `relevantWhen` per parameter (qurcuma's "All parameters" tab and the assistant schemas already use it). There is no single JSON export; methods come from `MethodFactory::methodTable()` (`available()` per build), optimisers from `getAvailableOptimizers()`.

## 3. Gap matrix (S supported, P partial, M missing)

| Feature | curcuma | qurcuma local | qurcuma remote | Where |
|---|---|---|---|---|
| MD | S | S | S | whole `SimulationConfig` in `start` (`remotebackend.cpp:384`) |
| OPT + solver, freeze, single shot | S (RFO crashes) | S (RFO offered) | S | `cfg.optimizer` |
| ⏭ single step | — | S | P: each click starts a new ssh tunnel and server (`remotebackend.cpp:104-124`) | |
| SP from the GUI | S | **M** (assistant only) | M | `CurcumaJob` is in-process |
| Orbitals / density | S (gfn1/gfn2) | S | M: no task, `wf_save` refused as a path (`protocol.cpp:355`), no server→client file kind (3 removed) | |
| Charges (EEQ / GFN2) | S | S (automatic) | computed locally on the received frames | `ChargeWorker` |
| NCI analysis | S | S | P: live contacts in frames, analysis local | |
| MC (casino) | P | M | M | |
| Hessian / frequencies / IR | S | M (ORCA files only) | M | |
| Conformer search / scan | S | M (toolbar text only) | M | |
| Solvation (ALPB/GBSA/CPCM) | S (gfn1/2, gfnff) | P: "All parameters" tab only | P: as `mdExtraParams`, not checked | |
| Methods beyond the four | S (NDDO, EHT, UFF-D3, QMDFF) | M in the panel; the assistant SP takes any name | M | `simulationcontrolwidget.cpp:392` |
| Method list from the build / host | S (`methodTable`) | M (fixed) | M (`welcome` sends only threads and GPU backends, `serversession.cpp:121`) | TODO.md "Remote" |
| curcuma version check | — | — | M (WP-remote-compute-vr.md:40) | |
| GPU choice | S | S | S (per-host list) | |
| Threads | S | S since section 8 (Do ▸ Advanced, Auto) | S (server resolves on its cores) | |
| Charge / spin | S (see method table) | S, but not checked against the method | S | |
| External work (`externalWork`) in the live state | — | S | M: not encoded in frames (`protocol.cpp:154-220`) | |
| Assistant SP / scripts / compute toolbar | — | S | M (always local) | |
| Results back | — | files local | session directory on B, reached only through SFTP "Show results in Remote" | |

## 4. Proposed panel

The Simulation tab becomes the **Calculation** tab. The dock `objectName` stays, the tab name changes. One Task combo replaces the Mode combo.

```
┌ Calculation ─────────────────────────────────────────────┐
│ Task:    [ Molecular dynamics       ▾]  [Recipe ▾]       │
│          Molecular dynamics | Geometry optimisation |    │
│          Single point | Monte Carlo (experimental, off)  │
│ Method:  [ GFN2-xTB                 ▾]  ⓘ                │
│          (only methods compiled in AND usable for task;  │
│           ⓘ: gradient / orbitals / charge honoured)      │
│ Solver:  [ L-BFGS++ (auto)          ▾]   ← OPT only      │
│ Charge: [ 0 ]  Unpaired e⁻: [ 0 ]  ⚠ ignored by PM3      │
│ ── SP only ──────────────────────────────────────────    │
│ gfn1/gfn2: orbitals and density, always  [ ] Save state…  │
│ ── where ────────────────────────────────────────────    │
│ Compute on: [ This computer ▾ ] [+][✎][−]   GPU: [CUDA▾] │
│ ▶ Run   ⏸   ⏭   ■ Stop     ● Running   E = −5.0703 Eh    │
├──────────────────────────────────────────────────────────┤
│ MD: temperature, time step, steps, thermostat …          │
│ OPT: max iterations, convergence preset / thresholds,    │
│      hold atoms                                          │
│ SP:  result block: energy, charges → "By Charge",        │
│      HOMO/LUMO gap, link "Show in Orbitals panel"        │
│ ▸ Advanced (server command, server trajectory, solvent,  │
│   SCF, all parameters …)                                 │
└──────────────────────────────────────────────────────────┘
```

Rules:
- **Method filter**: a small qurcuma table (method → gradient, orbitals, charge honoured, GPU, solvation) intersected with `MethodFactory::methodTable()[i].available()`, or, for a remote host, the host's list (WP U4). MD/OPT/MC need a gradient (no EHT). "Orbitals" needs gfn1/gfn2. cg/deltaml are hidden. A remembered method that is not allowed falls back to GFN-FF and says so in the status line.
- **Solver**: values from `getAvailableOptimizers()` (with qurcuma labels). RFO stays hidden until curcuma fixes the crash. "Auto" is labelled "L-BFGS++ (auto)" because that is what curcuma does.
- **Charge/spin**: one place for every task, as today. A warning icon appears when the method ignores charge/spin (NDDO, EHT; GFN-FF still to be clarified in curcuma).
- **Run/Stop**: MD/OPT behave as today. SP: ▶ starts the job and ■ drops the result (curcuma has no in-process stop for the SCF, WP-wavefunction). ⏸/⏭ are disabled. MC: ▶/■ (⏸ only once there is a step callback).
- **Routing** (one `startTask(cfg)`): MD/OPT → `SimulationBackend` (local/remote, as now). SP/orbitals → `CurcumaJob` locally, a server job remotely (U5). Charges and NCI keep their automatic workers, because they are display aids and not tasks.
- **Orbitals dock**: becomes a viewer. Its top box keeps source and status ("from file x", "from run 3, GFN2, 25 ms"), Save State File, and a **"Recalculate"** button that sets Task = SP + Orbitals with the dock's method and runs the panel (one code path, no own method combo). Tools ▸ Calculate Orbitals and Density does the same.
- **App modes**: Explore shows Project + Structure, as now. Teaching and Compute show the Calculation tab in front, as the Simulation tab is today. The free-text Calculation toolbar remains Compute-only for external programs, with the completer fixed to curcuma's real verbs. Lessons keep `mode` in JSON (`simConfigToJson`); `task` is added, and old files read as MD/OPT.
- **Assistant**: `run_simulation` gets `task` (or `run_single_point` moves under the same config), and the method/optimizer enums come from the same filtered list.
- **MC** needs:
  - (curcuma) a per-step callback or a stepwise API like `SimpleMD`, and energy updates without `setMolecule()` per step;
  - (qurcuma) `Task::MonteCarlo` in `SimulationWorker` with frames, an acceptance-rate chart, and the parameters step size, temperature, move type and strategy.
  - Until then, an interim option is to run `Casino` as a job and load `casino_trajectory.xyz` when it ends. Bias/umbrella stay hidden while they are stubs.

## 5. Work packages (in order)

| WP | Content | Size | Risk |
|---|---|---|---|
| U0 | Quick fixes: hide RFO; move the Solver row directly under Method; fix the toolbar completer verbs; encode `externalWork` in frames | S | low (frame change = protocol version bump) |
| U1 | `SimulationConfig::Task` {MD, Opt, SP, MC}; Task combo replaces Mode; `startTask` routes SP to `CurcumaJob`; SP result block; Run/Stop rules; lesson/recipe JSON compatibility; tests (`test_recipes`, lesson round trip) | M | medium: lessons, recipes and the assistant read `mode` |
| U2 | Method catalogue: build list (`methodTable`) × qurcuma capability table; filtered combo, charge/spin warning; assistant enums from it | M | low |
| U3 | Orbitals into the panel: SP with gfn1/gfn2 → existing `startWavefunctionCalculation` path; Orbitals dock becomes viewer + Recalculate | S-M | low (path exists and is tested) |
| U4 | Remote capabilities: `welcome` carries curcuma version/commit, available methods and optimisers; panel filters by host; version warning | S-M | low (protocol version bump) |
| U5 | Remote SP/orbitals: server runs a `CurcumaJob` with `wf_save` forced into the session directory; returns energy/charges as JSON and the state file as a new binary kind (4, not 3) | M-L | medium: file size (5.7 MB CBOR at 309 atoms), cancel |
| U6 | MC: curcuma step API + performance fix (curcuma repo), then the qurcuma worker task and UI | L | high, depends on curcuma |
| U7 (optional) | Hessian task: frequencies table, mode animation, IR stick spectrum (ROADMAP "Normal Mode Analysis") | L | medium |
| — | Remote ⏭: reuse the session instead of a new tunnel per click | S-M | medium |

Changes needed in curcuma's repository (not qurcuma's): the RFO segfault; charge/spin ignored by NDDO/EHT (and GFN-FF on the water test); a warning when `wf_save` is given to a method without wavefunction; `enum=` on `opt.optimizer`; the Casino items under U6.

## 6. Status of U0-U3 (Dec 2026)

Operator decisions: tab renamed "Calculation"; the Orbitals dock is a viewer with "Recalculate"; every compiled-in method is offered and those unsuitable for the task are hidden; RFO hidden, warning when the method ignores charge/spin; remote SP/orbitals later (U5); MC visible but disabled; Hessian later; external-program toolbar kept; no thread setting yet.

Done:
- U0: Solver row directly under Method, RFO not offered (a stored `native_rfo` falls back to auto with a note), "Auto" labelled "L-BFGS++ (auto)"; toolbar completer = curcuma's `CAPABILITY_REGISTRY` verbs with one dash (`methodcatalog::curcumaVerbs`, hand-copied: the registry is in curcuma's `main.cpp`); frames carry `externalWork` (flag 8, `kProtocolVersion` 2).
- U1: `SimulationConfig::Mode` gained `SinglePoint`, `MonteCarlo` (the task; enum name kept to avoid churn). JSON keeps the one key `mode` ("md"/"opt"/"sp"/"mc"): a separate `task` key would let an older recipe's `mode` and a new `task` disagree. Old files read as before; an older qurcuma reads "sp"/"mc" as MD. Task combo replaces Mode; SP runs `CurcumaJob` "sp" (now with charge/spin, charges and, where curcuma reports orbital energies, the gap), for gfn1/gfn2 always "wavefunction" (no switch, operator decision); ▶ starts, ■ drops the result, ⏸/⏭ disabled; result block under the task. The server refuses an SP/MC `start`.
- U2: `src/methodcatalog.h`: capabilities per method (gradient, orbitals, charge/spin honoured, external program) × `MethodFactory::isMethodAvailable`. MD: gradient and no external program; Opt: gradient; SP: all, with orbitals GFN1/GFN2 only; cg/deltaml/d3/d4 never. A method the task does not offer falls back to GFN-FF (or the first entry) with a note. Warning line under Unpaired electrons. The assistant's `run_simulation` method enum = methods with a gradient (`methodValues()`), solver enum = offered solvers.
- U3: Orbitals dock: method combo and Calculate removed; "Recalculate (GFN2)" sets the panel to SP + orbitals with the shown method and presses ▶ (`MainWindow::recalculateOrbitals`); Tools > Calculate Orbitals and Density does the same.

Checked: release build without warnings in qurcuma sources; ctest `-L qurcuma` 17/17 (new: `recipes` with task JSON and catalogue checks, `remote_protocol` with `externalWork`); `test_curcumajob` (GFN2 H3O+ SP: -5.219157 neutral vs -5.083447 Eh with charge +1); `test_remote_loopback` (incl. the refused SP start), `_reconnect`, `_ssh`, `_hosts` pass. Headless GUI (kwin_wayland, LD_PRELOAD driver, caffeine): tab/dock titles, task list with MC disabled, method lists per task (MD/Opt: 10 methods, SP: + EHT, orbitals: GFN2/GFN1), solver list, rows per task, PM3/GFN-FF warnings, EHT→MD fallback note, plain SP PM3 +1 and GFN2, SP + orbitals with surface (27596 triangles), Recalculate from MD, Tools action, ■ during a queued SP, MD 200 steps and ANCOpt via `startRun`, a stored `native_rfo` replaced by auto.

Not checked: the look on screen by the operator; a lesson file or user recipe from before this change opened in the GUI (only the JSON functions are tested); ORCA/TBLite/xtb rows (not compiled here); QMDFF without parameters (offered, expected to fail at run time); remote runs over real ssh; VR panel; the assistant driven by a model. The plain SP shows no HOMO-LUMO gap for GFN2: `EnergyCalculator::Energies()` came back without orbital energies (the orbital path shows it).

## Open decisions (operator)
1. Rename the tab "Simulation" → "Calculation" (only the visible text; the dock name stays)?
2. Orbitals dock: keep a "Recalculate" button that drives the panel (proposed), or remove every start button there?
3. Method list: every compiled-in method with warnings (NDDO, EHT, QMDFF, UFF-D3), or a curated list for teaching with "more…"?
4. Should SP/orbitals run remotely at all (U5)? Locally a 309-atom GFN2 SCF takes 1.3 s; remote mainly pays off for GPU or large systems. File return via the protocol (proposed) or SFTP only?
5. MC: wait for a curcuma step API (live view), or ship the batch interim (trajectory at the end)?
6. Hessian/frequencies as a fifth task now, or later (U7)?
7. Compute toolbar with external programs: keep it as the expert path (proposed), or fold curcuma verbs into the panel?
8. Threads: expose a thread count in the panel (local and remote)? Done in section 8 (operator request, Dec 9).
9. Who fixes the curcuma findings (RFO, charge handling, `wf_save` warning), and should qurcuma hide/warn meanwhile (proposed)?

## 7. Panel redesign: What / How / Do (Dec 2026)

Why: picking SP, then a method, then scrolling back up to ▶ was cumbersome. Approved design: three rows top to bottom, each with its own Advanced toggle, then result/status. Code: `src/simulationcontrolwidget.*` (`createWhatBlock`, `createHowBlock`, `createDoBar`, `createDoAdvanced`, `createResultArea`), `methodcatalog::usesCharge/usesSpin`.

Where each former control went:

| Former place | Control | Now |
|---|---|---|
| top row | Task, Recipe | What row |
| Method group | Method | How row |
| Method group | Solver (Opt) | What row, beside the task |
| Method group | Max iterations (Opt) | What ▸ Advanced |
| Method group | Charge, Unpaired electrons, warning line | How row; field hidden where the method ignores it, a non-zero hidden value is named with "Set to 0" |
| Method group | Compute on, + ✎ − | Do row ("on ..."), own line when narrow |
| Method group | Server command, server trajectory | Do ▸ Advanced, only for MD/Opt on another computer |
| button row | ▶ ⏸ ⏭ ■ | Do row (outside the scroll area) |
| button row | 💾 ↩, state pill, ● Modified | result area, first line |
| top | Speed, Snapshot every | Do ▸ Advanced |
| top | status line, Show results in Remote | result area |
| MD Parameters | thermometer, Total steps | What row (MD) |
| MD Parameters | Thermostat, Coupling, Andersen p, NH chain, Time step | What ▸ Advanced (MD) |
| MD sections | Temperature Ramp, Temperature Regions, RATTLE, RMSD Metadynamics, Confinement Walls | What ▸ Advanced (MD), unchanged |
| Advanced | H mass factor | What ▸ Advanced (MD) |
| Advanced | Gradient tol, Energy tol, Hold atoms, Keep parameters while dragging | What ▸ Advanced (Opt) |
| Advanced | Topology (GFN-FF) | How ▸ Advanced |
| Reactive Topology group | its six fields | How ▸ Advanced (MD, GFN-FF, Reactive) |
| Advanced | GPU, Write .trj.xyz, Performance analysis | Do ▸ Advanced |
| Interactive Grab section | strength, stiffness, α, shells | Do ▸ Advanced |
| Single point group | note | What row (SP): what it gives with this method; long text as tooltip |
| Single point group | result, Show in Orbitals panel | result area |
| Reaction Events group | table, Snapshot on event, Clear | result area |

Decisions taken during the work (not in the approved design): the task the operator picks is remembered (`ui/calculation/task`), lessons/recipes/Recalculate/menus do not change the remembered value; a grey summary line next to the task names what its Advanced part holds (thermostat, time step, switched-on features; Opt: iterations, gradient, held atoms); the thermometer stays visible for MD (it is the live control); Speed moved into Do ▸ Advanced (it stays editable during a run); the expand state of each Advanced part is remembered; below 400 px the toggles show their arrow only; an Advanced toggle is hidden when its part is empty (SP: all three; How: everything but GFN-FF with MD/Opt).

Checked (headless kwin_wayland, LD_PRELOAD driver, caffeine, release build, scratch screenshots): start-up without settings is SP; task remembered across a restart; toggles per task/method; ▶ inside the dock in every state, including all parts open at 429×360 (the narrowest the dock allows: the RMSD tab needs 597 px and was removed for that test only; All parameters needs 423 px; the panel alone needs 238 px closed, 338 px all open); computer combo on its own line when narrow; PM3 with +1/2 hides both fields and names them, GFN-FF shows charge with the "may ignore" warning and hides spin, "Set to 0" clears only hidden values; GFN2 SP with orbitals and gap; Orbitals Recalculate from MD/GFN-FF; MD 400 steps from ▶ with a live temperature change (slider → `temperatureChanged`), ⏸ and resume; `simConfigToJson` → `applyConfig` → `simConfigToJson` identical for MD (walls, ramp, Andersen, H mass), Opt (ANCOpt, 77 iterations, heavy atoms) and SP (PM3 +1); recipe "Quick relax"; assistant `run_simulation` (opt) and `run_single_point`/`job_status`; server rows shown for MD on a saved computer, hidden for SP and for this computer. ctest `-L qurcuma` 17/17 (`recipes` gained the field rules).

Not checked: the look by the operator; a real remote run; the VR panel (its commands go through the same public functions, `setMethod`/`setTemperature`/`onStartClicked`, which were not changed); a lesson file opened in the GUI (only the JSON round trip); the font/theme on other desktops. In 2 of 13 driver runs the first GFN2 single point never reported back (panel stayed busy, every thread idle); not reproduced in the 8 runs after that, cause not found (TODO).


## 8. Native QM in MD/Opt, one thread setting (Dec 2026)

Wish (operator): MD and optimisation with curcuma's native ab-initio methods "for testing, even if one rarely needs it"; a thread setting for the calculations qurcuma runs itself, separate from the toolbar box. Basis: curcuma `master` `767e7093` (`external/curcuma`), qurcuma `feature/wavefunction-display` after `ef863b1`.

### What curcuma offers [CODE]
- Every native QM row has an analytic gradient: RHF/RKS `QMEngine::computeGradient` (one-electron, ECP, two-electron exact/RI, XC with grid response), UHF/UKS `computeGradientUHF`, the meta-GGA tau term `buildXCGradientMeta`, D4 with dq/dR (`QMMethod`), HF-3c = HF gradient plus D3(BJ) with the CN chain rule and gCP/SRB (`HF3CMethod`). curcuma's own notes say "-md untested" for lda/pbe/b3lyp.
- A failed gradient (unconverged SCF, refused open shell, grid failure) is an error, never zeros: the optimiser aborts, SimpleMD stops as "unstable". No automatic numerical fallback.
- Closed shell only: tpss, scan (and -d4); also double hybrids, MP2, CCSD. RI-MP2, CCSD and LMP2 have no gradient. MP2, double hybrids and CCSD are not in qurcuma's table and stay out.
- Parameters: `basis` (default def2-SVP), `threads` (qm module default 1), `scf_warm_start` (default true), `reference` auto (spin > 0 gives UHF/UKS); `QMMethod::engineConfig` merges the top level of the method config below the `qm` scope, so flat keys work. `EnergyCalculator::setThreadCount` is a no-op for QM: threads reach it only through the JSON.
- SimpleMD builds its energy calculator from the `simplemd` block first, so a `threads` key there wins over the top-level one; qurcuma sets both.
- No stop inside an SCF (only the `stop` file with `wf_save`). SimpleMD checks `requestStop` per step, the optimiser asks the step callback per iteration.

### What qurcuma does now
- `methodcatalog.h`: the eleven QM rows are offered for MD and optimisation (`abInitio`; HF-3c now with `gradient`), not for Monte Carlo. `refusal(method, task, spin)` names a meta-GGA with unpaired electrons (or a method without gradient) before the start; the worker checks it again (`SimulationWorker::refuseEarly`), so a remote server and the assistant refuse it as well.
- `SimulationWorker`: `applyQmParams` puts `basis` (not for HF-3c: MINIX is part of it) into the MD and optimisation controllers; `threads` goes to the top level, `global` and `simplemd`. Charge and spin travel as before (molecule, simplemd block). Warm start stays curcuma's default. An interactive QM optimisation does not restart in an idle loop (each restart re-runs an SCF with gradient): after convergence the worker waits until a force is held (a grab) or Stop, then continues from the dragged geometry (changed Dec 9, 2026; first version ended at convergence). An MD that curcuma ends as "unstable" names curcuma's error text.
- Panel: the basis row (How ▸ Advanced) is shown for every task of a QM method; a grey note under the method gives the estimated basis functions (`estimatedBasisFunctions`), the thread count and the cost per step in orders of magnitude (`methodcatalog::qmCostNote`), and that Stop acts after the current step. On start and on Stop the status line says the same.
- Threads: `SimulationConfig::threads` (0 = Auto), Do ▸ Advanced ▸ Threads (also shown for the single point, alone). Reaches MD, Opt, single-step Opt/MD, the grab path (same worker), the single point (`sp` and `wavefunction` jobs), the charge colouring and the NCI analysis. Auto is resolved where the run happens (`methodcatalog::resolvedThreads`): QM every core, GFN1/GFN2 by size (1/4/8), force fields by size (1/4/8). Lesson JSON key `threads` (an old file reads Auto, an old qurcuma ignores it); recipes keep the current value (`keptKeys`).
- Panel cost note bands (`qmCostNote`): up to 60 basis functions "well under a second per step", 160 "about a second", 350 "several seconds", 1000 "a minute or more", above "many minutes; not practical for MD" (anchors in the table below).
- Toolbar: "Threads:" renamed "External threads:", tooltip says it only sets `OMP_NUM_THREADS` of the program started there.
- Remote: chosen to pass through. The config JSON already carried `basis`; `threads` is one more key (no protocol change). The server runs the same `SimulationWorker`, so it resolves Auto on its own cores and clamps a set value to them, and it refuses the same cases. An older server ignores `threads` and runs QM without basis/threads (def2-SVP, 1 thread). Checked on loopback (`test_remote_loopback`), not over ssh.

### Before: what the thread box did [RUN]
- The toolbar box set only `OMP_NUM_THREADS` of the external process (`CalculationRunner`); nothing in-process read it.
- In-process MD passed no thread count. Measured with `test_simworker bench` against the unchanged worker (process CPU time / wall time): GFN-FF complex (231 atoms) 1.00, GFN2 caffeine 0.99, GFN2 complex 1.00, i.e. one core (curcuma's default `threads` 1). Native QM in MD had no basis or threads: caffeine HF-3c 5.1 s per step at CPU/wall 1.27; B3LYP/def2-SVP (the default basis) 122 s per step, first step 260 s, CPU/wall 3.25 (MKL BLAS calls run threaded because qurcuma, unlike curcuma's `main`, never limits MKL; part of that run overlapped a build).

### Thread measurements [RUN] (release, 16 cores / 32 hardware threads, CPU, `test_simworker raw`: SimpleMD steps without the worker's pacing timer)

| System | Method | 1 | 2 | 4 | 8 | 16 | 32 |
|---|---|---|---|---|---|---|---|
| water (3) | GFN-FF | 0.04 ms | 0.05 | 0.05 | 0.06 | 0.08 | |
| caffeine (24) | GFN-FF | 0.19 ms | 0.18 | 0.17 | 0.17 | 0.22 | 12.6 ms (worker) |
| triose (66) | GFN-FF | 0.65 ms | 0.52 | 0.50 | 0.54 | 0.67 | |
| complex (231) | GFN-FF | 3.68 ms | 2.38 | 2.24 | 2.30 | 2.50 | 23.5 ms (worker) |
| polymer (1410) | GFN-FF | 51.9 ms | 32.5 | 24.2 | 19.9 | 22.7 | |
| caffeine | GFN2 | 6.4 ms | 6.4 | 6.2 | 6.3 | 6.3 | 6.0 (worker) |
| triose | GFN2 | 40.7 ms | 25.1 | 26.2 | 28.2 | 28.2 | |
| complex | GFN2 | 667 ms | 385 | 232 | 185 | 208 | 220 (worker) |
| water | HF-3c | 3.4 ms | 2.4 | 1.6 | 1.4 | 1.4 | 21.6 |
| water | B3LYP/def2-SVP | 1.37 s | 0.094 | 0.052 | 0.031 | 0.021 | 0.125 |
| benzene (12) | HF-3c | 0.44 s | 0.25 | 0.12 | 0.068 | 0.041 | 0.149 |
| benzene | B3LYP/def2-SVP | 17.0 s | 4.63 | 2.73 | 1.77 | 1.36 | 1.50 |
| caffeine | HF-3c | | | 1.44 s | 0.81 | 0.50 | 0.54 |
| caffeine | B3LYP/def2-SVP | | | | 14.3 s | 7.6 | 7.5 |

Choice of Auto: small systems gain nothing from threads (and an interactive MD is paced to the frame rate) while extra threads keep cores busy; 32 threads (the hardware threads of 16 cores) were up to ten times slower than 16 for GFN-FF and small QM systems. GFN2 caps its own intra threads for small systems (caffeine uses 2 whatever is set). QM is all SCF work: every physical core (`methodcatalog::autoCores`: half the logical count when Linux reports SMT active, else the logical count). A set value may go up to the logical count.

Found and fixed (Dec 9, 2026): B3LYP with 1 thread was far slower than with 2 (water 1.37 s vs 0.094 s, CPU/wall 8.7 at "1 thread"). Not MKL: setting MKL to 1 thread changed nothing. The dense maths goes through the system OpenBLAS/LAPACK (an OpenMP build) whose team is the OpenMP default (32 threads here) unless `omp_set_num_threads` is called on the calculating thread (per-thread, a QThread does not inherit it); `OMP_NUM_THREADS=1` gave 0.18 s and CPU/wall 1.00. `qurcuma::setComputeThreads` (`src/blasthreads.h`) now sets the OpenMP team (and MKL) of the thread at the start of every in-process calculation (SimulationWorker, CurcumaJob, ChargeWorker, NCI worker). Water B3LYP/def2-SVP per MD step: 1 thread 1.55 s -> 0.178 s (CPU/wall 1.00), 2 threads 0.093 s (2.00), 16 threads 0.024 s. GFN2 complex (231 atoms), 8 threads: 0.41 s with the default team, 0.27 s now (same conditions, same minute); the table values above were measured with the default team and may differ. `QURCUMA_NO_COMPUTE_THREADS=1` restores the old behaviour for timing comparisons. HF-3c did not show the problem.

Warm start [RUN]: `scf_warm_start` off makes a caffeine MD step 0.59 s instead of 0.50 s (HF-3c, 16 threads) and 9.2 s instead of 7.6 s (B3LYP), so it is active in the MD path and saves about 15 %; the first step (set-up plus a cold SCF) is slower. `scf_extrapolation aspc` gave no further gain (0.498 vs 0.507 s). The optimiser uses the same `updateGeometry` path [CODE].

### Timings MD/Opt [RUN] (Auto threads = 32, `test_simworker bench`, i.e. the worker with its frames)
Auto threads resolve to 16 on this machine (physical cores). "Per step" excludes the first step (set-up and a cold SCF).

| System | Run | Per step | First step | Result |
|---|---|---|---|---|
| water | HF-3c MD, 20 steps | 1.4 ms | 44 ms | |
| water | HF-3c Opt | 8 ms | | converged, 7 frames, E = -75.51258069 Eh |
| water | B3LYP/def2-SVP MD, 20 steps | 22 ms | 95 ms | |
| water | B3LYP/def2-SVP Opt | 32 ms | | converged, 5 frames, E = -76.32117283 Eh |
| caffeine (24) | HF-3c MD, 20 steps | 0.54 s | 1.1 s | before this change 5.1 s per step |
| caffeine | HF-3c Opt (100 iterations allowed) | 0.54 s | | converged after 66 frames, 35 s, E = -671.93244322 Eh |
| caffeine | B3LYP/def2-SVP MD, 20 steps | 7.8 s | 16.8 s | before this change 122 s per step |
| caffeine | B3LYP/def2-SVP Opt (40 iterations) | 7.2 s | | iteration limit reached, 295 s, E = -679.50652192 Eh |

In the GUI (below) the small systems run at the 30 steps/s pacing (33 ms per frame), the caffeine runs at the same seconds per step as here.

### Checked
- Release build without warnings in qurcuma sources; ctest `-L qurcuma` 19/19, including the new `simworker` (controllers carry basis and threads; HF-3c water MD and an optimisation that ends by itself; HF def2-SVP vs def2-SV(P) MD energies differ, i.e. the basis reaches the engine; UHF water-cation MD; TPSS with an unpaired electron refused in MD and Opt) and `recipes` (QM rows per task, refusal, cost note, Auto rule, `threads` JSON round trip, old file = Auto, negative value = Auto, recipes neither store nor change it). `test_remote_loopback` (new: HF-3c optimisation with threads 2 over the protocol gives the local energy within 1e-8 Eh; TPSS open shell refused by the server), `_reconnect`, `_hosts` pass.
- Headless GUI (kwin_wayland, LD_PRELOAD driver, release build, from the panel): MD and Opt method lists hold the eleven QM rows; toolbar label "External threads:" with its tooltip; Threads row in Do ▸ Advanced ("Auto"); cost note "About 146 basis functions (MINIX), 16 thread(s) ..." (caffeine HF-3c), "246 ... def2-SVP" (B3LYP); basis row shown for B3LYP in MD/Opt, hidden for HF-3c. Water: HF-3c MD 20 steps and Opt, B3LYP MD 20 steps and Opt, TPSS with 1 unpaired electron refused before the start ("● Refused" and the reason). Caffeine: HF-3c MD 20 steps (0.545 s per step), HF-3c Opt to convergence (92 frames from the MD's end geometry, 50 s), B3LYP MD with ■ pressed after 3 frames: the status said "Stopping after the current step", the run ended 7.7 s later after step 4 ("stopped by the user after 4 steps"); B3LYP Opt 10 iterations (7.8 s each); GFN2 MD 200 steps unchanged. Largest gap of a 20 ms GUI-thread timer during every run: 32-43 ms, so the GUI stayed responsive during 8 s SCF steps. Screenshots looked at: panels before/after, caffeine after the B3LYP optimisation (intact).

### Not checked
NOT_- Release build without warnings in qurcuma sources; ctest `-L qurcuma` 19/19, including the new `simworker` (controllers carry basis and threads; HF-3c water MD and an optimisation that ends by itself; HF def2-SVP vs def2-SV(P) MD energies differ, i.e. the basis reaches the engine; UHF water-cation MD; TPSS with an unpaired electron refused in MD and Opt) and `recipes` (QM rows per task, refusal, cost note, Auto rule, `threads` JSON round trip, old file = Auto, negative value = Auto, recipes neither store nor change it). `test_remote_loopback` (new: HF-3c optimisation with threads 2 over the protocol gives the local energy within 1e-8 Eh; TPSS open shell refused by the server), `_reconnect`, `_hosts` pass.
- Headless GUI (kwin_wayland, LD_PRELOAD driver, release build, from the panel): MD and Opt method lists hold the eleven QM rows; toolbar label "External threads:" with its tooltip; Threads row in Do ▸ Advanced ("Auto"); cost note "About 146 basis functions (MINIX), 16 thread(s) ..." (caffeine HF-3c), "246 ... def2-SVP" (B3LYP); basis row shown for B3LYP in MD/Opt, hidden for HF-3c. Water: HF-3c MD 20 steps and Opt, B3LYP MD 20 steps and Opt, TPSS with 1 unpaired electron refused before the start ("● Refused" and the reason). Caffeine: HF-3c MD 20 steps (0.545 s per step), HF-3c Opt to convergence (92 frames from the MD's end geometry, 50 s), B3LYP MD with ■ pressed after 3 frames: the status said "Stopping after the current step", the run ended 7.7 s later after step 4 ("stopped by the user after 4 steps"); B3LYP Opt 10 iterations (7.8 s each); GFN2 MD 200 steps unchanged. Largest gap of a 20 ms GUI-thread timer during every run: 32-43 ms, so the GUI stayed responsive during 8 s SCF steps. Screenshots looked at: panels before/after, caffeine after the B3LYP optimisation (intact).
