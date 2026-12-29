# AI Agent Instructions for Ja2_AI

Canonical project instructions and coding standards live in `docs/`. Before making changes, read:

- `docs/AGENTS.md` — mandatory workflow, ask-before-assuming rule, search boundaries, build/verification steps, and commit conventions.
- `docs/CODING_GUIDELINES.md` — mandatory architecture (4-tier isolation), C++03/C++14 dialect rules, `// <handle>:` / `// <handle>_AI:` legacy edit markers, VS2022/VS2026 project sync (`python tools/sync_vs2026.py`), savegame rules, and asset degradation rules.
- `docs/REFACTORING_GUIDELINES.md` — required whenever refactoring legacy code.
- `docs/JA2_LANDMINES.md` — catalog of known legacy engine traps and invariants (consult during reviews and bug hunts).

For machine-local build output paths or custom binary names, copy `ja2.user.props.example` to gitignored `ja2.user.props` instead of editing tracked `.vcxproj` or `.props` files.
