#ifndef __CAMPAIGN_MOD_H
#define __CAMPAIGN_MOD_H

#include "Feature/CampaignMod/CampaignModTypes.h"

class SOLDIERTYPE;
struct GROUP;
struct STRATEGICEVENT;
struct lua_State;

namespace CampaignMod
{
	class ICampaignMod;

	// Mod selection & inspection
	void DetectActiveMod(SelectionMode eRequestedMode);
	ModId GetActiveModId() noexcept;
	const char* GetActiveModName() noexcept;
	BOOLEAN IsVanilla() noexcept;

	// Test helper: override active mod (pass NULL to restore VanillaCampaignMod).
	void SetActiveModForTesting(ICampaignMod* pMod) noexcept;

	// SaveSections TLV handlers (forward- and backward-compatible, no SAVE_GAME_VERSION bump)
	BOOLEAN WriteSaveSection(HWFILE hFile);
	BOOLEAN ReadSaveSection(HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize);
	void ResetSaveSection();

	// Lifecycle
	void OnApplyExternalOptions();
	void OnInitGameplayData();
	void OnNewCampaignInit();
	void OnInitStrategicLayer();
	void OnNewGameInit();
	void OnPostLoadSaveGame();
	void OnResetState();

	// Vanilla Arulco rule queries
	BOOLEAN AllowVanillaArulcoQuestsAndTriggers() noexcept;
	BOOLEAN AllowVanillaMeanwhiles() noexcept;
	BOOLEAN AllowVanillaLoyaltyEvents() noexcept;
	BOOLEAN AllowVanillaQueenEndgame() noexcept;
	BOOLEAN AllowVanillaWardenAI() noexcept;
	BOOLEAN AllowVanillaMadlabQuest() noexcept;
	BOOLEAN AllowVanillaMercIntroEmail() noexcept;
	BOOLEAN AllowVanillaMedunaFlorist() noexcept;
	BOOLEAN AllowAutoConvertCivsToMiners() noexcept;
	BOOLEAN AllowVanillaNpcDeathEffects(UINT8 ubProfileID) noexcept;
	BOOLEAN ShouldAllowMilitiaControlMenu(INT16 sSectorX, INT16 sSectorY) noexcept;
	BOOLEAN IsProtectedArrivalItem(UINT16 usItem) noexcept;
	BOOLEAN AllowLaptopButton(UINT8 ubButtonIndex) noexcept;
	BOOLEAN AllowAimLink(UINT8 ubLinkIndex) noexcept;
	BOOLEAN AllowAutoResolve() noexcept;
	BOOLEAN AllowMapBorderButton(UINT8 ubBorderBtn) noexcept;
	BOOLEAN OnPlayerGroupEnteringSector(GROUP* pGroup);

	// Fact ID remapping
	UINT16 GetFactId(FactSlot eSlot) noexcept;

	// Enum-colliding dispatchers (return TRUE if handled by active mod)
	BOOLEAN HandleCheckFact(UINT16 usFact, UINT8 ubProfileID);
	BOOLEAN HandleNpcAction(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum);
	BOOLEAN HandleStartDialogueMessageBox(UINT8 ubProfileID, UINT16 usMessageBoxType, DialogueMsgBoxCallback pfnCallback);
	BOOLEAN HandleDialogueMessageBoxCallback(UINT16 usMessageBoxType, UINT8 ubExitValue);
	BOOLEAN HandleStrategicEvent(STRATEGICEVENT* pEvent);
	BOOLEAN GetCustomHistoryText(UINT8 ubCode, UINT8 ubSecondCode, INT16 sSectorX, INT16 sSectorY, STR16 pBuf, UINT32 uiBufChars);
	BOOLEAN ResolveCivQuoteFile(UINT16 ubCivQuoteID, CHAR8* szFileName, UINT32 uiBufSize);
	BOOLEAN HandleRefusedSlotItem(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem);
	BOOLEAN HandleCustomItemUse(SOLDIERTYPE* pSoldier, INT32 sGridNo, INT8 bLevel, UINT16 usHandItem);
	BOOLEAN HandleExplosionAtGridNo(INT32 sGridNo, UINT32 uiDist);
	BOOLEAN ResolveAltMapSuffix(INT16 sMapX, INT16 sMapY, INT8 bSectorZ, CHAR8* szExtension, UINT32 uiBufSize);
	BOOLEAN CanRehireFiredRpc(UINT8 ubProfileID) noexcept;

	// Event & lifecycle notifications
	void RegisterLuaBindings(lua_State* L);
	void PushLuaGlobals(lua_State* L);
	void OnProfilesLoaded();
	void OnTilesetsLoaded();
	void OnHourlyUpdate();
	void OnEarlyMorningUpdate();
	void OnSectorEntered(INT16 sMapX, INT16 sMapY, INT8 bSectorZ);
	void OnSoldierDeath(SOLDIERTYPE* pSoldier);
	void OnSoldierSeen(SOLDIERTYPE* pObserver, SOLDIERTYPE* pSeen);
	void OnCivilianGroupAttacked(SOLDIERTYPE* pAttacker, SOLDIERTYPE* pAttacked);
	BOOLEAN ResolveHostileCivSide(SOLDIERTYPE* pSoldier, INT8* pbNewSide, BOOLEAN* pfConvertToEnemyTeam);
	BOOLEAN FormatNpcQuoteText(UINT8 ubCharacterNum, const CHAR16* szSrcQuote, CHAR16* szOutQuote, UINT32 uiOutChars);
	void OnDoorTouched(SOLDIERTYPE* pSoldier);
	void OnMercFired(SOLDIERTYPE* pSoldier);

	// Physical Laptop / email / first-merc hiring hooks
	BOOLEAN IsLaptopAccessible() noexcept;
	BOOLEAN CanReceiveNewEmail() noexcept;
	BOOLEAN AllowVanillaEnricoEmails() noexcept;
	BOOLEAN OnFirstMercHired(SOLDIERTYPE* pSoldier);

	// Profile, variant asset, severed-head, and NPC quote override hooks
	BOOLEAN ResolveSeveredHeadItem(UINT8 ubProfileID, UINT16* pusHeadItem) noexcept;
	ProfileVariant GetProfileVariant(UINT8 ubProfileID) noexcept;
	BOOLEAN FormatVariantAssetPath(const CHAR8* szBasePath, const CHAR8* szSuffix, const CHAR8* szOptionalExtension, CHAR8* szOutPath, UINT32 uiOutSize) noexcept;
	BOOLEAN ApplyProfileVariantToPath(UINT8 ubProfileID, CHAR8* szFileName, UINT32 uiBufSize, const CHAR8* szOptionalExtension = NULL);
	BOOLEAN ResolveProfileVariantSpeechFile(UINT8 ubProfileID, UINT16 usQuoteNum, BOOLEAN fIsNpcDialogue, BOOLEAN fPreferRussianPrefix, CHAR8* szFileName, UINT32 uiBufSize);
	void OnBeforeNpcQuoteCheck(UINT8 ubNPC);
	void ApplyNpcRecordOverride(UINT8 ubNPC, UINT8 ubRecord, void* pQuoteInfo);

	// Strategic travel restrictions and custom creature lair initialization
	BOOLEAN CanTravelToSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fByHeli, CHAR16* szDenyMsg, UINT32 uiBufChars);
	BOOLEAN CanPlotPathFromSector(INT16 sFromX, INT16 sFromY);
	BOOLEAN GetCustomCreatureLairSector(UINT8* pubSector, UINT8* pubSectorZ, INT32* piLairID) noexcept;

	// Multi-mod item compatibility hooks
	BOOLEAN ResolveCustomItemImagePath(UINT8 ubGraphicType, ItemImageKind eKind, UINT16 usGraphicNum, CHAR8* szOutPath, UINT32 uiBufSize);
	UINT16 ResolveMapItemId(UINT16 usItem) noexcept;
	BOOLEAN MatchesNpcRequiredItem(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem) noexcept;
}

#endif
