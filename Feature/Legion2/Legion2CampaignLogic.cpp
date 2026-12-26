#include <cstdio>
#include <cstring>
#include <cwchar>

#include "Feature/Legion2/Legion2CampaignLogic.h"
#include "Feature/Legion2/Legion2Lua.h"
#include "Feature/Legion2/Legion2Runtime.h"
#include "Feature/Legion2/Legion2Xml.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "Feature/CampaignMod/CampaignSlideScreen.h"

#include "ai.h"
#include "Campaign Types.h"
#include "Dialogue Control.h"
#include "Environment.h"
#include "Exit Grids.h"
#include "Explosion Control.h"
#include "Fade Screen.h"
#include "FileMan.h"
#include "Game Clock.h"
#include "Game Event Hook.h"
#include "Game Events.h"
#include "gameloop.h"
#include "GameSettings.h"
#include "Handle Items.h"
#include "history.h"
#include "Interface Dialogue.h"
#include "Isometric Utils.h"
#include "Item Types.h"
#include "Items.h"
#include "Keys.h"
#include "LaptopSave.h"
#include "LuaInitNPCs.h"
#include "Map Screen Interface.h"
#include "Message.h"
#include "MessageBoxScreen.h"
#include "NPC.h"
#include "opplist.h"
#include "Overhead.h"
#include "PreBattle Interface.h"
#include "Quests.h"
#include "Random.h"
#include "RenderWorld.h"
#include "SaveLoadMap.h"
#include "ScreenIds.h"
#include "Soldier Control.h"
#include "Soldier Profile.h"
#include "Soldier Tile.h"
#include "Sound Control.h"
#include "Squads.h"
#include "strategic.h"
#include "Strategic Movement.h"
#include "strategicmap.h"
#include "Tactical Save.h"
#include "TeamTurns.h"
#include "Text.h"
#include "TileDat.h"
#include "worlddef.h"
#include "worldman.h"

extern void RecompileLocalMovementCostsFromRadius(INT32 sCentreGridNo, INT8 bRadius);
extern void SetOffBombsByFrequency(UINT8 ubID, INT8 bFrequency);
extern BOOLEAN InARoom(INT32 sGridNo, UINT16* pusRoomNo);
extern void EnterCombatMode(UINT8 ubStartingTeam);
extern void AddJohnsGunShipment(void);
extern BOOLEAN PlayerTeamFull(void);
extern BOOLEAN UnRecruitEPC(UINT8 ubCharNum);
extern BOOLEAN RecruitRPC(UINT8 ubCharNum);
extern void HandleNPCDoAction(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum);
extern INT32 ClosestPC(SOLDIERTYPE* pSoldier, INT32* psDistance);
extern OBJECTTYPE gTempObject;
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

		// GridNo tables from Legion 2 Interface Dialogue.cpp (plane, river crossings, P15 villagers).
		const INT16 kPlaneEnterGridNos[] = {
			12208, 12850, 13327, 13482, 13159, 12198,
			11122, 11116, 11117, 11118, 11119, 11120,
			11130, 11140, 11150, 11160, 11170, 11190, 11140
		};
		const INT16 kBoatSouthGridNos[] = {
			10939, 11099, 11259, 11260, 11100, 10940,
			10941, 11101, 11261, 11262, 11102, 10942,
			10943, 11103, 11263, 11264, 11104, 10944
		};
		const INT16 kBoatNorthGridNos[] = {
			14030, 14190, 14350, 14349, 14189, 14029,
			14028, 14188, 14348, 14347, 14187, 14027,
			14026, 14186, 14185, 14346, 14025, 14185
		};
		const INT16 kNpcP15GridNos[] = {
			11007, 12766, 15316, 15137, 14986, 12113
		};

		// Fade-out callback for Alex recruitment (spawns vehicle tile at 12617).
		void OnAlexTruckFadeOutDone()
		{
			UINT16 usTileIndex = 0u;
			ApplyMapChangesToMapTempFile(TRUE);
			GetTileIndexFromTypeSubIndex(FIRSTVEHICLE1, 1, &usTileIndex);
			AddStructToHead(12617, usTileIndex);
			ApplyMapChangesToMapTempFile(FALSE);

			gTacticalStatus.uiFlags |= NOHIDE_REDUNDENCY;
			InvalidateWorldRedundency();
			SetRenderFlags(RENDER_FLAG_FULL);
		}

		// Move all active mercs in the current squad to a target sector with custom insertion gridnos.
		void TransportCurrentSquadToSector(INT16 sDestX, INT16 sDestY, INT8 bDestZ, const INT16* pGridNos, UINT32 uiMaxGridNos, UINT8 ubAlsoMoveNpcProfile)
		{
			UINT32 uiNumDone = 0u;
			const INT32 iSquad = CurrentSquad();
			for (INT32 cnt = gTacticalStatus.Team[OUR_TEAM].bFirstID; cnt <= gTacticalStatus.Team[OUR_TEAM].bLastID; ++cnt)
			{
				SOLDIERTYPE* pSoldier = MercPtrs[cnt];
				if (pSoldier != nullptr && pSoldier->bActive && pSoldier->stats.bLife >= OKLIFE && pSoldier->bInSector && pSoldier->bAssignment == iSquad)
				{
					gfTacticalTraversal = TRUE;
					SetGroupSectorValue(sDestX, sDestY, bDestZ, pSoldier->ubGroupID);
					if (uiNumDone < uiMaxGridNos)
					{
						pSoldier->sSectorX = sDestX;
						pSoldier->sSectorY = sDestY;
						pSoldier->bSectorZ = bDestZ;
						pSoldier->ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
						pSoldier->usStrategicInsertionData = pGridNos[uiNumDone];
					}
					++uiNumDone;
				}
			}

			if (ubAlsoMoveNpcProfile < NUM_PROFILES)
			{
				ChangeNpcToDifferentSector(ubAlsoMoveNpcProfile, static_cast<UINT8>(sDestX), static_cast<UINT8>(sDestY), static_cast<UINT8>(bDestZ));
			}

			FadeOutGameScreen();
			SetCurrentWorldSector(sDestX, sDestY, bDestZ);

			gfTacticalTraversal = FALSE;
			gpTacticalTraversalGroup = nullptr;
			gpTacticalTraversalChosenSoldier = nullptr;

			FadeInGameScreen();
			DeleteTalkingMenu();
		}

		// Hand Maria's photo (4503) or plush bear (4524) from Alfred (60) to the nearest merc.
		void HandOverAlfredQuestItem()
		{
			DeleteTalkingMenu();

			SOLDIERTYPE* pAlfred = FindSoldierByProfileID(PROFILE_FACE_SWAP_NPC, FALSE);
			SOLDIERTYPE* pMerc = nullptr;
			if (pAlfred != nullptr)
			{
				const INT32 sNearestPC = ClosestPC(pAlfred, nullptr);
				if (!TileIsOutOfBounds(sNearestPC))
				{
					const UINT8 ubID = WhoIsThere2(sNearestPC, 0);
					if (ubID != NOBODY)
					{
						pMerc = MercPtrs[ubID];
					}
				}
			}

			if (pAlfred != nullptr && pMerc != nullptr)
			{
				INT8 bInvPos = NO_SLOT;
				if (CheckFact(FACT_PHOTO, 0) == TRUE)
				{
					bInvPos = FindObj(pAlfred, ITEM_MARIA_PHOTO);
				}
				if (bInvPos == NO_SLOT && CheckFact(FACT_BEAR, 0) == TRUE)
				{
					bInvPos = FindObj(pAlfred, ITEM_MARIA_BEAR);
				}

				if (bInvPos != NO_SLOT)
				{
					SoldierGiveItem(pAlfred, pMerc, &(pAlfred->inv[bInvPos]), bInvPos);
				}
			}

			giNPCReferenceCount = 0;
			gTacticalStatus.uiFlags &= (~ENGAGED_IN_CONV);
			UnLockPauseState();
			UnPauseGame();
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

			case 306: // NPC_ACTION_PUNCH_SPIKE
			{
				gTacticalStatus.uiFlags |= ENGAGED_IN_CONV;
				giNPCReferenceCount = 1;
				SOLDIERTYPE* pSpike = FindSoldierByProfileID(SPIKE, FALSE);
				SOLDIERTYPE* pTarget = FindSoldierByProfileID(DYNAMO, FALSE);
				if (pSpike != nullptr && pTarget != nullptr)
				{
					pSpike->ubDirection = NORTH;
					CreateItem(DESERTEAGLE, 100, &(pSpike->inv[HANDPOS]));
					pSpike->EVENT_InitNewSoldierAnim(READY_RIFLE_STAND, 0, FALSE);
					pSpike->aiData.bNextAction = AI_ACTION_FIRE_GUN;
					pSpike->aiData.usNextActionData = pTarget->sGridNo;
					pSpike->aiData.ubAIFlags |= AI_HANDLE_EVERY_FRAME;
				}
				return TRUE;
			}

			case 314: // NPC_ACTION_LECI_DO_PREZYDENTA (victory ending)
				OnVictoryCallback(0u);
				return TRUE;

			case 324: // NPC_ACTION_CEL
			{
				for (INT32 cnt = gTacticalStatus.Team[CIV_TEAM].bFirstID; cnt <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++cnt)
				{
					SOLDIERTYPE* pCiv = MercPtrs[cnt];
					if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->stats.bLife > 0 && pCiv->aiData.bNeutral && pCiv->ubCivilianGroup == HICKS_CIV_GROUP)
					{
						pCiv->EVENT_InitNewSoldierAnim(READY_RIFLE_STAND, 0, FALSE);
						pCiv->aiData.bNextAction = AI_ACTION_FIRE_GUN;
						pCiv->aiData.ubAIFlags |= AI_HANDLE_EVERY_FRAME;
					}
				}
				DeleteTalkingMenu();
				return TRUE;
			}

			case 340: // NPC_ACTION_GUNS_ATAK
			{
				for (INT32 cnt = gTacticalStatus.Team[CIV_TEAM].bFirstID; cnt <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++cnt)
				{
					SOLDIERTYPE* pCiv = MercPtrs[cnt];
					if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->stats.bLife > 0 && pCiv->aiData.bNeutral && pCiv->ubCivilianGroup == UNNAMED_CIV_GROUP_47)
					{
						pCiv->EVENT_InitNewSoldierAnim(READY_RIFLE_STAND, 0, FALSE);
						pCiv->aiData.bNextAction = AI_ACTION_FIRE_GUN;
						pCiv->aiData.ubAIFlags |= AI_HANDLE_EVERY_FRAME;
					}
				}
				DeleteTalkingMenu();
				return TRUE;
			}

			case 343: // NPC_ACTION_ZADANIE_MARIA (Alfred hands Maria's photo or plush bear to merc)
			{
				gTacticalStatus.uiFlags |= ENGAGED_IN_CONV;
				giNPCReferenceCount = 1;

				if (gLuaGlobal[31].fGlobalLuaBool == TRUE ||
					(gLuaGlobal[37].fGlobalLuaBool == TRUE && gLuaGlobal[38].fGlobalLuaBool == FALSE))
				{
					HandOverAlfredQuestItem();
				}
				else if (gLuaGlobal[38].fGlobalLuaBool == TRUE)
				{
					gLuaGlobal[423].fGlobalLuaBool = TRUE;
					SetFactTrue(FACT_PHOTO);
					SetFactFalse(FACT_BEAR);
					HandOverAlfredQuestItem();
				}
				else
				{
					giNPCReferenceCount = 0;
					gTacticalStatus.uiFlags &= (~ENGAGED_IN_CONV);
					UnLockPauseState();
					UnPauseGame();
				}
				return TRUE;
			}

			case 360: // NPC_P15 (relocate freed P15 villagers + Mary to target gridnos)
			{
				const UINT32 uiMaxVillagers = static_cast<UINT32>(sizeof(kNpcP15GridNos) / sizeof(kNpcP15GridNos[0]));
				UINT32 uiNumDone = 0u;
				for (UINT8 ubID = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubID <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubID)
				{
					SOLDIERTYPE* pCiv = MercPtrs[ubID];
					if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->ubCivilianGroup == UNNAMED_CIV_GROUP_59)
					{
						if (uiNumDone < uiMaxVillagers)
						{
							pCiv->aiData.bNextAction = AI_ACTION_WALK;
							pCiv->aiData.usNextActionData = kNpcP15GridNos[uiNumDone];
							pCiv->sAbsoluteFinalDestination = kNpcP15GridNos[uiNumDone];
							pCiv->ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
							pCiv->usStrategicInsertionData = kNpcP15GridNos[uiNumDone];
							pCiv->aiData.ubAIFlags |= AI_HANDLE_EVERY_FRAME;
						}
						if (pCiv->ubProfile == 119)
						{
							gMercProfiles[119].ubMiscFlags3 = PROFILE_MISC_FLAG3_PERMANENT_INSERTION_CODE;
							gMercProfiles[119].ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
							gMercProfiles[119].usStrategicInsertionData = 11311;
							gMercProfiles[119].fUseProfileInsertionInfo = TRUE;

							pCiv->aiData.bNextAction = AI_ACTION_WALK;
							pCiv->aiData.usNextActionData = 11311;
							pCiv->sAbsoluteFinalDestination = 11311;
							pCiv->ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
							pCiv->aiData.ubAIFlags |= AI_HANDLE_EVERY_FRAME;
						}
						++uiNumDone;
					}
				}
				return TRUE;
			}

			default:
				break;
		}

		return FALSE;
	}

	BOOLEAN HandleStartDialogueMessageBoxLogic(UINT8, UINT16 usMessageBoxType, CampaignMod::DialogueMsgBoxCallback pfnCallback)
	{
		UINT32 uiKomunikatIdx = 0u;
		BOOLEAN fFormatPacosName = FALSE;

		switch (usMessageBoxType)
		{
			case 311: uiKomunikatIdx = 0u;  break; // NPC_ACTION_MARIA_DO_CHRICA
			case 312: uiKomunikatIdx = 1u;  break; // NPC_ACTION_POWIEDZ_O_WSZYTKIM_CARLOSOWI
			case 313: uiKomunikatIdx = 2u;  break; // NPC_ACTION_POWIEDZ_O_WSZYTKIM_CARLOSOWI2
			case 315: uiKomunikatIdx = 3u;  break; // NPC_ACTION_SPIKE_W_SAMOLOCIE
			case 316: uiKomunikatIdx = 4u;  break; // NPC_ACTION_REKRUTUJ_ALEXA
			case 338: uiKomunikatIdx = 5u;  break; // NPC_ACTION_MARYNARZ
			case 339: uiKomunikatIdx = 6u;  break; // NPC_ACTION_MARYNARZ2
			case 341: uiKomunikatIdx = 7u;  break; // NPC_ACTION_WROG_GRUPA_29
			case 357: uiKomunikatIdx = 8u;  break; // NPC_ACTION_ATAK_JAX_ZLECENIE
			case 373: uiKomunikatIdx = 15u; break; // NPC_ACTION_SPRZEDAJ_MARIE
			case 385: uiKomunikatIdx = 16u; fFormatPacosName = TRUE; break; // NPC_ACTION_SPRZEDAJ_PACOSA
			default:
				return FALSE;
		}

		const CHAR16* pText = GetKomunikatText(GetRuntime().xmlTables, uiKomunikatIdx);
		if (pText == nullptr || pText[0] == 0)
		{
			return FALSE;
		}

		CHAR16 zString[512];
		if (fFormatPacosName)
		{
			std::swprintf(zString, sizeof(zString) / sizeof(zString[0]), pText, gMercProfiles[PACOS].zNickname);
		}
		else
		{
			std::wcsncpy(zString, pText, (sizeof(zString) / sizeof(zString[0])) - 1u);
			zString[(sizeof(zString) / sizeof(zString[0])) - 1u] = 0;
		}

		DoMessageBox(MSG_BOX_BASIC_STYLE, zString, GAME_SCREEN, static_cast<UINT8>(MSG_BOX_FLAG_YESNO), pfnCallback, nullptr);
		return TRUE;
	}

	BOOLEAN HandleDialogueMessageBoxCallbackLogic(UINT16 usMessageBoxType, UINT8 ubExitValue)
	{
		switch (usMessageBoxType)
		{
			case 311: // NPC_ACTION_MARIA_DO_CHRICA
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					UnRecruitEPC(MARIA);
					TriggerNPCRecord(PROFILE_CHRIS_DEALER, 16);
					SectorInfo[SECTOR(7, MAP_ROW_C)].uiFlags |= SF_USE_ALTERNATE_MAP;

					gMercProfiles[MARIA].sSectorX = 12;
					gMercProfiles[MARIA].sSectorY = MAP_ROW_G;
					gMercProfiles[MARIA].bSectorZ = 0;
					gMercProfiles[MARIA].usStrategicInsertionData = 16523;
					gMercProfiles[MARIA].ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
					ChangeNpcToDifferentSector(MARIA, 12, MAP_ROW_G, 0);
					ChangeNpcToDifferentSector(DIMITRI, 1, MAP_ROW_L, 0);
				}
				else
				{
					TriggerNPCRecord(PROFILE_CHRIS_DEALER, 17);
				}
				return TRUE;

			case 312: // NPC_ACTION_POWIEDZ_O_WSZYTKIM_CARLOSOWI
			case 313: // NPC_ACTION_POWIEDZ_O_WSZYTKIM_CARLOSOWI2
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					TriggerNPCRecord(KINGPIN, 6);
					gLuaGlobal[21].fGlobalLuaBool = TRUE;
				}
				else
				{
					TriggerNPCRecord(KINGPIN, 15);
				}
				return TRUE;

			case 315: // NPC_ACTION_SPIKE_W_SAMOLOCIE (fly squad to E2)
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					TransportCurrentSquadToSector(2, 5, 0, kPlaneEnterGridNos, 6u, NUM_PROFILES);
				}
				else
				{
					SOLDIERTYPE* pSpike = FindSoldierByProfileID(SPIKE, FALSE);
					if (pSpike != nullptr)
					{
						TacticalCharacterDialogue(pSpike, 142);
					}
				}
				return TRUE;

			case 316: // NPC_ACTION_REKRUTUJ_ALEXA
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					gMercProfiles[111].sTrueSalary = gMercProfiles[111].sSalary;
					gMercProfiles[111].sSalary = 0;
					gFadeOutDoneCallback = OnAlexTruckFadeOutDone;
					DeleteTalkingMenu();

					if (PlayerTeamFull())
					{
						ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_UI_FEEDBACK, TacticalStr[CANNOT_RECRUIT_TEAM_FULL]);
					}
					else
					{
						AddHistoryToPlayersLog(HISTORY_LEGION2_50, 0, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY);
						RecruitRPC(111);
						ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[HAS_BEEN_RECRUITED_STR], gMercProfiles[111].zNickname);
						TriggerNPCRecord(111, 21);
					}
				}
				else
				{
					TriggerNPCRecord(111, 20);
				}
				return TRUE;

			case 338: // NPC_ACTION_MARYNARZ (boat to O5)
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					TransportCurrentSquadToSector(5, 15, 0, kBoatSouthGridNos, static_cast<UINT32>(sizeof(kBoatSouthGridNos) / sizeof(kBoatSouthGridNos[0])), 116u);
				}
				return TRUE;

			case 339: // NPC_ACTION_MARYNARZ2 (boat back to N5)
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					TransportCurrentSquadToSector(5, 14, 0, kBoatNorthGridNos, static_cast<UINT32>(sizeof(kBoatNorthGridNos) / sizeof(kBoatNorthGridNos[0])), 116u);
				}
				return TRUE;

			case 341: // NPC_ACTION_WROG_GRUPA_29 (J15 gang fight)
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					SetFactTrue(FACT_ATAK_W_J15);

					SECTORINFO* pSector = &SectorInfo[SECTOR(15, 10)];
					pSector->ubGarrisonID = 1;
					pSector->ubNumTroops = 15;

					for (UINT8 ubID = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubID <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubID)
					{
						SOLDIERTYPE* pCiv = MercPtrs[ubID];
						if (pCiv == nullptr || !pCiv->bActive || !pCiv->bInSector)
						{
							continue;
						}
						if (pCiv->ubProfile == 121)
						{
							pCiv->ubCivilianGroup = UNNAMED_CIV_GROUP_47;
							pCiv->bSide = CIV_TEAM;
							pCiv->bTeam = CIV_TEAM;
							pCiv->aiData.bOrders = STATIONARY;
							continue;
						}
						if (pCiv->ubCivilianGroup == UNNAMED_CIV_GROUP_47)
						{
							pCiv->bSide = MILITIA_TEAM;
							SOLDIERTYPE* pNew = ChangeSoldierTeam(pCiv, MILITIA_TEAM);
							if (pNew != nullptr)
							{
								pNew->aiData.bOrders = SEEKENEMY;
								pNew->aiData.bAttitude = AGGRESSIVE;
								pNew->bTeam = MILITIA_TEAM;
								pNew->ubSoldierClass = SOLDIER_CLASS_REG_MILITIA;
							}
						}
					}

					for (UINT8 ubID = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubID <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubID)
					{
						SOLDIERTYPE* pCiv = MercPtrs[ubID];
						if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->ubCivilianGroup == UNNAMED_CIV_GROUP_48)
						{
							MakeCivHostile(pCiv);
							SOLDIERTYPE* pNew = ChangeSoldierTeam(pCiv, ENEMY_TEAM);
							if (pNew != nullptr)
							{
								pNew->aiData.bOrders = SEEKENEMY;
								pNew->aiData.bAttitude = AGGRESSIVE;
							}
						}
					}
				}
				return TRUE;

			case 357: // NPC_ACTION_ATAK_JAX_ZLECENIE
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					SetFactTrue(FACT_ZLECENIE_FLINT);
					TriggerNPCRecord(121, 6);
				}
				else
				{
					gTacticalStatus.fCivGroupHostile[UNNAMED_CIV_GROUP_47] = CIV_GROUP_HOSTILE;
					for (UINT8 ubID = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubID <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubID)
					{
						SOLDIERTYPE* pCiv = MercPtrs[ubID];
						if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->ubCivilianGroup == UNNAMED_CIV_GROUP_47)
						{
							MakeCivHostile(pCiv);
							pCiv->aiData.bOrders = SEEKENEMY;
							pCiv->aiData.bAttitude = AGGRESSIVE;
						}
					}
					if (!(gTacticalStatus.uiFlags & INCOMBAT))
					{
						EnterCombatMode(CIV_TEAM);
					}
					SOLDIERTYPE* pJax = FindSoldierByProfileID(121, FALSE);
					if (pJax != nullptr)
					{
						HandleNPCDoAction(121, NPC_ACTION_BECOME_ENEMY, 1);
					}
				}
				return TRUE;

			case 373: // NPC_ACTION_SPRZEDAJ_MARIE
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					AddHistoryToPlayersLog(HISTORY_LEGION2_6, 0, GetWorldTotalMin(), 4, 2);
					UnRecruitEPC(MARIA);
					SetFactTrue(FACT_MARIA_SPRZEDANA);
					ChangeNpcToDifferentSector(IRA, 14, 13, 0);

					gMercProfiles[MARIA].sSectorX = 4;
					gMercProfiles[MARIA].sSectorY = MAP_ROW_B;
					gMercProfiles[MARIA].bSectorZ = 0;
					gMercProfiles[MARIA].usStrategicInsertionData = 12060;
					gMercProfiles[MARIA].ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;

					SOLDIERTYPE* pAsh = FindSoldierByProfileID(156, FALSE);
					if (pAsh != nullptr)
					{
						INT32 iWorldItem = 0;
						CreateMoney(10000, &gTempObject);
						AddItemToPoolAndGetIndex(pAsh->sGridNo + 1, &gTempObject, -1, pAsh->pathing.bLevel, 0, 0, -1, &iWorldItem);
					}
				}
				else
				{
					AddHistoryToPlayersLog(HISTORY_LEGION2_45, 0, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY);
				}
				return TRUE;

			case 385: // NPC_ACTION_SPRZEDAJ_PACOSA
				if (ubExitValue == MSG_BOX_RETURN_YES)
				{
					AddHistoryToPlayersLog(HISTORY_LEGION2_59, PACOS, GetWorldTotalMin(), 4, 2);
					UnRecruitEPC(PACOS);
					SetFactTrue(FACT_PACOS_SPRZEDANY);

					gMercProfiles[PACOS].sSectorX = 4;
					gMercProfiles[PACOS].sSectorY = MAP_ROW_B;
					gMercProfiles[PACOS].bSectorZ = 0;
					gMercProfiles[PACOS].usStrategicInsertionData = 11904;
					gMercProfiles[PACOS].ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;

					SOLDIERTYPE* pAsh = FindSoldierByProfileID(156, FALSE);
					if (pAsh != nullptr)
					{
						INT32 iWorldItem = 0;
						CreateMoney(10000, &gTempObject);
						AddItemToPoolAndGetIndex(pAsh->sGridNo + 1, &gTempObject, -1, pAsh->pathing.bLevel, 0, 0, -1, &iWorldItem);
					}
				}
				else
				{
					AddHistoryToPlayersLog(HISTORY_LEGION2_45, 0, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY);
				}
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
	BOOLEAN HandleStartDialogueMessageBoxLogic(UINT8, UINT16, CampaignMod::DialogueMsgBoxCallback) { return FALSE; }
	BOOLEAN HandleDialogueMessageBoxCallbackLogic(UINT16, UINT8) { return FALSE; }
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
