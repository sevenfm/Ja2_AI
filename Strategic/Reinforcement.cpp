	#include "Town Militia.h"
	#include "Militia Control.h"
	#include "Campaign Types.h"
	#include "strategic.h"
	#include "strategicmap.h"
	#include "Overhead.h"
	#include "Strategic Town Loyalty.h"
	#include "Utilities.h"
	#include "random.h"
	#include "text.h"
	#include "Map Screen Interface.h"
	#include "Interface.h"
	#include "Laptopsave.h"
	#include "Assignments.h"
	#include "squads.h"
	#include "Soldier Create.h"
	#include "Dialogue Control.h"
	#include "Queen Command.h"
	#include "GameSettings.h"
	#include "Soldier Init List.h"
	#include "Inventory Choosing.h"
	// sevenfm
	#include "Map Screen Interface Map.h"
	#include "mapscreen.h"

extern UINT8 GetTraversability( INT16 sStartSector, INT16 sEndSector );

#include "Reinforcement.h"
#include "MilitiaSquads.h"
#include "PreBattle Interface.h"
#include "Game Event Hook.h"
#include "Strategic AI.h"
#include "Feature/Reinforcements/ReinforcementLogic.h"
#include "Feature/Reinforcements/ReinforcementState.h"

// sevenfm_AI: begin - unified reinforcement policy bridge (Phase 3 redesign)
static Reinforcements::PolicyConfig BuildCurrentPolicyConfig()
{
	Reinforcements::PolicyConfig cfg;
	cfg.allowReinforcements = (gGameExternalOptions.gfAllowReinforcements != FALSE);
	cfg.scope = (Reinforcements::Scope)gGameExternalOptions.ubReinforcementsScope;
	cfg.fromSam = (gGameExternalOptions.fReinforcementsFromSam != FALSE);
	cfg.fromTown = (gGameExternalOptions.fReinforcementsFromTown != FALSE);
	cfg.autoresolveReinforcements = (gGameExternalOptions.fAutoresolveReinforcements != FALSE);
	cfg.tacticalReinforcements = (gGameExternalOptions.fTacticalReinforcements != FALSE);
	cfg.battleStartEnemyMode = gGameExternalOptions.ubBattleStartEnemyReinforcements;
	cfg.enemyRadioMode = (Reinforcements::EnemyRadioMode)gGameExternalOptions.ubEnemyRadioOperatorReinforcements;
	cfg.radioCallIgnoreScope = (gGameExternalOptions.fRadioCallIgnoreScope != FALSE);
	cfg.respectRoamingRestrictions = (gGameExternalOptions.fMilitiaReinforcementsRespectRoamingRestrictions != FALSE);
	cfg.minEnemyGarrisonRemaining = gGameExternalOptions.ubMinEnemyGarrisonRemaining;
	cfg.minMilitiaGarrisonRemaining = gGameExternalOptions.ubMinMilitiaGarrisonRemaining;
	return cfg;
}

static Reinforcements::BorderQuery BuildBorderQuery(
	INT16 sBattleX,
	INT16 sBattleY,
	INT8 bBattleZ,
	INT16 sSrcX,
	INT16 sSrcY )
{
	Reinforcements::BorderQuery q;
	memset(&q, 0, sizeof(q));

	if (sBattleX < 1 || sBattleX > 16 || sBattleY < 1 || sBattleY > 16 ||
		sSrcX < 1 || sSrcX > 16 || sSrcY < 1 || sSrcY > 16)
	{
		return q;
	}

	INT16 sDist = (INT16)(abs(sBattleX - sSrcX) + abs(sBattleY - sSrcY));
	if (sDist != 1)
	{
		return q;
	}

	UINT8 ubBattleSector = (UINT8)SECTOR(sBattleX, sBattleY);
	UINT8 ubSrcSector = (UINT8)SECTOR(sSrcX, sSrcY);
	UINT8 ubTrav = GetTraversability(ubSrcSector, ubBattleSector);

	q.borderTraversable = (ubTrav != GROUNDBARRIER && ubTrav != EDGEOFWORLD);
	q.borderIsRoad = (ubTrav == ROAD || ubTrav == TOWN);
	q.battleIsTown = (GetTownIdForSector(sBattleX, sBattleY) != BLANK_SECTOR);
	q.battleIsSam = (IsThisSectorASAMSector(sBattleX, sBattleY, 0) != FALSE);
	q.battleIsOmerta = (GetTownIdForSector(sBattleX, sBattleY) == OMERTA);
	q.battleIsUnderground = (bBattleZ > 0);
	q.sourceIsTown = (GetTownIdForSector(sSrcX, sSrcY) != BLANK_SECTOR);
	q.sourceIsSam = (IsThisSectorASAMSector(sSrcX, sSrcY, 0) != FALSE);
	q.isInsaneDifficulty = (gGameOptions.ubDifficultyLevel == DIF_LEVEL_INSANE);
	q.restrictRoamingEnabled = (gGameExternalOptions.gflimitedRoaming != FALSE);
	q.battleRoamingAllowed = (IsSectorRoamingAllowed(ubBattleSector) != FALSE);
	q.sourceNoLeave = (gubManualRestrictMilitia[ubSrcSector] == MANUAL_MOBILE_NO_LEAVE);
	return q;
}

BOOLEAN CanSectorReinforce(
	INT16 sBattleX,
	INT16 sBattleY,
	INT16 sSrcX,
	INT16 sSrcY,
	Reinforcements::Faction eFaction,
	Reinforcements::Context eCtx,
	INT8 bBattleZ )
{
	Reinforcements::PolicyConfig cfg = BuildCurrentPolicyConfig();
	Reinforcements::BorderQuery q = BuildBorderQuery(sBattleX, sBattleY, bBattleZ, sSrcX, sSrcY);
	return Reinforcements::CanSectorReinforce(cfg, q, eFaction, eCtx) ? TRUE : FALSE;
}

UINT8 GetReinforcingAdjacentSectors(
	INT16 sBattleX,
	INT16 sBattleY,
	Reinforcements::Faction eFaction,
	Reinforcements::Context eCtx,
	UINT8 outSectors[4],
	UINT8 outInsertCodes[4],
	INT8 bBattleZ )
{
	static const INT16 sDeltaX[4] = { 0, 1, 0, -1 };
	static const INT16 sDeltaY[4] = { -1, 0, 1, 0 };
	static const UINT8 ubInsertCode[4] = {
		INSERTION_CODE_NORTH,
		INSERTION_CODE_EAST,
		INSERTION_CODE_SOUTH,
		INSERTION_CODE_WEST
	};

	UINT8 ubCount = 0;
	for (UINT8 i = 0; i < 4; ++i)
	{
		INT16 sSrcX = (INT16)(sBattleX + sDeltaX[i]);
		INT16 sSrcY = (INT16)(sBattleY + sDeltaY[i]);
		if (sSrcX < 1 || sSrcX > 16 || sSrcY < 1 || sSrcY > 16)
		{
			continue;
		}

		if (CanSectorReinforce(sBattleX, sBattleY, sSrcX, sSrcY, eFaction, eCtx, bBattleZ))
		{
			outSectors[ubCount] = (UINT8)SECTOR(sSrcX, sSrcY);
			outInsertCodes[ubCount] = ubInsertCode[i];
			++ubCount;
		}
	}

	return ubCount;
}

BOOLEAN DoesEnemyNeedRadioOperatorInSector( INT16 sSectorX, INT16 sSectorY )
{
	return Reinforcements::DoesEnemyNeedRadioOperator(
		(Reinforcements::EnemyRadioMode)gGameExternalOptions.ubEnemyRadioOperatorReinforcements,
		gGameExternalOptions.fAssignTraitsToEnemy != FALSE,
		GetTownIdForSector(sSectorX, sSectorY) != BLANK_SECTOR) ? TRUE : FALSE;
}
// sevenfm_AI: end

// sevenfm_AI: count only adjacent mobile enemy groups eligible to reinforce under ALLOW_ENEMY_MOVING_REINFORCEMENTS
static void GetNumberOfReinforcingMobileEnemiesInSector(
	INT16 sSrcX,
	INT16 sSrcY,
	INT16 sBattleX,
	INT16 sBattleY,
	UINT8 *pubNumAdmins,
	UINT8 *pubNumTroops,
	UINT8 *pubNumElites )
{
	UINT16 usAdmins = 0;
	UINT16 usTroops = 0;
	UINT16 usElites = 0;
	GROUP *pGroup = gpGroupList;
	while (pGroup)
	{
		if (!pGroup->fPlayer && !pGroup->fVehicle && pGroup->pEnemyGroup != NULL &&
			pGroup->ubSectorX == sSrcX && pGroup->ubSectorY == sSrcY &&
			Reinforcements::CanMobileEnemyGroupReinforce(
				(Reinforcements::MovingEnemyMode)gGameExternalOptions.ubAllowEnemyMovingReinforcements,
				pGroup->fBetweenSectors != FALSE,
				pGroup->ubNextX,
				pGroup->ubNextY,
				sBattleX,
				sBattleY))
		{
			usAdmins = (UINT16)(usAdmins + pGroup->pEnemyGroup->ubNumAdmins);
			usTroops = (UINT16)(usTroops + pGroup->pEnemyGroup->ubNumTroops);
			usElites = (UINT16)(usElites + pGroup->pEnemyGroup->ubNumElites);
		}
		pGroup = pGroup->next;
	}

	*pubNumAdmins = Reinforcements::SaturateToUint8(usAdmins);
	*pubNumTroops = Reinforcements::SaturateToUint8(usTroops);
	*pubNumElites = Reinforcements::SaturateToUint8(usElites);
}

void GetNumberOfEnemiesInFiveSectors(
	INT16 sSectorX,
	INT16 sSectorY,
	UINT8 *pubNumAdmins,
	UINT8 *pubNumTroops,
	UINT8 *pubNumElites,
	BOOLEAN fForPlayer,
	Reinforcements::Context eCtx )
{
	static const INT16 sDeltaX[4] = { 0, 1, 0, -1 };
	static const INT16 sDeltaY[4] = { -1, 0, 1, 0 };

	UINT8 ubNumAdmins, ubNumTroops, ubNumElites;
	UINT32 uiSectorKnowledge;
	Reinforcements::EnemyCounts total;

	GetNumberOfStationaryEnemiesInSector( sSectorX, sSectorY, &ubNumAdmins, &ubNumTroops, &ubNumElites );
	total.admins = ubNumAdmins;
	total.troops = ubNumTroops;
	total.elites = ubNumElites;

	GetNumberOfMobileEnemiesInSectorWithoutRoadBlock( sSectorX, sSectorY, &ubNumAdmins, &ubNumTroops, &ubNumElites );

	total.admins = (UINT16)(total.admins + ubNumAdmins);
	total.troops = (UINT16)(total.troops + ubNumTroops);
	total.elites = (UINT16)(total.elites + ubNumElites);

	// sevenfm_AI: use unified CanSectorReinforce policy for both stationary and mobile neighbor enemies
	if (gGameExternalOptions.gfAllowReinforcements)
	{
		for (UINT8 ubDir = 0; ubDir < 4; ++ubDir)
		{
			INT16 sNextSectorX = (INT16)(sSectorX + sDeltaX[ubDir]);
			INT16 sNextSectorY = (INT16)(sSectorY + sDeltaY[ubDir]);
			if (sNextSectorX < 1 || sNextSectorX > 16 || sNextSectorY < 1 || sNextSectorY > 16)
			{
				continue;
			}

			uiSectorKnowledge = WhatPlayerKnowsAboutEnemiesInSector(sNextSectorX, sNextSectorY);
			if (fForPlayer && uiSectorKnowledge != KNOWS_HOW_MANY && uiSectorKnowledge != KNOWS_HOW_MANY_AND_WHERE_GOING)
			{
				continue;
			}

			if (CanSectorReinforce(sSectorX, sSectorY, sNextSectorX, sNextSectorY, Reinforcements::Faction::EnemyStationary, eCtx, 0))
			{
				GetNumberOfStationaryEnemiesInSector(sNextSectorX, sNextSectorY, &ubNumAdmins, &ubNumTroops, &ubNumElites);

				Reinforcements::EnemyCounts neighbor;
				neighbor.admins = ubNumAdmins;
				neighbor.troops = ubNumTroops;
				neighbor.elites = ubNumElites;
				Reinforcements::AddStationaryExcessEnemies(total, neighbor, gGameExternalOptions.ubMinEnemyGarrisonRemaining);
			}

			if (CanSectorReinforce(sSectorX, sSectorY, sNextSectorX, sNextSectorY, Reinforcements::Faction::EnemyMobile, eCtx, 0))
			{
				// sevenfm_AI: exclude in-transit mobile groups heading away from the battle sector
				GetNumberOfReinforcingMobileEnemiesInSector(sNextSectorX, sNextSectorY, sSectorX, sSectorY, &ubNumAdmins, &ubNumTroops, &ubNumElites);

				total.admins = (UINT16)(total.admins + ubNumAdmins);
				total.troops = (UINT16)(total.troops + ubNumTroops);
				total.elites = (UINT16)(total.elites + ubNumElites);
			}
		}
	}

	Reinforcements::ClampEnemyCountsToMax( total, 255 );
	*pubNumAdmins = (UINT8)total.admins;
	*pubNumTroops = (UINT8)total.troops;
	*pubNumElites = (UINT8)total.elites;
}

UINT8 NumEnemiesInFiveSectors( INT16 sMapX, INT16 sMapY, BOOLEAN fForPlayer, Reinforcements::Context eCtx )
{
	UINT8 ubNumAdmins, ubNumTroops, ubNumElites;

	GetNumberOfEnemiesInFiveSectors(sMapX, sMapY, &ubNumAdmins, &ubNumTroops, &ubNumElites, fForPlayer, eCtx);

	return (UINT8)(ubNumAdmins + ubNumTroops + ubNumElites);
}

BOOLEAN AllowReinforceSector( INT16 sSectorX, INT16 sSectorY, INT16 sNextSectorX, INT16 sNextSectorY )
{
	return CanSectorReinforce(
		sSectorX,
		sSectorY,
		sNextSectorX,
		sNextSectorY,
		Reinforcements::Faction::EnemyStationary,
		Reinforcements::Context::AutoResolve,
		0);
}

BOOLEAN IsGroupInARightSectorToReinforce( GROUP *pGroup, INT16 sSectorX, INT16 sSectorY, Reinforcements::Context eCtx )
{
	if (!pGroup || pGroup->fPlayer || pGroup->fVehicle || pGroup->pEnemyGroup == NULL)
		return FALSE;

	// sevenfm_AI: filter adjacent mobile enemy groups by ALLOW_ENEMY_MOVING_REINFORCEMENTS
	if (!Reinforcements::CanMobileEnemyGroupReinforce(
			(Reinforcements::MovingEnemyMode)gGameExternalOptions.ubAllowEnemyMovingReinforcements,
			pGroup->fBetweenSectors != FALSE,
			pGroup->ubNextX,
			pGroup->ubNextY,
			sSectorX,
			sSectorY))
	{
		return FALSE;
	}

	return CanSectorReinforce(
		sSectorX,
		sSectorY,
		pGroup->ubSectorX,
		pGroup->ubSectorY,
		Reinforcements::Faction::EnemyMobile,
		eCtx,
		0);
}

UINT8 GetAdjacentSectors( UINT8 pSectors[4], INT16 sSectorX, INT16 sSectorY )
{
	UINT8 ubInsertCodes[4];
	return GetReinforcingAdjacentSectors(
		sSectorX,
		sSectorY,
		Reinforcements::Faction::EnemyStationary,
		Reinforcements::Context::AutoResolve,
		pSectors,
		ubInsertCodes,
		0);
}

UINT16 CountAllMilitiaInFiveSectors( INT16 sMapX, INT16 sMapY, Reinforcements::Context eCtx )
{
	UINT16 ubResult = CountAllMilitiaInSector( sMapX, sMapY );

	if (!gGameExternalOptions.gfAllowReinforcements)
		return ubResult;

	// sevenfm_AI: respect explicit "No" from pre-battle militia prompt in Auto-Resolve
	if (eCtx == Reinforcements::Context::AutoResolve && IsMilitiaHelpDeclinedByPlayer())
		return ubResult;

	UINT8 ubSectors[4];
	UINT8 ubInsertCodes[4];
	UINT8 ubDirNumber = GetReinforcingAdjacentSectors(
		sMapX,
		sMapY,
		Reinforcements::Faction::Militia,
		eCtx,
		ubSectors,
		ubInsertCodes,
		0);

	for (UINT8 ubIndex = 0; ubIndex < ubDirNumber; ++ubIndex)
	{
		SECTORINFO *pNeighbor = &SectorInfo[ ubSectors[ubIndex] ];
		Reinforcements::MilitiaCounts neighbor;
		neighbor.greens = pNeighbor->ubNumberOfCivsAtLevel[ GREEN_MILITIA ];
		neighbor.regulars = pNeighbor->ubNumberOfCivsAtLevel[ REGULAR_MILITIA ];
		neighbor.elites = pNeighbor->ubNumberOfCivsAtLevel[ ELITE_MILITIA ];

		Reinforcements::MilitiaCounts excess = Reinforcements::ComputeMilitiaExcess(
			neighbor,
			gGameExternalOptions.ubMinMilitiaGarrisonRemaining);
		ubResult = (UINT16)(ubResult + Reinforcements::TotalMilitia(excess));
	}

	return ubResult;
}

// sevenfm_AI: begin - direction-aware adjacent mobile enemy lookup and clean relocation
static GROUP* FindReinforcingMobileEnemyGroupInSector( INT16 sSrcX, INT16 sSrcY, INT16 sBattleX, INT16 sBattleY )
{
	GROUP *curr = gpGroupList;
	while (curr)
	{
		if (!curr->fPlayer && !curr->fVehicle && curr->pEnemyGroup != NULL &&
			curr->ubGroupID && curr->ubGroupSize > 0 &&
			curr->ubSectorX == sSrcX && curr->ubSectorY == sSrcY &&
			Reinforcements::CanMobileEnemyGroupReinforce(
				(Reinforcements::MovingEnemyMode)gGameExternalOptions.ubAllowEnemyMovingReinforcements,
				curr->fBetweenSectors != FALSE,
				curr->ubNextX,
				curr->ubNextY,
				sBattleX,
				sBattleY))
		{
			return curr;
		}
		curr = curr->next;
	}
	return NULL;
}

static void RelocateEnemyGroupForReinforcement( GROUP *pGroup, INT16 sBattleX, INT16 sBattleY )
{
	UINT8 ubPrevX = pGroup->ubSectorX;
	UINT8 ubPrevY = pGroup->ubSectorY;

	// Cancel any pending strategic arrival event and detach from old patrol/garrison waypoints
	// so pulled in-transit groups neither fire a stale EVENT_GROUP_ARRIVAL nor strand on retreat.
	DeleteStrategicEvent(EVENT_GROUP_ARRIVAL, pGroup->ubGroupID);
	ClearPreviousAIGroupAssignment(pGroup);
	RemovePGroupWaypoints(pGroup);

	pGroup->fBetweenSectors = FALSE;
	pGroup->uiTraverseTime = 0;
	SetGroupArrivalTime(pGroup, 0);
	pGroup->ubMoveType = ONE_WAY;
	if (pGroup->pEnemyGroup != NULL)
	{
		pGroup->pEnemyGroup->ubIntention = PURSUIT;
	}
	pGroup->uiFlags &= ~(GROUPFLAG_RAID_GROUP | GROUPFLAG_HIGH_POTENTIAL_FOR_AMBUSH);

	pGroup->ubPrevX = ubPrevX;
	pGroup->ubPrevY = ubPrevY;
	pGroup->ubSectorX = pGroup->ubNextX = (UINT8)sBattleX;
	pGroup->ubSectorY = pGroup->ubNextY = (UINT8)sBattleY;
	pGroup->ubSectorZ = 0;
}

namespace Reinforcements
{
	UINT8 PullAdjacentMobileEnemyGroups(
		INT16 sBattleX,
		INT16 sBattleY,
		Reinforcements::Context eCtx,
		BOOLEAN fMarkPending )
	{
		UINT8 ubMobSectors[4];
		UINT8 ubMobInsertCodes[4];
		UINT8 ubMobDirs = GetReinforcingAdjacentSectors(
			sBattleX,
			sBattleY,
			Reinforcements::Faction::EnemyMobile,
			eCtx,
			ubMobSectors,
			ubMobInsertCodes,
			gbWorldSectorZ);

		UINT8 ubPulledGroups = 0;
		for (UINT8 ubIndex = 0; ubIndex < ubMobDirs; ++ubIndex)
		{
			INT16 sMapNextX = SECTORX(ubMobSectors[ubIndex]);
			INT16 sMapNextY = SECTORY(ubMobSectors[ubIndex]);
			GROUP *pGroup;
			while ((pGroup = FindReinforcingMobileEnemyGroupInSector(sMapNextX, sMapNextY, sBattleX, sBattleY)) != NULL)
			{
				RelocateEnemyGroupForReinforcement(pGroup, sBattleX, sBattleY);
				++ubPulledGroups;

				if (fMarkPending)
				{
					gfPendingEnemies = TRUE;
					ResetMortarsOnTeamCount();
					ResetNumSquadleadersInArmyGroup(); // added by SANDRO
				}
			}
		}

		return ubPulledGroups;
	}
}
// sevenfm_AI: end

// sevenfm_AI: pull eligible adjacent mobile enemy groups + up to ubMaxSoldiers stationary enemies (batched by direction)
UINT8 PullEnemyReinforcementWave( INT16 sMapX, INT16 sMapY, UINT8 ubMaxSoldiers, BOOLEAN fApplyArrivalAp )
{
	if (!gGameExternalOptions.gfAllowReinforcements || ubMaxSoldiers == 0)
		return 0;

	SECTORINFO *pThisSector = &SectorInfo[ SECTOR( sMapX, sMapY ) ];

	// 1. Pull eligible adjacent mobile enemy groups into this sector (they enter via gfPendingEnemies below).
	Reinforcements::PullAdjacentMobileEnemyGroups(
		sMapX,
		sMapY,
		Reinforcements::Context::TacticalTurn,
		TRUE);

	// 2. Pull up to ubMaxSoldiers stationary excess enemies from eligible neighbors, batched by direction.
	UINT8 ubStatSectors[4];
	UINT8 ubStatInsertCodes[4];
	UINT8 ubStatDirs = GetReinforcingAdjacentSectors(
		sMapX,
		sMapY,
		Reinforcements::Faction::EnemyStationary,
		Reinforcements::Context::TacticalTurn,
		ubStatSectors,
		ubStatInsertCodes,
		gbWorldSectorZ);

	UINT8 ubAdminsByDir[4] = { 0, 0, 0, 0 };
	UINT8 ubTroopsByDir[4] = { 0, 0, 0, 0 };
	UINT8 ubElitesByDir[4] = { 0, 0, 0, 0 };
	UINT8 ubAdded = 0;

	while (ubAdded < ubMaxSoldiers && ubStatDirs > 0)
	{
		UINT8 ubIndex = (UINT8)Random(ubStatDirs);
		SECTORINFO *pSector = &SectorInfo[ ubStatSectors[ubIndex] ];
		UINT8 ubDirCode = ubStatInsertCodes[ubIndex];

		if ((pSector->ubNumAdmins + pSector->ubNumTroops + pSector->ubNumElites) > gGameExternalOptions.ubMinEnemyGarrisonRemaining
			&& ubDirCode <= INSERTION_CODE_WEST)
		{
			if (pSector->ubNumElites)
			{
				(pThisSector->ubNumElites)++;
				(pSector->ubNumElites)--;
				(pThisSector->ubElitesInBattle)++;
				ubElitesByDir[ubDirCode]++;
			}
			else if (pSector->ubNumTroops)
			{
				(pThisSector->ubNumTroops)++;
				(pSector->ubNumTroops)--;
				(pThisSector->ubTroopsInBattle)++;
				ubTroopsByDir[ubDirCode]++;
			}
			else if (pSector->ubNumAdmins)
			{
				(pThisSector->ubNumAdmins)++;
				(pSector->ubNumAdmins)--;
				(pThisSector->ubAdminsInBattle)++;
				ubAdminsByDir[ubDirCode]++;
			}
			else
			{
				ubStatSectors[ubIndex] = ubStatSectors[--ubStatDirs];
				ubStatInsertCodes[ubIndex] = ubStatInsertCodes[ubStatDirs];
				continue;
			}

			++ubAdded;
		}
		else
		{
			ubStatSectors[ubIndex] = ubStatSectors[--ubStatDirs];
			ubStatInsertCodes[ubIndex] = ubStatInsertCodes[ubStatDirs];
		}
	}

	for (UINT8 ubDir = INSERTION_CODE_NORTH; ubDir <= INSERTION_CODE_WEST; ++ubDir)
	{
		if (ubAdminsByDir[ubDir] || ubTroopsByDir[ubDir] || ubElitesByDir[ubDir])
		{
			AddEnemiesToBattle(NULL, ubDir, ubAdminsByDir[ubDir], ubTroopsByDir[ubDir], ubElitesByDir[ubDir], FALSE, fApplyArrivalAp);
		}
	}

	return ubAdded;
}

UINT8 DoReinforcementAsPendingEnemy( INT16 sMapX, INT16 sMapY )
{
	return PullEnemyReinforcementWave(sMapX, sMapY, 1, TRUE) > 0 ? INSERTION_CODE_NORTH : 255;
}

UINT8 NumFreeMilitiaSlots()
{
	UINT8 ubNumFreeSlots = 0;
	INT32 i;
	SOLDIERTYPE *pSoldier;
	//Count the number of free militia slots.  It is possible to have multiple groups exceed the maximum.
	for( i = gTacticalStatus.Team[ MILITIA_TEAM ].bFirstID; i <= gTacticalStatus.Team[ MILITIA_TEAM].bLastID; i++ )
	{
		pSoldier = &Menptr[ i ];
		if( !pSoldier->bActive )
			ubNumFreeSlots++;
	}
	// sevenfm_AI: signed militia slot calculation prevents unsigned underflow when active militia > iMaxMilitiaPerSector
	return Reinforcements::ComputeFreeMilitiaSlots(
		ubNumFreeSlots,
		(INT32)gGameExternalOptions.ubGameMaximumNumberOfRebels,
		gGameExternalOptions.iMaxMilitiaPerSector);
}

// sevenfm_AI: deterministic wave-timer tactical militia reinforcements using unified CanSectorReinforce policy
void AddPossiblePendingMilitiaToBattle()
{
	// Check if no world is loaded, and is not underground level
	if(!(gWorldSectorX > 0 && gWorldSectorY > 0 && gbWorldSectorZ == 0))//dnl ch57 161009
		return;

	// sevenfm_AI: no automatic militia reinforcements during an ambush (manual Radio Operator calls remain allowed)
	if (gubEnemyEncounterCode == ENEMY_AMBUSH_CODE || gubEnemyEncounterCode == BLOODCAT_AMBUSH_CODE)
		return;

	// check if we are not in combat or don't want militia reinforcements
	if ((PlayerMercsInSector( (UINT8)gWorldSectorX, (UINT8)gWorldSectorY, 0 ) == 0) ||
		!(gTacticalStatus.uiFlags & WANT_MILITIA_REINFORCEMENTS) ||
		(NumEnemiesInSector( gWorldSectorX, gWorldSectorY ) == 0))
		return;

	if (!gGameExternalOptions.gfAllowReinforcements || !gGameExternalOptions.fTacticalReinforcements || SectorJammed())
		return;

	UINT8 ubSectors[4];
	UINT8 ubInsertCodes[4];
	UINT8 ubDirNumber = GetReinforcingAdjacentSectors(
		gWorldSectorX,
		gWorldSectorY,
		Reinforcements::Faction::Militia,
		Reinforcements::Context::TacticalTurn,
		ubSectors,
		ubInsertCodes,
		gbWorldSectorZ);
	if (ubDirNumber == 0)
		return;

	// Verify at least one eligible neighbor actually has militia above MIN_MILITIA_GARRISON_REMAINING.
	BOOLEAN fHasEligibleMilitia = FALSE;
	for (UINT8 i = 0; i < ubDirNumber; ++i)
	{
		if (CountAllMilitiaInSector(SECTORX(ubSectors[i]), SECTORY(ubSectors[i])) > gGameExternalOptions.ubMinMilitiaGarrisonRemaining)
		{
			fHasEligibleMilitia = TRUE;
			break;
		}
	}
	if (!fHasEligibleMilitia)
		return;

	UINT8 ubSlots = NumFreeMilitiaSlots();

	Reinforcements::WavePacingConfig cfg;
	cfg.minDelay = gGameExternalOptions.sMinDelayReinforcements;
	cfg.rndDelay = gGameExternalOptions.sRndDelayReinforcements;
	cfg.minEnter = gGameExternalOptions.sMinEnterReinforcements;
	cfg.rndEnter = gGameExternalOptions.sRndEnterReinforcements;

	UINT32 uiRndDelay = Random(cfg.rndDelay + 1);
	UINT32 uiRndEnter = Random(cfg.rndEnter + 1);
	UINT8 ubBudget = 0;

	if (!Reinforcements::EvaluateWaveTimer(
			Reinforcements::State::GetMilitiaWaveTimer(),
			Reinforcements::State::GetBattleTurnCounter(),
			gTacticalStatus.Team[MILITIA_TEAM].bAwareOfOpposition,
			ubSlots,
			cfg,
			uiRndDelay,
			uiRndEnter,
			ubBudget))
	{
		return;
	}

	UINT8 ubGreensByDir[4] = { 0, 0, 0, 0 };
	UINT8 ubRegsByDir[4] = { 0, 0, 0, 0 };
	UINT8 ubElitesByDir[4] = { 0, 0, 0, 0 };
	BOOLEAN fAnyAdded = FALSE;

	while (ubBudget > 0 && ubDirNumber > 0)
	{
		UINT8 ubIndex = (UINT8)Random(ubDirNumber);
		INT16 sSrcX = SECTORX(ubSectors[ubIndex]);
		INT16 sSrcY = SECTORY(ubSectors[ubIndex]);
		UINT8 ubDirCode = ubInsertCodes[ubIndex];

		if (CountAllMilitiaInSector(sSrcX, sSrcY) <= gGameExternalOptions.ubMinMilitiaGarrisonRemaining
			|| ubDirCode > INSERTION_CODE_WEST)
		{
			ubSectors[ubIndex] = ubSectors[--ubDirNumber];
			ubInsertCodes[ubIndex] = ubInsertCodes[ubDirNumber];
			continue;
		}

		SECTORINFO *pSector = &SectorInfo[ ubSectors[ubIndex] ];
		if (pSector->ubNumberOfCivsAtLevel[ELITE_MILITIA])
		{
			StrategicAddMilitiaToSector(gWorldSectorX, gWorldSectorY, ELITE_MILITIA, 1);
			StrategicRemoveMilitiaFromSector(sSrcX, sSrcY, ELITE_MILITIA, 1);
			ubElitesByDir[ubDirCode]++;
		}
		else if (pSector->ubNumberOfCivsAtLevel[REGULAR_MILITIA])
		{
			StrategicAddMilitiaToSector(gWorldSectorX, gWorldSectorY, REGULAR_MILITIA, 1);
			StrategicRemoveMilitiaFromSector(sSrcX, sSrcY, REGULAR_MILITIA, 1);
			ubRegsByDir[ubDirCode]++;
		}
		else if (pSector->ubNumberOfCivsAtLevel[GREEN_MILITIA])
		{
			StrategicAddMilitiaToSector(gWorldSectorX, gWorldSectorY, GREEN_MILITIA, 1);
			StrategicRemoveMilitiaFromSector(sSrcX, sSrcY, GREEN_MILITIA, 1);
			ubGreensByDir[ubDirCode]++;
		}
		else
		{
			ubSectors[ubIndex] = ubSectors[--ubDirNumber];
			ubInsertCodes[ubIndex] = ubInsertCodes[ubDirNumber];
			continue;
		}

		fAnyAdded = TRUE;
		--ubBudget;
	}

	if (fAnyAdded)
	{
		for (UINT8 ubDir = INSERTION_CODE_NORTH; ubDir <= INSERTION_CODE_WEST; ++ubDir)
		{
			if (ubGreensByDir[ubDir] || ubRegsByDir[ubDir] || ubElitesByDir[ubDir])
			{
				Reinforcements::State::AddMilitiaSentFromDir(ubDir, ubGreensByDir[ubDir], ubRegsByDir[ubDir], ubElitesByDir[ubDir]);
				AddSoldierInitListMilitiaOnEdge(ubDir, ubGreensByDir[ubDir], ubRegsByDir[ubDir], ubElitesByDir[ubDir], TRUE);
			}
		}
		gfStrategicMilitiaChangesMade = FALSE; // Handled them here
	}
}
