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
	#include "Scheduling.h"
	#include "Message.h"
	#include "Structure Wrap.h"
	#include "pathai.h"
	#include "Render Fun.h"
	#include "Soldier macros.h"
	#include "los.h"
	#include "Buildings.h"
	#include "strategicmap.h"
	#include "Quests.h"
	#include "Map Screen Interface Map.h"
	#include "GameSettings.h"
	#include "rotting corpses.h"
	#include "Text.h"
	#include "Game Clock.h"
	#include "SmokeEffects.h"
	#include "SkillCheck.h"
	#include "Explosion Control.h"
	#include "Campaign.h"
	#include "ArtillerySAM.h"
	#include "Strategic AI.h"

// sevenfm_AI: shared context initialization and unified cross-state helpers for combat AI

static BOOLEAN DecideBaseSoldierCondTrue( SOLDIERTYPE *pSoldier )  { return TRUE; }
static BOOLEAN DecideBaseSoldierCondFalse( SOLDIERTYPE *pSoldier ) { return FALSE; }

LegacyDecideBase::LegacyDecideBase( SOLDIERTYPE *pSoldier )
	: m_pSoldier( pSoldier )
	, m_bInWater( 0 )
	, m_bInDeepWater( 0 )
	, m_bInGas( 0 )
	, m_sSmokeSpot( NOWHERE )
	, m_bSmokeLevel( 0 )
#ifdef _DEBUG
	, m_fEnvInitialized( FALSE )
#endif
{
}

BOOLEAN LegacyDecideBase::InitCommonState()
{
	// sevenfm: disable stealth mode
	m_pSoldier->bStealthMode = FALSE;
	// disable reverse movement mode
	m_pSoldier->bReverse = FALSE;
	// sevenfm: initialize data
	m_pSoldier->bWeaponMode = WM_NORMAL;
	// reset stop seek counter
	m_pSoldier->StopSeekReset();

	// sevenfm: stop right here if can't do anything
	if ( m_pSoldier->bActionPoints <= 0 || m_pSoldier->IsUnconscious() ) // Action points can be negative
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("No action points - nothing to do!") );
		m_pSoldier->aiData.usActionData = NOWHERE;
		return FALSE;
	}

	return TRUE;
}

void LegacyDecideBase::InitPeaceEnvironment()
{
	m_bInDeepWater = DeepWater( m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel );
	m_bInWater = Water( m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel );
	m_bInGas = InGas( m_pSoldier, m_pSoldier->sGridNo );
#ifdef _DEBUG
	m_fEnvInitialized = TRUE;
#endif
}

void LegacyDecideBase::HandleGasMaskEquipAndRemove( BOOLEAN fCheckHasGasMask )
{
#ifdef _DEBUG
	Assert( m_fEnvInitialized );
#endif
	// sevenfm: chance to wear gas mask if soldier sees gas nearby
	if ( SoldierAI(m_pSoldier) &&
		m_pSoldier->CheckInitialAP() &&
		(!fCheckHasGasMask || m_pSoldier->HasGasMask()) &&
		!m_pSoldier->WearsGasMask() &&
		FindClosestVisibleSmoke(m_pSoldier, m_sSmokeSpot, m_bSmokeLevel, TRUE, TACTICAL_RANGE / 2) &&
		Chance(10 + SoldierDifficultyLevel(m_pSoldier) * 10) )
	{
		WearGasMaskIfAvailable( m_pSoldier );
	}

	// sevenfm: possibly remove gas mask
	if ( SoldierAI(m_pSoldier) &&
		m_pSoldier->CheckInitialAP() &&
		gbWorldSectorZ == 0 &&
		m_pSoldier->WearsGasMask() &&
		!InGas(m_pSoldier, m_pSoldier->sGridNo) &&
		!m_pSoldier->aiData.bUnderFire &&
		!FindClosestGas(m_pSoldier, m_sSmokeSpot, m_bSmokeLevel, TACTICAL_RANGE / 2) &&
		Chance(10 + SoldierDifficultyLevel(m_pSoldier) * 10) )
	{
		RemoveGasMask( m_pSoldier );
	}
}

BOOLEAN LegacyDecideBase::TryTurnOffFlashlight( BOOLEAN fCheckCondition )
{
	if ( SoldierAI(m_pSoldier) &&
		(m_pSoldier->usSoldierFlagMask2 & SOLDIER_AI_FLASHLIGHT) &&
		IsActionAffordable(m_pSoldier, AI_ACTION_SWITCH_FLASHLIGHT) &&
		(!gfTurnBasedAI || m_pSoldier->bActionPoints == m_pSoldier->bInitialActionPoints) &&
		(!fCheckCondition || !AIUseFlashlightCondition(m_pSoldier, m_pSoldier->ubDirection) || m_pSoldier->aiData.bAlertStatus >= STATUS_RED) )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("turn off flashlight") );
		m_pSoldier->aiData.bAction = AI_ACTION_SWITCH_FLASHLIGHT;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryDropScubaFins()
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[when not in water, drop scuba fins]") );

	if ( m_pSoldier->CheckInitialAP() &&
		!Water(m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel) &&
		m_pSoldier->inv[LEGPOS].exists() &&
		HasItemFlag(m_pSoldier->inv[LEGPOS].usItem, SCUBA_FINS) &&
		IsActionAffordable(m_pSoldier, AI_ACTION_DROP_ITEM) )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("found scuba fins in LEGPOS, drop to the ground") );

		m_pSoldier->inv[LEGPOS].fFlags |= OBJECT_AI_UNUSABLE;
		m_pSoldier->aiData.usActionData = LEGPOS;

		m_pSoldier->aiData.bAction = AI_ACTION_DROP_ITEM;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryStopDragging()
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Stop dragging]") );

	if ( SoldierAI(m_pSoldier) &&
		m_pSoldier->bActionPoints > 0 &&
		m_pSoldier->IsDragging() )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("stop dragging") );
		m_pSoldier->aiData.bAction = AI_ACTION_CANCEL_DRAG;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryStopFocusing()
{
	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->IsFocusing() &&
		m_pSoldier->usSkillCounter[SOLDIER_COUNTER_FOCUS] > 1 &&
		Chance(m_pSoldier->usSkillCounter[SOLDIER_COUNTER_FOCUS] * 10) )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("stop focusing") );
		m_pSoldier->aiData.bAction = AI_ACTION_STOP_FOCUS;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryDrinkCanteen( BOOLEAN fRequireSafeOrLowBreath, BOOLEAN fSafeSpot )
{
#ifdef _DEBUG
	Assert( m_fEnvInitialized );
#endif
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[drink if low on breath]") );

	if ( m_pSoldier->CheckInitialAP() &&
		!m_bInWater &&
		(!fRequireSafeOrLowBreath || fSafeSpot || m_pSoldier->bBreath < OKBREATH) &&
		m_pSoldier->IsMercBodyType() &&
		(m_pSoldier->bBreath < m_pSoldier->bBreathMax * 3 / 4 || m_pSoldier->bBreath < OKBREATH) &&
		(Chance((100 - 100 * m_pSoldier->bBreath / m_pSoldier->bBreathMax) * (100 - 100 * m_pSoldier->bBreath / m_pSoldier->bBreathMax) / 100) || m_pSoldier->bBreath < OKBREATH) &&
		!(m_pSoldier->usSoldierFlagMask2 & SOLDIER_USED_CANTEEN) &&
		IsActionAffordable(m_pSoldier, AI_ACTION_DRINK_CANTEEN) &&
		FindCanteen(m_pSoldier) != NO_SLOT )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("drink from canteen") );
		m_pSoldier->aiData.bAction = AI_ACTION_DRINK_CANTEEN;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryWaitIfBeingBandaged()
{
#ifdef _DEBUG
	Assert( m_fEnvInitialized );
#endif
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Being bandaged]") );

	if ( AICheckIsBandaged(m_pSoldier) && !m_bInWater && !m_bInGas )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("ubServiceCount %d, wait", m_pSoldier->ubServiceCount) );
		m_pSoldier->aiData.bAction = AI_ACTION_NONE;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryFocusScanArea()
{
	if ( (gfTurnBasedAI || m_pSoldier->CheckInitialAP()) &&
		SoldierAI(m_pSoldier) &&
		WeaponReady(m_pSoldier) &&
		AIGunInHandScoped(m_pSoldier) &&
		m_pSoldier->bActionPoints >= APBPConstants[AP_SPOTTER] &&
		!m_pSoldier->IsFocusing() &&
		m_pSoldier->CanUseSkill(SKILLS_FOCUS, FALSE) &&
		(AIRoleSniper(m_pSoldier) || Chance(10 * SoldierDifficultyLevel(m_pSoldier))) )
	{
		INT32 sFocusSpot;
		INT8 bFocusLevel;

		if ( FindRandomFocusSpot(m_pSoldier, sFocusSpot, bFocusLevel, Chance(75)) )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("start focusing at location: spot %d level %d", sFocusSpot, bFocusLevel) );

			m_pSoldier->ubAISkillUse = SKILLS_FOCUS;
			m_pSoldier->aiData.usActionData = sFocusSpot;
			m_pSoldier->bTargetLevel = bFocusLevel;

			if ( !gfTurnBasedAI )
			{
				m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
				m_pSoldier->aiData.usNextActionData = RealtimeDelay( m_pSoldier );
			}

			m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TrySeekFriendInTrouble( BOOLEAN fUsePythDistance, BOOLEAN fCivilianOrMilitiaPause )
{
	BOOLEAN fClimb;
	INT32 sClosestFriend = ClosestReachableFriendInTrouble( m_pSoldier, &fClimb );

	DebugAI( AI_MSG_INFO, m_pSoldier, String("sClosestFriend %d", sClosestFriend) );

	if ( !TileIsOutOfBounds(sClosestFriend) )
	{
		INT32 iChance = 80 - (fUsePythDistance ? PythSpacesAway(m_pSoldier->sGridNo, sClosestFriend) : SpacesAway(m_pSoldier->sGridNo, sClosestFriend));
		INT32 iSneaky = 10;

		switch ( m_pSoldier->aiData.bOrders )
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

		switch ( m_pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:      iChance += -10; iSneaky +=  15; break;
		case BRAVESOLO:                                      break;
		case BRAVEAID:       iChance +=  20; iSneaky += -10; break;
		case CUNNINGSOLO:                    iSneaky +=  30; break;
		case CUNNINGAID:     iChance +=  20; iSneaky +=  20; break;
		case AGGRESSIVE:     iChance += -20; iSneaky += -20; break;
		case ATTACKSLAYONLY: iChance += -20; iSneaky += -20; break;
		}

		iChance -= (100 - m_pSoldier->bBreath);

		if ( m_pSoldier->aiData.bOrders == STATIONARY )
		{
			iChance = 0;
		}

		DebugAI( AI_MSG_INFO, m_pSoldier, String("chance to move to closest friend %d", iChance) );

		if ( (INT16)PreRandom(100) < iChance )
		{
			m_pSoldier->aiData.usActionData = GoAsFarAsPossibleTowards( m_pSoldier, sClosestFriend, AI_ACTION_SEEK_FRIEND );

			DebugAI( AI_MSG_INFO, m_pSoldier, String("found move spot to closest friend %d", m_pSoldier->aiData.usActionData) );

			if ( FindBombNearby(m_pSoldier, m_pSoldier->aiData.usActionData, BOMB_DETECTION_RANGE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("found bomb nearby! abort!") );
				m_pSoldier->aiData.usActionData = NOWHERE;
			}

			if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
			{
				if ( fClimb )
				{
					DebugAI( AI_MSG_INFO, m_pSoldier, String("need to climb") );

					if ( m_pSoldier->sGridNo == sClosestFriend )
					{
						if ( IsActionAffordable(m_pSoldier, AI_ACTION_CLIMB_ROOF) )
						{
							DebugAI( AI_MSG_INFO, m_pSoldier, String("climb here") );
							m_pSoldier->aiData.bAction = AI_ACTION_CLIMB_ROOF;
							return TRUE;
						}
					}
					else
					{
						DebugAI( AI_MSG_INFO, m_pSoldier, String("move to climb spot %d", sClosestFriend) );
						m_pSoldier->aiData.usActionData = sClosestFriend;
						m_pSoldier->aiData.bAction = AI_ACTION_MOVE_TO_CLIMB;
						return TRUE;
					}
				}
				else
				{
					DebugAI( AI_MSG_INFO, m_pSoldier, String("move to friend") );

					if ( fCivilianOrMilitiaPause && !gfTurnBasedAI )
					{
						m_pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
						m_pSoldier->aiData.usNextActionData = (UINT16)REALTIME_CIV_AI_DELAY;
					}

					m_pSoldier->aiData.bAction = AI_ACTION_SEEK_FRIEND;
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryNamedNPCScheduleOrAction( BOOLEAN fCheckScheduleAndCooldown )
{
	if ( gGameExternalOptions.fAllNamedNpcsDecideAction && m_pSoldier->ubProfile != NO_PROFILE && !gfTurnBasedAI )
	{
		if ( fCheckScheduleAndCooldown && (m_pSoldier->aiData.ubAIFlags & AI_CHECK_SCHEDULE) )
		{
			INT8 bAction = DecideActionSchedule( m_pSoldier );
			if ( bAction != AI_ACTION_NONE )
			{
				m_pSoldier->aiData.bAction = bAction;
				return TRUE;
			}
		}

		INT8 bAction = DecideActionNamedNPC( m_pSoldier );
		if ( bAction != AI_ACTION_NONE )
		{
			m_pSoldier->aiData.bAction = bAction;
			return TRUE;
		}

		if ( fCheckScheduleAndCooldown )
		{
			if ( m_pSoldier->uiTimeSinceLastSpoke && (GetJA2Clock() < m_pSoldier->uiTimeSinceLastSpoke + 60000) )
			{
				m_pSoldier->aiData.bAction = AI_ACTION_NONE;
				return TRUE;
			}
			m_pSoldier->uiTimeSinceLastSpoke = 0;
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryLeaveWaterGasOrBombPeace()
{
#ifdef _DEBUG
	Assert( m_fEnvInitialized );
#endif
	if ( m_bInDeepWater || m_bInGas || FindBombNearby(m_pSoldier, m_pSoldier->sGridNo, BOMB_DETECTION_RANGE) || RedSmokeDanger(m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel) )
	{
		m_pSoldier->aiData.usActionData = FindNearestUngassedLand( m_pSoldier );

		if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("get out of dangerous place (water, gas, bomb, red smoke)") );
			m_pSoldier->aiData.bAction = AI_ACTION_LEAVE_WATER_GAS;
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideBase::TryEnemyPeaceSkillsCorpsesBombsMedics( BOOLEAN fIsYellow )
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Skills/Corpses/Bombs/Medics]") );

	if ( m_pSoldier->bTeam != ENEMY_TEAM || !SoldierAI(m_pSoldier) )
	{
		return FALSE;
	}

	// TURN TO CLOSEST COVERT OPPONENT
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[turn to covert]") );
	if ( !(m_pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_COVERT) &&
		(gAnimControl[m_pSoldier->usAnimState].ubHeight != ANIM_PRONE || m_pSoldier->aiData.bAlertStatus >= STATUS_RED) )
	{
		UINT8 ubPerson = GetClosestFlaggedSoldierID( m_pSoldier, VISION_RANGE, OUR_TEAM, SOLDIER_COVERT_SOLDIER | SOLDIER_COVERT_CIV, FALSE );

		if ( ubPerson != NOBODY &&
			// sevenfm_AI: early-exit query
			!AIQuery::HasTeamSeeSoldier(m_pSoldier->bTeam, MercPtrs[ubPerson]) &&
			Chance(25 + 75 * MercPtrs[ubPerson]->SuspicionPercent() / 100) &&
			LOS_Soldier(m_pSoldier, MercPtrs[ubPerson], LOS_NORMAL, CALC_FROM_ALL_DIRS) )
		{
			UINT8 ubOpponentDir = AIDirection( m_pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo );

			if ( m_pSoldier->ubDirection != ubOpponentDir &&
				m_pSoldier->InternalIsValidStance(ubOpponentDir, gAnimControl[m_pSoldier->usAnimState].ubEndHeight) &&
				m_pSoldier->bActionPoints >= GetAPsToLook(m_pSoldier) )
			{
				m_pSoldier->aiData.usActionData = ubOpponentDir;

				if ( m_pSoldier->aiData.bAlertStatus >= STATUS_RED &&
					!WeaponReady(m_pSoldier) &&
					Chance(MercPtrs[ubPerson]->SuspicionPercent() / 2) &&
					PickSoldierReadyAnimation(m_pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
					(m_pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(m_pSoldier, TRUE) < 30) &&
					GetAPsToLook(m_pSoldier) + GetAPsToReadyWeapon(m_pSoldier, PickSoldierReadyAnimation(m_pSoldier, FALSE, FALSE)) <= m_pSoldier->bActionPoints )
				{
					m_pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
					m_pSoldier->aiData.usNextActionData = 0;
					DebugAI( AI_MSG_INFO, m_pSoldier, String("raise weapon after turning") );
				}

				m_pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_COVERT;
				DebugAI( AI_MSG_INFO, m_pSoldier, String("turn to closest covert opponent") );
				m_pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
				return TRUE;
			}
		}
	}

	// RAISE ALERT IF SECTOR IS JAMMED
	DebugAI( AI_MSG_INFO, m_pSoldier, String("check: raise alert if sector is jammed") );
	if ( (fIsYellow || m_pSoldier->CheckInitialAP()) &&
		m_pSoldier->CanUseRadio(TRUE) &&
		!m_pSoldier->IsJamming() &&
		SectorJammed() &&
		!m_pSoldier->RaisedAlertThisTurn() &&
		!gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_ALERT_JAMMER] );
		DebugAI( AI_MSG_INFO, m_pSoldier, String("radio operator found jammer, raise alert") );
		m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
		return TRUE;
	}

	// TURN OFF RADIO IF ACTIVE
	DebugAI( AI_MSG_INFO, m_pSoldier, String("turn off radio if active") );
	if ( m_pSoldier->CheckInitialAP() &&
		m_pSoldier->CanUseRadio(TRUE) &&
		m_pSoldier->IsUsingRadio() &&
		m_pSoldier->CanUseSkill(SKILLS_RADIO_TURNOFF, TRUE) )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("turn off radio") );
		m_pSoldier->ubAISkillUse = SKILLS_RADIO_TURNOFF;
		m_pSoldier->aiData.usActionData = NOWHERE;
		m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
		return TRUE;
	}

	// RAISE ALERT IF PERCENT OF SOLDIERS KILLED
	DebugAI( AI_MSG_INFO, m_pSoldier, String("check: raise alert if certain percent of soldiers killed") );
	if ( AIRoleOfficer(m_pSoldier) &&
		ArmyPercentKilled() > ArmyPercentKilledTolerance() &&
		!m_pSoldier->RaisedAlertThisTurn() &&
		!gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_ALERT_MANY_KILLED] );
		DebugAI( AI_MSG_INFO, m_pSoldier, String("officer found too many killed, raise alert") );
		m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
		return TRUE;
	}

	// RAISE ALERT IF FOUND CORPSE
	DebugAI( AI_MSG_INFO, m_pSoldier, String("check: raise alert if found fresh corpse") );
	if ( !m_pSoldier->RaisedAlertThisTurn() &&
		!gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition )
	{
		INT32 cnt;
		ROTTING_CORPSE *pCorpse;

		for ( cnt = 0; cnt < giNumRottingCorpse; ++cnt )
		{
			pCorpse = &(gRottingCorpse[ cnt ]);

			if ( pCorpse &&
				pCorpse->fActivated &&
				pCorpse->def.ubAIWarningValue > 0 &&
				pCorpse->def.ubType <= FMERC_FALLF &&
				!TileIsOutOfBounds(pCorpse->def.sGridNo) &&
				CorpseEnemyTeam(pCorpse) &&
				LOS_Virtual(m_pSoldier, pCorpse->def.sGridNo, pCorpse->def.bLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_WANTED_DIR) )
			{
				ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_FOUND_DEAD_BODY] );
				AddNoiseAtRandomSightCoverSpot( m_pSoldier, pCorpse->def.sGridNo, pCorpse->def.bLevel, TRUE, TRUE );
				DebugAI( AI_MSG_INFO, m_pSoldier, String("found rotting corpse, raise alert") );
				m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
				return TRUE;
			}
		}
	}

	// RAISE ALERT IF FOUND BOMB
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[raise alert if found bomb]") );
	if ( !m_pSoldier->RaisedAlertThisTurn() &&
		!gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition &&
		FindBombNearby(m_pSoldier, m_pSoldier->sGridNo, BOMB_DETECTION_RANGE) )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_ALERT_BOMB], m_pSoldier->GetName() );
		DebugAI( AI_MSG_INFO, m_pSoldier, String("found bomb, raise alert") );
		m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
		return TRUE;
	}

	// RAISE ALERT IF FOUND SMOKE
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[raise alert if found smoke]") );
	if ( !m_pSoldier->RaisedAlertThisTurn() &&
		!gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition &&
		FindClosestVisibleSmoke(m_pSoldier, m_sSmokeSpot, m_bSmokeLevel, FALSE) )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_ALERT_SMOKE] );
		AddNoiseAtRandomSightCoverSpot( m_pSoldier, m_sSmokeSpot, m_bSmokeLevel, TRUE, TRUE );
		DebugAI( AI_MSG_INFO, m_pSoldier, String("found smoke, raise alert") );
		m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
		return TRUE;
	}

	// CAPTURED FRIENDS
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[captured friends]") );
	if ( gGameExternalOptions.fAllowPrisonerSystem )
	{
		UINT8 ubPerson = GetClosestFlaggedSoldierID( m_pSoldier, VISION_RANGE, ENEMY_TEAM, SOLDIER_POW, TRUE );

		if ( ubPerson != NOBODY )
		{
			if ( !m_pSoldier->RaisedAlertThisTurn() &&
				!gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("found handcuffed soldier %d at spot %d, raise alert", ubPerson, MercPtrs[ubPerson]->sGridNo) );
				ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_ALERT_HANDCUFF], MercPtrs[ubPerson]->GetName() );
				m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
				return TRUE;
			}

			if ( fIsYellow &&
				(!MercPtrs[ubPerson]->inv[HANDPOS].exists() ||
				!HasItemFlag((&(MercPtrs[ubPerson]->inv[HANDPOS]))->usItem, HANDCUFFS) ||
				!Item[(&(MercPtrs[ubPerson]->inv[HANDPOS]))->usItem].metal ||
				FindToolkit(MercPtrs[ubPerson]) != NO_SLOT ||
				FindLocksmithKit(MercPtrs[ubPerson]) != NO_SLOT) )
			{
				if ( SpacesAway(m_pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo) <= 1 )
				{
					UINT8 ubDesiredMercDir = AIDirection( m_pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo );

					if ( m_pSoldier->ubDirection != ubDesiredMercDir )
					{
						if ( m_pSoldier->InternalIsValidStance(ubDesiredMercDir, gAnimControl[m_pSoldier->usAnimState].ubEndHeight) )
						{
							m_pSoldier->aiData.usActionData = ubDesiredMercDir;
							m_pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
							return TRUE;
						}
					}
					else
					{
						m_pSoldier->aiData.bAction = AI_ACTION_FREE_PRISONER;
						return TRUE;
					}
				}
				else
				{
					m_pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards( m_pSoldier, MercPtrs[ubPerson]->sGridNo, 0, AI_ACTION_SEEK_FRIEND, 0 );

					if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
					{
						m_pSoldier->aiData.bAction = AI_ACTION_SEEK_FRIEND;
						return TRUE;
					}
				}
			}
		}
	}

	// DRUGGED FRIENDS
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[drugged friends]") );
	{
		UINT8 ubPerson = GetClosestSeenDruggedFriendID( m_pSoldier );

		if ( ubPerson != NOBODY &&
			!m_pSoldier->RaisedAlertThisTurn() &&
			!gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("found drugged soldier %d at spot %d, raise alert", ubPerson, MercPtrs[ubPerson]->sGridNo) );
			ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[fIsYellow ? MSG113_ENEMY_ALERT_DRUGGED : MSG113_ENEMY_ALERT_HANDCUFF], MercPtrs[ubPerson]->GetName() );
			m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
			return TRUE;
		}
	}

	// MEDIC
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[medic]") );
	if ( DecideMedic(m_pSoldier) )
	{
		return TRUE;
	}

	// INSPECT COVERT SOLDIER
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[inspect covert]") );
	if ( HAS_SKILL_TRAIT(m_pSoldier, SQUADLEADER_NT) )
	{
		UINT8 ubPerson = GetClosestFlaggedSoldierID( m_pSoldier, VISION_RANGE, OUR_TEAM, SOLDIER_COVERT_SOLDIER | SOLDIER_COVERT_CIV, TRUE );

		if ( ubPerson != NOBODY &&
			m_pSoldier->pathing.bLevel == MercPtrs[ubPerson]->pathing.bLevel &&
			m_pSoldier->CanInspect(MercPtrs[ubPerson]) &&
			m_pSoldier->RadioCallValue() == 0 &&
			Random(100) < MercPtrs[ubPerson]->SuspicionPercent() )
		{
			UINT8 ubFriendsNearby = CountNearbyFriends( m_pSoldier, m_pSoldier->sGridNo, DAY_VISION_RANGE / 4 );
			UINT8 ubSoldierDifficulty = SoldierDifficultyLevel( m_pSoldier );

			m_pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards( m_pSoldier, MercPtrs[ubPerson]->sGridNo, 0, AI_ACTION_SEEK_NOISE, 0 );

			if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
			{
				if ( IsActionAffordable(m_pSoldier, AI_ACTION_FAKE_ALERT) &&
					gTacticalStatus.Team[m_pSoldier->bTeam].bMenInSector > 1 &&
					ubFriendsNearby < 1 + NUM_SKILL_TRAITS(m_pSoldier, SQUADLEADER_NT) &&
					Chance(10 * ubSoldierDifficulty) )
				{
					m_pSoldier->aiData.bNextAction = AI_ACTION_SEEK_NOISE;
					m_pSoldier->aiData.usNextActionData = m_pSoldier->aiData.usActionData;
					DebugAI( AI_MSG_INFO, m_pSoldier, String("officer: found suspicious soldier, call for help") );
					m_pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
					return TRUE;
				}

				DebugAI( AI_MSG_INFO, m_pSoldier, String("officer: move to inspect suspicious soldier") );
				m_pSoldier->aiData.bAction = AI_ACTION_SEEK_NOISE;
				return TRUE;
			}
		}
	}

	return FALSE;
}

////////////////////////////////////////////////////////////////////////////
// LegacyDecideCombatBase
////////////////////////////////////////////////////////////////////////////

LegacyDecideCombatBase::LegacyDecideCombatBase( SOLDIERTYPE *pSoldier )
	: LegacyDecideBase( pSoldier )
	, m_ubCanMove( 0 )
	, m_bInGasSpot( 0 )
	, m_fSectorAttack( FALSE )
	, m_fDangerousSpot( FALSE )
	, m_fSafeSpot( FALSE )
	, m_fProneSightCover( FALSE )
	, m_fAnyCover( FALSE )
	, m_sClosestOpponent( NOWHERE )
	, m_sClosestPossiblySeenOpponent( NOWHERE )
	, m_sClosestSeekSpot( NOWHERE )
	, m_bClosestSeekLevel( 0 )
	, m_ubThreatID( NOBODY )
	, m_sThreatSpot( NOWHERE )
	, m_bThreatLevel( 0 )
	, m_ubSeekType( SEEK_NORMAL )
	, m_fSeekClimb( FALSE )
#ifdef _DEBUG
	, m_fCombatAssessed( FALSE )
#endif
{
	memset( &m_BestShot, 0, sizeof( m_BestShot ) );
	memset( &m_BestThrow, 0, sizeof( m_BestThrow ) );
}

void LegacyDecideCombatBase::PossiblyUpdateTeamKnowledge()
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Possibly update knowledge]") );
	if ( m_pSoldier->bTeam == ENEMY_TEAM &&
		SoldierAI(m_pSoldier) &&
		(gfTurnBasedAI || m_pSoldier->CheckInitialAP()) )
	{
		PossiblyUpdateKnowledge( m_pSoldier );
	}
}

void LegacyDecideCombatBase::InitCombatWaterGasAndMask()
{
	m_bInWater = Water( m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel );
	m_bInDeepWater = WaterTooDeepForAttacks( m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel );
	m_bInGas = InGas( m_pSoldier, m_pSoldier->sGridNo );
	m_bInGasSpot = InGasSpot( m_pSoldier, m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel );

#ifdef _DEBUG
	m_fEnvInitialized = TRUE;
	m_fCombatAssessed = TRUE;
#endif

	if ( !m_bInGas && (gWorldSectorX == TIXA_SECTOR_X && gWorldSectorY == TIXA_SECTOR_Y) )
	{
		// only chance if we happen to be caught with our gas mask off
		if ( PreRandom(10) == 0 && WearGasMaskIfAvailable(m_pSoldier) )
		{
			m_bInGas = InGas( m_pSoldier, m_pSoldier->sGridNo );
			m_bInGasSpot = InGasSpot( m_pSoldier, m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel );
		}
	}

	// Only put mask on in gas
	if ( (m_bInGas || InSmoke(m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel, FALSE)) && WearGasMaskIfAvailable(m_pSoldier) ) // dnl ch40 200909
	{
		m_bInGas = InGas( m_pSoldier, m_pSoldier->sGridNo );
		m_bInGasSpot = InGasSpot( m_pSoldier, m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel );
	}

	HandleGasMaskEquipAndRemove( TRUE );
}

BOOLEAN LegacyDecideCombatBase::TryStopCowering()
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Stop cowering]") );
	if ( SoldierAI(m_pSoldier) &&
		m_pSoldier->bActionPoints > 0 &&
		m_pSoldier->stats.bLife >= OKLIFE &&
		!m_pSoldier->bCollapsed &&
		!m_pSoldier->bBreathCollapsed &&
		m_pSoldier->IsCowering() )
	{
		m_pSoldier->aiData.bAction = AI_ACTION_STOP_COWERING;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideCombatBase::TryStopGivingAid()
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Stop giving aid]") );
	if ( SoldierAI(m_pSoldier) &&
		m_pSoldier->bActionPoints > 0 &&
		m_pSoldier->stats.bLife >= OKLIFE &&
		!m_pSoldier->bCollapsed &&
		!m_pSoldier->bBreathCollapsed &&
		m_pSoldier->IsGivingAid() )
	{
		m_pSoldier->aiData.bAction = AI_ACTION_STOP_MEDIC;
		return TRUE;
	}

	return FALSE;
}

void LegacyDecideCombatBase::TryCreateScubaFins()
{
#ifdef _DEBUG
	Assert( m_fCombatAssessed );
#endif
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[when in deep water, create scuba fins]") );

	if ( m_ubCanMove &&
		m_bInDeepWater &&
		m_pSoldier->bTeam == ENEMY_TEAM &&
		m_pSoldier->IsFlanking() &&
		m_pSoldier->CheckInitialAP() &&
		Chance(25) &&
		20 * SoldierDifficultyLevel(m_pSoldier) >= 100 - HighestPlayerProgressPercentage() &&
		!FindNotDeepWaterNearby(m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel) &&
		FindUsableItemWithFlag(m_pSoldier, SCUBA_FINS) == NO_SLOT )
	{
		UINT16 usItem;
		if ( GetFirstItemWithFlag(&usItem, SCUBA_FINS) )
		{
			OBJECTTYPE newobj;
			CreateItem( usItem, 80 + Random(20), &newobj );
			newobj.fFlags |= OBJECT_UNDROPPABLE;

			if ( AutoPlaceObject(m_pSoldier, &newobj, FALSE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("successfully created and placed scuba fins in inventory") );
			}
		}
	}
}

BOOLEAN LegacyDecideCombatBase::TryTraitSkills()
{
#ifdef _DEBUG
	Assert( m_fCombatAssessed );
#endif
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[trait skills]") );
	// Flugente: trait skills
	// sevenfm: don't use skill when in interrupt
	if ( !m_bInWater &&
		!m_bInGas &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		m_pSoldier->bTeam == ENEMY_TEAM &&
		m_pSoldier->CheckInitialAP() &&
		m_pSoldier->CanUseRadio(TRUE) )
	{
		UINT32 tmp;
		INT32 iArtilleryGridNo = NOWHERE;

		BOOLEAN fJamming = m_pSoldier->IsJamming();
		BOOLEAN fScanning = m_pSoldier->IsScanning();
		BOOLEAN fListening = m_pSoldier->IsListening();
		BOOLEAN fSectorJammed = SectorJammed();
		BOOLEAN fUsingRadio = m_pSoldier->IsUsingRadio();
		BOOLEAN fTeamSawEnemy = TeamSawEnemyPublic( m_pSoldier->bTeam, SEEN_3_TURNS_AGO );
		BOOLEAN fPlayerCanCallArtillery = TeamCanOrderArtilleryStrike( OUR_TEAM );
		BOOLEAN fPlayerCanCallReinforcements = MoreFriendsThanEnemiesInNearbysectors( OUR_TEAM, gWorldSectorX, gWorldSectorY, gbWorldSectorZ );
		BOOLEAN fPlayerJamming = TeamHasJammingRadioOperator( OUR_TEAM );
		BOOLEAN fPlayerListening = TeamHasListeningRadioOperator( OUR_TEAM );

		DebugAI( AI_MSG_INFO, m_pSoldier, String("fJamming %d fScanning %d fListening %d fSectorJammed %d fUsingRadio %d fTeamSawEnemy %d fPlayerCanCallArtillery %d fPlayerCanCallReinforcements %d fPlayerJamming %d", fJamming, fScanning, fListening, fSectorJammed, fUsingRadio, fTeamSawEnemy, fPlayerCanCallArtillery, fPlayerCanCallReinforcements, fPlayerJamming) );

		BOOLEAN fCanCallReinforcements = !fPlayerJamming;
		BOOLEAN fCanCallArtillery = m_pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, FALSE) && ( m_pSoldier->CanAnyArtilleryStrikeBeOrdered(&tmp) || SAMArtillery::CanTeamOrderSAMArtilleryStrike(m_pSoldier->sSectorX, m_pSoldier->sSectorY, m_pSoldier->bTeam, m_pSoldier) );

		BOOLEAN fCanScan = m_pSoldier->CanUseSkill( SKILLS_RADIO_SCAN_FOR_JAM, FALSE );
		BOOLEAN fCanListen = m_pSoldier->CanUseSkill( SKILLS_RADIO_LISTEN, FALSE );
		BOOLEAN fCanJam = m_pSoldier->CanUseSkill( SKILLS_RADIO_JAM, FALSE );
		BOOLEAN fCanTurnOff = m_pSoldier->CanUseSkill( SKILLS_RADIO_TURNOFF, FALSE );

		DebugAI( AI_MSG_INFO, m_pSoldier, String("fCanCallReinforcements %d fCanCallArtillery %d fCanScan %d fCanListen %d fCanJam %d fCanTurnOff %d", fCanCallReinforcements, fCanCallArtillery, fCanScan, fCanListen, fCanJam, fCanTurnOff) );

		BOOLEAN fWantCallReinforcements = fCanCallReinforcements && gbWorldSectorZ == 0 && MoreFriendsThanEnemiesInNearbysectors( m_pSoldier->bTeam, m_pSoldier->sSectorX, m_pSoldier->sSectorY, m_pSoldier->bSectorZ );
		BOOLEAN fWantCallArtillery = fCanCallArtillery && gbWorldSectorZ == 0 && !RedSmokeOnMap() && GetBestAoEGridNo( m_pSoldier, &iArtilleryGridNo, max(1, min(TACTICAL_RANGE, (INT16)gSkillTraitValues.usVOMortarRadius)), 1, 4 - gGameOptions.ubDifficultyLevel / 2, DecideBaseSoldierCondTrue, DecideBaseSoldierCondFalse );

		BOOLEAN fWantScan = fCanScan && fPlayerJamming;
		BOOLEAN fWantJam = fCanJam && gbWorldSectorZ == 0 && !fPlayerJamming && !fWantCallReinforcements && !fWantCallArtillery && (fPlayerCanCallArtillery || fPlayerCanCallReinforcements || fPlayerListening || FindRemoteBombsInSector() && WeAttack(m_pSoldier->bTeam) && gSkillTraitValues.fVOJammingBlocksRemoteBombs);
		BOOLEAN fWantListen = fCanListen && !fWantJam && !fWantScan && gSkillTraitValues.sVOListeningHearingBonus > 5 && (NightTime() || RainIntensity() > 0 || !fTeamSawEnemy || TileIsOutOfBounds(m_sClosestOpponent) || gbWorldSectorZ > 0);

		DebugAI( AI_MSG_INFO, m_pSoldier, String("fWantCallReinforcements %d fWantCallArtillery %d fWantScan %d fWantJam %d fWantListen %d", fWantCallReinforcements, fWantCallArtillery, fWantScan, fWantJam, fWantListen) );

		if ( (fWantCallReinforcements || fWantCallArtillery) && fJamming )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("want to call reinforcements or order artillery strike, try to stop jamming") );
			if ( m_pSoldier->CanUseSkill(SKILLS_RADIO_TURNOFF, TRUE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("turn off radio") );
				m_pSoldier->ubAISkillUse = SKILLS_RADIO_TURNOFF;
				m_pSoldier->aiData.usActionData = NOWHERE;
				m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
				return TRUE;
			}
		}
		else if ( fWantCallArtillery && !fSectorJammed )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("want to order artillery strike") );
			if ( m_pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("order artillery strike") );
				m_pSoldier->ubAISkillUse = SKILLS_RADIO_ARTILLERY;
				m_pSoldier->aiData.usActionData = iArtilleryGridNo;
				m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
				return TRUE;
			}
		}
		else if ( fWantScan && !fScanning )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("want to find enemy jammer") );
			if ( m_pSoldier->CanUseSkill(SKILLS_RADIO_SCAN_FOR_JAM, TRUE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("start scanning") );
				m_pSoldier->ubAISkillUse = SKILLS_RADIO_SCAN_FOR_JAM;
				m_pSoldier->aiData.usActionData = NOWHERE;
				m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
				return TRUE;
			}
		}
		else if ( fWantJam && !fJamming )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("want to jam communications") );
			if ( m_pSoldier->CanUseSkill(SKILLS_RADIO_JAM, TRUE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("start jamming") );
				m_pSoldier->ubAISkillUse = SKILLS_RADIO_JAM;
				m_pSoldier->aiData.usActionData = NOWHERE;
				m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
				return TRUE;
			}
		}
		else if ( fWantListen && !fListening )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("want to listen to know enemy location") );
			if ( m_pSoldier->CanUseSkill(SKILLS_RADIO_LISTEN, FALSE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("start listening") );
				m_pSoldier->ubAISkillUse = SKILLS_RADIO_LISTEN;
				m_pSoldier->aiData.usActionData = NOWHERE;
				m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
				return TRUE;
			}
		}
		else if ( !fWantJam && !fWantScan && !fWantListen && fUsingRadio )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("don't want to use radio anymore") );
			if ( m_pSoldier->CanUseSkill(SKILLS_RADIO_TURNOFF, TRUE) )
			{
				DebugAI( AI_MSG_INFO, m_pSoldier, String("turn off radio") );
				m_pSoldier->ubAISkillUse = SKILLS_RADIO_TURNOFF;
				m_pSoldier->aiData.usActionData = NOWHERE;
				m_pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
				return TRUE;
			}
		}
	}

	return FALSE;
}

void LegacyDecideCombatBase::CheckStopRetreating()
{
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[check to stop retreating]") );
	if ( SoldierAI(m_pSoldier) &&
		m_pSoldier->CheckInitialAP() &&
		m_pSoldier->RetreatActive() &&
		m_pSoldier->RetreatValue() < RETREAT_DURATION )
	{
		if ( !AICheckUnderAttack(m_pSoldier, m_pSoldier->sGridNo, FALSE) &&
			SpotDangerLevel(m_pSoldier, m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel) < 2 &&
			AnyCoverAtSpot(m_pSoldier, m_pSoldier->sGridNo) &&
			SightCoverAtSpot(m_pSoldier, m_pSoldier->sGridNo, ANIM_STAND, FALSE) )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("current spot is safe, stop retreating") );
			m_pSoldier->StopTacticalOrder();
		}
	}
}

BOOLEAN LegacyDecideCombatBase::TryExecuteRetreatMove( INT32 sThreatGridNo, INT8 bThreatLevel )
{
#ifdef _DEBUG
	Assert( m_fCombatAssessed );
#endif
	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("search for retreat spot") );
	INT32 sRetreatSpot = FindRetreatSpot( m_pSoldier );

	if ( !TileIsOutOfBounds(sRetreatSpot) )
	{
		DebugAI( AI_MSG_TOPIC, m_pSoldier, String("found retreat spot %d", sRetreatSpot) );

		m_pSoldier->aiData.usActionData = sRetreatSpot;

		// alt movement mode for retreat
		if ( DecideRetreatReverse(m_pSoldier, sThreatGridNo, bThreatLevel) )
		{
			return TRUE;
		}

		m_pSoldier->aiData.bAction = AI_ACTION_TAKE_COVER;
		return TRUE;
	}
	else if ( m_pSoldier->CheckInitialAP() &&
		(m_pSoldier->bTeam == MILITIA_TEAM || !m_fAnyCover && (m_pSoldier->InShock() || m_pSoldier->aiData.bWoundShock > 0)) &&
		m_pSoldier->bActionPoints > APBPConstants[AP_MAXIMUM] / 2 )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("couldn't find retreat spot, try to run away") );
		m_pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents( m_pSoldier );

		if ( !TileIsOutOfBounds(m_pSoldier->aiData.usActionData) )
		{
			m_pSoldier->aiData.bAction = AI_ACTION_RUN_AWAY;
			return TRUE;
		}
	}

	return FALSE;
}

INT8 LegacyDecideCombatBase::TryExecutePreparedThrow( const ATTACKTYPE &bestThrow, BOOLEAN fCheckDelayedGrenade )
{
	DebugAI( AI_MSG_INFO, m_pSoldier, String("prepare throw at spot %d level %d aimtime %d", bestThrow.sTarget, bestThrow.bTargetLevel, bestThrow.ubAimTime) );

	// if necessary, swap the usItem from holster into the hand position
	if ( bestThrow.bWeaponIn != HANDPOS )
	{
		DebugAI( AI_MSG_INFO, m_pSoldier, String("rearrange pocket") );
		RearrangePocket( m_pSoldier, HANDPOS, bestThrow.bWeaponIn, FOREVER );
	}

	if ( fCheckDelayedGrenade )
	{
		INT16 sTooCloseDistance = DAY_VISION_RANGE / 4;
		if ( PythSpacesAway(m_pSoldier->sGridNo, bestThrow.sTarget) < sTooCloseDistance ||
			// sevenfm_AI: early-exit queries
			AIQuery::HasNearbyFriends(m_pSoldier, bestThrow.sTarget, sTooCloseDistance) ||
			AIQuery::HasNearbyNeutrals(m_pSoldier, bestThrow.sTarget, sTooCloseDistance) )
		{
			if ( Explosive[Item[m_pSoldier->inv[HANDPOS].usItem].ubClassIndex].ubType == EXPLOSV_NORMAL )
			{
				m_pSoldier->inv[HANDPOS][0]->data.sObjectFlag |= DELAYED_GRENADE_EXPLOSION;
			}
		}
	}

	// stand up before throwing if needed
	if ( gAnimControl[m_pSoldier->usAnimState].ubEndHeight < bestThrow.ubStance &&
		m_pSoldier->InternalIsValidStance(AIDirection(m_pSoldier->sGridNo, bestThrow.sTarget), bestThrow.ubStance) )
	{
		m_pSoldier->aiData.usActionData = bestThrow.ubStance;
		m_pSoldier->aiData.bNextAction = AI_ACTION_TOSS_PROJECTILE;
		m_pSoldier->aiData.usNextActionData = bestThrow.sTarget;
		m_pSoldier->aiData.bNextTargetLevel = bestThrow.bTargetLevel;
		m_pSoldier->aiData.bAimTime = bestThrow.ubAimTime;
		return AI_ACTION_CHANGE_STANCE;
	}
	else
	{
		m_pSoldier->aiData.usActionData = bestThrow.sTarget;
		m_pSoldier->bTargetLevel = bestThrow.bTargetLevel;
		m_pSoldier->aiData.bAimTime = bestThrow.ubAimTime;
	}

	return AI_ACTION_TOSS_PROJECTILE;
}

BOOLEAN LegacyDecideCombatBase::TryExecuteSpecialGrenadeToss()
{
	CheckTossGrenadeSpecial( m_pSoldier, &m_BestThrow );

	if ( m_BestThrow.ubPossible && (m_pSoldier->RushAttackPrepare() || Chance(m_BestThrow.iAttackValue)) )
	{
		INT8 bAction = TryExecutePreparedThrow( m_BestThrow, TRUE );
		if ( bAction == AI_ACTION_TOSS_PROJECTILE )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("throw grenade at spot %d level %d", m_BestThrow.sTarget, m_BestThrow.bTargetLevel) );
		}
		m_pSoldier->aiData.bAction = bAction;
		return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideCombatBase::TryExecuteRadioRedAlertChance( BOOLEAN fInCombatHalfChance )
{
#ifdef _DEBUG
	Assert( m_fCombatAssessed );
#endif
	INT32 iChance;

	if ( !gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition || NeedToRadioAboutPanicTrigger() )
	{
		iChance = gbDiff[DIFF_RADIO_RED_ALERT][ SoldierDifficultyLevel(m_pSoldier) ];
	}
	else
	{
		iChance = 10 * WhatIKnowThatPublicDont( m_pSoldier, FALSE );
	}

	if ( iChance && !m_bInDeepWater )
	{
		switch ( m_pSoldier->aiData.bOrders )
		{
		case STATIONARY:       iChance +=  20; break;
		case ONGUARD:          iChance +=  15; break;
		case ONCALL:           iChance +=  10; break;
		case CLOSEPATROL:                      break;
		case RNDPTPATROL:
		case POINTPATROL:      iChance +=  -5; break;
		case FARPATROL:        iChance += -10; break;
		case SEEKENEMY:        iChance += -20; break;
		}

		switch ( m_pSoldier->aiData.bAttitude )
		{
		case DEFENSIVE:        iChance +=  20; break;
		case BRAVESOLO:        iChance += -10; break;
		case BRAVEAID:                         break;
		case CUNNINGSOLO:      iChance +=  -5; break;
		case CUNNINGAID:                       break;
		case AGGRESSIVE:       iChance += -20; break;
		case ATTACKSLAYONLY:   iChance  =   0; break;
		}

		BOOLEAN fSkipMorale = fInCombatHalfChance
			? (gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition != 0)
			: ((gTacticalStatus.fPanicFlags & PANIC_TRIGGERS_HERE) && !gTacticalStatus.Team[m_pSoldier->bTeam].bAwareOfOpposition);

		if ( !fSkipMorale )
		{
			switch ( m_pSoldier->aiData.bAIMorale )
			{
			case MORALE_HOPELESS:  iChance *= 3; break;
			case MORALE_WORRIED:   iChance *= 2; break;
			case MORALE_NORMAL:                  break;
			case MORALE_CONFIDENT: iChance /= 2; break;
			case MORALE_FEARLESS:  iChance /= 3; break;
			}
		}

		if ( fInCombatHalfChance )
		{
			iChance /= 2;
			iChance = iChance / (1 + CountFriendsUsedRadio(m_pSoldier, TACTICAL_RANGE));
		}
		else
		{
			iChance = iChance / (1 + CountFriendsUsedRadio(m_pSoldier, DAY_VISION_RANGE));
		}

		if ( (INT16)PreRandom(100) < iChance )
		{
			DebugAI( AI_MSG_INFO, m_pSoldier, String("decided to radio red alert, iChance = %d", iChance) );
			m_pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
			return TRUE;
		}
	}

	return FALSE;
}

// sevenfm_AI: check [Tactical AI] SEEK_BEST_POSITION (0 = off, 1 = special roles,
// 2 = mode 1 + GarrisonDefense regular soldiers, 3 = mode 1 + all regular soldiers)
BOOLEAN LegacyDecideCombatBase::AllowSeekBestPosition() const
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubMode = gGameExternalOptions.ubSeekBestPosition;
	if (ubMode == 0)
	{
		return FALSE;
	}

	if (AISpecialRole(pSoldier) ||
		AIRoleOfficer(pSoldier) ||
		AIRoleMarksman(pSoldier) ||
		AIRoleRPGOperator(pSoldier) ||
		AIRoleMedic(pSoldier))
	{
		return TRUE;
	}

	if (ubMode == 1)
	{
		return FALSE;
	}

	if (pSoldier->aiData.bAIMorale >= MORALE_FEARLESS || AICheckShortWeaponRange(pSoldier))
	{
		return FALSE;
	}

	if (ubMode == 2)
	{
		return GarrisonDefense(pSoldier);
	}

	return TRUE;
}
