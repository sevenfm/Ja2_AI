# JA2_AI Coding Guidelines & AI Agent Rules

This document defines the architectural, C++ dialect, and safety standards for developing new features in `ja2_AI`. All contributors and AI coding assistants must follow these rules to preserve legacy stability while keeping new code clean and maintainable.

*(Canonical documentation lives in `docs/` and is mirrored verbatim in `.agents/rules/` for Antigravity. Keep both copies identical when updating these guidelines.)*

---

## 1. Core Architectural Principle: Proportional Isolation (4-Tier Rule)

Do not rewrite, reformat, or refactor unrelated legacy logic unless explicitly instructed. Choose the **simplest** tier below that fits the scope and lifetime of the change—do **not** create extra `.h`/`.cpp` files or all-`static` wrapper classes for minor changes:

### Tier 1 — Inline Edit in an Existing Legacy Function
- **When to use:** Bugfixes, condition/threshold tweaks, or localized logic (**up to ~20–30 lines**) used in **one place** that need no new data structures, persistent state, C++14/STL, or cross-file hooks.
- **Rules:** Match the surrounding C/C++03 style, do not reformat unrelated surrounding lines, and mark behavioral edits inline (Section 4).

### Tier 2 — File-Local `static` Helper (or Existing Domain File)
- **When to use:**
  - A small helper (**~15–80 lines**) reused in 2+ places *within a single legacy `.cpp` file* → define it as a file-local `static` function in that `.cpp` file (C++03 style).
  - A small addition that naturally belongs to an **existing focused domain file** (e.g., `SoldierUtils.cpp`, `TacticalActionHandlers.cpp`, `DecideActionUtils.cpp`) → add it there rather than creating a brand-new `.h`/`.cpp` pair and editing project files.

### Tier 3 — Separate `.h` / `.cpp` with a Named `namespace` (Preferred for Stateless / Module-Level Features)
- **When to use:** A standalone new feature or cross-subsystem module (**~80+ lines**, hooked from multiple subsystems, or needing XML/Lua/INI/ISO C++14) whose public API is a **cohesive group of functions** with no per-instance object state.
- **How to structure:**
  - Expose only the minimal public API inside `namespace FeatureName { ... }` in the `.h` file.
  - Keep all internal helpers and module-private state inside an **anonymous `namespace { ... }`** in the `.cpp` file so private implementation details never pollute the public header or force caller rebuilds.
  - **Do NOT write all-`static` "fake classes"** (classes where every method is `static` and no instance is ever constructed)—use a `namespace` instead.

### Tier 4 — Separate `.h` / `.cpp` with a Real C++ `class`
- **When to use:** Only when the feature genuinely needs **instantiated objects**, specifically at least one of:
  1. **Multiple live instances** (e.g., per-soldier AI plan, popup menu widget, container record).
  2. **Scoped execution context** where 4+ phase methods share many computed variables (e.g., stack-allocated `LegacyDecideRed`/`LegacyDecideBlack` holding `m_*` state to avoid 10-parameter helper chains).
  3. **RAII ownership / lifecycle management** (constructor acquires/initializes, destructor cleans up).
  4. **Polymorphism / inheritance** (`virtual` interface or base/derived hierarchy).
- **Minimal Legacy Hooks (Tiers 3 & 4):** Modify existing legacy `.cpp`/`.h` files only to inject clean hook calls into the new namespace or class. Never embed complex new feature logic directly inside large legacy procedural functions.

### File Sprawl & Global Symbol Discipline
- **Avoid Micro-File Sprawl:** Start a new feature folder (e.g., `Feature/Foo/`) with **one** `Foo.h` + `Foo.cpp` (or two if separating a substantial XML/Lua parser from runtime logic). Only split into additional `.cpp` files when a file grows past ~600–800 lines or separates genuinely independent responsibilities.
- **No New Global-Scope Symbols:** Do **not** introduce new global variables or externally visible free functions in the global namespace. Place new cross-file functions inside a named `namespace` or `class`, private module helpers/state inside an anonymous `namespace` in a new `.cpp`, or `static` (internal linkage) within a single legacy `.cpp` file.

---

## 2. Dual-Dialect C++ Rules (MSVC v143 / VS2022, v145 / VS2026)

### A. New Feature Files (`.h` / `.cpp`) — ISO C++14
- **Target Standard:** Full ISO C++14 (MSVC `v143` default, also compatible with `v141_xp`; legacy VS2013/`v120` workarounds are no longer required).
- **Forbidden (No C++17/20):** Do not use `std::optional`, `std::string_view`, `std::clamp`, structured bindings (`auto [a, b]`), `if constexpr`, single-argument `static_assert(cond)`, or `std::filesystem`.
- **Encouraged for Readability & Safety:** `nullptr`, `auto` (when the type is obvious), `constexpr`, range-based `for`, simple/generic lambdas (e.g., for `std::sort` or `std::find_if`), `std::snprintf`, `std::vector`, `std::array`, `std::unique_ptr`, `std::make_unique`, `enum class`, and small plain `struct`s.
- **Use `noexcept` Selectively:** Apply `noexcept` to move constructors/assignment operators, `swap`, and small pure leaf helpers on plain values/PODs that trivially cannot throw (e.g., clamping, simple predicates, counter getters). Omit `noexcept` on functions that allocate or do I/O, call non-`noexcept` legacy engine functions, take pointers/buffers with preconditions, or implement larger multi-step logic that could later allocate or log — it avoids interface lock-in and noise with no practical downside in this codebase.
- **Public Header Hygiene:** Keep the public interface of new `.h` files clean, minimal, and free of heavy STL template bloat so legacy files including them remain fast to compile and easy to read.

### B. Existing Legacy Files — Strict ISO C++03 Style
- Whenever editing an existing legacy file (whether inserting a hook, inline bugfix, or file-local `static` helper), strictly match the surrounding **C / C++03** style.
- **Never** introduce `nullptr`, `auto`, lambdas, `enum class`, or modern STL headers into existing legacy files. Always use `NULL`, legacy boolean/integer typedefs, and raw pointers matching the surrounding code.

### C. Type Declarations (Both Dialects)
- **No `typedef` on enums/structs (C idiom):** In C++ an `enum`/`struct` tag is already a type name, so declare `enum Name { ... };` or `struct Name { ... };` directly. Never write `typedef enum { ... };` / `typedef enum Name { ... };` without an alias name — the `typedef` is ignored and triggers MSVC warning **C4091** (`'typedef ': ignored on left of ... when no variable is declared`). Use a plain anonymous `enum { ... };` for constant groups. Avoid adding new redundant `typedef enum Name { ... } Name;` forms too; leave existing ones alone unless you are already editing that declaration.

---

## 3. Working Safely with Legacy Code, Macros & Global State

This codebase relies heavily on preprocessor macros, shared global arrays, and stateful C-style functions. Follow these defensive rules:

1. **Assume Legacy Functions Have Hidden Side Effects:**
   - Many legacy functions silently mutate global scratch buffers, path caches, or entity state as side effects.
   - Never call stateful legacy functions inside candidate-evaluation loops where they could clobber active state belonging to the caller.
2. **Macro Collision Protection:**
   - Windows and legacy project headers define global macros (such as `min`, `max`, `TRUE`, `FALSE`, `NEAR`, `FAR`, and `small`).
   - Always parenthesize standard min/max calls—`(std::min)(a, b)` and `(std::max)(a, b)`—and avoid naming variables or methods after common Windows/legacy macro identifiers.
3. **Header Include Order:**
   - In new `.cpp` files, include standard C++ headers (`<vector>`, `<algorithm>`, etc.) **before** legacy project headers so legacy macros do not corrupt standard library internals.
4. **Legacy Types & Sentinels at Boundaries:**
   - Pass and return standard project types and sentinel constants at all hook boundaries.
   - Always validate pointers and sentinel bounds before invoking legacy functions.
5. **Respect Session & Savegame Lifecycles:**
   - Because the engine serializes specific structures for save/load, any stateful member data inside a new class must either be stateless across turns/frames or explicitly reset at well-defined session/turn lifecycle boundaries.

---

## 4. Documentation of Legacy Edits & AI Commits

Behavioral/logic changes, bugfixes, and feature hooks made inside existing legacy files **must** be documented inline with a comment identifying the author/feature and purpose:

```cpp
// author: description of change
```

For multi-line insertions or hooks, wrap the block clearly:
```cpp
// author: begin - route evaluation to CNewFeature
if ( CNewFeature::Evaluate( pEntity ) )
{
    return ACTION_RESULT;
}
// author: end
```

**Author Tag = Responsible Developer, Not the Tool:**
- Replace `author` with the **GitHub handle of the developer responsible for the change**, so other developers know whom to contact with questions and every edit by that person can be found with a single text search.
- **Manual edits:** `// <handle>: ...` (e.g., `// sevenfm: ...`).
- **AI-generated or AI-assisted edits** made from a developer's account: `// <handle>_AI: ...` (e.g., `// sevenfm_AI: ...`, also `// sevenfm_AI: begin` / `// sevenfm_AI: end`).
- **Never** use a bare AI tool/model name as the tag (`// Gemini:`, `// Claude:`, `// Codex:`, `// AI:`) — it does not identify who is responsible. AI agents must use the handle of the developer operating them; if that handle is unknown, ask.
- The AI model name belongs in the commit message tag (see below), not in code comments.

**Do NOT add inline comments for purely mechanical edits:**
- Pure deletions or dead-code removal (`#if 0`, unused `extern`s, dead helpers) — never leave tombstone comments explaining what was removed; git history tracks deletions.
- Mechanical `#include` additions/removals or moving existing `extern`/function declarations into their owning headers.

**AI-Authored & AI-Assisted Commits:**
- Whenever an AI agent creates a git commit automatically (or a commit is significantly AI-authored), append a clear AI attribution tag to the **first line (subject)** of the commit message—for example `(by AI)`, `(by Gemini)`, `(by Claude)`, `(by Codex)`, or `(co-authored with AI)` / `(co-authored with Claude)`—so AI-authored work from any tool or contributor is immediately identifiable in `git log`.
- For every feature, behavioral change, or bugfix commit, add a blank line after the subject followed by a short, human-readable description of **what was changed and why**—around one short paragraph for a single focused change, or one short paragraph per distinct logical change in a larger commit (concise, not a full article, without repeating the raw file list). Trivial changes and 1-line tweaks (such as typo fixes or minor doc edits) do not need a detailed body.

---

## 5. Project & Build File Rules

- **Maintained Visual Studio Projects:**
  - **`*_VS2022.vcxproj` / `.vcxproj.filters`** (`PlatformToolset=v143`, `ja2_VS2022.sln`) is the **primary** maintained Visual Studio project set.
  - **`*_VS2026.vcxproj` / `.vcxproj.filters`** (`PlatformToolset=v145`, `ja2_VS2026.sln`) is the **secondary** Visual Studio project set and **must be kept in sync** with VS2022.
  - When adding or removing `.h` / `.cpp` files, register the change in the relevant **VS2022** `.vcxproj` and `.vcxproj.filters` files first, then run `python tools/sync_vs2026.py` (or mirror the exact file and `<Filter>` registration in the matching **VS2026** files) and verify parity with `python tools/sync_vs2026.py --check`.
- **Portable Paths Only (No Local Machine Paths):** Do **not** commit machine-local `OutDir`, `IntDir`, `TargetName`, or third-party drive paths into any `*_VS2022.vcxproj` or `*_VS2026.vcxproj` file. For local output/path overrides, copy `ja2.user.props.example` to gitignored `ja2.user.props` (auto-imported via `Directory.Build.props`) or use gitignored `*.vcxproj.user`.
- **Minimal `.vcxproj` Edits:** Do **not** alter compiler flags, preprocessor definitions, `<LanguageStandard>`, or build configurations in project files.
- **File Registration Only:** The *only* permitted modification to `.vcxproj` and `.vcxproj.filters` files is registering newly created `.h` and `.cpp` feature files (and keeping `*_VS2026.*` synchronized with `*_VS2022.*`).

---

## 6. Source File Encoding, Comments & In-Game Text

- **New `Feature/` Files:** Save new `.h` / `.cpp` files as **UTF-8 without BOM** (enforced automatically by `.editorconfig`). Prefer ASCII/English comments; if a file ever needs non-ASCII wide string literals (`L"..."`), it **must** use **UTF-8 with BOM** because project files do not pass `/utf-8` to MSVC.
- **Existing Legacy Files:** Preserve the file's existing encoding and BOM state—never add a UTF-8 BOM to a BOM-less legacy file, and never mix encodings within one file. Write all edits and `// author:` comments in legacy files using plain ASCII.
- **Localization Files (`Utils/_*Text.cpp`, `Laptop/email.cpp`):** **Never strip the UTF-8 BOM** from files containing non-ASCII `L"..."` wide string literals; MSVC requires the BOM (without `/utf-8`) to compile localized text correctly.
- **In-Game UI Text & Special Symbols:** Whenever adding control codes or special symbols (`\n`, `\t`, `|`, `NEWLINE_CHAR`, em/en-dashes `—`/`–`, bullets `•`, ellipsis `…`, curly quotes, etc.) to any in-game string, verify that both the target text renderer and the bitmap font translation table (`GetIndex()` / `CreateEnglishTransTable()` in `Standard Gaming Platform/Font.cpp`) recognize them. Unrecognized characters silently render as `'A'` (glyph index `0`), and control-code support varies by renderer (e.g., `\n` works in `FastHelp` tooltips, not in `DoMessageBox()` / `LineWrap()` / `ScreenMsg()`). Prefer plain ASCII punctuation (plus the target language's supported glyphs) unless verified in the renderer.

---

## 7. Savegame Format Rules (Forward Compatibility)

The savegame is a sequential binary stream. Optional complex feature data is added through a **section tail** (`SaveSections`, `Feature/SaveSections/`) appended at the very end of the file, after the frozen legacy stream. The save version (`SAVE_GAME_VERSION`) is **not** bumped for section-backed data or zero-layout-change reuse of existing slots.

1. **For simple flags or 1–few small scalar variables, reuse existing saved space first.** Before creating or extending a `SaveSections` block, check whether the owning saved structure already has verified-unused flag bits (e.g., `SOLDIER_FLAG_UNUSED*` in `SOLDIERTYPE::usSoldierFlagMask` / `usSoldierFlagMask2`), unused legacy fields (e.g., `TacticalStatusType` unused bytes), or explicit filler/padding arrays (`ubFiller[]`) that can be repurposed with **zero struct size or offset change**. Verify layout invariance with `ja2_build.py --layout <STRUCT> --compare-ref <base>` whenever replacing fields/filler, and make sure `0` is a safe default for existing saves.
2. **Use `SaveSections` for complex, multi-field, or future-extensible state.** When a feature needs structured or grouped persistent data (arrays, tables, timers, multi-counter state, or state expected to grow together logically), register one entry in the `SaveSections` registry with a unique id (never reused) and write/read/reset handlers. Unknown sections are skipped by the reader; missing sections leave the feature at its default.
3. **Never insert blocks into the middle of the legacy stream or reorder existing blocks** — this breaks the frozen prefix and old-executable loading.
4. **Bump `SAVE_GAME_VERSION` only when the base structures or sector temp-files genuinely change size/layout** (`SOLDIERTYPE`, `MERCPROFILESTRUCT`, `OBJECTTYPE`, `TacticalStatusType`, `STRUCT_AIData`, `STRUCT_Statistics`, `GAME_OPTIONS`, `SOLDIERCREATE_STRUCT`). For those cases keep using the existing version-gated read logic.
5. **Some entities cannot be section-keyed** — `OBJECTTYPE` / `WORLDITEM` have no stable unique id, and enemies/civilians in unloaded sectors serialize as `SOLDIERCREATE_STRUCT` into `Maps\Temp\*.dat` (no `SaveGame()`/`LoadSavedGame()` call). Do not force such data into the tail; reuse existing free bits/filler or use the version-bump path instead.

---

## 8. Graceful Degradation for New Assets & External Data

Users frequently update the `+AI` executable on top of an older `Data` / `Data-User` install. New features that depend on new or extended game assets (`.sti`, `.png`, `.wav`/`.ogg`, `.xml`, `.ini`, `.lua`, tilesets, etc.) **must never crash** when those files are missing or outdated:

1. **Validate Before Use:**
   - Check `FileExists(...)` (or resource load success) before accessing any newly added asset file.
   - When extending an **existing** vanilla `.sti` sprite sheet with additional subimages, also verify `hVObj->usNumberOfObjects` meets the required count—`FileExists()` alone will still return `TRUE` for the older vanilla file.
2. **Fall Back or Disable Cleanly:**
   - Whenever practical, keep the feature working with safe placeholder assets (e.g., reusing existing vanilla icons/frames, tooltips, or default values).
   - If a feature (or sub-part of it) cannot function without the missing resource, disable only that part cleanly instead of asserting, reading out of bounds, or throwing a fatal error.
3. **Inform the Player Clearly:**
   - Surface an informative, non-crashing warning (e.g., register new/extended UI `.sti` assets in the startup check in `MainMenuScreen.cpp`, or report via `DebugMsg` / `ScreenMsg`) telling the user which file is missing or outdated so they know to update their `Data-User` files.
4. **Mod-Safe C++ Workarounds & Backward-Compatible Shared Lua:**
   - **Prefer C++ Fixes Over Binary Data Patches:** Fix vanilla script/data bugs in C++ when practical rather than requiring binary `.npc` or data-file edits across modpacks.
   - **Guard Profile-Keyed C++ Fixes for Total-Conversion Mods:** Never trigger a vanilla-quest C++ workaround solely on a hardcoded NPC profile ID (mods like Urban Chaos reuse vanilla slots such as `DARREN` / `087.npc` for unrelated characters). Gate the fix on a vanilla quest fact or verify the loaded `.npc` record's exact trigger/action signature before applying it.
   - **Keep Shared Lua Scripts Safe on Older Executables:** Do not make shared modpack Lua scripts (e.g., `HourlyUpdate.lua`) call newly added or newly fixed `Ja2_AI` C++ bindings when the logic can run directly in C++ instead—older or stock `1.13` `.exe` builds will either error on a `nil` global or execute buggy pre-fix handlers.


