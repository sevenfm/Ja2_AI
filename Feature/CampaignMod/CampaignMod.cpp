#include <cctype>
#include <cstdio>
#include <cstring>

#include "Feature/CampaignMod/CampaignMod.h"
#include "Feature/CampaignMod/ICampaignMod.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "Feature/Legion2/Legion2Mod.h"
#include "Feature/Renegade/RenegadeMod.h"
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
		if (EqualsIgnoreCase(pStart, len, "RR") || EqualsIgnoreCase(pStart, len, "RENEGADE") || EqualsIgnoreCase(pStart, len, "RENEGADE_REPUBLIC"))
		{
			return SELECT_RENEGADE_REPUBLIC;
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
		if (eRequestedMode == SELECT_RENEGADE_REPUBLIC)
		{
			gActiveMod = Renegade::GetCampaignModInstance();
			return;
		}
		if (eRequestedMode == SELECT_AUTO)
		{
			if (FileExists(const_cast<STR>("Legion2_Options.ini")))
			{
				gActiveMod = Legion2::GetCampaignModInstance();
				return;
			}
			if (FileExists(const_cast<STR>("Renegade_Options.ini")))
			{
				gActiveMod = Renegade::GetCampaignModInstance();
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

	void OnInitStrategicLayer()
	{
		gActiveMod->OnInitStrategicLayer();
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

	BOOLEAN AllowVanillaArulcoQuestsAndTriggers() noexcept
	{
		return gActiveMod->AllowVanillaArulcoQuestsAndTriggers();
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

	BOOLEAN IsProtectedArrivalItem(UINT16 usItem) noexcept
	{
		return gActiveMod->IsProtectedArrivalItem(usItem);
	}

	BOOLEAN AllowLaptopButton(UINT8 ubButtonIndex) noexcept
	{
		return gActiveMod->AllowLaptopButton(ubButtonIndex);
	}

	BOOLEAN AllowAimLink(UINT8 ubLinkIndex) noexcept
	{
		return gActiveMod->AllowAimLink(ubLinkIndex);
	}

	BOOLEAN AllowAutoResolve() noexcept
	{
		return gActiveMod->AllowAutoResolve();
	}

	BOOLEAN AllowMapBorderButton(UINT8 ubBorderBtn) noexcept
	{
		return gActiveMod->AllowMapBorderButton(ubBorderBtn);
	}

	BOOLEAN OnPlayerGroupEnteringSector(GROUP* pGroup)
	{
		return gActiveMod->OnPlayerGroupEnteringSector(pGroup);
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

	void OnTilesetsLoaded()
	{
		gActiveMod->OnTilesetsLoaded();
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

	BOOLEAN AllowVanillaEnricoEmails() noexcept
	{
		return gActiveMod->AllowVanillaEnricoEmails();
	}

	BOOLEAN OnFirstMercHired(SOLDIERTYPE* pSoldier)
	{
		return gActiveMod->OnFirstMercHired(pSoldier);
	}

	BOOLEAN ResolveSeveredHeadItem(UINT8 ubProfileID, UINT16* pusHeadItem) noexcept
	{
		return gActiveMod->ResolveSeveredHeadItem(ubProfileID, pusHeadItem);
	}

	ProfileVariant GetProfileVariant(UINT8 ubProfileID) noexcept
	{
		return gActiveMod->GetProfileVariant(ubProfileID);
	}

	BOOLEAN FormatVariantAssetPath(const CHAR8* szBasePath, const CHAR8* szSuffix, const CHAR8* szOptionalExtension, CHAR8* szOutPath, UINT32 uiOutSize) noexcept
	{
		if (szBasePath == nullptr || szSuffix == nullptr || szSuffix[0] == '\0' || szOutPath == nullptr || uiOutSize == 0u)
		{
			return FALSE;
		}

		const size_t baseLen = std::strlen(szBasePath);
		const size_t suffixLen = std::strlen(szSuffix);
		const bool hasOptionalExt = (szOptionalExtension != nullptr && szOptionalExtension[0] != '\0');

		if (hasOptionalExt)
		{
			const size_t extLen = std::strlen(szOptionalExtension);
			if (baseLen + suffixLen + extLen + 1u > uiOutSize)
			{
				return FALSE;
			}
			std::memcpy(szOutPath, szBasePath, baseLen);
			std::memcpy(szOutPath + baseLen, szSuffix, suffixLen);
			std::memcpy(szOutPath + baseLen + suffixLen, szOptionalExtension, extLen);
			szOutPath[baseLen + suffixLen + extLen] = '\0';
			return TRUE;
		}

		// Insert suffix before the filename extension (last '.' after the last path separator), or append if none.
		const CHAR8* pLastBackslash = std::strrchr(szBasePath, '\\');
		const CHAR8* pLastSlash = std::strrchr(szBasePath, '/');
		const CHAR8* pLastSep = (pLastBackslash > pLastSlash) ? pLastBackslash : pLastSlash;
		const CHAR8* pDot = std::strrchr(szBasePath, '.');
		const size_t stemLen = (pDot != nullptr && (pLastSep == nullptr || pDot > pLastSep))
			? static_cast<size_t>(pDot - szBasePath)
			: baseLen;
		const size_t extLen = baseLen - stemLen;

		if (baseLen + suffixLen + 1u > uiOutSize)
		{
			return FALSE;
		}
		std::memcpy(szOutPath, szBasePath, stemLen);
		std::memcpy(szOutPath + stemLen, szSuffix, suffixLen);
		if (extLen > 0u)
		{
			std::memcpy(szOutPath + stemLen + suffixLen, szBasePath + stemLen, extLen);
		}
		szOutPath[baseLen + suffixLen] = '\0';
		return TRUE;
	}

	BOOLEAN ApplyProfileVariantToPath(UINT8 ubProfileID, CHAR8* szFileName, UINT32 uiBufSize, const CHAR8* szOptionalExtension)
	{
		if (szFileName == nullptr || uiBufSize == 0u || szFileName[0] == '\0')
		{
			return FALSE;
		}
		const ProfileVariant variant = gActiveMod->GetProfileVariant(ubProfileID);
		if (variant.szSuffix == nullptr || variant.szSuffix[0] == '\0')
		{
			return FALSE;
		}

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
		CHAR8 szCheckPath[MAX_PATH];
		if (!FormatVariantAssetPath(szFileName, variant.szSuffix, szOptionalExtension, szCheckPath, sizeof(szCheckPath)))
		{
			return FALSE;
		}
		if (!FileExists(szCheckPath))
		{
			return FALSE;
		}

		if (szOptionalExtension != nullptr && szOptionalExtension[0] != '\0')
		{
			// Preserve the caller's extension-less convention (e.g. Faces.cpp appends ".sti" later).
			CHAR8 szStemWithSuffix[MAX_PATH];
			if (!FormatVariantAssetPath(szFileName, variant.szSuffix, nullptr, szStemWithSuffix, sizeof(szStemWithSuffix)))
			{
				return FALSE;
			}
			const size_t newLen = std::strlen(szStemWithSuffix);
			if (newLen + 1u > uiBufSize)
			{
				return FALSE;
			}
			std::memcpy(szFileName, szStemWithSuffix, newLen + 1u);
			return TRUE;
		}

		const size_t newLen = std::strlen(szCheckPath);
		if (newLen + 1u > uiBufSize)
		{
			return FALSE;
		}
		std::memcpy(szFileName, szCheckPath, newLen + 1u);
		return TRUE;
#else
		(void)szOptionalExtension;
		return FALSE;
#endif
	}

	BOOLEAN ResolveProfileVariantSpeechFile(UINT8 ubProfileID, UINT16 usQuoteNum, BOOLEAN fIsNpcDialogue, BOOLEAN fPreferRussianPrefix, CHAR8* szFileName, UINT32 uiBufSize)
	{
		if (szFileName == nullptr || uiBufSize == 0u)
		{
			return FALSE;
		}
		const ProfileVariant variant = gActiveMod->GetProfileVariant(ubProfileID);
		if (variant.szSuffix == nullptr || variant.szSuffix[0] == '\0')
		{
			return FALSE;
		}

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
		CHAR8 szCand[MAX_PATH];
		if (fIsNpcDialogue)
		{
			const CHAR8* const exts[2] = { "ogg", "wav" };
			for (size_t i = 0u; i < 2u; ++i)
			{
				const int n = std::snprintf(szCand, sizeof(szCand), "NPC_SPEECH\\%03u%s_%03u.%s",
					static_cast<unsigned>(ubProfileID), variant.szSuffix, static_cast<unsigned>(usQuoteNum), exts[i]);
				if (n > 0 && static_cast<size_t>(n) < sizeof(szCand) && FileExists(szCand))
				{
					if (static_cast<size_t>(n) + 1u <= uiBufSize)
					{
						std::memcpy(szFileName, szCand, static_cast<size_t>(n) + 1u);
						return TRUE;
					}
					return FALSE;
				}
			}
		}
		else
		{
			const CHAR8* const prefixes[2] = { fPreferRussianPrefix ? "r_" : "", "" };
			const size_t prefixCount = fPreferRussianPrefix ? 2u : 1u;
			const CHAR8* const exts[2] = { "ogg", "wav" };
			for (size_t p = 0u; p < prefixCount; ++p)
			{
				for (size_t i = 0u; i < 2u; ++i)
				{
					const int n = std::snprintf(szCand, sizeof(szCand), "SPEECH\\%s%03u%s_%03u.%s",
						prefixes[p], static_cast<unsigned>(ubProfileID), variant.szSuffix, static_cast<unsigned>(usQuoteNum), exts[i]);
					if (n > 0 && static_cast<size_t>(n) < sizeof(szCand) && FileExists(szCand))
					{
						if (static_cast<size_t>(n) + 1u <= uiBufSize)
						{
							std::memcpy(szFileName, szCand, static_cast<size_t>(n) + 1u);
							return TRUE;
						}
						return FALSE;
					}
				}
			}
		}

		// No variant-specific voice clip exists: either silence (new identity) or fall back to base speech.
		if (!variant.fAllowBaseSpeechFallback)
		{
			szFileName[0] = '\0';
			return TRUE;
		}
		return FALSE;
#else
		(void)usQuoteNum;
		(void)fIsNpcDialogue;
		(void)fPreferRussianPrefix;
		if (!variant.fAllowBaseSpeechFallback)
		{
			szFileName[0] = '\0';
			return TRUE;
		}
		return FALSE;
#endif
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

	BOOLEAN ResolveCustomItemImagePath(UINT8 ubGraphicType, ItemImageKind eKind, UINT16 usGraphicNum, CHAR8* szOutPath, UINT32 uiBufSize)
	{
		return gActiveMod->ResolveCustomItemImagePath(ubGraphicType, eKind, usGraphicNum, szOutPath, uiBufSize);
	}

	UINT16 ResolveMapItemId(UINT16 usItem) noexcept
	{
		return gActiveMod->ResolveMapItemId(usItem);
	}

	BOOLEAN MatchesNpcRequiredItem(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem) noexcept
	{
		return gActiveMod->MatchesNpcRequiredItem(ubNPC, sRequiredItem, usGivenItem);
	}
}
