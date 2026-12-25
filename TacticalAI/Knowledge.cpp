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
#include "Soldier Profile.h"
#include "NPC.h"
#include "Quests.h"
#include "Feature/AIComplexity/AIComplexity.h"

void CallAvailableEnemiesTo( INT32 sGridNo )
{
	// All enemy teams become aware of a very important "noise" coming from here!
	for (INT32 iLoop = 0; iLoop < LAST_TEAM; iLoop++)
	{
		// sevenfm: r8315
		CallAvailableTeamEnemiesTo( sGridNo, iLoop );
	}
}

void CallAvailableTeamEnemiesTo( INT32 sGridNo, INT8 bTeam )
{
	INT32	iLoop2;
	SOLDIERTYPE * pSoldier;

	// All enemy teams become aware of a very important "noise" coming from here!
	// if this team is active
	if (gTacticalStatus.Team[bTeam].bTeamActive)
	{
		// if this team is computer-controlled, and isn't the CIVILIAN "team"
		if (!(gTacticalStatus.Team[bTeam].bHuman) && (bTeam != CIV_TEAM))
		{
			// make this team (publicly) aware of the "noise"
			gsPublicNoiseGridNo[bTeam] = sGridNo;
			gubPublicNoiseVolume[bTeam] = MAX_MISC_NOISE_DURATION;
			gbPublicNoiseLevel[bTeam] = 0;	// sevenfm: set level

			// new situation for everyone;
			iLoop2 = gTacticalStatus.Team[ bTeam ].bFirstID;
			for ( pSoldier = MercPtrs[iLoop2]; iLoop2 <= gTacticalStatus.Team[ bTeam ].bLastID; iLoop2++, pSoldier++ )
			{
				if (pSoldier->bActive && pSoldier->bInSector && pSoldier->stats.bLife >= OKLIFE)
				{
					SetNewSituation( pSoldier );
					WearGasMaskIfAvailable( pSoldier );
					// sevenfm: also force alert mode for AI to investigate noise
					pSoldier->aiData.bAlertStatus = max(pSoldier->aiData.bAlertStatus, STATUS_YELLOW);
				}
			}

		}
	}
}

void CallAvailableKingpinMenTo( INT32 sGridNo )
{
	// like call all enemies, but only affects civgroup KINGPIN guys with
	// NO PROFILE

	INT32	iLoop2;
	SOLDIERTYPE * pSoldier;

	// All enemy teams become aware of a very important "noise" coming from here!
	// if this team is active
	if (gTacticalStatus.Team[CIV_TEAM].bTeamActive)
	{
		// make this team (publicly) aware of the "noise"
		gsPublicNoiseGridNo[CIV_TEAM] = sGridNo;
		gubPublicNoiseVolume[CIV_TEAM] = MAX_MISC_NOISE_DURATION;

		// new situation for everyone...

		iLoop2 = gTacticalStatus.Team[ CIV_TEAM ].bFirstID;
		for ( pSoldier = MercPtrs[iLoop2]; iLoop2 <= gTacticalStatus.Team[ CIV_TEAM ].bLastID; iLoop2++, pSoldier++ )
		{
			if (pSoldier->bActive && pSoldier->bInSector && pSoldier->stats.bLife >= OKLIFE && pSoldier->ubCivilianGroup == KINGPIN_CIV_GROUP && pSoldier->ubProfile == NO_PROFILE)
			{
				SetNewSituation( pSoldier );
			}
		}
	}
}

void CallEldinTo( INT32 sGridNo )
{
	// like call all enemies, but only affects Eldin
	SOLDIERTYPE * pSoldier;

	// Eldin becomes aware of a very important "noise" coming from here!
	// So long as he hasn't already heard a noise a sec ago...
	if (gTacticalStatus.Team[CIV_TEAM].bTeamActive)
	{
		// new situation for Eldin
		pSoldier = FindSoldierByProfileID( ELDIN, FALSE );
		if ( pSoldier && pSoldier->bActive && pSoldier->bInSector && pSoldier->stats.bLife >= OKLIFE && (pSoldier->aiData.bAlertStatus == STATUS_GREEN || pSoldier->aiData.ubNoiseVolume < (MAX_MISC_NOISE_DURATION / 2) ) )
		{
			if ( SoldierTo3DLocationLineOfSightTest( pSoldier, sGridNo, 0, 0, TRUE ) )
			{
				// sees the player now!
				TriggerNPCWithIHateYouQuote( ELDIN );
				SetNewSituation( pSoldier );
			}
			else
			{
				pSoldier->aiData.sNoiseGridno = sGridNo;
				pSoldier->aiData.ubNoiseVolume = MAX_MISC_NOISE_DURATION;
				pSoldier->aiData.bAlertStatus = STATUS_RED;
				if ( (pSoldier->aiData.bAction != AI_ACTION_GET_CLOSER) || CheckFact( FACT_MUSEUM_ALARM_WENT_OFF, 0 ) == FALSE )
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("CancelAIAction: CallEldinTo"));
					CancelAIAction( pSoldier, TRUE );
					pSoldier->aiData.bNextAction = AI_ACTION_GET_CLOSER;
					pSoldier->aiData.usNextActionData = sGridNo;
					RESETTIMECOUNTER( pSoldier->timeCounters.AICounter, 100 );
				}
				// otherwise let AI handle this normally
				//				SetNewSituation( pSoldier );
				// reduce any delay to minimal
			}
			SetFactTrue( FACT_MUSEUM_ALARM_WENT_OFF );
		}
	}
}


INT32 MostImportantNoiseHeard( SOLDIERTYPE *pSoldier, INT32 *piRetValue, BOOLEAN * pfClimbingNecessary, BOOLEAN * pfReachable )
{
	UINT32 uiLoop;
	INT8 * pbPersOL, * pbPublOL;
	INT32 *psLastLoc,*psNoiseGridNo;
	INT8 * pbNoiseLevel;
	INT8 *pbLastLevel;
	UINT8 *pubNoiseVolume;
	INT32 iDistAway;
	INT32	iNoiseValue, iBestValue = -10000;
	INT32 sBestGridNo = NOWHERE;
	INT8	bBestLevel = 0;
	INT32 sClimbingGridNo;
	BOOLEAN fClimbingNecessary = FALSE;
	SOLDIERTYPE * pTemp;

	pubNoiseVolume = &gubPublicNoiseVolume[pSoldier->bTeam];
	psNoiseGridNo = &gsPublicNoiseGridNo[pSoldier->bTeam];
	pbNoiseLevel = &gbPublicNoiseLevel[pSoldier->bTeam];

	psLastLoc = gsLastKnownOppLoc[pSoldier->ubID];

	// hang pointers at start of this guy's personal and public opponent opplists
	pbPersOL = pSoldier->aiData.bOppList;
	pbPublOL = gbPublicOpplist[pSoldier->bTeam];

	// sevenfm: sector information
	UINT8 sectordata;
	UINT8 ubSectorId = SECTOR(gWorldSectorX, gWorldSectorY);

	if ( gbWorldSectorZ > 0 )	// underground we are always suspicious		
		sectordata = 2;
	else
		sectordata = SectorExternalData[ubSectorId][gbWorldSectorZ].usCurfewValue;

	// look through this man's personal & public opplists for opponents heard
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pTemp = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pTemp || !pTemp->stats.bLife)
			continue;			// next merc

		if( !ValidOpponent(pSoldier, pTemp) )
		{
			continue;
		}

		// Flugente: chance to ignore the noise if the creator is covert
		if ( pTemp->usSoldierFlagMask & (SOLDIER_COVERT_CIV|SOLDIER_COVERT_SOLDIER) )
		{
			// green  AI state: always ignore
			// yellow AI state: 50% chance to ignore
			// sevenfm: always ignore if alert is not raised yet
			if ( pSoldier->aiData.bAlertStatus <= STATUS_YELLOW )
			{
				continue;			// next merc
			}

			// sevenfm: ignore noise if some friends already see opponent
			if( CountTeamSeeSoldier(pSoldier->bTeam, pTemp) > sectordata )
			{
				continue;			// next merc
			}
		}

		pbPersOL = pSoldier->aiData.bOppList + pTemp->ubID;
		pbPublOL = gbPublicOpplist[pSoldier->bTeam] + pTemp->ubID;
		psLastLoc = gsLastKnownOppLoc[pSoldier->ubID] + pTemp->ubID;
		pbLastLevel = gbLastKnownOppLevel[pSoldier->ubID] + pTemp->ubID;

		// if this guy's been personally heard within last 3 turns
		if (*pbPersOL < NOT_HEARD_OR_SEEN)
		{
			// calculate how far this noise was, and its relative "importance"
			iDistAway = SpacesAway(pSoldier->sGridNo,*psLastLoc);
			iNoiseValue = (*pbPersOL) * iDistAway;				// always a negative number!

			if (iNoiseValue > iBestValue)
			{
				iBestValue = iNoiseValue;
				sBestGridNo = *psLastLoc;
				bBestLevel = *pbLastLevel;
			}
		}

		// if this guy's been publicly heard within last 3 turns
		if (*pbPublOL < NOT_HEARD_OR_SEEN)
		{
			// calculate how far this noise was, and its relative "importance"
			iDistAway = SpacesAway(pSoldier->sGridNo,gsPublicLastKnownOppLoc[pSoldier->bTeam][pTemp->ubID]);
			iNoiseValue = (*pbPublOL) * iDistAway;				// always a negative number!

			if (iNoiseValue > iBestValue)
			{
				iBestValue = iNoiseValue;
				sBestGridNo = gsPublicLastKnownOppLoc[pSoldier->bTeam][pTemp->ubID];
				bBestLevel = gbPublicLastKnownOppLevel[pSoldier->bTeam][pTemp->ubID];
			}
		}

	}

	// if any "misc. noise" was also heard recently	
	if (!TileIsOutOfBounds(pSoldier->aiData.sNoiseGridno))
	{
		if ( pSoldier->bNoiseLevel != pSoldier->pathing.bLevel ||
			PythSpacesAway( pSoldier->sGridNo, pSoldier->aiData.sNoiseGridno ) >= 6 ||
			LOS_Virtual( pSoldier, pSoldier->aiData.sNoiseGridno, pSoldier->bNoiseLevel, ANIM_PRONE, LOS_NORMAL, NO_DISTANCE_LIMIT ) == 0 )
		{
			// calculate how far this noise was, and its relative "importance"
			iDistAway = SpacesAway(pSoldier->sGridNo,pSoldier->aiData.sNoiseGridno);
			iNoiseValue = ((pSoldier->aiData.ubNoiseVolume / 2) - 6) * iDistAway;

			if (iNoiseValue > iBestValue)
			{
				iBestValue = iNoiseValue;
				sBestGridNo = pSoldier->aiData.sNoiseGridno;
				bBestLevel = pSoldier->bNoiseLevel;
			}
		}
		else
		{
			// we are there or near
			pSoldier->aiData.sNoiseGridno = NOWHERE;		// wipe it out, not useful anymore
			pSoldier->aiData.ubNoiseVolume = 0;
		}
	}


	// if any recent PUBLIC "misc. noise" is also known
	if ( (pSoldier->bTeam != CIV_TEAM) || ( pSoldier->ubCivilianGroup == KINGPIN_CIV_GROUP ) )
	{		
		if (!TileIsOutOfBounds(*psNoiseGridNo))
		{
			// if we are NOT there (at the noise gridno)
			if ( *pbNoiseLevel != pSoldier->pathing.bLevel ||
				PythSpacesAway( pSoldier->sGridNo, *psNoiseGridNo ) >= 6 ||
				LOS_Virtual( pSoldier, *psNoiseGridNo, *pbNoiseLevel, ANIM_PRONE, LOS_NORMAL, NO_DISTANCE_LIMIT ) == 0 )
			{
				// calculate how far this noise was, and its relative "importance"
				iDistAway = SpacesAway(pSoldier->sGridNo,*psNoiseGridNo);
				iNoiseValue = ((*pubNoiseVolume / 2) - 6) * iDistAway;

				if (iNoiseValue > iBestValue)
				{
					iBestValue = iNoiseValue;
					sBestGridNo = *psNoiseGridNo;
					bBestLevel = *pbNoiseLevel;
				}
			}
		}

	}

	if (!TileIsOutOfBounds(sBestGridNo) && pfReachable )
	{
		*pfReachable = TRUE;

		// make civs not walk to noises outside their room if on close patrol/onguard
		if ( pSoldier->aiData.bOrders <= CLOSEPATROL && (pSoldier->bTeam == CIV_TEAM || pSoldier->ubProfile != NO_PROFILE ) )
		{
			//DBrot: More Rooms
			//UINT8	ubRoom, ubNewRoom;
			UINT16 usRoom, usNewRoom;

			// any other combo uses the default of ubRoom == 0, set above
			if ( InARoom( pSoldier->aiData.sPatrolGrid[0], &usRoom ) )
			{
				if ( !InARoom( pSoldier->aiData.sPatrolGrid[0], &usNewRoom ) || usRoom != usNewRoom )
				{
					*pfReachable = FALSE;
				}
			}
		}

		if ( *pfReachable )
		{
			// if there is a climb involved then we should store the location
			// of where we have to climb to instead
			sClimbingGridNo = GetInterveningClimbingLocation( pSoldier, sBestGridNo, bBestLevel, &fClimbingNecessary );
			if ( fClimbingNecessary )
			{				
				if (TileIsOutOfBounds(sClimbingGridNo))
				{
					// can't investigate!
					*pfReachable = FALSE;
				}
				else
				{
					sBestGridNo = sClimbingGridNo;
					fClimbingNecessary = TRUE;
				}
			}
			else
			{
				fClimbingNecessary = FALSE;
			}
		}
	}

	if ( piRetValue )
	{
		*piRetValue = iBestValue;
	}

	if ( pfClimbingNecessary )
	{
		*pfClimbingNecessary = fClimbingNecessary;
	}

#ifdef DEBUGDECISIONS	
	if (!TileIsOutOfBounds(sBestGridNo))
		AINumMessage("MOST IMPORTANT NOISE HEARD FROM GRID #",sBestGridNo);
#endif

	return(sBestGridNo);
}


INT16 WhatIKnowThatPublicDont(SOLDIERTYPE *pSoldier, BOOLEAN fInSightOnly)
{
	UINT8 ubTotal = 0;
	UINT32 uiLoop;
	INT8 *pbPersOL,*pbPublOL;
	SOLDIERTYPE * pTemp;

	// if merc knows of a more important misc. noise than his team does
	if (!(CREATURE_OR_BLOODCAT( pSoldier )) && 
		(pSoldier->aiData.ubNoiseVolume > gubPublicNoiseVolume[pSoldier->bTeam]) &&
		!fInSightOnly)	// sevenfm: ignore noise if we count opponents in sight
	{
		// the difference in volume is added to the "new info" total
		ubTotal += pSoldier->aiData.ubNoiseVolume - gubPublicNoiseVolume[pSoldier->bTeam];
	}

	// hang pointers at start of this guy's personal and public opponent opplists
	pbPersOL = &(pSoldier->aiData.bOppList[0]);
	pbPublOL = &(gbPublicOpplist[pSoldier->bTeam][0]);

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pTemp = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pTemp)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pTemp) )
		{
			continue;
		}

		pbPersOL = pSoldier->aiData.bOppList + pTemp->ubID;
		pbPublOL = gbPublicOpplist[pSoldier->bTeam] + pTemp->ubID;

		// if we're only interested in guys currently is sight, and he's not
		if (fInSightOnly)
		{
			if ((*pbPersOL == SEEN_CURRENTLY) && (*pbPublOL != SEEN_CURRENTLY))
			{
				// just count the number of them
				ubTotal++;
			}
		}
		else
		{
			// add value of personal knowledge compared to public knowledge to total
			ubTotal += gubKnowledgeValue[*pbPublOL - OLDEST_HEARD_VALUE][*pbPersOL - OLDEST_HEARD_VALUE];
		}
	}

#ifdef DEBUGDECISIONS
	if (ubTotal > 0)
	{
		AINumMessage("WHAT I KNOW THAT PUBLIC DON'T = ",ubTotal);
	}
#endif

	return(ubTotal);
}

BOOLEAN InLightAtNight(INT32 sGridNo, INT8 bLevel)
{
	UINT8 ubBackgroundLightLevel;

	// do not consider us to be "in light" if we're in an underground sector
	if (gbWorldSectorZ > 0)
	{
		return(FALSE);
	}

	ubBackgroundLightLevel = GetTimeOfDayAmbientLightLevel();

	if (ubBackgroundLightLevel < NORMAL_LIGHTLEVEL_DAY + 2)
	{
		// don't consider it nighttime, too close to daylight levels
		return(FALSE);
	}

	// could've been placed here, ignore the light
	// sevenfm: always check light in a room
	/*if (InARoom(sGridNo, NULL))
	{
		return(FALSE);
	}*/

	// NB light levels are backwards, so a lower light level means the
	// spot in question is BRIGHTER

	if (LightTrueLevel(sGridNo, bLevel) < ubBackgroundLightLevel)
	{
		return(TRUE);
	}

	return(FALSE);
}

INT16 MaxNormalVisionDistance( void )
{
	if( NightTime() )
	{
		return gGameExternalOptions.ubStraightSightRange * STRAIGHT_RATIO;
	}
	return gGameExternalOptions.ubStraightSightRange * 2 * STRAIGHT_RATIO;
}

// find friends who don't see but can possibly see opponent if we flashlight him
UINT8 CountFriendsPossiblySeeFlashlightOpponent(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel, UINT8 ubID)
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriends = 0;

	CHECKF(pSoldier);

	if (ubID == NOBODY)
	{
		return 0;
	}

	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->bActionPoints >= APBPConstants[AP_MINIMUM] &&
			AICheckHasGun(pFriend) &&			
			PythSpacesAway(pFriend->sGridNo, sSpot) <= DAY_VISION_RANGE &&
			AIGunRange(pFriend) >= PythSpacesAway(pFriend->sGridNo, sSpot) &&
			PersonalKnowledge(pFriend, ubID) != SEEN_CURRENTLY &&
			LOS_Location(pFriend->sGridNo, pFriend->pathing.bLevel, sSpot, bLevel, NO_DISTANCE_LIMIT))
		{
			ubFriends++;
		}
	}

	return ubFriends;
}

// check all known enemies
BOOLEAN CanSeeEnemyAtSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, UINT8 ubEnemyStance)
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sSpot) )
	{
		return FALSE;
	}

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	// look through all opponents for those we know of
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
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
		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		iThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		// check that our knowledge is correct
		if( TileIsOutOfBounds(sThreatLoc) )
		{
			continue;
		}

		// check line of sight
		if (LOS_SoldierPos(pSoldier, sSpot, pSoldier->pathing.bLevel, ANIM_STAND, pOpponent, sThreatLoc, iThreatLevel, ubEnemyStance, LOS_READY, CALC_FROM_ALL_DIRS))
		{
			return TRUE;
		}
	}

	return FALSE;
}

INT16 AIMaxDistanceVisible(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	INT32 iDistanceVisible;
	INT32 iNoScopeDistanceVisible;
	INT32 iScopeDistanceVisible = 0;

	if (pSoldier)
	{
		iDistanceVisible = pSoldier->GetMaxDistanceVisible(sSpot, bLevel, CALC_FROM_ALL_DIRS);

		gbForceWeaponNotReady = true;
		iNoScopeDistanceVisible = pSoldier->GetMaxDistanceVisible(sSpot, bLevel, CALC_FROM_ALL_DIRS);
		gbForceWeaponNotReady = false;

		gbForceWeaponReady = true;
		iScopeDistanceVisible = pSoldier->GetMaxDistanceVisible(sSpot, bLevel, CALC_FROM_ALL_DIRS);
		gbForceWeaponReady = false;

		// increase normal vision in case opponent uses scope or moves
		iDistanceVisible = max(iNoScopeDistanceVisible + TACTICAL_RANGE / 4, max(iDistanceVisible, iScopeDistanceVisible));
	}
	else
	{
		iDistanceVisible = MaxNormalDistanceVisible();
		INT8 bLightLevel = LightTrueLevel(sSpot, bLevel);

		iDistanceVisible = iDistanceVisible * gGameExternalOptions.ubBrightnessVisionMod[bLightLevel] / 100;
	}

	// use day vision range in case enemy uses break light at night
	iDistanceVisible = max(iDistanceVisible, DAY_VISION_RANGE);

	// double vision distance in case opponent uses scope, moves or uses break light etc
	//iDistanceVisible = max(iDistanceVisible * 2, iScopeDistanceVisible);

	return iDistanceVisible;
}

INT16 AIDistanceVisible(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	INT32 iDistanceVisible;
	INT32 iScopeDistanceVisible = 0;
	INT32 iNoScopeDistanceVisible = 0;

	if (pSoldier)
	{
		iDistanceVisible = pSoldier->GetMaxDistanceVisible(sSpot, bLevel, CALC_FROM_ALL_DIRS);

		gbForceWeaponReady = true;
		iScopeDistanceVisible = pSoldier->GetMaxDistanceVisible(sSpot, bLevel, CALC_FROM_ALL_DIRS);
		gbForceWeaponReady = false;

		gbForceWeaponNotReady = true;
		iNoScopeDistanceVisible = pSoldier->GetMaxDistanceVisible(sSpot, bLevel, CALC_FROM_ALL_DIRS);
		gbForceWeaponNotReady = false;

		iDistanceVisible = max(iNoScopeDistanceVisible + TACTICAL_RANGE / 4, iDistanceVisible);
	}
	else
	{
		iDistanceVisible = MaxNormalDistanceVisible();
		INT8 bLightLevel = LightTrueLevel(sSpot, bLevel);

		iDistanceVisible = iDistanceVisible * gGameExternalOptions.ubBrightnessVisionMod[bLightLevel] / 100;
	}

	return iDistanceVisible;
}

BOOLEAN NightLight( void )
{
	//if( GetTimeOfDayAmbientLightLevel() >= NORMAL_LIGHTLEVEL_DAY + 2 )
	if( gubEnvLightValue >= NORMAL_LIGHTLEVEL_NIGHT - 3 )
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN DuskLight(void)
{
	// average between day and night
	if (gubEnvLightValue >= (NORMAL_LIGHTLEVEL_NIGHT+NORMAL_LIGHTLEVEL_DAY) / 2)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SeenThisTurnEnemyCanSeeMe( SOLDIERTYPE *pSoldier )
{
	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;
	INT8		bPersonalKnowledge, bPublicKnowledge;

	CHECKF( pSoldier );

	//loop through all the enemies and determine the cover
	for (uiLoop = 0; uiLoop<guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if opponent is collapsed/breath collapsed
		if( pOpponent->bCollapsed || pOpponent->bBreathCollapsed )
		{
			continue;
		}

		bPersonalKnowledge = PersonalKnowledge(pSoldier, pOpponent->ubID);
		bPublicKnowledge = PublicKnowledge(pSoldier->bTeam, pOpponent->ubID);

		// check that we see opponent and he can see us
		if( (bPersonalKnowledge == SEEN_CURRENTLY ||
			bPersonalKnowledge == SEEN_THIS_TURN ||
			bPublicKnowledge == SEEN_CURRENTLY) &&
			PersonalKnowledge(pOpponent, pSoldier->ubID) == SEEN_CURRENTLY )
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN SeenEnemyCanSeeMe( SOLDIERTYPE *pSoldier )
{
	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;
	INT8		bPersonalKnowledge, bPublicKnowledge;

	CHECKF( pSoldier );

	//loop through all the enemies and determine the cover
	for (uiLoop = 0; uiLoop<guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		// if opponent is collapsed/breath collapsed
		if( pOpponent->bCollapsed || pOpponent->bBreathCollapsed )
		{
			continue;
		}

		bPersonalKnowledge = PersonalKnowledge(pSoldier, pOpponent->ubID);
		bPublicKnowledge = PublicKnowledge(pSoldier->bTeam, pOpponent->ubID);

		// check that we see opponent and he can see us
		if( (bPersonalKnowledge == SEEN_CURRENTLY ||
			bPublicKnowledge == SEEN_CURRENTLY) &&
			PersonalKnowledge(pOpponent, pSoldier->ubID) == SEEN_CURRENTLY )
		{
			return TRUE;
		}
	}

	return FALSE;
}

// find alerted opponent
BOOLEAN EnemyAlerted(SOLDIERTYPE *pSoldier)
{
	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	CHECKF(pSoldier);

	//loop through all the enemies and determine the cover
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// if opponent is collapsed/breath collapsed
		if (pOpponent->IsUnconscious())
		{
			continue;
		}

		if (pOpponent->aiData.bAlertStatus >= STATUS_RED)
		{
			return TRUE;
		}
	}

	return FALSE;
}

// find alerted opponent
BOOLEAN TeamEnemyAlerted(INT8 bTeam)
{
	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	//loop through all the enemies and determine the cover
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if (!ValidTeamOpponent(bTeam, pOpponent))
		{
			continue;
		}

		// if opponent is collapsed/breath collapsed
		if (pOpponent->IsUnconscious())
		{
			continue;
		}

		if (pOpponent->aiData.bAlertStatus >= STATUS_RED)
		{
			return TRUE;
		}
	}

	return FALSE;
}

void RaiseSuspicionVictim(SOLDIERTYPE *pVictim, INT16 sAP)
{
	UINT8	ubIDLoop;
	UINT32	uiValue;
	SOLDIERTYPE *pCovert;

	if(!pVictim)
	{
		return;
	}

	// check player spies
	for (ubIDLoop = gTacticalStatus.Team[OUR_TEAM].bFirstID; ubIDLoop <= gTacticalStatus.Team[OUR_TEAM].bLastID; ubIDLoop++)
	{
		pCovert = MercPtrs[ubIDLoop];
		// check that opponent is covert
		if (pCovert &&
			pCovert->bActive &&
			pCovert->bInSector &&
			pCovert->stats.bLife >= OKLIFE &&
			pCovert->IsCovert())
		{
			// add suspicion from all soldiers who see this soldier taking damage and recently seen/heard this spy
			uiValue = CountSuspicionValue(pCovert, pVictim);
			// use ubCombinedLoss as AP for counting suspicion value
			pCovert->AddSuspicion(uiValue * sAP);
		}
	}
}

UINT32 CountSuspicionValue( SOLDIERTYPE *pCovert, SOLDIERTYPE *pVictim )
{
	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;
	UINT32		uiValue;
	UINT32		uiTotalValue = 0;	

	CHECKF( pCovert );

	if( !pCovert->bActive || !pCovert->bInSector )
	{
		return 0;
	}

	// no suspicion for assassins
	if( pCovert->IsAssassin() )
	{
		return 0;
	}

	// no suspicion if soldier is not covert
	if(!pCovert->IsCovert())
	{
		return 0;
	}

	// no suspicion for cowering civilian spy, except if someone is attacked
	if( pCovert->IsCovertCiv() && pCovert->IsCowering() && !pVictim )
	{
		return 0;
	}

	//loop through all the enemies
	for (uiLoop = 0; uiLoop<guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pCovert, pOpponent))
		{
			continue;
		}

		if(pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		// creatures should not raise suspicion counter even if they are hostile to player
		if( pOpponent->bTeam == CREATURE_TEAM )
		{
			continue;
		}

		// if opponent is collapsed/breath collapsed
		if( pOpponent->bCollapsed || pOpponent->bBreathCollapsed )
		{
			continue;
		}

		// if victim soldier is specified, skip opponent if:
		// he is not a friend of victim or
		// he is not victim himself, he cannot see victim, he is too far to hear victim or he is deafened
		if( pVictim != NULL &&
			(pOpponent->bSide != pVictim->bSide ||
			pVictim != pOpponent &&
			!LOS_Soldier(pOpponent, pVictim, LOS_NORMAL, CALC_FROM_WANTED_DIR) &&
			(PythSpacesAway(pOpponent->sGridNo, pVictim->sGridNo) > DAY_VISION_RANGE || 
				pOpponent->bDeafenedCounter > 0 ||
				!LOS_Virtual(pOpponent, pVictim->sGridNo, pVictim->pathing.bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS))))
		{
			continue;
		}

		// check that this opponent sees us or seen/heard recently (if alert is raised)
		if(pOpponent->aiData.bOppList[ pCovert->ubID ] == SEEN_CURRENTLY ||
			pOpponent->aiData.bAlertStatus >= STATUS_RED && 
			(pOpponent->aiData.bOppList[ pCovert->ubID ] == SEEN_THIS_TURN || pOpponent->aiData.bOppList[ pCovert->ubID ] == HEARD_THIS_TURN) &&
			LOS_Soldier(pOpponent, pCovert, LOS_NORMAL, CALC_FROM_ALL_DIRS))	// for seen/heard this turn, check if spy can be seen
		{
			UINT8	ubCovertLevel = NUM_SKILL_TRAITS(pCovert, COVERT_NT);
			INT16	sDistance = PythSpacesAway(pCovert->sGridNo, pOpponent->sGridNo);
			INT8	bTownId = GetTownIdForSector( gWorldSectorX, gWorldSectorY );
			UINT8	ubSectorId = SECTOR(gWorldSectorX, gWorldSectorY);
			UINT8	ubSectorData = 0;
			UINT8	ubKnownEnemiesNearby = CountPublicKnownEnemies(pOpponent, pCovert->sGridNo, TACTICAL_RANGE);			
			INT16	sCloseDistance = DAY_VISION_RANGE / 4;

			ubSectorData = SectorExternalData[ubSectorId][gbWorldSectorZ].usCurfewValue;

			if ( NightLight() )			// suspicious at night
				ubSectorData = max( ubSectorData, 1 );
			if ( gbWorldSectorZ > 0 )	// underground we are always suspicious				
				ubSectorData = max( ubSectorData, 2 );

			// -----------------------------------------------------------------------------------------------------
			// calculate basic value 

			uiValue = 1 + SoldierDifficultyLevel( pOpponent );
			// add bonus for squad leader
			if (HAS_SKILL_TRAIT( pOpponent, SQUADLEADER_NT ) )
			{
				uiValue += NUM_SKILL_TRAITS( pOpponent, SQUADLEADER_NT );
			}
			// bonus when using flashlight
			if ( pCovert->GetBestEquippedFlashLightRange() > 0 )
			{
				uiValue++;
			}
			// bonus if bleeding
			if ( pCovert->bBleeding > 0 )
			{
				uiValue++;
			}
			// bonus for soldier state
			if ( MercUnderTheInfluence( pCovert ) ||
				GetDrunkLevel( pCovert ) != SOBER )
			{
				uiValue += 1;
			}
			// bonus in capital
			if ( bTownId == MEDUNA )	
			{
				uiValue += 2;
			}
			// wearing or carrying backpack is suspicious
			// gemini: FindBackpackOnSoldier returns ITEM_NOT_FOUND (-1) when absent
			if ( FindBackpackOnSoldier( pCovert ) != ITEM_NOT_FOUND )
			{
				uiValue += 2;
			}
			// bonus if spotting
			if( pCovert->IsSpotting() )
			{
				uiValue += 2;
			}
			// bonus if soldier is carrying item with sight bonus in main hand
			if( pCovert->inv[HANDPOS].exists() &&
				Item[ pCovert->inv[HANDPOS].usItem ].dayvisionrangebonus > 0 || 
				Item[ pCovert->inv[HANDPOS].usItem ].brightlightvisionrangebonus > 0 || 
				Item[ pCovert->inv[HANDPOS].usItem ].nightvisionrangebonus > 0 || 
				Item[ pCovert->inv[HANDPOS].usItem ].cavevisionrangebonus > 0 )
			{
				uiValue += 2;
			}
			// bonus if there are friends under attack nearby
			uiValue += CountTeamUnderAttack(pOpponent->bTeam, pOpponent->sGridNo, DAY_VISION_RANGE / 2);
			// bonus if observing soldier sees more than one covert soldier
			uiValue += CountSeenCovertOpponents(pOpponent);
			// bonus for enemies in contact
			uiValue += CountSeenEnemiesLastTurn(pOpponent, FALSE);
			// add number of known enemies
			uiValue += (UINT32)sqrt(CountPublicKnownEnemies(pOpponent, pCovert->sGridNo, DAY_VISION_RANGE));
			// add number of friends killed
			if (pOpponent->bTeam == ENEMY_TEAM)
			{
				uiValue += (UINT32)sqrt(gTacticalStatus.ubArmyGuysKilled);
			}
			// add number of corpses nearby
			uiValue += CountCorpses(pOpponent, pCovert->sGridNo, DAY_VISION_RANGE / 2, TRUE);

			// -----------------------------------------------------------------------------------------------------
			// multipliers						

			// bonus if opponent previously saw this spy uncovered
			if (pOpponent->aiData.bOppList[pCovert->ubID] == SEEN_CURRENTLY &&
				gbSeenOpponents[pOpponent->ubID][pCovert->ubID] == SEEN_UNCOVERED)
			{
				uiValue = uiValue * 4;
			}

			// bonus for suspicious movement mode
			if ( pCovert->bStealthMode || 
				gAnimControl[ pCovert->usAnimState ].ubEndHeight != ANIM_STAND )
			{
				uiValue = uiValue * 2;
			}

			// bonus when running
			if(pCovert->AnimMovementMode() == RUNNING)
			{
				uiValue = uiValue * 2;
			}

			// soldier spies cause more suspicion (this can be compensated by skill)
			if( pCovert->IsCovertSoldier() )
			{
				uiValue = uiValue * 2;
			}

			// bonus if alert is raised
			if( pOpponent->aiData.bAlertStatus >= STATUS_RED )
			{
				uiValue = uiValue * 2;

				// increase if watching soldier is in combat situation
				if (GuySawEnemy(pOpponent, SEEN_LAST_TURN) || GuyHeardEnemy(pOpponent, HEARD_LAST_TURN))
				{
					uiValue = uiValue * 2;

					// more penalty for civilian spy in combat situation
					if (pCovert->IsCovertCiv())
					{
						uiValue = uiValue * 2;
					}
				}

				if (pOpponent->aiData.bUnderFire)
				{
					uiValue = uiValue * 2;

					// more penalty for civilian spy in combat situation
					if (pCovert->IsCovertCiv())
					{
						uiValue = uiValue * 2;
					}
				}

				// bonus if there are known enemies nearby
				uiValue += uiValue * (100 - 100 / (1 + ubKnownEnemiesNearby)) / 100;
			}			
			
			// bonus if weapon raised
			if( WeaponReady(pCovert) )
			{
				uiValue = uiValue * 2;
			}

			// bonus from uniform type (admin - 1, regular - 2, elite - 3)
			uiValue = uiValue * pCovert->UniformLevel();

			// -----------------------------------------------------------------------------------------------------
			// some modifiers can reduce suspicion level

			// less suspicion from hearing
			if( pOpponent->aiData.bOppList[ pCovert->ubID ] != SEEN_CURRENTLY )
			{
				uiValue = uiValue / 2;
			}

			// reduce 2-4 times if soldier has covert trait
			if ( HAS_SKILL_TRAIT( pCovert, COVERT_NT ) )
			{
				uiValue = uiValue / (2 * NUM_SKILL_TRAITS( pCovert, COVERT_NT ));
			}
			// for special NPCs even without covert trait
			else if( pCovert->IsCovertCivSpecial() )
			{
				uiValue = uiValue / 2;
			}
			// if observer is drunk, he is less suspicious
			if( GetDrunkLevel(pOpponent) > SOBER && GetDrunkLevel(pOpponent) < HUNGOVER )
			{
				uiValue -= uiValue * GetDrunkLevel(pOpponent) * 25 / 100;
			}
			// high level spy can lower suspicion by 50%
			uiValue -= uiValue * (EffectiveWisdom(pCovert) + pCovert->stats.bExpLevel * 10) / 400;
			
			// finally reduce according to the distance, 4 times at max day vision range
			if( sDistance > sCloseDistance )
			{
				uiValue = uiValue * sCloseDistance / sDistance;
			}
			// bonus to value if very close and alert is raised
			else if( pOpponent->aiData.bAlertStatus >= STATUS_RED  )
			{
				uiValue += uiValue * (sCloseDistance - sDistance) / sCloseDistance;
			}			

			// -----------------------------------------------------------------------------------------------------

			uiTotalValue += uiValue;
		}
	}

	return uiTotalValue;
}

BOOLEAN EnemySeenSoldierRecently( SOLDIERTYPE *pSoldier, INT8 bMax, BOOLEAN fOnlyAlerted )
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE || pOpponent->IsUnconscious())
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		if( fOnlyAlerted && pOpponent->aiData.bAlertStatus < STATUS_RED )
		{
			continue;
		}

		// check that this opponent have seen us recently
		if( PersonalKnowledge(pOpponent, pSoldier->ubID) >= SEEN_CURRENTLY && PersonalKnowledge(pOpponent, pSoldier->ubID) <= bMax ||
			PublicKnowledge(pOpponent->bTeam, pSoldier->ubID) >= SEEN_CURRENTLY && PublicKnowledge(pOpponent->bTeam, pSoldier->ubID) <= bMax )
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN EnemyHeardSoldierRecently( SOLDIERTYPE *pSoldier, INT8 bMax, BOOLEAN fOnlyAlerted )
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE || pOpponent->IsUnconscious())
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		if( fOnlyAlerted && pOpponent->aiData.bAlertStatus < STATUS_RED )
		{
			continue;
		}

		// check that this opponent have seen us recently
		if( PersonalKnowledge(pOpponent, pSoldier->ubID) <= HEARD_THIS_TURN && PersonalKnowledge(pOpponent, pSoldier->ubID) >= bMax ||
			PublicKnowledge(pOpponent->bTeam, pSoldier->ubID) <= HEARD_THIS_TURN &&	PublicKnowledge(pOpponent->bTeam, pSoldier->ubID) >= bMax )
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN AICheckNVG( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	return pSoldier->WearsNVG();

	/*if( Item[pSoldier->inv[HEAD1POS].usItem].nightvisionrangebonus > 0 ||
		Item[pSoldier->inv[HEAD1POS].usItem].cavevisionrangebonus > 0 ||
		Item[pSoldier->inv[HEAD2POS].usItem].nightvisionrangebonus > 0 ||
		Item[pSoldier->inv[HEAD2POS].usItem].cavevisionrangebonus > 0 )
	{
		return TRUE;
	}

	return FALSE;*/
}

INT8 RainIntensity()
{
	if (gbWorldSectorZ > 0)
	{
		return 0;
	}

	if (guiEnvWeather & (WEATHER_FORECAST_SHOWERS | WEATHER_FORECAST_THUNDERSHOWERS))
	{
		return gbCurrentRainIntensity;
	}

	return 0;
}

INT16 VisionRange( void )
{
	INT16 sDist = MaxNormalDistanceVisible();
	INT8 bLightLevel = GetTimeOfDayAmbientLightLevel();
	
	sDist = sDist * gGameExternalOptions.ubBrightnessVisionMod[ bLightLevel ] / 100;

	return sDist;
}

INT16 DayVisionRange( void )
{
	INT16 sDist = MaxNormalDistanceVisible();
	INT8 bLightLevel = NORMAL_LIGHTLEVEL_DAY;

	sDist = sDist * gGameExternalOptions.ubBrightnessVisionMod[ bLightLevel ] / 100;

	return sDist;
}

INT16 NightVisionRange( void )
{
	INT16 sDist = MaxNormalDistanceVisible();
	INT8 bLightLevel = NORMAL_LIGHTLEVEL_NIGHT;

	sDist = sDist * gGameExternalOptions.ubBrightnessVisionMod[ bLightLevel ] / 100;

	return sDist;
}

void AddNoiseAtRandomSightCoverSpot(SOLDIERTYPE *pSoldier, INT32 sCheckSpot, INT8 bCheckLevel, BOOLEAN fTeamSight, BOOLEAN fTeamNoise)
{
	if( !pSoldier )
		return;

	INT32	iSearchRange;
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sGridNo;
	UINT16	usNum = 0;
	INT32	CheckSpotList[MAX_SPOT_LIST_SIZE];
	INT32	sNoiseSpot;

	INT32	sRealSpot;
	INT8	bRealLevel;

	// check if soldier already has noise to check
	if (!TileIsOutOfBounds(pSoldier->aiData.sNoiseGridno))
	{
		return;
	}

	// store real location
	sRealSpot = pSoldier->sGridNo;
	bRealLevel = pSoldier->pathing.bLevel;	

	// set max search range
	iSearchRange = DAY_VISION_RANGE;

	if(!AllowComplexAI(pSoldier))
	{
		iSearchRange = iSearchRange / 2;
	}

	// determine maximum horizontal limits
	sMaxLeft  = min( iSearchRange, (sCheckSpot % MAXCOL));
	sMaxRight = min( iSearchRange, MAXCOL - ((sCheckSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp   = min( iSearchRange, (sCheckSpot / MAXROW));
	sMaxDown = min( iSearchRange, MAXROW - ((sCheckSpot / MAXROW) + 1));	

	// reset the "reachable" flags in the region we're looking at
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sGridNo = sCheckSpot + sXOffset + (MAXCOL * sYOffset);
			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			gpWorldLevelData[sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);
		}
	}

	// fake soldier's location to make path check
	pSoldier->sGridNo = sCheckSpot;
	pSoldier->pathing.bLevel = bCheckLevel;

	gubNPCAPBudget = APBPConstants[AP_MAXIMUM];
	gubNPCDistLimit = (UINT8)iSearchRange;

	FindBestPath( pSoldier, GRIDSIZE, pSoldier->pathing.bLevel, DetermineMovementMode( pSoldier, AI_ACTION_SEEK_OPPONENT ), COPYREACHABLE, 0 );

	gubNPCAPBudget = 0;
	gubNPCDistLimit = 0;

	// restore soldier's location
	pSoldier->sGridNo = sRealSpot;
	pSoldier->pathing.bLevel = bRealLevel;

	// make a list of reachable spots that nobody sees
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown && usNum < MAX_SPOT_LIST_SIZE; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight && usNum < MAX_SPOT_LIST_SIZE; sXOffset++)
		{
			sGridNo = sCheckSpot + sXOffset + (MAXCOL * sYOffset);

			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			if( sGridNo == pSoldier->sGridNo )
			{
				continue;
			}

			if ( Water(sGridNo, bCheckLevel) )
			{
				continue;
			}			

			// exclude locations with tear/mustard gas
			if ( InGas( pSoldier, sGridNo ) )
			{
				continue;
			}

			// check that we can see spot
			if( LOS_Virtual(pSoldier, sGridNo, bCheckLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
			{
				continue;
			}

			// check that our team sees spot
			if (fTeamSight && TeamSeesGridNo(pSoldier->bTeam, sGridNo, bCheckLevel, ANIM_PRONE))
			{
				continue;
			}

			// add spot to list
			CheckSpotList[usNum++] = sGridNo;
		}
	}

	if( usNum == 0 )
	{
		return;
	}

	sNoiseSpot = CheckSpotList[ Random(usNum) ];
	DebugAI( AI_MSG_INFO, pSoldier, String("[%d] set personal noise spot %d level %d volume %d", pSoldier->ubID, sNoiseSpot, bCheckLevel, MAX_MISC_NOISE_DURATION));

	pSoldier->aiData.sNoiseGridno = sNoiseSpot;
	pSoldier->aiData.ubNoiseVolume = MAX_MISC_NOISE_DURATION;
	pSoldier->bNoiseLevel = bCheckLevel;

	//ScreenMsg(FONT_MCOLOR_LTGRAY, MSG_INTERFACE, L"[%d] set noise at %d", pSoldier->ubID, sNoiseSpot);
	//BeginMultiPurposeLocator(sNoiseSpot, bCheckLevel, FALSE);

	if (fTeamNoise)
	{
		// tell friends random spots
		SOLDIERTYPE * pFriend;
		UINT8 ubNumFriends = 0;

		// Run through each friendly.
		for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter++ )
		{
			pFriend = MercPtrs[ iCounter ];

			if( pFriend &&
				pFriend->bActive && 
				pFriend->stats.bLife >= OKLIFE &&
				PythSpacesAway( pSoldier->sGridNo, pFriend->sGridNo ) <= DAY_VISION_RANGE &&
				pFriend->aiData.bAlertStatus <= STATUS_RED &&
				!pFriend->aiData.bUnderFire &&
				TileIsOutOfBounds(pFriend->aiData.sNoiseGridno) )
			{
				sNoiseSpot = CheckSpotList[ Random(usNum) ];
				DebugAI( AI_MSG_INFO, pSoldier, String("set personal noise spot for friend [%d] %d level %d volume %d", pFriend->ubID, sNoiseSpot, bCheckLevel, MAX_MISC_NOISE_DURATION));

				pFriend->aiData.sNoiseGridno = sNoiseSpot;
				pFriend->aiData.ubNoiseVolume = MAX_MISC_NOISE_DURATION;
				pFriend->bNoiseLevel = pSoldier->pathing.bLevel;

				ubNumFriends++;
				
				//ScreenMsg(FONT_MCOLOR_LTGRAY, MSG_INTERFACE, L"[%d] set noise at %d", pFriend->ubID, sNoiseSpot);
				//BeginMultiPurposeLocator(sNoiseSpot, bCheckLevel, FALSE);

				if( ubNumFriends >= usNum )
				{
					break;
				}
			}
		}
	}	
}

BOOLEAN PossiblyUpdateKnowledge( SOLDIERTYPE *pSoldier )
{
	UINT32		uiLoop;
	SOLDIERTYPE *pEnemy;
	BOOLEAN		fFound = FALSE;

	INT32		sSpot;
	INT8		bLevel;
	INT32		sNewSpot;

	INT32		iSearchRange;
	INT8		bKnowledge;
	INT16		sEnemyAP;

	BOOLEAN fAllowComplexAI = AllowComplexAI(pSoldier);

	iSearchRange = DAY_VISION_RANGE / 4;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pEnemy = MercSlots[uiLoop];

		// for every active, living soldier of ANOTHER team
		if( pEnemy && 
			pEnemy->stats.bLife && 
			pEnemy->bTeam != pSoldier->bTeam &&
			ValidOpponent(pSoldier, pEnemy) )
		{
			//sEnemyAP = max(APBPConstants[AP_MINIMUM] / 2, AICalcActionPoints(pEnemy));
			sEnemyAP = APBPConstants[AP_MAXIMUM] / 2;

			// check personal knowledge
			bKnowledge = PersonalKnowledge(pSoldier, pEnemy->ubID);
			sSpot = KnownPersonalLocation(pSoldier, pEnemy->ubID);
			bLevel = KnownPersonalLevel(pSoldier, pEnemy->ubID);
				
			// update personal knowledge
			//if( bKnowledge != NOT_HEARD_OR_SEEN && UsePersonalKnowledge(pSoldier, pEnemy->ubID) )
			if( bKnowledge != NOT_HEARD_OR_SEEN )
			{
				if( !TileIsOutOfBounds(sSpot) )
				{
					if (pSoldier->sGridNo == sSpot && pSoldier->pathing.bLevel == bLevel)
					{
						// soldier is standing on known enemy location
						DebugAI(AI_MSG_INFO, pSoldier, String("soldier is standing on known enemy spot for [%d], remove personal knowledge", pEnemy->ubID));
						UpdatePersonal(pSoldier, pEnemy->ubID, NOT_HEARD_OR_SEEN, NOWHERE, 0);

						// add noise at random unseen spot for this soldier and his friends
						DebugAI(AI_MSG_INFO, pSoldier, String("standing at obsolete personal spot: [%d] knowledge %d spot %d level %d", pEnemy->ubID, bKnowledge, sSpot, bLevel));
						AddNoiseAtRandomSightCoverSpot(pSoldier, sSpot, bLevel, fAllowComplexAI, FALSE);
						//ScreenMsg(FONT_MCOLOR_LTGRAY2, MSG_INTERFACE, L"[%d] standing at old personal spot %d for [%d] %s, remove", pSoldier->ubID, sSpot, pEnemy->ubID, pEnemy->GetName());
					}
					else if (WhoIsThere2(sSpot, bLevel) == NOBODY && 
							(LOS_Virtual(pSoldier, sSpot, bLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) ||
							fAllowComplexAI && TeamSeesGridNo(pSoldier->bTeam, sSpot, bLevel, ANIM_PRONE)))
					{
						// our info is old, try to update
						DebugAI( AI_MSG_INFO, pSoldier, String("found obsolete personal spot: [%d] knowledge %d spot %d level %d", pEnemy->ubID, bKnowledge, sSpot, bLevel));

						if( PublicKnowledge(pSoldier->bTeam, pEnemy->ubID) == SEEN_CURRENTLY && 
							!TileIsOutOfBounds(KnownPublicLocation(pSoldier->bTeam, pEnemy->ubID)) )
						{
							// update personal knowledge to public
							DebugAI(AI_MSG_INFO, pSoldier, String("update personal knowledge to public %d", KnownPublicLocation(pSoldier->bTeam, pEnemy->ubID)));
							UpdatePersonalKnowledge(pSoldier, pEnemy->ubID, KnownPublicLocation(pSoldier->bTeam, pEnemy->ubID), KnownPublicLevel(pSoldier->bTeam, pEnemy->ubID));
							fFound = TRUE;

							//ScreenMsg(FONT_MCOLOR_LTGRAY, MSG_INTERFACE, L"[%d] update personal knowledge to public %d for [%d] %s", pSoldier->ubID,  KnownPublicLocation(pSoldier->bTeam, pEnemy->ubID), pEnemy->ubID, pEnemy->GetName());
						}
						else
						{
							sNewSpot = FindClosestUnseenSpot(pSoldier, sSpot, bLevel, iSearchRange, 0, sEnemyAP, fAllowComplexAI);

							if( TileIsOutOfBounds(sNewSpot) && gfTurnBasedAI)
							{
								sNewSpot = FindClosestUnseenSpot(pSoldier, sSpot, bLevel, iSearchRange * 2, iSearchRange, sEnemyAP * 2, fAllowComplexAI);
							}

							// sevenfm_AI: restrict 4x unseen-spot expansion to full complexity level
							if (TileIsOutOfBounds(sNewSpot) && gfTurnBasedAI && fAllowComplexAI && AIComplexity::GetSoldierLevel(pSoldier) >= AIComplexity::LEVEL_FULL)
							{
								sNewSpot = FindClosestUnseenSpot(pSoldier, sSpot, bLevel, iSearchRange * 4, iSearchRange * 2, sEnemyAP * 4, fAllowComplexAI);
							}

							if( !TileIsOutOfBounds(sNewSpot) )
							{
								DebugAI( AI_MSG_INFO, pSoldier, String("update personal knowledge to found spot %d", sNewSpot));
								UpdatePersonalKnowledge(pSoldier, pEnemy->ubID, sNewSpot, bLevel);
								fFound = TRUE;

								//ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, L"[%d] found new personal spot %d for [%d] %s", pSoldier->ubID, sNewSpot, pEnemy->ubID, pEnemy->GetName());
								//BeginMultiPurposeLocator(sNewSpot, bLevel, FALSE);
							}
							else if (bKnowledge == HEARD_3_TURNS_AGO || bKnowledge == SEEN_3_TURNS_AGO)
							{
								// could not find new spot for enemy, forget it
								DebugAI(AI_MSG_INFO, pSoldier, String("could not find new spot for [%d], remove personal knowledge", pEnemy->ubID));
								UpdatePersonal(pSoldier, pEnemy->ubID, NOT_HEARD_OR_SEEN, NOWHERE, 0);
								
								// if we have nothing else to do, add noise to remember this location
								if (!GuySawEnemy(pSoldier, SEEN_2_TURNS_AGO) && !GuyHeardEnemy(pSoldier, HEARD_2_TURNS_AGO))
								{
									pSoldier->aiData.sNoiseGridno = sSpot;
									pSoldier->bNoiseLevel = bLevel;
									pSoldier->aiData.ubNoiseVolume = MAX_MISC_NOISE_DURATION;
									DebugAI(AI_MSG_INFO, pSoldier, String("add personal noise at %d level %d for %d turns", pSoldier->aiData.sNoiseGridno, pSoldier->bNoiseLevel, pSoldier->aiData.ubNoiseVolume));
								}								
							}
						}						
					}
				}
				else
				{
					// bad spot, remove knowledge
					DebugAI( AI_MSG_INFO, pSoldier, String("bad personal spot for [%d], remove personal knowledge", pEnemy->ubID));
					UpdatePersonal(pSoldier, pEnemy->ubID, NOT_HEARD_OR_SEEN, NOWHERE, 0);

					//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"[%d] remove bad personal knowledge for [%d] %s", pSoldier->ubID, pEnemy->ubID, pEnemy->GetName());
				}				
			}

			// check public knowledge
			bKnowledge = PublicKnowledge(pSoldier->bTeam, pEnemy->ubID);
			sSpot = KnownPublicLocation(pSoldier->bTeam, pEnemy->ubID);
			bLevel = KnownPublicLevel(pSoldier->bTeam, pEnemy->ubID);			

			if (bKnowledge != NOT_HEARD_OR_SEEN)
			{
				if (!TileIsOutOfBounds(sSpot))
				{
					if (pSoldier->sGridNo == sSpot && pSoldier->pathing.bLevel == bLevel)
					{
						// soldier is standing on known enemy location
						DebugAI(AI_MSG_INFO, pSoldier, String("soldier is standing on known enemy spot for [%d], remove public knowledge", pEnemy->ubID));
						UpdatePublic(pSoldier->bTeam, pEnemy->ubID, NOT_HEARD_OR_SEEN, NOWHERE, 0);

						// add noise at random unseen spot for this soldier and his friends
						DebugAI(AI_MSG_INFO, pSoldier, String("standing at obsolete HEARD_3_TURNS_AGO public spot: [%d] knowledge %d spot %d level %d", pEnemy->ubID, bKnowledge, sSpot, bLevel));
						AddNoiseAtRandomSightCoverSpot(pSoldier, sSpot, bLevel, TRUE, TRUE);
						//ScreenMsg(FONT_MCOLOR_LTGRAY2, MSG_INTERFACE, L"[%d] standing at old public spot %d for [%d] %s, remove", pSoldier->ubID, sSpot, pEnemy->ubID, pEnemy->GetName());
					}
					else if (WhoIsThere2(sSpot, bLevel) == NOBODY &&
						(LOS_Virtual(pSoldier, sSpot, bLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) ||
						TeamSeesGridNo(pSoldier->bTeam, sSpot, bLevel, ANIM_PRONE)))
					{
						// our info is old, try to update
						DebugAI(AI_MSG_INFO, pSoldier, String("found obsolete public spot: [%d] knowledge %d spot %d level %d", pEnemy->ubID, bKnowledge, sSpot, bLevel));
						sNewSpot = FindClosestUnseenSpot(pSoldier, sSpot, bLevel, iSearchRange, 0, sEnemyAP, TRUE);

						if (TileIsOutOfBounds(sNewSpot) && gfTurnBasedAI)
						{
							sNewSpot = FindClosestUnseenSpot(pSoldier, sSpot, bLevel, iSearchRange * 2, iSearchRange, sEnemyAP * 2, TRUE);
						}

						// sevenfm_AI: restrict 4x unseen-spot expansion to full complexity level
						if (TileIsOutOfBounds(sNewSpot) && gfTurnBasedAI && fAllowComplexAI && AIComplexity::GetSoldierLevel(pSoldier) >= AIComplexity::LEVEL_FULL)
						{
							sNewSpot = FindClosestUnseenSpot(pSoldier, sSpot, bLevel, iSearchRange * 4, iSearchRange * 2, sEnemyAP * 4, TRUE);
						}

						if (!TileIsOutOfBounds(sNewSpot))
						{
							DebugAI(AI_MSG_INFO, pSoldier, String("update public knowledge, new spot %d", sNewSpot));
							UpdatePublicKnowledge(pSoldier, pEnemy->ubID, sNewSpot, bLevel);
							fFound = TRUE;

							//ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, L"[%d] found new public spot %d for [%d] %s", pSoldier->ubID, sNewSpot, pEnemy->ubID, pEnemy->GetName());
							//BeginMultiPurposeLocator(sNewSpot, bLevel, FALSE);
						}
						else if (bKnowledge == HEARD_3_TURNS_AGO || bKnowledge == SEEN_3_TURNS_AGO || pSoldier->sGridNo == sSpot && pSoldier->pathing.bLevel == bLevel)
						{
							// could not find new spot for enemy, forget it
							DebugAI(AI_MSG_INFO, pSoldier, String("could not find new spot for [%d], remove public knowledge", pEnemy->ubID));
							UpdatePublic(pSoldier->bTeam, pEnemy->ubID, NOT_HEARD_OR_SEEN, NOWHERE, 0);

							// if we have nothing else to do, add noise to remember this location
							if (!(pSoldier->sGridNo == sSpot && pSoldier->pathing.bLevel == bLevel) &&
								!GuySawEnemy(pSoldier, SEEN_2_TURNS_AGO) && !GuyHeardEnemy(pSoldier, HEARD_2_TURNS_AGO))
							{
								pSoldier->aiData.sNoiseGridno = sSpot;
								pSoldier->bNoiseLevel = bLevel;
								pSoldier->aiData.ubNoiseVolume = MAX_MISC_NOISE_DURATION;
								DebugAI(AI_MSG_INFO, pSoldier, String("add personal noise at %d level %d for %d turns", pSoldier->aiData.sNoiseGridno, pSoldier->bNoiseLevel, pSoldier->aiData.ubNoiseVolume));
							}
						}
					}
				}
				else
				{
					// bad spot, remove knowledge
					DebugAI( AI_MSG_INFO, pSoldier, String("bad public spot for [%d], remove knowledge", pEnemy->ubID));
					UpdatePublic(pSoldier->bTeam, pEnemy->ubID, NOT_HEARD_OR_SEEN, NOWHERE, 0);

					//ScreenMsg(FONT_MCOLOR_LTRED, MSG_INTERFACE, L"[%d] remove bad public knowledge for [%d] %s", pSoldier->ubID, pEnemy->ubID, pEnemy->GetName());
				}				
			}
		}
	}

	return fFound;
}

INT32 FindClosestUnseenSpot(SOLDIERTYPE *pSoldier, INT32 sCheckSpot, INT8 bCheckLevel, INT32 iSearchRange, INT32 iIgnoreRange, INT16 sAPLimit, BOOLEAN fTeamSight)
{
	if( !pSoldier )
		return NOWHERE;

	if( TileIsOutOfBounds(sCheckSpot) )
		return NOWHERE;

	//ScreenMsg(FONT_MCOLOR_LTGRAY, MSG_INTERFACE, L"[%d] search for spot %d range %d AP %d", pSoldier->ubID, sCheckSpot, iSearchRange, sAPLimit);

	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sGridNo;

	INT32	sRealSpot;
	INT8	bRealLevel;

	INT32	sFoundSpot = NOWHERE;
	INT16	sMinDistance;

	// store real location
	sRealSpot = pSoldier->sGridNo;
	bRealLevel = pSoldier->pathing.bLevel;

	// set max search range
	gubNPCAPBudget = sAPLimit;

	// determine maximum horizontal limits
	sMaxLeft  = min( iSearchRange, (sCheckSpot % MAXCOL));
	sMaxRight = min( iSearchRange, MAXCOL - ((sCheckSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp   = min( iSearchRange, (sCheckSpot / MAXROW));
	sMaxDown = min( iSearchRange, MAXROW - ((sCheckSpot / MAXROW) + 1));

	gubNPCDistLimit = (UINT8) iSearchRange;

	// reset the "reachable" flags in the region we're looking at
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sGridNo = sCheckSpot + sXOffset + (MAXCOL * sYOffset);
			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			gpWorldLevelData[sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);
		}
	}

	// fake soldier's location to make path check
	pSoldier->sGridNo = sCheckSpot;
	pSoldier->pathing.bLevel = bCheckLevel;

	FindBestPath( pSoldier, GRIDSIZE, pSoldier->pathing.bLevel, DetermineMovementMode( pSoldier, AI_ACTION_SEEK_OPPONENT ), COPYREACHABLE, 0 );

	// restore soldier's location
	pSoldier->sGridNo = sRealSpot;
	pSoldier->pathing.bLevel = bRealLevel;

	// make a list of reachable spots that nobody sees
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sGridNo = sCheckSpot + sXOffset + (MAXCOL * sYOffset);

			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			if( sGridNo == pSoldier->sGridNo )
			{
				continue;
			}

			if (sXOffset <= iIgnoreRange && sXOffset >= -iIgnoreRange && sYOffset <= iIgnoreRange && sYOffset >= -iIgnoreRange)
			{
				continue;
			}

			// assume opponent will not move into water
			if ( Water(sGridNo, bCheckLevel) )
			{
				continue;
			}			

			// exclude locations with tear/mustard gas
			if ( InGas( pSoldier, sGridNo ) )
			{
				continue;
			}

			// check that we can see spot
			if( LOS_Virtual(pSoldier, sGridNo, bCheckLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
			{
				continue;
			}

			// check that our team sees spot
			if (fTeamSight && TeamSeesGridNo(pSoldier->bTeam, sGridNo, bCheckLevel, ANIM_PRONE))
			{
				continue;
			}

			// find closest spot
			if( sFoundSpot == NOWHERE || PythSpacesAway(sCheckSpot, sGridNo) < sMinDistance )
			{
				sFoundSpot = sGridNo;
				sMinDistance = PythSpacesAway(sCheckSpot, sGridNo);
			}
		}
	}

	gubNPCAPBudget = 0;
	gubNPCDistLimit = 0;

	DebugAI( AI_MSG_INFO, pSoldier, String("found random unseen spot %d", sFoundSpot));

	//ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, L"[%d] found new spot %d", pSoldier->ubID, sFoundSpot);
	//BeginMultiPurposeLocator(sFoundSpot, bCheckLevel, FALSE);

	return sFoundSpot;
}

UINT8 AIChooseFlashlightDirection(SOLDIERTYPE *pSoldier)
{
	if( !pSoldier )
	{
		return DIRECTION_IRRELEVANT;
	}

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;
	INT32		sSpot;
	INT8		bLevel;
	UINT8		ubDirection;
	INT8		bKnowledge;

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// skip opponents that are seen currently by team
		if( PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == SEEN_CURRENTLY )
		{
			continue;
		}

		// best personal/public knowledge
		bKnowledge = Knowledge(pSoldier, pOpponent->ubID);

		// check that opponent was seen\heard recently
		if( bKnowledge != SEEN_THIS_TURN &&
			bKnowledge != SEEN_LAST_TURN &&
			bKnowledge != SEEN_2_TURNS_AGO &&
			bKnowledge != HEARD_THIS_TURN &&
			bKnowledge != HEARD_LAST_TURN &&
			bKnowledge != HEARD_2_TURNS_AGO )
		{
			continue;
		}

		sSpot = KnownLocation(pSoldier, pOpponent->ubID);
		bLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if(TileIsOutOfBounds(sSpot))
		{
			continue;
		}

		// skip if too far
		if( PythSpacesAway(pSoldier->sGridNo, sSpot) > pSoldier->AIFlashlightRange() )
		{
			continue;
		}

		ubDirection = AIDirection(pSoldier->sGridNo, pOpponent->sGridNo);		

		// check that we can use light to reveal him
		if( bLevel > 0 ||
			InLightAtNight(sSpot, bLevel) ||
			InGasOrSmoke(pOpponent, sSpot) )
		{
			continue;
		}

		// skip if opponent is hiding so we cannot see him
		if( !LOS_Virtual(pSoldier, sSpot, bLevel, ANIM_CROUCH, LOS_NORMAL, NO_DISTANCE_LIMIT) )
		{
			continue;
		}

		// skip if there are friends in this direction so we don't reveal them
		if( CountFriendsInDirection(pSoldier, ubDirection, pSoldier->AIFlashlightRange(), TRUE) )
		{
			continue;
		}

		// skip if nobody will see him
		if (CountFriendsPossiblySeeFlashlightOpponent(pSoldier, sSpot, bLevel, pOpponent->ubID) < 1)
		{
			continue;
		}

		return ubDirection;
	}

	return DIRECTION_IRRELEVANT;
}

BOOLEAN AIUseFlashlightCondition(SOLDIERTYPE *pSoldier, UINT8 ubDirection)
{
	CHECKF(pSoldier);

	if( NightTime() &&
		gbWorldSectorZ == 0 &&
		SectorCurfew(FALSE) < 2 &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->pathing.bLevel == 0 &&
		!pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		pSoldier->stats.bLife > pSoldier->stats.bLifeMax * 3 / 4 &&
		!AICheckNVG(pSoldier) &&
		!CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		!InGasOrSmoke(pSoldier, pSoldier->sGridNo) &&
		CountNearbyFriends(pSoldier, pSoldier->sGridNo, 1) == 0 &&
		(ubDirection == DIRECTION_IRRELEVANT || CountFriendsInDirection(pSoldier, ubDirection, pSoldier->AIFlashlightRange(), TRUE) == 0))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN UsePersonalKnowledge( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	INT8		bPersonalKnowledge;
	INT8		bPublicKnowledge;

	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return FALSE;
	}

	bPersonalKnowledge = PersonalKnowledge(pSoldier, ubOpponentID);
	bPublicKnowledge = PublicKnowledge(pSoldier->bTeam, ubOpponentID);

	if( gubKnowledgeValue[bPublicKnowledge - OLDEST_HEARD_VALUE][bPersonalKnowledge - OLDEST_HEARD_VALUE] > 0 ||
		bPersonalKnowledge != NOT_HEARD_OR_SEEN &&
		TileIsOutOfBounds(KnownPublicLocation(pSoldier->bTeam, ubOpponentID)) && 
		!TileIsOutOfBounds(KnownPersonalLocation(pSoldier, ubOpponentID)) )
	{
		return TRUE;
	}

	return FALSE;
}

INT8 Knowledge( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return NOT_HEARD_OR_SEEN;
	}
	
	if( UsePersonalKnowledge(pSoldier, ubOpponentID) )
	{
		return PersonalKnowledge(pSoldier, ubOpponentID);
	}

	return PublicKnowledge(pSoldier->bTeam, ubOpponentID);
}

INT32 KnownLocation( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return NOWHERE;
	}

	if( UsePersonalKnowledge(pSoldier, ubOpponentID) )
	{
		return KnownPersonalLocation(pSoldier, ubOpponentID);
	}

	return KnownPublicLocation(pSoldier->bTeam, ubOpponentID);
}

INT8 KnownLevel( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return 0;
	}

	if( UsePersonalKnowledge(pSoldier, ubOpponentID) )
	{
		return KnownPersonalLevel(pSoldier, ubOpponentID);
	}

	return KnownPublicLevel(pSoldier->bTeam, ubOpponentID);
}

INT8 PersonalKnowledge( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return NOT_HEARD_OR_SEEN;
	}

	return pSoldier->aiData.bOppList[ubOpponentID];
}

INT32 KnownPersonalLocation( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return NOWHERE;
	}
	/*if(PersonalKnowledge(pSoldier, ubOpponentID) == NOT_HEARD_OR_SEEN)
	{
		return NOWHERE;
	}*/

	return gsLastKnownOppLoc[pSoldier->ubID][ubOpponentID];
}

INT8 KnownPersonalLevel( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return 0;
	}

	return gbLastKnownOppLevel[pSoldier->ubID][ubOpponentID];
}

INT8 PublicKnowledge( UINT8 bTeam, UINT8 ubOpponentID )
{
	if( bTeam >= MAXTEAMS || ubOpponentID == NOBODY )
	{
		return NOT_HEARD_OR_SEEN;
	}

	return gbPublicOpplist[bTeam][ubOpponentID];
}

INT32 KnownPublicLocation( UINT8 bTeam, UINT8 ubOpponentID )
{
	if( bTeam >= MAXTEAMS || ubOpponentID == NOBODY )
	{
		return NOWHERE;
	}
	/*if (PublicKnowledge(bTeam, ubOpponentID) == NOT_HEARD_OR_SEEN)
	{
		return NOWHERE;
	}*/

	return gsPublicLastKnownOppLoc[bTeam][ubOpponentID];
}

INT8 KnownPublicLevel( UINT8 bTeam, UINT8 ubOpponentID )
{
	if( bTeam >= MAXTEAMS || ubOpponentID == NOBODY )
	{
		return 0;
	}

	return gbPublicLastKnownOppLevel[bTeam][ubOpponentID];
}

void UpdateKnowledge( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID, INT32 sSpot, INT8 bLevel )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return;
	}

	if( UsePersonalKnowledge( pSoldier, ubOpponentID ) )
	{
		UpdatePersonalKnowledge( pSoldier, ubOpponentID, sSpot, bLevel );
	}
	else
	{
		UpdatePublicKnowledge( pSoldier, ubOpponentID, sSpot, bLevel );
	}
}

void UpdatePersonalKnowledge( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID, INT32 sSpot, INT8 bLevel )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return;
	}
	if( PersonalKnowledge(pSoldier, ubOpponentID) == NOT_HEARD_OR_SEEN )
	{
		return;
	}

	// allow taking cover since something have changed
	/*if (gsLastKnownOppLoc[pSoldier->ubID][ubOpponentID] != sSpot || gbLastKnownOppLevel[pSoldier->ubID][ubOpponentID] != bLevel)
	{
		pSoldier->usSoldierFlagMask2 &= ~SOLDIER_SKIP_COVER_CHECK;
		DebugAI(AI_MSG_INFO, pSoldier, String("UpdatePersonalKnowledge opponent [%d] spot %d level %d: <disable SkipCoverCheck>", ubOpponentID, sSpot, bLevel));
	}*/

	gsLastKnownOppLoc[pSoldier->ubID][ubOpponentID] = sSpot;
	gbLastKnownOppLevel[pSoldier->ubID][ubOpponentID] = bLevel;
}

void UpdatePublicKnowledge( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID, INT32 sSpot, INT8 bLevel )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("UpdatePublicKnowledge: !pSoldier || ubOpponentID == NOBODY"));
		return;
	}
	if( PublicKnowledge(pSoldier->bTeam, ubOpponentID) == NOT_HEARD_OR_SEEN )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("UpdatePublicKnowledge: NOT_HEARD_OR_SEEN"));
		return;
	}

	// allow taking cover since something have changed
	/*if (gsPublicLastKnownOppLoc[pSoldier->bTeam][ubOpponentID] != sSpot || gbPublicLastKnownOppLevel[pSoldier->bTeam][ubOpponentID] != bLevel)
	{
		pSoldier->usSoldierFlagMask2 &= ~SOLDIER_SKIP_COVER_CHECK;
		DebugAI(AI_MSG_INFO, pSoldier, String("UpdatePublicKnowledge opponent [%d] spot %d level %d: <disable SkipCoverCheck>", ubOpponentID, sSpot, bLevel));
	}*/

	gsPublicLastKnownOppLoc[pSoldier->bTeam][ubOpponentID] = sSpot;
	gbPublicLastKnownOppLevel[pSoldier->bTeam][ubOpponentID] = bLevel;
}

UINT8 PersonalNoiseVolume( SOLDIERTYPE *pSoldier )
{
	if( !pSoldier ) 
	{
		return 0;
	}
	return pSoldier->aiData.ubNoiseVolume;
}

INT8 PersonalNoiseLevel( SOLDIERTYPE *pSoldier )
{
	if( !pSoldier ) 
	{
		return 0;
	}

	return pSoldier->bNoiseLevel;
}

INT32 PersonalNoiseLocation( SOLDIERTYPE *pSoldier )
{
	if( !pSoldier ) 
	{
		return NOWHERE;
	}

	return pSoldier->aiData.sNoiseGridno;
}

UINT8 PublicNoiseVolume( UINT8 bTeam )
{
	if( bTeam >= MAXTEAMS )
	{
		return 0;
	}

	return gubPublicNoiseVolume[bTeam];
}

INT8 PublicNoiseLevel( UINT8 bTeam )
{
	if( bTeam >= MAXTEAMS )
	{
		return 0;
	}

	if( PublicNoiseVolume(bTeam) == 0 )
	{
		return 0;
	}

	return gbPublicNoiseLevel[bTeam];
}

INT32 PublicNoiseLocation( UINT8 bTeam )
{
	if( bTeam >= MAXTEAMS )
	{
		return NOWHERE;
	}

	if( PublicNoiseVolume(bTeam) == 0 )
	{
		return NOWHERE;
	}

	return gsPublicNoiseGridNo[bTeam];
}

void SetPersonalNoise( SOLDIERTYPE* pSoldier, UINT8 ubVolume, INT32 sLocation, INT8 bLevel )
{
	if( !pSoldier )
	{
		return;
	}

	/*if (pSoldier->aiData.sNoiseGridno != sLocation || pSoldier->bNoiseLevel != bLevel)
	{
		pSoldier->usSoldierFlagMask2 &= ~SOLDIER_SKIP_COVER_CHECK;
		DebugAI(AI_MSG_INFO, pSoldier, String("SetPersonalNoise: <disable SkipCoverCheck>"));
	}*/

	pSoldier->aiData.ubNoiseVolume = ubVolume;
	pSoldier->aiData.sNoiseGridno = sLocation;
	pSoldier->bNoiseLevel = bLevel;
}

void SetPublicNoise( UINT8 bTeam, UINT8 ubVolume, INT32 sLocation, INT8 bLevel )
{
	if( bTeam >= MAXTEAMS )
	{
		return;
	}

	gubPublicNoiseVolume[bTeam] = ubVolume;
	gsPublicNoiseGridNo[bTeam] = sLocation;
	gbPublicNoiseLevel[bTeam] = bLevel;
}

BOOLEAN ValidOpponent( SOLDIERTYPE* pSoldier, SOLDIERTYPE* pOpponent )
{
	if( !pSoldier || !pOpponent )
	{
		return FALSE;
	}

	if( !pOpponent->bActive ||
		!pOpponent->bInSector ||
		pOpponent->stats.bLife <= 0 ||
		CONSIDERED_NEUTRAL(pSoldier, pOpponent) ||
		pSoldier->bSide == pOpponent->bSide ||
		pSoldier->aiData.bAttitude == ATTACKSLAYONLY && pOpponent->ubProfile != SLAY ||
		(pSoldier->IsZombie() || CREATURE_OR_BLOODCAT(pSoldier) || !AICheckHasGun(pSoldier) || pSoldier->aiData.bNeutral) && pOpponent->IsEmptyVehicle() ||
		gTacticalStatus.bBoxingState == BOXING && pSoldier->IsBoxer() && !pOpponent->IsBoxer() ||
		pOpponent->ubBodyType == CROW )
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN ValidTeamOpponent( INT8 bTeam, SOLDIERTYPE* pOpponent )
{
	if( bTeam >= MAXTEAMS || !pOpponent )
	{
		return FALSE;
	}

	if( !pOpponent->bActive ||
		!pOpponent->bInSector ||
		pOpponent->stats.bLife <= 0 ||
		CONSIDERED_NEUTRAL_TEAM( bTeam, pOpponent ) || 
		gTacticalStatus.Team[bTeam].bSide == pOpponent->bSide ||
		pOpponent->IsEmptyVehicle() )
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN PersonalSeenKnowledge( SOLDIERTYPE *pSoldier, UINT8 ubOpponentID )
{
	if( !pSoldier || ubOpponentID == NOBODY )
	{
		return NEVER_SEEN;
	}

	return gbSeenOpponents[pSoldier->ubID][ubOpponentID];
}
