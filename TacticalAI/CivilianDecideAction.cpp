	#include "ai.h"
	#include "AIInternals.h"
	#include "Isometric utils.h"
	#include "Points.h"
	#include "overhead.h"
	#include "opplist.h"
	#include "items.h"
	#include "Weapons.h"
	#include "NPC.h"
	#include "Soldier Functions.h"
	#include "worldman.h"
	#include "Scheduling.h"
	#include "Message.h"
	#include "pathai.h"
	#include "Render Fun.h"
	#include "Boxing.h"
	#include "Soldier Profile.h"
	#include "soldier profile type.h"
	#include "Soldier macros.h"
	#include "los.h"
	#include "Buildings.h"
	#include "GameSettings.h"
	#include "Dialogue Control.h"
	#include "SmokeEffects.h"
	#include "SkillCheck.h"

// sevenfm_AI: separated true neutral and non-combatant civilian AI from TacticalAI/DecideAction.cpp

#define CENTER_OF_RING 11237//dnl!!!

BOOLEAN IsNeutralCivilianAI( SOLDIERTYPE *pSoldier )
{
	if ( !pSoldier->IsCivilian() )
	{
		return FALSE;
	}

	if ( pSoldier->aiData.bNeutral )
	{
		return TRUE;
	}

	if ( !pSoldier->IsMercBodyType() )
	{
		return TRUE;
	}

	if ( FindAIUsableObjClass( pSoldier, IC_WEAPON ) == NO_SLOT )
	{
		return TRUE;
	}

	return FALSE;
}

static INT8 CivilianHandleBoxingSpectatorOrRingExit( SOLDIERTYPE *pSoldier, BOOLEAN *pfHandled )
{
	*pfHandled = FALSE;

	if ( gTacticalStatus.bBoxingState != NOT_BOXING )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("boxing is active") );

		if ( PythSpacesAway( pSoldier->sGridNo, CENTER_OF_RING ) <= MaxNormalDistanceVisible() )
		{
			UINT8 ubRingDir = AIDirection( pSoldier->sGridNo, CENTER_OF_RING );

			*pfHandled = TRUE;

			if ( pSoldier->ubDirection != ubRingDir &&
				GetAPsToLook(pSoldier) <= pSoldier->bActionPoints &&
				pSoldier->InternalIsValidStance(ubRingDir, gAnimControl[pSoldier->usAnimState].ubEndHeight) )
			{
				pSoldier->aiData.usActionData = ubRingDir;
				DebugAI( AI_MSG_INFO, pSoldier, String("not boxer: face the ring") );
				return( AI_ACTION_CHANGE_FACING );
			}

			DebugAI( AI_MSG_INFO, pSoldier, String("not boxer: nothing to do") );
			return( AI_ACTION_NONE );
		}
	}
	else // gTacticalStatus.bBoxingState == NOT_BOXING
	{
		// sevenfm: sometimes boxers stay at ring even when boxing has ended, try to move them away
		UINT16 usRoom;
		UINT8 ubLoop;

		// sevenfm_AI: gate Room 29 check on IsBoxingSector() so civilians in Room 29 on other maps are not ejected
		if ( IsBoxingSector() && InARoom(pSoldier->sGridNo, &usRoom) && usRoom == BOXING_RING )
		{
			*pfHandled = TRUE;
			DebugAI( AI_MSG_INFO, pSoldier, String("found not boxer in a ring, move him out") );
			for ( ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop )
			{
				if ( pSoldier->ubID == gubBoxerID[ubLoop] )
				{
					// we should go back where we started
					pSoldier->aiData.usActionData = gsBoxerGridNo[ubLoop];
					DebugAI( AI_MSG_INFO, pSoldier, String("return AI boxer to original location %d", gsBoxerGridNo[ubLoop]) );
					return( AI_ACTION_GET_CLOSER );
				}
			}
			// find exit spot for other soldiers
			pSoldier->aiData.usActionData = FindClosestBoxingRingSpot( pSoldier, FALSE );
			DebugAI( AI_MSG_INFO, pSoldier, String("not boxer, found exit spot %d", pSoldier->aiData.usActionData) );
			return( AI_ACTION_GET_CLOSER );
		}
	}

	return( AI_ACTION_NONE );
}

static INT8 CivilianHandleNamedNPCOrAssassin( SOLDIERTYPE *pSoldier, BOOLEAN fCheckScheduleAndTalkCooldown, BOOLEAN *pfHandled )
{
	*pfHandled = FALSE;

	if ( gfTurnBasedAI )
	{
		return( AI_ACTION_NONE );
	}

	if ( fCheckScheduleAndTalkCooldown && (pSoldier->aiData.ubAIFlags & AI_CHECK_SCHEDULE) )
	{
		pSoldier->aiData.bAction = DecideActionSchedule( pSoldier );
		if ( pSoldier->aiData.bAction != AI_ACTION_NONE )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("civilian: decide schedule") );
			*pfHandled = TRUE;
			return( pSoldier->aiData.bAction );
		}
	}

	if ( pSoldier->ubProfile != NO_PROFILE || pSoldier->IsAssassin() )
	{
		if ( pSoldier->ubProfile != NO_PROFILE )
		{
			pSoldier->aiData.bAction = DecideActionNamedNPC( pSoldier );
		}
		else
		{
			INT32 sDesiredMercDist;
			INT32 sDesiredMercLoc = ClosestUnDisguisedPC( pSoldier, &sDesiredMercDist );

			if ( !TileIsOutOfBounds(sDesiredMercLoc) )
			{
				if ( sDesiredMercDist <= NPC_TALK_RADIUS * 2 )
				{
					AddToShouldBecomeHostileOrSayQuoteList( pSoldier->ubID );
					// now wait a bit!
					pSoldier->aiData.usActionData = 5000;
					pSoldier->aiData.bAction = AI_ACTION_WAIT;
				}
				else
				{
					pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( pSoldier, sDesiredMercLoc, AI_ACTION_APPROACH_MERC );

					if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
					{
						pSoldier->aiData.bAction = AI_ACTION_APPROACH_MERC;
					}
				}
			}
		}

		if ( pSoldier->aiData.bAction != AI_ACTION_NONE )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("civilian: decided action") );
			*pfHandled = TRUE;
			return( pSoldier->aiData.bAction );
		}

		if ( fCheckScheduleAndTalkCooldown )
		{
			// can we act again? not for a minute since we were last spoken to/triggered a record
			if ( pSoldier->uiTimeSinceLastSpoke && (GetJA2Clock() < pSoldier->uiTimeSinceLastSpoke + 60000) )
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("civilian: wait since last spoke") );
				*pfHandled = TRUE;
				return( AI_ACTION_NONE );
			}
			// turn off counter so we don't check it again
			pSoldier->uiTimeSinceLastSpoke = 0;
		}
	}

	return( AI_ACTION_NONE );
}

static INT8 CivilianLeaveWaterGasOrBomb( SOLDIERTYPE *pSoldier, INT8 bInDeepWater, INT8 bInGas, INT8 bInGasSpot, BOOLEAN fAllowRunAwayFallback )
{
	if ( bInDeepWater || bInGas || FindBombNearby(pSoldier, pSoldier->sGridNo, BOMB_DETECTION_RANGE) || RedSmokeDanger(pSoldier->sGridNo, pSoldier->pathing.bLevel) )
	{
		pSoldier->aiData.usActionData = FindNearestUngassedLand( pSoldier );

		if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("get out of dangerous place (water, gas, bomb, red smoke)") );
			return( AI_ACTION_LEAVE_WATER_GAS );
		}

		if ( fAllowRunAwayFallback )
		{
			pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents( pSoldier );
			if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("found run away spot %d", pSoldier->aiData.usActionData) );
				return( AI_ACTION_RUN_AWAY );
			}

			if ( bInDeepWater || bInGasSpot )
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("Stuck in water/gas - set AI morale to MORALE_HOPELESS") );
				pSoldier->aiData.bAIMorale = MORALE_HOPELESS;
			}
		}
	}

	return( AI_ACTION_NONE );
}

static INT8 CivilianTryDrinkCanteen( SOLDIERTYPE *pSoldier, INT8 bInWater )
{
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[drink if low on breath]") );
	if ( pSoldier->CheckInitialAP() &&
		!bInWater &&
		pSoldier->IsMercBodyType() &&
		(pSoldier->bBreath < pSoldier->bBreathMax * 3 / 4 || pSoldier->bBreath < OKBREATH) &&
		(Chance((100 - 100 * pSoldier->bBreath / pSoldier->bBreathMax) * (100 - 100 * pSoldier->bBreath / pSoldier->bBreathMax) / 100) || pSoldier->bBreath < OKBREATH) &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_USED_CANTEEN) &&
		IsActionAffordable(pSoldier, AI_ACTION_DRINK_CANTEEN) &&
		FindCanteen(pSoldier) != NO_SLOT )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("drink from canteen") );
		return( AI_ACTION_DRINK_CANTEEN );
	}

	return( AI_ACTION_NONE );
}

static INT8 CivilianCowerOrFlee( SOLDIERTYPE *pSoldier, BOOLEAN fAllowRealtimeTimer, BOOLEAN *pfHandled )
{
	*pfHandled = FALSE;

	if ( pSoldier->ubBodyType == COW ||
		pSoldier->ubBodyType == CRIPPLECIV ||
		FindAIUsableObjClass(pSoldier, IC_WEAPON) != NO_SLOT )
	{
		return( AI_ACTION_NONE );
	}

	*pfHandled = TRUE;

	// cower in fear!!
	if ( pSoldier->flags.uiStatusFlags & SOLDIER_COWERING )
	{
		if ( !fAllowRealtimeTimer || gfTurnBasedAI || gTacticalStatus.fEnemyInSector ) // battle!
		{
			if ( pSoldier->aiData.bLastAction == AI_ACTION_COWER )
			{
				// do nothing
				pSoldier->aiData.usActionData = NOWHERE;
				return( AI_ACTION_NONE );
			}
			else
			{
				// set up next action to run away
				pSoldier->aiData.usNextActionData = FindSpotMaxDistFromOpponents( pSoldier );

				if ( !TileIsOutOfBounds(pSoldier->aiData.usNextActionData) )
				{
					pSoldier->aiData.bNextAction = AI_ACTION_RUN_AWAY;
					pSoldier->aiData.usActionData = ANIM_STAND;
					return( AI_ACTION_STOP_COWERING );
				}
				else
				{
					return( AI_ACTION_NONE );
				}
			}
		}
		else
		{
			if ( pSoldier->aiData.bNewSituation == NOT_NEW_SITUATION )
			{
				// stop cowering, not in battle, timer expired
				// we have to turn off whatever is necessary to stop status red...
				pSoldier->aiData.bAlertStatus = STATUS_GREEN;
				return( AI_ACTION_STOP_COWERING );
			}
			else
			{
				return( AI_ACTION_NONE );
			}
		}
	}
	else
	{
		if ( !fAllowRealtimeTimer || gfTurnBasedAI || gTacticalStatus.fEnemyInSector )
		{
			// battle - cower!!!
			pSoldier->aiData.usActionData = ANIM_CROUCH;
			return( AI_ACTION_COWER );
		}
		else // not in battle, cower for a certain length of time
		{
			pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
			pSoldier->aiData.usNextActionData = (UINT16)REALTIME_CIV_AI_DELAY;
			pSoldier->aiData.usActionData = ANIM_CROUCH;
			return( AI_ACTION_COWER );
		}
	}
}

static INT8 CivilianRunAwayOrTakeCover( SOLDIERTYPE *pSoldier, INT32 sClosestOpponent )
{
	INT32 iDummy;

	if ( pSoldier->aiData.bUnderFire ||
		(!TileIsOutOfBounds(sClosestOpponent) && PythSpacesAway(pSoldier->sGridNo, sClosestOpponent) < DAY_VISION_RANGE / 2) )
	{
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[civilians run away]") );

		// look for best place to RUN AWAY to (farthest from the closest threat)
		pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents( pSoldier );
		DebugAI( AI_MSG_INFO, pSoldier, String("found run away spot %d", pSoldier->aiData.usActionData) );
		if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
		{
			return( AI_ACTION_RUN_AWAY );
		}
		else if ( !pSoldier->SkipCoverCheck() && gfTurnBasedAI ) // only do in turnbased
		{
			// try to take cover
			pSoldier->aiData.bAIMorale = MORALE_WORRIED;
			pSoldier->aiData.usActionData = FindBestNearbyCover( pSoldier, &iDummy );

			if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
			{
				return( AI_ACTION_TAKE_COVER );
			}
		}
	}

	return( AI_ACTION_NONE );
}

INT8 CivilianDecideActionGreen( SOLDIERTYPE *pSoldier )
{
	INT32 iChance, iSneaky = 10;
	INT8 bInWater, bInDeepWater, bInGas;
	BOOLEAN fClimb;
	INT32 sClosestFriend;
	BOOLEAN fHandled = FALSE;
	INT8 bActionReturned;

	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("CivilianDecideActionGreen, orders = %d", pSoldier->aiData.bOrders) );
	DebugAI( AI_MSG_START, pSoldier, String("[Civilian Green]") );
	LogDecideInfo( pSoldier );

	pSoldier->bStealthMode = FALSE;
	pSoldier->bReverse = FALSE;
	pSoldier->bWeaponMode = WM_NORMAL;
	pSoldier->StopSeekReset();

	if ( pSoldier->bActionPoints <= 0 || pSoldier->IsUnconscious() )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("No action points - nothing to do!") );
		pSoldier->aiData.usActionData = NOWHERE;
		return( AI_ACTION_NONE );
	}

	gubNPCPathCount = 0;

	bActionReturned = CivilianHandleBoxingSpectatorOrRingExit( pSoldier, &fHandled );
	if ( fHandled )
	{
		return( bActionReturned );
	}

	bInDeepWater = DeepWater( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInWater = Water( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInGas = InGas( pSoldier, pSoldier->sGridNo );

	if ( pSoldier->flags.uiStatusFlags & SOLDIER_COWERING )
	{
		// everything's peaceful again, stop cowering!!
		pSoldier->aiData.usActionData = ANIM_STAND;
		DebugAI( AI_MSG_INFO, pSoldier, String("civilian: stop cowering") );
		return( AI_ACTION_STOP_COWERING );
	}

	bActionReturned = CivilianHandleNamedNPCOrAssassin( pSoldier, TRUE, &fHandled );
	if ( fHandled )
	{
		return( bActionReturned );
	}

	// if not in the way, do nothing most of the time
	// unless in water (could've started there), then we better swim to shore!
	if ( !bInDeepWater && PreRandom( 5 ) )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("civilian: not in deep water, nothing to do") );
		return( AI_ACTION_NONE );
	}

	bActionReturned = CivilianTryDrinkCanteen( pSoldier, bInWater );
	if ( bActionReturned != AI_ACTION_NONE )
	{
		return( bActionReturned );
	}

	// WAIT IF BEING BANDAGED
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Being bandaged]") );
	if ( AICheckIsBandaged(pSoldier) && !bInWater && !bInGas )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("ubServiceCount %d, wait", pSoldier->ubServiceCount) );
		return( AI_ACTION_NONE );
	}

	// POINT PATROL: move towards next point unless getting a bit winded
	if ( pSoldier->CheckInitialAP() &&
		pSoldier->aiData.bOrders == POINTPATROL &&
		pSoldier->bBreath >= 75 )
	{
		if ( PointPatrolAI(pSoldier) )
		{
			if ( !gfTurnBasedAI )
			{
				pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
				pSoldier->aiData.usNextActionData = RealtimeDelay( pSoldier );
			}
			DebugAI( AI_MSG_INFO, pSoldier, String("POINTPATROL: start point patrol") );
			return( AI_ACTION_POINT_PATROL );
		}
		else
		{
			gubNPCPathCount = 0;
		}
	}

	if ( pSoldier->CheckInitialAP() &&
		pSoldier->aiData.bOrders == RNDPTPATROL &&
		pSoldier->bBreath >= 75 )
	{
		if ( RandomPointPatrolAI(pSoldier) )
		{
			if ( !gfTurnBasedAI )
			{
				pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
				pSoldier->aiData.usNextActionData = RealtimeDelay( pSoldier );
			}
			DebugAI( AI_MSG_INFO, pSoldier, String("RNDPTPATROL: start point patrol") );
			return( AI_ACTION_POINT_PATROL );
		}
		else
		{
			gubNPCPathCount = 0;
		}
	}

	// WHEN LEFT IN WATER OR GAS, GO TO NEAREST REACHABLE SPOT OF UNGASSED LAND
	bActionReturned = CivilianLeaveWaterGasOrBomb( pSoldier, bInDeepWater, bInGas, bInGas, FALSE );
	if ( bActionReturned != AI_ACTION_NONE )
	{
		return( bActionReturned );
	}

	// REST IF RUNNING OUT OF BREATH
	if ( pSoldier->CheckInitialAP() &&
		pSoldier->bBreath < 75 &&
		!bInDeepWater &&
		!bInGas &&
		(pSoldier->bBreath < OKBREATH * 2 || Chance(100 - pSoldier->bBreath)) )
	{
		pSoldier->aiData.usActionData = NOWHERE;
		DebugAI( AI_MSG_INFO, pSoldier, String("low breath, rest") );
		return( AI_ACTION_NONE );
	}

	// RANDOM PATROL
	if ( !gubNPCPathCount && pSoldier->CheckInitialAP() )
	{
		iChance = 25 + pSoldier->aiData.bBypassToGreen;

		switch ( pSoldier->aiData.bOrders )
		{
		case STATIONARY:     iChance += -20; break;
		case ONGUARD:        iChance += -15; break;
		case ONCALL:                         break;
		case CLOSEPATROL:    iChance += +15; break;
		case RNDPTPATROL:
		case POINTPATROL:    iChance = 0;    break;
		case FARPATROL:      iChance += +25; break;
		case SEEKENEMY:      iChance += -10; break;
		}

		switch ( pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:      iChance += -10;                break;
		case BRAVESOLO:      iChance +=   5;                break;
		case BRAVEAID:                                      break;
		case CUNNINGSOLO:    iChance +=   5; iSneaky += 10; break;
		case CUNNINGAID:                     iSneaky +=  5; break;
		case AGGRESSIVE:     iChance +=  10; iSneaky += -5; break;
		case ATTACKSLAYONLY: iChance +=  10; iSneaky += -5; break;
		}

		if ( pSoldier->stats.bLifeMax > 0 )
			iChance = iChance * pSoldier->stats.bLife / pSoldier->stats.bLifeMax;

		iChance = iChance * pSoldier->bBreath / 100;

		if ( pSoldier->aiData.bOrders == STATIONARY )
		{
			iChance = 0;
		}

		if ( bInDeepWater || ((INT16)PreRandom(100) < iChance) )
		{
			pSoldier->aiData.usActionData = RandDestWithinRange( pSoldier );

			if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
			{
				pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( pSoldier, pSoldier->aiData.usActionData, AI_ACTION_RANDOM_PATROL );
			}

			if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
			{
				if ( !gfTurnBasedAI )
				{
					pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
					pSoldier->aiData.usNextActionData = RealtimeDelay( pSoldier );
				}
				DebugAI( AI_MSG_INFO, pSoldier, String("civilian decided to start random patrol") );
				return( AI_ACTION_RANDOM_PATROL );
			}
		}
	}

	// SEEK FRIEND IN TROUBLE
	if ( !gubNPCPathCount && pSoldier->CheckInitialAP() )
	{
		sClosestFriend = ClosestReachableFriendInTrouble( pSoldier, &fClimb );

		if ( !TileIsOutOfBounds(sClosestFriend) )
		{
			iChance = 80 - PythSpacesAway( pSoldier->sGridNo, sClosestFriend );
			iSneaky = 10;

			switch ( pSoldier->aiData.bOrders )
			{
			case STATIONARY:     iChance += -20; break;
			case ONGUARD:        iChance += -15; break;
			case ONCALL:         iChance +=  20; break;
			case CLOSEPATROL:    iChance += -10; break;
			case RNDPTPATROL:
			case POINTPATROL:    iChance += -10; break;
			case FARPATROL:                      break;
			case SEEKENEMY:      iChance +=  10; break;
			}

			switch ( pSoldier->aiData.bAttitude )
			{
			case DEFENSIVE:      iChance += -10; iSneaky +=  15; break;
			case BRAVESOLO:                                      break;
			case BRAVEAID:       iChance +=  20; iSneaky += -10; break;
			case CUNNINGSOLO:                    iSneaky +=  30; break;
			case CUNNINGAID:     iChance +=  20; iSneaky +=  20; break;
			case AGGRESSIVE:     iChance += -20; iSneaky += -20; break;
			case ATTACKSLAYONLY: iChance += -20; iSneaky += -20; break;
			}

			iChance -= (100 - pSoldier->bBreath);

			if ( pSoldier->aiData.bOrders == STATIONARY )
			{
				iChance = 0;
			}

			if ( (INT16)PreRandom(100) < iChance )
			{
				pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( pSoldier, sClosestFriend, AI_ACTION_SEEK_FRIEND );

				if ( FindBombNearby(pSoldier, pSoldier->aiData.usActionData, BOMB_DETECTION_RANGE) )
				{
					pSoldier->aiData.usActionData = NOWHERE;
				}

				if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
				{
					if ( fClimb )
					{
						if ( pSoldier->sGridNo == sClosestFriend )
						{
							if ( IsActionAffordable(pSoldier, AI_ACTION_CLIMB_ROOF) )
							{
								return( AI_ACTION_CLIMB_ROOF );
							}
						}
						else
						{
							pSoldier->aiData.usActionData = sClosestFriend;
							return( AI_ACTION_MOVE_TO_CLIMB );
						}
					}
					else
					{
						if ( !gfTurnBasedAI )
						{
							pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
							pSoldier->aiData.usNextActionData = (UINT16)REALTIME_CIV_AI_DELAY;
						}
						return( AI_ACTION_SEEK_FRIEND );
					}
				}
			}
		}
	}

	// SEEK FRIEND: friendly visit
	if ( !gubNPCPathCount && pSoldier->CheckInitialAP() )
	{
		iChance = 25 + pSoldier->aiData.bBypassToGreen;

		switch ( pSoldier->aiData.bOrders )
		{
		case STATIONARY:     iChance += -20; break;
		case ONGUARD:        iChance += -15; break;
		case ONCALL:                         break;
		case CLOSEPATROL:    iChance += +10; break;
		case RNDPTPATROL:
		case POINTPATROL:    iChance  = -10; break;
		case FARPATROL:      iChance += +20; break;
		case SEEKENEMY:      iChance += -10; break;
		}

		switch ( pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:                    break;
		case BRAVESOLO:      iChance /= 2; break;
		case BRAVEAID:       iChance += 10; break;
		case CUNNINGSOLO:    iChance /= 2; break;
		case CUNNINGAID:     iChance += 10; break;
		case AGGRESSIVE:                   break;
		case ATTACKSLAYONLY:               break;
		}

		if ( pSoldier->stats.bLifeMax > 0 )
			iChance = iChance * pSoldier->stats.bLife / pSoldier->stats.bLifeMax;

		iChance = iChance * pSoldier->bBreath / 100;

		if ( pSoldier->aiData.bOrders == STATIONARY )
		{
			iChance = 0;
		}

		if ( (INT16)PreRandom(100) < iChance )
		{
			if ( RandomFriendWithin(pSoldier) )
			{
				if ( pSoldier->aiData.usActionData == GoAsFarAsPossibleTowards(pSoldier, pSoldier->aiData.usActionData, AI_ACTION_SEEK_FRIEND) )
				{
					if ( !gfTurnBasedAI )
					{
						pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
						pSoldier->aiData.usNextActionData = (UINT16)REALTIME_CIV_AI_DELAY;
					}
					DebugAI( AI_MSG_INFO, pSoldier, String("civilian decided to visit friend") );
					return( AI_ACTION_SEEK_FRIEND );
				}
			}
		}
	}

	// LOOK AROUND: determine %chance to turn in place
	if ( pSoldier->CheckInitialAP() &&
		GetAPsToLook(pSoldier) <= pSoldier->bActionPoints )
	{
		if ( pSoldier->aiData.bLastAction != AI_ACTION_CHANGE_FACING )
		{
			iChance = 25 + pSoldier->aiData.bBypassToGreen;

			if ( pSoldier->aiData.bOrders == STATIONARY )
				iChance += 25;

			if ( pSoldier->aiData.bOrders == ONGUARD )
				iChance += 20;

			if ( pSoldier->aiData.bAttitude == DEFENSIVE )
				iChance += 25;

			if ( pSoldier->pathing.bLevel > 0 )
				iChance += 25;

			if ( PTR_PRONE )
				iChance /= 2;

			if ( Chance(iChance) )
			{
				do
				{
					if ( (pSoldier->aiData.bDominantDir >= 0) && (pSoldier->aiData.bDominantDir <= 8) &&
						(pSoldier->ubDirection != pSoldier->aiData.bDominantDir) && PreRandom(2) )
					{
						pSoldier->aiData.usActionData = pSoldier->aiData.bDominantDir;
					}
					else
					{
						INT32 iNoiseValue;
						BOOLEAN fNoiseClimb;
						BOOLEAN fNoiseReachable;
						INT32 sNoiseGridNo = MostImportantNoiseHeard( pSoldier, &iNoiseValue, &fNoiseClimb, &fNoiseReachable );

						if ( TileIsOutOfBounds(sNoiseGridNo) || pSoldier->ubDirection == AIDirection(pSoldier->sGridNo, sNoiseGridNo) )
						{
							pSoldier->aiData.usActionData = PreRandom( 8 );
						}
						else
						{
							pSoldier->aiData.usActionData = AIDirection( pSoldier->sGridNo, sNoiseGridNo );
						}
					}
				} while ( pSoldier->aiData.usActionData == pSoldier->ubDirection );

				if ( pSoldier->InternalIsValidStance((INT8)pSoldier->aiData.usActionData, gAnimControl[pSoldier->usAnimState].ubEndHeight) )
				{
					if ( !gfTurnBasedAI )
					{
						pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
						pSoldier->aiData.usNextActionData = RealtimeDelay( pSoldier );
					}
					DebugAI( AI_MSG_INFO, pSoldier, String("decided to turn") );
					return( AI_ACTION_CHANGE_FACING );
				}
			}
		}
	}

	pSoldier->aiData.usActionData = NOWHERE;
	DebugAI( AI_MSG_INFO, pSoldier, String("end of Civilian Green AI: nothing to do") );
	return( AI_ACTION_NONE );
}

INT8 CivilianDecideActionYellow( SOLDIERTYPE *pSoldier )
{
	INT32 iDummy;
	UINT8 ubNoiseDir;
	INT32 sNoiseGridNo;
	INT32 iNoiseValue;
	INT32 iChance, iSneaky;
	INT32 sClosestFriend;
	BOOLEAN fClimb;
	BOOLEAN fReachable;
	INT8 bInWater, bInDeepWater, bInGas;
	BOOLEAN fHandled = FALSE;
	INT8 bActionReturned;

	DebugAI( AI_MSG_START, pSoldier, String("[Civilian Yellow]") );
	LogDecideInfo( pSoldier );

	pSoldier->bStealthMode = FALSE;
	pSoldier->bReverse = FALSE;
	pSoldier->bWeaponMode = WM_NORMAL;
	pSoldier->StopSeekReset();

	if ( pSoldier->bActionPoints <= 0 || pSoldier->IsUnconscious() )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("No action points - nothing to do!") );
		pSoldier->aiData.usActionData = NOWHERE;
		return( AI_ACTION_NONE );
	}

	bInWater = Water( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInDeepWater = DeepWater( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInGas = InGas( pSoldier, pSoldier->sGridNo );

	if ( pSoldier->flags.uiStatusFlags & SOLDIER_COWERING )
	{
		pSoldier->aiData.usActionData = ANIM_STAND;
		return( AI_ACTION_STOP_COWERING );
	}

	bActionReturned = CivilianHandleNamedNPCOrAssassin( pSoldier, FALSE, &fHandled );
	if ( fHandled )
	{
		return( bActionReturned );
	}

	bActionReturned = CivilianLeaveWaterGasOrBomb( pSoldier, bInDeepWater, bInGas, bInGas, FALSE );
	if ( bActionReturned != AI_ACTION_NONE )
	{
		return( bActionReturned );
	}

	bActionReturned = CivilianTryDrinkCanteen( pSoldier, bInWater );
	if ( bActionReturned != AI_ACTION_NONE )
	{
		return( bActionReturned );
	}

	// REST IF RUNNING OUT OF BREATH
	if ( pSoldier->CheckInitialAP() &&
		pSoldier->bBreath < OKBREATH * 2 &&
		!pSoldier->MercInWater() )
	{
		pSoldier->aiData.usActionData = NOWHERE;
		return( AI_ACTION_NONE );
	}

	// WAIT IF BEING BANDAGED
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Being bandaged]") );
	if ( AICheckIsBandaged(pSoldier) && !bInWater && !bInGas )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("ubServiceCount %d, wait", pSoldier->ubServiceCount) );
		return( AI_ACTION_NONE );
	}

	sNoiseGridNo = MostImportantNoiseHeard( pSoldier, &iNoiseValue, &fClimb, &fReachable );
	DebugAI( AI_MSG_INFO, pSoldier, String("MostImportantNoiseHeard gridno %d iNoiseValue %d, fClimb %d fReachable %d", sNoiseGridNo, iNoiseValue, fClimb, fReachable) );

	if ( TileIsOutOfBounds(sNoiseGridNo) )
	{
		return( AI_ACTION_NONE );
	}

	// LOOK AROUND TOWARD NOISE
	ubNoiseDir = AIDirection( pSoldier->sGridNo, sNoiseGridNo );

	if ( GetAPsToLook(pSoldier) <= pSoldier->bActionPoints )
	{
		if ( (pSoldier->ubDirection != ubNoiseDir) && PythSpacesAway(pSoldier->sGridNo, sNoiseGridNo) <= pSoldier->GetMaxDistanceVisible(sNoiseGridNo) )
		{
			if ( (pSoldier->aiData.bOrders == STATIONARY) || (pSoldier->aiData.bOrders == ONGUARD) )
				iChance = 50;
			else
				iChance = 25;

			if ( pSoldier->aiData.bAttitude == DEFENSIVE )
				iChance += 15;

			if ( (INT16)PreRandom(100) < iChance && pSoldier->InternalIsValidStance(ubNoiseDir, gAnimControl[pSoldier->usAnimState].ubEndHeight) )
			{
				pSoldier->aiData.usActionData = ubNoiseDir;
				return( AI_ACTION_CHANGE_FACING );
			}
		}
	}

	// ADB: Eldin is the only neutral civilian who should be seeking out noises (museum curator / night watchman).
	if ( pSoldier->ubProfile == ELDIN )
	{
		if ( fReachable && !fClimb && !gfTurnBasedAI && PythSpacesAway(pSoldier->sGridNo, sNoiseGridNo) < 5 )
		{
			if ( LOS_Virtual(pSoldier, sNoiseGridNo, pSoldier->pathing.bLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
			{
				fReachable = FALSE;
				pSoldier->aiData.sNoiseGridno = NOWHERE;
				pSoldier->aiData.ubNoiseVolume = 0;
			}
		}

		if ( fReachable )
		{
			iChance = 95 + (iNoiseValue / 3);
			iSneaky = 30;

			switch ( pSoldier->aiData.bOrders )
			{
			case STATIONARY:     iChance += -20; break;
			case ONGUARD:        iChance += -15; break;
			case ONCALL:                         break;
			case CLOSEPATROL:    iChance += -10; break;
			case RNDPTPATROL:
			case POINTPATROL:                    break;
			case FARPATROL:      iChance +=  10; break;
			case SEEKENEMY:      iChance +=  25; break;
			}

			switch ( pSoldier->aiData.bAttitude )
			{
			case DEFENSIVE:      iChance += -10; iSneaky +=  15; break;
			case BRAVESOLO:      iChance +=  10;                 break;
			case BRAVEAID:       iChance +=   5;                 break;
			case CUNNINGSOLO:    iChance +=   5; iSneaky +=  30; break;
			case CUNNINGAID:                     iSneaky +=  30; break;
			case AGGRESSIVE:     iChance +=  20; iSneaky += -10; break;
			case ATTACKSLAYONLY: iChance +=  20; iSneaky += -10; break;
			}

			iChance -= (100 - pSoldier->bBreath);

			if ( pSoldier->aiData.bOrders == STATIONARY )
			{
				iChance = 0;
			}

			if ( (INT16)PreRandom(100) < iChance )
			{
				pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( pSoldier, sNoiseGridNo, AI_ACTION_SEEK_NOISE );

				if ( FindBombNearby(pSoldier, pSoldier->aiData.usActionData, BOMB_DETECTION_RANGE) )
				{
					pSoldier->aiData.usActionData = NOWHERE;
				}

				if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
				{
					if ( fClimb )
					{
						if ( pSoldier->sGridNo == sNoiseGridNo )
						{
							if ( IsActionAffordable(pSoldier, pSoldier->aiData.bAction) )
							{
								return( AI_ACTION_CLIMB_ROOF );
							}
							else if ( gfTurnBasedAI && pSoldier->bActionPoints < pSoldier->bInitialActionPoints )
							{
								return( AI_ACTION_NONE );
							}
						}
						else
						{
							pSoldier->aiData.usActionData = sNoiseGridNo;
							return( AI_ACTION_MOVE_TO_CLIMB );
						}
					}
					else
					{
						return( AI_ACTION_SEEK_NOISE );
					}
				}
			}
		}

		// Eldin: seek friend or take cover
		sClosestFriend = ClosestReachableFriendInTrouble( pSoldier, &fClimb );
		if ( !TileIsOutOfBounds(sClosestFriend) )
		{
			iChance = 80 - SpacesAway( pSoldier->sGridNo, sClosestFriend );
			iChance -= (100 - pSoldier->bBreath);
			if ( pSoldier->aiData.bOrders == STATIONARY )
			{
				iChance = 0;
			}
			if ( (INT16)PreRandom(100) < iChance )
			{
				pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( pSoldier, sClosestFriend, AI_ACTION_SEEK_FRIEND );
				if ( FindBombNearby(pSoldier, pSoldier->aiData.usActionData, BOMB_DETECTION_RANGE) )
				{
					pSoldier->aiData.usActionData = NOWHERE;
				}
				if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
				{
					return( AI_ACTION_SEEK_FRIEND );
				}
			}
		}

		if ( gfTurnBasedAI && !pSoldier->SkipCoverCheck() && pSoldier->CheckInitialAP() )
		{
			iChance = 25 - (100 - pSoldier->bBreath);
			if ( (INT16)PreRandom(100) < iChance )
			{
				pSoldier->aiData.bAIMorale = CalcMorale( pSoldier );
				pSoldier->aiData.usActionData = FindBestNearbyCover( pSoldier, &iDummy );
				if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
				{
					return( AI_ACTION_TAKE_COVER );
				}
			}
		}
	}

	// SWITCH TO GREEN: act as if nothing was wrong
	if ( (INT16)PreRandom(100) < 50 )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("nothing to do, switch to green") );
		pSoldier->aiData.bBypassToGreen = 15;
		return( CivilianDecideActionGreen(pSoldier) );
	}

	pSoldier->aiData.usActionData = NOWHERE;
	return( AI_ACTION_NONE );
}

INT8 CivilianDecideActionRed( SOLDIERTYPE *pSoldier )
{
	INT8 bInWater, bInDeepWater, bInGas, bInGasSpot;
	UINT8 ubCanMove;
	INT32 sClosestOpponent = NOWHERE;
	INT32 sClosestNoise = NOWHERE;
	BOOLEAN fHandled = FALSE;
	INT8 bActionReturned;

	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("CivilianDecideActionRed: soldier orders = %d", pSoldier->aiData.bOrders) );
	DebugAI( AI_MSG_START, pSoldier, String("[Civilian Red]") );
	LogDecideInfo( pSoldier );

	pSoldier->bWeaponMode = WM_NORMAL;
	pSoldier->bStealthMode = FALSE;
	pSoldier->bReverse = FALSE;
	pSoldier->StopSeekReset();

	if ( pSoldier->bActionPoints <= 0 || pSoldier->IsUnconscious() )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("No action points - nothing to do!") );
		pSoldier->aiData.usActionData = NOWHERE;
		return( AI_ACTION_NONE );
	}

	sClosestNoise = MostImportantNoiseHeard( pSoldier, NULL, NULL, NULL );
	sClosestOpponent = ClosestKnownOpponent( pSoldier, NULL, NULL );
	ubCanMove = (pSoldier->bActionPoints >= MinPtsToMove(pSoldier));

	bInWater = Water( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInDeepWater = WaterTooDeepForAttacks( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInGas = InGas( pSoldier, pSoldier->sGridNo );
	bInGasSpot = InGasSpot( pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel );
	pSoldier->aiData.bAIMorale = CalcMorale( pSoldier );

	if ( (bInGas || InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, FALSE)) && WearGasMaskIfAvailable(pSoldier) )
	{
		bInGas = InGas( pSoldier, pSoldier->sGridNo );
		bInGasSpot = InGasSpot( pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel );
	}

	// Leave water/gas/bomb first if able to move
	if ( ubCanMove )
	{
		bActionReturned = CivilianLeaveWaterGasOrBomb( pSoldier, bInDeepWater, bInGas, bInGasSpot, TRUE );
		if ( bActionReturned != AI_ACTION_NONE )
		{
			return( bActionReturned );
		}
	}

	// Unarmed non-cow/non-cripple civilians cower or flee
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Civilian AI]") );
	bActionReturned = CivilianCowerOrFlee( pSoldier, TRUE, &fHandled );
	if ( fHandled )
	{
		return( bActionReturned );
	}

	// Low breath: rest or run away
	if ( pSoldier->bBreath < OKBREATH * 2 && !bInWater )
	{
		if ( pSoldier->bBreath < OKBREATH && ubCanMove )
		{
			pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents( pSoldier );
			if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
			{
				return( AI_ACTION_RUN_AWAY );
			}
			pSoldier->aiData.bAIMorale = MORALE_HOPELESS;
		}
	}

	// Civilians under fire or near known opponent run away or take cover
	bActionReturned = CivilianRunAwayOrTakeCover( pSoldier, sClosestOpponent );
	if ( bActionReturned != AI_ACTION_NONE )
	{
		return( bActionReturned );
	}

	// Switch back to Yellow/Green if peaceful and no known opponent
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[switch to green]") );
	if ( pSoldier->aiData.bAlertStatus != STATUS_BLACK &&
		!pSoldier->aiData.bUnderFire &&
		!pSoldier->bBlindedCounter &&
		// sevenfm_AI: early-exit query
		!AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE / 2) &&
		ubCanMove &&
		(!gfTurnBasedAI || pSoldier->bActionPoints == pSoldier->bInitialActionPoints) &&
		TileIsOutOfBounds(sClosestOpponent) &&
		!CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) )
	{
		if ( pSoldier->bBleeding > MIN_BLEEDING_THRESHOLD )
		{
			pSoldier->bBleeding = max( 0, pSoldier->bBleeding - (pSoldier->bActionPoints / 2) );
			pSoldier->bPoisonBleeding = max( 0, pSoldier->bPoisonBleeding - max(0, pSoldier->bBleeding - (pSoldier->bActionPoints / 2)) );
			return( AI_ACTION_NONE );
		}

		pSoldier->aiData.bBypassToGreen = 30;
		if ( !TileIsOutOfBounds(sClosestNoise) )
			return( CivilianDecideActionYellow(pSoldier) );
		else
			return( CivilianDecideActionGreen(pSoldier) );
	}

	pSoldier->aiData.usActionData = NOWHERE;
	return( AI_ACTION_NONE );
}

INT8 CivilianDecideActionBlack( SOLDIERTYPE *pSoldier )
{
	INT8 bInWater, bInDeepWater, bInGas, bInGasSpot;
	UINT8 ubCanMove;
	INT32 sClosestOpponent = NOWHERE;
	INT32 sClosestPossiblySeenOpponent = NOWHERE;
	BOOLEAN fHandled = FALSE;
	INT8 bActionReturned;

	DebugAI( AI_MSG_START, pSoldier, String("[Civilian Black]") );
	LogDecideInfo( pSoldier );

	pSoldier->bWeaponMode = WM_NORMAL;
	pSoldier->bStealthMode = FALSE;
	pSoldier->bReverse = FALSE;
	pSoldier->StopSeekReset();

	if ( pSoldier->bActionPoints <= 0 || pSoldier->IsUnconscious() )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("No action points - nothing to do") );
		pSoldier->aiData.usActionData = NOWHERE;
		return( AI_ACTION_NONE );
	}

	sClosestOpponent = ClosestKnownOpponent( pSoldier, NULL, NULL );
	sClosestPossiblySeenOpponent = ClosestPossiblySeenOpponent( pSoldier, NULL, NULL );
	ubCanMove = (pSoldier->bActionPoints >= MinPtsToMove(pSoldier));

	bInWater = Water( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInDeepWater = WaterTooDeepForAttacks( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	bInGas = InGas( pSoldier, pSoldier->sGridNo );
	bInGasSpot = InGasSpot( pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel );
	pSoldier->aiData.bAIMorale = CalcMorale( pSoldier );

	if ( (bInGas || InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, FALSE)) && WearGasMaskIfAvailable(pSoldier) )
	{
		bInGas = InGas( pSoldier, pSoldier->sGridNo );
		bInGasSpot = InGasSpot( pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel );
	}

	if ( ubCanMove )
	{
		bActionReturned = CivilianLeaveWaterGasOrBomb( pSoldier, bInDeepWater, bInGas, bInGasSpot, TRUE );
		if ( bActionReturned != AI_ACTION_NONE )
		{
			return( bActionReturned );
		}
	}

	if ( pSoldier->bBreath < OKBREATH )
	{
		if ( ubCanMove )
		{
			pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents( pSoldier );
			if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
			{
				return( AI_ACTION_RUN_AWAY );
			}
		}
		pSoldier->aiData.bAIMorale = MORALE_HOPELESS;
	}

	// Unarmed non-cow/non-cripple civilians cower or flee
	bActionReturned = CivilianCowerOrFlee( pSoldier, FALSE, &fHandled );
	if ( fHandled )
	{
		return( bActionReturned );
	}

	// Cows, cripples, or neutral armed civilians flee/take cover instead of fighting
	bActionReturned = CivilianRunAwayOrTakeCover( pSoldier, sClosestOpponent );
	if ( bActionReturned != AI_ACTION_NONE )
	{
		return( bActionReturned );
	}

	// Turn to face closest known opponent if idle
	if ( !(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_THREAT) &&
		pSoldier->bActionPoints >= GetAPsToLook(pSoldier) &&
		(pSoldier->aiData.bAIMorale > MORALE_HOPELESS || ubCanMove) &&
		!TileIsOutOfBounds(sClosestPossiblySeenOpponent) )
	{
		INT8 bDirection = AIDirection( pSoldier->sGridNo, sClosestPossiblySeenOpponent );
		if ( pSoldier->ubDirection != bDirection &&
			pSoldier->InternalIsValidStance(bDirection, gAnimControl[pSoldier->usAnimState].ubEndHeight) )
		{
			pSoldier->aiData.usActionData = bDirection;
			pSoldier->aiData.bNextAction = AI_ACTION_NONE;
			pSoldier->aiData.usNextActionData = 0;
			pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_THREAT;
			return( AI_ACTION_CHANGE_FACING );
		}
	}

	pSoldier->aiData.usActionData = NOWHERE;
	return( AI_ACTION_NONE );
}
