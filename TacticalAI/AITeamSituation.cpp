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
#include "strategic.h"
#include "PreBattle Interface.h"
#include "Reinforcement.h"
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

INT32 ClosestReachableFriendInTrouble(SOLDIERTYPE *pSoldier, BOOLEAN * pfClimbingNecessary)
{
	UINT32 uiLoop;
	INT32 sPathCost, sClosestFriend = NOWHERE, sShortestPath = 1000, sClimbGridNo;
	BOOLEAN fClimbingNecessary, fClosestClimbingNecessary = FALSE;
	SOLDIERTYPE *pFriend;

	UINT8 ubSeenEnemies;
	UINT8 ubKnownEnemiesNearby;
	UINT8 ubFriendsNearby;
	UINT8 ubCovertOpponentsNearby;
	//UINT8 ubSoldierDifficulty;
	INT32 sClosestKnownOpponent;
	INT32 sClosestOpponentDistance;
	INT32 sClosestKnownOpponentSoldier;
	INT32 sClosestOpponentDistanceSoldier;
	BOOLEAN fRadio;
	BOOLEAN fCallHelp;
	UINT8 ubClosestFriendID = NOBODY;

	// civilians don't really have any "friends", so they don't bother with this
	if (PTR_CIVILIAN)
	{
		return(NOWHERE);
	}

	BOOLEAN fAllowComplexAI = AllowComplexAI(pSoldier);
	// sevenfm_AI: in GARRISON_AI_DEFEND_BUILDINGS (when not rushing), Help targets building defenders under attack up to TACTICAL_RANGE * 2
	BOOLEAN fDefendBuildings = (GarrisonDefendBuildings(pSoldier) && !pSoldier->RushAttackActive());

	// find new closest friend if this friend is dying, unconscious or became POW
	if (pSoldier->ubClosestReachableFriendID != NOBODY && MercPtrs[pSoldier->ubClosestReachableFriendID])
	{
		pFriend = MercPtrs[pSoldier->ubClosestReachableFriendID];
		if (pFriend->stats.bLife <= 0 || pFriend->IsPOW() || pFriend->IsUnconscious())
			pSoldier->ubClosestReachableFriendID = NOBODY;
	}

	// consider every friend of this soldier (locations assumed to be known)
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pFriend = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, or dead
		if (!pFriend)
		{
			continue;			// next merc
		}

		// speed optimization - check only last found closest friend
		if (!fAllowComplexAI &&
			pSoldier->ubClosestReachableFriendID != NOBODY &&
			pFriend->ubID != pSoldier->ubClosestReachableFriendID)
		{
			continue;
		}

		// if this merc is neutral or NOT on the same side, he's not a friend
		if (pFriend->aiData.bNeutral || (pSoldier->bSide != pFriend->bSide))
		{
			continue;			// next merc
		}

		// if this "friend" is actually US
		if (pFriend->ubID == pSoldier->ubID)
		{
			continue;			// next merc
		}

		// check if he is captured
		if (pFriend->IsPOW())
		{
			continue;
		}

		// check that he is able to call help
		if (pFriend->IsUnconscious())
		{
			continue;
		}

		// if we're already neighbors
		if (SpacesAway(pSoldier->sGridNo, pFriend->sGridNo) == 1)
		{
			continue;			// next merc
		}

		// optimization for slow PC - ignore friend if farther away than closest reachable
		if (!fAllowComplexAI &&
			ubClosestFriendID != NOBODY &&
			MercPtrs[ubClosestFriendID] &&
			PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) > PythSpacesAway(pSoldier->sGridNo, MercPtrs[ubClosestFriendID]->sGridNo))
		{
			continue;
		}

		// sevenfm_AI: in GARRISON_AI_DEFEND_BUILDINGS, allow helping friends inside/on a building up to TACTICAL_RANGE * 2 (bypassing RoamingRange)
		if (fDefendBuildings && !AIRoleMedic(pSoldier))
		{
			if (!InARoom(pFriend->sGridNo, NULL) && pFriend->pathing.bLevel == 0 && gubBuildingInfo[pFriend->sGridNo] == NO_BUILDING)
			{
				continue;
			}
			if (PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) > (gfTurnBasedAI ? (TACTICAL_RANGE * 2) : TACTICAL_RANGE))
			{
				continue;
			}
		}
		else
		{
			// check if friend is too far
			if (AICheckSpotTooFar(pSoldier, pFriend->sGridNo) || !gfTurnBasedAI && PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) > TACTICAL_RANGE)
			{
				continue;
			}

			// check roaming range
			if (!AICheckRoamingRange(pSoldier, pFriend->sGridNo))
			{
				continue;
			}
		}

		// medics only help wounded friends
		if (AIRoleMedic(pSoldier) &&
			!(pFriend->iHealableInjury >= MIN_AI_HEALABLE_INJURY || pFriend->bBleeding > MIN_BLEEDING_THRESHOLD && pFriend->iHealableInjury >= MIN_HEALABLE_INJURY))
		{
			continue;
		}

		// help last soldier who raised alert
		// help if friend has more recently seen opponents than friends nearby
		// help if friend is under fire
		// check only enemies that are known public
		ubSeenEnemies = CountSeenEnemiesLastTurn(pFriend, TRUE);
		ubFriendsNearby = CountNearbyFriends(pFriend, pFriend->sGridNo, TACTICAL_RANGE / 4);
		ubCovertOpponentsNearby = CountNearbyKnownCovertOpponents(pFriend);
		ubKnownEnemiesNearby = CountPublicKnownEnemies(pFriend, pFriend->sGridNo, TACTICAL_RANGE / 2);
		//ubSoldierDifficulty = SoldierDifficultyLevel(pFriend);
		sClosestKnownOpponent = ClosestKnownOpponent(pFriend, NULL, NULL);
		sClosestOpponentDistance = 0;
		if (!TileIsOutOfBounds(sClosestKnownOpponent))
		{
			sClosestOpponentDistance = PythSpacesAway(pFriend->sGridNo, sClosestKnownOpponent);
		}
		sClosestKnownOpponentSoldier = ClosestKnownOpponent(pSoldier, NULL, NULL);
		sClosestOpponentDistanceSoldier = 0;
		if (!TileIsOutOfBounds(sClosestKnownOpponentSoldier))
		{
			sClosestOpponentDistanceSoldier = PythSpacesAway(pSoldier->sGridNo, sClosestKnownOpponentSoldier);
		}

		fRadio = FALSE;
		fCallHelp = FALSE;

		if (pFriend->RadioCallValue() > 0)
			fRadio = TRUE;

		// don't allow helping from a building to outside
		if (pSoldier->aiData.bAlertStatus >= STATUS_RED &&
			InARoom(pSoldier->sGridNo, NULL) &&
			!InARoom(pFriend->sGridNo, NULL) &&
			!AIRoleMedic(pSoldier) &&
			(CountSeenEnemiesLastTurn(pSoldier, TRUE) > 0 || !TileIsOutOfBounds(sClosestKnownOpponentSoldier) && sClosestOpponentDistanceSoldier < DAY_VISION_RANGE * 2))
		{
			continue;
		}

		// don't allow helping if too many enemies nearby
		if (pSoldier->aiData.bAlertStatus >= STATUS_RED &&
			!AIRoleMedic(pSoldier) &&
			CountPublicKnownEnemies(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE) > CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE))
		{
			continue;
		}

		// allow help if more publicly known enemies than friends nearby
		if (ubSeenEnemies > ubFriendsNearby ||
			ubKnownEnemiesNearby > ubFriendsNearby)
		{
			fCallHelp = TRUE;
		}

		// sevenfm_AI: in GARRISON_AI_DEFEND_BUILDINGS, allow helping a building defender under attack or engaging enemies
		if (fDefendBuildings &&
			!AIRoleMedic(pSoldier) &&
			(pFriend->aiData.bUnderFire || ubSeenEnemies > 0 || fRadio))
		{
			fCallHelp = TRUE;
		}

		// medic can help wounded friends
		if (AIRoleMedic(pSoldier) &&
			(pFriend->iHealableInjury >= MIN_AI_HEALABLE_INJURY || pFriend->bBleeding > MIN_BLEEDING_THRESHOLD && pFriend->iHealableInjury >= MIN_HEALABLE_INJURY))
		{
			fCallHelp = TRUE;
		}

		// allow help if friend is in a building and has no friends nearby
		if (pSoldier->bTeam == ENEMY_TEAM &&
			!AIRoleMedic(pSoldier) &&
			!AICheckShortWeaponRange(pSoldier) &&
			InARoom(pFriend->sGridNo, NULL) &&
			!InARoom(pSoldier->sGridNo, NULL) &&
			pFriend->pathing.bLevel == 0 &&
			pSoldier->pathing.bLevel == 0 &&
			ubFriendsNearby < 1 &&
			!CorpseWarning(pFriend, pFriend->sGridNo, pFriend->pathing.bLevel) &&
			!TileIsOutOfBounds(sClosestKnownOpponent) &&
			sClosestOpponentDistance < TACTICAL_RANGE)
		{
			fCallHelp = TRUE;
		}

		// allow snipers and machinegunners to help friends on roof
		/*if (pSoldier->bTeam == ENEMY_TEAM &&
		(AICheckIsSniper(pSoldier) || AICheckIsMachinegunner(pSoldier)) &&
		!AICheckIsOfficer(pSoldier) &&
		!AICheckIsMortarOperator(pSoldier) &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		pFriend->pathing.bLevel > 0 &&
		pSoldier->pathing.bLevel == 0 &&
		ubFriendsNearby < 1 &&
		!CorpseWarning(pFriend, pFriend->sGridNo, pFriend->pathing.bLevel) &&
		!TileIsOutOfBounds(sClosestKnownOpponent) &&
		sClosestOpponentDistance < DAY_VISION_RANGE * 2)
		{
		fCallHelp = TRUE;
		}*/

		// zombies always call for help if they know enemy position
		if (pSoldier->IsZombie() && pFriend->IsZombie() && !TileIsOutOfBounds(sClosestKnownOpponent))
		{
			fCallHelp = TRUE;
		}

		// medics should help wounded friends
		/*if (pSoldier->bTeam == ENEMY_TEAM &&
			AICheckIsMedic(pSoldier) &&
			!AICheckIsMedic(pFriend) &&
			pFriend->bTeam == pSoldier->bTeam &&
			pFriend->pathing.bLevel == pSoldier->pathing.bLevel &&
			!pFriend->aiData.bUnderFire &&
			pFriend->bBleeding > MIN_BLEEDING_THRESHOLD &&
			GetClosestMedicSoldierID(pFriend, TACTICAL_RANGE, pFriend->bTeam) == NOBODY)
		{
			fCallHelp = TRUE;
		}*/

		// officers should help groups of friendly soldiers
		/*if (pSoldier->bTeam == ENEMY_TEAM &&
			AICheckIsOfficer(pSoldier) &&
			!AICheckIsOfficer(pFriend) &&
			pFriend->bTeam == pSoldier->bTeam &&
			GuySawEnemy(pFriend) &&
			CountNearbyFriends(pFriend, pFriend->sGridNo, TACTICAL_RANGE / 2) > 2 &&
			GetClosestOfficerSoldierID(pSoldier, TACTICAL_RANGE, pSoldier->bTeam) != NOBODY &&
			GetClosestOfficerSoldierID(pFriend, TACTICAL_RANGE, pFriend->bTeam) == NOBODY)
		{
			fCallHelp = TRUE;
		}*/

		// help friends who see covert opponents
		if (pSoldier->bTeam == ENEMY_TEAM &&
			!AIRoleMedic(pSoldier) &&
			(pFriend->aiData.bAlertStatus >= STATUS_RED || SectorCurfew(FALSE) || NightLight()) &&
			ubCovertOpponentsNearby > 0 &&
			ubFriendsNearby < ubCovertOpponentsNearby)
		{
			fCallHelp = TRUE;
		}

		// help friend who called for help (fake alert)
		if (pSoldier->bTeam == ENEMY_TEAM &&
			!AIRoleMedic(pSoldier) &&
			fRadio &&
			(pSoldier->aiData.bAlertStatus < STATUS_RED || !gfTurnBasedAI && TileIsOutOfBounds(sClosestKnownOpponent) && TileIsOutOfBounds(sClosestKnownOpponentSoldier)) &&
			ubFriendsNearby < 1 + NUM_SKILL_TRAITS(pFriend, SQUADLEADER_NT))
		{
			fCallHelp = TRUE;
		}

		// help if friend is alone at night, underground or in restricted sector, or after the alert was raised
		if (pSoldier->bTeam == ENEMY_TEAM &&
			(pSoldier->aiData.bAlertStatus < STATUS_RED || !gfTurnBasedAI && TileIsOutOfBounds(sClosestKnownOpponent) && TileIsOutOfBounds(sClosestKnownOpponentSoldier)) &&
			!AIRoleMedic(pSoldier) &&
			(NightTime() || AICheckUnderground() || SectorCurfew(FALSE) || gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition) &&
			ubFriendsNearby < max(1, SectorCurfew(FALSE)))
		{
			fCallHelp = TRUE;
		}

		if (!fCallHelp)
		{
			continue;			// next merc
		}		

		// get the AP cost to go to this friend's gridno
		sPathCost = EstimatePathCostToLocation(pSoldier, pFriend->sGridNo, pFriend->pathing.bLevel, FALSE, &fClimbingNecessary, &sClimbGridNo);

		// if we can get there
		if (sPathCost != 0)
		{
			//sprintf(tempstr,"Path cost to friend %s's location is %d",pFriend->name,pathCost);
			//PopMessage(tempstr);

			if (sPathCost < sShortestPath || ubClosestFriendID == NOBODY)
			{
				if (fClimbingNecessary)
				{
					sClosestFriend = sClimbGridNo;
				}
				else
				{
					sClosestFriend = pFriend->sGridNo;
				}

				sShortestPath = sPathCost;
				fClosestClimbingNecessary = fClimbingNecessary;
				ubClosestFriendID = pFriend->ubID;
			}
		}
	}
	
	// remember closest reachable friend
	pSoldier->ubClosestReachableFriendID = ubClosestFriendID;

#ifdef DEBUGDECISIONS	
	if (!TileIsOutOfBounds(sClosestFriend))
	{
		AINumMessage("CLOSEST FRIEND is at gridno ",sClosestFriend);
	}
#endif

	*pfClimbingNecessary = fClosestClimbingNecessary;
	return(sClosestFriend);
}

INT16 DistanceToClosestFriend( SOLDIERTYPE * pSoldier )
{
	// find the distance to the closest person on the same team
	UINT8 ubLoop;
	SOLDIERTYPE		*pTargetSoldier;
	INT16					sMinDist = 1000;
	INT16					sDist;

	// Loop through all mercs on player team
	ubLoop = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID;

	for ( ; ubLoop <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID; ubLoop++ )
	{
		if (ubLoop == pSoldier->ubID)
		{
			// same guy - continue!
			continue;
		}

		pTargetSoldier = Menptr + ubLoop;

		if ( pSoldier->bActive && pSoldier->bInSector )
		{
			if (!pTargetSoldier->bActive || !pTargetSoldier->bInSector)
			{
				continue;
			}
			// if not conscious, skip him
			else if (pTargetSoldier->stats.bLife < OKLIFE)
			{
				continue;
			}
		}
		else
		{
			// compare sector #s
			if ( (pSoldier->sSectorX != pTargetSoldier->sSectorX) ||
				(pSoldier->sSectorY != pTargetSoldier->sSectorY) ||
				(pSoldier->bSectorZ != pTargetSoldier->bSectorZ) )
			{
				continue;
			}
			else if (pTargetSoldier->stats.bLife < OKLIFE)
			{
				continue;
			}
			else
			{
				// well there's someone who could be near
				return( 1 );
			}
		}

		sDist = SpacesAway(pSoldier->sGridNo,pTargetSoldier->sGridNo);

		if (sDist < sMinDist)
		{
			sMinDist = sDist;
		}
	}

	return( sMinDist );
}

// Flugente: get the id of the closest soldier with a specific flag that we can currently see
UINT8 GetClosestFlaggedSoldierID( SOLDIERTYPE * pSoldier, INT16 aRange, UINT8 auTeam, UINT32 aFlag, BOOLEAN fCheckSight )
{
	UINT8			id = NOBODY;
	UINT32			uiLoop;
	SOLDIERTYPE *	pFriend;
	INT16			sClosestDistance = aRange;
	INT16			sDistance;

	// go through each soldier, looking for "friends" (soldiers on same team)
	for (uiLoop = gTacticalStatus.Team[ auTeam ].bFirstID; uiLoop <= gTacticalStatus.Team[ auTeam ].bLastID; ++uiLoop)
	{
		pFriend = MercPtrs[ uiLoop ];

		// if this merc is inactive, not in sector, or dead
		if (!pFriend)
			continue;

		// skip ourselves
		if (pFriend->ubID == pSoldier->ubID)
			continue;

		// must be on the same level
		if ( pFriend->pathing.bLevel != pSoldier->pathing.bLevel )
			continue;

		// this is not for tanks
		if ( TANK( pFriend ) )
			continue;

		// skip if this guy is dead
		if ( pFriend->stats.bLife < OKLIFE )
			continue;

		// check for flag
		if ( !(pFriend->usSoldierFlagMask & aFlag) )
			continue;

		// sevenfm: ignore unknown soldiers
		if( pSoldier->bTeam != pFriend->bTeam &&
			pSoldier->bSide != pFriend->bSide &&
			PersonalKnowledge(pSoldier, pFriend->ubID) != SEEN_CURRENTLY &&
			PersonalKnowledge(pSoldier, pFriend->ubID) != SEEN_THIS_TURN &&
			PersonalKnowledge(pSoldier, pFriend->ubID) != HEARD_THIS_TURN )
		{
			continue;
		}

		sDistance = PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo);

		if (id != NOBODY && sDistance > sClosestDistance)
			continue;

		// are we close enough?
		if (PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) < aRange)
		{
			// can we see this guy?
			if ( !fCheckSight || LOS_Soldier(pSoldier, pFriend, LOS_NORMAL, CALC_FROM_WANTED_DIR) )
			{
				id = pFriend->ubID;
				sDistance = sClosestDistance;
			}
		}
	}

	return id;
}

UINT8 GetClosestSeenDruggedFriendID(SOLDIERTYPE * pSoldier)
{
	UINT8			id = NOBODY;
	UINT32			uiLoop;
	SOLDIERTYPE *	pFriend;
	INT16			sClosestDistance = 1000;
	INT16			sDistance;

	// go through each soldier, looking for "friends" (soldiers on same team)
	for (uiLoop = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; uiLoop <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; ++uiLoop)
	{
		pFriend = MercPtrs[uiLoop];

		// if this merc is inactive, not in sector, or dead
		if (!pFriend)
			continue;

		// skip ourselves
		if (pFriend->ubID == pSoldier->ubID)
			continue;

		// this is not for tanks
		if (TANK(pFriend))
			continue;

		// skip if this guy is dead
		if (pFriend->stats.bLife < OKLIFE)
			continue;

		// check for flag
		if (!MercUnderTheInfluence(pFriend, DRUG_TYPE_BLIND) && 
			!MercUnderTheInfluence(pFriend, DRUG_TYPE_KNOCKOUT) && 
			!MercUnderTheInfluence(pFriend, DRUG_TYPE_LIFEDAMAGE) && 
			!MercUnderTheInfluence(pFriend, DRUG_TYPE_STUNANDKILL))
			continue;

		sDistance = PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo);

		if (id != NOBODY && sDistance > sClosestDistance)
			continue;

		// can we see this guy?
		if (LOS_Soldier(pSoldier, pFriend, LOS_NORMAL, CALC_FROM_WANTED_DIR))
		{
			id = pFriend->ubID;
			sClosestDistance = sDistance;
		}
	}

	return id;
}

// get the id of the closest soldier (closer than x tiles) of a specific team that is wounded that we can currently see
UINT8 GetClosestWoundedSoldierID( SOLDIERTYPE * pSoldier, INT16 aRange, UINT8 auTeam )
{
	UINT8			id = NOBODY;
	UINT32			uiLoop;
	SOLDIERTYPE *	pFriend;
	INT16			range = aRange;

	//INT32			sPathCost;
	//INT32			sClimbGridNo;
	BOOLEAN			fClimbingNecessary = FALSE;
	//INT32			sClosestOpponent;

	if( !pSoldier )
	{
		return NOBODY;
	}
	if( auTeam >= MAXTEAMS )
	{
		return NOBODY;
	}

	// go through each soldier, looking for "friends" (soldiers on same team)
	for (uiLoop = gTacticalStatus.Team[ auTeam ].bFirstID; uiLoop <= gTacticalStatus.Team[ auTeam ].bLastID; ++uiLoop)
	{
		pFriend = MercPtrs[ uiLoop ];

		// if this merc is inactive, not in sector, or dead
		if (!pFriend)
			continue;

		// skip ourselves (allow healing)
		//if (pFriend->ubID == pSoldier->ubID)
			//continue;

		// must be on the same level
		if ( pFriend->pathing.bLevel != pSoldier->pathing.bLevel )
			continue;

		// only for merc bodytypes
		if (!pFriend->IsMercBodyType())
			continue;

		// skip if this guy is dead, or not wounded (enough)
		// sevenfm: doctor can heal wounds and bleeding on other soldiers, without doctor skill and bag can only bandage own wounds if has first aid kit
		if (pFriend->stats.bLife <= 0 || 
			!(pFriend->iHealableInjury >= MIN_AI_HEALABLE_INJURY && pSoldier->CanMedicAI() ||
			pFriend->bBleeding > MIN_BLEEDING_THRESHOLD && pFriend->iHealableInjury >= MIN_HEALABLE_INJURY && 
			(pSoldier->CanMedicAI() || pFriend->ubID == pSoldier->ubID && pSoldier->CanFirstAidAI())))
			continue;

		// check if he is captured
		if( pFriend->IsPOW() )
			continue;

		// skip friends in water or gas
		if (Water(pFriend->sGridNo, pFriend->pathing.bLevel) || InGas(pFriend, pFriend->sGridNo))
			continue;

		// sevenfm: don't approach soldiers who are under fire or too close to enemy
		if (pFriend->aiData.bUnderFire)
			continue;

		// without doctor skill, only allow self healing
		//if (pFriend->ubID != pSoldier->ubID && !AIRoleMedic(pSoldier))
			//continue;

		// sevenfm: skip if not safe for healing and not already close to medic
		if (PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) > 1 && !SafeMedicSpot(pFriend, pFriend->sGridNo))
			continue;

		/*sClosestOpponent = ClosestKnownOpponent(pFriend, NULL, NULL);
		if (!TileIsOutOfBounds(sClosestOpponent) && 
			PythSpacesAway(pFriend->sGridNo, sClosestOpponent) < TACTICAL_RANGE / 2 &&
			PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) > 1)
		{
			continue;
		}*/

		// are we close enough?
		INT16 friendrange = PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo);
		if (friendrange < range)
		{
			// get the AP cost to go to this friend's gridno
			//sPathCost = EstimatePathCostToLocation( pSoldier, pFriend->sGridNo, pFriend->pathing.bLevel, TRUE, &fClimbingNecessary, &sClimbGridNo );

			//if( sPathCost != 0 && pSoldier->sGridNo != pFriend->sGridNo)
			{
				range = friendrange;
				id = pFriend->ubID;
			}
		}
	}

	return id;
}

// get the id of the closest medic (closer than x tiles) of a specific team
UINT8 GetClosestMedicSoldierID( SOLDIERTYPE * pSoldier, INT16 aRange, UINT8 auTeam )
{
	UINT8			id = NOBODY;
	UINT32			uiLoop;
	SOLDIERTYPE *	pFriend;
	INT16			range = aRange;

	//INT32			sPathCost;
	//INT32			sClimbGridNo;
	BOOLEAN			fClimbingNecessary = FALSE;
	//INT32			sClosestOpponent;

	if( !pSoldier )
	{
		return NOBODY;
	}
	if( auTeam >= MAXTEAMS )
	{
		return NOBODY;
	}

	// go through each soldier, looking for "friends" (soldiers on same team)
	for (uiLoop = gTacticalStatus.Team[ auTeam ].bFirstID; uiLoop <= gTacticalStatus.Team[ auTeam ].bLastID; ++uiLoop)
	{
		pFriend = MercPtrs[ uiLoop ];

		// if this merc is inactive, not in sector, or dead
		if (!pFriend)
			continue;

		// skip ourselves (we seek OTHER people)
		if ( pFriend->ubID == pSoldier->ubID)
			continue;

		// must be on the same level
		if ( pFriend->pathing.bLevel != pSoldier->pathing.bLevel )
			continue;

		// this is not for tanks
		if ( TANK(pFriend) )
			continue;

		// skip this guy if he is dead or unconscious
		if ( pFriend->stats.bLife < OKLIFE )
			continue;

		// check if he is captured
		if( pFriend->IsPOW() )
		{
			continue;
		}

		// check if he is collapsed
		if( pFriend->bCollapsed || pFriend->bBreathCollapsed )
		{
			continue;
		}

		// skip friends in water or gas
		if (Water(pFriend->sGridNo, pFriend->pathing.bLevel) || InGas(pFriend, pFriend->sGridNo))
		{
			continue;
		}

		// skip if this guy if he is no medic
		if (!AIRoleMedic(pFriend))
			continue;

		// sevenfm: don't approach soldiers who are under fire or too close to enemy
		if (pFriend->aiData.bUnderFire)
		{
			continue;
		}

		/*sClosestOpponent = ClosestKnownOpponent(pFriend, NULL, NULL);
		if (!TileIsOutOfBounds(sClosestOpponent) && PythSpacesAway(pFriend->sGridNo, sClosestOpponent) < DAY_VISION_RANGE / 2)
		{
			continue;
		}*/

		// sevenfm: check that medic position is safe for healing
		if (!SafeMedicSpot(pFriend, pFriend->sGridNo))
		{
			continue;
		}		

		// are we close enough?
		INT16 friendrange = PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo);
		if (friendrange < range)
		{
			// get the AP cost to go to this friend's gridno
			//sPathCost = EstimatePathCostToLocation( pSoldier, pFriend->sGridNo, pFriend->pathing.bLevel, TRUE, &fClimbingNecessary, &sClimbGridNo );

			//if( sPathCost != 0 )
			{
				range = friendrange;
				id = pFriend->ubID;
			}
		}
	}

	return id;
}

UINT8 GetClosestOfficerSoldierID( SOLDIERTYPE * pSoldier, INT16 aRange, UINT8 auTeam )
{
	UINT8			id = NOBODY;
	UINT32			uiLoop;
	SOLDIERTYPE *	pFriend;
	INT16			range = aRange;

	INT32			sPathCost;
	INT32			sClimbGridNo;
	BOOLEAN			fClimbingNecessary = FALSE;
	//INT32			sClosestOpponent;

	// go through each soldier, looking for "friends" (soldiers on same team)
	for (uiLoop = gTacticalStatus.Team[ auTeam ].bFirstID; uiLoop <= gTacticalStatus.Team[ auTeam ].bLastID; ++uiLoop)
	{
		pFriend = MercPtrs[ uiLoop ];

		// if this merc is inactive, not in sector, or dead
		if (!pFriend)
			continue;

		// skip ourselves (we seek OTHER people)
		if ( pFriend->ubID == pSoldier->ubID)
			continue;

		// must be on the same level
		if ( pFriend->pathing.bLevel != pSoldier->pathing.bLevel )
			continue;

		// this is not for tanks
		if ( TANK(pFriend) )
			continue;

		// skip this guy if he is dead or unconscious
		if ( pFriend->stats.bLife < OKLIFE )
			continue;

		// check if he is captured
		if( pFriend->IsPOW() )
		{
			continue;
		}

		// check if he is collapsed
		if( pFriend->bCollapsed || pFriend->bBreathCollapsed )
		{
			continue;
		}

		// skip if this guy if he is no medic
		if( !AIRoleOfficer(pFriend) )
			continue;

		// are we close enough?
		INT16 friendrange = PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo);
		if ( friendrange < range)
		{
			// can we see this guy?
			//if ( LOS( pSoldier, pFriend->sGridNo, pSoldier->pathing.bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_WANTED_DIR ) )
			//{

			// get the AP cost to go to this friend's gridno
			sPathCost = EstimatePathCostToLocation( pSoldier, pFriend->sGridNo, pFriend->pathing.bLevel, TRUE, &fClimbingNecessary, &sClimbGridNo );

			if( sPathCost != 0 )
			{
				range = friendrange;
				id = pFriend->ubID;
			}			
		}
	}

	return id;
}

// sevenfm: count nearby friend soldiers
UINT8 CountNearbyFriends( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sDistance )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// safety check
	if( !pSoldier )
		return 0;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];
		// Make sure that character is alive, not too shocked, and conscious, and of higher experience level
		// than the character being suppressed.
		if( pFriend &&
			pFriend != pSoldier && 
			pFriend->bActive && 
			pFriend->stats.bLife >= OKLIFE &&
			PythSpacesAway( sGridNo, pFriend->sGridNo ) <= sDistance )
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

// sevenfm: find leader with highest skills and experience level
UINT8 SectorLeader(INT8 bTeam)
{
	SOLDIERTYPE * pFriend;
	UINT8 ubSectorLeader = NOBODY;
	UINT8 ubLeaderValue = 0;
	UINT8 ubValue = 0;

	// safety check
	if (bTeam >= MAXTEAMS)
		return NOBODY;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsPOW() &&
			//!pFriend->IsCowering() &&
			//!pFriend->bCollapsed &&
			HAS_SKILL_TRAIT(pFriend, SQUADLEADER_NT))
		{
			ubValue = NUM_SKILL_TRAITS(pFriend, SQUADLEADER_NT) * 10 + pFriend->stats.bExpLevel;
			if (ubSectorLeader == NOBODY || ubValue > ubLeaderValue)
			{
				ubLeaderValue = ubValue;
				ubSectorLeader = pFriend->ubID;
			}
		}
	}

	return ubSectorLeader;
}

BOOLEAN WeAttack(INT8 bTeam)
{
	if (bTeam >= MAXTEAMS)
	{
		return FALSE;
	}

	if(bTeam != ENEMY_TEAM)
	{
		return FALSE;
	}

	// check that every soldier has SEEKENEMY order
	SOLDIERTYPE * pFriend;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->aiData.bOrders != SEEKENEMY)
		{
			return FALSE;
		}
	}

	return TRUE;
}

// first 5 turns of attacking sector
BOOLEAN SectorAttack(INT8 bTeam)
{
	if (bTeam == ENEMY_TEAM && WeAttack(bTeam) && gTacticalStatus.Team[bTeam].bAwareOfOpposition <= 10)
	{
		return TRUE;
	}

	return FALSE;
}

// sevenfm_AI: true when ENEMY_TEAM is defending an enemy-controlled surface sector (not invading/encountering/ambushing)
static BOOLEAN IsEnemyDefendingSurfaceSector(void)
{
	if (gbWorldSectorZ != 0)
	{
		return FALSE;
	}

	if (!StrategicMap[CALCULATE_STRATEGIC_INDEX(gWorldSectorX, gWorldSectorY)].fEnemyControlled)
	{
		return FALSE;
	}

	if (gubEnemyEncounterCode == ENEMY_INVASION_CODE ||
		gubEnemyEncounterCode == ENEMY_ENCOUNTER_CODE ||
		gubEnemyEncounterCode == ENEMY_AMBUSH_CODE)
	{
		return FALSE;
	}

	return TRUE;
}

// sevenfm_AI: begin - unified surface garrison AI resolution and Adaptive Garrison AI (mode 4)
static UINT8 GetConfiguredSectorGarrisonAI(void)
{
	UINT8 ubSector = (UINT8)SECTOR(gWorldSectorX, gWorldSectorY);
	UINT8 ubGarrisonAI = SectorExternalData[ubSector][0].ubGarrisonAI;
	if (ubGarrisonAI != GARRISON_AI_DEFAULT)
	{
		return ubGarrisonAI;
	}

	if (AICheckTown() || AICheckSAM() ||
		(gGameExternalOptions.fAllGarrisonsUseDefaultAI && SectorInfo[ubSector].ubGarrisonID != NO_GARRISON))
	{
		return gGameExternalOptions.ubDefaultGarrisonAI;
	}

	return GARRISON_AI_DEFAULT;
}

static UINT8 GetEffectiveSectorGarrisonAI(void)
{
	UINT8 ubConfigured = GetConfiguredSectorGarrisonAI();
	if (ubConfigured != GARRISON_AI_ADAPTIVE)
	{
		return ubConfigured;
	}

	if (gGameExternalOptions.fAdaptiveSectorAIRequiresOfficer &&
		SectorLeader(ENEMY_TEAM) == NOBODY)
	{
		return GARRISON_AI_DEFAULT;
	}

	switch (gTacticalStatus.ubAdaptiveGarrisonAI)
	{
	case ADAPTIVE_GARRISON_AI_STANDARD:
		return GARRISON_AI_DEFAULT;
	case ADAPTIVE_GARRISON_AI_AGGRESSIVE:
		return GARRISON_AI_AGGRESSIVE;
	case ADAPTIVE_GARRISON_AI_DEFEND_BUILDINGS:
		return GARRISON_AI_DEFEND_BUILDINGS;
	case ADAPTIVE_GARRISON_AI_UNSET:
	case ADAPTIVE_GARRISON_AI_DEFENSIVE:
	default:
		return GARRISON_AI_DEFENSIVE;
	}
}

// sevenfm_AI: per-soldier garrison AI resolution honoring GARRISON_REINFORCEMENTS_AI (0 = Standard, 1 = Sector, 2 = Aggressive)
static UINT8 GetEffectiveSoldierGarrisonAI(SOLDIERTYPE *pSoldier)
{
	if (pSoldier && (pSoldier->usSoldierFlagMask2 & SOLDIER_REINFORCEMENT))
	{
		if (gGameExternalOptions.ubGarrisonReinforcementsAI == 0)
		{
			return GARRISON_AI_DEFAULT;
		}
		if (gGameExternalOptions.ubGarrisonReinforcementsAI == 2)
		{
			return GARRISON_AI_AGGRESSIVE;
		}
	}

	return GetEffectiveSectorGarrisonAI();
}

static BOOLEAN IsAdaptiveCombatant(SOLDIERTYPE *pUnit)
{
	if (!pUnit ||
		!pUnit->bActive ||
		!pUnit->bInSector ||
		pUnit->stats.bLife < OKLIFE ||
		pUnit->IsUnconscious() ||
		pUnit->IsPOW() ||
		pUnit->IsEmptyVehicle())
	{
		return FALSE;
	}

	return TRUE;
}

static BOOLEAN IsAdaptiveHostileOpponent(SOLDIERTYPE *pUnit)
{
	if (!IsAdaptiveCombatant(pUnit) ||
		pUnit->bTeam == ENEMY_TEAM ||
		pUnit->aiData.bNeutral ||
		pUnit->bSide == gTacticalStatus.Team[ENEMY_TEAM].bSide)
	{
		return FALSE;
	}

	return TRUE;
}

static INT32 CalcAdaptiveSoldierThreat(SOLDIERTYPE *pUnit)
{
	if (!pUnit)
	{
		return 0;
	}

	INT32 iThreat = CalcManThreatValue(pUnit, NOWHERE, FALSE, pUnit);
	if (iThreat == -999)
	{
		return 0;
	}

	if (!CREATURE_OR_BLOODCAT(pUnit) && !pUnit->IsZombie())
	{
		// Normalize current AP to full-turn AP so teams are compared fairly at enemy turn start
		if (APBPConstants[AP_MAXIMUM] > 0)
		{
			iThreat += 25 * (pUnit->bInitialActionPoints - pUnit->bActionPoints) / (APBPConstants[AP_MAXIMUM] * 2);
		}

		// CalcManThreatValue skips cowering and tank adjustments when sMyGrid == NOWHERE
		if (pUnit->IsCowering())
		{
			iThreat /= 2;
		}
		if (pUnit->IsTank())
		{
			iThreat += 100;
		}
	}

	return (iThreat < 1) ? 1 : iThreat;
}

static void CalcAdaptiveTeamThreats(INT32 *piFriendThreat, INT32 *piEnemyThreat)
{
	INT32 iFriendThreat = 0;
	INT32 iEnemyThreat = 0;

	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		SOLDIERTYPE *pUnit = MercSlots[uiLoop];
		if (!pUnit)
		{
			continue;
		}

		if (pUnit->bTeam == ENEMY_TEAM)
		{
			if (IsAdaptiveCombatant(pUnit))
			{
				iFriendThreat += CalcAdaptiveSoldierThreat(pUnit);
			}
		}
		else if (IsAdaptiveHostileOpponent(pUnit))
		{
			iEnemyThreat += CalcAdaptiveSoldierThreat(pUnit);
		}
	}

	*piFriendThreat = iFriendThreat;
	*piEnemyThreat = iEnemyThreat;
}

// sevenfm_AI: estimated full-AP threat per off-map militia rank (matches typical CalcAdaptiveSoldierThreat values)
#define ADAPTIVE_REINF_THREAT_GREEN   75
#define ADAPTIVE_REINF_THREAT_REGULAR 95
#define ADAPTIVE_REINF_THREAT_ELITE   120

static INT32 CalcAdaptivePotentialMilitiaReinforcementThreat(void)
{
	if (!gGameExternalOptions.gfAllowReinforcements ||
		gbWorldSectorZ != 0 ||
		gWorldSectorX < 1 || gWorldSectorX > 16 ||
		gWorldSectorY < 1 || gWorldSectorY > 16)
	{
		return 0;
	}

	UINT8 ubFreeSlots = NumFreeMilitiaSlots();
	if (ubFreeSlots == 0)
	{
		return 0;
	}

	// Intentionally ignore temporary radio jamming (SectorJammed()), as jamming can be turned off or lost on any turn
	BOOLEAN fHasPlayerInSector = FALSE;
	BOOLEAN fCanRadioCall = FALSE;
	for (UINT8 iCounter = gTacticalStatus.Team[OUR_TEAM].bFirstID; iCounter <= gTacticalStatus.Team[OUR_TEAM].bLastID; iCounter++)
	{
		SOLDIERTYPE *pUnit = MercPtrs[iCounter];
		if (!pUnit || !pUnit->bActive || !pUnit->bInSector || pUnit->stats.bLife <= 0)
		{
			continue;
		}

		fHasPlayerInSector = TRUE;

		if (!fCanRadioCall &&
			pUnit->stats.bLife >= OKLIFE &&
			!pUnit->IsUnconscious() &&
			!pUnit->IsPOW() &&
			pUnit->ubWhatKindOfMercAmI != MERC_TYPE__EPC &&
			pUnit->CanUseRadio(FALSE))
		{
			fCanRadioCall = TRUE;
		}
	}

	BOOLEAN fCanAutoTactical =
		(gGameExternalOptions.fTacticalReinforcements &&
		 fHasPlayerInSector &&
		 (gTacticalStatus.uiFlags & WANT_MILITIA_REINFORCEMENTS) &&
		 gubEnemyEncounterCode != ENEMY_AMBUSH_CODE &&
		 gubEnemyEncounterCode != BLOODCAT_AMBUSH_CODE) ? TRUE : FALSE;

	if (!fCanRadioCall && !fCanAutoTactical)
	{
		return 0;
	}

	static const INT16 sDeltaX[4] = { 0, 1, 0, -1 };
	static const INT16 sDeltaY[4] = { -1, 0, 1, 0 };

	UINT32 uiElites = 0;
	UINT32 uiRegulars = 0;
	UINT32 uiGreens = 0;

	for (UINT8 ubDir = 0; ubDir < 4; ubDir++)
	{
		INT16 sSrcX = (INT16)(gWorldSectorX + sDeltaX[ubDir]);
		INT16 sSrcY = (INT16)(gWorldSectorY + sDeltaY[ubDir]);
		if (sSrcX < 1 || sSrcX > 16 || sSrcY < 1 || sSrcY > 16)
		{
			continue;
		}

		SECTORINFO *pNeighbor = &SectorInfo[SECTOR(sSrcX, sSrcY)];
		if (fCanRadioCall &&
			CanSectorReinforce(gWorldSectorX, gWorldSectorY, sSrcX, sSrcY, Reinforcements::Faction::Militia, Reinforcements::Context::RadioCall, 0))
		{
			uiElites += pNeighbor->ubNumberOfCivsAtLevel[ELITE_MILITIA];
			uiRegulars += pNeighbor->ubNumberOfCivsAtLevel[REGULAR_MILITIA];
			uiGreens += pNeighbor->ubNumberOfCivsAtLevel[GREEN_MILITIA];
		}
		else if (fCanAutoTactical &&
			CanSectorReinforce(gWorldSectorX, gWorldSectorY, sSrcX, sSrcY, Reinforcements::Faction::Militia, Reinforcements::Context::TacticalTurn, 0))
		{
			Reinforcements::MilitiaCounts neighbor;
			neighbor.greens = pNeighbor->ubNumberOfCivsAtLevel[GREEN_MILITIA];
			neighbor.regulars = pNeighbor->ubNumberOfCivsAtLevel[REGULAR_MILITIA];
			neighbor.elites = pNeighbor->ubNumberOfCivsAtLevel[ELITE_MILITIA];

			Reinforcements::MilitiaCounts excess = Reinforcements::ComputeMilitiaExcess(
				neighbor,
				gGameExternalOptions.ubMinMilitiaGarrisonRemaining);
			uiElites += excess.elites;
			uiRegulars += excess.regulars;
			uiGreens += excess.greens;
		}
	}

	UINT32 uiRemaining = ubFreeSlots;
	UINT32 uiCountedElites = (uiElites < uiRemaining) ? uiElites : uiRemaining;
	uiRemaining -= uiCountedElites;
	UINT32 uiCountedRegulars = (uiRegulars < uiRemaining) ? uiRegulars : uiRemaining;
	uiRemaining -= uiCountedRegulars;
	UINT32 uiCountedGreens = (uiGreens < uiRemaining) ? uiGreens : uiRemaining;

	return (INT32)(uiCountedElites * ADAPTIVE_REINF_THREAT_ELITE +
		uiCountedRegulars * ADAPTIVE_REINF_THREAT_REGULAR +
		uiCountedGreens * ADAPTIVE_REINF_THREAT_GREEN);
}

static BOOLEAN IsEngagedForAdaptiveRush(SOLDIERTYPE *pFriend)
{
	if (!pFriend)
	{
		return FALSE;
	}

	if (pFriend->aiData.bUnderFire || pFriend->aiData.bOppCnt > 0)
	{
		return TRUE;
	}

	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		SOLDIERTYPE *pOpponent = MercSlots[uiLoop];
		if (IsAdaptiveHostileOpponent(pOpponent) &&
			PythSpacesAway(pFriend->sGridNo, pOpponent->sGridNo) <= TACTICAL_RANGE * 2)
		{
			return TRUE;
		}
	}

	return FALSE;
}

// sevenfm_AI: per-turn Adaptive last-stand rally cache (groups within TACTICAL_RANGE * 2 gather in closest building / neighbor cluster or around squadleader)
#define ADAPTIVE_RALLY_GROUP_RANGE (TACTICAL_RANGE * 2)
#define ADAPTIVE_RALLY_TILES_PER_SOLDIER 12
#define ADAPTIVE_RALLY_MIN_BLDG_TILES 9

static INT16 ssAdaptiveRallySectorX = -1;
static INT16 ssAdaptiveRallySectorY = -1;
static INT8 sbAdaptiveRallySectorZ = -1;
static UINT8 subAdaptiveRallyTurn = 255;
static UINT8 subAdaptiveRallyBuilding[TOTAL_SOLDIERS];
static INT32 ssAdaptiveRallyAnchor[TOTAL_SOLDIERS];

static void ResetAdaptiveRallyCache(void)
{
	ssAdaptiveRallySectorX = -1;
	ssAdaptiveRallySectorY = -1;
	sbAdaptiveRallySectorZ = -1;
	subAdaptiveRallyTurn = 255;
}

static void EnsureAdaptiveRallyCache(void)
{
	if (ssAdaptiveRallySectorX == gWorldSectorX &&
		ssAdaptiveRallySectorY == gWorldSectorY &&
		sbAdaptiveRallySectorZ == gbWorldSectorZ &&
		subAdaptiveRallyTurn == gTacticalStatus.ubCombatTurn)
	{
		return;
	}

	ssAdaptiveRallySectorX = gWorldSectorX;
	ssAdaptiveRallySectorY = gWorldSectorY;
	sbAdaptiveRallySectorZ = gbWorldSectorZ;
	subAdaptiveRallyTurn = gTacticalStatus.ubCombatTurn;

	for (INT32 i = 0; i < TOTAL_SOLDIERS; i++)
	{
		subAdaptiveRallyBuilding[i] = NO_BUILDING;
		ssAdaptiveRallyAnchor[i] = NOWHERE;
	}

	// 1. Scan building floor areas and centroids once per turn
	UINT16 ausGroundTiles[MAX_BUILDINGS];
	INT32 aiSumX[MAX_BUILDINGS];
	INT32 aiSumY[MAX_BUILDINGS];
	INT32 asCenterGridNo[MAX_BUILDINGS];
	UINT8 aubCapacity[MAX_BUILDINGS];
	UINT8 aubHostileInBldg[MAX_BUILDINGS];
	UINT8 aubAssignedCount[MAX_BUILDINGS];

	memset(ausGroundTiles, 0, sizeof(ausGroundTiles));
	memset(aiSumX, 0, sizeof(aiSumX));
	memset(aiSumY, 0, sizeof(aiSumY));
	memset(aubCapacity, 0, sizeof(aubCapacity));
	memset(aubHostileInBldg, 0, sizeof(aubHostileInBldg));
	memset(aubAssignedCount, 0, sizeof(aubAssignedCount));

	for (INT32 b = 0; b < MAX_BUILDINGS; b++)
	{
		asCenterGridNo[b] = NOWHERE;
	}

	for (INT32 cnt = 0; cnt < WORLD_MAX; cnt++)
	{
		UINT8 ubBldg = gubBuildingInfo[cnt];
		if (ubBldg == NO_BUILDING || ubBldg >= MAX_BUILDINGS)
		{
			continue;
		}
		if (InARoom(cnt, NULL))
		{
			ausGroundTiles[ubBldg]++;
			aiSumX[ubBldg] += (cnt % WORLD_COLS);
			aiSumY[ubBldg] += (cnt / WORLD_COLS);
		}
	}

	for (INT32 b = 1; b < MAX_BUILDINGS; b++)
	{
		if (ausGroundTiles[b] > 0)
		{
			INT32 iCenterX = aiSumX[b] / ausGroundTiles[b];
			INT32 iCenterY = aiSumY[b] / ausGroundTiles[b];
			asCenterGridNo[b] = iCenterY * WORLD_COLS + iCenterX;
			INT32 iCap = ausGroundTiles[b] / ADAPTIVE_RALLY_TILES_PER_SOLDIER;
			if (iCap < 1)
			{
				iCap = 1;
			}
			else if (iCap > MAXMERCS)
			{
				iCap = MAXMERCS;
			}
			aubCapacity[b] = (UINT8)iCap;
		}
	}

	// 2. Collect active hostile positions and mark buildings occupied by enemies
	INT32 asHostileSpots[MAXMERCS];
	UINT8 ubHostileCount = 0;
	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		SOLDIERTYPE *pUnit = MercSlots[uiLoop];
		if (IsAdaptiveHostileOpponent(pUnit))
		{
			if (ubHostileCount < MAXMERCS)
			{
				asHostileSpots[ubHostileCount++] = pUnit->sGridNo;
			}
			if (!TileIsOutOfBounds(pUnit->sGridNo))
			{
				UINT8 ubBldg = gubBuildingInfo[pUnit->sGridNo];
				if (ubBldg != NO_BUILDING && ubBldg < MAX_BUILDINGS)
				{
					aubHostileInBldg[ubBldg]++;
				}
			}
		}
	}

	// 3. Collect all active non-STATIONARY human ENEMY_TEAM defenders using Defend Buildings,
	//    separating local garrison defenders from edge-arriving reinforcements (GARRISON_REINFORCEMENTS_AI == 1)
	UINT8 aubLocalMembers[MAXMERCS];
	UINT8 ubLocalCount = 0;
	UINT8 aubReinfMembers[MAXMERCS];
	UINT8 ubReinfCount = 0;
	for (UINT8 iCounter = gTacticalStatus.Team[ENEMY_TEAM].bFirstID; iCounter <= gTacticalStatus.Team[ENEMY_TEAM].bLastID; iCounter++)
	{
		SOLDIERTYPE *pFriend = MercPtrs[iCounter];
		if (pFriend &&
			IsAdaptiveCombatant(pFriend) &&
			pFriend->IsMercBodyType() &&
			pFriend->aiData.bOrders != STATIONARY &&
			GarrisonDefendBuildings(pFriend) &&
			!TileIsOutOfBounds(pFriend->sGridNo))
		{
			if (pFriend->usSoldierFlagMask2 & SOLDIER_REINFORCEMENT)
			{
				if (ubReinfCount < MAXMERCS)
				{
					aubReinfMembers[ubReinfCount++] = pFriend->ubID;
				}
			}
			else if (ubLocalCount < MAXMERCS)
			{
				aubLocalMembers[ubLocalCount++] = pFriend->ubID;
			}
		}
	}

	if (ubLocalCount == 0 && ubReinfCount == 0)
	{
		return;
	}

	// If local defenders remain, cluster them first and attach reinforcements to their rally buildings;
	// if only reinforcements remain, cluster reinforcements directly.
	UINT8 aubMembers[MAXMERCS];
	BOOLEAN afMemberGrouped[MAXMERCS];
	UINT8 ubMemberCount = 0;
	BOOLEAN fAttachReinforcementsToGroups = (ubLocalCount > 0 && ubReinfCount > 0) ? TRUE : FALSE;
	if (ubLocalCount > 0)
	{
		for (UINT8 i = 0; i < ubLocalCount; i++)
		{
			aubMembers[ubMemberCount] = aubLocalMembers[i];
			afMemberGrouped[ubMemberCount] = FALSE;
			ubMemberCount++;
		}
	}
	else
	{
		for (UINT8 i = 0; i < ubReinfCount; i++)
		{
			aubMembers[ubMemberCount] = aubReinfMembers[i];
			afMemberGrouped[ubMemberCount] = FALSE;
			ubMemberCount++;
		}
	}

	UINT8 ubLeaderID = SectorLeader(ENEMY_TEAM);

	UINT8 aubGroupPrimaryBldg[MAXMERCS];
	INT32 asGroupAnchor[MAXMERCS];
	UINT8 ubNumLocalGroups = 0;

	// 4. Form diameter-bounded local groups (radius TACTICAL_RANGE * 2 around seed) and assign buildings per group
	UINT8 ubRemaining = ubMemberCount;
	while (ubRemaining > 0)
	{
		// Pick group seed: active officer first, otherwise unassigned member with most unassigned neighbors within group range
		INT32 iSeedIdx = -1;
		for (UINT8 i = 0; i < ubMemberCount; i++)
		{
			if (!afMemberGrouped[i] && aubMembers[i] == ubLeaderID)
			{
				iSeedIdx = i;
				break;
			}
		}

		if (iSeedIdx == -1)
		{
			INT32 iBestSeedScore = -1;
			for (UINT8 i = 0; i < ubMemberCount; i++)
			{
				if (afMemberGrouped[i])
				{
					continue;
				}
				SOLDIERTYPE *pCand = MercPtrs[aubMembers[i]];
				INT32 iNeighbors = 0;
				for (UINT8 j = 0; j < ubMemberCount; j++)
				{
					if (!afMemberGrouped[j] &&
						PythSpacesAway(pCand->sGridNo, MercPtrs[aubMembers[j]]->sGridNo) <= ADAPTIVE_RALLY_GROUP_RANGE)
					{
						iNeighbors++;
					}
				}
				INT32 iInBldgBonus = (gubBuildingInfo[pCand->sGridNo] != NO_BUILDING) ? 1 : 0;
				INT32 iScore = iNeighbors * 100 + iInBldgBonus * 20 + pCand->stats.bExpLevel;
				if (iScore > iBestSeedScore)
				{
					iBestSeedScore = iScore;
					iSeedIdx = i;
				}
			}
		}

		if (iSeedIdx == -1)
		{
			break;
		}

		SOLDIERTYPE *pSeed = MercPtrs[aubMembers[iSeedIdx]];
		UINT8 aubGroup[MAXMERCS];
		BOOLEAN afGroupAssigned[MAXMERCS];
		UINT8 ubGroupSize = 0;
		UINT8 aubGroupInBldg[MAX_BUILDINGS];
		memset(aubGroupInBldg, 0, sizeof(aubGroupInBldg));

		INT32 iGroupSumX = 0;
		INT32 iGroupSumY = 0;
		INT32 iGroupWeight = 0;
		BOOLEAN fLeaderInGroup = FALSE;

		for (UINT8 i = 0; i < ubMemberCount; i++)
		{
			if (afMemberGrouped[i])
			{
				continue;
			}
			SOLDIERTYPE *pMember = MercPtrs[aubMembers[i]];
			if (PythSpacesAway(pSeed->sGridNo, pMember->sGridNo) <= ADAPTIVE_RALLY_GROUP_RANGE)
			{
				afMemberGrouped[i] = TRUE;
				ubRemaining--;
				aubGroup[ubGroupSize] = pMember->ubID;
				afGroupAssigned[ubGroupSize] = FALSE;
				ubGroupSize++;

				INT32 iWeight = (pMember->ubID == ubLeaderID) ? 2 : 1;
				if (pMember->ubID == ubLeaderID)
				{
					fLeaderInGroup = TRUE;
				}
				iGroupSumX += (pMember->sGridNo % WORLD_COLS) * iWeight;
				iGroupSumY += (pMember->sGridNo / WORLD_COLS) * iWeight;
				iGroupWeight += iWeight;

				UINT8 ubCurBldg = gubBuildingInfo[pMember->sGridNo];
				if (ubCurBldg != NO_BUILDING && ubCurBldg < MAX_BUILDINGS)
				{
					aubGroupInBldg[ubCurBldg]++;
				}
			}
		}

		if (ubGroupSize == 0 || iGroupWeight == 0)
		{
			break;
		}

		INT32 sGroupCenter = (iGroupSumY / iGroupWeight) * WORLD_COLS + (iGroupSumX / iGroupWeight);

		// Pick primary rally building closest to group (with occupancy stability, soft capacity, and hostile safety bias)
		UINT8 ubPrimaryBldg = NO_BUILDING;
		INT32 iBestBldgScore = 999999;
		for (INT32 b = 1; b < MAX_BUILDINGS; b++)
		{
			if (ausGroundTiles[b] < ADAPTIVE_RALLY_MIN_BLDG_TILES ||
				aubHostileInBldg[b] > 0 ||
				aubAssignedCount[b] >= aubCapacity[b] ||
				TileIsOutOfBounds(asCenterGridNo[b]))
			{
				continue;
			}

			if (PythSpacesAway(sGroupCenter, asCenterGridNo[b]) > ADAPTIVE_RALLY_GROUP_RANGE)
			{
				continue;
			}

			INT32 iTotalDist = 0;
			for (UINT8 g = 0; g < ubGroupSize; g++)
			{
				iTotalDist += PythSpacesAway(MercPtrs[aubGroup[g]]->sGridNo, asCenterGridNo[b]);
			}
			INT32 iAvgDist = iTotalDist / ubGroupSize;

			INT32 iScore = iAvgDist;
			// Stability bonus for buildings already occupied by this group
			iScore -= min(15, (INT32)aubGroupInBldg[b] * 5);
			// Prefer a building with enough soft capacity to hold the group
			if ((INT32)(aubCapacity[b] - aubAssignedCount[b]) >= (INT32)ubGroupSize)
			{
				iScore -= 6;
			}
			// Penalize buildings with hostile combatants right outside
			for (UINT8 h = 0; h < ubHostileCount; h++)
			{
				if (PythSpacesAway(asCenterGridNo[b], asHostileSpots[h]) <= 8)
				{
					iScore += 10;
					break;
				}
			}

			if (iScore < iBestBldgScore)
			{
				iBestBldgScore = iScore;
				ubPrimaryBldg = (UINT8)b;
			}
		}

		if (ubPrimaryBldg != NO_BUILDING)
		{
			if (ubNumLocalGroups < MAXMERCS)
			{
				aubGroupPrimaryBldg[ubNumLocalGroups] = ubPrimaryBldg;
				asGroupAnchor[ubNumLocalGroups] = asCenterGridNo[ubPrimaryBldg];
				ubNumLocalGroups++;
			}

			UINT8 ubUnassignedInGroup = ubGroupSize;
			UINT8 ubCurrTargetBldg = ubPrimaryBldg;

			while (ubUnassignedInGroup > 0 && ubCurrTargetBldg != NO_BUILDING)
			{
				// Fill ubCurrTargetBldg up to its soft cap (preferring members already inside, then officer, then closest)
				while (ubUnassignedInGroup > 0 && aubAssignedCount[ubCurrTargetBldg] < aubCapacity[ubCurrTargetBldg])
				{
					INT32 iBestMemberIdx = -1;
					INT32 iBestMemberCost = 999999;
					for (UINT8 g = 0; g < ubGroupSize; g++)
					{
						if (afGroupAssigned[g])
						{
							continue;
						}
						SOLDIERTYPE *pMember = MercPtrs[aubGroup[g]];
						INT32 iCost = PythSpacesAway(pMember->sGridNo, asCenterGridNo[ubCurrTargetBldg]);
						if (gubBuildingInfo[pMember->sGridNo] == ubCurrTargetBldg)
						{
							iCost -= 1000;
						}
						if (pMember->ubID == ubLeaderID && ubCurrTargetBldg == ubPrimaryBldg)
						{
							iCost -= 500;
						}
						if (iCost < iBestMemberCost)
						{
							iBestMemberCost = iCost;
							iBestMemberIdx = g;
						}
					}

					if (iBestMemberIdx == -1)
					{
						break;
					}

					UINT8 ubAssignedID = aubGroup[iBestMemberIdx];
					afGroupAssigned[iBestMemberIdx] = TRUE;
					ubUnassignedInGroup--;
					aubAssignedCount[ubCurrTargetBldg]++;
					subAdaptiveRallyBuilding[ubAssignedID] = ubCurrTargetBldg;
					ssAdaptiveRallyAnchor[ubAssignedID] = asCenterGridNo[ubCurrTargetBldg];
				}

				if (ubUnassignedInGroup == 0)
				{
					break;
				}

				// Soft-cap spillover: pick the closest neighboring building to ubPrimaryBldg with free soft capacity
				UINT8 ubNextBldg = NO_BUILDING;
				INT32 iBestNeighborScore = 999999;
				for (INT32 b = 1; b < MAX_BUILDINGS; b++)
				{
					if (ausGroundTiles[b] < ADAPTIVE_RALLY_MIN_BLDG_TILES ||
						aubHostileInBldg[b] > 0 ||
						aubAssignedCount[b] >= aubCapacity[b] ||
						TileIsOutOfBounds(asCenterGridNo[b]))
					{
						continue;
					}

					INT32 iDistToPrimary = PythSpacesAway(asCenterGridNo[ubPrimaryBldg], asCenterGridNo[b]);
					if (iDistToPrimary > ADAPTIVE_RALLY_GROUP_RANGE)
					{
						continue;
					}

					INT32 iScore = iDistToPrimary - min(15, (INT32)aubGroupInBldg[b] * 5);
					if (iScore < iBestNeighborScore)
					{
						iBestNeighborScore = iScore;
						ubNextBldg = (UINT8)b;
					}
				}

				ubCurrTargetBldg = ubNextBldg;
			}

			// If all nearby buildings reached soft cap, still assign remaining group members to ubPrimaryBldg
			if (ubUnassignedInGroup > 0)
			{
				for (UINT8 g = 0; g < ubGroupSize; g++)
				{
					if (!afGroupAssigned[g])
					{
						UINT8 ubAssignedID = aubGroup[g];
						aubAssignedCount[ubPrimaryBldg]++;
						subAdaptiveRallyBuilding[ubAssignedID] = ubPrimaryBldg;
						ssAdaptiveRallyAnchor[ubAssignedID] = asCenterGridNo[ubPrimaryBldg];
					}
				}
			}
		}
		else
		{
			// Fallback when no usable building exists near this group: gather around the squadleader (or group seed)
			INT32 sFallbackAnchor = pSeed->sGridNo;
			if (ubLeaderID != NOBODY &&
				MercPtrs[ubLeaderID] &&
				!TileIsOutOfBounds(MercPtrs[ubLeaderID]->sGridNo) &&
				(fLeaderInGroup || PythSpacesAway(sGroupCenter, MercPtrs[ubLeaderID]->sGridNo) <= ADAPTIVE_RALLY_GROUP_RANGE))
			{
				sFallbackAnchor = MercPtrs[ubLeaderID]->sGridNo;
			}

			if (ubNumLocalGroups < MAXMERCS)
			{
				aubGroupPrimaryBldg[ubNumLocalGroups] = NO_BUILDING;
				asGroupAnchor[ubNumLocalGroups] = sFallbackAnchor;
				ubNumLocalGroups++;
			}

			for (UINT8 g = 0; g < ubGroupSize; g++)
			{
				UINT8 ubAssignedID = aubGroup[g];
				subAdaptiveRallyBuilding[ubAssignedID] = NO_BUILDING;
				ssAdaptiveRallyAnchor[ubAssignedID] = sFallbackAnchor;
			}
		}
	}

	// 5. Attach mode-1 edge reinforcements to the nearest local garrison group's rally building (or fallback anchor)
	//    so reinforcements march inward to bolster garrison defenders instead of camping at the map edge.
	if (fAttachReinforcementsToGroups && ubNumLocalGroups > 0)
	{
		for (UINT8 r = 0; r < ubReinfCount; r++)
		{
			UINT8 ubReinfID = aubReinfMembers[r];
			SOLDIERTYPE *pReinf = MercPtrs[ubReinfID];
			if (!pReinf || TileIsOutOfBounds(pReinf->sGridNo))
			{
				continue;
			}

			INT32 iBestGroupIdx = -1;
			INT32 iBestGroupDist = 999999;
			for (UINT8 g = 0; g < ubNumLocalGroups; g++)
			{
				if (TileIsOutOfBounds(asGroupAnchor[g]))
				{
					continue;
				}
				INT32 iDist = PythSpacesAway(pReinf->sGridNo, asGroupAnchor[g]);
				if (iDist < iBestGroupDist)
				{
					iBestGroupDist = iDist;
					iBestGroupIdx = g;
				}
			}

			if (iBestGroupIdx == -1)
			{
				continue;
			}

			UINT8 ubPrimaryBldg = aubGroupPrimaryBldg[iBestGroupIdx];
			if (ubPrimaryBldg != NO_BUILDING)
			{
				UINT8 ubTargetBldg = ubPrimaryBldg;
				if (aubAssignedCount[ubPrimaryBldg] >= aubCapacity[ubPrimaryBldg])
				{
					UINT8 ubSpillBldg = NO_BUILDING;
					INT32 iBestSpillDist = 999999;
					for (INT32 b = 1; b < MAX_BUILDINGS; b++)
					{
						if (ausGroundTiles[b] < ADAPTIVE_RALLY_MIN_BLDG_TILES ||
							aubHostileInBldg[b] > 0 ||
							aubAssignedCount[b] >= aubCapacity[b] ||
							TileIsOutOfBounds(asCenterGridNo[b]))
						{
							continue;
						}
						INT32 iDistToPrimary = PythSpacesAway(asCenterGridNo[ubPrimaryBldg], asCenterGridNo[b]);
						if (iDistToPrimary <= ADAPTIVE_RALLY_GROUP_RANGE && iDistToPrimary < iBestSpillDist)
						{
							iBestSpillDist = iDistToPrimary;
							ubSpillBldg = (UINT8)b;
						}
					}
					if (ubSpillBldg != NO_BUILDING)
					{
						ubTargetBldg = ubSpillBldg;
					}
				}

				aubAssignedCount[ubTargetBldg]++;
				subAdaptiveRallyBuilding[ubReinfID] = ubTargetBldg;
				ssAdaptiveRallyAnchor[ubReinfID] = asCenterGridNo[ubTargetBldg];
			}
			else
			{
				subAdaptiveRallyBuilding[ubReinfID] = NO_BUILDING;
				ssAdaptiveRallyAnchor[ubReinfID] = asGroupAnchor[iBestGroupIdx];
			}
		}
	}
}

// sevenfm_AI: resolve target building or ally anchor for static Defend Buildings (mode 3) reinforcements
static BOOLEAN GetStaticReinforcementBuildingTarget(SOLDIERTYPE *pSoldier, UINT8 *pubRallyBuildingID, INT32 *psRallyAnchorGridNo)
{
	if (!pSoldier || TileIsOutOfBounds(pSoldier->sGridNo))
	{
		return FALSE;
	}

	UINT16 ausGroundTiles[MAX_BUILDINGS];
	INT32 aiSumX[MAX_BUILDINGS];
	INT32 aiSumY[MAX_BUILDINGS];
	INT32 asCenterGridNo[MAX_BUILDINGS];
	UINT8 aubCapacity[MAX_BUILDINGS];
	UINT8 aubHostileInBldg[MAX_BUILDINGS];
	UINT8 aubFriendInBldg[MAX_BUILDINGS];

	memset(ausGroundTiles, 0, sizeof(ausGroundTiles));
	memset(aiSumX, 0, sizeof(aiSumX));
	memset(aiSumY, 0, sizeof(aiSumY));
	memset(aubCapacity, 0, sizeof(aubCapacity));
	memset(aubHostileInBldg, 0, sizeof(aubHostileInBldg));
	memset(aubFriendInBldg, 0, sizeof(aubFriendInBldg));

	for (INT32 b = 0; b < MAX_BUILDINGS; b++)
	{
		asCenterGridNo[b] = NOWHERE;
	}

	for (INT32 cnt = 0; cnt < WORLD_MAX; cnt++)
	{
		UINT8 ubBldg = gubBuildingInfo[cnt];
		if (ubBldg == NO_BUILDING || ubBldg >= MAX_BUILDINGS)
		{
			continue;
		}
		if (InARoom(cnt, NULL))
		{
			ausGroundTiles[ubBldg]++;
			aiSumX[ubBldg] += (cnt % WORLD_COLS);
			aiSumY[ubBldg] += (cnt / WORLD_COLS);
		}
	}

	for (INT32 b = 1; b < MAX_BUILDINGS; b++)
	{
		if (ausGroundTiles[b] > 0)
		{
			asCenterGridNo[b] = (aiSumY[b] / ausGroundTiles[b]) * WORLD_COLS + (aiSumX[b] / ausGroundTiles[b]);
			INT32 iCap = ausGroundTiles[b] / ADAPTIVE_RALLY_TILES_PER_SOLDIER;
			if (iCap < 1)
			{
				iCap = 1;
			}
			else if (iCap > MAXMERCS)
			{
				iCap = MAXMERCS;
			}
			aubCapacity[b] = (UINT8)iCap;
		}
	}

	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		SOLDIERTYPE *pUnit = MercSlots[uiLoop];
		if (IsAdaptiveHostileOpponent(pUnit) && !TileIsOutOfBounds(pUnit->sGridNo))
		{
			UINT8 ubBldg = gubBuildingInfo[pUnit->sGridNo];
			if (ubBldg != NO_BUILDING && ubBldg < MAX_BUILDINGS)
			{
				aubHostileInBldg[ubBldg]++;
			}
		}
	}

	INT32 sClosestLocalAlly = NOWHERE;
	INT32 iClosestLocalDist = 999999;
	INT32 sClosestAnyAlly = NOWHERE;
	INT32 iClosestAnyDist = 999999;

	for (UINT8 iCounter = gTacticalStatus.Team[ENEMY_TEAM].bFirstID; iCounter <= gTacticalStatus.Team[ENEMY_TEAM].bLastID; iCounter++)
	{
		SOLDIERTYPE *pFriend = MercPtrs[iCounter];
		if (!pFriend ||
			pFriend == pSoldier ||
			!IsAdaptiveCombatant(pFriend) ||
			!pFriend->IsMercBodyType() ||
			TileIsOutOfBounds(pFriend->sGridNo))
		{
			continue;
		}

		UINT8 ubBldg = gubBuildingInfo[pFriend->sGridNo];
		if (ubBldg != NO_BUILDING && ubBldg < MAX_BUILDINGS &&
			(pFriend->pathing.bLevel > 0 || InARoom(pFriend->sGridNo, NULL)))
		{
			aubFriendInBldg[ubBldg]++;
		}

		INT32 iDist = PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo);
		if (!(pFriend->usSoldierFlagMask2 & SOLDIER_REINFORCEMENT) && iDist < iClosestLocalDist)
		{
			iClosestLocalDist = iDist;
			sClosestLocalAlly = pFriend->sGridNo;
		}
		if (iDist < iClosestAnyDist)
		{
			iClosestAnyDist = iDist;
			sClosestAnyAlly = pFriend->sGridNo;
		}
	}

	// If already inside/on a safe friendly-occupied building, let standard Case 1 defend it
	UINT8 ubCurBldg = gubBuildingInfo[pSoldier->sGridNo];
	if (ubCurBldg != NO_BUILDING && ubCurBldg < MAX_BUILDINGS &&
		(pSoldier->pathing.bLevel > 0 || InARoom(pSoldier->sGridNo, NULL)) &&
		aubFriendInBldg[ubCurBldg] > 0 &&
		aubHostileInBldg[ubCurBldg] == 0)
	{
		return FALSE;
	}

	// Prefer the closest safe friendly-occupied building with free soft capacity, then any safe friendly-occupied building
	UINT8 ubBestFreeBldg = NO_BUILDING;
	INT32 iBestFreeDist = 999999;
	UINT8 ubBestAnyBldg = NO_BUILDING;
	INT32 iBestAnyDist = 999999;

	for (INT32 b = 1; b < MAX_BUILDINGS; b++)
	{
		if (ausGroundTiles[b] < ADAPTIVE_RALLY_MIN_BLDG_TILES ||
			aubFriendInBldg[b] == 0 ||
			aubHostileInBldg[b] > 0 ||
			TileIsOutOfBounds(asCenterGridNo[b]))
		{
			continue;
		}

		INT32 iDist = PythSpacesAway(pSoldier->sGridNo, asCenterGridNo[b]);
		if (aubFriendInBldg[b] < aubCapacity[b] && iDist < iBestFreeDist)
		{
			iBestFreeDist = iDist;
			ubBestFreeBldg = (UINT8)b;
		}
		if (iDist < iBestAnyDist)
		{
			iBestAnyDist = iDist;
			ubBestAnyBldg = (UINT8)b;
		}
	}

	UINT8 ubTargetBldg = (ubBestFreeBldg != NO_BUILDING) ? ubBestFreeBldg : ubBestAnyBldg;
	if (ubTargetBldg != NO_BUILDING)
	{
		if (pubRallyBuildingID)
		{
			*pubRallyBuildingID = ubTargetBldg;
		}
		if (psRallyAnchorGridNo)
		{
			*psRallyAnchorGridNo = asCenterGridNo[ubTargetBldg];
		}
		return TRUE;
	}

	// No friendly-occupied safe building yet -> rally toward the squadleader or closest defender
	INT32 sAnchor = NOWHERE;
	UINT8 ubLeaderID = SectorLeader(ENEMY_TEAM);
	if (ubLeaderID != NOBODY &&
		ubLeaderID != pSoldier->ubID &&
		MercPtrs[ubLeaderID] &&
		!TileIsOutOfBounds(MercPtrs[ubLeaderID]->sGridNo))
	{
		sAnchor = MercPtrs[ubLeaderID]->sGridNo;
	}
	else if (!TileIsOutOfBounds(sClosestLocalAlly))
	{
		sAnchor = sClosestLocalAlly;
	}
	else if (!TileIsOutOfBounds(sClosestAnyAlly))
	{
		sAnchor = sClosestAnyAlly;
	}

	if (!TileIsOutOfBounds(sAnchor))
	{
		if (pubRallyBuildingID)
		{
			*pubRallyBuildingID = NO_BUILDING;
		}
		if (psRallyAnchorGridNo)
		{
			*psRallyAnchorGridNo = sAnchor;
		}
		return TRUE;
	}

	return FALSE;
}

BOOLEAN GetGarrisonBuildingRallyTarget(SOLDIERTYPE *pSoldier, UINT8 *pubRallyBuildingID, INT32 *psRallyAnchorGridNo)
{
	if (pubRallyBuildingID)
	{
		*pubRallyBuildingID = NO_BUILDING;
	}
	if (psRallyAnchorGridNo)
	{
		*psRallyAnchorGridNo = NOWHERE;
	}

	if (!pSoldier ||
		pSoldier->bTeam != ENEMY_TEAM ||
		pSoldier->RushAttackActive() ||
		!IsEnemyDefendingSurfaceSector() ||
		!GarrisonDefendBuildings(pSoldier))
	{
		return FALSE;
	}

	if (GetConfiguredSectorGarrisonAI() == GARRISON_AI_ADAPTIVE)
	{
		EnsureAdaptiveRallyCache();

		if (pubRallyBuildingID)
		{
			*pubRallyBuildingID = subAdaptiveRallyBuilding[pSoldier->ubID];
		}
		if (psRallyAnchorGridNo)
		{
			*psRallyAnchorGridNo = ssAdaptiveRallyAnchor[pSoldier->ubID];
		}
		return TRUE;
	}

	if ((pSoldier->usSoldierFlagMask2 & SOLDIER_REINFORCEMENT) &&
		gGameExternalOptions.ubGarrisonReinforcementsAI == 1)
	{
		return GetStaticReinforcementBuildingTarget(pSoldier, pubRallyBuildingID, psRallyAnchorGridNo);
	}

	return FALSE;
}

void UpdateAdaptiveGarrisonAI(void)
{
	ResetAdaptiveRallyCache();

	if (!IsEnemyDefendingSurfaceSector() ||
		GetConfiguredSectorGarrisonAI() != GARRISON_AI_ADAPTIVE)
	{
		return;
	}

	if (gGameExternalOptions.fAdaptiveSectorAIRequiresOfficer &&
		SectorLeader(ENEMY_TEAM) == NOBODY)
	{
		return;
	}

	if (gTacticalStatus.Team[ENEMY_TEAM].bAwareOfOpposition < 5)
	{
		return;
	}

	BOOLEAN fThreatsCalculated = FALSE;
	INT32 iFriendThreat = 0;
	INT32 iEnemyThreat = 0;
	INT32 iPotentialMilitiaReinfThreat = 0;

	if (Chance(10))
	{
		CalcAdaptiveTeamThreats(&iFriendThreat, &iEnemyThreat);
		// sevenfm_AI: gate Aggressive mode against eligible adjacent militia reinforcements to prevent small-squad baiting
		iPotentialMilitiaReinfThreat = CalcAdaptivePotentialMilitiaReinforcementThreat();
		fThreatsCalculated = TRUE;

		if (iEnemyThreat > 0)
		{
			INT32 iEnemyThreatWithReinf = iEnemyThreat + iPotentialMilitiaReinfThreat;
			FLOAT fRatio = (FLOAT)iFriendThreat / (FLOAT)iEnemyThreat;
			FLOAT fRatioWithReinf = (FLOAT)iFriendThreat / (FLOAT)iEnemyThreatWithReinf;
			UINT8 ubPrevState = gTacticalStatus.ubAdaptiveGarrisonAI;
			UINT8 ubNewState;

			if (fRatioWithReinf >= gGameExternalOptions.fAggressiveSectorAIRatio)
			{
				ubNewState = ADAPTIVE_GARRISON_AI_AGGRESSIVE;
			}
			else if (fRatio >= gGameExternalOptions.fDefensiveSectorAIRatio)
			{
				ubNewState = ADAPTIVE_GARRISON_AI_STANDARD;
			}
			else if (fRatio >= gGameExternalOptions.fBuildingSectorAIRatio)
			{
				ubNewState = ADAPTIVE_GARRISON_AI_DEFENSIVE;
			}
			else
			{
				ubNewState = ADAPTIVE_GARRISON_AI_DEFEND_BUILDINGS;
			}

			UINT8 ubRetreatCount = 0;
			UINT8 ubUnstationedCount = 0;
			if (ubNewState == ADAPTIVE_GARRISON_AI_DEFEND_BUILDINGS &&
				ubPrevState != ADAPTIVE_GARRISON_AI_DEFEND_BUILDINGS)
			{
				for (UINT8 iCounter = gTacticalStatus.Team[ENEMY_TEAM].bFirstID; iCounter <= gTacticalStatus.Team[ENEMY_TEAM].bLastID; iCounter++)
				{
					SOLDIERTYPE *pFriend = MercPtrs[iCounter];
					if (!pFriend ||
						!pFriend->bActive ||
						!pFriend->bInSector ||
						pFriend->stats.bLife < OKLIFE ||
						!pFriend->IsMercBodyType() ||
						pFriend->IsUnconscious() ||
						pFriend->IsPOW())
					{
						continue;
					}

					// sevenfm_AI: skip outdoor building-retreat for reinforcements whose mode is Standard (0) or Aggressive (2)
					if ((pFriend->usSoldierFlagMask2 & SOLDIER_REINFORCEMENT) &&
						gGameExternalOptions.ubGarrisonReinforcementsAI != 1)
					{
						continue;
					}

					// Promote generic STATIONARY campers to FARPATROL so they can rally with the rest of the garrison
					if (pFriend->aiData.bOrders == STATIONARY && pFriend->ubProfile == NO_PROFILE)
					{
						pFriend->aiData.bOrders = FARPATROL;
						ubUnstationedCount++;
					}

					if (!pFriend->IsCowering() &&
						!pFriend->bCollapsed &&
						!pFriend->bBreathCollapsed &&
						pFriend->aiData.bOrders != STATIONARY &&
						!InARoom(pFriend->sGridNo, NULL) &&
						gubBuildingInfo[pFriend->sGridNo] == NO_BUILDING)
					{
						pFriend->RetreatStart(RETREAT_DURATION);
						ubRetreatCount++;
					}
				}
			}

			gTacticalStatus.ubAdaptiveGarrisonAI = ubNewState;
			DebugAI(String("AdaptiveGarrisonAI: threat %d vs %d (+reinf %d, ratio %.2f / %.2f), state %d -> %d (retreat %d, unstationed %d)",
				iFriendThreat, iEnemyThreat, iPotentialMilitiaReinfThreat, fRatio, fRatioWithReinf, ubPrevState, ubNewState, ubRetreatCount, ubUnstationedCount));
		}
	}

	if (gTacticalStatus.ubAdaptiveGarrisonAI == ADAPTIVE_GARRISON_AI_AGGRESSIVE &&
		CountRushAttackTeam(ENEMY_TEAM) == 0 &&
		Chance(5))
	{
		if (!fThreatsCalculated)
		{
			CalcAdaptiveTeamThreats(&iFriendThreat, &iEnemyThreat);
			iPotentialMilitiaReinfThreat = CalcAdaptivePotentialMilitiaReinforcementThreat();
		}

		INT32 iEnemyThreatWithReinf = iEnemyThreat + iPotentialMilitiaReinfThreat;
		if (iEnemyThreat > 0 &&
			(FLOAT)iFriendThreat >= (FLOAT)iEnemyThreatWithReinf * gGameExternalOptions.fAggressiveSectorAIRatio)
		{
			SOLDIERTYPE *apRushers[MAXMERCS];
			UINT8 ubRusherCount = 0;
			INT32 iRushThreat = 0;

			for (UINT8 iCounter = gTacticalStatus.Team[ENEMY_TEAM].bFirstID; iCounter <= gTacticalStatus.Team[ENEMY_TEAM].bLastID; iCounter++)
			{
				SOLDIERTYPE *pFriend = MercPtrs[iCounter];
				if (pFriend &&
					pFriend->bActive &&
					pFriend->bInSector &&
					pFriend->stats.bLife >= OKLIFE &&
					pFriend->pathing.bLevel == 0 &&
					CanRushAttack(pFriend) &&
					IsEngagedForAdaptiveRush(pFriend))
				{
					if (ubRusherCount < MAXMERCS)
					{
						apRushers[ubRusherCount++] = pFriend;
					}
					iRushThreat += CalcAdaptiveSoldierThreat(pFriend);
				}
			}

			if (ubRusherCount > 0 && iRushThreat >= iEnemyThreatWithReinf * 2)
			{
				for (UINT8 ubIdx = 0; ubIdx < ubRusherCount; ubIdx++)
				{
					apRushers[ubIdx]->RushAttackStart();
				}

				DebugAI(String("AdaptiveGarrisonAI: global rush started for %d soldiers (rush threat %d vs enemy %d +reinf %d, total %d)",
					ubRusherCount, iRushThreat, iEnemyThreat, iPotentialMilitiaReinfThreat, iFriendThreat));
			}
		}
	}
}

BOOLEAN GarrisonDefense(SOLDIERTYPE *pSoldier)
{
	if (!pSoldier || pSoldier->bTeam != ENEMY_TEAM || !IsEnemyDefendingSurfaceSector())
	{
		return FALSE;
	}

	UINT8 ubGarrisonAI = GetEffectiveSoldierGarrisonAI(pSoldier);

	if (ubGarrisonAI == GARRISON_AI_DEFENSIVE)
	{
		return TRUE;
	}

	if (ubGarrisonAI == GARRISON_AI_DEFEND_BUILDINGS)
	{
		return pSoldier->RushAttackActive() ? FALSE : TRUE;
	}

	return FALSE;
}

BOOLEAN GarrisonAggressive(SOLDIERTYPE *pSoldier)
{
	if (!pSoldier || pSoldier->bTeam != ENEMY_TEAM || !IsEnemyDefendingSurfaceSector())
	{
		return FALSE;
	}

	return (GetEffectiveSoldierGarrisonAI(pSoldier) == GARRISON_AI_AGGRESSIVE) ? TRUE : FALSE;
}

BOOLEAN GarrisonDefendBuildings(SOLDIERTYPE *pSoldier)
{
	if (!pSoldier || pSoldier->bTeam != ENEMY_TEAM || !IsEnemyDefendingSurfaceSector())
	{
		return FALSE;
	}

	return (GetEffectiveSoldierGarrisonAI(pSoldier) == GARRISON_AI_DEFEND_BUILDINGS) ? TRUE : FALSE;
}
// sevenfm_AI: end

// count neutral civilians
UINT8 CountNearbyNeutrals( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sDistance )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// safety check
	if( !pSoldier )
		return 0;

	for ( UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pFriend = MercSlots[ uiLoop ];

		if( pFriend &&
			pFriend != pSoldier && 
			pFriend->bActive && 
			pFriend->stats.bLife >= OKLIFE &&
			CONSIDERED_NEUTRAL(pSoldier, pFriend) &&
			PythSpacesAway( sGridNo, pFriend->sGridNo ) <= sDistance )
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

UINT8 CountNearbyFriendsOnRoof( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sDistance )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// safety check
	if( !pSoldier )
		return 0;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];
		// Make sure that character is alive, not too shocked, and conscious, and of higher experience level
		// than the character being suppressed.
		if( pFriend &&
			pFriend != pSoldier && 
			pFriend->bActive && 
			pFriend->stats.bLife >= OKLIFE &&
			PythSpacesAway( sGridNo, pFriend->sGridNo ) <= sDistance &&
			pFriend->pathing.bLevel > 0)
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

// sevenfm: new AI morale calculation
INT8 CalcMorale(SOLDIERTYPE *pSoldier)
{
	UINT32	uiLoop, uiLoop2;
	INT32	iOurTotalThreat = 0, iTheirTotalThreat = 0;
	INT16	sOppThreatValue, sFrndThreatValue, sMorale;
	INT32	iPercent;
	INT8	bMostRecentOpplistValue;
	INT8	bMoraleCategory;
	UINT8	*pSeenOpp; //,*friendOlPtr;
	INT8	*pbPersOL, *pbPublOL;
	SOLDIERTYPE *pOpponent,*pFriend;
	BOOLEAN fWeAttack = WeAttack(pSoldier->bTeam);
	BOOLEAN fGarrisonDefense = GarrisonDefense(pSoldier);

	// zombies always have high morale
	if (pSoldier->IsZombie())
	{
		return MORALE_FEARLESS;
	}	

	// run away when in fire
	if (gpWorldLevelData[pSoldier->sGridNo].usExtFlags[pSoldier->pathing.bLevel] & (MAPELEMENT_EXT_BURNABLEGAS) || pSoldier->flags.fHitByGasFlags & HIT_BY_BURNABLEGAS)
	{
		return MORALE_HOPELESS;
	}

	// sevenfm: retreat, also when blinded
	if (pSoldier->RetreatActive() || pSoldier->bBlindedCounter > 0)
	{
		return MORALE_WORRIED;
	}

	// if army guy has NO weapons left then panic!
	if ( pSoldier->bTeam == ENEMY_TEAM || !pSoldier->aiData.bNeutral )
	{
		if ( !AICheckHasGun(pSoldier) )
		{
			// sevenfm: instead of leaving sector, try to attack with hands/knife
			return( MORALE_FEARLESS );
			//return( MORALE_HOPELESS );
		}
	}

	// sevenfm: neutrals always have low AI morale even if they have weapons (so they run from enemy)
	if( pSoldier->aiData.bNeutral )
	{
		return( MORALE_WORRIED );
	}

	// hang pointers to my personal opplist, my team's public opplist, and my
	// list of previously seen opponents
	pSeenOpp	= (UINT8 *) &(gbSeenOpponents[pSoldier->ubID][0]);

	// loop through every one of my possible opponents
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if( !pOpponent )
			continue;			// next merc

		if( !ValidOpponent(pSoldier, pOpponent) )
			continue;

		pbPersOL = pSoldier->aiData.bOppList + pOpponent->ubID;
		pbPublOL = gbPublicOpplist[pSoldier->bTeam] + pOpponent->ubID;
		pSeenOpp = (UINT8 *)gbSeenOpponents[pSoldier->ubID] + pOpponent->ubID;

		// if this opponent is unknown to me personally AND unknown to my team, too
		if ((*pbPersOL == NOT_HEARD_OR_SEEN) && (*pbPublOL == NOT_HEARD_OR_SEEN))
		{
			// if I have never seen him before anywhere in this sector, either
			if ((*pSeenOpp) == NEVER_SEEN)
				continue;		// next merc

			// have seen him in the past, so he remains something of a threat
			bMostRecentOpplistValue = 0;		// uses the free slot for 0 opplist
		}
		else		 // decide which opplist is more current
		{
			// if personal knowledge is more up to date or at least equal
			if ((gubKnowledgeValue[*pbPublOL - OLDEST_HEARD_VALUE][*pbPersOL - OLDEST_HEARD_VALUE] > 0) || (*pbPersOL == *pbPublOL))
				bMostRecentOpplistValue = *pbPersOL;		// use personal
			else
				bMostRecentOpplistValue = *pbPublOL;		// use public
		}

		iPercent = ThreatPercent[bMostRecentOpplistValue - OLDEST_HEARD_VALUE];

		sOppThreatValue = (iPercent * CalcManThreatValue(pOpponent,pSoldier->sGridNo,FALSE,pSoldier)) / 100;

		//sprintf(tempstr,"Known opponent %s, opplist status %d, percent %d, threat = %d",
		//			ExtMen[pOpponent->ubID].name,ubMostRecentOpplistValue,ubPercent,sOppThreatValue);
		//PopMessage(tempstr);

		// ADD this to their running total threatValue (decreases my MORALE)
		iTheirTotalThreat += sOppThreatValue;
		//NumMessage("Their TOTAL threat now = ",sTheirTotalThreat);

		// NOW THE FUN PART: SINCE THIS OPPONENT IS KNOWN TO ME IN SOME WAY,
		// ANY FRIENDS OF MINE THAT KNOW ABOUT HIM BOOST MY MORALE.	SO, LET'S GO
		// THROUGH THEIR PERSONAL OPPLISTS AND CHECK WHICH OF MY FRIENDS KNOW
		// SOMETHING ABOUT HIM AND WHAT THEIR THREAT VALUE TO HIM IS.

		for (uiLoop2 = 0; uiLoop2 < guiNumMercSlots; uiLoop2++)
		{
			pFriend = MercSlots[ uiLoop2 ];

			// if this merc is inactive, at base, on assignment, dead, unconscious
			if (!pFriend || (pFriend->stats.bLife < OKLIFE))
				continue;		// next merc

			// if this merc is not on my side, then he's NOT one of my friends

			// WE CAN'T AFFORD TO CONSIDER THE ENEMY OF MY ENEMY MY FRIEND, HERE!
			// ONLY IF WE ARE ACTUALLY OFFICIALLY CO-OPERATING TOGETHER (SAME SIDE)
			if ( pFriend->aiData.bNeutral && !( pSoldier->ubCivilianGroup != NON_CIV_GROUP && pSoldier->ubCivilianGroup == pFriend->ubCivilianGroup ) )
			{
				continue;		// next merc
			}

			if ( pSoldier->bSide != pFriend->bSide )
				continue;		// next merc

			// THIS TEST IS INVALID IF A COMPUTER-TEAM IS PLAYING CO-OPERATIVELY
			// WITH A NON-COMPUTER TEAM SINCE THE OPPLISTS INVOLVED ARE NOT
			// UP-TO-DATE.	THIS SITUATION IS CURRENTLY NOT POSSIBLE IN HTH/DG.

			// ALSO NOTE THAT WE COUNT US AS OUR (BEST) FRIEND FOR THESE CALCULATIONS

			// subtract HEARD_2_TURNS_AGO (which is negative) to make values start at 0 and
			// be positive otherwise
			iPercent = ThreatPercent[pFriend->aiData.bOppList[pOpponent->ubID] - OLDEST_HEARD_VALUE];

			// reduce the percentage value based on how far away they are from the enemy, if they only hear him
			if ( pFriend->aiData.bOppList[ pOpponent->ubID ] <= HEARD_LAST_TURN )
			{
				iPercent -= PythSpacesAway( pSoldier->sGridNo, pFriend->sGridNo ) * 2;
				if ( iPercent <= 0 )
				{
					//ignore!
					continue;
				}
			}

			sFrndThreatValue = (iPercent * CalcManThreatValue(pFriend,pOpponent->sGridNo,FALSE,pSoldier)) / 100;

			//sprintf(tempstr,"Known by friend %s, opplist status %d, percent %d, threat = %d",
			//		 ExtMen[pFriend->ubID].name,pFriend->aiData.bOppList[pOpponent->ubID],ubPercent,sFrndThreatValue);
			//PopMessage(tempstr);

			// ADD this to our running total threatValue (increases my MORALE)
			// We multiply by sOppThreatValue to PRO-RATE this based on opponent's
			// threat value to ME personally.	Divide later by sum of them all.
			iOurTotalThreat += sOppThreatValue * sFrndThreatValue;
		}

		// this could get slow if I have a lot of friends...
		//KeepInterfaceGoing();
	}


	// if they are no threat whatsoever
	if (!iTheirTotalThreat)
		sMorale = 500;		// our morale is just incredible
	else
	{
		// now divide sOutTotalThreat by sTheirTotalThreat to get the REAL value
		iOurTotalThreat /= iTheirTotalThreat;

		// calculate the morale (100 is even, < 100 is us losing, > 100 is good)
		sMorale = (INT16) ((100 * iOurTotalThreat) / iTheirTotalThreat);
	}

	if (sMorale <= 25)				// odds 1:4 or worse
		bMoraleCategory = MORALE_HOPELESS;
	else if (sMorale <= 50)		 // odds between 1:4 and 1:2
		bMoraleCategory = MORALE_WORRIED;
	else if (sMorale <= 150)		// odds between 1:2 and 3:2
		bMoraleCategory = MORALE_NORMAL;
	else if (sMorale <= 300)		// odds between 3:2 and 3:1
		bMoraleCategory = MORALE_CONFIDENT;
	else							// odds better than 3:1
		bMoraleCategory = MORALE_FEARLESS;

	// make idiot administrators more aggressive
	// sevenfm: also make civilians more aggressive
	if (pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral)
	{
		bMoraleCategory += 2;
	}

	// SEEKENEMY soldiers are more aggressive
	if (pSoldier->aiData.bOrders == SEEKENEMY && !fGarrisonDefense)
	{
		bMoraleCategory++;
	}

	// if have good health
	if (pSoldier->stats.bLife > 75 && !fGarrisonDefense)
	{
		bMoraleCategory++;
	}
	// bad health
	else if (pSoldier->stats.bLife < 40)
	{
		bMoraleCategory--;
	}

	// good breath
	if (pSoldier->bBreath > 75 && !fGarrisonDefense)
	{
		bMoraleCategory++;
	}
	// bad breath
	else if (pSoldier->bBreath < 30)
	{
		bMoraleCategory--;
	}

	// if not under fire - attack
	if (!pSoldier->aiData.bUnderFire && !fGarrisonDefense)
	{
		bMoraleCategory++;
	}

	UINT8 ubClosestOpponentID;
	INT32 sClosestThreat = ClosestKnownOpponent(pSoldier, NULL, NULL, &ubClosestOpponentID);
	INT32 sClosestSeenThreat = ClosestSeenLastTurnOpponent(pSoldier, NULL, NULL);

	if (CountFriendsFlankSameSpot(pSoldier) > 0 &&
		SafeSpot(pSoldier, pSoldier->sGridNo) &&
		!TileIsOutOfBounds(sClosestThreat) &&
		PythSpacesAway(pSoldier->sGridNo, sClosestThreat) <= AIGunRange(pSoldier) &&
		!pSoldier->RushAttackAdvance() &&
		AggressiveAI(pSoldier))
	{
		bMoraleCategory--;
	}
	
	// if last attack of this soldier hit enemy - increase morale
	// bonus if last target is unconscious or suppressed
	if (pSoldier->LastAttackHit() || pSoldier->LastTargetCollapsed() || pSoldier->LastTargetSuppressed() || CountFriendsLastAttackHit(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE) > 0)
	{
		bMoraleCategory++;
	}

	// bonus if out of weapon range
	if( AICheckHasGun(pSoldier) &&
		!fGarrisonDefense &&
		!TileIsOutOfBounds(sClosestThreat) &&
		PythSpacesAway(pSoldier->sGridNo, sClosestThreat) > AIGunRange(pSoldier) &&
		(GuySawEnemy(pSoldier, SEEN_LAST_TURN) || pSoldier->aiData.bUnderFire))
	{
		bMoraleCategory++;
	}

	// bonus if soldier is under adrenaline
	if (pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE])
	{
		bMoraleCategory ++;
	}
	/*else if (pSoldier->drugs.bDrugSideEffect[DRUG_TYPE_ADRENALINE])
	{
		bMoraleCategory --;
	}*/

	// rush attack
	if (pSoldier->RushAttackAdvance())
	{
		bMoraleCategory += 2;
	}	

	// find effective morale
	INT8 bMorale = pSoldier->aiData.bMorale;
	//if (pSoldier->aiData.bOrders == SEEKENEMY)
		//bMorale += 20;
	UINT8 ubSquadLeaders = min(2, GetSquadleadersCountInVicinity(pSoldier, FALSE, FALSE));
	UINT8 ubSoldierDifficulty = SoldierDifficultyLevel(pSoldier);
	INT8 bEffectiveMorale = bMorale * 100 / (100 + pSoldier->ShockLevelPercent() + pSoldier->aiData.bWoundShock);
	//UINT8 ubEffectiveShock = max(pSoldier->ShockLevelPercent(), pSoldier->aiData.bWoundShock);

	// limit AI morale depending on morale and shock level
	if (!pSoldier->RushAttackAdvance() && 
		!pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] && 
		//(pSoldier->ShockLevelPercent() > 0 || pSoldier->aiData.bWoundShock > 0) &&
		(pSoldier->ShockLevelPercent() / 15 >= ubSoldierDifficulty + ubSquadLeaders || pSoldier->aiData.bWoundShock > ubSoldierDifficulty * 5))
		bMoraleCategory = min(bMoraleCategory, max(MORALE_WORRIED, bEffectiveMorale / 20));

	// limit AI morale when soldier is under heavy fire
	/*if (pSoldier->ShockLevelPercent() > 75)
		bMoraleCategory = min(bMoraleCategory, MORALE_CONFIDENT);
	else if (pSoldier->ShockLevelPercent() > 50)
		bMoraleCategory = min(bMoraleCategory, MORALE_NORMAL);*/

	// limit AI morale if no successful attack
	if (pSoldier->bTeam == ENEMY_TEAM &&
		!TileIsOutOfBounds(sClosestThreat) &&
		(pSoldier->aiData.bOrders != SEEKENEMY || AISpecialRole(pSoldier) || !fWeAttack) &&
		AICheckHasGun(pSoldier) &&
		(!AICheckShortWeaponRange(pSoldier) || AISpecialRole(pSoldier)) &&
		!pSoldier->RushAttackAdvance() &&
		AggressiveAI(pSoldier) &&
		!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
		//!AICheckSuccessfulAttack(pSoldier, TRUE) &&
		(!CountFriendsBlack(pSoldier, sClosestThreat) || AISpecialRole(pSoldier)) &&
		(!AICheckWeOutnumber(pSoldier, sClosestThreat) || AISpecialRole(pSoldier)) &&
		(SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) || AnyCoverAtSpot(pSoldier, pSoldier->sGridNo) && SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE)) &&
		(GuySawEnemy(pSoldier) && !TileIsOutOfBounds(sClosestSeenThreat) && PythSpacesAway(pSoldier->sGridNo, sClosestSeenThreat) <= AIGunRange(pSoldier) ||
		CanSeeEnemyAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND) && PythSpacesAway(pSoldier->sGridNo, sClosestThreat) <= AIGunRange(pSoldier)) &&
		(CountFriendsFlankSameSpot(pSoldier) > 0 || InARoom(pSoldier->sGridNo, NULL) || AISpecialRole(pSoldier)))
	{
		bMoraleCategory = min(bMoraleCategory, MORALE_CONFIDENT);
	}

	// limit AI morale when cannot advance
	if (pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->StopSeekValue() > 0 &&
		CountFriendsBlack(pSoldier) == 0 &&
		SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE) &&
		(InARoom(pSoldier->sGridNo, NULL) || AnyCoverAtSpot(pSoldier, pSoldier->sGridNo) || SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE)))
	{
		bMoraleCategory = min(bMoraleCategory, MORALE_CONFIDENT);
	}

	// limit AI morale for AI special role and medics if there are friends nearby
	if (pSoldier->bTeam == ENEMY_TEAM &&
		(AIRoleMedic(pSoldier) || AISpecialRole(pSoldier)) &&
		!pSoldier->RushAttackAdvance() &&
		!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
		CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE) > 0 &&
		!TileIsOutOfBounds(sClosestThreat) && 
		PythSpacesAway(pSoldier->sGridNo, sClosestThreat) <= AIGunRange(pSoldier))
	{
		bMoraleCategory = min(bMoraleCategory, MORALE_CONFIDENT);
	}

	// limit AI morale when retreating
	if (pSoldier->RetreatActive())
	{
		bMoraleCategory = min(bMoraleCategory, MORALE_NORMAL);
	}

	// limit AI morale when bleeding and can bandage
	if (bMoraleCategory < MORALE_FEARLESS &&
		!pSoldier->RushAttackAdvance() &&
		!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
		!AICheckSuccessfulAttack(pSoldier, FALSE) &&
		(!AICheckSuccessfulAttack(pSoldier, TRUE) || pSoldier->stats.bLife < pSoldier->stats.bLifeMax / 2) &&
		pSoldier->bBleeding > MIN_BLEEDING_THRESHOLD &&
		pSoldier->iHealableInjury >= MIN_HEALABLE_INJURY &&
		!TileIsOutOfBounds(sClosestThreat) &&
		ubClosestOpponentID != NOBODY &&
		MercPtrs[ubClosestOpponentID] &&
		!MercPtrs[ubClosestOpponentID]->IsUnconscious() &&
		!MercPtrs[ubClosestOpponentID]->IsCowering() &&
		MercPtrs[ubClosestOpponentID]->stats.bLife >= OKLIFE &&
		(pSoldier->CanFirstAidAI() || GetClosestMedicSoldierID(pSoldier, TACTICAL_RANGE, pSoldier->bTeam) != NOBODY))
	{
		bMoraleCategory = min(bMoraleCategory, MORALE_WORRIED);
	}

	// sevenfm: limit morale for soldiers in a room when defending sector
	if (pSoldier->bTeam == ENEMY_TEAM &&
		fGarrisonDefense && 
		!pSoldier->RushAttackActive() &&
		!pSoldier->HasAdrenalineEffect() &&
		(InARoom(pSoldier->sGridNo, NULL) || !AICheckSuccessfulAttack(pSoldier, TRUE)))
		//!(AICheckSuccessfulAttack(pSoldier, TRUE) && CountFriendsBlack(pSoldier) > 1))
	{
		bMoraleCategory = min(bMoraleCategory, MORALE_CONFIDENT);
	}

	// prevent hopeless morale when not under attack
	if (bMoraleCategory == MORALE_HOPELESS && !pSoldier->aiData.bUnderFire && !pSoldier->RetreatActive())
	{
		bMoraleCategory = MORALE_WORRIED;
	}

	// check limits
	bMoraleCategory = max(bMoraleCategory, MORALE_HOPELESS);
	bMoraleCategory = min(bMoraleCategory, MORALE_FEARLESS);

	return(bMoraleCategory);
}

BOOLEAN gfTacticalLOS[256][256];
UINT8 gubTacticalCTGT[256][256];
UINT8 gubTacticalCTH[256][256];
INT32 giTacticalThreat[256];
INT32 giTacticalBestThreat[256][256];

INT32 CalcSituationValue(SOLDIERTYPE *pSoldier, INT32 sSmokeSpot, INT8 bSmokeLevel, INT16 sDistance)
{
	CHECKF(pSoldier);

	INT32 iBestValue;
	INT32 iMyTotalValue = 0;
	INT32 iEnemyTotalValue = 0;
	INT32 iThreat;
	SOLDIERTYPE * pFriend;
	SOLDIERTYPE *pOpponent;
	INT32 sEnemySpot;
	INT8 bEnemyLevel;
	INT32 iTotal;
	UINT8 ubCnt;
	UINT8 ubCTH;
	UINT8 ubCTGT;
	BOOLEAN fLOS;
	UINT8 ubBestTarget;

	if (TileIsOutOfBounds(sSmokeSpot))
	{
		memset(gfTacticalLOS, 0, sizeof(gfTacticalLOS));
		memset(gubTacticalCTGT, 0, sizeof(gubTacticalCTGT));
		memset(giTacticalThreat, 0, sizeof(giTacticalThreat));
		memset(gubTacticalCTH, 0, sizeof(gubTacticalCTH));
		memset(giTacticalBestThreat, 0, sizeof(giTacticalBestThreat));
	}

	// check all friends within range (including this soldier)
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) <= sDistance)
		{
			// find best attack value for this friend
			iBestValue = 0;
			iTotal = 0;
			ubCnt = 0;
			ubBestTarget = NOBODY;

			// check all known public opponents
			for (UINT8 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
			{
				pOpponent = MercSlots[uiLoop];

				// if this merc is inactive, at base, on assignment, or dead
				if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
				{
					continue;
				}

				if (!ValidOpponent(pFriend, pOpponent))
				{
					continue;
				}

				// check that this opponent is known publicly
				if (PublicKnowledge(pFriend->bTeam, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
				{
					continue;
				}

				sEnemySpot = KnownPublicLocation(pFriend->bTeam, pOpponent->ubID);
				bEnemyLevel = KnownPublicLevel(pFriend->bTeam, pOpponent->ubID);

				// unknown location or too far
				if (TileIsOutOfBounds(sEnemySpot) || PythSpacesAway(pFriend->sGridNo, sEnemySpot) > TACTICAL_RANGE * 2)
				{
					continue;
				}

				// my threat against enemy
				if (TileIsOutOfBounds(sSmokeSpot))
				{
					iThreat = CalcManThreatValue(pFriend, NOWHERE, FALSE, pOpponent);
					if (iThreat == -999) iThreat = 0;
					giTacticalThreat[pFriend->ubID] = iThreat;
				}
				else
				{
					iThreat = giTacticalThreat[pFriend->ubID];
				}

				// reduce from cover
				//iMyThreat -= iMyThreat * SoldierToLocationChanceToGetThrough(pFriend, sEnemySpot, bEnemyLevel, 0, pOpponent->ubID) / 200;
				//iThreat = iThreat * CalcAverageCTGTForPosition(pFriend, pOpponent->ubID, sEnemySpot, bEnemyLevel, APBPConstants[AP_MAXIMUM]) / 100;								
				if (TileIsOutOfBounds(sSmokeSpot))
				{
					ubCTGT = SoldierToLocationChanceToGetThrough(pFriend, sEnemySpot, bEnemyLevel, 0, pOpponent->ubID);
					gubTacticalCTGT[pFriend->ubID][pOpponent->ubID] = ubCTGT;
				}
				else
				{
					ubCTGT = gubTacticalCTGT[pFriend->ubID][pOpponent->ubID];
				}
				
				iThreat = iThreat * (ubCTGT + 100) / 200;

				// reduce from sight
				fLOS = FALSE;
				// prepare or has original sight
				if (TileIsOutOfBounds(sSmokeSpot) || gfTacticalLOS[pFriend->ubID][pOpponent->ubID])
				{
					if (TileIsOutOfBounds(sSmokeSpot))
					{
						// initial test
						if (PersonalKnowledge(pFriend, pOpponent->ubID) == SEEN_CURRENTLY)
						{
							fLOS = TRUE;
						}
						else
						{
							giSmokeTestSpot = NOWHERE;
							gbSmokeTestLevel = 0;
							fLOS = LOS_Location(pFriend->sGridNo, pFriend->pathing.bLevel, sEnemySpot, bEnemyLevel, MAX_VISION_RANGE) > 0;
						}
					}
					else
					{
						// positive test, but friend and enemy are on different levels, do full test
						giSmokeTestSpot = sSmokeSpot;
						gbSmokeTestLevel = bSmokeLevel;
						fLOS = LOS_Location(pFriend->sGridNo, pFriend->pathing.bLevel, sEnemySpot, bEnemyLevel, MAX_VISION_RANGE) > 0;
						giSmokeTestSpot = NOWHERE;
						gbSmokeTestLevel = 0;
					}
				}

				if (fLOS)
				{
					gfTacticalLOS[pFriend->ubID][pOpponent->ubID] = TRUE;					
				}
				else
				{
					iThreat = iThreat / 2;
				}
				
				// estimate CTH
				if (TileIsOutOfBounds(sSmokeSpot))
				{
					ubCTH = AIEstimateCTH(pFriend, pOpponent, pFriend->sGridNo, sEnemySpot, FALSE);
					gubTacticalCTH[pFriend->ubID][pOpponent->ubID] = ubCTH;
				}
				else
				{
					ubCTH = gubTacticalCTH[pFriend->ubID][pOpponent->ubID];
				}
				
				iThreat = iThreat * ubCTH / 100;				

				if (iThreat > iBestValue)
				{
					iBestValue = iThreat;
					ubBestTarget = pOpponent->ubID;					
				}
				ubCnt++;
			}
			// add best value
			iMyTotalValue += iBestValue;

			// remember best threat value for each soldier
			if (TileIsOutOfBounds(sSmokeSpot) && ubBestTarget != NOBODY)
			{
				giTacticalBestThreat[pFriend->ubID][ubBestTarget] = iBestValue;
			}
		}
	}

	// check all known public opponents
	for (UINT8 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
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

		// check that this opponent is known publicly
		if (PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sEnemySpot = KnownPublicLocation(pSoldier->bTeam, pOpponent->ubID);
		bEnemyLevel = KnownPublicLevel(pSoldier->bTeam, pOpponent->ubID);

		if (TileIsOutOfBounds(sEnemySpot))
		{
			continue;
		}

		// find best attack value for this opponent
		iBestValue = 0;
		iTotal = 0;
		ubCnt = 0;

		// check all friends within range (including this soldier)
		for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
		{
			pFriend = MercPtrs[iCounter];

			if (pFriend &&
				pFriend->bActive &&
				pFriend->bInSector &&
				pFriend->stats.bLife >= OKLIFE &&
				PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) <= sDistance)
			{
				// check if this friend is too far from known enemy
				if (PythSpacesAway(pFriend->sGridNo, sEnemySpot) > TACTICAL_RANGE * 2)
				{
					continue;
				}

				// enemy threat against friend
				if (TileIsOutOfBounds(sSmokeSpot))
				{
					iThreat = CalcManThreatValue(pOpponent, NOWHERE, FALSE, pFriend);
					if (iThreat == -999) iThreat = 0;
					giTacticalThreat[pOpponent->ubID] = iThreat;
				}
				else
				{
					iThreat = giTacticalThreat[pOpponent->ubID];
				}

				// reduce from cover
				if (TileIsOutOfBounds(sSmokeSpot))
				{
					ubCTGT = SoldierToLocationChanceToGetThrough(pOpponent, pFriend->sGridNo, pFriend->pathing.bLevel, 0, pFriend->ubID);
					gubTacticalCTGT[pOpponent->ubID][pFriend->ubID] = ubCTGT;
				}
				else
				{
					ubCTGT = gubTacticalCTGT[pOpponent->ubID][pFriend->ubID];
				}

				iThreat = iThreat * (ubCTGT + 100) / 200;

				// reduce from sight
				fLOS = FALSE;
				// prepare or has original sight
				if (TileIsOutOfBounds(sSmokeSpot) || gfTacticalLOS[pOpponent->ubID][pFriend->ubID])
				{
					if (TileIsOutOfBounds(sSmokeSpot))
					{
						// prepare
						if (PersonalKnowledge(pOpponent, pFriend->ubID) == SEEN_CURRENTLY)
						{
							fLOS = TRUE;
						}
						else
						{
							giSmokeTestSpot = NOWHERE;
							gbSmokeTestLevel = 0;
							fLOS = LOS_Location(sEnemySpot, bEnemyLevel, pFriend->sGridNo, pFriend->pathing.bLevel, MAX_VISION_RANGE) > 0;
						}
					}
					else
					{
						// do full test
						giSmokeTestSpot = sSmokeSpot;
						gbSmokeTestLevel = bSmokeLevel;
						fLOS = LOS_Location(sEnemySpot, bEnemyLevel, pFriend->sGridNo, pFriend->pathing.bLevel, MAX_VISION_RANGE) > 0;
						giSmokeTestSpot = NOWHERE;
						gbSmokeTestLevel = 0;
					}
				}				

				if(fLOS)
				{
					gfTacticalLOS[pOpponent->ubID][pFriend->ubID] = TRUE;
				}
				else
				{
					iThreat = iThreat / 2;
				}

				// estimate CTH				
				if (TileIsOutOfBounds(sSmokeSpot))
				{
					ubCTH = AIEstimateCTH(pOpponent, pFriend, sEnemySpot, pFriend->sGridNo, FALSE);
					gubTacticalCTH[pOpponent->ubID][pFriend->ubID] = ubCTH;
				}
				else
				{
					ubCTH = gubTacticalCTH[pOpponent->ubID][pFriend->ubID];
				}

				iThreat = iThreat * ubCTH / 100;

				if (iThreat > iBestValue)
				{
					iBestValue = iThreat;
					ubBestTarget = pFriend->ubID;
				}
				ubCnt++;
			}			
		}
		// add best value for this enemy
		iEnemyTotalValue += iBestValue;

		// remember best threat value for each soldier
		if (TileIsOutOfBounds(sSmokeSpot) && ubBestTarget != NOBODY)
		{
			giTacticalBestThreat[pFriend->ubID][ubBestTarget] = iBestValue;
		}
	}
	
	//ScreenMsg(FONT_MCOLOR_LTRED, MSG_INTERFACE, L"my %d enemy %d", iMyTotalValue, iEnemyTotalValue);
	return 100 * iMyTotalValue / max(1, iMyTotalValue + iEnemyTotalValue);
}

// check if spot is between some friend and opponent
BOOLEAN CheckBetween(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel, INT16 sDistance, BOOLEAN fBestChance)
{
	CHECKF(pSoldier);

	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	SOLDIERTYPE *pFriend;
	SOLDIERTYPE *pOpponent;
	INT32 sEnemySpot;
	INT8 bEnemyLevel;

	// check all friends within range (including this soldier)
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) <= sDistance)
		{
			// check all known public opponents
			for (UINT8 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
			{
				pOpponent = MercSlots[uiLoop];

				// if this merc is inactive, at base, on assignment, or dead
				if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector)
				{
					continue;
				}

				if (!ValidOpponent(pFriend, pOpponent))
				{
					continue;
				}

				// check that this opponent is known publicly
				if (PublicKnowledge(pFriend->bTeam, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
				{
					continue;
				}

				sEnemySpot = KnownPublicLocation(pFriend->bTeam, pOpponent->ubID);
				bEnemyLevel = KnownPublicLevel(pFriend->bTeam, pOpponent->ubID);

				// unknown location or too far
				if (TileIsOutOfBounds(sEnemySpot) || PythSpacesAway(pFriend->sGridNo, sEnemySpot) > TACTICAL_RANGE * 2)
				{
					continue;
				}

				// spot is between friend and opponent
				if (CheckSpotBetween(pFriend->sGridNo, sEnemySpot, sSpot) &&
					(!fBestChance || giTacticalBestThreat[pFriend->ubID][pOpponent->ubID] || giTacticalBestThreat[pOpponent->ubID][pFriend->ubID]))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN CheckSpotBetween(INT32 sSpot1, INT32 sSpot2, INT32 sCheckSpot)
{
	CHECKF(!TileIsOutOfBounds(sSpot1));
	CHECKF(!TileIsOutOfBounds(sSpot2));
	CHECKF(!TileIsOutOfBounds(sCheckSpot));

	if ((AIDirection(sSpot1, sCheckSpot) == AIDirection(sSpot1, sSpot2) || AIDirection(sSpot1, sCheckSpot) == gOneCDirection[AIDirection(sSpot1, sSpot2)] || AIDirection(sSpot1, sCheckSpot) == gOneCCDirection[AIDirection(sSpot1, sSpot2)]) &&
		(AIDirection(sSpot2, sCheckSpot) == AIDirection(sSpot2, sSpot1) || AIDirection(sSpot2, sCheckSpot) == gOneCDirection[AIDirection(sSpot2, sSpot1)] || AIDirection(sSpot2, sCheckSpot) == gOneCCDirection[AIDirection(sSpot2, sSpot1)]) &&
		GetRangeInCellCoordsFromGridNoDiff(sSpot1, sCheckSpot) + GetRangeInCellCoordsFromGridNoDiff(sSpot2, sCheckSpot) <= GetRangeInCellCoordsFromGridNoDiff(sSpot1, sSpot2) + CELL_X_SIZE * 2)
		return TRUE;

	return FALSE;
}

void SetTeamHalfAP( INT8 bTeam )
{
	if( bTeam >= MAXTEAMS )
	{
		return;
	}

	SOLDIERTYPE * pFriend;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if (pFriend &&
			pFriend->bActive && 
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE )
		{
			pFriend->bActionPoints = 0;
			pFriend->usSoldierFlagMask |= SOLDIER_HALF_AP;
		}
	}
}

UINT8 CountFriendsFlankSameSpot( SOLDIERTYPE *pSoldier, INT32 sSpot )
{
	CHECKF(pSoldier);

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	UINT8 ubFlankLeft = 0;
	UINT8 ubFlankRight = 0;

	if( TileIsOutOfBounds(sSpot) )
	{
		sSpot = ClosestKnownOpponent( pSoldier, NULL, NULL );
	}

	if(TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if (pFriend &&
			pFriend != pSoldier && 
			pFriend->bActive && 
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->aiData.bAlertStatus == STATUS_RED &&
			pFriend->aiData.bOrders > ONGUARD)
		{
			// check if this friend flanks around the same spot
			if (pFriend->IsFlanking() &&
				PythSpacesAway(pFriend->sTacticalSpot, sSpot) < (INT16)(TACTICAL_RANGE / 2))
			{
				if (pFriend->bTacticalOrder == TACTICAL_ORDER_FLANK_LEFT)
				{
					ubFlankLeft++;
				}
				else
				{
					ubFlankRight++;
				}
			}
		}
	}

	return ubFlankLeft + ubFlankRight;
}

UINT8 CountRushAttackFriends(SOLDIERTYPE *pSoldier, INT32 sSpot, INT16 sDistance)
{
	CHECKF(pSoldier);

	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->RushAttackActive() &&
			PythSpacesAway(sSpot, pFriend->sGridNo) <= sDistance)
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

UINT8 CountRushAttackTeam(INT8 bTeam)
{
	if (bTeam < 0 || bTeam >= MAXTEAMS)
	{
		return 0;
	}

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->RushAttackActive())
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

UINT8 CountFriendsLastAttackHit( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sDistance )
{
	CHECKF(pSoldier);

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->aiData.bOrders > ONGUARD &&
			PythSpacesAway( sGridNo, pFriend->sGridNo ) <= sDistance &&
			// sevenfm_AI: LastAttackHit() returns BOOLEAN, comparing != NOWHERE (-1) was always true
			(pFriend->LastAttackHit() || pFriend->usSoldierFlagMask2 & SOLDIER_SUCCESSFUL_ATTACK || pFriend->LastTargetSuppressed()))
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

UINT8 CountFriendsShortRangeWeapon(SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sDistance)
{
	CHECKF(pSoldier);

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->aiData.bOrders > ONGUARD &&
			PythSpacesAway(sGridNo, pFriend->sGridNo) <= sDistance &&
			AICheckShortWeaponRange(pFriend))
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

void StartRushAttackTeam(INT8 bTeam, INT32 sSpot)
{
	SOLDIERTYPE * pFriend;
	//	INT16 iPathCost;
	//	BOOLEAN fClimbingNecessary;
	//	INT32 sClimbGridNo;

	// safety check
	if (TileIsOutOfBounds(sSpot))
		return;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->pathing.bLevel == 0 &&
			CanRushAttack(pFriend))
		{
			pFriend->RushAttackStart();
		}
	}
}

// sevenfm_AI: begin - officer-commanded overrun rush for GARRISON_AI_DEFEND_BUILDINGS
static BOOLEAN IsBuildingDefenseRushEligible(SOLDIERTYPE *pFriend)
{
	if (!pFriend ||
		pFriend->bTeam != ENEMY_TEAM ||
		!pFriend->bActive ||
		pFriend->stats.bLife < OKLIFE ||
		!pFriend->IsMercBodyType() ||
		pFriend->pathing.bLevel != 0 ||
		pFriend->IsCowering() ||
		pFriend->bCollapsed ||
		pFriend->bBreathCollapsed ||
		pFriend->stats.bLife < pFriend->stats.bLifeMax / 2 ||
		pFriend->bBreath < 25 ||
		pFriend->ShockLevelPercent() > 25 ||
		pFriend->bTacticalOrder != TACTICAL_ORDER_NONE ||
		pFriend->aiData.bOrders == STATIONARY ||
		AIRoleMortarOperator(pFriend) ||
		pFriend->IsFlanking())
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN TryOfficerBuildingDefenseRush(SOLDIERTYPE *pSoldier, INT32 sEnemySpot)
{
	if (!pSoldier ||
		!GarrisonDefendBuildings(pSoldier) ||
		pSoldier->RushAttackActive() ||
		!pSoldier->CheckInitialAP() ||
		pSoldier->bBlindedCounter > 0 ||
		!IsActionAffordable(pSoldier, AI_ACTION_FAKE_ALERT) ||
		!AIRoleOfficer(pSoldier) ||
		CountRushAttackTeam(ENEMY_TEAM) > 0 ||
		TileIsOutOfBounds(sEnemySpot))
	{
		return FALSE;
	}

	// Target player merc must be caught outside a building
	if (InARoom(sEnemySpot, NULL) || gubBuildingInfo[sEnemySpot] != NO_BUILDING)
	{
		return FALSE;
	}

	// Sum combat power of publicly known active OUR_TEAM mercs
	UINT8 ubKnownMercs = 0;
	INT32 iEnemyPower = 0;
	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		SOLDIERTYPE *pOpponent = MercSlots[uiLoop];
		if (!pOpponent ||
			pOpponent->bTeam != OUR_TEAM ||
			!pOpponent->bActive ||
			pOpponent->stats.bLife < OKLIFE ||
			pOpponent->IsEmptyVehicle() ||
			!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		ubKnownMercs++;
		iEnemyPower += CalcManThreatValue(pOpponent, sEnemySpot, FALSE, pSoldier);
	}

	if (ubKnownMercs == 0 || ubKnownMercs > 6 || iEnemyPower <= 0)
	{
		return FALSE;
	}

	// Sum active ENEMY_TEAM combat power, count distinct AI-occupied buildings within TACTICAL_RANGE, and count fit ground-floor rushers
	INT32 iAIPower = 0;
	UINT8 ubNearbyBuildings = 0;
	UINT8 ubRushEligible = 0;
	BOOLEAN fBuildingSeen[MAX_BUILDINGS + 1];
	memset(fBuildingSeen, 0, sizeof(fBuildingSeen));

	for (UINT8 iCounter = gTacticalStatus.Team[ENEMY_TEAM].bFirstID; iCounter <= gTacticalStatus.Team[ENEMY_TEAM].bLastID; iCounter++)
	{
		SOLDIERTYPE *pFriend = MercPtrs[iCounter];
		if (!pFriend ||
			!pFriend->bActive ||
			pFriend->stats.bLife < OKLIFE ||
			pFriend->IsUnconscious() ||
			pFriend->IsCowering() ||
			pFriend->bCollapsed)
		{
			continue;
		}

		iAIPower += CalcManThreatValue(pFriend, sEnemySpot, FALSE, pSoldier);

		UINT8 ubBldg = gubBuildingInfo[pFriend->sGridNo];
		if (ubBldg != NO_BUILDING &&
			!fBuildingSeen[ubBldg] &&
			PythSpacesAway(sEnemySpot, pFriend->sGridNo) <= TACTICAL_RANGE)
		{
			fBuildingSeen[ubBldg] = TRUE;
			ubNearbyBuildings++;
		}

		if (IsBuildingDefenseRushEligible(pFriend))
		{
			ubRushEligible++;
		}
	}

	if (ubNearbyBuildings < 2 || ubRushEligible < 3 || iAIPower * 10 < iEnemyPower * 25)
	{
		return FALSE;
	}

	UINT8 ubChance = (iAIPower >= iEnemyPower * 3) ? 35 : 20;
	if (!Chance(ubChance))
	{
		return FALSE;
	}

	for (UINT8 iCounter = gTacticalStatus.Team[ENEMY_TEAM].bFirstID; iCounter <= gTacticalStatus.Team[ENEMY_TEAM].bLastID; iCounter++)
	{
		SOLDIERTYPE *pFriend = MercPtrs[iCounter];
		if (IsBuildingDefenseRushEligible(pFriend))
		{
			pFriend->RushAttackStart();
		}
	}

	DebugAI(AI_MSG_INFO, pSoldier, String("officer orders building-defense overrun rush at spot %d (AI power %d vs player %d, %d mercs, %d buildings, %d rushers)", sEnemySpot, iAIPower, iEnemyPower, ubKnownMercs, ubNearbyBuildings, ubRushEligible));
	return TRUE;
}
// sevenfm_AI: end

UINT8 CountFriendsSeenEnemy( SOLDIERTYPE *pSoldier, INT16 sDistance, UINT8 ubMax )
{
	CHECKF(pSoldier);

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			PythSpacesAway( pSoldier->sGridNo, pFriend->sGridNo ) <= sDistance &&
			GuySawEnemy(pFriend, ubMax))
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

// sevenfm: check friendly soldiers between me and noise gridno
// count only friends that are active and not stationary/onguard/sniper
UINT8 CountFriendsBetweenMeAndSpotFromSpot( SOLDIERTYPE *pSoldier, INT32 sTargetGridNo )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendDir, ubMyDir;
	UINT8 ubFriends = 0;

	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sTargetGridNo) )
	{
		return 0;
	}

	ubMyDir = AIDirection(sTargetGridNo, pSoldier->sGridNo);

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if( !pFriend )
		{
			continue;
		}

		ubFriendDir = AIDirection(sTargetGridNo, pFriend->sGridNo);

		if (pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->stats.bLife >= pFriend->stats.bLifeMax/2 &&
			pFriend->aiData.bOrders > ONGUARD &&
			(ubFriendDir == ubMyDir || ubFriendDir == gOneCDirection[ubMyDir] || ubFriendDir == gOneCCDirection[ubMyDir]) &&
			PythSpacesAway( sTargetGridNo, pFriend->sGridNo) < PythSpacesAway(sTargetGridNo, pSoldier->sGridNo) )
		{
			ubFriends++;
		}
	}

	return ubFriends;
}

UINT8 CountFriendsInDirection( SOLDIERTYPE *pSoldier, UINT8 ubDirection, INT16 sDistance, BOOLEAN fCheckSight )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriends = 0;

	CHECKF(pSoldier);

	if( ubDirection == DIRECTION_IRRELEVANT )
	{
		return 0;
	}

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			AIDirection(pSoldier->sGridNo, pFriend->sGridNo) == ubDirection &&
			PythSpacesAway( pSoldier->sGridNo, pFriend->sGridNo) <= sDistance &&
			(!fCheckSight || LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, pFriend->sGridNo, pFriend->pathing.bLevel, MAX_VISION_RANGE)) )
		{
			ubFriends++;
		}
	}

	return ubFriends;
}

UINT8 CountFriendsInDirectionFromSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, UINT8 ubDirection, INT16 sDistance)
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriends = 0;

	CHECKF(pSoldier);

	if (ubDirection == DIRECTION_IRRELEVANT)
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
			AIDirection(sSpot, pFriend->sGridNo) == ubDirection &&
			PythSpacesAway(sSpot, pFriend->sGridNo) <= sDistance)
		{
			ubFriends++;
		}
	}

	return ubFriends;
}

UINT8 CountFriendsCoverDirection( SOLDIERTYPE *pSoldier, SOLDIERTYPE *pOpponent, INT32 sHisGridNo, UINT8 ubCheckDir )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendDir;
	UINT8 ubFriends = 0;

	CHECKF(pSoldier);
	CHECKF(pOpponent);

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if(!pFriend)
		{
			continue;
		}

		ubFriendDir = AIDirection(sHisGridNo, pFriend->sGridNo);

		// check that friend is in contact with this enemy and has same direction from him as specified gridno
		if (pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->aiData.bOppList[pOpponent->ubID] >= SEEN_CURRENTLY &&
			pFriend->aiData.bOppList[pOpponent->ubID] <= SEEN_LAST_TURN &&			
			ubFriendDir == ubCheckDir )
		{
			ubFriends++;
		}
	}

	return ubFriends;
}

// count mobile friends that are in BLACK state and not in a dangerous place or have 3/4 APs or hit enemy recently
// this is mostly used to check if we can cross dangerous area (in light at night or fresh corpses)
UINT8 CountFriendsBlack( SOLDIERTYPE *pSoldier, INT32 sClosestOpponent )
{
	CHECKF(pSoldier);

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;
	INT32 sFriendClosestOpponent;

	// by default, use closest known opponent
	if( sClosestOpponent == NOWHERE )
	{
		sClosestOpponent = ClosestKnownOpponent( pSoldier, NULL, NULL );
	}

	if(TileIsOutOfBounds(sClosestOpponent))
	{
		return 0;
	}

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];		

		// Make sure that character is alive, not too shocked, and conscious
		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&	
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsCowering() &&
			!pFriend->IsUnconscious())
		{
			//sFriendClosestOpponent = ClosestKnownOpponent( pFriend, NULL, NULL );
			sFriendClosestOpponent = ClosestSeenOpponent( pFriend, NULL, NULL );
			if(!TileIsOutOfBounds(sFriendClosestOpponent) &&
				PythSpacesAway( sClosestOpponent, sFriendClosestOpponent ) < DAY_VISION_RANGE / 2 &&
				pFriend->aiData.bAlertStatus == STATUS_BLACK &&
				pFriend->stats.bLife > pFriend->stats.bLifeMax / 2 &&
				pFriend->bInitialActionPoints > APBPConstants[AP_MINIMUM] &&
				(	pFriend->bActionPoints == pFriend->bInitialActionPoints ||
					pFriend->LastAttackHit() ||
					pFriend->usSoldierFlagMask2 & SOLDIER_SUCCESSFUL_ATTACK ||
					pFriend->LastTargetSuppressed() ||
					//GetNearestRottingCorpseAIWarning( pFriend->sGridNo ) == 0 &&
					!CorpseWarning(pFriend, pFriend->sGridNo, pFriend->pathing.bLevel) && !InLightAtNight(pFriend->sGridNo, pFriend->pathing.bLevel ) && !pFriend->aiData.bUnderFire )
				)
			{
				ubFriendCount++;
			}
		}
	}

	return ubFriendCount;
}

UINT8 CountFriendsUsedRadio(SOLDIERTYPE *pSoldier, INT16 sDistance)
{
	CHECKF(pSoldier);
	SOLDIERTYPE *pFriend;
	UINT8 ubFriendCount = 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		// Make sure that character is alive, not too shocked, and conscious
		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->RaisedAlertThisTurn())
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

UINT8 CountTeamSeeSoldier( INT8 bTeam, SOLDIERTYPE *pSoldier )
{
	SOLDIERTYPE *pFriend;
	UINT16 cnt;
	UINT8 ubFriends = 0;

	CHECKF(pSoldier);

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
			!pFriend->IsPOW() &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed )
		{
			if (pFriend->aiData.bOppList[ pSoldier->ubID ] == SEEN_CURRENTLY )
				//pFriend->aiData.bOppList[ pSoldier->ubID ] == SEEN_THIS_TURN )
			{
				ubFriends++;
			}
		}
	}	

	return ubFriends;
}

UINT8 CountFriendsSeeOpponent(SOLDIERTYPE *pSoldier, UINT8 ubOpponentID)
{
	SOLDIERTYPE *pFriend;
	UINT16 cnt;
	UINT8 ubFriends = 0;

	CHECKF(pSoldier);

	for (cnt = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; cnt <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; cnt++)
	{
		pFriend = MercPtrs[cnt];

		if (pFriend->bActive &&
			pFriend->bInSector &&
			pFriend != pSoldier &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsPOW() &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed)
		{
			if (pFriend->aiData.bOppList[ubOpponentID] == SEEN_CURRENTLY)
			{
				ubFriends++;
			}
		}
	}

	return ubFriends;
}

UINT8 CountTeamNearSpot( INT8 bTeam, INT32 sSpot, UINT8 ubDistance )
{
	SOLDIERTYPE *pFriend;
	UINT16 cnt;
	UINT8 ubFriends = 0;

	if (bTeam >= MAXTEAMS || TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	for ( cnt = gTacticalStatus.Team[ bTeam ].bFirstID; cnt <= gTacticalStatus.Team[ bTeam ].bLastID; cnt++ )
	{
		pFriend = MercPtrs[ cnt ];

		if( pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE)
		{
			if ( !TileIsOutOfBounds(pFriend->sGridNo) && PythSpacesAway(pFriend->sGridNo, sSpot) <= ubDistance )
			{
				ubFriends++;
			}
		}
	}	

	return ubFriends;
}

UINT8 CountTeamUnconsciousNearSpot(INT8 bTeam, INT32 sSpot, UINT8 ubDistance)
{
	SOLDIERTYPE *pFriend;
	UINT16 cnt;
	UINT8 ubFriends = 0;

	if (bTeam >= MAXTEAMS || TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	for (cnt = gTacticalStatus.Team[bTeam].bFirstID; cnt <= gTacticalStatus.Team[bTeam].bLastID; cnt++)
	{
		pFriend = MercPtrs[cnt];

		if (pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			(pFriend->bCollapsed || pFriend->bBreathCollapsed))
		{
			if (!TileIsOutOfBounds(pFriend->sGridNo) && PythSpacesAway(pFriend->sGridNo, sSpot) <= ubDistance)
			{
				ubFriends++;
			}
		}
	}

	return ubFriends;
}

// count friends in black state or those who seen enemy last turn
UINT8 CountTeamCombat( INT8 bTeam )
{
	if(bTeam >= MAXTEAMS)
	{
		return 0;
	}

	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];		

		// Make sure that character is alive, not too shocked, and conscious
		if( pFriend &&
			pFriend->bActive &&
			pFriend->bInSector &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			!pFriend->IsPOW() )
		{
			if(	pFriend->aiData.bAlertStatus == STATUS_BLACK ||
				GuySawEnemy(pFriend, SEEN_LAST_TURN) )
			{
				ubFriendCount++;
			}
		}
	}

	return ubFriendCount;
}

INT16 DistanceToClosestNotSeekEnemyFriend( SOLDIERTYPE *pSoldier, INT32 sGridNo )
{
	CHECKF(pSoldier);

	INT16 sDistance = 0;
	SOLDIERTYPE * pFriend;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];		

		// Make sure that character is alive, not too shocked, and conscious
		if( pFriend &&
			pFriend->bActive &&
			pFriend->bInSector &&
			pFriend != pSoldier &&
			pFriend->aiData.bOrders != SEEKENEMY &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			!pFriend->IsPOW() )
		{
			if(	sDistance == 0 || PythSpacesAway(sGridNo, pFriend->sGridNo) < sDistance )
			{
				sDistance = PythSpacesAway(sGridNo, pFriend->sGridNo);
			}
		}
	}

	return sDistance;
}

// count all soldiers that can possibly participate in combat on any side
UINT8 CountNotNeutral(void)
{
	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;
	UINT8 ubNum = 0;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		if (!pOpponent || !pOpponent->bActive || !pOpponent->bInSector || pOpponent->stats.bLife < OKLIFE || pOpponent->aiData.bNeutral)
			continue;

		ubNum++;
	}

	return ubNum;
}

UINT8 CountFriendsInRoom(SOLDIERTYPE *pSoldier, UINT16 usRoom)
{
	CHECKF(pSoldier);

	SOLDIERTYPE *pFriend;
	UINT8		 ubFriendCount = 0;
	UINT16		usRoomNo;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			InARoom(pFriend->sGridNo, &usRoomNo) &&
			usRoomNo == usRoom)
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

UINT8 CorpseWarning( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT8 bLevel)
{
	CHECKF(pSoldier);

	INT32			cnt;
	ROTTING_CORPSE *pCorpse;
	UINT8			ubDistance = CORPSE_WARNING_DIST;
	UINT8			ubWarning = 0;

	for ( cnt = 0; cnt < giNumRottingCorpse; ++cnt )
	{
		pCorpse = &(gRottingCorpse[ cnt ] );

		if( pCorpse &&
			pCorpse->fActivated &&
			pCorpse->def.ubType < ROTTING_STAGE2 &&
			pCorpse->def.ubBodyType <= REGFEMALE &&
			pCorpse->def.ubAIWarningValue > ubWarning &&
			pCorpse->def.bLevel == bLevel &&
			!TileIsOutOfBounds(pCorpse->def.sGridNo) &&
			PythSpacesAway(sGridNo, pCorpse->def.sGridNo) <= ubDistance &&
			(pSoldier->bTeam == ENEMY_TEAM && CorpseEnemyTeam(pCorpse) || pSoldier->bTeam == MILITIA_TEAM && CorpseMilitiaTeam(pCorpse) || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral))
		{
			ubWarning = pCorpse->def.ubAIWarningValue;
		}
	}

	return ubWarning;
}

UINT16 CorpseMoralePenalty(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(pSoldier->ubProfile != NO_PROFILE);

	ROTTING_CORPSE *pCorpse;
	UINT16	usPenalty = 0;
	//UINT8	ubCorpseDirection;
	UINT8	ubSoldierDirection;
	BOOLEAN	fMalicious = FALSE;
	BOOLEAN	fPrimitive = FALSE;
	BOOLEAN fPacifist = FALSE;
	INT32 sNewSpot;
	INT32 sGridNo = pSoldier->sGridNo;
	INT8 bLevel = pSoldier->pathing.bLevel;

	if (pSoldier->AnimEndHeight() > ANIM_PRONE)
		return 0;

	if (gMercProfiles[pSoldier->ubProfile].bCharacterTrait == CHAR_TRAIT_MALICIOUS)
		fMalicious = TRUE;

	if (gMercProfiles[pSoldier->ubProfile].bCharacterTrait == CHAR_TRAIT_PRIMITIVE)
		fPrimitive = TRUE;

	if (gMercProfiles[pSoldier->ubProfile].bCharacterTrait == CHAR_TRAIT_PACIFIST)
		fPacifist = TRUE;
	
	// check tile under merc
	pCorpse = GetCorpseAtGridNo(sGridNo, bLevel);
	if (pCorpse &&
		pCorpse->fActivated &&
		(pCorpse->def.ubBodyType <= REGFEMALE || pCorpse->def.ubBodyType >= FATCIV && pCorpse->def.ubBodyType <= CRIPPLECIV) &&
		!TileIsOutOfBounds(pCorpse->def.sGridNo) &&
		pCorpse->def.sGridNo == sGridNo)
	{
		if (pCorpse->def.ubType >= ROTTING_STAGE2)
			usPenalty = max(usPenalty, 40);
		else if (fMalicious || fPrimitive)
			usPenalty = max(usPenalty, 10);
		else
			usPenalty = max(usPenalty, 20);
	}

	// check tiles around merc
	for (UINT8 ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sNewSpot = NewGridNo(sGridNo, DirectionInc(ubDirection));

		if (sNewSpot != sGridNo)
		{
			pCorpse = GetCorpseAtGridNo(sNewSpot, bLevel);

			if (pCorpse &&
				pCorpse->fActivated &&
				(pCorpse->def.ubBodyType <= REGFEMALE || pCorpse->def.ubBodyType >= FATCIV && pCorpse->def.ubBodyType <= CRIPPLECIV))
			{
				ubSoldierDirection = pSoldier->ubDirection;
				// check if corpse is in the same tile or in front of merc
				if (ubDirection == ubSoldierDirection || ubDirection == gOneCDirection[ubSoldierDirection] || ubDirection == gOneCCDirection[ubSoldierDirection])
				{
					if (pCorpse->def.ubType >= ROTTING_STAGE2)
						usPenalty = max(usPenalty, 40);
					else if (fMalicious || fPrimitive)
						usPenalty = max(usPenalty, 10);
					else
						usPenalty = max(usPenalty, 20);
				}
			}
		}
	}

	if (fPacifist)
		usPenalty = usPenalty * 2;

	return min(90, usPenalty);
}

INT32	CountCorpses(SOLDIERTYPE *pSoldier, INT32 sSpot, INT16 sDistance, BOOLEAN fCheckSight)
{
	CHECKF(pSoldier);

	ROTTING_CORPSE *pCorpse;
	INT32	iCount = 0;

	for (INT32 cnt = 0; cnt < giNumRottingCorpse; ++cnt)
	{
		pCorpse = &(gRottingCorpse[cnt]);

		if (pCorpse &&
			pCorpse->fActivated &&
			pCorpse->def.ubType < ROTTING_STAGE2 &&
			pCorpse->def.ubBodyType <= REGFEMALE &&
			pCorpse->def.ubAIWarningValue > 0 &&
			pCorpse->def.bLevel == pSoldier->pathing.bLevel &&
			!TileIsOutOfBounds(pCorpse->def.sGridNo) &&
			PythSpacesAway(sSpot, pCorpse->def.sGridNo) <= sDistance &&
			(!fCheckSight || LOS_Virtual(pSoldier, pCorpse->def.sGridNo, pCorpse->def.bLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS)))
		{
			// check whether corpse was one of soldier's allies
			if (pSoldier->bTeam == ENEMY_TEAM && CorpseEnemyTeam(pCorpse) || pSoldier->bTeam == MILITIA_TEAM && CorpseMilitiaTeam(pCorpse) || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral)
			{
				iCount++;
			}
		}
	}

	return iCount;
}

INT32	CountCorpsesInRoom(SOLDIERTYPE *pSoldier, UINT16 usRoomNo, INT8 bLevel)
{
	CHECKF(pSoldier);

	ROTTING_CORPSE *pCorpse;
	INT32	iCount = 0;

	for (INT32 cnt = 0; cnt < giNumRottingCorpse; ++cnt)
	{
		pCorpse = &(gRottingCorpse[cnt]);

		if (pCorpse &&
			pCorpse->fActivated &&
			pCorpse->def.ubType < ROTTING_STAGE2 &&
			pCorpse->def.ubBodyType <= REGFEMALE &&
			pCorpse->def.ubAIWarningValue > 0 &&
			pCorpse->def.bLevel == bLevel &&
			!TileIsOutOfBounds(pCorpse->def.sGridNo) &&
			RoomNo(pCorpse->def.sGridNo) == usRoomNo &&
			(pSoldier->bTeam == ENEMY_TEAM && CorpseEnemyTeam(pCorpse) || pSoldier->bTeam == MILITIA_TEAM && CorpseMilitiaTeam(pCorpse) || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral))
		{
			iCount++;
		}
	}

	return iCount;
}

INT32	CountCorpsesInDirection(SOLDIERTYPE *pSoldier, INT32 sSpot, UINT8 ubDirection, INT16 sDistance, BOOLEAN fCheckSight, BOOLEAN fFresh)
{
	INT32			cnt;
	ROTTING_CORPSE *pCorpse;
	UINT16			usNum = 0;

	for (cnt = 0; cnt < giNumRottingCorpse; ++cnt)
	{
		pCorpse = &(gRottingCorpse[cnt]);

		if (pCorpse &&
			pCorpse->fActivated &&
			pCorpse->def.ubType < ROTTING_STAGE2 &&
			pCorpse->def.ubBodyType <= REGFEMALE &&
			(!fFresh || pCorpse->def.ubAIWarningValue > 0) &&
			!TileIsOutOfBounds(pCorpse->def.sGridNo) &&
			PythSpacesAway(sSpot, pCorpse->def.sGridNo) <= sDistance &&
			(pSoldier->bTeam == ENEMY_TEAM && CorpseEnemyTeam(pCorpse) || pSoldier->bTeam == MILITIA_TEAM && CorpseMilitiaTeam(pCorpse) || pSoldier->bTeam != ENEMY_TEAM && pSoldier->bTeam != MILITIA_TEAM) &&
			(!fCheckSight || SoldierToVirtualSoldierLineOfSightTest(pSoldier, pCorpse->def.sGridNo, pCorpse->def.bLevel, ANIM_PRONE, TRUE, CALC_FROM_ALL_DIRS)))
		{
			usNum++;
		}
	}

	return usNum;
}

// count friends under fire or with shock
UINT8 CountTeamUnderAttack( INT8 bTeam, INT32 sGridNo, INT16 sDistance )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;

	// safety check
	if( bTeam >= MAXTEAMS )
		return 0;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if( pFriend &&
			pFriend->bActive && 
			pFriend->stats.bLife >= OKLIFE &&
			PythSpacesAway( sGridNo, pFriend->sGridNo ) <= sDistance &&
			(pFriend->aiData.bUnderFire || pFriend->aiData.bShock > 0) )
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

BOOLEAN TeamHasActiveRadioOperator(INT8 bTeam)
{
	SOLDIERTYPE * pFriend;

	// safety check
	if( bTeam >= MAXTEAMS )
		return 0;

	// Run through each friendly.
	for ( UINT8 iCounter = gTacticalStatus.Team[ bTeam ].bFirstID ; iCounter <= gTacticalStatus.Team[ bTeam ].bLastID ; iCounter ++ )
	{
		pFriend = MercPtrs[ iCounter ];

		if( pFriend &&
			pFriend->bActive && 
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsPOW() &&
			!pFriend->IsUnconscious() &&
			pFriend->CanUseRadio( FALSE ) )
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN TeamHasScanningRadioOperator(INT8 bTeam)
{
	SOLDIERTYPE * pFriend;

	// safety check
	if( bTeam >= MAXTEAMS )
		return 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsPOW() &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			pFriend->CanUseRadio(FALSE) &&
			pFriend->IsScanning())
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN TeamHasListeningRadioOperator(INT8 bTeam)
{
	SOLDIERTYPE * pFriend;

	// safety check
	if (bTeam >= MAXTEAMS)
		return FALSE;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsPOW() &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			pFriend->CanUseRadio(FALSE) &&
			pFriend->IsListening())
		{
			return TRUE;
		}
	}

	return FALSE;
}

UINT16 MaxTeamListenValue(INT8 bTeam)
{
	SOLDIERTYPE * pFriend;
	UINT16 usMaxValue = 0;

	// safety check
	if (bTeam >= MAXTEAMS)
		return 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsPOW() &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			pFriend->CanUseRadio(FALSE) &&
			pFriend->IsListening())
		{
			usMaxValue = max(usMaxValue, pFriend->usSkillCounter[SOLDIER_COUNTER_LISTEN_TURNS]);
		}
	}

	return usMaxValue;
}

BOOLEAN TeamHasJammingRadioOperator(INT8 bTeam)
{
	SOLDIERTYPE * pFriend;

	// safety check
	if (bTeam >= MAXTEAMS)
		return 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			!pFriend->IsPOW() &&
			!pFriend->bCollapsed &&
			!pFriend->bBreathCollapsed &&
			pFriend->CanUseRadio(FALSE) &&
			pFriend->IsJamming())
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN TeamCanOrderArtilleryStrike(INT8 bTeam)
{
	if (!gSkillTraitValues.fROAllowArtillery)
		return FALSE;

	if (gbWorldSectorZ > 0)
		return FALSE;

	// if we are AI-controlled, we have to wait for our timer to run out
	//if (this->bTeam != OUR_TEAM && this->usSkillCounter[SOLDIER_COUNTER_RADIO_ARTILLERY])
		//return FALSE;

	// check whether we can call artillery from the 4 adjacent sectors
	for (UINT8 i = 0; i < 4; ++i)
	{
		INT16 loopX = gWorldSectorX;
		INT16 loopY = gWorldSectorY;

		if (i == 0)		++loopY;
		else if (i == 1)	++loopX;
		else if (i == 2)	--loopY;
		else if (i == 3)	--loopX;

		if (loopX < 1 || loopX >= MAP_WORLD_X - 1 || loopY < 1 || loopY >= MAP_WORLD_Y - 1)
			continue;

		// as the player team can order artillery from the militia, we have to check that too.
		if (IsValidArtilleryOrderSector(loopX, loopY, gbWorldSectorZ, bTeam) || (bTeam == OUR_TEAM && IsValidArtilleryOrderSector(loopX, loopY, gbWorldSectorZ, MILITIA_TEAM)))
		{
			//*pSectorID = (UINT32)SECTOR(loopX, loopY);
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN AICheckDefense( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	// only for enemy team
	if( pSoldier->bTeam != ENEMY_TEAM )
	{
		return FALSE;
	}

	// SEEKENEMY should always try to attack
	if( pSoldier->bTeam == SEEKENEMY )
	{
		return FALSE;
	}

	// only try to defend in towns and underground
	if( !AICheckTown() && !AICheckUnderground() )
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN AICheckCanCommunicate( SOLDIERTYPE *pSoldier1, SOLDIERTYPE *pSoldier2 )
{
	CHECKF(pSoldier1);
	CHECKF(pSoldier2);

	if (pSoldier1->stats.bLife < OKLIFE ||
		pSoldier1->IsUnconscious() ||
		pSoldier2->stats.bLife < OKLIFE ||
		pSoldier2->IsUnconscious() ||
		pSoldier1->bDeafenedCounter > 0 ||
		pSoldier2->bDeafenedCounter > 0)
		return FALSE;

	if( HasExtendedEarOn(pSoldier1) &&
		HasExtendedEarOn(pSoldier2) &&
		!SectorJammed())
		//PythSpacesAway(pSoldier1->sGridNo, pSoldier2->sGridNo) < DAY_VISION_RANGE )
	{
		return TRUE;
	}

	if( PythSpacesAway(pSoldier1->sGridNo, pSoldier2->sGridNo) < TACTICAL_RANGE &&
		LOS_Soldier(pSoldier1, pSoldier2, LOS_NORMAL, CALC_FROM_ALL_DIRS) &&
		LOS_Soldier(pSoldier2, pSoldier1, LOS_NORMAL, CALC_FROM_ALL_DIRS))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckWeOutnumberSector(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	UINT32	uiLoop;
	SOLDIERTYPE *pOpponent;

	UINT8	ubNumFriends = 0;
	UINT8	ubNumOpponents = 0;

	// loop through all soldiers in sector
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (ValidOpponent(pSoldier, pOpponent))
		{
			ubNumOpponents++;
		}
		else if (pOpponent->bTeam == pSoldier->bTeam || pOpponent->bSide == pSoldier->bSide)
		{
			ubNumFriends++;
		}
	}

	if (ubNumFriends > ubNumOpponents * 2)
		return TRUE;

	return FALSE;
}

BOOLEAN AICheckWeOutnumberPublic(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	CHECKF(pSoldier);
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	UINT8 ubFriends = CountNearbyFriends(pSoldier, sSpot, TACTICAL_RANGE);
	UINT8 ubEnemies = CountPublicKnownEnemies(pSoldier, sSpot, VISION_RANGE + TACTICAL_RANGE / 2);

	if (ubEnemies > 0 && ubFriends > 2 * ubEnemies)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckWeOutnumberLocal(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	CHECKF(pSoldier);
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	UINT8 ubFriends = CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4);
	UINT8 ubEnemies = CountPublicKnownEnemies(pSoldier, sSpot, TACTICAL_RANGE / 2);
	UINT8 ubEnemies2 = CountPublicKnownEnemies(pSoldier, sSpot, TACTICAL_RANGE);

	if (ubEnemies > 0 && 
		ubFriends > 2 * ubEnemies &&
		ubFriends > ubEnemies2)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckWeOutnumber(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	CHECKF(pSoldier);
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}
	
	if (AICheckWeOutnumberPublic(pSoldier, sSpot) || AICheckWeOutnumberLocal(pSoldier, sSpot))
	{
		return TRUE;
	}

	return FALSE;
}

UINT8 ArmyPercentKilled( void )
{
	if( gTacticalStatus.Team[ ENEMY_TEAM ].bMenInSector + gTacticalStatus.ubArmyGuysKilled == 0 )
	{
		return 0;
	}

	return 100 * gTacticalStatus.ubArmyGuysKilled / ( gTacticalStatus.Team[ ENEMY_TEAM ].bMenInSector + gTacticalStatus.ubArmyGuysKilled );
}

UINT8 TeamPercentKilled(INT8 bTeam)
{
	if (bTeam == ENEMY_TEAM)
	{
		return ArmyPercentKilled();
	}
	return 0;
}

BOOLEAN TeamHighPercentKilled(INT8 bTeam)
{
	if (bTeam == ENEMY_TEAM && ArmyPercentKilled() > ArmyPercentKilledTolerance())
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LocateEnemyJammer(SOLDIERTYPE* pSoldier, INT32 &sSpot, INT8 &bLevel)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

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

		if( !pOpponent->IsJamming() )
		{
			continue;
		}

		sSpot = pOpponent->sGridNo;
		bLevel = pOpponent->pathing.bLevel;

		return TRUE;
	}

	return FALSE;
}

BOOLEAN FindEnemyJammer(SOLDIERTYPE* pSoldier)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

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

		if( pOpponent->IsJamming() )
		{
			return TRUE;
		}
	}

	return FALSE;
}

// decide how many soldiers can be killed before alarm will be raised
UINT8 ArmyPercentKilledTolerance( void )
{
	// 50% at day, 25% at night, 25-33% for restricted sectors
	return 100 / (2 + SectorCurfew( TRUE ));
}

BOOLEAN CanRushAttack(SOLDIERTYPE *pSoldier)
{
	if (!pSoldier)
	{
		return FALSE;
	}

	if (pSoldier->bTeam != ENEMY_TEAM ||
		!pSoldier->IsMercBodyType() ||
		pSoldier->IsCowering() ||
		pSoldier->bCollapsed ||
		pSoldier->bBreathCollapsed ||
		pSoldier->stats.bLife < pSoldier->stats.bLifeMax / 2 ||
		pSoldier->bBreath < 25 ||
		pSoldier->ShockLevelPercent() > 25 ||
		pSoldier->bTacticalOrder != TACTICAL_ORDER_NONE ||
		pSoldier->aiData.bOrders == STATIONARY ||
		pSoldier->aiData.bOrders == ONGUARD ||
		pSoldier->aiData.bAttitude == DEFENSIVE ||
		InARoom(pSoldier->sGridNo, NULL) && pSoldier->pathing.bLevel == 0 && pSoldier->aiData.bOrders != SEEKENEMY ||
		AISpecialRole(pSoldier) ||
		pSoldier->IsFlanking())
	{
		return FALSE;
	}

	return TRUE;
}

UINT8 CountCanRushAttackFriends(SOLDIERTYPE *pSoldier, INT32 sSpot, INT16 sDistance, INT16 sMaxPathAP, BOOLEAN fCheckStopSeek, BOOLEAN fCheckBlack)
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;
	INT16 iPathCost;
	BOOLEAN fClimbingNecessary;
	INT32 sClimbGridNo;

	// safety check
	if (!pSoldier || TileIsOutOfBounds(sSpot))
		return 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->pathing.bLevel == pSoldier->pathing.bLevel &&
			CanRushAttack(pFriend) &&
			(!fCheckStopSeek || pFriend->StopSeekValue() > 0) &&
			(!fCheckBlack || pFriend->aiData.bOppCnt > 0 || GuySawEnemy(pFriend, SEEN_LAST_TURN)) &&
			PythSpacesAway(sSpot, pFriend->sGridNo) <= sDistance)
		{
			// possibly check path
			iPathCost = 0;
			if (sMaxPathAP > 0)
			{
				iPathCost = EstimatePathCostToLocation(pSoldier, pFriend->sGridNo, pFriend->pathing.bLevel, TRUE, &fClimbingNecessary, &sClimbGridNo);
			}
			
			if(iPathCost <= sMaxPathAP)
			{
				ubFriendCount++;
			}			
		}
	}

	return ubFriendCount;
}

UINT8 CountCanRushAttackTeam(INT8 bTeam)
{
	SOLDIERTYPE * pFriend;
	UINT8 ubFriendCount = 0;
	//	INT16 iPathCost;
	//	BOOLEAN fClimbingNecessary;
	//	INT32 sClimbGridNo;

	// safety check
	if (bTeam < 0 || bTeam >= MAXTEAMS)
		return 0;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[bTeam].bFirstID; iCounter <= gTacticalStatus.Team[bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->pathing.bLevel == 0 &&
			CanRushAttack(pFriend))
		{
			ubFriendCount++;
		}
	}

	return ubFriendCount;
}

void StartRushAttackFriends(SOLDIERTYPE *pSoldier, INT32 sSpot, INT16 sDistance, INT16 sMaxPathAP)
{
	SOLDIERTYPE * pFriend;
	INT16 iPathCost;
	BOOLEAN fClimbingNecessary;
	INT32 sClimbGridNo;

	// safety check
	if (!pSoldier || TileIsOutOfBounds(sSpot))
		return;

	// Run through each friendly.
	for (UINT8 iCounter = gTacticalStatus.Team[pSoldier->bTeam].bFirstID; iCounter <= gTacticalStatus.Team[pSoldier->bTeam].bLastID; iCounter++)
	{
		pFriend = MercPtrs[iCounter];

		if (pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			pFriend->pathing.bLevel == pSoldier->pathing.bLevel &&
			CanRushAttack(pFriend) &&
			PythSpacesAway(sSpot, pFriend->sGridNo) <= sDistance)
		{
			// possibly check path
			iPathCost = 0;
			if (sMaxPathAP > 0)
			{
				iPathCost = EstimatePathCostToLocation(pSoldier, pFriend->sGridNo, pFriend->pathing.bLevel, TRUE, &fClimbingNecessary, &sClimbGridNo);
			}

			if (iPathCost <= sMaxPathAP)
			{
				pFriend->RushAttackStart();
			}
		}
	}
}

BOOLEAN CorpseEnemyTeam(ROTTING_CORPSE *pCorpse)
{
	CHECKF(pCorpse);

	// check whether corpse has soldier's uniform
	for (UINT8 i = UNIFORM_ENEMY_ADMIN; i <= UNIFORM_ENEMY_ELITE; ++i)
	{
		if (COMPARE_PALETTEREP_ID(pCorpse->def.VestPal, gUniformColors[i].vest) && COMPARE_PALETTEREP_ID(pCorpse->def.PantsPal, gUniformColors[i].pants))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN CorpseMilitiaTeam(ROTTING_CORPSE *pCorpse)
{
	CHECKF(pCorpse);

	// check whether corpse has soldier's uniform
	for (UINT8 i = UNIFORM_MILITIA_ROOKIE; i <= UNIFORM_MILITIA_ELITE; ++i)
	{
		if (COMPARE_PALETTEREP_ID(pCorpse->def.VestPal, gUniformColors[i].vest) && COMPARE_PALETTEREP_ID(pCorpse->def.PantsPal, gUniformColors[i].pants))
		{
			return TRUE;
		}
	}

	return FALSE;
}
