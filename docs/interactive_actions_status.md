# Отчёт: порт фичи «Interactive Actions» (Flugente r8278) в сборку r7609 + AI

> travnik: отчёт по порту. Дата: 17.12.2026.
> Ветка: JA2 1.13 r7609 + AI (Seven), Visual Studio 2022, Win32.
> Область: взаимодействие с игровыми структурами (компьютеры, шкафы, краны, автоматы с газировкой).
> Источник-референс: репозиторий JA2 1.13 (Flugente) (Flugente, r8278+, core commit 99f5be0e).
>
> См. также: `docs/interactive_actions.md` (игровое описание) и
> `docs/interactive_actions_implementation.md` (техническое описание для доработки).

---

## 1. Кратко

| | |
|---|---|
| **Что портировано** | 4 из 6 типов действий: HACKABLE, READFILE, WATERTAP, SODAMACHINE |
| **Статус** | Работает в игре: взлом (сообщения), чтение файлов, вода из-под крана, покупка банки в автомате |
| **Осознанный компромисс** | Взлом сделан one-turn (мгновенный), а не через MTA-систему (в r7609 она отключена) |
| **Не портировано** | MINIGAME, VARIOUS, MTA-взлом, обработка wall-decorations/decals, конкретные сектора в XML, интеграции (intel / SAM-hack / фото) |
| **Исправленный баг** | Парсер `InteractiveActions.xml` не читал тег `<usItemIndex>` (товар автомата) |

---

## 2. Что такое фича

Игрок с пустыми руками наводит курсор на структуру (компьютер, файловый шкаф, кран, автомат), курсор меняется на тематический, и по клику наёмник выполняет действие. Что именно можно делать со структурой, задаётся в `TableData\Map\InteractiveActions.xml`: тип действия, сложность, привязка к тайлсету/индексу структуры/сектору/гридну, и (опционально) `<luaactionid>` для сценарной логики в Lua.

Логика навыка: взлом зависит от фонового навыка `BG_HACKERSKILL`, чтение — от `bWisdom`, вода/автомат — всегда 100. Успех = `skill >= difficulty` из XML.

---

## 3. Типы действий (структур)

| Тип | Значение | Оригинал | У нас | Примечание |
|---|---|---|---|---|
| `INTERACTIVE_STRUCTURE_NO_ACTION` | 0 | ✅ | ✅ | |
| `INTERACTIVE_STRUCTURE_HACKABLE` | 1 | ✅ | ✅ | взлом компьютера |
| `INTERACTIVE_STRUCTURE_READFILE` | 2 | ✅ | ✅ | чтение файла/книги |
| `INTERACTIVE_STRUCTURE_WATERTAP` | 3 | ✅ | ✅ | вода из-под крана |
| `INTERACTIVE_STRUCTURE_SODAMACHINE` | 4 | ✅ | ✅ | покупка в автомате |
| `INTERACTIVE_STRUCTURE_MINIGAME` | 5 | ✅ | ❌ | игровые автоматы (тетрис/понг) |
| `INTERACTIVE_STRUCTURE_VARIOUS` | 6 | ✅ | ❌ | декорации (ТВ, бильярд, касса, плакаты…) |

Значения 1–4 фиксированы XML-совместимостью (`<sActionType>N</sActionType>`), поэтому при добавлении MINIGAME/VARIOUS их значения должны остаться 5 и 6.

---

## 4. Ядро (C++): что портировано

| Компонент | Файл | Оригинал | У нас |
|---|---|---|---|
| `INTERACTIVE_STRUCTURE` (struct) + enum | `Tactical/Handle Items.h` | ✅ | ✅ (поле `usItemIndex` вместо флага `SODA`) |
| Парсер `InteractiveActions.xml` | `Tactical/XML_InteractiveTiles.cpp` | ✅ | ✅ (новый файл) |
| Загрузка в `LoadExternalGameplayData` | `Init.cpp` | ✅ | ✅ |
| `InteractiveActionPossibleAtGridNo` | `Tactical/Structure Wrap.cpp` | ✅ | ✅ (без wall-decorations/decals) |
| `DoInteractiveAction` / `DoInteractiveActionDefaultResult` | `Tactical/Handle Items.cpp` | ✅ | ✅ |
| `ExecuteInteractiveActionResult` | `Tactical/Handle Items.cpp` | — | ✅ (наш шов вместо MTA) |
| `GetInteractiveActionSkill` | `Tactical/Soldier Control.cpp` | ✅ | ✅ |
| `EVENT_SoldierInteractiveAction` | `Tactical/Soldier Control.cpp` | ✅ | ✅ |
| `DrinkFromWaterTap` | `Tactical/Food.cpp` | ✅ | ✅ |
| `GetAPsForInteractiveAction` | `Tactical/Points.cpp` | ✅ | ✅ |
| AP-константы `AP_HACK/READFILE/WATERTAP/SODAMACHINE` | `Init.h`, `GameSettings.cpp` | ✅ | ✅ |
| Хук в `HandleItem` | `Tactical/Handle Items.cpp` | ✅ | ✅ |
| `MERC_INTERACTIVEACTION` (pending action) | `Tactical/Soldier Control.h`, `Overhead.cpp` | ✅ | ✅ |

### 4.1. Способности и флаги предметов

| Компонент | Оригинал | У нас |
|---|---|---|
| `BG_HACKERSKILL` (фон, 0–100) | ✅ | ✅ (но у всех фонов = 0, взлом недоступен) |
| `usHackingModifier` (у предметов — «взлом-инструменты») | ✅ | ✅ (`XML_Items.cpp`) |
| Флаг `SODA` (0x08000000) | ✅ | ❌ заменён на `usItemIndex` в XML |

---

## 5. Курсоры и UI

| Компонент | Оригинал | У нас |
|---|---|---|
| `CURSOR_HACK` / `_RED` | ✅ | ✅ |
| `CURSOR_READFILE` / `_RED` | ✅ | ✅ |
| `CURSOR_WATERTAP` / `_RED` | ✅ | ✅ |
| `CURSOR_SODAMACHINE` / `_RED` | ✅ | ✅ |
| `CURSOR_MINIGAME` / `_RED` | ✅ | ❌ |
| `CURSOR_GEARWHEEL` / `_RED` (для VARIOUS) | ✅ | ❌ |
| `INTERACTIVEACTIONCURS`, `HandleHackCursor` | ✅ | ✅ |
| `MOVEUI_TARGET_INTERACTIVEACTION` | ✅ | ✅ |
| UI-интеграция (`GetActionModeCursor`, `DrawUIMovementPath`, `UIMouseOnValidAttackLocation`) | ✅ | ✅ |

Курсоры лежат в `Utils/Cursors.h/.cpp` (`CURSOR_*`, `C_*`) и `Tactical/Interface Cursors.h/.cpp` (`*_UICURSOR`). Все четыре списка должны оставаться выровненными по индексам.

---

## 6. Контент и данные

| Компонент | Оригинал | У нас |
|---|---|---|
| `InteractiveActions.xml` | 38194 байт, 91 запись `<ACTION>` | ~7 КБ, 20 записей (только generic) |
| Конкретные сектора (Orta K4, Balime L12, SAM D2/D15/I8/N4, Alma H13/H14, Drassen) | ✅ | ❌ |
| Lua-сценарии | `Overhead.lua` (1.13) = 162282 байт | `interactiveactions.lua` = 5 КБ (каркас + примеры) |
| Локализация `szInteractiveActionText[0..9]` | ✅ | ✅ (8 языков) |
| Звуки: `keyboard_typing`, `book_pageturn1`, `soda_machine`, `watertap` | ✅ | ✅ |
| Звуки VARIOUS: `billiard`, `tabletennis`, `toilet`, `tvstatic`, `cashregister`, `cooking` | ✅ | ❌ |
| PNG-картинки плакатов/вывесок | ✅ | ❌ |
| Курсорные `.sti` | 8 + minigame + gearwheel | 8 |

---

## 7. Что осталось непортированным и почему

### 7.1. MTA-взлом (многоходовое действие)

Оригинал делает взлом **длительным действием** через систему Multi-Turn Action:
`StartMultiTurnAction(MTA_HACK, gridno)`, `UpdateMultiTurnAction()`, `CancelMultiTurnAction()`, прогресс по ходам, AP через `GetAPsForMultiTurnAction(pSoldier, MTA_HACK)`.

В r7609 MTA-система отключена: в `Soldier Control.h` остались только `MTA_NONE/MTA_FORTIFY/MTA_REMOVE_FORTIFY/MTA_FILL_SANDBAG`, `MTA_HACK` отсутствует, а `usMultiTurnAction` заменён на `ubTacticalTurns`. Поэтому взлом резолвится мгновенно через `ExecuteInteractiveActionResult` — это **осознанный шов** для будущей миграции.

### 7.2. MINIGAME (значение 5)

Игровые автоматы (тетрис/понг) требуют полноэкранного мини-игрового интерфейса (`SetMiniGameType`, `DisplayPictureTactical`), которого в r7609 нет. **Непортируемо** без крупной разработки. Подробности — Приложение В.

### 7.3. VARIOUS (значение 6)

Декорации. В оригинале:
- **курсора для VARIOUS нет** — используется курсор-шестерёнка `GEARWHEEL_*` (`gearwheel.sti`), которого у нас нет;
- звуковые действия: бильярд, теннис, унитаз, ТВ (`tvstatic`), касса;
- «картинные» действия: плакаты и вывески через `DisplayPictureTactical(...)`;
- крафт: печь (cow meat → steak), огнетушитель (wall decal).

**Реализуемо у нас только в урезанном виде** — потребует добавить курсор gearwheel и звуки; «картинные» и decal-действия не заработают без портирования `DisplayPictureTactical` и API работы с wall-decal. Полный список действий — Приложение В.

### 7.4. Wall decorations / decals

Оригинальный `InteractiveActionPossibleAtGridNo` умеет находить навесные структуры (декорации на стенах и wall-decal'ы) через `GetStructForLevelNodeOfTypeRange` / `GetTypeRegionIndexForLevelNodeOfTypeRange`. В r7609 этих функций нет, поэтому порт обрабатывает только `FindStructure(..., STRUCTURE_GENERIC)`. Навесные терминалы и огнетушители сейчас не распознаются.

### 7.5. Интеграции движка (для Lua-сценариев)

Оригинальный `HandleInteractiveActionResult` опирается на API, которых нет в r7609 (полный список — Приложение Г):

**Отличие сигнатуры:** наш порт передаёт контекст в Lua одной таблицей с именованными полями (`ctx.sSectorX`, `ctx.ubId`, `ctx.usActionType`, `ctx.sLuaactionid`, `ctx.difficulty`, `ctx.skill`, ...), а не 10 позиционными аргументами, как референс. Это осознанное отступление от байтовой совместимости ради читаемости и расширяемости; эталонные сценарии из `Overhead.lua` (1.13) при переносе нужно адаптировать под табличный контекст.

| Функция | Назначение |
|---|---|
| `AddIntel` | intel-система (разведданные) |
| `Get/SetSamSiteHackStatus` | реальный эффект взлома ПВО (см. Приложение Б) |
| `DisplayPictureTactical` | показ PNG на тактическом экране |
| `SetMiniGameType` | мини-игры |
| `DestroyAndReplaceDecal` | wall-decal (огнетушитель) |
| `SetPhotoState` / `GetPhotoData` / `SetPhotoFactLaptopData` | фото-система |

Поэтому «богатый» контент референса напрямую не переносится. Доступны только: сообщения, предметы (`CreateItemInvOrFloor` и др.), деньги (`SoldierSpendMoney`), опыт (`GiveExp`), эфемерные факты (`Get/SetModderLUAFact` — не сохраняются), звуки (`PlaySound`).

---

## 8. Отличия реализации от референса

| Аспект | Референс | Порт | Причина |
|---|---|---|---|
| Результат действия | Lua в `Overhead.lua` (1.13) | Lua в `scripts\interactiveactions.lua` | не перезаписывать системный скрипт |
| Товар автомата | флаг `SODA` на предмете | `<usItemIndex>` в XML | проще и без правки `Items.xml` |
| Взлом | MTA (многоходовое) | one-turn (`ExecuteInteractiveActionResult`) | MTA отключена в r7609 |
| Точка резолва результата | `UpdateMultiTurnAction` | `ExecuteInteractiveActionResult` | шов для будущей MTA-миграции |
| Вход в `HandleItem` | 60+ строк логики в legacy-функции | тонкий хук `InteractiveActions::TryHandleItem` | review 5.4: минимальный legacy-хук |

---

## 9. Исправленные баги

### 9.1. `<usItemIndex>` не читался парсером

В `Tactical/XML_InteractiveTiles.cpp` обработчик **закрытия** элемента разбирал `usItemIndex`, но обработчик **открытия** элемента не включал его в список распознаваемых свойств. Парсер спускается только в известные ему элементы, поэтому `<usItemIndex>` молча пропускался и автомат с газировкой никогда не получал товар. Исправлено добавлением условия `strcmp(name, "usItemIndex") == 0` в список свойств.

### 9.2. Диагностика (не баг)

При отладке симптома «курсор не меняется» была временно добавлена диагностика в чит-клавишу `[f]` (печать `entries=`, `action=`, состояние рук и `GetActionModeCursor`). После подтверждения работы фичи диагностика удалена.

---

## 10. Известные ограничения и заметки

1. **Взлом недоступен всем наёмникам.** В `Backgrounds.xml` активного мода нет ни одного `<hackerskill>`, поэтому `BG_HACKERSKILL` = 0 и любой взлом проваливается. Курсор взлома — красный. Success-ветка в Lua готова и включится, как только фоны получат навык.
2. **Сценарное состояние Lua не выживает перезагрузку сейва.** `gubModderLuaData` (хранилище `Get/SetModderLUAFact`) объявлен и используется только в `Strategic/LuaInitNPCs.cpp`, **не сохраняется** в savegame и ключуется одним глобальным id, поэтому не различает объекты в разных секторах. Единый механизм одноразовости — `<usUses>`: сохраняемый счётчик по экземпляру объекта (см. технический документ, §11).
3. **Курсор появляется только с пустыми руками** (или предметом без собственного курсора). Это поведение Flugente: при оружии в руке (`ubCursor != INVALIDCURS`) интерактивный курсор не ставится.
4. **`Items.xml` не менялся** — у банки газировки (`uiIndex 312`, «Soda Can») нет `<usPrice>`, поэтому покупка в автомате бесплатна.
5. **Generic-записи XML** действуют в любом секторе; привязки к конкретным секторам/гриднам не переносились.

---

## 11. Ключевые файлы

**Новые:**
- `Tactical/XML_InteractiveTiles.cpp` — парсер `InteractiveActions.xml`
- `GameDirectory/Data/TableData/Map/InteractiveActions.xml` — данные действий (20 записей)
- `GameDirectory/Data/Scripts/interactiveactions.lua` — сценарная логика (каркас + примеры)
- `GameDirectory/Data/CURSORS/*.sti` — 8 курсоров
- `GameDirectory/Data/Sounds/*.wav` — 4 звука

**Изменённые (основные):**
- `Tactical/Handle Items.h/.cpp` — struct, ядро, хук `HandleItem`
- `Tactical/Structure Wrap.h/.cpp` — `InteractiveActionPossibleAtGridNo`
- `Tactical/Soldier Control.h/.cpp` — навык, `EVENT_SoldierInteractiveAction`, `MERC_INTERACTIVEACTION`
- `Tactical/UI Cursors.cpp`, `Handle UI.cpp` — курсоры и UI-интеграция
- `Utils/Cursors.h/.cpp`, `Tactical/Interface Cursors.h/.cpp` — курсорные базы
- `Tactical/Item Types.h`, `Tactical/Interface.h` — enum-ы и `BG_HACKERSKILL`
- `Tactical/Points.cpp`, `Tactical/Food.cpp` — AP и вода
- `Init.cpp`, `Init.h`, `GameSettings.cpp` — загрузка и AP-константы
- `Strategic/LuaInitNPCs.cpp` — только регистрация `DoInteractiveActionDefaultResult` (сам мост `InteractiveActions::HandleLuaResult` — в `Feature/InteractiveActions/InteractiveActionsLua.cpp`)
- `Utils/XML_Items.cpp`, `Utils/XML_Background.cpp`, `Utils/_*Text.cpp` — поля предметов, фон, тексты (8 языков)

---

## 12. Возможные направления развития

1. **Включить навык взлома** — добавить `<hackerskill>` нужным фонам в `Backgrounds.xml` (тогда взлом заработает в полную силу).
2. **Цена банке** — добавить `<usPrice>` предмету 312 в `Items.xml` (сейчас бесплатно).
3. **Одноразовость** — уже решена через `<usUses>` (сохраняемый счётчик по экземпляру объекта); `Get/SetModderLUAFact` и `SetFact` для этого не нужны.
4. **Привязка к секторам** — добавить `<SectorGrid>`/`<sectorlevel>`/`<sStructureGridno>` конкретным структурам.
5. **MTA-взлом** — поднять MTA-систему в r7609 и перевести взлом на `StartMultiTurnAction(MTA_HACK)`.
6. **VARIOUS (урезанный)** — курсор gearwheel + звуковые действия (ТВ, бильярд, касса).
7. **Наполнение Lua** — конкретные сценарии для компьютеров/книг (см. `docs` по Story-Lua).
8. **Подсистема взлома ПВО** — портировать `sSamHackStatus` + `SetSamHackStatus` + Lua-обёртки (см. Приложение Б).

---

## Приложение А. Детализация `InteractiveActions.xml`

### А.1. Идея наслоения (generic vs конкретные)

Файл задаёт соответствие «структура → действие → сценарий». Ключевая механика — **наслоение**, как описано в шапке файла: можно определить взаимодействие очень широко (все краны везде) или очень точно (один конкретный компьютер), причём **точное переопределяет широкое**.

`InteractiveActionPossibleAtGridNo` выбирает совпадение по трём уровням приоритета:

| Уровень | Условие | Приоритет |
|---|---|---|
| `foundmatch_precise` | совпал сектор + грид + уровень (`sLevel`) | 1 (высший) |
| `foundmatch_sector` | совпал сектор + уровень | 2 |
| `foundmatch_any` | generic (нет `SectorGrid`/`sectorlevel`) | 3 |

### А.2. Поля записи `<ACTION>`

| Тег | Обяз. | Назначение |
|---|---|---|
| `<SectorGrid>` | нет | сектор (например `K4`, `D15`) |
| `<sectorlevel>` | нет | 0 поверхность, 1–3 подземелье |
| `<sStructureGridno>` | нет | конкретный тайл (можно несколько) |
| `<sLevel>` | нет | 0 пол, 1 крыша, −1 не важно |
| `<szTileSetName>` | **да** | имя тайлсета (например `o_furn.sti`) |
| `<usTileIndex>` | **да** | индекс структуры в тайлсете (можно несколько) |
| `<sActionType>` | **да** | 1=взлом, 2=чтение, 3=вода, 4=автомат, 5=минигра, 6=разное |
| `<difficulty>` | **да** | требуемый навык (успех = `skill >= difficulty`) |
| `<usItemIndex>` | нет | **наше расширение** — товар автомата (в референсе флаг `SODA`) |
| `<luaactionid>` | нет | id сценарной логики в Lua |

### А.3. Цифры: референс vs порт

| Параметр | Референс (`Data-1.13`) | Порт |
|---|---|---|
| Размер файла | 38194 байт, 1216 строк | ~7 КБ |
| Всего `<ACTION>` | 91 | 20 |
| С `<luaactionid>` | 71 (уникальных id — 66) | 2 (5, 6) |
| Без `luaactionid` (generic) | 20 | 18 |
| С `<SectorGrid>` (конкретные) | 47 | 0 |
| `<usItemIndex>` | ❌ (флаг `SODA`) | ✅ |
| MINIGAME/VARIOUS | ✅ | ❌ |

В референсе **два** файла: `Base\...\InteractiveActions.xml` (2101 байт — пустой каркас) и `Data-1.13\...\InteractiveActions.xml` (38 КБ — полный контент 1.13). Порт воспроизводит каркас + generic-правила.

### А.4. Структура референсного файла по разделам

| Раздел | Строки | Содержимое |
|---|---|---|
| HACKING (generic) | 38–94 | компьютеры по тайлсетам (`m-furn2/3/4`, `o_furn`, `g-furn1`, `control`) |
| specific computers | 96–811 | конкретные ПК по секторам: Orta (K4), Balime (L12), Drassen SAM (D15), Chitzena SAM (D2), Central SAM (I8), Meduna SAM (N4), Meduna Palace Bunker (P3), Alma storage/prison/base (H13/H14) |
| READING (generic) | 814–860 | шкафы и книги |
| specific books | 861–944 | конкретные книжные полки: Orta (K4), San Mona Kingpin (D5) |
| WATER TAPS | 947–988 | краны |
| SODA MACHINE | 990–997 | автомат (`lawless.sti` idx 0) |
| MINIGAME | 999–1017 | игровые автоматы (`lawless3.sti`, `lawless.sti`) |
| VARIOUS | 1019–1213 | бильярд, теннис, унитаз, ТВ, касса, плакаты, огнетушители |

### А.5. Пример конкретной записи (сервер Orta, подземелье)

```xml
<ACTION>
    <SectorGrid>K4</SectorGrid>
    <sectorlevel>1</sectorlevel>
    <szTileSetName>o_furn.sti</szTileSetName>
    <usTileIndex>0</usTileIndex>
    <usTileIndex>1</usTileIndex>
    <usTileIndex>2</usTileIndex>
    <usTileIndex>3</usTileIndex>
    <usTileIndex>16</usTileIndex>
    <sStructureGridno>14445</sStructureGridno>
    <sStructureGridno>14285</sStructureGridno>
    <sLevel>0</sLevel>
    <sActionType>1</sActionType>
    <difficulty>100</difficulty>
    <luaactionid>0</luaactionid>
</ACTION>
```

Особенности конкретных записей:
- **Несколько `<usTileIndex>`** — структура может состоять из нескольких тайлов (сервер = idx 0,1,2,3,16).
- **Несколько `<sStructureGridno>`** — 2-тайловая структура занимает два гридна (14445/14285), указаны оба.
- **`difficulty` варьируется** (серверы 10–100, консоли 10–60) в зависимости от важности объекта.
- Гридны получают, нажав `[f]` в тактике.

### А.6. Заметки по XML

1. **`luaactionid` обязателен для сценарных объектов.** Записи без него ведут себя одинаково (generic-результат); с ним — уходят в Lua. Все 66 конкретных id референса привязаны к сценариям в `Overhead.lua` (1.13).
2. **Диапазоны id в референсе:** 0–49 компьютеры/книги, 50–51 мини-игры, 52–68 VARIOUS, 60+ фото. `luaactionid` — произвольная метка для ветки `if` в скрипте (не индекс хранилища и не ключ состояния). В `Data` используются `5, 6`, в `Data-Features/SDO` — `1000, 1001`.
3. **`difficulty` — порог навыка, а не шанс.** Успех = `skill >= difficulty`. Источник навыка: взлом → `BG_HACKERSKILL`, чтение → `bWisdom`, вода/автомат → всегда 100.

---

## Приложение Б. Подсистема взлома ПВО (`Get/SetSamSiteHackStatus`)

### Б.1. Что это

Lua-обёртки над механизмом «взлома SAM-сайтов» (Flugente). У каждого SAM-сайта, помимо физического состояния, есть **статус взлома**, влияющий на радиус действия ПВО.

```cpp
// strategic.h — StrategicMapElement
INT8 bSAMCondition;     // 0..100 — физическое состояние (как status предмета)
INT8 sSamHackStatus;    // 0..100 — влияние на максимальный радиус ПВО
```

```cpp
// strategicmap.cpp
void SetSamHackStatus( INT16 sSectorX, INT16 sSectorY, INT8 sStatus )
{
    if ( IsThisSectorASAMSector( sSectorX, sSectorY, 0 ) )
    {
        StrategicMap[CALCULATE_STRATEGIC_INDEX( sSectorX, sSectorY )].sSamHackStatus = sStatus;
        UpdateAirspaceControl();   // пересчитать зоны ПВО
    }
}
```

### Б.2. Lua-обёртки (референс, `LuaInitNPCs.cpp`)

```cpp
SetSamSiteHackStatus(x, y, status)   // → SetSamHackStatus(x, y, status)
GetSamSiteHackStatus(x, y)           // → возвращает StrategicMap[...].sSamHackStatus
```

### Б.3. Влияние на радиус ПВО

```cpp
// strategicmap.cpp — проверка, контролирует ли SAM данный сектор
FLOAT samrangeratio = bSAMCondition * sSamHackStatus / 10000.0f;
// оба = 100 → ratio = 1.0 (полный радиус); sSamHackStatus = 0 → ПВО не работает
if ( dist <= sammaxdistance * samrangeratio )
    return TRUE;

// SAM «работает» только если:
if ( bSAMCondition >= MIN_CONDITION_FOR_SAM_SITE_TO_WORK && sSamHackStatus > 0 )
    *apSamIsWorking = TRUE;
```

### Б.4. Игровой смысл

- **Взломать вражеский SAM** → понизить `sSamHackStatus` → радиус ПВО противника падает (проще летать/высаживаться).
- **«Отвзломать» свой SAM** → вернуть статус к 100 → восстановить ПВО.

Референсный сценарий (`COMPUTER_DRASSENSAM_COMMANDCONSOLE`): `ourhack = 100 - 2 * successpts`, затем либо ломаем (если рядом враг), либо восстанавливаем до 100 (если сектор наш). Это «соревнование» — кто сломал сильнее.

### Б.5. Почему нет в r7609

| Компонент | Референс | r7609 |
|---|---|---|
| `bSAMCondition` | ✅ | ✅ |
| `sSamHackStatus` (поле структуры) | ✅ | ❌ |
| `SetSamHackStatus()` | ✅ | ❌ |
| `UpdateAirspaceControl` с учётом hack-статуса | ✅ | ❌ (только `bSAMCondition` + `fEnemyControlled`) |
| `samrangeratio` (масштаб радиуса) | ✅ | ❌ |
| Lua `Get/SetSamSiteHackStatus` | ✅ | ❌ |

В r7609 `UpdateAirspaceControl` определяет зону ПВО **бинарно** (SAM врага + исправен → весь сектор под контролем), без масштабирования радиуса.

### Б.6. Что нужно для переноса

1. Добавить `INT8 sSamHackStatus;` в `StrategicMapElement` (`strategic.h`) — ⚠️ **изменение формата savegame** (вписаться в padding/версию).
2. Инициализировать `sSamHackStatus = 100` при создании SAM-сайтов.
3. Функция `SetSamHackStatus()` в `strategicmap.cpp` + объявление в `.h`.
4. Переписать `UpdateAirspaceControl` под `samrangeratio = bSAMCondition * sSamHackStatus / 10000.0f`.
5. Lua-обёртки + регистрация в `IniFunction`.
6. Сценарии «взломать/отвзломать» в Lua.

Это **отдельный проект** (не изолированная функция): затрагивает формат сейва и логику расчёта зон контроля воздуха.

---

## Приложение В. MINIGAME и VARIOUS (что именно было в оригинале)

### В.1. MINIGAME (значение 5)

- **Курсор:** отдельный `CURSOR_MINIGAME` / `_RED` (`minigame.sti`) — у нас отсутствует.
- **Навык:** всегда 100.
- **C++-результат:** `DoInteractiveActionDefaultResult` только печатает `szInteractiveActionText[9]`.
- **Вся логика — в Lua:** `SetMiniGameType(...)` → запуск полноэкранной мини-игры (тетрис `MINIGAME_TETRIS=50`, понг `MINIGAME_PONG=51`).
- **Реализация:** требует мини-игрового экрана (`SetNextGame(PICTURE)`, `SetPendingNewScreen(MINIGAME_SCREEN)`), которого в r7609 нет. **Непортируемо** без крупной разработки.

### В.2. VARIOUS (значение 6)

- **Курсора для VARIOUS нет** — используется курсор-шестерёнка `CURSOR_GEARWHEEL` / `_RED` (`gearwheel.sti`), которого у нас нет.
- **Навык:** всегда 100.
- **C++-результат:** пустой (`break`). Вся логика — в Lua.

Конкретные реализации в `Overhead.lua` (1.13, ветка `ACTIONTYPE_VARIOUS`):

| id | Объект | Действие |
|---|---|---|
| 52 | бильярд | `PlaySound("billiard.wav")` |
| 53 | теннисный стол | `PlaySound("tabletennis.wav")` |
| 54 | унитаз | `PlaySound("toilet.wav")` |
| 55 | телевизор | `PlaySound("tvstatic.wav")` (только звук, без картинки) |
| 56 | кассовый аппарат | `PlaySound("cashregister.wav")` |
| 57–65 | вывески/плакаты | `DisplayPictureTactical("Interface\\*.png", 0/1)` |
| 66 | печь | cow meat (1565) → steak (1559) + `PlaySound("cooking.wav")` |
| 67–68 | огнетушитель | удалить wall decal + выдать предмет |

**Реализуемо у нас только в урезанном виде** (курсор gearwheel + звуковые действия). «Картинные» действия требуют `DisplayPictureTactical`, крафтовые/огнетушитель — wall-decal API, которых нет.

---

## Приложение Г. Инвентарь Lua-API референса для сценариев

Оригинальный `HandleInteractiveActionResult` (162 КБ в `Overhead.lua` 1.13) использует:

| Функция | Назначение | Есть в r7609? |
|---|---|---|
| `SetScreenMsg`, `Get/SetModderLUAFact`, `GiveExp` | базовые | ✅ (`ModderLUAFact` не сохраняется в сейве) |
| `CreateItemInvOrFloor`, `DestroyOneItemInInventory`, `HasItemInInventory` | предметы | ✅ |
| `SoldierSpendMoney`, `AddTransactionToPlayersBook` | деньги | ✅ |
| `PlaySound` | звуки | ✅ |
| `CheckFact`, `GetFact`, `SetFactTrue` | факты | ✅ |
| `CurrentPlayerProgressPercentage`, `NumNonPlayerTeamInSector`, `GetNumHostilesInSector` | окружение | ✅ |
| `DisplayPictureTactical` | показ PNG на тактике | ❌ |
| `SetMiniGameType` | мини-игры | ❌ |
| `AddIntel` | intel-система (разведданные) | ❌ |
| `Get/SetSamSiteHackStatus` | взлом ПВО (см. Приложение Б) | ❌ |
| `DestroyAndReplaceDecal` | wall-decal (огнетушитель) | ❌ |
| `SetPhotoState` / `GetPhotoData` / `SetPhotoFactLaptopData` | фото-система | ❌ |
| `SetSamSiteHackStatus`, `SetUpHelicopterForPlayer`, `EnterTeamCombatMode`, `TriggerNPCRecord` и др. | квесты/сюжет | частично |

**Вывод:** «богатый» контент референса на 90% опирается на отсутствующие подсистемы (intel, SAM-взлом, фото, мини-игры). Переносимы только сообщения, предметы, деньги, опыт, факты, звуки.
