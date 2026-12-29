# JA2_AI Engine Landmines & Invariant Map

A living reference of non-obvious legacy invariants, hidden cross-subsystem couplings, savegame ABI hazards, and macro/build-variant traps in `Ja2_AI`. Consult this file during PR reviews and bug hunts, and add newly discovered reusable engine traps using the template at the bottom.

---

## 1. Tile Engine, Tile Types & Overhead Map

### `giNumberOfTileTypes` vs. `NUMBEROFTILETYPES` vs. `giNumberOfTiles`
- **Where:** `TileEngine/TileDat.h`, `TileEngine/TileDat.cpp:981-985`, `TileEngine/WorldDat.cpp:88, 178`, `TileEngine/XML_TileSet.hpp:98`
- **Trap:** `giNumberOfTileTypes` is computed dynamically from `gGameExternalOptions.ubNumPItems` (`151` at default `NUM_P_ITEMS = 3`, max `168` at `20`) and is checked strictly against `BINARYDATA\JA2SET.DAT` and `Ja2Set.dat.xml`. Changing `giNumberOfTileTypes` breaks tileset files; keeping `giNumberOfTileTypes` unchanged while adding enum entries after `P20ITEMS` creates tile types with `uiType >= giNumberOfTileTypes` that many legacy loops silently skip.
- **Check:** Any change touching `TileTypeDefines`, `giNumberOfTileTypes`, or `giNumberOfTiles` must audit **all** loops over `giNumberOfTileTypes` and all 12 `[NUMBEROFTILETYPES]`/`[NUMBEROFTILES]` arrays.

### Overhead Map (`TAB`) Crash When `giNumberOfTiles` Exceeds `gSmTileDB`
- **Where:** `TileEngine/overhead map.cpp:169, 227, 287, 1202-1226, 2237, 2271`
- **Trap:** `InitNewOverheadDB()`, `DeleteOverheadDB()`, `CopyOverheadDBShadetablesFromTileset()`, and `UpdateOverheadTileShade()` all loop `0 .. giNumberOfTileTypes - 1`. Meanwhile `RenderOverheadMap()` checks `if (pNode->usIndex < giNumberOfTiles)` and immediately dereferences `gSmTileDB[pNode->usIndex].vo->pShadeCurrent`. Any tile appended past `giNumberOfTileTypes` with `usIndex < giNumberOfTiles` leaves `gSmTileDB[usIndex].vo == NULL` and causes an **instant NULL-dereference crash** when opening the Overhead Map.
- **Check:** Whenever adding tiles or expanding `giNumberOfTiles`, update `overhead map.cpp` (plus `Tilesets/0/T/` thumbnails or NULL guards in `RenderOverheadMap`).

### `TileEngine/worlddef.cpp` Shade-Table Rebuilds & `JA2EDITOR` Flag
- **Where:** `TileEngine/worlddef.cpp` (`BuildTileShadeTables`, `DestroyTileShadeTables`), `TileEngine/lighting.cpp` (`LightSetColors`, `CreateTilePaletteTables`), `Feature/FortificationTiles/FortificationTiles.cpp`
- **Trap:**
  1. *(Resolved — `.sha` disk cache removed)* Tile shade tables are now generated directly from each loaded surface's active palette; `BuildTileShadeTables()` clears `gbNewTileSurfaceLoaded[i] = FALSE` after building so unchanged surfaces reuse their palettes on subsequent calls. Any extra tile-surface builder (such as `FortificationTiles::BuildShadeTables()`) must also clear `gbNewTileSurfaceLoaded[uiType] = FALSE`.
  2. Under `#ifdef JA2EDITOR`, `BuildTileShadeTables()` and `DestroyTileShadeTables()` also check `|| gfEditorForceShadeTableRebuild`. Any extra loop must include this condition.

### `DeleteAniTile()` on `ANI_ONROOF_LEVEL` Removes by `usTileIndex` and Skips `pStructureData`
- **Where:** `TileEngine/Tile Animation.cpp:389-392`, `TileEngine/worldman.cpp:3111-3185`, `Tactical/Rotting Corpses.cpp:547, 728-738`
- **Trap:** Unlike `ANI_STRUCT_LEVEL` (which calls `RemoveStructFromLevelNode(sGridNo, pLevelNode)` and deletes `pStruct->pStructureData`), `ANI_ONROOF_LEVEL` calls `RemoveOnRoof(sGridNo, usTileIndex)`. It neither deletes `pOnRoof->pStructureData` nor removes the specific `pLevelNode`—if two roof `ANITILE`s share `sGridNo` and `usTileIndex` (e.g., two roof corpses of the same `ubType`), removing the first frees the *other* `ANITILE`'s `pLevelNode`, leaving a dangling `pAniTile->pLevelNode` pointer.
- **Check:** Any code touching roof `ANITILE`s or dereferencing `pAniTile->pLevelNode` must ensure `ANI_ONROOF_LEVEL` removes by `LEVELNODE*` (`RemoveOnRoofFromLevelNode`) and handles structure cleanup explicitly.

### Multi-Tile Corpse `STRUCTURE*` vs. `pLevelNode->pStructureData` & `usStructureID` Collision
- **Where:** `TileEngine/structure.h:22`, `TileEngine/structure.cpp:77, 1144-1261, 1354-1420`, `Tactical/Rotting Corpses.cpp:656, 743-771`
- **Trap:**
  1. Standard human/civilian corpse `.jsd` files (`m_dead1.jsd`, `f_dead.JSD`, `C_dead1.jsd`) are 3-tile structures (`ubNumberOfTiles == 3`). `AddStructureToWorld()` places a `STRUCTURE_CORPSE` node in each covered tile, but stores only `ppStructure[BASE_TILE]` in `pLevelNode->pStructureData`. Comparing a tile's `FindLastStructure(sGridNo, STRUCTURE_CORPSE)` pointer directly against `pOtherAniTile->pLevelNode->pStructureData` misses non-base tiles of neighboring corpses; calling `DeleteStructureFromWorld()` on that non-base pointer resolves `FindBaseStructure()` and frees the neighbor's base `STRUCTURE*`, leaving a dangling `pStructureData` pointer.
  2. `AddStructureToWorld()` assigns corpse structures `usStructureID = TOTAL_SOLDIERS + iCorpseID`, while `INVALID_STRUCTURE_ID` is `TOTAL_SOLDIERS + 100` (`FIRST_AVAILABLE_STRUCTURE_ID = INVALID_STRUCTURE_ID + 2`) and `MAX_ROTTING_CORPSES = 500`. For `iCorpseID >= 100`, corpse structure IDs collide with `INVALID_STRUCTURE_ID` and static map structure IDs.
- **Check:** Always normalize structure ownership comparisons through `FindBaseStructure(pStructure)` (and match `sCubeOffset` for elevation), and do not assume `TOTAL_SOLDIERS + iCorpseID` is unique across all structures when `iCorpseID >= 100`.

---

## 2. Savegame & Map Temp File (`m_*.dat`) Compatibility

### Unchecked `GetTileIndexFromTypeSubIndex()` Causes `0xffff` Render Crash
- **Where:** `TileEngine/SaveLoadMap.cpp:382, 394-396, 433, 454, 473`, `TileEngine/tiledef.cpp:1034-1046`, `TileEngine/worldman.cpp:1121, 1158`, `TileEngine/renderworld.cpp:1451, 1655-1674`
- **Trap:** `GetTileIndexFromTypeSubIndex()` initializes `*pusTileIndex = 0xffff` (`65535`) and returns `FALSE` on invalid tile types. `SaveLoadMap.cpp` ignores the return value and inserts a `LEVELNODE` with `usIndex = 65535` (`!= NO_TILE`). `renderworld.cpp:1451` has no bounds check, indexes zeroed `gTileDatabase[65535]` (`hTileSurface == NULL`), and crashes on `hVObject->pShadeCurrent`.
- **Backward Compatibility Impact:** Any save that writes an unknown `usImageType` as `SLM_STRUCT` into `m_*.dat` will **crash already-released older `Ja2_AI.exe` binaries** on load or sector entry.

### Safe Backward-Compatible `MODIFY_MAP` Slots for New Exe → Old Exe Saves
- **Where:** `TileEngine/SaveLoadMap.h:20, 30`, `TileEngine/SaveLoadMap.cpp:412, 484, 565-567, 1160, 1184`
- **Trap & Trick:**
  - Adding a brand-new `SLM_*` value at the end of the enum hits `default: AssertMsg(0, ...)` (`SaveLoadMap.cpp:566`) in older Debug/Beta exes.
  - `SLM_TOPMOST` (`8`) and `SLM_REMOVE_TOPMOST` (`16`) are completely unused in the codebase and hit explicit silent `break;` cases in every older exe (both Release and Debug). Storing new optional map modifications under those types preserves 100% crash-free backward compatibility with older binaries (and `DamageStructsFromMapTempFile` / `AddDecalToStructsFromMapTempFile` already guard `if (pCurrent == NULL) return;`).

### `GAME_OPTIONS` vs. `GAME_EXTERNAL_OPTIONS`
- **Where:** `GameSettings.h`, `GameSettings.cpp:566, 732`, `SaveLoadGame.cpp:8146, 8474`
- **Rule:**
  - `GAME_OPTIONS` (`gGameOptions`) and `GAME_SETTINGS` (`gGameSettings`) are `memset`'d and serialized directly into savegames (`GENERAL_SAVE_INFO`). **Never** change their layout without savegame version migration.
  - `GAME_EXTERNAL_OPTIONS` (`gGameExternalOptions`) is INI-only (never serialized via `sizeof`/`FileWrite` or `memset`'d) — safe to extend.

### `InitAI()` Inside `LoadSavedGame()` Deletes `Logs\aidebug.txt`
- **Where:** `SaveLoadGame.cpp:5099, 5847`, `TacticalAI/AIMain.cpp:207`
- **Trap:** `LoadSavedGame()` invokes `InitAI()` at line 5847 — *after* loading tactical status, soldiers, and team turns (`LoadTeamTurnsFromTheSavedGameFile` at line 5099). `InitAI()` calls `remove("Logs\\aidebug.txt")` (and other `Logs\AI_*.txt` files), silently erasing any `DebugAI()` diagnostics written by earlier `Load*FromSavedGameFile()` helpers.
- **Check:** Any post-load validation, recovery, or `DebugAI()` logging during savegame load must execute *after* `InitAI()` (near the end of `LoadSavedGame()`).

### `FileSeek()` Under `USE_VFS` Casts `UINT32` to Signed `INT32` and Rethrows Exceptions
- **Where:** `Standard Gaming Platform/FileMan.cpp:1056-1105`, `ext/VFS/src/Core/File/vfs_file.cpp:311-328`
- **Trap:** `FileSeek(HWFILE, UINT32 uiDistance, UINT8 uiHow)` casts `uiDistance` to signed `INT32 iDistance`. For `FILE_SEEK_FROM_CURRENT`, any untrusted/corrupted size `>= 0x80000000` seeks **backwards** (potentially causing an infinite read loop, or failing `SetFilePointerEx` with `ERROR_NEGATIVE_SEEK`, which `VFS_THROW` + `SGP_TRYCATCH_RETHROW` propagates as an uncaught C++ exception instead of returning `FALSE`). Meanwhile, seeking past EOF succeeds on Win32 without error.
- **Check:** Always validate untrusted skip/chunk sizes against `FileGetSize(hFile) - FileGetPos(hFile)` (and a sane upper cap `< 0x80000000`) *before* calling `FileSeek(..., FILE_SEEK_FROM_CURRENT)`.

### `OBJECTTYPE::Load()` Pushes into Global `LBEArray` While `~OBJECTTYPE()` Does Not Clean It Up
- **Where:** `SaveLoadGame.cpp:2799-2805`, `Tactical/Item Types.cpp:23, 186-216, 1838-1841`
- **Trap:** `OBJECTTYPE::Load(HWFILE)` calls `LBEArray.push_back(LBENODE())` for every active LBE item (vests/backpacks), whereas `OBJECTTYPE::~OBJECTTYPE()` only clears `objectStack` and never removes entries from global `LBEArray`. Loading a temporary local `OBJECTTYPE` to parse/skip stream data leaks orphaned `LBENODE`s into `LBEArray` for the remainder of the session (and runs `RemoveProhibitedAttachments()` on half-loaded state).
- **Check:** Never discard a loaded `OBJECTTYPE` by scope exit without calling `DestroyLBE(&obj, x)` for every active LBE stack element (or avoiding `OBJECTTYPE::Load()` when skipping).

---

## 3. Lifecycle & Startup Ordering

### `LoadGameExternalOptions()` Runs More Than Once
- **Where:** `gameloop.cpp:136`, `Init.cpp:1591`, `MainMenuScreen.cpp:381`
- **Trap:** `gameloop.cpp:136` loads INI options before `InitializeWorld()` (`Init.cpp:1591`), so startup order is normally safe. However, `MainMenuScreen.cpp:381` calls `LoadGameExternalOptions()` a second time without re-running `InitializeWorld()`. Any feature that early-returns in `InitializeWorld()` when an INI flag is `FALSE`, or performs non-idempotent counter increments (`giNumberOfTiles += ...`), can desync if the option state changes across reloads.

### `SOLDIERTYPE::bVehicleID` Zero-Initialization Collides with `iHelicopterVehicleId == 0`
- **Where:** `Tactical/Soldier Control.cpp:465-468`, `Tactical/Vehicles.cpp:278`, `Strategic/strategicmap.cpp:2121, 2229`
- **Trap:** `SOLDIERTYPE::initialize()` zeroes the struct (`bVehicleID = 0`) and only sets `iVehicleId = -1` (the passenger's vehicle ID). Meanwhile, `AddVehicleToList()` assigns ID `0` to the first acquired vehicle—normally Skyrider's helicopter (`iHelicopterVehicleId == 0`). Checking `pSoldier->bVehicleID == iHelicopterVehicleId` without guarding `(pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE)` and `iHelicopterVehicleId != -1` evaluates to `TRUE` for **every on-foot soldier** in the game.
- **Check:** For passengers, check `pSoldier->bAssignment == VEHICLE` (and `iHelicopterVehicleId != -1 && pSoldier->iVehicleId == iHelicopterVehicleId`); for the vehicle entity itself, always guard `bVehicleID` with `(pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE) && iHelicopterVehicleId != -1`.

### `EndTurnEvents()` Runs After `ubCurrentTeam = OUR_TEAM` — Mid-Transition Interrupts Strand `gfHiddenInterrupt`
- **Where:** `Tactical/TeamTurns.cpp:517-695` (`EndTurnEvents`, `BeginTeamTurn`, `StartPlayerTeamTurn`), `TileEngine/SmokeEffects.cpp:678`, `Tactical/Rotting Corpses.cpp:3393`, `Tactical/Soldier Ani.cpp:2716`
- **Trap:** When `BeginTeamTurn()` wraps past `LAST_TEAM`, it sets `ubTeam = OUR_TEAM` and `gTacticalStatus.ubCurrentTeam = OUR_TEAM` *before* calling `EndTurnEvents()`, and afterward unconditionally runs `EVENT_BeginMercTurn()` + `StartPlayerTeamTurn()` using the local `ubTeam`. If anything inside `EndTurnEvents()` calls `AllTeamsLookForAll(TRUE)` or triggers a turn-based interrupt (e.g., `DecaySmokeEffects()` or `RaiseZombies()`), `StartInterrupt()` starts an AI hidden interrupt (`gfHiddenInterrupt = TRUE`, `gubOutOfTurnPersons = 1`, `ubCurrentTeam = ENEMY_TEAM`, enemy `SOLDIER_UNDERAICONTROL = 1`), and `StartPlayerTeamTurn()` immediately overwrites `ubCurrentTeam` back to `OUR_TEAM` and unlocks the UI without ending the interrupt. The orphaned `gfHiddenInterrupt = TRUE` then causes every subsequent stance change in `Soldier Ani.cpp:2716` (`if (gfHiddenInterrupt)`) to lock the UI with a 25-second clock.
- **Check:** Any sighting/visibility update triggered during between-turns maintenance (`EndTurnEvents`) must pass `FALSE`/`NO_INTERRUPTS` to `AllTeamsLookForAll()` when `INCOMBAT`, and `EndTurnEvents()` must keep `InterruptsAllowed = FALSE`. Never check `gfHiddenInterrupt` to lock player UI without also checking `gTacticalStatus.ubCurrentTeam != OUR_TEAM`.

### `InitNewGame()` Runs Twice (`gubScreenCount == 0` and `1`) — Unconditional Resets Wipe New-Game State
- **Where:** `Strategic/Game Init.cpp:444-465, 716`, `Feature/SaveSections/`, `Feature/CampaignMod/`, `Feature/ContainerLoot/`
- **Trap:** Starting a new game invokes `InitNewGame(TRUE)` (`gubScreenCount == 0`) before entering the starting Laptop, and then invokes `InitNewGame(FALSE)` (`gubScreenCount == 1`) when exiting the Laptop after hiring initial mercs. Calling `SaveSections::ResetAll()` or resetting feature state unconditionally in `InitNewGame()` silently wipes everything initialized in Pass 1 or during initial merc hiring (e.g., `CampaignMod` save state, `CampaignLog` snapshot, `ContainerLoot` seed).
- **Check:** Guard one-shot campaign resets in `InitNewGame()` with `if (fReset || gubScreenCount == 0)`.

### `TileIsOutOfBounds(0) == FALSE` & `InitHelicopterEntranceByMercs()` Droppoint Ordering
- **Where:** `gamescreen.cpp:1217-1231`, `Tactical/Merc Hiring.cpp:524-565`, `Feature/InitialInventory/InitialInventoryOptimizer.cpp`
- **Trap:** `TileIsOutOfBounds(0)` returns `FALSE` (`0` is tile `(0, 0)`, an unreachable map corner). If `WarpGameTime()` fires `MercArrivesCallback()` before `SetHelicopterDroppoint()` sets `gsGridNoSweetSpot` (or any placement code checks only `!TileIsOutOfBounds(sGridNo)`), items land at unreachable grid `0` with `WORLD_ITEM_REACHABLE` cleared. Moreover, `gGameExternalOptions.iInitialMercArrivalLocation` is INI-only (never serialized in `.sav`), so runtime mutations from Lua reset on save reload unless restored in post-load hooks.
- **Check:** Reject `sGridNo <= 0` (not just `TileIsOutOfBounds(sGridNo)`), keep `SetHelicopterDroppoint()` before `WarpGameTime()`, and restore runtime-mutated `GAME_EXTERNAL_OPTIONS` fields in post-load hooks.

---

## 4. Build Configurations & Legacy File Traps

### Unintended UTF-8 BOMs & Non-UTF-8 Legacy Files
- **Trap:** Many legacy `.cpp`/`.h` files use Windows-1252 / Latin-1 comments without a BOM. Re-saving legacy files with a UTF-8 BOM (`EF BB BF`) creates noisy line-1 diffs and violates `CODING_GUIDELINES.md`.
- **Check:** Verify no legacy file gains a BOM and test compilation in **both** `Debug|Win32` and `MapEditor|Win32` (`#ifdef JA2EDITOR` enables extra code paths in `TileEngine/` and `Editor/`).

### Localization Files (`Utils/_*Text.cpp`) Require UTF-8 BOM Under MSVC Without `/utf-8`
- **Where:** `ja2.props`, `Utils/_RussianText.cpp` (5,092 `L"..."` lines), `Utils/_PolishText.cpp` (1,972), `Utils/_GermanText.cpp` (1,303), `Utils/_Ja25ChineseText.cpp` (336), other `Utils/_*Text.cpp` files (14 total), and `Laptop/email.cpp:4253` (`L". ±"`)
- **Trap:** Project files do not pass `/utf-8` or `/source-charset:utf-8`, so MSVC (`cl.exe`) interprets BOM-less files using the host OS ANSI codepage (`CP_ACP`). Stripping the UTF-8 BOM from any file containing non-ASCII wide string literals (`L"..."`) silently compiles localized in-game UI text into garbled mojibake (or C4819/syntax errors on DBCS locales).
- **Check:** Never enforce a blanket "no UTF-8 BOM" rule across all `.cpp` files; preserve the existing BOM on all `Utils/_*Text.cpp` files and any file containing non-ASCII `L"..."` literals.

---

## 5. Tactical UI & Item Pool Placement

### `UIHandleInteractiveTilesAndItemsOnTerrain()` Corrupts MOVE Mode When Bypassing `fItemsOnlyIfOnIntTiles`
- **Where:** `Tactical/Handle UI.cpp:1645-1675, 4027-4090, 7089-7158, 7204-7211`
- **Trap:** In MOVE mode (`UIHandleMOnTerrain`), `UIHandleInteractiveTilesAndItemsOnTerrain(..., FALSE, TRUE)` only returns `1` when `pIntTile != NULL` (`Handle UI.cpp:7204-7211`). If a change bypasses the `fItemsOnlyIfOnIntTiles && pIntTile == NULL` guard so the item-pool branch runs with `pIntTile == NULL`, `HandleUIMovementCursor(..., MOVEUI_TARGET_ITEMS)` runs and mutates `gfUIOverItemPool = TRUE`, `fOverPool = TRUE`, `gsCurrentActionPoints` (adds pickup APs), and clears `gfPlotNewMovement = FALSE`. The function still returns `0`, so `UIHandleMOnTerrain` falls back to `HandleUIMovementCursor(..., 0)` (which skips replotting because `gfPlotNewMovement == FALSE`, leaves the item tooltip active, and overwrites the cursor back to MOVE).
- **Check:** Never bypass `fItemsOnlyIfOnIntTiles && pIntTile == NULL` without also handling the return value, cursor/hover transition (`UIHandleMOnTerrain:1538`), and `fOverPool`/`gfUIOverItemPool` cleanup.

### `InternalAddItemToPool()` Base-Tile Redirection & `AdjustGridNoForItemPlacement()` 4-Way Adjacency
- **Where:** `Tactical/Handle Items.cpp:3017-3098, 4995-5044`, `Tactical/Overhead.cpp:6018-6046`
- **Trap:**
  1. `InternalAddItemToPool()` redirects any ground item placed on a `STRUCTURE_BLOCKSMOVES` tile to `FindBaseStructure(pStructure)->sGridNo` and sets `STRUCTURE_HASITEMONTOP` on `STRUCTURE_GENERIC`. Spawning object-layer items on a tile that also holds a structure (including a non-base tile of a multi-tile structure) silently moves the item into/onto that structure's base tile.
  2. `AdjustGridNoForItemPlacement()` only searches adjacent tiles (4 cardinal directions via `FindAdjacentGridEx(..., FALSE, FALSE)`, checking `gubWorldMovementCosts`) when `sGridNo` has a `STRUCTURE_BLOCKSMOVES` or a soldier—not for impassable terrain without a blocking structure, and never diagonals.
- **Check:** Any loot/item spawner checking accessibility must match `AdjustGridNoForItemPlacement()` (4-way cardinal adjacency + `gubWorldMovementCosts < TRAVELCOST_BLOCKED` when blocked by a structure, or direct passability when no blocking structure exists) and skip tiles occupied by unrelated structures.

### `pStructureHead != NULL` Includes Roofs (`STRUCTURE_ROOF`), Soldiers, and Corpses
- **Where:** `TileEngine/structure.cpp:2863-2962`, `Tactical/Handle Items.cpp:3021-3024`, `Strategic/strategicmap.cpp:3250, 3276`
- **Trap:** `gpWorldLevelData[gridNo].pStructureHead` stores **all** structures on a grid in one list—including roof tiles (`STRUCTURE_ROOF`, `sCubeOffset == STRUCTURE_ON_ROOF`), soldiers (`STRUCTURE_PERSON`), and corpses (`STRUCTURE_CORPSE`). Guarding ground-level logic with `if (gpWorldLevelData[gridNo].pStructureHead != NULL)` silently rejects every indoor/roofed tile and any tile occupied by an NPC/corpse spawned in `PrepareLoadedSector()`.
- **Check:** When testing for ground-level blocking structures (matching `InternalAddItemToPool`), iterate `FindStructure(gridNo, STRUCTURE_BLOCKSMOVES)` and filter for `sCubeOffset == STRUCTURE_ON_GROUND && !(fFlags & (STRUCTURE_PERSON | STRUCTURE_CORPSE))`.

### `gubWorldMovementCosts[dest][travelDir][level]` Is Destination-Indexed, Not Source-Indexed
- **Where:** `TileEngine/worlddef.cpp:1186-1359`, `Tactical/Overhead.cpp:6022-6045` (`FindAdjacentGridEx`)
- **Trap:** `gubWorldMovementCosts[sSpot][ubDir][bLevel]` stores the cost of **stepping in direction `ubDir` to arrive AT `sSpot`** (coming from `sSpot - DirectionInc(ubDir)`), NOT the cost of leaving `sSpot` in direction `ubDir`. When testing whether a wall/fence blocks movement between `gridNo` and `neighbour = gridNo + DirectionInc(dir)`, checking `gubWorldMovementCosts[neighbour][gOppositeDirection[dir]][0]` inspects the **far edge of `neighbour`** (between `neighbour` and `neighbour + dir`) instead of the edge between `gridNo` and `neighbour`—both letting neighbours across a wall pass and rejecting reachable tiles in narrow 1-tile corridors.
- **Check:** Always index `gubWorldMovementCosts[neighbour][dir][level]` using the travel direction `dir` *from* `gridNo` *to* `neighbour`, matching `FindAdjacentGridEx` (`Overhead.cpp:6032, 6041`).

### `SetCurrentCursorFromDatabase()` Ignores `LoadCursorData()` Failure → Fatal `BltVideoObject(NULL)` Crash
- **Where:** `Standard Gaming Platform/Cursor Control.cpp:131-135, 446, 526`, `Standard Gaming Platform/VObject.cpp:493`, `Utils/Cursors.cpp`
- **Trap:** `SetCurrentCursorFromDatabase()` calls `LoadCursorData(uiCursorIndex)` without checking its boolean return value. When a newly added cursor `.sti` file is missing (e.g., player updated `Ja2_AI.exe` without updating `Data\CURSORS\`), `LoadCursorData()` returns `FALSE` leaving `hVObject == NULL`, and `SetCurrentCursorFromDatabase()` immediately calls `BltVideoObject(MOUSE_BUFFER, NULL, ...)` which throws an uncaught `SGP_THROW_IFFALSE(hSrcVObject != NULL, L"No Source Object")` fatal crash on hover.
- **Check:** Any new cursor `.sti` added to `CursorFileDatabase[]` must be guarded by `FileExists()` (falling back to an existing vanilla cursor) and registered in `MainMenuScreen.cpp` startup asset checks per `CODING_GUIDELINES.md` §8.
- **Retry spam:** Because `LoadCursorData()` returns `FALSE` *before* setting `fLoaded = TRUE`, a missing `.sti` is retried on every `SetCurrentCursorFromDatabase()` call while the cursor is shown (~60x/sec), re-running `CreateImage()`/VFS and spamming `DbgMessage(TOPIC_HIMAGE)` ("Resource file %s does not exist."). Latch the failure with a dedicated `ubFlags` bit (`CURSOR_FILE_LOAD_FAILED = 0x10`) and early-out on the next call.

### `HandleSoldierArrivedAtFinalDestination()` Skips `UnSetUIBusy()` and Stationary Stance When `ubPendingAction != NO_PENDING_ACTION`
- **Where:** `Tactical/Overhead.cpp:1429-1455, 1672-1745`
- **Trap:** When a soldier finishes walking to `sFinalDestination` with `aiData.ubPendingAction != NO_PENDING_ACTION`, `HandleSoldierArrivedAtFinalDestination()` dispatches `HandleSoldierPendingActionAtDest()` and bypasses the `else` branch that calls `UnSetUIBusy(pSoldier->ubID)` and `pSoldier->SoldierGotoStationaryStance()`. Any `MERC_*` pending action that executes synchronously without starting a soldier animation leaves the soldier in `WALKING`/`RUNNING` (`ANIM_MOVING`) so `MoveMerc()` walks past the tile on subsequent frames, and leaves the turn-based UI locked (`SetUIBusy`).
- **Check:** Any synchronous `EVENT_*` handler invoked from `HandleSoldierPendingActionAtDest()` (that does not trigger an animation whose end handler unlocks UI) must explicitly call `SoldierGotoStationaryStance()` and `UnSetUIBusy(this->ubID)`.

### `PlotPath()` Returns `0` for Unreachable Targets → `SetUIBusy()` + `EVENT_InternalGetNewSoldierPath()` Turn-Based UI Deadlock
- **Where:** `Tactical/PATHAI.cpp:2455, 3028`, `Tactical/Soldier Control.cpp:4629-4693`
- **Trap:** `FindAdjacentGridEx()` only checks local adjacency passability, not whether the soldier can actually path to `sActionGridNo`. When `sActionGridNo != pSoldier->sGridNo` is unreachable (closed door, locked room, blocked corridor), `PlotPath()` returns `0` (not `-1`). If a handler adds `PlotPath()` to an action AP cost, passes `EnoughPoints()`, calls `SetUIBusy()`, and ignores the `FALSE` return of `EVENT_InternalGetNewSoldierPath()`, no movement starts and `UnSetUIBusy()` is never called — permanently deadlocking the turn-based UI.
- **Check:** Whenever `pSoldier->sGridNo != sActionGridNo`, verify `iMoveAP > 0` before proceeding, and either call `SetUIBusy()` only after `EVENT_InternalGetNewSoldierPath()` returns `TRUE` or roll back `ubPendingAction` and call `UnSetUIBusy()` on `FALSE`.

### Non-Firing Modular `IC_GUN` Parts (`ubShotsPer4Turns == 0`) Return `-1` from `BaseAPsToShootOrStab()`
- **Where:** `Tactical/Interface Enhanced.cpp:5897-5904` (`DrawWeaponValues`), `Tactical/Points.cpp:1840-1893` (`BaseAPsToShootOrStab`)
- **Trap:** Modpacks such as AFS define modular weapon parts (e.g., upper/lower receivers meant to be merged via `Merges.xml`) with `usItemClass = IC_GUN` and `ubShotsPer4Turns = 0`. `BaseAPsToShootOrStab()` returns `-1` when `rof <= 0`. Checking `if (ubAttackAPs == -1) { DeleteItemDescriptionBox(); return; }` inside `DrawWeaponValues()` closes the description box mid-frame inside `RenderSMPanel()`, causing `HandleRenderInvSlots()` to paint pockets over the box for one frame and blocking right-click inspection/merging.
- **Check:** Never use `ubAttackAPs == -1` to infer that a weapon item was removed/destroyed; check `gpItemDescObject == NULL || !gpItemDescObject->exists()`.

### `ObjectData` Union Aliasing (`objectStatus` vs. `ubShotsLeft`, `owner`, `money`, `lbe`)
- **Where:** `Tactical/Item Types.h:418-520` (`ObjectData` union)
- **Trap:** `ObjectData::objectStatus` (`INT16`) shares an anonymous `union` with `ubShotsLeft` (`IC_AMMO`), `owner.ubOwnerProfile` (`OWNERSHIP`), `gun`, `money`, `misc`, `key`, and `lbe` (`uniqueID` into `LBEArray`), while `dDirtLevel` sits *outside* the union (after `endOfPOD`). Generically comparing or swapping `data.objectStatus` across all inventory classes corrupts magazine round counts (`ubShotsLeft`), ownership profiles, or leaves `dDirtLevel` mismatched on weapons.
- **Check:** Before reading or swapping `data.objectStatus` generically across inventory slots, exclude `IC_AMMO | IC_MONEY | IC_KEY` and `OWNERSHIP`, and keep `dDirtLevel` paired with condition swaps on weapons.

### `vfs::COpenWriteFile(..., true)` Creates 0-Byte Shadow Files and Conflicts with `std::fstream`
- **Where:** `ext/VFS/include/vfs/Core/vfs_file_raii.h:32-61`
- **Trap:** Constructing `vfs::COpenWriteFile(path, true)` merely to resolve `_getRealPath()` for reading or directory enumeration creates 0-byte files inside the writable `Profiles\` layer (shadowing real read-only `Data\` assets) and keeps an OS write handle open while `std::ifstream`/`std::fstream` accesses the same path.
- **Check:** Use `vfs::COpenReadFile` for reads and `getVFS()->begin(L"Dir/*.ext")` for read-only VFS enumeration; when writing via `vfs::COpenWriteFile(path, true, true)`, write directly via `wfile->write(...)` instead of opening a second `std::fstream` handle.

### `RemoveVideoOverlay()` Does Not Restore `guiSAVEBUFFER` Directly
- **Where:** `TileEngine/Render Dirty.cpp:955` (`RemoveVideoOverlay`), `Tactical/Interface.cpp:5166-5355` (`RenderUIMessage`, `InternalBeginUIMessage`, `EndUIMessage`)
- **Trap:** `RemoveVideoOverlay()` leaves `RestoreExternBackgroundRectGivenID()` commented out and relies on `RestoreBackgroundRects()` finding `gBackSaves[uiBack].fFilled == TRUE`. If the background save is skipped or invalidated while replacing/ending `giUIMessageOverlay`, the popup ghosts onto `FRAME_BUFFER` until wiped by cursor/terrain redraws. Additionally, deferred overlay removal during map scrolling can invoke `RenderUIMessage()` after `EndUIMessage()` has already destroyed `iUIMessageBox` (`-1`).
- **Check:** Tactical video overlays (`giUIMessageOverlay`) should explicitly call `RestoreExternBackgroundRect(...)` on `GAME_SCREEN` before replacing/removing the overlay, and blitter callbacks must guard `iUIMessageBox == -1`.

### In-Game Text Special Symbols & `DoMessageBox()` / `LineWrap()` Newline Trap
- **Where:** `Standard Gaming Platform/Font.cpp:716-742, 1403` (`GetIndex`, `CreateEnglishTransTable`), `Utils/WordWrap.cpp:196, 338-381, 1597-1651` (`LineWrap`, `IanWrappedStringHeight`), `Utils/MercTextBox.cpp:403, 571` (`PrepareMercPopupBox`), `Standard Gaming Platform/mousesystem.cpp:1431`
- **Trap:**
  1. `GetIndex()` searches a fixed 255-entry bitmap font translation table and returns glyph index `0` (`'A'`) for **any** unrecognized character — including control characters (`\n`, `\r`, `\t`) and Unicode typography (`—`, `–`, `•`, `…`, curly quotes, arrows).
  2. Control-code support depends on the specific renderer: `FastHelp` hover tooltips split on `L"\n"` (`mousesystem.cpp:1431`), whereas `DoMessageBox()` → `PrepareMercPopupBox()` → `DisplayWrappedString()` / `LineWrap()` and `ScreenMsg()` do not treat `\n` as a newline, rendering literal `A`s glued between words.
  3. Replacing `\n` with JA2's `NEWLINE_CHAR` / `TEXT_CODE_NEWLINE` (`177`, `L'\xB1'`) is also broken in `PrepareMercPopupBox()`: height calculation (`IanWrappedStringHeight`) only recognizes `177` as a space-delimited word (`" \xB1 "`), while rendering (`LineWrap:338-381`) stops at the first `NEWLINE_CHAR` and drops the rest of the string whenever the remaining tail fits in one line width.
- **Check:** Whenever adding control codes or special symbols to any in-game string, verify that both the target renderer and the font translation table recognize them. Use plain ASCII punctuation (plus supported localized glyphs) and single auto-wrapped paragraphs in `DoMessageBox()` / `ScreenMsg()`, reserving `\n` strictly for `FastHelp` tooltips.

### `InitInventoryVehicle()` Leaves `gSMInvCamoRegion` Active on MapScreen Vehicle Switching
- **Where:** `Tactical/Interface Items.cpp:1181-1196` (`InitInventoryVehicle`), `Strategic/mapscreen.cpp:8217-8225, 8285-8295`, `Tactical/Interface Utils.cpp:696-706`
- **Trap:** `CreateDestroyMapInvButton()` skips `InitInvSlotInterface()` only when the inventory panel is *initially* opened on a vehicle. Switching `bSelectedInfoChar` from a human merc to a vehicle while `fShowInventoryFlag == TRUE` invokes `InitInventoryVehicle()`, which recreates `gSMInvRegion[]` but leaves `gSMInvCamoRegion` active over the empty body-silhouette area. Because healthy vehicles satisfy `stats.bLife >= CONSCIOUSNESS` and carry a valid `ubProfile` (`PROF_HUMMER`, `PROF_ICECREAM`, `PROF_HELICOPTER`), an unguarded `MAPInvClickCamoCallback` lets `ApplyCammo()` paint camo onto a vehicle and lets `InitSoldierFace()` allocate an unused `FACETYPE` slot in `gFacesData[]` (vehicles render via `giCarPortraits[]`).
- **Check:** Any MapScreen body/camo callback must explicitly reject `(pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE)`, `AM_A_ROBOT(pSoldier)`, and `AM_AN_EPC(pSoldier)`, or `InitInventoryVehicle()` / `InitInventorySoldier()` must disable/enable `gSMInvCamoRegion` symmetrically.

---

## 6. Strategic Movement, Enemy Groups & Event Queue

### `HandleNonCombatGroupArrival()` Skips `pGroup->uiFlags = 0` on Reassigned Enemy Groups
- **Where:** `Strategic/Strategic Movement.cpp:2163-2166, 2224`, `Strategic/Strategic AI.cpp:2310-2316, 2368-2370, 6179-6315`
- **Trap:** `HandleNonCombatGroupArrival()` returns immediately when `StrategicAILookForAdjacentGroups()` returns `TRUE` (assuming the enemy group was deleted), skipping `pGroup->uiFlags = 0;` at line 2224. However, for a `ONE_WAY` enemy group arriving at an empty destination, `EvaluateGroupSituation()` calls `ReassignAIGroup()` and returns `TRUE` even when the group survives and is routed elsewhere—and neither `ReassignAIGroup()` nor `MoveSAIGroupToSector()` clears `pGroup->uiFlags`. Temporary flags such as `GROUPFLAG_RAID_GROUP` or `GROUPFLAG_HIGH_POTENTIAL_FOR_AMBUSH` therefore leak onto the group's next hop.
- **Check:** Any code relying on one-shot `GROUPFLAG_*` flags on `ONE_WAY` enemy groups must clear them on reassignment (`ReassignAIGroup` / `EvaluateGroupSituation`) or before returning from `HandleNonCombatGroupArrival()`.

### `CreateNewEnemyGroupDepartingFromSector()` Defaults & `AddWaypointToGroup()` Auto-Initiation
- **Where:** `Strategic/Strategic Movement.cpp:633-641, 731, 2678`, `Strategic/Game Events.cpp:614-648`, `Strategic/AI Viewer.cpp:1570-1580`
- **Trap:** `CreateNewEnemyGroupDepartingFromSector()` defaults `ubMoveType = CIRCULAR` and `ubIntention = NO_INTENTIONS` (0). Adding the first waypoint via `AddWaypointToGroup()` immediately calls `InitiateGroupMovementToNextSector()` and posts `EVENT_GROUP_ARRIVAL`; calling `InitiateGroupMovementToNextSector()` again (or calling `AddWaypointToGroup()` on a group with `fBetweenSectors == TRUE` without resetting movement first) posts duplicate `EVENT_GROUP_ARRIVAL` nodes that a single `DeleteStrategicEvent()` will not fully remove. Leaving `ubMoveType == CIRCULAR` on a 1-waypoint group asserts in `InitiateGroupMovementToNextSector:2548` on non-combat arrival; leaving `ubIntention == NO_INTENTIONS` asserts in `AI Viewer.cpp:1579`.
- **Check:** Always set `ubMoveType = ONE_WAY` and a valid `ubIntention` (e.g. `ASSAULT` / `PURSUIT`), reset active movement (`SetEnemyGroupSector`) before replacing waypoints on moving groups, check `AddWaypointToGroup()`'s boolean return value, and never call `InitiateGroupMovementToNextSector()` after `AddWaypointToGroup()`.

### `DeployGroupToSector()` Is an Empty Stub — `ONE_WAY` Enemy Groups Arriving While `!gfQueenAIAwake` Become Floating Groups
- **Where:** `Strategic/Strategic Movement.cpp:1273-1282, 1330-1335`, `Strategic/Strategic AI.cpp:804-818, 2331-2360`
- **Trap:** When a `ONE_WAY` enemy group reaches an empty final destination while `gfQueenAIAwake == FALSE` (or under `#ifdef JA2UB`), if `StrategicAILookForAdjacentGroups()` returns `FALSE` without removing or reassigning it, `CalculateNextMoveIntention()` calls `DeployGroupToSector()`—which is a no-op stub for enemy groups. The group remains in `gpGroupList` indefinitely with `ubNextX = 0, ubNextY = 0`, `fBetweenSectors = FALSE`, and non-null `pWaypoints`, triggering `"Strategic AI: Internal error (floating group)"` in `ValidateGroup()` on save/load.
- **Check:** Any `ONE_WAY` enemy group allowed to spawn while `!gfQueenAIAwake` must be explicitly removed or redirected on non-combat arrival (e.g. `RemovePGroup(pGroup); return TRUE;` for `GROUPFLAG_RAID_GROUP`) rather than falling through to `DeployGroupToSector()`.

### `BuildStashForSelectedSector()` + `SaveSeenAndUnseenItems()` Truncate Multi-Page Sectors & Leak `LBEArray`
- **Where:** `Strategic/Map Screen Interface Map Inventory.cpp:123, 1042, 2158-2263, 3600`, `SaveLoadGame.cpp:2748-2753`
- **Trap:** In the compiled `#else` branch (`INVFIX_Moa` is undefined), `BuildStashForSelectedSector()` does **not** update `iLastInventoryPoolPage`, divides by `MAP_INVENTORY_POOL_SLOT_COUNT` (which is `0` until MapScreen's `LoadInventoryPoolGraphic()` runs), filters `pInventoryPoolList` through the player's UI class filter `guiMapInventoryFilter`, and (for unloaded sectors) loads `Maps\Temp\i_*.dat` via `OBJECTTYPE::Load()`, pushing duplicate `LBENODE`s into global `LBEArray` that `~OBJECTTYPE()` never frees. Calling `SaveSeenAndUnseenItems()` afterward truncates at `MAP_INVENTORY_POOL_SLOT_COUNT * (iLastInventoryPoolPage + 1)` — silently and permanently deleting every visible sector item past page 0 (170 stacks at ≥1024×768, 77 at 800×600) whenever `iLastInventoryPoolPage` was stale or `0`.
- **Check:** Never call `BuildStashForSelectedSector()` / `SaveSeenAndUnseenItems()` from non-panel features without initializing `MAP_INVENTORY_POOL_SLOT_COUNT`, synchronizing `iLastInventoryPoolPage`, accounting for `guiMapInventoryFilter`, and cleaning up temporary `LBEArray` nodes (or bypassing the UI pool completely).

### `ParseKeyString()` / `gKeyTable` Uses `"CONTROL"` / `"MENU"` (Not `"CTRL"` / `"ALT"`) and `IsKeyPressed()` Polls Globally
- **Where:** `Utils/KeyMap.cpp:20-21, 234-270`
- **Trap:** `gKeyTable` only maps `"CONTROL"` (`VK_CONTROL`) and `"MENU"` (`VK_MENU`) — `"CTRL"` and `"ALT"` are **not** in the table, so `StringToEnum()` returns `0` and `ParseKeyString("CTRL|R")` silently drops the modifier and binds bare `'R'` (`0x52`). Furthermore, `ParseKeyString()` writes `ptr[idx++]` without an `idx < 4` check, and `IsKeyPressed()` checks `0 != GetAsyncKeyState(...)` (matching bit `0x0001` and polling OS-wide even when the JA2 window is unfocused/Alt-Tabbed).
- **Check:** Do not pass `"CTRL"` or `"ALT"` to `ParseKeyString()` unless aliases are added to `gKeyTable`, and handle strategic/tactical hotkeys via `DequeueEvent()` with modal/screen guards instead of raw `IsKeyPressed()` polling.

### `KeyChange()` Compares `gfCtrlState == TRUE` / `gfAltState == TRUE` (`0x04 != 1`, `0x02 != 1`) — `Ctrl+<key>` Queues Plain Lowercase Letters
- **Where:** `Standard Gaming Platform/input.cpp:934-977`, `Strategic/mapscreen.cpp:6842-6857`
- **Trap:** `gfCtrlState` holds `CTRL_DOWN` (`0x04`) and `gfAltState` holds `ALT_DOWN` (`0x02`), neither of which equals `TRUE` (`1`). Therefore `KeyChange()` always falls through to the unshifted `gsKeyTranslationTable[ubKey]`, queuing e.g. `KEY_DOWN, 'r'` when `Ctrl+R` is pressed. Any hotkey polled via `IsKeyPressed()` *before* `DequeueEvent()` without consuming the event will also trigger unguarded `case '<letter>':` handlers (e.g., `case 'r':` calls `ToggleMobileFilter()` because it does not check `!fCtrl`).
- **Check:** Dispatch new MapScreen/Tactical hotkeys inside `DequeueEvent()` (or explicitly guard colliding `case` branches with `!fCtrl && !fAlt` and check `!gfCurrentStringInputState`).

### `SECTOR(0, 0) == -17` Out-of-Bounds `SectorInfo[]` Indexing
- **Where:** `Strategic/Strategic AI.cpp:1533-1571`, `Strategic/StrategicMap.h` (`SECTOR`)
- **Trap:** `SECTOR(x, y)` expands to `(x - 1) + 16 * (y - 1)`. When `Mod_Settings.ini` disables a sector coordinate with `(0, 0)` (e.g., `WEAPON_CACHE_1..5 = 0, 0`), `SECTOR(0, 0)` evaluates to `-17`, indexing before `SectorInfo[0]`.
- **Check:** Always validate `x >= 1 && x <= 16 && y >= 1 && y <= 16` before indexing `SectorInfo[SECTOR(x, y)]` with INI-sourced coordinates.

---

## 7. Profiles, XML Loaders & Speech / Localization

### `LoadMercProfiles()` Checks `DialogueDataFileExistsForProfile()` Before `OverwriteMercProfileWithXMLData()`
- **Where:** `Tactical/Soldier Profile.cpp:886, 948, 2606`
- **Trap:** In `LoadMercProfiles()`, `DialogueDataFileExistsForProfile()` (which decides `bMercStatus = 0` vs `MERC_HAS_NO_TEXT_FILE`) executes at line 886—62 lines **before** `OverwriteMercProfileWithXMLData(uiLoop)` at line 948. Any XML-driven profile property that affects dialogue/voice lookup (such as a custom voice index) is still uninitialized (`0`) at line 886, causing profiles that depend on XML voice remapping to be marked unhireable. Furthermore, `DialogueDataFileExistsForProfile(ubCharacterNum, ...)` already routes through `GetDialogueDataFilename(ubCharacterNum, ...)`, so passing a voice index instead of `uiLoop` causes double-indirection and `UINT8` truncation.
- **Check:** Always pass `(UINT8)uiLoop` to `DialogueDataFileExistsForProfile()`, and move or re-run the dialogue-existence check **after** `OverwriteMercProfileWithXMLData(uiLoop)` whenever XML profile fields affect dialogue filenames.

### `QuoteExp[ubProfile].BattleSoundSearchDone` Is Never Cleared Across Games, Saves, or IMP Replacements
- **Where:** `Tactical/qarray.h:25`, `Tactical/QARRAY.cpp:8`, `Tactical/Soldier Control.cpp:10908-10934`
- **Trap:** `QuoteExp[]` is a process-wide global array keyed by `ubProfile` that caches discovered `BATTLESNDS\` variant counts (`BattleSoundSearchDone[]` / `numBattleSounds[]`) and is never reset on new game, savegame load, or IMP creation/replacement. Whenever a profile slot can change its voice set (e.g., decoupled IMP voices), stale counts from the previous voiceset either skip extra variants or pick missing indices and fall back to generic `m_`/`f_` sounds.
- **Check:** Any feature that decouples a profile's voice set from `ubProfile` must either key the battle-sound count cache by `usVoiceSet` or clear `QuoteExp[ubProfile].BattleSoundSearchDone` and `numBattleSounds` whenever a profile is loaded or its voice changes.

---

## 8. Melee, Boxing & Hourly Quest Lua/C++ Split

### Reaction Punches Intentionally Allow Negative AP (`bActionPoints > 0` Without `>= MinAPsToAttack`)
- **Where:** `Tactical/Overhead.cpp` (`GetNextMercToProcess` / adjacent boxer reaction hook), `Tactical/HandToHand.cpp` (`CheckForBoxerAction`), `Tactical/Handle Items.cpp` (`HandleItem` `IC_PUNCH` branch)
- **Trap:** `HandleItem()` deliberately skips `EnoughPoints()` for `IC_PUNCH`, allowing boxers and melee fighters to execute reaction punches into negative AP as long as they have `bActionPoints > 0`. Tightening `bActionPoints > 0` to `>= MinAPsToAttack(...)` breaks intentional reaction-punch behavior.
- **Check:** Do not "fix" `bActionPoints > 0` checks in melee/boxing reaction-punch code by requiring `MinAPsToAttack`; only verify `bActionPoints > 0` and valid target/stance/status guards.

### `fHourlyQuestLuaOnly` Short-Circuits C++ `HourlyQuestUpdate()`
- **Where:** `Strategic/Hourly Update.cpp` (`HourlyQuestUpdate`), `GameDirectory/Data/Scripts/HourlyUpdate.lua`
- **Trap:** When `gGameExternalOptions.fHourlyQuestLuaOnly` is enabled (default in `1.13` and modpacks), `HourlyQuestUpdate()` invokes Lua `HandleHourlyQuestUpdate()` and immediately `return`s, bypassing the C++ quest/boxing block below it. Placing a fix only in the lower C++ block leaves it inactive under Lua mode, while moving the call into shared `HourlyUpdate.lua` risks breaking older `.exe` builds.
- **Check:** Place engine-level hourly invariants that must always run (regardless of `fHourlyQuestLuaOnly`) *above* the `if (gGameExternalOptions.fHourlyQuestLuaOnly)` early return so both C++ and Lua modes stay consistent and shared `HourlyUpdate.lua` remains backward-compatible.

### `MODDER_LUA_DATA_MAX == 1000` & Lua C-Binding `return 1` Without `lua_push*`
- **Where:** `Strategic/LuaInitNPCs.cpp:916, 12830-13170`
- **Trap:** `gubModderLuaData[MODDER_LUA_DATA_MAX]` has size `1000` (valid indices `0..999`) and is **not serialized** in savegames (it is reset on new game and save load). In any Lua C binding, returning `1` without pushing a value on an error/short-arg branch leaks the caller's last input argument from the Lua stack back as the return value *(fixed for `l_GetModderLUAFact` and 6 other bindings in `cd4255c`)*.
- **Check:** Every Lua C binding returning `1` must push a defined value (`0`/`nil`/`false`) on **every** branch, including invalid-arg and out-of-range paths; never rely on `gubModderLuaData` for state that must survive save/load (use game facts or `SaveSections`).

### `LuaFunction::Call(int num_ret)` Argument Meaning & Unchecked `SGP_THROW_IFFALSE(_LS.EvalFile(...))`
- **Where:** `lua/lua_function.h:53-73`, `lua/lua_state.cpp:43-59`, `Strategic/LuaInitNPCs.cpp:2497-2550`
- **Trap:**
  1. `LuaFunction::Call(int num_ret)` passes `num_ret` as the **expected return value count** to `lua_pcall(_L, _counter, num_ret, 0)`, not the argument count (`_counter` is incremented automatically by `.Param<T>()`). Passing the argument count pushes `N` stray `nil` values onto the Lua stack.
  2. `LuaState::EvalFile()` returns `false` on missing files or script syntax errors; wrapping it in `SGP_THROW_IFFALSE` without a prior `FileExists()` check fatally crashes installs or mods that omit optional scripts (violating `CODING_GUIDELINES.md` §8).
- **Check:** Always pass `Call(0)` for void Lua hooks (or the exact number of return values consumed), guard optional scripts with `FileExists()`, and log + return cleanly on `EvalFile() == false` instead of throwing.

---

## 9. Tactical AI & Pathfinding

### `SightCoverAtSpot()`, `AnyCoverAtSpot()`, `InGas()`, and `PathCoverAtSpot()` Hardcode `pSoldier->pathing.bLevel`
- **Where:** `TacticalAI/AICoverTerrain.cpp:122-129, 448-464, 563-594, 610-654, 783-812`
- **Trap:** `SightCoverAtSpot()`, `AnyCoverAtSpot()`, and `InGas()` take no `bLevel` parameter and always inspect `pSoldier->pathing.bLevel` (and key `gCoverCache` by `pSoldier->pathing.bLevel`). Even `PathCoverAtSpot(pSoldier, sSpot, bLevel)` forwards `pSoldier->pathing.bLevel` to `AnyCoverFromSpot()`. Calling them while evaluating cross-level candidates (e.g., ground soldier evaluating roof tiles or roof soldier evaluating ground tiles) silently tests cover/gas on the wrong elevation.
- **Check:** For cross-level candidate checks, use `InGasSpot(pSoldier, sGridNo, bLevel)` and pass an explicit `bLevel` (or overload/parameterize cover helpers) instead of calling `SightCoverAtSpot()`/`AnyCoverAtSpot()`/`InGas()` when `bLevel != pSoldier->pathing.bLevel`.

### `MAPELEMENT_REACHABLE` Is Only Cleared Inside `[-iSearchRange..+iSearchRange]`
- **Where:** `TacticalAI/FindLocations.cpp:1249-1260, 3664-3715`, `Tactical/PATHAI.cpp` (`COPYREACHABLE`)
- **Trap:** `BuildPathReachableGrid()` and `FindBestNearbyCover()` clear `gpWorldLevelData[sGridNo].usFlags &= ~MAPELEMENT_REACHABLE` only inside the local `[-sMaxUp..sMaxDown] x [-sMaxLeft..sMaxRight]` box around `pSoldier->sGridNo`, leaving `MAPELEMENT_REACHABLE` bits set everywhere outside that box from earlier soldiers/calls (e.g., a larger `TACTICAL_RANGE` sweep). Any loop that iterates wider than `iSearchRange` (or uses uninitialized/mismatched bounds) treats stale bits from other soldiers as reachable tiles.
- **Check:** Always iterate over the exact same `[-sMaxUp..sMaxDown] x [-sMaxLeft..sMaxRight]` box that was cleared and passed to `BuildPathReachableGrid()` / `FindBestPath(..., COPYREACHABLE)`, and never read `MAPELEMENT_REACHABLE` beyond `iSearchRange`.

---

## Entry Template (For Newly Discovered Traps)

```markdown
### <Short Descriptive Title>
- **Where:** `Path/To/File.cpp:line` (and affected callers)
- **Trap:** Exact mechanism of the hidden coupling, side effect, or ABI hazard.
- **Check:** Concrete verification rule for future PR reviews and bug hunts.
```
