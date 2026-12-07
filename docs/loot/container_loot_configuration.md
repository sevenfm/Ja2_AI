# Настройка конфигурации Container Loot

Подробная инструкция по настройке процедурного лута в `EnvironmentLoot.xml`, `containerloot.lua` и `Ja2_Options.INI`.

См. также:

- `docs/loot/container_loot_feature.md` — описание фичи и потока данных.
- `docs/loot/xml_environment_loot.md` — краткий справочник по XML-схеме.
- `.opencode/skills/loot-balance/SKILL.md` — рабочий skill для балансных правок.

---

## 1. Где что лежит

### 1.1. Master-файлы

| Файл | Назначение |
|---|---|
| `GameDirectory/Data/TableData/Loot/EnvironmentLoot.xml` | Профили, пулы, security |
| `GameDirectory/Data/Scripts/containerloot.lua` | Логика выбора и планирования |
| `D:\Projects\JA2_Game\Data\Ja2_Options.INI` | Глобальные коэффициенты |
| `Feature/ContainerLoot/ContainerLootXml.cpp` | Фактический парсер XML |
| `Feature/ContainerLoot/ContainerLootTypes.h` | Структуры и лимиты |

### 1.2. Активные VFS-копии

Игра читает данные через VFS, поэтому после правки master нужно синхронизировать
именно те копии, которые реально участвуют в выбранном VFS-профиле.

Проверь активный конфиг в `D:\Projects\JA2_Game\Ja2.ini`:

```ini
VFS_CONFIG_INI = vfs_config.AR+SDO.ini
```

Для профиля `AR+SDO` порядок профилей такой:

```text
SlfLibs, Vanilla, v113, SDO, SDO-ru, AR, AR+SDO, User, UserProf
```

Файлы читаются справа налево, поэтому приоритет выше у `UserProf`, `User`,
`AR+SDO`, `AR`, `SDO-ru`, `SDO`, `v113`.

Практическое следствие:

- XML читается из `Data-SDO`, а не из `GameDirectory`;
- Lua читается из `Data-User`, если там есть `containerloot.lua`;
- `GameDirectory` — это repo master, но не обязательно файл, который читает игра.

Master-файлы в repo:

| Мод | Путь |
|---|---|
| `Data-AFS` | `GameDirectory\Data-AFS\TableData\Loot\EnvironmentLoot.xml` |
| `Data-SDO` | `GameDirectory\Data-SDO\TableData\Loot\EnvironmentLoot.xml` |

Проверенные активные копии:

| Файл | Активная копия |
|---|---|
| `EnvironmentLoot.xml` | `D:\Projects\JA2_Game\Data-SDO\TableData\Loot\EnvironmentLoot.xml` |
| `containerloot.lua` | `D:\Projects\JA2_Game\Data-User\Scripts\containerloot.lua` |

Архивы `Data-AR.7z`, `Data-AR+SDO.7z` и `Data-SDO-ru.7z` не содержат `EnvironmentLoot.xml` или `containerloot.lua`, поэтому они не перекрывают эти файлы.

Актуальные хэши master-файлов:

```text
EnvironmentLoot.xml (Data):         99D2057EF0D8D28DCBC4DFE7F4B43091A576CFA09446495AD662D950087CE15E
EnvironmentLoot.xml (Data-1.13):    493903EF000DEA05072D7781906123DD5D046CD2019B3378188295227055BD87
EnvironmentLoot.xml (Data-AFS):     9E731D8ADD962F7DB384BC2DC56E5D15568F0F474220EAE58DB204C280209CE7
EnvironmentLoot.xml (Data-SDO):     8BE1465DFD4E44AEC0C8756961748350D747520FF404B3448DE8123BF6B7488E
containerloot.lua:                  B2AD93834BD718DD9DE5A7D07034FB861CAF8843BABA06158F6BF1DDC9C505C0
```

XML-копии не обязаны совпадать между модами: `Data` и `Data-1.13` очищены от `ITEM id`, отсутствующих в их `Items.xml`. `Data-AFS` и `Data-SDO` — разные master-файлы с разными хэшами и собственными наборами item id; не синхронизируй их вслепую между собой.

Найди реальные копии:

```powershell
Get-ChildItem 'D:\Projects\JA2_Game' -Recurse -File -Filter 'EnvironmentLoot.xml'
Get-ChildItem 'D:\Projects\JA2_Game' -Recurse -File -Filter 'containerloot.lua'
```

Правило: сначала определи, какой VFS-профиль является целевым для релиза,
затем синхронизируй копию с соответствующим `Items.xml`.
Для текущего профиля `AR+SDO` активна `Data-SDO`; Lua синхронизируется в `Data`, `Data-1.13` и `Data-User`.

---

## 2. Порядок изменения

1. Определи цель в измеримых терминах.
2. Сделай baseline: текущие веса, шансы и ожидаемые доли.
3. Измени **одну** группу параметров.
4. Проверь XML на well-formed.
5. Проверь Lua-синтаксис, если менялся Lua.
6. Синхронизируй VFS-копии.
7. Перезапусти игру, потому что XML кэшируется статически.
8. Проверь новую генерацию на новом секторе или через Debug force-regenerate.
9. Сверь `ContainerLoot_debug.log`.

---

## 3. Структура `EnvironmentLoot.xml`

Текущий порядок блоков:

```xml
<ENVIRONMENT_LOOT version="1">
    <CONTAINER_SECURITY>...</CONTAINER_SECURITY>
    <SECTOR_SECURITY>...</SECTOR_SECURITY>
    <LOOT_TYPES>...</LOOT_TYPES>
    <LOOT_PROFILE ...>...</LOOT_PROFILE>
    ...
</ENVIRONMENT_LOOT>
```

### 3.1. Замечания по загрузке

- XML читается через Expat в `ContainerLootXml.cpp`.
- `EnsureLoaded()` кэширует результат в статических векторах.
- После изменения XML нужен перезапуск игры.
- Lua-скрипт вычисляется заново при генерации сектора, но уже сгенерированные сектора не пересоздаются без сброса флага.
- Если XML не загрузился, лут не генерируется и в лог пишется ошибка.

---

## 4. Security: замки и ловушки контейнеров

### 4.1. Общая схема

```xml
<CONTAINER_SECURITY>
    <SECURITY_PROFILE id="base_value"
        lockChanceMin="15" lockChanceMax="20"
        trapChanceMin="10" trapChanceMax="15"
        lockChanceCap="35" trapChanceCap="30"
        lockProgressWeight="0.10" lockCoolnessWeight="10.0"
        trapProgressWeight="0.10" trapCoolnessWeight="10.0"
        trapLevelMin="1" trapLevelMax="4"
        trapLevelProgressWeight="0.02" trapLevelCoolnessWeight="2.0"
        lockId="0">
        <TRAP_TYPES>
            <TRAP_TYPE id="EXPLOSION" weight="60" />
            <TRAP_TYPE id="ELECTRIC" weight="40" />
        </TRAP_TYPES>
    </SECURITY_PROFILE>
</CONTAINER_SECURITY>
```

### 4.2. Параметры security-профиля

| Атрибут | Смысл | Диапазон |
|---|---|---|
| `id` | ID профиля | строка |
| `lockChanceMin`, `lockChanceMax` | Базовый шанс запертого контейнера без ловушки, % | 0..100 |
| `trapChanceMin`, `trapChanceMax` | Базовый шанс запертого контейнера с ловушкой, % | 0..100 |
| `lockChanceCap` | Потолок итогового шанса замка без ловушки | 0..100 |
| `trapChanceCap` | Потолок итогового шанса замка с ловушкой | 0..100 |
| `lockProgressWeight` | Вклад прогресса в шанс замка | float |
| `lockCoolnessWeight` | Вклад coolness в шанс замка | float |
| `trapProgressWeight` | Вклад прогресса в шанс ловушки | float |
| `trapCoolnessWeight` | Вклад coolness в шанс ловушки | float |
| `trapLevelMin`, `trapLevelMax` | Базовый уровень ловушки | 1..10 |
| `trapLevelProgressWeight` | Вклад прогресса в уровень | float |
| `trapLevelCoolnessWeight` | Вклад coolness в уровень | float |
| `lockId` | Индекс пресета `GENERATED_LOCK_TEMPLATES`; procedural locks преобразуются в `240..251`: `N` → `240 + N` | 0..11 |

`lockChanceMin/Max` и `trapChanceMin/Max` — это диапазоны базовых значений. Итоговые шансы дополнительно корректируются прогрессом, coolness и бонусами тегов сектора.

`lockChance` означает только запертый контейнер без ловушки. `trapChance` означает запертый контейнер с ловушкой. Отдельного «незапертого контейнера с ловушкой» нет: ловушка всегда создаёт замок.

### 4.3. Формула шанса замка без ловушки

```text
lockChance = random(lockChanceMin, lockChanceMax)
           + progress * lockProgressWeight
           + coolnessNorm * lockCoolnessWeight
           + sum(lockBonus по тегам сектора)

lockChance = clamp(lockChance, 0, lockChanceCap)
```

`coolnessNorm` — это `min(20, sectorCoolness) / 20`, то есть 0..1.

При `lockCoolnessWeight = 10.0` coolness даёт до `+10` процентных пунктов к шансу замка. Рабочий диапазон веса — `5..15`; значения вида `0.10` дают практически незаметный вклад.

### 4.4. Формула шанса замка с ловушкой

```text
trapChance = random(trapChanceMin, trapChanceMax)
           + progress * trapProgressWeight
           + coolnessNorm * trapCoolnessWeight
           + sum(trapBonus по тегам сектора)

trapChance = clamp(trapChance, 0, trapChanceCap)
```

Ловушка всегда создаёт замок, поэтому отдельного trap-only состояния нет.

Итоговый исход выбирается одним броском:

```text
total = lockChance + trapChance
if total > 100:
    scale = 100 / total
    lockChance = lockChance * scale
    trapChance = trapChance * scale

roll = random(1, 100)

if roll <= trapChance:
    заперт + ловушка
else if roll <= trapChance + lockChance:
    заперт без ловушки
else:
    открыт
```

Если сумма шансов превышает `100`, оба значения пропорционально уменьшаются. Поэтому `lockChanceCap + trapChanceCap` не должен выходить за разумные пределы, иначе поздняя игра будет почти всегда запирать контейнер.

### 4.5. Формула уровня ловушки

```text
trapLevel = random(trapLevelMin, trapLevelMax)
          + floor(progress * trapLevelProgressWeight)
          + floor(coolnessNorm * trapLevelCoolnessWeight)
          + sum(trapLevelBonus по тегам сектора)

trapLevel = clamp(trapLevel, 1, 10)
```

При `trapLevelCoolnessWeight = 2.0` coolness добавляет `+1` к уровню уже при `sectorCoolness = 10` и `+2` при `sectorCoolness = 20`.

### 4.6. Типы ловушек

```xml
<TRAP_TYPES>
    <TRAP_TYPE id="EXPLOSION" weight="40" />
    <TRAP_TYPE id="SILENT_ALARM" weight="30" />
    <TRAP_TYPE id="SUPER_ELECTRIC" weight="30" />
</TRAP_TYPES>
```

Допустимые ID:

- `EXPLOSION`
- `ELECTRIC`
- `SIREN`
- `SILENT_ALARM`
- `BROTHEL_SIREN`
- `SUPER_ELECTRIC`

Веса относительные. Если `TRAP_TYPES` пуст, парсер добавляет `EXPLOSION`.

### 4.7. Секторные модификаторы

```xml
<SECTOR_SECURITY>
    <TAG name="sam" lockBonus="15" trapBonus="20" trapLevelBonus="1" />
    <TAG name="military" lockBonus="8" trapBonus="10" trapLevelBonus="0" />
    <TAG name="wealthy" lockBonus="5" trapBonus="5" trapLevelBonus="0" />
    <TAG name="underground" lockBonus="5" trapBonus="5" trapLevelBonus="0" />
    <TAG name="mine" lockBonus="3" trapBonus="3" trapLevelBonus="0" />
</SECTOR_SECURITY>
```

`name` должен совпадать с тегом из `ctx.sectorTags`:

```text
town, sam, mine, military, prison, hospital, airport, palace,
lawless, farm, agricultural, rural, industrial, underground,
wealthy, traffic
```

Если несколько тегов сектора совпали с разными `TAG`, бонусы складываются.

### 4.8. Apply-условия

`ContainerLootSecurity::Apply()` применяет security только если:

- контейнер закрыт (`canOpen && !isOpen`);
- это `KIND_CONTAINER`;
- в контейнер реально что-то заспавнилось;
- `hasLock == true` или `hasTrap == true`;
- `lockId` находится в диапазоне `0..11`;
- на тайле нет чужого map-authored замка.

Ловушка всегда создаёт замок. Если `trapId` или `trapLevel` некорректны, ловушка отключается, а замок остаётся.

### 4.9. Ключи

Процедурные ключи не спавнятся. `lockId` ссылается на запись из `BINARYDATA\Locks.bin`.

Для процедурных замков `lockId` — это индекс пресета `0..11`, а не прямой ID записи `Locks.xml`. Пресеты заданы явной монотонной таблицей в `ContainerLootSecurity.cpp`:

```text
lockId:  0  1  2  3  4  5   6  7  8   9   10  11
template:0  1  3  4  6  14  7  5  13  12  10  8
```

Пресет `N` создаёт фактический lock ID `240 + N`. Пресеты упорядочены по `pickDifficulty`; `lockId=0` — самый слабый, `lockId=11` — самый сильный. Если нужен другой набор, меняй таблицу `GENERATED_LOCK_TEMPLATES`, а не добавляй неявные исключения.

Профиль `high_value` использует `lockId="5"` — это preset с шаблоном 14 (`pick=36`, `smash=75`), то есть прежняя сложность high-value сохранена. Все процедурные пресеты принудительно переводятся в `LOCK_REGULAR`, чтобы ящики не требовали ключ-карт или электронной отмычки.

Для каждого пресета заданы fallback-значения. Если `pick` или `smash` равны `0`, подставляется fallback только для этого поля. Значения `1..100` сохраняются; значения `101..253` ограничиваются до `100`, чтобы `-(INT8)difficulty` в legacy `SkillCheck()` не переполнялся и не превращал штраф в бонус. `OPENING_NOT_POSSIBLE` (`254`) сохраняется как специальный sentinel.

Диапазон `240..251` зарезервирован под procedural locks. Для него ключи игнорируются: `AttemptToUnlockDoor()`, `AttemptToLockDoor()` и `ValidKey()` возвращают `FALSE`. Редактор карт ограничен значением `239`, чтобы map-authored замки не попадали в этот диапазон. ID `252..254` остаются под `ANYKEY`, `AUTOUNLOCK` и `OPENING_NOT_POSSIBLE`.

Шаблоны инициализируются один раз в `InitTacticalEngine()` после загрузки `Locks.bin`/`Locks.xml` и не сбрасываются при загрузке сейва.

Если добавляешь новый пресет, обнови `GENERATED_LOCK_TEMPLATES` и `MAX_LOCK_ID`. Range mapping выполняет `ContainerLootSecurity::MapGeneratedLockId()`, а шаблоны копирует `InitializeLockTemplates()`.

### 4.10. Специальные клетки доставки

`ContainerLootScanner` не ставит процедурный лут, замки и ловушки на клетки, куда игра сама складывает предметы:

- Omerta: `[Gear Dropoff] OMERTA_DROPOFF_X/Y/Z`, `OMERTA_DROPOFF_GRIDNO`;
- первый аэропорт: `[Airport] AIRPORT_X/Y`, `[Gear Dropoff] AIRPORT_DROPOFF_GRIDNO`;
- Bobby Ray: `[Bobby Ray] BOBBYR_SHIPPING_DEST_SECTOR_X/Y/Z`, `BOBBYR_SHIPPING_DEST_GRIDNO`;
- Bobby Ray, включая аэропорт Медуны (N3): все записи `DESTINATION` из `ShippingDestinations.xml` проверяются по `sGridNo` и `ubMapX/Y/Z`.

Для Медуны в `ShippingDestinations.xml` указано `ubMapX = 3`, `ubMapY = 14`, `ubMapZ = 0`, `sGridNo = 10959`. Проверка всегда учитывает сектор и локальный `gridNo`, поэтому такой же номер клетки в другом секторе не исключается. Если ящик доставки перемещён на карте, обнови `ShippingDestinations.xml`, а не `Mod_Settings.ini`.

---

## 5. `LOOT_TYPES`

`LOOT_TYPES` — общие пулы предметов, на которые ссылаются профили.

```xml
<LOOT_TYPES>
    <LOOT_TYPE id="medical_supplies"
        sectorTypes="town,hospital,military,prison,airport,palace"
        minTier="0" maxTier="10">
        <ITEM id="37" weight="120" min="1" max="1"
              statusMin="50" statusMax="100" enabled="true" />
        <ITEM id="54" weight="80" min="1" max="1"
              statusMin="50" statusMax="100" enabled="true" />
    </LOOT_TYPE>
</LOOT_TYPES>
```

Параметры `LOOT_TYPE`:

| Атрибут | Смысл |
|---|---|
| `id` | ID типа |
| `sectorTypes` | Ограничение по секторам |
| `minTier`, `maxTier` | Ограничение по tier |
| `enabled` | Для всего `LOOT_TYPE` пока не поддерживается |

Внутри можно использовать те же записи, что и в `ITEM_POOL`: `ITEM`, `RANDOM_ITEM`.

Ссылка из профиля:

```xml
<ITEM_POOL>
    <TYPE id="medical_supplies" weight="2" />
</ITEM_POOL>
```

или:

```xml
<ITEM_POOL>
    <ITEM type="medical_supplies" weight="2" />
</ITEM_POOL>
```

Вес итоговой записи:

```text
entry.weight * typeItem.weight
```

---

## 6. `LOOT_PROFILE`

### 6.1. Полный пример

```xml
<LOOT_PROFILE
    id="weapon_crate"
    name="Weapon Crate"
    priority="10"
    maxSites="0"
    sectorTypes="sam,military,prison,airport,palace"
    fallbackProfile="crate"
    minTier="0"
    maxTier="10"
    coolnessBonus="1"
    security="high_value"
    enabled="true">

    <TILES>
        <TILE image="wp_stuf1" />
        <TILE tileset="31" usIndex="2302" />
    </TILES>

    <KINDS>
        <KIND value="container" />
    </KINDS>

    <EMPTY_CHANCE>0</EMPTY_CHANCE>
    <ROLLS min="1" max="3" />

    <PLACEMENTS>
        <PLACEMENT type="open" weight="100" />
        <PLACEMENT type="hidden" weight="100" />
    </PLACEMENTS>

    <ITEM_POOL>
        <ITEM id="215" weight="100" min="1" max="1"
              statusMin="50" statusMax="100" />
    </ITEM_POOL>
</LOOT_PROFILE>
```

### 6.2. Атрибуты профиля

| Атрибут | Смысл | По умолчанию |
|---|---|---|
| `id` | Уникальный ID | обязателен |
| `name` | Отображаемое имя | `id` |
| `priority` | Порядок обработки сайтов и tie-breaker выбора профиля; меньше = раньше | 100 |
| `maxSites` | Лимит сайтов профиля за сектор; `0` = без лимита | 0 |
| `sectorTypes` | Whitelist типов/тегов; пусто = везде | пусто |
| `fallbackProfile` | Резервный профиль | пусто |
| `minTier`, `maxTier` | Допустимый tier | 0..10 |
| `coolnessBonus` | Сдвиг максимального coolness предметов | 0 |
| `security` | ID security-профиля | `default` |
| `enabled` | `false` полностью отключает профиль | `true` |

### 6.3. Приоритет и порядок XML

- Сначала проверяется точное совпадение `tileset + usIndex`.
- Затем выбирается лучший профиль среди совпадений `image` с учётом `frame` и `kind`.
- Если точного тайла и `image` нет, используется резервный матч по `KINDS/KIND`.
- Внутри одного этапа профиль выбирается по убыванию специфичности сектора, затем по специфичности селектора (`image` + `frame` + `kind`), затем по возрастанию `priority`.
- При полном равенстве побеждает профиль, расположенный выше в XML.
- `priority` также задаёт порядок обработки сайтов для Lua.

### 6.4. Селекторы

```xml
<TILES>
    <TILE tileset="31" usIndex="2302" />
    <TILE image="furn_6" />
    <TILE image="furn_6" frame="0" kind="container" />
</TILES>
```

| Атрибут | Смысл |
|---|---|
| `tileset` + `usIndex` | Точный тайл |
| `image` | Имя STI без пути и расширения |
| `frame` | Номер кадра STI |
| `kind` | `container`, `prop`, `vehicle`, `nature`, `ground`, `body` |

`KINDS/KIND` — резервный матч по типу объекта, если точный тайл/image не подошёл.

### 6.5. `EMPTY_CHANCE` и `ROLLS`

```xml
<EMPTY_CHANCE>40</EMPTY_CHANCE>
<ROLLS min="1" max="3" />
```

- `EMPTY_CHANCE` — 0..100.
- `ROLLS min/max` — 1..12; C++ и Lua дополнительно ограничивают значение. Лимит соответствует `MAX_ITEMS_PER_SITE = 12`.
- Не используй `EMPTY_CHANCE=100` для отключения профиля: используй `enabled="false"`.

### 6.6. `PLACEMENTS`

```xml
<PLACEMENTS>
    <PLACEMENT type="open" weight="100" />
    <PLACEMENT type="hidden" weight="100" />
</PLACEMENTS>
```

| Тип | Требование сайта |
|---|---|
| `open` | `canOpen && !isOpen` |
| `hidden` | `canHide && !canOpen` и есть доступный тайл взаимодействия |
| `surface` | `canSurface` |
| `corpse` | `canCorpse`; пока не реализовано |

C++ повторно проверяет placement и отклоняет недопустимый вариант.

Hidden-placement запрещён для openable-контейнеров. Для hidden-тайников `CollectSites()` также требует проходимую клетку взаимодействия рядом; недоступные тайники не попадают в `ctx.sites` и учитываются в `hiddenNoAccessSkipped`.

### 6.7. `ITEM_POOL`

```xml
<ITEM_POOL>
    <MONEY weight="100" min="10" max="100" enabled="true" />

    <ITEM id="215" weight="40" min="1" max="1"
          statusMin="50" statusMax="100"
          sectorTypes="sam,military"
          minTier="2" maxTier="8"
          enabled="true" />

    <RANDOM_ITEM class="3" weight="20" min="1" max="1"
                 statusMin="50" statusMax="100"
                 enabled="true" />

    <TYPE id="medical_supplies" weight="2" enabled="true" />
</ITEM_POOL>
```

Поддерживаемые записи:

| Запись | Назначение |
|---|---|
| `ITEM id` | Конкретный предмет из `Items.xml` |
| `MONEY` | Деньги |
| `RANDOM_ITEM class` | Случайный предмет из класса `RandomItem.xml` |
| `TYPE id` | Ссылка на `<LOOT_TYPE>` |
| `ITEM type="..."` | Альтернативная ссылка на `<LOOT_TYPE>` |

C++ prefilter не передаёт в Lua прямые `ITEM`, которые не проходят `ItemIsLegal()`, имеют пустой класс, `defaultundroppable`, `IC_KEY` или являются `SWITCH`/`ACTION_ITEM`/`OWNERSHIP`. `RANDOM_ITEM` с `class="0"` или классом без валидных кандидатов также отбрасывается.

Общие атрибуты записей:

| Атрибут | Смысл | По умолчанию |
|---|---|---|
| `weight` | Относительный вес | 1 |
| `min`, `max` | Количество/диапазон суммы | 1 |
| `statusMin`, `statusMax` | Состояние предмета | 100 |
| `sectorTypes` | Ограничение по секторам | везде |
| `minTier`, `maxTier` | Ограничение по tier | 0..10 |
| `enabled` | `false` исключает запись | `true` |

`MONEY` работает только внутри `ITEM_POOL` профиля. Если добавить `MONEY` в `LOOT_TYPE`, парсер её не создаст.

`ITEM`/`TYPE` с `weight="0"` отбрасываются парсером. Для временного отключения предпочтительнее `enabled="false"`.

### 6.8. Fallback

```xml
<LOOT_PROFILE id="medical_cabinet" fallbackProfile="cabinet" ... />
```

Fallback используется в двух местах:

1. C++ `FindAllowedProfile()` — если профиль не подходит по `sectorTypes`.
2. Lua:
   - `selectProfile()` — если профиль не подходит по tier/сектору;
   - `makeLootForProfile()` — если пул оказался пустым.

Fallback не используется, если целевой профиль отключён через `enabled="false"`.

### 6.9. `enabled`

```xml
<LOOT_PROFILE id="shop_fixture" enabled="false" />
```

- `LOOT_PROFILE enabled="false"` — профиль исчезает из поиска и fallback.
- `ITEM`, `MONEY`, `RANDOM_ITEM`, `TYPE`, `ITEM type` с `enabled="false"` — запись остаётся в XML, но не попадает в пул.
- Если у профиля не осталось активных записей, срабатывает fallback.
- `enabled` не удаляет данные, поэтому его удобно использовать для временного отключения.

---

## 7. INI: `[Tactical container loot]`

Секция читается в `GameSettings.cpp` при старте игры.

```ini
[Tactical container loot]
; Включить процедурную генерацию лута в контейнерах (FALSE по умолчанию)
ENABLE_CONTAINER_LOOT = FALSE

; Писать диагностический лог ContainerLoot_debug.log (FALSE по умолчанию)
AUDIT_LOG = FALSE

; Разрешить генерацию лута в уже посещённых секторах (FALSE по умолчанию)
ALLOW_VISITED_SECTORS = FALSE

; Максимальное количество созданных объектов за сектор
MAX_SPAWNS_PER_SECTOR = 400

; Вес прогресса игрока при расчёте tier
LOOT_PROGRESS_WEIGHT = 1.0

; Вес coolness сектора при расчёте tier
LOOT_SECTOR_COOLNESS_WEIGHT = 1.0

; Бонус tier для military/SAM/prison
LOOT_MILITARY_TYPE_BONUS = 1.0

; Бонус tier за уровень сложности
LOOT_DIFFICULTY_BONUS = 0.5

; Максимальный tier выше progress tier
LOOT_PROGRESS_TIER_CAP_BONUS = 3.0

; Дополнительный coolness предметов выше tier
LOOT_MAX_ITEM_COOLNESS_BONUS = 2.0

; Множитель денег от прогресса
LOOT_MONEY_PROGRESS_SCALE = 0.5

; Множитель EMPTY_CHANCE
LOOT_EMPTY_CHANCE_SCALE = 1.0
```

| Параметр | Диапазон | По умолчанию | Влияние |
|---|---:|---:|---|
| `ENABLE_CONTAINER_LOOT` | TRUE/FALSE | FALSE | Общее включение/отключение фичи генерации лута |
| `AUDIT_LOG` | TRUE/FALSE | FALSE | Запись `ContainerLoot_debug.log` |
| `ALLOW_VISITED_SECTORS` | TRUE/FALSE | FALSE | Разрешить генерацию в посещённых секторах |
| `MAX_SPAWNS_PER_SECTOR` | 1..4096 | 400 | Жёсткий предел созданных объектов за сектор |
| `LOOT_PROGRESS_WEIGHT` | 0..10 | 1.0 | Вклад прогресса в tier |
| `LOOT_SECTOR_COOLNESS_WEIGHT` | 0..10 | 1.0 | Вклад coolness сектора в tier |
| `LOOT_MILITARY_TYPE_BONUS` | 0..10 | 1.0 | Бонус tier для военных типов |
| `LOOT_DIFFICULTY_BONUS` | 0..10 | 0.5 | Бонус tier за сложность |
| `LOOT_PROGRESS_TIER_CAP_BONUS` | 0..10 | 3.0 | Ограничение роста tier от coolness |
| `LOOT_MAX_ITEM_COOLNESS_BONUS` | 0..10 | 2.0 | Допуск coolness предметов |
| `LOOT_MONEY_PROGRESS_SCALE` | 0..10 | 0.5 | Рост денег к late-game |
| `LOOT_EMPTY_CHANCE_SCALE` | 0..10 | 1.0 | Общий множитель пустоты |

Важно:

- `ENABLE_CONTAINER_LOOT` — runtime-переключатель в `Ja2_Options.INI` (по умолчанию `FALSE`); `CONTAINER_LOOT_ENABLED` — compile-time макрос в `ContainerLootTypes.h`.
- `AUDIT_LOG` и `ALLOW_VISITED_SECTORS` — runtime-переключатели в `Ja2_Options.INI` (по умолчанию `FALSE`).
- `MAX_SITES` в INI больше не используется.
- Изменения INI применяются после перезапуска игры.

Кодовые лимиты, которые не настраиваются через INI:

| Константа | Значение | Смысл |
|---|---:|---|
| `MAX_ITEMS_PER_SITE` | 12 | Максимум записей предметов на один сайт |
| `MAX_COUNT` | 10 | Максимум копий одного item ID в одном стаке |
| `MAX_MONEY` | 10000 | Максимальная сумма денег на сайт |

---

## 8. Lua: что можно настраивать

Основные балансные значения должны быть в XML. Lua содержит алгоритм.

В `containerloot.lua` можно временно использовать debug-фильтр:

```lua
local DEBUG_FILTER_ENABLED = false
local DEBUG_ONLY_SUBTYPES = {
    cash_register = true,
}
```

Для production оставляй `false`.

Если нужно изменить формулу или добавить новое поле — это уже задача `ja2-dev`, а не только правка конфигурации.

Полезные точки в Lua:

| Функция | Что делает |
|---|---|
| `isSectorAllowed` | Проверяет `sectorTypes` |
| `computeTier` | Считает tier |
| `computeMaxCoolness` | Считает допустимый coolness |
| `seedLootRandom` | Инициализирует локальный PRNG от `ctx.campaignSeed` и координат сектора |
| `lootRandomInt` / `lootRandomUnit` | Детерминированные броски вместо `math.random` |
| `buildPool` | Собирает пул по весам и ограничениям |
| `makeLootForProfile` | Выбирает пустоту, rolls, количество и fallback |
| `choosePlacement` | Выбирает `open/hidden/surface/corpse` |
| `buildSecurity` | Считает замок, ловушку и уровень |
| `GenerateSectorLoot` | Главный цикл по сайтам; проверяет `maxSites` до выбора placement и пула |

---

## 9. Рецепты настройки

### 9.1. Полностью отключить профиль

```xml
<LOOT_PROFILE id="shop_fixture" enabled="false">
```

### 9.2. Временно убрать предмет из пула

```xml
<ITEM id="215" enabled="false" weight="20" min="1" max="1" />
```

### 9.3. Уменьшить долю предмета

Было:

```xml
<ITEM id="215" weight="300" ... />
<ITEM id="216" weight="100" ... />
```

Стало:

```xml
<ITEM id="215" weight="150" ... />
<ITEM id="216" weight="100" ... />
```

Сумма весов уменьшилась, поэтому доля `215` упала сильнее, чем в 2 раза. Считай итоговые проценты.

### 9.4. Сделать контейнеры чаще пустыми

```xml
<EMPTY_CHANCE>60</EMPTY_CHANCE>
```

или глобально:

```ini
LOOT_EMPTY_CHANCE_SCALE = 1.5
```

### 9.5. Увеличить количество предметов

```xml
<ROLLS min="2" max="4" />
```

Помни про `MAX_ITEMS_PER_SITE = 12` и `MAX_SPAWNS_PER_SECTOR`.

### 9.6. Ограничить профиль секторами

```xml
<LOOT_PROFILE id="weapon_crate"
    sectorTypes="sam,military,prison,airport,palace" ... />
```

Пустой `sectorTypes` означает «везде».

### 9.7. Усилить замки и ловушки на SAM

```xml
<SECTOR_SECURITY>
    <TAG name="sam" lockBonus="20" trapBonus="25" trapLevelBonus="2" />
</SECTOR_SECURITY>
```

Не забывай, что итог ограничивается `lockChanceCap` и `trapChanceCap`.

### 9.8. Сделать high-value контейнеры сложнее

```xml
<SECURITY_PROFILE id="high_value"
    lockChanceMin="25" lockChanceMax="35"
    trapChanceMin="25" trapChanceMax="35"
    lockChanceCap="45" trapChanceCap="40"
    trapLevelMin="4" trapLevelMax="7">
```

### 9.9. Добавить новый профиль

1. Добавь `<LOOT_PROFILE>` в XML.
2. Укажи `TILES` или `KINDS`.
3. Проверь `sectorTypes`.
4. Задай `fallbackProfile`.
5. Добавь `ITEM_POOL`.
6. Проверь `priority` и порядок XML.
7. Проверь coverage на новом тайле.
8. Синхронизируй VFS.

### 9.10. Добавить новый тип лута

1. Добавь `<LOOT_TYPE>` в `<LOOT_TYPES>`.
2. Проверь `sectorTypes` и tier.
3. Добавь ссылку `<TYPE id="..."/>` в нужный профиль.
4. Помни, что итоговый вес — произведение весов ссылки и записи.

---

## 10. Проверка изменений

### 10.1. XML

```powershell
[xml](Get-Content 'GameDirectory\Data\TableData\Loot\EnvironmentLoot.xml' -Raw) | Out-Null
```

### 10.2. Lua

```powershell
python -c "import lupa; from lupa import LuaRuntime; lua=LuaRuntime(); lua.execute(open(r'GameDirectory\Data\Scripts\containerloot.lua',encoding='utf-8').read()); print('lua syntax OK')"
```

### 10.3. Синхронизация

```powershell
Get-FileHash 'GameDirectory\Data\TableData\Loot\EnvironmentLoot.xml',
             'D:\Projects\JA2_Game\Data\TableData\Loot\EnvironmentLoot.xml',
             'D:\Projects\JA2_Game\Data-1.13\TableData\Loot\EnvironmentLoot.xml',
             'D:\Projects\JA2_Game\Data-AFS\TableData\Loot\EnvironmentLoot.xml',
             'D:\Projects\JA2_Game\Data-SDO\TableData\Loot\EnvironmentLoot.xml' -Algorithm SHA256
```

```powershell
Get-FileHash 'GameDirectory\Data\Scripts\containerloot.lua',
             'D:\Projects\JA2_Game\Data\Scripts\containerloot.lua',
             'D:\Projects\JA2_Game\Data-1.13\Scripts\containerloot.lua',
             'D:\Projects\JA2_Game\Data-User\Scripts\containerloot.lua' -Algorithm SHA256
```

Хэши внутри каждой группы должны совпадать. Активные файлы текущего профиля `AR+SDO`:

- XML: `Data-SDO\TableData\Loot\EnvironmentLoot.xml`;
- Lua: `Data-User\Scripts\containerloot.lua`.

### 10.4. Игра

1. Перезапустить игру.
2. Войти в новый сектор. При необходимости включить `ALLOW_VISITED_SECTORS`/`CONTAINER_LOOT_FORCE_REGENERATE` вручную.
3. Для диагностики включить `AUDIT_LOG = TRUE` в `Ja2_Options.ini` и проверить `ContainerLoot_debug.log`.
4. Проверить фактическое поведение в игре.

---

## 11. Диагностика проблем

| Симптом | Вероятная причина | Что проверить |
|---|---|---|
| Лута нет вообще | XML не загрузился | `ContainerLootXml: loaded ...`, путь VFS |
| Лута нет в конкретном контейнере | Профиль не найден или пустой пул | `CollectSites`, `profile`, `enabled`, fallback |
| Все контейнеры пустые | Высокий `EMPTY_CHANCE` или `ROLLS` | XML и `LOOT_EMPTY_CHANCE_SCALE` |
| Предмет никогда не выпадает | `coolness` выше `maxCoolness` или tier | `computeTier`, `minTier/maxTier` |
| Изменения не применяются | Не синхронизирован VFS или XML закэширован | Хэши, перезапуск |
| Сектор не regenerates | Установлен `SF_CONTAINER_LOOT_GENERATED` | Debug force-regenerate, новый сектор |
| Нет замков | Нет security-профиля или `hasLock=false` | `ContainerLootLua: locked=...`, лог security |
| Замок есть, ловушки нет | Не прошёл `trapChance` или неверный trap ID | `ContainerLootSecurity: invalid trap...` |
| Замок не появился | `DoorTable` полон или чужой замок | `door table is full`, `existing non-generated lock` |
| Ловушки на предметах остались | Это старый сейв | Новые ловушки создаются только на контейнерах |
| Профиль исчез | `enabled="false"` или нет items | XML, `disabled=` в логе |

---

## 12. Текущая карта профилей

Это снимок master-конфигурации. При изменении XML обновляй таблицу.

| Профиль | priority | maxSites | sectorTypes | fallback | security |
|---|---:|---:|---|---|---|
| `cash_register` | 0 | 0 | town | generic | default |
| `barrel` | 30 | 0 | — | — | default |
| `alcohol_cache` | 20 | 0 | lawless,town,underground | barrel | high_value |
| `fridge` | 40 | 0 | town,farm,hospital,military,airport,prison,palace,lawless | generic | default |
| `cabinet` | 70 | 0 | town,farm,hospital,military,airport,prison,palace,lawless | generic | default |
| `table` | 80 | 0 | town,farm,hospital,military,airport,prison,palace,lawless | generic | default |
| `weapon_crate` | 10 | 0 | sam,military,prison,airport,palace | crate | high_value |
| `crate` | 75 | 0 | — | — | default |
| `locker` | 60 | 0 | town,military,prison,airport,hospital,sam,palace | crate | high_value |
| `medical_cabinet` | 50 | 0 | town,hospital,military,prison,airport,palace | cabinet | high_value |
| `medical_crate` | 55 | 0 | town,hospital,military,prison,airport,palace | crate | high_value |
| `toolbox` | 65 | 0 | town,mine,military,sam,airport,prison,farm | crate | high_value |
| `soda_can` | 105 | 0 | town,airport,military,prison,hospital,sam,lawless | generic | default |
| `debris` | 100 | 16 | — | — | default |
| `vehicle` | 90 | 0 | — | — | default |
| `nature` | 110 | 8 | wilderness,farm,mine | debris | default |
| `shop_fixture` | 86 | 0 | town,airport,military,prison,palace | cabinet | default |
| `vending_machine` | 85 | 0 | town,airport,military,prison,hospital,sam,lawless | generic | default |
| `generic` | 120 | 0 | — | — | default |

---

## 13. Чек-лист перед коммитом

- [ ] Цель изменения сформулирована измеримо.
- [ ] Изменён только master XML/Lua.
- [ ] XML well-formed.
- [ ] Lua-синтаксис проверен, если менялся.
- [ ] Fallback и `enabled` не сломаны.
- [ ] ID предметов проверены по `Items.xml`.
- [ ] `lockId` находится в `0..11` и соответствует пресету `GENERATED_LOCK_TEMPLATES`.
- [ ] Все VFS-копии синхронизированы.
- [ ] Хэши совпадают.
- [ ] Для сложных изменений есть расчёт или симуляция «до/после».
- [ ] В отчёте указано, что нужен перезапуск игры.
