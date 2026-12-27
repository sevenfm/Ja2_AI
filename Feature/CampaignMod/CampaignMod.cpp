#include <cctype>
#include <cstring>

#include "Feature/CampaignMod/CampaignMod.h"
#include "Feature/CampaignMod/ICampaignMod.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "Feature/Legion2/Legion2Mod.h"
#include "Feature/SaveSections/SaveSections.h"
#include "Feature/SaveSections/SaveSectionTypes.h"
#include "FileMan.h"
#endif

namespace CampaignMod
{
	namespace
	{
		// Vanilla 1.13 fact IDs matching Strategic/Quests.h (369-376).
		const UINT16 VANILLA_FACT_MOBILE_RESTRICTIONS                 = 369u;
		const UINT16 VANILLA_FACT_HELI_DAMAGED_CAN_START_REPAIR       = 370u;
		const UINT16 VANILLA_FACT_HELI_SERIOUSLY_DAMAGED_CAN_START    = 371u;
		const UINT16 VANILLA_FACT_GIVEN_ENOUGH_TO_REPAIR_HELI         = 372u;
		const UINT16 VANILLA_FACT_GIVEN_ENOUGH_TO_SERIOUSLY_REPAIR    = 373u;
		const UINT16 VANILLA_FACT_HELI_GIVEN_MONEY_CAN_START_REPAIR   = 374u;
		const UINT16 VANILLA_FACT_HELI_CANT_START_REPAIR              = 375u;
		const UINT16 VANILLA_FACT_WALDO_MET                           = 376u;

		const UINT32 CAMPAIGN_MOD_SECTION_VERSION = 1u;

		struct CampaignModSaveHeader
		{
			UINT32 uiModId;
			UINT32 uiModSaveVersion;
		};

		static_assert(sizeof(CampaignModSaveHeader) == 8u, "CampaignModSaveHeader must stay fixed at 8 bytes");

		class VanillaCampaignMod final : public ICampaignMod
		{
		public:
			ModId GetModId() const noexcept override { return MOD_ID_VANILLA; }
			const char* GetModName() const noexcept override { return "Vanilla"; }
		};

		VanillaCampaignMod gVanillaMod;
		ICampaignMod* gActiveMod = &gVanillaMod;

		bool EqualsIgnoreCase(const char* szStart, size_t len, const char* szExpected) noexcept
		{
			const size_t expectedLen = std::strlen(szExpected);
			if (len != expectedLen)
			{
				return false;
			}
			for (size_t i = 0; i < len; ++i)
			{
				const unsigned char a = static_cast<unsigned char>(szStart[i]);
				const unsigned char b = static_cast<unsigned char>(szExpected[i]);
				if (std::toupper(a) != std::toupper(b))
				{
					return false;
				}
			}
			return true;
		}
	}

	UINT16 ICampaignMod::GetFactId(FactSlot eSlot) const noexcept
	{
		switch (eSlot)
		{
			case FACT_SLOT_MOBILE_RESTRICTIONS:
				return VANILLA_FACT_MOBILE_RESTRICTIONS;
			case FACT_SLOT_HELI_DAMAGED_CAN_START_REPAIR:
				return VANILLA_FACT_HELI_DAMAGED_CAN_START_REPAIR;
			case FACT_SLOT_HELI_SERIOUSLY_DAMAGED_CAN_START_REPAIR:
				return VANILLA_FACT_HELI_SERIOUSLY_DAMAGED_CAN_START;
			case FACT_SLOT_GIVEN_ENOUGH_TO_REPAIR_HELI:
				return VANILLA_FACT_GIVEN_ENOUGH_TO_REPAIR_HELI;
			case FACT_SLOT_GIVEN_ENOUGH_TO_SERIOUSLY_REPAIR_HELI:
				return VANILLA_FACT_GIVEN_ENOUGH_TO_SERIOUSLY_REPAIR;
			case FACT_SLOT_HELI_GIVEN_MONEY_CAN_START_REPAIR:
				return VANILLA_FACT_HELI_GIVEN_MONEY_CAN_START_REPAIR;
			case FACT_SLOT_HELI_CANT_START_REPAIR:
				return VANILLA_FACT_HELI_CANT_START_REPAIR;
			case FACT_SLOT_WALDO_MET:
				return VANILLA_FACT_WALDO_MET;
		}
		return VANILLA_FACT_MOBILE_RESTRICTIONS;
	}

	SelectionMode ParseSelectionMode(const char* szValue) noexcept
	{
		if (szValue == nullptr)
		{
			return SELECT_AUTO;
		}

		const char* pStart = szValue;
		while (*pStart != '\0' && std::isspace(static_cast<unsigned char>(*pStart)))
		{
			++pStart;
		}

		const char* pEnd = pStart + std::strlen(pStart);
		while (pEnd > pStart && std::isspace(static_cast<unsigned char>(*(pEnd - 1))))
		{
			--pEnd;
		}

		const size_t len = static_cast<size_t>(pEnd - pStart);
		if (len == 0u || EqualsIgnoreCase(pStart, len, "AUTO"))
		{
			return SELECT_AUTO;
		}
		if (EqualsIgnoreCase(pStart, len, "VANILLA") || EqualsIgnoreCase(pStart, len, "NONE") || EqualsIgnoreCase(pStart, len, "DEFAULT"))
		{
			return SELECT_VANILLA;
		}
		if (EqualsIgnoreCase(pStart, len, "LEGION2"))
		{
			return SELECT_LEGION2;
		}
		if (EqualsIgnoreCase(pStart, len, "VR") || EqualsIgnoreCase(pStart, len, "VENGEANCE") || EqualsIgnoreCase(pStart, len, "VENGEANCE_RELOADED"))
		{
			return SELECT_VENGEANCE_RELOADED;
		}

		return SELECT_AUTO;
	}

	void DetectActiveMod(SelectionMode eRequestedMode)
	{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
		if (eRequestedMode == SELECT_VANILLA)
		{
			gActiveMod = &gVanillaMod;
			return;
		}
		if (eRequestedMode == SELECT_LEGION2)
		{
			gActiveMod = Legion2::GetCampaignModInstance();
			return;
		}
		if (eRequestedMode == SELECT_AUTO)
		{
			if (FileExists(const_cast<STR>("Legion2_Options.ini")))
			{
				gActiveMod = Legion2::GetCampaignModInstance();
				return;
			}
		}
		gActiveMod = &gVanillaMod;
#else
		(void)eRequestedMode;
		gActiveMod = &gVanillaMod;
#endif
	}

	ModId GetActiveModId() noexcept
	{
		return gActiveMod->GetModId();
	}

	const char* GetActiveModName() noexcept
	{
		return gActiveMod->GetModName();
	}

	BOOLEAN IsVanilla() noexcept
	{
		return (gActiveMod->GetModId() == MOD_ID_VANILLA) ? TRUE : FALSE;
	}

	void SetActiveModForTesting(ICampaignMod* pMod) noexcept
	{
		gActiveMod = (pMod != nullptr) ? pMod : &gVanillaMod;
	}

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	BOOLEAN WriteSaveSection(HWFILE hFile)
	{
		if (!gActiveMod->HasSaveData())
		{
			return TRUE;
		}

		SaveSections::SectionWriteContext ctx = {};
		if (!SaveSections::BeginSection(hFile, SaveSectionsData::SAVE_SECTION_CAMPAIGN_MOD, CAMPAIGN_MOD_SECTION_VERSION, &ctx))
		{
			return FALSE;
		}

		CampaignModSaveHeader header = {};
		header.uiModId = static_cast<UINT32>(gActiveMod->GetModId());
		header.uiModSaveVersion = gActiveMod->GetSaveFormatVersion();

		if (!SaveSections::WriteBlob(hFile, &header, static_cast<UINT32>(sizeof(header))))
		{
			return FALSE;
		}

		if (!gActiveMod->SaveState(hFile))
		{
			return FALSE;
		}

		return SaveSections::EndSection(hFile, &ctx);
	}

	BOOLEAN ReadSaveSection(HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize)
	{
		gActiveMod->OnResetState();

		if (uiSectionVersion == 0u || uiSize < static_cast<UINT32>(sizeof(CampaignModSaveHeader)))
		{
			return SaveSections::SkipBytes(hFile, uiSize);
		}

		CampaignModSaveHeader header = {};
		UINT32 uiBytesRead = 0;
		if (!FileRead(hFile, &header, static_cast<UINT32>(sizeof(header)), &uiBytesRead)
			|| uiBytesRead != static_cast<UINT32>(sizeof(header)))
		{
			return FALSE;
		}

		const UINT32 uiPayloadSize = uiSize - static_cast<UINT32>(sizeof(header));
		if (header.uiModId != static_cast<UINT32>(gActiveMod->GetModId()) || !gActiveMod->HasSaveData())
		{
			// Save belongs to a different campaign mod (or active mod has no save payload): skip cleanly.
			return SaveSections::SkipBytes(hFile, uiPayloadSize);
		}

		return gActiveMod->LoadState(hFile, header.uiModSaveVersion, uiPayloadSize);
	}

	void ResetSaveSection()
	{
		gActiveMod->OnResetState();
	}
#endif

	void OnApplyExternalOptions()
	{
		gActiveMod->OnApplyExternalOptions();
	}

	void OnInitGameplayData()
	{
		gActiveMod->OnInitGameplayData();
	}

	void OnNewCampaignInit()
	{
		gActiveMod->OnNewCampaignInit();
	}

	void OnNewGameInit()
	{
		gActiveMod->OnNewGameInit();
	}

	void OnPostLoadSaveGame()
	{
		gActiveMod->OnPostLoadSaveGame();
	}

	void OnResetState()
	{
		gActiveMod->OnResetState();
	}

	BOOLEAN AllowVanillaMeanwhiles() noexcept
	{
		return gActiveMod->AllowVanillaMeanwhiles();
	}

	BOOLEAN AllowVanillaLoyaltyEvents() noexcept
	{
		return gActiveMod->AllowVanillaLoyaltyEvents();
	}

	BOOLEAN AllowVanillaQueenEndgame() noexcept
	{
		return gActiveMod->AllowVanillaQueenEndgame();
	}

	BOOLEAN AllowVanillaWardenAI() noexcept
	{
		return gActiveMod->AllowVanillaWardenAI();
	}

	BOOLEAN AllowVanillaMadlabQuest() noexcept
	{
		return gActiveMod->AllowVanillaMadlabQuest();
	}

	BOOLEAN AllowVanillaMercIntroEmail() noexcept
	{
		return gActiveMod->AllowVanillaMercIntroEmail();
	}

	BOOLEAN AllowVanillaMedunaFlorist() noexcept
	{
		return gActiveMod->AllowVanillaMedunaFlorist();
	}

	BOOLEAN AllowAutoConvertCivsToMiners() noexcept
	{
		return gActiveMod->AllowAutoConvertCivsToMiners();
	}

	BOOLEAN AllowVanillaNpcDeathEffects(UINT8 ubProfileID) noexcept
	{
		return gActiveMod->AllowVanillaNpcDeathEffects(ubProfileID);
	}

	BOOLEAN ShouldAllowMilitiaControlMenu(INT16 sSectorX, INT16 sSectorY) noexcept
	{
		return gActiveMod->ShouldAllowMilitiaControlMenu(sSectorX, sSectorY);
	}

	UINT16 GetFactId(FactSlot eSlot) noexcept
	{
		return gActiveMod->GetFactId(eSlot);
	}

	BOOLEAN HandleCheckFact(UINT16 usFact, UINT8 ubProfileID)
	{
		return gActiveMod->HandleCheckFact(usFact, ubProfileID);
	}

	BOOLEAN HandleNpcAction(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum)
	{
		return gActiveMod->HandleNpcAction(ubTargetNPC, usActionCode, ubQuoteNum);
	}

	BOOLEAN HandleStartDialogueMessageBox(UINT8 ubProfileID, UINT16 usMessageBoxType, DialogueMsgBoxCallback pfnCallback)
	{
		return gActiveMod->HandleStartDialogueMessageBox(ubProfileID, usMessageBoxType, pfnCallback);
	}

	BOOLEAN HandleDialogueMessageBoxCallback(UINT16 usMessageBoxType, UINT8 ubExitValue)
	{
		return gActiveMod->HandleDialogueMessageBoxCallback(usMessageBoxType, ubExitValue);
	}

	BOOLEAN HandleStrategicEvent(STRATEGICEVENT* pEvent)
	{
		return gActiveMod->HandleStrategicEvent(pEvent);
	}

	BOOLEAN GetCustomHistoryText(UINT8 ubCode, UINT8 ubSecondCode, INT16 sSectorX, INT16 sSectorY, STR16 pBuf, UINT32 uiBufChars)
	{
		return gActiveMod->GetCustomHistoryText(ubCode, ubSecondCode, sSectorX, sSectorY, pBuf, uiBufChars);
	}

	BOOLEAN ResolveCivQuoteFile(UINT16 ubCivQuoteID, CHAR8* szFileName, UINT32 uiBufSize)
	{
		return gActiveMod->ResolveCivQuoteFile(ubCivQuoteID, szFileName, uiBufSize);
	}

	BOOLEAN HandleRefusedSlotItem(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem)
	{
		return gActiveMod->HandleRefusedSlotItem(pSoldier, uiHandPos, usReplaceItem);
	}

	BOOLEAN HandleCustomItemUse(SOLDIERTYPE* pSoldier, INT32 sGridNo, INT8 bLevel, UINT16 usHandItem)
	{
		return gActiveMod->HandleCustomItemUse(pSoldier, sGridNo, bLevel, usHandItem);
	}

	BOOLEAN HandleExplosionAtGridNo(INT32 sGridNo, UINT32 uiDist)
	{
		return gActiveMod->HandleExplosionAtGridNo(sGridNo, uiDist);
	}

	BOOLEAN ResolveAltMapSuffix(INT16 sMapX, INT16 sMapY, INT8 bSectorZ, CHAR8* szExtension, UINT32 uiBufSize)
	{
		return gActiveMod->ResolveAltMapSuffix(sMapX, sMapY, bSectorZ, szExtension, uiBufSize);
	}

	BOOLEAN CanRehireFiredRpc(UINT8 ubProfileID) noexcept
	{
		return gActiveMod->CanRehireFiredRpc(ubProfileID);
	}

	void RegisterLuaBindings(lua_State* L)
	{
		gActiveMod->RegisterLuaBindings(L);
	}

	void PushLuaGlobals(lua_State* L)
	{
		gActiveMod->PushLuaGlobals(L);
	}

	void OnProfilesLoaded()
	{
		gActiveMod->OnProfilesLoaded();
	}

	void OnHourlyUpdate()
	{
		gActiveMod->OnHourlyUpdate();
	}

	void OnEarlyMorningUpdate()
	{
		gActiveMod->OnEarlyMorningUpdate();
	}

	void OnSectorEntered(INT16 sMapX, INT16 sMapY, INT8 bSectorZ)
	{
		gActiveMod->OnSectorEntered(sMapX, sMapY, bSectorZ);
	}

	void OnSoldierDeath(SOLDIERTYPE* pSoldier)
	{
		gActiveMod->OnSoldierDeath(pSoldier);
	}

	void OnSoldierSeen(SOLDIERTYPE* pObserver, SOLDIERTYPE* pSeen)
	{
		gActiveMod->OnSoldierSeen(pObserver, pSeen);
	}

	void OnCivilianGroupAttacked(SOLDIERTYPE* pAttacker, SOLDIERTYPE* pAttacked)
	{
		gActiveMod->OnCivilianGroupAttacked(pAttacker, pAttacked);
	}

	BOOLEAN ResolveHostileCivSide(SOLDIERTYPE* pSoldier, INT8* pbNewSide, BOOLEAN* pfConvertToEnemyTeam)
	{
		return gActiveMod->ResolveHostileCivSide(pSoldier, pbNewSide, pfConvertToEnemyTeam);
	}

	BOOLEAN FormatNpcQuoteText(UINT8 ubCharacterNum, const CHAR16* szSrcQuote, CHAR16* szOutQuote, UINT32 uiOutChars)
	{
		return gActiveMod->FormatNpcQuoteText(ubCharacterNum, szSrcQuote, szOutQuote, uiOutChars);
	}

	void OnDoorTouched(SOLDIERTYPE* pSoldier)
	{
		gActiveMod->OnDoorTouched(pSoldier);
	}

	void OnMercFired(SOLDIERTYPE* pSoldier)
	{
		gActiveMod->OnMercFired(pSoldier);
	}

	BOOLEAN IsLaptopAccessible() noexcept
	{
		return gActiveMod->IsLaptopAccessible();
	}

	BOOLEAN CanReceiveNewEmail() noexcept
	{
		return gActiveMod->CanReceiveNewEmail();
	}

	BOOLEAN OnFirstMercHired(SOLDIERTYPE* pSoldier)
	{
		return gActiveMod->OnFirstMercHired(pSoldier);
	}

	BOOLEAN ResolveSeveredHeadItem(UINT8 ubProfileID, UINT16* pusHeadItem) noexcept
	{
		return gActiveMod->ResolveSeveredHeadItem(ubProfileID, pusHeadItem);
	}

	BOOLEAN ResolvePortraitOverride(UINT8 ubProfileID, INT32 iFaceFileID, BOOLEAN fBigFace, CHAR8* szFileName, UINT32 uiBufSize)
	{
		return gActiveMod->ResolvePortraitOverride(ubProfileID, iFaceFileID, fBigFace, szFileName, uiBufSize);
	}

	BOOLEAN ResolveCustomDialogueFile(UINT8 ubProfileID, UINT16 usQuoteNum, BOOLEAN fWavFile, BOOLEAN fIsNpcDialogue, CHAR8* szFileName, UINT32 uiBufSize)
	{
		return gActiveMod->ResolveCustomDialogueFile(ubProfileID, usQuoteNum, fWavFile, fIsNpcDialogue, szFileName, uiBufSize);
	}

	void OnBeforeNpcQuoteCheck(UINT8 ubNPC)
	{
		gActiveMod->OnBeforeNpcQuoteCheck(ubNPC);
	}

	void ApplyNpcRecordOverride(UINT8 ubNPC, UINT8 ubRecord, void* pQuoteInfo)
	{
		gActiveMod->ApplyNpcRecordOverride(ubNPC, ubRecord, pQuoteInfo);
	}

	BOOLEAN CanTravelToSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fByHeli, CHAR16* szDenyMsg, UINT32 uiBufChars)
	{
		return gActiveMod->CanTravelToSector(sSectorX, sSectorY, bSectorZ, fByHeli, szDenyMsg, uiBufChars);
	}

	BOOLEAN CanPlotPathFromSector(INT16 sFromX, INT16 sFromY)
	{
		return gActiveMod->CanPlotPathFromSector(sFromX, sFromY);
	}

	BOOLEAN GetCustomCreatureLairSector(UINT8* pubSector, UINT8* pubSectorZ, INT32* piLairID) noexcept
	{
		return gActiveMod->GetCustomCreatureLairSector(pubSector, pubSectorZ, piLairID);
	}
}
