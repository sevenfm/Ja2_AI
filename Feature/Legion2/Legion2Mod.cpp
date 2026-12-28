#include <cstring>

#include "Feature/Legion2/Legion2Mod.h"
#include "Feature/Legion2/Legion2CampaignLogic.h"
#include "Feature/Legion2/Legion2Config.h"
#include "Feature/Legion2/Legion2Lua.h"
#include "Feature/Legion2/Legion2Runtime.h"
#include "Feature/Legion2/Legion2SaveState.h"
#include "Feature/Legion2/Legion2Xml.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "LaptopSave.h"
#include "Overhead.h"
#include "Soldier Profile.h"
#include "Soldier Profile Type.h"
#endif

namespace Legion2
{
	namespace
	{
		Legion2Runtime gRuntime = {};

		class Legion2Mod final : public CampaignMod::ICampaignMod
		{
		public:
			Legion2Mod() noexcept
			{
				InitDefaultOptions(gRuntime.options);
				InitDefaultSlotRules(gRuntime.slotRules, MAX_PROFILES);
				ResetSaveState(gRuntime.saveState, gRuntime.options.ubDefaultGameEndDay);
				gRuntime.uiPendingAltCivQuoteSet = 0u;
				gRuntime.iPendingHistoryLogId = -1;
			}

			CampaignMod::ModId GetModId() const noexcept override
			{
				return CampaignMod::MOD_ID_LEGION2;
			}

			const char* GetModName() const noexcept override
			{
				return "Legion 2";
			}

			void OnApplyExternalOptions() override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				if (!gRuntime.fOptionsLoaded)
				{
					LoadOptionsFromVfs(gRuntime.options);
					gRuntime.fOptionsLoaded = TRUE;
					gRuntime.saveState.ubGameEndDay = gRuntime.options.ubDefaultGameEndDay;
				}
				ApplyEssentialExternalOptions(gRuntime.options);
#endif
			}

			void OnInitGameplayData() override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				if (!gRuntime.fOptionsLoaded)
				{
					LoadOptionsFromVfs(gRuntime.options);
					gRuntime.fOptionsLoaded = TRUE;
					gRuntime.saveState.ubGameEndDay = gRuntime.options.ubDefaultGameEndDay;
				}
				ApplyEssentialExternalOptions(gRuntime.options);
				LoadAllXmlTables(gRuntime.xmlTables);
				gRuntime.fXmlLoaded = TRUE;
				LoadProfileSlotRules(gRuntime.slotRules, MAX_PROFILES);
				RunLoadItemsScripts();
				RunRpcSmallFacesScripts();
				RunUpdateCustomMapMovementCostsScript();
#endif
			}

			void OnNewCampaignInit() override
			{
				OnResetState();
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				RunCampaignInitScripts();
#endif
			}

			void OnInitStrategicLayer() override
			{
				OnInitStrategicLayerLogic();
			}

			void OnNewGameInit() override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				LaptopSaveInfo.fBobbyRSiteCanBeAccessed = gRuntime.options.fBobbySiteAccessed;
				gRuntime.saveState.ubLaptopEnabled = 1u;
				gRuntime.saveState.ubLaptopRandomBroken = 1u; // Legion 2 polarity: TRUE (1) = internet connected
#endif
			}

			void OnPostLoadSaveGame() override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				RunLoadSavePatchScripts();
				OnPostLoadSaveGameLogic();
#endif
			}

			void OnResetState() override
			{
				ResetSaveState(gRuntime.saveState, gRuntime.options.ubDefaultGameEndDay);
				std::memset(gRuntime.npcOverrides, 0, sizeof(gRuntime.npcOverrides));
				std::memset(gRuntime.fNpcDataLoaded, 0, sizeof(gRuntime.fNpcDataLoaded));
				gRuntime.uiPendingAltCivQuoteSet = 0u;
				gRuntime.iPendingHistoryLogId = -1;
			}

			BOOLEAN HasSaveData() const noexcept override
			{
				return TRUE;
			}

			UINT32 GetSaveFormatVersion() const noexcept override
			{
				return LEGION2_SAVE_FORMAT_VERSION;
			}

			BOOLEAN SaveState(HWFILE hFile) const override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				return WriteSaveStateToFile(hFile, gRuntime.saveState);
#else
				(void)hFile;
				return TRUE;
#endif
			}

			BOOLEAN LoadState(HWFILE hFile, UINT32 uiVersion, UINT32 uiPayloadSize) override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				return ReadSaveStateFromFile(hFile, gRuntime.saveState, uiVersion, uiPayloadSize);
#else
				(void)hFile;
				(void)uiVersion;
				(void)uiPayloadSize;
				return TRUE;
#endif
			}

			// Disable vanilla Arulco-specific story mechanics in Legion 2.
			BOOLEAN AllowVanillaArulcoQuestsAndTriggers() const noexcept override { return FALSE; }
			BOOLEAN AllowVanillaMeanwhiles() const noexcept override { return FALSE; }
			// Legion 2 uses its own StrategicTownLoyalty.lua via HandleGlobalLoyaltyEvent -> LuaHandleGlobalLoyaltyEvent.
			BOOLEAN AllowVanillaLoyaltyEvents() const noexcept override { return TRUE; }
			BOOLEAN AllowVanillaQueenEndgame() const noexcept override { return FALSE; }
			BOOLEAN AllowVanillaWardenAI() const noexcept override { return FALSE; }
			BOOLEAN AllowVanillaMadlabQuest() const noexcept override { return FALSE; }
			BOOLEAN AllowVanillaMercIntroEmail() const noexcept override { return FALSE; }
			BOOLEAN AllowVanillaMedunaFlorist() const noexcept override { return FALSE; }
			BOOLEAN AllowAutoConvertCivsToMiners() const noexcept override { return FALSE; }

			BOOLEAN AllowVanillaNpcDeathEffects(UINT8) const noexcept override
			{
				// All vanilla Arulco NPC profile IDs are repurposed in Legion 2; never run Arulco death side effects.
				return FALSE;
			}

			BOOLEAN ShouldAllowMilitiaControlMenu(INT16 sSectorX, INT16 sSectorY) const noexcept override
			{
				// Disable tactical militia control popup in scripted sectors K6 (6,11) and J15 (15,10).
				if ((sSectorX == 6 && sSectorY == 11) || (sSectorX == 15 && sSectorY == 10))
				{
					return FALSE;
				}
				return TRUE;
			}

			BOOLEAN IsProtectedArrivalItem(UINT16 usItem) const noexcept override
			{
				return (gRuntime.options.fLaptopItemEnabled && usItem == gRuntime.options.usLaptopItemId) ? TRUE : FALSE;
			}

			BOOLEAN AllowLaptopButton(UINT8 ubButtonIndex) const noexcept override
			{
				if (ubButtonIndex < 6u)
				{
					return gRuntime.options.fLaptopButton[ubButtonIndex];
				}
				return TRUE;
			}

			BOOLEAN AllowAimLink(UINT8 ubLinkIndex) const noexcept override
			{
				switch (ubLinkIndex)
				{
				case 0u: return gRuntime.options.fLinkBobby;
				case 1u: return gRuntime.options.fLinkFuneral;
				case 2u: return gRuntime.options.fLinkInsurance;
				default: return TRUE;
				}
			}

			BOOLEAN AllowAutoResolve() const noexcept override
			{
				return gRuntime.options.fAutoResolve;
			}

			BOOLEAN AllowMapBorderButton(UINT8 ubBorderBtn) const noexcept override
			{
				return AllowMapBorderButtonLogic(ubBorderBtn);
			}

			BOOLEAN OnPlayerGroupEnteringSector(GROUP* pGroup) override
			{
				return OnPlayerGroupEnteringSectorLogic(pGroup);
			}

			// Remap 1.13 fact IDs 369-376 away from Legion 2's quest fact range.
			UINT16 GetFactId(CampaignMod::FactSlot eSlot) const noexcept override
			{
				switch (eSlot)
				{
					case CampaignMod::FACT_SLOT_MOBILE_RESTRICTIONS:
						return FACT_L2_MOBILE_RESTRICTIONS_VIEWED;
					case CampaignMod::FACT_SLOT_HELI_DAMAGED_CAN_START_REPAIR:
						return FACT_L2_HELI_DAMAGED_CAN_START_REPAIR;
					case CampaignMod::FACT_SLOT_HELI_SERIOUSLY_DAMAGED_CAN_START_REPAIR:
						return FACT_L2_HELI_SERIOUSLY_DAMAGED_CAN_START_REPAIR;
					case CampaignMod::FACT_SLOT_GIVEN_ENOUGH_TO_REPAIR_HELI:
						return FACT_L2_GIVEN_ENOUGH_TO_REPAIR_HELI;
					case CampaignMod::FACT_SLOT_GIVEN_ENOUGH_TO_SERIOUSLY_REPAIR_HELI:
						return FACT_L2_GIVEN_ENOUGH_TO_SERIOUSLY_REPAIR_HELI;
					case CampaignMod::FACT_SLOT_HELI_GIVEN_MONEY_CAN_START_REPAIR:
						return FACT_L2_HELI_GIVEN_MONEY_CAN_START_REPAIR;
					case CampaignMod::FACT_SLOT_HELI_CANT_START_REPAIR:
						return FACT_L2_HELI_CANT_START_REPAIR;
					case CampaignMod::FACT_SLOT_WALDO_MET:
						return FACT_L2_WALDO_MET;
				}
				return FACT_L2_MOBILE_RESTRICTIONS_VIEWED;
			}

			BOOLEAN HandleCheckFact(UINT16 usFact, UINT8 ubProfileID) override
			{
				return HandleCheckFactLogic(usFact, ubProfileID);
			}

			BOOLEAN HandleNpcAction(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum) override
			{
				return HandleNpcActionLogic(ubTargetNPC, usActionCode, ubQuoteNum);
			}

			BOOLEAN HandleStartDialogueMessageBox(UINT8 ubProfileID, UINT16 usMessageBoxType, CampaignMod::DialogueMsgBoxCallback pfnCallback) override
			{
				return HandleStartDialogueMessageBoxLogic(ubProfileID, usMessageBoxType, pfnCallback);
			}

			BOOLEAN HandleDialogueMessageBoxCallback(UINT16 usMessageBoxType, UINT8 ubExitValue) override
			{
				return HandleDialogueMessageBoxCallbackLogic(usMessageBoxType, ubExitValue);
			}

			BOOLEAN HandleStrategicEvent(STRATEGICEVENT* pEvent) override
			{
				return HandleStrategicEventLogic(pEvent);
			}

			BOOLEAN GetCustomHistoryText(UINT8 ubCode, UINT8 ubSecondCode, INT16 sSectorX, INT16 sSectorY, STR16 pBuf, UINT32 uiBufChars) override
			{
				return GetCustomHistoryTextLogic(ubCode, ubSecondCode, sSectorX, sSectorY, pBuf, uiBufChars);
			}

			BOOLEAN ResolveCivQuoteFile(UINT16 ubCivQuoteID, CHAR8* szFileName, UINT32 uiBufSize) override
			{
				return ResolveCivQuoteFileLogic(ubCivQuoteID, szFileName, uiBufSize);
			}

			BOOLEAN HandleRefusedSlotItem(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem) override
			{
				return HandleRefusedSlotItemLogic(pSoldier, uiHandPos, usReplaceItem);
			}

			BOOLEAN HandleCustomItemUse(SOLDIERTYPE* pSoldier, INT32 sGridNo, INT8 bLevel, UINT16 usHandItem) override
			{
				return HandleCustomItemUseLogic(pSoldier, sGridNo, bLevel, usHandItem);
			}

			BOOLEAN HandleExplosionAtGridNo(INT32 sGridNo, UINT32 uiDist) override
			{
				return HandleExplosionAtGridNoLogic(sGridNo, uiDist);
			}

			BOOLEAN ResolveAltMapSuffix(INT16 sMapX, INT16 sMapY, INT8 bSectorZ, CHAR8* szExtension, UINT32 uiBufSize) override
			{
				return ResolveAltMapSuffixLogic(sMapX, sMapY, bSectorZ, szExtension, uiBufSize);
			}

			void RegisterLuaBindings(lua_State* L) override
			{
				Legion2::RegisterLuaBindings(L);
			}

			void PushLuaGlobals(lua_State* L) override
			{
				Legion2::PushLuaGlobals(L);
			}

			void OnProfilesLoaded() override
			{
				OnProfilesLoadedLogic();
			}

			void OnSectorEntered(INT16 sMapX, INT16 sMapY, INT8 bSectorZ) override
			{
				OnSectorEnteredLogic(sMapX, sMapY, bSectorZ);
			}

			void OnSoldierDeath(SOLDIERTYPE* pSoldier) override
			{
				OnSoldierDeathLogic(pSoldier);
			}

			void OnSoldierSeen(SOLDIERTYPE* pObserver, SOLDIERTYPE* pSeen) override
			{
				OnSoldierSeenLogic(pObserver, pSeen);
			}

			void OnDoorTouched(SOLDIERTYPE* pSoldier) override
			{
				OnDoorTouchedLogic(pSoldier);
			}

			void OnCivilianGroupAttacked(SOLDIERTYPE* pAttacker, SOLDIERTYPE* pAttacked) override
			{
				OnCivilianGroupAttackedLogic(pAttacker, pAttacked);
			}

			BOOLEAN ResolveHostileCivSide(SOLDIERTYPE* pSoldier, INT8* pbNewSide, BOOLEAN* pfConvertToEnemyTeam) override
			{
				return ResolveHostileCivSideLogic(pSoldier, pbNewSide, pfConvertToEnemyTeam);
			}

			BOOLEAN FormatNpcQuoteText(UINT8 ubProfileID, const CHAR16* szSrcQuote, CHAR16* szDstQuote, UINT32 uiDstChars) override
			{
				return FormatNpcQuoteTextLogic(ubProfileID, szSrcQuote, szDstQuote, uiDstChars);
			}

			BOOLEAN IsLaptopAccessible() const noexcept override
			{
				return IsLaptopAccessibleLogic();
			}

			BOOLEAN CanReceiveNewEmail() const noexcept override
			{
				return CanReceiveNewEmailLogic();
			}

			BOOLEAN AllowVanillaEnricoEmails() const noexcept override
			{
				return FALSE;
			}

			BOOLEAN OnFirstMercHired(SOLDIERTYPE* pSoldier) override
			{
				return OnFirstMercHiredLogic(pSoldier);
			}

			BOOLEAN ResolveSeveredHeadItem(UINT8 ubProfileID, UINT16* pusHeadItem) const noexcept override
			{
				return ResolveSeveredHeadItemLogic(ubProfileID, pusHeadItem);
			}

			CampaignMod::ProfileVariant GetProfileVariant(UINT8 ubProfileID) const noexcept override
			{
				return GetProfileVariantLogic(ubProfileID);
			}

			void OnBeforeNpcQuoteCheck(UINT8 ubNPC) override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				if (ubNPC < MAX_PROFILES && !gRuntime.fNpcDataLoaded[ubNPC])
				{
					gRuntime.fNpcDataLoaded[ubNPC] = TRUE;
					RunNpcDataScript(ubNPC);
				}
#else
				(void)ubNPC;
#endif
			}

			void ApplyNpcRecordOverride(UINT8 ubNPC, UINT8 ubRecord, void* pQuoteInfo) override
			{
				ApplyNpcRecordOverrideLogic(ubNPC, ubRecord, pQuoteInfo);
			}

			BOOLEAN CanTravelToSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fByHeli, CHAR16* szDenyMsg, UINT32 uiBufChars) const override
			{
				return CanTravelToSectorLogic(sSectorX, sSectorY, bSectorZ, fByHeli, szDenyMsg, uiBufChars);
			}

			BOOLEAN CanPlotPathFromSector(INT16 sFromX, INT16 sFromY) const noexcept override
			{
				// Original Legion 2 blocks plotting strategic paths OUT of border checkpoint sectors K3/L3/M3.
				const Legion2Options& opt = gRuntime.options;
				if (sFromX == 3)
				{
					if (sFromY == 11 && opt.fTravelRestrictK3) return FALSE;
					if (sFromY == 12 && opt.fTravelRestrictL3) return FALSE;
					if (sFromY == 13 && opt.fTravelRestrictM3) return FALSE;
				}
				return TRUE;
			}

			BOOLEAN GetCustomCreatureLairSector(UINT8* pubSector, UINT8* pubSectorZ, INT32* piLairID) const noexcept override
			{
				return GetCustomCreatureLairSectorLogic(pubSector, pubSectorZ, piLairID);
			}
		};

		Legion2Mod gLegion2Mod;
	}

	Legion2Runtime& GetRuntime() noexcept
	{
		return gRuntime;
	}

	CampaignMod::ICampaignMod* GetCampaignModInstance() noexcept
	{
		return &gLegion2Mod;
	}
}
