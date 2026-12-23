# Interactive Actions — интерактивные структуры (описание фичи)

> travnik: подробное описание фичи для игрока и моддера. Порт из JA2 1.13
> (Flugente, r8278+, core commit `99f5be0e`) в сборку r7609 + AI.
> Техническая часть (архитектура, API, точки интеграции) — в
> `docs/interactive_actions_implementation.md`. Отчёт о ходе порта —
> в `docs/interactive_actions_status.md`.

---

## 1. Что это

Наёмник с **пустыми руками** наводит курсор на «интерактивную» структуру
(компьютер, файловый шкаф, водопроводный кран, автомат с газировкой). Курсор
меняется на тематический, и по клику наёмник подходит и выполняет действие.

Что именно можно делать со структурой и с какой сложностью — задаётся в
`TableData\Map\InteractiveActions.xml`. Если у действия задан `<luaactionid>`,
результат передаётся в сценарный скрипт `scripts\interactiveactions.lua`;
иначе используется встроенный C++-результат.

---

## 2. Как играть

1. **Освободите руки** — интерактивный курсор появляется только если в руке нет
   предмета с собственным курсором (см. §7). С оружием в руке курсор не меняется.
2. **Наведите курсор** на структуру и, при необходимости, **нажмите правую
   кнопку** (как для обычного взаимодействия с тайлом).
3. Если действие доступно, курсор станет тематическим:
   - **серый** — наёмник достаточно квалифицирован (успех);
   - **красный** — навыка не хватает (действие выполнится, но провалится).
4. **Кликните** — наёмник подойдёт к структуре и выполнит действие. Стоимость в
   очках действия (AP) списывается автоматически.

### 4 типа действий

| Действие | Что происходит | От чего зависит успех |
|---|---|---|
| **Взлом** (hack) | попытка взломать компьютер | фон `BG_HACKERSKILL` + модификаторы от инструментов |
| **Чтение файла** (readfile) | чтение шкафа/книжной полки | мудрость наёмника (`bWisdom`) |
| **Вода** (watertap) | попить из-под крана | всегда успех (навык 100) |
| **Автомат** (sodamachine) | купить банку из автомата | всегда успех (навык 100); нужны деньги |

Успех действия определяется сравнением `skill >= difficulty`, где `difficulty`
берётся из XML, а `skill` — из таблицы выше.

### Стоимость в AP (по умолчанию, настраивается в INI)

| Действие | AP |
|---|---|
| Взлом | 50 |
| Чтение файла | 50 |
| Вода | 20 |
| Автомат | 30 |

---

## 3. Настройка: `InteractiveActions.xml`

Файл лежит в `TableData\Map\InteractiveActions.xml`. Каждая запись `<ACTION>`
описывает, «какая структура → какое действие». Ключевая механика —
**наслоение**: можно задать широкое правило (все краны везде) и затем
переопределить конкретный объект (один компьютер в конкретном секторе).
**Более точное правило имеет приоритет.**

### 3.1. Приоритет совпадений

`PossibleAtGridNo` выбирает совпадение по трём уровням:

| Уровень | Условие | Приоритет |
|---|---|---|
| precise | совпали `SectorGrid` + `sectorlevel` + грид + `sLevel` | 1 (высший) |
| sector | совпали `SectorGrid` + `sectorlevel` (+ `sLevel`) | 2 |
| any | запись без `SectorGrid`/`sectorlevel` (generic) | 3 |

### 3.2. Поля записи `<ACTION>`

| Тег | Обязателен | Назначение |
|---|---|---|
| `<szTileSetName>` | **да** | имя тайлсета, напр. `o_furn.sti` |
| `<usTileIndex>` | **да** | индекс структуры в тайлсете (можно несколько) |
| `<sActionType>` | **да** | 1=взлом, 2=чтение, 3=вода, 4=автомат |
| `<difficulty>` | **да** | требуемый навык (успех = `skill >= difficulty`) |
| `<SectorGrid>` | нет | сектор, напр. `K4`, `D15` |
| `<sectorlevel>` | нет | 0 = поверхность, 1–3 = подземелье |
| `<sStructureGridno>` | нет | конкретный тайл (можно несколько); получают по клавише `[f]` в тактике |
| `<sLevel>` | нет | 0 = пол, 1 = крыша, −1 = не важно |
| `<usItemIndex>` | нет | **расширение порта** — предмет, привязанный к действию (см. §3.3) |
| `<usUses>` | нет | **расширение порта** — лимит успешных использований объекта (0/нет = безлимит), счётчик сохраняется (см. §3.4) |
| `<luaactionid>` | нет | id сценарной логики в `interactiveactions.lua` |

### 3.3. Поле `<usItemIndex>` (отличие от оригинала)

В оригинале товар автомата определялся флагом `SODA` на предмете. В порту флаг
удалён, а предмет задаётся прямо в XML:

- для **автомата** — предмет, который продаётся (его цена списывается с игрока);
- для **взлома/чтения** — предмет, который выдаётся бесплатно при успехе.

Значение `0` = предмет не привязан.

### 3.4. Поле `<usUses>` (отличие от оригинала)

Ограничивает число **успешных** использований объекта. `0` или отсутствие тега =
безлимит. Лимит списывается только при успехе (`skill >= difficulty`); как только
фактическое число использований достигает `<usUses>`, объект перестаёт быть
интерактивным — курсор и `HandleItem` больше не предлагают действие.

В момент, когда объект опустошается (последнее успешное использование), игроку
один раз выводится сообщение «Объект больше не доступен» — чтобы исчезновение
курсора не было неожиданным. Дальше объект ведёт себя как обычная декорация.

Счётчик хранится **по экземпляру объекта** (сектор + базовый gridno) и сохраняется
в сейве через хвостовую секцию `SaveSections` (см. технический документ
`docs/interactive_actions_implementation.md`, §11), без изменения
`SAVE_GAME_VERSION`.

```xml
<ACTION>
    <szTileSetName>lawless.sti</szTileSetName>
    <usTileIndex>0</usTileIndex>
    <sActionType>4</sActionType>
    <difficulty>0</difficulty>
    <usItemIndex>312</usItemIndex>
    <!-- объект можно использовать успешно 3 раза -->
    <usUses>3</usUses>
</ACTION>
```

### 3.5. Пример: generic-правило (все краны везде)

```xml
<ACTION>
    <szTileSetName>m-furn1.sti</szTileSetName>
    <usTileIndex>22</usTileIndex>
    <usTileIndex>23</usTileIndex>
    <sActionType>3</sActionType>
    <difficulty>0</difficulty>
</ACTION>
```

### 3.6. Пример: конкретный объект с Lua-сценарием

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
    <luaactionid>5</luaactionid>
</ACTION>
```

Особенности:
- **несколько `<usTileIndex>`** — структура может состоять из нескольких тайлов;
- **несколько `<sStructureGridno>`** — 2-тайловая структура занимает два гридна.

### 3.7. Пример: автомат с газировкой

```xml
<ACTION>
    <szTileSetName>lawless.sti</szTileSetName>
    <usTileIndex>0</usTileIndex>
    <sActionType>4</sActionType>
    <difficulty>0</difficulty>
    <!-- 312 = "Can" ("Soda Can") из Items.xml -->
    <usItemIndex>312</usItemIndex>
</ACTION>
```

---

## 4. Сценарии в Lua: `interactiveactions.lua`

Если у записи задан `<luaactionid>`, при действии вызывается функция
`HandleInteractiveActionResult(ctx)` из `scripts\interactiveactions.lua`.
Контекст передаётся **одной таблицей** с именованными полями.

### 4.1. Поля контекста `ctx`

| Поле | Тип | Значение |
|---|---|---|
| `ctx.sSectorX`, `ctx.sSectorY`, `ctx.bSectorZ` | number | сектор действия |
| `ctx.sGridNo`, `ctx.bLevel` | number | тайл структуры |
| `ctx.ubId` | number | id наёмника, выполняющего действие |
| `ctx.usActionType` | number | тип действия (см. `ActionTypes`) |
| `ctx.sLuaactionid` | number | id из `<luaactionid>` в XML |
| `ctx.difficulty` | number | требуемый навык из XML |
| `ctx.skill` | number | навык наёмника для этого типа действия |

Успех в скрипте: `local success = (ctx.skill >= ctx.difficulty)`.

Функция возвращает исход в C++: `true` — реальный успех, `false` — отказ (тогда заряд
`<usUses>` **не** списывается), `nil`/без `return` — C++ использует собственный fallback
`skill >= difficulty`. Возвращайте `false`, если ветка может отказать по не-скилловой
причине (нет денег/ключа/квестового флага).

### 4.2. Соглашения об id

`luaactionid` — произвольная метка для ветки `if` в скрипте, а не ключ состояния и
не индекс хранилища. Держите id уникальными (например, с префиксом-пространством
мода), чтобы не пересечься с другими модами. Одноразовость объекта задаётся полем
`<usUses>` в `InteractiveActions.xml`, а не id (см. §3.4). Зарегистрированные id — в
таблице `ModSpecificActions` (например, `COMPUTER_SAM_CONSOLE = 5`,
`READING_OLD_BOOKS = 6`).

### 4.3. Каркас скрипта

```lua
-- типы действий (совпадают с INTERACTIVE_STRUCTURE_* в C++)
ActionTypes = { ACTIONTYPE_HACKING = 1, ACTIONTYPE_READFILE = 2,
                ACTIONTYPE_WATERTAP = 3, ACTIONTYPE_SODAMACHINE = 4 }

ModSpecificActions = { COMPUTER_SAM_CONSOLE = 5, READING_OLD_BOOKS = 6 }

function HandleInteractiveActionResult(ctx)
    local success = (ctx.skill >= ctx.difficulty)

    if (ctx.usActionType == ActionTypes.ACTIONTYPE_HACKING
        and ctx.sLuaactionid == ModSpecificActions.COMPUTER_SAM_CONSOLE) then
        if (success) then
            SetScreenMsg(144, "Мы скачали данные системы ПВО.")
            GiveExp(ctx.ubId, 4, 25)     -- 4 = WISDOMAMT
        end
        return success   -- вернуть реальный исход (C++ сохранит заряд <usUses> при неудаче)
    end

    -- ничего не подошло — встроенный C++-результат (сообщение/предмет/вода)
    return DoInteractiveActionDefaultResult(ctx.sGridNo, ctx.ubId, success and 1 or 0)
end
```

### 4.4. Доступные из Lua функции

| Функция | Назначение |
|---|---|
| `SetScreenMsg(colour, text)` | сообщение в тактическом экране |
| `GetModderLUAFact(id)` / `SetModderLUAFact(id, value)` | эфемерное состояние в рамках сессии; **не сохраняется** в сейве — не использовать для одноразовости (для неё есть `<usUses>`) |
| `GiveExp(ubId, stat, amount)` | опыт (stat: 1=health … 4=wisdom … 11=leadership) |
| `CreateItemInvOrFloor`, `DestroyOneItemInInventory`, `HasItemInInventory` | предметы |
| `SoldierSpendMoney`, `AddTransactionToPlayersBook` | деньги |
| `PlaySound` | звуки |
| `CheckFact`, `GetFact`, `SetFactTrue`, `SetFactFalse` | факты |
| `DoInteractiveActionDefaultResult(gridno, ubId, success)` | встроенный результат; возвращает реальный исход (true/false) |

Полный список ограничений и недоступных функций — §7 и
`docs/interactive_actions_implementation.md`.

---

## 5. Что работает в текущей сборке

- Взлом компьютеров (сообщения по результату).
- Чтение файловых шкафов и книжных полок.
- Питьё из-под крана (влияет на голод/жажду).
- Покупка банки в автомате (списание денег, выдача предмета).
- 20 generic-правил в `InteractiveActions.xml`.
- Два примера сценариев в Lua: консоль ПВО (id 5), книжная полка (id 6).
- Локализация сообщений на 8 языков.
- Курсоры и звуки для всех 4 действий.

---

## 6. Отличия от оригинала (Flugente r8278)

| Аспект | Оригинал | Порт | Причина |
|---|---|---|---|
| Результат действия | Lua в `Overhead.lua` (1.13) | Lua в `interactiveactions.lua` | не перезаписывать системный скрипт |
| Товар автомата | флаг `SODA` на предмете | `<usItemIndex>` в XML | проще и без правки `Items.xml` |
| Взлом | многоходовое действие (MTA) | мгновенное (one-turn) | MTA отключена в r7609 |
| Контекст в Lua | 10 позиционных аргументов | одна таблица `ctx` | читаемость и расширяемость |

---

## 7. Ограничения (важно знать)

1. **Взлом недоступен всем наёмникам.** В `Backgrounds.xml` активного мода нет
   ни одного `<hackerskill>`, поэтому `BG_HACKERSKILL = 0` и любой взлом
   проваливается (курсор взлома — красный). Успех-ветка в Lua готова и включится,
   как только фоны получат навык.
2. **Курсор только с пустыми руками.** Оружие/предмет с собственным курсором
   блокирует интерактивный курсор — это поведение оригинала.
3. **Сценарное состояние Lua не выживает перезагрузку сейва.** `gubModderLuaData`
   (хранилище `Get/SetModderLUAFact`) не сохраняется в savegame и ключуется одним
   глобальным id, поэтому не различает объекты в разных секторах. Единственный
   сохраняемый механизм одноразовости — `<usUses>`: счётчик хранится по экземпляру
   объекта (сектор + гридно + уровень) через `SaveSections` (см. §3.4).
4. **Банка бесплатна.** У предмета `312` нет `<usPrice>` в `Items.xml`, поэтому
   покупка в автомате ничего не стоит.
5. **Generic-правила действуют везде.** Привязок к конкретным секторам/гриднам в
   комплекте нет (задаются самостоятельно через `<SectorGrid>`).
6. **MINIGAME и VARIOUS не поддерживаются** (игровые автоматы, бильярд, ТВ,
   плакаты и т.п.) — требуют подсистем, которых нет в r7609. Подробнее — §7
   технического документа.

---

## 8. Возможные направления развития

1. **Включить навык взлома** — добавить `<hackerskill>` нужным фонам в
   `Backgrounds.xml`.
2. **Цена банке** — добавить `<usPrice>` предмету `312` в `Items.xml`.
3. **Одноразовость** — задавать `<usUses>` объектам в `InteractiveActions.xml`
   (сохраняемый счётчик по экземпляру); `Get/SetModderLUAFact` для этого не подходит.
4. **Конкретные сектора** — добавить `<SectorGrid>`/`<sStructureGridno>`
   ключевым объектам.
5. **MTA-взлом** — поднять MTA-систему в r7609 и перевести взлом на
   `StartMultiTurnAction(MTA_HACK)`.
6. **VARIOUS (урезанный)** — курсор gearwheel + звуковые действия.
7. **Подсистема взлома ПВО** — портировать `sSamHackStatus` + Lua-обёртки.

Технические детали по каждому пункту — в
`docs/interactive_actions_implementation.md`.
