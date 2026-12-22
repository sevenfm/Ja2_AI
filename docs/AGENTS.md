# Workspace Instructions for AI Agents

## 0. Ask Instead of Assuming (Mandatory)
- **When in doubt, ask the user first** — do not silently pick an interpretation for anything important. This applies especially to:
  - **Intended game behavior & balance:** gameplay rules, AI decisions, formulas, numbers/thresholds, edge cases, and whether vanilla/1.13 behavior should be preserved or changed.
  - **Feature design:** scope, UI/UX, INI/XML options and defaults, savegame impact, interaction with existing features and mods.
  - **Specific places in code:** which function/hook/file is meant when several candidates exist, or whether a suspicious legacy behavior is a bug or intentional.
  - **Ambiguous or conflicting requirements**, and any change that is risky, broad, or hard to revert.
- Ask concise, concrete questions (offer options with a recommended choice when possible) and wait for the answer before implementing the affected part. Independent, clearly specified work may continue meanwhile.
- Trivial, low-risk, easily reversible details (local naming, formatting, obvious mechanical fixes) do not need confirmation — but state any non-obvious assumptions explicitly in the final summary.
- Never present guesses as facts: if something could not be verified in code, data, or docs, say so.
## 1. Mandatory Coding Standard
- Before writing or modifying any code, read and strictly follow `docs/CODING_GUIDELINES.md` (mirrored verbatim in `.agents/rules/CODING_GUIDELINES.md` for Antigravity; keep both copies identical when updating guidelines).
- If explicitly asked to refactor existing legacy code, read and follow `docs/REFACTORING_GUIDELINES.md` (mirrored verbatim in `.agents/rules/REFACTORING_GUIDELINES.md`).
- **Summary of non-negotiable rules:**
  - **Proportional Isolation (4-Tier Rule — see `docs/CODING_GUIDELINES.md` §1):**
    1. **Inline legacy edit (≤ ~20–30 lines):** Localized bugfix or single-use logic in an existing legacy function (C++03 style).
    2. **File-local `static` helper (or existing domain file):** Small helper (~15–80 lines) reused inside one legacy `.cpp`, or an addition that naturally belongs to an existing focused domain file (e.g., `SoldierUtils.cpp`, `TacticalActionHandlers.cpp`).
    3. **Separate `.h`/`.cpp` with a named `namespace` (ISO C++14):** Standalone feature or cross-subsystem helper module whose API is a group of functions with no per-instance state (hide internal helpers/state in an anonymous `namespace` in the `.cpp`; **do not** create all-`static` "fake classes").
    4. **Separate `.h`/`.cpp` with a real C++ `class` (ISO C++14):** Only when you need instantiated objects (multiple instances, scoped multi-phase execution context, RAII, or polymorphism/inheritance). Avoid splitting small features into premature micro-files.
  - Keep all edits in existing legacy files strictly ISO C++03 (`NULL`, legacy typedefs, no `auto`/`nullptr`/lambdas/new STL headers).
  - Never add new global variables or free functions in the global namespace (use a named `namespace` or `class` for new cross-file APIs, an anonymous `namespace` in a new `.cpp`, or file-local `static` in a single legacy `.cpp`).
  - Mark behavioral/logic changes, bugfixes, and feature hooks in existing legacy files with `// author: description` (or `// author: begin` / `// author: end`), where `author` is the GitHub handle of the responsible developer: `// sevenfm:` for manual edits, `// sevenfm_AI:` for AI-generated/assisted edits (generally `<handle>` / `<handle>_AI`). Never use bare AI tool names like `// Gemini:` or `// Claude:` as the tag. Do **not** add tombstone or noise comments for pure deletions, dead-code removal, mechanical `#include` edits, or moving existing declarations into headers (git history tracks those).
  - **Commit Message Format & Automatic `rXXXX` Revision Tags:**
    - Do **not** manually add `rXXXX - ` prefixes to commit messages. Incremental `rXXXX` revisions are assigned automatically as Git tags on `main` by `.github/workflows/auto-rev-tag.yml` — **one sequential tag per `.exe`-modifying C/C++ commit** (including refactorings, since each source change produces a new `.exe` players may report bugs against; works uniformly across TortoiseGit, CLI, AI commits, and GitHub web PR merges). Docs, `.agents/`, `.github/`, and `GameDirectory`/INI/XML/asset-only commits are skipped automatically.
    - When an AI agent creates a git commit automatically (or a commit is significantly AI-authored), append an AI attribution tag to the first line of the commit message—such as `(by AI)`, `(by Gemini)`, `(by Claude)`, `(by Codex)`, or `(co-authored with AI/Claude)`—so AI-authored commits are clearly identifiable in `git log` regardless of which agent a contributor uses.
    - For every feature, behavioral change, or bugfix commit, include a blank line and a short, human-readable body explaining **what was changed and why**—typically one short paragraph for a focused change, or one short paragraph per distinct logical change in a larger commit (keep it concise, not a full article, and avoid repeating the file list). Trivial changes and 1-line tweaks do not need a detailed body.
  - Only modify `*_VS2022.vcxproj` and `*_VS2022.vcxproj.filters` to register newly created `.h` and `.cpp` files—never change compiler or project settings.
  - Preserve existing file encodings and BOMs in legacy files (write plain ASCII in legacy edits; never add a BOM to BOM-less legacy files and never strip the UTF-8 BOM from `Utils/_*Text.cpp` or files with non-ASCII `L"..."` literals). Save new `Feature/` files as UTF-8 without BOM (see section 6 of `docs/CODING_GUIDELINES.md`).
  - **Graceful asset degradation (see `docs/CODING_GUIDELINES.md` §8):** Features using new or extended external assets (`.sti`, audio, XML/INI/Lua) must never crash when those files are missing or outdated—validate file existence and `.sti` subimage counts (`usNumberOfObjects`), fall back to placeholders or cleanly disable only the affected part, and show an informative warning (e.g., via the startup asset check in `MainMenuScreen.cpp`).

---

## 2. Repository Search & Context Boundaries
This repository is a large (~1.12M LOC) legacy C/C++ project. To avoid wasting context tokens and slowing down searches:
- **Always scope file searches (`git grep`, `rg`, symbol lookup, directory listing)** to the specific module directories relevant to the active task or feature specification. Prefer `git grep` for tracked C/C++ source searches (never run unscoped `rg` at repo root—it traverses `build/` and can hang); reserve `rg` for untracked `GameDirectory/` XML/INI/Lua, `.agents/`, logs, and external `Bugs/` folders, and `gh` for GitHub PRs/issues on `sevenfm/Ja2_AI`.
- **Do NOT scan or read unrelated subsystems** (such as UI/front-end screens, map/world editors, low-level platform/graphics wrappers, or third-party external libraries) unless explicitly instructed by the user. `Ja2_AI` is **single-player only** (there is no multiplayer—ignore dead legacy `Multiplayer/` code and never cite or maintain MP hooks).
- When inspecting simulation headers for struct layouts or function signatures, read only the specific declarations needed rather than dumping entire large files into context.
- **CodeGraph MCP (`codegraph_explore`) — use selectively, not blindly:**
  - **Use it when** tracing multi-file call chains, checking callers/blast radius before hooking or modifying a legacy function, or mapping connections across subsystems (pass `projectPath` pointing to the `Ja2_AI` repo root when working from a multi-folder workspace).
  - **Skip it (use `read_file` or scoped `grep` instead) when** you already know the target file/lines, inspecting docs/configs/`.vcxproj`, auditing preprocessor macros/`#ifdef` branches, or tracking all reads/writes of a global variable or struct field (tree-sitter does not expand macros or track global state mutations).
- **Clangd MCP (`clangd_*`) — use selectively for compiler-accurate bug hunting:**
  - **Use it when** you need compiler/preprocessor-exact answers that tree-sitter cannot provide: finding all references to a specific struct field (e.g. `SOLDIERTYPE::bAction`) or global variable (`clangd_find_references`), resolving macros/overloads/typedefs (`clangd_definition`, `clangd_hover`), or checking file diagnostics (`clangd_diagnostics`). Always pass `projectPath` pointing to the `Ja2_AI` repo root, and pass 1-based `line` + `symbol` name.
  - **Skip it when** you only need to read known files, inspect docs/configs, or map high-level multi-hop call flows (CodeGraph is faster for broad call-graph exploration).

---

## 3. Execution & Build Workflow
1. **Plan First, Code in Phases:** Break implementation into small, logical phases (e.g., class interface & scoring -> state execution -> legacy hook injection).
2. **Verify Compilation Continuously:** After completing each phase, run `python .agents/skills/ja2-review/scripts/ja2_build.py` (wraps VS2022 `MSBuild.exe` for `--file`, `--project`, `--diff`, or `--all`, supports `--configs Debug MapEditor`, and supports isolated `--asan` builds in `build/ASAN_<Config>/` without modifying `.vcxproj` files) and resolve all compiler errors before moving to the next phase.
3. **Never Guess Legacy Signatures:** Always verify exact struct fields, enum values, macro definitions, and function signatures in existing headers before writing hook calls.
4. **Preserve Side-Effect Safety:** Verify whether existing legacy functions mutate global buffers or entity state before calling them inside evaluation loops.
5. **Deterministic Static Analysis (`Cppcheck` + `clang-tidy` + MSVC `/analyze`) — for PR reviews, commit checks, and bug hunts:**
   - Run `python .agents/skills/ja2-review/scripts/ja2_static_analyze.py` (wraps **Cppcheck** + VS2022 **`clang-tidy`** `clang-analyzer-*`/`bugprone-*` and auto-refreshes `compile_commands.json` when `*_VS2022.vcxproj` changes). Add `--tool all` (or `--tool msvc`) to include **MSVC Code Analysis** (`/analyze`, PREfast C6xxx: uninitialized locals, NULL derefs, buffer overruns, printf mismatches) for Medium/Large PRs and bug hunts.
   - **When to run:** Always during PR reviews and commit audits (`--diff <base> <head> --diff-lines-only` for legacy diffs; full-file `--strict` on newly added `Feature/` files), before finalizing non-trivial C++ changes (`--diff HEAD --diff-lines-only`), and during targeted bug hunts (`--files <file_or_module>`).
   - **When to skip:** Pure docs/config/INI/XML/Lua edits, trivial 1–5 line edits, or whole-repo sweeps (never run across all 570 legacy files at once).
   - **Mandatory triage:** Always verify every reported finding directly in source before reporting or fixing it—never dump raw analyzer warnings or act on unverified legacy false positives.
   - **MSVC-exact inspection (`ja2_build.py` modes, isolated in `build/MSVC_TOOLS/`):** `--layout <STRUCT...> [--compare-ref <base>]` prints compiler-exact struct offsets/padding/`sizeof` and diffs them against another ref (**mandatory for PRs touching saved structs** — savegame ABI); `--preprocess --file <tu.cpp> [--lines-in <header>] --lines A-B` shows MSVC macro/`#ifdef` expansion; `--show-includes --file <tu.cpp> [--why <header>]` explains include chains. Use these instead of guessing when clangd's (clang-based) view of layouts or macros might differ from MSVC.
6. **Crash Dumps, ASan & `Feature/` Unit Tests:**
   - **Crash `.dmp` files:** Run `python .agents/skills/ja2-review/scripts/ja2_dump_analyze.py --dump <file.dmp>` (wraps `cdb.exe` with local PDB resolution) to extract exact exception codes, stacks, and local variables before guessing root causes.
   - **Runtime memory bugs (heap overflow / UAF):** Use `ja2_build.py --all --configs Debug --asan` to produce an isolated ASan-instrumented build in `build/ASAN_Debug/out/` without touching `.vcxproj` files or normal builds.
   - **Decoupled `Feature/` logic:** Keep pure C++14 math/scoring/parsing/state helpers free of legacy global headers when practical, and verify them with standalone `doctest` suites via `python .agents/tests/run_tests.py` (add `--asan` to check memory safety in ~4s).
