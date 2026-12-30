#ifndef __I_CAMPAIGN_MOD_H
#define __I_CAMPAIGN_MOD_H

#include "Feature/CampaignMod/CampaignModTypes.h"

class SOLDIERTYPE;
struct GROUP;
struct STRATEGICEVENT;
struct lua_State;

namespace CampaignMod
{
	// Polymorphic interface for total-conversion / campaign mods.
	// Default implementations preserve standard 1.13 Arulco behavior verbatim.
	class ICampaignMod
	{
	public:
		virtual ~ICampaignMod() {}

		// Identity & lifecycle
		virtual ModId GetModId() const noexcept = 0;
		virtual const char* GetModName() const noexcept = 0;
		virtual void OnApplyExternalOptions() {}
		virtual void OnInitGameplayData() {}
		virtual void OnNewCampaignInit() {}
		virtual void OnInitStrategicLayer() {}
		virtual void OnNewGameInit() {}
		virtual void OnPostLoadSaveGame() {}
		virtual void OnResetState() {}

		// SaveSections persistence (0 bytes written if HasSaveData() == FALSE)
		virtual BOOLEAN HasSaveData() const noexcept { return FALSE; }
		virtual UINT32 GetSaveFormatVersion() const noexcept { return 1u; }
		virtual BOOLEAN SaveState(HWFILE hFile) const
		{
			(void)hFile;
			return TRUE;
		}
		virtual BOOLEAN LoadState(HWFILE hFile, UINT32 uiVersion, UINT32 uiPayloadSize)
		{
			(void)hFile;
			(void)uiVersion;
			(void)uiPayloadSize;
			return TRUE;
		}

		// Vanilla Arulco rule queries (TRUE = preserve standard 1.13 behavior)
		virtual BOOLEAN AllowVanillaArulcoQuestsAndTriggers() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaMeanwhiles() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaLoyaltyEvents() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaQueenEndgame() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaWardenAI() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaMadlabQuest() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaMercIntroEmail() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaMedunaFlorist() const noexcept { return TRUE; }
		virtual BOOLEAN AllowAutoConvertCivsToMiners() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaNpcDeathEffects(UINT8 ubProfileID) const noexcept
		{
			(void)ubProfileID;
			return TRUE;
		}
		virtual BOOLEAN ShouldAllowMilitiaControlMenu(INT16 sSectorX, INT16 sSectorY) const noexcept
		{
			(void)sSectorX;
			(void)sSectorY;
			return TRUE;
		}
		virtual BOOLEAN IsProtectedArrivalItem(UINT16 usItem) const noexcept
		{
			(void)usItem;
			return FALSE;
		}
		virtual BOOLEAN AllowLaptopButton(UINT8 ubButtonIndex) const noexcept
		{
			(void)ubButtonIndex;
			return TRUE;
		}
		virtual BOOLEAN AllowAimLink(UINT8 ubLinkIndex) const noexcept
		{
			(void)ubLinkIndex;
			return TRUE;
		}
		virtual BOOLEAN AllowAutoResolve() const noexcept { return TRUE; }
		virtual BOOLEAN AllowMapBorderButton(UINT8 ubBorderBtn) const noexcept
		{
			(void)ubBorderBtn;
			return TRUE;
		}
		virtual BOOLEAN OnPlayerGroupEnteringSector(GROUP* pGroup)
		{
			(void)pGroup;
			return FALSE;
		}

		// Fact ID remapping (default = standard 1.13 enum IDs 369-376)
		virtual UINT16 GetFactId(FactSlot eSlot) const noexcept;

		// Enum-colliding dispatchers (return TRUE if handled by mod, FALSE = fall through)
		virtual BOOLEAN HandleCheckFact(UINT16 usFact, UINT8 ubProfileID)
		{
			(void)usFact;
			(void)ubProfileID;
			return FALSE;
		}
		virtual BOOLEAN HandleNpcAction(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum)
		{
			(void)ubTargetNPC;
			(void)usActionCode;
			(void)ubQuoteNum;
			return FALSE;
		}
		virtual BOOLEAN HandleStartDialogueMessageBox(UINT8 ubProfileID, UINT16 usMessageBoxType, DialogueMsgBoxCallback pfnCallback)
		{
			(void)ubProfileID;
			(void)usMessageBoxType;
			(void)pfnCallback;
			return FALSE;
		}
		virtual BOOLEAN HandleDialogueMessageBoxCallback(UINT16 usMessageBoxType, UINT8 ubExitValue)
		{
			(void)usMessageBoxType;
			(void)ubExitValue;
			return FALSE;
		}
		virtual BOOLEAN HandleStrategicEvent(STRATEGICEVENT* pEvent)
		{
			(void)pEvent;
			return FALSE;
		}
		virtual BOOLEAN GetCustomHistoryText(UINT8 ubCode, UINT8 ubSecondCode, INT16 sSectorX, INT16 sSectorY, STR16 pBuf, UINT32 uiBufChars)
		{
			(void)ubCode;
			(void)ubSecondCode;
			(void)sSectorX;
			(void)sSectorY;
			(void)pBuf;
			(void)uiBufChars;
			return FALSE;
		}
		virtual BOOLEAN ResolveCivQuoteFile(UINT16 ubCivQuoteID, CHAR8* szFileName, UINT32 uiBufSize)
		{
			(void)ubCivQuoteID;
			(void)szFileName;
			(void)uiBufSize;
			return FALSE;
		}
		virtual BOOLEAN HandleRefusedSlotItem(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem)
		{
			(void)pSoldier;
			(void)uiHandPos;
			(void)usReplaceItem;
			return FALSE;
		}
		virtual BOOLEAN HandleCustomItemUse(SOLDIERTYPE* pSoldier, INT32 sGridNo, INT8 bLevel, UINT16 usHandItem)
		{
			(void)pSoldier;
			(void)sGridNo;
			(void)bLevel;
			(void)usHandItem;
			return FALSE;
		}
		virtual BOOLEAN HandleExplosionAtGridNo(INT32 sGridNo, UINT32 uiDist)
		{
			(void)sGridNo;
			(void)uiDist;
			return FALSE;
		}
		virtual BOOLEAN ResolveAltMapSuffix(INT16 sMapX, INT16 sMapY, INT8 bSectorZ, CHAR8* szExtension, UINT32 uiBufSize)
		{
			(void)sMapX;
			(void)sMapY;
			(void)bSectorZ;
			(void)szExtension;
			(void)uiBufSize;
			return FALSE;
		}
		virtual BOOLEAN CanRehireFiredRpc(UINT8 ubProfileID) const noexcept
		{
			(void)ubProfileID;
			return FALSE;
		}

		// Event & lifecycle notifications
		virtual void RegisterLuaBindings(lua_State* L) { (void)L; }
		virtual void PushLuaGlobals(lua_State* L) { (void)L; }
		virtual void OnProfilesLoaded() {}
		virtual void OnTilesetsLoaded() {}
		virtual void OnHourlyUpdate() {}
		virtual void OnEarlyMorningUpdate() {}
		virtual void OnSectorEntered(INT16 sMapX, INT16 sMapY, INT8 bSectorZ)
		{
			(void)sMapX;
			(void)sMapY;
			(void)bSectorZ;
		}
		virtual void OnSoldierDeath(SOLDIERTYPE* pSoldier) { (void)pSoldier; }
		virtual void OnSoldierSeen(SOLDIERTYPE* pObserver, SOLDIERTYPE* pSeen)
		{
			(void)pObserver;
			(void)pSeen;
		}
		virtual void OnCivilianGroupAttacked(SOLDIERTYPE* pAttacker, SOLDIERTYPE* pAttacked)
		{
			(void)pAttacker;
			(void)pAttacked;
		}
		virtual BOOLEAN ResolveHostileCivSide(SOLDIERTYPE* pSoldier, INT8* pbNewSide, BOOLEAN* pfConvertToEnemyTeam)
		{
			(void)pSoldier;
			(void)pbNewSide;
			(void)pfConvertToEnemyTeam;
			return FALSE;
		}
		virtual BOOLEAN FormatNpcQuoteText(UINT8 ubCharacterNum, const CHAR16* szSrcQuote, CHAR16* szOutQuote, UINT32 uiOutChars)
		{
			(void)ubCharacterNum;
			(void)szSrcQuote;
			(void)szOutQuote;
			(void)uiOutChars;
			return FALSE;
		}
		virtual void OnDoorTouched(SOLDIERTYPE* pSoldier) { (void)pSoldier; }
		virtual void OnMercFired(SOLDIERTYPE* pSoldier) { (void)pSoldier; }

		// Physical Laptop / email / first-merc hiring hooks
		virtual BOOLEAN IsLaptopAccessible() const noexcept { return TRUE; }
		virtual BOOLEAN CanReceiveNewEmail() const noexcept { return TRUE; }
		virtual BOOLEAN AllowVanillaEnricoEmails() const noexcept { return TRUE; }
		virtual BOOLEAN OnFirstMercHired(SOLDIERTYPE* pSoldier)
		{
			(void)pSoldier;
			return FALSE;
		}

		// Profile, variant asset, severed-head, and NPC quote override hooks
		virtual BOOLEAN ResolveSeveredHeadItem(UINT8 ubProfileID, UINT16* pusHeadItem) const noexcept
		{
			(void)ubProfileID;
			(void)pusHeadItem;
			return FALSE;
		}
		virtual ProfileVariant GetProfileVariant(UINT8 ubProfileID) const noexcept
		{
			(void)ubProfileID;
			const ProfileVariant variant = { nullptr, TRUE };
			return variant;
		}
		virtual void OnBeforeNpcQuoteCheck(UINT8 ubNPC) { (void)ubNPC; }
		virtual void ApplyNpcRecordOverride(UINT8 ubNPC, UINT8 ubRecord, void* pQuoteInfo)
		{
			(void)ubNPC;
			(void)ubRecord;
			(void)pQuoteInfo;
		}

		// Strategic travel restrictions and custom creature lair initialization
		virtual BOOLEAN CanTravelToSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fByHeli, CHAR16* szDenyMsg, UINT32 uiBufChars) const
		{
			(void)sSectorX;
			(void)sSectorY;
			(void)bSectorZ;
			(void)fByHeli;
			(void)szDenyMsg;
			(void)uiBufChars;
			return TRUE;
		}
		virtual BOOLEAN CanPlotPathFromSector(INT16 sFromX, INT16 sFromY) const noexcept
		{
			(void)sFromX;
			(void)sFromY;
			return TRUE;
		}
		virtual BOOLEAN GetCustomCreatureLairSector(UINT8* pubSector, UINT8* pubSectorZ, INT32* piLairID) const noexcept
		{
			(void)pubSector;
			(void)pubSectorZ;
			(void)piLairID;
			return FALSE;
		}

		// Multi-mod item compatibility hooks (dedicated mod icon sheets, map placeholders, flexible NPC item matching)
		virtual BOOLEAN ResolveCustomItemImagePath(UINT8 ubGraphicType, ItemImageKind eKind, UINT16 usGraphicNum, CHAR8* szOutPath, UINT32 uiBufSize) const
		{
			(void)ubGraphicType;
			(void)eKind;
			(void)usGraphicNum;
			(void)szOutPath;
			(void)uiBufSize;
			return FALSE;
		}
		virtual UINT16 ResolveMapItemId(UINT16 usItem) const noexcept
		{
			return usItem;
		}
		virtual BOOLEAN MatchesNpcRequiredItem(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem) const noexcept
		{
			(void)ubNPC;
			return (sRequiredItem > 0 && static_cast<UINT16>(sRequiredItem) == usGivenItem) ? TRUE : FALSE;
		}
	};
}

#endif
