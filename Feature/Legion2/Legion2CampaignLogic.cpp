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
#include "Civ Quotes.h"
#include "Creature Spreading.h"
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
#include "LOS.h"
#include "LuaInitNPCs.h"
#include "Map Screen Helicopter.h"
#include "Map Screen Interface.h"
#include "Map Screen Interface Border.h"
#include "Merc Hiring.h"
#include "Message.h"
#include "MessageBoxScreen.h"
#include "NPC.h"
#include "opplist.h"
#include "Overhead.h"
#include "PreBattle Interface.h"
#include "Queen Command.h"
#include "Quests.h"
#include "Random.h"
#include "RenderWorld.h"
#include "SaveLoadMap.h"
#include "ScreenIds.h"
#include "Soldier Control.h"
#include "Soldier Find.h"
#include "Soldier Profile.h"
#include "Soldier Tile.h"
#include "Sound Control.h"
#include "Squads.h"
#include "strategic.h"
#include "Strategic Movement.h"
#include "Strategic Pathing.h"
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

		void AlertSeenCivGroupInSector(SOLDIERTYPE* pTriggerSoldier, UINT8 ubCivGroup, BOOLEAN fSetGlobal100, BOOLEAN fRequireLOS = TRUE)
		{
			for (UINT8 ubLoop = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubLoop <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubLoop)
			{
				SOLDIERTYPE* pGoon = MercPtrs[ubLoop];
				if (pGoon != nullptr && pGoon->ubCivilianGroup == ubCivGroup && pGoon->bActive && pGoon->bInSector &&
					pGoon->stats.bLife >= OKLIFE &&
					(!fRequireLOS || pGoon->aiData.bOppList[pTriggerSoldier->ubID] == SEEN_CURRENTLY))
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
		const INT32 kPlaneEnterGridNos[] = {
			12208, 12850, 13327, 13482, 13159, 12198,
			11122, 11116, 11117, 11118, 11119, 11120,
			11130, 11140, 11150, 11160, 11170, 11190, 11140
		};
		const INT32 kBoatSouthGridNos[] = {
			10939, 11099, 11259, 11260, 11100, 10940,
			10941, 11101, 11261, 11262, 11102, 10942,
			10943, 11103, 11263, 11264, 11104, 10944
		};
		const INT32 kBoatNorthGridNos[] = {
			14030, 14190, 14350, 14349, 14189, 14029,
			14028, 14188, 14348, 14347, 14187, 14027,
			14026, 14186, 14185, 14346, 14025, 14185
		};
		const INT32 kNpcP15GridNos[] = {
			11007, 12766, 15316, 15137, 14986, 12113
		};

		// Fade-out callback for Alex recruitment (spawns vehicle tile at 12617).
		void OnAlexTruckFadeOutDone()
		{
			UINT16 usTileIndex = 0u;
			ApplyMapChangesToMapTempFile(TRUE);
			GetTileIndexFromTypeSubIndex(FIRSTVEHICLE, 1, &usTileIndex);
			AddStructToHead(12617, usTileIndex);
			ApplyMapChangesToMapTempFile(FALSE);

			gTacticalStatus.uiFlags |= NOHIDE_REDUNDENCY;
			InvalidateWorldRedundency();
			SetRenderFlags(RENDER_FLAG_FULL);
		}

		// Move all active mercs in the current squad to a target sector with custom insertion gridnos.
		void TransportCurrentSquadToSector(INT16 sDestX, INT16 sDestY, INT8 bDestZ, const INT32* pGridNos, UINT32 uiMaxGridNos, UINT8 ubAlsoMoveNpcProfile)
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
					pSoldier->sSectorX = sDestX;
					pSoldier->sSectorY = sDestY;
					pSoldier->bSectorZ = bDestZ;
					if (pGridNos != nullptr && uiMaxGridNos > 0u)
					{
						const UINT32 uiIdx = (uiNumDone < uiMaxGridNos) ? uiNumDone : (uiMaxGridNos - 1u);
						pSoldier->ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
						pSoldier->usStrategicInsertionData = pGridNos[uiIdx];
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

		// Show an alternate Legion 2 civilian quote EDT file (sets 1..6) via the standard BeginCivQuote pipeline.
		void ShowLegion2AltCivQuote(SOLDIERTYPE* pCiv, UINT32 uiAltSet, UINT16 ubEntryID, INT16 sX, INT16 sY)
		{
			if (pCiv == nullptr)
			{
				return;
			}
			Legion2Runtime& rt = GetRuntime();
			rt.uiPendingAltCivQuoteSet = uiAltSet;
			BeginCivQuote(pCiv, 0u, ubEntryID, sX, sY);
			rt.uiPendingAltCivQuoteSet = 0u;
		}

		// Mark border guard group 106 hostile across all 9 border sectors (K3, M3, N3, O3, P3, J3, L2, J2, L3).
		void MarkBorderSectorsHostile106()
		{
			gLuaGlobal[113].fGlobalLuaBool = TRUE;
			gLuaGlobal[114].fGlobalLuaBool = TRUE;
			gLuaGlobal[115].fGlobalLuaBool = TRUE;

			static const UINT8 kBorderSectors[9] = {
				static_cast<UINT8>(SECTOR(3, MAP_ROW_K)),
				static_cast<UINT8>(SECTOR(3, MAP_ROW_M)),
				static_cast<UINT8>(SECTOR(3, MAP_ROW_N)),
				static_cast<UINT8>(SECTOR(3, MAP_ROW_O)),
				static_cast<UINT8>(SECTOR(3, MAP_ROW_P)),
				static_cast<UINT8>(SECTOR(3, MAP_ROW_J)),
				static_cast<UINT8>(SECTOR(2, MAP_ROW_L)),
				static_cast<UINT8>(SECTOR(2, MAP_ROW_J)),
				static_cast<UINT8>(SECTOR(3, MAP_ROW_L))
			};

			Legion2SaveState& st = GetRuntime().saveState;
			for (UINT32 i = 0u; i < 9u; ++i)
			{
				st.ubAtakSektor[kBorderSectors[i]][UNNAMED_CIV_GROUP_106] = CIV_GROUP_HOSTILE;
			}
		}

		void SetCivGroupAggressiveSeekEnemy(UINT8 ubCivGroup)
		{
			for (UINT8 ubID = gTacticalStatus.Team[CIV_TEAM].bFirstID; ubID <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++ubID)
			{
				SOLDIERTYPE* pCiv = MercPtrs[ubID];
				if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->ubCivilianGroup == ubCivGroup)
				{
					pCiv->aiData.bOrders = SEEKENEMY;
					pCiv->aiData.bAttitude = AGGRESSIVE;
				}
			}
		}

		bool IsAllowedC7Room(UINT16 usRoom) noexcept
		{
			return (usRoom == 35u || usRoom == 44u || usRoom == 45u || usRoom == 47u ||
				usRoom == 49u || usRoom == 50u || usRoom == 51u || usRoom == 52u ||
				usRoom == 57u || (usRoom >= 240u && usRoom <= 247u));
		}

		// Ported from Legion 2 MilitiaChangesSidesGRUPA_1: first neutral group-230 guard in LOS of attacker flips sides.
		void TriggerGroup230G12Reaction(SOLDIERTYPE* pAttacker)
		{
			if (pAttacker == nullptr)
			{
				return;
			}
			for (INT32 cnt = gTacticalStatus.Team[CIV_TEAM].bFirstID; cnt <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++cnt)
			{
				SOLDIERTYPE* pCiv = MercPtrs[cnt];
				if (pCiv != nullptr && pCiv->bActive && pCiv->bInSector && pCiv->stats.bLife > 0 &&
					pCiv->aiData.bNeutral && pCiv->ubCivilianGroup == UNNAMED_CIV_GROUP_230)
				{
					if (SoldierToSoldierLineOfSightTest(pCiv, pAttacker, TRUE))
					{
						CivilianGroupMemberChangesSides(pCiv);
						break;
					}
				}
			}
		}
	}

	BOOLEAN HandleCheckFactLogic(UINT16 usFact, UINT8 ubProfileID)
	{
		RunCheckFactScript(usFact, ubProfileID);

		// Legion 2 fact range 369..489 must not fall through to vanilla 1.13's colliding 369..376 / Waldo heli switch cases.
		if (usFact >= FACT_BILLY_DEAD && usFact <= 489u && usFact != FACT_L2_MOBILE_RESTRICTIONS_VIEWED)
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
							pCiv->usStrategicInsertionData = 11311;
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
					gMercProfiles[MARIA].usStrategicInsertionData = (gWorldSectorX == 12 && gWorldSectorY == MAP_ROW_G && WORLD_COLS > 160) ? 34403 : 16523;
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
					TransportCurrentSquadToSector(2, 5, 0, kPlaneEnterGridNos, static_cast<UINT32>(sizeof(kPlaneEnterGridNos) / sizeof(kPlaneEnterGridNos[0])), NUM_PROFILES);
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
			// Original Legion 2 also dispatches EVENT_DAY_LIMIT_END (91) to Legion2_GameEventHook.lua.
			RunStrategicEventScript(
				pEvent->ubCallbackID,
				pEvent->uiTimeStamp,
				pEvent->uiTimeOffset,
				pEvent->ubEventType,
				pEvent->ubFlags,
				pEvent->uiParam);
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

	BOOLEAN GetCustomHistoryTextLogic(UINT8 ubCode, UINT8 ubSecondCode, INT16, INT16, STR16 pBuf, UINT32 uiBufChars)
	{
		if (pBuf == nullptr || uiBufChars == 0u)
		{
			return FALSE;
		}

		const Legion2XmlTables& tables = GetRuntime().xmlTables;

		if (ubCode == HISTORY_ACCEPTED_ASSIGNMENT_FROM_ENRICO)
		{
			const CHAR16* pText = GetHistoryText(tables, 4u);
			if (pText != nullptr)
			{
				std::wcsncpy(pBuf, pText, uiBufChars - 1u);
				pBuf[uiBufChars - 1u] = 0;
				return TRUE;
			}
			return FALSE;
		}

		if (ubCode == HISTORY_TALKED_TO_MINER)
		{
			pBuf[0] = 0;
			return TRUE;
		}

		if ((ubCode == HISTORY_LOST_BOXING || ubCode == HISTORY_WON_BOXING ||
			 ubCode == HISTORY_DISQUALIFIED_BOXING || ubCode == HISTORY_NPC_KILLED ||
			 ubCode == HISTORY_MERC_KILLED_CHARACTER) &&
			gLuaGlobal[426].fGlobalLuaBool == TRUE && ubSecondCode == PROFILE_FACE_SWAP_NPC)
		{
			if (!tables.mercNames.empty() && tables.mercNames[0].szNickName[0] != 0)
			{
				std::swprintf(pBuf, uiBufChars, HistoryName[ubCode].sHistory, tables.mercNames[0].szNickName);
				pBuf[uiBufChars - 1u] = 0;
				return TRUE;
			}
			return FALSE;
		}

		if (ubCode >= HISTORY_OFFICER_KILL && ubCode <= HISTORY_LEGION2_LAST)
		{
			UINT32 uiIdx = static_cast<UINT32>(ubCode - HISTORY_OFFICER_KILL);
			if (ubCode == HISTORY_LEGION2_LAST)
			{
				if (ubSecondCode > 0u)
				{
					uiIdx = static_cast<UINT32>(ubSecondCode);
				}
				else if (GetRuntime().iPendingHistoryLogId >= 0)
				{
					uiIdx = static_cast<UINT32>(GetRuntime().iPendingHistoryLogId);
				}
			}

			const CHAR16* pText = GetHistoryText(tables, uiIdx);
			if (pText != nullptr)
			{
				const CHAR16* pNick = (ubSecondCode < NUM_PROFILES) ? gMercProfiles[ubSecondCode].zNickname : L"";
				if (uiIdx == 62u && std::wcsstr(pText, L"%s") != nullptr)
				{
					std::swprintf(pBuf, uiBufChars, pText, pNick, pNick);
				}
				else if (uiIdx == 75u && std::wcsstr(pText, L"%s") != nullptr)
				{
					std::swprintf(pBuf, uiBufChars, pText, pNick, gLuaGlobal[105].iGlobalLuaVal);
				}
				else if ((uiIdx == 59u || uiIdx == 63u || uiIdx == 72u ||
						  uiIdx == 78u || uiIdx == 83u || uiIdx == 84u) &&
						 std::wcsstr(pText, L"%s") != nullptr)
				{
					std::swprintf(pBuf, uiBufChars, pText, pNick);
				}
				else
				{
					std::wcsncpy(pBuf, pText, uiBufChars - 1u);
				}
				pBuf[uiBufChars - 1u] = 0;
				return TRUE;
			}
		}
		return FALSE;
	}

	BOOLEAN ResolveCivQuoteFileLogic(UINT16, CHAR8* szFileName, UINT32 uiBufSize)
	{
		if (szFileName == nullptr || uiBufSize == 0u)
		{
			return FALSE;
		}

		const char* szOverride = nullptr;
		switch (GetRuntime().uiPendingAltCivQuoteSet)
		{
			case 1u: szOverride = "NPCDATA\\ALT_CHRIS_GROUP.EDT"; break;
			case 2u: szOverride = "NPCDATA\\ALT_MARKUS_GROUP.EDT"; break;
			case 3u: szOverride = "NPCDATA\\ALT_OLGA_GROUP.EDT"; break;
			case 4u: szOverride = "NPCDATA\\ALT_C8_GROUP.edt"; break;
			case 5u: szOverride = "NPCDATA\\ALT_OCHRONA_GROUP.edt"; break;
			case 6u: szOverride = "NPCDATA\\ALT_OCHRONA_C7_GROUP.edt"; break;
			default: break;
		}

		if (szOverride == nullptr && gWorldSectorX == 15 && gWorldSectorY == MAP_ROW_P && gbWorldSectorZ == 0 &&
			StrategicMap[CALCULATE_STRATEGIC_INDEX(15, MAP_ROW_P)].fEnemyControlled)
		{
			szOverride = "NPCDATA\\ALT_P15_GROUP.EDT";
		}
		else if (szOverride == nullptr && CheckFact(FACT_ASH_DEAD, 0) &&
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
						TeleportSoldier(pSoldier, (WORLD_COLS > 160) ? 32750 : 15430, TRUE);
						return TRUE;
					}
					if (usRoom == 40u)
					{
						TeleportSoldier(pSoldier, (WORLD_COLS > 160) ? 21744 : 8104, TRUE);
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
		if (bSectorZ < 0 || bSectorZ > 3 || szExtension == nullptr || uiBufSize < 12u || sMapX < 1 || sMapX > 16 || sMapY < 1 || sMapY > 16)
		{
			return FALSE;
		}
		const UINT8 ubSec = static_cast<UINT8>(SECTOR(sMapX, sMapY));
		if (GetRuntime().saveState.ubAltNewSectors[ubSec] != 0u)
		{
			CHAR8 szCandidate[24];
			if (bSectorZ == 0)
			{
				std::snprintf(szCandidate, sizeof(szCandidate), "_new_map");
			}
			else
			{
				std::snprintf(szCandidate, sizeof(szCandidate), "_new_map_b%d", static_cast<int>(bSectorZ));
			}

			CHAR8 szTestPath[MAX_PATH];
			std::snprintf(szTestPath, sizeof(szTestPath), "MAPS\\%c%d%s.DAT",
				static_cast<char>('A' + (sMapY - 1)), static_cast<int>(sMapX), szCandidate);
			if (FileExists(szTestPath))
			{
				std::strncpy(szExtension, szCandidate, uiBufSize - 1u);
				szExtension[uiBufSize - 1u] = '\0';
				return TRUE;
			}
		}
		return FALSE;
	}

	void OnInitStrategicLayerLogic()
	{
		// Run Legion 2's GameInit.lua:InitStrategicLayer() for randomized start sectors, Quest 33, and Pilot Jerry.
		RunStrategicLayerInitScript();

		// Initialize G5-1 creature lair on both Realistic and Sci-Fi when CREATURE_G5B1 = TRUE.
		if (GetRuntime().options.fCreatureG5B1)
		{
			UNDERGROUND_SECTORINFO* pG5 = FindUnderGroundSector(5, 7, 1);
			if (pG5 != nullptr)
			{
				pG5->ubNumCreatures = 32;
			}
			InitCreatureQuest();
		}
	}

	void OnPostLoadSaveGameLogic()
	{
		// Restore arrival LZ gridno matching the active Legion 2 start sector so later hires never drop at Omerta 4870.
		if (gsMercArriveSectorX == 6 && gsMercArriveSectorY == MAP_ROW_K)
		{
			gGameExternalOptions.iInitialMercArrivalLocation = 11097;
		}
		else if (gsMercArriveSectorX == 4 && gsMercArriveSectorY == MAP_ROW_K)
		{
			gGameExternalOptions.iInitialMercArrivalLocation = 7260;
		}
		else if (gsMercArriveSectorX == 5 && gsMercArriveSectorY == MAP_ROW_M)
		{
			gGameExternalOptions.iInitialMercArrivalLocation = 6780;
		}
		else if (gsMercArriveSectorX == 5 && gsMercArriveSectorY == MAP_ROW_L)
		{
			gGameExternalOptions.iInitialMercArrivalLocation = 6940;
		}
		else if (gsMercArriveSectorX == 4 && gsMercArriveSectorY == MAP_ROW_L)
		{
			gGameExternalOptions.iInitialMercArrivalLocation = 4084;
		}
		else if (gsMercArriveSectorX == 6 && gsMercArriveSectorY == MAP_ROW_M)
		{
			gGameExternalOptions.iInitialMercArrivalLocation = 8531;
		}
		else if (gGameExternalOptions.iInitialMercArrivalLocation == 4870)
		{
			gGameExternalOptions.iInitialMercArrivalLocation = 11097;
		}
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

		// Sync per-sector civ group hostility from Legion2SaveState into gTacticalStatus BEFORE civs spawn.
		// Resetting non-hostile groups prevents hostility in one sector from leaking into peaceful sectors.
		const UINT8 ubSec = static_cast<UINT8>(SECTOR(sMapX, sMapY));
		const Legion2SaveState& st = GetRuntime().saveState;
		const UINT32 uiLimit = (NUM_CIV_GROUPS < MAX_CIV_GROUPS) ? static_cast<UINT32>(NUM_CIV_GROUPS) : MAX_CIV_GROUPS;
		for (UINT32 g = 1u; g < uiLimit; ++g)
		{
			gTacticalStatus.fCivGroupHostile[g] = st.ubAtakSektor[ubSec][g];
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
		else if (ubProf == KINGPIN) // Karlos
		{
			SetFactTrue(FACT_KARLOS_ZABITY);
			if (gubQuest[2] == QUESTINPROGRESS)
			{
				EndQuest(2, gWorldSectorX, gWorldSectorY);
			}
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

		// 1) Player team observing specific Legion 2 NPCs (triggers dialogue/quest encounters).
		if (pObserver->bTeam == OUR_TEAM)
		{
			const BOOLEAN fIsPlayerMerc = (
				pObserver->ubWhatKindOfMercAmI == MERC_TYPE__AIM_MERC ||
				pObserver->ubWhatKindOfMercAmI == MERC_TYPE__MERC ||
				pObserver->ubWhatKindOfMercAmI == MERC_TYPE__NPC ||
				pObserver->ubWhatKindOfMercAmI == MERC_TYPE__NPC_WITH_UNEXTENDABLE_CONTRACT ||
				pObserver->ubWhatKindOfMercAmI == MERC_TYPE__PLAYER_CHARACTER) ? TRUE : FALSE;

			if (pSeen->ubProfile == 102 && CheckFact(451, 0) == TRUE && fIsPlayerMerc)
			{
				TriggerNPCRecordImmediately(102, 8);
			}

			if (pSeen->ubProfile == BILLY && fIsPlayerMerc && gLuaGlobal[2].fGlobalLuaBool == FALSE)
			{
				static const UINT8 kBillyRecs[6] = { 9u, 11u, 12u, 13u, 14u, 15u };
				TriggerNPCRecord(BILLY, kBillyRecs[Random(6)]);
				gLuaGlobal[2].fGlobalLuaBool = TRUE;
			}

			if (pSeen->ubProfile == PROFILE_BILLY && fIsPlayerMerc && gLuaGlobal[9].fGlobalLuaBool == FALSE)
			{
				TriggerNPCRecord(PROFILE_BILLY, 2);
				DeleteTalkingMenu();
				gLuaGlobal[9].fGlobalLuaBool = TRUE;
			}

			if (pSeen->ubProfile == DARYL && fIsPlayerMerc && gLuaGlobal[3].fGlobalLuaBool == FALSE)
			{
				TriggerNPCRecord(DARYL, 14);
				gLuaGlobal[3].fGlobalLuaBool = TRUE;
			}

			if (pSeen->ubProfile == JOEY && fIsPlayerMerc && gLuaGlobal[4].fGlobalLuaBool == FALSE)
			{
				LockPauseState(5);
				PauseGame();
				TriggerNPCRecord(JOEY, 20);
				DeleteTalkingMenu();
				UnLockPauseState();
				UnPauseGame();
				gLuaGlobal[4].fGlobalLuaBool = TRUE;
			}

			if (pSeen->ubProfile == 72 && fIsPlayerMerc && gLuaGlobal[5].fGlobalLuaBool == FALSE)
			{
				LockPauseState(5);
				PauseGame();
				TriggerNPCRecord(72, 8);
				DeleteTalkingMenu();
				UnLockPauseState();
				UnPauseGame();
				gLuaGlobal[5].fGlobalLuaBool = TRUE;
			}

			if (pSeen->ubProfile == GORDON && pObserver->ubProfile == 57)
			{
				if (CheckFact(FACT_ALEX_WIDZI_GORDON, 0) == FALSE)
				{
					TacticalCharacterDialogue(pObserver, 88);
					SetFactTrue(FACT_ALEX_WIDZI_GORDON);
				}
			}

			if (pSeen->ubProfile == CHRIS && pObserver->ubProfile == 57)
			{
				if (CheckFact(FACT_JORDAN_WIDZI_CHRIS, 0) == FALSE)
				{
					TacticalCharacterDialogue(pObserver, 89);
					SetFactTrue(FACT_JORDAN_WIDZI_CHRIS);
				}
			}

			if (pSeen->ubProfile == CHRIS && pObserver->ubProfile == 70)
			{
				if (CheckFact(FACT_PROT_WIDZI_CHRIS, 0) == FALSE)
				{
					TacticalCharacterDialogue(pObserver, 85);
					SetFactTrue(FACT_PROT_WIDZI_CHRIS);

					SOLDIERTYPE* pChris = FindSoldierByProfileID(CHRIS, FALSE);
					if (pChris != nullptr)
					{
						if (pChris->ubCivilianGroup != NON_CIV_GROUP)
						{
							if (gTacticalStatus.fCivGroupHostile[pChris->ubCivilianGroup] == CIV_GROUP_NEUTRAL)
							{
								CivilianGroupMemberChangesSides(pChris);
							}
						}
						else
						{
							MakeCivHostile(pChris);
						}
						DeleteTalkingMenu();
						if (!(gTacticalStatus.uiFlags & INCOMBAT))
						{
							EnterCombatMode(pChris->bTeam);
						}
					}
				}
			}
			return;
		}

		// 2) Enemy team reaction when Markus (profile 143) was killed.
		if (pObserver->bTeam == ENEMY_TEAM && pSeen->bTeam == OUR_TEAM && gLuaGlobal[11].fGlobalLuaBool == TRUE)
		{
			INT16 sX = 0;
			INT16 sY = 0;
			LocateSoldier(pObserver->ubID, TRUE);
			GetSoldierScreenPos(pObserver, &sX, &sY);
			ShowLegion2AltCivQuote(pObserver, 2u, 0u, sX, sY);
			gLuaGlobal[11].fGlobalLuaBool = FALSE;

			for (UINT8 ubID = gTacticalStatus.Team[ENEMY_TEAM].bFirstID; ubID <= gTacticalStatus.Team[ENEMY_TEAM].bLastID; ++ubID)
			{
				SOLDIERTYPE* pEnemy = MercPtrs[ubID];
				if (pEnemy != nullptr && pEnemy->bActive && pEnemy->bInSector && pEnemy->bTeam == ENEMY_TEAM)
				{
					pEnemy->aiData.bOrders = SEEKENEMY;
					pEnemy->aiData.bAttitude = AGGRESSIVE;
					pEnemy->aiData.bMorale = -50;
				}
			}
			return;
		}

		if (pObserver->bTeam != CIV_TEAM)
		{
			return;
		}

		const UINT8 ubSec = static_cast<UINT8>(SECTOR(gWorldSectorX, gWorldSectorY));
		if (pSeen->bTeam != OUR_TEAM)
		{
			return;
		}

		const UINT16 usHandItem = pSeen->inv[HANDPOS].exists() ? pSeen->inv[HANDPOS].usItem : NOTHING;
		const BOOLEAN fGunInHand = (usHandItem < MAXITEMS && Item[usHandItem].usItemClass == IC_GUN) ? TRUE : FALSE;
		const INT32* g = GetRuntime().options.iDoorGridno;

		// 3) Group 107 (Border Guards): drawn gun, rooftop intrusion, or crossing checkpoint without clearance.
		if (pObserver->ubCivilianGroup == UNNAMED_CIV_GROUP_107)
		{
			if (fGunInHand || pSeen->pathing.bLevel == 1)
			{
				GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_107] = CIV_GROUP_HOSTILE;
				MakeCivHostile(pObserver);
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					INT16 sX = 0;
					INT16 sY = 0;
					EnterCombatMode(pObserver->bTeam);
					LocateSoldier(pObserver->ubID, TRUE);
					GetSoldierScreenPos(pObserver, &sX, &sY);
					ShowLegion2AltCivQuote(pObserver, 1u, 0u, sX, sY);
				}
				SetCivGroupAggressiveSeekEnemy(UNNAMED_CIV_GROUP_107);
			}
			else if (pObserver->aiData.bNeutral && gLuaGlobal[120].fGlobalLuaBool == FALSE &&
				PythSpacesAway(pSeen->sGridNo, g[22]) < 7)
			{
				pSeen->EVENT_StopMerc(pSeen->sGridNo, pSeen->ubDirection);
				GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_107] = CIV_GROUP_HOSTILE;
				TriggerNPCRecordImmediately(138, 10);
				MakeCivHostile(pObserver);
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					INT16 sX = 0;
					INT16 sY = 0;
					EnterCombatMode(pObserver->bTeam);
					LocateSoldier(pObserver->ubID, TRUE);
					GetSoldierScreenPos(pObserver, &sX, &sY);
					ShowLegion2AltCivQuote(pObserver, 1u, 0u, sX, sY);
				}
			}
			return;
		}

		// 4) Group 106 (L3 Border Guards): drawn gun/rooftop -> all 9 border sectors hostile; passport checkpoints.
		if (pObserver->ubCivilianGroup == UNNAMED_CIV_GROUP_106)
		{
			if (fGunInHand || pSeen->pathing.bLevel == 1)
			{
				GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_106] = CIV_GROUP_HOSTILE;
				gLuaGlobal[113].fGlobalLuaBool = TRUE;
				MakeCivHostile(pObserver);
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					INT16 sX = 0;
					INT16 sY = 0;
					EnterCombatMode(pObserver->bTeam);
					LocateSoldier(pObserver->ubID, TRUE);
					GetSoldierScreenPos(pObserver, &sX, &sY);
					ShowLegion2AltCivQuote(pObserver, 1u, 0u, sX, sY);
				}
				MarkBorderSectorsHostile106();
				SetCivGroupAggressiveSeekEnemy(UNNAMED_CIV_GROUP_106);
			}
			else if (pObserver->aiData.bNeutral)
			{
				if (gLuaGlobal[114].fGlobalLuaBool == FALSE && PythSpacesAway(pSeen->sGridNo, g[23]) < 11)
				{
					pSeen->EVENT_StopMerc(pSeen->sGridNo, pSeen->ubDirection);
					TriggerNPCRecordImmediately(80, 14);
					gLuaGlobal[114].fGlobalLuaBool = TRUE;
				}
				if (gLuaGlobal[115].fGlobalLuaBool == FALSE && FindObj(pSeen, 4527) == NO_SLOT &&
					PythSpacesAway(pSeen->sGridNo, g[24]) < 14)
				{
					pSeen->EVENT_StopMerc(pSeen->sGridNo, pSeen->ubDirection);
					TriggerNPCRecordImmediately(80, 15);
				}
			}
			return;
		}

		// 5) Group 230 (Chris's guards in G12): drawn weapon warning & attack zones.
		if (pObserver->ubCivilianGroup == UNNAMED_CIV_GROUP_230 && fGunInHand)
		{
			if (pObserver->aiData.bNeutral && gLuaGlobal[100].fGlobalLuaBool == FALSE &&
				PythSpacesAway(pSeen->sGridNo, g[10]) < 11)
			{
				INT16 sX = 0;
				INT16 sY = 0;
				pSeen->EVENT_StopMerc(pSeen->sGridNo, pSeen->ubDirection);
				LocateSoldier(pObserver->ubID, TRUE);
				GetSoldierScreenPos(pObserver, &sX, &sY);
				ShowLegion2AltCivQuote(pObserver, 1u, 15u, sX, sY);
			}

			if (PythSpacesAway(pSeen->sGridNo, g[11]) < 11)
			{
				GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_230] = CIV_GROUP_HOSTILE;
				gLuaGlobal[100].fGlobalLuaBool = TRUE;
				MakeCivHostile(pObserver);
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					INT16 sX = 0;
					INT16 sY = 0;
					EnterCombatMode(pObserver->bTeam);
					LocateSoldier(pObserver->ubID, TRUE);
					GetSoldierScreenPos(pObserver, &sX, &sY);
					ShowLegion2AltCivQuote(pObserver, 1u, 0u, sX, sY);
				}
				SetCivGroupAggressiveSeekEnemy(UNNAMED_CIV_GROUP_230);
			}
			return;
		}

		// 6) Group 86 (Police): drawn weapon triggers attack.
		if (pObserver->ubCivilianGroup == UNNAMED_CIV_GROUP_86 && fGunInHand)
		{
			GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_86] = CIV_GROUP_HOSTILE;
			SetCivGroupAggressiveSeekEnemy(UNNAMED_CIV_GROUP_86);
			MakeCivHostile(pObserver);
			if (!(gTacticalStatus.uiFlags & INCOMBAT))
			{
				INT16 sX = 0;
				INT16 sY = 0;
				EnterCombatMode(pObserver->bTeam);
				LocateSoldier(pObserver->ubID, TRUE);
				GetSoldierScreenPos(pObserver, &sX, &sY);
				ShowLegion2AltCivQuote(pObserver, 4u, 0u, sX, sY);
			}
			return;
		}

		// 7) Group 87 (D7 Security): indoors after hours (before 06:05 or after 22:00).
		if (pObserver->ubCivilianGroup == UNNAMED_CIV_GROUP_87 &&
			gWorldSectorX == 7 && gWorldSectorY == MAP_ROW_D && gbWorldSectorZ == 0)
		{
			const UINT32 uiTime = GetWorldMinutesInDay();
			UINT16 usRoom = 0u;
			if (InARoom(pSeen->sGridNo, &usRoom) && (uiTime < 365u || uiTime > 1320u))
			{
				GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_87] = CIV_GROUP_HOSTILE;
				MakeCivHostile(pObserver);
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					INT16 sX = 0;
					INT16 sY = 0;
					EnterCombatMode(pObserver->bTeam);
					LocateSoldier(pObserver->ubID, TRUE);
					GetSoldierScreenPos(pObserver, &sX, &sY);
					ShowLegion2AltCivQuote(pObserver, 5u, 0u, sX, sY);
				}
			}
			return;
		}

		// 8) Group 91 (C7 Security): indoors after hours OR inside restricted rooms.
		if (pObserver->ubCivilianGroup == UNNAMED_CIV_GROUP_91 &&
			gWorldSectorX == 7 && gWorldSectorY == MAP_ROW_C && gbWorldSectorZ == 0)
		{
			const UINT32 uiTime = GetWorldMinutesInDay();
			UINT16 usRoom = 0u;
			if (InARoom(pSeen->sGridNo, &usRoom) &&
				((uiTime < 365u || uiTime > 1320u) || !IsAllowedC7Room(usRoom)))
			{
				GetRuntime().saveState.ubAtakSektor[ubSec][UNNAMED_CIV_GROUP_91] = CIV_GROUP_HOSTILE;
				MakeCivHostile(pObserver);
				if (!(gTacticalStatus.uiFlags & INCOMBAT))
				{
					INT16 sX = 0;
					INT16 sY = 0;
					EnterCombatMode(pObserver->bTeam);
					LocateSoldier(pObserver->ubID, TRUE);
					GetSoldierScreenPos(pObserver, &sX, &sY);
					ShowLegion2AltCivQuote(pObserver, 6u, 0u, sX, sY);
				}
			}
		}
	}

	void OnCivilianGroupAttackedLogic(SOLDIERTYPE* pAttacker, SOLDIERTYPE* pAttacked)
	{
		if (pAttacked == nullptr)
		{
			return;
		}

		// Called from CivilianGroupMemberChangesSides (pAttacker == nullptr).
		if (pAttacker == nullptr)
		{
			if (gbWorldSectorZ == 0 && gWorldSectorX >= 1 && gWorldSectorX <= 16 && gWorldSectorY >= 1 && gWorldSectorY <= 16 &&
				pAttacked->ubCivilianGroup > NON_CIV_GROUP && pAttacked->ubCivilianGroup < MAX_CIV_GROUPS)
			{
				const UINT8 ubSec = static_cast<UINT8>(SECTOR(gWorldSectorX, gWorldSectorY));
				GetRuntime().saveState.ubAtakSektor[ubSec][pAttacked->ubCivilianGroup] = CIV_GROUP_HOSTILE;
			}

			if (pAttacked->ubCivilianGroup == UNNAMED_CIV_GROUP_58)
			{
				SOLDIERTYPE* pKingpin = FindSoldierByProfileID(KINGPIN, FALSE);
				if (pKingpin != nullptr)
				{
					pKingpin->ubCivilianGroup = UNNAMED_CIV_GROUP_58;
					SetSoldierNonNeutral(pKingpin);
				}
			}
			else if (pAttacked->ubCivilianGroup == UNNAMED_CIV_GROUP_230)
			{
				SOLDIERTYPE* pTony = FindSoldierByProfileID(TONY, FALSE);
				if (pTony != nullptr)
				{
					pTony->ubCivilianGroup = UNNAMED_CIV_GROUP_230;
					SetSoldierNonNeutral(pTony);
				}

				SOLDIERTYPE* pChris = FindSoldierByProfileID(CHRIS, FALSE);
				if (pChris != nullptr)
				{
					pChris->ubCivilianGroup = UNNAMED_CIV_GROUP_230;
					SetSoldierNonNeutral(pChris);
				}

				SOLDIERTYPE* pSpike = FindSoldierByProfileID(SPIKE, FALSE);
				if (pSpike != nullptr)
				{
					pSpike->ubCivilianGroup = UNNAMED_CIV_GROUP_230;
					SetSoldierNonNeutral(pSpike);
				}

				LaptopSaveInfo.fBobbyRSiteCanBeAccessed = FALSE;
			}
			return;
		}

		// Called when player attacks a neutral civilian in G12 (Chris's faction).
		if (gWorldSectorX == 12 && gWorldSectorY == MAP_ROW_G &&
			(pAttacked->ubCivilianGroup == UNNAMED_CIV_GROUP_230 ||
			 pAttacked->ubProfile == TONY ||
			 pAttacked->ubProfile == CHRIS ||
			 pAttacked->ubProfile == SPIKE))
		{
			TriggerGroup230G12Reaction(pAttacker);
		}
	}

	BOOLEAN ResolveHostileCivSideLogic(SOLDIERTYPE* pSoldier, INT8* pbNewSide, BOOLEAN* pfConvertToEnemyTeam)
	{
		if (pSoldier == nullptr || pbNewSide == nullptr || pfConvertToEnemyTeam == nullptr)
		{
			return FALSE;
		}

		// Legion 2 replaces CONRAD with BILLY for converting hostile NPCs to ENEMY_TEAM.
		*pfConvertToEnemyTeam = (pSoldier->ubProfile == BILLY || pSoldier->ubProfile == GENERAL) ? TRUE : FALSE;

		switch (pSoldier->ubProfile)
		{
			case CHRIS:
			case TONY:
			case SPIKE:
				*pbNewSide = 1;
				return TRUE;
			case IRA:
			case DIMITRI:
			case MIGUEL:
			case CARLOS:
			case MADLAB:
			case DYNAMO:
			case SHANK:
			case MARIA:
			case ANGEL:
				return FALSE;
			default:
				break;
		}

		switch (pSoldier->ubCivilianGroup)
		{
			case UNNAMED_CIV_GROUP_66:
			case UNNAMED_CIV_GROUP_48:
			case UNNAMED_CIV_GROUP_22:
				*pbNewSide = CREATURE_TEAM; // side 2 (hostile to both player and enemy)
				return TRUE;
			case UNNAMED_CIV_GROUP_230:
			case UNNAMED_CIV_GROUP_58:
			case UNNAMED_CIV_GROUP_34:
			case UNNAMED_CIV_GROUP_49:
			case UNNAMED_CIV_GROUP_29:
			case UNNAMED_CIV_GROUP_75:
			case UNNAMED_CIV_GROUP_76:
			case UNNAMED_CIV_GROUP_77:
			case UNNAMED_CIV_GROUP_73:
			case UNNAMED_CIV_GROUP_231:
			case UNNAMED_CIV_GROUP_65:
			case UNNAMED_CIV_GROUP_84:
				*pbNewSide = ENEMY_TEAM; // side 1 (hostile to player, allied with army)
				return TRUE;
			case UNNAMED_CIV_GROUP_47:
				*pbNewSide = MILITIA_TEAM;
				return TRUE;
			case UNNAMED_CIV_GROUP_106:
				*pbNewSide = ENEMY_TEAM;
				MarkBorderSectorsHostile106();
				return TRUE;
			default:
				break;
		}

		return FALSE;
	}

	BOOLEAN FormatNpcQuoteTextLogic(UINT8 ubProfileID, const CHAR16* szSrcQuote, CHAR16* szDstQuote, UINT32 uiDstChars)
	{
		if (szSrcQuote == nullptr || szDstQuote == nullptr || uiDstChars == 0u)
		{
			return FALSE;
		}

		// Only format quotes that actually contain a %d placeholder so regular text is never mis-formatted.
		if (std::wcsstr(szSrcQuote, L"%d") == nullptr)
		{
			return FALSE;
		}

		INT32 iVal = 0;
		switch (ubProfileID)
		{
			case 138u: iVal = gLuaGlobal[105].iGlobalLuaVal; break;
			case 80u:  iVal = gLuaGlobal[104].iGlobalLuaVal; break;
			case 60u:
				iVal = (gWorldSectorX == 1 && gWorldSectorY == 12)
					? gLuaGlobal[103].iGlobalLuaVal
					: gLuaGlobal[102].iGlobalLuaVal;
				break;
			case 66u:  iVal = gLuaGlobal[106].iGlobalLuaVal; break;
			case 90u:  iVal = gLuaGlobal[107].iGlobalLuaVal; break;
			case 97u:  iVal = gLuaGlobal[111].iGlobalLuaVal; break;
			case 139u: iVal = gLuaGlobal[112].iGlobalLuaVal; break;
			case 107u: iVal = gLuaGlobal[113].iGlobalLuaVal; break;
			default:
				return FALSE;
		}

		std::swprintf(szDstQuote, uiDstChars, szSrcQuote, iVal);
		szDstQuote[uiDstChars - 1u] = 0;
		return TRUE;
	}

	void OnDoorTouchedLogic(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return;
		}

		const INT32* g = GetRuntime().options.iDoorGridno;
		UINT16 usRoom = 0u;
		const BOOLEAN fInRoom = InARoom(pSoldier->sGridNo, &usRoom);

		// J15 (Flint room 10 or door gridnos 0..1) -> group 48
		if ((fInRoom && gWorldSectorX == 15 && gWorldSectorY == MAP_ROW_J && usRoom == 10u) ||
			(gWorldSectorX == 15 && gWorldSectorY == MAP_ROW_J && gbWorldSectorZ == 0 &&
			 (pSoldier->sGridNo == g[0] || pSoldier->sGridNo == g[1])))
		{
			AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_48, FALSE);
		}

		// G12 (Chris rooms 40/42 or door gridnos 2..6 while QUEST_SIERZANT not done) -> group 230
		if (gubQuest[QUEST_SIERZANT] != QUESTDONE)
		{
			if ((fInRoom && gWorldSectorX == 12 && gWorldSectorY == MAP_ROW_G && (usRoom == 40u || usRoom == 42u)) ||
				(gWorldSectorX == 12 && gWorldSectorY == MAP_ROW_G && gbWorldSectorZ == 0 &&
				 (pSoldier->sGridNo == g[2] || pSoldier->sGridNo == g[3] ||
				  pSoldier->sGridNo == g[4] || pSoldier->sGridNo == g[5] ||
				  PythSpacesAway(pSoldier->sGridNo, g[6]) < 4)))
			{
				AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_230, TRUE);
			}
		}

		// O10 (Flint2 room 7 or door gridnos 7..8) -> group 48
		if ((fInRoom && gWorldSectorX == 10 && gWorldSectorY == MAP_ROW_O && usRoom == 7u) ||
			(gWorldSectorX == 10 && gWorldSectorY == MAP_ROW_O && gbWorldSectorZ == 0 &&
			 (pSoldier->sGridNo == g[7] || pSoldier->sGridNo == g[8])))
		{
			AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_48, FALSE);
		}

		// N10 (Soldier room 73 or door gridno 9) -> group 57 (NO LOS required in original Legion 2)
		if ((fInRoom && gWorldSectorX == 10 && gWorldSectorY == MAP_ROW_N && usRoom == 73u) ||
			(gWorldSectorX == 10 && gWorldSectorY == MAP_ROW_N && gbWorldSectorZ == 0 && pSoldier->sGridNo == g[9]))
		{
			AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_57, FALSE, FALSE);
		}

		// B4 (Ash doors 12..17, or rooms 21/10 with doors 18..19) -> group 231
		if (gWorldSectorX == 4 && gWorldSectorY == MAP_ROW_B && gbWorldSectorZ == 0)
		{
			const bool fOuterDoor = (pSoldier->sGridNo == g[12] || pSoldier->sGridNo == g[13] ||
				pSoldier->sGridNo == g[14] || pSoldier->sGridNo == g[15] ||
				pSoldier->sGridNo == g[16] || pSoldier->sGridNo == g[17]);
			const bool fInnerDoor = (fInRoom && (usRoom == 21u || usRoom == 10u) &&
				(pSoldier->sGridNo == g[18] || pSoldier->sGridNo == g[19]));
			if (fOuterDoor || fInnerDoor)
			{
				AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_231, FALSE);
			}
		}

		// L2/L3 (L2 rooms 16/17 when gLuaGlobal[117], or L3 doors 20..21) -> group 106
		if ((gLuaGlobal[117].fGlobalLuaBool == TRUE && fInRoom && gWorldSectorX == 2 && gWorldSectorY == MAP_ROW_L && (usRoom == 16u || usRoom == 17u)) ||
			(gWorldSectorX == 3 && gWorldSectorY == MAP_ROW_L && gbWorldSectorZ == 0 &&
			 (pSoldier->sGridNo == g[20] || pSoldier->sGridNo == g[21])))
		{
			AlertSeenCivGroupInSector(pSoldier, UNNAMED_CIV_GROUP_106, FALSE);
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

		// Require at least one living player merc holding a working Laptop item (> 10%).
		// Offline/underground access is still allowed to open the Laptop (only online mail/web are blocked).
		const UINT16 usLaptopItem = rt.options.usLaptopItemId;
		for (INT32 id = gTacticalStatus.Team[OUR_TEAM].bFirstID; id <= gTacticalStatus.Team[OUR_TEAM].bLastID; ++id)
		{
			SOLDIERTYPE* pMerc = MercPtrs[id];
			if (pMerc == nullptr || !pMerc->bActive || pMerc->stats.bLife < OKLIFE)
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
		// Legion 2 polarity: bLaptopRandomBroken == TRUE (1) means internet connection is UP; FALSE (0) means no signal.
		if (rt.saveState.ubLaptopRandomBroken == 0u)
		{
			return FALSE;
		}
		if (rt.saveState.ubLaptopEnabled != 0u || !gfAtLeastOneMercWasHired)
		{
			return TRUE;
		}
		// Require at least one living surface merc (bSectorZ == 0) holding a working Laptop (> 10%).
		const UINT16 usLaptopItem = rt.options.usLaptopItemId;
		for (INT32 id = gTacticalStatus.Team[OUR_TEAM].bFirstID; id <= gTacticalStatus.Team[OUR_TEAM].bLastID; ++id)
		{
			SOLDIERTYPE* pMerc = MercPtrs[id];
			if (pMerc == nullptr || !pMerc->bActive || pMerc->stats.bLife < OKLIFE || pMerc->bSectorZ > 0)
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

	CampaignMod::ProfileVariant GetProfileVariantLogic(UINT8 ubProfileID) noexcept
	{
		CampaignMod::ProfileVariant result = { nullptr, TRUE };
		switch (ubProfileID)
		{
		case 93u:
			if (gLuaGlobal[7].fGlobalLuaBool == TRUE) result.szSuffix = "_a";
			break;
		case 66u:
			if (gLuaGlobal[6].fGlobalLuaBool == TRUE) result.szSuffix = "_a";
			break;
		case 83u:
			if (gLuaGlobal[1].fGlobalLuaBool == TRUE) result.szSuffix = "_a";
			break;
		case 72u:
			if (gLuaGlobal[0].fGlobalLuaBool == TRUE) result.szSuffix = "_a";
			break;
		case PROFILE_FACE_SWAP_NPC:
			if (gLuaGlobal[426].fGlobalLuaBool == TRUE)
			{
				// Profile 60 recycled mid-campaign as a different NPC identity: do not fall back to Alfred's base voice.
				result.szSuffix = "_new";
				result.fAllowBaseSpeechFallback = FALSE;
			}
			else if (gLuaGlobal[31].fGlobalLuaBool == TRUE)
			{
				result.szSuffix = "_a";
			}
			else if (gLuaGlobal[32].fGlobalLuaBool == TRUE)
			{
				result.szSuffix = "_b";
			}
			break;
		default:
			break;
		}
		return result;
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
		pDst->usGoToGridNo = ov.sGoToGridNo;
		pDst->sActionData = ov.sActionData;
	}

	BOOLEAN CanTravelToSectorLogic(INT16, INT16, INT8, BOOLEAN, CHAR16*, UINT32)
	{
		// Original Legion 2 allows plotting travel INTO border sectors (K3/L3/M3/L1/J3) and only blocks plotting
		// strategic paths OUT of border checkpoint sectors K3/L3/M3 (handled by CanPlotPathFromSector).
		return TRUE;
	}

	BOOLEAN OnPlayerGroupEnteringSectorLogic(GROUP* pGroup)
	{
		if (pGroup == nullptr || !pGroup->fPlayer || pGroup->pPlayerList == nullptr ||
			pGroup->ubSectorZ != 0 || IsGroupTheHelicopterGroup(pGroup))
		{
			return FALSE;
		}

		const Legion2Options& opt = GetRuntime().options;
		UINT32 uiKomunikatIdx = 0u;
		if (pGroup->ubSectorX == 3 && pGroup->ubSectorY == MAP_ROW_L && opt.fTravelRestrictL3)
		{
			uiKomunikatIdx = 27u;
		}
		else if (pGroup->ubSectorX == 3 && pGroup->ubSectorY == MAP_ROW_K && opt.fTravelRestrictK3)
		{
			uiKomunikatIdx = 25u;
		}
		else if (pGroup->ubSectorX == 3 && pGroup->ubSectorY == MAP_ROW_M && opt.fTravelRestrictM3)
		{
			uiKomunikatIdx = 25u;
		}
		else if (pGroup->ubSectorX == 1 && pGroup->ubSectorY == MAP_ROW_L && opt.fTravelRestrictL1)
		{
			uiKomunikatIdx = 26u;
		}

		if (uiKomunikatIdx == 0u)
		{
			return FALSE;
		}

		ClearMercPathsAndWaypointsForAllInGroup(pGroup);
		ChangeSelectedMapSector(pGroup->ubSectorX, pGroup->ubSectorY, pGroup->ubSectorZ);
		StopTimeCompression();
		ShowKomunikatMessageBox(uiKomunikatIdx, nullptr);
		return TRUE;
	}

	BOOLEAN AllowMapBorderButtonLogic(UINT8 ubBorderBtn) noexcept
	{
		switch (ubBorderBtn)
		{
		case MAP_BORDER_TOWN_BTN:     return gLuaGlobal[25].fGlobalLuaBool;
		case MAP_BORDER_MINE_BTN:     return gLuaGlobal[26].fGlobalLuaBool;
		case MAP_BORDER_TEAMS_BTN:    return gLuaGlobal[27].fGlobalLuaBool;
		case MAP_BORDER_AIRSPACE_BTN: return gLuaGlobal[29].fGlobalLuaBool;
		case MAP_BORDER_ITEM_BTN:     return gLuaGlobal[30].fGlobalLuaBool;
		case MAP_BORDER_MILITIA_BTN:  return gLuaGlobal[28].fGlobalLuaBool;
		case MAP_BORDER_MOBILE_BTN:   return gLuaGlobal[28].fGlobalLuaBool;
		default:                      return TRUE;
		}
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
	void OnInitStrategicLayerLogic() {}
	void OnPostLoadSaveGameLogic() {}
	void OnProfilesLoadedLogic() {}
	void OnSectorEnteredLogic(INT16, INT16, INT8) {}
	void OnSoldierDeathLogic(SOLDIERTYPE*) {}
	void OnSoldierSeenLogic(SOLDIERTYPE*, SOLDIERTYPE*) {}
	void OnDoorTouchedLogic(SOLDIERTYPE*) {}
	void OnCivilianGroupAttackedLogic(SOLDIERTYPE*, SOLDIERTYPE*) {}
	BOOLEAN ResolveHostileCivSideLogic(SOLDIERTYPE*, INT8*, BOOLEAN*) { return FALSE; }
	BOOLEAN FormatNpcQuoteTextLogic(UINT8, const CHAR16*, CHAR16*, UINT32) { return FALSE; }
	BOOLEAN IsLaptopAccessibleLogic() noexcept { return TRUE; }
	BOOLEAN CanReceiveNewEmailLogic() noexcept { return TRUE; }
	BOOLEAN OnFirstMercHiredLogic(SOLDIERTYPE*) { return FALSE; }
	BOOLEAN ResolveSeveredHeadItemLogic(UINT8, UINT16*) noexcept { return FALSE; }
	CampaignMod::ProfileVariant GetProfileVariantLogic(UINT8) noexcept
	{
		const CampaignMod::ProfileVariant result = { nullptr, TRUE };
		return result;
	}
	void ApplyNpcRecordOverrideLogic(UINT8, UINT8, void*) {}
	BOOLEAN CanTravelToSectorLogic(INT16, INT16, INT8, BOOLEAN, CHAR16*, UINT32) { return TRUE; }
	BOOLEAN OnPlayerGroupEnteringSectorLogic(GROUP*) { return FALSE; }
	BOOLEAN AllowMapBorderButtonLogic(UINT8) noexcept { return TRUE; }
	BOOLEAN GetCustomCreatureLairSectorLogic(UINT8*, UINT8*, INT32*) noexcept { return FALSE; }
#endif
}
