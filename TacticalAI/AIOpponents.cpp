#include "ai.h"
#include "Weapons.h"
#include "opplist.h"
#include "Points.h"
#include "PathAI.h"
#include "WorldMan.h"
#include "AIInternals.h"
#include "Items.h"
#include "message.h"
#include "los.h"
#include "assignments.h"
#include "Soldier Functions.h"
#include "GameSettings.h"
#include "Buildings.h"
#include "Soldier macros.h"
#include "Render Fun.h"
#include "strategicmap.h"
#include "environment.h"
#include "lighting.h"
#include "Soldier Create.h"
#include "SkillCheck.h"
#include "Vehicles.h"
#include "Game Clock.h"
#include "Rotting Corpses.h"
#include "wcheck.h"
#include "Drugs And Alcohol.h"
#include "Sound Control.h"
#include "SmokeEffects.h"
#include "interface.h"
#include "Structure Wrap.h"
#include "Keys.h"
#include "Rain.h"
#include "Feature/WindowPathing/WindowPathing.h"

// sevenfm_AI: high-resolution timer for ClosestReachableDisturbance performance telemetry (only queried when gfLogsEnabled; rebase QPC ticks to prevent INT64 overflow)
static INT64 GetOppPerfUs(void)
{
	static LARGE_INTEGER sFreq = { 0 };
	static LARGE_INTEGER sBase = { 0 };
	static BOOLEAN sfFreqInit = FALSE;
	if (!sfFreqInit)
	{
		QueryPerformanceFrequency(&sFreq);
		QueryPerformanceCounter(&sBase);
		sfFreqInit = TRUE;
	}
	if (sFreq.QuadPart > 0)
	{
		LARGE_INTEGER liNow;
		QueryPerformanceCounter(&liNow);
		return ((liNow.QuadPart - sBase.QuadPart) * 1000000LL) / sFreq.QuadPart + 1LL;
	}
	return (INT64)GetJA2Clock() * 1000LL + 1LL;
}

INT32 ClosestReachableDisturbance(SOLDIERTYPE *pSoldier, BOOLEAN * pfChangeLevel, UINT8 &ubThreatID, INT32 &sThreatSpot, INT8 &bThreatLevel, UINT8 &ubSeekType)
{
	INT64 iDistStartUs = gfLogsEnabled ? GetOppPerfUs() : 0;
	UINT32 uiOppPaths = 0;
	UINT32 uiNoisePaths = 0;
	UINT32 uiBreachPaths = 0;
	INT32		sGridNo = NOWHERE;
	INT8		bLevel, bClosestLevel = 0;
	BOOLEAN		fClimbingNecessary, fClosestClimbingNecessary = FALSE;
	INT32		iPathCost = 0;
	INT32		sClosestDisturbance = NOWHERE;
	INT32		sDisturbance = NOWHERE;
	UINT32		uiLoop;
	INT32		iShortestPath = 1000;
	UINT8		*pubNoiseVolume;
	INT32		*pusNoiseGridNo;
	INT8		*pbNoiseLevel;
	INT32		sClimbGridNo;
	SOLDIERTYPE *pOpponent;
	SOLDIERTYPE	*pClosestOpponent = NULL;
	BOOLEAN		fHasTNT = FALSE;
	BOOLEAN		fHeavyWeapon = FALSE;

	// sevenfm: safety check
	if ( pfChangeLevel )
	{
		*pfChangeLevel = FALSE;
	}

	ubThreatID = NOBODY;
	sThreatSpot = NOWHERE;
	bThreatLevel = 0;
	ubSeekType = SEEK_NORMAL;

	UINT8 ubCurrentSeekType;

	pubNoiseVolume = &gubPublicNoiseVolume[pSoldier->bTeam];
	pusNoiseGridNo = &gsPublicNoiseGridNo[pSoldier->bTeam];
	pbNoiseLevel = &gbPublicNoiseLevel[pSoldier->bTeam];

	// sevenfm: remember ID of closest known opponent
	UINT8 ubClosestKnownOpponentID;
	INT32 sClosestKnownOpponent = ClosestKnownOpponent(pSoldier, NULL, NULL, &ubClosestKnownOpponentID);

	BOOLEAN fAllowComplexAI = AllowComplexAI(pSoldier);
	BOOLEAN fSawEnemy = GuySawEnemy(pSoldier, SEEN_LAST_TURN);

	if (FindTNT(pSoldier) != NO_SLOT)
	{
		fHasTNT = TRUE;
	}

	if (AIRoleGLOperator(pSoldier))
	{
		fHeavyWeapon = TRUE;
	}

	// reset closest reachable opponent if he is no longer valid
	pOpponent = NULL;
	if (pSoldier->ubClosestReachableOpponentID != NOBODY)
	{
		pOpponent = MercPtrs[pSoldier->ubClosestReachableOpponentID];
	}
	if (pOpponent &&
		(!ValidOpponent(pSoldier, pOpponent) || Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN || TileIsOutOfBounds(KnownLocation(pSoldier, pOpponent->ubID))))
	{
		pSoldier->ubClosestReachableOpponentID = NOBODY;
	}

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];
		ubCurrentSeekType = SEEK_NORMAL;

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		// sevenfm: speed optimization, skip all opponents except last found and closest known
		if ((!pSoldier->aiData.bUnderFire && !fSawEnemy || pSoldier->aiData.bAlertStatus == STATUS_BLACK || !fAllowComplexAI) &&
			pSoldier->ubClosestReachableOpponentID != NOBODY &&
			pOpponent->ubID != pSoldier->ubClosestReachableOpponentID &&
			pOpponent->ubID != ubClosestKnownOpponentID &&
			Knowledge(pSoldier, pSoldier->ubClosestReachableOpponentID) != HEARD_3_TURNS_AGO)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		// if we are standing at that gridno (!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo && bLevel == pSoldier->pathing.bLevel)
		{
			continue;			// next merc
		}

		if (TileIsOutOfBounds(sGridNo))
		{
			// huh?
			continue;
		}

		// by default, we move to opponent location
		sDisturbance = sGridNo;

		// optimization for slow PC - ignore opponent if farther away than closest reachable
		if (!fAllowComplexAI &&
			pClosestOpponent &&
			pClosestOpponent->stats.bLife >= OKLIFE &&
			!pClosestOpponent->IsEmptyVehicle() &&
			!TileIsOutOfBounds(sClosestDisturbance) &&
			PythSpacesAway(pSoldier->sGridNo, sGridNo) > PythSpacesAway(pSoldier->sGridNo, sClosestDisturbance))
		{
			continue;
		}

		// sevenfm: if soldier is zombie and he cannot climb, skip location
		if (pSoldier->IsZombie() && pSoldier->pathing.bLevel != bLevel && !gGameExternalOptions.fZombieCanClimb)
		{
			continue;
		}

		// sevenfm: zombies do not attack vehicles
		if (pSoldier->IsZombie() && (pOpponent->IsTank() || pOpponent->IsVehicle()))
		{
			continue;
		}

		// sevenfm: ignore dying opponent if closest opponent is not dying
		if (pClosestOpponent && pClosestOpponent->stats.bLife >= OKLIFE && pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		// sevenfm: ignore empty vehicles if closest opponent is not empty vehicle
		if (pClosestOpponent && !pClosestOpponent->IsEmptyVehicle() && pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		// sevenfm: ignore tank if soldier has no heavy weapons
		if (pClosestOpponent && 
			!pClosestOpponent->IsTank() && 
			pOpponent->IsTank() && 
			!fHeavyWeapon)
		{
			continue;
		}

		// when in deep water, skip opponents in deep water
		if (DeepWater(pSoldier->sGridNo, pSoldier->pathing.bLevel) && DeepWater(sGridNo, bLevel))
		{
			continue;
		}

		// sevenfm: ignore enemy if he is too far
		if (AICheckSpotTooFar(pSoldier, sGridNo))// || !AICheckRoamingRange(pSoldier, sGridNo))
		{
			continue;
		}

		iPathCost = 0;
		//DebugAI(AI_MSG_INFO, pSoldier, String("found opponent [%d] %s spot %d", pOpponent->ubID, pOpponent->GetName(), sGridNo));

		// check if we can blow up enemy from above or below
		if (pSoldier->bTeam == ENEMY_TEAM &&
			SoldierAI(pSoldier) &&
			fHasTNT &&
			pSoldier->aiData.bAttitude == SEEKENEMY &&
			!AISpecialRole(pSoldier) &&
			!AICheckUnderground() &&
			InARoom(sGridNo, NULL) &&
			IsLocationSittableExcludingPeople(sGridNo, bLevel ? 0 : 1) &&
			(CountCorpsesInRoom(pSoldier, RoomNo(sGridNo), bLevel) || TeamHighPercentKilled(pSoldier->bTeam)))
		{
			uiOppPaths++;
			iPathCost = EstimatePathCostToLocation(pSoldier, sGridNo, bLevel ? 0 : 1, FALSE, &fClimbingNecessary, &sClimbGridNo);
			// move to opponent's location but on different level, use climb spot if necessary
			sDisturbance = fClimbingNecessary ? sClimbGridNo : sGridNo;
			ubCurrentSeekType = SEEK_PLANT_BOMB;
		}		

		// if we don't have a valid path yet
		if (iPathCost == 0)
		{
			uiOppPaths++;
			iPathCost = EstimatePathCostToLocation(pSoldier, sGridNo, bLevel, FALSE, &fClimbingNecessary, &sClimbGridNo);
			sDisturbance = fClimbingNecessary ? sClimbGridNo : sGridNo;
			ubCurrentSeekType = SEEK_NORMAL;
		}

		// check if enemy is in a room and we can blow up wall
		// sevenfm_AI: gate WORLD_MAX wall-breach scan on gfTurnBasedAI to avoid real-time frame hitches
		if (gfTurnBasedAI &&
			pSoldier->bTeam == ENEMY_TEAM &&
			SoldierAI(pSoldier) &&
			fHasTNT &&
			pSoldier->pathing.bLevel == 0 &&
			pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
			!pSoldier->aiData.bUnderFire &&
			pSoldier->aiData.bAttitude == SEEKENEMY &&
			!AISpecialRole(pSoldier) &&			
			!AICheckUnderground() &&
			InARoom(sGridNo) &&
			!SameRoom(sGridNo, pSoldier->sGridNo) &&
			CountFriendsInRoom(pSoldier, RoomNo(sGridNo)) == 0 &&
			(iPathCost == 0 || CountCorpsesInRoom(pSoldier, RoomNo(sGridNo), 0) || TeamHighPercentKilled(pSoldier->bTeam)))
		{
			//DebugAI(AI_MSG_INFO, pSoldier, String("opponent is in a room %d", RoomNo(sGridNo)));
			INT32	sNewSpot;
			UINT8	ubDirection;
			INT32	iNewPathCost = 0;

			// check all tiles around room
			for (INT32 cnt = 0; cnt < WORLD_MAX; cnt++)
			{
				//DebugAI(AI_MSG_INFO, pSoldier, String("8389: TileIsOutOfBounds %d GridNoOnVisibleWorldTile %d SameRoom %d IsLocationSittable %d CorpseWarning %d", TileIsOutOfBounds(cnt), GridNoOnVisibleWorldTile(cnt), SameRoom(cnt, sGridNo), IsLocationSittable(cnt, bLevel), CorpseWarning(pSoldier, cnt, bLevel)));

				// check only tiles in the same room, find wall to blow up
				if (TileIsOutOfBounds(cnt) ||
					!GridNoOnVisibleWorldTile(cnt) ||
					SpacesAway(cnt, sGridNo) > (INT16)(TACTICAL_RANGE / 2) ||
					!SameRoom(cnt, sGridNo) ||
					!IsLocationSittable(cnt, bLevel) ||
					CorpseWarning(pSoldier, cnt, bLevel) && iPathCost > 0)
				{
					continue;
				}

				//DebugAI(AI_MSG_INFO, pSoldier, String("check tile %d in a room %d", cnt, RoomNo(cnt)));
				// check tiles around this spot
				for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
				{
					sNewSpot = NewGridNo(cnt, DirectionInc(ubDirection));

					// check if we can blow up wall here
					if (sNewSpot != cnt &&
						!SameRoom(cnt, sNewSpot) &&
						//!InARoom(sNewSpot, NULL) &&
						//CheckWindow(cnt, ubDirection, gGameExternalOptions.fCanJumpThroughClosedWindows) &&
						gubWorldMovementCosts[sNewSpot][ubDirection][bLevel] >= TRAVELCOST_BLOCKED &&
						gpWorldLevelData[sNewSpot].ubHeight == gpWorldLevelData[cnt].ubHeight &&
						IsLocationSittable(sNewSpot, bLevel))
					{
						//DebugAI(AI_MSG_INFO, pSoldier, String("found obstacle spot %d in a room %d", sNewSpot, RoomNo(sNewSpot)));
						// fClimbingNecessary will be set to FALSE, sClimbGridNo will be set to NOWHERE as we search on the same level
						uiBreachPaths++;
						iNewPathCost = EstimatePathCostToLocation(pSoldier, sNewSpot, bLevel, FALSE, NULL, NULL);
						if (iNewPathCost > 0 && (iPathCost == 0 || iNewPathCost < iPathCost))
						{
							//DebugAI(AI_MSG_INFO, pSoldier, String("spot %d reachable pathcost %d", sNewSpot, iPathCost));
							iPathCost = iNewPathCost;
							// substitute disturbance spot - use tnt location
							sDisturbance = sNewSpot;
							// reset climbing information
							fClimbingNecessary = FALSE;
							sClimbGridNo = NOWHERE;
							ubCurrentSeekType = SEEK_PLANT_BOMB;
						}
					}
				}
			}
		}

		// check if enemy is in a room and we can jump into window
		// sevenfm_AI: gate WORLD_MAX window-jump scan on gfTurnBasedAI to avoid real-time frame hitches
		if (gfTurnBasedAI &&
			pSoldier->bTeam == ENEMY_TEAM &&
			SoldierAI(pSoldier) &&
			gGameExternalOptions.fCanJumpThroughWindows &&
			!fHasTNT &&
			pSoldier->pathing.bLevel == 0 &&
			!AISpecialRole(pSoldier) &&
			pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
			pSoldier->aiData.bAttitude == SEEKENEMY &&
			(iPathCost == 0 || pSoldier->aiData.bAttitude == CUNNINGSOLO || pSoldier->aiData.bAttitude == CUNNINGAID) &&
			!AICheckUnderground() &&
			InARoom(sGridNo) &&
			(iPathCost == 0 || CountCorpsesInRoom(pSoldier, RoomNo(sGridNo), 0) || TeamHighPercentKilled(pSoldier->bTeam)))
		{
			//DebugAI(AI_MSG_INFO, pSoldier, String("opponent is in a room %d", RoomNo(sGridNo)));
			INT32	sNewSpot;
			UINT8	ubDirection;
			INT32	iWindowPathCost = 0;

			// check all tiles around room
			for (INT32 cnt = 0; cnt < WORLD_MAX; cnt++)
			{
				//DebugAI(AI_MSG_INFO, pSoldier, String("8389: TileIsOutOfBounds %d GridNoOnVisibleWorldTile %d SameRoom %d IsLocationSittable %d CorpseWarning %d", TileIsOutOfBounds(cnt), GridNoOnVisibleWorldTile(cnt), SameRoom(cnt, sGridNo), IsLocationSittable(cnt, bLevel), CorpseWarning(pSoldier, cnt, bLevel)));

				// check only tiles in the same room, find window to jump
				if (TileIsOutOfBounds(cnt) ||
					!GridNoOnVisibleWorldTile(cnt) ||
					SpacesAway(cnt, sGridNo) > (INT16)(TACTICAL_RANGE / 2) ||
					!SameRoom(cnt, sGridNo) ||
					!IsLocationSittable(cnt, bLevel) ||
					CorpseWarning(pSoldier, cnt, bLevel) && iPathCost > 0)
				{
					continue;
				}

				//DebugAI(AI_MSG_INFO, pSoldier, String("check tile %d in a room %d", cnt, RoomNo(cnt)));
				// check tiles around this spot
				// sevenfm_AI: windows are cardinal-only; use O(1) runtime window flag check
				for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection += 2)
				{
					sNewSpot = NewGridNo(cnt, DirectionInc(ubDirection));

					// check if we can jump into this room here
					if (sNewSpot != cnt &&
						!InARoom(sNewSpot, NULL) &&
						WindowPathing::HasJumpableWindowFromTile(cnt, ubDirection, gGameExternalOptions.fCanJumpThroughClosedWindows) &&
						IsLocationSittable(sNewSpot, bLevel))
					{
						//DebugAI(AI_MSG_INFO, pSoldier, String("found jumpable spot %d in a room %d", sNewSpot, RoomNo(sNewSpot)));
						// fClimbingNecessary will be set to FALSE, sClimbGridNo will be set to NOWHERE as we search on the same level
						uiBreachPaths++;
						iWindowPathCost = EstimatePathCostToLocation(pSoldier, sNewSpot, bLevel, FALSE, NULL, NULL);
						if (iWindowPathCost > 0 && (iPathCost == 0 || iWindowPathCost < iPathCost))
						{
							//DebugAI(AI_MSG_INFO, pSoldier, String("spot %d reachable pathcost %d", sNewSpot, iPathCost));
							iPathCost = iWindowPathCost;
							// substitute disturbance spot - use jump location
							sDisturbance = sNewSpot;
							// reset climbing information
							fClimbingNecessary = FALSE;
							sClimbGridNo = NOWHERE;
							ubCurrentSeekType = SEEK_JUMP_WINDOW;
						}
					}
				}
			}
		}

		// if we can get there and it's first reachable enemy or closer than other known enemies
		// always switch from dying to not dying
		// always switch from empty vehicle to not empty vehicle
		if (iPathCost != 0 &&
			(TileIsOutOfBounds(sClosestDisturbance) || 
			iPathCost < iShortestPath ||	
			pClosestOpponent && 
			(pClosestOpponent->stats.bLife < OKLIFE || pClosestOpponent->IsEmptyVehicle() || pClosestOpponent->IsTank() && !fHeavyWeapon) && 
			(pOpponent->stats.bLife >= OKLIFE && !pOpponent->IsEmptyVehicle() && (!pOpponent->IsTank() || fHeavyWeapon)))
			)
		{
			sClosestDisturbance = sDisturbance;
			iShortestPath = iPathCost;
			fClosestClimbingNecessary = fClimbingNecessary;
			pClosestOpponent = pOpponent;
			ubThreatID = pOpponent->ubID;
			// store known opponent location as sGridNo and bLevel could be changed
			sThreatSpot = KnownLocation(pSoldier, pOpponent->ubID);
			bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);
			ubSeekType = ubCurrentSeekType;
		}
	}

	// remember closest reachable opponent
	pSoldier->ubClosestReachableOpponentID = ubThreatID;

	// sevenfm_AI: remember personal noise tile tested so public noise does not repeat EstimatePathCostToLocation on the same spot
	INT32 sCheckedPersonalNoiseGrid = NOWHERE;
	INT8 bCheckedPersonalNoiseLevel = 0;

	// if any "misc. noise" was also heard recently
	// sevenfm: skip noise location if too far
	if( !TileIsOutOfBounds(pSoldier->aiData.sNoiseGridno) &&
		pSoldier->aiData.sNoiseGridno != sClosestDisturbance &&
		!AICheckSpotTooFar(pSoldier, pSoldier->aiData.sNoiseGridno) &&
		!GuySawEnemy(pSoldier) &&
		(TileIsOutOfBounds(sClosestDisturbance) || PythSpacesAway(pSoldier->sGridNo, pSoldier->aiData.sNoiseGridno) < PythSpacesAway(pSoldier->sGridNo, sClosestDisturbance) || ubThreatID != NOBODY && Knowledge(pSoldier, ubThreatID) == HEARD_3_TURNS_AGO))
	{
		// test this gridno, too
		sGridNo = pSoldier->aiData.sNoiseGridno;
		bLevel = pSoldier->bNoiseLevel;

		// if we are there (at the noise gridno)
		if (sGridNo == pSoldier->sGridNo)
		{
			for(uiLoop=0; uiLoop<guiNumMercSlots; uiLoop++)//dnl ch58 160813
			{
				pOpponent = MercSlots[uiLoop];
				if(pOpponent && pSoldier->bSide == pOpponent->bSide && pSoldier->ubID != pOpponent->ubID && pSoldier->aiData.sNoiseGridno == pOpponent->aiData.sNoiseGridno)
				{
					pOpponent->aiData.sNoiseGridno = NOWHERE;// Erase for all from the same team as it not useful anymore, this will avoid others to check already tested location
					pOpponent->aiData.ubNoiseVolume = 0;
				}
			}
			pSoldier->aiData.sNoiseGridno = NOWHERE;		// wipe it out, not useful anymore
			pSoldier->aiData.ubNoiseVolume = 0;
		}
		else
		{
			BOOLEAN fFriendNoise = FALSE;
			UINT8 ubNoiseID = WhoIsThere2(sGridNo, bLevel);
			if( ubNoiseID != NOBODY && MercPtrs[ubNoiseID]->bSide == pSoldier->bSide )
			{
				fFriendNoise = TRUE;
			}

			// get the AP cost to get to the location of the noise
			sCheckedPersonalNoiseGrid = sGridNo;
			bCheckedPersonalNoiseLevel = bLevel;
			uiNoisePaths++;
			iPathCost = EstimatePathCostToLocation( pSoldier, sGridNo, bLevel, FALSE, &fClimbingNecessary, &sClimbGridNo );
			// if we can get there
			// sevenfm: only if we don't know enemy location or noise source is close and we have not seen enemy recently
			if (iPathCost != 0 &&
				!fFriendNoise &&
				!pSoldier->IsFlanking() &&
				(TileIsOutOfBounds(sClosestDisturbance) || iPathCost < iShortestPath))
			{
				if (fClimbingNecessary)
					sClosestDisturbance = sClimbGridNo;
				else
					sClosestDisturbance = sGridNo;

				iShortestPath = iPathCost;
				fClosestClimbingNecessary = fClimbingNecessary;

				ubThreatID = ubNoiseID;
				sThreatSpot = sGridNo;
				bThreatLevel = bLevel;

				ubSeekType = SEEK_NORMAL;
			}
		}
	}

	// if any PUBLIC "misc. noise" was also heard recently
	// sevenfm_AI: check *pusNoiseGridNo (not personal sNoiseGridno) and skip duplicate path check when same spot was already tested above
	if( !TileIsOutOfBounds(*pusNoiseGridNo) && 
		*pusNoiseGridNo != sClosestDisturbance &&
		!AICheckSpotTooFar(pSoldier, *pusNoiseGridNo) &&
		!GuySawEnemy(pSoldier) &&
		(TileIsOutOfBounds(sClosestDisturbance) || PythSpacesAway(pSoldier->sGridNo, *pusNoiseGridNo) < PythSpacesAway(pSoldier->sGridNo, sClosestDisturbance) || ubThreatID != NOBODY && Knowledge(pSoldier, ubThreatID) == HEARD_3_TURNS_AGO))
	{
		// test this gridno, too
		sGridNo = *pusNoiseGridNo;
		bLevel = *pbNoiseLevel;

		// if we are not NEAR the noise gridno...
		if( pSoldier->pathing.bLevel != bLevel || 
			PythSpacesAway( pSoldier->sGridNo, sGridNo ) >= DAY_VISION_RANGE / 4 || 
			LOS_Virtual(pSoldier, sGridNo, bLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) == 0)
		{
			if (sGridNo != sCheckedPersonalNoiseGrid || bLevel != bCheckedPersonalNoiseLevel)
			{
				BOOLEAN fFriendNoise = FALSE;
				UINT8 ubNoiseID = WhoIsThere2(sGridNo, bLevel);
				if( ubNoiseID != NOBODY && MercPtrs[ubNoiseID]->bSide == pSoldier->bSide )
				{
					fFriendNoise = TRUE;
				}

				// get the AP cost to get to the location of the noise
				uiNoisePaths++;
				iPathCost = EstimatePathCostToLocation( pSoldier, sGridNo, bLevel, FALSE, &fClimbingNecessary, &sClimbGridNo );
				// if we can get there
				// sevenfm: only if we don't know enemy location or noise source is close and we have not seen enemy recently
				//if (iPathCost != 0 )
				if (iPathCost != 0 &&
					!fFriendNoise &&
					!pSoldier->IsFlanking() &&
					(TileIsOutOfBounds(sClosestDisturbance) || iPathCost < iShortestPath))
				{
					if (fClimbingNecessary)
						sClosestDisturbance = sClimbGridNo;
					else
						sClosestDisturbance = sGridNo;

					iShortestPath = iPathCost;
					fClosestClimbingNecessary = fClimbingNecessary;

					ubThreatID = ubNoiseID;
					sThreatSpot = sGridNo;
					bThreatLevel = bLevel;
					ubSeekType = SEEK_NORMAL;
				}
			}
		}
		else
		{
			// degrade our public noise a bit
			// sevenfm: we are at the same level as noise gridno, very close and have line of sight to it
			if(*pubNoiseVolume > 1)
			{
				(*pubNoiseVolume)--;
			}
		}
	}

	// sevenfm: also consider inspecting watched locations
	/*if(TileIsOutOfBounds(sClosestDisturbance))
	{
		for ( INT8 bLoop = 0; bLoop < NUM_WATCHED_LOCS; bLoop++ )
		{
			sGridNo = gsWatchedLoc[ pSoldier->ubID ][ bLoop ];
			bLevel = gbWatchedLocLevel[ pSoldier->ubID ][ bLoop ];

			// sevenfm: if soldier is zombie and he cannot climb, skip location
			if( pSoldier->IsZombie() && pSoldier->pathing.bLevel != bLevel && !gGameExternalOptions.fZombieCanClimb )
			{
				continue;
			}

			if (!TileIsOutOfBounds(sGridNo) )
			{
				// check if we are standing at this gridno
				if( sGridNo == pSoldier->sGridNo)
				{
					gsWatchedLoc[ pSoldier->ubID ][ bLoop ] =  NOWHERE;
				}
				else
				{
					iPathCost = EstimatePathCostToLocation( pSoldier, sGridNo, bLevel, FALSE, &fClimbingNecessary, &sClimbGridNo );

					// if we can get there and it's first reachable enemy or closer than other known enemies
					if( iPathCost != 0 &&
						(TileIsOutOfBounds(sClosestDisturbance) || iPathCost < iShortestPath) ) 
					{
						if (fClimbingNecessary)
						{
							sClosestDisturbance = sClimbGridNo;
						}
						else
						{
							sClosestDisturbance = sGridNo;
						}

						iShortestPath = iPathCost;
						fClosestClimbingNecessary = fClimbingNecessary;

						ubThreatID = NOBODY;
						sThreatSpot = sGridNo;
						bThreatLevel = bLevel;
					}
				}				
			}
		}
	}*/

#ifdef DEBUGDECISIONS
	if (!TileIsOutOfBounds(sClosestDisturbance))
	{
		AINumMessage("CLOSEST DISTURBANCE is at gridno ",sClosestDisturbance);
	}
#endif

	// sevenfm: safety check
	if ( pfChangeLevel )
	{
		*pfChangeLevel = fClosestClimbingNecessary;
	}

	// sevenfm_AI: log breakdown when slow (>= 5 ms), wall/window breach scans ran, or search returned NOWHERE
	if (gfLogsEnabled)
	{
		INT64 iDistElapsedUs = GetOppPerfUs() - iDistStartUs;
		if (iDistElapsedUs >= 5000 || uiBreachPaths > 0 || TileIsOutOfBounds(sClosestDisturbance))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("ClosestReachableDisturbance stats: oppPaths %u noisePaths %u breachPaths %u ret %d (%.1f ms)",
				uiOppPaths, uiNoisePaths, uiBreachPaths, sClosestDisturbance, (double)iDistElapsedUs / 1000.0));
		}
	}

	return(sClosestDisturbance);
}

INT32 ClosestActiveOpponent(SOLDIERTYPE *pSoldier, INT32 *psGridNo, INT8 *pbLevel, UINT8 *pubOpponentID)
{
	INT32		sGridNo, sClosestOpponent = NOWHERE;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel, bClosestLevel = 0;
	SOLDIERTYPE *pOpponent;
	SOLDIERTYPE *pClosestOpponent = NULL;

	if (pubOpponentID)
	{
		*pubOpponentID = NOBODY;
	}

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sGridNo))
		{
			continue;
		}

		// if we are standing at that gridno(!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo && bLevel == pSoldier->pathing.bLevel)
		{
			continue;			// next merc
		}

		// ignore opponents who are not threat to us
		if (pOpponent->IsCowering() || pOpponent->IsUnconscious() || pOpponent->stats.bLife < OKLIFE || pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		//sRange = PythSpacesAway( pSoldier->sGridNo, sGridNo);
		iRange = GetRangeInCellCoordsFromGridNoDiff(pSoldier->sGridNo, sGridNo);

		if (sClosestOpponent == NOWHERE || iRange < iClosestRange)
		{
			iClosestRange = iRange;
			sClosestOpponent = sGridNo;
			bClosestLevel = bLevel;
			pClosestOpponent = pOpponent;
		}
	}

	if (psGridNo)
		*psGridNo = sClosestOpponent;

	if (pbLevel)
		*pbLevel = bClosestLevel;

	if (pubOpponentID && pClosestOpponent)
		*pubOpponentID = pClosestOpponent->ubID;

	return(sClosestOpponent);
}

INT32 ClosestKnownOpponent(SOLDIERTYPE *pSoldier, INT32 *psGridNo, INT8 *pbLevel, UINT8 *pubOpponentID)
{
	INT32		sGridNo, sClosestOpponent = NOWHERE;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel, bClosestLevel = 0;
	SOLDIERTYPE *pOpponent;
	SOLDIERTYPE *pClosestOpponent = NULL;
	BOOLEAN		fSameBuilding, fClosestSameBuilding = FALSE;

	if (pubOpponentID)
	{
		*pubOpponentID = NOBODY;
	}

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];
		fSameBuilding = FALSE;

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if( Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN )
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sGridNo))
		{
			continue;
		}

		// if we are standing at that gridno(!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo && bLevel == pSoldier->pathing.bLevel)
		{
			continue;			// next merc
		}

		// this function is used only for turning towards closest opponent or changing stance
		// as such, if they AI is in a building,
		// we should ignore people who are on the roof of the same building as the AI
		// sevenfm: check LOS to opponent
		if( bLevel != pSoldier->pathing.bLevel && 
			SameBuilding( pSoldier->sGridNo, sGridNo ) &&			
			!LOS_Virtual(pSoldier, sGridNo, bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
		{
			fSameBuilding = TRUE;
		}

		// avoid switching to empty vehicle/dying opponent/opponent on different level in the same building
		if (pClosestOpponent &&
			(fSameBuilding && !fClosestSameBuilding || 
			pOpponent->IsEmptyVehicle() && !pClosestOpponent->IsEmptyVehicle() ||
			pOpponent->stats.bLife < OKLIFE && !pOpponent->IsZombie() && pClosestOpponent->stats.bLife >= OKLIFE))
		{
			continue;
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		//sRange = PythSpacesAway( pSoldier->sGridNo, sGridNo);
		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sGridNo );

		if (sClosestOpponent == NOWHERE || 
			iRange < iClosestRange || 
			pClosestOpponent && !pClosestOpponent->IsZombie() && pClosestOpponent->stats.bLife < OKLIFE && pOpponent->stats.bLife >= OKLIFE ||
			pClosestOpponent && pClosestOpponent->IsEmptyVehicle() && !pOpponent->IsEmptyVehicle())
		{
			iClosestRange = iRange;
			sClosestOpponent = sGridNo;
			bClosestLevel = bLevel;
			pClosestOpponent = pOpponent;
			fClosestSameBuilding = fSameBuilding;
		}
	}

#ifdef DEBUGDECISIONS	
	if (!TileIsOutOfBounds(sClosestOpponent))
	{
		AINumMessage("CLOSEST OPPONENT is at gridno ",sClosestOpponent);
	}
#endif

	if (psGridNo)
	{
		*psGridNo = sClosestOpponent;
	}
	if (pbLevel)
	{
		*pbLevel = bClosestLevel;
	}
	if (pubOpponentID && pClosestOpponent)
	{
		*pubOpponentID = pClosestOpponent->ubID;
	}
	return( sClosestOpponent );
}

UINT8 ClosestKnownOpponentID(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	UINT8 ubClosestOpponentID = NOBODY;

	INT32		sGridNo;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel;
	SOLDIERTYPE *pOpponent;

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if(TileIsOutOfBounds(sGridNo))
		{
			continue;
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		iRange = GetRangeInCellCoordsFromGridNoDiff(sSpot, sGridNo);

		if (ubClosestOpponentID == NOBODY ||
			iRange < iClosestRange ||
			ubClosestOpponentID != NOBODY && MercPtrs[ubClosestOpponentID] && !MercPtrs[ubClosestOpponentID]->IsZombie() && !pSoldier->IsBoxer() && MercPtrs[ubClosestOpponentID]->stats.bLife < OKLIFE && pOpponent->stats.bLife >= OKLIFE ||
			ubClosestOpponentID != NOBODY && MercPtrs[ubClosestOpponentID] && MercPtrs[ubClosestOpponentID]->IsEmptyVehicle() && !pOpponent->IsEmptyVehicle())
		{
			iClosestRange = iRange;
			ubClosestOpponentID = pOpponent->ubID;
		}
	}

	return ubClosestOpponentID;
}

INT16 DistanceToClosestActiveOpponent(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	INT32		sGridNo;
	UINT32		uiLoop;
	INT8		bLevel;
	SOLDIERTYPE *pOpponent;
	INT16		sDistance, sClosestDistance = -1;

	if(!pSoldier || TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		if(pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		if(pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sGridNo))
		{
			continue;
		}

		sDistance = PythSpacesAway(sSpot, sGridNo);

		if (sClosestDistance < 0 ||
			sDistance < sClosestDistance)
		{
			sClosestDistance = sDistance;
		}
	}

	return sClosestDistance;
}

INT32 ClosestSeenOpponent(SOLDIERTYPE *pSoldier, INT32 * psGridNo, INT8 * pbLevel)
{
	INT32		sGridNo, sClosestOpponent = NOWHERE;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel, bClosestLevel = 0;
	SOLDIERTYPE *pOpponent;

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if( PersonalKnowledge(pSoldier, pOpponent->ubID) != SEEN_CURRENTLY )
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownPersonalLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownPersonalLevel(pSoldier, pOpponent->ubID);

		// if we are standing at that gridno(!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo)
		{
			continue;			// next merc
		}

		// this function is used only for turning towards closest opponent or changing stance
		// as such, if they AI is in a building,
		// we should ignore people who are on the roof of the same building as the AI
		if ( bLevel != pSoldier->pathing.bLevel && 
			SameBuilding( pSoldier->sGridNo, sGridNo ) &&
			!LOS_Virtual(pSoldier, sGridNo, bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
			//!LOS(pSoldier, pOpp, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
		{
			continue;
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		//sRange = PythSpacesAway( pSoldier->sGridNo, sGridNo);
		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sGridNo );

		if (iRange < iClosestRange)
		{
			iClosestRange = iRange;
			sClosestOpponent = sGridNo;
			bClosestLevel = bLevel;
		}
	}

#ifdef DEBUGDECISIONS	
	if (!TileIsOutOfBounds(sClosestOpponent))
	{
		AINumMessage("CLOSEST OPPONENT is at gridno ",sClosestOpponent);
	}
#endif

	if (psGridNo)
	{
		*psGridNo = sClosestOpponent;
	}
	if (pbLevel)
	{
		*pbLevel = bClosestLevel;
	}
	return( sClosestOpponent );
}

INT32 ClosestPC( SOLDIERTYPE *pSoldier, INT32 * psDistance )
{
	// used by NPCs... find the closest PC

	// NOTE: skips EPCs!

	UINT8 ubLoop;
	SOLDIERTYPE		*pTargetSoldier;
	INT32					sMinDist = WORLD_MAX;
	INT32					sDist;
	INT32					sGridNo = NOWHERE;

	// Loop through all mercs on player team
	for (ubLoop = gTacticalStatus.Team[OUR_TEAM].bFirstID; ubLoop <= gTacticalStatus.Team[OUR_TEAM].bLastID; ubLoop++)
	{
		pTargetSoldier = Menptr + ubLoop;

		if (!pTargetSoldier->bActive || !pTargetSoldier->bInSector)
		{
			continue;
		}

		// if not conscious, skip him
		if (pTargetSoldier->stats.bLife < OKLIFE)
		{
			continue;
		}

		if ( AM_AN_EPC( pTargetSoldier ) )
		{
			continue;
		}

		sDist = PythSpacesAway(pSoldier->sGridNo,pTargetSoldier->sGridNo);

		// if this PC is not visible to the soldier, then add a penalty to the distance
		// so that we weight in favour of visible mercs
		if ( pTargetSoldier->bTeam != pSoldier->bTeam && pSoldier->aiData.bOppList[ ubLoop ] != SEEN_CURRENTLY )
		{
			sDist += 10;
		}

		if (sDist < sMinDist)
		{
			sMinDist = sDist;
			sGridNo = pTargetSoldier->sGridNo;
		}
	}

	if ( psDistance )
	{
		*psDistance = sMinDist;
	}

	return( sGridNo );
}

// Flugente: like ClosestPC(...), but does not account for covert or not visible mercs
INT32 ClosestUnDisguisedPC( SOLDIERTYPE *pSoldier, INT32 * psDistance )
{
	// used by NPCs... find the closest PC
	// NOTE: skips EPCs!

	UINT8 ubLoop;
	SOLDIERTYPE		*pTargetSoldier;
	INT32					sMinDist = WORLD_MAX;
	INT32					sDist;
	INT32					sGridNo = NOWHERE;

	// Loop through all mercs on player team
	ubLoop = gTacticalStatus.Team[ OUR_TEAM ].bFirstID;
	for ( ; ubLoop <= gTacticalStatus.Team[ OUR_TEAM ].bLastID; ubLoop++)
	{
		pTargetSoldier = Menptr + ubLoop;

		if (!pTargetSoldier->bActive || !pTargetSoldier->bInSector)
			continue;

		// if not conscious, skip him
		if (pTargetSoldier->stats.bLife < OKLIFE)
			continue;

		if ( AM_AN_EPC( pTargetSoldier ) )
			continue;

		if ( pTargetSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV|SOLDIER_COVERT_SOLDIER) )
			continue;

		sDist = PythSpacesAway(pSoldier->sGridNo,pTargetSoldier->sGridNo);

		// if this PC is not visible to the soldier, then add a penalty to the distance
		// so that we weight in favour of visible mercs
		if ( pTargetSoldier->bTeam != pSoldier->bTeam && pSoldier->aiData.bOppList[ ubLoop ] != SEEN_CURRENTLY )
			continue;

		if (sDist < sMinDist)
		{
			sMinDist = sDist;
			sGridNo = pTargetSoldier->sGridNo;
		}
	}

	if ( psDistance )
	{
		*psDistance = sMinDist;
	}

	return( sGridNo );
}

BOOLEAN TeamSawEnemyPublic( INT8 bTeam, UINT8 ubMax )
{
	UINT8		uiLoop;
	SOLDIERTYPE *pOpponent;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
		{
			continue;
		}

		if( !ValidTeamOpponent(bTeam, pOpponent) )
		{
			continue;
		}

		// check public knowledge
		if( PublicKnowledge(bTeam, pOpponent->ubID) >= SEEN_CURRENTLY &&
			PublicKnowledge(bTeam, pOpponent->ubID) <= ubMax )
		{
			return( TRUE );
		}
	}

	return( FALSE );
}

BOOLEAN TeamHeardEnemyPublic(INT8 bTeam, UINT8 ubMax)
{
	UINT8		uiLoop;
	SOLDIERTYPE *pOpponent;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
		{
			continue;
		}

		if (!ValidTeamOpponent(bTeam, pOpponent))
		{
			continue;
		}

		// check public knowledge
		if (PublicKnowledge(bTeam, pOpponent->ubID) <= HEARD_THIS_TURN &&
			PublicKnowledge(bTeam, pOpponent->ubID) >= ubMax)
		{
			return(TRUE);
		}
	}

	return(FALSE);
}

BOOLEAN GuySawEnemy( SOLDIERTYPE * pSoldier, UINT8 ubMax )
{
	UINT8		uiLoop;
	SOLDIERTYPE *pOpponent;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
		{
			continue;
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if this guy SAW an enemy recently...
		if( PersonalKnowledge(pSoldier, pOpponent->ubID) >= SEEN_CURRENTLY &&
			PersonalKnowledge(pSoldier, pOpponent->ubID) <= ubMax )
		{
			return( TRUE );
		}
	}

	return( FALSE );
}

BOOLEAN GuyHeardEnemy( SOLDIERTYPE * pSoldier, UINT8 ubMax )
{
	UINT8		uiLoop;
	SOLDIERTYPE *pOpponent;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
		{
			continue;
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if this guy heard an enemy recently...
		if( PersonalKnowledge(pSoldier, pOpponent->ubID) <= HEARD_THIS_TURN &&
			PersonalKnowledge(pSoldier, pOpponent->ubID) >= ubMax )
		{
			return( TRUE );
		}
	}

	return( FALSE );
}

BOOLEAN ArmySeesOpponents( void )
{
	INT32				cnt;
	SOLDIERTYPE *		pSoldier;

	for ( cnt = gTacticalStatus.Team[ ENEMY_TEAM ].bFirstID; cnt <= gTacticalStatus.Team[ ENEMY_TEAM ].bLastID; cnt++ )
	{
		pSoldier = MercPtrs[ cnt ];

		// sevenfm: check only valid opponents
		if( pSoldier->bActive && 
			pSoldier->bInSector && 
			pSoldier->stats.bLife >= OKLIFE && 
			//pSoldier->aiData.bOppCnt > 0 &&
			GuySawEnemy(pSoldier, SEEN_CURRENTLY) )
		{
			return( TRUE );
		}
	}

	return( FALSE );
}

UINT8 CountSeenEnemiesLastTurn( SOLDIERTYPE *pSoldier, BOOLEAN fOnlyPublicKnown )
{
	CHECKF(pSoldier);

	UINT8		uiLoop;
	SOLDIERTYPE *pOpponent;
	UINT8		cnt = 0;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
		{
			continue;
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if this guy SAW an enemy recently...
		if( PersonalKnowledge(pSoldier, pOpponent->ubID) >= SEEN_CURRENTLY &&
			PersonalKnowledge(pSoldier, pOpponent->ubID) <= SEEN_LAST_TURN &&
			(!fOnlyPublicKnown || PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) != NOT_HEARD_OR_SEEN) )
		{
			cnt++;
		}
	}

	return cnt;
}

UINT8 CountEngagedEnemiesLastTurn(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	UINT8		uiLoop;
	SOLDIERTYPE *pOpponent;
	UINT8		cnt = 0;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// check if we saw enemy or attacked him or he saw us or attacked us
		/*if (PersonalKnowledge(pSoldier, pOpponent->ubID) >= SEEN_CURRENTLY && PersonalKnowledge(pSoldier, pOpponent->ubID) <= SEEN_LAST_TURN ||
			PersonalKnowledge(pOpponent, pSoldier->ubID) >= SEEN_CURRENTLY && PersonalKnowledge(pOpponent, pSoldier->ubID) <= SEEN_LAST_TURN ||
			pOpponent->ubID == pSoldier->ubPreviousAttackerID ||
			pSoldier->ubID == pOpponent->ubPreviousAttackerID )
		{
			cnt++;
		}*/

		// check that we saw or attacked enemy last turn
		if (PersonalKnowledge(pSoldier, pOpponent->ubID) >= SEEN_CURRENTLY && PersonalKnowledge(pSoldier, pOpponent->ubID) <= SEEN_LAST_TURN ||
			pOpponent->ubID == pSoldier->ubPreviousAttackerID)
		{
			cnt++;
		}
	}

	return cnt;
}

// return TRUE if there are soldiers in team who see enemy currently
BOOLEAN TeamSawEnemy( INT8 bTeam, UINT8 ubMax  )
{
	SOLDIERTYPE * pFriend;

	if( bTeam >= MAXTEAMS )
	{
		return FALSE;
	}

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];		

		// Make sure that character is alive, not too shocked, and conscious
		if (pFriend &&
			pFriend->bActive &&	
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsCowering() &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			GuySawEnemy(pFriend, ubMax) )
		{
			return TRUE;
		}
	}

	return FALSE;
}

UINT8 ClosestOpponentInContactID(SOLDIERTYPE *pSoldier, INT32 sSpot, BOOLEAN fCheckSight)
{
	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	UINT8 ubClosestOpponentID = NOBODY;
	INT32 sClosestDistance = 0;
	INT32 sDistance = 0;

	INT32		sThreatLoc;
	INT8		bThreatLevel;

	// find closest opponent who can possibly see us
	// look through all opponents for those we know of
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		// obtain opponent's location and level
		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		// check that our knowledge is correct
		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		// skip if opponent too far
		/*if( PythSpacesAway(sThreatLoc, sSpot) > DAY_VISION_RANGE * 2 )
		{
		continue;
		}*/

		sDistance = PythSpacesAway(sSpot, sThreatLoc);
		if (ubClosestOpponentID == NOBODY || sDistance < sClosestDistance)
		{
			// check that these soldiers are in contact
			if (PersonalKnowledge(pSoldier, pOpponent->ubID) == SEEN_CURRENTLY ||
				PersonalKnowledge(pSoldier, pOpponent->ubID) == SEEN_THIS_TURN ||
				PersonalKnowledge(pSoldier, pOpponent->ubID) == SEEN_LAST_TURN ||
				pSoldier->sLastTarget != NOWHERE && (pSoldier->sLastTarget == sThreatLoc || pOpponent->ubPreviousAttackerID == pSoldier->ubID || pOpponent->ubNextToPreviousAttackerID == pSoldier->ubID) ||
				pOpponent->sLastTarget != NOWHERE && (pOpponent->sLastTarget == pSoldier->sGridNo || pSoldier->ubPreviousAttackerID == pOpponent->ubID || pSoldier->ubNextToPreviousAttackerID == pOpponent->ubID) ||
				PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == SEEN_CURRENTLY && (PersonalKnowledge(pOpponent, pSoldier->ubID) == SEEN_CURRENTLY || PersonalKnowledge(pOpponent, pSoldier->ubID) == SEEN_THIS_TURN) ||
				fCheckSight && LOS_Location(sThreatLoc, bThreatLevel, sSpot, pSoldier->pathing.bLevel, NO_DISTANCE_LIMIT))
			{
				ubClosestOpponentID = pOpponent->ubID;
				sClosestDistance = sDistance;
			}
		}
	}

	return ubClosestOpponentID;
}

// find closest unseen this turn opponent that can be possibly seen
INT32 ClosestPossiblySeenOpponent(SOLDIERTYPE *pSoldier, INT32 * psGridNo, INT8 * pbLevel)
{
	INT32		sGridNo, sClosestOpponent = NOWHERE;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel, bClosestLevel = 0;
	SOLDIERTYPE *pOpponent;
	SOLDIERTYPE *pClosestOpponent = NULL;

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if( Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN )
		{
			continue;
		}

		// sevenfm: ignore recently seen opponent
		/*if ( *pbPersOL == SEEN_CURRENTLY || *pbPersOL == SEEN_THIS_TURN )
		{
			continue;			// next merc
		}*/

		// obtain opponent's location and level
		sGridNo = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		// sevenfm: safety check
		if(TileIsOutOfBounds(sGridNo))
		{
			continue;			// next merc
		}

		// if we are standing at that gridno(!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo)
		{
			continue;			// next merc
		}
		
		// sevenfm: ignore opponents that we cannot see after turning
		if (LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, sGridNo, bLevel, CALC_FROM_ALL_DIRS) == 0 ||
			LOS_Soldier(pSoldier, pOpponent, LOS_NORMAL, CALC_FROM_ALL_DIRS) == 0)
		{
			continue;			// next merc
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		//sRange = PythSpacesAway( pSoldier->sGridNo, sGridNo);
		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sGridNo );

		if (sClosestOpponent == NOWHERE || 
			iRange < iClosestRange || 
			pClosestOpponent && 
			(pClosestOpponent->stats.bLife < OKLIFE && pOpponent->stats.bLife >= OKLIFE || 
			pClosestOpponent->IsCowering() && !pOpponent->IsCowering() || 
			pClosestOpponent->IsUnconscious() && !pOpponent->IsUnconscious()))
		{
			iClosestRange = iRange;
			sClosestOpponent = sGridNo;
			bClosestLevel = bLevel;
			pClosestOpponent = pOpponent;
		}
	}

	if (psGridNo)
	{
		*psGridNo = sClosestOpponent;
	}
	if (pbLevel)
	{
		*pbLevel = bClosestLevel;
	}
	return( sClosestOpponent );
}

INT32 ClosestUnseenOpponent(SOLDIERTYPE *pSoldier, INT32 * psGridNo, INT8 * pbLevel)
{
	INT32		sGridNo, sClosestOpponent = NOWHERE;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel, bClosestLevel = 0;
	SOLDIERTYPE *pOpponent;

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}		

		// ignore dying, cowering or unconscious
		if (pOpponent->stats.bLife < OKLIFE || pOpponent->IsCowering() || pOpponent->IsUnconscious())
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if( Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN )
		{
			continue;
		}

		// sevenfm: ignore seen opponents
		if( PersonalKnowledge(pSoldier, pOpponent->ubID) == SEEN_CURRENTLY || 
			PersonalKnowledge(pSoldier, pOpponent->ubID) == SEEN_THIS_TURN || 
			PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == SEEN_CURRENTLY )
		{
			continue;			// next merc
		}

		// obtain opponent's location and level
		sGridNo = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		// sevenfm: safety check
		if(TileIsOutOfBounds(sGridNo))
		{
			continue;			// next merc
		}

		// if we are standing at that gridno(!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo)
		{
			continue;			// next merc
		}		

		// sevenfm: ignore opponents that we cannot see after turning
		if( LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, sGridNo, bLevel, CALC_FROM_ALL_DIRS) == 0 ||
			LOS_Soldier(pSoldier, pOpponent, LOS_NORMAL, CALC_FROM_ALL_DIRS) == 0)
		{
			continue;			// next merc
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		//sRange = PythSpacesAway( pSoldier->sGridNo, sGridNo);
		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sGridNo );

		if (sClosestOpponent == NOWHERE || iRange < iClosestRange)
		{
			iClosestRange = iRange;
			sClosestOpponent = sGridNo;
			bClosestLevel = bLevel;
		}
	}

	if (psGridNo)
	{
		*psGridNo = sClosestOpponent;
	}
	if (pbLevel)
	{
		*pbLevel = bClosestLevel;
	}
	return( sClosestOpponent );
}

INT32 ClosestSeenThisTurnOpponent(SOLDIERTYPE *pSoldier, INT32 * psGridNo, INT8 * pbLevel)
{
	CHECKF(pSoldier);

	INT32		sGridNo, sClosestOpponent = NOWHERE;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel, bClosestLevel = 0;
	SOLDIERTYPE *pOpp;


	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpp = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpp)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpp) )
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if( PersonalKnowledge(pSoldier, pOpp->ubID) != SEEN_CURRENTLY &&
			PersonalKnowledge(pSoldier, pOpp->ubID) != SEEN_THIS_TURN )
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownPersonalLocation(pSoldier, pOpp->ubID);
		bLevel = KnownPersonalLevel(pSoldier, pOpp->ubID);

		// check that knowledge is correct
		if( TileIsOutOfBounds(sGridNo) )
		{
			continue;
		}

		// if we are standing at that gridno(!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo)
		{
			continue;			// next merc
		}

		// this function is used only for turning towards closest opponent or changing stance
		// as such, if they AI is in a building,
		// we should ignore people who are on the roof of the same building as the AI
		// sevenfm: check LOS
		if( bLevel != pSoldier->pathing.bLevel && 
			SameBuilding( pSoldier->sGridNo, sGridNo ) &&
			!LOS_Virtual(pSoldier, sGridNo, bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
		{
			continue;
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		//sRange = PythSpacesAway( pSoldier->sGridNo, sGridNo);
		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sGridNo );

		if (iRange < iClosestRange)
		{
			iClosestRange = iRange;
			sClosestOpponent = sGridNo;
			bClosestLevel = bLevel;
		}
	}

	if (psGridNo)
	{
		*psGridNo = sClosestOpponent;
	}
	if (pbLevel)
	{
		*pbLevel = bClosestLevel;
	}
	return( sClosestOpponent );
}

INT32 ClosestSeenLastTurnOpponent(SOLDIERTYPE *pSoldier, INT32 * psGridNo, INT8 * pbLevel)
{
	CHECKF(pSoldier);

	INT32		sGridNo, sClosestOpponent = NOWHERE;
	UINT32		uiLoop;
	INT32		iRange, iClosestRange = 1500;
	INT8		bLevel, bClosestLevel = 0;
	SOLDIERTYPE *pOpp;

	// look through this man's personal & public opplists for opponents known
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpp = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpp)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpp) )
		{
			continue;
		}

		// if this opponent is unknown personally and publicly
		if( PersonalKnowledge(pSoldier, pOpp->ubID) != SEEN_CURRENTLY &&
			PersonalKnowledge(pSoldier, pOpp->ubID) != SEEN_THIS_TURN &&
			PersonalKnowledge(pSoldier, pOpp->ubID) != SEEN_LAST_TURN )
		{
			continue;
		}

		// obtain opponent's location and level
		sGridNo = KnownPersonalLocation(pSoldier, pOpp->ubID);
		bLevel = KnownPersonalLevel(pSoldier, pOpp->ubID);

		// check that knowledge is correct
		if( TileIsOutOfBounds(sGridNo) )
		{
			continue;
		}

		// if we are standing at that gridno(!, obviously our info is old...)
		if (sGridNo == pSoldier->sGridNo)
		{
			continue;			// next merc
		}

		// this function is used only for turning towards closest opponent or changing stance
		// as such, if they AI is in a building,
		// we should ignore people who are on the roof of the same building as the AI
		if( bLevel != pSoldier->pathing.bLevel && 
			SameBuilding( pSoldier->sGridNo, sGridNo ) &&
			!LOS_Virtual(pSoldier, sGridNo, bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
		{
			continue;
		}

		// I hope this will be good enough; otherwise we need a fractional/world-units-based 2D distance function
		//sRange = PythSpacesAway( pSoldier->sGridNo, sGridNo);
		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sGridNo );

		if (iRange < iClosestRange)
		{
			iClosestRange = iRange;
			sClosestOpponent = sGridNo;
			bClosestLevel = bLevel;
		}
	}

	if (psGridNo)
	{
		*psGridNo = sClosestOpponent;
	}
	if (pbLevel)
	{
		*pbLevel = bClosestLevel;
	}
	return( sClosestOpponent );
}

BOOLEAN TeamSeesGridNo( INT8 bTeam, INT32 sGridNo, INT8 bLevel, INT8 bStance )
{
	SOLDIERTYPE *pFriend;
	UINT16 cnt;
	UINT8 ubFriends = 0;

	if( bTeam >= MAXTEAMS )
	{
		return 0;
	}

	for ( cnt = gTacticalStatus.Team[ bTeam ].bFirstID; cnt <= gTacticalStatus.Team[ bTeam ].bLastID; cnt++ )
	{
		pFriend = MercPtrs[ cnt ];

		if( pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed )
		{
			if( (PythSpacesAway(pFriend->sGridNo, sGridNo) < (INT16)MAX_VISION_RANGE || pFriend->ubDirection == AIDirection(pFriend->sGridNo, sGridNo) && (WeaponReady(pFriend) || pFriend->IsSpotting())) &&
				LOS_Virtual(pFriend, sGridNo, bLevel, bStance, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
			{
				return TRUE;
			}
		}
	}	

	return FALSE;
}

BOOLEAN TeamAtGridno( INT8 bTeam, INT32 sGridNo, INT8 bLevel)
{
	SOLDIERTYPE *pFriend;
	UINT16 cnt;
	UINT8 ubFriends = 0;

	if( bTeam >= MAXTEAMS )
	{
		return 0;
	}

	for ( cnt = gTacticalStatus.Team[ bTeam ].bFirstID; cnt <= gTacticalStatus.Team[ bTeam ].bLastID; cnt++ )
	{
		pFriend = MercPtrs[ cnt ];

		if( pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			pFriend->sGridNo == sGridNo &&
			pFriend->pathing.bLevel == bLevel )
		{
			return TRUE;
		}
	}	

	return FALSE;
}

BOOLEAN TeamKnowsSoldier( INT8 bTeam, UINT8 ubID )
{
	SOLDIERTYPE *pFriend;
	UINT16 cnt;

	if( bTeam >= MAXTEAMS || ubID == NOBODY )
	{
		return FALSE;
	}

	if( gbPublicOpplist[bTeam][ubID] != NOT_HEARD_OR_SEEN )
	{
		return TRUE;
	}

	for ( cnt = gTacticalStatus.Team[ bTeam ].bFirstID; cnt <= gTacticalStatus.Team[ bTeam ].bLastID; cnt++ )
	{
		pFriend = MercPtrs[ cnt ];

		if( pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			pFriend->aiData.bOppList[ ubID ] != NOT_HEARD_OR_SEEN )
		{
			return TRUE;
		}
	}	

	return FALSE;
}

BOOLEAN GuyKnowsEnemyPosition( SOLDIERTYPE * pSoldier )
{
	CHECKF(pSoldier);

	UINT8		uiLoop;
	SOLDIERTYPE *pOpponent;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
		{
			continue;
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if this guy knows something about this enemy
		if( Knowledge(pSoldier, pOpponent->ubID) != NOT_HEARD_OR_SEEN )
		{
			return( TRUE );
		}
	}

	/*INT32 sGridNo;
	INT8 bLevel;

	// sevenfm: also consider watched locations
	for ( INT8 bLoop = 0; bLoop < NUM_WATCHED_LOCS; bLoop++ )
	{
		sGridNo = gsWatchedLoc[ pSoldier->ubID ][ bLoop ];
		bLevel = gbWatchedLocLevel[ pSoldier->ubID ][ bLoop ];

		if ( !TileIsOutOfBounds(sGridNo) )
		{
			return TRUE;
		}
	}*/

	return( FALSE );
}

UINT8 CountPublicKnownEnemies( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sDistance )
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	UINT8		ubNum = 0;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// check public knowledge
		if( PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == NOT_HEARD_OR_SEEN )
		{
			continue;
		}

		sThreatLoc = KnownPublicLocation(pSoldier->bTeam, pOpponent->ubID);
		iThreatLevel = KnownPublicLevel(pSoldier->bTeam, pOpponent->ubID);

		if( TileIsOutOfBounds(sThreatLoc) )
		{
			continue;
		}

		// check distance
		if( PythSpacesAway(sThreatLoc, sGridNo ) > sDistance )
		{
			continue;
		}

		ubNum++;
	}

	return ubNum;
}

UINT8 CountPublicKnownEnemies(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	UINT8		ubNum = 0;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// check public knowledge
		if (PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sThreatLoc = KnownPublicLocation(pSoldier->bTeam, pOpponent->ubID);
		iThreatLevel = KnownPublicLevel(pSoldier->bTeam, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		ubNum++;
	}

	return ubNum;
}

UINT16 SumDistanceToKnownEnemiesInRoom(SOLDIERTYPE *pSoldier, UINT16 usRoom, INT32 sSpot)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	UINT8		ubNum = 0;
	UINT16		usSum = 0;
	UINT16		usRoomNo;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// check public knowledge
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		iThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		// check room
		if (!InARoom(sThreatLoc, &usRoomNo))
		{
			continue;
		}

		if (usRoomNo != usRoom)
		{
			continue;
		}

		ubNum++;
		usSum += PythSpacesAway(sThreatLoc, sSpot);
	}

	return usSum;
}

UINT8 CountKnownEnemiesInRoom(SOLDIERTYPE *pSoldier, UINT16 usRoom)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	UINT8		ubNum = 0;
	UINT16		usRoomNo;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// check public knowledge
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		iThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		// check room
		if (!InARoom(sThreatLoc, &usRoomNo))
		{
			continue;
		}

		if( usRoomNo != usRoom )
		{
			continue;
		}

		ubNum++;
	}

	return ubNum;
}

UINT8 CountKnownEnemies(SOLDIERTYPE *pSoldier, INT32 sSpot, INT16 sDistance, INT8 bLevel)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		bThreatLevel;

	UINT8		ubNum = 0;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// check knowledge
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		if (PythSpacesAway(sSpot, sThreatLoc) > sDistance)
		{
			continue;
		}

		if (bLevel >= 0 && bThreatLevel != bLevel)
		{
			continue;
		}

		ubNum++;
	}

	return ubNum;
}

UINT8 CountKnownEnemiesInDirection(SOLDIERTYPE *pSoldier, UINT8 ubDirection, INT16 sDistance, BOOLEAN fAdjacent)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	UINT8		ubNum = 0;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// check knowledge
		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		iThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		if (PythSpacesAway(pSoldier->sGridNo, sThreatLoc) > sDistance)
		{
			continue;
		}

		if (AIDirection(pSoldier->sGridNo, sThreatLoc) != ubDirection &&
			(!fAdjacent || AIDirection(pSoldier->sGridNo, sThreatLoc) != gOneCDirection[ubDirection] &&	AIDirection(pSoldier->sGridNo, sThreatLoc) != gOneCCDirection[ubDirection]))
		{
			continue;
		}

		ubNum++;
	}

	return ubNum;
}

// first call PrepareThreatlist to make threat list
UINT8 ClosestKnownThreatID(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	
	UINT32	uiLoop;
	INT32	sClosestOpponent = NOWHERE;
	INT32	iRange, iClosestRange;
	UINT8	ubClosestOpponentID = NOBODY;
	
	// use global defined threat list
	for (uiLoop = 0; uiLoop < guiThreatCnt; uiLoop++)
	{
		// if for some reason we have incorrect location
		if( TileIsOutOfBounds(Threat[uiLoop].sGridNo) )
			continue;

		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, Threat[uiLoop].sGridNo );

		if ( ubClosestOpponentID ==  NOBODY || iRange < iClosestRange )
		{
			ubClosestOpponentID = Threat[uiLoop].pOpponent->ubID;			
			iClosestRange = iRange;
			sClosestOpponent = Threat[uiLoop].sGridNo;
		}
	}

	return( ubClosestOpponentID );
}

// first call PrepareThreatlist to make threat list
UINT8 ClosestSeenThreatID(SOLDIERTYPE *pSoldier, UINT8 ubMax)
{
	CHECKF(pSoldier);
	
	UINT32	uiLoop;
	INT32	sClosestOpponent = NOWHERE;
	INT32	iRange, iClosestRange;
	UINT8	ubClosestOpponentID = NOBODY;

	// use global defined threat list
	for (uiLoop = 0; uiLoop < guiThreatCnt; uiLoop++)
	{
		// if for some reason we have incorrect location
		if( TileIsOutOfBounds(Threat[uiLoop].sGridNo) )
			continue;

		// check knowledge
		if (Threat[uiLoop].bPersonalKnowledge < SEEN_CURRENTLY || Threat[uiLoop].bPersonalKnowledge > ubMax)
			continue;

		iRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, Threat[uiLoop].sGridNo );

		if ( ubClosestOpponentID ==  NOBODY || iRange < iClosestRange )
		{
			ubClosestOpponentID = Threat[uiLoop].pOpponent->ubID;			
			iClosestRange = iRange;
			sClosestOpponent = Threat[uiLoop].sGridNo;
		}
	}

	return( ubClosestOpponentID );
}

void PrepareThreatlist( SOLDIERTYPE *pSoldier )
{
	SOLDIERTYPE *pOpponent;
	INT32	iThreatRange, iClosestThreatRange = 1500;
	UINT32	uiLoop;
	INT8	bPersonalKnowledge;
	INT8	bPublicKnowledge;
	INT8	bKnowledge;
	INT32	sThreatLoc;
	INT8	bThreatLevel;
	INT32	iThreatCertainty;
	// sevenfm_AI: convert AI_PATHCOST_RADIUS from tiles to cell coords to match MAX_THREAT_RANGE
	INT32	iMaxThreatRange = MAX_THREAT_RANGE + AI_PATHCOST_RADIUS * CELL_X_SIZE;

	guiThreatCnt = 0;

	if(!pSoldier)
		return;

	// look through all opponents for those we know of
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		if(pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		bKnowledge = Knowledge(pSoldier, pOpponent->ubID);
		bPersonalKnowledge = PersonalKnowledge(pSoldier, pOpponent->ubID);
		bPublicKnowledge = PublicKnowledge(pSoldier->bTeam, pOpponent->ubID);

		// sevenfm: use attacker
		/*if( pSoldier->ubPreviousAttackerID != NOBODY && pSoldier->ubPreviousAttackerID == pOpponent->ubID )
		{
			sThreatLoc = pOpponent->sGridNo;
			iThreatCertainty = ThreatPercent[6];
			bThreatLevel = pOpponent->pathing.bLevel;

			bKnowledge = HEARD_3_TURNS_AGO;
			bPersonalKnowledge = HEARD_3_TURNS_AGO;
			bPublicKnowledge = NOT_HEARD_OR_SEEN;
		}*/

		// if this opponent is unknown personally and publicly
		if( bKnowledge == NOT_HEARD_OR_SEEN )
		{
			continue;			// next merc
		}			

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);
		iThreatCertainty = ThreatPercent[bKnowledge - OLDEST_HEARD_VALUE];

		// safety check
		if( TileIsOutOfBounds(sThreatLoc) )
		{
			continue;
		}

		// calculate how far away this threat is (in adjusted pixels)
		iThreatRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sThreatLoc );

		// if this opponent is believed to be too far away to really be a threat
		if (iThreatRange > iMaxThreatRange)
		{
			continue;			// check next opponent
		}

		// remember this opponent as a current threat, but DON'T REDUCE FOR COVER!
		Threat[guiThreatCnt].iValue = CalcManThreatValue(pOpponent,pSoldier->sGridNo,FALSE,pSoldier);

		// if the opponent is no threat at all for some reason
		if (Threat[guiThreatCnt].iValue == -999)
		{
			continue;			// check next opponent
		}

		Threat[guiThreatCnt].pOpponent	= pOpponent;
		Threat[guiThreatCnt].sGridNo	= sThreatLoc;
		Threat[guiThreatCnt].iCertainty	= iThreatCertainty;
		Threat[guiThreatCnt].iOrigRange	= iThreatRange;

		// calculate how many APs he will have at the start of the next turn
		//Threat[guiThreatCnt].iAPs = pOpponent->CalcActionPoints();
		Threat[guiThreatCnt].iAPs = AICalcActionPoints(pOpponent);

		// sevenfm: more information
		Threat[guiThreatCnt].bLevel = bThreatLevel;
		Threat[guiThreatCnt].bKnowledge = bKnowledge;
		Threat[guiThreatCnt].bPersonalKnowledge = bPersonalKnowledge;
		Threat[guiThreatCnt].bPublicKnowledge = bPublicKnowledge;

		if (iThreatRange < iClosestThreatRange)
		{
			iClosestThreatRange = iThreatRange;
		}

		//DebugCover(pSoldier, String("found opponent [%d] GridNo=%d (real=%d) certainty=%d threat range=%d threat AP=%d", pOpponent->ubID, sThreatLoc, pOpponent->sGridNo, iThreatCertainty, iThreatRange));

		guiThreatCnt++;
	}
}

UINT8 CountSeenCovertOpponents( SOLDIERTYPE *pSoldier, UINT8 ubMax )
{
	CHECKF(pSoldier);

	UINT8	ubTeamLoop;
	UINT8	ubIDLoop;
	UINT8	cnt = 0;

	for( ubTeamLoop = 0; ubTeamLoop < MAXTEAMS; ubTeamLoop++ )
	{
		if( !gTacticalStatus.Team[ubTeamLoop].bTeamActive )
			continue;

		if( gTacticalStatus.Team[ ubTeamLoop ].bSide != pSoldier->bSide )
		{
			// consider guys in this team, which isn't on our side
			for( ubIDLoop = gTacticalStatus.Team[ ubTeamLoop ].bFirstID; ubIDLoop <= gTacticalStatus.Team[ ubTeamLoop ].bLastID; ubIDLoop++ )
			{
				// check that opponent is covert and we see him currently
				if( MercPtrs[ubIDLoop] &&
					PersonalKnowledge(pSoldier, ubIDLoop) >= SEEN_CURRENTLY &&
					PersonalKnowledge(pSoldier, ubIDLoop) <= ubMax &&
					MercPtrs[ubIDLoop]->IsCovert() )
					//MercPtrs[ubIDLoop]->usSoldierFlagMask & (SOLDIER_COVERT_CIV|SOLDIER_COVERT_SOLDIER) )
				{
					cnt++;
				}
			}
		}
	}

	return cnt;
}

UINT8 CountNearbyKnownCovertOpponents( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	UINT8	ubTeamLoop;
	UINT8	ubIDLoop;
	UINT8	cnt = 0;
	INT8	bKnowledge;

	for( ubTeamLoop = 0; ubTeamLoop < MAXTEAMS; ubTeamLoop++ )
	{
		if( !gTacticalStatus.Team[ubTeamLoop].bTeamActive )
			continue;

		if( gTacticalStatus.Team[ ubTeamLoop ].bSide != pSoldier->bSide )
		{
			// consider guys in this team, which isn't on our side
			for( ubIDLoop = gTacticalStatus.Team[ ubTeamLoop ].bFirstID; ubIDLoop <= gTacticalStatus.Team[ ubTeamLoop ].bLastID; ubIDLoop++ )
			{
				if( !MercPtrs[ubIDLoop] )
				{
					continue;
				}

				bKnowledge = PersonalKnowledge(pSoldier, ubIDLoop);

				// check that opponent is covert and we see him currently
				if( (bKnowledge == SEEN_CURRENTLY ||
					bKnowledge == SEEN_THIS_TURN ||
					bKnowledge == SEEN_LAST_TURN ||
					bKnowledge == HEARD_THIS_TURN ||
					bKnowledge == HEARD_LAST_TURN ) &&
					PythSpacesAway(pSoldier->sGridNo, MercPtrs[ubIDLoop]->sGridNo) < DAY_VISION_RANGE / 2 &&
					MercPtrs[ubIDLoop]->IsCovert() )
				{
					cnt++;
				}
			}
		}
	}

	return cnt;
}
