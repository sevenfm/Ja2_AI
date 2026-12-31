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
	#include "Keys.h"
	#include "pathai.h"
	#include "Render Fun.h"
	#include "Boxing.h"
	#include "Soldier Profile.h"
	#include "soldier profile type.h"
	#include "Soldier macros.h"
	#include "los.h"
	#include "Buildings.h"
	#include "strategicmap.h"
	#include "Quests.h"
	#include "Map Screen Interface Map.h"
	#include "soldier ani.h"
	#include "rotting corpses.h"
	#include "GameSettings.h"
	#include "Dialogue Control.h"
	#include "Text.h"
	#include "Game Clock.h"
	#include "Interface Panels.h"
	#include "SmokeEffects.h"
	#include "Drugs And Alcohol.h"
	#include "SkillCheck.h"
	#include "Explosion Control.h"
	#include "Campaign.h"
	#include "TeamTurns.h"
	#include "Strategic AI.h"
#include "Feature/CampaignMod/CampaignMod.h"


// sevenfm_AI: extracted DecideActionBlack from TacticalAI/DecideAction.cpp into LegacyDecideBlack

class LegacyDecideBlack : protected LegacyDecideCombatBase
{
public:
	explicit LegacyDecideBlack( SOLDIERTYPE *pSoldier );
	INT8 Execute();

private:
	BOOLEAN AssessBlackSituation();
	BOOLEAN TryPreCombatAlertsAndEnv();
	BOOLEAN TryDrugsCovertAndSurrender();
	BOOLEAN CheckCanAttackAndPreUtility();
	BOOLEAN EvaluateBlackShot();
	void EvaluateBlackThrow();
	void EvaluateBlackMeleeAndStab();
	void ChooseBestBlackAttack();
	BOOLEAN EvaluateBlackAttacks();
	BOOLEAN TryPostEvalTacticsAndGrenades();
	// sevenfm_AI: turn-based Black AI seek-position repositioning and mid-turn resume
	BOOLEAN TryBlackSeekPosition();
	BOOLEAN TryCoverAdvanceAndArbitration();
	BOOLEAN TryBlackWatchAndAmbush();
	void ConfigureBlackGunBurstAndAutofire( INT16 &sAimTimeNoBurst, INT16 sActualAimAP );
	void ChooseBlackGunShotLocation();
	BOOLEAN TryPreShotPositioningAndFlashlight();
	BOOLEAN PrepareBlackGunAttack( INT16 sAimTimeNoBurst, INT16 sActualAimAP );
	void PrepareBlackMeleeOrThrowKnife();
	BOOLEAN ExecuteSelectedBlackAttack();
	INT8 TryBlackFallbackAndStance();

	INT32 m_sBestCover;
	INT32 m_iCoverPercentBetter;
	UINT8 m_ubBestAttackAction;
	INT8 m_bCanAttack;
	BOOLEAN m_fTryPunching;
	ATTACKTYPE m_BestStab;
	ATTACKTYPE m_BestAttack;
	INT32 m_sClosestSeenOpponent;
	BOOLEAN m_fStopMovement;
	UINT16 m_usAttackRange;
	INT32 m_sClosestThreat;
	INT8 m_bClosestThreatLevel;
	BOOLEAN m_fOvercrowded;
};

LegacyDecideBlack::LegacyDecideBlack( SOLDIERTYPE *pSoldier )
	: LegacyDecideCombatBase( pSoldier )
	, m_sBestCover( NOWHERE )
	, m_iCoverPercentBetter( 0 )
	, m_ubBestAttackAction( AI_ACTION_NONE )
	, m_bCanAttack( FALSE )
	, m_fTryPunching( FALSE )
	, m_sClosestSeenOpponent( NOWHERE )
	, m_fStopMovement( FALSE )
	, m_usAttackRange( 0 )
	, m_sClosestThreat( NOWHERE )
	, m_bClosestThreatLevel( 0 )
	, m_fOvercrowded( FALSE )
{
	memset( &m_BestStab, 0, sizeof( m_BestStab ) );
	memset( &m_BestAttack, 0, sizeof( m_BestAttack ) );
}

BOOLEAN LegacyDecideBlack::AssessBlackSituation()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	m_fSectorAttack = SectorAttack( pSoldier->bTeam );

	PossiblyUpdateTeamKnowledge();

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Prepare data]"));
	m_sClosestOpponent = ClosestKnownOpponent(pSoldier, NULL, NULL);
	m_sClosestSeenOpponent = ClosestSeenOpponent(pSoldier, NULL, NULL);
	m_sClosestPossiblySeenOpponent = ClosestPossiblySeenOpponent(pSoldier, NULL, NULL);

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Find closest reachable opponent]"));

	if (SoldierAI(pSoldier))
		//!gfHiddenInterrupt &&
		//!gTacticalStatus.fInterruptOccurred &&
		//AllowComplexAI(pSoldier))
	{
		// get the location of the closest reachable opponent
		m_sClosestSeekSpot = ClosestReachableDisturbance(pSoldier, &m_fSeekClimb, m_ubThreatID, m_sThreatSpot, m_bThreatLevel, m_ubSeekType);

		// determine opponent level		
		if (m_fSeekClimb)
		{
			if (pSoldier->pathing.bLevel > 0)
				m_bClosestSeekLevel = 0;
			else
				m_bClosestSeekLevel = 1;
		}
		else
		{
			m_bClosestSeekLevel = pSoldier->pathing.bLevel;
		}
		DebugAI(AI_MSG_INFO, pSoldier, String("closest reachable disturbance %d climb %d threat ID %d spot %d level %d type %d", m_sClosestSeekSpot, m_fSeekClimb, m_ubThreatID, m_sThreatSpot, m_bThreatLevel, m_ubSeekType));
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Stop flanking when we see enemy]"));
	// sevenfm: stop flanking when we see enemy
	if( pSoldier->IsFlanking() &&
		(pSoldier->aiData.bUnderFire ||
		// sevenfm_AI: early-exit query
		!AIQuery::HasFriendsBetweenMeAndSpotFromSpot(pSoldier, pSoldier->sTacticalSpot) ||
		!TileIsOutOfBounds(m_sClosestOpponent) && PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < MIN_FLANK_DIST) )
	{
		pSoldier->StopTacticalOrder();
		// allow another flanking attempt in the future
		pSoldier->usSoldierFlagMask2 &= ~SOLDIER_DISABLE_FLANKING;
	}	

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Black continue deep water flanking]"));
	if (pSoldier->IsFlanking() &&
		!pSoldier->aiData.bUnderFire &&
		DeepWater(pSoldier->sGridNo, pSoldier->pathing.bLevel))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("try to continue deep water flanking"));
		pSoldier->aiData.bAction = DecideActionRed(pSoldier);
		return TRUE;
	}	

	// calculate personal/team threat at current gridno
	//iTotalEnemyThreat = AICalcTotalEnemyThreatAtSpot(pSoldier, pSoldier->sGridNo);
	//iThreatTolerance = AICalcThreatTolerance(pSoldier);

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Check sight]"));
	m_fProneSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE);
	m_fAnyCover = AnyCoverAtSpot(pSoldier, pSoldier->sGridNo);
	m_fDangerousSpot = DangerousSpot(pSoldier);
	m_fSafeSpot = SafeSpot(pSoldier);	

	// can this guy move to any of the neighbouring squares ? (sets TRUE/FALSE)
	m_ubCanMove = (pSoldier->bActionPoints >= MinPtsToMove(pSoldier));

	return FALSE;
}

BOOLEAN LegacyDecideBlack::TryPreCombatAlertsAndEnv()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT8 bActionReturned;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Turn off flashlight]") );
	if ( TryTurnOffFlashlight(FALSE) )
		return TRUE;

	if ( TryStopCowering() )
		return TRUE;

	if ( TryStopGivingAid() )
		return TRUE;

	if ( TryStopDragging() )
		return TRUE;

	// raise alert for others
	if ((pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral && pSoldier->ubCivilianGroup != NON_CIV_GROUP) &&
		SoldierAI(pSoldier) &&
		!pSoldier->RaisedAlertThisTurn() &&
		!gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition &&
		IsActionAffordable(pSoldier, AI_ACTION_RED_ALERT))
	{
		ScreenMsg(FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_ALERT]);
		pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
		return TRUE;
	}

	// sevenfm_AI: allow active campaign mod to disable Tixa Warden special-case panic AI
	if ( (pSoldier->bTeam == ENEMY_TEAM || (CampaignMod::AllowVanillaWardenAI() && pSoldier->ubProfile == WARDEN)) && (gTacticalStatus.fPanicFlags & PANIC_TRIGGERS_HERE) && (gTacticalStatus.ubTheChosenOne == NOBODY) )
	{
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Possibly make chosen one]"));
		INT8 bPanicTrigger;

		bPanicTrigger = ClosestPanicTrigger( pSoldier );
		// if it's an alarm trigger and team is alerted, ignore it
		if (bPanicTrigger != -1 &&
			!(gTacticalStatus.bPanicTriggerIsAlarm[bPanicTrigger] && 
			gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition) && 
			PythSpacesAway(pSoldier->sGridNo, gTacticalStatus.sPanicTriggerGridNo[bPanicTrigger]) < 10)
		{
			PossiblyMakeThisEnemyChosenOne( pSoldier );
		}
	}
	
	// if this soldier is the "Chosen One" (enemies only)
	if (pSoldier->ubID == gTacticalStatus.ubTheChosenOne)
	{
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Panic AI]"));

		// do some special panic AI decision making
		bActionReturned = PanicAI(pSoldier,m_ubCanMove);

		// if we decided on an action while in there, we're done
		if (bActionReturned != -1)
		{
			pSoldier->aiData.bAction = bActionReturned;
			return TRUE;
		}
	}

	
	if ( pSoldier->ubProfile != NO_PROFILE )
	{
		// if they see enemies, the Queen will keep going to the staircase, but Joe will fight
		if ( (pSoldier->ubProfile == QUEEN) && m_ubCanMove )
		{
			DebugAI( AI_MSG_TOPIC, pSoldier, String("[Queen head the staircase]"));
			if ( gWorldSectorX == 3 && gWorldSectorY == MAP_ROW_P && gbWorldSectorZ == 0 && !gfUseAlternateQueenPosition )
			{
				bActionReturned = HeadForTheStairCase( pSoldier );
				if ( bActionReturned != AI_ACTION_NONE )
				{
					pSoldier->aiData.bAction = bActionReturned;
					return TRUE;
				}
			}
		}
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Water/Gas]") );
	InitCombatWaterGasAndMask();

	// calculate our morale
	pSoldier->aiData.bAIMorale = CalcMorale( pSoldier );

	TryCreateScubaFins();

	if ( TryDropScubaFins() )
		return TRUE;

	////////////////////////////////////////////////////////////////////////////
	// STUCK IN WATER OR GAS, NO COVER, GO TO NEAREST SPOT OF UNGASSED LAND
	////////////////////////////////////////////////////////////////////////////

	// when in deep water, move to closest opponent
	if (m_ubCanMove && 
		m_bInDeepWater && 
		!pSoldier->aiData.bNeutral && 
		pSoldier->aiData.bOrders == SEEKENEMY &&
		!pSoldier->IsFlanking() &&
		!TileIsOutOfBounds(m_sClosestSeekSpot))
	{
		// find closest reachable opponent, excluding opponents in deep water
		pSoldier->aiData.usActionData = m_sClosestSeekSpot;
		pSoldier->aiData.bAction = AI_ACTION_LEAVE_WATER_GAS;
		return TRUE;
	}

	// if soldier in water/gas has enough APs left to move at least 1 square
	if (m_ubCanMove && (m_bInDeepWater&& !pSoldier->IsFlanking() || m_bInGas || FindBombNearby(pSoldier, pSoldier->sGridNo, BOMB_DETECTION_RANGE) || RedSmokeDanger(pSoldier->sGridNo, pSoldier->pathing.bLevel)))
	{
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Leave water/gas/bomb]"));

		pSoldier->aiData.usActionData = FindNearestUngassedLand(pSoldier);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			pSoldier->aiData.bAction = AI_ACTION_LEAVE_WATER_GAS;
			return TRUE;
		}

		// couldn't find ANY land within 25 tiles(!), this should never happen...

		// look for best place to RUN AWAY to (farthest from the closest threat)
		pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents(pSoldier);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("found run away spot %d", pSoldier->aiData.usActionData));
			pSoldier->aiData.bAction = AI_ACTION_RUN_AWAY;
			return TRUE;
		}

		if (m_bInDeepWater || m_bInGasSpot)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("Stuck in water/gas - set AI morale to MORALE_HOPELESS"));
			pSoldier->aiData.bAIMorale = MORALE_HOPELESS;
		}		
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[drink if low on breath]") );
	if ( pSoldier->CheckInitialAP() &&
		!m_bInWater &&
		pSoldier->bBreath < OKBREATH &&
		m_fSafeSpot &&
		pSoldier->IsMercBodyType() &&
		Chance(30 - 10 * pSoldier->aiData.bUnderFire) &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_USED_CANTEEN) &&
		IsActionAffordable(pSoldier, AI_ACTION_DRINK_CANTEEN) &&
		FindCanteen(pSoldier) != NO_SLOT )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("drink from canteen") );
		pSoldier->aiData.bAction = AI_ACTION_DRINK_CANTEEN;
		return TRUE;
	}

	// IF REALLY TIRED (ON THE VERGE OF COLLAPSING), TRY TO RUN AWAY
	////////////////////////////////////////////////////////////////////////////

	// if we're desperately short on breath
	if (pSoldier->bBreath < OKBREATH)
	{
		DebugAI(AI_MSG_TOPIC, pSoldier, String("[Too tired]"));

		// if soldier has enough APs left to move at least 1 square's worth
		if (m_ubCanMove)
		{
			// look for best place to RUN AWAY to (farthest from the closest threat)
			pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents(pSoldier);

			if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("found run away spot %d", pSoldier->aiData.usActionData));
				pSoldier->aiData.bAction = AI_ACTION_RUN_AWAY;
				return TRUE;
			}
		}

		// if not already crouched, try to crouch down first
		if (!PTR_CROUCHED &&
			IsValidStance(pSoldier, ANIM_CROUCH) &&
			gAnimControl[pSoldier->usAnimState].ubEndHeight > ANIM_CROUCH)
		{
			if (GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints)
			{
				pSoldier->aiData.usActionData = ANIM_CROUCH;
				DebugAI(AI_MSG_TOPIC, pSoldier, String("crouch first"));
				pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
				return TRUE;
			}
		}

		// REALLY tired, can't get away, force soldier's morale to hopeless state
		DebugAI(AI_MSG_INFO, pSoldier, String("Really tired, can't get away - set AI morale to MORALE_HOPELESS"));
		pSoldier->aiData.bAIMorale = MORALE_HOPELESS;
	}

	////////////////////////////////////////////////////////////////////////
	// USE DRUGS
	////////////////////////////////////////////////////////////////////////
	return FALSE;
}

BOOLEAN LegacyDecideBlack::TryDrugsCovertAndSurrender()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[use drugs]"));

	if (pSoldier->CheckInitialAP() &&
		!m_bInWater &&
		m_fSafeSpot &&
		pSoldier->IsMercBodyType() &&
		SoldierAI(pSoldier) &&
		!pSoldier->IsFlanking() &&
		IsActionAffordable(pSoldier, AI_ACTION_USE_DRUG))
	{
		// alcohol to reduce shock level
		if (pSoldier->aiData.bShock > 0 &&
			(!MercUnderTheInfluence(pSoldier) || MercUnderTheInfluence(pSoldier, DRUG_TYPE_ALCOHOL)) &&
			Chance(100 / (1 + GetDrunkLevel(pSoldier))) &&
			Chance(pSoldier->ShockLevelPercent() * pSoldier->ShockLevelPercent() / 400) &&
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			FindDrug(pSoldier, DRUG_ALCOHOL) != NO_SLOT)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("under suppression, use alcohol"));
			pSoldier->aiData.usActionData = DRUG_ALCOHOL;
			pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
			return TRUE;
		}

		// combat drugs to prepare rush attack
		if (pSoldier->RushAttackPrepare() &&
			(!MercUnderTheInfluence(pSoldier) || MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE)))
		{
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			if (!MercUnderTheInfluence(pSoldier, DRUG_TYPE_RESISTANCE) && FindDrug(pSoldier, DRUG_DAMAGERESISTANCE) != NO_SLOT)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("prepare rush attack, use damage resistance drug"));
				pSoldier->aiData.usActionData = DRUG_DAMAGERESISTANCE;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
			if (!MercUnderTheInfluence(pSoldier, DRUG_TYPE_AGILITY) && FindDrug(pSoldier, DRUG_AGILITY) != NO_SLOT)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("prepare rush attack, use agility drug"));
				pSoldier->aiData.usActionData = DRUG_AGILITY;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
			if (!MercUnderTheInfluence(pSoldier, DRUG_TYPE_REGENERATION) && pSoldier->stats.bLife < pSoldier->stats.bLifeMax && FindDrug(pSoldier, DRUG_REGENERATION) != NO_SLOT)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("prepare rush attack, use regeneration drug"));
				pSoldier->aiData.usActionData = DRUG_REGENERATION;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
		}

		// regeneration if seriously wounded
		if (pSoldier->stats.bLife < pSoldier->stats.bLifeMax / 2 &&
			pSoldier->bRegenBoostersUsedToday < 3 &&
			!MercUnderTheInfluence(pSoldier, DRUG_TYPE_REGENERATION) &&
			Chance(100 - 100 * (pSoldier->stats.bLife * pSoldier->stats.bLife) / (pSoldier->stats.bLifeMax * pSoldier->stats.bLifeMax)))
		{
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			if (FindDrug(pSoldier, DRUG_REGENERATION) != NO_SLOT)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("prepare rush attack, use regeneration drug"));
				pSoldier->aiData.usActionData = DRUG_REGENERATION;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
		}
		
		// sniper/marksman can use wisdom
		if ((AIRoleSniper(pSoldier) || AIRoleMarksman(pSoldier)) &&			
			!pSoldier->aiData.bLastAttackHit &&
			!pSoldier->bBlindedCounter &&
			GuySawEnemy(pSoldier, SEEN_LAST_TURN) &&
			!MercUnderTheInfluence(pSoldier, DRUG_TYPE_WISDOM) &&
			Chance(10))
		{
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			if (FindDrug(pSoldier, DRUG_WISDOM) != NO_SLOT)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("sniper/marksman, use wisdom drug"));
				pSoldier->aiData.usActionData = DRUG_WISDOM;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
		}

		// adrenaline when need to get closer to enemy
		if (!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
			pSoldier->aiData.bAIMorale == MORALE_FEARLESS &&
			!pSoldier->aiData.bLastAttackHit &&
			!AISpecialRole(pSoldier) &&
			GuySawEnemy(pSoldier, SEEN_LAST_TURN) &&
			!TileIsOutOfBounds(m_sClosestSeekSpot) &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestSeekSpot) < TACTICAL_RANGE * 2 &&
			Chance(10 * CountSeenEnemiesLastTurn(pSoldier) + 10 * pSoldier->aiData.bUnderFire + pSoldier->ShockLevelPercent() / 2) &&
			(!AICheckHasGun(pSoldier) || AICheckShortWeaponRange(pSoldier) || pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR))
		{
			BOOLEAN fClimbingNecessary;
			INT32 sClimbGridNo;
			INT32 sPathCost = EstimatePathCostToLocation(pSoldier, m_sClosestSeekSpot, m_bClosestSeekLevel, FALSE, &fClimbingNecessary, &sClimbGridNo);

			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			if (sPathCost != 0 && sPathCost < APBPConstants[AP_MAXIMUM] * 2 && FindDrug(pSoldier, DRUG_ADRENALINE) != NO_SLOT)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("need to get closer to enemy, use adrenaline drug"));
				pSoldier->aiData.usActionData = DRUG_ADRENALINE;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
		}
	}

	////////////////////////////////////////////////////////////////////////////
	// TURN TO CLOSEST SUSPICIOUS COVERT OPPONENT
	////////////////////////////////////////////////////////////////////////////
	DebugAI(AI_MSG_TOPIC, pSoldier, String("[turn to suspicious covert]"));

	if (pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->CheckInitialAP() &&
		SoldierAI(pSoldier) &&
		!m_bInWater &&
		!m_bInGas)
	{
		UINT8 ubPerson = GetClosestFlaggedSoldierID(pSoldier, VISION_RANGE, OUR_TEAM, SOLDIER_COVERT_SOLDIER | SOLDIER_COVERT_CIV, FALSE);

		// check that covert opponent is closer than any seen or possibly seen opponent
		if (ubPerson != NOBODY &&
			// sevenfm_AI: early-exit query
			!AIQuery::HasTeamSeeSoldier(pSoldier->bTeam, MercPtrs[ubPerson]) &&
			(MercPtrs[ubPerson]->SuspicionPercent() >= 100 || MercPtrs[ubPerson]->usSoldierFlagMask2 & SOLDIER_COVERT_ACTION) &&
			(TileIsOutOfBounds(m_sClosestSeenOpponent) || PythSpacesAway(pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo) < PythSpacesAway(pSoldier->sGridNo, m_sClosestSeenOpponent)) &&
			(TileIsOutOfBounds(m_sClosestPossiblySeenOpponent) || PythSpacesAway(pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo) < PythSpacesAway(pSoldier->sGridNo, m_sClosestPossiblySeenOpponent)) &&
			LOS_Soldier(pSoldier, MercPtrs[ubPerson], LOS_NORMAL, CALC_FROM_ALL_DIRS))
		{
			UINT8 ubOpponentDir = AIDirection(pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo);

			// and the opponent is close enough that he could possibly be seen
			if (pSoldier->ubDirection != ubOpponentDir &&
				pSoldier->InternalIsValidStance(ubOpponentDir, gAnimControl[pSoldier->usAnimState].ubEndHeight) &&
				pSoldier->bActionPoints >= GetAPsToLook(pSoldier))
			{
				// turn
				pSoldier->aiData.usActionData = ubOpponentDir;

				// possibly raise weapon
				if (pSoldier->aiData.bAlertStatus >= STATUS_RED &&
					!WeaponReady(pSoldier) &&
					Chance(MercPtrs[ubPerson]->SuspicionPercent() / 2) &&
					PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
					(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
					GetAPsToLook(pSoldier) + GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)) <= pSoldier->bActionPoints)
				{
					pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
					pSoldier->aiData.usNextActionData = 0;
					DebugAI(AI_MSG_INFO, pSoldier, String("raise weapon after turning"));
				}

				DebugAI(AI_MSG_INFO, pSoldier, String("turn to closest suspicious covert opponent"));
				pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
				return TRUE;
			}
		}
	}

	////////////////////////////////////////////////////////////////////////
	// WAIT IF BEING BANDAGED
	////////////////////////////////////////////////////////////////////////

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Being bandaged]"));
	if( AICheckIsBandaged( pSoldier ) &&
		!m_bInWater &&
		!m_bInGas &&
		!pSoldier->aiData.bUnderFire &&
		m_fSafeSpot )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("ubServiceCount %d, stop movement", pSoldier->ubServiceCount));
		m_fStopMovement = TRUE;
		//return AI_ACTION_NONE;
	}

	// offer surrender?
#ifdef JA2UB
#else
	if( pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->bVisible == TRUE &&
		!( gTacticalStatus.fEnemyFlags & ENEMY_OFFERED_SURRENDER ) &&
		pSoldier->stats.bLife >= pSoldier->stats.bLifeMax / 2 &&
		!pSoldier->aiData.bUnderFire )
	{
		if( gTacticalStatus.Team[ MILITIA_TEAM ].bMenInSector == 0 &&
			gTacticalStatus.Team[ CREATURE_TEAM ].bMenInSector == 0 &&
			NumPCsInSector() < 4 && 
			gTacticalStatus.Team[ ENEMY_TEAM ].bMenInSector >= NumPCsInSector() * 3 )
		{
			//if( GetWorldDay() > STARTDAY_ALLOW_PLAYER_CAPTURE_FOR_RESCUE && !( gStrategicStatus.uiFlags & STRATEGIC_PLAYER_CAPTURED_FOR_RESCUE ) )
			{
				if( gubQuest[ QUEST_HELD_IN_ALMA ] == QUESTNOTSTARTED || ( gubQuest[ QUEST_HELD_IN_ALMA ] == QUESTDONE && gubQuest[ QUEST_INTERROGATION ] == QUESTNOTSTARTED ) )
				{
					gTacticalStatus.fEnemyFlags |= ENEMY_OFFERED_SURRENDER;
					pSoldier->aiData.bAction = AI_ACTION_OFFER_SURRENDER;
					return TRUE;
				}
			}
		}
	}
#endif

	return FALSE;
}

BOOLEAN LegacyDecideBlack::CheckCanAttackAndPreUtility()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT8 bActionReturned;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Can attack]"));

	// NPCs in water/tear gas without masks are not permitted to shoot/stab/throw
	// sevenfm: removed AP limit, check only gas spot (can attack if standing near gas)
	//if ((pSoldier->bActionPoints < 2) || bInDeepWater || bInGas)
	if (m_bInDeepWater || m_bInGasSpot)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("AP < 2 or NPCs in water/tear gas without masks are not permitted to shoot/stab/throw"));
		m_bCanAttack = FALSE;
	}
	else
	{
		do
		{
			m_bCanAttack = CanNPCAttack(pSoldier);
			DebugAI( AI_MSG_INFO, pSoldier, String("CanNPCAttack = %d", m_bCanAttack));

			if (m_bCanAttack != TRUE)
			{
				if (m_bCanAttack == NOSHOOT_NOAMMO && m_ubCanMove && !pSoldier->aiData.bNeutral)
				{
					int handPOS;
					//CHRISL: We need to know which weapon has no ammo in case the soldier is holding a weapon in SECONDHANDPOS
					if(pSoldier->inv[SECONDHANDPOS].exists() == true && pSoldier->inv[SECONDHANDPOS][0]->data.gun.ubGunShotsLeft == 0)
						handPOS = SECONDHANDPOS;
					else
						handPOS = HANDPOS;

					// try to find more ammo
					bActionReturned = SearchForItems( pSoldier, SEARCH_AMMO, pSoldier->inv[handPOS].usItem );

					if (bActionReturned == AI_ACTION_NONE)
					{
						// the current weapon appears is useless right now!
						// (since we got a return code of noammo, we know the hand usItem
						// is our gun)
						pSoldier->inv[handPOS].fFlags |= OBJECT_AI_UNUSABLE;

						//ScreenMsg(FONT_MCOLOR_LTRED, MSG_INTERFACE, L"[%d] item %d OBJECT_AI_UNUSABLE", pSoldier->ubID, pSoldier->inv[handPOS].usItem);
						DebugAI( AI_MSG_INFO, pSoldier, String("*** NOSHOOT_NOAMMO: item %d OBJECT_AI_UNUSABLE ***", pSoldier->inv[handPOS].usItem));

						// move the gun into another pocket...
						if (!AutoPlaceObject( pSoldier, &(pSoldier->inv[handPOS]), FALSE, SECONDHANDPOS ) )
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("failed to auto place item, drop to the ground"));
							// If there's no room in his pockets for the useless gun, just throw it away
							pSoldier->aiData.usActionData = handPOS;
							pSoldier->aiData.bAction = AI_ACTION_DROP_ITEM;
							return TRUE;
						}
					}
					else
					{
						pSoldier->aiData.bAction = bActionReturned;
						return TRUE;
					}
				}
				// sevenfm: allow enemy team to attack with hands
				else if( pSoldier->bTeam == ENEMY_TEAM && m_ubCanMove )
					//else if( !pSoldier->aiData.bNeutral && ubCanMove )
				{
					pSoldier->aiData.bAIMorale = MORALE_FEARLESS;
					m_bCanAttack = TRUE;
					m_fTryPunching = TRUE;
				}
				else
				{
					m_bCanAttack = FALSE;
				}
			}
		} while( m_bCanAttack != TRUE && m_bCanAttack != FALSE );

		if (!m_bCanAttack)
		{
			if (pSoldier->aiData.bAIMorale > MORALE_WORRIED)
			{
				pSoldier->aiData.bAIMorale = MORALE_WORRIED;
			}

			// can always attack with HTH as a last resort
			m_bCanAttack = TRUE;
			m_fTryPunching = TRUE;
		}
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Use TNT to blow up enemies nearby]"));
	INT8 bTNTSlot = FindTNT(pSoldier);
	if (bTNTSlot != NO_SLOT &&
		SoldierAI(pSoldier) &&		
		(pSoldier->CheckInitialAP() || gfTurnBasedAI) &&
		IsActionAffordable(pSoldier, AI_ACTION_PLANT_BOMB) &&
		!pSoldier->aiData.bUnderFire &&
		//pSoldier->pathing.bLevel == 0 &&
		//pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->RushAttackActive()) &&
		//!TileIsOutOfBounds(sClosestOpponent) &&
		!TileIsOutOfBounds(m_sClosestSeenOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestSeenOpponent) > TACTICAL_RANGE / 2 &&
		// sevenfm_AI: early-exit queries
		AIQuery::HasKnownEnemies(pSoldier, pSoldier->sGridNo, 2) &&
		(Chance(SoldierDifficultyLevel(pSoldier) * 10) || InARoom(pSoldier->sGridNo, NULL) && AIQuery::HasKnownEnemies(pSoldier, pSoldier->sGridNo, 2, pSoldier->pathing.bLevel ? 0 : 1)))
		//(Chance(SoldierDifficultyLevel(pSoldier) * 20) || InARoom(pSoldier->sGridNo, NULL)))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("found TNT in slot %d, plant bomb", bTNTSlot));

		RearrangePocket(pSoldier, HANDPOS, bTNTSlot, FOREVER);
		pSoldier->aiData.usActionData = 0;
		pSoldier->aiData.bAction = AI_ACTION_PLANT_BOMB;
		return TRUE;
	}

	if (SoldierAI(pSoldier) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		!pSoldier->bBlindedCounter &&
		(pSoldier->CheckInitialAP() || gfTurnBasedAI) &&
		!pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->RushAttackActive()) &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		(Chance(SoldierDifficultyLevel(pSoldier) * 10) ||
		InARoom(m_sClosestOpponent) &&
		// sevenfm_AI: early-exit query
		!AIQuery::HasFriendsInRoom(pSoldier, RoomNo(m_sClosestOpponent)) &&
		!SameRoom(m_sClosestOpponent, pSoldier->sGridNo) &&
		(CountCorpsesInRoom(pSoldier, RoomNo(m_sClosestOpponent), 0) > 0 || TeamHighPercentKilled(pSoldier->bTeam) || EstimatePathCostToLocation(pSoldier, m_sClosestOpponent, pSoldier->pathing.bLevel, FALSE, NULL, NULL) == 0)))
	{
		if (DecideBlowUpObstacle(pSoldier, m_sClosestOpponent))
			return TRUE;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[use wire cutters to cut fence]"));
	INT8 bWirecutterSlot = FindWirecutters(pSoldier);
	if (SoldierAI(pSoldier) &&
		(pSoldier->CheckInitialAP() || gfTurnBasedAI) &&
		!pSoldier->aiData.bUnderFire &&
		bWirecutterSlot != NO_SLOT &&
		pSoldier->pathing.bLevel == 0 &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->RushAttackActive()) && 
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		//PythSpacesAway(pSoldier->sGridNo, sClosestOpponent) > TACTICAL_RANGE / 2 &&
		Chance(SoldierDifficultyLevel(pSoldier) * 20) &&
		pSoldier->bActionPoints >= GetAPsToCutFence(pSoldier) + GetAPsToLook(pSoldier) &&
		FindFenceAroundSpot(pSoldier->sGridNo))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("found wire cutter, check if we can find fence to cut"));

		UINT8 ubDesiredDir = AIDirection(pSoldier->sGridNo, m_sClosestOpponent);
		UINT8 ubCheckDir;
		INT32 sNewSpot;
		INT32 sNextSpot;
		INT32 sPathCost, sNewPathCost;
		INT32 sOriginalGridNo;

		for (ubCheckDir = 0; ubCheckDir < NUM_WORLD_DIRECTIONS; ubCheckDir++)
		{
			// cannot cut fence diagonally, check desired dir
			if (ubCheckDir % 2 != 0 ||
				ubCheckDir != ubDesiredDir &&
				ubCheckDir != gOneCDirection[ubDesiredDir] &&
				ubCheckDir != gOneCCDirection[ubDesiredDir])
			{
				continue;
			}

			sNewSpot = NewGridNo(pSoldier->sGridNo, DirectionInc(ubCheckDir));
			sNextSpot = NewGridNo(sNewSpot, DirectionInc(ubCheckDir));

			if (sNewSpot != pSoldier->sGridNo &&
				sNextSpot != sNewSpot &&
				!Water(sNewSpot, pSoldier->pathing.bLevel) &&
				!Water(sNextSpot, pSoldier->pathing.bLevel) &&
				(IsCuttableWireFenceAtGridNo(sNewSpot) && !IsCutWireFenceAtGridNo(sNewSpot) || FindConcertina(sNewSpot)) &&
				IsLocationSittable(sNextSpot, pSoldier->pathing.bLevel))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("found cuttable fence or concertina at %d", sNewSpot));

				// check if cutting the fence improves situation
				sPathCost = EstimatePlotPath(pSoldier, m_sClosestOpponent, FALSE, FALSE, FALSE, RUNNING, pSoldier->bStealthMode, FALSE, 0);
				sOriginalGridNo = pSoldier->sGridNo;
				pSoldier->sGridNo = sNewSpot;
				sNewPathCost = EstimatePlotPath(pSoldier, m_sClosestOpponent, FALSE, FALSE, FALSE, RUNNING, pSoldier->bStealthMode, FALSE, 0);
				pSoldier->sGridNo = sOriginalGridNo;

				if (sNewPathCost > 0 && (sPathCost == 0 || sPathCost > sNewPathCost && sPathCost - sNewPathCost > APBPConstants[AP_MAXIMUM]))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("cutting fence or concertina improves path cost, use wire cutter"));
					if (pSoldier->ubDirection == ubCheckDir)
					{
						RearrangePocket(pSoldier, HANDPOS, bWirecutterSlot, FOREVER);
						pSoldier->aiData.usActionData = sNewSpot;
						pSoldier->aiData.bAction = AI_ACTION_HANDLE_ITEM;
						return TRUE;
					}
					else if (pSoldier->InternalIsValidStance(ubCheckDir, gAnimControl[pSoldier->usAnimState].ubEndHeight))
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("turn before cutting fence or concertina"));
						RearrangePocket(pSoldier, HANDPOS, bWirecutterSlot, FOREVER);
						pSoldier->aiData.usActionData = ubCheckDir;
						pSoldier->aiData.bNextAction = AI_ACTION_HANDLE_ITEM;
						pSoldier->aiData.usNextActionData = sNewSpot;
						pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
						return TRUE;
					}
				}
			}
		}
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[self smoke when under fire]"));
	if( SoldierAI(pSoldier) &&
		gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->aiData.bUnderFire &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		!InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, TRUE) &&
		RangeChangeDesire(pSoldier) <= 2 &&
		(!NightLight() || InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel)) &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > DAY_VISION_RANGE / 4 &&
		(!m_fProneSightCover && !m_fAnyCover && !SightCoverNearSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE) || pSoldier->TakenLargeHit()) &&
		(	pSoldier->TakenLargeHit() || 
			pSoldier->TakenHit() && pSoldier->stats.bLife < pSoldier->stats.bLifeMax / 2 ||
			pSoldier->ShockLevelPercent() > 20 + Random(80))
		)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("check if soldier can cover himself with smoke"));

		CheckTossSelfSmoke(pSoldier, &m_BestThrow);

		if (m_BestThrow.ubPossible)
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("prepare throw at spot %d level %d aimtime %d", m_BestThrow.sTarget, m_BestThrow.bTargetLevel, m_BestThrow.ubAimTime));

			if (pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE)
			{
				// start retreating for several turns
				pSoldier->RetreatStart(RETREAT_DURATION);
			}
			
			// if necessary, swap the usItem from holster into the hand position
			if (m_BestThrow.bWeaponIn != HANDPOS)
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket"));
				RearrangePocket(pSoldier,HANDPOS,m_BestThrow.bWeaponIn,FOREVER);
			}			

			// stand up before throwing if needed
			if (gAnimControl[pSoldier->usAnimState].ubEndHeight < m_BestThrow.ubStance &&
				pSoldier->InternalIsValidStance(AIDirection(pSoldier->sGridNo, m_BestThrow.sTarget), m_BestThrow.ubStance))
			{
				pSoldier->aiData.usActionData = m_BestThrow.ubStance;
				pSoldier->aiData.bNextAction = AI_ACTION_TOSS_PROJECTILE;
				pSoldier->aiData.usNextActionData = m_BestThrow.sTarget;
				pSoldier->aiData.bNextTargetLevel = m_BestThrow.bTargetLevel;
				pSoldier->aiData.bAimTime = m_BestThrow.ubAimTime;
				pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
				return TRUE;
			}
			else
			{
				pSoldier->aiData.usActionData = m_BestThrow.sTarget;
				pSoldier->bTargetLevel = m_BestThrow.bTargetLevel;
				pSoldier->aiData.bAimTime = m_BestThrow.ubAimTime;
			}

			pSoldier->aiData.bAction = AI_ACTION_TOSS_PROJECTILE;
			return TRUE;
		}
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[possibly start retreating]"));
	if (gfTurnBasedAI &&
		pSoldier->IsMercBodyType() &&
		SoldierAI(pSoldier) &&
		pSoldier->CheckInitialAP() &&
		pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE &&
		pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
		(m_fDangerousSpot || pSoldier->TakenHit() || pSoldier->bBlindedCounter) &&
		//(!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE) && !SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE) || pSoldier->TakenHit()) &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] == 0 &&
		!AICheckSuccessfulAttack(pSoldier, FALSE) &&
		Chance(1 + (pSoldier->ShockLevelPercent() + pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] + 5 * CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE / 2) + 5 * CountCorpses(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 4, FALSE)) * 100 * 10 * 5 /
		(10 * (100 + pSoldier->aiData.bMorale) * (10 + pSoldier->stats.bExpLevel) * (5 + RangeChangeDesire(pSoldier))))
		)
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("start retreating"));
		pSoldier->RetreatStart(RETREAT_DURATION);
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[possibly start retreating when in shock or wounded]"));
	if (gfTurnBasedAI &&
		pSoldier->IsMercBodyType() &&
		SoldierAI(pSoldier) &&
		pSoldier->CheckInitialAP() &&
		pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE &&
		pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
		!m_fAnyCover &&
		(pSoldier->aiData.bWoundShock > 0 || pSoldier->InShock()) &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] == 0 &&
		!AICheckSuccessfulAttack(pSoldier, FALSE) &&
		(Chance(pSoldier->aiData.bWoundShock) || Chance(pSoldier->aiData.bShock / 10)) &&
		!Chance(SoldierDifficultyLevel(pSoldier) * 10))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("start retreating when in shock or wounded"));
		pSoldier->RetreatStart(RETREAT_DURATION);
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[possibly start retreating when bleeding]"));
	if (gfTurnBasedAI &&
		pSoldier->IsMercBodyType() &&
		SoldierAI(pSoldier) &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE &&
		//pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
		!m_fSafeSpot &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] == 0 &&
		!AICheckSuccessfulAttack(pSoldier, FALSE) &&
		(!AICheckSuccessfulAttack(pSoldier, TRUE) || pSoldier->stats.bLife < pSoldier->stats.bLifeMax / 2) &&
		pSoldier->bBleeding > MIN_BLEEDING_THRESHOLD &&
		pSoldier->iHealableInjury >= MIN_HEALABLE_INJURY &&
		Chance(pSoldier->bBleeding) &&
		(pSoldier->CanFirstAidAI() || GetClosestMedicSoldierID(pSoldier, TACTICAL_RANGE, pSoldier->bTeam) != NOBODY))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("start retreating when bleeding"));
		pSoldier->RetreatStart(RETREAT_DURATION);
	}

	CheckStopRetreating();

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Pick up weapon]"));
	// if we don't have a gun, look around for a weapon!
	INT8 bGunSlot = FindAIUsableObjClass( pSoldier, IC_GUN );
	DebugAI( AI_MSG_INFO, pSoldier, String("found gun slot %d", bGunSlot));

	if( (pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM ) &&
		m_ubCanMove && 
		!pSoldier->aiData.bNeutral &&
		gTacticalStatus.bBoxingState == NOT_BOXING &&
		!InWaterOrGas(pSoldier, pSoldier->sGridNo) &&
		(bGunSlot == NO_SLOT || (pSoldier->inv[bGunSlot][0]->data.gun.ubGunShotsLeft == 0 && FindAmmoToReload( pSoldier, bGunSlot, NO_SLOT ) == NO_SLOT)))
	{
		UINT16 usItem = (bGunSlot == NO_SLOT ? pSoldier->inv[HANDPOS].usItem : pSoldier->inv[bGunSlot].usItem);
		// look around for a gun...
		bActionReturned = SearchForItems(pSoldier, SEARCH_WEAPONS, usItem);
		if (bActionReturned != AI_ACTION_NONE )
		{
			pSoldier->aiData.bAction = bActionReturned;
			return TRUE;
		}
	}


	if ( TryTraitSkills() )
		return TRUE;

	return FALSE;
}

BOOLEAN LegacyDecideBlack::EvaluateBlackShot()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

		//////////////////////////////////////////////////////////////////////////
		// FIRE A GUN AT AN OPPONENT
		//////////////////////////////////////////////////////////////////////////
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Shooting]"));

		CheckIfShotPossible(pSoldier, &m_BestShot);
		DebugAI(AI_MSG_INFO, pSoldier, String("CalcBestShot: possible %d opponent %d CTH %d AP cost %d target gridno %d", m_BestShot.ubPossible, m_BestShot.ubOpponent, m_BestShot.ubChanceToReallyHit, m_BestShot.ubAPCost, m_BestShot.sTarget));

		if (m_BestShot.ubFriendlyFireChance)//dnl ch61 180813
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("Friendly fire chance %d", m_BestShot.ubFriendlyFireChance));

			// determine chance to shoot
			INT32 iChanceToShoot;

			iChanceToShoot = 100 - m_BestShot.ubFriendlyFireChance;
			//iChanceToShoot = iChanceToShoot * iChanceToShoot / 100;

			DebugAI(AI_MSG_INFO, pSoldier, String("Friendly fire chance %d, chance to shoot %d", m_BestShot.ubFriendlyFireChance, iChanceToShoot));

			if (Chance(100 - iChanceToShoot))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("Skip shooting!"));
				m_BestShot.ubPossible = FALSE;
			}
		}

		if (m_BestShot.ubPossible)
		{
			// avoid shooting at dying opponents if there is reachable alive opponent
			if ((Menptr[m_BestShot.ubOpponent].stats.bLife < OKLIFE) &&
				!Menptr[m_BestShot.ubOpponent].bService &&
				!TileIsOutOfBounds(m_sClosestOpponent) &&
				(pSoldier->aiData.bAttitude != AGGRESSIVE && !MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO) || Chance(100 - m_BestShot.ubChanceToReallyHit)) &&
				!TileIsOutOfBounds(m_sClosestSeekSpot) &&
				m_ubThreatID != NOBODY &&
				MercPtrs[m_ubThreatID] &&
				MercPtrs[m_ubThreatID]->stats.bLife >= OKLIFE)
			{
				// don't bother checking GRENADES/KNIVES, he can't have conscious targets
				// then make decision as if at alert status RED, but make sure
				// we don't try to SEEK OPPONENT the unconscious guy!
				DebugAI(AI_MSG_INFO, pSoldier, String("Skip shooting at dying opponent, call DecideActionRed()"));
				pSoldier->aiData.bAction = DecideActionRed(pSoldier);
				return TRUE;
			}

			// now we KNOW FOR SURE that we will do something (shoot, at least)
			DebugAI(AI_MSG_INFO, pSoldier, String("Shot is possible"));
			NPCDoesAct(pSoldier);
		}

	return FALSE;
}

void LegacyDecideBlack::EvaluateBlackThrow()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;
	INT32 sCheckGridNo;

		//////////////////////////////////////////////////////////////////////////
		// THROW A TOSSABLE ITEM AT OPPONENT(S)
		// 	- HTH: THIS NOW INCLUDES FIRING THE GRENADE LAUNCHAR AND MORTAR!
		//////////////////////////////////////////////////////////////////////////

		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Throw]"));

		// this looks for throwables, and sets BestThrow.ubPossible if it can be done
		CheckIfTossPossible(pSoldier,&m_BestThrow);

		if (m_BestThrow.ubPossible)
		{
			DebugMsg (TOPIC_JA2,DBG_LEVEL_3,"good throw possible");
			if (Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].mortar)
			{
				ubOpponentDir = AIDirection(pSoldier->sGridNo, m_BestThrow.sTarget);

				// Get new gridno!
				sCheckGridNo = NewGridNo( pSoldier->sGridNo, (UINT16)DirectionInc( ubOpponentDir ) );

				if (!OKFallDirection(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel, ubOpponentDir, pSoldier->usAnimState))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("no room to deploy mortar, check if we can move behind"));

					// try behind us, see if there's room to move back and we have enough AP to move and fire
					sCheckGridNo = NewGridNo(pSoldier->sGridNo, DirectionInc(gOppositeDirection[ubOpponentDir]));
					BOOLEAN bReverse = FALSE;
					if (pSoldier->ubDirection == ubOpponentDir || pSoldier->ubDirection == gOneCDirection[ubOpponentDir] || pSoldier->ubDirection == gOneCCDirection[ubOpponentDir])
						bReverse = TRUE;
					INT32 iPathCost = EstimatePlotPath(pSoldier, sCheckGridNo, FALSE, FALSE, FALSE, DetermineMovementMode(pSoldier, AI_ACTION_GET_CLOSER), pSoldier->bStealthMode, bReverse, 0);
					if (!OKFallDirection(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel, gOppositeDirection[ubOpponentDir], pSoldier->usAnimState) ||
						iPathCost == 0 ||
						pSoldier->bActionPoints < m_BestThrow.ubAPCost + GetAPsToLook(pSoldier) + GetAPsCrouch(pSoldier, FALSE) + iPathCost)
					{
						m_BestThrow.ubPossible = FALSE;
					}
				}
			}

			if ( m_BestThrow.ubPossible )
			{
				// now we KNOW FOR SURE that we will do something (throw, at least)
				NPCDoesAct(pSoldier);
			}
		}
}

void LegacyDecideBlack::EvaluateBlackMeleeAndStab()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT8 bWeaponIn;
	INT16 ubMinAPCost;

		//////////////////////////////////////////////////////////////////////////
		// GO STAB AN OPPONENT WITH A KNIFE
		//////////////////////////////////////////////////////////////////////////

		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Stabbing]"));

		// if soldier has a knife in his hand
		bWeaponIn = FindAIUsableObjClass( pSoldier, (IC_BLADE | IC_THROWING_KNIFE) );

		// if the soldier does have a usable knife somewhere
		if (bWeaponIn != NO_SLOT)
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("try to stab, found weapon in slot %d item %d", bWeaponIn, pSoldier->inv[bWeaponIn].usItem ));
			m_BestStab.bWeaponIn = bWeaponIn;
			// if it's in his holster, swap it into his hand temporarily
			if (bWeaponIn != HANDPOS)
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket before stab check"));
				RearrangePocket(pSoldier,HANDPOS,bWeaponIn,TEMPORARILY);
			}

			// get the minimum cost to attack with this knife
			ubMinAPCost = MinAPsToAttack(pSoldier,pSoldier->sLastTarget,DONTADDTURNCOST,0,0);
			DebugAI( AI_MSG_INFO, pSoldier, String("min Ap to stab %d", ubMinAPCost));

			// if we can afford the minimum AP cost to stab with/throw this knife weapon
			if (pSoldier->bActionPoints >= ubMinAPCost)
			{
				// NB throwing knife in hand now
				if ( Item[ pSoldier->inv[HANDPOS].usItem ].usItemClass & IC_THROWING_KNIFE )
				{
					// throwing knife code works like shooting
					DebugAI( AI_MSG_INFO, pSoldier, String("check throwing"));

					// look around for a worthy target (which sets BestStab.ubPossible)
					CalcBestShot(pSoldier,&m_BestStab);

					if (m_BestStab.ubPossible)
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("throwing is possible"));

						// if the selected opponent is not a threat (unconscious & !serviced)
						// (usually, this means all the guys we see are unconscious, but, on
						//  rare occasions, we may not be able to shoot a healthy guy, too)
						if ((Menptr[m_BestStab.ubOpponent].stats.bLife < OKLIFE) &&
							!Menptr[m_BestStab.ubOpponent].bService)
						{
							// don't throw a knife at him.
							m_BestStab.ubPossible = FALSE;
							DebugAI( AI_MSG_INFO, pSoldier, String("opponent is not a threat, skip throwing"));
						}

						// now we KNOW FOR SURE that we will do something (shoot, at least)
						NPCDoesAct(pSoldier);
						DebugAI( AI_MSG_INFO, pSoldier, String("NPC decided to throw"));
					}
				}
				else
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("check stabbing"));

					//sprintf((CHAR *)tempstr,"%s - ubMinAPCost = %d",pSoldier->name,ubMinAPCost);
					//PopMessage(tempstr);
					// then look around for a worthy target (which sets BestStab.ubPossible)
					CalcBestStab(pSoldier,&m_BestStab, TRUE);

					if (m_BestStab.ubPossible)
					{
						INT32 sAttackDist = PythSpacesAway(pSoldier->sGridNo, m_BestStab.sTarget);
						INT32 sMaxStabAttackDist = DAY_VISION_RANGE / 8;
						// sevenfm: limit HTH attacks when target is not very close
						if( sAttackDist > sMaxStabAttackDist )
						{
							//BestStab.iAttackValue /= 2;
							m_BestStab.iAttackValue = m_BestStab.iAttackValue * sMaxStabAttackDist / sAttackDist;
						}

						if (!HAS_SKILL_TRAIT(pSoldier, MELEE_NT))
						{
							m_BestStab.iAttackValue /= 4;
						}

						// now we KNOW FOR SURE that we will do something (stab, at least)
						NPCDoesAct(pSoldier);
						DebugAI( AI_MSG_INFO, pSoldier, String("NPC decided to stab"));
					}
				}

			}

			// if it was in his holster, swap it back into his holster for now
			if (bWeaponIn != HANDPOS)
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket after stab check"));
				RearrangePocket(pSoldier,HANDPOS,bWeaponIn,TEMPORARILY);
			}
		}
		/////////////////////////////////////////////////////////////////////////////////////////////////////
		// SANDRO - even if we don't have any blade, calculate how much damage we could do unarmed
		else
		{
			bWeaponIn = FindAIUsableObjClass( pSoldier, IC_PUNCH );
			if (bWeaponIn == NO_SLOT) // if no punch-type weapon found, just calculate it with empty hands
			{
				bWeaponIn = FindEmptySlotWithin( pSoldier, HANDPOS, NUM_INV_SLOTS );
				DebugAI( AI_MSG_INFO, pSoldier, String("No weapon for punch attack"));
			}
			if (bWeaponIn != NO_SLOT)
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("Found slot with punch weapon %d item %d", bWeaponIn, pSoldier->inv[bWeaponIn].usItem));

				m_BestStab.bWeaponIn = bWeaponIn;
				// if it's in his holster, swap it into his hand temporarily
				if (bWeaponIn != HANDPOS)
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket before punch check"));
					RearrangePocket(pSoldier,HANDPOS,bWeaponIn,TEMPORARILY);
				}

				// get the minimum cost to attack with punch
				ubMinAPCost = MinAPsToAttack(pSoldier,pSoldier->sLastTarget,DONTADDTURNCOST,0,0);
				DebugAI( AI_MSG_INFO, pSoldier, String("min AP to stab %d", ubMinAPCost));

				// if we can afford the minimum AP cost to punch
				if (pSoldier->bActionPoints >= ubMinAPCost)
				{
					// then look around for a worthy target (which sets BestStab.ubPossible)
					CalcBestStab(pSoldier,&m_BestStab, FALSE);					

					if (m_BestStab.ubPossible)
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("stab possible %d target %d opponent %d cth %d AP cost %d", m_BestStab.ubPossible, m_BestStab.sTarget, m_BestStab.ubOpponent, m_BestStab.ubChanceToReallyHit, m_BestStab.ubAPCost));

						INT32 sAttackDist = PythSpacesAway(pSoldier->sGridNo, m_BestStab.sTarget);
						INT32 sMaxStabAttackDist = DAY_VISION_RANGE / 8;
						// sevenfm: limit HTH attacks when target is not very close
						if( sAttackDist > sMaxStabAttackDist )
						{
							//BestStab.iAttackValue /= 2;
							m_BestStab.iAttackValue = m_BestStab.iAttackValue * sMaxStabAttackDist / sAttackDist;
						}

						// if we are not specialized, reduce the attack attractiveness generally
						if (!HAS_SKILL_TRAIT(pSoldier, MARTIAL_ARTS_NT))
						{
							m_BestStab.iAttackValue /= 4; 
						}
						else
						{
							// if too far and not having APs for at least 2 hits
							if ((CalcTotalAPsToAttack(pSoldier, m_BestStab.sTarget, ADDTURNCOST, 0) + ApsToPunch(pSoldier)) > pSoldier->bActionPoints)
							{
								m_BestStab.iAttackValue /= 2;
							}
						}

						// now we KNOW FOR SURE that we will do something (stab, at least)
						NPCDoesAct(pSoldier);
						DebugAI( AI_MSG_INFO, pSoldier, String("NPC decided to punch"));
					}
					else
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("punching not possible"));
					}

				}	
				// if it was in his holster, swap it back into his holster for now
				if (bWeaponIn != HANDPOS)
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket after punch check"));
					RearrangePocket(pSoldier,HANDPOS,bWeaponIn,TEMPORARILY);
				}		
			}
		}
}

void LegacyDecideBlack::ChooseBestBlackAttack()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT8 bWeaponIn;
	INT16 ubMinAPCost;

		//////////////////////////////////////////////////////////////////////////
		// CHOOSE THE BEST TYPE OF ATTACK OUT OF THOSE FOUND TO BE POSSIBLE
		//////////////////////////////////////////////////////////////////////////
		
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Choose best attack]"));

		m_BestAttack.iAttackValue = 0;

		// sevenfm: special code to attack zombies, disable shooting since we cannot kill lying zombie with bullets
		if (m_BestShot.ubPossible &&
			m_BestShot.ubOpponent != NOBODY &&
			MercPtrs[m_BestShot.ubOpponent] &&
			MercPtrs[m_BestShot.ubOpponent]->IsZombie() &&
			gAnimControl[MercPtrs[m_BestShot.ubOpponent]->usAnimState].ubEndHeight == ANIM_PRONE &&
			gGameExternalOptions.fZombieOnlyHeadshotsWork &&
			m_BestStab.ubPossible &&
			Item[pSoldier->inv[m_BestStab.bWeaponIn].usItem].usItemClass & IC_BLADE)
		{
			m_BestShot.ubPossible = FALSE;
		}

		if (m_BestShot.ubPossible)
		{
			m_BestAttack.iAttackValue = m_BestShot.iAttackValue;
			m_ubBestAttackAction = AI_ACTION_FIRE_GUN;
			DebugAI( AI_MSG_INFO, pSoldier, String("best action = fire gun, iAttackValue = %d", m_BestAttack.iAttackValue));	

			// sevenfm: disable HtH attacks against zombies
			if( m_BestStab.ubPossible && 
				m_BestStab.ubOpponent != NOBODY &&
				MercPtrs[m_BestStab.ubOpponent]->IsZombie() &&
				!(Item[pSoldier->inv[m_BestStab.bWeaponIn].usItem].usItemClass & IC_BLADE) &&
				!(Item[ pSoldier->inv[m_BestStab.bWeaponIn].usItem ].usItemClass & IC_THROWING_KNIFE))
			{
				m_BestStab.ubPossible = FALSE;
				DebugAI( AI_MSG_INFO, pSoldier, String("disable stab attack against zombie"));
			}

			// sevenfm: limit HTH/melee attacks if not specialist and the target is not very close
			if( m_BestStab.ubPossible && 
				!TileIsOutOfBounds(m_BestStab.sTarget) &&
				!pSoldier->RushAttackAdvance() &&
				SpacesAway(pSoldier->sGridNo, m_BestStab.sTarget) > 1 &&
				!(Item[ pSoldier->inv[m_BestStab.bWeaponIn].usItem ].usItemClass & IC_THROWING_KNIFE) &&
				!(HAS_SKILL_TRAIT(pSoldier, MARTIAL_ARTS_NT) || HAS_SKILL_TRAIT(pSoldier, MELEE_NT)))
			{
				m_BestStab.ubPossible = FALSE;
				DebugAI( AI_MSG_INFO, pSoldier, String("soldier is not specialist and target is not very close - disable stab attack"));
			}

			// reduce chance for throw when shot is possible
			if (m_BestThrow.ubPossible && !MercPtrs[m_BestThrow.ubOpponent]->IsTank())
			{
				m_BestThrow.iAttackValue /= 2;
				DebugAI(AI_MSG_INFO, pSoldier, String("reduce chance to throw when shot is possible"));
			}
		}

		if (m_BestStab.ubPossible && ((m_BestStab.iAttackValue > m_BestAttack.iAttackValue) || (m_ubBestAttackAction == AI_ACTION_NONE)))
		{
			m_BestAttack.iAttackValue = m_BestStab.iAttackValue;
			if ( Item[ pSoldier->inv[m_BestStab.bWeaponIn].usItem ].usItemClass & IC_THROWING_KNIFE )
			{
				m_ubBestAttackAction = AI_ACTION_THROW_KNIFE;
				DebugAI( AI_MSG_INFO, pSoldier, String("best action = throw knife, iAttackValue = %d", m_BestAttack.iAttackValue));
			}
			else if ( Item[ pSoldier->inv[m_BestStab.bWeaponIn].usItem ].usItemClass & IC_BLADE ) // SANDRO - check specifically for blade attack
			{
				m_ubBestAttackAction = AI_ACTION_KNIFE_MOVE;
				DebugAI( AI_MSG_INFO, pSoldier, String("best action = move to stab, iAttackValue = %d", m_BestAttack.iAttackValue));
			}
			////////////////////////////////////////////////////////////////////////////////////
			// SANDRO - added a chance to try to steal merc's gun from hands
			else
			{
				if (AIDetermineStealingWeaponAttempt( pSoldier, MercPtrs[m_BestStab.ubOpponent] ) == TRUE)
				{
					m_ubBestAttackAction = AI_ACTION_STEAL_MOVE;
					DebugAI( AI_MSG_INFO, pSoldier, String("best action = move to steal weapon, iAttackValue = %d", m_BestStab.iAttackValue));
				}
				else
				{
					m_ubBestAttackAction = AI_ACTION_KNIFE_MOVE;
					DebugAI( AI_MSG_INFO, pSoldier, String("best action = knife move, iAttackValue = %d", m_BestStab.iAttackValue));
				}
			}
			////////////////////////////////////////////////////////////////////////////////////
		}

		if (m_BestThrow.ubPossible && 
			((m_BestThrow.iAttackValue > m_BestAttack.iAttackValue) || (m_ubBestAttackAction == AI_ACTION_NONE)) && 
			// sevenfm: limit smoke grenade use
			(!(Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].usItemClass & IC_GRENADE && Explosive[Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].ubClassIndex].ubType == EXPLOSV_SMOKE) || m_ubBestAttackAction == AI_ACTION_NONE || Random(25) > (UINT8)m_BestAttack.ubChanceToReallyHit))
		{
			m_ubBestAttackAction = AI_ACTION_TOSS_PROJECTILE;
			DebugAI( AI_MSG_INFO, pSoldier, String("best action = throw something, iAttackValue = %d", m_BestThrow.iAttackValue));
		}

		if ( m_ubBestAttackAction == AI_ACTION_NONE && m_fTryPunching )
		{
			DebugAI( AI_MSG_TOPIC, pSoldier, String("[Try punching]"));

			// nothing (else) to attack with so let's try hand-to-hand
			bWeaponIn = FindObj( pSoldier, NOTHING, HANDPOS, NUM_INV_SLOTS );

			if (bWeaponIn != NO_SLOT)
			{
				m_BestStab.bWeaponIn = bWeaponIn;
				// if it's in his holster, swap it into his hand temporarily
				if (bWeaponIn != HANDPOS)
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("swap knife into hand"));
					RearrangePocket(pSoldier,HANDPOS,bWeaponIn,TEMPORARILY);
				}

				// get the minimum cost to attack by HTH
				ubMinAPCost = MinAPsToAttack(pSoldier,pSoldier->sLastTarget,DONTADDTURNCOST,0,0);

				// if we can afford the minimum AP cost to use HTH combat
				if (pSoldier->bActionPoints >= ubMinAPCost)
				{
					// then look around for a worthy target (which sets BestStab.ubPossible)
					CalcBestStab(pSoldier,&m_BestStab, FALSE);

					if (m_BestStab.ubPossible)
					{
						// now we KNOW FOR SURE that we will do something (stab, at least)
						NPCDoesAct(pSoldier);
						m_ubBestAttackAction = AI_ACTION_KNIFE_MOVE;
						DebugAI( AI_MSG_INFO, pSoldier, String("best action = move to stab, iAttackValue = %d", m_BestStab.iAttackValue));
					}
				}

				// if it was in his holster, swap it back into his holster for now
				if (bWeaponIn != HANDPOS)
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("put knife away"));
					RearrangePocket(pSoldier,HANDPOS,bWeaponIn,TEMPORARILY);
				}
			}
		}

		// copy the information on the best action selected into BestAttack struct
		DebugAI( AI_MSG_INFO, pSoldier, String("copy the information on the best action selected into BestAttack struct"));
		switch (m_ubBestAttackAction)
		{
		case AI_ACTION_FIRE_GUN:
			memcpy(&m_BestAttack,&m_BestShot,sizeof(m_BestAttack));
			DebugAI( AI_MSG_INFO, pSoldier, String("Best attack - shooting"));
			break;

		case AI_ACTION_TOSS_PROJECTILE:
			memcpy(&m_BestAttack,&m_BestThrow,sizeof(m_BestAttack));
			DebugAI( AI_MSG_INFO, pSoldier, String("Best attack - throwing grenade"));
			break;

		case AI_ACTION_THROW_KNIFE:
		case AI_ACTION_KNIFE_MOVE:
			DebugAI( AI_MSG_INFO, pSoldier, String("Best attack - stab"));
			memcpy(&m_BestAttack,&m_BestStab,sizeof(m_BestAttack));
			break;
		case AI_ACTION_STEAL_MOVE: // added by SANDRO
			DebugAI( AI_MSG_INFO, pSoldier, String("Best attack - steal weapon"));
			memcpy(&m_BestAttack,&m_BestStab,sizeof(m_BestAttack));
			break;

		default:
			// set to empty
			DebugAI( AI_MSG_INFO, pSoldier, String("Best attack - no good attack"));
			memset( &m_BestAttack, 0, sizeof( m_BestAttack ) );
			break;
		}
}

BOOLEAN LegacyDecideBlack::EvaluateBlackAttacks()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	m_BestShot.ubPossible  = FALSE;	// by default, assume Shooting isn't possible
	m_BestThrow.ubPossible = FALSE;	// by default, assume Throwing isn't possible
	m_BestStab.ubPossible  = FALSE;	// by default, assume Stabbing isn't possible

	m_BestAttack.ubChanceToReallyHit = 0;

	// if we are able attack
	if (m_bCanAttack)
	{
		pSoldier->bAimShotLocation = AIM_SHOT_RANDOM;
		pSoldier->bAimMeleeLocation = AIM_SHOT_RANDOM;

		if ( EvaluateBlackShot() )
			return TRUE;

		EvaluateBlackThrow();
		EvaluateBlackMeleeAndStab();
		ChooseBestBlackAttack();
	}

	return FALSE;
}

BOOLEAN LegacyDecideBlack::TryPostEvalTacticsAndGrenades()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	// avoid attacking empty vehicle if there is reachable regular opponent
	if (m_BestAttack.ubPossible &&
		MercPtrs[m_BestAttack.ubOpponent]->IsEmptyVehicle() &&
		!TileIsOutOfBounds(m_sClosestSeekSpot) &&
		m_ubThreatID != NOBODY &&
		MercPtrs[m_ubThreatID] &&
		!MercPtrs[m_ubThreatID]->IsEmptyVehicle())
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("Skip attacking empty vehicle, call DecideActionRed()"));
		pSoldier->aiData.bAction = DecideActionRed(pSoldier);
		return TRUE;
	}


	m_usAttackRange = m_BestAttack.bWeaponIn == NO_SLOT ? 0 : GetModifiedGunRange( pSoldier->inv[m_BestAttack.bWeaponIn].usItem );
	m_bClosestThreatLevel = 0;
	m_sClosestThreat = ClosestKnownOpponent( pSoldier, NULL, &m_bClosestThreatLevel );

	// sevenfm: check to continue BLACK flanking
	if( !gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		!m_fStopMovement &&
		SoldierAI(pSoldier) &&
		pSoldier->IsFlanking() &&
		(TileIsOutOfBounds(m_sClosestThreat) || PythSpacesAway(pSoldier->sGridNo, m_sClosestThreat) > TACTICAL_RANGE / 2 ) &&
		(m_ubBestAttackAction == AI_ACTION_NONE || m_BestAttack.ubChanceToReallyHit < 10) )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("Continue BLACK flanking"));
		pSoldier->aiData.bAction = DecideActionRed(pSoldier);
		return TRUE;
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[medic]"));
	if (!pSoldier->RushAttackAdvance() && 
		(TileIsOutOfBounds(m_sClosestThreat) || PythSpacesAway(pSoldier->sGridNo, m_sClosestThreat) > TACTICAL_RANGE / 2) &&
		(m_ubBestAttackAction == AI_ACTION_NONE || m_BestAttack.ubChanceToReallyHit < 10))
	{
		if (DecideMedicCombat(pSoldier))
			return TRUE;
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Black Retreat]"));
	if( gfTurnBasedAI &&
		!m_bInWater &&
		m_ubCanMove &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		SoldierAI(pSoldier) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->RetreatActive() &&
		(m_ubBestAttackAction == AI_ACTION_NONE ||
		m_ubBestAttackAction == AI_ACTION_FIRE_GUN && (UINT8)m_BestAttack.ubChanceToReallyHit < 10 + Random(pSoldier->ShockLevelPercent() / 4) + Random(pSoldier->aiData.bWoundShock) ||
		m_ubBestAttackAction == AI_ACTION_FIRE_GUN && (UINT8)m_BestAttack.ubChanceToReallyHit < 50 + Random(pSoldier->ShockLevelPercent() / 2) && pSoldier->usSoldierFlagMask & SOLDIER_MILITIA_ORDER) &&
		(pSoldier->CheckInitialAP() || !m_fAnyCover || AICheckUnderAttack(pSoldier, pSoldier->sGridNo, FALSE)))
	{
		if ( TryExecuteRetreatMove(m_sClosestThreat, m_bClosestThreatLevel) )
			return TRUE;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[officer possibly start black rush attack]"));
	// sevenfm_AI: in GARRISON_AI_DEFEND_BUILDINGS, regular black rush attack is disabled; officer may order team overrun rush
	if (GarrisonDefendBuildings(pSoldier))
	{
		if (gfTurnBasedAI &&
			!gfHiddenInterrupt &&
			!gTacticalStatus.fInterruptOccurred &&
			SoldierAI(pSoldier))
		{
			INT32 sRushRefSpot = !TileIsOutOfBounds(m_sClosestOpponent) ? m_sClosestOpponent : m_sClosestSeekSpot;
			if (TryOfficerBuildingDefenseRush(pSoldier, sRushRefSpot))
			{
				pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
				return TRUE;
			}
		}
	}
	else if (gfTurnBasedAI &&
		!m_bInWater &&
		m_ubCanMove &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		SoldierAI(pSoldier) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->CheckInitialAP() &&
		IsActionAffordable(pSoldier, AI_ACTION_FAKE_ALERT) &&
		AIRoleOfficer(pSoldier) &&
		!pSoldier->aiData.bUnderFire &&
		pSoldier->pathing.bLevel == 0 &&
		!TileIsOutOfBounds(m_sClosestSeekSpot) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestSeekSpot) < TACTICAL_RANGE &&
		// sevenfm_AI: early-exit queries
		!AIQuery::HasFriendsFlankSameSpot(pSoldier, m_sClosestSeekSpot) &&
		AICheckWeOutnumberPublic(pSoldier, m_sClosestSeekSpot) &&
		AIQuery::HasFriendsBlack(pSoldier, m_sClosestSeekSpot) &&
		AIQuery::HasFriendsLastAttackHit(pSoldier, m_sClosestSeekSpot, TACTICAL_RANGE))
	{
		UINT8 ubCanRushFriends;
		UINT8 ubRushAttackFriends;		
		UINT8 ubFriendsUnderAttack;
		UINT8 ubFriendsShortRangeWeapon;
		UINT8 ubCorpses;
		UINT8 ubPublicEnemies;
		INT32 iPathCost = 0;
		UINT8 ubFriendsAttackHit;
		UINT8 ubOutnumberBonus = 0;

		iPathCost = EstimatePlotPath(pSoldier, m_sClosestSeekSpot, FALSE, FALSE, FALSE, RUNNING, pSoldier->bStealthMode, FALSE, 0);
		ubCanRushFriends = CountCanRushAttackFriends(pSoldier, m_sClosestSeekSpot, TACTICAL_RANGE, APBPConstants[AP_MAXIMUM] * 2, FALSE, TRUE);
		ubRushAttackFriends = CountRushAttackFriends(pSoldier, m_sClosestSeekSpot, TACTICAL_RANGE);
		ubFriendsUnderAttack = CountTeamUnderAttack(pSoldier->bTeam, m_sClosestSeekSpot, TACTICAL_RANGE);
		ubFriendsShortRangeWeapon = CountFriendsShortRangeWeapon(pSoldier, m_sClosestSeekSpot, TACTICAL_RANGE);
		ubCorpses = CountCorpses(pSoldier, m_sClosestSeekSpot, VISION_RANGE, FALSE);
		ubPublicEnemies = CountPublicKnownEnemies(pSoldier, m_sClosestSeekSpot, VISION_RANGE);
		ubFriendsAttackHit = CountFriendsLastAttackHit(pSoldier, m_sClosestSeekSpot, TACTICAL_RANGE);

		if (ubCanRushFriends > ubPublicEnemies)
		{
			ubOutnumberBonus = ubCanRushFriends - ubPublicEnemies;
		}

		DebugAI(AI_MSG_INFO, pSoldier, String("iPathCost %d ubCanRushFriends %d ubFriendsUnderAttack %d ubCorpses %d ubPublicEnemies %d ubFriendsAttackHit %d", iPathCost, ubCanRushFriends, ubFriendsUnderAttack, ubCorpses, ubPublicEnemies, ubFriendsAttackHit));

		if (iPathCost > 0 &&
			iPathCost < APBPConstants[AP_MAXIMUM] * 2 &&
			(ubCorpses > 0 || ubFriendsUnderAttack || ubRushAttackFriends > 0) &&
			(ubCanRushFriends > ubCorpses &&
			ubCanRushFriends > ubPublicEnemies &&
			Chance(min(5 * (ubCanRushFriends - ubPublicEnemies), ubFriendsAttackHit + ubFriendsShortRangeWeapon + ubOutnumberBonus)) ||
			ubCanRushFriends + ubRushAttackFriends > ubCorpses + ubCorpses * TeamPercentKilled(pSoldier->bTeam) / 100 &&
			ubCanRushFriends + ubRushAttackFriends > ubPublicEnemies + ubPublicEnemies * TeamPercentKilled(pSoldier->bTeam) / 100 &&
			Chance(10 * ubRushAttackFriends)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("start black rush attack at spot %d", m_sClosestSeekSpot));
			StartRushAttackFriends(pSoldier, m_sClosestSeekSpot, TACTICAL_RANGE, 0);

			// simulate radio communication
			pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
			return TRUE;
		}
	}

	// sevenfm_AI: turn-based Black AI seek position (with mid-turn resume and cover-to-cover advance)
	if ( TryBlackSeekPosition() )
	{
		return TRUE;
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Black climb]"));
	// sevenfm: black climb
	if( SoldierAI(pSoldier) &&
		!m_fStopMovement &&
		!pSoldier->RushAttackAdvance() &&
		m_ubBestAttackAction == AI_ACTION_FIRE_GUN &&
		!TileIsOutOfBounds(m_BestAttack.sTarget) &&
		m_BestAttack.ubOpponent != NOBODY &&
		!TileIsOutOfBounds(m_sClosestThreat) &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		m_ubCanMove )
	{
		if( (pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM ) && 
			m_BestAttack.ubChanceToReallyHit < 30 &&
			m_BestAttack.ubChanceToReallyHit >= 1 &&
			RangeChangeDesire(pSoldier) < 4 &&
			pSoldier->aiData.bOrders != STATIONARY &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestThreat) > DAY_VISION_RANGE/2 &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestThreat) <= m_usAttackRange/CELL_X_SIZE &&
			m_usAttackRange / CELL_X_SIZE > 3*DAY_VISION_RANGE/4 &&
			pSoldier->pathing.bLevel == 0 &&
			gfTurnBasedAI &&
			pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
			CountNearbyFriendsOnRoof(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE/4) < CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE/4) / 2 &&
			Chance(100 - 100 / (1 + m_BestAttack.bTargetLevel + CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE/4))) )
		{
			// check if we can climb right here
			if( CanClimbFromHere(pSoldier) )
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("can climb - check if action is affordable"));
				if(IsActionAffordable(pSoldier, AI_ACTION_CLIMB_ROOF))
				{
					pSoldier->aiData.bAction = AI_ACTION_CLIMB_ROOF;
					return TRUE;
				}				
			}
			else
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("cannot climb here - check if we can move to climb"));

				// check if we can move to climb
				INT32 sClimbSpot;
				sClimbSpot = FindClosestClimbPoint(pSoldier, TRUE );

				if ( !TileIsOutOfBounds(sClimbSpot) )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("found climb spot nearby %d", sClimbSpot));

					INT8 bReserveAP = GetAPsToClimbRoof( pSoldier, FALSE ) + APBPConstants[MAX_AP_CARRIED];
					pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier, sClimbSpot, bReserveAP, AI_ACTION_MOVE_TO_CLIMB, 0 );

					// check that we can move and climb on the same turn
					if( !TileIsOutOfBounds(pSoldier->aiData.usActionData) &&
						pSoldier->aiData.usActionData == sClimbSpot )
					{
						pSoldier->aiData.bAction = AI_ACTION_MOVE_TO_CLIMB;
						return TRUE;
					}			
				}
			}	
		}
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Black smoke to cover position]"));
	// try to use smoke to cover position from attackers
	if (gfTurnBasedAI &&
		SoldierAI(pSoldier) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		AllowComplexAI(pSoldier) &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		!pSoldier->RushAttackAdvance() &&
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
		!AICheckSuccessfulAttack(pSoldier, TRUE) &&
		CountThrowableGrenades(pSoldier, EXPLOSV_SMOKE) > 1 &&
		(m_ubBestAttackAction == AI_ACTION_NONE || m_ubBestAttackAction == AI_ACTION_FIRE_GUN && Random(25) > (UINT8)m_BestAttack.ubChanceToReallyHit) &&
		(pSoldier->aiData.bUnderFire ||
		pSoldier->aiData.bShock > 0 ||
		m_fSectorAttack ||
		// sevenfm_AI: early-exit query
		AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE)) &&
		(Chance(SoldierDifficultyLevel(pSoldier) * 10) ||
			Chance(TeamPercentKilled(pSoldier->bTeam) / 2) ||
			Chance(10 * CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE))))
	{
		CheckTossCoverSmoke(pSoldier, &m_BestThrow);

		if ( m_BestThrow.ubPossible && Chance(m_BestThrow.iAttackValue) )
		{
			pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
			return TRUE;
		}
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Grenade for special purpose]"));
	// try to use regular grenade for special purpose
	if (SoldierAI(pSoldier) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		gfTurnBasedAI &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(m_ubBestAttackAction == AI_ACTION_NONE || m_ubBestAttackAction == AI_ACTION_FIRE_GUN && Random(25) >(UINT8)m_BestAttack.ubChanceToReallyHit) &&
		(pSoldier->RushAttackPrepare() ||
		pSoldier->aiData.bOrders == SEEKENEMY && TileIsOutOfBounds(m_sClosestSeekSpot) && AllowComplexAI(pSoldier) ||
		Chance(10 * SoldierDifficultyLevel(pSoldier) + 10 * (CountThrowableGrenades(pSoldier, EXPLOSV_NORMAL, 10)))))
	{
		if ( TryExecuteSpecialGrenadeToss() )
			return TRUE;
	}

	return FALSE;
}

// sevenfm_AI: begin - turn-based Black AI seek position (with committed mid-turn resume and FindAdvanceSpot cover bounding)
BOOLEAN LegacyDecideBlack::TryBlackSeekPosition()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	if (!gfTurnBasedAI)
	{
		return FALSE;
	}

	// O(1) arrival guard: if soldier just arrived at their same-turn seek spot, hold it (prevent FindBestNearbyCover bounce)
	if (IsAtSameTurnSeekPosition(pSoldier))
	{
		if (m_fSafeSpot)
		{
			pSoldier->usSoldierFlagMask2 |= SOLDIER_SKIP_COVER_CHECK;
			DebugAI(AI_MSG_INFO, pSoldier, String("Black seek position: arrived at seek spot %d level %d, set SkipCoverCheck", pSoldier->sGridNo, pSoldier->pathing.bLevel));
		}
		return FALSE;
	}

	if (!SoldierAI(pSoldier) ||
		pSoldier->bTeam != ENEMY_TEAM ||
		gfHiddenInterrupt ||
		gTacticalStatus.fInterruptOccurred ||
		!m_ubCanMove ||
		m_fStopMovement ||
		(pSoldier->usSoldierFlagMask2 & SOLDIER_ATTACKED_THIS_TURN) ||
		pSoldier->bActionPoints <= APBPConstants[MAX_AP_CARRIED] ||
		pSoldier->aiData.bOrders == STATIONARY ||
		pSoldier->SkipCoverCheck() ||
		pSoldier->usSkillCounter[SOLDIER_COUNTER_COVER] ||
		pSoldier->RushAttackActive() ||
		pSoldier->HasAdrenalineEffect() ||
		pSoldier->bTacticalOrder != TACTICAL_ORDER_NONE ||
		pSoldier->bBreath < OKBREATH * 2 ||
		DetermineMovementMode(pSoldier, AI_ACTION_GET_CLOSER) == CRAWLING)
	{
		return FALSE;
	}

	BOOLEAN fDefendBuildings = (GarrisonDefendBuildings(pSoldier) && !pSoldier->RushAttackActive() && !pSoldier->HasAdrenalineEffect()) ? TRUE : FALSE;
	BOOLEAN fOutsideDefenseBuilding = (fDefendBuildings && pSoldier->pathing.bLevel == 0 && !InARoom(pSoldier->sGridNo, NULL)) ? TRUE : FALSE;

	if (!fDefendBuildings &&
		(TileIsOutOfBounds(m_sClosestOpponent) ||
			CountNotNeutral() > AI_SEEK_POSITION_MAX_COMBATANTS ||
			!AllowSeekBestPosition()))
	{
		return FALSE;
	}

	// Only skip/defer when cannot attack or gun shot has CTH < 50% (never override grenade/RPG/melee attacks)
	if (m_ubBestAttackAction != AI_ACTION_NONE && m_ubBestAttackAction != AI_ACTION_FIRE_GUN)
	{
		return FALSE;
	}

	INT32 iGunCTH = (m_ubBestAttackAction == AI_ACTION_FIRE_GUN) ? (INT32)m_BestAttack.ubChanceToReallyHit : 0;
	if (m_ubBestAttackAction == AI_ACTION_FIRE_GUN && iGunCTH >= 50)
	{
		return FALSE;
	}

	// Urgency guards: skip in close quarters, under high shock, or when under fire while already in cover
	if (!TileIsOutOfBounds(m_sClosestSeenOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestSeenOpponent) <= TACTICAL_RANGE / 2)
	{
		return FALSE;
	}

	if (pSoldier->HighShockLevel() || pSoldier->HighWoundShock())
	{
		return FALSE;
	}

	if (pSoldier->aiData.bUnderFire && (m_fAnyCover || m_fProneSightCover) && !fOutsideDefenseBuilding)
	{
		return FALSE;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Black seek position]"));

	INT32 sSeekSpot = NOWHERE;
	INT8 bSeekLevel = pSoldier->pathing.bLevel;
	INT32 sSeekClimbGridNo = NOWHERE;
	INT32 iSeekPercentBetter = 0;

	// Step A: fast 2-tile resume if soldier was interrupted mid-turn while moving to a committed seek spot
	sSeekSpot = ReevaluateCachedSeekPosition(pSoldier, bSeekLevel, sSeekClimbGridNo, &iSeekPercentBetter);
	BOOLEAN fResumingCommitted = (!TileIsOutOfBounds(sSeekSpot) && iSeekPercentBetter > 0) ? TRUE : FALSE;

	// Step B: fresh Black Seek (probabilistic CTH pre-filter to keep AI organic and fast)
	if (!fResumingCommitted)
	{
		if (m_ubBestAttackAction == AI_ACTION_FIRE_GUN && !fOutsideDefenseBuilding)
		{
			INT32 iSeekRoll = (100 - iGunCTH) * (100 - iGunCTH) / 100;
			if (!Chance(iSeekRoll))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("Black seek skipped by CTH chance roll (CTH %d, chance %d%%)", iGunCTH, iSeekRoll));
				return FALSE;
			}
		}

		sSeekSpot = FindSeekPositionSpot(pSoldier, m_sClosestOpponent, bSeekLevel, sSeekClimbGridNo, &iSeekPercentBetter);

		if (sSeekSpot == pSoldier->sGridNo && bSeekLevel == pSoldier->pathing.bLevel && TileIsOutOfBounds(sSeekClimbGridNo))
		{
			if (m_fSafeSpot)
			{
				pSoldier->usSoldierFlagMask2 |= SOLDIER_SKIP_COVER_CHECK;
			}
			DebugAI(AI_MSG_INFO, pSoldier, String("Black seek: current spot %d level %d is optimal", pSoldier->sGridNo, pSoldier->pathing.bLevel));
			return FALSE;
		}
	}

	if (TileIsOutOfBounds(sSeekSpot) || iSeekPercentBetter <= 0)
	{
		return FALSE;
	}

	// Merit arbitration against gun attack (reusing Black cover attitude/orders/morale & suppression weighting)
	if (m_ubBestAttackAction == AI_ACTION_FIRE_GUN)
	{
		INT32 iAttack = iGunCTH;
		INT32 iMove = iSeekPercentBetter;
		INT32 iMoveBonus = 0;
		INT32 iAttackBonus = 0;

		if (m_fAnyCover && m_BestAttack.ubOpponent != NOBODY && MercPtrs[m_BestAttack.ubOpponent])
		{
			iAttack = max(iAttack, (INT32)AIEstimateSuppression(pSoldier, MercPtrs[m_BestAttack.ubOpponent], pSoldier->bActionPoints));
		}

		switch (pSoldier->aiData.bAttitude)
		{
		case DEFENSIVE:
			iMoveBonus += 20;
			break;
		case BRAVESOLO:
		case BRAVEAID:
			iMoveBonus += 30;
			break;
		case CUNNINGSOLO:
		case CUNNINGAID:
			iMoveBonus += 10;
			break;
		case AGGRESSIVE:
		case ATTACKSLAYONLY:
			iAttackBonus += 30;
			break;
		}

		switch (pSoldier->aiData.bOrders)
		{
		case STATIONARY:
			iMoveBonus -= 30;
			break;
		case ONGUARD:
			iMoveBonus -= 20;
			break;
		case ONCALL:
		case RNDPTPATROL:
		case POINTPATROL:
			iMoveBonus += 10;
			break;
		case CLOSEPATROL:
		case FARPATROL:
			iMoveBonus += 20;
			break;
		case SEEKENEMY:
			iMoveBonus += 30;
			break;
		}

		switch (pSoldier->aiData.bAIMorale)
		{
		case MORALE_FEARLESS:	iMoveBonus += 30;	break;
		case MORALE_CONFIDENT:	iMoveBonus += 20;	break;
		case MORALE_NORMAL:		iMoveBonus += 10;	break;
		case MORALE_WORRIED:	iMoveBonus += 30;	break;
		case MORALE_HOPELESS:	iMoveBonus += 50;	break;
		}

		iAttack += iAttack * iAttackBonus / 100;
		iMove += iMove * iMoveBonus / 100;

		DebugAI(AI_MSG_INFO, pSoldier, String("Black seek arbitration (%s): spot %d level %d (+%d%%) Move %d vs Attack %d (CTH %d)",
			fResumingCommitted ? "resume" : "fresh", sSeekSpot, bSeekLevel, iSeekPercentBetter, iMove, iAttack, iGunCTH));

		if (iMove <= iAttack)
		{
			return FALSE;
		}
	}
	else
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("Black seek (%s, no attack): spot %d level %d climb %d (+%d%%)",
			fResumingCommitted ? "resume" : "fresh", sSeekSpot, bSeekLevel, sSeekClimbGridNo, iSeekPercentBetter));
	}

	// Execute climb or move toward chosen seek position
	INT32 sTargetSpot = sSeekSpot;

	if (bSeekLevel != pSoldier->pathing.bLevel)
	{
		if (TileIsOutOfBounds(sSeekClimbGridNo))
		{
			return FALSE;
		}

		if (pSoldier->sGridNo == sSeekClimbGridNo)
		{
			if (IsActionAffordable(pSoldier, AI_ACTION_CLIMB_ROOF))
			{
				CommitSeekPosition(pSoldier);
				DebugAI(AI_MSG_INFO, pSoldier, String("Black seek: climb at %d to level %d (dest %d)", sSeekClimbGridNo, bSeekLevel, sSeekSpot));
				pSoldier->aiData.bAction = AI_ACTION_CLIMB_ROOF;
				return TRUE;
			}
			return FALSE;
		}

		// Try moving directly to climb point with enough AP left to climb this turn (AI_ACTION_MOVE_TO_CLIMB auto-queues climb on arrival)
		INT16 sClimbAP = GetAPsToClimbRoof(pSoldier, (pSoldier->pathing.bLevel > 0) ? TRUE : FALSE);
		INT8 bReserveClimbAP = (INT8)min((INT16)127, sClimbAP);
		INT32 sClimbMoveSpot = InternalGoAsFarAsPossibleTowards(pSoldier, sSeekClimbGridNo, bReserveClimbAP, AI_ACTION_MOVE_TO_CLIMB, 0);
		if (!TileIsOutOfBounds(sClimbMoveSpot) && sClimbMoveSpot == sSeekClimbGridNo)
		{
			CommitSeekPosition(pSoldier);
			pSoldier->aiData.usActionData = sSeekClimbGridNo;
			DebugAI(AI_MSG_INFO, pSoldier, String("Black seek: move to climb %d -> level %d (dest %d)", sSeekClimbGridNo, bSeekLevel, sSeekSpot));
			pSoldier->aiData.bAction = AI_ACTION_MOVE_TO_CLIMB;
			return TRUE;
		}

		// Cannot climb this turn -> multi-turn cover-bounded approach toward climb spot via AI_ACTION_GET_CLOSER
		sTargetSpot = sSeekClimbGridNo;
	}

	// Same-level movement (or multi-turn approach toward climb spot)
	UINT16 usMovementMode = DetermineMovementMode(pSoldier, AI_ACTION_GET_CLOSER);
	INT32 sTestMoveSpot = InternalGoAsFarAsPossibleTowards(pSoldier, sTargetSpot, 0, AI_ACTION_GET_CLOSER, 0);
	if (TileIsOutOfBounds(sTestMoveSpot) || sTestMoveSpot == pSoldier->sGridNo)
	{
		return FALSE;
	}

	// Reserve AP to crouch/prone when stopping without standing sight cover within DAY_VISION_RANGE of closest opponent
	INT16 sReserveAP = 0;
	if (!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(sTestMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE &&
		!SightCoverAtSpot(pSoldier, sTestMoveSpot, ANIM_STAND, FALSE))
	{
		if (usMovementMode == RUNNING || usMovementMode == WALKING)
		{
			sReserveAP = APBPConstants[AP_CHANGE_FACING] + GetAPsCrouch(pSoldier, TRUE);
			if (!SightCoverAtSpot(pSoldier, sTestMoveSpot, ANIM_CROUCH, FALSE))
			{
				sReserveAP += GetAPsProne(pSoldier, TRUE);
			}
		}
		else if (usMovementMode == SWATTING)
		{
			sReserveAP = APBPConstants[AP_LOOK_CROUCHED] + GetAPsProne(pSoldier, TRUE);
		}
	}

	INT32 sMoveSpot = (sReserveAP == 0)
		? sTestMoveSpot
		: InternalGoAsFarAsPossibleTowards(pSoldier, sTargetSpot, (INT8)min((INT16)127, sReserveAP), AI_ACTION_GET_CLOSER, 0);
	if (TileIsOutOfBounds(sMoveSpot) || sMoveSpot == pSoldier->sGridNo)
	{
		return FALSE;
	}

	// Multi-turn intermediate cover bounding (FindAdvanceSpot with SPOT_FLAG_ALLOW_CLOSE) + safety guard
	if (sMoveSpot != sTargetSpot)
	{
		BOOLEAN fUsedAdvanceSpot = FALSE;
		BOOLEAN fRanAdvanceSearch = FALSE;
		if (!InARoom(sMoveSpot, NULL) &&
			!SightCoverAtSpot(pSoldier, sMoveSpot, ANIM_STAND, FALSE) &&
			(TileIsOutOfBounds(m_sClosestSeenOpponent) || PythSpacesAway(sMoveSpot, m_sClosestSeenOpponent) <= MAX_VISION_RANGE))
		{
			fRanAdvanceSearch = TRUE;
			INT32 sAdvanceSpot = FindAdvanceSpot(pSoldier, sTargetSpot, AI_ACTION_GET_CLOSER, ADVANCE_SPOT_SIGHT_COVER, FALSE, SPOT_FLAG_ALLOW_CLOSE);
			if (TileIsOutOfBounds(sAdvanceSpot) && !AnyCoverAtSpot(pSoldier, sMoveSpot))
			{
				sAdvanceSpot = FindAdvanceSpot(pSoldier, sTargetSpot, AI_ACTION_GET_CLOSER, ADVANCE_SPOT_ANY_COVER, FALSE, SPOT_FLAG_ALLOW_CLOSE);
			}

			if (!TileIsOutOfBounds(sAdvanceSpot) && sAdvanceSpot != pSoldier->sGridNo)
			{
				INT32 sVerifyAdvance = InternalGoAsFarAsPossibleTowards(pSoldier, sAdvanceSpot, 0, AI_ACTION_GET_CLOSER, 0);
				if (sVerifyAdvance == sAdvanceSpot)
				{
					sMoveSpot = sAdvanceSpot;
					fUsedAdvanceSpot = TRUE;
					DebugAI(AI_MSG_INFO, pSoldier, String("Black seek: using intermediate cover advance spot %d toward %d", sAdvanceSpot, sTargetSpot));
				}
			}
		}

		if (fRanAdvanceSearch && !fUsedAdvanceSpot)
		{
			// Ensure ExecuteAction replots cleanly to sMoveSpot after FindAdvanceSpot / failed advance verification
			pSoldier->pathing.bPathStored = FALSE;
		}

		if (!fUsedAdvanceSpot &&
			!TileIsOutOfBounds(m_sClosestSeenOpponent) &&
			PythSpacesAway(sMoveSpot, m_sClosestSeenOpponent) <= DAY_VISION_RANGE)
		{
			if (SpotDangerLevel(pSoldier, sMoveSpot, pSoldier->pathing.bLevel) > 0)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("Black seek: abort unsafe intermediate spot %d (danger)", sMoveSpot));
				return FALSE;
			}

			if ((m_fAnyCover || m_fProneSightCover) &&
				!fOutsideDefenseBuilding &&
				!InARoom(sMoveSpot, NULL) &&
				!AnyCoverAtSpot(pSoldier, sMoveSpot, FALSE) &&
				!SightCoverAtSpot(pSoldier, sMoveSpot, ANIM_PRONE, FALSE))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("Black seek: abort exposed intermediate spot %d while already in cover", sMoveSpot));
				return FALSE;
			}
		}
	}

	CommitSeekPosition(pSoldier);
	pSoldier->aiData.usActionData = sMoveSpot;
	DebugAI(AI_MSG_INFO, pSoldier, String("Black seek: moving to %d toward seek spot %d level %d", sMoveSpot, sSeekSpot, bSeekLevel));
	pSoldier->aiData.bAction = AI_ACTION_GET_CLOSER;
	return TRUE;
}
// sevenfm_AI: end

BOOLEAN LegacyDecideBlack::TryCoverAdvanceAndArbitration()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 iAttack, iMove;
	INT32 sCheckGridNo;
	UINT8 ubOpponentDir;
	BOOLEAN fAllowCoverCheck = FALSE;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Black cover advance]"));
	//INT16 sGunRange = AIGunRange(pSoldier);
	// Black cover advance
	if( SoldierAI(pSoldier) &&
		gfTurnBasedAI &&
		// sevenfm_AI: fix stray '!' typo so start-of-turn Black cover advance is reachable
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->bInitialActionPoints > APBPConstants[AP_MINIMUM] &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		!m_fStopMovement &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		!TileIsOutOfBounds(m_sClosestSeekSpot) &&
		//!InARoom(pSoldier->sGridNo, NULL) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->aiData.bOrders != ONGUARD &&
		!AISpecialRole(pSoldier) &&
		(m_ubBestAttackAction == AI_ACTION_NONE || m_ubBestAttackAction == AI_ACTION_FIRE_GUN && m_BestAttack.ubChanceToReallyHit < 5 * RangeChangeDesire(pSoldier) ) &&
		AIGunRange(pSoldier) < DAY_VISION_RANGE &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(!m_fAnyCover || 
		!m_fProneSightCover || 
		AIGunRange(pSoldier) < PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) || 
		m_ubBestAttackAction == AI_ACTION_FIRE_GUN && m_BestAttack.ubOpponent != NOBODY && (MercPtrs[m_BestAttack.ubOpponent]->IsUnconscious() || MercPtrs[m_BestAttack.ubOpponent]->IsCowering() || MercPtrs[m_BestAttack.ubOpponent]->stats.bLife < OKLIFE)) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < MAX_VISION_RANGE &&
		DetermineMovementMode(pSoldier, AI_ACTION_GET_CLOSER) != CRAWLING &&
		pSoldier->aiData.bShock < RangeChangeDesire(pSoldier) * 2 &&
		(	m_fSectorAttack ||
			AIGunRange(pSoldier) < PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) ||
			pSoldier->RushAttackAdvance() ||
			pSoldier->LastAttackHit() || 
			pSoldier->LastTargetSuppressed() ||
			AICheckSuccessfulAttack(pSoldier, TRUE) ||
			AICheckWeOutnumber(pSoldier, m_sClosestOpponent) ||
			m_ubBestAttackAction == AI_ACTION_NONE ||
			m_ubBestAttackAction == AI_ACTION_FIRE_GUN && m_BestAttack.ubChanceToReallyHit == 1 || 
			m_ubBestAttackAction == AI_ACTION_FIRE_GUN && m_BestAttack.ubOpponent != NOBODY && (MercPtrs[m_BestAttack.ubOpponent]->IsUnconscious() || MercPtrs[m_BestAttack.ubOpponent]->IsCowering() || MercPtrs[m_BestAttack.ubOpponent]->stats.bLife < OKLIFE) ||
			!m_fAnyCover)
		)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("find cover advance spot"));
		DebugAI( AI_MSG_INFO, pSoldier, String("closest reachable disturbance %d", m_sClosestSeekSpot));

		INT32 sAdvanceSpot = NOWHERE;

		DebugAI(AI_MSG_INFO, pSoldier, String("search for any cover advance spot"));
		sAdvanceSpot = FindAdvanceSpot(pSoldier, m_sClosestSeekSpot, AI_ACTION_GET_CLOSER, ADVANCE_SPOT_ANY_COVER, FALSE);

		if (!TileIsOutOfBounds(sAdvanceSpot))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("found cover advance spot %d", sAdvanceSpot));

			// check that we can reach desired location
			pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier, sAdvanceSpot, 0, AI_ACTION_GET_CLOSER, 0);
			if (pSoldier->aiData.usActionData == sAdvanceSpot)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("cover advance spot ok"));
				pSoldier->aiData.usActionData = sAdvanceSpot;

				//ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, L"[%d] found cover advance spot %d", pSoldier->ubID, sAdvanceSpot);
				//BeginMultiPurposeLocator(sAdvanceSpot, pSoldier->pathing.bLevel, FALSE);

				pSoldier->aiData.bAction = AI_ACTION_GET_CLOSER;
				return TRUE;
			}
			else
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("cannot reach cover advance spot!"));
			}
		}
		else
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("cannot find cover advance spot"));

			// try to use smoke to cover advance movement
			//gubNPCAPBudget = pSoldier->bActionPoints;
			gubNPCAPBudget = 0;
			gubNPCDistLimit = 0;

			// check path to closest disturbance
			if (gfTurnBasedAI &&
				pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
				pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
				!TileIsOutOfBounds(m_sClosestSeekSpot) &&
				RangeChangeDesire(pSoldier) > 3 &&
				!AIRoleSniper(pSoldier) &&
				!AIRoleMachinegunner(pSoldier) &&
				!pSoldier->RetreatActive() &&
				pSoldier->aiData.bOrders != STATIONARY &&
				(!AICheckSuccessfulAttack(pSoldier, TRUE) || pSoldier->RushAttackAdvance()) &&
				(pSoldier->aiData.bUnderFire ||
				pSoldier->aiData.bShock > 0 ||
				pSoldier->stats.bLife < pSoldier->stats.bLifeMax * 3 / 4 ||
				pSoldier->RushAttackAdvance() ||
				CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE / 2) > CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 2) / 2 ||
				CountSeenEnemiesLastTurn(pSoldier) > CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 2) ||
				CountCorpses(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 2, TRUE) > CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 2)) &&
				(pSoldier->RushAttackAdvance() || Chance(SoldierDifficultyLevel(pSoldier) * 10) || Chance(TeamPercentKilled(pSoldier->bTeam)) || Chance(CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE / 2))) &&
				FindBestPath(pSoldier, m_sClosestSeekSpot, pSoldier->pathing.bLevel, RUNNING, COPYROUTE, 0))
			{
				INT16 sLoop;
				INT32 sCoverSpot = NOWHERE;

				DebugAI(AI_MSG_INFO, pSoldier, String("found path to %d, path size %d ", m_sClosestSeekSpot, pSoldier->pathing.usPathDataSize));

				sCheckGridNo = pSoldier->sGridNo;

				for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
				{
					sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc((UINT8)(pSoldier->pathing.usPathingData[sLoop])));

					if (!TileIsOutOfBounds(sCheckGridNo) &&
						PythSpacesAway(pSoldier->sGridNo, sCheckGridNo) < TACTICAL_RANGE / 2 &&
						PythSpacesAway(pSoldier->sGridNo, sCheckGridNo) > TACTICAL_RANGE / 4 &&
						!Water(sCheckGridNo, pSoldier->pathing.bLevel) &&
						!InSmokeNearby(sCheckGridNo, pSoldier->pathing.bLevel) &&
						!InSmoke(sCheckGridNo, pSoldier->pathing.bLevel, TRUE) &&
						(CorpseWarning(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel) ||
						InLightAtNight(sCheckGridNo, pSoldier->pathing.bLevel)) &&
						EnemyCanAttackSpot(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel))
					{
						CheckTossGrenadeAt(pSoldier, &m_BestThrow, sCheckGridNo, pSoldier->pathing.bLevel, EXPLOSV_SMOKE);

						if (m_BestThrow.ubPossible)
						{
							sCoverSpot = sCheckGridNo;
						}
					}
				}

				if (!TileIsOutOfBounds(sCoverSpot))
				{
					CheckTossGrenadeAt(pSoldier, &m_BestThrow, sCoverSpot, pSoldier->pathing.bLevel, EXPLOSV_SMOKE);

					if ( m_BestThrow.ubPossible )
					{
						pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
						return TRUE;
					}
				}
			}
			gubNPCAPBudget = 0;
		}
	}

	m_fOvercrowded = FALSE;
	if (m_ubCanMove &&
		gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->bActionPoints > APBPConstants[AP_MINIMUM] &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		SoldierAI(pSoldier) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		!AIRoleSniper(pSoldier) &&
		!AIRoleMachinegunner(pSoldier) &&
		!AIRoleMortarOperator(pSoldier) &&
		!AIRoleCommander(pSoldier) &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 4) > 2 &&
		m_ubBestAttackAction == AI_ACTION_FIRE_GUN &&
		PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) > DAY_VISION_RANGE / 2 &&
		Chance(10 * (CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 4) - 2)) &&
		!m_fAnyCover &&
		!AnyCoverNearSpot(pSoldier, pSoldier->sGridNo) &&
		!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE) &&
		!SightCoverNearSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE))
	{
		m_fOvercrowded = TRUE;
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Black advance]"));	
	// Black advance
	if(	m_ubCanMove &&
		gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->bActionPoints > APBPConstants[AP_MINIMUM] &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		pSoldier->aiData.bOrders > ONGUARD &&
		!AIRoleSniper(pSoldier) &&
		!AIRoleMachinegunner(pSoldier) &&
		m_ubBestAttackAction == AI_ACTION_FIRE_GUN && 
		RangeChangeDesire(pSoldier) >= 4 &&
		pSoldier->aiData.bAIMorale > MORALE_CONFIDENT &&
		(!m_fAnyCover || !m_fProneSightCover || pSoldier->RushAttackAdvance()) &&
		(gAnimControl[ pSoldier->usAnimState ].ubEndHeight >= ANIM_CROUCH || !pSoldier->aiData.bUnderFire) &&
		20 + MercPtrs[m_BestAttack.ubOpponent]->aiData.bShock > m_BestAttack.ubChanceToReallyHit &&
		(	m_fOvercrowded ||
			pSoldier->RushAttackAdvance() ||
			pSoldier->LastAttackHit() ||
			m_BestAttack.ubChanceToReallyHit == 1 ||
			MercPtrs[m_BestAttack.ubOpponent]->IsCowering() ||
			MercPtrs[m_BestAttack.ubOpponent]->bBreathCollapsed ||
			MercPtrs[m_BestAttack.ubOpponent]->bCollapsed ||
			MercPtrs[m_BestAttack.ubOpponent]->stats.bLife < OKLIFE ||
			RangeChangeDesire( pSoldier ) >= 4 &&
			(	m_BestAttack.ubChanceToReallyHit == 1 ||
				PythSpacesAway( pSoldier->sGridNo, m_BestAttack.sTarget ) > m_usAttackRange / CELL_X_SIZE ||
				CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 4) > CountSeenEnemiesLastTurn(pSoldier) ) )
		)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("Allow cover check"));
		fAllowCoverCheck = TRUE;

		/*if ( PreRandom( MercPtrs[m_BestAttack.ubOpponent]->aiData.bShock + CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE/4) ) > m_BestAttack.ubChanceToReallyHit )
		{
			// check if we really can find better cover
			m_iCoverPercentBetter = 0;
			m_sBestCover = FindBestNearbyCover(pSoldier, &m_iCoverPercentBetter);

			if(!TileIsOutOfBounds(m_sBestCover))
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("Screw the attack!"));
				// screw the attack!
				m_ubBestAttackAction = AI_ACTION_NONE;
			}			
		}*/
	}

	// sevenfm: try to turn to closest unseen opponent
	INT32 sClosestUnseenOpponent = ClosestUnseenOpponent(pSoldier, NULL, NULL);

	if( m_ubBestAttackAction == AI_ACTION_FIRE_GUN && 
		gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&			
		pSoldier->bActionPoints > APBPConstants[MAX_AP_CARRIED] &&
		!TileIsOutOfBounds(sClosestUnseenOpponent) &&
		Random(30) > (UINT8)m_BestAttack.ubChanceToReallyHit	)
	{
		ubOpponentDir = AIDirection(pSoldier->sGridNo, sClosestUnseenOpponent);

		// if soldier is not already facing in that direction,
		// and the opponent is close enough that he could possibly be seen
		if( pSoldier->ubDirection != ubOpponentDir &&
			pSoldier->InternalIsValidStance( ubOpponentDir, gAnimControl[ pSoldier->usAnimState ].ubEndHeight ) &&
			pSoldier->bActionPoints >= GetAPsToLook(pSoldier)  )
		{
			// turn
			pSoldier->aiData.usActionData = ubOpponentDir;

			DebugAI( AI_MSG_INFO, pSoldier, String("turn to closest unseen opponent"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
			return TRUE;
		}
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Cover]"));
	////////////////////////////////////////////////////////////////////////////
	// LOOK FOR SOME KIND OF COVER BETTER THAN WHAT WE HAVE NOW
	////////////////////////////////////////////////////////////////////////////

	// if soldier has enough APs left to move at least 1 square's worth,
	// and either he can't attack any more, or his attack did wound someone
	m_iCoverPercentBetter = 0;

	DebugAI(AI_MSG_INFO, pSoldier, String("ubCanMove %d SkipCoverCheck %d gfHiddenInterrupt %d fInterruptOccurred %d fStopMovement %d ubBestAttackAction %d", m_ubCanMove, pSoldier->SkipCoverCheck(), gfHiddenInterrupt, gTacticalStatus.fInterruptOccurred, m_fStopMovement, m_ubBestAttackAction));

	// allow cover check if:
	// no cover check this turn if soldier has no cover at spot
	// cannot attack or already attacked this turn or allowed to advance
	if( m_ubCanMove &&
		!m_fStopMovement &&										// not being bandaged or something
		(!pSoldier->SkipCoverCheck() || !m_fSafeSpot) &&			// allow taking cover at the start of the turn or after attack
		(!gfHiddenInterrupt || m_ubBestAttackAction == AI_ACTION_NONE) &&																		// not in hidden interrupt if can attack
		(!gTacticalStatus.fInterruptOccurred || m_ubBestAttackAction == AI_ACTION_NONE || m_BestAttack.ubChanceToReallyHit == 1) &&				// not in interrupt if can attack
			(pSoldier->CheckInitialAP() && (pSoldier->aiData.bUnderFire || Chance(SoldierDifficultyLevel(pSoldier) * 10) || !m_fAnyCover)	||	// no cover or under attack at the start of turn
			m_ubBestAttackAction == AI_ACTION_NONE ||																							// cannot attack
			fAllowCoverCheck ||																												// black advance
			pSoldier->LastAttackHit() ||																									// last attack was successful
			(pSoldier->usSoldierFlagMask2 & SOLDIER_ATTACKED_THIS_TURN) && (!m_fAnyCover || !m_fProneSightCover) ||								// already attacked this turn, try to hide
			m_fOvercrowded))
	{
		m_sBestCover = FindBestNearbyCover(pSoldier, &m_iCoverPercentBetter);
		DebugAI( AI_MSG_INFO, pSoldier, String("Found cover spot %d percent better %d movement mode %d", m_sBestCover, m_iCoverPercentBetter, DetermineMovementMode(pSoldier, AI_ACTION_TAKE_COVER)));
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Decide between attacking and moving]"));
	//////////////////////////////////////////////////////////////////////////
	// IF NECESSARY, DECIDE BETWEEN ATTACKING AND MOVING (TAKING COVER)
	//////////////////////////////////////////////////////////////////////////

	// if both are possible	
	if( m_ubBestAttackAction != AI_ACTION_NONE && !TileIsOutOfBounds(m_sBestCover) )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("Both attack and move are possible. CTH %d CoverPercentBetter %d", m_BestAttack.ubChanceToReallyHit, m_iCoverPercentBetter));

		// gotta compare their merits and select the more desirable option
		iAttack = m_BestAttack.ubChanceToReallyHit;
		iMove = m_iCoverPercentBetter;
		UINT8 ubCTRH = m_BestAttack.ubChanceToReallyHit;

		INT32 iMoveBonus = 0;
		INT32 iAttackBonus = 0;

		// sevenfm: take into account possible suppression (returns no possible suppression if target is cowering already)
		if( m_ubBestAttackAction == AI_ACTION_FIRE_GUN &&
			m_fAnyCover &&
			m_BestAttack.ubOpponent != NOBODY )
		{
			iAttack = max(iAttack, AIEstimateSuppression(pSoldier, MercPtrs[m_BestAttack.ubOpponent], pSoldier->bActionPoints));
		}

		DebugAI( AI_MSG_INFO, pSoldier, String("Attack %d Move %d", iAttack, iMove));

		switch (pSoldier->aiData.bAttitude)
		{
		case DEFENSIVE:		iMoveBonus += 20;	break;
		case BRAVESOLO:		iMoveBonus += 30;	break;
		case BRAVEAID:		iMoveBonus += 30;	break;
		case CUNNINGSOLO:	iMoveBonus += 10;	break;
		case CUNNINGAID:	iMoveBonus += 10;	break;
		case AGGRESSIVE:	iAttackBonus += 30;	break;
		case ATTACKSLAYONLY:iAttackBonus += 30;	break;
		}

		switch (pSoldier->aiData.bOrders)
		{
		case STATIONARY:    iMoveBonus -= 30;	break;
		case ONGUARD:       iMoveBonus -= 20;	break;
		case ONCALL:        iMoveBonus += 10;	break;
		case CLOSEPATROL:	iMoveBonus += 20;	break;
		case RNDPTPATROL:	iMoveBonus += 10;	break;
		case POINTPATROL:   iMoveBonus += 10;	break;
		case FARPATROL:     iMoveBonus += 20;	break;
		case SEEKENEMY:     iMoveBonus += 30;	break;
		}

		switch (pSoldier->aiData.bAIMorale)
		{
		case MORALE_FEARLESS:	iMoveBonus += 30;	break;
		case MORALE_CONFIDENT:	iMoveBonus += 20;	break;
		case MORALE_NORMAL:		iMoveBonus += 10;	break;
		case MORALE_WORRIED:	iMoveBonus += 30;	break;
		case MORALE_HOPELESS:	iMoveBonus += 50;	break;
		}

		if (RangeChangeDesire(pSoldier) >= 4 && (pSoldier->RushAttackAdvance() || m_fOvercrowded))
		{
			iMoveBonus += 30;
		}

		iAttack += iAttack * iAttackBonus / 100;
		iMove += iMove * iMoveBonus / 100;

		DebugAI(AI_MSG_INFO, pSoldier, String("Attack bonus %d Move bonus %d", iAttack, iMove));
		DebugAI( AI_MSG_INFO, pSoldier, String("Attack %d Move %d", iAttack, iMove));
		//ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"[%d] Attack %d Move %d", pSoldier->ubID, iAttack, iMove);

		DebugMsg (TOPIC_JA2,DBG_LEVEL_3,"DecideActionBlack: if his defensive instincts win out, forget all about the attack");
		// if his defensive instincts win out, forget all about the attack
		// sevenfm: additional check to prefer shooting to moving with relatively high chance to hit
		if (iMove > iAttack && Chance((100 - ubCTRH) * (100 - ubCTRH) / 100))
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("Decided to move"));
			//ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, L"[%d] Decided to move", pSoldier->ubID);
			m_ubBestAttackAction = AI_ACTION_NONE;
		}
		else
		{
			// sevenfm: still allow taking cover in some situations
			if (pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
				Chance((100 - ubCTRH) * (100 - ubCTRH) / 100) &&
				(AnyCoverAtSpot(pSoldier, m_sBestCover, FALSE) && !AnyCoverAtSpot(pSoldier, pSoldier->sGridNo, FALSE) ||
				SightCoverAtSpot(pSoldier, m_sBestCover, ANIM_PRONE, FALSE) && !SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE)))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("Allow taking cover"));
				//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"[%d] Allow taking cover", pSoldier->ubID);
			}
			else
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("Decided to attack"));
				//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"[%d] Decided to attack", pSoldier->ubID);
				m_sBestCover = NOWHERE;
			}			
		}
	}	

	return FALSE;
}

BOOLEAN LegacyDecideBlack::TryBlackWatchAndAmbush()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Black watch]"));
	// BLACK Watch

	// if we see less opponents currently than total opponents seen this/last turn
	// and our total enemy threat at this spot is low and soldier is prone or crouched and there are friends nearby
	// try to watch to allow covering fire	
	// also check that we have cover at spot and not decided to take cover

	// prepare highest visible watch spot data
	INT8 bHighestWatchLoc = GetHighestVisibleWatchedLoc(pSoldier->ubID);
	INT32 sWatchSpot = 0;
	INT8 bWatchLevel = 0;
	UINT8 ubWatchPts = 0;

	if (bHighestWatchLoc >= 0)
	{
		sWatchSpot = gsWatchedLoc[pSoldier->ubID][bHighestWatchLoc];
		bWatchLevel = gbWatchedLocLevel[pSoldier->ubID][bHighestWatchLoc];
		ubWatchPts = gubWatchedLocPoints[pSoldier->ubID][bHighestWatchLoc];
	}

	// possibly try to ambush hiding opponent even if we can see and attack enemy
	if(	gfTurnBasedAI &&
		!pSoldier->RushAttackAdvance() &&
		!pSoldier->HighShockLevel() &&
		!pSoldier->HighWoundShock() &&
		ubWatchPts > 0 &&
		!TileIsOutOfBounds(sWatchSpot) &&
		AIGunRange(pSoldier) > PythSpacesAway(pSoldier->sGridNo, sWatchSpot) &&													// check that enemy is in gun range
		pSoldier->bActionPoints > MinAPsToAttack(pSoldier, sWatchSpot, ADDTURNCOST, 0) + APBPConstants[MAX_AP_CARRIED] &&		// check we have enough AP to turn, raise weapon and shoot
		Chance(ubWatchPts * 10) &&			// 10% - 40% chance to ambush depending on how many times we saw enemy at watched location

		// only go watch if we have low cth chance or we cannot shoot enemy or enemy is no threat to us
		(m_ubBestAttackAction == AI_ACTION_NONE ||
		m_ubBestAttackAction == AI_ACTION_FIRE_GUN &&
		MercPtrs[m_BestAttack.ubOpponent] &&
		//pSoldier->bActionPoints > BestAttack.ubAPCost + APBPConstants[MAX_AP_CARRIED] &&
		(m_BestAttack.ubChanceToReallyHit == 1 || 
		Chance((100 - m_BestAttack.ubChanceToReallyHit) * (100 - m_BestAttack.ubChanceToReallyHit) / 100) ||
		MercPtrs[m_BestAttack.ubOpponent]->IsEmptyVehicle() ||
		MercPtrs[m_BestAttack.ubOpponent]->IsCowering() || 
		MercPtrs[m_BestAttack.ubOpponent]->IsDying() || 
		MercPtrs[m_BestAttack.ubOpponent]->IsUnconscious() || 
		MercPtrs[m_BestAttack.ubOpponent]->HighShockLevel() ||
		MercPtrs[m_BestAttack.ubOpponent]->HighWoundShock()) &&
		PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) > TACTICAL_RANGE / 2) &&

		// make sure we are not outnumbered
		CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 2) > CountSeenEnemiesLastTurn(pSoldier) &&

		// make sure position is safe
		(m_fAnyCover || m_fSafeSpot || !pSoldier->aiData.bUnderFire || AICheckSuccessfulAttack(pSoldier, TRUE)) &&		
		!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		!InWaterOrGas(pSoldier, pSoldier->sGridNo) &&
		!AICheckUnderAttack(pSoldier, pSoldier->sGridNo, TRUE) &&

		// use black watch more often with friends around
		Chance(CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 2) * 20))
	{
		// possibly turn to watched location
		UINT8 ubWatchDir = AIDirection(pSoldier->sGridNo, sWatchSpot);
		if (pSoldier->AnimEndHeight() > ANIM_PRONE &&
			pSoldier->ubDirection != ubWatchDir &&
			pSoldier->InternalIsValidStance(ubWatchDir, pSoldier->AnimEndHeight()) &&
			pSoldier->bActionPoints >= GetAPsToLook(pSoldier) &&
			Chance (50))
		{
			pSoldier->aiData.usActionData = ubWatchDir;
			pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;

			DebugAI(AI_MSG_INFO, pSoldier, String("black watch (turn to watched location)"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
			return TRUE;
		}

		// possibly crouch
		if (pSoldier->AnimEndHeight() == ANIM_STAND &&
			IsValidStance(pSoldier, ANIM_CROUCH) &&
			pSoldier->bActionPoints >= GetAPsCrouch(pSoldier, TRUE) &&
			Chance(SoldierDifficultyLevel(pSoldier) * 20))
		{
			pSoldier->aiData.usActionData = ANIM_CROUCH;
			pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;

			DebugAI(AI_MSG_INFO, pSoldier, String("black watch (crouch from standing)"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
			return TRUE;
		}

		// raise gun
		if (PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
			!WeaponReady(pSoldier) &&
			(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
			pSoldier->bActionPoints >= GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)) &&
			Chance(SoldierDifficultyLevel(pSoldier) * 20))
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("black watch (raise gun)"));
			pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
			pSoldier->aiData.bAction = AI_ACTION_RAISE_GUN;
			return TRUE;
		}

		DebugAI( AI_MSG_INFO, pSoldier, String("black watch"));
		//ScreenMsg(FONT_BLUE, MSG_INTERFACE, L"[%d] black watch", pSoldier->ubID);
		pSoldier->aiData.bAction = AI_ACTION_END_TURN;
		return TRUE;
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("Best attack %s [%d]", szAction[m_ubBestAttackAction], m_ubBestAttackAction));
	return FALSE;
}

void LegacyDecideBlack::ConfigureBlackGunBurstAndAutofire( INT16 &sAimTimeNoBurst, INT16 sActualAimAP )
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT16 ubBurstAPs;
	INT32 iChance;
	BOOLEAN fExtraClip = FALSE;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Prepare shooting]"));

	BOOLEAN fAllowAutofire = TRUE;
	INT16 sReserveAP = 0;

	// sevenfm: check that we have a clip to reload		
	if (FindAmmoToReload(pSoldier, m_BestAttack.bWeaponIn, NO_SLOT) != NO_SLOT)
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("Has extra clip to reload"));
		fExtraClip = TRUE;
	}

	// sevenfm: reserve APs when in dangerous place and not shooting prone (to go prone or take cover after shot)			
	if (m_BestAttack.ubStance != ANIM_PRONE &&
		!pSoldier->RushAttackAdvance() &&
		!MercPtrs[m_BestAttack.ubOpponent]->IsCowering() &&
		Chance(SoldierDifficultyLevel(pSoldier) * 25) &&
		PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) > TACTICAL_RANGE / 2)
		//pSoldier->bActionPoints >= BestAttack.ubAPCost + GetAPsProne(pSoldier, TRUE) )
	{
		sReserveAP = APBPConstants[AP_PRONE] + APBPConstants[AP_LOOK_CROUCHED];
		DebugAI(AI_MSG_INFO, pSoldier, String("Reserve %d AP to go prone", sReserveAP));
		//ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"[%d] reserve AP %d to go prone", pSoldier->ubID, ubReserveAP );
	}

	// sevenfm: reserve APs to hide after shot when in dangerous place
	if (!pSoldier->RushAttackAdvance() &&
		!MercPtrs[m_BestAttack.ubOpponent]->IsCowering() &&
		!MercPtrs[m_BestAttack.ubOpponent]->bCollapsed &&
		!MercPtrs[m_BestAttack.ubOpponent]->bBreathCollapsed &&
		MercPtrs[m_BestAttack.ubOpponent]->stats.bLife >= OKLIFE &&
		//pSoldier->bActionPoints >= BestAttack.ubAPCost + APBPConstants[MAX_AP_CARRIED] &&
		Chance(SoldierDifficultyLevel(pSoldier) * 25) &&
		//Chance((100 - BestAttack.ubChanceToReallyHit) * min(100, CELL_X_SIZE * PythSpacesAway(pSoldier->sGridNo, BestAttack.sTarget)) / 100) &&
		(!m_fAnyCover && AnyCoverNearSpot(pSoldier, pSoldier->sGridNo) && PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) > TACTICAL_RANGE / 2 ||
		!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) && SightCoverNearSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) && PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) > TACTICAL_RANGE / 4))
	{
		sReserveAP = APBPConstants[AP_MINIMUM] / 2;
		DebugAI(AI_MSG_INFO, pSoldier, String("Reserve %d AP to hide after shot", sReserveAP));
	}

	// sevenfm: try to reserve AP by lowering aim time if needed
	while (pSoldier->aiData.bAimTime > 0 && pSoldier->bActionPoints < m_BestAttack.ubAPCost + sActualAimAP + sReserveAP)
	{
		pSoldier->aiData.bAimTime--;
		sActualAimAP = CalcAPCostForAiming(pSoldier, m_BestAttack.sTarget, (INT8)pSoldier->aiData.bAimTime);
		DebugAI(AI_MSG_INFO, pSoldier, String("Lower aim to %d to allow reserving AP, new Aim AP cost=%d", pSoldier->aiData.bAimTime, sActualAimAP));
	}

	// sevenfm: check to allow autofire depending on number of bullets left
	if (!fExtraClip &&
		!Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].NoSemiAuto)
	{
		// find remaining ammo
		UINT16 ubAmmo = pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft;

		// if more than 20 bullets left - any CTH
		// 10 bullets left - 50% CTH
		// 2 bullets left - 90% CTH
		if (100 - ubAmmo * 5 > m_BestAttack.ubChanceToReallyHit)
		{
			fAllowAutofire = FALSE;
			DebugAI(AI_MSG_INFO, pSoldier, String("Skip autofire, remaining ammo %d", ubAmmo));

			// allow 30% chance for aggressive soldiers to autofire
			if (pSoldier->aiData.bAttitude == AGGRESSIVE &&
				PreRandom(100) < 30)
			{
				fAllowAutofire = TRUE;
				DebugAI(AI_MSG_INFO, pSoldier, String("Allow autofire for aggressive"));
			}
		}
	}

	// sevenfm: possibly skip autofire completely if not enough AP to reserve for crouching/cover
	if (m_BestAttack.ubStance != ANIM_PRONE &&
		!pSoldier->RushAttackAdvance() &&
		pSoldier->bActionPoints <= m_BestAttack.ubAPCost + sActualAimAP + GetAPsProne(pSoldier, TRUE) &&
		PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) > TACTICAL_RANGE / 4 &&
		m_BestAttack.ubChanceToReallyHit < 10 * SoldierDifficultyLevel(pSoldier) &&
		!Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].NoSemiAuto)
	{
		fAllowAutofire = FALSE;
		DebugAI(AI_MSG_INFO, pSoldier, String("Not enough AP to go prone after shot - skip autofire"));
	}

	// skip autofire if have big chance of friendly fire
	if (Random(100) < m_BestShot.ubFriendlyFireChance &&
		//!CheckSuppressionDirection(pSoldier, BestAttack.sTarget, BestAttack.bTargetLevel) &&
		!Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].NoSemiAuto)
	{
		fAllowAutofire = FALSE;
		DebugAI(AI_MSG_INFO, pSoldier, String("Skip autofire, chance of friendly fire %d", m_BestShot.ubFriendlyFireChance));
	}

	//////////////////////////////////////////////////////////////////////////
	// IF ENOUGH APs TO BURST, RANDOM CHANCE OF DOING SO
	//////////////////////////////////////////////////////////////////////////

	if (IsGunBurstCapable( &pSoldier->inv[m_BestAttack.bWeaponIn], FALSE, pSoldier ) &&
		fAllowAutofire &&	// sevenfm: limit autofire when low on ammo
		!(Menptr[m_BestShot.ubOpponent].stats.bLife < OKLIFE) && // don't burst at downed targets
		pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft > 1 )
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("enough APs to burst, random chance of doing so"));

		ubBurstAPs = CalcAPsToBurst( pSoldier->CalcActionPoints(), &(pSoldier->inv[m_BestAttack.bWeaponIn]), pSoldier );

		// HEADROCK HAM 3.6: Use Actual Aiming Time.
		// sevenfm: reserve APs when in dangerous place
		if (pSoldier->bActionPoints >= m_BestAttack.ubAPCost + sActualAimAP + ubBurstAPs + sReserveAP)
		{
			// Base chance of bursting is 25% if best shot was +0 aim, down to 8% at +4
			iChance = (25 / max((m_BestAttack.ubAimTime + 1), 1));
			switch (pSoldier->aiData.bAttitude)
			{
			case DEFENSIVE:		iChance += -5; break;
			case BRAVESOLO:		iChance += 5; break;
			case BRAVEAID:		iChance += 5; break;
			case CUNNINGSOLO:	iChance += 0; break;
			case CUNNINGAID:	iChance += 0; break;
			case AGGRESSIVE:	iChance += 10; break;
			case ATTACKSLAYONLY:iChance += 30; break;
			}

			// SANDRO: more likely to burst when firing from hip
			if (m_BestAttack.bScopeMode == USE_ALT_WEAPON_HOLD && Item[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].twohanded)
				iChance += 40;

			// CHRISL: Changed from a simple flag to two externalized values for more modder control over AI suppression
			if (GetMagSize(&pSoldier->inv[m_BestAttack.bWeaponIn], 0) >= gGameExternalOptions.ubAISuppressionMinimumMagSize &&
				pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft >= gGameExternalOptions.ubAISuppressionMinimumAmmo)
				iChance += 20;

			// increase chance based on proximity and difficulty of enemy
			if (PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) < 15)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("check chance to burst"));
				iChance += (15 - PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget)) * (1 + SoldierDifficultyLevel(pSoldier));
				if (pSoldier->aiData.bAttitude == ATTACKSLAYONLY)
				{
					// increase it more!
					iChance += 5 * (15 - PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget));
				}
			}

			if (pSoldier->RushAttackAdvance())
			{
				iChance *= 20;
			}

			// HEADROCK HAM 3.6: due to the "else", this part of the formula is NEVER hit. Removing.
			//else if (PythSpacesAway( pSoldier->sGridNo, BestAttack.sTarget ) < 10 && gGameOptions.ubDifficultyLevel > DIF_LEVEL_EASY )
			if (PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) < 10 && gGameOptions.ubDifficultyLevel > DIF_LEVEL_EASY)
			{
				iChance += 100;
			}

			if ( (INT32) PreRandom( 100 ) < iChance)
			{
				m_BestAttack.ubAPCost += ubBurstAPs + sActualAimAP;//dnl ch58 130913
				// check for spread burst possibilities
				/*if (pSoldier->aiData.bAttitude != ATTACKSLAYONLY)
				{
					CalcSpreadBurst( pSoldier, m_BestAttack.sTarget, m_BestAttack.bTargetLevel );
				}*/
				
				pSoldier->bDoBurst = 1;
				pSoldier->bDoAutofire = 0;
			}
		}
	}

	if (IsGunAutofireCapable( &pSoldier->inv[m_BestAttack.bWeaponIn] ) &&
		fAllowAutofire &&	// sevenfm: limit autofire when low on ammo
		//!(Menptr[BestShot.ubOpponent].stats.bLife < OKLIFE) && // don't burst at downed targets
		(( pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft > 1 && !pSoldier->bDoBurst ) || Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].NoSemiAuto) )
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("enough APs to autofire, random chance of doing so"));
		
		BOOLEAN fAddBullets;
		do
		{
			fAddBullets = FALSE;
			FLOAT dTotalRecoil = 0.0f;
			pSoldier->bDoAutofire = 0;

			UINT8 ubMinAuto = 2;
			if (PythSpacesAway(pSoldier->sGridNo, m_BestShot.sTarget) > DAY_VISION_RANGE || AnyCoverAtSpot(pSoldier, pSoldier->sGridNo) || pSoldier->aiData.bUnderFire)
			{
				ubMinAuto++;
			}

			INT8 bAmmoSlot = FindAmmoToReload(pSoldier, m_BestShot.bWeaponIn, NO_SLOT);

			if (UsingNewCTHSystem())
			{
				// sevenfm_AI: reuse per-volley equipment recoil estimate (1dot13 b449e98a7)
				const AIRecoilEstimate recoil(pSoldier, &(pSoldier->inv[m_BestShot.bWeaponIn]));
				do
				{
					pSoldier->bDoAutofire++;
					dTotalRecoil += recoil.ForShot(pSoldier->bDoAutofire);
					ubBurstAPs = CalcAPsToAutofire(pSoldier->CalcActionPoints(), &(pSoldier->inv[m_BestShot.bWeaponIn]), pSoldier->bDoAutofire, pSoldier);
				} while (pSoldier->bActionPoints >= m_BestShot.ubAPCost + ubBurstAPs + sActualAimAP + sReserveAP &&
					pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft >= pSoldier->bDoAutofire &&
					(pSoldier->bDoAutofire < 3 || !gGameExternalOptions.fWeaponOverheating || GetGunOverheatDisplayPercentage(&pSoldier->inv[m_BestAttack.bWeaponIn]) < 1.0f) &&	// check overheated gun
					(dTotalRecoil <= 10.0f || 
					MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO) ||
					pSoldier->RushAttackPrepare() ||
					m_fAnyCover && Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].ubWeaponType == GUN_LMG ||
					pSoldier->bDoAutofire < ubMinAuto));//dnl ch64 260813 pSoldier->ubAttackingHand is wrong because decision is to use BestAttack.bWeaponIn
			}
			else
			{
				do
				{
					pSoldier->bDoAutofire++;
					ubBurstAPs = CalcAPsToAutofire(pSoldier->CalcActionPoints(), &(pSoldier->inv[m_BestAttack.bWeaponIn]), pSoldier->bDoAutofire, pSoldier);
				} while (pSoldier->bActionPoints >= m_BestAttack.ubAPCost + ubBurstAPs + sActualAimAP + sReserveAP &&
					pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft >= pSoldier->bDoAutofire &&
					(pSoldier->bDoAutofire < 3 || !gGameExternalOptions.fWeaponOverheating || GetGunOverheatDisplayPercentage(&pSoldier->inv[m_BestAttack.bWeaponIn]) < 1.0f) &&	// check overheated gun
					// sevenfm limit max auto penalty if target has shock (suppressed)
					(GetAutoPenalty(pSoldier, &pSoldier->inv[m_BestAttack.bWeaponIn], gAnimControl[pSoldier->usAnimState].ubEndHeight == ANIM_PRONE) * pSoldier->bDoAutofire <= max(m_BestAttack.ubChanceToReallyHit, 40 + 80 / (2 + MercPtrs[m_BestAttack.ubOpponent]->aiData.bShock)) || 
					pSoldier->bDoAutofire < ubMinAuto ||
					MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO) ||
					pSoldier->RushAttackPrepare() ||
					m_fAnyCover && Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].ubWeaponType == GUN_LMG ||
					m_fAnyCover && bAmmoSlot != NO_SLOT));
			}

			pSoldier->bDoAutofire--;

			DebugAI(AI_MSG_INFO, pSoldier, String("possible bDoAutofire %d bAimTime %d", pSoldier->bDoAutofire, pSoldier->aiData.bAimTime));

			sAimTimeNoBurst = pSoldier->aiData.bAimTime;
			//dnl ch69 130913 let try increase autofire rate for aim cost
			// sevenfm: prefer bullets over aim (for suppression) only when soldier is under fire or has AGGRESSIVE attitude
			if (//!UsingNewCTHSystem() &&
				pSoldier->bDoAutofire < 5 &&
				pSoldier->aiData.bAimTime > 0 &&
				fExtraClip &&						
				(!gGameExternalOptions.fWeaponOverheating || GetGunOverheatDisplayPercentage(&pSoldier->inv[m_BestAttack.bWeaponIn]) < 1.0f) &&	// check overheated gun
				!HAS_SKILL_TRAIT(pSoldier, SNIPER_NT) &&
				m_BestAttack.ubFriendlyFireChance <= MIN_CHANCE_TO_ACCIDENTALLY_HIT_SOMEONE &&
				m_BestAttack.ubChanceToReallyHit < 25 &&
				Chance(100 - 4 * m_BestAttack.ubChanceToReallyHit) &&
				m_BestAttack.ubOpponent != NOBODY &&
				Chance(100 - MercPtrs[m_BestAttack.ubOpponent]->ShockLevelPercent()) &&
				Chance(AISuppressionEffectiveness()) &&
				!MercPtrs[m_BestAttack.ubOpponent]->IsCowering() &&
				(pSoldier->aiData.bUnderFire || pSoldier->aiData.bAttitude == AGGRESSIVE || pSoldier->RushAttackAdvance() || MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO)) &&
				pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft >= 3 &&
				(CheckSuppressionDirection(pSoldier, m_BestAttack.sTarget, m_BestAttack.bTargetLevel) || pSoldier->RushAttackAdvance() || MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO)))
			{
				pSoldier->aiData.bAimTime--;
				sActualAimAP = CalcAPCostForAiming(pSoldier, m_BestAttack.sTarget, (INT8)pSoldier->aiData.bAimTime);
				fAddBullets = TRUE;
			}

			DebugAI(AI_MSG_INFO, pSoldier, String("bDoAutofire %d bAimTime %d sActualAimAP %d", pSoldier->bDoAutofire, pSoldier->aiData.bAimTime, sActualAimAP));
		} 
		while (fAddBullets);

		if (pSoldier->bDoAutofire > 0)
		{
			ubBurstAPs = CalcAPsToAutofire( pSoldier->CalcActionPoints(), &(pSoldier->inv[m_BestAttack.bWeaponIn]), pSoldier->bDoAutofire, pSoldier );

			// sevenfm: reserve APs when in dangerous place
			if (pSoldier->bActionPoints >= m_BestAttack.ubAPCost + sActualAimAP + ubBurstAPs + sReserveAP )
			{
				// Base chance of bursting is 25% if best shot was +0 aim, down to 8% at +4
				iChance = (100 / max((m_BestAttack.ubAimTime + 1), 1));
				switch (pSoldier->aiData.bAttitude)
				{
				case DEFENSIVE:		iChance += -5; break;
				case BRAVESOLO:		iChance += 5; break;
				case BRAVEAID:		iChance += 5; break;
				case CUNNINGSOLO:	iChance += 0; break;
				case CUNNINGAID:	iChance += 0; break;
				case AGGRESSIVE:	iChance += 10; break;
				case ATTACKSLAYONLY:iChance += 30; break;
				}

				// SANDRO: more likely to burst when firing from hip
				if (m_BestAttack.bScopeMode == USE_ALT_WEAPON_HOLD && Item[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].twohanded)
					iChance += 40;

				// CHRISL: Changed from a simple flag to two externalized values for more modder control over AI suppression
				if (GetMagSize(&pSoldier->inv[m_BestAttack.bWeaponIn], 0) >= gGameExternalOptions.ubAISuppressionMinimumMagSize &&
					pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft >= gGameExternalOptions.ubAISuppressionMinimumAmmo)
					iChance += 30;

				if (m_bInGas)
					iChance += 50; //Madd: extra chance of going nuts and autofiring if stuck in gas

				// increase chance based on proximity and difficulty of enemy
				if (PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) < 15)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("check chance to autofire"));
					iChance += (15 - PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget)) * (1 + SoldierDifficultyLevel(pSoldier));
					if (pSoldier->aiData.bAttitude == ATTACKSLAYONLY)
					{
						// increase it more!
						iChance += 5 * (15 - PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget));
					}
				}

				if (pSoldier->RushAttackAdvance())
				{
					iChance += 20;
				}

				if (MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO))
				{
					iChance += 20;
				}

				// HEADROCK HAM 3.6: Forcing enemies to autofire at close range if possible, similar to forced burst (see above)
				if (PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) < 10 && gGameOptions.ubDifficultyLevel > DIF_LEVEL_EASY)
				{
					iChance += 100;
				}

				DebugAI(AI_MSG_INFO, pSoldier, String("autofire chance %d", iChance));

				if (Chance(iChance) || Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].NoSemiAuto)
				{
					//dnl ch69 140913 return aiming for autofire with halfautofire fix
					// decided to use autofire, determine if use half burst
					pSoldier->bDoBurst = 1;
					INT16 ubHalfBurstAPs = 0;

					if(pSoldier->inv[m_BestAttack.bWeaponIn][0]->data.gun.ubGunShotsLeft < 4)
					{								
						iChance = 0;
						DebugAI(AI_MSG_INFO, pSoldier, String("not enough ammo for 2 short burst"));
					}
					else
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("have enough ammo for 2 short bursts"));
						iChance = m_BestAttack.ubChanceToReallyHit / 2;
						ubHalfBurstAPs = CalcAPsToAutofire(pSoldier->CalcActionPoints(), &pSoldier->inv[m_BestAttack.bWeaponIn], 2, pSoldier);

						if (Weapon[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].NoSemiAuto || pSoldier->aiData.bOppCnt > 1 || !m_fAnyCover || !CheckSuppressionDirection(pSoldier, m_BestAttack.sTarget, m_BestAttack.bTargetLevel))
						{
							iChance += (100 - iChance) / 2;
						}
						// reduce chance when in high shock
						iChance = iChance * (100 - pSoldier->ShockLevelPercent()) / 100;
						DebugAI(AI_MSG_INFO, pSoldier, String("short autofire chance = %d", iChance));
					}

					// sevenfm: limit autofire if there's a chance to hit friends with autofire
					if (pSoldier->bActionPoints >= 2 * (m_BestAttack.ubAPCost + ubHalfBurstAPs + sActualAimAP) + sReserveAP &&
						!pSoldier->RushAttackAdvance() &&
						!MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO) &&
						Chance(iChance))
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("decided to use short autofire"));
						pSoldier->bDoAutofire = 2;
						m_BestAttack.ubAPCost += ubHalfBurstAPs + sActualAimAP;
					}
					else
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("decided to use autofire"));
						m_BestAttack.ubAPCost += ubBurstAPs + sActualAimAP;
					}
				}
				else
				{
					pSoldier->aiData.bAimTime = sAimTimeNoBurst;
					pSoldier->bDoAutofire = 0;
					pSoldier->bDoBurst = 0;
				}
			}
		}
	}
}

void LegacyDecideBlack::ChooseBlackGunShotLocation()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Decide shot location]"));
	// sevenfm: dynamically decide shot location
	if ( m_BestAttack.ubOpponent != NOBODY )
	{
		UINT32	uiRoll;
		UINT8	ubChanceLegs = 0;
		UINT8	ubChanceHead = 0;
		INT16	sDistance = PythSpacesAway(pSoldier->sGridNo, MercPtrs[m_BestAttack.ubOpponent]->sGridNo);
		UINT8	ubRealCTH = (UINT8)m_BestAttack.ubChanceToReallyHit;
		UINT32	uiCTGT_Legs, uiCTGT_Torso, uiCTGT_Head;					

		uiCTGT_Legs = SoldierToSoldierBodyPartChanceToGetThrough( pSoldier, MercPtrs[m_BestAttack.ubOpponent], AIM_SHOT_LEGS );
		uiCTGT_Torso = SoldierToSoldierBodyPartChanceToGetThrough( pSoldier, MercPtrs[m_BestAttack.ubOpponent], AIM_SHOT_TORSO );
		uiCTGT_Head = SoldierToSoldierBodyPartChanceToGetThrough( pSoldier, MercPtrs[m_BestAttack.ubOpponent], AIM_SHOT_HEAD );

		// check legs/head only if target is not prone
		if( gAnimControl[ MercPtrs[m_BestAttack.ubOpponent]->usAnimState ].ubEndHeight != ANIM_PRONE )
		{
			// check if leg shot is possible
			// only shoot at legs for standing opponents as they can fall then
			// only for human bodytypes
			if (uiCTGT_Legs > 0 && 
				(sDistance < TACTICAL_RANGE || AIRoleSniper(pSoldier)) &&
				MercPtrs[m_BestAttack.ubOpponent]->AnimEndHeight() >= ANIM_CROUCH &&
				MercPtrs[m_BestAttack.ubOpponent]->IsMercBodyType())
			{
				// basic chance to shoot legs
				ubChanceLegs = 15;

				// more often when running
				if(pSoldier->AnimMovementMode() == RUNNING)
				{
					ubChanceLegs += 15;
				}

				// don't shoot legs at close distance
				if( sDistance < TACTICAL_RANGE / 2 )
				{
					ubChanceLegs = ubChanceLegs * sDistance / (TACTICAL_RANGE / 2);
				}
				// when using NCTH system, shoot legs more often
				else if (UsingNewCTHSystem() && (pSoldier->bDoBurst > 0 || pSoldier->bDoAutofire > 0))
				{
					ubChanceLegs += 15;
				}

				// shoot legs more often against melee opponents
				if ((MercPtrs[m_BestAttack.ubOpponent]->IsZombie() || !AICheckHasGun(MercPtrs[m_BestAttack.ubOpponent])) && sDistance > TACTICAL_RANGE / 2)
				{
					ubChanceLegs += 30;
				}

				// don't waste bullets shooting at legs with low CTH
				//ubChanceLegs = ubChanceLegs * ubRealCTH / 100;
				ubChanceLegs = ubChanceLegs * (100 + ubRealCTH) / 200;
			}

			// check if head shot is possible
			if( uiCTGT_Head > 0 )
			{
				// basic chance to shoot head
				ubChanceHead = 5;

				// snipers shoot at heads more often
				if (HAS_SKILL_TRAIT(pSoldier, SNIPER_NT))
				{
					ubChanceHead += 10 * NUM_SKILL_TRAITS( pSoldier, SNIPER_NT );
				}

				// if we just hit our enemy, aim at head if have good CTH
				if( pSoldier->sLastTarget == m_BestAttack.sTarget && pSoldier->LastAttackHit() )
				{
					ubChanceHead += ubRealCTH / 4;
				}

				if (MercPtrs[m_BestAttack.ubOpponent]->IsZombie())
				{
					if (gGameExternalOptions.fZombieOnlyHeadshotsWork)
						ubChanceHead += 50;
					else if (gGameExternalOptions.fZombieOnlyHeadShotsPermanentlyKill)
						ubChanceHead += 25;
				}

				// if shooting at tank - try turret
				if (MercPtrs[m_BestAttack.ubOpponent]->IsTank())
				{
					ubChanceHead += 25;
				}

				// don't waste bullets shooting at heads with low CTH
				ubChanceHead = ubChanceHead * (100 + ubRealCTH) / 200;
			}
		}					

		// randomly decide hit location
		uiRoll = PreRandom( 100 );					

		if (uiRoll < ubChanceLegs)
		{
			pSoldier->bAimShotLocation = AIM_SHOT_LEGS;
			DebugAI( AI_MSG_INFO, pSoldier, String("decided to shoot at legs"));
		}
		else if ((INT32)uiRoll > 100 - min(100, ubChanceHead) &&
			!(pSoldier->IsMaleBodyType() && MercPtrs[m_BestAttack.ubOpponent]->HasStunningLooks() && PersonalSeenKnowledge(pSoldier, m_BestAttack.ubOpponent)))
		{
			pSoldier->bAimShotLocation = AIM_SHOT_HEAD;
			DebugAI( AI_MSG_INFO, pSoldier, String("decided to shoot at head"));
		}
		else
		{
			pSoldier->bAimShotLocation = AIM_SHOT_TORSO;
			DebugAI( AI_MSG_INFO, pSoldier, String("decided to shoot at torso"));
		}

		// maybe switch to torso
		if (pSoldier->bAimShotLocation == AIM_SHOT_LEGS &&
			uiCTGT_Torso > uiCTGT_Legs * 4)
		{
			pSoldier->bAimShotLocation = AIM_SHOT_TORSO;
			DebugAI( AI_MSG_INFO, pSoldier, String("switch from legs to torso"));
		}
		// maybe switch to head (check that target is not prone)
		if (pSoldier->bAimShotLocation == AIM_SHOT_TORSO &&
			uiCTGT_Head > uiCTGT_Torso * 4 &&
			MercPtrs[m_BestAttack.ubOpponent]->AnimEndHeight() != ANIM_PRONE &&
			!(pSoldier->IsMaleBodyType() && MercPtrs[m_BestAttack.ubOpponent]->HasStunningLooks() && PersonalSeenKnowledge(pSoldier, m_BestAttack.ubOpponent)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("switch from torso to head"));
			pSoldier->bAimShotLocation = AIM_SHOT_HEAD;
		}

		// zombies: only headshots work
		if (MercPtrs[m_BestAttack.ubOpponent]->IsZombie() && 
			MercPtrs[m_BestAttack.ubOpponent]->AnimEndHeight() != ANIM_PRONE &&
			gGameExternalOptions.fZombieOnlyHeadshotsWork &&
			uiCTGT_Head > 0)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("zombie: only headshots work"));
			pSoldier->bAimShotLocation = AIM_SHOT_HEAD;
		}

		// always aim at head for swimming target
		if (MercPtrs[m_BestAttack.ubOpponent]->IsMercBodyType() &&
			MercPtrs[m_BestAttack.ubOpponent]->MercInDeepWater())
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("swimming target, aim at head"));
			pSoldier->bAimShotLocation = AIM_SHOT_HEAD;
		}
	}
}

BOOLEAN LegacyDecideBlack::TryPreShotPositioningAndFlashlight()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Take cover before shooting]"));
	//ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"[%d] check advance AP=%d AP to shoot=%d", pSoldier->ubID, pSoldier->bActionPoints, BestAttack.ubAPCost);

	BOOLEAN fTargetUnconscious = FALSE;
	if( m_BestAttack.ubOpponent != NOBODY &&
		(MercPtrs[m_BestAttack.ubOpponent]->IsCowering() ||
		MercPtrs[m_BestAttack.ubOpponent]->bBreathCollapsed ||
		MercPtrs[m_BestAttack.ubOpponent]->bCollapsed ||
		MercPtrs[m_BestAttack.ubOpponent]->stats.bLife < OKLIFE) )
	{
		fTargetUnconscious = TRUE;
	}

	// check if soldier can find better position before firing
	if(	!TileIsOutOfBounds(m_BestAttack.sTarget) &&
		m_BestAttack.ubOpponent != NOBODY &&
		m_ubCanMove &&
		!m_fStopMovement &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		//!pSoldier->SkipCoverCheck() &&
		//pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		//pSoldier->bActionPoints > BestAttack.ubAPCost + APBPConstants[MAX_AP_CARRIED] &&
		pSoldier->bActionPoints > (INT8)(MinAPsToAttack(pSoldier, m_BestAttack.sTarget, ADDTURNCOST, 0, TRUE) + APBPConstants[AP_MAXIMUM] / 5) &&
		//(gAnimControl[ pSoldier->usAnimState ].ubEndHeight >= ANIM_CROUCH || pSoldier->aiData.bShock == 0) &&
		(	m_fOvercrowded ||
			pSoldier->RushAttackAdvance() ||
			PythSpacesAway( pSoldier->sGridNo, m_BestAttack.sTarget ) > m_usAttackRange / CELL_X_SIZE ||
			pSoldier->LastAttackHit() ||
			fTargetUnconscious ||
			pSoldier->aiData.bUnderFire ||
			!m_fAnyCover ||
			!TileIsOutOfBounds(m_sClosestOpponent) && PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < DAY_VISION_RANGE / 2) )
	{
		INT32	iShootCoverPercentBetter;
		//INT8	bReserveAP = (INT8) (MinAPsToAttack( pSoldier, BestAttack.sTarget, ADDTURNCOST, BestAttack.ubAimTime, TRUE ) + GetAPsCrouch( pSoldier, TRUE) + GetAPsToLook(pSoldier));
		INT8	bReserveAP = (INT8) (MinAPsToAttack( pSoldier, m_BestAttack.sTarget, ADDTURNCOST, 0, TRUE ) + APBPConstants[MAX_AP_CARRIED]);
		
		DebugAI( AI_MSG_INFO, pSoldier, String("Search cover reserving %d AP, target soldier %d, CTH %d", bReserveAP, m_BestAttack.ubOpponent, m_BestAttack.ubChanceToReallyHit));

		// check LOS only if we see enemy currently, otherwise find generally better position
		/*if( pSoldier->aiData.bOppList[m_BestAttack.ubOpponent] == SEEN_CURRENTLY )
			pSoldier->aiData.usActionData = FindBestNearbyCover(pSoldier, &iShootCoverPercentBetter, bReserveAP, m_BestAttack.ubOpponent);
		else
			pSoldier->aiData.usActionData = FindBestNearbyCover(pSoldier, &iShootCoverPercentBetter, bReserveAP);*/

		// find location where we can see any enemy
		pSoldier->aiData.usActionData = FindBestNearbyCover(pSoldier, &iShootCoverPercentBetter, bReserveAP, TRUE);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("Found cover spot %d  PercentBetter %d", pSoldier->aiData.usActionData, iShootCoverPercentBetter));
			//ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"[%d] found cover %d percent better %d cth %d", pSoldier->ubID, pSoldier->aiData.usActionData, iShootCoverPercentBetter, BestAttack.ubChanceToReallyHit);
		}
		//pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier, sBestShootCover, bReserveAP, AI_ACTION_GET_CLOSER, 0 );

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData) &&
			!Water(pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) &&
			(iShootCoverPercentBetter > m_BestAttack.ubChanceToReallyHit || 
			!m_fAnyCover && AnyCoverAtSpot(pSoldier, pSoldier->aiData.usActionData)))
		{
			//ScreenMsg(FONT_MCOLOR_LTBLUE, MSG_INTERFACE, L"[%d] advance to %d reserving %d AP", pSoldier->ubID, pSoldier->aiData.usActionData, bReserveAP);
			//BeginMultiPurposeLocator(pSoldier->aiData.usActionData, pSoldier->pathing.bLevel, FALSE);

			// alt movement mode
			if (DecideCoverReverse(pSoldier, m_sClosestThreat, m_bClosestThreatLevel))
				return TRUE;

			DebugAI( AI_MSG_INFO, pSoldier, String("Take cover before shooting to %d reserving %d AP", pSoldier->aiData.usActionData, bReserveAP));
			pSoldier->aiData.bAction = AI_ACTION_TAKE_COVER;
			return TRUE;
		}
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Get closer before shooting]"));

	// get closer to enemy before shooting
	// only if we see this enemy currently
	if(	!TileIsOutOfBounds(m_BestAttack.sTarget) &&
		m_BestAttack.ubOpponent != NOBODY &&
		pSoldier->aiData.bOppList[m_BestAttack.ubOpponent] == SEEN_CURRENTLY &&
		m_ubCanMove &&
		!m_fStopMovement &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		//pSoldier->bActionPoints > BestAttack.ubAPCost + APBPConstants[MAX_AP_CARRIED] &&
		pSoldier->bActionPoints > (INT8) (MinAPsToAttack( pSoldier, m_BestAttack.sTarget, ADDTURNCOST, 0, TRUE ) + APBPConstants[AP_MAXIMUM] / 5) &&
		!pSoldier->aiData.bUnderFire &&
		//!AICheckUnderAttack(pSoldier, pSoldier->sGridNo, TRUE) &&
		//(gAnimControl[ pSoldier->usAnimState ].ubEndHeight >= ANIM_CROUCH || pSoldier->aiData.bShock == 0) &&
		pSoldier->aiData.bOrders > ONGUARD &&
		!AIRoleSniper(pSoldier) &&
		!AIRoleCommander(pSoldier) &&
		!AIRoleMachinegunner(pSoldier) &&
		!AIRoleMortarOperator(pSoldier) &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		//(!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE) || fTargetUnconscious) &&
		(!m_fAnyCover || fTargetUnconscious || pSoldier->RushAttackAdvance()) &&
		RangeChangeDesire(pSoldier) >= 3 &&
		// sevenfm: increased to 10-40 depending on target shock
		m_BestAttack.ubChanceToReallyHit < 10 + MercPtrs[m_BestAttack.ubOpponent]->aiData.bShock + 20 * pSoldier->RushAttackAdvance() &&
		(Chance((100 - m_BestAttack.ubChanceToReallyHit) * (100 - m_BestAttack.ubChanceToReallyHit) / 100) || pSoldier->RushAttackAdvance() || fTargetUnconscious) &&
		// advance when target is cowering or collapsed or CTH is very low
		(	m_fOvercrowded ||
			m_BestAttack.ubChanceToReallyHit == 1 ||
			pSoldier->RushAttackAdvance() ||
			CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 4) > CountSeenEnemiesLastTurn(pSoldier) ||
			AICheckWeOutnumber(pSoldier, MercPtrs[m_BestAttack.ubOpponent]->sGridNo) ||
			PythSpacesAway( pSoldier->sGridNo, m_BestAttack.sTarget ) > m_usAttackRange / (CELL_X_SIZE) ||
			pSoldier->LastAttackHit() ||
			fTargetUnconscious ) &&
		pSoldier->aiData.bOppCnt <= 5 - SoldierDifficultyLevel(pSoldier) + CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 2))
		//usRange / (CELL_X_SIZE) < DAY_VISION_RANGE )
	{
		//INT8 bReserveAP = (INT8) (MinAPsToAttack( pSoldier, BestAttack.sTarget, ADDTURNCOST, BestAttack.ubAimTime, TRUE ) + GetAPsCrouch( pSoldier, TRUE) + GetAPsToLook(pSoldier));
		INT8 bReserveAP = (INT8)(MinAPsToAttack(pSoldier, m_BestAttack.sTarget, ADDTURNCOST, 0, TRUE) + APBPConstants[AP_MAXIMUM] / 5);
		
		DebugAI( AI_MSG_TOPIC, pSoldier, String("search get closer spot, reserve %d AP, target soldier %d, CTH %d", bReserveAP, m_BestAttack.ubOpponent, m_BestAttack.ubChanceToReallyHit));

		pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier, m_BestAttack.sTarget, bReserveAP, AI_ACTION_GET_CLOSER, 0 );
		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("Found get closer spot %d", pSoldier->aiData.usActionData));
			//ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"[%d] found advance spot %d cth %d", pSoldier->ubID, pSoldier->aiData.usActionData, BestAttack.ubChanceToReallyHit);
		}

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData) &&
			!Water(pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) &&
			!InGas(pSoldier, pSoldier->aiData.usActionData) &&
			PythSpacesAway(pSoldier->aiData.usActionData, m_BestAttack.sTarget) < PythSpacesAway(pSoldier->sGridNo, m_BestAttack.sTarget) &&
			LOS_SoldierPos(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel, ANIM_STAND, MercPtrs[m_BestAttack.ubOpponent], m_BestAttack.sTarget, m_BestAttack.bTargetLevel, MercPtrs[m_BestAttack.ubOpponent]->AnimEndHeight(), LOS_NORMAL, CALC_FROM_ALL_DIRS) &&
			(m_fOvercrowded && CountNearbyFriends(pSoldier, pSoldier->aiData.usActionData, DAY_VISION_RANGE / 4) < CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 4) ||
			pSoldier->RushAttackAdvance() ||
			fTargetUnconscious && m_BestAttack.ubChanceToReallyHit == 1 && m_usAttackRange / CELL_X_SIZE < TACTICAL_RANGE / 2 && PythSpacesAway(pSoldier->aiData.usActionData, m_BestAttack.sTarget) < m_usAttackRange / (CELL_X_SIZE) ||
			AnyCoverAtSpot(pSoldier, pSoldier->aiData.usActionData, FALSE) ||
			!EnemyCanAttackSpot(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel)))
			//SoldierAtGridNoToSoldierLineOfSightTest( pSoldier, pSoldier->aiData.usActionData, BestAttack.ubOpponent ) )
			//LOS( pSoldier->aiData.usActionData, pSoldier->pathing.bLevel, BestAttack.sTarget, BestAttack.bTargetLevel, CALC_FROM_ALL_DIRS ) )
		{
			//ScreenMsg(FONT_LTGREEN, MSG_INTERFACE, L"[%d] Get closer to %d reserving %d AP", pSoldier->ubID, pSoldier->aiData.usActionData, bReserveAP);
			//BeginMultiPurposeLocator(pSoldier->aiData.usActionData, pSoldier->pathing.bLevel, FALSE);

			DebugAI( AI_MSG_INFO, pSoldier, String("Get closer before shooting to %d reserving %d AP", pSoldier->aiData.usActionData, bReserveAP));
			pSoldier->aiData.bAction = AI_ACTION_GET_CLOSER;
			return TRUE;
		}
	}

	// check to turn on flashlight before shooting
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Black flashlight]"));

	if(	!TileIsOutOfBounds(m_BestAttack.sTarget) &&
		m_BestAttack.ubOpponent != NOBODY &&
		!pSoldier->aiData.bUnderFire &&
		pSoldier->stats.bLife == pSoldier->stats.bLifeMax &&
		//pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE &&
		pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->bActionPoints > (INT8) (MinAPsToAttack( pSoldier, m_BestAttack.sTarget, ADDTURNCOST, 0, TRUE ) + GetAPsToUseFlashlight()) &&
		//gAnimControl[ pSoldier->usAnimState ].ubEndHeight > ANIM_PRONE &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_FLASHLIGHT) &&
		pSoldier->ubDirection == AIDirection( pSoldier->sGridNo, m_BestAttack.sTarget) &&
		m_BestAttack.bTargetLevel == 0 &&
		!InLightAtNight(m_BestAttack.sTarget, m_BestAttack.bTargetLevel) &&
		AIUseFlashlightCondition(pSoldier, AIDirection( pSoldier->sGridNo, m_BestAttack.sTarget)) &&
		Chance(100 - 100 / (1 + SoldierDifficultyLevel(pSoldier))) &&
		// sevenfm_AI: early-exit queries
		AIQuery::HasFriendsPossiblySeeFlashlightOpponent(pSoldier, m_BestAttack.sTarget, m_BestAttack.bTargetLevel, m_BestAttack.ubOpponent) &&
		AIQuery::HasNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 2) &&
		(m_fAnyCover || AICheckWeOutnumber(pSoldier, m_BestAttack.sTarget) || AICheckSuccessfulAttack(pSoldier, TRUE)))
	{
		// turn on flashlight
		DebugAI( AI_MSG_INFO, pSoldier, String("activate flashlight"));
		pSoldier->aiData.bAction = AI_ACTION_SWITCH_FLASHLIGHT;
		return TRUE;
	}
	return FALSE;
}

BOOLEAN LegacyDecideBlack::PrepareBlackGunAttack( INT16 sAimTimeNoBurst, INT16 sActualAimAP )
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	ConfigureBlackGunBurstAndAutofire( sAimTimeNoBurst, sActualAimAP );
	ChooseBlackGunShotLocation();

	if ( !pSoldier->bDoBurst )
	{
		pSoldier->aiData.bAimTime = sAimTimeNoBurst;
		pSoldier->bDoBurst        = 0;
		pSoldier->bDoAutofire     = 0;
	}

	return TryPreShotPositioningAndFlashlight();
}

void LegacyDecideBlack::PrepareBlackMeleeOrThrowKnife()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	if ( m_ubBestAttackAction == AI_ACTION_THROW_KNIFE )
	{
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Prepare throwing knife]"));

		if (m_BestAttack.bWeaponIn != HANDPOS && gAnimControl[ pSoldier->usAnimState ].ubEndHeight == ANIM_STAND )
		{
			// we had better make sure we lower our gun first!
			if (WeaponReady(pSoldier) && 
				PickSoldierReadyAnimation(pSoldier, TRUE, FALSE) != INVALID_ANIMATION)
			{
				pSoldier->aiData.bAction = AI_ACTION_LOWER_GUN;
				pSoldier->aiData.usActionData = 0;

				// queue up attack for after we lower weapon if any
				pSoldier->aiData.bNextAction = AI_ACTION_THROW_KNIFE;
				pSoldier->aiData.usNextActionData = m_BestAttack.sTarget;
				pSoldier->aiData.bNextTargetLevel = m_BestAttack.bTargetLevel;
			}
			else
			{
				pSoldier->aiData.bAction = AI_ACTION_THROW_KNIFE;
				pSoldier->aiData.usActionData = m_BestAttack.sTarget;
				pSoldier->bTargetLevel = m_BestAttack.bTargetLevel;
			}
		}
	}
	else if (m_ubBestAttackAction == AI_ACTION_KNIFE_MOVE)
	{
		DebugAI( AI_MSG_TOPIC, pSoldier, String("[Prepare knife attack]"));

		// sevenfm: dynamically decide stab location
		if (m_BestAttack.ubOpponent != NOBODY && MercPtrs[m_BestAttack.ubOpponent] && MercPtrs[m_BestAttack.ubOpponent]->IsMercBodyType())
		{
			UINT32	uiRoll;
			UINT8	ubChanceHead = 0;
			UINT8	ubChanceLegs = 0;
			UINT8	ubRealCTH = (UINT8)m_BestAttack.ubChanceToReallyHit;

			// attack to head randomly
			if( gAnimControl[ MercPtrs[m_BestAttack.ubOpponent]->usAnimState ].ubEndHeight != ANIM_PRONE )
			{	
				ubChanceHead = 6 + EffectiveDexterity(pSoldier, FALSE) / 10;
				if (HAS_SKILL_TRAIT(pSoldier, MARTIAL_ARTS_NT))
				{
					ubChanceHead += 5 * NUM_SKILL_TRAITS(pSoldier, MARTIAL_ARTS_NT);
				}
				// bonus chance to attack head if opponent was hit this turn
				if (pSoldier->aiData.bLastAttackHit && MercPtrs[m_BestAttack.ubOpponent]->TakenHit())
				{
					ubChanceHead += ubRealCTH / 5;
				}
				ubChanceHead = ubChanceHead * 100 / (100 + MercPtrs[m_BestAttack.ubOpponent]->bBreath);
			}

			// randomly decide hit location
			uiRoll = PreRandom( 100 );

			if ((INT32)uiRoll > 100 - min(100, ubChanceHead) &&
				!(pSoldier->IsMaleBodyType() && MercPtrs[m_BestAttack.ubOpponent]->HasStunningLooks() && PersonalSeenKnowledge(pSoldier, m_BestAttack.ubOpponent)))
			{
				pSoldier->bAimShotLocation = AIM_SHOT_HEAD;
				DebugAI( AI_MSG_INFO, pSoldier, String("aim at head"));
			}
			else if ((INT32)uiRoll > 100 - min(100, ubChanceLegs))
			{
				pSoldier->bAimShotLocation = AIM_SHOT_LEGS;
				DebugAI(AI_MSG_INFO, pSoldier, String("aim at legs"));
			}
			else
			{
				pSoldier->bAimShotLocation = AIM_SHOT_TORSO;
				DebugAI( AI_MSG_INFO, pSoldier, String("aim at torso"));
			}
		}
	}
}

BOOLEAN LegacyDecideBlack::ExecuteSelectedBlackAttack()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;
	INT32 sCheckGridNo;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Prepare attack]") );

	pSoldier->aiData.bAimTime = m_BestAttack.ubAimTime;
	pSoldier->bScopeMode = m_BestAttack.bScopeMode;
	pSoldier->bDoBurst = 0;

	INT16 sAimTimeNoBurst = pSoldier->aiData.bAimTime;
	INT16 sActualAimAP = CalcAPCostForAiming( pSoldier, m_BestAttack.sTarget, (INT8)pSoldier->aiData.bAimTime );

	if ( m_ubBestAttackAction == AI_ACTION_FIRE_GUN )
	{
		if ( PrepareBlackGunAttack(sAimTimeNoBurst, sActualAimAP) )
			return TRUE;
	}
	else if ( m_ubBestAttackAction == AI_ACTION_THROW_KNIFE || m_ubBestAttackAction == AI_ACTION_KNIFE_MOVE )
	{
		PrepareBlackMeleeOrThrowKnife();
	}

	// OTHERWISE, JUST GO AHEAD & ATTACK!
	//////////////////////////////////////////////////////////////////////////
	DebugAI(AI_MSG_INFO, pSoldier, String("Attack!"));

	//dnl ch64 270813 must be as below RearrangePocket with FOREVER will screw already decided BURST or AUTOFIRE
	INT8 bDoBurst = pSoldier->bDoBurst;
	UINT8 bDoAutofire = pSoldier->bDoAutofire;
	// swap weapon to hand if necessary
	if (m_BestAttack.bWeaponIn != HANDPOS)
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("swap weapon into hand from %d", m_BestAttack.bWeaponIn));
		RearrangePocket(pSoldier, HANDPOS, m_BestAttack.bWeaponIn, FOREVER);
	}
	if (m_ubBestAttackAction == AI_ACTION_FIRE_GUN && bDoBurst == 1)//dnl ch64 270813
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("using burst/autofire"));

		pSoldier->bDoAutofire = bDoAutofire;
		pSoldier->bDoBurst = bDoBurst;
		if (bDoAutofire > 1)
			pSoldier->bWeaponMode = WM_AUTOFIRE;
		else
			pSoldier->bWeaponMode = WM_BURST;
	}

	DebugAI(AI_MSG_INFO, pSoldier, String("prepare attack at target %d level %d aim %d ap %d cth %d opponent %d", m_BestAttack.sTarget, m_BestAttack.bTargetLevel, m_BestAttack.ubAimTime, m_BestAttack.ubAPCost, m_BestAttack.ubChanceToReallyHit, m_BestAttack.ubOpponent));

	if (m_ubBestAttackAction == AI_ACTION_FIRE_GUN)
	{
		if (gAnimControl[pSoldier->usAnimState].ubEndHeight != m_BestAttack.ubStance  &&
			IsValidStance(pSoldier, m_BestAttack.ubStance))
		{
			pSoldier->aiData.bNextAction = AI_ACTION_FIRE_GUN;
			pSoldier->aiData.usNextActionData = m_BestAttack.sTarget;
			pSoldier->aiData.bNextTargetLevel = m_BestAttack.bTargetLevel;
			pSoldier->aiData.usActionData = m_BestAttack.ubStance;

			DebugAI(AI_MSG_INFO, pSoldier, String("Change stance before shooting"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
			return TRUE;
		}
		else
		{
			pSoldier->aiData.usActionData = m_BestAttack.sTarget;
			pSoldier->bTargetLevel = m_BestAttack.bTargetLevel;
			pSoldier->aiData.bAction = AI_ACTION_FIRE_GUN;
			return TRUE;
		}
	}
	else if (m_ubBestAttackAction == AI_ACTION_TOSS_PROJECTILE)
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("toss attack, disable burst/autofire"));
		pSoldier->bDoBurst = 0;
		pSoldier->bDoAutofire = 0;

		// if firing mortar make sure we have room
		if (Item[pSoldier->inv[m_BestAttack.bWeaponIn].usItem].mortar)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("using mortar, check room to deploy"));

			ubOpponentDir = AIDirection(pSoldier->sGridNo, m_BestAttack.sTarget);

			// Get new gridno!
			sCheckGridNo = NewGridNo(pSoldier->sGridNo, DirectionInc(ubOpponentDir));

			if (!OKFallDirection(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel, ubOpponentDir, pSoldier->usAnimState))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("no room to deploy mortar, check if we can move behind"));

				// try behind us, see if there's room to move back
				sCheckGridNo = NewGridNo(pSoldier->sGridNo, DirectionInc(gOppositeDirection[ubOpponentDir]));
				if (OKFallDirection(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel, gOppositeDirection[ubOpponentDir], pSoldier->usAnimState))
				{
					// sevenfm: check if we can reach this gridno
					BOOLEAN bReverse = FALSE;
					if (pSoldier->ubDirection == ubOpponentDir || pSoldier->ubDirection == gOneCDirection[ubOpponentDir] || pSoldier->ubDirection == gOneCCDirection[ubOpponentDir])
						bReverse = TRUE;
					INT32 iPathCost = EstimatePlotPath(pSoldier, sCheckGridNo, FALSE, FALSE, FALSE, DetermineMovementMode(pSoldier, AI_ACTION_GET_CLOSER), pSoldier->bStealthMode, bReverse, 0);
					if (iPathCost != 0 && iPathCost + m_BestAttack.ubAPCost + GetAPsToLook(pSoldier) + GetAPsCrouch(pSoldier, FALSE) <= pSoldier->bActionPoints)
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("moving backwards to have more room to deploy mortar, reverse mode: %d", bReverse));
						pSoldier->aiData.usActionData = sCheckGridNo;
						pSoldier->bReverse = bReverse;

						DebugAI(AI_MSG_INFO, pSoldier, String("prepare next action throw at spot %d level %d aimtime %d", m_BestAttack.sTarget, m_BestAttack.bTargetLevel, m_BestAttack.ubAimTime));

						pSoldier->aiData.usNextActionData = m_BestAttack.sTarget;
						pSoldier->aiData.bNextTargetLevel = m_BestAttack.bTargetLevel;
						pSoldier->aiData.bAimTime = m_BestAttack.ubAimTime;

						pSoldier->aiData.bNextAction = AI_ACTION_TOSS_PROJECTILE;

						pSoldier->aiData.bAction = AI_ACTION_GET_CLOSER;
						return TRUE;
					}
				}

				// can't fire!
				m_BestAttack.ubPossible = FALSE;
			}
		}

		// if still possible
		if (m_BestAttack.ubPossible)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("prepare throw at spot %d level %d aimtime %d", m_BestAttack.sTarget, m_BestAttack.bTargetLevel, m_BestAttack.ubAimTime));

			// sevenfm: correctly set weapon mode for attached GL
			if (IsGrenadeLauncherAttached(&pSoldier->inv[HANDPOS]))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("set attached GL mode"));
				pSoldier->bWeaponMode = WM_ATTACHED_GL;
			}

			// stand up before throwing if needed
			if (gAnimControl[pSoldier->usAnimState].ubEndHeight < m_BestAttack.ubStance &&
				pSoldier->InternalIsValidStance(AIDirection(pSoldier->sGridNo, m_BestAttack.sTarget), m_BestAttack.ubStance))
			{
				pSoldier->aiData.usActionData = m_BestAttack.ubStance;
				pSoldier->aiData.bNextAction = AI_ACTION_TOSS_PROJECTILE;
				pSoldier->aiData.usNextActionData = m_BestAttack.sTarget;
				pSoldier->aiData.bNextTargetLevel = m_BestAttack.bTargetLevel;
				pSoldier->aiData.bAimTime = m_BestAttack.ubAimTime;
				pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
				return TRUE;
			}
			else
			{
				pSoldier->aiData.usActionData = m_BestAttack.sTarget;
				pSoldier->bTargetLevel = m_BestAttack.bTargetLevel;
				pSoldier->aiData.bAimTime = m_BestAttack.ubAimTime;
			}

			pSoldier->aiData.bAction = AI_ACTION_TOSS_PROJECTILE;
			return TRUE;
		}
	}
	// other attacks
	else
	{
		pSoldier->aiData.usActionData = m_BestAttack.sTarget;
		pSoldier->bTargetLevel = m_BestAttack.bTargetLevel;
		pSoldier->aiData.bAction = m_ubBestAttackAction;
		return TRUE;
	}
	return FALSE;
}

INT8 LegacyDecideBlack::TryBlackFallbackAndStance()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 iChance;
	INT8 bDirection;

	////////////////////////////////////////////////////////////////////////////
	// IF A LOCATION WITH BETTER COVER IS AVAILABLE & REACHABLE, GO FOR IT!
	////////////////////////////////////////////////////////////////////////////

	if (!TileIsOutOfBounds(m_sBestCover))
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("Take cover %d", m_sBestCover));

		//ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_TESTVERSION, L"AI %d taking cover, morale %d, from %d to %d", pSoldier->ubID, pSoldier->aiData.bAIMorale, pSoldier->sGridNo, sBestCover );
		pSoldier->aiData.usActionData = m_sBestCover;

		// alt movement mode
		if (pSoldier->IsMercBodyType() &&
			!pSoldier->bReverse &&
			pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] == 0 &&
			!pSoldier->RushAttackActive() &&
			(pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral) &&
			(pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE_MILITIA || 
			pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE || 
			CorpseWarning(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) || 
			pSoldier->aiData.bUnderFire || 
			Chance(SoldierDifficultyLevel(pSoldier) * 10)) &&
			PythSpacesAway(pSoldier->sGridNo, pSoldier->aiData.usActionData) == 1 &&
			(pSoldier->aiData.bUnderFire || 
			CorpseWarning(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) || 
			!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) || 
			!SightCoverAtSpot(pSoldier, pSoldier->aiData.usActionData, ANIM_STAND, FALSE) || 
			EnemyCanAttackSpot(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) || 
			EnemyCanAttackSpot(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel)))
		{
			UINT16 usMovementMode = DetermineMovementMode(pSoldier, AI_ACTION_TAKE_COVER);
			UINT8 ubMoveDirection = AIDirection(pSoldier->sGridNo, pSoldier->aiData.usActionData);
			UINT8 ubOppositeDirection = gOppositeDirection[pSoldier->ubDirection];
			UINT8 ubAnimEndHeight = pSoldier->AnimEndHeight();
			INT32 sClosestThreatAtSpot;
			INT8 bClosestThreatAtSpotLevel;

			// find closest possibly seen opponent after moving to new spot
			// remember current location
			INT32 iCurrentSpot = pSoldier->sGridNo;
			FLOAT dXPos = pSoldier->dXPos;
			FLOAT dYPos = pSoldier->dYPos;
			// put soldier at new spot
			INT16 sTempX, sTempY;
			ConvertGridNoToCenterCellXY(pSoldier->aiData.usActionData, &sTempX, &sTempY);
			pSoldier->sGridNo = pSoldier->aiData.usActionData;
			pSoldier->dXPos = (FLOAT)sTempX;
			pSoldier->dYPos = (FLOAT)sTempY;
			INT32 sClosestPossiblySeenOpponentAsSpot = ClosestPossiblySeenOpponent(pSoldier, &sClosestThreatAtSpot, &bClosestThreatAtSpotLevel);
			// restore original location
			pSoldier->sGridNo = iCurrentSpot;
			pSoldier->dXPos = dXPos;
			pSoldier->dYPos = dYPos;

			// if not found possibly seen opponent, use closest threat
			if (TileIsOutOfBounds(sClosestPossiblySeenOpponentAsSpot))
			{
				sClosestThreatAtSpot = m_sClosestThreat;
				bClosestThreatAtSpotLevel = m_bClosestThreatLevel;
			}

			UINT8 ubClosestThreatDirection = AIDirection(pSoldier->aiData.usActionData, sClosestThreatAtSpot);
			INT16 sMinAPsToAttack = MinAPsToAttack(pSoldier, m_sClosestThreat, TRUE, 0);
			INT16 sMinAPsToAttackRaise = MinAPsToAttack(pSoldier, m_sClosestThreat, TRUE, 0, TRUE);
			INT16 sMinAPsToRaise = GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE));
			INT32 iPathCost = EstimatePlotPath(pSoldier, pSoldier->aiData.usActionData, FALSE, FALSE, FALSE, usMovementMode, pSoldier->bStealthMode, FALSE, 0);

			// reverse replaces RUNNING with WALKING
			UINT16 usMovementModeReverse = DetermineMovementMode(pSoldier, AI_ACTION_TAKE_COVER, TRUE);
			INT32 iPathCostReverse = EstimatePlotPath(pSoldier, pSoldier->aiData.usActionData, FALSE, FALSE, FALSE, usMovementModeReverse, pSoldier->bStealthMode, TRUE, 0);

			if (iPathCostReverse > 0 && pSoldier->bActionPoints >= iPathCostReverse)
			{
				// use reverse movement mode when moving backwards from closest threat
				if ((ubMoveDirection == ubOppositeDirection || ubMoveDirection == gOneCDirection[ubOppositeDirection] || ubMoveDirection == gOneCCDirection[ubOppositeDirection]) &&
					(ubClosestThreatDirection == pSoldier->ubDirection || ubClosestThreatDirection == gOneCDirection[pSoldier->ubDirection] || ubClosestThreatDirection == gOneCCDirection[pSoldier->ubDirection]) &&
					(pSoldier->bActionPoints < sMinAPsToAttack || pSoldier->bActionPoints >= iPathCostReverse + sMinAPsToAttackRaise))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("moving backwards keeping the same threat direction, use reverse movement mode"));
					pSoldier->bReverse = TRUE;

					return AI_ACTION_TAKE_COVER;
				}

				// when standing or crawling - move sideways
				if (!pSoldier->bReverse &&
					(usMovementModeReverse == CRAWLING && ubAnimEndHeight == ANIM_PRONE || usMovementModeReverse == WALKING && ubAnimEndHeight == ANIM_STAND) &&
					(ubMoveDirection == gTwoCDirection[pSoldier->ubDirection] || ubMoveDirection == gTwoCCDirection[pSoldier->ubDirection]) &&
					(ubClosestThreatDirection == pSoldier->ubDirection || ubClosestThreatDirection == gOneCDirection[pSoldier->ubDirection] || ubClosestThreatDirection == gOneCCDirection[pSoldier->ubDirection]) &&
					(pSoldier->bActionPoints < sMinAPsToAttack || usMovementModeReverse == WALKING && ubAnimEndHeight == ANIM_STAND && pSoldier->bActionPoints >= iPathCostReverse + sMinAPsToAttack || pSoldier->bActionPoints >= iPathCostReverse + sMinAPsToAttackRaise))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("moving sideways keeping the same threat direction, use reverse movement mode"));
					pSoldier->bReverse = TRUE;
				}

				// possibly, first turn to threat and raise gun when moving sideways
				//if ((usMovementModeReverse == CRAWLING && ubAnimEndHeight == ANIM_PRONE || usMovementModeReverse == WALKING && ubAnimEndHeight == ANIM_STAND) &&
				if (pSoldier->bReverse &&
					usMovementModeReverse == WALKING && ubAnimEndHeight == ANIM_STAND &&
					pSoldier->bActionPoints >= iPathCostReverse + sMinAPsToRaise + GetAPsToLook(pSoldier) &&
					(ubMoveDirection == gTwoCDirection[ubClosestThreatDirection] || ubMoveDirection == gTwoCCDirection[ubClosestThreatDirection]) &&
					!LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, sClosestThreatAtSpot, bClosestThreatAtSpotLevel, MAX_VISION_RANGE) &&
					LOS_Location(pSoldier->aiData.usActionData, pSoldier->pathing.bLevel, sClosestThreatAtSpot, bClosestThreatAtSpotLevel, pSoldier->GetMaxDistanceVisible(sClosestThreatAtSpot, bClosestThreatAtSpotLevel, CALC_FROM_ALL_DIRS)))
				{
					// turn to closest threat
					/*if (pSoldier->ubDirection != ubClosestThreatDirection &&
						pSoldier->InternalIsValidStance(ubClosestThreatDirection, gAnimControl[pSoldier->usAnimState].ubEndHeight) &&
						pSoldier->bActionPoints >= GetAPsToLook(pSoldier))
					{
						pSoldier->aiData.usActionData = ubOpponentDir;*/

						// possibly raise weapon (only when standing)
						/*if (usMovementModeReverse == WALKING && ubAnimEndHeight == ANIM_STAND &&
							!WeaponReady(pSoldier) &&
							PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
							(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
							pSoldier->bActionPoints >= GetAPsToLook(pSoldier) + GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)))
						{
							DebugAI(AI_MSG_INFO, pSoldier, String("raise weapon after turning"));
							pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
						}*/

						// prepare next action to take cover
						/*pSoldier->aiData.bNextAction = AI_ACTION_TAKE_COVER;
						pSoldier->aiData.usNextActionData = m_sBestCover;

						DebugAI(AI_MSG_INFO, pSoldier, String("turn to closest threat before moving"));
						return AI_ACTION_CHANGE_FACING;
					}*/

					// possibly raise weapon (only when standing)
					if (usMovementModeReverse == WALKING && ubAnimEndHeight == ANIM_STAND &&
						!WeaponReady(pSoldier) &&
						PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
						(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
						pSoldier->bActionPoints >= GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)))
					{
						// prepare next action to take cover
						pSoldier->aiData.bNextAction = AI_ACTION_TAKE_COVER;
						pSoldier->aiData.usNextActionData = m_sBestCover;

						DebugAI(AI_MSG_INFO, pSoldier, String("raise weapon and take cover"));
						return AI_ACTION_RAISE_GUN;
					}
				}				
			}
		}

		return AI_ACTION_TAKE_COVER;
	}


	////////////////////////////////////////////////////////////////////////////
	// IF THINGS ARE REALLY HOPELESS, OR UNARMED, TRY TO RUN AWAY
	////////////////////////////////////////////////////////////////////////////

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Run away]"));

	// if soldier has enough APs left to move at least 1 square's worth
	if (m_ubCanMove &&
		(pSoldier->aiData.bAIMorale == MORALE_HOPELESS || !m_bCanAttack) &&
		(pSoldier->aiData.bUnderFire || GuySawEnemy(pSoldier)))
	{
		// look for best place to RUN AWAY to (farthest from the closest threat)
		//pSoldier->aiData.usActionData = RunAway( pSoldier );
		pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents(pSoldier);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			return(AI_ACTION_RUN_AWAY);
		}
	}

	////////////////////////////////////////////////////////////////////////////
	// IF SPOTTERS HAVE BEEN CALLED FOR, AND WE HAVE SOME NEW SIGHTINGS, RADIO!
	////////////////////////////////////////////////////////////////////////////

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Radio sightings]"));

	// if we're a computer merc, and we have the action points remaining to RADIO
	// (we never want NPCs to choose to radio if they would have to wait a turn)
	// and we're not swimming in deep water, and somebody has called for spotters
	// and we see the location of at least 2 opponents
	// sevenfm: disable for boxers
	// disable in interrupt
	if (SoldierAI(pSoldier) &&
		!m_bInDeepWater &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		!pSoldier->RaisedAlertThisTurn() &&
		gTacticalStatus.ubSpottersCalledForBy != NOBODY &&
		IsActionAffordable(pSoldier, AI_ACTION_RED_ALERT) &&
		pSoldier->bActionPoints > APBPConstants[AP_RADIO] + APBPConstants[AP_MAXIMUM] / 4 &&
		!m_fDangerousSpot &&
		!pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bOppCnt > 1 && 
		gTacticalStatus.Team[pSoldier->bTeam].bMenInSector > 1)
	{
		// base chance depends on how much new info we have to radio to the others
		iChance = 10 * WhatIKnowThatPublicDont(pSoldier,TRUE);	// just count them
		
		// sevenfm: lower chance to radio if some nearby friend radioed this turn
		iChance = iChance / (1 + CountFriendsUsedRadio(pSoldier, TACTICAL_RANGE));

		// if I actually know something they don't
		if ((INT16)PreRandom(100) < iChance)
		{
			return(AI_ACTION_RED_ALERT);
		}
	}

	////////////////////////////////////////////////////////////////////////////
	// CROUCH IF NOT CROUCHING ALREADY
	////////////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Crouch if not crouched already]"));

	// if not in water and not already crouched, try to crouch down first
	if( pSoldier->IsMercBodyType() &&
		pSoldier->AnimEndHeight() == ANIM_STAND &&
		GetAPsToChangeStance( pSoldier, ANIM_CROUCH ) <= pSoldier->bActionPoints &&
		IsValidStance(pSoldier, ANIM_CROUCH) &&
		ConsiderCrouch(pSoldier) &&
		!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		//!gfHiddenInterrupt &&		
		m_ubBestAttackAction != AI_ACTION_KNIFE_MOVE &&
		m_ubBestAttackAction != AI_ACTION_KNIFE_STAB &&
		m_ubBestAttackAction != AI_ACTION_STEAL_MOVE &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4)
	{
		pSoldier->aiData.usActionData = ANIM_CROUCH;
		return AI_ACTION_CHANGE_STANCE;
	}

	////////////////////////////////////////////////////////////////////////////
	// TURN TO FACE CLOSEST KNOWN OPPONENT (IF NOT FACING THERE ALREADY)
	////////////////////////////////////////////////////////////////////////////

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Turn to closest known opponent]"));

	// hopeless guys shouldn't waste their time this way, UNLESS they CAN move
	// but chose not to to get this far (which probably means they're cornered)
	// ALSO, don't bother turning if we're already aiming a gun
	if (!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_THREAT) &&
		pSoldier->bActionPoints >= GetAPsToLook(pSoldier) &&
		//!gfHiddenInterrupt &&
		(pSoldier->aiData.bAIMorale > MORALE_HOPELESS || m_ubCanMove) &&
		!TileIsOutOfBounds(m_sClosestPossiblySeenOpponent))
	{
		bDirection = AIDirection(pSoldier->sGridNo, m_sClosestPossiblySeenOpponent);

		// if we're not facing towards him
		if (pSoldier->ubDirection != bDirection &&
			pSoldier->InternalIsValidStance(bDirection, gAnimControl[pSoldier->usAnimState].ubEndHeight))
		{
			pSoldier->aiData.usActionData = bDirection;
			pSoldier->aiData.bNextAction = AI_ACTION_NONE;
			pSoldier->aiData.usNextActionData = 0;

			pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_THREAT;

			return AI_ACTION_CHANGE_FACING;
		}
	}

	// if a militia has absofreaking nothing else to do, maybe they should radio in a report!

	////////////////////////////////////////////////////////////////////////////
	// RADIO RED ALERT: determine %chance to call others and report contact
	////////////////////////////////////////////////////////////////////////////

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Radio Red Alert for militia]"));

	if( !gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		!pSoldier->RaisedAlertThisTurn() &&
		pSoldier->bTeam == MILITIA_TEAM &&
		IsActionAffordable(pSoldier, AI_ACTION_RED_ALERT) &&
		pSoldier->bActionPoints > APBPConstants[AP_RADIO] + APBPConstants[AP_MAXIMUM] / 4 &&
		!m_fDangerousSpot &&
		!pSoldier->aiData.bUnderFire &&
		gTacticalStatus.Team[pSoldier->bTeam].bMenInSector > 1 )
	{
		if ( TryExecuteRadioRedAlertChance(TRUE) )
			return pSoldier->aiData.bAction;
	}

	////////////////////////////////////////////////////////////////////////////
	// PRONE IF NOT PRONE ALREADY
	////////////////////////////////////////////////////////////////////////////
	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Possibly go prone]"));

	// if not in water and not already crouched, try to crouch down first
	if (pSoldier->IsMercBodyType() &&
		pSoldier->AnimEndHeight() > ANIM_PRONE &&
		GetAPsToChangeStance(pSoldier, ANIM_PRONE) <= pSoldier->bActionPoints &&
		IsValidStance(pSoldier, ANIM_PRONE) &&
		!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		//!gfHiddenInterrupt &&
		m_ubBestAttackAction != AI_ACTION_KNIFE_MOVE &&
		m_ubBestAttackAction != AI_ACTION_KNIFE_STAB &&
		m_ubBestAttackAction != AI_ACTION_STEAL_MOVE &&
		ConsiderProne(pSoldier))
	{
		pSoldier->aiData.usActionData = ANIM_PRONE;
		return AI_ACTION_CHANGE_STANCE;
	}

	////////////////////////////////////////////////////////////////////////////
	// LEAVE THE SECTOR
	////////////////////////////////////////////////////////////////////////////

	// NOT IMPLEMENTED

	////////////////////////////////////////////////////////////////////////////
	// DO NOTHING: Not enough points left to move, so save them for next turn
	////////////////////////////////////////////////////////////////////////////

	// by default, if everything else fails, just stand in place and wait
	pSoldier->aiData.usActionData = NOWHERE;
	return AI_ACTION_NONE;
}

INT8 LegacyDecideBlack::Execute()
{
	DebugAI( AI_MSG_START, m_pSoldier, String("[Black]") );
	LogDecideInfo( m_pSoldier );

	DebugAI( AI_MSG_TOPIC, m_pSoldier, String("[Check if can do anything]") );
	if ( !InitCommonState() )
	{
		return AI_ACTION_NONE;
	}

	if ( AssessBlackSituation() )
		return m_pSoldier->aiData.bAction;

	if ( TryPreCombatAlertsAndEnv() )
		return m_pSoldier->aiData.bAction;

	if ( TryDrugsCovertAndSurrender() )
		return m_pSoldier->aiData.bAction;

	if ( CheckCanAttackAndPreUtility() )
		return m_pSoldier->aiData.bAction;

	if ( EvaluateBlackAttacks() )
		return m_pSoldier->aiData.bAction;

	if ( TryPostEvalTacticsAndGrenades() )
		return m_pSoldier->aiData.bAction;

	if ( TryCoverAdvanceAndArbitration() )
		return m_pSoldier->aiData.bAction;

	if ( TryBlackWatchAndAmbush() )
		return m_pSoldier->aiData.bAction;

	if ( m_ubBestAttackAction != AI_ACTION_NONE )
	{
		if ( ExecuteSelectedBlackAttack() )
			return m_pSoldier->aiData.bAction;
	}

	return TryBlackFallbackAndStance();
}

INT8 DecideActionBlack( SOLDIERTYPE *pSoldier )
{
	LegacyDecideBlack decider( pSoldier );
	return decider.Execute();
}
