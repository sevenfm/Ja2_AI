#include <cstdio>
#include <cstring>
#include <cwchar>

#include "Feature/Legion2/Legion2CampaignLogic.h"
#include "Feature/Legion2/Legion2Lua.h"
#include "Feature/Legion2/Legion2Runtime.h"
#include "Feature/Legion2/Legion2Xml.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "Feature/CampaignMod/CampaignSlideScreen.h"

#include "Campaign Types.h"
#include "Dialogue Control.h"
#include "Environment.h"
#include "Exit Grids.h"
#include "Explosion Control.h"
#include "FileMan.h"
#include "Game Clock.h"
#include "Game Event Hook.h"
#include "Game Events.h"
#include "gameloop.h"
#include "GameSettings.h"
#include "history.h"
#include "Interface Dialogue.h"
#include "Isometric Utils.h"
#include "Item Types.h"
#include "Items.h"
#include "Keys.h"
#include "LaptopSave.h"
#include "LuaInitNPCs.h"
#include "Map Screen Interface.h"
#include "MessageBoxScreen.h"
#include "NPC.h"
#include "opplist.h"
#include "Overhead.h"
#include "Quests.h"
#include "Random.h"
#include "RenderWorld.h"
#include "SaveLoadMap.h"
#include "ScreenIds.h"
#include "Soldier Control.h"
#include "Soldier Profile.h"
#include "Soldier Tile.h"
#include "Sound Control.h"
#include "strategic.h"
#include "strategicmap.h"
#include "Tactical Save.h"
#include "TeamTurns.h"
#include "TileDat.h"
#include "worlddef.h"
#include "worldman.h"

extern void RecompileLocalMovementCostsFromRadius(INT32 sCentreGridNo, INT8 bRadius);
extern void SetOffBombsByFrequency(UINT8 ubID, INT8 bFrequency);
extern BOOLEAN InARoom(INT32 sGridNo, UINT16* pusRoomNo);
extern void EnterCombatMode(UINT8 ubStartingTeam);
extern void AddJohnsGunShipment(void);
#endif

namespace Legion2
{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	namespace
	{
		// ---- Story & Ending Slide Callbacks (via CampaignSlideScreen) ----
		void EndGameReturnToMainMenu(UINT8)
		{
			SetPendingNewScreen(MAINMENU_SCREEN);
		}

		void LaunchEndGameSlide(const char* szStiPath)
		{
			CampaignMod::SlideConfig cfg = {};
			cfg.szStiPath = szStiPath;
			cfg.uiFrameDelayMs = 400u;
			cfg.uiReturnScreen = MAINMENU_SCREEN;
			cfg.pfnOnFinish = EndGameReturnToMainMenu;
			cfg.ubCallbackExitValue = 0u;
			cfg.fLoopFrames = FALSE;
			CampaignMod::StartSlideScreen(cfg);
		}

		void OnTimeLimitExpiredCallback(UINT8)
		{
			LaunchEndGameSlide("LEGION_DATA\\SC02.STI");
		}

		void OnVictoryCallback(UINT8)
		{
			LaunchEndGameSlide("LEGION_DATA\\SC01.STI");
		}

		void OnDefeatCallback(UINT8)
		{
			LaunchEndGameSlide("LEGION_DATA\\SC03.STI");
		}

		void OnPresidentKilledCallback(UINT8)
		{
			LaunchEndGameSlide("LEGION_DATA\\SC04.STI");
		}

		void ShowKomunikatMessageBox(UINT32 uiKomunikatIdx, MSGBOX_CALLBACK pfnCallback)
		{
			const CHAR16* pMsg = GetKomunikatText(GetRuntime().xmlTables, uiKomunikatIdx);
			if (pMsg != nullptr && pMsg[0] != 0)
			{
				DoScreenIndependantMessageBox(const_cast<STR16>(pMsg), MSG_BOX_FLAG_OK, pfnCallback);
			}
			else if (pfnCallback != nullptr)
			{
				pfnCallback(MSG_BOX_RETURN_OK);
			}
		}

		// ---- Quest Objective Tile Destruction / Sector Alterations (ported from End Game.cpp) ----
		BOOLEAN CheckSectorI15Objective(INT32 sGridNo)
		{
			static const INT32 kGridNos[7] = { 11294, 13000, 11140, 10980, 10820, 10819, 11139 };
			EXITGRID exitGrid;
			if (gWorldSectorX == 9 && gWorldSectorY == MAP_ROW_J && gbWorldSectorZ == 0 && !GetExitGrid(11139, &exitGrid))
			{
				for (int i = 0; i < 7; ++i)
				{
					if (kGridNos[i] == sGridNo) return TRUE;
				}
			}
			return FALSE;
		}

		void ApplySectorI15Change()
		{
			UINT16 usTileIndex = 0u;
			ApplyMapChangesToMapTempFile(TRUE);
			if (GetTileIndexFromTypeSubIndex(FIRSTLARGEEXPDEBRIS, 8, &usTileIndex))
			{
				RemoveStruct(11139, usTileIndex);
			}
			if (GetTileIndexFromTypeSubIndex(FIRSTLARGEEXPDEBRIS, 11, &usTileIndex))
			{
				AddStructToHead(11139, usTileIndex);
			}

			EXITGRID exitGrid = {};
			exitGrid.ubGotoSectorX = 9;
			exitGrid.ubGotoSectorY = MAP_ROW_J;
			exitGrid.ubGotoSectorZ = 1;
			exitGrid.usGridNo = 14204;
			AddExitGridToWorld(11139, &exitGrid);
			gpWorldLevelData[11139].usFlags |= MAPELEMENT_REVEALED;
			ApplyMapChangesToMapTempFile(FALSE);

			gTacticalStatus.uiFlags |= NOHIDE_REDUNDENCY;
			InvalidateWorldRedundency();
			SetRenderFlags(RENDER_FLAG_FULL);
			RecompileLocalMovementCostsFromRadius(11139, 5);
		}

		BOOLEAN CheckSectorH3Objective(INT32 sGridNo)
		{
			static const INT32 kGridNos[7] = { 13957, 13958, 13798, 13638, 13478, 13477, 13797 };
			EXITGRID exitGrid;
			if (gWorldSectorX == 3 && gWorldSectorY == MAP_ROW_H && gbWorldSectorZ == 0 && !GetExitGrid(13797, &exitGrid))
			{
				for (int i = 0; i < 7; ++i)
				{
					if (kGridNos[i] == sGridNo) return TRUE;
				}
			}
			return FALSE;
		}

		void ApplySectorH3Change()
		{
			UINT16 usTileIndex = 0u;
			ApplyMapChangesToMapTempFile(TRUE);
			if (GetTileIndexFromTypeSubIndex(FIRSTLARGEEXPDEBRIS, 8, &usTileIndex))
			{
				RemoveStruct(13797, usTileIndex);
			}
			if (GetTileIndexFromTypeSubIndex(FIRSTLARGEEXPDEBRIS, 11, &usTileIndex))
			{
				AddStructToHead(13797, usTileIndex);
			}

			EXITGRID exitGrid = {};
			exitGrid.ubGotoSectorX = 3;
			exitGrid.ubGotoSectorY = MAP_ROW_H;
			exitGrid.ubGotoSectorZ = 1;
			exitGrid.usGridNo = 20575;
			AddExitGridToWorld(13797, &exitGrid);
			gpWorldLevelData[13797].usFlags |= MAPELEMENT_REVEALED;
			ApplyMapChangesToMapTempFile(FALSE);

			gTacticalStatus.uiFlags |= NOHIDE_REDUNDENCY;
			InvalidateWorldRedundency();
			SetRenderFlags(RENDER_FLAG_FULL);
			RecompileLocalMovementCostsFromRadius(13797, 5);
		}

		BOOLEAN CheckSectorD16Objective(INT32 sGridNo)
		{
			static const INT32 kGridNos[19] = {
				14343, 14498, 14338, 14178, 14023, 14022, 14021,
				14499, 14500, 14020, 14019, 14018, 14501, 14502,
				14503, 14504, 14344, 14184, 14024
			};
			EXITGRID exitGrid;
			if (gWorldSectorX == 16 && gWorldSectorY == MAP_ROW_D && gbWorldSectorZ == 0 && !GetExitGrid(14343, &exitGrid))
			{
				for (int i = 0; i < 19; ++i)
				{
					if (kGridNos[i] == sGridNo) return TRUE;
				}
			}
			return FALSE;
		}

		void ApplySectorD16Change()
		{
			UINT16 usTileIndex = 0u;
			ApplyMapChangesToMapTempFile(TRUE);
			if (GetTileIndexFromTypeSubIndex(SECONDOSTRUCT, 41, &usTileIndex))
			{
				RemoveStruct(14343, usTileIndex);
			}
			if (GetTileIndexFromTypeSubIndex(SECONDOSTRUCT, 50, &usTileIndex))
			{
				AddStructToHead(14343, usTileIndex);
			}

			EXITGRID exitGrid = {};
			exitGrid.ubGotoSectorX = 16;
			exitGrid.ubGotoSectorY = MAP_ROW_D;
			exitGrid.ubGotoSectorZ = 1;
			exitGrid.usGridNo = 19270;
			AddExitGridToWorld(14343, &exitGrid);
			gpWorldLevelData[14343].usFlags |= MAPELEMENT_REVEALED;
			ApplyMapChangesToMapTempFile(FALSE);

			gTacticalStatus.uiFlags |= NOHIDE_REDUNDENCY;
			InvalidateWorldRedundency();
			SetRenderFlags(RENDER_FLAG_FULL);
			RecompileLocalMovementCostsFromRadius(14343, 5);
			RecompileLocalMovementCostsFromRadius(14179, 5);
			RecompileLocalMovementCostsFromRadius(14339, 5);
		}

		void ApplySectorI9Change()
		{
			UINT16 usTileIndex = 0u;
			ApplyMapChangesToMapTempFile(TRUE);
			if (GetTileIndexFromTypeSubIndex(SECONDOSTRUCT, 52, &usTileIndex))
			{
				RemoveStruct(5200, usTileIndex);
			}
			if (GetTileIndexFromTypeSubIndex(SECONDOSTRUCT, 51, &usTileIndex))
			{
				AddStructToHead(5200, usTileIndex);
			}
			gpWorldLevelData[5200].usFlags |= MAPELEMENT_REVEALED;
			ApplyMapChangesToMapTempFile(FALSE);

			gTacticalStatus.uiFlags |= NOHIDE_REDUNDENCY;
			InvalidateWorldRedundency();
			SetRenderFlags(RENDER_FLAG_FULL);
		}

		void ApplySectorC3Change()
		{
			UINT16 usTileIndex = 0u;
			ApplyMapChangesToMapTempFile(TRUE);
			if (GetTileIndexFromTypeSubIndex(ANOTHERDEBRIS, 4, &usTileIndex)) AddStructToHead(15879, usTileIndex);
			if (GetTileIndexFromTypeSubIndex(ANOTHERDEBRIS, 2, &usTileIndex)) AddStructToHead(15878, usTileIndex);
			if (GetTileIndexFromTypeSubIndex(ANOTHERDEBRIS, 1, &usTileIndex)) AddStructToHead(16038, usTileIndex);
			if (GetTileIndexFromTypeSubIndex(ANOTHERDEBRIS, 3, &usTileIndex)) AddStructToHead(16039, usTileIndex);

			PlayJA2Sample(OPEN_STATUE, RATE_11025, HIGHVOLUME, 1, MIDDLEPAN);

			EXITGRID exitGrid = {};
			exitGrid.ubGotoSectorX = 3;
			exitGrid.ubGotoSectorY = MAP_ROW_C;
			exitGrid.ubGotoSectorZ = 1;
			exitGrid.usGridNo = 6000;
			AddExitGridToWorld(15878, &exitGrid);
			AddExitGridToWorld(15879, &exitGrid);
			AddExitGridToWorld(16038, &exitGrid);
			AddExitGridToWorld(16039, &exitGrid);
			gpWorldLevelData[15878].usFlags |= MAPELEMENT_REVEALED;
			ApplyMapChangesToMapTempFile(FALSE);

			gTacticalStatus.uiFlags |= NOHIDE_REDUNDENCY;
			InvalidateWorldRedundency();
			SetRenderFlags(RENDER_FLAG_FULL);
			gLuaGlobal[804].fGlobalLuaBool = TRUE;
		}

		INT32 MapSlotRuleIndexToInvPos(INT32 iSlotCode) noexcept
		{
			switch (iSlotCode)
			{
				case 0: return HELMETPOS;
				case 1: return VESTPOS;
				case 2: return LEGPOS;
				case 3: return HEAD1POS;
				case 4: return HEAD2POS;
				case 5: return HANDPOS;
				case 6: return SECONDHANDPOS;
				default: return -1;
			}
		}

		BOOLEAN EvaluateSlotRule(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem, INT32 iSlotCode, INT32 iRequiredItem, UINT16 usEdtQuote)
		{
			const INT32 iTargetPos = MapSlotRuleIndexToInvPos(iSlotCode);
			if (iTargetPos < 0 || static_cast<UINT32>(iTargetPos) != uiHandPos || iRequiredItem < 0)
			{
				return FALSE;
			}
			const BOOLEAN fRefuse = (usReplaceItem == NOTHING || static_cast<INT32>(usReplaceItem) != iRequiredItem) ? TRUE : FALSE;
			if (fRefuse)
			{
				TacticalCharacterDialogue(pSoldier, usEdtQuote);
				return TRUE;
			}
			return FALSE;
		}

		void AlertSeenCivGroupInSector(SOLDIERTYPE* pTriggerSoldier, UINT8 ubCivGroup, BOOLEAN fSetGlobal100)
		{
			for (UINT8 ubLoop = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubLoop <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubLoop)
			{
				SOLDIERTYPE* pGoon = MercPtrs[ubLoop];
				if (pGoon != nullptr && pGoon->ubCivilianGroup == ubCivGroup && pGoon->bActive && pGoon->bInSector &&
					pGoon->stats.bLife >= OKLIFE && pGoon->aiData.bOppList[pTriggerSoldier->ubID] == SEEN_CURRENTLY)
				{
					MakeCivHostile(pGoon);
					if (fSetGlobal100)
					{
						gLuaGlobal[100].fGlobalLuaBool = TRUE;
					}
					if (!(gTacticalStatus.uiFlags & INCOMBAT))
					{
						EnterCombatMode(pGoon->bTeam);
					}
				}
			}
		}

		void PopulateBillyRevengeTroops()
		{
			UINT8 ubBase = 10u;
			switch (gGameOptions.ubDifficultyLevel)
			{
				case DIF_LEVEL_EASY:   ubBase = 10u; break;
				case DIF_LEVEL_MEDIUM: ubBase = 12u; break;
				case DIF_LEVEL_HARD:   ubBase = 15u; break;
				case DIF_LEVEL_INSANE: ubBase = 20u; break;
				default:               ubBase = 12u; break;
			}
			SectorInfo[SEC_K6].ubNumTroops = static_cast<UINT8>(ubBase + gGameOptions.ubDifficultyLevel + Random(2));
		}
	}

	BOOLEAN HandleCheckFactLogic(UINT16 usFact, UINT8 ubProfileID)
	{
		RunCheckFactScript(usFact, ubProfileID);

		// Legion 2 fact range 369..435 must not fall through to vanilla 1.13's colliding 369..376 switch cases.
		if (usFact >= FACT_BILLY_DEAD && usFact <= FACT_J3_TRAVEL_ALLOWED && usFact != FACT_L2_MOBILE_RESTRICTIONS_VIEWED)
		{
			return TRUE;
		}
		return FALSE;
	}

	BOOLEAN HandleNpcActionLogic(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum)
	{
		// Primary path in Legion 2 v38: scripts\Legion2_HandleNPCDoAction\%03d.lua
		if (RunNpcActionScript(ubTargetNPC, usActionCode, ubQuoteNum))
		{
			return TRUE;
		}

		// C++ fallback for legacy Legion 2 action codes without a .lua override.
		switch (usActionCode)
		{
			case 300: // NPC_ACTION_DOSTAWA
				AddJohnsGunShipment();
				DeleteTalkingMenu();
				return TRUE;

			case 303: // NPC_PRZERYWNIK_LEGION (story cutscene slide)
			{
				CampaignMod::SlideConfig cfg = {};
				cfg.szStiPath = "LEGION_DATA\\SCENA1.STI";
				cfg.uiFrameDelayMs = 300u;
				cfg.uiReturnScreen = GAME_SCREEN;
				cfg.pfnOnFinish = nullptr;
				cfg.fLoopFrames = TRUE;
				CampaignMod::StartSlideScreen(cfg);
				return TRUE;
			}

			case 304: // NPC_DAJCIE_TU_JAKAS_MUZYCZKE_LEGION
			{
				if (FileExists(const_cast<STR>("Legion_data\\sample.wav")))
				{
					PlayJA2StreamingSampleFromFile(const_cast<STR>("Legion_data\\sample.wav"), RATE_11025, 700, 1, MIDDLEPAN, nullptr);
				}
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubTargetNPC, FALSE);
				if (pSoldier != nullptr)
				{
					pSoldier->ubCivilianGroup = UNNAMED_CIV_GROUP_230;
					GetRuntime().saveState.ubAtakSektor[static_cast<UINT8>(SECTOR(gWorldSectorX, gWorldSectorY))][UNNAMED_CIV_GROUP_230] = CIV_GROUP_HOSTILE;
					if (gTacticalStatus.fCivGroupHostile[UNNAMED_CIV_GROUP_230] == CIV_GROUP_NEUTRAL)
					{
						CivilianGroupMemberChangesSides(pSoldier);
					}
					else
					{
						MakeCivHostile(pSoldier);
					}
					DeleteTalkingMenu();
				}
				SOLDIERTYPE* pTony = FindSoldierByProfileID(TONY, FALSE);
				if (pTony != nullptr)
				{
					MakeCivHostile(pTony);
				}
				return TRUE;
			}

			case 314: // NPC_ACTION_LECI_DO_PREZYDENTA (victory ending)
				OnVictoryCallback(0u);
				return TRUE;

			default:
				break;
		}

		return FALSE;
	}

	BOOLEAN HandleStrategicEventLogic(STRATEGICEVENT* pEvent)
	{
		if (pEvent == nullptr)
		{
			return FALSE;
		}

		const Legion2Runtime& rt = GetRuntime();
		if (pEvent->ubCallbackID == EVENT_DAY_LIMIT_END)
		{
			if (gLuaGlobal[22].fGlobalLuaBool == FALSE && rt.saveState.ubGameEndDay < GAME_END_DAY_UNLIMITED)
			{
				ShowKomunikatMessageBox(14u, OnTimeLimitExpiredCallback);
			}
			return TRUE;
		}

		if (pEvent->ubCallbackID >= EVENT_FIRST_LUA)
		{
			return RunStrategicEventScript(
				pEvent->ubCallbackID,
				pEvent->uiTimeStamp,
				pEvent->uiTimeOffset,
				pEvent->ubEventType,
				pEvent->ubFlags,
				pEvent->uiParam);
		}

		return FALSE;
	}

	BOOLEAN GetCustomHistoryTextLogic(UINT8 ubCode, UINT8, INT16, INT16, STR16 pBuf, UINT32 uiBufChars)
	{
		if (pBuf == nullptr || uiBufChars == 0u)
		{
			return FALSE;
		}

		if (ubCode >= HISTORY_OFFICER_KILL && ubCode <= HISTORY_LEGION2_LAST)
		{
			const UINT32 uiIdx = static_cast<UINT32>(ubCode - HISTORY_OFFICER_KILL);
			const CHAR16* pText = GetHistoryText(GetRuntime().xmlTables, uiIdx);
			if (pText != nullptr)
			{
				std::wcsncpy(pBuf, pText, uiBufChars - 1u);
				pBuf[uiBufChars - 1u] = 0;
				return TRUE;
			}
		}
		return FALSE;
	}

	BOOLEAN ResolveCivQuoteFileLogic(UINT16 ubCivQuoteID, CHAR8* szFileName, UINT32 uiBufSize)
	{
		if (szFileName == nullptr || uiBufSize == 0u)
		{
			return FALSE;
		}

		const char* szOverride = nullptr;
		if (gWorldSectorX == 15 && gWorldSectorY == MAP_ROW_P && gbWorldSectorZ == 0 &&
			StrategicMap[CALCULATE_STRATEGIC_INDEX(15, MAP_ROW_P)].fEnemyControlled)
		{
			szOverride = "NPCDATA\\ALT_P15_GROUP.EDT";
		}
		else if (ubCivQuoteID == 7u && CheckFact(FACT_ASH_DEAD, 0) &&
			gWorldSectorX == 4 && gWorldSectorY == MAP_ROW_B && gbWorldSectorZ == 0)
		{
			szOverride = "NPCDATA\\ALT_B4_GROUP.EDT";
		}

		if (szOverride != nullptr && FileExists(const_cast<STR>(szOverride)))
		{
			std::strncpy(szFileName, szOverride, uiBufSize - 1u);
			szFileName[uiBufSize - 1u] = '\0';
			return TRUE;
		}
		return FALSE;
	}

	BOOLEAN HandleRefusedSlotItemLogic(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem)
	{
		if (pSoldier == nullptr || pSoldier->ubProfile >= MAX_PROFILES)
		{
			return FALSE;
		}

		const SlotRule& rule = GetRuntime().slotRules[pSoldier->ubProfile];
		if (EvaluateSlotRule(pSoldier, uiHandPos, usReplaceItem, rule.iSlotA, rule.iItemA, rule.usEdtQuoteA))
		{
			return TRUE;
		}
		if (EvaluateSlotRule(pSoldier, uiHandPos, usReplaceItem, rule.iSlotB, rule.iItemB, rule.usEdtQuoteB))
		{
			return TRUE;
		}
		return FALSE;
	}

	BOOLEAN HandleCustomItemUseLogic(SOLDIERTYPE* pSoldier, INT32, INT8, UINT16 usHandItem)
	{
		if (pSoldier == nullptr)
		{
			return FALSE;
		}

		UINT16 usRoom = 0u;
		if (usHandItem == 4515u) // Remote / pilot quest item
		{
			if (gWorldSectorX == 12 && gWorldSectorY == MAP_ROW_G && gbWorldSectorZ == 0)
			{
				if (InARoom(pSoldier->sGridNo, &usRoom))
				{
					if (usRoom == 9u && FileExists(const_cast<STR>("Legion_data\\sample.wav")))
					{
						PlayJA2StreamingSampleFromFile(const_cast<STR>("Legion_data\\sample.wav"), RATE_11025, 700, 1, MIDDLEPAN, nullptr);
						return TRUE;
					}
					if (usRoom == 41u)
					{
						TeleportSoldier(pSoldier, 15430, TRUE);
						return TRUE;
					}
					if (usRoom == 40u)
					{
						TeleportSoldier(pSoldier, 8104, TRUE);
						return TRUE;
					}
				}
			}
			else if (gWorldSectorX == 16 && gWorldSectorY == MAP_ROW_A && gbWorldSectorZ == 2)
			{
				if (InARoom(pSoldier->sGridNo, &usRoom) && usRoom == 94u)
				{
					TeleportSoldier(pSoldier, 12980, TRUE);
					return TRUE;
				}
			}
			else if (gWorldSectorX == 3 && gWorldSectorY == MAP_ROW_C && gbWorldSectorZ == 0 && gLuaGlobal[804].fGlobalLuaBool == FALSE)
			{
				if (InARoom(pSoldier->sGridNo, &usRoom) && usRoom == 8u)
				{
					ApplySectorC3Change();
					return TRUE;
				}
			}
			return TRUE;
		}

		if (usHandItem == REMOTETRIGGER)
		{
			if (gWorldSectorX == 9 && gWorldSectorY == MAP_ROW_I && gbWorldSectorZ == 1)
			{
				if (InARoom(pSoldier->sGridNo, &usRoom) && usRoom == 31u)
				{
					ApplySectorI9Change();
					SetOffBombsByFrequency(pSoldier->ubID, FIRST_MAP_PLACED_FREQUENCY + 1);
					return TRUE;
				}
			}
			else if (gWorldSectorX == 3 && gWorldSectorY == MAP_ROW_C && gbWorldSectorZ == 0 && gLuaGlobal[804].fGlobalLuaBool == FALSE)
			{
				if (InARoom(pSoldier->sGridNo, &usRoom) && usRoom == 8u)
				{
					SetOffBombsByFrequency(pSoldier->ubID, FIRST_MAP_PLACED_FREQUENCY + 1);
					return TRUE;
				}
			}
		}

		if (usHandItem == 4516u) // Walkman quest item
		{
			if (FileExists(const_cast<STR>("Legion_data\\sample.wav")))
			{
				PlayJA2StreamingSampleFromFile(const_cast<STR>("Legion_data\\sample.wav"), RATE_11025, 700, 1, MIDDLEPAN, nullptr);
			}
			return TRUE;
		}

		return FALSE;
	}

	BOOLEAN HandleExplosionAtGridNoLogic(INT32 sGridNo, UINT32 uiDist)
	{
		if (uiDist <= 1u)
		{
			if (CheckSectorI15Objective(sGridNo))
			{
				ApplySectorI15Change();
				return TRUE;
			}
			if (CheckSectorH3Objective(sGridNo))
			{
				ApplySectorH3Change();
				return TRUE;
			}
			if (CheckSectorD16Objective(sGridNo))
			{
				ApplySectorD16Change();
				return TRUE;
			}
		}
		return FALSE;
	}

	BOOLEAN ResolveAltMapSuffixLogic(INT16 sMapX, INT16 sMapY, INT8 bSectorZ, CHAR8* szExtension, UINT32 uiBufSize)
	{
		if (bSectorZ != 0 || szExtension == nullptr || uiBufSize < 3u || sMapX < 1 || sMapX > 16 || sMapY < 1 || sMapY > 16)
		{
			return FALSE;
		}
		const UINT8 ubSec = static_cast<UINT8>(SECTOR(sMapX, sMapY));
		if (GetRuntime().saveState.ubAltNewSectors[ubSec] != 0u)
		{
			std::strncpy(szExtension, "_a", uiBufSize - 1u);
			szExtension[uiBufSize - 1u] = '\0';
			return TRUE;
		}
		return FALSE;
	}

	void OnProfilesLoadedLogic()
	{
		const Legion2XmlTables& tables = GetRuntime().xmlTables;
		for (size_t i = 0u; i < tables.mercNames.size(); ++i)
		{
			const MercNameEntry& entry = tables.mercNames[i];
			if (entry.sProfileId >= 0 && entry.sProfileId < NUM_PROFILES)
			{
				if (entry.szName[0] != 0)
				{
					std::wcsncpy(gMercProfiles[entry.sProfileId].zName, entry.szName, NAME_LENGTH - 1);
					gMercProfiles[entry.sProfileId].zName[NAME_LENGTH - 1] = 0;
				}
				if (entry.szNickName[0] != 0)
				{
					std::wcsncpy(gMercProfiles[entry.sProfileId].zNickname, entry.szNickName, NICKNAME_LENGTH - 1);
					gMercProfiles[entry.sProfileId].zNickname[NICKNAME_LENGTH - 1] = 0;
				}
			}
		}
	}

	void OnSectorEnteredLogic(INT16 sMapX, INT16 sMapY, INT8 bSectorZ)
	{
		if (bSectorZ != 0 || sMapX < 1 || sMapX > 16 || sMapY < 1 || sMapY > 16)
		{
			return;
		}

		// Sync per-sector civ group hostility from Legion2SaveState into gTacticalStatus.
		const UINT8 ubSec = static_cast<UINT8>(SECTOR(sMapX, sMapY));
		const Legion2SaveState& st = GetRuntime().saveState;
		const UINT32 uiLimit = (NUM_CIV_GROUPS < MAX_CIV_GROUPS) ? static_cast<UINT32>(NUM_CIV_GROUPS) : MAX_CIV_GROUPS;
		for (UINT32 g = 1u; g < uiLimit; ++g)
		{
			if (st.ubAtakSektor[ubSec][g] >= CIV_GROUP_WILL_BECOME_HOSTILE)
			{
				gTacticalStatus.fCivGroupHostile[g] = st.ubAtakSektor[ubSec][g];
			}
		}
	}

	void OnSoldierDeathLogic(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return;
		}

		const UINT8 ubProf = pSoldier->ubProfile;
		if (ubProf == PROFILE_BILLY) // Markus (143)
		{
			gLuaGlobal[10].fGlobalLuaBool = TRUE;
			gLuaGlobal[11].fGlobalLuaBool = TRUE;
		}
		else if (ubProf == PROFILE_CHRIS) // 144
		{
			gLuaGlobal[12].fGlobalLuaBool = TRUE;
		}
		else if (ubProf == BILLY)
		{
			EndQuest(QUEST_WARTOWNIA, 8, MAP_ROW_K);
			SetFactTrue(FACT_BILLY_DEAD);
			AddHistoryToPlayersLog(HISTORY_OFFICER_KILL, SEC_K8, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY);
			PopulateBillyRevengeTroops();
		}
		else if (ubProf == CHRIS)
		{
			gLuaGlobal[25].fGlobalLuaBool = TRUE;
			SetFactTrue(FACT_CHRIS_ZABITY);
			EndQuest(3, gWorldSectorX, gWorldSectorY);
			if (gubQuest[2] == QUESTNOTSTARTED)
			{
				gMercProfiles[KINGPIN].sSectorX = 1;
				gMercProfiles[KINGPIN].sSectorY = MAP_ROW_A;
				gMercProfiles[KINGPIN].bSectorZ = 0;
				gMercProfiles[KINGPIN].ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
				ChangeNpcToDifferentSector(KINGPIN, 1, MAP_ROW_A, 0);
			}
		}
		else if (ubProf == PROFILE_FACE_SWAP_NPC) // 60 drops quest bear + photo
		{
			OBJECTTYPE obj;
			if (CreateItem(4524, 100, &obj)) AutoPlaceObject(pSoldier, &obj, TRUE);
			if (CreateItem(4503, 100, &obj)) AutoPlaceObject(pSoldier, &obj, TRUE);
		}
		else if (ubProf == GORDON)
		{
			SOLDIERTYPE* pAlex = FindSoldierByProfileID(57, FALSE);
			if (pAlex != nullptr)
			{
				TacticalCharacterDialogue(pAlex, 92);
			}
		}
		else if (ubProf == DARREL)
		{
			if (gubQuest[QUEST_CHITZENA_IDOL] != QUESTDONE)
			{
				OBJECTTYPE obj;
				if (CreateItem(4522, 100, &obj)) AutoPlaceObject(pSoldier, &obj, TRUE);
			}
		}
		else if (ubProf == 140)
		{
			OBJECTTYPE key;
			CreateKeyObject(&key, 1, 8);
			AutoPlaceObject(pSoldier, &key, TRUE);
		}
		else if (ubProf == 121) // Jax
		{
			if (CheckFact(FACT_JAX_DEAD, 0))
			{
				gTacticalStatus.fCivGroupHostile[UNNAMED_CIV_GROUP_47] = CIV_GROUP_HOSTILE;
				for (UINT8 ubId = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubId <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubId)
				{
					SOLDIERTYPE* pCiv = MercPtrs[ubId];
					if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->ubCivilianGroup == UNNAMED_CIV_GROUP_47)
					{
						pCiv->aiData.bOrders = SEEKENEMY;
						pCiv->aiData.bAttitude = AGGRESSIVE;
						MakeCivHostile(pCiv);
					}
				}
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					EnterCombatMode(CIV_TEAM);
				}
			}
		}
		else if (ubProf == MARIA)
		{
			ShowKomunikatMessageBox(9u, OnDefeatCallback);
		}
		else if (ubProf == OLIVER)
		{
			ShowKomunikatMessageBox(12u, OnPresidentKilledCallback);
		}
	}

	void OnSoldierSeenLogic(SOLDIERTYPE* pObserver, SOLDIERTYPE* pSeen)
	{
		if (pObserver == nullptr || pSeen == nullptr)
		{
			return;
		}

		// Mirror hostility into AtakSektor2 when a hostile civ group sees the player.
		if (pObserver->bTeam == CIV_TEAM &&
			pObserver->ubCivilianGroup > NON_CIV_GROUP &&
			pObserver->ubCivilianGroup < NUM_CIV_GROUPS &&
			pObserver->ubCivilianGroup < MAX_CIV_GROUPS)
		{
			if (gTacticalStatus.fCivGroupHostile[pObserver->ubCivilianGroup] >= CIV_GROUP_HOSTILE)
			{
				const UINT8 ubSec = static_cast<UINT8>(SECTOR(gWorldSectorX, gWorldSectorY));
				GetRuntime().saveState.ubAtakSektor[ubSec][pObserver->ubCivilianGroup] = CIV_GROUP_HOSTILE;
			}
		}

		// Group 107 (border guards) reacts to drawn firearm or rooftop intrusion.
		if (pObserver->ubCivilianGroup == UNNAMED_CIV_GROUP_107 && pSeen->bTeam == OUR_TEAM)
		{
			const UINT16 usHandItem = pSeen->inv[HANDPOS].exists() ? pSeen->inv[HANDPOS].usItem : NOTHING;
			const BOOLEAN fGunInHand = (usHandItem < MAXITEMS && Item[usHandItem].usItemClass == IC_GUN) ? TRUE : FALSE;
			if (fGunInHand || pSeen->pathing.bLevel == 1)
			{
				const UINT8 ubSec = static_cast<UINT8>(SECTOR(gWorldSectorX, gWorldSectorY));
				GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_107] = CIV_GROUP_HOSTILE;
				MakeCivHostile(pObserver);
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					EnterCombatMode(pObserver->bTeam);
				}
			}
		}
	}

	void OnDoorTouchedLogic(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return;
		}

		const INT32* g = GetRuntime().options.iDoorGridno;
		if (gWorldSectorX == 15 && gWorldSectorY == MAP_ROW_J && gbWorldSectorZ == 0 &&
			(pSoldier->sGridNo == g[0] || pSoldier->sGridNo == g[1]))
		{
			AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_48, FALSE);
		}

		if (gubQuest[QUEST_SIERZANT] != QUESTDONE &&
			gWorldSectorX == 12 && gWorldSectorY == MAP_ROW_G && gbWorldSectorZ == 0)
		{
			if (pSoldier->sGridNo == g[2] || pSoldier->sGridNo == g[3] ||
				pSoldier->sGridNo == g[4] || pSoldier->sGridNo == g[5] ||
				PythSpacesAway(pSoldier->sGridNo, g[6]) < 4)
			{
				AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_230, TRUE);
			}
		}

		if (gWorldSectorX == 10 && gWorldSectorY == MAP_ROW_O && gbWorldSectorZ == 0 &&
			(pSoldier->sGridNo == g[7] || pSoldier->sGridNo == g[8]))
		{
			AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_48, FALSE);
		}
	}

	BOOLEAN IsLaptopAccessibleLogic() noexcept
	{
		const Legion2Runtime& rt = GetRuntime();
		if (!rt.options.fLaptopItemEnabled)
		{
			return TRUE;
		}

		// Allow initial Laptop access before any merc has been hired (so player can hire their starting team).
		if (rt.saveState.ubLaptopEnabled != 0u || !gfAtLeastOneMercWasHired)
		{
			return TRUE;
		}

		if (rt.saveState.ubLaptopRandomBroken != 0u)
		{
			return FALSE;
		}

		// Require at least one conscious player merc on the surface (bSectorZ == 0) holding a working Laptop item (> 10%).
		const UINT16 usLaptopItem = rt.options.usLaptopItemId;
		for (INT32 id = gTacticalStatus.Team[OUR_TEAM].bFirstID; id <= gTacticalStatus.Team[OUR_TEAM].bLastID; ++id)
		{
			SOLDIERTYPE* pMerc = MercPtrs[id];
			if (pMerc == nullptr || !pMerc->bActive || pMerc->stats.bLife < OKLIFE || pMerc->bSectorZ != 0)
			{
				continue;
			}
			const INT8 bSlot = FindObj(pMerc, usLaptopItem);
			if (bSlot != NO_SLOT && pMerc->inv[bSlot].exists() && pMerc->inv[bSlot][0]->data.objectStatus > 10)
			{
				return TRUE;
			}
		}
		return FALSE;
	}

	BOOLEAN CanReceiveNewEmailLogic() noexcept
	{
		const Legion2Runtime& rt = GetRuntime();
		if (!rt.options.fLaptopItemEnabled)
		{
			return TRUE;
		}
		if (rt.saveState.ubLaptopRandomBroken != 0u)
		{
			return FALSE;
		}
		if (gbWorldSectorZ > 0 && !IsLaptopAccessibleLogic())
		{
			return FALSE;
		}
		return TRUE;
	}

	BOOLEAN OnFirstMercHiredLogic(SOLDIERTYPE* pSoldier)
	{
		Legion2Runtime& rt = GetRuntime();
		// Disable initial free-access flag once first merc is hired.
		rt.saveState.ubLaptopEnabled = 0u;

		if (pSoldier != nullptr && rt.options.fLaptopItemEnabled && rt.options.fAddLaptopItemToHireMerc)
		{
			OBJECTTYPE laptopObj;
			if (CreateItem(rt.options.usLaptopItemId, 100, &laptopObj))
			{
				if (!AutoPlaceObject(pSoldier, &laptopObj, FALSE))
				{
					for (INT8 bSlot = BIGPOCKSTART; bSlot < NUM_INV_SLOTS; ++bSlot)
					{
						if (!pSoldier->inv[bSlot].exists())
						{
							pSoldier->inv[bSlot] = laptopObj;
							break;
						}
					}
				}
			}
		}

		// Return TRUE to skip vanilla Enrico's LETTER in Legion 2.
		return TRUE;
	}

	BOOLEAN ResolveSeveredHeadItemLogic(UINT8 ubProfileID, UINT16* pusHeadItem) noexcept
	{
		if (ubProfileID == PROFILE_SERGEANT && pusHeadItem != nullptr)
		{
			*pusHeadItem = ITEM_SERGEANT_HEAD;
			return TRUE;
		}
		return FALSE;
	}

	BOOLEAN ResolvePortraitOverrideLogic(UINT8, INT32 iFaceFileID, BOOLEAN fBigFace, CHAR8* szFileName, UINT32 uiBufSize)
	{
		if (szFileName == nullptr || uiBufSize == 0u)
		{
			return FALSE;
		}
		if (iFaceFileID == PROFILE_FACE_SWAP_NPC && gLuaGlobal[426].fGlobalLuaBool == TRUE)
		{
			const char* szCand = fBigFace ? "FACES\\b60_new" : "FACES\\60_new";
			char szCheck[MAX_PATH];
			std::snprintf(szCheck, sizeof(szCheck), "%s.sti", szCand);
			if (FileExists(szCheck))
			{
				std::strncpy(szFileName, szCand, uiBufSize - 1u);
				szFileName[uiBufSize - 1u] = '\0';
				return TRUE;
			}
		}
		return FALSE;
	}

	BOOLEAN ResolveCustomDialogueFileLogic(UINT8 ubProfileID, UINT16, BOOLEAN fWavFile, CHAR8* szFileName, UINT32 uiBufSize)
	{
		if (fWavFile || szFileName == nullptr || uiBufSize == 0u)
		{
			return FALSE;
		}
		if (GetRuntime().uiActiveCustomDialogueProfile == ubProfileID)
		{
			char szCand[MAX_PATH];
			std::snprintf(szCand, sizeof(szCand), "MERCEDT\\Legion2_%03u.EDT", static_cast<unsigned>(ubProfileID));
			if (FileExists(szCand))
			{
				std::strncpy(szFileName, szCand, uiBufSize - 1u);
				szFileName[uiBufSize - 1u] = '\0';
				return TRUE;
			}
		}
		return FALSE;
	}

	void ApplyNpcRecordOverrideLogic(UINT8 ubNPC, UINT8 ubRecord, void* pQuoteInfo)
	{
		if (pQuoteInfo == nullptr || ubNPC >= MAX_PROFILES || ubRecord >= MAX_NPC_RECORDS)
		{
			return;
		}
		const NpcQuoteOverride& ov = GetRuntime().npcOverrides[ubNPC][ubRecord];
		if (!ov.fActive)
		{
			return;
		}

		NPCQuoteInfo* pDst = static_cast<NPCQuoteInfo*>(pQuoteInfo);
		pDst->fFlags = ov.fFlags;
		pDst->sRequiredItem = ov.sRequiredItem;
		pDst->sRequiredGridNo = ov.sRequiredGridNo;
		pDst->usFactMustBeTrue = ov.usFactMustBeTrue;
		pDst->usFactMustBeFalse = ov.usFactMustBeFalse;
		pDst->ubQuest = ov.ubQuest;
		pDst->ubFirstDay = ov.ubFirstDay;
		pDst->ubLastDay = ov.ubLastDay;
		pDst->ubApproachRequired = ov.ubApproachRequired;
		pDst->ubOpinionRequired = ov.ubOpinionRequired;
		pDst->ubQuoteNum = ov.ubQuoteNum;
		pDst->ubNumQuotes = ov.ubNumQuotes;
		pDst->ubStartQuest = ov.ubStartQuest;
		pDst->ubEndQuest = ov.ubEndQuest;
		pDst->ubTriggerNPC = ov.ubTriggerNPC;
		pDst->ubTriggerNPCRec = ov.ubTriggerNPCRec;
		pDst->usSetFactTrue = ov.usSetFactTrue;
		pDst->usGiftItem = ov.usGiftItem;
		pDst->usGoToGridNo = ov.usGoToGridno;
		pDst->sActionData = ov.sActionData;
	}

	BOOLEAN CanTravelToSectorLogic(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN, CHAR16* szDenyMsg, UINT32 uiBufChars)
	{
		if (bSectorZ != 0)
		{
			return TRUE;
		}

		const Legion2Options& opt = GetRuntime().options;
		BOOLEAN fBlocked = FALSE;
		UINT32 uiMsgIdx = 0u;

		if (sSectorX == 3 && sSectorY == MAP_ROW_L && opt.fTravelRestrictL3 && !CheckFact(FACT_L3_TRAVEL_ALLOWED, 0))
		{
			fBlocked = TRUE;
			uiMsgIdx = 24u;
		}
		else if (sSectorX == 3 && sSectorY == MAP_ROW_K && opt.fTravelRestrictK3 && !CheckFact(FACT_K3_TRAVEL_ALLOWED, 0))
		{
			fBlocked = TRUE;
			uiMsgIdx = 25u;
		}
		else if (sSectorX == 3 && sSectorY == MAP_ROW_M && opt.fTravelRestrictM3 && !CheckFact(FACT_M3_TRAVEL_ALLOWED, 0))
		{
			fBlocked = TRUE;
			uiMsgIdx = 26u;
		}
		else if (sSectorX == 1 && sSectorY == MAP_ROW_L && opt.fTravelRestrictL1 && !CheckFact(FACT_L1_TRAVEL_ALLOWED, 0))
		{
			fBlocked = TRUE;
			uiMsgIdx = 27u;
		}
		else if (sSectorX == 3 && sSectorY == MAP_ROW_J && opt.fTravelRestrictJ3 && !CheckFact(FACT_J3_TRAVEL_ALLOWED, 0))
		{
			fBlocked = TRUE;
			uiMsgIdx = 28u;
		}

		if (fBlocked)
		{
			if (szDenyMsg != nullptr && uiBufChars > 0u)
			{
				const CHAR16* pMsg = GetKomunikatText(GetRuntime().xmlTables, uiMsgIdx);
				if (pMsg != nullptr)
				{
					std::wcsncpy(szDenyMsg, pMsg, uiBufChars - 1u);
					szDenyMsg[uiBufChars - 1u] = 0;
				}
			}
			return FALSE;
		}
		return TRUE;
	}

	BOOLEAN GetCustomCreatureLairSectorLogic(UINT8* pubSector, UINT8* pubSectorZ, INT32* piLairID) noexcept
	{
		if (!GetRuntime().options.fCreatureG5B1)
		{
			return FALSE;
		}
		if (pubSector != nullptr) *pubSector = SEC_G5;
		if (pubSectorZ != nullptr) *pubSectorZ = 1u;
		if (piLairID != nullptr) *piLairID = 5;
		return TRUE;
	}
#else
	BOOLEAN HandleCheckFactLogic(UINT16, UINT8) { return FALSE; }
	BOOLEAN HandleNpcActionLogic(UINT8, UINT16, UINT8) { return FALSE; }
	BOOLEAN HandleStrategicEventLogic(STRATEGICEVENT*) { return FALSE; }
	BOOLEAN GetCustomHistoryTextLogic(UINT8, UINT8, INT16, INT16, STR16, UINT32) { return FALSE; }
	BOOLEAN ResolveCivQuoteFileLogic(UINT16, CHAR8*, UINT32) { return FALSE; }
	BOOLEAN HandleRefusedSlotItemLogic(SOLDIERTYPE*, UINT32, UINT16) { return FALSE; }
	BOOLEAN HandleCustomItemUseLogic(SOLDIERTYPE*, INT32, INT8, UINT16) { return FALSE; }
	BOOLEAN HandleExplosionAtGridNoLogic(INT32, UINT32) { return FALSE; }
	BOOLEAN ResolveAltMapSuffixLogic(INT16, INT16, INT8, CHAR8*, UINT32) { return FALSE; }
	void OnProfilesLoadedLogic() {}
	void OnSectorEnteredLogic(INT16, INT16, INT8) {}
	void OnSoldierDeathLogic(SOLDIERTYPE*) {}
	void OnSoldierSeenLogic(SOLDIERTYPE*, SOLDIERTYPE*) {}
	void OnDoorTouchedLogic(SOLDIERTYPE*) {}
	BOOLEAN IsLaptopAccessibleLogic() noexcept { return TRUE; }
	BOOLEAN CanReceiveNewEmailLogic() noexcept { return TRUE; }
	BOOLEAN OnFirstMercHiredLogic(SOLDIERTYPE*) { return FALSE; }
	BOOLEAN ResolveSeveredHeadItemLogic(UINT8, UINT16*) noexcept { return FALSE; }
	BOOLEAN ResolvePortraitOverrideLogic(UINT8, INT32, BOOLEAN, CHAR8*, UINT32) { return FALSE; }
	BOOLEAN ResolveCustomDialogueFileLogic(UINT8, UINT16, BOOLEAN, CHAR8*, UINT32) { return FALSE; }
	void ApplyNpcRecordOverrideLogic(UINT8, UINT8, void*) {}
	BOOLEAN CanTravelToSectorLogic(INT16, INT16, INT8, BOOLEAN, CHAR16*, UINT32) { return TRUE; }
	BOOLEAN GetCustomCreatureLairSectorLogic(UINT8*, UINT8*, INT32*) noexcept { return FALSE; }
#endif
}
