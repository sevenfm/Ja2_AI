# Interactive Actions — техническое описание (для доработки)

> travnik: технический документ для разработчика, который будет расширять или
> сопровождать фичу. Игровое описание — `docs/interactive_actions.md`.
> Отчёт о ходе порта — `docs/interactive_actions_status.md`.
>
> Источник-референс: репозиторий JA2 1.13 (Flugente) (Flugente, r8278+,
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
├── InteractiveActions.cpp          // рантайм (таблица читается из InteractiveActionsXml.cpp)
├── InteractiveActionsXml.cpp       // парсер InteractiveActions.xml + определение таблицы
└── InteractiveActionsLua.h/.cpp    // Lua-мост (HandleLuaResult)
```

> Примечание: определение таблицы `gStructures` (теперь `std::vector<Structure>`,
> растёт по мере надобности) живёт в `InteractiveActions.cpp`; парсер в
> `InteractiveActionsXml.cpp` её заполняет через `ReadStats()`. Общий доступ —
> через `InteractiveActionsInternal.h`.

---

## 2. Файлы и ответственность

| Файл | Ответственность |
|---|---|
| `InteractiveActionsTypes.h` | типы: `enum STRUCTURE_*`, `struct Structure`, `struct ResultContext` |
| `InteractiveActionsInternal.h` | `extern std::vector<Structure> gStructures` |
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
| `UINT16 PossibleAtGridNo( INT32 sGridNo, UINT8 usLevel, UINT16& arusStructIndex, INT32* psBaseGridNo = NULL )` | тип действия в точке (0 = нет); индекс записи в `arusStructIndex`, базовый грид совпавшей структуры — в `psBaseGridNo` |
| `UINT16 GetSkill( SOLDIERTYPE*, INT32 sGridNo, UINT8 usLevel, UINT16 usType )` | навык наёмника для действия (0 = не может) |
| `INT16 GetAPs( SOLDIERTYPE*, UINT16 usActionType )` | стоимость действия в AP |
| `void DoAction( INT32 sGridNo, SOLDIERTYPE* )` | выполнить действие (звуки + резолв результата) |
| `INT32 TryHandleItem( SOLDIERTYPE*, INT32 sGridNo, UINT16 usHandItem, BOOLEAN fFromUI )` | тонкий хук для legacy `HandleItem`: guards, подход, AP, pending action (review 5.4) |
| `BOOLEAN DefaultResult( INT32 sGridNo, UINT8 ubID, BOOLEAN aSuccess )` | встроенный C++-результат (TRUE = реальный успех) |
| `BOOLEAN ExecuteResult( SOLDIERTYPE*, INT32 sGridNo, UINT16 possibleaction, INT32 difficulty, INT32 luaactionid, UINT16 skill )` | единая точка резолва (шов под MTA); возвращает реальный исход |
| `UINT8 GetCursor( SOLDIERTYPE*, INT32 sGridNo, UINT32 uiCursorFlags )` | UICursor для структуры под курсором |
| `BOOLEAN HandleLuaResult( const ResultContext& ctx, BOOLEAN* pfRealSuccess = NULL )` | вызов Lua-сценария (в `InteractiveActionsLua.h`); в `pfRealSuccess` — реальный исход от скрипта |
| `BOOLEAN SaveSection( HWFILE )` | запись секции счётчиков использования в хвост сейва |
| `BOOLEAN LoadSection( HWFILE, UINT32 uiVersion, UINT32 uiSize )` | чтение секции счётчиков |
| `void ResetSection()` | сброс счётчиков (новая игра / перед загрузкой) |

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
        UINT16 usUses;                  // 0 = безлимит, иначе лимит успешных использований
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
HandleItem()  (Tactical/Handle Items.cpp, тонкий хук)   ── InteractiveActions::TryHandleItem()
        │   если действие есть:
        │   ├─ наёмник не у места → ubPendingAction = MERC_INTERACTIVEACTION
        │   │                        (разрешается в Overhead.cpp)
        │   └─ наёмник у места    → EVENT_SoldierInteractiveAction()
        ▼
SOLDIERTYPE::EVENT_SoldierInteractiveAction()            (Soldier Control.cpp, тонкий хук)
        │
        ▼
InteractiveActions::DoAction()                          (InteractiveActions.cpp)
        │   ├─ PossibleAtGridNo()  → тип + индекс (учитывает лимит <usUses>)
        │   ├─ GetSkill()          → навык
        │   ├─ звук действия
        │   ├─ ExecuteResult()
        │   └─ при реальном успехе (ExecuteResult() вернул TRUE) → AddObjectUse() инкремент счётчика
        │        и, если достигнут лимит, разовое сообщение «Объект больше не доступен»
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
| `Tactical/Handle Items.cpp` | тонкий хук в `HandleItem` → `InteractiveActions::TryHandleItem(...)` | вход: клик по структуре (review 5.4) |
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
| Сценарии | `GameDirectory/Data/Scripts/interactiveactions.lua` | каркас + 2 примера (id 5/6) |
| Курсоры | `GameDirectory/Data/CURSORS/*.sti` | 8 файлов |
| Звуки | `GameDirectory/Data/Sounds/*.wav` | `keyboard_typing`, `book_pageturn1`, `soda_machine` |
| AP | `GameSettings.cpp` (`APConstants`, INI) | `AP_HACK=50`, `AP_READFILE=50`, `AP_WATERTAP=20`, `AP_SODAMACHINE=30` |

Деплой данных в игру: `GameDirectory/Data-Features/SDO/` (XML, Lua).

---

## 8. Парсер XML (`InteractiveActionsXml.cpp`)

- Построен на Expat, по образцу остальных загрузчиков проекта
  (`FileOpen`/`FileRead` + `XML_Parser`).
- Структура: `struct ParseData` + три обработчика `StartElement`,
  `CharacterData`, `EndElement` в анонимном `namespace`; вход —
  `InteractiveActions::ReadStats(STR fileName)`.
- Заполняет таблицу `gStructures` (через `InteractiveActionsInternal.h`);
  таблица растёт на `push_back` при закрытии каждого `<ACTION>`.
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

**Отличие от референса:** оригинал (1.13) передаёт 10 позиционных аргументов.
Порт использует таблицу `ctx` — это осознанное отступление от байтовой
совместимости. Эталонные сценарии из `Overhead.lua` референса при переносе
требуют адаптации под `ctx` (готовые сценарии 1.13 у нас всё равно не запустятся
из-за отсутствующих подсистем — см. §10).

---

## 10. Известные ограничения и заметки

1. **Взлом недоступен** — нет `<hackerskill>` ни у одного фона
   (`BG_HACKERSKILL = 0`). Успех-ветка готова.
2. **`gubModderLuaData` не сохраняется** в savegame и ключуется одним глобальным id,
   поэтому `Get/SetModderLUAFact` нельзя использовать для одноразовости. Единый
   механизм — `<usUses>`: сохраняемый счётчик по экземпляру объекта (см. §11).
3. **Курсор только с пустыми руками** — поведение оригинала.
4. **`Items.xml` не менялся** — предмет 312 без `<usPrice>` (бесплатно).
5. **Wall-decorations/decals не распознаются** — в r7609 нет
   `GetStructForLevelNodeOfTypeRange`; `PossibleAtGridNo` использует только
   `FindStructure(..., STRUCTURE_GENERIC)`.

---

## 11. Сохранение счётчиков использования (`<usUses>`)

**Единый механизм состояния.** `<usUses>` — единственное сохраняемое хранилище
состояния интерактивных объектов, общее для C++ и Lua-сценариев. Оно заменяет
собой `Get/SetModderLUAFact` (не сохраняется в сейве и ключуется одним глобальным
id, поэтому не различает объекты в разных секторах). Сценарии Lua не хранят
собственное состояние: одноразовость задаётся в XML полем `<usUses>`, а результат
сценария возвращается в C++ (`ExecuteResult` → `fRealSuccess`), который и
инкрементирует счётчик.

Счётчики успешных использований хранятся **по экземпляру объекта**
(ключ: `sectorX`, `sectorY`, `sectorZ`, базовый `gridNo`) в `std::map<ObjectKey, UINT16>`
(`InteractiveActions.cpp`, анонимное пространство имён). Сохраняются через
хвостовую секцию `SaveSections` — `SAVE_GAME_VERSION` **не поднимается**.

- **id секции:** `SAVE_SECTION_INTERACTIVE_ACTIONS = 0x00000002`
  (`Feature/SaveSections/SaveSectionTypes.h`). `0x00000001` занят `SAVE_SECTION_REINFORCEMENTS`
  (sevenfm_AI, origin/main). Фича бивауков зарезервировала id `1000`
  (`SAVE_SECTION_SQUAD_BIVOUAC`), чтобы не конфликтовать с низкими id.
  обработчики `InteractiveActions::SaveSection/LoadSection/ResetSection`.
- **Payload:** `UINT32 uiCount`, затем `uiCount` записей
  `{ INT16 sectorX, INT16 sectorY, INT8 sectorZ, INT32 gridNo, INT8 bLevel, UINT16 used }`
  (пишется по полям, без выравнивания структуры). Версия секции:
  `INTERACTIVE_ACTIONS_SECTION_VERSION = 1`.
- **Пустая секция не пишется:** если `gObjectUses` пуст (фича не использовалась),
  `SaveSection()` возвращает `TRUE` **до** `BeginSection()` — секция в хвост не попадает.
  Это безопасно: `WriteAll()` проверяет лишь, что у секции зарегистрирован `pWrite`,
  а отсутствие секции на загрузке оставляет фичу в дефолтном (пустом) состоянии и
  экономит размер сейва.
- **Reset:** `ResetSection()` очищает карту; вызывается через `SaveSections::ResetAll()`
  при новой игре (`Strategic/Game Init.cpp`) и перед загрузкой (`SaveLoadGame.cpp`).
- **Читатель:** `ReadAll()` требует, чтобы `pRead` вычитал ровно `uiSize` байт;
  при неизвестной (более новой) версии `LoadSection` пропускает payload через
  `SaveSections::SkipBytes`.

Логика лимита:
- `PossibleAtGridNo` возвращает `STRUCTURE_NO_ACTION`, если
  `usUses > 0 && GetObjectUses( baseGridNo ) >= usUses` (курсор исчезает).
- `DoAction` при успехе (`skill >= difficulty`) вызывает `AddObjectUse( GetObjectBaseGridNo( sGridNo ) )`.
  Если после инкремента достигнут лимит (`GetObjectUses() >= usUses`), игроку один раз
  выводится `szInteractiveActionText[STR_INTERACTIVE_DEPLETED]` («Объект больше не доступен»),
  после чего объект перестаёт предлагать действие (вариант C — сообщение в момент опустошения).

---

## 12. Исправленные баги

### `<usItemIndex>` не читался парсером

В исходном `Tactical/XML_InteractiveTiles.cpp` обработчик **закрытия** элемента
разбирал `usItemIndex`, но обработчик **открытия** не включал его в список
распознаваемых свойств. Парсер спускается только в известные элементы, поэтому
`<usItemIndex>` молча пропускался и автомат никогда не получал товар. Исправлено
добавлением `strcmp(name, "usItemIndex") == 0` в список свойств `StartElement`.
При переносе парсера в `InteractiveActionsXml.cpp` фикс сохранён.

---

## 13. Задачи на будущее (по убыванию сложности)

### 13.1. MTA-взлом (многоходовое действие)

Оригинал делает взлом длительным действием через Multi-Turn Action
(`StartMultiTurnAction(MTA_HACK, gridno)`, `UpdateMultiTurnAction()`,
`CancelMultiTurnAction()`, `GetAPsForMultiTurnAction(pSoldier, MTA_HACK)`).

В r7609 MTA-система отключена: в `Soldier Control.h` остались только
`MTA_NONE/MTA_FORTIFY/MTA_REMOVE_FORTIFY/MTA_FILL_SANDBAG`, `MTA_HACK`
отсутствует, `usMultiTurnAction` заменён на `ubTacticalTurns`.

**Шов для миграции:** вся точка резолва — `InteractiveActions::ExecuteResult()`.
Чтобы перейти на MTA, достаточно заменить вызов `HandleLuaResult`/`DefaultResult`
на запуск MTA-действия, не трогая остальную логику.

### 13.2. TryHandleItem — тонкий хук (сделано, review 5.4)

Изначально 60+ строк интерактивной логики стояли прямо в `HandleItem()`
(`Tactical/Handle Items.cpp`). По ревью sevenfm (§5.4) они вынесены в
`InteractiveActions::TryHandleItem( pSoldier, sGridNo, usHandItem, fFromUI )`,
а в legacy-функции остался тонкий вызов, возвращающий `ITEM_HANDLE_*`:

```cpp
INT32 iInteractiveResult = InteractiveActions::TryHandleItem( pSoldier, sGridNo, usHandItem, fFromUI );
if ( iInteractiveResult != ITEM_HANDLE_OK )
{
    return iInteractiveResult;
}
```

Функция сама содержит guards (`fFromUI && OUR_TEAM && пустые руки`), подход
(`FindAdjacentGridEx`), проверку `ZipperFlag`, расчёт AP (`PlotPath` + `GetAPs`),
`EnoughPoints`, установку pending action / немедленное выполнение и
`guiPendingOverrideEvent`. Для неинтерактивного тайла возвращает `ITEM_HANDLE_OK`.

### 13.3. Подсистема взлома ПВО (`sSamHackStatus`)

Отдельный проект, затрагивает формат savegame и расчёт зон ПВО. Шаги:

1. Добавить `INT8 sSamHackStatus;` в `StrategicMapElement` (`strategic.h`) —
   ⚠️ **изменение формата savegame**.
2. Инициализировать `sSamHackStatus = 100` при создании SAM-сайтов.
3. Функция `SetSamHackStatus()` в `strategicmap.cpp` + объявление в `.h`.
4. Переписать `UpdateAirspaceControl` под
   `samrangeratio = bSAMCondition * sSamHackStatus / 10000.0f`.
5. Lua-обёртки `Get/SetSamSiteHackStatus` + регистрация в `IniFunction`.
6. Сценарии «взломать/отвзломать» в `interactiveactions.lua`.

### 13.3. Wall decorations / decals

Требует `GetStructForLevelNodeOfTypeRange` /
`GetTypeRegionIndexForLevelNodeOfTypeRange` (в r7609 отсутствуют). Тогда
`PossibleAtGridNo` сможет находить навесные терминалы и огнетушители.

### 13.4. VARIOUS / MINIGAME

- **VARIOUS** — нет курсора `gearwheel.sti`; «картинные» действия требуют
  `DisplayPictureTactical`, крафтовые — wall-decal API. Реализуемо урезанно
  (курсор + звуковые действия: бильярд, ТВ, касса).
- **MINIGAME** — требует полноэкранного мини-игрового интерфейса
  (`SetMiniGameType`, `SetPendingNewScreen(MINIGAME_SCREEN)`), которого нет.
  **Непортируемо** без крупной разработки.

### 13.6. Одноразовость (решено через `<usUses>`)

Одноразовость реализована единым сохраняемым механизмом `<usUses>` (счётчик по
экземпляру объекта), а не через `Get/SetModderLUAFact` (не сохраняется) и не через
игровые факты. См. §11.

### 13.6. Конкретные сектора в XML

Добавить `<SectorGrid>`/`<sectorlevel>`/`<sStructureGridno>` ключевым объектам.
Механика наслоения уже реализована в `PossibleAtGridNo` (§3.1 игрового дока).

---

## 14. Инвентарь Lua-API (доступно / недоступно)

| Функция | Есть в r7609? |
|---|---|
| `SetScreenMsg`, `GiveExp` | ✅ |
| `Get/SetModderLUAFact` | ✅, но не сохраняется в сейве (не для одноразовости) |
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

«Богатый» контент референса (скрипт `Overhead.lua` 1.13, ~162 КБ) на 90% опирается
на отсутствующие подсистемы. Переносимы: сообщения, предметы, деньги, опыт, факты,
звуки.

---

## 15. Проверки при доработке

- Сборка: `ja2_VS2022.sln`, Debug Win32 (VS2022). Новые `.h`/`.cpp` — в
  `Tactical_VS2022.vcxproj` и `.filters`.
- Кодировка: `python docs/check_comment_encoding.py <файлы>` (UTF-8 без BOM,
  без mojibake).
- Комментарии к своим правкам — строго с префиксом `// travnik:` (Lua — `-- travnik:`).
- Новые Lua-функции регистрировать в `IniFunction` (`Strategic/LuaInitNPCs.cpp`).
- Деплой данных в `GameDirectory/Data-Features/SDO/`.
