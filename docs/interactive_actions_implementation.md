# Interactive Actions — техническое описание (для доработки)

> travnik: технический документ для разработчика, который будет расширять или
> сопровождать фичу. Игровое описание — `docs/interactive_actions.md`.
> Отчёт о ходе порта — `docs/interactive_actions_status.md`.
>
> Источник-референс: `D:\Projects\Ja2_1dot13_source\source` (Flugente, r8278+,
> core commit `99f5be0e`). Целевая сборка: JA2 1.13 r7609 + AI (Seven), VS2022,
> Win32.

---

## 1. Архитектура модуля

Фича реализована как отдельный модуль **Tier 3** (см. `docs/CODING_GUIDELINES.md`
§1): именованный `namespace` в отдельном `.h`/`.cpp`; в legacy-файлах движка
оставлены только тонкие точки вызова с тегом `// travnik:`.

```
Feature/InteractiveActions/
├── InteractiveActions.h            // публичный API (namespace InteractiveActions)
├── InteractiveActionsTypes.h       // enum + struct Structure + struct ResultContext
├── InteractiveActionsInternal.h    // общая таблица данных (внутреннее)
├── InteractiveActions.cpp          // рантайм + определение таблицы + парсер XML
├── InteractiveActionsXml.cpp       // парсер InteractiveActions.xml
└── InteractiveActionsLua.h/.cpp    // Lua-мост (HandleLuaResult)
```

> Примечание: `InteractiveActions.cpp` содержит определения таблицы
> `gStructures`/`gStructureCount`; парсер в `InteractiveActionsXml.cpp` их
> заполняет. Общий доступ — через `InteractiveActionsInternal.h`.

---

## 2. Файлы и ответственность

| Файл | Ответственность |
|---|---|
| `InteractiveActionsTypes.h` | типы: `enum STRUCTURE_*`, `struct Structure`, `struct ResultContext` |
| `InteractiveActionsInternal.h` | `MAX_STRUCTURES`, `extern gStructures[]`, `extern gStructureCount` |
| `InteractiveActions.h` | публичные функции модуля (см. §3) |
| `InteractiveActions.cpp` | `PossibleAtGridNo`, `GetSkill`, `GetAPs`, `ExecuteResult`, `DoAction`, `DefaultResult`, `GetCursor`; определения таблицы |
| `InteractiveActionsXml.cpp` | `ReadStats()` + Expat-обработчики `StartElement`/`CharacterData`/`EndElement` |
| `InteractiveActionsLua.h/.cpp` | `HandleLuaResult(ctx)` — вызов `interactiveactions.lua` |

Все файлы зарегистрированы в `Tactical/Tactical_VS2022.vcxproj` и
`.vcxproj.filters` (фильтр `InteractiveActions`).

---

## 3. Публичный API (`namespace InteractiveActions`)

| Функция | Назначение |
|---|---|
| `BOOLEAN ReadStats( STR fileName )` | загрузка `InteractiveActions.xml` в таблицу |
| `UINT16 PossibleAtGridNo( INT32 sGridNo, UINT8 usLevel, UINT16& arusStructIndex )` | тип действия в точке (0 = нет); индекс записи в `arusStructIndex` |
| `UINT16 GetSkill( SOLDIERTYPE*, INT32 sGridNo, UINT8 usLevel, UINT16 usType )` | навык наёмника для действия (0 = не может) |
| `INT16 GetAPs( SOLDIERTYPE*, UINT16 usActionType )` | стоимость действия в AP |
| `void DoAction( INT32 sGridNo, SOLDIERTYPE* )` | выполнить действие (звуки + резолв результата) |
| `void DefaultResult( INT32 sGridNo, UINT8 ubID, BOOLEAN aSuccess )` | встроенный C++-результат |
| `void ExecuteResult( SOLDIERTYPE*, INT32 sGridNo, UINT16 possibleaction, INT32 difficulty, INT32 luaactionid, UINT16 skill )` | единая точка резолва (шов под MTA) |
| `UINT8 GetCursor( SOLDIERTYPE*, INT32 sGridNo, UINT32 uiCursorFlags )` | UICursor для структуры под курсором |
| `void HandleLuaResult( const ResultContext& ctx )` | вызов Lua-сценария (в `InteractiveActionsLua.h`) |

---

## 4. Типы данных

```cpp
// InteractiveActionsTypes.h
namespace InteractiveActions
{
    enum { STRUCTURE_NO_ACTION = 0, STRUCTURE_HACKABLE, STRUCTURE_READFILE,
           STRUCTURE_WATERTAP, STRUCTURE_SODAMACHINE, STRUCTURE_TYPE_MAX };

    struct Structure                    // одна запись <ACTION> из XML
    {
        INT16  sector;                  // -1 = любой
        INT8   sectorlevel;             // -1 = любой
        char   szTileSetName[20];
        std::vector<UINT16> tileindexvector;
        std::vector<INT32>  gridnovector;
        INT8   sLevel;                  // -1 = не важно
        UINT16 sActionType;             // STRUCTURE_*
        INT32  difficulty;
        INT32  luaactionid;             // -1 = нет сценария
        UINT16 usItemIndex;             // 0 = нет
    };

    struct ResultContext                // контекст для Lua-моста
    {
        INT16 sSectorX, sSectorY; INT8 bSectorZ;
        INT32 sGridNo; UINT8 bLevel, ubId;
        UINT16 usActionType; INT32 sLuaactionid, difficulty; UINT16 skill;
    };
}
```

Значения `STRUCTURE_*` **фиксированы XML-совместимостью** (`<sActionType>N`).
Если когда-нибудь добавятся MINIGAME/VARIOUS, их значения должны остаться 5 и 6.

---

## 5. Поток выполнения

```
Игрок кликает по структуре с пустыми руками
        │
        ▼
HandleItem()  (Tactical/Handle Items.cpp, хук)          ── PossibleAtGridNo()
        │   если действие есть:
        │   ├─ наёмник не у места → ubPendingAction = MERC_INTERACTIVEACTION
        │   │                        (разрешается в Overhead.cpp)
        │   └─ наёмник у места    → EVENT_SoldierInteractiveAction()
        ▼
SOLDIERTYPE::EVENT_SoldierInteractiveAction()            (Soldier Control.cpp, тонкий хук)
        │
        ▼
InteractiveActions::DoAction()                          (InteractiveActions.cpp)
        │   ├─ PossibleAtGridNo()  → тип + индекс
        │   ├─ GetSkill()          → навык
        │   ├─ звук действия
        │   └─ ExecuteResult()
        ▼
InteractiveActions::ExecuteResult()
        │   ├─ luaactionid >= 0 → HandleLuaResult(ResultContext)   (InteractiveActionsLua.cpp)
        │   └─ иначе            → DefaultResult()
        ▼
(опционально) scripts\interactiveactions.lua::HandleInteractiveActionResult(ctx)
        │   └─ может вызвать DoInteractiveActionDefaultResult() для встроенного результата
        ▼
DefaultResult(): сообщение / DrinkFromWaterTap() / продажа предмета
```

Курсор рисуется отдельной веткой (не участвует в исполнении):

```
GetProperItemCursor()  (Tactical/UI Cursors.cpp)
        │  ubCursor == INTERACTIVEACTIONCURS
        ▼
InteractiveActions::GetCursor()  → HACK_* / READFILE_* / WATERTAP_* / SODAMACHINE_*
```

---

## 6. Точки интеграции в legacy-коде (все с тегом `// travnik:`)

| Файл | Что добавлено | Назначение |
|---|---|---|
| `Tactical/Handle Items.h` | `#include "Feature/InteractiveActions/InteractiveActionsTypes.h"` | доступ к типам |
| `Tactical/Handle Items.cpp` | хук в `HandleItem` + include `InteractiveActions.h` | вход: клик по структуре |
| `Tactical/Soldier Control.h` | `MERC_INTERACTIVEACTION`, `EVENT_SoldierInteractiveAction`, `GetInteractiveActionSkill` | pending action и события |
| `Tactical/Soldier Control.cpp` | тонкие обёртки `EVENT_*` → `DoAction`, `GetInteractiveActionSkill` → `GetSkill` | делегирование в модуль |
| `Tactical/Overhead.cpp` | ветка `MERC_INTERACTIVEACTION` в обработчике pending action | запуск после подхода |
| `Tactical/UI Cursors.cpp` | вызовы `PossibleAtGridNo`/`GetCursor`; ветка `INTERACTIVEACTIONCURS` | курсор |
| `Tactical/Handle UI.cpp` | ветки `MOVEUI_TARGET_INTERACTIVEACTION` и `INTERACTIVEACTIONCURS` | превью пути и AP |
| `Tactical/Handle UI.h` | `#define MOVEUI_TARGET_INTERACTIVEACTION 16` | флаг режима UI |
| `Tactical/Item Types.h` | `INTERACTIVEACTIONCURS 27`, `UINT8 usHackingModifier` | курсорный enum и поле предмета |
| `Tactical/Interface.h` | `BG_HACKERSKILL` в enum фонов | навык взлома |
| `Tactical/Interface Cursors.h/.cpp` | `*_UICURSOR` (8 записей) | UICursor-база |
| `Utils/Cursors.h/.cpp` | `CURSOR_*` + `C_*` (8 записей) | курсорная база движка |
| `Init.cpp` / `Init.h` | вызов `InteractiveActions::ReadStats`; `AP_HACK/READFILE/WATERTAP/SODAMACHINE` | загрузка и AP |
| `GameSettings.cpp` | дефолты AP (300/50/20/30) | конфиг |
| `Strategic/LuaInitNPCs.cpp/.h` | регистрация `DoInteractiveActionDefaultResult`; вызов `InteractiveActions::DefaultResult` | Lua-функция результата |
| `Utils/XML_Items.cpp` | парсинг/запись `<usHackingModifier>` | инструменты взлома |
| `Utils/XML_Background.cpp` | парсинг `<hackerskill>` | фон |
| `Utils/_*Text.cpp`, `Utils/Text.h` | `szInteractiveActionText[0..8]` | локализация (8 языков) |

**Курсорные базы должны оставаться выровненными по индексам:**
`CURSOR_*` (`Utils/Cursors`), `C_*` (`Utils/Cursors`), `*_UICURSOR`
(`Interface Cursors`), `INTERACTIVEACTIONCURS` (`Item Types.h`).

---

## 7. Конфигурация и данные

| Артефакт | Путь | Примечание |
|---|---|---|
| Правила действий | `GameDirectory/Data/TableData/Map/InteractiveActions.xml` | 20 записей, только generic |
| Сценарии | `GameDirectory/Data/Scripts/interactiveactions.lua` | каркас + 2 примера (id 1000/1001) |
| Курсоры | `GameDirectory/Data/CURSORS/*.sti` | 8 файлов |
| Звуки | `GameDirectory/Data/Sounds/*.wav` | `keyboard_typing`, `book_pageturn1`, `soda_machine` |
| AP | `GameSettings.cpp` (`APConstants`, INI) | `AP_HACK=300`, `AP_READFILE=50`, `AP_WATERTAP=20`, `AP_SODAMACHINE=30` |

Деплой данных в игру: `D:\Projects\JA2_Game\Data-Features\SDO\` (XML, Lua).

---

## 8. Парсер XML (`InteractiveActionsXml.cpp`)

- Построен на Expat, по образцу остальных загрузчиков проекта
  (`FileOpen`/`FileRead` + `XML_Parser`).
- Структура: `struct ParseData` + три обработчика `StartElement`,
  `CharacterData`, `EndElement` в анонимном `namespace`; вход —
  `InteractiveActions::ReadStats(STR fileName)`.
- Заполняет таблицу `gStructures` (через `InteractiveActionsInternal.h`),
  выставляет `gStructureCount` по закрытию корневого тега.
- **Важно:** список распознаваемых элементов задаётся в `StartElement`. При
  добавлении нового тега его нужно внести **и** в список `StartElement`
  (иначе парсер в него не зайдёт), **и** в обработчик `EndElement`.
  (Именно так возник баг с `<usItemIndex>` — см. §11.)

---

## 9. Lua-мост (`InteractiveActionsLua.cpp`)

- Создаёт одноразовое Lua-состояние (`LuaScopeState`), регистрирует ванильный
  API (`IniFunction(TRUE)` + `IniGlobalGameSetting`) и вычисляет
  `scripts\interactiveactions.lua`.
- Контекст передаётся **одной таблицей** через обёртку `LuaFunction`
  (`TableOpen()/TParam("key", value)/TableClose()`), по образцу
  `Strategic/UndergroundInit.cpp`.
- Аргументов в вызове — `0` (функция читает поля `ctx`).

**Отличие от референса:** оригинал передаёт 10 позиционных аргументов. Порт
использует таблицу `ctx` — это осознанное отступление от байтовой совместимости.
Эталонные сценарии из `Overhead.lua` при переносе требуют адаптации под `ctx`.

---

## 10. Известные ограничения и заметки

1. **Взлом недоступен** — нет `<hackerskill>` ни у одного фона
   (`BG_HACKERSKILL = 0`). Успех-ветка готова.
2. **`gubModderLuaData` не сохраняется** в savegame → одноразовость через
   `SetModderLUAFact` сбрасывается после загрузки.
3. **Курсор только с пустыми руками** — поведение оригинала.
4. **`Items.xml` не менялся** — предмет 312 без `<usPrice>` (бесплатно).
5. **Wall-decorations/decals не распознаются** — в r7609 нет
   `GetStructForLevelNodeOfTypeRange`; `PossibleAtGridNo` использует только
   `FindStructure(..., STRUCTURE_GENERIC)`.

---

## 11. Исправленные баги

### `<usItemIndex>` не читался парсером

В исходном `Tactical/XML_InteractiveTiles.cpp` обработчик **закрытия** элемента
разбирал `usItemIndex`, но обработчик **открытия** не включал его в список
распознаваемых свойств. Парсер спускается только в известные элементы, поэтому
`<usItemIndex>` молча пропускался и автомат никогда не получал товар. Исправлено
добавлением `strcmp(name, "usItemIndex") == 0` в список свойств `StartElement`.
При переносе парсера в `InteractiveActionsXml.cpp` фикс сохранён.

---

## 12. Задачи на будущее (по убыванию сложности)

### 12.1. MTA-взлом (многоходовое действие)

Оригинал делает взлом длительным действием через Multi-Turn Action
(`StartMultiTurnAction(MTA_HACK, gridno)`, `UpdateMultiTurnAction()`,
`CancelMultiTurnAction()`, `GetAPsForMultiTurnAction(pSoldier, MTA_HACK)`).

В r7609 MTA-система отключена: в `Soldier Control.h` остались только
`MTA_NONE/MTA_FORTIFY/MTA_REMOVE_FORTIFY/MTA_FILL_SANDBAG`, `MTA_HACK`
отсутствует, `usMultiTurnAction` заменён на `ubTacticalTurns`.

**Шов для миграции:** вся точка резолва — `InteractiveActions::ExecuteResult()`.
Чтобы перейти на MTA, достаточно заменить вызов `HandleLuaResult`/`DefaultResult`
на запуск MTA-действия, не трогая остальную логику.

### 12.2. Подсистема взлома ПВО (`sSamHackStatus`)

Отдельный проект, затрагивает формат savegame и расчёт зон ПВО. Шаги:

1. Добавить `INT8 sSamHackStatus;` в `StrategicMapElement` (`strategic.h`) —
   ⚠️ **изменение формата savegame**.
2. Инициализировать `sSamHackStatus = 100` при создании SAM-сайтов.
3. Функция `SetSamHackStatus()` в `strategicmap.cpp` + объявление в `.h`.
4. Переписать `UpdateAirspaceControl` под
   `samrangeratio = bSAMCondition * sSamHackStatus / 10000.0f`.
5. Lua-обёртки `Get/SetSamSiteHackStatus` + регистрация в `IniFunction`.
6. Сценарии «взломать/отвзломать» в `interactiveactions.lua`.

### 12.3. Wall decorations / decals

Требует `GetStructForLevelNodeOfTypeRange` /
`GetTypeRegionIndexForLevelNodeOfTypeRange` (в r7609 отсутствуют). Тогда
`PossibleAtGridNo` сможет находить навесные терминалы и огнетушители.

### 12.4. VARIOUS / MINIGAME

- **VARIOUS** — нет курсора `gearwheel.sti`; «картинные» действия требуют
  `DisplayPictureTactical`, крафтовые — wall-decal API. Реализуемо урезанно
  (курсор + звуковые действия: бильярд, ТВ, касса).
- **MINIGAME** — требует полноэкранного мини-игрового интерфейса
  (`SetMiniGameType`, `SetPendingNewScreen(MINIGAME_SCREEN)`), которого нет.
  **Непортируемо** без крупной разработки.

### 12.5. Одноразовость через факты

Заменить `SetModderLUAFact`/`GetModderLUAFact` на игровые факты
(`SetFact`/`CheckFact`), которые сохраняются в savegame.

### 12.6. Конкретные сектора в XML

Добавить `<SectorGrid>`/`<sectorlevel>`/`<sStructureGridno>` ключевым объектам.
Механика наслоения уже реализована в `PossibleAtGridNo` (§3.1 игрового дока).

---

## 13. Инвентарь Lua-API (доступно / недоступно)

| Функция | Есть в r7609? |
|---|---|
| `SetScreenMsg`, `Get/SetModderLUAFact`, `GiveExp` | ✅ |
| `CreateItemInvOrFloor`, `DestroyOneItemInInventory`, `HasItemInInventory` | ✅ |
| `SoldierSpendMoney`, `AddTransactionToPlayersBook` | ✅ |
| `PlaySound` | ✅ |
| `CheckFact`, `GetFact`, `SetFactTrue`, `SetFactFalse` | ✅ |
| `DisplayPictureTactical` | ❌ |
| `SetMiniGameType` | ❌ |
| `AddIntel` | ❌ |
| `Get/SetSamSiteHackStatus` | ❌ (см. §12.2) |
| `DestroyAndReplaceDecal` | ❌ |
| `SetPhotoState` / `GetPhotoData` / `SetPhotoFactLaptopData` | ❌ |

«Богатый» контент референса (~162 КБ `Overhead.lua`) на 90% опирается на
отсутствующие подсистемы. Переносимы: сообщения, предметы, деньги, опыт, факты,
звуки.

---

## 14. Проверки при доработке

- Сборка: `ja2_VS2022.sln`, Debug Win32 (VS2022). Новые `.h`/`.cpp` — в
  `Tactical_VS2022.vcxproj` и `.filters`.
- Кодировка: `python docs/check_comment_encoding.py <файлы>` (UTF-8 без BOM,
  без mojibake).
- Комментарии к своим правкам — строго с префиксом `// travnik:` (Lua — `-- travnik:`).
- Новые Lua-функции регистрировать в `IniFunction` (`Strategic/LuaInitNPCs.cpp`).
- Деплой данных в `D:\Projects\JA2_Game\Data-Features\SDO\`.
