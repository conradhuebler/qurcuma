# CLAUDE.md - Qurcuma Development Guide

## Overview

**Qurcuma** is a Qt-based molecular visualization and analysis GUI for computational chemistry file formats (VTF, XYZ, etc.).

**Purpose**: Interactive exploration of molecular structures and trajectories with 3D visualization support.

## Module Documentation

- **[src/CLAUDE.md](src/CLAUDE.md)** - VTF/XYZ parsers, 3D viewer, mouse interactions
- **[src/docks/CLAUDE.md](src/docks/CLAUDE.md)** - dock architecture, `DockManager`, layout presets, app modes
- **[src/dialogs/CLAUDE.md](src/dialogs/CLAUDE.md)** - NMR spectrum dialog and analysis
- **[src/script/CLAUDE.md](src/script/CLAUDE.md)** - JavaScript interpreter (QJSEngine) for calculations
- **CuteChat** (shared library, also used by SupraFit; fetched into `external/CuteChat` like curcuma, override with `../CuteChat` or `-DCUTECHAT_DIR=`): tool registry/dispatcher (`CuteChat::tools`, in `qurcuma_core`), client/session/engine (`CuteChat::core`, behind `qurcuma_llm`), `ChatDock` (`CuteChat::cutechat`); include as `<cutechat/...>`. qurcuma keeps its tools (`src/llm/tools_*`), `LogHub`, the approval policy and `QurcumaChatHost`. Rules and design: the CuteChat repo.

## Improvements Tracking

See **[AIChangelog.md](AIChangelog.md)** for significant improvements by date.

## General Instructions

- Each source code dir has a CLAUDE.md with basic information of the code and logic
- **Keep CLAUDE.md files FOCUSED and CONCISE** - ONE clear idea per bullet, max 1-2 lines
  - ❌ DON'T: Multi-paragraph explanations, code examples, historical details
  - ✅ DO: Brief statements with links to detailed docs if needed
  - ✅ DO: "✅ **Feature name** - Brief description" for completed items
- Remove completed/resolved items after 2-3 updates (move to git history)
- Tasks corresponding to code must be placed in the correct CLAUDE.md file
- Each CLAUDE.md has a variable part (short-term info, bugs) and preserved part (permanent knowledge)
- **Instructions blocks** contain operator-defined future tasks and visions for code development
- Only include information important for ALL subdirectories in main CLAUDE.md
- Preserve new knowledge from conversations but keep it brief
- Always suggest improvements to existing code
- **Keep entries concise and focused to save tokens**
- **Keep git commits concise and focused**
- **Rule of thumb**: If a CLAUDE.md section exceeds 20 lines, consider if it's better placed elsewhere
## Workflow States
- **ADD**: Features to be added
- **WIP**: Currently being worked on
- **ADDED**: Basically implemented
- **TESTED**: Works (by operator feedback)
- **APPROVED**: Move to changelog, remove from CLAUDE.md

### Documentation Update Rules
- **Replace debugging details with architecture decisions** when issues are resolved
- **Remove unnecessary pointer addresses and crash investigation specifics**
- **Focus on architectural clarity** rather than technical debugging information
- **Document the "why" behind design decisions** for future reference
- **Eliminate redundant information** that doesn't add architectural value
- **Prioritize clean, maintainable documentation** over verbose troubleshooting history

## Where Things Go

One home per kind of information; copies drift apart. `scripts/check_docs.py` enforces the mechanical parts: run it
before committing, or enable the hook with `git config core.hooksPath scripts/git-hooks`.

| Kind | Home |
|---|---|
| Rules, invariants, traps, layout of a directory | the `CLAUDE.md` of that directory (root 200 lines, others 120, no line over 600 characters) |
| Open code tasks and defects | `TODO.md`, open items only, at most 3 lines each |
| Feature wishes, long-term vision | `docs/ROADMAP.md` |
| Work package (plan, measurement, decision) | one `docs/WP-<topic>.md` |
| Architecture detail behind a CLAUDE.md bullet | `docs/architecture/<topic>.md`, linked from the bullet |
| History | git log and the `AIChangelog.md` index (one line per fact; older periods in `docs/changelog/`) |

- No dated status sections, "Completed" lists or fix narratives in a CLAUDE.md. No new markdown file in the repository root (README, CLAUDE, TODO, AIChangelog, LICENSE only).
- A statement about the code ("X exists", "default is Y") is checked against the code when it is written; a path in backticks must exist. What was not checked says so.
- Closing a task is one change: remove its TODO entry, add the changelog line.
- Dead code is deleted in the same change that removes its last caller (git is the archive); no `.backup`/`.orig` files.

### Status labels
- 🤖 AI-generated (not reviewed), ⚙️ machine-tested (builds, test target passes), 👁️ human-reviewed, ✅ TESTED / ✅ APPROVED (operator ran it on real input).
- **The AI never writes ✅ TESTED or ✅ APPROVED on its own work.** "ADDED" in the workflow states means: compiles and was driven in code, not that it looks right on screen. GUI and 3D rendering cannot be checked from the agent's shell; the operator confirms.
- A new feature entry names what was checked and what was not.

## Development Guidelines

### Code Organization
- Each `src/` subdirectory contains detailed CLAUDE.md documentation
- Variable sections updated regularly with short-term information
- Preserved sections contain permanent knowledge and patterns
- Instructions blocks contain operator-defined future tasks and visions

### Implementation Standards

#### Educational-First Design Principles
- **Core functionality visibility**: Always provide clear, direct access to the computational chemistry implementation
- **Minimal abstraction layers**: Avoid unnecessary templates, inheritance hierarchies, or design patterns that obscure the scientific content
- **Algorithm transparency**: The actual mathematical/physical implementation should be easily locatable and readable
- **Documentation focus**: Emphasize *what* the code does scientifically, not just *how* it's structured
- **Learning-oriented comments**: Include references to equations, papers, and theoretical background in code comments
- **Method implementation clarity**: Each computational method should have a clear entry point with minimal indirection

#### Code Organization for Learning
- **Flat over hierarchical**: Prefer simple, direct implementations over complex class hierarchies
- **Self-contained modules**: Each computational method should be understandable without deep knowledge of the entire system
- **Clear naming**: Function and variable names should reflect their scientific meaning
- **Minimal templates**: Only use templates when absolutely necessary; prefer explicit types for clarity
- **Direct implementations**: Avoid hiding core algorithms behind layers of abstractions

#### Standard Development Practices
- Mark new functions as "Claude Generated" for traceability
- Document new functions briefly (doxygen ready) with scientific context
- Document existing undocumented functions if appearing regularly (briefly and doxygen ready)
- Remove TODO Hashtags and text if done and approved
- Use modern Qt6 patterns, avoid deprecated functions
- Implement comprehensive error handling and logging
- Debug output: `qDebug()` within `#ifdef DEBUG_ON #endif`
- Console output: Use `fmt`, avoid `std::cout`
- Maintain backward compatibility where possible
- **Always check and consider instructions blocks** in relevant CLAUDE.md files before implementing
- Reformulate and clarify task and vision entries if not already marked as CLAUDE formatted
- In case of compiler warning for deprecated functions, replace the old function call with the new one
- Implement timing analysis for complex functions
- Keep track of significant improvements in AIChangelog.md, one line per fact
- **Complex Architecture Documentation**: Factory patterns, dispatchers, and multi-step workflows require comprehensive inline documentation
- Maintain backward compatibility where possible

### Copyright and File Headers
- **Copyright ownership**: All copyright remains with Conrad Hübler as the project owner
- **Year updates**: Always update copyright year to current year when modifying files
- **Claude contributions**: Mark Claude-generated code sections but copyright stays with Conrad
- **Format**: `Copyright (C) 2015 - 2025 Conrad Hübler <Conrad.Huebler@gmx.net>`
- **AI acknowledgment**: Add Claude contribution notes in code comments, not copyright headers

### Important Notes
- nullptr-checks are good things, however if there is a crash, prevent the crash by checks doesn't solve the origin of the nullptr

### Build & Git Management

#### Build Directories
- **`debug/`** - Development build: full debug symbols, no optimizations, slower runtime
  - Use: Testing features, debugging crashes, development workflow
  - Build: `cmake --build debug 2>&1 | tail -20` for quick status
  - Executable: `./debug/qurcuma`

- **`release/`** - Optimized build: stripped symbols, O3 optimizations, fast runtime
  - Use: Performance testing, final deployment, production runs
  - Build: `cmake --build release 2>&1 | tail -20`
  - Executable: `./release/qurcuma`
- **BLAS in the CI packages**: oneMKL (Linux, `USE_MKL`), OpenBLAS (Windows zip, Homebrew on macOS, `USE_BLAS`); MKL files are shipped unmodified (licence), thread counts via `src/blasthreads.h`. [docs/architecture/blas.md](docs/architecture/blas.md)
- **Switching a CMake option in an existing build directory** (`USE_SFTP`, `USE_REMOTE`): the cached value wins over a new default, so pass `-DUSE_SFTP=ON` once. If the link then fails with `undefined reference to X::staticMetaObject` or `vtable for X`, the Qt MOC cache is stale: delete `<build>/CMakeFiles/qurcuma_autogen.dir/ParseCache.txt` and `<build>/qurcuma_autogen/timestamp`, then build again (seen with `RemoteBrowserPanel` and `SftpClient`).

#### Git Best Practices
- **Only commit source files**: Use `git add <file>` for specific files, never `git add -A` without review
- **Review before committing**: Always check `git diff` and `git status` to avoid accidental commits
- **Build before commit**: Ensure `cmake --build debug` succeeds and no compiler warnings/errors exist
- **Commit message format**: Start with action verb (Fix, Add, Improve, Refactor), follow with brief description
- **Include Co-Author info**: All commits include Claude contribution notes with proper attribution
- **Test artifacts stay local**: Build artifacts (test_vtf*, test_frame_detection, etc.) are ignored
- **.gitignore is comprehensive**: CMake files, build directories, test artifacts, OS files are all ignored