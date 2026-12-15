# JA2_AI Coding Guidelines & AI Agent Rules

This document defines the architectural, C++ dialect, and safety standards for developing new features in `ja2_AI`. All contributors and AI coding assistants must follow these rules to preserve legacy stability while keeping new code clean and maintainable.

*(Canonical documentation lives in `docs/` and is mirrored verbatim in `.agents/rules/` for Antigravity. Keep both copies identical when updating these guidelines.)*

---

## 1. Core Architectural Principle: Proportional Isolation

Do not rewrite, reformat, or refactor unrelated legacy logic unless explicitly instructed. Choose the structure that matches the scope and complexity of the change instead of creating extra files and wrapper classes for minor edits:

### A. Small Localized Changes & Bugfixes (Inline in Legacy Files)
When a change is localized, self-contained, and does not require new data structures, internal/persistent state, or cross-file coordination:
1. **Inline Legacy Edits:** Up to **~20–30 lines** of new code may be added directly inside an existing legacy function when keeping it inline is clearer than extracting a separate function or class.
2. **File-Local `static` Helpers:** When a small helper is reused in multiple places *within a single legacy `.cpp` file*, define a file-local `static` helper function in that `.cpp` file rather than creating a single-method wrapper class and additional `.h`/`.cpp` files.
3. **Strict Boundaries:** Match the surrounding C/C++03 style, avoid touching or reformatting unrelated surrounding lines, and document every edit inline (Section 4).

### B. New Features & Complex Logic (Isolate & Inject)
Whenever a change introduces complex logic (>~20–30 lines), new data structures, persistent/session state, save/load lifecycle hooks, configuration/XML/Lua integration, hooks across multiple files/subsystems, or benefits from ISO C++14 / STL containers:
1. **Dedicated Files for New Features:** Create separate `.h` and `.cpp` files for the feature.
2. **Class Encapsulation:** Encapsulate new data structures, evaluation logic, and state machines inside a dedicated C++ class.
3. **Minimal Legacy Hooks:** Modify existing legacy `.cpp`/`.h` files only to inject clean hook calls into the new class. Never embed complex new feature logic directly inside large legacy procedural functions.

### C. Global Symbol Discipline
- **No New Externally Visible Globals:** Do **not** introduce new global variables or externally visible (non-`static`) free global functions. Keep helpers `private` within your class, inside an anonymous `namespace` in a new `.cpp` file, or `static` (internal linkage) within a single legacy `.cpp` file.

---

## 2. Dual-Dialect C++ Rules (MSVC v143 / VS2022)

### A. New Feature Files (`.h` / `.cpp`) — ISO C++14
- **Target Standard:** ISO C++14 (MSVC `v143` default).
- **Forbidden (No C++17/20):** Do not use `std::optional`, `std::string_view`, `std::clamp`, structured bindings (`auto [a, b]`), `if constexpr`, or `std::filesystem`.
- **Encouraged for Readability & Safety:** `nullptr`, `auto` (when the type is obvious), range-based `for`, simple lambdas (e.g., for `std::sort` or `std::find_if`), `std::vector`, `std::array`, `std::unique_ptr`, `enum class`, and small plain `struct`s.
- **Public Header Hygiene:** Keep the public interface of new `.h` files clean, minimal, and free of heavy STL template bloat so legacy files including them remain fast to compile and easy to read.

### B. Existing Legacy Files — Strict ISO C++03 Style
- Whenever editing an existing legacy file (whether inserting a hook, inline bugfix, or file-local `static` helper), strictly match the surrounding **C / C++03** style.
- **Never** introduce `nullptr`, `auto`, lambdas, `enum class`, or modern STL headers into existing legacy files. Always use `NULL`, legacy boolean/integer typedefs, and raw pointers matching the surrounding code.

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

## 4. Mandatory Documentation of Legacy Edits

Every single modification made to an existing legacy file **must** be documented inline with a comment identifying the author/feature and purpose:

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

*(Replace `author` with your contributor handle or feature tag so all legacy edits can be located via a single text search.)*

---

## 5. Project & Build File Rules

- **Maintained Visual Studio Projects:**
  - **`*_VS2022.vcxproj` / `.vcxproj.filters`** is the main active working project.
  - **`*_VS2013.vcxproj` / `.vcxproj.filters`** is kept in sync for legacy Windows XP compilation compatibility.
  - When adding new `.h` / `.cpp` files, register them in both **VS2022** and **VS2013** project/filter files.
  - Older project versions (such as **VS2005** and **VS2010**) are **not maintained**—do not update them.
- **Minimal `.vcxproj` Edits:** Do **not** alter compiler flags, preprocessor definitions, `<LanguageStandard>`, or build configurations in project files.
- **File Registration Only:** The *only* permitted modification to `.vcxproj` and `.vcxproj.filters` files is registering newly created `.h` and `.cpp` feature files.

---

## 6. Source File Encoding & Comments

- **New `Feature/` Files:** Save new `.h` / `.cpp` files as **UTF-8 without BOM** (enforced automatically by `.editorconfig`). Prefer ASCII/English comments; if a file ever needs non-ASCII wide string literals (`L"..."`), it **must** use **UTF-8 with BOM** because project files do not pass `/utf-8` to MSVC.
- **Existing Legacy Files:** Preserve the file's existing encoding and BOM state—never add a UTF-8 BOM to a BOM-less legacy file, and never mix encodings within one file. Write all edits and `// author:` comments in legacy files using plain ASCII.
- **Localization Files (`Utils/_*Text.cpp`, `Laptop/email.cpp`):** **Never strip the UTF-8 BOM** from files containing non-ASCII `L"..."` wide string literals; MSVC requires the BOM (without `/utf-8`) to compile localized text correctly.

---

## 7. Savegame Format Rules (Forward Compatibility)

The savegame is a sequential binary stream. New data is added through an optional **section tail** (`SaveSections`, `Feature/SaveSections/`) appended at the very end of the file, after the frozen legacy stream. The save version (`SAVE_GAME_VERSION`) is **not** bumped for section-backed data.

1. **Prefer `SaveSections` for new global / campaign / squad / profile data.** A new feature registers one entry in the `SaveSections` registry with a unique id (never reused) and write/read/reset handlers. Unknown sections are skipped by the reader; missing sections leave the feature at its default.
2. **Never insert blocks into the middle of the legacy stream or reorder existing blocks** — this breaks the frozen prefix and old-executable loading.
3. **Bump `SAVE_GAME_VERSION` only when the base structures or sector temp-files genuinely change** (`SOLDIERTYPE`, `MERCPROFILESTRUCT`, `OBJECTTYPE`, `TacticalStatusType`, `STRUCT_AIData`, `STRUCT_Statistics`, `GAME_OPTIONS`, `SOLDIERCREATE_STRUCT`). For those cases keep using the existing version-gated read logic.
4. **Some entities cannot be section-keyed** — `OBJECTTYPE` / `WORLDITEM` have no stable unique id, and enemies/civilians in unloaded sectors serialize as `SOLDIERCREATE_STRUCT` into `Maps\Temp\*.dat` (no `SaveGame()`/`LoadSavedGame()` call). Do not force such data into the tail; use the version-bump path instead.

