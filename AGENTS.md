# Правила работы с репозиторием (JA2 1.13 r7609 + AI)

Этот проект представляет собой модификацию на базе **Jagged Alliance 2 v1.13 (сборка 7609 + AI от Seven)**, компилируемую в **Visual Studio 2022**.

## Обязательные правила для любого кода

1. **Совместимость с версией 7609+AI:** Используй только API, структуры и типы данных (`INT8`, `UINT16`, `INT32`, `BOOLEAN`, `STR16`), существующие в этой кодовой базе. Не используй классы из ревизий r8000+.
2. **Архитектура новых фич:** Любую новую игровую механику пиши в отдельном классе (отдельные `.h` и `.cpp` файлы). В оригинальном коде оставляй только компактные вызовы.
3. **Декомпозиция:** Разбивай большие методы на более мелкие логические функции с понятными именами.
4. **Без магических чисел и строк:** Выноси все внутренние значения, лимиты и ключи в `const` / `constexpr` или `enum`. Балансные коэффициенты выноси в `.ini`.
5. **Комментарии в коде:** Все комментарии в C++ коде начинай строго с префикса `// travnik:`.
6. **Формат INI-файлов:** Комментарии к параметрам в `.ini` размещай только на новой строке перед параметром (через `;`). Никогда не пиши комментарии в той же строке после значения.
7. **Целостность проекта и сохранений:** При добавлении полей в игровые структуры (`SOLDIERTYPE`, `OBJECTTYPE` и др.) обязательно обновляй функции `Save` / `Load`. При создании новых `.h`/`.cpp` файлов учитывай необходимость их добавления в `.vcxproj` и `.vcxproj.filters`.
8. **Кодировка комментариев:** файлы с русскими комментариями сохраняй в **UTF-8 без BOM** (как в `Feature/ContainerLoot`); не смешивай cp1251 и UTF-8 в одном файле. Перед завершением задачи запускай `python docs/check_comment_encoding.py <изменённые файлы>` и убедись, что в комментариях нет mojibake (`Ð`, `Ñ`, `â€`, `ï¿½`).

---

# Workspace Instructions for AI Agents

## 1. Mandatory Coding Standard
- Before writing or modifying any code, read and strictly follow `docs/CODING_GUIDELINES.md`.
- **Summary of non-negotiable rules:**
  - Isolate all new feature logic in dedicated `.h` and `.cpp` files inside a new class (ISO C++14, MSVC `v143`).
  - Keep existing legacy files strictly ISO C++03 (`NULL`, legacy typedefs, no `auto`/`nullptr`/lambdas).
  - Never add new global variables or free global functions.
  - Mark every edit in an existing legacy file with a hook comment. In this repository the author tag is `travnik`, i.e. `// travnik: description` (or `// travnik: begin` / `// travnik: end`) — see the `// author: ...` rule in `docs/CODING_GUIDELINES.md`.
  - Only modify `.vcxproj` and `.vcxproj.filters` to register newly created `.h` and `.cpp` files — never change compiler or project settings.
  - If explicitly asked to refactor existing legacy code, read and follow `docs/REFACTORING_GUIDELINES.md`.
  - Save source files with Russian comments as UTF-8 **without BOM** (matching `Feature/ContainerLoot`); do not add a BOM to existing legacy files. Never mix cp1251/cp1252 and UTF-8 in one file. Before finishing, run `python docs/check_comment_encoding.py <files>` and ensure there is no mojibake in comments.

---

## 2. Repository Search & Context Boundaries
This repository is a large (~1.12M LOC) legacy C/C++ project. To avoid wasting context tokens and slowing down searches:
- **Always scope file searches (`grep`, symbol lookup, directory listing)** to the specific module directories relevant to the active task or feature specification.
- **Do NOT scan or read unrelated subsystems** (such as UI/front-end screens, map/world editors, multiplayer networking, low-level platform/graphics wrappers, or third-party external libraries) unless explicitly instructed by the user.
- When inspecting simulation headers for struct layouts or function signatures, read only the specific declarations needed rather than dumping entire large files into context.

---

## 3. Execution & Build Workflow
1. **Plan First, Code in Phases:** Break implementation into small, logical phases (e.g., class interface & scoring -> state execution -> legacy hook injection).
2. **Verify Compilation Continuously:** After completing each phase, run `msbuild` via the terminal on the target project/solution and resolve all compiler errors and warnings before moving to the next phase.
3. **Never Guess Legacy Signatures:** Always verify exact struct fields, enum values, macro definitions, and function signatures in existing headers before writing hook calls.
4. **Preserve Side-Effect Safety:** Verify whether existing legacy functions mutate global buffers or entity state before calling them inside evaluation loops.
