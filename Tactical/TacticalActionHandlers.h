#ifndef TACTICAL_ACTION_HANDLERS_H
#define TACTICAL_ACTION_HANDLERS_H

#include "Item Types.h"

class OBJECTTYPE;
class SOLDIERTYPE;

// Shared tactical player command handlers (extracted from Tactical/Turn Based Input.cpp)

void HandleTBSkillsMenu(void);
void HandleTBSectorMenu(void);
void HandleTBOptionsMenu(void);
void HandleTBSelectAllMercs(void);
void HandleTBToggleStealthAll(void);
void HandleTBToggleFireMode(void);
void HandleTBJumpThroughWindow(void);
void HandleTBBreakWindow(void);
void HandleTBStartDrag(void);
void HandleTBStopDrag(void);
void HandleTBClimb(void);
void HandleTBStartCower(void);
void HandleTBStopCower(void);
void HandleTBLook(UINT32 *puiNewEvent);
void HandleTBCycleThroughKnownEnemies(void);
void HandleTBCycleThroughKnownEnemiesBackward(void);
void HandleTBCycleThroughVisibleEnemies(void);
void HandleTBCycleThroughVisibleEnemiesBackward(void);
void HandleTBLocateSoldier(void);
void HandleTBChangeLevel(void);
void HandleTBSwapHands(void);
void HandleTBSwapGunsling(void);
void HandleTBSwapKnife(void);
void HandleTBSwapSidearm(void);
void HandleTBSwapGoggles(void);
void HandleTBToggleFormation(void);
void HandleTBEnterTurnbased(void);
void HandleTBToggleSneak(void);
void HandleTBToggleStealth(void);
void HandleTBReload(void);
void HandleTBReloadAll(void);
void HandleTBShowCover(void);
void HandleTBShowMines(void);
void HandleTBShowLOS(void);
void HandleTBToggleTrapNetworkView(void);
void HandleTBGotoHigherStance(void);
void HandleTBGotoLowerStance(void);
void HandleTBLocateNextMerc(void);
void HandleTBLocatePrevMerc(void);
void HandleTBLevelDown(void);
void HandleTBLevelUp(void);
void HandleTBDropBackpack(void);
void HandleTBPickupBackpack(void);
void HandleTBDropBackpacks(BOOLEAN fAll);
void HandleTBPickUpBackpacks(BOOLEAN fAll);
void HandleTBSoldierRun(void);
void HandleTBSmartSelectNextMerc(void);
void HandleTBSmartSelectPrevMerc(void);
void HandleTBSelectNextUnusedMerc(void);
void HandleTBUnjamGun(void);

// Tactical command availability predicates
BOOLEAN HandleTBCheckSkillsMenu(void);
BOOLEAN HandleTBCheckDropBackpacks(BOOLEAN fAll);
BOOLEAN HandleTBCheckPickUpBackpacks(BOOLEAN fAll);
BOOLEAN HandleTBCheckOptionsMenu(void);
BOOLEAN HandleTBCheckAutoBandage(void);
BOOLEAN HandleTBCheckWaterDrum(void);
BOOLEAN HandleTBCheckBadWater(void);
BOOLEAN HandleTBCheckCanDisguise(void);
BOOLEAN HandleTBCheckCanLoseDisguise(void);
BOOLEAN HandleTBCheckCanTestDisguise(void);
BOOLEAN HandleTBCheckCanCleanGun(BOOLEAN fAPCheck);
BOOLEAN HandleTBCheckCanCleanAllGuns(void);
BOOLEAN HandleTBCheckMilitiaDropGear(void);
BOOLEAN HandleTBCheckMilitiaTakeGear(void);
BOOLEAN HandleTBCheckSwapGoggles(void);
BOOLEAN HandleTBCheckActiveMerc(void);
BOOLEAN HandleTBCheckManageItems(void);
BOOLEAN HandleTBCheckUnjamGun(BOOLEAN fAPCheck);
BOOLEAN HandleTBCheckTransformItem(BOOLEAN fAPCheck);
BOOLEAN HandleTBCheckTransformLaser(BOOLEAN fAPCheck);
BOOLEAN HandleTBCheckTransformStock(BOOLEAN fAPCheck);
BOOLEAN HandleTBCheckTransformScope(BOOLEAN fAPCheck);
BOOLEAN HandleTBCheckTransformFlashlight(BOOLEAN fAPCheck);
BOOLEAN HandleTBCheckDrinkCanteen(BOOLEAN fAPCheck);

// Selected-merc action availability predicates (moved from Tactical/Interface.cpp)
BOOLEAN CheckCanClimb(BOOLEAN fAPCheck);
BOOLEAN CheckCanJumpWindow(BOOLEAN fAPCheck);
BOOLEAN CheckCanBreakWindow(BOOLEAN fAPCheck);
BOOLEAN CheckCanStartDrag(BOOLEAN fAPCheck);
BOOLEAN CheckCanStopDrag(BOOLEAN fAPCheck);
BOOLEAN CheckCanStartCower(BOOLEAN fAPCheck);
BOOLEAN CheckCanStopCower(BOOLEAN fAPCheck);
BOOLEAN CheckCanDropBackpack(BOOLEAN fAPCheck);
BOOLEAN CheckCanPickupBackpack(BOOLEAN fAPCheck);
BOOLEAN CheckCanSwitchFireMode(BOOLEAN fAPCheck);
BOOLEAN CheckCanSwitchScopeMode(BOOLEAN fAPCheck);
BOOLEAN CheckCanReload(BOOLEAN fAPCheck);
BOOLEAN CheckCanUnjam(BOOLEAN fAPCheck);
BOOLEAN CheckCanTransform(BOOLEAN fAPCheck);
BOOLEAN CheckCanSwitchLaser(BOOLEAN fAPCheck);
BOOLEAN CheckCanSwitchFlashlight(BOOLEAN fAPCheck);
BOOLEAN CheckCanSwithScope(BOOLEAN fAPCheck);
BOOLEAN CheckCanSwitchStock(BOOLEAN fAPCheck);
BOOLEAN CheckCanSquadToggleStealth(void);
BOOLEAN CheckCanSquadDropBackpacks(void);
BOOLEAN CheckCanSquadPickupBackpacks(void);

// Unified tactical action panel / skills menu dispatchers (moved from Tactical/Interface Panels.cpp)
void ExecuteTacticalAction(UINT32 action_id);
BOOLEAN TacticalActionAvailable(UINT32 action_id);
BOOLEAN TacticalActionActive(UINT32 action_id);

// Merc selection helpers
UINT8 FindNextSmartSelectMerc(BOOLEAN fAll = FALSE);
UINT8 FindNextUnusedMerc(void);
UINT8 FindNextMercInDirection(UINT8 ubDirection);

// Tactical item, inventory, and transformation command handlers
void HandleTacticalDrinkCanteen(void);
void HandleTacticalReload(void);
void HandleTacticalTakeItem(void);
void HandleTacticalDropItem(UINT8 ubSlot);
void HandleTacticalTakeInvItem(INT32 iType);
void HandleTacticalStoreInvItem(void);
INT32 InvItemType(UINT16 usItem);
void HandleTacticalInventoryMenu(void);
void HandleTacticalMoveItems(void);
void TacticalInventoryMessageBoxCallBack(UINT8 ubExitValue);
void HandleTacticalCoverMenu(void);
void TacticalCoverMessageBoxCallBack(UINT8 ubExitValue);
void HandleTacticalAmmoCrates(UINT8 magType);
void HandleTacticalTransformItem(void);
void HandleTacticalTransformFlashlight(void);
void HandleTacticalTransformLaser(void);
void HandleTacticalTransformStock(void);
void HandleTacticalTransformScope(void);
BOOLEAN FindTransformation(UINT16 usItem, TransformInfoStruct **pTransformation, BOOLEAN fTactical = FALSE);
BOOLEAN FindLaserTransformation(UINT16 usItem, TransformInfoStruct **pTransformation);
BOOLEAN FindStockTransformation(UINT16 usItem, TransformInfoStruct **pTransformation);
BOOLEAN FindFlashlightTransformation(UINT16 usItem, TransformInfoStruct **pTransformation);
BOOLEAN FindScopeTransformation(UINT16 usItem, TransformInfoStruct **pTransformation);
void HandleTacticalUnJam(SOLDIERTYPE *pSoldier, OBJECTTYPE *pObj);

#endif
