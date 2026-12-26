	#include "ai.h"
	#include "AIInternals.h"
	#include "DecideActionBase.h"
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
	#include "Soldier macros.h"
	#include "los.h"
	#include "Buildings.h"
	#include "GameSettings.h"
	#include "Game Clock.h"
	#include "SkillCheck.h"


// sevenfm_AI: extracted DecideActionGreen from TacticalAI/DecideAction.cpp into LegacyDecideGreen

class LegacyDecideGreen : protected LegacyDecideBase
{
public:
	explicit LegacyDecideGreen( SOLDIERTYPE *pSoldier );
	INT8 Execute();

private:
	BOOLEAN TryTurnOnFlashlight();
	BOOLEAN TryPointPatrol();
	BOOLEAN TryRestIfLowBreath();
	BOOLEAN TryFakeRadioReporting();
	BOOLEAN TryClimbBuildingWithScope();
	BOOLEAN TryRandomPatrol();
	BOOLEAN TryFriendlyVisit();
	BOOLEAN TrySniperStanceAndWeaponReady();
	BOOLEAN TryRandomLookAround();

	BOOLEAN m_fCivilianOrMilitia;
};

LegacyDecideGreen::LegacyDecideGreen( SOLDIERTYPE *pSoldier )
	: LegacyDecideBase( pSoldier )
	, m_fCivilianOrMilitia( FALSE )
{
}

BOOLEAN LegacyDecideGreen::TryTurnOnFlashlight()
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Flashlight]") );

	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->bTeam == ENEMY_TEAM &&
		SoldierAI(m_pSoldier) &&
		m_pSoldier->ubProfile == NO_PROFILE &&
		!(m_pSoldier->usSoldierFlagMask2 & SOLDIER_AI_FLASHLIGHT) &&
		IsActionAffordable(m_pSoldier, AI_ACTION_SWITCH_FLASHLIGHT) &&
		!InLightAtNight(m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel) &&
		m_pSoldier->aiData.bAlertStatus <= STATUS_YELLOW &&
		!AICheckNVG(m_pSoldier) &&
		AIUseFlashlightCondition(m_pSoldier, m_pSoldier->ubDirection) &&
		Chance(100 / (2 + CountNearbyFriends(m_pSoldier, m_pSoldier->sGridNo, DAY_VISION_RANGE / 4))) )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("use flashlight") );
		m_pSoldier->aiData.bAction = AI_ACTION_SWITCH_FLASHLIGHT;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TryPointPatrol()
{
	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->aiData.bOrders == POINTPATROL &&
		m_pSoldier->bBreath >= 75 )
	{
		if ( PointPatrolAI(m_pSoldier) )
		{
			if ( !gfTurnBasedAI )
			{
				m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
				m_pSoldier->aiData.usNextActionData = RealtimeDelay( m_pSoldier );
			}
			DebugAI( AI_MSG_INFO, m_pSoldier, String("POINTPATROL: start point patrol") );
			m_pSoldier->aiData.bAction = AI_ACTION_POINT_PATROL;
			return TRUE;
		}
		else
		{
			gubNPCPathCount = 0;
		}
	}

	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->aiData.bOrders == RNDPTPATROL &&
		m_pSoldier->bBreath >= 75 )
	{
		if ( RandomPointPatrolAI(m_pSoldier) )
		{
			if ( !gfTurnBasedAI )
			{
				m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
				m_pSoldier->aiData.usNextActionData = RealtimeDelay( m_pSoldier );
			}
			DebugAI( AI_MSG_INFO, m_pSoldier, String("RNDPTPATROL: start point patrol") );
			m_pSoldier->aiData.bAction = AI_ACTION_POINT_PATROL;
			return TRUE;
		}
		else
		{
			gubNPCPathCount = 0;
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TryRestIfLowBreath()
{
	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("DecideActionGreen: rest if running out of breath") );
	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->bBreath < 75 &&
		!m_bInDeepWater &&
		!m_bInGas &&
		(m_pSoldier->bBreath < OKBREATH * 2 || Chance(100 - m_pSoldier->bBreath)) )
	{
		m_pSoldier->aiData.usActionData = NOWHERE;
		DebugAI( AI_MSG_INFO, m_pSoldier, String("low breath, rest") );
		m_pSoldier->aiData.bAction = AI_ACTION_NONE;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TryFakeRadioReporting()
{
	if ( m_pSoldier->bTeam == ENEMY_TEAM &&
		m_pSoldier->IsMercBodyType() &&
		m_pSoldier->RadioCallValue() == 0 &&
		!m_pSoldier->RaisedAlertThisTurn() &&
		(m_pSoldier->aiData.bOrders == STATIONARY || m_pSoldier->aiData.bOrders == POINTPATROL || m_pSoldier->aiData.bOrders == RNDPTPATROL) &&
		IsActionAffordable(m_pSoldier, AI_ACTION_FAKE_ALERT) &&
		Chance(5) )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("use fake alert to simulate radio communications") );

		if ( m_fCivilianOrMilitia && !gfTurnBasedAI )
		{
			m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
			m_pSoldier->aiData.usNextActionData = (UINT16)REALTIME_CIV_AI_DELAY;
		}
		m_pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TryClimbBuildingWithScope()
{
	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->aiData.bLastAction != AI_ACTION_CLIMB_ROOF &&
		AIGunScoped(m_pSoldier) &&
		AIGunRange(m_pSoldier) >= DAY_VISION_RANGE &&
		m_pSoldier->pathing.bLevel == 0 &&
		m_pSoldier->aiData.bOrders != STATIONARY &&
		m_pSoldier->aiData.bOrders != SEEKENEMY &&
		m_pSoldier->aiData.bOrders != POINTPATROL &&
		m_pSoldier->aiData.bOrders != RNDPTPATROL &&
		!NightTime() &&
		CountNearbyFriendsOnRoof(m_pSoldier, m_pSoldier->sGridNo, DAY_VISION_RANGE / 2) <= 1 )
	{
		INT32 iChance = 10 + m_pSoldier->aiData.bBypassToGreen;

		if ( m_pSoldier->stats.bLifeMax > 0 )
			iChance = iChance * m_pSoldier->stats.bLife / m_pSoldier->stats.bLifeMax;

		iChance = iChance * m_pSoldier->bBreath / 100;

		UINT8 ubFriendsOnRoof = CountNearbyFriendsOnRoof( m_pSoldier, m_pSoldier->sGridNo, DAY_VISION_RANGE );
		if ( ubFriendsOnRoof > 0 )
		{
			iChance = iChance / (ubFriendsOnRoof + 1);
		}

		if ( m_pSoldier->pathing.bLevel > 0 )
		{
			iChance = 100 - iChance;
		}

		if ( (INT16)PreRandom(100) < iChance )
		{
			if ( CanClimbFromHere(m_pSoldier) )
			{
				if ( !gfTurnBasedAI )
				{
					m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
					m_pSoldier->aiData.usNextActionData = RealtimeDelay( m_pSoldier );
				}
				DebugAI( AI_MSG_INFO, m_pSoldier, String("scoped weapon, climb roof") );
				m_pSoldier->aiData.bAction = AI_ACTION_CLIMB_ROOF;
				return TRUE;
			}
			else
			{
				m_pSoldier->aiData.usActionData = FindClosestClimbPoint( m_pSoldier, TRUE );

				if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
				{
					DebugAI( AI_MSG_INFO, m_pSoldier, String("scoped weapon, decided to climb up at %d", m_pSoldier->aiData.usActionData) );
					m_pSoldier->aiData.bAction = AI_ACTION_MOVE_TO_CLIMB;
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TryRandomPatrol()
{
	if ( !gubNPCPathCount && m_pSoldier->CheckInitialAP() )
	{
		INT32 iChance = 25 + m_pSoldier->aiData.bBypassToGreen;
		INT32 iSneaky = 10;

		switch ( m_pSoldier->aiData.bOrders )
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

		switch ( m_pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:      iChance += -10;                break;
		case BRAVESOLO:      iChance +=   5;                break;
		case BRAVEAID:                                      break;
		case CUNNINGSOLO:    iChance +=   5; iSneaky += 10; break;
		case CUNNINGAID:                     iSneaky +=  5; break;
		case AGGRESSIVE:     iChance +=  10; iSneaky += -5; break;
		case ATTACKSLAYONLY: iChance +=  10; iSneaky += -5; break;
		}

		if ( m_pSoldier->stats.bLifeMax > 0 )
			iChance = iChance * m_pSoldier->stats.bLife / m_pSoldier->stats.bLifeMax;

		iChance = iChance * m_pSoldier->bBreath / 100;

		if ( m_pSoldier->aiData.bOrders == STATIONARY )
		{
			iChance = 0;
		}

		if ( m_bInDeepWater || ((INT16)PreRandom(100) < iChance) )
		{
			m_pSoldier->aiData.usActionData = RandDestWithinRange( m_pSoldier );

			if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
			{
				m_pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( m_pSoldier, m_pSoldier->aiData.usActionData, AI_ACTION_RANDOM_PATROL );
			}

			if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
			{
				if ( !gfTurnBasedAI )
				{
					m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
					m_pSoldier->aiData.usNextActionData = RealtimeDelay( m_pSoldier );
				}
				DebugAI( AI_MSG_INFO, m_pSoldier, String("soldier decided to start random patrol") );
				m_pSoldier->aiData.bAction = AI_ACTION_RANDOM_PATROL;
				return TRUE;
			}
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TryFriendlyVisit()
{
	if ( !gubNPCPathCount && m_pSoldier->CheckInitialAP() )
	{
		INT32 iChance = 25 + m_pSoldier->aiData.bBypassToGreen;

		switch ( m_pSoldier->aiData.bOrders )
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

		switch ( m_pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:                     break;
		case BRAVESOLO:      iChance /= 2;  break;
		case BRAVEAID:       iChance += 10; break;
		case CUNNINGSOLO:    iChance /= 2;  break;
		case CUNNINGAID:     iChance += 10; break;
		case AGGRESSIVE:                    break;
		case ATTACKSLAYONLY:                break;
		}

		if ( m_pSoldier->stats.bLifeMax > 0 )
			iChance = iChance * m_pSoldier->stats.bLife / m_pSoldier->stats.bLifeMax;

		iChance = iChance * m_pSoldier->bBreath / 100;

		if ( m_pSoldier->aiData.bOrders == STATIONARY )
		{
			iChance = 0;
		}

		if ( (INT16)PreRandom(100) < iChance )
		{
			if ( RandomFriendWithin(m_pSoldier) )
			{
				if ( m_pSoldier->aiData.usActionData == GoAsFarAsPossibleTowards(m_pSoldier, m_pSoldier->aiData.usActionData, AI_ACTION_SEEK_FRIEND) )
				{
					if ( m_fCivilianOrMilitia && !gfTurnBasedAI )
					{
						m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
						m_pSoldier->aiData.usNextActionData = (UINT16)REALTIME_CIV_AI_DELAY;
					}
					DebugAI( AI_MSG_INFO, m_pSoldier, String("soldier decided to visit friend") );
					m_pSoldier->aiData.bAction = AI_ACTION_SEEK_FRIEND;
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TrySniperStanceAndWeaponReady()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 iChance;

	// SNIPERS LIKE TO CROUCH (on roofs)
	if ( pSoldier->aiData.bOrders == STATIONARY &&
		(AIRoleSniper(pSoldier) || pSoldier->aiData.bOrders == STATIONARY && (pSoldier->pathing.bLevel > 0 || InARoom(pSoldier->sGridNo, NULL))) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->ubProfile == NO_PROFILE &&
		!PTR_CROUCHED &&
		!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		IsValidStance(pSoldier, ANIM_CROUCH) &&
		GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints )
	{
		pSoldier->aiData.usActionData = ANIM_CROUCH;
		DebugAI( AI_MSG_INFO, pSoldier, String("sniper decided to crouch") );
		pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
		return TRUE;
	}

	if ( pSoldier->CheckInitialAP() &&
		pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->ubProfile == NO_PROFILE &&
		AIRoleSniper(pSoldier) &&
		!PTR_PRONE &&
		!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		IsValidStance(pSoldier, ANIM_PRONE) &&
		pSoldier->pathing.bLevel > 0 &&
		GetAPsToChangeStance(pSoldier, ANIM_PRONE) <= pSoldier->bActionPoints )
	{
		pSoldier->aiData.usActionData = ANIM_PRONE;
		DebugAI( AI_MSG_INFO, pSoldier, String("sniper decided to go prone") );
		pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
		return TRUE;
	}

	// SNIPER - RAISE WEAPON TO SCAN AREA
	if ( pSoldier->CheckInitialAP() &&
		SoldierAI(pSoldier) &&
		!WeaponReady(pSoldier) &&
		AIGunScoped(pSoldier) &&
		PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
		(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
		GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)) <= pSoldier->bActionPoints )
	{
		iChance = 25;

		if ( pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE_MILITIA || pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE )
			iChance += 15;
		if ( pSoldier->ubSoldierClass == SOLDIER_CLASS_GREEN_MILITIA || pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR )
			iChance -= 15;
		if ( AIRoleSniper(pSoldier) )
			iChance += 25;
		if ( pSoldier->pathing.bLevel > 0 )
			iChance += 25;

		if ( Chance(iChance) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("sniper decided to raise weapon") );
			pSoldier->aiData.bAction = AI_ACTION_RAISE_GUN;
			return TRUE;
		}
	}

	if ( TryFocusScanArea() )
	{
		return TRUE;
	}

	if ( pSoldier->CheckInitialAP() &&
		WeaponReady(pSoldier) &&
		PickSoldierReadyAnimation(pSoldier, TRUE, FALSE) != INVALID_ANIMATION )
	{
		iChance = (100 - pSoldier->bBreath) / 2;
		iChance += GetBPCostPer10APsForGunHolding( pSoldier );
		if ( pSoldier->pathing.bLevel > 0 )
			iChance /= 2;
		if ( AIGunScoped(pSoldier) )
			iChance /= 2;
		if ( AIRoleSniper(pSoldier) )
			iChance /= 2;

		if ( Chance(iChance) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("decided to lower weapon") );
			pSoldier->aiData.bAction = AI_ACTION_LOWER_GUN;
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideGreen::TryRandomLookAround()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("DecideActionGreen: Soldier deciding to turn") );
	if ( pSoldier->CheckInitialAP() &&
		GetAPsToLook(pSoldier) <= pSoldier->bActionPoints )
	{
		if ( pSoldier->aiData.bLastAction != AI_ACTION_CHANGE_FACING )
		{
			INT32 iChance = 25 + pSoldier->aiData.bBypassToGreen;

			if ( pSoldier->aiData.bOrders == STATIONARY )
				iChance += 25;

			if ( pSoldier->aiData.bOrders == ONGUARD )
				iChance += 20;

			if ( pSoldier->aiData.bAttitude == DEFENSIVE )
				iChance += 25;

			if ( pSoldier->pathing.bLevel > 0 )
				iChance += 25;

			if ( WeaponReady(pSoldier) && !PTR_PRONE )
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
						BOOLEAN fClimb;
						BOOLEAN fReachable;
						INT32 sNoiseGridNo = MostImportantNoiseHeard( pSoldier, &iNoiseValue, &fClimb, &fReachable );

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

				DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("DecideActionGreen: Trying to turn - checking stance validity") );
				if ( pSoldier->InternalIsValidStance((INT8)pSoldier->aiData.usActionData, gAnimControl[pSoldier->usAnimState].ubEndHeight) )
				{
					if ( !gfTurnBasedAI )
					{
						pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
						pSoldier->aiData.usNextActionData = RealtimeDelay( pSoldier );
					}

					DebugAI( AI_MSG_INFO, pSoldier, String("decided to turn") );
					pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

INT8 LegacyDecideGreen::Execute()
{
	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("DecideActionGreen, orders = %d", m_pSoldier->aiData.bOrders) );
	DebugAI( AI_MSG_START, m_pSoldier, String("[Green]") );
	LogDecideInfo( m_pSoldier );

	if ( !InitCommonState() )
	{
		return AI_ACTION_NONE;
	}

	{
		SOLDIERTYPE *pSoldier = m_pSoldier;
		m_fCivilianOrMilitia = PTR_CIV_OR_MILITIA;
	}

	if ( TryStopDragging() )
		return m_pSoldier->aiData.bAction;

	if ( TryStopFocusing() )
		return m_pSoldier->aiData.bAction;

	gubNPCPathCount = 0;

	InitPeaceEnvironment();
	HandleGasMaskEquipAndRemove( FALSE );

	if ( TryTurnOffFlashlight(TRUE) )
		return m_pSoldier->aiData.bAction;

	if ( TryDropScubaFins() )
		return m_pSoldier->aiData.bAction;

	if ( TryNamedNPCScheduleOrAction( TRUE ) )
		return m_pSoldier->aiData.bAction;

	if ( TryDrinkCanteen(FALSE, FALSE) )
		return m_pSoldier->aiData.bAction;

	if ( TryWaitIfBeingBandaged() )
		return m_pSoldier->aiData.bAction;

	if ( TryEnemyPeaceSkillsCorpsesBombsMedics(FALSE) )
		return m_pSoldier->aiData.bAction;

	if ( TryTurnOnFlashlight() )
		return m_pSoldier->aiData.bAction;

	if ( TryPointPatrol() )
		return m_pSoldier->aiData.bAction;

	if ( TryLeaveWaterGasOrBombPeace() )
		return m_pSoldier->aiData.bAction;

	if ( TryRestIfLowBreath() )
		return m_pSoldier->aiData.bAction;

	if ( TryFakeRadioReporting() )
		return m_pSoldier->aiData.bAction;

	if ( TryClimbBuildingWithScope() )
		return m_pSoldier->aiData.bAction;

	if ( TryRandomPatrol() )
		return m_pSoldier->aiData.bAction;

	if ( !gubNPCPathCount && m_pSoldier->CheckInitialAP() )
	{
		if ( TrySeekFriendInTrouble(TRUE, m_fCivilianOrMilitia) )
			return m_pSoldier->aiData.bAction;
	}

	if ( TryFriendlyVisit() )
		return m_pSoldier->aiData.bAction;

	if ( TrySniperStanceAndWeaponReady() )
		return m_pSoldier->aiData.bAction;

	if ( TryRandomLookAround() )
		return m_pSoldier->aiData.bAction;

	m_pSoldier->aiData.usActionData = NOWHERE;
	DebugAI( AI_MSG_INFO, m_pSoldier, String("end of Green AI: absolutely nothing to do") );
	return AI_ACTION_NONE;
}

INT8 DecideActionGreen( SOLDIERTYPE *pSoldier )
{
	LegacyDecideGreen decider( pSoldier );
	return decider.Execute();
}
