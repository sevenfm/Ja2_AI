# JA2 1.13 / Ja2_AI — Reinforcements System: Deep Code Analysis, Bug Audit & Redesign Proposal

This document explains in full detail how reinforcements currently work in `Ja2_AI`, across **Auto-Resolve**, **Strategic Battle Start (Attack & Defense)**, **Active Tactical Combat**, **Radio Operator / Strategic Militia Calls**, **Mobile Militia**, and **Queen's Strategic AI**.

- **Part I** is a clear reference of current mechanics and INI options (comparing C++ defaults with live `Gamedir` configs).
- **Part II** is a verified code-level bug & inconsistency audit with exact file/line references.
- **Part III** proposes a cleaner reinforcement architecture and new/clarified INI options.

---

## Part I — How Reinforcements Currently Work

### 1. Architecture Overview (Why the Code Feels Messy)

Reinforcement behavior is not implemented in a single subsystem. Instead, it is scattered across **seven overlapping layers** written by different authors over JA2 vanilla, 1.13, HAM, STOMP, Flugente, and `Ja2_AI`:

```mermaid
flowchart TD
    INI["Ja2_Options.INI (GameSettings.cpp)"]
    DIR["MilitiaSquads.cpp::GenerateDirectionInfos\n+ CheckStandardConditionsForDirection"]
    ALLOW["Reinforcement.cpp::AllowReinforceSector"]

    AR["1. Auto-Resolve\n(Auto Resolve.cpp)"]
    INV["2. Battle Start: Enemy Invasion\n(Queen Command.cpp:607)"]
    MPROMPT["3. Battle Start: Militia Prompt\n(MilitiaSquads.cpp:1948)"]
    TAC_E["4. Active Tactical: Enemy\n(Queen Command.cpp:1478 -> Reinforcement.cpp:263)"]
    TAC_M["5. Active Tactical: Militia\n(Reinforcement.cpp:424 -> 368)"]
    RADIO["6. Manual Radio Calls\n(SkillMenu / StrategicMilitiaCall -> MilitiaSquads.cpp:1805)"]
    SAI["7. Strategic AI & Mobile Militia\n(Strategic AI.cpp / MilitiaSquads.cpp)"]

    INI --> DIR
    INI --> ALLOW
    DIR --> AR
    DIR --> INV
    DIR --> MPROMPT
    DIR --> TAC_E
    DIR --> TAC_M
    ALLOW -. "applied inconsistently" .-> AR
    ALLOW --> TAC_E
    INI --> RADIO
    INI --> SAI
```

The single biggest source of confusion is that **every automatic reinforcement path (enemy AND militia)** calls `GenerateDirectionInfos(x, y, &ubDirNumber, pusMoveDir, FALSE, TRUE)` in `Strategic/MilitiaSquads.cpp:1325`, which was originally designed for **militia movement** (`CheckStandardConditionsForDirection`, lines 1034–1220). On top of that, `AllowReinforceSector()` in `Strategic/Reinforcement.cpp:107` adds a second filter that is applied in *some* call sites and commented out or missing in others.

---

### 2. Core Adjacency & Sector Eligibility Rules

Whenever the engine asks *"which of the 4 orthogonal neighbor sectors (N/E/S/W) can reinforce `(sSectorX, sSectorY)`?"*, two different filters may run:

#### Filter A — `CheckStandardConditionsForDirection(..., fForBattle = TRUE)` (`Strategic/MilitiaSquads.cpp:1034–1220`)
Used by **all** automatic enemy and militia reinforcement paths (except Radio Operator manual calls and `InvestigateSector`). Note that when `fForBattle == TRUE`, the function swaps `(source, target)` internally so `source` = neighbor sector sending troops and `target` = battle sector.

A neighbor sector passes Filter A **if and only if**:
1. **Traversability:** `GetTraversability(source, target)` is neither `GROUNDBARRIER` nor `EDGEOFWORLD`.
2. **Sector Type Rule:** Sectors are classified into:
   - **Major Town:** `GetTownIdForSector != BLANK_SECTOR` AND `gfMilitiaAllowedInTown[townId] == TRUE` (Drassen, Alma, Cambria, Chitzena, Grumm, Balime, Meduna).
   - **Minor Town:** `GetTownIdForSector != BLANK_SECTOR` AND `gfMilitiaAllowedInTown[townId] == FALSE` (Omerta, San Mona, Estoni, Tixa, Orta).
   - **SAM Site:** `IsThisSectorASAMSector(x, y, 0) == TRUE` (and not a town).
   - **Wilderness:** everything else.
   - Then:
     - If `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES = TRUE`: **both** source and target must be **Major Towns** (`fSourceIsMajorTown && fTargetIsMajorTown`). Minor towns, SAMs, and wilderness are completely blocked for **both enemies and militia**.
     - If `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES = FALSE`: a **Major Town or SAM site** is **blocked from reinforcing Wilderness or Minor Town** (`(fSourceIsMajorTown || fSourceIsSamSite) && !(fTargetIsMajorTown || fTargetIsSamSite)` -> `FALSE`). All other combinations pass (Wilderness/Minor -> Anywhere; Major/SAM -> Major/SAM).
3. **Roaming restrictions (`RESTRICT_ROAMING`)** are explicitly bypassed when `fForBattle == TRUE`.

> [!IMPORTANT]
> Because enemy reinforcement code calls `GenerateDirectionInfos(..., FALSE, TRUE)`, **Filter A applies to enemies too**. Even with `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES = FALSE`, enemy troops (including mobile patrols!) sitting in a Major Town or SAM site **cannot** reinforce an adjacent wilderness or minor-town battle.

#### Filter B — `AllowReinforceSector(battleX, battleY, srcX, srcY)` (`Strategic/Reinforcement.cpp:107–114`)
```cpp
if (!IsThisSectorASAMSector(sNextSectorX, sNextSectorY, 0) &&
    (!gGameExternalOptions.gfAllowReinforcementsOnlyInCity ||
     (GetTownIdForSector(sSectorX, sSectorY) != BLANK_SECTOR &&
      GetTownIdForSector(sNextSectorX, sNextSectorY) != BLANK_SECTOR)))
    return TRUE;
```
- Blocks **SAM sites as a reinforcement source**.
- Redundantly checks `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES` (using `!= BLANK_SECTOR`, which is looser than Filter A's `fSourceIsMajorTown`).

#### Special Global Rules
- **Underground (`bSectorZ > 0`):** Reinforcements are **completely disabled** underground across all paths (`PrepareEnemyForUndergroundBattle`, `AddPossiblePendingEnemiesToBattle`, `AddPossiblePendingMilitiaToBattle`, `MilitiaHelpFromAdjacentSectors`, `CanCharacterCallMilitia`).
- **Omerta Exclusion:** Unless difficulty is `DIF_LEVEL_INSANE`, enemy reinforcements are disabled when the battle sector is in `OMERTA` (checked in `GetNumberOfEnemiesInFiveSectors`, `DoReinforcementAsPendingEnemy`, and `PrepareEnemyForSectorBattle`, but *not* in `IsGroupInARightSectorToReinforce`).
- **Enemy Static Garrison Reserve (`gubReinforcementMinEnemyStaticGroupSize = 12`):** Hardcoded in `Strategic/Reinforcement.cpp:28`. A neighboring sector's **stationary garrison** only sends troops above 12 men (so at least 12 stationary enemies stay behind to guard the neighbor sector). Mobile enemy groups have **no** minimum reserve — the entire group moves/joins.
- **Militia Garrison Reserve:** **None (0).** A neighboring sector can be drained down to 0 militia.
- **Selection Priority:** Both enemies and militia always pull **highest rank first** (Elites -> Troops -> Admins; Elite -> Regular -> Green militia).

#### Where Each Filter Actually Applies (Current Matrix)

| Scenario / Force Type | `ALLOW_REINFORCEMENTS` | Filter A (`GenerateDirectionInfos`) | Filter B (`AllowReinforceSector`: no SAM source) | Omerta Skip (`!= Insane`) | Min Static Reserve (12) | `TACTICAL_REINFORCEMENTS` | `SectorJammed()` | `RADIO_OPERATOR_REINFORCEMENTS` |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| **Auto-Resolve: Enemy Stationary** | Yes | Yes | Yes *(bugged: checks `gWorldSector` in `AssociateEnemies`)* | Yes | Yes (>12) | No | No | No |
| **Auto-Resolve: Enemy Mobile** | Yes | Yes | **No** (commented out) | Count: Yes / Assign: **No** | No | No | No | No |
| **Auto-Resolve: Militia** | Yes | Yes | **No** | No | No (0) | No | No | No |
| **Battle Start (Enemy Invades): Enemy Mobile** | Yes | Yes | **No** (commented out) | Yes | No | No | No | No |
| **Battle Start (Player Attacks): Enemy** | — *(does not pull at turn 0)* | — | — | — | — | — | — | — |
| **Battle Start: Militia Prompt (`MilitiaHelpFromAdjacentSectors`)** | Yes | Yes | **No** | No | No (0) | No | No | No |
| **Active Tactical: Enemy Mobile** | Yes | Yes | Yes | Yes | No | Yes | Yes | Yes *(if `fAssignTraitsToEnemy`)* |
| **Active Tactical: Enemy Stationary** | Yes | Yes | Yes | Yes | Yes (>12) | Yes | Yes | Yes *(if `fAssignTraitsToEnemy`)* |
| **Active Tactical: Militia** | Yes | Yes | **No** | No | No (0) | Yes | Yes | No |
| **Manual Radio Call (Tactical)** | Yes | **No** *(traversability only)* | **No** | No | No (0) | No | Yes | Requires player Radio Op |
| **Manual Radio Call (Strategic Unloaded)** | Yes | **No** *(traversability only)* | **No** | No | No (0) | No | No | Requires player Radio Op |

---

### 3. Detailed Walkthrough by Battle Mode

#### Mode A — Auto-Resolve (`Strategic/Auto Resolve.cpp`)

1. **Counting Forces (`CalculateAutoResolveInfo`, lines 3112–3198):**
   - **Enemies (non-creature):** Calls `GetNumberOfEnemiesInFiveSectors(gpAR->ubSectorX, gpAR->ubSectorY, &ubAdmins, &ubTroops, &ubElites)`:
     - Starts with all stationary + mobile enemies in the battle sector.
     - If `ALLOW_REINFORCEMENTS = TRUE` (and not Omerta unless Insane), loops over adjacent sectors from `GenerateDirectionInfos(..., FALSE, TRUE)`:
       - If `AllowReinforceSector` passes: adds stationary enemies **above 12** (Elites first, then Troops, then Admins).
       - **Unconditionally** (regardless of `AllowReinforceSector`): adds **all** mobile enemy groups in that adjacent sector (`GetNumberOfMobileEnemiesInSectorWithoutRoadBlock`).
     - Clamps `gpAR->ubEnemies = min(total, 255)` (`MAX_AR_TEAM_SIZE`).
   - **Militia:** Calls `CountAllMilitiaInFiveSectors(gpAR->ubSectorX, gpAR->ubSectorY)` (battle sector + all adjacent sectors passing `GenerateDirectionInfos(..., FALSE, TRUE)`), clamped to `255`.
     - **Important:** Auto-Resolve **does not check `WANT_MILITIA_REINFORCEMENTS`**. Even if the player clicked "No" on the militia prompt, adjacent militia still fight in Auto-Resolve.
   - **Player Mercs:** Only merc groups actually in the battle sector participate (mercs from adjacent sectors never auto-reinforce Auto-Resolve).

2. **Creating Cells & Mapping Origin Sectors (`CreateAutoResolveInterface` lines 2393–2453; `AssociateEnemiesWithStrategicGroups` lines 722–927):**
   - **Militia:** Created local sector first, then each valid neighbor sector; each temporary `SOLDIERTYPE` stores its **origin sector** in `pSoldier->sSectorX/Y`.
   - **Enemies:** Created in **rank order** (all Elites -> all Troops -> all Admins), initialized with `sSectorX/Y = gpAR->ubSectorX/Y`. Then `AssociateEnemiesWithStrategicGroups()` tags each cell:
     1. Local stationary (`ubGroupID = 0`, battle sector).
     2. Local mobile (`ubGroupID = pGroup->ubGroupID`).
     3. Adjacent mobile (`IsGroupInARightSectorToReinforce` -> `ubGroupID = pGroup->ubGroupID`).
     4. Adjacent stationary excess above 12 (`ubGroupID = 0`, `sSectorX/Y = neighbor sector`) — *subject to Bug C1 below!*

3. **Reinforcement Delay Inside Auto-Resolve (`CalculateAttackValues`, lines 4029–4032 & 4091–4094):**
   - Militia cells with index `i >= CountAllMilitiaInSector(battle)` receive an initial attack timer delay of `1000 * CountAllMilitiaInSector(battle)` ms (`REINFORCMENT_ATTACK_DELAY_PER_SOLDIER_IN_SECTOR = 1000`).
   - Enemy cells with index `i >= NumEnemiesInSector(battle)` receive `1000 * NumEnemiesInSector(battle)` ms delay — *subject to Bug M4 below!*

4. **Post-Battle Accounting (`RemoveAutoResolveInterface`, lines 2711–2808):**
   - **Dead Militia (`bLife < OKLIFE/2`):** Removed from their origin sector (`pSoldier->sSectorX/Y`) via `StrategicRemoveMilitiaFromSector`. Surviving reinforcing militia **stay in their home sectors** and can earn promotions there.
   - **Dead Enemies (`bLife < OKLIFE`):** Removed via `ProcessQueenCmdImplicationsOfDeath(pSoldier)` (decrements `pGroup` if `ubGroupID != 0`, else decrements `SectorInfo[pSoldier->sSectorX, sSectorY]`).
   - **Battle Won:** `EliminateAllEnemies(gpAR->ubSectorX, gpAR->ubSectorY)` zeroes any remaining enemies in the battle sector. Surviving reinforcing neighbor enemies (impossible on normal victory since all enemy cells must die) would remain in their home sectors.
   - **Battle Lost / Retreated:** Surviving reinforcing enemies stay in their neighbor sectors; `ResetMovementForEnemyGroupsInLocation` only resets enemy groups inside the battle sector.

---

#### Mode B — Strategic Attack / Defense (Battle Start & Mid-Battle Strategic Arrivals)

There are **three** distinct entry points when a battle begins or a strategic group enters an active battle:

1. **Enemy Invades a Player/Militia Sector (`PrepareEnemyForSectorBattle`, `Strategic/Queen Command.cpp:607–670`):**
   - Triggered when `gpBattleGroup && !gpBattleGroup->fPlayer`.
   - Calls `HandleArrivalOfReinforcements(gpBattleGroup)` for the invading group.
   - If `ALLOW_REINFORCEMENTS = TRUE` (and not Omerta unless Insane):
     - Scans adjacent sectors from `GenerateDirectionInfos(..., FALSE, TRUE)`.
     - **Teleports every adjacent mobile enemy group** into `(gWorldSectorX, gWorldSectorY)` (setting `ubPrevX/Y` to their origin sector so they enter from the matching map edge), then immediately calls `HandleArrivalOfReinforcements(pGroup)` for each newly moved group!
     - `HandleArrivalOfReinforcements` sets `gfPendingEnemies = TRUE` and calls `AddPossiblePendingEnemiesToBattle(FALSE)` (`fTactical = FALSE`), which spawns them immediately on map edges up to `MAX_NUMBER_ENEMIES_IN_TACTICAL` — **bypassing** `TACTICAL_REINFORCEMENTS`, `SectorJammed()`, `RADIO_OPERATOR_REINFORCEMENTS`, and `AllowReinforceSector()` (SAM filter is commented out).
     - Adjacent **stationary** enemy garrisons are **not** pulled at battle start; they can only arrive later during tactical turns.

2. **Player Attacks an Enemy Sector (`PrepareEnemyForSectorBattle`, lines 672–865):**
   - `gpBattleGroup` is either `NULL` or a player group (`gpBattleGroup->fPlayer == TRUE`), so lines 607–670 are **skipped**.
   - Only enemies **already in the battle sector** (stationary first, then mobile groups in that sector) are placed, up to `min(mapMaximumNumberOfEnemies, ubGameMaximumNumberOfEnemies)`.
   - If more enemies are in the sector than fit on the map, `gfPendingEnemies = TRUE` is set so excess local enemies enter later from map edges.
   - Adjacent enemy groups do **not** join at turn 0; they wait for active tactical reinforcement checks.

3. **Player Militia Prompt at Battle Start (`CheckConditionsForBattle` -> `MilitiaHelpFromAdjacentSectors`, `Strategic/Strategic Movement.cpp:1252`, `Strategic/MilitiaSquads.cpp:1749–1975`):**
   - Runs whenever a battle involves a conscious player merc (`pPlayerDialogGroup != NULL`) on the surface (`ubSectorZ == 0`) and `ALLOW_REINFORCEMENTS = TRUE`.
   - Clears `WANT_MILITIA_REINFORCEMENTS`.
   - If any neighbor sector passing `GenerateDirectionInfos(..., FALSE, TRUE)` has militia (`IsThereMilitiaInAdjacentSector`), displays the Yes/No prompt: *"Do you want militia from adjacent sectors to reinforce `<sector>`?"*
   - **If player clicks YES (`MSCallBack`):**
     - Sets `gTacticalStatus.uiFlags |= WANT_MILITIA_REINFORCEMENTS`.
     - Immediately runs `DoMilitiaHelpFromAdjacentSectors()`, moving militia round-robin (best rank first) from valid adjacent sectors into `SectorInfo[battle]` until `CountMilitia == iMaxMilitiaPerSector` (or neighbors run dry), recording counts and entry directions in `gpAttackDirs[1..4]` / `guiDirNumber`.
     - When tactical loads (`PrepareMilitiaForTactical`), local militia spawn normally (`gpAttackDirs[0]`) and the pulled adjacent militia spawn immediately on their respective map edges (`gpAttackDirs[1..guiDirNumber-1]`).
   - **If player clicks NO:** `WANT_MILITIA_REINFORCEMENTS` remains cleared -> no militia join at battle start **and** automatic tactical militia reinforcements are disabled for the battle (manual Radio calls still work).

4. **Strategic Group Arrives While Tactical Battle Is Already Loaded (`CheckConditionsForBattle`, `Strategic/Strategic Movement.cpp:1045–1064`):**
   - If `gfWorldLoaded && !gbWorldSectorZ && gTacticalStatus.fEnemyInSector` and any strategic group arrives in `(gWorldSectorX, gWorldSectorY)`:
     - **Player group:** Immediately spawns all mercs on the map edge corresponding to `ubPrevX/Y -> ubSectorX/Y`, plays arrival quote and *"Player reinforcements have arrived"* message.
     - **Enemy group:** Calls `HandleArrivalOfReinforcements(pGroup)` -> sets `gfPendingEnemies = TRUE` and calls `AddPossiblePendingEnemiesToBattle(FALSE)` (spawning them on their travel-direction map edge as slots allow).

---

#### Mode C — Active Tactical Battle

Two hooks drive active tactical reinforcements:
- **Turn-Based Combat:** `EndTurn()` (`Tactical/TeamTurns.cpp:397–400`) calls `AddPossiblePendingEnemiesToBattle(TRUE)` and `AddPossiblePendingMilitiaToBattle()` at the end of **every team's turn** (Player turn, Enemy turn, Militia turn, Civ turn, Creature turn — i.e., **multiple times per full combat round!**).
- **Real-Time (non-combat or real-time combat):** `HandleTacticalEndTurn()` (`Tactical/Tactical Turns.cpp:185–188`), triggered periodically by `UpdateStrategicTurn()` (`Strategic/Strategic Turns.cpp:92`, every `NUM_REAL_SEC_PER_TACTICAL_TURN` or compressed equivalent) and on exiting combat (`HandleStrategicTurnImplicationsOfExitingCombatMode`).
- **Battle Victory Check:** `CheckForEndOfBattle()` (`Tactical/Overhead.cpp:7794–7804`) also calls `AddPossiblePendingEnemiesToBattle(TRUE)` when `!gbWorldSectorZ && fBattleWon`.

##### 1. Enemy Active Tactical Reinforcements (`Queen Command.cpp:1478–1805` & `Reinforcement.cpp:263–350`)

Step-by-step execution of `AddPossiblePendingEnemiesToBattle(BOOLEAN fTactical)`:
1. **Exits early** if underground (`gbWorldSectorZ != 0`), or if no player/militia are in the sector, or if `NumEnemiesInSector == 0`.
2. Counts `ubSlots = NumFreeEnemySlots()` (`MAX_NUMBER_ENEMIES_IN_TACTICAL` minus active enemy slots in `Menptr`).
3. **Pacing / Wave Gate (lines 1508–1522):**
   ```cpp
   UINT8 ubNumEnemy = pSector->ubNumElites + pSector->ubNumTroops + pSector->ubNumAdmins;
   if (gTacticalStatus.Team[ENEMY_TEAM].bTeamActive && ubNumEnemy > 0 && ubNumEnemy > ubSlots)
   {
       if (gTacticalStatus.Team[ENEMY_TEAM].bAwareOfOpposition < sMinDelayEnemyReinforcements)
           ubSlots = 0;
       ubSlots = min(ubSlots, max(1, sMinEnterEnemyReinforcements) + Random(sRndEnterEnemyReinforcements + 1));
       if (Random(sRndDelayEnemyReinforcements) != 0)
           ubSlots = 0;
   }
   ```
   - `bAwareOfOpposition` starts at `0`, becomes `1` when enemy team is alerted, and increments by `+1` at the start of each enemy turn (`BeginTeamTurn`, `TeamTurns.cpp:575–577`, capped at `MAX_AWARE_OF_OPPOSITION = 100`).
   - **Critical caveat (Bug C5):** Because `ubNumEnemy` counts only *stationary* enemies and requires `ubNumEnemy > ubSlots`, this entire delay/wave gate is **bypassed** in all mobile-only battles and whenever stationary enemies $\le$ free slots!
4. **Pulling Neighbor Reinforcements (lines 1530–1562) — ONLY when `!gfPendingEnemies`:**
   - Loops `while (ubSlots)`:
     - Checks:
       - `ALLOW_REINFORCEMENTS == TRUE`
       - `gTacticalStatus.Team[ENEMY_TEAM].bAwareOfOpposition > 0`
       - If `fTactical == TRUE`:
         - `TACTICAL_REINFORCEMENTS == TRUE`
         - `!SectorJammed()` (no living soldier in current sector with `SOLDIER_RADIO_JAMMING`)
         - `(!RADIO_OPERATOR_REINFORCEMENTS || !fAssignTraitsToEnemy || TeamHasActiveRadioOperator(ENEMY_TEAM))`
     - Calls `DoReinforcementAsPendingEnemy(gWorldSectorX, gWorldSectorY)`:
       - Skips Omerta unless `DIF_LEVEL_INSANE`.
       - **First loop (lines 282–303):** For every neighbor passing `GenerateDirectionInfos` AND `AllowReinforceSector`, **teleports ALL mobile enemy groups** into the current sector and sets `gfPendingEnemies = TRUE`.
       - **Second loop (lines 305–346):** Picks a random neighbor passing `GenerateDirectionInfos` AND `AllowReinforceSector` with `NumEnemiesInSector(neighbor) > 12`. Transfers **1 stationary enemy** (Elite -> Troop -> Admin) into `SectorInfo[current]` and **immediately spawns it** via `AddEnemiesToBattle(NULL, dir, ..., FALSE)`.
       - Returns the insertion direction (decrementing `ubSlots--`) or `255` if no stationary neighbor has >12 enemies (breaking the loop).
5. **Spawning Pending Local Stationary & Mobile Enemies (lines 1564–1804):**
   - Spawns any unspawned local stationary enemies (`pSector->ubNum* - ub*InBattle`), choosing the entry edge from an adjacent sector with enemies (E -> W -> S -> N), else an adjacent sector without militia, else random.
   - Spawns any unspawned local mobile group enemies (including the neighbor mobile groups just teleported in Step 4!), choosing entry edge from `ubPrevX/Y` (or `ubNextX/Y`, or best `CountGoodMapEdgePoints` if stationary).
   - If `ubSlots > 0` after all local enemies are spawned, clears `gfPendingEnemies = FALSE` (re-enabling Step 4 on future turns).

##### 2. Militia Active Tactical Reinforcements (`Reinforcement.cpp:352–503`)

Step-by-step execution of `AddPossiblePendingMilitiaToBattle()`:
1. **Exits early** if underground, no player mercs in sector, `!(gTacticalStatus.uiFlags & WANT_MILITIA_REINFORCEMENTS)`, or `NumEnemiesInSector == 0`.
2. Calculates `ubSlots = NumFreeMilitiaSlots()` — intended to be `iMaxMilitiaPerSector - activeMilitia`, *subject to unsigned underflow Bug C3*.
3. Checks pacing:
   - `if (gTacticalStatus.Team[MILITIA_TEAM].bAwareOfOpposition < sMinDelayMilitiaReinforcements)` -> `ubSlots = 0`.
   - `ubSlots = min(ubSlots, max(1, sMinEnterMilitiaReinforcements) + Random(sRndEnterMilitiaReinforcements + 1))`.
   - `if (Random(sRndDelayMilitiaReinforcements) != 0)` -> `ubSlots = 0`.
4. If `static ubPredefinedInsertionCode/Rank` were set by a previous call, spawns **1** militia soldier on that edge via `AddSoldierInitListMilitiaOnEdge(...)` and decrements `ubSlots--`.
5. If `ubSlots > 0`, calls `DoReinforcementAsPendingMilitia(gWorldSectorX, gWorldSectorY, &ubPredefinedRank)`:
   - Checks `ALLOW_REINFORCEMENTS && TACTICAL_REINFORCEMENTS && !SectorJammed()`.
   - Does **not** check `AllowReinforceSector` (SAMs can reinforce other SAMs/Major Towns if Filter A allows) and does **not** require a Radio Operator.
   - Picks a random neighbor from `GenerateDirectionInfos(..., FALSE, TRUE)` with militia and transfers **1** best-rank militia into `SectorInfo[current]`.
   - Then **recursively calls `AddPossiblePendingMilitiaToBattle()`** — *triggering Bug C4 (re-rolling `Random(sRndDelayMilitiaReinforcements)` for every single soldier!)*.

##### 3. Tactical HUD Indicator (`Tactical/Interface Panels.cpp:10988–11031`)
When the player knows enemy counts in the current sector (or has a listening Radio Operator), the tactical panel displays `Enemies: <local> [<reinforcements>]`, where:
- `<local>` is **green** if `gfPendingEnemies == TRUE`, else light khaki.
- `[<reinforcements>]` is shown if `ALLOW_REINFORCEMENTS && TACTICAL_REINFORCEMENTS && !gbWorldSectorZ && ubReinforcements > 0`, counting only neighbor sectors whose enemy count the player knows (`fForPlayer = TRUE`):
  - **Beige:** `SectorJammed()` (jammed — cannot arrive)
  - **Metal Gray:** `RADIO_OPERATOR_REINFORCEMENTS && fAssignTraitsToEnemy && !TeamHasActiveRadioOperator(ENEMY_TEAM)` (no live enemy radio op)
  - **Khaki:** reinforcements can arrive.

---

### 4. Manual Radio Operator Calls, Mobile Militia & Queen's Strategic AI

#### A. Player Radio Operator Calls
- **Tactical Skill Menu (`Tactical/SkillMenu.cpp:1020–1189` -> `SoldierSkillsRadio.cpp:1894–1934` -> `MilitiaSquads.cpp:1805–1891`):**
  - Requires `ALLOW_REINFORCEMENTS = TRUE`, a Radio Operator (`CanUseRadio()`, APs/batteries), and `!SectorJammed()`.
  - Calls `CallMilitiaReinforcements(targetX, targetY, srcX, srcY, sNumber)`:
    - Checks **only** adjacency (`|dx|+|dy| == 1`) and terrain traversability (`!= GROUNDBARRIER && != EDGEOFWORLD`).
    - Moves up to `sNumber` best-rank militia (capped at `iMaxMilitiaPerSector` in target sector) and **immediately spawns them on the matching map edge** via `PrepareMilitiaForTactical(FALSE)`.
    - Temporarily toggles `WANT_MILITIA_REINFORCEMENTS` and restores its previous state afterwards.
    - **Bypasses** `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES`, `TACTICAL_REINFORCEMENTS`, and Filter A (can pull static town/SAM garrisons into wilderness!).
- **Strategic Map Radio Menu (`Strategic/StrategicMilitiaCall/StrategicMilitiaCall.cpp:61–123`):**
  - Requires `ALLOW_REINFORCEMENTS = TRUE`, conscious surface merc, not in transit/helicopter, `CanUseRadio(FALSE)`.
  - If the operator is in the **currently loaded** tactical sector: delegates to `pSoldier->RadioCallReinforcements(...)` (same as tactical).
  - If the operator is in an **unloaded** sector: consumes radio use (`UseRadio`), does not check `SectorJammed()`, and calls `CallMilitiaReinforcementsNoTactical()` (`MilitiaSquads.cpp:1894–1921`), instantly moving up to `sNumber` militia (5/10/15/20/30/40/All) across any traversable border up to `iMaxMilitiaPerSector` with zero travel time and bypassing all city/roaming restrictions.

#### B. Enemy Tactical AI & Radio Jamming (`TacticalAI/DecideActionBase.cpp:818–889`, `TacticalAI/Attacks.cpp:4627–4636`)
- Enemy Radio Operators do **not** have an active "call reinforcements" skill action (enemy tactical reinforcements trigger automatically in `AddPossiblePendingEnemiesToBattle` as long as `TeamHasActiveRadioOperator(ENEMY_TEAM)` is true and `!SectorJammed()`).
- Instead, enemy Radio Operators use `MoreFriendsThanEnemiesInNearbysectors()` to decide whether to **stop jamming** (if more enemy than militia reinforcements are nearby) or **start jamming** (if more militia than enemy reinforcements are nearby, to block player militia reinforcements and artillery).

#### C. Mobile Militia Strategic Movement (`Strategic/MilitiaSquads.cpp:475–555, 920–935, 1223–1270`)
- Completely separate from battle reinforcements (`fForBattle = FALSE`), controlled by `[Mobile Militia Movement Settings]`:
  - `ALLOW_MOBILE_MILITIA_REINFORCE_TOWN_GARRISONS` & `ALLOW_MOBILE_MILITIA_REINFORCE_SAM_GARRISONS` (also require `ALLOW_MOBILE_MILITIA = TRUE` and `MUST_TRAIN_MOBILE_MILITIA = TRUE`): allow roaming mobile militia to peacefully enter a player-controlled, enemy-free Major Town or SAM site with `< iMaxMilitiaPerSector` militia and become permanent garrison troops.
  - During wilderness movement, `MoveMilitiaSquad()` calls `NumEnemiesInFiveSectors()` and `CountAllMilitiaInFiveSectors()` to decide whether to concentrate troops or spread out.

#### D. Queen's Strategic AI Reinforcements (`Strategic/Strategic AI.cpp`)
- **Strategic Pool (`QUEENS_INITIAL_POOL_OF_TROOPS_*`):** Controls how many troops the Queen can spawn over the campaign to refill garrisons and launch patrols/counterattacks (not adjacent battle reinforcements).
- **`REASSIGN_PENDING_REINFORCEMENTS` (`Strategic AI.cpp:5439–5465`):** When the player captures a garrison sector, if `TRUE`, any strategic Queen reinforcement group (`gGarrisonGroup[id].ubPendingGroupID`) en route to reinforce that garrison has its orders cancelled and reassigned.
- **`ENEMY_INVESTIGATE_SECTOR` (`Strategic AI.cpp:5276–5399, 5475–5505`):** When the player captures a multi-sector town sector while in tactical view, if `TRUE`, schedules `EVENT_INVESTIGATE_SECTOR` (`45 * ubInvestigativeState + Random(60)` seconds later). When it fires (only if still in tactical in that sector), each adjacent sector with `> 4` stationary enemies sends 1–2 troops (Admins -> Troops -> Elites) straight onto the map edge via `AddEnemiesToBattle(..., fMagicallyAppeared = TRUE)` — completely bypassing `ALLOW_REINFORCEMENTS`, `TACTICAL_REINFORCEMENTS`, `SectorJammed()`, and `RADIO_OPERATOR_REINFORCEMENTS`!

---

### 5. Complete INI Options Reference (C++ Defaults vs Live `Gamedir` Configs)

| Section & Option | C++ Default (Range) | `Data-1.13` | `Data-User` | Other Mods (`AFS`/`SDO`/`AV`) | What INI Comment Claims vs Actual Code Behavior |
|---|---|---:|---:|---:|---|
| **`[Strategic Gameplay Settings]`** | | | | | |
| `ALLOW_REINFORCEMENTS` | `FALSE` | `TRUE` | `TRUE` | `TRUE` | Master toggle for Auto-Resolve, Battle-Start, Tactical, and Radio militia reinforcements. Does **not** gate `ENEMY_INVESTIGATE_SECTOR`. |
| `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES` | `FALSE` | `FALSE` | `FALSE` | `AFS`/`IoV`/`AIM`: `FALSE`; `SDO`/`KSM`/`DSM`: `TRUE` | `Data-1.13` claims *"Only affects militia, not enemies"*. **False:** affects **both** enemies and militia via `GenerateDirectionInfos` (Major Towns only) and `AllowReinforceSector`. Ignored by manual Radio calls. |
| `MIN_DELAY_ENEMY_REINFORCEMENTS` | `7` (0–100) | `0` | `0` | `0` | Minimum `bAwareOfOpposition` turns before enemy tactical reinforcements arrive. **Bypassed** whenever `ubNumStationary <= ubFreeSlots` (Bug C5). |
| `RND_DELAY_ENEMY_REINFORCEMENTS` | `8` (0–100) | `5` | *(inherits 5)* | `5` | Comment claims *"Additional random delay added to minimum"*. **Actually:** per-call probability gate `Random(N) == 0` (`1/N` chance per `EndTurn` call — runs multiple times per round!). If `0` or `1`, always passes. Also bypassed by Bug C5. |
| `MIN_ENTER_ENEMY_REINFORCEMENTS` | `6` (1–64) | `8` | *(inherits 8)* | `8` | Min enemy units per tactical wave (`max(1, min) + Random(rnd + 1)`). Bypassed by Bug C5. |
| `RND_ENTER_ENEMY_REINFORCEMENTS` | `6` (1–64) | `8` | *(inherits 8)* | `8` | Additional random enemy units per wave (`0..rnd`). Bypassed by Bug C5. |
| `MIN_DELAY_MILITIA_REINFORCEMENTS` | `10` (0–100) | `0` | `0` | `0` | Minimum `MILITIA_TEAM.bAwareOfOpposition` turns before tactical militia reinforcements arrive. |
| `RND_DELAY_MILITIA_REINFORCEMENTS` | `10` (0–100) | `5` | *(inherits 5)* | `5` | **Actually:** `1/N` chance rolled **twice for the 1st soldier and once for every subsequent soldier** via broken recursion (Bug C4). |
| `MIN_ENTER_MILITIA_REINFORCEMENTS` | `6` (1–64) | `6` | *(inherits 6)* | `6` | Effectively broken by Bug C4 (almost always yields 0–1 militia per turn when `RND_DELAY > 1`, or unlimited when `RND_DELAY <= 1`). |
| `RND_ENTER_MILITIA_REINFORCEMENTS` | `4` (1–64) | `6` | *(inherits 6)* | `6` | Effectively broken by Bug C4. |
| **`[Extended Options]`** | | | | | |
| `TACTICAL_REINFORCEMENTS` | `TRUE` | *(not set -> TRUE)* | *(not set -> TRUE)* | `Data-AV`: `TRUE` | Gates active tactical neighbor reinforcements for both enemy (`fTactical == TRUE`) and militia (`DoReinforcementAsPendingMilitia`). Does **not** affect Auto-Resolve, Battle-Start enemy invasions, Battle-Start militia prompt, or manual Radio calls. |
| `RADIO_OPERATOR_REINFORCEMENTS` | `TRUE` | *(not set -> TRUE)* | `TRUE` | *(default TRUE)* | `Data-User` claims *"In town sectors, enemy reinforcements always arrive regardless of this option"*. **False:** applies everywhere (towns included) when `fAssignTraitsToEnemy == TRUE`. Only checked in active tactical combat (not Auto-Resolve or invasion battle start). |
| **`[System Limit Settings]` & `[Militia Training Settings]`** | | | | | |
| `MAX_NUMBER_ENEMIES_IN_TACTICAL` | `32` (16–64) | `32` | *(commented)* | `32` | Caps active enemies on tactical map; excess wait in `gfPendingEnemies`. |
| `MAX_NUMBER_MILITIA_IN_TACTICAL` | `32` (16–64) | `32` | *(commented)* | `32` | Total `MILITIA_TEAM` slots in `Menptr`. |
| `MAX_MILITIA_PER_SECTOR` | `20` (1–64) | `20` | `10` | `AV`: `32` | Strategic sector militia cap and intended tactical reinforcement cap (broken by Bug C3 when active militia > cap). |
| **`[Strategic Enemy AI Settings]`** | | | | | |
| `REASSIGN_PENDING_REINFORCEMENTS` | `TRUE` | `FALSE` | `TRUE` | `FALSE` | Cancels/reassigns Queen's strategic garrison reinforcement groups en route to a newly liberated sector. |
| `ENEMY_INVESTIGATE_SECTOR` | `FALSE` | `FALSE` | `FALSE` | `FALSE` | Spawns 1–2 probing enemies from adjacent sectors (>4 stationary) shortly after capturing a multi-sector town sector in tactical. |
| **`[Mobile Militia Movement Settings]`** | | | | | |
| `ALLOW_MOBILE_MILITIA_REINFORCE_TOWN_GARRISONS` | `FALSE` | `TRUE` | `TRUE` | `TRUE` | Allows roaming mobile militia to peacefully merge into friendly town garrisons (requires `ALLOW_MOBILE_MILITIA` + `MUST_TRAIN_MOBILE_MILITIA`). |
| `ALLOW_MOBILE_MILITIA_REINFORCE_SAM_GARRISONS` | `FALSE` | `TRUE` | `TRUE` | `TRUE` | Same for friendly SAM site garrisons. |
| *(Commented Out)* `REINFORCEMENTS_ARRIVE_WITH_ZERO_AP` | *(disabled)* | — | — | — | Commented out in `GameSettings.h:1084` / `GameSettings.cpp:1197`. |

---

## Part II — Verified Bug & Inconsistency Audit

Every issue below was verified directly in source code.

### Critical Bugs

#### C1. Auto-Resolve Checks `gWorldSectorX/Y` Instead of `gpAR->ubSectorX/Y` — Infinite Phantom Enemy Reinforcements
- **Location:** `Strategic/Auto Resolve.cpp:880` (`AssociateEnemiesWithStrategicGroups`)
- **Code:**
  ```cpp
  if (!AllowReinforceSector(gWorldSectorX, gWorldSectorY, sNextSectorX, sNextSectorY))
      continue;
  ```
- **Bug:** Uses the currently loaded tactical sector (`gWorldSectorX, gWorldSectorY`) instead of the Auto-Resolve battle sector (`gpAR->ubSectorX, gpAR->ubSectorY`).
- **Impact:** When `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES = TRUE` and Auto-Resolve runs on a remote city sector while the loaded tactical map is wilderness (or `0,0`), `AllowReinforceSector` returns `FALSE` for every adjacent sector. Reinforcing stationary enemy cells keep `sSectorX/Y = gpAR->ubSectorX/Y` instead of their neighbor origin sector. When they die, `ProcessQueenCmdImplicationsOfDeath` decrements the battle sector (already 0) instead of the neighbor garrison — **neighbor enemy garrisons reinforce infinitely while taking zero casualties**.

#### C2. Heap Buffer Overflow in Auto-Resolve When 5-Sector Enemy Count Exceeds 255
- **Location:** `Strategic/Auto Resolve.cpp:3123–3126`, `2418–2451`, `Strategic/Reinforcement.cpp:30–105`
- **Bug:** `gpEnemies` is allocated for `MAX_AR_TEAM_SIZE` (255) entries (`Auto Resolve.cpp:587`). `CalculateAutoResolveInfo` clamps `gpAR->ubEnemies` to `255`, **but never clamps `gpAR->ubElites`, `gpAR->ubTroops`, or `gpAR->ubAdmins`**. `CreateAutoResolveInterface` then loops `0..ubElites`, `0..ubTroops`, `0..ubAdmins` incrementing `index` unboundedly past `gpEnemies[254]`. Additionally, `GetNumberOfEnemiesInFiveSectors` accumulates into `UINT8*` pointers, silently wrapping modulo 256 if any rank exceeds 255 across 5 sectors (and `NumEnemiesInFiveSectors` wraps the sum into `UINT8`).
- **Impact:** Out-of-bounds heap write / crash in large multi-sector battles (especially Insane or modded high-density maps).

#### C3. Unsigned Integer Underflow in `NumFreeMilitiaSlots()` Overflows to 255 Free Slots
- **Location:** `Strategic/Reinforcement.cpp:352–365`
- **Code:**
  ```cpp
  return max( 0 , ubNumFreeSlots - ( gGameExternalOptions.ubGameMaximumNumberOfRebels - gGameExternalOptions.iMaxMilitiaPerSector ) );
  ```
- **Bug:** `ubGameMaximumNumberOfRebels` is `UINT32` (default 32), `iMaxMilitiaPerSector` is `INT32` (e.g., `10` in `Data-User`), and `ubNumFreeSlots` is `UINT8`. In C++, `ubNumFreeSlots - (UINT32)(...)` produces an **unsigned `UINT32`**. The `max(0, unsigned_val)` macro promotes `0` to `0u`, so `0 > unsigned_val` is **always false**.
- **Impact:**
  - Whenever active militia on the map exceeds `iMaxMilitiaPerSector` (e.g., 11 active militia when `MAX_MILITIA_PER_SECTOR = 10`), `21u - 22u` underflows to `0xFFFFFFFF` and truncates to `UINT8(255)` — causing the engine to treat the sector as having **255 free militia slots** and keep spawning reinforcements until all `ubGameMaximumNumberOfRebels` (32) engine slots are exhausted.
  - Whenever `iMaxMilitiaPerSector > ubGameMaximumNumberOfRebels` (legal in INI since `MAX_MILITIA_PER_SECTOR` allows up to 64 while `MAX_NUMBER_MILITIA_IN_TACTICAL` defaults to 32), `ubGameMaximumNumberOfRebels - iMaxMilitiaPerSector` underflows and returns more slots than exist.

#### C4. Broken Recursion in `AddPossiblePendingMilitiaToBattle()` Strands Militia & Breaks Wave/Delay INI Settings
- **Location:** `Strategic/Reinforcement.cpp:424–503`
- **Bug:**
  1. `AddPossiblePendingMilitiaToBattle()` checks `Random(sRndDelayMilitiaReinforcements) != 0`, then if no soldier is pre-staged, calls `DoReinforcementAsPendingMilitia()` — which immediately transfers **1** militia man from a neighbor sector into `SectorInfo[current]` and stores `(ubPredefinedInsertionCode, ubPredefinedRank)` in `static` local variables — and **recursively calls `AddPossiblePendingMilitiaToBattle()`** (line 499).
  2. The recursive call **re-rolls `Random(sRndDelayMilitiaReinforcements) != 0`**. With `RND_DELAY = 5` (80% fail) or `10` (90% fail), 80–90% of the time the recursive call exits immediately without spawning the soldier that was just deducted from the neighbor sector.
  3. Even on a pass, it only spawns **1** soldier (the `// while( ubSlots )` loop on line 465 is commented out), decrements `ubSlots`, pulls 1 more soldier, and recurses again — requiring $k+1$ consecutive `1/RND_DELAY` rolls to spawn $k$ soldiers in one turn!
  4. Conversely, if `RND_DELAY_MILITIA_REINFORCEMENTS` is `0` or `1`, `Random(0)` / `Random(1)` always returns `0`, and each recursive frame recomputes `ubSlots` fresh from `NumFreeMilitiaSlots()` — **completely ignoring `MIN_ENTER`/`RND_ENTER`** and spawning every available militia in a single turn.
  5. `static UINT8 ubPredefinedInsertionCode` and `ubPredefinedRank` are **never reset** on sector unload, battle end, or save/load, leaking pending spawn state into future battles.

#### C5. Enemy Delay & Wave-Size INI Options Are Bypassed in Most Battles
- **Location:** `Strategic/Queen Command.cpp:1497, 1508–1522`
- **Code:**
  ```cpp
  UINT8 ubNumEnemy = pSector->ubNumElites + pSector->ubNumTroops + pSector->ubNumAdmins;
  ...
  if (gTacticalStatus.Team[ENEMY_TEAM].bTeamActive &&
      ubNumEnemy > 0 &&
      ubNumEnemy > ubSlots)
  {
      // MIN_DELAY, MIN_ENTER, RND_ENTER, RND_DELAY checks live ONLY here!
  }
  ```
- **Bug:** `ubNumEnemy` counts **only stationary** enemies (ignoring mobile groups in the sector), and the guard requires `ubNumEnemy > ubSlots` (where `ubSlots = MAX_NUMBER_ENEMIES_IN_TACTICAL - activeEnemies`).
- **Impact:**
  - In **any** battle with only mobile enemies (wilderness encounters, defending player towns against enemy invasions), `ubNumEnemy == 0` -> **all 4 enemy delay/wave options are skipped**.
  - In **any** garrison battle with $\le 16$ stationary enemies (at default `MAX_NUMBER_ENEMIES_IN_TACTICAL = 32`), `ubNumEnemy <= ubSlots` -> **all 4 enemy delay/wave options are skipped** from turn 1.
  - As soon as enemy team becomes alert (`bAwareOfOpposition == 1`), `while (ubSlots)` floods all available adjacent enemy reinforcements in a single turn with zero delay and no wave cap.

---

### High Severity Bugs

#### C6. Enemy Reinforcements Inherit Militia-Only `CheckStandardConditionsForDirection()` Rules
- **Location:** `Strategic/MilitiaSquads.cpp:1178–1220`, called by `Strategic/Reinforcement.cpp:51, 133, 148, 280` and `Strategic/Queen Command.cpp:625`
- **Bug:** Because enemy reinforcement code reuses `GenerateDirectionInfos(..., FALSE, TRUE)`, `CheckStandardConditionsForDirection` enforces militia static-garrison rules on enemies:
  - When `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES = FALSE`, lines 1199–1204 block **any** sector that is a Major Town or SAM site from reinforcing an adjacent Wilderness or Minor Town sector (*"No! Static troops cannot reinforce Mobile troops for any reason"*). Thus **enemy garrisons and even enemy mobile patrols inside Drassen/Alma/Cambria/Grumm/Meduna/SAMs can never reinforce adjacent countryside or minor towns (San Mona, Estoni, Tixa, Orta)**.
  - When `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES = TRUE`, Minor Towns (`!gfMilitiaAllowedInTown`) are treated as non-cities for both sides.

#### C7. `MilitiaHelpFromAdjacentSectors()` Prematurely Relocates Militia & Leaks Stale `guiDirNumber`/`gpAttackDirs`
- **Location:** `Strategic/MilitiaSquads.cpp:1749–1802, 1923–1975`, `Strategic/Strategic Movement.cpp:1252`
- **Bug:** Clicking **Yes** on the pre-battle militia prompt immediately moves militia from adjacent sectors into the battle sector and populates globals `guiDirNumber` and `gpAttackDirs[5][4]` **before** the player chooses Fight / Auto-Resolve / Retreat in the Pre-Battle Interface.
- **Impact:**
  - If the player then clicks **Auto-Resolve** or **Retreat**, `guiDirNumber` is **never cleared**. The next time *any* tactical sector loads, `PrepareMilitiaForTactical()` sees `guiDirNumber != 0` and spawns ghost militia on the edges of an unrelated sector.
  - If the player clicks **Retreat**, the relocated militia remain stranded in the enemy sector.
  - If the player clicks **Auto-Resolve**, the militia moved by the prompt permanently relocate to the battle sector (whereas if the player clicked **No**, Auto-Resolve pulls all adjacent militia anyway via `CountAllMilitiaInFiveSectors` and leaves survivors in their home sectors!).

#### C8. Hijacking In-Transit Enemy Mobile Groups Without Clearing `fBetweenSectors` or `EVENT_GROUP_ARRIVAL`
- **Location:** `Strategic/Reinforcement.cpp:249–260, 291–302`; `Strategic/Queen Command.cpp:637–644`
- **Bug:** `GetEnemyGroupInSector()` matches `curr->ubSectorX == sMapX && curr->ubSectorY == sMapY && !curr->fPlayer && curr->ubGroupID` without checking `!curr->fBetweenSectors`. When `DoReinforcementAsPendingEnemy` or `PrepareEnemyForSectorBattle` teleports such a group into the battle sector (`ubSectorX = ubNextX = sMapX`), it neither clears `fBetweenSectors` nor deletes its queued `EVENT_GROUP_ARRIVAL` strategic event.
- **Impact:** If the group is not wiped out in battle (e.g., player retreats), its stale `EVENT_GROUP_ARRIVAL` fires later with `ubSectorX == ubNextX` and corrupted waypoint/movement state.

---

### Medium & Low Severity Bugs / Inconsistencies

| ID | Location | Issue & Impact |
|---|---|---|
| **M1** | `Queen Command.cpp:1544` vs `Data-User/Ja2_Options.INI:416–418` | INI comment states *"In town sectors, enemy reinforcements always arrive regardless of this option"*, but code has **no town exception**. Also, `RADIO_OPERATOR_REINFORCEMENTS` is never checked at enemy-invasion battle start or Auto-Resolve. |
| **M2** | `Queen Command.cpp:607–663` | **Attack vs Defense asymmetry:** Enemy invasions pull all adjacent mobile groups at turn 0 (ignoring `TACTICAL_REINFORCEMENTS`, `RADIO_OPERATOR_REINFORCEMENTS`, `SectorJammed()`, and `AllowReinforceSector`), while player attacks pull nothing at turn 0. |
| **M3** | `Tactical/SkillMenu.cpp:1123–1153` | Missing `GetPopup()->addOption(*pOption)` for the **20 militia** and **30 militia** choices in Tactical Radio Call Reinforcements submenu — options silently disappear and leak two `POPUP_OPTION` allocations per menu open. |
| **M4** | `Strategic/Auto Resolve.cpp:2418–2452, 4091–4094` | Enemy AR cells are sorted by **rank** (all Elites from all 5 sectors first), not local-first. Checking `i >= NumEnemiesInSector(...)` lets reinforcing Elites attack immediately while penalizing local Troops/Admins with reinforcement delay. |
| **M5** | `Tactical/Overhead.cpp:7793–7804` | Comment says `// sevenfm: disable to prevent bug with enemy appearing in sector after the battle end`, yet the code is still enabled. If the last enemy is unconscious/dying (`NumCapableEnemyInSector() == 0` but `NumEnemiesInSector() > 0`), `CheckForEndOfBattle()` calls `AddPossiblePendingEnemiesToBattle(TRUE)` and can spawn neighbor reinforcements right as the player wins (if `RADIO_OPERATOR_REINFORCEMENTS` is off or enemy traits are off). |
| **M6** | `MilitiaSquads.cpp:1805–1921`, `StrategicMilitiaCall.cpp:86–123` | Manual Radio calls ignore `ALLOW_REINFORCEMENTS_ONLY_IN_CITIES`, `TACTICAL_REINFORCEMENTS`, and Filter A static-garrison rules. Strategic unloaded calls (`CallMilitiaReinforcementsNoTactical`) allow instant zero-time teleportation of static town garrisons into wilderness sectors. |
| **M7** | `Tactical/Soldier Init List.cpp:3054–3057` | `AddSoldierInitListMilitiaOnEdge` checks `if (pSoldier->bTeam == OUR_TEAM)` to set `INCIDENT_REINFORCEMENTS_PLAYERSIDE`. Because militia use `MILITIA_TEAM`, every militia reinforcement sets `INCIDENT_REINFORCEMENTS_ENEMY` in campaign history. |
| **M8** | `TacticalAI/Attacks.cpp:4627–4636` | `MoreFriendsThanEnemiesInNearbysectors` subtracts `NumEnemiesInAnySector(aX, aY, aZ)` (underground) from `NumEnemiesInFiveSectors(aX, aY)` (surface) into `UINT16`, underflowing to ~65535 when `aZ > 0`. |
| **M9** | `Reinforcement.cpp:65, 89, 130`, `Queen Command.cpp:633` | **Inconsistent SAM & Omerta filtering:** SAM exclusion (`AllowReinforceSector`) is applied to enemy stationary in AR and both mobile+stationary in tactical, but commented out for enemy mobile in AR (`IsGroupInARightSectorToReinforce`) and battle-start invasions (`PrepareEnemyForSectorBattle`), and never applied to militia. Omerta exclusion is missing in `IsGroupInARightSectorToReinforce`. |
| **M10** | `TeamTurns.cpp:397–400` | `AddPossiblePendingEnemiesToBattle` and `AddPossiblePendingMilitiaToBattle` run at the end of **every team's turn** (Player, Enemy, Militia, Civ, Creature), not once per round. With 3–4 active teams, `Random(RND_DELAY)` is rolled 3–4× per full turn (making `RND_DELAY = 5` behave like ~1.3–1.7 turns instead of 5 turns!). |
| **M11** | `Reinforcement.cpp:176–247`, `Assignments.cpp:2279–2384`, `Queen Command.cpp:1495`, `Reinforcement.h:5` | **Dead code clutter:** `ARRemoveMilitiaMan`, `ARMoveBestMilitiaManFromAdjacentSector`, `MilitiaInFiveSectorsOfRank` (unused, and first two contain unsafe `for(;;)`/`while` loops); `Assignments.cpp::CanCharacterCallMilitia` & `ExecuteStrategicMilitiaCall` (unused duplicates of `StrategicMilitiaCall` class); `Queen Command.cpp:1495` `static ubPredefinedInsertionCode` (never assigned anything other than 255); `IS_ONLY_IN_CITIES` macro (unused). |

---

## Part III — Redesign Proposal & Suggested New INI Options

### 1. Core Architectural Cleanup (Making Reinforcements Clear & Predictable)

To eliminate the current sprawl and hidden side effects, reinforcements should be unified into **one dedicated policy & state module** (e.g., `Strategic/Reinforcement.h/.cpp` or `Feature/Reinforcements.*`) with **three clean pillars**:

#### Pillar 1 — Separate Adjacency & Eligibility Policy (`CanSectorReinforce`)
Stop calling `MilitiaSquads.cpp::GenerateDirectionInfos` for enemy reinforcements. Introduce one pure, faction-aware, context-aware query:

```cpp
enum class ReinforcementFaction { ENEMY_STATIONARY, ENEMY_MOBILE, MILITIA };
enum class ReinforcementContext { AUTO_RESOLVE, BATTLE_START, TACTICAL_TURN, RADIO_CALL };

BOOLEAN CanSectorReinforce(INT16 battleX, INT16 battleY, INT16 srcX, INT16 srcY,
                           ReinforcementFaction faction, ReinforcementContext ctx);
```

This single function becomes the **only source of truth** for:
- Traversability (`GROUNDBARRIER` / `EDGEOFWORLD`) and road borders (`GetTraversability() == ROAD`)
- Omerta protection (`!= INSANE`)
- SAM-as-source (`REINFORCEMENTS_FROM_SAM`) and Town/SAM vs Wilderness scope (`REINFORCEMENTS_SCOPE`)
- Wilderness Green/Yellow/Red mobile militia roaming restrictions (`MILITIA_REINFORCEMENTS_RESPECT_ROAMING_RESTRICTIONS`, overridden by manual Radio calls)
- Minimum static garrison reserves (`MIN_ENEMY_GARRISON_REMAINING`, `MIN_MILITIA_GARRISON_REMAINING`)
- Radio Operator & Jamming requirements (including optional town-sector exemption)

Every consumer — Auto-Resolve counting, Auto-Resolve cell assignment, Battle-Start, Active Tactical, Tactical HUD `[N]` preview, and Radio AI evaluation — calls the **exact same helper**, guaranteeing 100% consistency between what the UI shows, what enters battle, and where casualties are deducted.

Note that **strategic multi-group attacks** that march into the battle sector together (e.g., the Drassen counterattack or multiple player squads attacking a sector simultaneously) are strategic arrivals, not adjacent-sector reinforcements, and remain completely unaffected by `REINFORCEMENTS_SCOPE`.

#### Pillar 2 — Clean, Unified Per-Battle Wave Timer (Fixing Delay & Wave Size)
Replace both the broken enemy `ubNumEnemy > ubSlots` bypass (C5) and the broken militia recursive `Random(RND_DELAY)` loop (C4), using one unified set of delay & wave-size INI options (`MIN_DELAY_REINFORCEMENTS`, `RND_DELAY_REINFORCEMENTS`, `MIN_ENTER_REINFORCEMENTS`, `RND_ENTER_REINFORCEMENTS`) for both sides.

Use a clean per-battle countdown state (reset on every sector load / battle end):
1. Wait until `bAwareOfOpposition >= 1` (team is alerted).
2. When alert begins (or after a wave arrives), roll next wave countdown:
   - First wave: `nextWaveTurn = currentTurn + MIN_DELAY_REINFORCEMENTS + Random(RND_DELAY_REINFORCEMENTS + 1)`
   - Subsequent waves: `nextWaveTurn = currentTurn + 1 + Random(RND_DELAY_REINFORCEMENTS + 1)` (so `MIN_DELAY_REINFORCEMENTS` is truly the initial response delay while `RND_DELAY_REINFORCEMENTS` paces subsequent waves).
3. When `currentTurn >= nextWaveTurn`:
   - Roll wave size **once**: `waveSize = min(freeSlots, MIN_ENTER_REINFORCEMENTS + Random(RND_ENTER_REINFORCEMENTS + 1))`.
   - Pull up to `waveSize` reinforcements in a **plain `for` loop** (no recursion!), grouping soldiers from the same neighbor sector into a single `AddEnemiesToBattle` / `AddSoldierInitListMilitiaOnEdge` call so they arrive cleanly together as a squad on that edge.
   - Never pull more soldiers from neighbor `SectorInfo` than actually spawn (zero stranded soldiers, zero `static` local leakage).

#### Pillar 3 — Fix Battle-Start vs Pre-Battle Lifecycle & Post-Battle Militia Return
- **Defer `DoMilitiaHelpFromAdjacentSectors()`** until the player actually clicks **"Go to Sector"** (already fixed in `1ecba7c` / `r3334`).
- **Block turn-0 / automatic reinforcements during enemy ambushes** while still allowing manual tactical Radio calls once combat begins (already fixed in `e8566b7` / `r3335`).
- **Safe `MILITIA_REINFORCEMENTS_RETURN_AFTER_BATTLE` lifecycle** (when `TRUE`):
  - Track counter-only militia counts per direction (`uint8_t militiaSentFromDir[4][3]` for `N/E/S/W × Green/Regular/Elite` + `uint16_t nonReturningMilitia` for local garrison and manual Radio calls) in `Feature/Reinforcements/ReinforcementState` (persisted across mid-battle save/load via `SAVE_SECTION_REINFORCEMENTS`, zero `SAVE_GAME_VERSION` or `SOLDIERTYPE` ABI changes; cleared at battle end).
  - At clean battle victory, inside `HandleMilitiaPromotions()` **after** promotions and **before** `ResetMilitia()`:
    1. Run `Reinforcements::ComputeMilitiaReturnPlan()` to allocate each neighbor direction's proportional surviving share (capped by original sent count, neighbor free room, and enemy-free check), returning originally sent ranks first (`ELITE -> REGULAR -> GREEN`) and falling back to higher surviving ranks if promotions shifted counts.
    2. Transfer counts back via `StrategicRemoveMilitiaFromSector` / `StrategicAddMilitiaToSector` and clear the battle counters.
    3. `ResetMilitia()` runs `TeamDropAll(MILITIA_TEAM)` first (safely dropping all gear on the battle sector ground — nothing lost or teleported) and respawns only the remaining local garrison.

---

### 2. Finalized Phase 3 INI Options (Unified & Simplified)

Only `ALLOW_REINFORCEMENTS` is retained from legacy keys (as a master kill-switch so older mod INIs can still disable reinforcements); all other controls use the clean unified schema below with no hidden legacy key fallbacks.

#### A. Scope, Geography & Garrison Reserves
```ini
[Reinforcements Settings]

; Master kill-switch for all reinforcements (kept for compatibility with older mod INIs).
ALLOW_REINFORCEMENTS = TRUE

; Automatic adjacent-sector reinforcement scope (applies to BOTH Enemy and Militia):
;   0 = Disabled (no automatic sector-to-sector reinforcements)
;   1 = Town/SAM <-> Town/SAM only (any town sector via GetTownIdForSector() + SAM sites)
;   2 = Town/SAM <-> Town/SAM, plus any adjacent sectors connected by a ROAD border
;       (GetTraversability() == ROAD) — allows Wilderness <-> Wilderness and Wilderness <-> Town/SAM along roads
;   3 = Anywhere traversable (includes off-road wilderness and off-road Town/SAM <-> Wilderness)
; Note: in all modes 1..3, leaving a SAM or leaving Town/SAM into Wilderness is separately gated by
; REINFORCEMENTS_FROM_SAM and REINFORCEMENTS_FROM_TOWN below.
REINFORCEMENTS_SCOPE = 2

; Allow static garrisons inside SAM sites to leave their SAM sector to reinforce an adjacent sector (Enemy & Militia).
; (Adjacent towns can still reinforce a SAM under attack when REINFORCEMENTS_SCOPE >= 1.)
REINFORCEMENTS_FROM_SAM = FALSE

; Allow town garrisons to leave the Town/SAM zone to reinforce an adjacent WILDERNESS sector (Enemy & Militia).
; (Does NOT block Town <-> Town or Town -> SAM reinforcements; applies in SCOPE = 2 along roads and SCOPE = 3 anywhere.)
REINFORCEMENTS_FROM_TOWN = FALSE

; Minimum static garrison troops that MUST remain behind in a neighboring sector (kept separate for gameplay).
MIN_ENEMY_GARRISON_REMAINING = 12
MIN_MILITIA_GARRISON_REMAINING = 0
```

#### B. Battle Modes (Auto-Resolve, Battle Start, Active Tactical)
```ini
; Allow adjacent reinforcements in Auto-Resolve battles (Enemy & Militia)?
AUTORESOLVE_REINFORCEMENTS = TRUE

; Allow adjacent reinforcements to arrive during active Tactical combat waves (Enemy & Militia)?
TACTICAL_REINFORCEMENTS = TRUE

; Allow adjacent mobile enemy groups to join immediately at Turn 0 of Tactical battle
; (always disabled during enemy ambushes):
;   0 = Never at Turn 0 (all neighbor reinforcements arrive via tactical waves)
;   1 = Only when enemy invades a player-occupied sector [Current behavior]
;   2 = Both enemy invasions and player attacks
BATTLE_START_ENEMY_REINFORCEMENTS = 1

; If TRUE, surviving tactical militia reinforcements return to their origin sectors after victory
; (keeping promotions; gear drops safely in the battle sector via TeamDropAll before return).
MILITIA_REINFORCEMENTS_RETURN_AFTER_BATTLE = FALSE
```

#### C. Radio Communications & Militia Roaming Restrictions
```ini
; Enemy requirement for a live Radio Operator to summon tactical reinforcements:
;   0 = Not required
;   1 = Required outside towns (town garrisons have landlines / always reinforce)
;   2 = Required everywhere (including towns) [Current actual code behavior]
ENEMY_RADIO_OPERATOR_REINFORCEMENTS = 1

; Can a player Radio Operator manually pull militia outside REINFORCEMENTS_SCOPE / REINFORCEMENTS_FROM_SAM / REINFORCEMENTS_FROM_TOWN?
RADIO_CALL_IGNORE_SCOPE = FALSE

; Allow Radio Operators to instantly move militia between unloaded sectors on the Strategic Map?
ALLOW_STRATEGIC_RADIO_MILITIA_CALL = TRUE

; When RESTRICT_ROAMING = TRUE, require AUTOMATIC wilderness militia reinforcements to respect
; player-set Green/Yellow/Red strategic map restrictions:
;   - Red (NO_ENTER) on battle sector: automatic militia will not reinforce into it
;   - Yellow (NO_LEAVE) on neighbor sector: automatic militia will not leave it to reinforce
; (Applies to wilderness only; manual Radio Operator calls always override this option.)
MILITIA_REINFORCEMENTS_RESPECT_ROAMING_RESTRICTIONS = TRUE
```

#### D. Unified Pacing, Wave Sizes & Entry Fairness
```ini
; Unified tactical wave pacing & wave size (applies to BOTH Enemy and Militia)
MIN_DELAY_REINFORCEMENTS = 3
RND_DELAY_REINFORCEMENTS = 4
MIN_ENTER_REINFORCEMENTS = 4
RND_ENTER_REINFORCEMENTS = 4

; Percentage of APs tactical reinforcements arrive with on their spawn turn (0..100).
; 0 = frozen on arrival turn (revives HEADROCK's zero-AP concept); 50 = half APs; 100 = full APs.
REINFORCEMENTS_ARRIVAL_AP_PERCENT = 50
```

---

### 3. Implementation Status & Roadmap

1. **✅ Phase 1 — Cleanup & Core Bug Fixes (completed in `37fadd8`, `56697fc`, `1ecba7c` / `r3334`):**
   - Removed dead code (**M11**), extracted pure reinforcement math/policy into `Feature/Reinforcements/ReinforcementLogic.{h,cpp}` with `doctest` + ASan verification.
   - Fixed **C1**, **C2**, **C3**, **C8**, **M3**, **M4**, **M7**, **M8**.
2. **✅ Phase 2 — Tactical Waves, Pre-Battle Lifecycle & Ambush Fixes (completed in `1ecba7c` / `r3334` and `e8566b7` / `r3335`):**
   - Replaced recursive `AddPossiblePendingMilitiaToBattle()` (**C4**) and fixed `AddPossiblePendingEnemiesToBattle()` (**C5**).
   - Deferred `DoMilitiaHelpFromAdjacentSectors()` until entering tactical and cleared `guiDirNumber` on Auto-Resolve/Retreat (**C7**).
   - Fixed `CheckForEndOfBattle()` (**M5**) and ambush reinforcements (**C9** — blocked turn-0/auto militia on enemy ambushes while keeping tactical Radio calls allowed).
3. **✅ Phase 3 — Unified Eligibility Policy & Simplified INI Options (completed in `18f0b26` / `r3337`):**
   - Implemented `CanSectorReinforce(...)` & `GetReinforcingAdjacentSectors(...)` decoupled from `MilitiaSquads.cpp::GenerateDirectionInfos` (**C6**, **M9**), with `REINFORCEMENTS_SCOPE` (0–3 + `ROAD` border check), `REINFORCEMENTS_FROM_SAM`, `REINFORCEMENTS_FROM_TOWN`, and `MILITIA_REINFORCEMENTS_RESPECT_ROAMING_RESTRICTIONS`.
   - Added `Feature/Reinforcements/ReinforcementState.{h,cpp}` + `SAVE_SECTION_REINFORCEMENTS` (no savegame ABI break), deterministic per-battle wave timers, `BeginTeamTurn` Arrival AP% scaling (`REINFORCEMENTS_ARRIVAL_AP_PERCENT`), split multi-group strategic attack deployment from adjacent Turn-0 pulls (`BATTLE_START_ENEMY_REINFORCEMENTS` 0/1/2), wired `ENEMY_RADIO_OPERATOR_REINFORCEMENTS` (0/1/2) into tactical waves & HUD `[N]`, respected pre-battle "No" in Auto-Resolve, and implemented counter-only `MILITIA_REINFORCEMENTS_RETURN_AFTER_BATTLE` (**M1**, **M2**, **M6**). Updated base `Data-1.13\Ja2_Options.INI` and verified with 133/133 ASan `doctest` assertions + 3-config builds.
