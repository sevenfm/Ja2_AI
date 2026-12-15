#ifdef PRECOMPILEDHEADERS
	#include "AI All.h"
#else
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
	#include "Soldier macros.h"
	#include "los.h"
	#include "Buildings.h"
	#include "GameSettings.h"
	#include "SkillCheck.h"
#endif

// Gemini: extracted DecideActionYellow from TacticalAI/DecideAction.cpp into LegacyDecideYellow

class LegacyDecideYellow : protected LegacyDecideBase
{
public:
	explicit LegacyDecideYellow( SOLDIERTYPE *pSoldier );
	INT8 Execute();

private:
	INT8 TryRestIfLowBreath();
	BOOLEAN AssessYellowNoise();
	INT8 TryLookTowardNoise();
	INT8 TryRadioYellowAlert();
	INT8 TrySeekNoise();
	INT8 TryTakeCoverFromNoise();
	INT8 TryCrouchOrRaiseWeapon();

	INT32 m_sNoiseGridNo;
	INT32 m_iNoiseValue;
	BOOLEAN m_fNoiseClimb;
	BOOLEAN m_fNoiseReachable;
	UINT8 m_ubNoiseDir;
};

LegacyDecideYellow::LegacyDecideYellow( SOLDIERTYPE *pSoldier )
	: LegacyDecideBase( pSoldier )
	, m_sNoiseGridNo( NOWHERE )
	, m_iNoiseValue( 0 )
	, m_fNoiseClimb( FALSE )
	, m_fNoiseReachable( FALSE )
	, m_ubNoiseDir( 0 )
{
}

INT8 LegacyDecideYellow::TryRestIfLowBreath()
{
	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->bBreath < OKBREATH * 2 &&
		!m_pSoldier->MercInWater() )
	{
		m_pSoldier->aiData.usActionData = NOWHERE;

		if ( WeaponReady(m_pSoldier) &&
			GetBPCostPer10APsForGunHolding(m_pSoldier) > 0 &&
			PickSoldierReadyAnimation(m_pSoldier, TRUE, FALSE) != INVALID_ANIMATION )
		{
			return AI_ACTION_LOWER_GUN;
		}

		return AI_ACTION_ABSOLUTELY_NONE;
	}

	return AI_ACTION_NONE;
}

BOOLEAN LegacyDecideYellow::AssessYellowNoise()
{
	m_sNoiseGridNo = MostImportantNoiseHeard( m_pSoldier, &m_iNoiseValue, &m_fNoiseClimb, &m_fNoiseReachable );
	DebugAI( AI_MSG_INFO, m_pSoldier, String("MostImportantNoiseHeard gridno %d iNoiseValue %d, fClimb %d fReachable %d", m_sNoiseGridNo, m_iNoiseValue, m_fNoiseClimb, m_fNoiseReachable) );

	if ( TileIsOutOfBounds(m_sNoiseGridNo) )
	{
#ifdef BETAVERSION
		NumMessage( "DecideActionYellow: ERROR - No important noise known by guynum ", m_pSoldier->ubID );
#endif
		return FALSE;
	}

	m_ubNoiseDir = AIDirection( m_pSoldier->sGridNo, m_sNoiseGridNo );
	return TRUE;
}

INT8 LegacyDecideYellow::TryLookTowardNoise()
{
	if ( GetAPsToLook(m_pSoldier) <= m_pSoldier->bActionPoints )
	{
		if ( (m_pSoldier->ubDirection != m_ubNoiseDir) &&
			PythSpacesAway(m_pSoldier->sGridNo, m_sNoiseGridNo) <= m_pSoldier->GetMaxDistanceVisible(m_sNoiseGridNo) )
		{
			INT32 iChance;
			if ( (m_pSoldier->aiData.bOrders == STATIONARY) || (m_pSoldier->aiData.bOrders == ONGUARD) )
				iChance = 50;
			else
				iChance = 25;

			if ( m_pSoldier->aiData.bAttitude == DEFENSIVE )
				iChance += 15;

			if ( (INT16)PreRandom(100) < iChance &&
				m_pSoldier->InternalIsValidStance(m_ubNoiseDir, gAnimControl[m_pSoldier->usAnimState].ubEndHeight) )
			{
				m_pSoldier->aiData.usActionData = m_ubNoiseDir;

				if ( PickSoldierReadyAnimation(m_pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
					AIRoleSniper(m_pSoldier) &&
					(m_pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(m_pSoldier, TRUE) < 30) )
				{
					if ( GetAPsToReadyWeapon(m_pSoldier, PickSoldierReadyAnimation(m_pSoldier, FALSE, FALSE)) <= m_pSoldier->bActionPoints )
					{
						m_pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
						m_pSoldier->aiData.usNextActionData = 0;
					}
				}

				if ( AIGunInHandScoped(m_pSoldier) && PickSoldierReadyAnimation(m_pSoldier, FALSE, FALSE) != INVALID_ANIMATION )
				{
					if ( !(WeaponReady(m_pSoldier)) && (m_pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(m_pSoldier, TRUE) < 30) )
					{
						if ( GetAPsToReadyWeapon(m_pSoldier, PickSoldierReadyAnimation(m_pSoldier, FALSE, FALSE)) <= m_pSoldier->bActionPoints )
						{
							if ( Random(100) < 35 )
							{
								m_pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
								m_pSoldier->aiData.usNextActionData = 0;
							}
						}
					}
				}

				return AI_ACTION_CHANGE_FACING;
			}
		}
	}

	return AI_ACTION_NONE;
}

INT8 LegacyDecideYellow::TryRadioYellowAlert()
{
	if ( m_pSoldier->aiData.bAlertStatus < STATUS_RED &&
		m_pSoldier->RadioCallValue() == 0 &&
		IsActionAffordable(m_pSoldier, AI_ACTION_YELLOW_ALERT) &&
		gTacticalStatus.Team[m_pSoldier->bTeam].bMenInSector > 1 )
	{
		INT32 iChance = 5 * WhatIKnowThatPublicDont( m_pSoldier, FALSE );

		if ( iChance && !DeepWater(m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel) )
		{
			iChance += gbDiff[DIFF_RADIO_RED_ALERT][ SoldierDifficultyLevel(m_pSoldier) ] / 2;

			switch ( m_pSoldier->aiData.bOrders )
			{
			case STATIONARY:  iChance +=  20; break;
			case ONGUARD:     iChance +=  15; break;
			case ONCALL:      iChance +=  10; break;
			case CLOSEPATROL:                 break;
			case RNDPTPATROL:
			case POINTPATROL:                 break;
			case FARPATROL:   iChance += -10; break;
			case SEEKENEMY:   iChance += -20; break;
			}

			switch ( m_pSoldier->aiData.bAttitude )
			{
			case DEFENSIVE:      iChance +=  20; break;
			case BRAVESOLO:      iChance += -10; break;
			case BRAVEAID:                       break;
			case CUNNINGSOLO:    iChance +=  -5; break;
			case CUNNINGAID:                     break;
			case AGGRESSIVE:     iChance += -20; break;
			case ATTACKSLAYONLY: iChance  =   0; break;
			}

			if ( (INT16)PreRandom(100) < iChance )
			{
				return AI_ACTION_YELLOW_ALERT;
			}
		}
	}

	return AI_ACTION_NONE;
}

INT8 LegacyDecideYellow::TrySeekNoise()
{
	// IF WE ARE MILITIA/CIV IN REALTIME, CLOSE TO NOISE, AND CAN SEE THE SPOT WHERE THE NOISE CAME FROM, FORGET IT
	if ( m_fNoiseReachable && !m_fNoiseClimb && !gfTurnBasedAI &&
		(m_pSoldier->bTeam == MILITIA_TEAM || m_pSoldier->bTeam == CIV_TEAM) &&
		PythSpacesAway(m_pSoldier->sGridNo, m_sNoiseGridNo) < 5 )
	{
		if ( LOS_Virtual(m_pSoldier, m_sNoiseGridNo, m_pSoldier->pathing.bLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
		{
			m_fNoiseReachable = FALSE;
			m_pSoldier->aiData.sNoiseGridno = NOWHERE;
			m_pSoldier->aiData.ubNoiseVolume = 0;
		}
	}

	if ( m_fNoiseReachable )
	{
		INT32 iChance = 95 + (m_iNoiseValue / 3);
		INT32 iSneaky = 30;

		switch ( m_pSoldier->aiData.bOrders )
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

		switch ( m_pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:      iChance += -10; iSneaky +=  15; break;
		case BRAVESOLO:      iChance +=  10;                 break;
		case BRAVEAID:       iChance +=   5;                 break;
		case CUNNINGSOLO:    iChance +=   5; iSneaky +=  30; break;
		case CUNNINGAID:                     iSneaky +=  30; break;
		case AGGRESSIVE:     iChance +=  20; iSneaky += -10; break;
		case ATTACKSLAYONLY: iChance +=  20; iSneaky += -10; break;
		}

		iChance -= (100 - m_pSoldier->bBreath);

		if ( m_pSoldier->bTeam == MILITIA_TEAM )
			iChance -= 30;

		if ( m_pSoldier->aiData.bOrders == STATIONARY )
		{
			iChance = 0;
		}

		DebugAI( AI_MSG_INFO, m_pSoldier, String("seek noise chance %d", iChance) );

		if ( (INT16)PreRandom(100) < iChance )
		{
			m_pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( m_pSoldier, m_sNoiseGridNo, AI_ACTION_SEEK_NOISE );
			DebugAI( AI_MSG_INFO, m_pSoldier, String("found move spot %d", m_pSoldier->aiData.usActionData) );

			if ( FindBombNearby(m_pSoldier, m_pSoldier->aiData.usActionData, BOMB_DETECTION_RANGE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("found bomb near %d, abort movement", m_pSoldier->aiData.usActionData) );
				m_pSoldier->aiData.usActionData = NOWHERE;
			}

			if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
			{
				if ( m_fNoiseClimb )
				{
					if ( m_pSoldier->sGridNo == m_sNoiseGridNo )
					{
						if ( IsActionAffordable(m_pSoldier, m_pSoldier->aiData.bAction) )
						{
							return AI_ACTION_CLIMB_ROOF;
						}
						else if ( gfTurnBasedAI && m_pSoldier->bActionPoints < m_pSoldier->bInitialActionPoints )
						{
							return AI_ACTION_ABSOLUTELY_NONE;
						}
					}
					else
					{
						m_pSoldier->aiData.usActionData = m_sNoiseGridNo;
						return AI_ACTION_MOVE_TO_CLIMB;
					}
				}
				else
				{
					return AI_ACTION_SEEK_NOISE;
				}
			}
		}
	}

	return AI_ACTION_NONE;
}

INT8 LegacyDecideYellow::TryTakeCoverFromNoise()
{
	if ( gfTurnBasedAI &&
		!m_pSoldier->SkipCoverCheck() &&
		m_pSoldier->CheckInitialAP() )
	{
		INT32 iChance = 25;
		INT32 iSneaky = 30;
		INT32 iDummy;

		switch ( m_pSoldier->aiData.bOrders )
		{
		case STATIONARY:     iChance +=  20; break;
		case ONGUARD:        iChance +=  15; break;
		case ONCALL:                         break;
		case CLOSEPATROL:    iChance +=  10; break;
		case RNDPTPATROL:
		case POINTPATROL:                    break;
		case FARPATROL:      iChance +=  -5; break;
		case SEEKENEMY:      iChance += -20; break;
		}

		switch ( m_pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:      iChance +=  10; iSneaky +=  15; break;
		case BRAVESOLO:      iChance += -15; iSneaky += -20; break;
		case BRAVEAID:       iChance += -20; iSneaky += -20; break;
		case CUNNINGSOLO:    iChance +=  20; iSneaky +=  30; break;
		case CUNNINGAID:     iChance +=  15; iSneaky +=  30; break;
		case AGGRESSIVE:     iChance += -10; iSneaky += -10; break;
		case ATTACKSLAYONLY: iChance += -10; iSneaky += -10; break;
		}

		if ( m_pSoldier->bTeam == MILITIA_TEAM )
			iChance += 20;

		iChance -= (100 - m_pSoldier->bBreath);

		if ( (INT16)PreRandom(100) < iChance )
		{
			m_pSoldier->aiData.bAIMorale = CalcMorale( m_pSoldier );
			m_pSoldier->aiData.usActionData = FindBestNearbyCover( m_pSoldier, &iDummy );

			if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
			{
				return AI_ACTION_TAKE_COVER;
			}
		}
	}

	return AI_ACTION_NONE;
}

INT8 LegacyDecideYellow::TryCrouchOrRaiseWeapon()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	if ( !PTR_CROUCHED && IsValidStance(pSoldier, ANIM_CROUCH) )
	{
		if ( GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints )
		{
			if ( AIGunInHandScoped(pSoldier) &&
				PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
				!WeaponReady(pSoldier) &&
				pSoldier->ubDirection == m_ubNoiseDir &&
				(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
				(GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)) + GetAPsToChangeStance(pSoldier, ANIM_CROUCH)) <= pSoldier->bActionPoints )
			{
				pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
				pSoldier->aiData.usNextActionData = 0;
			}

			pSoldier->aiData.usActionData = ANIM_CROUCH;
			return AI_ACTION_CHANGE_STANCE;
		}
	}
	else
	{
		if ( AIGunInHandScoped(pSoldier) &&
			PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
			!WeaponReady(pSoldier) &&
			pSoldier->ubDirection == m_ubNoiseDir &&
			(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
			GetAPsToReadyWeapon(pSoldier, pSoldier->usAnimState) <= pSoldier->bActionPoints &&
			Random(100) < 35 )
		{
			return AI_ACTION_RAISE_GUN;
		}
	}

	return AI_ACTION_NONE;
}

INT8 LegacyDecideYellow::Execute()
{
	INT8 bAction;
	BOOLEAN fHandled = FALSE;

	DebugAI( AI_MSG_START, m_pSoldier, String("[Yellow]") );
	LogDecideInfo( m_pSoldier );

	if ( !InitCommonState() )
	{
		return AI_ACTION_NONE;
	}

	InitPeaceEnvironment();
	HandleGasMaskEquipAndRemove( TRUE );

	if ( (bAction = TryTurnOffFlashlight(TRUE)) != AI_ACTION_NONE )
		return bAction;

	if ( (bAction = TryDropScubaFins()) != AI_ACTION_NONE )
		return bAction;

	if ( (bAction = TryStopDragging()) != AI_ACTION_NONE )
		return bAction;

	if ( (bAction = TryStopFocusing()) != AI_ACTION_NONE )
		return bAction;

	bAction = TryNamedNPCScheduleOrAction( FALSE, &fHandled );
	if ( fHandled )
		return bAction;

	if ( (bAction = TryLeaveWaterGasOrBombPeace()) != AI_ACTION_NONE )
		return bAction;

	if ( (bAction = TryDrinkCanteen(FALSE, FALSE)) != AI_ACTION_NONE )
		return bAction;

	bAction = TryRestIfLowBreath();
	if ( bAction == AI_ACTION_ABSOLUTELY_NONE )
		return AI_ACTION_NONE;
	if ( bAction != AI_ACTION_NONE )
		return bAction;

	if ( TryWaitIfBeingBandaged() == AI_ACTION_ABSOLUTELY_NONE )
		return AI_ACTION_NONE;

	if ( (bAction = TryEnemyPeaceSkillsCorpsesBombsMedics(TRUE)) != AI_ACTION_NONE )
		return bAction;

	if ( !AssessYellowNoise() )
	{
		return AI_ACTION_NONE;
	}

	if ( (bAction = TryLookTowardNoise()) != AI_ACTION_NONE )
		return bAction;

	if ( (bAction = TryRadioYellowAlert()) != AI_ACTION_NONE )
		return bAction;

	if ( !(m_pSoldier->flags.uiStatusFlags & SOLDIER_COWERING) )
	{
		bAction = TrySeekNoise();
		if ( bAction == AI_ACTION_ABSOLUTELY_NONE )
			return AI_ACTION_NONE;
		if ( bAction != AI_ACTION_NONE )
			return bAction;

		if ( (bAction = TrySeekFriendInTrouble(FALSE, FALSE)) != AI_ACTION_NONE )
			return bAction;

		if ( (bAction = TryTakeCoverFromNoise()) != AI_ACTION_NONE )
			return bAction;
	}

	// SWITCH TO GREEN: determine if soldier acts as if nothing at all was wrong
	if ( (INT16)PreRandom(100) < 50 )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("nothing to do, switch to green") );
		m_pSoldier->aiData.bBypassToGreen = 15;
		return DecideActionGreen( m_pSoldier );
	}

	if ( (bAction = TryCrouchOrRaiseWeapon()) != AI_ACTION_NONE )
		return bAction;

	if ( (bAction = TryFocusScanArea()) != AI_ACTION_NONE )
		return bAction;

	m_pSoldier->aiData.usActionData = NOWHERE;
	return AI_ACTION_NONE;
}

INT8 DecideActionYellow( SOLDIERTYPE *pSoldier )
{
	LegacyDecideYellow decider( pSoldier );
	return decider.Execute();
}
