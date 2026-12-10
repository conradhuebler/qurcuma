# WP: Hold atoms and bond lengths (MD and optimisation)

Status: implemented (🤖 AI-generated, ⚙️ machine-tested, not operator-tested; Dec 9, 2026). curcuma branch `feature/hold-atoms-bonds` (`8a5438f7`..`d3f13f01`, not pushed; `external/curcuma` checked out on it). curcuma side: `external/curcuma/docs/HOLD_ATOMS_BONDS.md`.

## Goal

Keep chosen atoms in place, or chosen distances at their start value, in an interactive MD and in an optimisation; set from the viewer selection, shown in the scene, carried by lessons, the remote server and the assistant.

## What is exact and what is not

- **Held atom**: exact in both tasks. MD: curcuma gives it an infinite mass (inverse mass 0, velocity 0, gradient 0), so every integrator step adds exactly 0.0 to its coordinates; the degrees of freedom drop by 3 per held atom and the thermostat acts on the mobile atoms only. Opt: its gradient is zeroed.
- **Held bond length**: a distance d = |r_i - r_j| is one condition on six coordinates; zeroing gradient components cannot keep it, only a constraint on d (a Lagrange multiplier) or an energy term on d can.
  - MD: a RATTLE constraint d = d0 per pair (exact to the RATTLE tolerance on d^2, measured |d - d0| <= 5e-5 A); one degree of freedom less each. Refused with the reactive GFN-FF topology (bonds change while the constraint list is fixed).
  - Opt: a harmonic spring E = 1/2 k (d - d0)^2 at the start length, k = Soft 1 / Stiff 10 (default) / Very stiff 100 Eh/A^2. Not exact: the bond gives by about F/k. The panel and the assistant schema say so. ANCOpt cannot follow k = 100 (model-Hessian eigenvalue cap; the run stops at the start), so that combination is refused with a hint to L-BFGS++.
  - An exact constraint in the optimiser (projecting the gradient onto the constraint surface plus a SHAKE-like correction after each step) was not built: every solver moves atoms its own way (ANCOpt in its internal coordinates, LBFGSpp with its own line search), so it would need a change in each of the four solvers and their line searches; not small, not done.

## Where it lives

- Config: `SimulationConfig::freezeMode`/`freezeSelection` (now MD and Opt), new `holdBonds` (one-based "8-11,1-2") and `holdBondForce`; JSON `holdBonds`/`holdBondForce` (older files: none, 10); recipes keep `freezeSelection` and `holdBonds` (atom numbers of the shown structure).
- `src/holdset.h`: Qt wrappers around curcuma `HoldSelection` (the parser SimpleMD and the optimiser use), selection/bond text formatting.
- Worker: MD controller `hold_atoms`, `hold_bonds` (only when set); Opt: `hold_bonds` + `hold_bond_force` in the optimiser config, held atoms as before (`frozenAtomMask` → `setConstraints`); `SimulationWorker::holdRefusal` stops a hold that does not fit the atoms, held bonds with react, ANCOpt with k > 10.
- Panel: section "Hold atoms and bonds" in What ▸ Advanced for MD and Opt (atoms combo + selection + count, one row per held bond with its length and a remove button, spring choice in Opt, a note on exact vs spring). A hold set by atom number is dropped with a message (status bar, Output) when the atom count changes (`SimulationControlWidget::setMolecule`, signal `holdDropped`).
- MainWindow: Simulation ▸ Hold Selected Atoms / Release Held Atoms / Hold Bond Length / Release Bond Lengths, also in the viewport context menu and the command palette; Hold Bond Length takes two selected atoms, or every drawn bond among more.
- Scene: `SceneController::setHeld` - held atoms get a translucent blue shell (new instance table `heldHaloInstancing`, mirrored by `XrSceneBridge`, model in `MoleculeModels.qml`), held bonds are gold and 1.6x thicker in the bond table; exported images include both.
- Remote: protocol 3 (a version-2 server would drop the new keys and run the atoms free). Assistant: `run_simulation` `hold_atoms` (MD and opt), `hold_bonds`, `hold_bond_force`; refusals come back as tool errors.

## Checked

- curcuma `test_md_hold` (butane, GFN-FF): held atoms bitwise in place for csvr/berendsen/andersen/nosehover/none; DOF 35/36/33/39; CSVR <T> 307.5 +- 7.3 K (1 held), 306.3 +- 9.6 K (3 held); NVE drift 7.5e-5 Eh with held atoms vs 1.0e-4 Eh without; held bond |d - d0| <= 4.6e-5 A; springs and held atoms for lbfgspp, ancopt, native lbfgs and diis, also over five restarts.
- qurcuma `simworker`: MD 400 steps, held atoms 0 A, bond within 3.2e-5 A; Opt stretched bond deviation -0.0084 A (k = 10); interactive optimisation with every offered solver: held atoms 0 A, bond within 0.0025 A in the last frame (up to 0.03 A in intermediate steps); refusals. `recipes`: JSON round trip, older file. `remote_protocol`, `remote_loopback`, `remote_reconnect`, `instancing_mirror` (15 tables, held shells mirrored).
- Headless GUI (kwin virtual, driver): actions enabled only with a selection; MD 600 steps held atoms 0 A, bond |d - d0| 2.9e-5 A; Opt last frame 0.0026 A; deleting an atom releases the hold with the message; screenshots of scene and panel.

## Click to hold, live during a run (Dec 9, 2026)

- Gesture: Ctrl+Alt+click on an atom / a bond toggles it (plain Alt+click where the window manager lets it through; KWin with `CommandAllKey=Alt` moves the window instead, measured). Hit testing and conventions: [interaction-editing.md](architecture/interaction-editing.md). The Simulation-menu actions and panel edits now also work during a run (panel edits after 0.7 s without typing).
- Live MD (curcuma `SimpleMD::changeHolds`, branch commit `1ff4fa0c`): newly held atom at rest (its kinetic energy leaves the system, reported in kJ/mol in the status bar and Output), bond held at its length at the moment of the click with the RATTLE velocity stage applied, integrator Verlet/RATTLE switched, DOF and thermal regions recounted; release gives the mass back, the atom starts at rest. Nose-Hoover chain masses keep their start value. Applied before the next step, while paused at once.
- Live Opt: the running `Optimize()` ends at its next iteration (step callback returns false), the keep-alive loop sets `setConstraints` (atoms) and `OptimizerDriver::setHeldBonds` (springs; a spring held before keeps its first target) and restarts from the geometry reached; the native-QM wait after convergence also wakes up.
- Remote runs: no protocol message; "applies at the next start" in the status bar.
- Checked: curcuma `test_md_hold` section 8 (numbers in `external/curcuma/docs/HOLD_ATOMS_BONDS.md`); qurcuma `test_holdpick`, `simworker` live cases (MD hold set while paused, Opt hold after 3 frames). Headless GUI: see AIChangelog.

## Not checked

- Look and use by the operator, the headset view of the shells, systems other than butane, QM methods with holds, a real ssh server, held atoms with walls/grab in the GUI (curcuma ignores forces on held atoms; not driven), lessons with a hold loaded from a file.

## Found on the way (curcuma, fixed on the branch)

- The native L-BFGS and DIIS solvers never held an atom (constraint vector reset after it was set, and read per atom), took a unit uphill first step, and ignored the optimiser's restraints. Before this branch "Hold atoms" with those two solvers in qurcuma moved held atoms (0.35 A measured).
