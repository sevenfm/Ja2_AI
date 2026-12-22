# JA2_AI Architecture Notes & Design Decisions

A living architectural map and decision log for `Ja2_AI`. Use this document to orient quickly across subsystems and record **lasting design decisions ("why")**.

**Companion docs (do not duplicate here):**
- **Coding & isolation rules:** `docs/CODING_GUIDELINES.md`, `docs/REFACTORING_GUIDELINES.md`, `.agents/rules/AGENTS.md`
- **Engine traps & subtle invariants:** `docs/JA2_LANDMINES.md`
- **Savegame section format:** `docs/SAVE_SECTIONS_IMPLEMENTATION.md`
- **Episodic session memory:** Local `engram` MCP (bug hunts, rejected dead ends, multi-session handoffs)

---

## 1. Repository & Project Map

The solution builds from root `ja2_VS2022.vcxproj` plus static library projects:

| Directory / Project | Role | Language / Style |
| :--- | :--- | :--- |
| `Feature/` | New isolated features (`ContainerLoot`, `FortificationTiles`, `Reinforcements`, `SaveSections`). Keep pure logic decoupled from legacy globals where practical so it can be unit-tested via `.agents/tests/run_tests.py`. | ISO C++14 |
| `Tactical/` | Core tactical simulation: soldiers (`SOLDIERTYPE`), weapons/items, combat, animations, UI/HUD, overhead/map interaction. | Legacy ISO C++03 |
| `TacticalAI/` | Classic tactical AI decision loop, movement, cover, threat evaluation, debug logging. | Legacy ISO C++03 |
| `ModularizedTacticalAI/` | Modular AI planner/plan architecture built alongside `TacticalAI/`. | Legacy C++ |
| `Strategic/` | World map, sectors, militia, quests, travel, strategic events, town loyalty, reinforcements dispatch. | Legacy ISO C++03 |
| `TileEngine/` | Isometric tile database (`gTileDatabase`, `giNumberOfTileTypes`), world grid, structures, lighting/shade tables, map save/load (`m_*.dat`), overhead map. | Legacy ISO C++03 |
| `Laptop/` | Laptop UI screens (AIM, MERC, Bobby Ray's, IMP, emails, finances, shop assortment). | Legacy ISO C++03 |
| `Editor/` | Map Editor (`#ifdef JA2EDITOR` / `MapEditor` build configuration). Always verify editor builds when touching shared `TileEngine/` or `Tactical/` structs. | Legacy ISO C++03 |
| `Utils/` | Shared utilities, localization (`_*Text.cpp` — UTF-8 with BOM), sound/music, dialogs, timers, text formatting. | Legacy ISO C++03 |
| `Standard Gaming Platform/` (`SGP`) | Low-level Win32/DirectDraw/input/video/file I/O wrappers (`FileMan`, VFS integration). | Legacy C/C++03 |
| `Console/` & `lua/` | In-game console and embedded Lua scripting runtime. | Legacy C/C++ |
| `ext/` | Third-party / VFS / export libraries (`ext/VFS`, `ext/export`). | External |
| `GameDirectory/` | Runtime game data, INI/XML/Lua configs, assets (largely untracked; search with `rg`). | Data / Config |

---

## 2. Core Architectural Boundaries

### 2.1 Proportional Isolation (`Feature/` vs. Legacy Code)
- Legacy files stay strictly **ISO C++03** (`NULL`, legacy typedefs, no `auto`/lambdas/new STL headers) and preserve existing file encodings/BOMs.
- New standalone modules live under `Feature/<Subsystem>/` in **ISO C++14** (UTF-8 without BOM), using a named `namespace` for stateless APIs and a real `class` only for instantiated/RAII/polymorphic state.
- Legacy callers communicate with `Feature/` through minimal, clearly marked hook sites (`// author: ...`).

### 2.2 Savegame & Backward-Compatibility Architecture
- Legacy fixed-layout structs serialized with `sizeof`/`FileWrite` (e.g., `GAME_OPTIONS`, `GAME_SETTINGS`) must not have their layout altered without migration.
- For simple flags or 1–few small scalar fields, prefer reusing verified-unused flag bits, unused legacy fields, or trailing `ubFiller[]`/padding bytes in existing saved structs with zero layout change (see `docs/CODING_GUIDELINES.md` §7).
- Reserve **extensible save sections** (`Feature/SaveSections/`, see `docs/SAVE_SECTIONS_IMPLEMENTATION.md`) for complex, multi-field, or future-extensible feature state that logically belongs together, keeping older and newer binaries resilient.
- Map temp-file (`m_*.dat`) compatibility constraints are tracked in `docs/JA2_LANDMINES.md` §2.

### 2.3 Graceful Asset Degradation
- Any feature depending on new/extended `.sti`, audio, XML, INI, or Lua assets must validate asset presence and `.sti` subimage counts (`usNumberOfObjects`) at load time, fall back cleanly or disable only the affected sub-feature, and surface a startup warning rather than crashing.

### 2.4 Build, Analysis & Verification Pipeline
- **Builds:** `python .agents/skills/ja2-review/scripts/ja2_build.py` (wraps VS2022 MSBuild for `--file`, `--project`, `--diff`, `--all`, `--configs Debug MapEditor`, and isolated `--asan` builds in `build/ASAN_<Config>/`).
- **Static analysis:** `python .agents/skills/ja2-review/scripts/ja2_static_analyze.py` (Cppcheck + VS2022 `clang-tidy`; `--tool all` adds MSVC `/analyze`).
- **MSVC-exact inspection:** `ja2_build.py --layout <STRUCT> [--compare-ref <base>]` (struct layout / savegame ABI diff), `--preprocess --file <tu.cpp> --lines A-B` (macro expansion), `--show-includes --file <tu.cpp> --why <header>` (include chains).
- **Unit tests:** `python .agents/tests/run_tests.py` (standalone `doctest` suites for decoupled `Feature/` logic; supports `--asan`).
- **Revision tags:** Automatic `rXXXX` Git tags are managed by `.github/workflows/auto-rev-tag.yml` on C/C++ changes; do not prefix commits manually.

---

## 3. Architectural Decision Log (ADR)

Add concise entries below when a design choice shapes multiple files, data formats, or future features.

<!-- Template:
### YYYY-MM-DD — <Short Decision Title>
- **Context:** What problem or constraint forced a choice.
- **Decision:** What we chose and where it lives (`Feature/...`, `Tactical/...`, etc.).
- **Alternatives Rejected:** What was considered and why it was ruled out.
- **Consequences / Invariants:** What future changes must preserve.
-->
