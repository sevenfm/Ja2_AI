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
	#include "pathai.h"
	#include "Render Fun.h"
	#include "Boxing.h"
	#include "Soldier macros.h"
	#include "Buildings.h"
	#include "GameSettings.h"
	#include "SkillCheck.h"

// sevenfm_AI: extracted boxing-only AI decision logic from TacticalAI/DecideAction.cpp

static INT8 DecideActionBoxerEnteringRing( SOLDIERTYPE *pSoldier )
{
	//DBrot: More Rooms
	//UINT8 ubRoom;
	UINT16 usRoom;
	INT32 sDesiredMercLoc;
	UINT8 ubDesiredMercDir;

	// boxer, should move into ring!
	if ( InARoom( pSoldier->sGridNo, &usRoom ) )
	{
		if ( usRoom == BOXING_RING )
		{
			// look towards nearest player
			sDesiredMercLoc = ClosestPC( pSoldier, NULL );

			if ( !TileIsOutOfBounds( sDesiredMercLoc ) )
			{
				// see if we are facing this person
				ubDesiredMercDir = AIDirection( pSoldier->sGridNo, sDesiredMercLoc );

				// if not already facing in that direction,
				if ( pSoldier->ubDirection != ubDesiredMercDir && pSoldier->InternalIsValidStance( ubDesiredMercDir, gAnimControl[ pSoldier->usAnimState ].ubEndHeight ) )
				{
					pSoldier->aiData.usActionData = ubDesiredMercDir;
					return( AI_ACTION_CHANGE_FACING );
				}
			}
			return( AI_ACTION_ABSOLUTELY_NONE );
		}
		else
		{
			// move to starting spot
			pSoldier->aiData.usActionData = FindClosestBoxingRingSpot( pSoldier, TRUE );
			return( AI_ACTION_GET_CLOSER );
		}
	}

	return( AI_ACTION_ABSOLUTELY_NONE );
}

static INT8 BoxerEvaluateAndExecutePunch( SOLDIERTYPE *pSoldier )
{
	ATTACKTYPE BestStab;
	INT8 bWeaponIn;
	INT16 ubMinAPCost;

	memset( &BestStab, 0, sizeof( BestStab ) );
	BestStab.ubPossible = FALSE;

	pSoldier->bAimShotLocation = AIM_SHOT_RANDOM;
	pSoldier->bAimMeleeLocation = AIM_SHOT_RANDOM;

	bWeaponIn = FindAIUsableObjClass( pSoldier, IC_PUNCH );
	if ( bWeaponIn == NO_SLOT ) // if no punch-type weapon found, just calculate it with empty hands
	{
		bWeaponIn = FindEmptySlotWithin( pSoldier, HANDPOS, NUM_INV_SLOTS );
		DebugAI( AI_MSG_INFO, pSoldier, String("No weapon for punch attack") );
	}
	if ( bWeaponIn != NO_SLOT )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("Found slot with punch weapon %d item %d", bWeaponIn, pSoldier->inv[bWeaponIn].usItem) );

		BestStab.bWeaponIn = bWeaponIn;
		// if it's in his holster, swap it into his hand temporarily
		if ( bWeaponIn != HANDPOS )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket before punch check") );
			RearrangePocket( pSoldier, HANDPOS, bWeaponIn, TEMPORARILY );
		}

		// get the minimum cost to attack with punch
		ubMinAPCost = MinAPsToAttack( pSoldier, pSoldier->sLastTarget, DONTADDTURNCOST, 0, 0 );
		DebugAI( AI_MSG_INFO, pSoldier, String("min AP to stab %d", ubMinAPCost) );

		// if we can afford the minimum AP cost to punch
		if ( pSoldier->bActionPoints >= ubMinAPCost )
		{
			// then look around for a worthy target (which sets BestStab.ubPossible)
			CalcBestStab( pSoldier, &BestStab, FALSE );

			if ( BestStab.ubPossible )
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("stab possible %d target %d opponent %d cth %d AP cost %d", BestStab.ubPossible, BestStab.sTarget, BestStab.ubOpponent, BestStab.ubChanceToReallyHit, BestStab.ubAPCost) );

				INT32 sAttackDist = PythSpacesAway( pSoldier->sGridNo, BestStab.sTarget );
				INT32 sMaxStabAttackDist = DAY_VISION_RANGE / 8;
				// sevenfm: limit HTH attacks when target is not very close
				if ( sAttackDist > sMaxStabAttackDist )
				{
					BestStab.iAttackValue = BestStab.iAttackValue * sMaxStabAttackDist / sAttackDist;
				}

				// if we are not specialized, reduce the attack attractiveness generally
				if ( !HAS_SKILL_TRAIT(pSoldier, MARTIAL_ARTS_NT) )
				{
					BestStab.iAttackValue /= 4;
				}
				else
				{
					// if too far and not having APs for at least 2 hits
					if ( (CalcTotalAPsToAttack(pSoldier, BestStab.sTarget, ADDTURNCOST, 0) + ApsToPunch(pSoldier)) > pSoldier->bActionPoints )
					{
						BestStab.iAttackValue /= 2;
					}
				}

				// now we KNOW FOR SURE that we will do something (stab, at least)
				NPCDoesAct( pSoldier );
				DebugAI( AI_MSG_INFO, pSoldier, String("NPC decided to punch") );
			}
			else
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("punching not possible") );
			}
		}

		// if it was in his holster, swap it back into his holster for now
		if ( bWeaponIn != HANDPOS )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket after punch check") );
			RearrangePocket( pSoldier, HANDPOS, bWeaponIn, TEMPORARILY );
		}
	}

	// cautious boxer approach, reserve AP for two attacks (only if not attacking from the back)
	if ( BestStab.ubPossible &&
		SpacesAway(pSoldier->sGridNo, BestStab.sTarget) > 2 &&
		BestStab.ubOpponent != NOBODY &&
		MercPtrs[BestStab.ubOpponent] &&
		AIDirection(pSoldier->sGridNo, MercPtrs[BestStab.ubOpponent]->sGridNo) != MercPtrs[BestStab.ubOpponent]->ubDirection &&
		AIDirection(pSoldier->sGridNo, MercPtrs[BestStab.ubOpponent]->sGridNo) != gOneCDirection[MercPtrs[BestStab.ubOpponent]->ubDirection] &&
		AIDirection(pSoldier->sGridNo, MercPtrs[BestStab.ubOpponent]->sGridNo) != gOneCCDirection[MercPtrs[BestStab.ubOpponent]->ubDirection] &&
		pSoldier->bInitialActionPoints >= 2 * MinAPsToAttack(pSoldier, pSoldier->sLastTarget, FALSE, 0, 0) + APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK] &&
		pSoldier->bActionPoints < BestStab.ubAPCost + MinAPsToAttack(pSoldier, pSoldier->sLastTarget, FALSE, 0, 0) )
	{
		BestStab.ubPossible = FALSE;
		DebugAI( AI_MSG_INFO, pSoldier, String("boxer cannot reserve APs for second attack - disable stab attack") );
	}

	// boxer should not attack dying/unconscious opponent
	if ( BestStab.ubPossible &&
		BestStab.ubOpponent != NOBODY &&
		MercPtrs[BestStab.ubOpponent] &&
		(MercPtrs[BestStab.ubOpponent]->stats.bLife < OKLIFE || MercPtrs[BestStab.ubOpponent]->IsUnconscious()) )
	{
		BestStab.ubPossible = FALSE;
		DebugAI( AI_MSG_INFO, pSoldier, String("boxer should not attack dying/unconscious target - disable stab attack") );
	}

	// try to avoid frontal attack
	if ( BestStab.ubPossible &&
		SpacesAway(pSoldier->sGridNo, BestStab.sTarget) > 1 &&
		BestStab.ubOpponent != NOBODY &&
		MercPtrs[BestStab.ubOpponent] &&
		MercPtrs[BestStab.ubOpponent]->AnimEndHeight() == ANIM_STAND &&
		MercPtrs[BestStab.ubOpponent]->bActionPoints > 0 &&
		Chance(EffectiveAgility(MercPtrs[BestStab.ubOpponent], FALSE) * (100 + MercPtrs[BestStab.ubOpponent]->bBreath) * EffectiveWisdom(pSoldier) / (100 * 200)) )
	{
		// find closest spot around opponent, avoid front direction
		UINT8 ubMovementCost;
		INT32 sTempGridNo;
		UINT8 ubDirection;
		INT32 sPathCost = 0;
		INT32 sBestSpot = NOWHERE;
		INT32 sBestPathCost = 0;

		for ( ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++ )
		{
			sTempGridNo = NewGridNo( BestStab.sTarget, DirectionInc(ubDirection) );

			if ( sTempGridNo != BestStab.sTarget )
			{
				ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][pSoldier->pathing.bLevel];
				UINT16 usTempRoom;

				// sevenfm_AI: keep AI boxer inside BOXING_RING when flanking so it cannot step out and trigger disqualification
				if ( ubMovementCost < TRAVELCOST_BLOCKED &&
					InARoom( sTempGridNo, &usTempRoom ) && usTempRoom == BOXING_RING &&
					NewOKDestination(pSoldier, sTempGridNo, FALSE, pSoldier->pathing.bLevel) &&
					AIDirection(BestStab.sTarget, sTempGridNo) != MercPtrs[BestStab.ubOpponent]->ubDirection )
				{
					sPathCost = PlotPath( pSoldier, sTempGridNo, FALSE, FALSE, FALSE, DetermineMovementMode(pSoldier, AI_ACTION_GET_CLOSER), pSoldier->bStealthMode, pSoldier->bReverse, 0 );
					// sevenfm_AI: ignore unreachable tiles (PlotPath returns 0) and compare against sBestPathCost
					if ( sPathCost > 0 && (TileIsOutOfBounds(sBestSpot) || sPathCost < sBestPathCost) )
					{
						sBestSpot = sTempGridNo;
						sBestPathCost = sPathCost;
					}
				}
			}
		}

		// sevenfm_AI: use sBestPathCost (cost to sBestSpot) instead of last loop iteration's sPathCost
		if ( !TileIsOutOfBounds(sBestSpot) &&
			pSoldier->bActionPoints >= sBestPathCost + GetAPsToLook(pSoldier) + MinAPsToAttack(pSoldier, pSoldier->sLastTarget, FALSE, 0, 0) )
		{
			pSoldier->aiData.usActionData = sBestSpot;
			DebugAI( AI_MSG_INFO, pSoldier, String("boxer: get closer to opponent, avoid front direction") );
			return( AI_ACTION_GET_CLOSER );
		}
	}

	if ( !BestStab.ubPossible )
	{
		return( AI_ACTION_NONE );
	}

	// Prepare punch attack
	pSoldier->aiData.bAimTime = BestStab.ubAimTime;
	pSoldier->bScopeMode = BestStab.bScopeMode;
	pSoldier->bDoBurst = 0;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Prepare knife attack]") );

	// sevenfm: dynamically decide stab location
	if ( BestStab.ubOpponent != NOBODY && MercPtrs[BestStab.ubOpponent] && MercPtrs[BestStab.ubOpponent]->IsMercBodyType() )
	{
		UINT32 uiRoll;
		UINT8 ubChanceHead = 0;
		UINT8 ubChanceLegs = 0;
		UINT8 ubRealCTH = (UINT8)BestStab.ubChanceToReallyHit;

		// attack to head randomly
		if ( gAnimControl[ MercPtrs[BestStab.ubOpponent]->usAnimState ].ubEndHeight != ANIM_PRONE )
		{
			ubChanceHead = 6 + EffectiveDexterity( pSoldier, FALSE ) / 10;
			if ( HAS_SKILL_TRAIT(pSoldier, MARTIAL_ARTS_NT) )
			{
				ubChanceHead += 5 * NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT );
			}
			// bonus chance to attack head if opponent was hit this turn
			if ( pSoldier->aiData.bLastAttackHit && MercPtrs[BestStab.ubOpponent]->TakenHit() )
			{
				ubChanceHead += ubRealCTH / 5;
			}
			ubChanceHead = ubChanceHead * 100 / (100 + MercPtrs[BestStab.ubOpponent]->bBreath);

			ubChanceLegs = MercPtrs[BestStab.ubOpponent]->bBreath * EffectiveWisdom( pSoldier ) / (100 + ubRealCTH);
			// lower chance to attack legs if opponent was hit this turn
			if ( MercPtrs[BestStab.ubOpponent]->TakenHit() )
			{
				ubChanceLegs /= 2;
			}
		}

		// randomly decide hit location
		// sevenfm_AI: use non-overlapping cumulative thresholds and write bAimMeleeLocation (read by HandToHand/Soldier Control)
		uiRoll = PreRandom( 100 );
		UINT8 ubEffectiveHead = ( pSoldier->IsMaleBodyType() && MercPtrs[BestStab.ubOpponent]->HasStunningLooks() && PersonalSeenKnowledge(pSoldier, BestStab.ubOpponent) ) ? 0 : min( 100, ubChanceHead );

		if ( uiRoll < ubEffectiveHead )
		{
			pSoldier->bAimMeleeLocation = AIM_SHOT_HEAD;
			pSoldier->bAimShotLocation = AIM_SHOT_HEAD;
			DebugAI( AI_MSG_INFO, pSoldier, String("aim at head") );
		}
		else if ( uiRoll < (UINT32)ubEffectiveHead + (UINT32)min( 100, ubChanceLegs ) )
		{
			pSoldier->bAimMeleeLocation = AIM_SHOT_LEGS;
			pSoldier->bAimShotLocation = AIM_SHOT_LEGS;
			DebugAI( AI_MSG_INFO, pSoldier, String("aim at legs") );
		}
		else
		{
			pSoldier->bAimMeleeLocation = AIM_SHOT_TORSO;
			pSoldier->bAimShotLocation = AIM_SHOT_TORSO;
			DebugAI( AI_MSG_INFO, pSoldier, String("aim at torso") );
		}
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("Attack!") );

	// swap weapon to hand if necessary
	if ( BestStab.bWeaponIn != HANDPOS )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("swap weapon into hand from %d", BestStab.bWeaponIn) );
		RearrangePocket( pSoldier, HANDPOS, BestStab.bWeaponIn, FOREVER );
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("prepare attack at target %d level %d aim %d ap %d cth %d opponent %d", BestStab.sTarget, BestStab.bTargetLevel, BestStab.ubAimTime, BestStab.ubAPCost, BestStab.ubChanceToReallyHit, BestStab.ubOpponent) );

	pSoldier->aiData.usActionData = BestStab.sTarget;
	pSoldier->bTargetLevel = BestStab.bTargetLevel;
	return( AI_ACTION_KNIFE_MOVE );
}

// sevenfm_AI: match legal brass knuckles before punch evaluation so AI boxers equip dusters on turn 1 too
static void BoxerEquipMatchingKnuckles( SOLDIERTYPE *pSoldier )
{
	UINT8 ubOpponentID = NOBODY;
	INT32 sClosestOpponent = ClosestKnownOpponent( pSoldier, NULL, NULL, &ubOpponentID );

	if ( !TileIsOutOfBounds( sClosestOpponent ) &&
		ubOpponentID != NOBODY &&
		MercPtrs[ ubOpponentID ] )
	{
		BOOLEAN fOppUsesKnuckles = ( MercPtrs[ ubOpponentID ]->inv[ HANDPOS ].exists() && IsLegalBoxingKnuckles( MercPtrs[ ubOpponentID ]->inv[ HANDPOS ].usItem ) ) ||
			( MercPtrs[ ubOpponentID ]->inv[ SECONDHANDPOS ].exists() && IsLegalBoxingKnuckles( MercPtrs[ ubOpponentID ]->inv[ SECONDHANDPOS ].usItem ) );

		if ( fOppUsesKnuckles &&
			!pSoldier->inv[ HANDPOS ].exists() &&
			Item[ BRASS_KNUCKLES ].ubCoolness > 0 &&
			( Item[ BRASS_KNUCKLES ].usItemClass & IC_PUNCH ) &&
			IsLegalBoxingKnuckles( BRASS_KNUCKLES ) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("boxer: give dusters") );
			CreateItem( BRASS_KNUCKLES, 60 + Random(40), &pSoldier->inv[ HANDPOS ] );
			pSoldier->inv[ HANDPOS ].fFlags |= OBJECT_UNDROPPABLE;
		}
	}
}

static INT8 BoxerCloseOrReposition( SOLDIERTYPE *pSoldier )
{
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Make boxer close if possible]") );

	UINT8 ubOpponentID;
	INT32 sClosestOpponent = ClosestKnownOpponent( pSoldier, NULL, NULL, &ubOpponentID );
	DebugAI( AI_MSG_INFO, pSoldier, String("boxer: found closest opponent [%d] at %d", ubOpponentID, sClosestOpponent) );

	if ( !TileIsOutOfBounds(sClosestOpponent) &&
		ubOpponentID != NOBODY &&
		MercPtrs[ubOpponentID] )
	{
		if ( pSoldier->bActionPoints > 0 )
		{
			if ( SpacesAway(pSoldier->sGridNo, sClosestOpponent) > 1 )
			{
				INT16 sReserveAP = GetAPsToLook( pSoldier ) + 2 * MinAPsToAttack( pSoldier, pSoldier->sLastTarget, FALSE, 0, 0 );
				BOOLEAN fLimitOneStep = FALSE;

				if ( pSoldier->bInitialActionPoints < sReserveAP + APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK] )
				{
					sReserveAP = GetAPsToLook( pSoldier ) + MinAPsToAttack( pSoldier, pSoldier->sLastTarget, FALSE, 0, 0 );
				}

				if ( pSoldier->bInitialActionPoints < sReserveAP + APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK] &&
					pSoldier->bInitialActionPoints >= GetAPsToLook(pSoldier) + MinAPsToAttack(pSoldier, pSoldier->sLastTarget, FALSE, 0, 0) &&
					SpacesAway(pSoldier->sGridNo, sClosestOpponent) > 2 )
				{
					sReserveAP = GetAPsToLook( pSoldier ) + 1;
					fLimitOneStep = TRUE;
				}

				// temporarily make boxer have orders of CLOSEPATROL rather than STATIONARY
				// And make him patrol the ring, not his usual place
				// so he has a good roaming range
				INT32 tgrd = pSoldier->aiData.sPatrolGrid[0];
				pSoldier->aiData.sPatrolGrid[0] = pSoldier->sGridNo;
				pSoldier->aiData.bOrders = CLOSEPATROL;
				pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards( pSoldier, sClosestOpponent, sReserveAP, AI_ACTION_GET_CLOSER, 0 );
				pSoldier->aiData.sPatrolGrid[0] = tgrd;
				pSoldier->aiData.bOrders = STATIONARY;

				// decide to restore breath
				// sevenfm_AI: fix integer division (was /(2*100*100) which always evaluated to 0)
				if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) &&
					(pSoldier->bBreath < OKBREATH ||
					pSoldier->bBreath < pSoldier->bBreathMax &&
					pSoldier->bBreath < MercPtrs[ubOpponentID]->bBreath &&
					Chance((100 - pSoldier->bBreath) * (100 - pSoldier->bBreath) / (2 * 100))) )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("boxer: restore breath") );
					pSoldier->aiData.usActionData = NOWHERE;
				}

				if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
				{
					// truncate path to 1 step
					if ( fLimitOneStep )
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("boxer: limit movement to one step") );
						pSoldier->aiData.usActionData = pSoldier->sGridNo + DirectionInc( (UINT8)pSoldier->pathing.usPathingData[0] );
						pSoldier->pathing.sFinalDestination = pSoldier->aiData.usActionData;
					}

					DebugAI( AI_MSG_INFO, pSoldier, String("boxer: get closer to opponent") );
					return( AI_ACTION_GET_CLOSER );
				}
			}
			else if ( pSoldier->bBreath < OKBREATH ||
				pSoldier->bBreath < pSoldier->bBreathMax &&
				(pSoldier->bBreath < MercPtrs[ubOpponentID]->bBreath || !pSoldier->aiData.bLastAttackHit && pSoldier->TakenLargeHit()) )
			{
				// maybe move away from opponent
				UINT8 ubOpponentDir = AIDirection( pSoldier->sGridNo, sClosestOpponent );
				INT32 sCheckGridNo = NewGridNo( pSoldier->sGridNo, DirectionInc(gOppositeDirection[ubOpponentDir]) );
				UINT16 usCheckRoom;

				// only use reverse movement if we are facing opponent
				if ( pSoldier->ubDirection == ubOpponentDir ||
					pSoldier->ubDirection == gOneCDirection[ubOpponentDir] ||
					pSoldier->ubDirection == gOneCCDirection[ubOpponentDir] )
				{
					pSoldier->bReverse = TRUE;
				}

				// sevenfm_AI: ensure retreat tiles stay inside BOXING_RING so AI boxer never steps out of the ring
				if ( !InARoom( sCheckGridNo, &usCheckRoom ) || usCheckRoom != BOXING_RING ||
					!NewOKDestination(pSoldier, sCheckGridNo, FALSE, pSoldier->pathing.bLevel) ||
					PlotPath(pSoldier, sCheckGridNo, FALSE, FALSE, FALSE, DetermineMovementMode(pSoldier, AI_ACTION_TAKE_COVER), pSoldier->bStealthMode, pSoldier->bReverse, 0) > pSoldier->bActionPoints - 1 )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("boxer: bad destination or high path cost, cannot move away") );
					sCheckGridNo = NOWHERE;
				}

				// maybe try diagonal movement
				if ( TileIsOutOfBounds(sCheckGridNo) && Chance(50) )
				{
					sCheckGridNo = NewGridNo( pSoldier->sGridNo, DirectionInc(gOneCDirection[gOppositeDirection[ubOpponentDir]]) );
					if ( !InARoom( sCheckGridNo, &usCheckRoom ) || usCheckRoom != BOXING_RING ||
						!NewOKDestination(pSoldier, sCheckGridNo, FALSE, pSoldier->pathing.bLevel) ||
						PlotPath(pSoldier, sCheckGridNo, FALSE, FALSE, FALSE, DetermineMovementMode(pSoldier, AI_ACTION_TAKE_COVER), pSoldier->bStealthMode, pSoldier->bReverse, 0) > pSoldier->bActionPoints - 1 )
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("boxer: bad destination or high path cost, cannot move away") );
						sCheckGridNo = NOWHERE;
					}
				}
				if ( TileIsOutOfBounds(sCheckGridNo) && Chance(50) )
				{
					sCheckGridNo = NewGridNo( pSoldier->sGridNo, DirectionInc(gOneCCDirection[gOppositeDirection[ubOpponentDir]]) );
					if ( !InARoom( sCheckGridNo, &usCheckRoom ) || usCheckRoom != BOXING_RING ||
						!NewOKDestination(pSoldier, sCheckGridNo, FALSE, pSoldier->pathing.bLevel) ||
						PlotPath(pSoldier, sCheckGridNo, FALSE, FALSE, FALSE, DetermineMovementMode(pSoldier, AI_ACTION_TAKE_COVER), pSoldier->bStealthMode, pSoldier->bReverse, 0) > pSoldier->bActionPoints - 1 )
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("boxer: bad destination or high path cost, cannot move away") );
						sCheckGridNo = NOWHERE;
					}
				}

				if ( !TileIsOutOfBounds(sCheckGridNo) )
				{
					pSoldier->aiData.usActionData = sCheckGridNo;
					DebugAI( AI_MSG_INFO, pSoldier, String("boxer: get away from opponent") );
					return( AI_ACTION_TAKE_COVER );
				}
				pSoldier->bReverse = FALSE;
			}
		}

		UINT8 ubOpponentDir = AIDirection( pSoldier->sGridNo, sClosestOpponent );

		// possibly turn to closest opponent
		if ( pSoldier->ubDirection != ubOpponentDir &&
			pSoldier->InternalIsValidStance(ubOpponentDir, gAnimControl[pSoldier->usAnimState].ubEndHeight) &&
			pSoldier->bActionPoints >= GetAPsToLook(pSoldier) )
		{
			pSoldier->aiData.usActionData = ubOpponentDir;
			DebugAI( AI_MSG_INFO, pSoldier, String("boxer: turn to closest opponent") );
			return( AI_ACTION_CHANGE_FACING );
		}
	}

	// otherwise do nothing
	DebugAI( AI_MSG_INFO, pSoldier, String("boxer: nothing to do") );
	return( AI_ACTION_NONE );
}

INT8 BoxerDecideActionGreen( SOLDIERTYPE *pSoldier )
{
	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("BoxerDecideActionGreen, orders = %d", pSoldier->aiData.bOrders) );
	DebugAI( AI_MSG_START, pSoldier, String("[Boxer Green]") );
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

	if ( gTacticalStatus.bBoxingState != NOT_BOXING )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("boxing is active") );
		DebugAI( AI_MSG_INFO, pSoldier, String("soldier is boxer") );

		if ( gTacticalStatus.bBoxingState == PRE_BOXING )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("pre boxing") );
			return( DecideActionBoxerEnteringRing( pSoldier ) );
		}
		else
		{
			UINT16 usRoom;
			UINT8 ubLoop;

			// boxer... but since in status green, it's time to leave the ring!
			if ( InARoom( pSoldier->sGridNo, &usRoom ) )
			{
				if ( usRoom == BOXING_RING )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("in a ring") );
					for ( ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop )
					{
						if ( pSoldier->ubID == gubBoxerID[ ubLoop ] )
						{
							// we should go back where we started
							pSoldier->aiData.usActionData = gsBoxerGridNo[ ubLoop ];
							DebugAI( AI_MSG_INFO, pSoldier, String("return AI boxer to original location %d", gsBoxerGridNo[ubLoop]) );
							return( AI_ACTION_GET_CLOSER );
						}
					}
					// find exit spot for player merc
					pSoldier->aiData.usActionData = FindClosestBoxingRingSpot( pSoldier, FALSE );
					DebugAI( AI_MSG_INFO, pSoldier, String("player boxer, found exit spot %d", pSoldier->aiData.usActionData) );

					return( AI_ACTION_GET_CLOSER );
				}
				else
				{
					// done!
					if ( pSoldier->bTeam == OUR_TEAM || CountPeopleInBoxingRing() == 0 )
					{
						TriggerEndOfBoxingRecord( pSoldier );
					}
				}
			}

			DebugAI( AI_MSG_INFO, pSoldier, String("boxer: nothing to do") );
			return( AI_ACTION_ABSOLUTELY_NONE );
		}
	}

	return( AI_ACTION_NONE );
}

INT8 BoxerDecideActionYellow( SOLDIERTYPE *pSoldier )
{
	if ( gTacticalStatus.bBoxingState == BOXING )
	{
		return( BoxerDecideActionBlack( pSoldier ) );
	}
	return( BoxerDecideActionGreen( pSoldier ) );
}

INT8 BoxerDecideActionRed( SOLDIERTYPE *pSoldier )
{
	if ( gTacticalStatus.bBoxingState == BOXING )
	{
		return( BoxerDecideActionBlack( pSoldier ) );
	}
	return( BoxerDecideActionGreen( pSoldier ) );
}

INT8 BoxerDecideActionBlack( SOLDIERTYPE *pSoldier )
{
	INT8 bActionReturned;

	DebugAI( AI_MSG_START, pSoldier, String("[Boxer Black]") );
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

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Boxing AI]") );

	if ( gTacticalStatus.bBoxingState == PRE_BOXING )
	{
		return( DecideActionBoxerEnteringRing( pSoldier ) );
	}
	else if ( gTacticalStatus.bBoxingState == BOXING )
	{
		// sevenfm: for boxer, always use high morale
		pSoldier->aiData.bAIMorale = MORALE_FEARLESS;

		// sevenfm_AI: equip matching brass knuckles before punch evaluation
		BoxerEquipMatchingKnuckles( pSoldier );

		bActionReturned = BoxerEvaluateAndExecutePunch( pSoldier );
		if ( bActionReturned != AI_ACTION_NONE )
		{
			return( bActionReturned );
		}

		return( BoxerCloseOrReposition( pSoldier ) );
	}
	else
	{
		return( AI_ACTION_NONE );
	}
}
