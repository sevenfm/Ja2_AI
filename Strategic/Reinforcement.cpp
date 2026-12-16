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

#include "Reinforcement.h"
#include "MilitiaSquads.h"
#include "PreBattle Interface.h"
#include "Feature/Reinforcements/ReinforcementLogic.h"

UINT8 gubReinforcementMinEnemyStaticGroupSize = 12;

void GetNumberOfEnemiesInFiveSectors(INT16 sSectorX, INT16 sSectorY, UINT8 *pubNumAdmins, UINT8 *pubNumTroops, UINT8 *pubNumElites, BOOLEAN fForPlayer)
{
	UINT8 ubNumAdmins, ubNumTroops, ubNumElites;
	UINT16 pusMoveDir[4][3];
	UINT8 ubDirNumber, ubIndex;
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

	// Gemini: clamp five-sector totals to 255 to prevent UINT8 wrap and Auto-Resolve buffer overflow
	if( !gGameExternalOptions.gfAllowReinforcements ||
		Reinforcements::IsOmertaReinforcementBlocked( GetTownIdForSector( sSectorX, sSectorY ) == OMERTA, gGameOptions.ubDifficultyLevel == DIF_LEVEL_INSANE ) )
	{
		Reinforcements::ClampEnemyCountsToMax( total, 255 );
		*pubNumAdmins = (UINT8)total.admins;
		*pubNumTroops = (UINT8)total.troops;
		*pubNumElites = (UINT8)total.elites;
		return;
	}

	GenerateDirectionInfos( sSectorX, sSectorY, &ubDirNumber, pusMoveDir, FALSE, TRUE );

	INT16 sNextSectorX, sNextSectorY;

	for( ubIndex = 0; ubIndex < ubDirNumber; ubIndex++ )
	{
		sNextSectorX = SECTORX(pusMoveDir[ubIndex][0]);
		sNextSectorY = SECTORY(pusMoveDir[ubIndex][0]);

		uiSectorKnowledge = WhatPlayerKnowsAboutEnemiesInSector(sNextSectorX, sNextSectorY);

		if (!fForPlayer || uiSectorKnowledge == KNOWS_HOW_MANY || uiSectorKnowledge == KNOWS_HOW_MANY_AND_WHERE_GOING)
		{
			// sevenfm: no reinforcements from SAM, only reinforcements between town sectors with option ALLOW_REINFORCEMENTS_ONLY_IN_CITIES
			if (AllowReinforceSector(sSectorX, sSectorY, sNextSectorX, sNextSectorY))
			{
				GetNumberOfStationaryEnemiesInSector(sNextSectorX, sNextSectorY, &ubNumAdmins, &ubNumTroops, &ubNumElites);

				Reinforcements::EnemyCounts neighbor;
				neighbor.admins = ubNumAdmins;
				neighbor.troops = ubNumTroops;
				neighbor.elites = ubNumElites;
				Reinforcements::AddStationaryExcessEnemies(total, neighbor, gubReinforcementMinEnemyStaticGroupSize);
			}

			GetNumberOfMobileEnemiesInSectorWithoutRoadBlock(sNextSectorX, sNextSectorY, &ubNumAdmins, &ubNumTroops, &ubNumElites);

			total.admins = (UINT16)(total.admins + ubNumAdmins);
			total.troops = (UINT16)(total.troops + ubNumTroops);
			total.elites = (UINT16)(total.elites + ubNumElites);
		}
	}

	Reinforcements::ClampEnemyCountsToMax( total, 255 );
	*pubNumAdmins = (UINT8)total.admins;
	*pubNumTroops = (UINT8)total.troops;
	*pubNumElites = (UINT8)total.elites;
}

UINT8 NumEnemiesInFiveSectors(INT16 sMapX, INT16 sMapY, BOOLEAN fForPlayer)
{
	UINT8 ubNumAdmins, ubNumTroops, ubNumElites;

	GetNumberOfEnemiesInFiveSectors(sMapX, sMapY, &ubNumAdmins, &ubNumTroops, &ubNumElites, fForPlayer);
	
	return ubNumAdmins + ubNumTroops + ubNumElites;
}

BOOLEAN AllowReinforceSector(INT16 sSectorX, INT16 sSectorY, INT16 sNextSectorX, INT16 sNextSectorY)
{
	return Reinforcements::IsSectorEligibleForReinforcement(
		IsThisSectorASAMSector(sNextSectorX, sNextSectorY, 0) != FALSE,
		gGameExternalOptions.gfAllowReinforcementsOnlyInCity != FALSE,
		GetTownIdForSector(sSectorX, sSectorY) != BLANK_SECTOR,
		GetTownIdForSector(sNextSectorX, sNextSectorY) != BLANK_SECTOR) ? TRUE : FALSE;
}

BOOLEAN IsGroupInARightSectorToReinforce( GROUP *pGroup, INT16 sSectorX, INT16 sSectorY )
{
	UINT16 pusMoveDir[4][3];
	UINT8 ubDirNumber = 0, ubIndex;

	// silversurfer: A group that is already in the right sector is not reinforcement. It's either stationary or mobile. Reinforcements have to come from different sectors.
	// If we allow groups here that are already in the sector we will assign them twice (stationary/mobile + reinforcement)! Not good.
/*	if( pGroup->ubSectorX == sSectorX && pGroup->ubSectorY == sSectorY )
		return TRUE;  //Well, it's in the same sector, so allow to reinforce*/

	if( !gGameExternalOptions.gfAllowReinforcements )
		return FALSE;

	// Gemini: keep Omerta exclusion consistent with GetNumberOfEnemiesInFiveSectors
	if( Reinforcements::IsOmertaReinforcementBlocked( GetTownIdForSector( sSectorX, sSectorY ) == OMERTA, gGameOptions.ubDifficultyLevel == DIF_LEVEL_INSANE ) )
		return FALSE;

	// sevenfm: no reinforcements from SAM, only reinforcements between town sectors with option ALLOW_REINFORCEMENTS_ONLY_IN_CITIES
	//if (!AllowReinforceSector(sSectorX, sSectorY, pGroup->ubSectorX, pGroup->ubSectorY))
		//return FALSE;

	GenerateDirectionInfos( sSectorX, sSectorY, &ubDirNumber, pusMoveDir, FALSE, TRUE );

	for( ubIndex = 0; ubIndex < ubDirNumber; ubIndex++ )
		if( pGroup->ubSectorX == SECTORX( pusMoveDir[ ubIndex ][ 0 ] ) && pGroup->ubSectorY == SECTORY( pusMoveDir[ ubIndex ][ 0 ] ) )
			return TRUE;

	return FALSE;
}

UINT8 GetAdjacentSectors( UINT8 pSectors[4], INT16 sSectorX, INT16 sSectorY )
{
	UINT16 pusMoveDir[4][3];
	UINT8 ubDirNumber = 0, ubIndex;
	UINT8 ubCounter = 0;

	GenerateDirectionInfos( sSectorX, sSectorY, &ubDirNumber, pusMoveDir, FALSE, TRUE );

	for( ubIndex = 0; ubIndex < ubDirNumber; ubIndex++ )
		pSectors[ ubCounter++ ] = (UINT8)pusMoveDir[ ubIndex ][ 0 ];

	return ubCounter;
}

UINT16 CountAllMilitiaInFiveSectors(INT16 sMapX, INT16 sMapY)
{
	UINT16 ubResult = 0;
	UINT16 pusMoveDir[4][3];
	UINT8 ubDirNumber, ubIndex;
	
	ubResult = CountAllMilitiaInSector( sMapX, sMapY );

	if( !gGameExternalOptions.gfAllowReinforcements )
		return ubResult;

	GenerateDirectionInfos( sMapX, sMapY, &ubDirNumber, pusMoveDir, FALSE, TRUE );

	for( ubIndex = 0; ubIndex < ubDirNumber; ubIndex++ )
		ubResult += CountAllMilitiaInSector( SECTORX( pusMoveDir[ ubIndex ][ 0 ] ), SECTORY( pusMoveDir[ ubIndex ][ 0 ] ) );


	return ubResult;
}

GROUP* GetEnemyGroupInSector( INT16 sMapX, INT16 sMapY )
{
	GROUP *curr;
	curr = gpGroupList;
	while( curr )
	{
		// Gemini: skip in-transit groups (fBetweenSectors) so teleporting reinforcements does not leave stale EVENT_GROUP_ARRIVAL
		if( curr->ubSectorX == sMapX && curr->ubSectorY == sMapY && !curr->fPlayer && !curr->fBetweenSectors && curr->ubGroupID )
			return curr;
		curr = curr->next;
	}
	return NULL;
}


UINT8 DoReinforcementAsPendingEnemy( INT16 sMapX, INT16 sMapY )
{
	UINT16 pusMoveDir[4][3];
	UINT8 ubDirNumber = 0, ubIndex;
	GROUP *pGroup;
	//ENEMYGROUP *pEnemyGroup;
	SECTORINFO *pThisSector, *pSector;
	INT16 sMapNextX, sMapNextY;
	
	if( !gGameExternalOptions.gfAllowReinforcements )
		return 255;

	if ( Reinforcements::IsOmertaReinforcementBlocked( GetTownIdForSector( sMapX, sMapY ) == OMERTA, gGameOptions.ubDifficultyLevel == DIF_LEVEL_INSANE ) ) //Madd: skip Omerta //Lal: but not on insane ;-)
		return 255;

	pThisSector = &SectorInfo[ SECTOR( sMapX, sMapY ) ];

	GenerateDirectionInfos( sMapX, sMapY, &ubDirNumber, pusMoveDir, FALSE, TRUE );

	for( ubIndex = 0; ubIndex < ubDirNumber; ubIndex++ )
	{
		sMapNextX = SECTORX(pusMoveDir[ubIndex][0]);
		sMapNextY = SECTORY(pusMoveDir[ubIndex][0]);

		// sevenfm: no reinforcements from SAM, only reinforcements between town sectors with option ALLOW_REINFORCEMENTS_ONLY_IN_CITIES
		if (!AllowReinforceSector(sMapX, sMapY, sMapNextX, sMapNextY))
			continue;

		while ((pGroup = GetEnemyGroupInSector(sMapNextX, sMapNextY)) != NULL)
		{
			pGroup->ubPrevX = pGroup->ubSectorX;
			pGroup->ubPrevY = pGroup->ubSectorY;

			pGroup->ubSectorX = pGroup->ubNextX = (UINT8)sMapX;
			pGroup->ubSectorY = pGroup->ubNextY = (UINT8)sMapY;

			gfPendingEnemies = TRUE;
			ResetMortarsOnTeamCount();
			ResetNumSquadleadersInArmyGroup(); // added by SANDRO
		}
	}

	while( ubDirNumber > 0 )
	{
		ubIndex = Random(ubDirNumber);

		sMapNextX = SECTORX(pusMoveDir[ubIndex][0]);
		sMapNextY = SECTORY(pusMoveDir[ubIndex][0]);

		// sevenfm: no enemy reinforcements from SAM sector
		// option ALLOW_REINFORCEMENTS_ONLY_IN_CITIES applies to enemy too
		// Gemini: check stationary garrison count directly (in-transit mobile groups are skipped above)
		pSector = &SectorInfo[ pusMoveDir[ ubIndex ][ 0 ] ];
		if (AllowReinforceSector(sMapX, sMapY, sMapNextX, sMapNextY) &&
			(pSector->ubNumAdmins + pSector->ubNumTroops + pSector->ubNumElites) > gubReinforcementMinEnemyStaticGroupSize)
		{

			if( pSector->ubNumElites )
			{
				(pThisSector->ubNumElites)++;
				(pSector->ubNumElites)--;
				(pThisSector->ubElitesInBattle)++;
				AddEnemiesToBattle( NULL, (UINT8)pusMoveDir[ ubIndex ][ 2 ], 0, 0, 1, FALSE );
			}else if( pSector->ubNumTroops )
			{
				(pThisSector->ubNumTroops)++;
				(pSector->ubNumTroops)--;
				(pThisSector->ubTroopsInBattle)++;
				AddEnemiesToBattle( NULL, (UINT8)pusMoveDir[ ubIndex ][ 2 ], 0, 1, 0, FALSE );
			}else if( pSector->ubNumAdmins )
			{
				(pThisSector->ubNumAdmins)++;
				(pSector->ubNumAdmins)--;
				(pThisSector->ubAdminsInBattle)++;
				AddEnemiesToBattle( NULL, (UINT8)pusMoveDir[ ubIndex ][ 2 ], 1, 0, 0, FALSE );
			}

			return (UINT8)pusMoveDir[ ubIndex ][ 2 ];
		}
		else
		{
			// If there are no reinforcements from this direction, remove this as a direction
			memcpy( &(pusMoveDir[ubIndex][0]), &(pusMoveDir[ --ubDirNumber][0]), sizeof(pusMoveDir[0]));
		}
	}

	// No reinforcements from other sectors are available
	return 255;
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
	// Gemini: signed militia slot calculation prevents unsigned underflow when active militia > iMaxMilitiaPerSector
	return Reinforcements::ComputeFreeMilitiaSlots(
		ubNumFreeSlots,
		(INT32)gGameExternalOptions.ubGameMaximumNumberOfRebels,
		gGameExternalOptions.iMaxMilitiaPerSector);
}

// strategic militia reinforcements
UINT8 DoReinforcementAsPendingMilitia( INT16 sMapX, INT16 sMapY, UINT8 *pubRank )
{
	UINT16 pusMoveDir[4][3];
	UINT8 ubDirNumber = 0, ubIndex;
	SECTORINFO *pSector;//*pThisSector,

	// sevenfm: check all conditions for militia reinforcements here
	//if (!gGameExternalOptions.gfAllowReinforcements)
	if (!gGameExternalOptions.gfAllowReinforcements || !gGameExternalOptions.fTacticalReinforcements || SectorJammed())
		return 255;

	GenerateDirectionInfos(sMapX, sMapY, &ubDirNumber, pusMoveDir, FALSE, TRUE);

	if (CountAllMilitiaInFiveSectors(sMapX, sMapY) - CountAllMilitiaInSector(sMapX, sMapY) == 0)
	{
		*pubRank = 255;
		return 255;
	}
	else
	{
		for (;;)
		{
			ubIndex = Random(ubDirNumber);
			if (CountAllMilitiaInSector(SECTORX(pusMoveDir[ubIndex][0]), SECTORY(pusMoveDir[ubIndex][0])))
			{
				pSector = &SectorInfo[pusMoveDir[ubIndex][0]];

				if (pSector->ubNumberOfCivsAtLevel[ELITE_MILITIA])
				{
					StrategicAddMilitiaToSector(sMapX, sMapY, ELITE_MILITIA, 1);
					StrategicRemoveMilitiaFromSector(SECTORX(pusMoveDir[ubIndex][0]), SECTORY(pusMoveDir[ubIndex][0]), ELITE_MILITIA, 1);
					*pubRank = ELITE_MILITIA;
				}
				else if (pSector->ubNumberOfCivsAtLevel[REGULAR_MILITIA])
				{
					StrategicAddMilitiaToSector(sMapX, sMapY, REGULAR_MILITIA, 1);
					StrategicRemoveMilitiaFromSector(SECTORX(pusMoveDir[ubIndex][0]), SECTORY(pusMoveDir[ubIndex][0]), REGULAR_MILITIA, 1);
					*pubRank = REGULAR_MILITIA;
				}
				else if (pSector->ubNumberOfCivsAtLevel[GREEN_MILITIA])
				{
					StrategicAddMilitiaToSector(sMapX, sMapY, GREEN_MILITIA, 1);
					StrategicRemoveMilitiaFromSector(SECTORX(pusMoveDir[ubIndex][0]), SECTORY(pusMoveDir[ubIndex][0]), GREEN_MILITIA, 1);
					*pubRank = GREEN_MILITIA;
				}

				return (UINT8)pusMoveDir[ubIndex][2];
			}
		}
	}

	// sevenfm: if could not find reinforcements
	return 255;
}


void AddPossiblePendingMilitiaToBattle()
{
	UINT8 ubSlots;

	// Check if no world is loaded, and is not underground level
	if(!(gWorldSectorX > 0 && gWorldSectorY > 0 && gbWorldSectorZ == 0))//dnl ch57 161009
		return;

	// Gemini: no automatic militia reinforcements during an ambush (manual Radio Operator calls remain allowed)
	if (gubEnemyEncounterCode == ENEMY_AMBUSH_CODE || gubEnemyEncounterCode == BLOODCAT_AMBUSH_CODE)
		return;

	// check if we are not in combat or don't want militia reinforcements
	if ((PlayerMercsInSector( (UINT8)gWorldSectorX, (UINT8)gWorldSectorY, 0 ) == 0) ||
		!(gTacticalStatus.uiFlags & WANT_MILITIA_REINFORCEMENTS) ||
		(NumEnemiesInSector( gWorldSectorX, gWorldSectorY ) == 0)) 
		return;

	if (!gGameExternalOptions.gfAllowReinforcements || !gGameExternalOptions.fTacticalReinforcements || SectorJammed())
		return;

	ubSlots = NumFreeMilitiaSlots();
	if (!ubSlots)
		return;

	// Gemini: begin - replace recursive single-soldier loop & static locals with clean wave loop
	if (Reinforcements::ShouldDelayReinforcementWave(
			gTacticalStatus.Team[MILITIA_TEAM].bAwareOfOpposition,
			gGameExternalOptions.sMinDelayMilitiaReinforcements))
	{
		return;
	}

	Reinforcements::WavePacingConfig cfg;
	cfg.minDelay = gGameExternalOptions.sMinDelayMilitiaReinforcements;
	cfg.rndDelay = gGameExternalOptions.sRndDelayMilitiaReinforcements;
	cfg.minEnter = gGameExternalOptions.sMinEnterMilitiaReinforcements;
	cfg.rndEnter = gGameExternalOptions.sRndEnterMilitiaReinforcements;

	UINT32 uiRndEnter = Random(cfg.rndEnter + 1);
	UINT32 uiRndDelay = (cfg.rndDelay > 1) ? Random(cfg.rndDelay) : 0;
	ubSlots = Reinforcements::ComputeWaveBudget(ubSlots, cfg, uiRndEnter, uiRndDelay);
	if (!ubSlots)
	{
		return;
	}

	UINT8 ubGreensByDir[4] = { 0, 0, 0, 0 };
	UINT8 ubRegsByDir[4] = { 0, 0, 0, 0 };
	UINT8 ubElitesByDir[4] = { 0, 0, 0, 0 };
	BOOLEAN fAnyAdded = FALSE;

	while (ubSlots > 0)
	{
		UINT8 ubRank = 255;
		UINT8 ubInsertionCode = DoReinforcementAsPendingMilitia(gWorldSectorX, gWorldSectorY, &ubRank);
		if (ubInsertionCode > INSERTION_CODE_WEST)
		{
			break;
		}

		if (ubRank == ELITE_MILITIA)
			ubElitesByDir[ubInsertionCode]++;
		else if (ubRank == REGULAR_MILITIA)
			ubRegsByDir[ubInsertionCode]++;
		else if (ubRank == GREEN_MILITIA)
			ubGreensByDir[ubInsertionCode]++;
		else
			break;

		fAnyAdded = TRUE;
		ubSlots--;
	}

	if (fAnyAdded)
	{
		for (UINT8 ubDir = INSERTION_CODE_NORTH; ubDir <= INSERTION_CODE_WEST; ubDir++)
		{
			if (ubGreensByDir[ubDir] || ubRegsByDir[ubDir] || ubElitesByDir[ubDir])
			{
				AddSoldierInitListMilitiaOnEdge(ubDir, ubGreensByDir[ubDir], ubRegsByDir[ubDir], ubElitesByDir[ubDir]);
			}
		}
		gfStrategicMilitiaChangesMade = FALSE; // Handled them here
	}
	// Gemini: end
}

