# SaveSections: текущая реализация

> travnik: описание фактического состояния реализации forward-совместимого
> формата сейвов в текущей (Debug) сборке. Дополняет план/исследование в
> `docs/SAVE_SECTIONS_FORWARD_COMPAT.md`.

Статус: **реализовано и собирается** (`ja2_VS2022.sln`, Debug/Win32, `EXIT=0`).

---

## 1. Назначение

Дать обеим сборкам возможность:
1. писать legacy-сейв версии **151** (для старого exe);
2. читать сейвы друг друга;
3. добавлять новые данные без поломки совместимости — через **секции**.

Реализовано три механизма:
- **Секционный хвост** — новые данные пишутся блоками `id`/`size` в конце сейва.
- **Режим «save as base 151»** — ini-флаг, сейв без секций и со штампом 151.
- **Совместимость с соседней сборкой** — чтение/пропуск инлайн-блока биваков (152).

---

## 2. Версии (GameVersion.h)

| Маркер | Значение | Назначение |
|---|---|---|
| `SQUAD_BIVOUAC_SAVEGAME` | 152 | инлайн-блок биваков соседней сборки |
| `SAVE_SECTIONS` | 153 | секционный хвост (текущая) |
| `SAVE_GAME_VERSION` | = `SAVE_SECTIONS` (153) | штампуемая версия по умолчанию |
| `SAVE_BASE_VERSION` | = `SNITCH_TRAIT_EXTENDED` (151) | цель режима «save as base» |

Семантика: `< 152` → нет блока биваков; `< 153` → нет секционного хвоста.

---

## 3. Состав файлов

### Новые (Feature/)

| Файл | Роль |
|---|---|
| `Feature/SaveSections/SaveSectionTypes.h` | `SaveSectionHeader`, `SAVE_SECTION_INVALID`, `SAVE_SECTION_END` |
| `Feature/SaveSections/SaveSections.h` | интерфейс `SaveSections` |
| `Feature/SaveSections/SaveSections.cpp` | реализация записи/чтения секций |
| `Feature/SquadBivouacCompat/SquadBivouacCompat.h` | интерфейс шима биваков |
| `Feature/SquadBivouacCompat/SquadBivouacCompat.cpp` | skip/placeholder блока 152 |

### Изменённые (legacy)

| Файл | Правка |
|---|---|
| `GameVersion.h` | маркеры версий (§2) |
| `SaveLoadGame.cpp` | интеграция секций и блока биваков (§5) |
| `SaveLoadScreen.cpp` | статус `SLS_SAVED_GAME_VERSION_TOO_NEW`, различение `>`/`<` |
| `GameSettings.h/.cpp` | ini-опция `SAVE_AS_BASE_VERSION` → `fSaveAsBaseVersion` |
| `Utils/Text.h` + 8 `_*Text.cpp` | строка `SLG_SAVED_GAME_VERSION_TOO_NEW` |
| `Tactical/Tactical_VS20xx.vcxproj(.filters)` | регистрация новых файлов |

---

## 4. Формат секционного хвоста

```
[ ... legacy prefix (заморожен, версия 151) ... ]
[ SaveSectionHeader ][ payload ]   // секция 1
[ SaveSectionHeader ][ payload ]   // секция 2
...
[ SaveSectionHeader{ SAVE_SECTION_END, 0, 0 } ]
```

`SaveSectionHeader` (12 байт): `UINT32 uiId`, `UINT32 uiVersion`, `UINT32 uiSize`.

Правила чтения (`SaveSections::ReadAll`):
1. читать заголовок; `uiId == SAVE_SECTION_END` → успех; неполное чтение → провал;
2. неизвестный `uiId` → `SkipSection` (`FileSeek` по `uiSize`);
3. известный → обработчик; после — сверка прочитанного с `uiSize`.

Реестр секций (`GetRegistry`) — терминированный записью с `uiId == SAVE_SECTION_INVALID`.
**Сейчас реестр пуст** (только терминатор): механизм работает, но новых данных ещё нет.

---

## 5. Точки интеграции в SaveLoadGame.cpp

### 5.1 Запись

- Локальные переменные (начало `SaveGame`):
  ```c
  const BOOLEAN fSaveAsBaseVersion = gGameExternalOptions.fSaveAsBaseVersion;
  const UINT32 uiTargetSaveVersion = fSaveAsBaseVersion ? SAVE_BASE_VERSION : SAVE_GAME_VERSION;
  ```
- Штамп версии: `SaveGameHeader.uiSavedGameVersion = uiTargetSaveVersion;` (до `CalcJA2EncryptionSet`).
- **Блок биваков** (после squad info, `uiTargetSaveVersion >= SQUAD_BIVOUAC_SAVEGAME`):
  `SquadBivouacCompat::WritePlaceholder(hFile)`.
- **Секционный хвост** (после campaign stats, `!fSaveAsBaseVersion`):
  `SaveSections::WriteAll(hFile)`.

### 5.2 Чтение

- **Блок биваков** (после squad info, `guiCurrentSaveGameVersion >= SQUAD_BIVOUAC_SAVEGAME`):
  `SquadBivouacCompat::SkipBlock(hFile)`.
- **Секционный хвост** (после campaign stats, `guiCurrentSaveGameVersion >= SAVE_SECTIONS`):
  `SaveSections::ReadAll(hFile)`.

---

## 6. Совместимость с блоком биваков (152)

Соседняя сборка пишет самоописывающийся инлайн-блок сразу после squad info.
Формат: `UINT32 marker` (1 = без size, 2 = со size), `UINT32 size` (v2+), `UINT32 numSquads`,
затем на отряд `UINT32 slotCount` + `slotCount × OBJECTTYPE::Save()`.

`SquadBivouacCompat::SkipBlock`:
- `marker == 1` → парсит полностью (`OBJECTTYPE::Load`);
- иной → читает `size` и `FileSeek`; предохранитель `size ∈ (0, 64 MiB]`.

`SquadBivouacCompat::WritePlaceholder`:
- пишет `marker = 0xFFFFFFF0`, `size = 1`, тело 1 байт → сосед пропускает через seek.

> Временная заплатка: удаляется после перевода соседней сборки на секции.

---

## 7. Режим «save as base 151»

- Ini: `[Savegame compatibility] SAVE_AS_BASE_VERSION` (по умолчанию `FALSE`),
  читается в `LoadGameExternalOptions()` → `gGameExternalOptions.fSaveAsBaseVersion`.
- При включении: штамп 151, хвост и блок биваков не пишутся.
- Загрузка 151: гейты `< 152`/`< 153` ложны → читается чистый legacy-поток.

---

## 8. UI и локализация

- `CompareSaveGameVersion`: `>` → `SLS_SAVED_GAME_VERSION_TOO_NEW`, `<` → `..._OUT_OF_DATE`.
- `SaveLoadGameNumber`: ветка сообщения `SLG_SAVED_GAME_VERSION_TOO_NEW`.
- Строка добавлена в `Text.h` и все 8 языков (33 записи массива, консистентно).

---

## 9. Проверки

| Проверка | Результат |
|---|---|
| Сборка `ja2_VS2022.sln` Debug/Win32 | ✅ `EXIT=0` |
| Кодировки изменённых файлов | ✅ (восстановлен legacy-байт `0xFC`) |
| XML `.vcxproj`/`.filters` | ✅ валиден, без дублей |
| Согласованность локализации | ✅ 33/33 во всех языках |
| Старт exe | ✅ доходит до меню (медленный старт Debug — не регрессия) |

**Не проверено (требует запуска игры):**
- загрузка сейва соседней сборки (152) — пропуск блока биваков;
- round-trip своей партии (153) — секции и терминатор;
- режим `SAVE_AS_BASE_VERSION` — загрузка в старом exe.

---

## 10. Известные ограничения

- Реестр секций пуст — новых сохраняемых данных пока нет.
- `WritePlaceholder` — временная заплатка до миграции соседа на секции.
- Legacy-префикс заморожен на 151; новые данные — только секциями.
