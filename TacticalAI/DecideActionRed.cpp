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


// sevenfm_AI: extracted DecideActionRed from TacticalAI/DecideAction.cpp into LegacyDecideRed

class LegacyDecideRed : protected LegacyDecideCombatBase
{
public:
	explicit LegacyDecideRed( SOLDIERTYPE *pSoldier );
	INT8 Execute();

private:
	void AssessRedSituation();
	BOOLEAN TryRedPreCombatAlertsAndEnv();
	BOOLEAN TryRedRetreatBreathAndDrugs();
	BOOLEAN TryRedMortarAndLauncher();
	BOOLEAN TryRedSniperFireAndSpotters();
	BOOLEAN TryRedSuppressionFire();
	BOOLEAN TryRedFriendCoverSmoke();
	BOOLEAN TryRedSniperMortarAndSuppression();
	BOOLEAN TryRedReloadSkillsMedicAndAlert();
	BOOLEAN FindRedDisturbanceAndSeenPath();
	BOOLEAN TryRedFlankDirection( BOOLEAN fFlankLeft, INT16 origDir, INT16 currDir );
	BOOLEAN TryRedContinueFlanking();
	BOOLEAN TryRedOfficerRushAndBreaching();
	BOOLEAN TryRedDefensiveSmokeAndRetreat();
	BOOLEAN TryRedOffensiveGrenadesAndFlashlight();
	BOOLEAN TryRedPostureAndLook();
	void ComputeRedActionScores();
	BOOLEAN TryRedSeekStartFlanking( BOOLEAN fAbortSeek, BOOLEAN fOvercrowded );
	BOOLEAN TryRedSeekCautiousOrDirectMove( INT32 sAdvanceSpot );
	BOOLEAN TryRedSeekAbortedFallback( INT32 sDangerousSpot );
	BOOLEAN TryRedSeekAction();
	BOOLEAN TryRedWatchAction();
	BOOLEAN TryRedHelpAction();
	BOOLEAN TryRedHideAction();
	BOOLEAN ExecuteRedMainDecision();
	INT8 TryRedFallbackAndStance();

	UINT8 m_ubSectorLeader;
	UINT8 m_ubSectorType;
	INT32 m_sClosestFriend;
	// sevenfm_AI: keep closest disturbance separate from tactical seek destination
	INT32 m_sClosestDisturbance;
	INT8 m_bClosestDisturbanceLevel;
	BOOLEAN m_fOptimalSeekPosition;
	INT32 m_sClosestSeenThisTurnOpponent;
	INT32 m_sClosestSeenThisTurnOpponentGridNo;
	INT8 m_bClosestSeenThisTurnOpponentLevel;
	INT32 m_sClosestPossiblySeenOpponentGridNo;
	INT8 m_bClosestPossiblySeenOpponentLevel;
	INT32 m_sClosestSeenPathSpot;
	INT32 m_sOpponentGridNo;
	INT8 m_bOpponentLevel;
	INT32 m_sClosestNoise;
	INT32 m_sClosestThreat;
	INT8 m_bClosestThreatLevel;
	BOOLEAN m_fCanBeSeen;
	BOOLEAN m_fAllowProne;
	INT8 m_bSeekPts;
	INT8 m_bHelpPts;
	INT8 m_bHidePts;
	INT8 m_bWatchPts;
	INT8 m_bHighestWatchLoc;
	BOOLEAN m_fHelpClimb;
};

LegacyDecideRed::LegacyDecideRed( SOLDIERTYPE *pSoldier )
	: LegacyDecideCombatBase( pSoldier )
	, m_ubSectorLeader( NOBODY )
	, m_ubSectorType( 0 )
	, m_sClosestFriend( NOWHERE )
	, m_sClosestDisturbance( NOWHERE )
	, m_bClosestDisturbanceLevel( 0 )
	, m_fOptimalSeekPosition( FALSE )
	, m_sClosestSeenThisTurnOpponent( NOWHERE )
	, m_sClosestSeenThisTurnOpponentGridNo( NOWHERE )
	, m_bClosestSeenThisTurnOpponentLevel( 0 )
	, m_sClosestPossiblySeenOpponentGridNo( NOWHERE )
	, m_bClosestPossiblySeenOpponentLevel( 0 )
	, m_sClosestSeenPathSpot( NOWHERE )
	, m_sOpponentGridNo( NOWHERE )
	, m_bOpponentLevel( 0 )
	, m_sClosestNoise( NOWHERE )
	, m_sClosestThreat( NOWHERE )
	, m_bClosestThreatLevel( 0 )
	, m_fCanBeSeen( FALSE )
	, m_fAllowProne( FALSE )
	, m_bSeekPts( 0 )
	, m_bHelpPts( 0 )
	, m_bHidePts( 0 )
	, m_bWatchPts( 0 )
	, m_bHighestWatchLoc( 0 )
	, m_fHelpClimb( FALSE )
{
}

void LegacyDecideRed::AssessRedSituation()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	PossiblyUpdateTeamKnowledge();

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Prepare data]") );

	m_ubSectorLeader = SectorLeader( pSoldier->bTeam );
	m_ubSectorType = AISectorType();
	m_fSectorAttack = SectorAttack( pSoldier->bTeam );

	m_sClosestNoise = MostImportantNoiseHeard(pSoldier, NULL, NULL, NULL);

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Find opponents]"));
	// sevenfm: find closest opponent
	m_sClosestOpponent = ClosestKnownOpponent( pSoldier, &m_sOpponentGridNo, &m_bOpponentLevel );		
	m_sClosestSeenThisTurnOpponent = ClosestSeenThisTurnOpponent(pSoldier, &m_sClosestSeenThisTurnOpponentGridNo, &m_bClosestSeenThisTurnOpponentLevel);
	m_sClosestPossiblySeenOpponent = ClosestPossiblySeenOpponent(pSoldier, &m_sClosestPossiblySeenOpponentGridNo, &m_bClosestPossiblySeenOpponentLevel);

	DebugAI( AI_MSG_INFO, pSoldier, String("sClosestOpponent %d, sClosestNoise %d, sClosestSeenThisTurnOpponent %d, sClosestPossiblySeenOpponent %d", m_sClosestOpponent, m_sClosestNoise, m_sClosestSeenThisTurnOpponent, m_sClosestPossiblySeenOpponent));

	// first, set closest threat to closest recently seen opponent
	if( !TileIsOutOfBounds(m_sClosestSeenThisTurnOpponent) &&
		LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, m_sClosestSeenThisTurnOpponent, m_bClosestSeenThisTurnOpponentLevel, MAX_VISION_RANGE))
	{
		m_sClosestThreat = m_sClosestSeenThisTurnOpponent;
		m_bClosestThreatLevel = m_bClosestSeenThisTurnOpponentLevel;
	}
	// if not found, use closest known opponent
	if( !TileIsOutOfBounds(m_sClosestOpponent) && TileIsOutOfBounds(m_sClosestThreat)  )
	{
		m_sClosestThreat = m_sClosestOpponent;
		m_bClosestThreatLevel = m_bOpponentLevel;
	}
	// if not found, use closest noise
	if( !TileIsOutOfBounds(m_sClosestNoise) && TileIsOutOfBounds(m_sClosestThreat) )
	{
		m_sClosestThreat = m_sClosestNoise;
		m_bClosestThreatLevel = 0;
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("sClosestThreat %d, bClosestThreatLevel %d", m_sClosestThreat, m_bClosestThreatLevel));

	// calculate personal/team threat at current gridno
	//iTotalEnemyThreat = AICalcTotalEnemyThreatAtSpot(pSoldier, pSoldier->sGridNo);
	//iThreatTolerance = AICalcThreatTolerance(pSoldier);

	if (!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE))
	{
		m_fCanBeSeen = TRUE;
		DebugAI(AI_MSG_INFO, pSoldier, String("can be seen"));
	}

	m_fProneSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE);
	DebugAI(AI_MSG_INFO, pSoldier, String("prone sight cover %d", m_fProneSightCover));
	m_fAnyCover = AnyCoverAtSpot(pSoldier, pSoldier->sGridNo);
	DebugAI(AI_MSG_INFO, pSoldier, String("any cover %d", m_fAnyCover));
	m_fDangerousSpot = DangerousSpot(pSoldier);
	DebugAI(AI_MSG_INFO, pSoldier, String("dangerous spot %d", m_fDangerousSpot));
	m_fSafeSpot = SafeSpot(pSoldier);
	DebugAI(AI_MSG_INFO, pSoldier, String("safe spot %d", m_fSafeSpot));

	if( m_fCanBeSeen && (pSoldier->pathing.bLevel > 0 || !InARoom(pSoldier->sGridNo, NULL)) ||
		pSoldier->aiData.bUnderFire || 
		RedSmokeDanger(pSoldier->sGridNo, pSoldier->pathing.bLevel) ||
		GuySawEnemy(pSoldier, SEEN_LAST_TURN))
	{
		m_fAllowProne = TRUE;
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("fProneSightCover %d, fAnyCover %d fCanBeSeen %d, fDangerousSpot %d", m_fProneSightCover, m_fAnyCover, m_fCanBeSeen, m_fDangerousSpot));

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Decide stealth mode]"));
	// sevenfm: set stealth mode
	if (pSoldier->bTeam == ENEMY_TEAM &&
		SoldierAI(pSoldier) &&
		!pSoldier->bBlindedCounter &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < TACTICAL_RANGE &&
		(pSoldier->aiData.bAttitude == DEFENSIVE ||	pSoldier->aiData.bAttitude == CUNNINGAID ||	pSoldier->aiData.bAttitude == CUNNINGSOLO ||
			(NightTime() || !WeAttack(ENEMY_TEAM) && !TeamSawEnemy(ENEMY_TEAM) && !AICheckWeOutnumberPublic(pSoldier, m_sClosestOpponent)) && TeamHasListeningRadioOperator(OUR_TEAM)) &&
		!pSoldier->aiData.bUnderFire &&
		!pSoldier->RushAttackAdvance() &&
		!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
		!GuySawEnemy(pSoldier) &&
		!InWaterOrGas(pSoldier, pSoldier->sGridNo) &&
		!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		!CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		(!gfTurnBasedAI ||
		NightTime() ||
		InARoom(pSoldier->sGridNo, NULL) ||
		pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_APPROACH ||
		//pSoldier->IsFlanking() || 
		TerrainDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, 2, TRUE) >= 20 ||
		pSoldier->HighWoodCamo() && TerrainJungleDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, DAY_VISION_RANGE / 4) > 30 ||
		pSoldier->HighDesertCamo() && TerrainDesertDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, DAY_VISION_RANGE / 4) > 30 ||
		pSoldier->HighUrbanCamo() && TerrainUrbanDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, DAY_VISION_RANGE / 4) > 30 ||
		pSoldier->HighSnowCamo() && TerrainSnowDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, DAY_VISION_RANGE / 4) > 30 ||
		pSoldier->HighWornStealth() && TerrainDarknessDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, DAY_VISION_RANGE / 4) > 30) &&
		// sevenfm_AI: early-exit query
		!AIQuery::HasFriendsBlack(pSoldier) &&
		!AICheckSuccessfulAttack(pSoldier, TRUE))
	{
		pSoldier->bStealthMode = TRUE;
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("bStealthMode %d", pSoldier->bStealthMode));	

	// can this guy move to any of the neighbouring squares ? (sets TRUE/FALSE)
	m_ubCanMove = (pSoldier->bActionPoints >= MinPtsToMove(pSoldier));
}

BOOLEAN LegacyDecideRed::TryRedPreCombatAlertsAndEnv()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT8 bActionReturned;
	UINT8 ubOpponentDir;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Turn off flashlight]") );
	if ( TryTurnOffFlashlight(FALSE) )
		return TRUE;

	if ( TryStopCowering() )
		return TRUE;

	if ( TryStopGivingAid() )
		return TRUE;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Panic AI]"));
	// sevenfm_AI: allow active campaign mod to disable Tixa Warden special-case panic AI
	BOOLEAN fIsVanillaWarden = ( CampaignMod::AllowVanillaWardenAI() && pSoldier->ubProfile == WARDEN );
	// if we're an alerted enemy, and there are panic bombs or a trigger around
	if ( (!PTR_CIVILIAN || fIsVanillaWarden) && ( ( gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition || (pSoldier->ubID == gTacticalStatus.ubTheChosenOne) || fIsVanillaWarden ) &&
		(gTacticalStatus.fPanicFlags & (PANIC_BOMBS_HERE | PANIC_TRIGGERS_HERE ) ) ) )
	{
		if ( fIsVanillaWarden && gTacticalStatus.ubTheChosenOne == NOBODY )
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("possibly make Warden chosen one"));
			PossiblyMakeThisEnemyChosenOne( pSoldier );
		}

		// do some special panic AI decision making
		bActionReturned = PanicAI(pSoldier,m_ubCanMove);

		// if we decided on an action while in there, we're done
		if (bActionReturned != -1)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("Panic AI returned action %d", bActionReturned));
			pSoldier->aiData.bAction = bActionReturned;
			return TRUE;
		}
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Queen/Joe]"));
	if ( pSoldier->ubProfile != NO_PROFILE )
	{
		if ( (pSoldier->ubProfile == QUEEN || pSoldier->ubProfile == JOE) && m_ubCanMove )
		{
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

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Wear gas mask]") );
	InitCombatWaterGasAndMask();

	if ( TryStopDragging() )
		return TRUE;

	if ( TryStopFocusing() )
		return TRUE;

	TryCreateScubaFins();

	if ( TryDropScubaFins() )
		return TRUE;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[leave water/gas/bomb]"));

	// when in deep water, move to closest opponent
	if (m_ubCanMove && 
		m_bInDeepWater && 
		!pSoldier->aiData.bNeutral && 
		pSoldier->aiData.bOrders == SEEKENEMY &&
		!pSoldier->IsFlanking())
	{
		// find closest reachable opponent, excluding opponents in deep water
		pSoldier->aiData.usActionData = ClosestReachableDisturbance(pSoldier, &m_fSeekClimb, m_ubThreatID, m_sThreatSpot, m_bThreatLevel, m_ubSeekType);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			pSoldier->aiData.bAction = AI_ACTION_LEAVE_WATER_GAS;
			return TRUE;
		}
	}

	if (m_ubCanMove && (m_bInGas || m_bInDeepWater && !pSoldier->IsFlanking() || FindBombNearby(pSoldier, pSoldier->sGridNo, BOMB_DETECTION_RANGE) || RedSmokeDanger(pSoldier->sGridNo, pSoldier->pathing.bLevel)))
	{
		pSoldier->aiData.usActionData = FindNearestUngassedLand(pSoldier);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			pSoldier->aiData.bAction = AI_ACTION_LEAVE_WATER_GAS;
			return TRUE;
		}
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[raise alert for others]"));
	if ((pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral && pSoldier->ubCivilianGroup != NON_CIV_GROUP) &&
		SoldierAI(pSoldier) &&
		!pSoldier->RaisedAlertThisTurn() &&
		!gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition &&
		Chance(SoldierDifficultyLevel(pSoldier) * 20) &&
		IsActionAffordable(pSoldier, AI_ACTION_RED_ALERT))
	{
		ScreenMsg(FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_ENEMY_ALERT]);
		pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
		return TRUE;
	}

	////////////////////////////////////////////////////////////////////////////
	// TURN TO CLOSEST SUSPICIOUS COVERT OPPONENT
	////////////////////////////////////////////////////////////////////////////
	DebugAI(AI_MSG_TOPIC, pSoldier, String("[turn to suspicious covert]"));

	if (pSoldier->bTeam == ENEMY_TEAM &&
		!pSoldier->bBlindedCounter &&
		pSoldier->CheckInitialAP() &&
		SoldierAI(pSoldier) &&
		!m_bInWater &&
		!m_bInGas)
	{
		UINT8 ubPerson = GetClosestFlaggedSoldierID(pSoldier, VISION_RANGE, OUR_TEAM, SOLDIER_COVERT_SOLDIER | SOLDIER_COVERT_CIV, FALSE);

		// lower chance to turn if soldier is prone or recently seen enemy
		if (ubPerson != NOBODY &&
			// sevenfm_AI: early-exit query
			!AIQuery::HasTeamSeeSoldier(pSoldier->bTeam, MercPtrs[ubPerson]) &&
			(MercPtrs[ubPerson]->SuspicionPercent() >= 100 || MercPtrs[ubPerson]->usSoldierFlagMask2 & SOLDIER_COVERT_ACTION) &&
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
	if (SoldierAI(pSoldier) &&
		AICheckIsBandaged(pSoldier) &&
		!pSoldier->aiData.bUnderFire &&
		!m_bInWater &&
		!m_bInGas &&
		m_fSafeSpot)
	{
		// turn to closest threat
		if (!TileIsOutOfBounds(m_sClosestThreat) &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestThreat) < DAY_VISION_RANGE * 2)
		{
			ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestThreat);

			// if soldier is not already facing in that direction,
			// and the opponent is close enough that he could possibly be seen
			if (pSoldier->ubDirection != ubOpponentDir &&
				pSoldier->InternalIsValidStance(ubOpponentDir, gAnimControl[pSoldier->usAnimState].ubEndHeight) &&
				pSoldier->bActionPoints >= GetAPsToLook(pSoldier))
			{
				// turn
				pSoldier->aiData.usActionData = ubOpponentDir;

				DebugAI(AI_MSG_INFO, pSoldier, String("soldier is being bandaged, turn to closest threat"));
				pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
				return TRUE;
			}
		}

		// if not already crouched, try to crouch down first
		if (pSoldier->AnimEndHeight() > ANIM_CROUCH &&
			IsValidStance(pSoldier, ANIM_CROUCH) &&
			gAnimControl[pSoldier->usAnimState].ubEndHeight > ANIM_CROUCH)
		{
			if (GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints)
			{
				pSoldier->aiData.usActionData = ANIM_CROUCH;
				DebugAI(AI_MSG_TOPIC, pSoldier, String("soldier is being bandaged, crouch"));
				pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
				return TRUE;
			}
		}

		DebugAI( AI_MSG_INFO, pSoldier, String("Soldier is being bandaged, ubServiceCount %d, wait", pSoldier->ubServiceCount));
		pSoldier->aiData.bAction = AI_ACTION_NONE;
		return TRUE;
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[pick up weapon/ammo]"));

	INT8 bGunSlot = FindAIUsableObjClass( pSoldier, IC_GUN );
	DebugAI( AI_MSG_INFO, pSoldier, String("found gun slot %d", bGunSlot));

	// sevenfm: if we don't have a gun, look around for a weapon!
	if( (pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM ) &&
		m_ubCanMove &&
		SoldierAI(pSoldier) &&
		!( pSoldier->usSoldierFlagMask & SOLDIER_SEARCH_ITEMS ) &&
		!InWaterOrGas(pSoldier, pSoldier->sGridNo) &&
		(bGunSlot == NO_SLOT || (pSoldier->inv[bGunSlot][0]->data.gun.ubGunShotsLeft == 0 && FindAmmoToReload( pSoldier, bGunSlot, NO_SLOT ) == NO_SLOT)))
	{
		// limit searching to 1 time per turn
		pSoldier->usSoldierFlagMask |= SOLDIER_SEARCH_ITEMS;

		// look around for a gun...
		DebugAI( AI_MSG_INFO, pSoldier, String("search weapon"));
		UINT16 usItem = (bGunSlot == NO_SLOT ? pSoldier->inv[HANDPOS].usItem : pSoldier->inv[bGunSlot].usItem);
		bActionReturned = SearchForItems(pSoldier, SEARCH_WEAPONS, usItem);
		DebugAI( AI_MSG_INFO, pSoldier, String("SearchForItems returned %d", bActionReturned));

		if (bActionReturned == AI_ACTION_PICKUP_ITEM &&
			pSoldier->aiData.usActionData != pSoldier->sGridNo &&
			(CorpseWarning(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) || !SightCoverAtSpot(pSoldier, pSoldier->aiData.usActionData, ANIM_STAND, FALSE)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("skip dangerous spot"));
			bActionReturned = AI_ACTION_NONE;
		}

		if (bActionReturned != AI_ACTION_NONE)
		{
			pSoldier->aiData.bAction = bActionReturned;
			return TRUE;
		}
	}

	// sevenfm: also pick up ammo
	if( (pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM ) &&
		m_ubCanMove &&
		SoldierAI(pSoldier) &&
		!( pSoldier->usSoldierFlagMask & SOLDIER_SEARCH_ITEMS ) &&
		!InWaterOrGas(pSoldier, pSoldier->sGridNo) &&
		!pSoldier->aiData.bUnderFire &&
		bGunSlot != NO_SLOT &&
		FindAmmoToReload(pSoldier, bGunSlot, NO_SLOT) == NO_SLOT )
	{
		// limit searching to 1 time per turn
		pSoldier->usSoldierFlagMask |= SOLDIER_SEARCH_ITEMS;

		// look around for ammo
		DebugAI( AI_MSG_INFO, pSoldier, String("search ammo"));
		bActionReturned = SearchForItems( pSoldier, SEARCH_AMMO, pSoldier->inv[bGunSlot].usItem );

		if (bActionReturned == AI_ACTION_PICKUP_ITEM &&
			pSoldier->aiData.usActionData != pSoldier->sGridNo &&
			(CorpseWarning(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) || !SightCoverAtSpot(pSoldier, pSoldier->aiData.usActionData, ANIM_STAND, FALSE)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("skip dangerous spot"));
			bActionReturned = AI_ACTION_NONE;
		}

		if (bActionReturned != AI_ACTION_NONE)
		{
			pSoldier->aiData.bAction = bActionReturned;
			return TRUE;
		}
	}
	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedRetreatBreathAndDrugs()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[retreat]"));
	if( gfTurnBasedAI &&
		!m_bInWater &&
		m_ubCanMove &&
		SoldierAI(pSoldier) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->RetreatActive() &&
		(pSoldier->CheckInitialAP() || !m_fAnyCover || AICheckUnderAttack(pSoldier, pSoldier->sGridNo, FALSE)))
	{
		if ( TryExecuteRetreatMove(m_sClosestThreat, m_bClosestThreatLevel) )
			return TRUE;
	}

	CheckStopRetreating();

	if ( TryDrinkCanteen(TRUE, m_fSafeSpot) )
		return TRUE;

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[crouch and rest if low on breath]"));

	// if our breath is running a bit low, and we're not in water or under fire
	if (pSoldier->bBreath < OKBREATH * 2 && !m_bInWater)
	{
		DebugAI(AI_MSG_TOPIC, pSoldier, String("soldier is low on breath!"));
		if (m_fSafeSpot)
		{
			// rest here
			if (!TileIsOutOfBounds(m_sClosestThreat) &&
				PythSpacesAway(pSoldier->sGridNo, m_sClosestThreat) < DAY_VISION_RANGE)
			{
				ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestThreat);

				// if soldier is not already facing in that direction,
				// and the opponent is close enough that he could possibly be seen
				if (pSoldier->ubDirection != ubOpponentDir &&
					pSoldier->InternalIsValidStance(ubOpponentDir, gAnimControl[pSoldier->usAnimState].ubEndHeight) &&
					pSoldier->bActionPoints >= GetAPsToLook(pSoldier))
				{
					// turn
					pSoldier->aiData.usActionData = ubOpponentDir;

					DebugAI(AI_MSG_INFO, pSoldier, String("turn to closest threat before resting"));
					pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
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

			pSoldier->aiData.usActionData = NOWHERE;

			// if under fire or in dangerous place - go prone
			if (IsValidStance(pSoldier, ANIM_PRONE) &&
				gAnimControl[pSoldier->usAnimState].ubEndHeight > ANIM_PRONE &&
				(pSoldier->aiData.bUnderFire || GuySawEnemy(pSoldier) || !SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE)))
			{
				if (GetAPsToChangeStance(pSoldier, ANIM_PRONE) <= pSoldier->bActionPoints)
				{
					pSoldier->aiData.usActionData = ANIM_PRONE;
					DebugAI(AI_MSG_TOPIC, pSoldier, String("go prone first"));
					pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
					return TRUE;
				}
			}

			// is it a heavy gun? And we have energy cost for shooting enabled? 
			if (WeaponReady(pSoldier) &&
				GetBPCostPer10APsForGunHolding(pSoldier) > 0 &&
				PickSoldierReadyAnimation(pSoldier, TRUE, FALSE) != INVALID_ANIMATION)
			{
				// unready
				DebugAI(AI_MSG_INFO, pSoldier, String("lower gun"));
				pSoldier->aiData.bAction = AI_ACTION_LOWER_GUN;
				return TRUE;
			}

			DebugAI(AI_MSG_INFO, pSoldier, String("wait to restore breath"));
			pSoldier->aiData.bAction = AI_ACTION_NONE;
			return TRUE;
		}
		else
		{
			// try to retreat to safe position
			if (pSoldier->aiData.bOrders != STATIONARY && pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE && Chance(30))
			{
				pSoldier->RetreatStart(RETREAT_DURATION);
				DebugAI(AI_MSG_INFO, pSoldier, String("start retreat to rest"));
			}
		}
	}

	////////////////////////////////////////////////////////////////////////
	// USE DRUGS
	////////////////////////////////////////////////////////////////////////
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
		if (pSoldier->ShockLevelPercent() > 25 &&
			!AIRoleSniper(pSoldier) &&
			!AIRoleMarksman(pSoldier) &&
			(!MercUnderTheInfluence(pSoldier) || MercUnderTheInfluence(pSoldier, DRUG_TYPE_ALCOHOL)) &&
			Chance(100 / (1 + GetDrunkLevel(pSoldier))) &&
			Chance(pSoldier->ShockLevelPercent() * pSoldier->ShockLevelPercent() / 100) &&
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found (truthy if not compared against NO_SLOT)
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
		if (pSoldier->stats.bLife < pSoldier->stats.bLifeMax * 3 / 4 &&
			pSoldier->bRegenBoostersUsedToday < 3 &&
			!MercUnderTheInfluence(pSoldier, DRUG_TYPE_REGENERATION) &&
			Chance(100 - 100 * (pSoldier->stats.bLife * pSoldier->stats.bLife) / (pSoldier->stats.bLifeMax * pSoldier->stats.bLifeMax)) &&
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			FindDrug(pSoldier, DRUG_REGENERATION) != NO_SLOT)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("prepare rush attack, use regeneration drug"));
			pSoldier->aiData.usActionData = DRUG_REGENERATION;
			pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
			return TRUE;
		}

		// sniper/marksman can use wisdom drug
		if ((AIRoleSniper(pSoldier) || AIRoleMarksman(pSoldier)) &&
			!pSoldier->aiData.bLastAttackHit &&
			!pSoldier->bBlindedCounter &&
			GuySawEnemy(pSoldier, SEEN_LAST_TURN) &&
			!MercUnderTheInfluence(pSoldier, DRUG_TYPE_WISDOM) &&
			Chance(10) &&
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			FindDrug(pSoldier, DRUG_WISDOM) != NO_SLOT)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("sniper/marksman, use wisdom drug"));
			pSoldier->aiData.usActionData = DRUG_WISDOM;
			pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
			return TRUE;
		}

		// sniper/marksman can use vision drug if under attack and cannot see enemy
		if ((AIRoleSniper(pSoldier) || AIRoleMarksman(pSoldier)) &&
			pSoldier->aiData.bUnderFire &&
			!pSoldier->bBlindedCounter &&
			!GuySawEnemy(pSoldier) &&
			!MercUnderTheInfluence(pSoldier, DRUG_TYPE_VISION) &&
			WeaponReady(pSoldier) &&
			AIGunScoped(pSoldier) &&
			Chance(10) &&
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			FindDrug(pSoldier, DRUG_VISION) != NO_SLOT)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("sniper/marksman, use vision drug"));
			pSoldier->aiData.usActionData = DRUG_VISION;
			pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
			return TRUE;
		}

		// adrenaline when need to get closer to enemy
		// sevenfm_AI: use m_sClosestOpponent/m_bOpponentLevel (m_sClosestSeekSpot is not populated until FindRedDisturbanceAndSeenPath)
		if (!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
			pSoldier->aiData.bAIMorale == MORALE_FEARLESS &&
			!pSoldier->aiData.bLastAttackHit &&
			!AISpecialRole(pSoldier) &&
			GuySawEnemy(pSoldier, SEEN_LAST_TURN) &&
			!TileIsOutOfBounds(m_sClosestOpponent) &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < TACTICAL_RANGE * 2 &&
			Chance(10 * CountSeenEnemiesLastTurn(pSoldier) + 10 * pSoldier->aiData.bUnderFire + pSoldier->ShockLevelPercent() / 2) &&
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			FindDrug(pSoldier, DRUG_ADRENALINE) != NO_SLOT &&
			(!AICheckHasGun(pSoldier) || AICheckShortWeaponRange(pSoldier) || pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR))
		{
			BOOLEAN fClimbingNecessary;
			INT32 sClimbGridNo;
			INT32 sPathCost = EstimatePathCostToLocation(pSoldier, m_sClosestOpponent, m_bOpponentLevel, FALSE, &fClimbingNecessary, &sClimbGridNo);

			if (sPathCost != 0 && sPathCost < APBPConstants[AP_MAXIMUM] * 2)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("need to get closer to enemy, use adrenaline drug"));
				pSoldier->aiData.usActionData = DRUG_ADRENALINE;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
		}

		// adrenaline when cowering/in high shock
		if (!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
			pSoldier->ShockLevelPercent() > 75 &&
			!AICheckSuccessfulAttack(pSoldier, TRUE) &&			
			!TileIsOutOfBounds(m_sClosestOpponent) &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < TACTICAL_RANGE * 2 &&
			Chance(10 * CountSeenEnemiesLastTurn(pSoldier) + 10 * pSoldier->aiData.bUnderFire + pSoldier->ShockLevelPercent() / 2) &&
			// sevenfm_AI: FindDrug returns NO_SLOT (-1) when not found
			FindDrug(pSoldier, DRUG_ADRENALINE) != NO_SLOT &&
			// sevenfm_AI: pass pSoldier->sGridNo instead of TRUE (gridno 1)
			(!AnyCoverAtSpot(pSoldier, pSoldier->sGridNo) && !SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE) || AICheckSpotUnderAttack(pSoldier, pSoldier->sGridNo, FALSE)))
		{
			BOOLEAN fClimbingNecessary;
			INT32 sClimbGridNo;
			INT32 sPathCost = EstimatePathCostToLocation(pSoldier, m_sClosestOpponent, m_bOpponentLevel, FALSE, &fClimbingNecessary, &sClimbGridNo);

			if (sPathCost != 0 && sPathCost < APBPConstants[AP_MAXIMUM] * 2)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("cowering/high shock, use adrenaline drug"));
				pSoldier->aiData.usActionData = DRUG_ADRENALINE;
				pSoldier->aiData.bAction = AI_ACTION_USE_DRUG;
				return TRUE;
			}
		}
	}
	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedMortarAndLauncher()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;
	INT32 sCheckGridNo;

			DebugAI(AI_MSG_TOPIC, pSoldier, String("[mortar/grenade launcher]"));
			m_BestThrow.ubPossible = FALSE;    // by default, assume Throwing isn't possible
			CheckIfTossPossible(pSoldier, &m_BestThrow);

			if (m_BestThrow.ubPossible)
				DebugAI(AI_MSG_INFO, pSoldier, String("throw possible"));
			else
				DebugAI(AI_MSG_INFO, pSoldier, String("throw not possible"));

			if (m_BestThrow.ubPossible)
			{
				// sevenfm: allow using mortars, grenade launchers, flares and non lethal grenades in RED state
				if (Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].mortar ||
					//Item[pSoldier->inv[ BestThrow.bWeaponIn ].usItem].cannon ||
					Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].rocketlauncher ||
					Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].grenadelauncher ||
					Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].flare ||
					Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].usItemClass & IC_GRENADE)
				{
					// if firing mortar make sure we have room
					if (Item[pSoldier->inv[m_BestThrow.bWeaponIn].usItem].mortar)
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("using mortar, check room to deploy"));

						ubOpponentDir = AIDirection(pSoldier->sGridNo, m_BestThrow.sTarget);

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
								if (iPathCost != 0 && iPathCost + m_BestThrow.ubAPCost + GetAPsToLook(pSoldier) + GetAPsCrouch(pSoldier, FALSE) <= pSoldier->bActionPoints)
								{
									DebugAI(AI_MSG_INFO, pSoldier, String("moving backwards to have more room to deploy mortar, reverse mode: %d", bReverse));
									pSoldier->aiData.usActionData = sCheckGridNo;
									pSoldier->bReverse = bReverse;

									DebugAI(AI_MSG_INFO, pSoldier, String("prepare next action throw at spot %d level %d aimtime %d", m_BestThrow.sTarget, m_BestThrow.bTargetLevel, m_BestThrow.ubAimTime));

									// if necessary, swap the usItem
									if (m_BestThrow.bWeaponIn != HANDPOS)
									{
										DebugAI(AI_MSG_INFO, pSoldier, String("rearrange pocket"));
										RearrangePocket(pSoldier, HANDPOS, m_BestThrow.bWeaponIn, FOREVER);
									}

									pSoldier->aiData.usNextActionData = m_BestThrow.sTarget;
									pSoldier->aiData.bNextTargetLevel = m_BestThrow.bTargetLevel;
									pSoldier->aiData.bAimTime = m_BestThrow.ubAimTime;

									pSoldier->aiData.bNextAction = AI_ACTION_TOSS_PROJECTILE;

									pSoldier->aiData.bAction = AI_ACTION_GET_CLOSER;
									return TRUE;
								}
							}

							// can't fire!
							m_BestThrow.ubPossible = FALSE;
						}
					}

					// if still possible
					if (m_BestThrow.ubPossible)
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("prepare throw at spot %d level %d aimtime %d", m_BestThrow.sTarget, m_BestThrow.bTargetLevel, m_BestThrow.ubAimTime));

						// if necessary, swap the usItem
						if (m_BestThrow.bWeaponIn != HANDPOS)
						{
							DebugAI(AI_MSG_INFO, pSoldier, String("rearrange pocket"));
							RearrangePocket(pSoldier, HANDPOS, m_BestThrow.bWeaponIn, FOREVER);
						}

						// sevenfm: correctly set weapon mode for attached GL
						if (IsGrenadeLauncherAttached(&pSoldier->inv[HANDPOS]))
						{
							DebugAI(AI_MSG_INFO, pSoldier, String("set attached GL mode"));
							pSoldier->bWeaponMode = WM_ATTACHED_GL;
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
			}
			else		// toss/throw/launch not possible
			{
				// WDS - Fix problem when there is no "best thrown" weapon (i.e., BestThrow.bWeaponIn == NO_SLOT)
				// if this dude has a long-range weapon on him (longer than normal
				// sight range), and there's at least one other team-mate around, and
				// spotters haven't already been called for, then DO SO!

				if ((m_BestThrow.bWeaponIn != NO_SLOT) &&
					(CalcMaxTossRange(pSoldier, pSoldier->inv[m_BestThrow.bWeaponIn].usItem, TRUE) > MaxNormalDistanceVisible()) &&
					(gTacticalStatus.Team[pSoldier->bTeam].bMenInSector > 1) &&
					gTacticalStatus.ubSpottersCalledForBy == NOBODY)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("throw not possible, call for spotters!"));

					// then call for spotters!  Uses up the rest of his turn (whatever
					// that may be), but from now on, BLACK AI NPC may radio sightings!
					gTacticalStatus.ubSpottersCalledForBy = pSoldier->ubID;

					pSoldier->aiData.usActionData = NOWHERE;
					pSoldier->aiData.bAction = AI_ACTION_NONE;
					return TRUE;
				}
			}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedSniperFireAndSpotters()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

				// SNIPER!
				DebugAI(AI_MSG_TOPIC, pSoldier, String("[sniper fire]"));

				if (SoldierAI(pSoldier))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("possible %d, CTH=%d", m_BestShot.ubPossible, m_BestShot.ubChanceToReallyHit));

					if (m_BestShot.ubPossible &&
						m_BestShot.bWeaponIn != NO_SLOT &&
						m_BestShot.ubOpponent != NOBODY &&
						MercPtrs[m_BestShot.ubOpponent] &&
						// check min chance to hit, always allow shooting when under fire
						m_BestShot.ubChanceToReallyHit > 1 &&												// not suppression fire
						(m_BestShot.ubChanceToReallyHit > 10 || pSoldier->aiData.bUnderFire) &&			// prevent from shooting with low CTH unless for self defense
						Chance(m_BestShot.ubChanceToReallyHit + 25 * pSoldier->aiData.bUnderFire) &&		// randomize + bonus when under attack
						// shoot only if we know exact location or can see target after turning
						(PublicKnowledge(pSoldier->bTeam, m_BestShot.ubOpponent) == SEEN_CURRENTLY ||
						MercPtrs[m_BestShot.ubOpponent]->sGridNo == m_BestShot.sTarget && MercPtrs[m_BestShot.ubOpponent]->pathing.bLevel == m_BestShot.bTargetLevel ||
						LOS_Soldier(pSoldier, MercPtrs[m_BestShot.ubOpponent], LOS_READY, CALC_FROM_ALL_DIRS)))		// can see target after turning
					{
						// then do it! The functions have already made sure that we have a
						// pair of worthy opponents, etc., so we're not just wasting our time

						// if necessary, swap the usItem from holster into the hand position
						DebugMsg(TOPIC_JA2, DBG_LEVEL_3, "decideactionred: sniper shot possible!");

						if (m_BestShot.bWeaponIn != HANDPOS)
							RearrangePocket(pSoldier, HANDPOS, m_BestShot.bWeaponIn, FOREVER);

						if (AIRoleSniper(pSoldier))
						{
							ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_SNIPER]);
						}

						//pSoldier->aiData.usActionData	= BestShot.sTarget;
						pSoldier->bTargetLevel = m_BestShot.bTargetLevel;
						pSoldier->aiData.bAimTime = m_BestShot.ubAimTime;
						pSoldier->bScopeMode = m_BestShot.bScopeMode;
						pSoldier->bDoAutofire = 0;
						pSoldier->bDoBurst = 0;

						INT16 sReserveAP = APBPConstants[AP_PRONE] + APBPConstants[AP_LOOK_CROUCHED];
						// reserve APs to hide if no cover or enemy is close
						if (Chance(SoldierDifficultyLevel(pSoldier) * 25) && 
							(!AnyCoverAtSpot(pSoldier, pSoldier->sGridNo) || PythSpacesAway(pSoldier->sGridNo, m_BestShot.sTarget) < DAY_VISION_RANGE / 2))
						{
							sReserveAP = APBPConstants[AP_MINIMUM] / 2;
						}

						// sevenfm: try to reserve AP by lowering aim time if needed
						INT16 sActualAimAP = CalcAPCostForAiming(pSoldier, m_BestShot.sTarget, (INT8)pSoldier->aiData.bAimTime);
						while (pSoldier->aiData.bAimTime > 0 && pSoldier->bActionPoints < m_BestShot.ubAPCost + sActualAimAP + sReserveAP)
						{
							pSoldier->aiData.bAimTime--;
							sActualAimAP = CalcAPCostForAiming(pSoldier, m_BestShot.sTarget, (INT8)pSoldier->aiData.bAimTime);
							DebugAI(AI_MSG_INFO, pSoldier, String("Lower aim to %d to allow reserving AP, new Aim AP cost=%d", pSoldier->aiData.bAimTime, sActualAimAP));
						}

						if (gAnimControl[pSoldier->usAnimState].ubEndHeight != m_BestShot.ubStance  &&
							IsValidStance(pSoldier, m_BestShot.ubStance))
						{
							pSoldier->aiData.bNextAction = AI_ACTION_FIRE_GUN;
							pSoldier->aiData.usNextActionData = m_BestShot.sTarget;
							pSoldier->aiData.bNextTargetLevel = m_BestShot.bTargetLevel;
							pSoldier->aiData.usActionData = m_BestShot.ubStance;

							DebugAI(AI_MSG_INFO, pSoldier, String("Change stance before shooting"));
							pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
							return TRUE;
						}
						else
						{
							pSoldier->aiData.usActionData = m_BestShot.sTarget;
							pSoldier->aiData.bAction = AI_ACTION_FIRE_GUN;
							return TRUE;
						}
					}
				}

				// if this dude has a long-range weapon on him (longer than normal
				// sight range), and there's at least one other team-mate around, and
				// spotters haven't already been called for, then DO SO!

				if (SoldierAI(pSoldier) &&
					AIRoleSniper(pSoldier) &&
					(gTacticalStatus.Team[pSoldier->bTeam].bMenInSector > 1) &&
					gTacticalStatus.ubSpottersCalledForBy == NOBODY &&
					IsActionAffordable(pSoldier, AI_ACTION_FAKE_ALERT))
				{
					// then call for spotters!  Uses up the rest of his turn (whatever
					// that may be), but from now on, BLACK AI NPC may radio sightings!
					gTacticalStatus.ubSpottersCalledForBy = pSoldier->ubID;
					DebugMsg(TOPIC_JA2, DBG_LEVEL_3, "decideactionred: calling for sniper spotters");
					pSoldier->aiData.usActionData = NOWHERE;
					pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
					return TRUE;
				}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedSuppressionFire()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

				//RELOADING
				DebugAI(AI_MSG_TOPIC, pSoldier, String("[reload before checking suppression fire]"));

				// WarmSteel - Because of suppression fire, we need enough ammo to even consider suppressing
				// This means we need to reload. Also reload if we're just plainly low on bullets.
				if (m_BestShot.bWeaponIn != NO_SLOT &&
					pSoldier->bActionPoints > APBPConstants[AP_MINIMUM] &&
					(m_fSafeSpot || !m_fDangerousSpot && !GuySawEnemy(pSoldier, SEEN_LAST_TURN) || AIRoleMachinegunner(pSoldier) && Chance(50) || Chance(20)) &&
					!pSoldier->RushAttackAdvance() &&
					IsGunAutofireCapable(&pSoldier->inv[m_BestShot.bWeaponIn]) &&
					Weapon[pSoldier->inv[m_BestShot.bWeaponIn].usItem].swapClips &&
					pSoldier->inv[m_BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft < gGameExternalOptions.ubAISuppressionMinimumAmmo &&
					GetMagSize(&pSoldier->inv[m_BestShot.bWeaponIn]) >= gGameExternalOptions.ubAISuppressionMinimumMagSize)
					//|| pSoldier->inv[BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft < (UINT8)(GetMagSize(&pSoldier->inv[BestShot.bWeaponIn]) / 4)))
				{
					// HEADROCK HAM 5: Fixed an issue where no ammo was found, leading to a crash when overloading the
					// inventory vector (bAmmoSlot = -1...)
					INT8 bAmmoSlot = FindAmmoToReload(pSoldier, m_BestShot.bWeaponIn, NO_SLOT);
					if (bAmmoSlot > -1)
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("found ammo slot %d item %d for weapon in slot %d item %d", bAmmoSlot, pSoldier->inv[bAmmoSlot].usItem, m_BestShot.bWeaponIn, pSoldier->inv[m_BestShot.bWeaponIn].usItem));
						OBJECTTYPE * pAmmo = &(pSoldier->inv[bAmmoSlot]);
						if ((*pAmmo)[0]->data.ubShotsLeft > pSoldier->inv[m_BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft && 
							GetAPsToReloadGunWithAmmo(pSoldier, &(pSoldier->inv[m_BestShot.bWeaponIn]), pAmmo) <= (INT16)pSoldier->bActionPoints)
						{
							DebugAI(AI_MSG_INFO, pSoldier, String("new ammo %d remaining ammo %d", (*pAmmo)[0]->data.ubShotsLeft, pSoldier->inv[m_BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft));
							DebugAI(AI_MSG_INFO, pSoldier, String("reload before checking suppression fire"));
							pSoldier->aiData.usActionData = m_BestShot.bWeaponIn;
							pSoldier->aiData.bAction = AI_ACTION_RELOAD_GUN;
							return TRUE;
						}
					}
				}

				//SUPPRESSION FIRE
				DebugAI(AI_MSG_TOPIC, pSoldier, String("[suppression fire]"));

				BOOLEAN fExtraSuppression = FALSE;
				BOOLEAN fFullmagazine = FALSE;
				BOOLEAN fBigMagazine = FALSE;
				BOOLEAN fSpareMagazine = FALSE;

				if (pSoldier->inv[m_BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft == GetMagSize(&pSoldier->inv[m_BestShot.bWeaponIn]))
					fFullmagazine = TRUE;

				if (pSoldier->inv[m_BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft >= gGameExternalOptions.ubAISuppressionMinimumMagSize)
					fBigMagazine = TRUE;

				if (FindAmmoToReload(pSoldier, m_BestShot.bWeaponIn, NO_SLOT) != NO_SLOT)
					fSpareMagazine = TRUE;

				if (m_BestShot.ubPossible &&
					m_BestShot.bWeaponIn != NO_SLOT &&
					!TileIsOutOfBounds(m_BestShot.sTarget) &&
					m_BestShot.ubOpponent != NOBODY &&
					MercPtrs[m_BestShot.ubOpponent] &&
					!MercPtrs[m_BestShot.ubOpponent]->IsCowering() &&
					!MercPtrs[m_BestShot.ubOpponent]->IsUnconscious() &&
					AISuppressionEffectiveness() > 0 &&

					(pSoldier->RushAttackPrepare() ||
					MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO) ||
					m_fSectorAttack && AIRoleMachinegunner(pSoldier) ||

					// no successful attack
					pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE &&
					!pSoldier->bStealthMode &&
					(fSpareMagazine || fFullmagazine || fBigMagazine) &&
					!TileIsOutOfBounds(m_sClosestOpponent) && PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 2 && (PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < VISION_RANGE + TACTICAL_RANGE / 2 || AIRoleMachinegunner(pSoldier)) &&
					(!AICheckSuccessfulAttack(pSoldier, TRUE) ||
					// sevenfm_AI: early-exit queries
					!AIQuery::HasFriendsBlack(pSoldier, m_sClosestOpponent) ||
					pSoldier->StopSeekValue() > 0 && AIQuery::HasFriendsFlankSameSpot(pSoldier, m_sClosestOpponent) ||
					AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE/ 2))))
				{
					fExtraSuppression = TRUE;
				}

				// suppression fire
				if (m_BestShot.ubPossible &&
					m_BestShot.bWeaponIn != NO_SLOT &&
					!TileIsOutOfBounds(m_BestShot.sTarget) &&
					// check valid opponent for suppression
					m_BestShot.ubOpponent != NOBODY &&
					MercPtrs[m_BestShot.ubOpponent] &&

					// limit suppression when sneaking or flanking
					// sevenfm_AI: early-exit query
					(!pSoldier->bStealthMode || pSoldier->aiData.bUnderFire || pSoldier->StopSeekValue() > 0 || fExtraSuppression || AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE / 2)) &&
					!pSoldier->IsFlanking() &&

					// chance depends on suppression effectiveness, shoot 100% at effectiveness = 100
					(Chance(m_BestShot.ubChanceToReallyHit) || Chance(AISuppressionEffectiveness()) || AIRoleMachinegunner(pSoldier) && AISuppressionEffectiveness() > 0 || fExtraSuppression) &&

					// check weapon capable of autofire and meets requirements for suppression fire
					IsGunAutofireCapable(&pSoldier->inv[m_BestShot.bWeaponIn]) &&
					GetMagSize(&pSoldier->inv[m_BestShot.bWeaponIn]) >= gGameExternalOptions.ubAISuppressionMinimumMagSize &&
					pSoldier->inv[m_BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft >= gGameExternalOptions.ubAISuppressionMinimumAmmo &&
					// check remaining ammo
					(fSpareMagazine || fBigMagazine || fExtraSuppression) &&

					// check overheated gun
					(!gGameExternalOptions.fWeaponOverheating || GetGunOverheatDisplayPercentage(&pSoldier->inv[m_BestShot.bWeaponIn]) < 1.0f) &&

					// don't shoot when in rush attack
					(!pSoldier->RushAttackAdvance() || AIRoleMachinegunner(pSoldier) || Chance(m_BestShot.ubChanceToReallyHit)) &&
					// don't shoot when retreating
					pSoldier->RetreatValue() < RETREAT_DURATION &&					
					// check close enemy
					(DistanceToClosestActiveOpponent(pSoldier, pSoldier->sGridNo) > TACTICAL_RANGE / 4 || Chance(m_BestShot.ubChanceToReallyHit)) &&
					
					// check safe position
					(m_fAnyCover ||
					pSoldier->pathing.bLevel > 0 && m_fProneSightCover ||
					// sevenfm_AI: early-exit query
					!m_fCanBeSeen && NightLight() && AIQuery::HasFriendsFlankSameSpot(pSoldier, m_sClosestThreat) && Chance(50) ||
					pSoldier->aiData.bUnderFire && (pSoldier->ubPreviousAttackerID == m_BestShot.ubOpponent || pSoldier->ubNextToPreviousAttackerID == m_BestShot.ubOpponent || MercPtrs[m_BestShot.ubOpponent]->sLastTarget == pSoldier->sGridNo) ||	// return fire
					fExtraSuppression ||																	// prepare rush
					Chance((m_BestShot.ubChanceToReallyHit + 100) / 4) ||										// 50% chance to fire without cover
					LOS_Soldier(pSoldier, MercPtrs[m_BestShot.ubOpponent], LOS_READY, CALC_FROM_ALL_DIRS)) &&	// can see target after turning

					// avoid friendly fire
					m_BestShot.ubFriendlyFireChance <= MIN_CHANCE_TO_ACCIDENTALLY_HIT_SOMEONE &&
					
					// less chance for SEEKENEMY
					(pSoldier->aiData.bOrders != SEEKENEMY ||
					pSoldier->aiData.bAIMorale < MORALE_FEARLESS ||
					pSoldier->StopSeekValue() > 0 ||
					fExtraSuppression ||
					AIRoleMachinegunner(pSoldier) ||
					pSoldier->aiData.bUnderFire && (pSoldier->ubPreviousAttackerID == m_BestShot.ubOpponent || pSoldier->ubNextToPreviousAttackerID == m_BestShot.ubOpponent || MercPtrs[m_BestShot.ubOpponent]->sLastTarget == pSoldier->sGridNo) ||	// return fire
					LOS_Soldier(pSoldier, MercPtrs[m_BestShot.ubOpponent], LOS_READY, CALC_FROM_ALL_DIRS) ||									// can see opponent after turning
					Chance((100 + TeamPercentKilled(pSoldier->bTeam)) / 2)) &&

					// don't waste bullets shooting at heard enemy at close range unless we know exact location
					(PythSpacesAway(pSoldier->sGridNo, m_BestShot.sTarget) > TACTICAL_RANGE ||												// far enough to shoot safely
					// sevenfm_AI: early-exit query
					PythSpacesAway(pSoldier->sGridNo, m_BestShot.sTarget) > TACTICAL_RANGE / 2 && (fFullmagazine || Chance((m_BestShot.ubChanceToReallyHit + 100) / 4) || m_fAnyCover || pSoldier->pathing.bLevel > 0 && m_fProneSightCover || !m_fCanBeSeen && AIQuery::HasFriendsFlankSameSpot(pSoldier, m_sClosestThreat) || pSoldier->StopSeekValue() > 0 || pSoldier->RushAttackPrepare()) ||	// 50% chance to shoot if less than safe distance
					// 25% chance if at close range and exact location is known
					Chance(m_BestShot.ubChanceToReallyHit) && (PublicKnowledge(pSoldier->bTeam, m_BestShot.ubOpponent) == SEEN_CURRENTLY || MercPtrs[m_BestShot.ubOpponent]->sGridNo == m_BestShot.sTarget && MercPtrs[m_BestShot.ubOpponent]->pathing.bLevel == m_BestShot.bTargetLevel) ||
					LOS_Soldier(pSoldier, MercPtrs[m_BestShot.ubOpponent], LOS_READY, CALC_FROM_ALL_DIRS)) &&									// can see target after turning

					// shoot through wall check
					(m_BestShot.ubChanceToReallyHit >= 1 ||
					LOS_Soldier(pSoldier, MercPtrs[m_BestShot.ubOpponent], LOS_READY, CALC_FROM_ALL_DIRS) ||									// can see opponent after turning
					//LOS_Virtual(pSoldier, BestShot.sTarget, BestShot.bTargetLevel, ANIM_STAND, LOS_NORMAL, NO_DISTANCE_LIMIT) ||			// can suppress opponent
					LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, m_BestShot.sTarget, m_BestShot.bTargetLevel, NO_DISTANCE_LIMIT)) &&	// have standing LOS

					// reduce chance to shoot if target is beyond weapon range
					(m_fAnyCover ||
					pSoldier->pathing.bLevel > 0 && m_fProneSightCover ||
					//!fCanBeSeen && CountFriendsFlankSameSpot(pSoldier, sClosestThreat) ||
					pSoldier->StopSeekValue() > 0 ||
					fExtraSuppression ||												// prepare rush
					!AICheckSuccessfulAttack(pSoldier, TRUE) && CountCorpses(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE, FALSE) > 0 ||
					pSoldier->aiData.bUnderFire && (pSoldier->ubPreviousAttackerID == m_BestShot.ubOpponent || pSoldier->ubNextToPreviousAttackerID == m_BestShot.ubOpponent || MercPtrs[m_BestShot.ubOpponent]->sLastTarget == pSoldier->sGridNo) ||	// return fire
					Chance(100 * (GunRange(&pSoldier->inv[m_BestShot.bWeaponIn], pSoldier) / CELL_X_SIZE) / PythSpacesAway(pSoldier->sGridNo, m_BestShot.sTarget)))

					//CheckSuppressionDirection( pSoldier, Menptr[BestShot.ubOpponent].sGridNo, Menptr[BestShot.ubOpponent].pathing.bLevel ) &&
					)
				{
					// then do it!
					DebugAI(AI_MSG_INFO, pSoldier, String("suppression fire possible! target %d level %d aim %d", m_BestShot.sTarget, m_BestShot.bTargetLevel, m_BestShot.ubAimTime));

					// if necessary, swap the usItem from holster into the hand position
					if (m_BestShot.bWeaponIn != HANDPOS)
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("rearrange pocket"));
						RearrangePocket(pSoldier, HANDPOS, m_BestShot.bWeaponIn, FOREVER);
						// sevenfm: correct bWeaponIn for possible use later
						m_BestShot.bWeaponIn = HANDPOS;
					}

					pSoldier->bTargetLevel = m_BestShot.bTargetLevel;
					pSoldier->bDoAutofire = 0;
					pSoldier->bDoBurst = 1;
					pSoldier->bAimShotLocation = AIM_SHOT_RANDOM;
					// new code by Asdow
					OBJECTTYPE &weapon = pSoldier->inv[m_BestShot.bWeaponIn];
					UINT16 ubRemainingAmmo = weapon[0]->data.gun.ubGunShotsLeft;

					INT16 ubBurstAPs = 0;
					FLOAT dTotalRecoil = 0;
					INT32 sActualAimAP;
					UINT8 ubAutoPenalty;
					UINT8 ubMinAuto = 5;
					INT16 sReserveAP = APBPConstants[AP_PRONE] + APBPConstants[AP_LOOK_CROUCHED];
					INT8 bAmmoSlot = FindAmmoToReload(pSoldier, HANDPOS, NO_SLOT);
					BOOLEAN fSafeDistance = (PythSpacesAway(pSoldier->sGridNo, m_BestShot.sTarget) >= TACTICAL_RANGE / 2);

					// possible remove aim
					if (m_BestShot.ubAimTime > 0 &&
						!UsingNewCTHSystem() &&
						(Chance((100 - m_BestShot.ubChanceToReallyHit) * (100 - m_BestShot.ubChanceToReallyHit) / 100) || pSoldier->RushAttackPrepare()))
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("set ubAimTime = 0 for OCTH suppression"));
						m_BestShot.ubAimTime = 0;
					}

					// possibly use alt mode
					if (pSoldier->IsMercBodyType() &&
						pSoldier->RushAttackPrepare() && 
						!AIRoleMachinegunner(pSoldier) &&
						m_BestShot.bScopeMode != USE_ALT_WEAPON_HOLD &&
						gGameExternalOptions.ubAllowAlternativeWeaponHolding == 3 &&
						pSoldier->AnimEndHeight() > ANIM_PRONE &&
						IsValidStance(pSoldier, ANIM_STAND) &&
						PickSoldierReadyAnimation(pSoldier, FALSE, TRUE) != INVALID_ANIMATION &&
						Item[pSoldier->inv[HANDPOS].usItem].twohanded &&
						(!WeaponReady(pSoldier) || m_BestShot.ubStance != pSoldier->AnimEndHeight()) &&
						SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE))
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("set ubAimTime = 0, set bScopeMode = USE_ALT_WEAPON_HOLD for suppression when preparing for rush attack"));
						m_BestShot.ubAimTime = 0;
						m_BestShot.bScopeMode = USE_ALT_WEAPON_HOLD;
						m_BestShot.ubStance = ANIM_STAND;
					}

					pSoldier->bScopeMode = m_BestShot.bScopeMode;
					pSoldier->aiData.bAimTime = m_BestShot.ubAimTime;

					// reserve APs to hide if no cover or enemy is close
					if (!m_fAnyCover || !fSafeDistance)
					{
						sReserveAP = APBPConstants[AP_MINIMUM] / 2;
					}

					if (fSafeDistance &&
						((m_fAnyCover || InARoom(pSoldier->sGridNo) && pSoldier->pathing.bLevel == 0) &&
						m_fProneSightCover ||
						pSoldier->RushAttackPrepare()))
					{
						sReserveAP = 0;
					}

					if (PythSpacesAway(pSoldier->sGridNo, m_BestShot.sTarget) > DAY_VISION_RANGE || 
						m_fAnyCover && fSafeDistance ||
						pSoldier->aiData.bUnderFire && fSafeDistance)
					{
						ubMinAuto *= 2;
					}

					sActualAimAP = CalcAPCostForAiming(pSoldier, m_BestShot.sTarget, (INT8)pSoldier->aiData.bAimTime);

					if (UsingNewCTHSystem())
					{
						// sevenfm_AI: reuse per-volley equipment recoil estimate (1dot13 b449e98a7)
						const AIRecoilEstimate recoil(pSoldier, &weapon);
						do
						{
							pSoldier->bDoAutofire++;
							dTotalRecoil += recoil.ForShot(pSoldier->bDoAutofire);
							ubBurstAPs = CalcAPsToAutofire(pSoldier->CalcActionPoints(), &weapon, pSoldier->bDoAutofire, pSoldier);
						} while (pSoldier->bActionPoints >= m_BestShot.ubAPCost + sActualAimAP + ubBurstAPs + sReserveAP &&
							ubRemainingAmmo >= pSoldier->bDoAutofire &&
							pSoldier->bDoAutofire <= 30 &&
							(dTotalRecoil <= 20.0f ||
							pSoldier->bDoAutofire < ubMinAuto || 
							MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO) || 
							pSoldier->RushAttackPrepare() || 
							m_fAnyCover && Weapon[weapon.usItem].ubWeaponType == GUN_LMG));
					}
					else
					{
						ubAutoPenalty = GetAutoPenalty(pSoldier, &weapon, pSoldier->AnimEndHeight() == ANIM_PRONE);
						do
						{
							pSoldier->bDoAutofire++;
							ubBurstAPs = CalcAPsToAutofire(pSoldier->CalcActionPoints(), &weapon, pSoldier->bDoAutofire, pSoldier);
						} while (pSoldier->bActionPoints >= m_BestShot.ubAPCost + sActualAimAP + ubBurstAPs + sReserveAP &&
							ubRemainingAmmo >= pSoldier->bDoAutofire &&
							pSoldier->bDoAutofire <= 30 &&
							(ubAutoPenalty * pSoldier->bDoAutofire <= 80 || 
							pSoldier->bDoAutofire < ubMinAuto || 
							MercUnderTheInfluence(pSoldier, DRUG_TYPE_PSYCHO) || 
							pSoldier->RushAttackPrepare() || 
							m_fAnyCover && Weapon[weapon.usItem].ubWeaponType == GUN_LMG ||
							m_fAnyCover && bAmmoSlot != NO_SLOT));
					}

					pSoldier->bDoAutofire--;

					// Make sure we decided to fire at least one shot!
					ubBurstAPs = CalcAPsToAutofire(pSoldier->CalcActionPoints(), &weapon, pSoldier->bDoAutofire, pSoldier);
					DebugAI(AI_MSG_INFO, pSoldier, String("autofire shots %d APcost %d burst AP %d aimtime %d reserve AP %d", pSoldier->bDoAutofire, m_BestShot.ubAPCost, ubBurstAPs, sActualAimAP, sReserveAP));

					// minimum 3 bullets
					if (pSoldier->bDoAutofire >= 3 && pSoldier->bActionPoints >= m_BestShot.ubAPCost + sActualAimAP + ubBurstAPs + sReserveAP)
					{
						// try to shoot higher to avoid hitting cover
						SOLDIERTYPE *pTargetSoldier = SimpleFindSoldier(m_BestShot.sTarget, m_BestShot.bTargetLevel);
						if (!pTargetSoldier)
						{
							// if shooting at empty tile, increase bTargetCubeLevel
							pSoldier->bTargetCubeLevel = 1;

							if (SoldierToLocationChanceToGetThrough(pSoldier, m_BestShot.sTarget, m_BestShot.bTargetLevel, pSoldier->bTargetCubeLevel, NOBODY) < OK_CHANCE_TO_GET_THROUGH)
								pSoldier->bTargetCubeLevel = 2;

							if (SoldierToLocationChanceToGetThrough(pSoldier, m_BestShot.sTarget, m_BestShot.bTargetLevel, pSoldier->bTargetCubeLevel, NOBODY) < OK_CHANCE_TO_GET_THROUGH)
								pSoldier->bTargetCubeLevel = 3;
						}
						else
						{
							// if shooting at soldier, try to aim at head
							if (SoldierToSoldierBodyPartChanceToGetThrough(pSoldier, pTargetSoldier, AIM_SHOT_TORSO) < OK_CHANCE_TO_GET_THROUGH &&
								SoldierToSoldierBodyPartChanceToGetThrough(pSoldier, pTargetSoldier, AIM_SHOT_HEAD) > OK_CHANCE_TO_GET_THROUGH &&
								!(pSoldier->IsMaleBodyType() && pTargetSoldier->HasStunningLooks() && PersonalSeenKnowledge(pSoldier, pTargetSoldier->ubID)))
								pSoldier->bAimShotLocation = AIM_SHOT_HEAD;
						}

						if (gAnimControl[pSoldier->usAnimState].ubEndHeight != m_BestShot.ubStance &&
							IsValidStance(pSoldier, m_BestShot.ubStance))
						{
							pSoldier->aiData.bNextAction = AI_ACTION_FIRE_GUN;
							pSoldier->aiData.usNextActionData = m_BestShot.sTarget;
							pSoldier->aiData.bNextTargetLevel = m_BestShot.bTargetLevel;
							pSoldier->aiData.usActionData = m_BestShot.ubStance;

							DebugAI(AI_MSG_INFO, pSoldier, String("Change stance before shooting"));

							// show "suppression fire" message only if opponent cannot be seen after turning
							if(!LOS_Soldier(pSoldier, MercPtrs[m_BestShot.ubOpponent], LOS_READY, CALC_FROM_ALL_DIRS))
								ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_SUPPRESSIONFIRE]);

							pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
							return TRUE;
						}
						else
						{
							pSoldier->aiData.usActionData = m_BestShot.sTarget;

							// show "suppression fire" message only if opponent cannot be seen after turning
							if (!LOS_Soldier(pSoldier, MercPtrs[m_BestShot.ubOpponent], LOS_READY, CALC_FROM_ALL_DIRS))
								ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_SUPPRESSIONFIRE]);

							pSoldier->aiData.bAction = AI_ACTION_FIRE_GUN;
							return TRUE;
						}
					}
					else
					{
						pSoldier->bDoBurst = 0;
						pSoldier->bDoAutofire = 0;
					}
				}
				// suppression not possible, do something else

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedFriendCoverSmoke()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

		// use smoke to cover friend
		DebugAI(AI_MSG_TOPIC, pSoldier, String("[use smoke to cover friend]"));
		if (gfTurnBasedAI &&
			SoldierAI(pSoldier) &&
			!pSoldier->bBlindedCounter &&
			!m_bInWater &&
			!m_bInGas &&
			!pSoldier->IsFlanking() &&
			pSoldier->CheckInitialAP() &&
			!pSoldier->aiData.bUnderFire &&
			SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) &&
			!AIRoleSniper(pSoldier) &&
			!AIRoleMachinegunner(pSoldier) &&
			!AIRoleMortarOperator(pSoldier) &&
			Chance(100 - min(100, 10 * CountPublicKnownEnemies(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE))) &&
			!GuySawEnemy(pSoldier, SEEN_LAST_TURN))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("check if we can cover friend with smoke"));

			CheckTossFriendSmoke(pSoldier, &m_BestThrow);

			if (m_BestThrow.ubPossible)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("prepare throw at spot %d level %d aimtime %d", m_BestThrow.sTarget, m_BestThrow.bTargetLevel, m_BestThrow.ubAimTime));

				// start retreating for several turns
				if (m_BestThrow.ubOpponent != NOBODY && 
					MercPtrs[m_BestThrow.ubOpponent]->bTacticalOrder == TACTICAL_ORDER_NONE)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("start retreat counter for %d", m_BestThrow.ubOpponent));
					MercPtrs[m_BestThrow.ubOpponent]->RetreatStart(RETREAT_DURATION);
				}

				pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
				return TRUE;
			}
		}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedSniperMortarAndSuppression()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[sniper fire/use mortar]"));

	// can't do this in realtime, because the player could be shooting a gun or whatever at the same time!
	if( gfTurnBasedAI &&
		!m_bInWater &&
		!m_bInGas &&
		!pSoldier->IsFlanking())
	{
		if ((pSoldier->usSoldierFlagMask2 & SOLDIER_ALLOW_RED_SHOOTING_CODE) && (pSoldier->CheckInitialAP() || AllowComplexAI(pSoldier)))
		{
			if (pSoldier->CheckInitialAP())
				DebugAI(AI_MSG_INFO, pSoldier, String("new turn, allow Red shooting code"));
			else if (pSoldier->usSoldierFlagMask2 & SOLDIER_ALLOW_RED_SHOOTING_CODE)
				DebugAI(AI_MSG_INFO, pSoldier, String("soldier at new spot, allow Red shooting code"));

			// reset flag until new turn starts or soldier moves to new tile
			pSoldier->usSoldierFlagMask2 &= ~SOLDIER_ALLOW_RED_SHOOTING_CODE;

			if ( TryRedMortarAndLauncher() )
				return TRUE;

			// sevenfm: moved CanNPCAttack() check here
			if (CanNPCAttack(pSoldier) == TRUE)
			{
				// sevenfm: set bAimShotLocation
				pSoldier->bAimShotLocation = AIM_SHOT_RANDOM;
				CheckIfShotPossible(pSoldier, &m_BestShot);

				if (m_BestShot.ubPossible)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("shot is possible, weapon slot %d, target %d, level %d, opponent %d, AP cost %d, Aim time %d, CTH %d, friendly fire %d", m_BestShot.bWeaponIn, m_BestShot.sTarget, m_BestShot.bTargetLevel, m_BestShot.ubOpponent, m_BestShot.ubAPCost, m_BestShot.ubAimTime, m_BestShot.ubChanceToReallyHit, m_BestShot.ubFriendlyFireChance));
					if (m_BestShot.bWeaponIn != NO_SLOT)
					{
						DebugAI(AI_MSG_INFO, pSoldier, String("weapon %d ammo %d / %d", pSoldier->inv[m_BestShot.bWeaponIn].usItem, pSoldier->inv[m_BestShot.bWeaponIn][0]->data.gun.ubGunShotsLeft, GetMagSize(&pSoldier->inv[m_BestShot.bWeaponIn])));
					}
				}
				else
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("shot not possible"));
				}

				if ( TryRedSniperFireAndSpotters() )
					return TRUE;

				if ( TryRedSuppressionFire() )
					return TRUE;
			}
		}

		if ( TryRedFriendCoverSmoke() )
			return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedReloadSkillsMedicAndAlert()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 iChance;

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[reload when in safe situation]"));
	if (SoldierAI(pSoldier) &&
		!m_bInWater &&
		!m_bInGas &&
		pSoldier->CheckInitialAP() &&
		!pSoldier->RushAttackAdvance() &&
		!pSoldier->IsFlanking() &&
		Chance(25) &&
		m_fSafeSpot &&
		(!gfTurnBasedAI || !pSoldier->aiData.bUnderFire && !GuySawEnemy(pSoldier) && (TileIsOutOfBounds(m_sClosestOpponent) || PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE)))
	{
		INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);
		if (bWeaponIn != NO_SLOT &&			
			pSoldier->inv[bWeaponIn][0]->data.gun.ubGunShotsLeft < GetMagSize(&pSoldier->inv[bWeaponIn]) / 2)
		{
			INT8 bAmmoSlot = FindAmmoToReload(pSoldier, bWeaponIn, NO_SLOT);
			if (bAmmoSlot > -1)
			{
				OBJECTTYPE * pAmmo = &(pSoldier->inv[bAmmoSlot]);
				if ((*pAmmo)[0]->data.ubShotsLeft > pSoldier->inv[bWeaponIn][0]->data.gun.ubGunShotsLeft && GetAPsToReloadGunWithAmmo(pSoldier, &(pSoldier->inv[bWeaponIn]), pAmmo) <= (INT16)pSoldier->bActionPoints)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("reload in safe situation"));
					pSoldier->aiData.usActionData = bWeaponIn;
					pSoldier->aiData.bAction = AI_ACTION_RELOAD_GUN;
					return TRUE;
				}
			}
		}
	}

	if ( TryTraitSkills() )
		return TRUE;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[free prisoners]"));
	////////////////////////////////////////////////////////////////////////////
	// IF YOU SEE CAPTURED FRIENDS, FREE THEM!
	////////////////////////////////////////////////////////////////////////////

	// Flugente: if we see one of our buddies captured, it is a clear sign of enemy activity!
	if( gGameExternalOptions.fAllowPrisonerSystem && 
		pSoldier->bTeam == ENEMY_TEAM &&
		!pSoldier->aiData.bUnderFire &&
		!pSoldier->bBlindedCounter &&
		!GuySawEnemy(pSoldier) )
	{
		UINT8 ubPerson = GetClosestFlaggedSoldierID( pSoldier, DAY_VISION_RANGE, ENEMY_TEAM, SOLDIER_POW, TRUE );		

		if ( ubPerson != NOBODY )
		{
			DebugAI( AI_MSG_TOPIC, pSoldier, String("found prisoner %d", ubPerson));

			// if we are close, we can release this guy
			// possible only if not handcuffed (binders can be opened, handcuffs not)
			// sevenfm: allow soldiers with tools or locksmith kits to open handcuffs, also technicians can open handcuffs
			if (!MercPtrs[ubPerson]->inv[HANDPOS].exists() ||
				!HasItemFlag( (&(MercPtrs[ubPerson]->inv[HANDPOS]))->usItem, HANDCUFFS ) ||
				!Item[(&(MercPtrs[ubPerson]->inv[HANDPOS]))->usItem].metal ||
				FindToolkit( MercPtrs[ubPerson] ) != NO_SLOT ||
				FindLocksmithKit( MercPtrs[ubPerson] ) != NO_SLOT)
				//HAS_SKILL_TRAIT( MercPtrs[ubPerson], TECHNICIAN_NT ) )
			{
				if ( SpacesAway(pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo) <= 1 )
				{
					// see if we are facing this person
					UINT8 ubDesiredMercDir = AIDirection(pSoldier->sGridNo, MercPtrs[ubPerson]->sGridNo);

					// if not already facing in that direction,
					if (pSoldier->ubDirection != ubDesiredMercDir)
					{
						if (pSoldier->InternalIsValidStance(ubDesiredMercDir, gAnimControl[pSoldier->usAnimState].ubEndHeight))
						{
							pSoldier->aiData.usActionData = ubDesiredMercDir;
							//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"[%d] turn to handcuffed soldier", pSoldier->ubID);
							pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
							return TRUE;
						}						
					}
					else
					{
						//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"[%d] free prisoner %d", pSoldier->ubID, MercPtrs[ubPerson]->ubID);
						pSoldier->aiData.bAction = AI_ACTION_FREE_PRISONER;
						return TRUE;
					}					
				}
				else
				{
					pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier, MercPtrs[ubPerson]->sGridNo, 0, AI_ACTION_SEEK_FRIEND, 0);

					// check path for dangerous places
					if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
					{
						INT16 sLoop;
						INT32 sCheckGridNo = pSoldier->sGridNo;
						for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)							
						{
							sCheckGridNo = NewGridNo( sCheckGridNo,DirectionInc( (UINT8) (pSoldier->pathing.usPathingData[sLoop]) ) );
							// stop if found fresh corpse near spot and enemy can attack me at spot
							if( CorpseWarning(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel) &&
								EnemyCanAttackSpot(pSoldier, sCheckGridNo,  pSoldier->pathing.bLevel) )
							{
								pSoldier->aiData.usActionData = NOWHERE;
								break;
							}
						}
					}

					if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
					{
						//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"[%d] move to handcuffed friend %d", pSoldier->ubID, MercPtrs[ubPerson]->ubID);
						pSoldier->aiData.bAction = AI_ACTION_SEEK_FRIEND;
						return TRUE;
					}
				}
			}
		}
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[medic]"));
	if (DecideMedicCombat(pSoldier))
		return TRUE;	

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Calculate AI morale]"));

	// calculate our morale
	pSoldier->aiData.bAIMorale = CalcMorale(pSoldier);
	DebugAI( AI_MSG_INFO, pSoldier, String("AI morale %d", pSoldier->aiData.bAIMorale));
	// WDS DEBUG - this will make all enemies run away (to test retreating into occupied sector bugs)
	//	pSoldier->aiData.bAIMorale = MORALE_HOPELESS;

	// if a guy is feeling REALLY discouraged, he may continue to run like hell
	if (pSoldier->aiData.bAIMorale == MORALE_HOPELESS && 
		m_ubCanMove &&
		(pSoldier->aiData.bUnderFire || GuySawEnemy(pSoldier)))
	{
		DebugMsg (TOPIC_JA2,DBG_LEVEL_3,"decideactionred: run away");
		////////////////////////////////////////////////////////////////////////
		// RUN AWAY TO SPOT FARTHEST FROM KNOWN THREATS (ONLY IF MORALE HOPELESS)
		////////////////////////////////////////////////////////////////////////

		// look for best place to RUN AWAY to (farthest from the closest threat)
		pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents(pSoldier);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			pSoldier->aiData.bAction = AI_ACTION_RUN_AWAY;
			return TRUE;
		}
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[radio RED alert]"));
	////////////////////////////////////////////////////////////////////////////
	// RADIO RED ALERT: determine %chance to call others and report contact
	////////////////////////////////////////////////////////////////////////////

	// if we're a computer merc, and we have the action points remaining to RADIO
	// (we never want NPCs to choose to radio if they would have to wait a turn)
	if (!pSoldier->RaisedAlertThisTurn() &&
		IsActionAffordable(pSoldier, AI_ACTION_RED_ALERT) &&
		pSoldier->bActionPoints > APBPConstants[AP_RADIO] + APBPConstants[AP_MAXIMUM] / 4 &&
		!pSoldier->aiData.bUnderFire &&
		!m_fDangerousSpot &&
		gTacticalStatus.Team[pSoldier->bTeam].bMenInSector > 1)
	{		
		DebugAI( AI_MSG_INFO, pSoldier, String("checking to radio red alert, knowledge %d, aware %d, need radio panic %d", WhatIKnowThatPublicDont(pSoldier, FALSE), gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition, NeedToRadioAboutPanicTrigger()) );

		// if there hasn't been an initial RED ALERT yet in this sector
		if( !gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition || NeedToRadioAboutPanicTrigger() )
			// since I'm at STATUS RED, I obviously know we're being invaded!
			iChance = gbDiff[DIFF_RADIO_RED_ALERT][ SoldierDifficultyLevel( pSoldier ) ];
		else // subsequent radioing (only to update enemy positions, request help)
			// base chance depends on how much new info we have to radio to the others
			iChance = 10 * WhatIKnowThatPublicDont(pSoldier,FALSE);  // use 10 * for RED alert

		DebugAI( AI_MSG_INFO, pSoldier, String("iChance %d", iChance));

		// if I actually know something they don't and I ain't swimming (deep water)
		if (iChance && !m_bInDeepWater)
		{
			// modify base chance according to orders
			switch (pSoldier->aiData.bOrders)
			{
			case STATIONARY:       iChance +=  20;  break;
			case ONGUARD:          iChance +=  15;  break;
			case ONCALL:           iChance +=  10;  break;
			case CLOSEPATROL:                       break;
			case RNDPTPATROL:
			case POINTPATROL:      iChance +=  -5;  break;
			case FARPATROL:        iChance += -10;  break;
			case SEEKENEMY:        iChance += -20;  break;
			}

			// modify base chance according to attitude
			switch (pSoldier->aiData.bAttitude)
			{
			case DEFENSIVE:        iChance +=  20;  break;
			case BRAVESOLO:        iChance += -10;  break;
			case BRAVEAID:                          break;
			case CUNNINGSOLO:      iChance +=  -5;  break;
			case CUNNINGAID:                        break;
			case AGGRESSIVE:       iChance += -20;  break;
			case ATTACKSLAYONLY:		iChance = 0;
			}

			DebugAI( AI_MSG_INFO, pSoldier, String("iChance modified by order and attitude %d", iChance));

			if ( (gTacticalStatus.fPanicFlags & PANIC_TRIGGERS_HERE) && !gTacticalStatus.Team[pSoldier->bTeam].bAwareOfOpposition)
			{
				// ignore morale (which could be really high
			}
			else
			{
				// modify base chance according to morale
				switch (pSoldier->aiData.bAIMorale)
				{
				case MORALE_HOPELESS:  iChance *= 3;    break;
				case MORALE_WORRIED:   iChance *= 2;    break;
				case MORALE_NORMAL:                     break;
				case MORALE_CONFIDENT: iChance /= 2;    break;
				case MORALE_FEARLESS:  iChance /= 3;    break;
				}
				DebugAI( AI_MSG_INFO, pSoldier, String("iChance modified by morale %d", iChance));
			}

			// sevenfm: lower chance to radio if some nearby friend radioed this turn
			iChance = iChance / (1 + CountFriendsUsedRadio(pSoldier, DAY_VISION_RANGE));

			if ((INT16) PreRandom(100) < iChance)
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("decided to radio red alert, iChance = %d", iChance));
				pSoldier->aiData.bAction = AI_ACTION_RED_ALERT;
				return TRUE;
			}
		}
	}
	return FALSE;
}

// sevenfm_AI: true when a garrison defender should hold defensive posture in real-time (not rushing / on adrenaline)
static BOOLEAN HoldGarrisonDefenseInRealtime(SOLDIERTYPE *pSoldier)
{
	return (!gfTurnBasedAI &&
		GarrisonDefense(pSoldier) &&
		!pSoldier->RushAttackActive() &&
		!pSoldier->HasAdrenalineEffect()) ? TRUE : FALSE;
}

BOOLEAN LegacyDecideRed::FindRedDisturbanceAndSeenPath()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 sCheckGridNo;

	DebugAI( AI_MSG_INFO, pSoldier, String("[MAIN RED AI]"));

	// get the location of the closest reachable opponent
	// sevenfm_AI: in real-time garrison defense, skip ClosestReachableDisturbance A* (SEEK_NORMAL is blocked;
	// keep m_sClosestOpponent as reference spot for building/path checks and let FindSeekPositionSpot set SEEK_POSITION)
	if (HoldGarrisonDefenseInRealtime(pSoldier))
	{
		m_sClosestDisturbance = m_sClosestOpponent;
		m_bClosestDisturbanceLevel = m_bOpponentLevel;
		m_sClosestSeekSpot = NOWHERE;
		m_bClosestSeekLevel = pSoldier->pathing.bLevel;
		m_fSeekClimb = FALSE;
		m_ubSeekType = SEEK_NORMAL;
		DebugAI(AI_MSG_INFO, pSoldier, String("garrison defense in realtime - skip ClosestReachableDisturbance A*, ref opp %d level %d", m_sClosestDisturbance, m_bClosestDisturbanceLevel));
	}
	else
	{
		// sevenfm_AI: preserve closest disturbance separately when m_sClosestSeekSpot is overridden by SEEK_POSITION
		m_sClosestDisturbance = ClosestReachableDisturbance(pSoldier, &m_fSeekClimb, m_ubThreatID, m_sThreatSpot, m_bThreatLevel, m_ubSeekType);
		// determine opponent level
		if (m_fSeekClimb)
		{
			if (pSoldier->pathing.bLevel > 0)
				m_bClosestDisturbanceLevel = 0;
			else
				m_bClosestDisturbanceLevel = 1;
		}
		else
		{
			m_bClosestDisturbanceLevel = pSoldier->pathing.bLevel;
		}
		m_sClosestSeekSpot = m_sClosestDisturbance;
		m_bClosestSeekLevel = m_bClosestDisturbanceLevel;
		DebugAI(AI_MSG_INFO, pSoldier, String("closest reachable disturbance %d climb %d threat ID %d spot %d level %d type %d", m_sClosestDisturbance, m_fSeekClimb, m_ubThreatID, m_sThreatSpot, m_bThreatLevel, m_ubSeekType));
	}

	// get the location of possible seen spot of closest opponent
	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Find closest seen opponent spot]"));
	if (gfTurnBasedAI &&
		InARoom(pSoldier->sGridNo) &&
		pSoldier->pathing.bLevel == 0 &&
		!TileIsOutOfBounds(m_sClosestSeekSpot) &&
		!m_fSeekClimb &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestSeekSpot) < TACTICAL_RANGE)
	{
		gubNPCAPBudget = 0;
		gubNPCDistLimit = 0;

		// check path to closest disturbance and find the point where enemy will appear in sight						
		if (FindBestPath(pSoldier, m_sClosestSeekSpot, pSoldier->pathing.bLevel, RUNNING, COPYROUTE, PATH_IGNORE_PERSON_AT_DEST | PATH_THROUGH_PEOPLE))
		{
			INT16 sLoop;
			INT32 sLastSeenSpot = NOWHERE;

			DebugAI(AI_MSG_INFO, pSoldier, String("found path to %d, path size %d ", m_sClosestSeekSpot, pSoldier->pathing.usPathDataSize));
			DebugAI(AI_MSG_INFO, pSoldier, String("check path for seen spots"));

			sCheckGridNo = pSoldier->sGridNo;

			for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
			{
				sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc((UINT8)(pSoldier->pathing.usPathingData[sLoop])));

				if (LOS_Virtual(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS))
				{
					sLastSeenSpot = sCheckGridNo;
				}
			}

			// if found last seen spot
			if (!TileIsOutOfBounds(sLastSeenSpot))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("last seen spot %d level %d", sLastSeenSpot, pSoldier->pathing.bLevel));
				m_sClosestSeenPathSpot = sLastSeenSpot;
			}
		}
		gubNPCAPBudget = 0;
	}

	// sevenfm: avoid light if spot is dangerous
	if (m_ubCanMove &&
		InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		m_fCanBeSeen &&
		pSoldier->aiData.bOrders != STATIONARY &&
		!pSoldier->RushAttackAdvance() &&
		pSoldier->GetBestEquippedFlashLightRange() == 0 &&
		!InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, FALSE) &&
		(pSoldier->aiData.bOrders != SEEKENEMY || !SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) || CountCorpses(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 2, FALSE) > 0) &&
		// sevenfm_AI: early-exit queries
		(AIQuery::HasFriendsFlankSameSpot(pSoldier, m_sClosestSeekSpot) || !AICheckSuccessfulAttack(pSoldier, TRUE) || pSoldier->aiData.bOrders != SEEKENEMY) &&
		!AIQuery::HasFriendsBlack(pSoldier, m_sClosestSeekSpot))
	{
		pSoldier->aiData.usActionData = FindNearbyDarkerSpot( pSoldier );

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			// move as if leaving water or gas
			pSoldier->aiData.bAction = AI_ACTION_LEAVE_WATER_GAS;
			return TRUE;
		}
	}

	// sevenfm: possibly replace m_sClosestSeekSpot with tactical position
	// keep m_sClosestDisturbance, m_ubThreatID, m_sThreatSpot, m_bThreatLevel
	// set m_ubSeekType to SEEK_POSITION
	// sevenfm_AI: gate Seek position by [Tactical AI] SEEK_BEST_POSITION (0..3) and CountNotNeutral() <= AI_SEEK_POSITION_MAX_COMBATANTS
	// (explicit <GarrisonAI>3</GarrisonAI> building defense remains independent); also enabled in real-time via cached FindSeekPositionSpot()
	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Find seek position]"));
	BOOLEAN fDefendBuildings = (GarrisonDefendBuildings(pSoldier) && !pSoldier->RushAttackActive() && !pSoldier->HasAdrenalineEffect());
	if (pSoldier->bTeam == ENEMY_TEAM &&
		m_ubCanMove &&
		pSoldier->bActionPoints > APBPConstants[MAX_AP_CARRIED] &&
		pSoldier->aiData.bOrders != STATIONARY &&
		!pSoldier->SkipCoverCheck() &&
		!pSoldier->usSkillCounter[SOLDIER_COUNTER_COVER] &&
		!pSoldier->RushAttackActive() &&
		!pSoldier->HasAdrenalineEffect() &&
		pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE &&
		m_ubSeekType == SEEK_NORMAL &&
		(fDefendBuildings ||
			(!TileIsOutOfBounds(m_sClosestOpponent) &&
				CountNotNeutral() <= AI_SEEK_POSITION_MAX_COMBATANTS &&
				AllowSeekBestPosition())))
	{
		INT32 sSeekPositionSpot = NOWHERE;
		INT32 sSeekClimbGridNo = NOWHERE;
		INT8 bSeekLevel = pSoldier->pathing.bLevel;

		DebugAI(AI_MSG_INFO, pSoldier, String("find seek position spot"));
		sSeekPositionSpot = FindSeekPositionSpot(pSoldier, m_sClosestOpponent, bSeekLevel, sSeekClimbGridNo);

		if (sSeekPositionSpot == pSoldier->sGridNo && bSeekLevel == pSoldier->pathing.bLevel && TileIsOutOfBounds(sSeekClimbGridNo))
		{
			m_fOptimalSeekPosition = TRUE;
			m_fSeekClimb = FALSE;
			m_sClosestSeekSpot = pSoldier->sGridNo;
			m_bClosestSeekLevel = pSoldier->pathing.bLevel;
			m_ubSeekType = SEEK_POSITION;
			DebugAI(AI_MSG_INFO, pSoldier, String("current spot %d level %d is optimal seek position", m_sClosestSeekSpot, m_bClosestSeekLevel));
		}
		else if (!TileIsOutOfBounds(sSeekPositionSpot))
		{
			if (!TileIsOutOfBounds(sSeekClimbGridNo))
			{
				m_fSeekClimb = TRUE;
				m_sClosestSeekSpot = sSeekClimbGridNo;
				m_bClosestSeekLevel = pSoldier->pathing.bLevel > 0 ? 0 : 1;

				DebugAI(AI_MSG_INFO, pSoldier, String("found seek position climb, spot %d level %d", m_sClosestSeekSpot, m_bClosestSeekLevel));
			}
			else
			{
				m_fSeekClimb = FALSE;
				m_sClosestSeekSpot = sSeekPositionSpot;
				m_bClosestSeekLevel = pSoldier->pathing.bLevel;
				DebugAI(AI_MSG_INFO, pSoldier, String("found seek position, spot %d level %d", m_sClosestSeekSpot, m_bClosestSeekLevel));
			}
			m_ubSeekType = SEEK_POSITION;
		}
		else if (fDefendBuildings)
		{
			m_sClosestSeekSpot = NOWHERE;
			m_fSeekClimb = FALSE;
			DebugAI(AI_MSG_INFO, pSoldier, String("building defense seek found no valid spot - disable outdoor seek"));
		}
	}
	else if (fDefendBuildings && m_ubSeekType == SEEK_NORMAL && (InARoom(pSoldier->sGridNo, NULL) || pSoldier->pathing.bLevel > 0))
	{
		m_sClosestSeekSpot = NOWHERE;
		m_fSeekClimb = FALSE;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Find closest reachable friend]"));
	// sevenfm_AI: skip ClosestReachableFriendInTrouble A* in real-time garrison defense for non-medics (Help is blocked)
	if (HoldGarrisonDefenseInRealtime(pSoldier) && !AIRoleMedic(pSoldier))
	{
		m_sClosestFriend = NOWHERE;
		m_fHelpClimb = FALSE;
		DebugAI(AI_MSG_INFO, pSoldier, String("garrison defense in realtime - skip ClosestReachableFriendInTrouble"));
	}
	else
	{
		m_sClosestFriend = ClosestReachableFriendInTrouble(pSoldier, &m_fHelpClimb);
		DebugAI(AI_MSG_INFO, pSoldier, String("closest reachable friend %d climb %d", m_sClosestFriend, m_fHelpClimb));
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedFlankDirection( BOOLEAN fFlankLeft, INT16 origDir, INT16 currDir )
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 sCheckGridNo;
	INT32 sDangerousSpot;
	INT8 bFlankAction = fFlankLeft ? AI_ACTION_FLANK_LEFT : AI_ACTION_FLANK_RIGHT;
	INT16 sDirDelta;

	if ( fFlankLeft )
	{
		if ( origDir > currDir )
			origDir -= 8;
		sDirDelta = currDir - origDir;
	}
	else
	{
		if ( origDir < currDir )
			origDir += 8;
		sDirDelta = origDir - currDir;
	}

	// stop flanking condition
	// sevenfm_AI: early-exit query
	if ( sDirDelta >= 2 && (sDirDelta > 3 || pSoldier->aiData.bAttitude != CUNNINGSOLO || !AIQuery::HasFriendsBetweenMeAndSpotFromSpot(pSoldier, pSoldier->sTacticalSpot)) )
	{
		// start end flank approach
		pSoldier->StartTacticalOrder( TACTICAL_ORDER_FLANK_APPROACH, pSoldier->sTacticalSpot, pSoldier->bTacticalLevel, 0, 0, END_FLANKING_DURATION );
	}
	else
	{
		pSoldier->aiData.usActionData = FindFlankingSpot( pSoldier, pSoldier->sTacticalSpot, bFlankAction );

		if ( pSoldier->CheckInitialAP() &&
			(TileIsOutOfBounds(pSoldier->aiData.usActionData) || Chance(SoldierDifficultyLevel(pSoldier) * 10)) )
		{
			// check if we can cut fence here
			if ( DecideCuttingFenceFlank(pSoldier) )
				return TRUE;
		}

		if ( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
		{
			if ( FindThrowableGrenade(pSoldier, EXPLOSV_SMOKE) != NO_SLOT )
			{
				// check path for dangerous spots, use smoke to cover movement
				DebugAI( AI_MSG_INFO, pSoldier, String("check flanking path for dangerous spots") );
				gubNPCAPBudget = pSoldier->bActionPoints;
				gubNPCDistLimit = 0;

				sDangerousSpot = NOWHERE;

				if ( PlotPath(pSoldier, pSoldier->aiData.usActionData, NO_COPYROUTE, NO_PLOT, TEMPORARY, (UINT16)DetermineMovementMode(pSoldier, bFlankAction), NOT_STEALTH, FORWARD, pSoldier->bActionPoints) )
				{
					sCheckGridNo = pSoldier->sGridNo;

					// find farthest dangerous spot on flanking path
					for ( INT16 sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++ )
					{
						sCheckGridNo = NewGridNo( sCheckGridNo, DirectionInc((UINT8)(pSoldier->pathing.usPathingData[sLoop])) );

						if ( sCheckGridNo != pSoldier->sGridNo &&
							!TileIsOutOfBounds(sCheckGridNo) &&
							PythSpacesAway(pSoldier->sGridNo, sCheckGridNo) < TACTICAL_RANGE / 2 &&
							!Water(sCheckGridNo, pSoldier->pathing.bLevel) &&
							!InSmoke(sCheckGridNo, pSoldier->pathing.bLevel, TRUE) &&
							!InSmokeNearby(sCheckGridNo, pSoldier->pathing.bLevel) &&
							(CorpseWarning(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel) || InLightAtNight(sCheckGridNo, pSoldier->pathing.bLevel)) &&
							!SightCoverAtSpot(pSoldier, sCheckGridNo, ANIM_STAND, TRUE) )
						{
							CheckTossGrenadeAt( pSoldier, &m_BestThrow, sCheckGridNo, pSoldier->pathing.bLevel, EXPLOSV_SMOKE );
							if ( m_BestThrow.ubPossible )
							{
								sDangerousSpot = sCheckGridNo;
							}
						}
					}
				}
				gubNPCAPBudget = 0;

				// try to use smoke to cover movement
				DebugAI( AI_MSG_TOPIC, pSoldier, String("[try to use smoke to cover flank movement]") );

				if ( !TileIsOutOfBounds(sDangerousSpot) &&
					(Chance(SoldierDifficultyLevel(pSoldier) * 10) || (fFlankLeft && pSoldier->RushAttackPrepare()) || Chance(TeamPercentKilled(pSoldier->bTeam))) )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("check if soldier can cover movement path with smoke") );

					CheckTossGrenadeAt( pSoldier, &m_BestThrow, sDangerousSpot, pSoldier->pathing.bLevel, EXPLOSV_SMOKE );

					if ( m_BestThrow.ubPossible )
					{
						pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
						return TRUE;
					}
				}
			}

			pSoldier->aiData.bAction = bFlankAction;
			return TRUE;
		}
		else
		{
			// wait for next turn if turnbased
			if ( gfTurnBasedAI &&
				pSoldier->bActionPoints < pSoldier->bInitialActionPoints )
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("cannot flank, wait for the next turn") );
				pSoldier->aiData.bAction = AI_ACTION_END_TURN;
				return TRUE;
			}

			if ( WeAttack(pSoldier->bTeam) ||
				pSoldier->aiData.bOrders == SEEKENEMY && Chance(20 * CountThrowableGrenades(pSoldier, EXPLOSV_NORMAL, 10)) )
			{
				CheckTossFlankFence( pSoldier, &m_BestThrow );

				if ( m_BestThrow.ubPossible )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("prepare throw at spot %d level %d aimtime %d", m_BestThrow.sTarget, m_BestThrow.bTargetLevel, m_BestThrow.ubAimTime) );

					// if necessary, swap the usItem from holster into the hand position
					if ( m_BestThrow.bWeaponIn != HANDPOS )
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("rearrange pocket") );
						RearrangePocket( pSoldier, HANDPOS, m_BestThrow.bWeaponIn, FOREVER );
					}

					// set grenade as delayed
					pSoldier->inv[HANDPOS][0]->data.sObjectFlag |= DELAYED_GRENADE_EXPLOSION;

					// stand up before throwing if needed
					if ( gAnimControl[pSoldier->usAnimState].ubEndHeight < m_BestThrow.ubStance &&
						pSoldier->InternalIsValidStance(AIDirection(pSoldier->sGridNo, m_BestThrow.sTarget), m_BestThrow.ubStance) )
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

					DebugAI( AI_MSG_INFO, pSoldier, String("throw grenade at spot %d level %d", m_BestThrow.sTarget, m_BestThrow.bTargetLevel) );

					pSoldier->aiData.bAction = AI_ACTION_TOSS_PROJECTILE;
					return TRUE;
				}
			}

			if ( DecideBlowUpObstacleFlank(pSoldier) )
				return TRUE;

			pSoldier->StopTacticalOrder();
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedContinueFlanking()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[continue flanking]") );
	if ( !TileIsOutOfBounds(m_sClosestDisturbance) )
	{
		pSoldier->sTacticalSpot = m_sClosestDisturbance;
	}

	// sevenfm_AI: cancel lingering flank orders for garrison defenders in real-time
	if ( pSoldier->IsFlanking() && HoldGarrisonDefenseInRealtime(pSoldier) )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("garrison defense in realtime - stop flanking") );
		pSoldier->StopTacticalOrder();
	}

	if ( pSoldier->IsFlanking() &&
		gAnimControl[pSoldier->usAnimState].ubHeight != ANIM_PRONE &&
		!pSoldier->aiData.bUnderFire )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("continue flanking") );

		INT16 currDir = AIDirection( pSoldier->sGridNo, pSoldier->sTacticalSpot );
		INT16 origDir = pSoldier->sTacticalData;

		BOOLEAN fFlankLeft = (pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_LEFT);
		if ( TryRedFlankDirection(fFlankLeft, origDir, currDir) )
			return TRUE;
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[end flanking approach]"));
	// stop end flanking approach if cannot find enemy or have contact with enemy or group has successful attack
	if (pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_APPROACH && 
		(TileIsOutOfBounds(m_sClosestDisturbance) ||
		pSoldier->aiData.bUnderFire ||
		MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) ||
		GuySawEnemy(pSoldier) ||
		AICheckSuccessfulAttack(pSoldier, TRUE) ||
		// sevenfm_AI: early-exit query
		AIQuery::HasFriendsBlack(pSoldier, m_sClosestDisturbance)))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("stop end flanking approach"));
		pSoldier->StopTacticalOrder();
	}
	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedOfficerRushAndBreaching()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[officer possibly start rush attack]"));
	// sevenfm_AI: in GARRISON_AI_DEFEND_BUILDINGS, regular rush attack is disabled; officer may order team overrun rush when conditions hold
	if (GarrisonDefendBuildings(pSoldier))
	{
		INT32 sRushRefSpot = !TileIsOutOfBounds(m_sClosestOpponent) ? m_sClosestOpponent : m_sClosestDisturbance;
		if (TryOfficerBuildingDefenseRush(pSoldier, sRushRefSpot))
		{
			pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
			return TRUE;
		}
	}
	// sevenfm_AI: officer rush attack evaluates enemy disturbance, not SEEK_POSITION target
	else if (pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->CheckInitialAP() &&
		!pSoldier->bBlindedCounter &&
		IsActionAffordable(pSoldier, AI_ACTION_FAKE_ALERT) &&
		AIRoleOfficer(pSoldier) &&
		!pSoldier->aiData.bUnderFire &&
		!TileIsOutOfBounds(m_sClosestDisturbance) &&
		pSoldier->pathing.bLevel == 0 &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestDisturbance) < VISION_RANGE + TACTICAL_RANGE / 2 &&
		// sevenfm_AI: early-exit queries
		!AIQuery::HasFriendsFlankSameSpot(pSoldier, m_sClosestDisturbance) &&
		AICheckWeOutnumberPublic(pSoldier, m_sClosestDisturbance) &&
		(AIQuery::HasFriendsBlack(pSoldier, m_sClosestDisturbance) || 
		AIQuery::HasFriendsLastAttackHit(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE) || 
		AIQuery::HasRushAttackFriends(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE)))
	{
		UINT8 ubCanRushFriends;
		UINT8 ubRushAttackFriends;
		UINT8 ubFriendsUnderAttack;
		UINT8 ubFriendsShortRangeWeapon;
		UINT8 ubCorpses;
		UINT8 ubPublicEnemies;
		INT32 iPathCost = 0;
		UINT8 ubFriendsAttackHit;
		UINT8 ubFriendsBlack;
		UINT8 ubOutnumberBonus = 0;

		iPathCost = EstimatePlotPath(pSoldier, m_sClosestDisturbance, FALSE, FALSE, FALSE, RUNNING, pSoldier->bStealthMode, FALSE, 0);
		ubCanRushFriends = CountCanRushAttackFriends(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE, APBPConstants[AP_MAXIMUM] * 2, FALSE, FALSE);
		ubRushAttackFriends = CountRushAttackFriends(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE);
		ubFriendsUnderAttack = CountTeamUnderAttack(pSoldier->bTeam, m_sClosestDisturbance, TACTICAL_RANGE);
		ubFriendsShortRangeWeapon = CountFriendsShortRangeWeapon(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE);
		ubCorpses = CountCorpses(pSoldier, m_sClosestDisturbance, VISION_RANGE, FALSE);
		ubPublicEnemies = CountPublicKnownEnemies(pSoldier, m_sClosestDisturbance, VISION_RANGE);
		ubFriendsAttackHit = CountFriendsLastAttackHit(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE);
		ubFriendsBlack = CountFriendsBlack(pSoldier, m_sClosestDisturbance);

		if (ubCanRushFriends > ubPublicEnemies)
		{
			ubOutnumberBonus = ubCanRushFriends - ubPublicEnemies;
		}

		DebugAI(AI_MSG_INFO, pSoldier, String("iPathCost %d ubCanRushFriends %d ubFriendsUnderAttack %d ubCorpses %d ubPublicEnemies %d ubFriendsAttackHit %d ubFriendsBlack %d", iPathCost, ubCanRushFriends, ubFriendsUnderAttack, ubCorpses, ubPublicEnemies, ubFriendsAttackHit, ubFriendsBlack));

		if (iPathCost > 0 &&
			iPathCost < APBPConstants[AP_MAXIMUM] * 2 &&
			(ubCorpses > 0 || ubFriendsUnderAttack > 0 || ubRushAttackFriends > 0) &&
			(ubCanRushFriends > ubCorpses &&
			ubCanRushFriends > ubPublicEnemies &&
			Chance(min(5 * (ubCanRushFriends - ubPublicEnemies), ubFriendsAttackHit + ubFriendsBlack + ubFriendsUnderAttack + ubFriendsShortRangeWeapon + ubOutnumberBonus)) ||
			ubCanRushFriends + ubRushAttackFriends > ubCorpses + ubCorpses * TeamPercentKilled(pSoldier->bTeam) / 100 &&
			ubCanRushFriends + ubRushAttackFriends > ubPublicEnemies + ubPublicEnemies * TeamPercentKilled(pSoldier->bTeam) / 100 &&
			Chance(10 * ubRushAttackFriends)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("start rush attack at spot %d", m_sClosestDisturbance));
			StartRushAttackFriends(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE, 0);

			// simulate radio communication
			pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
			return TRUE;
		}
	}

	/*DebugAI(AI_MSG_TOPIC, pSoldier, String("[Plant Explosives]"));
	INT8 bTNTSlot = FindTNT(pSoldier);
	DebugAI(AI_MSG_INFO, pSoldier, String("TNT slot %d", bTNTSlot));
	if (bTNTSlot != NO_SLOT &&
		IsActionAffordable(pSoldier, AI_ACTION_PLANT_BOMB) &&
		pSoldier->CheckInitialAP())
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("found TNT, plant bomb"));
		RearrangePocket(pSoldier, HANDPOS, bTNTSlot, FOREVER);
		pSoldier->aiData.usActionData = 0;
		return AI_ACTION_PLANT_BOMB;
	}*/

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Use TNT to blow up enemies nearby]"));
	INT8 bTNTSlot = FindTNT(pSoldier);
	if (bTNTSlot != NO_SLOT &&
		SoldierAI(pSoldier) &&
		!pSoldier->bBlindedCounter &&
		pSoldier->bTeam == ENEMY_TEAM &&
		(pSoldier->CheckInitialAP() || gfTurnBasedAI) &&
		IsActionAffordable(pSoldier, AI_ACTION_PLANT_BOMB) &&
		!pSoldier->aiData.bUnderFire &&
		//pSoldier->pathing.bLevel == 0 &&
		//pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->RushAttackActive()) &&
		//!TileIsOutOfBounds(sClosestOpponent) &&
		//PythSpacesAway(pSoldier->sGridNo, sClosestOpponent) > TACTICAL_RANGE / 2 &&
		// sevenfm_AI: early-exit queries
		AIQuery::HasKnownEnemies(pSoldier, pSoldier->sGridNo, 2) &&			
		(Chance(SoldierDifficultyLevel(pSoldier) * 10) || InARoom(pSoldier->sGridNo, NULL) && AIQuery::HasKnownEnemies(pSoldier, pSoldier->sGridNo, 2, pSoldier->pathing.bLevel ? 0 : 1)))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("found TNT in slot %d, plant bomb", bTNTSlot));

		RearrangePocket(pSoldier, HANDPOS, bTNTSlot, FOREVER);
		pSoldier->aiData.usActionData = 0;
		pSoldier->aiData.bAction = AI_ACTION_PLANT_BOMB;
		return TRUE;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Use TNT to blow up walls and fences]"));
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
		pSoldier->bTeam == ENEMY_TEAM &&
		!pSoldier->bBlindedCounter &&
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
				IsLocationSittable(sNextSpot, pSoldier->pathing.bLevel) &&
				NewOKDestination(pSoldier, sNextSpot, TRUE, pSoldier->pathing.bLevel))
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

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[try to jump into window]"));
	if (SoldierAI(pSoldier) &&
		(pSoldier->CheckInitialAP() || gfTurnBasedAI) &&
		!pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->RushAttackActive()) &&
		!TileIsOutOfBounds(m_sClosestOpponent))
	{
		if (DecideJumpWindow(pSoldier, m_sClosestOpponent))
			return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedDefensiveSmokeAndRetreat()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[self smoke when under fire]"));
	if( gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->aiData.bUnderFire &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		!InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, TRUE) &&
		RangeChangeDesire(pSoldier) <= 2 &&
		(!NightLight() || InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel)) &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
		(!m_fProneSightCover && !m_fAnyCover && !SightCoverNearSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE) || pSoldier->TakenLargeHit() || pSoldier->bBlindedCounter) &&
		(	pSoldier->TakenLargeHit() || 
			pSoldier->bBlindedCounter ||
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
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE &&
		pSoldier->aiData.bUnderFire &&
		pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
		(m_fDangerousSpot || pSoldier->TakenHit() || pSoldier->bBlindedCounter) &&
		//(!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE) && !SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE) || pSoldier->TakenHit() || pSoldier->bBlindedCounter) &&
		!InARoom(pSoldier->sGridNo, NULL) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] == 0 &&
		!AICheckSuccessfulAttack(pSoldier, FALSE) &&
		Chance(1 + (pSoldier->ShockLevelPercent() + pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] + 5 * CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE / 2) + 5 * CountCorpses(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4, FALSE)) * 100 * 10 * 5 /
			(10 * (100 + pSoldier->aiData.bMorale) * (10 + pSoldier->stats.bExpLevel) * (5 + RangeChangeDesire(pSoldier))) + 10 * pSoldier->bBlindedCounter)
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

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Set watched location]"));
	if( pSoldier->CheckInitialAP() &&
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&			
		gfTurnBasedAI &&
		pSoldier->pathing.bLevel == 0 &&
		!pSoldier->aiData.bUnderFire &&
		!pSoldier->bBlindedCounter &&
		!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE) &&
		!GuySawEnemy(pSoldier) &&
		!TileIsOutOfBounds(m_sClosestDisturbance) &&
		m_bClosestDisturbanceLevel == pSoldier->pathing.bLevel &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestDisturbance) < DAY_VISION_RANGE &&
		(pSoldier->aiData.bOrders == STATIONARY || RangeChangeDesire(pSoldier) < 4) &&
		!LOS_Virtual(pSoldier, m_sClosestDisturbance, pSoldier->pathing.bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS) &&
		// sevenfm_AI: early-exit query
		!AIQuery::HasFriendsBlack(pSoldier, m_sClosestDisturbance) &&
		!TileIsOutOfBounds(m_sClosestSeenPathSpot))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("set watched location at path seen spot %d level %d", m_sClosestSeenPathSpot, pSoldier->pathing.bLevel));
		IncrementWatchedLoc(pSoldier->ubID, m_sClosestSeenPathSpot, pSoldier->pathing.bLevel, FALSE);

		/*gubNPCAPBudget = 0;
		gubNPCDistLimit = 0;

		// check path to closest disturbance and find the point where enemy will appear in sight						
		if( FindBestPath( pSoldier, m_sClosestDisturbance, pSoldier->pathing.bLevel, RUNNING, COPYROUTE, PATH_IGNORE_PERSON_AT_DEST | PATH_THROUGH_PEOPLE ) )
		{
			INT16 sLoop;				
			INT32 sLastSeenSpot = NOWHERE;
			
			DebugAI( AI_MSG_INFO, pSoldier, String("found path to %d, path size %d ", m_sClosestDisturbance, pSoldier->pathing.usPathDataSize));
			DebugAI( AI_MSG_INFO, pSoldier, String("check path for seen spots"));

			sCheckGridNo = pSoldier->sGridNo;

			for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)							
			{
				sCheckGridNo = NewGridNo( sCheckGridNo,DirectionInc( (UINT8) (pSoldier->pathing.usPathingData[sLoop]) ) );

				if (LOS_Virtual(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS))
				{
					sLastSeenSpot = sCheckGridNo;
				}
			}

			// if found last seen spot
			if(!TileIsOutOfBounds(sLastSeenSpot))
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("last seen spot %d level %d", sLastSeenSpot, pSoldier->pathing.bLevel));
				IncrementWatchedLoc(pSoldier->ubID, sLastSeenSpot, pSoldier->pathing.bLevel, FALSE);

				//ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, L"[%d] increment watch location at %d", pSoldier->ubID, sLastSeenSpot);
				//BeginMultiPurposeLocator(sLastSeenSpot, pSoldier->pathing.bLevel, FALSE);
			}
		}
		gubNPCAPBudget = 0;*/
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedOffensiveGrenadesAndFlashlight()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 sCheckGridNo;
	UINT8 ubOpponentDir;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Red flashlight]"));

	// maybe use flashlight to reveal enemy position
	if (pSoldier->bTeam == ENEMY_TEAM &&
		gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		!pSoldier->bBlindedCounter &&
		IsActionAffordable(pSoldier, AI_ACTION_SWITCH_FLASHLIGHT) &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_FLASHLIGHT) &&
		AIUseFlashlightCondition(pSoldier, DIRECTION_IRRELEVANT) &&
		// sevenfm_AI: early-exit query
		AIQuery::HasNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE) &&
		Chance(100 - 100 / (1 + SoldierDifficultyLevel(pSoldier))) &&
		!AICheckSuccessfulAttack(pSoldier, FALSE) &&
		(m_fAnyCover || !TileIsOutOfBounds(m_sClosestOpponent) && AICheckWeOutnumber(pSoldier, m_sClosestOpponent)))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("choose flashlight direction"));
		ubOpponentDir = AIChooseFlashlightDirection(pSoldier);			

		if( ubOpponentDir != DIRECTION_IRRELEVANT )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("found flashlight direction %d", ubOpponentDir));

			if (pSoldier->ubDirection == ubOpponentDir)
			{
				// turn on flashlight
				pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
				pSoldier->aiData.usNextActionData = 0;
				DebugAI(AI_MSG_INFO, pSoldier, String("activate flashlight, end turn"));
				pSoldier->aiData.bAction = AI_ACTION_SWITCH_FLASHLIGHT;
				return TRUE;
			}
		}			
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Smoke to cover movement]"));

	// try to use smoke to cover movement
	if (gfTurnBasedAI &&
		!pSoldier->bBlindedCounter &&
		FindThrowableGrenade(pSoldier, EXPLOSV_SMOKE) != NO_SLOT &&
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
		(pSoldier->bActionPoints == pSoldier->bInitialActionPoints || pSoldier->RushAttackPrepare()) &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		m_bOpponentLevel == pSoldier->pathing.bLevel &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		!AIRoleSniper(pSoldier) &&
		!AIRoleMachinegunner(pSoldier) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		!pSoldier->bStealthMode &&
		!AICheckSuccessfulAttack(pSoldier, TRUE) &&
		pSoldier->bTacticalOrder != TACTICAL_ORDER_RETREAT &&
		(pSoldier->RushAttackPrepare() ||
		pSoldier->aiData.bUnderFire ||
		m_fSectorAttack && PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > DAY_VISION_RANGE ||
		CountSeenEnemiesLastTurn(pSoldier) > CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE / 2) ||
		CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE) > CountFriendsLastAttackHit(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE) ||
		CountCorpses(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE, TRUE) > CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE)) &&
		(pSoldier->RushAttackPrepare() ||
		m_fSectorAttack ||
		InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, FALSE) ||
		Chance(SoldierDifficultyLevel(pSoldier) * 10) ||
		Chance(TeamPercentKilled(pSoldier->bTeam)) ||
		Chance(10 * CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE)) ||
		Chance(10 * CountVisibleSmokeEffects(pSoldier, DAY_VISION_RANGE, NORMAL_SMOKE_EFFECT)) ||
		Chance(10 * CountCorpses(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE, TRUE))))
	{
		//gubNPCAPBudget = APBPConstants[AP_MAXIMUM];
		gubNPCAPBudget = 0;
		gubNPCDistLimit = 0;

		m_BestThrow.ubPossible = FALSE;

		// check path to closest disturbance
		if (FindBestPath(pSoldier, m_sClosestOpponent, pSoldier->pathing.bLevel, RUNNING, COPYROUTE, 0))
		{
			INT16 sLoop;

			DebugAI(AI_MSG_INFO, pSoldier, String("found path to %d, path size %d ", m_sClosestOpponent, pSoldier->pathing.usPathDataSize));

			sCheckGridNo = pSoldier->sGridNo;
			m_sSmokeSpot = NOWHERE;

			for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
			{
				sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc((UINT8)(pSoldier->pathing.usPathingData[sLoop])));

				// find last dangerous spot or last spot seen by enemy if rushing
				if (!TileIsOutOfBounds(sCheckGridNo) &&
					PythSpacesAway(pSoldier->sGridNo, sCheckGridNo) < TACTICAL_RANGE / 2 &&
					PythSpacesAway(pSoldier->sGridNo, sCheckGridNo) > TACTICAL_RANGE / 4 &&
					!Water(sCheckGridNo, pSoldier->pathing.bLevel) &&
					!InSmokeNearby(sCheckGridNo, pSoldier->pathing.bLevel) &&
					!InSmoke(sCheckGridNo, pSoldier->pathing.bLevel, TRUE) &&
					/*(pSoldier->RushAttackPrepare() ||
					m_fSectorAttack ||
					CorpseWarning(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel) ||
					InLightAtNight(sCheckGridNo, pSoldier->pathing.bLevel)) &&*/
					!SightCoverAtSpot(pSoldier, sCheckGridNo, ANIM_STAND, FALSE))
				{
					CheckTossGrenadeAt(pSoldier, &m_BestThrow, sCheckGridNo, pSoldier->pathing.bLevel, EXPLOSV_SMOKE);
					if (m_BestThrow.ubPossible)
					{
						m_sSmokeSpot = sCheckGridNo;
					}
				}
			}

			if (!TileIsOutOfBounds(m_sSmokeSpot))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("found smoke spot %d ", m_sSmokeSpot));
				CheckTossGrenadeAt(pSoldier, &m_BestThrow, m_sSmokeSpot, pSoldier->pathing.bLevel, EXPLOSV_SMOKE);
			}

			// found throw spot
			if ( m_BestThrow.ubPossible )
			{
				pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
				return TRUE;
			}
		}
		gubNPCAPBudget = 0;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Throw flashbang before entering room]"));
	// use flashbang before entering room
	if (gfTurnBasedAI &&
		!pSoldier->bBlindedCounter &&
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
		(pSoldier->bActionPoints == pSoldier->bInitialActionPoints || pSoldier->RushAttackPrepare()) &&
		pSoldier->pathing.bLevel == 0 &&			
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		!AIRoleSniper(pSoldier) &&
		!AIRoleMachinegunner(pSoldier) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		!pSoldier->bStealthMode &&
		pSoldier->bTacticalOrder != TACTICAL_ORDER_RETREAT &&
		FindThrowableGrenade(pSoldier, EXPLOSV_FLASHBANG) != NO_SLOT &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		m_bOpponentLevel == pSoldier->pathing.bLevel &&
		InARoom(m_sClosestOpponent) &&
		// sevenfm_AI: early-exit queries
		!AIQuery::HasFriendsInRoom(pSoldier, RoomNo(m_sClosestOpponent)) &&
		!AIQuery::HasFriendsBlack(pSoldier, m_sClosestOpponent) &&
		(pSoldier->RushAttackActive() ||
			pSoldier->aiData.bUnderFire ||
			CountCorpsesInRoom(pSoldier, RoomNo(m_sClosestOpponent), pSoldier->pathing.bLevel) > 0 ||
			Chance(TeamPercentKilled(pSoldier->bTeam)) ||
			Chance(10 * SoldierDifficultyLevel(pSoldier)))
		)
	{
		gubNPCAPBudget = 0;
		gubNPCDistLimit = 0;

		m_BestThrow.ubPossible = FALSE;

		INT8 bGrenadeSlot = FindThrowableGrenade(pSoldier, EXPLOSV_FLASHBANG);
		UINT16 usGrenade = pSoldier->inv[bGrenadeSlot].usItem;
		UINT8 ubSafetyMargin = (UINT8)(1 + max(Explosive[Item[usGrenade].ubClassIndex].ubRadius, min(TACTICAL_RANGE / 4, Explosive[Item[usGrenade].ubClassIndex].ubFragRange / CELL_X_SIZE)));

		// check path to closest disturbance
		if (FindBestPath(pSoldier, m_sClosestOpponent, pSoldier->pathing.bLevel, RUNNING, COPYROUTE, 0))
		{
			INT16 sLoop;

			DebugAI(AI_MSG_INFO, pSoldier, String("found path to %d, path size %d ", m_sClosestOpponent, pSoldier->pathing.usPathDataSize));

			sCheckGridNo = pSoldier->sGridNo;
			m_sSmokeSpot = NOWHERE;

			for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
			{
				sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc((UINT8)(pSoldier->pathing.usPathingData[sLoop])));

				// find last dangerous spot or last spot seen by enemy if rushing
				if (!TileIsOutOfBounds(sCheckGridNo) &&
					PythSpacesAway(pSoldier->sGridNo, sCheckGridNo) < TACTICAL_RANGE / 2 &&
					PythSpacesAway(pSoldier->sGridNo, sCheckGridNo) > TACTICAL_RANGE / 8 &&
					!Water(sCheckGridNo, pSoldier->pathing.bLevel) &&
					InARoom(sCheckGridNo) &&
					SameRoom(sCheckGridNo, m_sClosestOpponent) &&
					// sevenfm_AI: early-exit query
					!AIQuery::HasNearbyFriends(pSoldier, sCheckGridNo, ubSafetyMargin))
				{
					CheckTossGrenadeAt(pSoldier, &m_BestThrow, sCheckGridNo, pSoldier->pathing.bLevel, EXPLOSV_FLASHBANG);

					if (m_BestThrow.ubPossible)
					{
						m_sSmokeSpot = sCheckGridNo;
					}
				}
			}

			if (!TileIsOutOfBounds(m_sSmokeSpot))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("found smoke spot %d ", m_sSmokeSpot));
				CheckTossGrenadeAt(pSoldier, &m_BestThrow, m_sSmokeSpot, pSoldier->pathing.bLevel, EXPLOSV_FLASHBANG);
			}

			// found throw spot
			if ( m_BestThrow.ubPossible )
			{
				pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
				return TRUE;
			}
		}
		gubNPCAPBudget = 0;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Smoke to cover position]"));
	// try to use smoke to cover position from attackers
	if (gfTurnBasedAI &&
		!pSoldier->bBlindedCounter &&
		SoldierAI(pSoldier) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		AllowComplexAI(pSoldier) &&
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
		!AICheckSuccessfulAttack(pSoldier, TRUE) &&
		!pSoldier->RushAttackAdvance() &&
		CountThrowableGrenades(pSoldier, EXPLOSV_SMOKE) > 1 &&
		(pSoldier->aiData.bUnderFire || 
		pSoldier->aiData.bShock > 0 || 
		m_fSectorAttack ||
		// sevenfm_AI: early-exit query
		AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE)) &&
		(Chance(SoldierDifficultyLevel(pSoldier) * 10) ||
			Chance(TeamPercentKilled(pSoldier->bTeam) / 2) ||
			Chance(10 * CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE))))
	{
		UINT32 uiCoverStart = GetJA2Clock();
		CheckTossCoverSmoke(pSoldier, &m_BestThrow);

		UINT32 uiCoverEnd = GetJA2Clock();
		//ScreenMsg(FONT_MCOLOR_LTGRAY, MSG_INTERFACE, L"[%d] smoke cover time %.2f", pSoldier->ubID, (uiCoverEnd - uiCoverStart) / 1000.0f);

		if ( m_BestThrow.ubPossible && Chance(m_BestThrow.iAttackValue) )
		{
			pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
			return TRUE;
		}
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Grenade for special purpose]"));
	// try to use regular grenade for special purpose
	if (gfTurnBasedAI &&
		!pSoldier->bBlindedCounter &&
		SoldierAI(pSoldier) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		!gfHiddenInterrupt &&
		!gTacticalStatus.fInterruptOccurred &&
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
		(pSoldier->RushAttackPrepare() || 
		pSoldier->aiData.bOrders == SEEKENEMY && TileIsOutOfBounds(m_sClosestDisturbance) ||
		Chance(20 * SoldierDifficultyLevel(pSoldier) + 10 * CountThrowableGrenades(pSoldier, EXPLOSV_NORMAL, 10))))
	{
		if ( TryExecuteSpecialGrenadeToss() )
			return TRUE;
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedPostureAndLook()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[crouch if in building]"));
	// sevenfm: before anything else, if we are lying prone in a building and the enemy is close so he can be seen, try to crouch first
	if (gAnimControl[pSoldier->usAnimState].ubEndHeight == ANIM_PRONE &&
		!pSoldier->bBlindedCounter &&
		IsValidStance(pSoldier, ANIM_CROUCH) &&
		pSoldier->CheckInitialAP() &&
		//pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints &&
		!TileIsOutOfBounds(m_sClosestOpponent) &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) <= pSoldier->GetMaxDistanceVisible(m_sClosestOpponent) &&
		//LOS_Virtual(pSoldier, sClosestOpponent, bOpponentLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS) &&
		LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, m_sClosestOpponent, m_bOpponentLevel, pSoldier->GetMaxDistanceVisible(m_sClosestOpponent)) &&
		InARoom(pSoldier->sGridNo, NULL))
	{
		// maybe raise weapon after crouching
		if (PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) < 2 * pSoldier->GetMaxDistanceVisible(m_sClosestOpponent))
		{
			// determine direction from this soldier to the closest opponent
			ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestOpponent);

			if (PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
				AIGunInHandScoped(pSoldier) &&
				!WeaponReady(pSoldier) &&
				pSoldier->ubDirection == ubOpponentDir &&
				GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)) + GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints)
			{
				pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
				pSoldier->aiData.usNextActionData = 0;
			}
		}

		pSoldier->aiData.usActionData = ANIM_CROUCH;
		pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
		return TRUE;
	}

	DebugAI(AI_MSG_TOPIC, pSoldier, String("[Turn to closest possibly seen]"));
	// sevenfm: try to turn to closest possibly seen opponent
	if (pSoldier->CheckInitialAP() &&
		pSoldier->AnimEndHeight() >= ANIM_CROUCH &&
		!pSoldier->bBlindedCounter &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_UNSEEN) &&
		pSoldier->bActionPoints >= GetAPsToLook(pSoldier) &&
		!TileIsOutOfBounds(m_sClosestPossiblySeenOpponent))
	{
		ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestPossiblySeenOpponent);

		// if soldier is not already facing in that direction,
		// and the opponent is close enough that he could possibly be seen
		if (pSoldier->ubDirection != ubOpponentDir &&
			pSoldier->InternalIsValidStance(ubOpponentDir, gAnimControl[pSoldier->usAnimState].ubEndHeight))
		{
			// turn
			pSoldier->aiData.usActionData = ubOpponentDir;
			pSoldier->aiData.bNextAction = AI_ACTION_NONE;
			pSoldier->aiData.usNextActionData = 0;

			// don't turn to unseen again this turn
			pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_UNSEEN;

			DebugAI(AI_MSG_INFO, pSoldier, String("turn to closest possibly seen opponent"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
			return TRUE;
		}
	}
	return FALSE;
}

void LegacyDecideRed::ComputeRedActionScores()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	// sevenfm: blinded soldier only interested in hiding
	if (pSoldier->bBlindedCounter)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("blinded soldier is only interested in hiding"));
		// only interested in hiding out...
		m_bSeekPts = -99;
		m_bHelpPts = -99;
		m_bHidePts =  +1;
		m_bWatchPts = -99;
	}
	else
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("checking hide/seek/help/watch points"));
		
		// calculate initial points for watch based on highest watch loc
		m_bWatchPts = GetHighestWatchedLocPoints(pSoldier->ubID);
		if (m_bWatchPts <= 0)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("no watch locations - disable watch"));
			m_bWatchPts = -99;
		}
		if (TileIsOutOfBounds(m_sClosestFriend))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("no reachable friend - disable help"));
			m_bHelpPts = -99;
		}
		if (TileIsOutOfBounds(m_sClosestSeekSpot))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("no reachable disturbance - disable seek"));
			m_bSeekPts = -99;
		}
		if (TileIsOutOfBounds(m_sClosestOpponent))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("no opponents known - disable hide"));
			m_bHidePts = -99;
		}
		if (pSoldier->SkipCoverCheck())
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("skip cover check - disable hide, seek and help"));
			m_bHidePts = -99;
			m_bSeekPts = -99;
			m_bHelpPts = -99;
		}
		if (pSoldier->usSkillCounter[SOLDIER_COUNTER_COVER])
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("soldier executed AI_ACTION_TAKE_COVER this turn - disable seek and help"));
			m_bSeekPts = -99;
			m_bHelpPts = -99;
		}
		// can help only at the start of the turn
		if (!pSoldier->CheckInitialAP())
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("not at the start of the turn - disable help"));
			m_bHelpPts = -99;
		}
		// disable seek/help if soldier is lying prone in safe place and saw enemy recently and can attack him
		// sevenfm_AI: check enemy disturbance (and don't suppress SEEK_POSITION moving to a better tactical spot)
		if (pSoldier->AnimEndHeight() == ANIM_PRONE &&
			pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
			m_fSafeSpot &&
			!pSoldier->RushAttackAdvance() &&
			!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&
			GuySawEnemy(pSoldier) &&
			m_ubSeekType != SEEK_POSITION &&
			!TileIsOutOfBounds(m_sClosestDisturbance) &&
			AIGunRange(pSoldier) >= PythSpacesAway(pSoldier->sGridNo, m_sClosestDisturbance) &&
			// sevenfm_AI: early-exit query
			!AIQuery::HasFriendsBlack(pSoldier, m_sClosestDisturbance) &&
			!AICheckSuccessfulAttack(pSoldier, TRUE))
		{
			m_bSeekPts = -99;
			if (!AIRoleMedic(pSoldier))
				m_bHelpPts = -99;
			DebugAI(AI_MSG_INFO, pSoldier, String("lying prone - disable seek and help (except medics)"));
		}
		// disable seek/help not at the start of the turn
		/*if (!pSoldier->RushAttackAdvance() &&
			(pSoldier->bTilesMoved ||
			GuySawEnemy(pSoldier, SEEN_THIS_TURN) ||
			pSoldier->FiredThisTurn() || 
			pSoldier->bInitialActionPoints - pSoldier->bActionPoints > APBPConstants[MAX_AP_CARRIED]))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("not at the start of the turn - disable help and seek"));					
			m_bSeekPts = -99;
			m_bHelpPts = -99;
		}*/
		// no taking cover in deep water
		if( DeepWater(pSoldier->sGridNo, pSoldier->pathing.bLevel) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("deep water - disable hide"));
			m_bHidePts = -99;
		}
		// sevenfm: stationary should not seek/help
		if ( pSoldier->aiData.bOrders == STATIONARY )
		{
			m_bSeekPts = -99;
			m_bHelpPts = -99;
			DebugAI( AI_MSG_INFO, pSoldier, String("disable seek/help for stationary/snipers"));
		}
		// sevenfm: don't help if seen enemy recently or under fire
		if( (GuySawEnemy(pSoldier) || pSoldier->aiData.bUnderFire) && !AIRoleMedic(pSoldier) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("seen enemy recently or under fire - disable help"));
			m_bHelpPts = -99;
		}
		// special AI roles don't help
		if (AISpecialRole(pSoldier))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("special AI role - disable help"));
			m_bHelpPts = -99;
		}
		// rush attack
		if( pSoldier->RushAttackActive() )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("rush attack active - disable help"));
			m_bHelpPts = -99;
		}

		// sevenfm_AI: compute real Hide weights in real-time too (cover search skip is handled in TryRedHideAction so Hide does not invert into Seek)
		PrepareMainRedAIWeights(pSoldier, m_bSeekPts, m_bHelpPts, m_bHidePts, m_bWatchPts);				
		DebugAI( AI_MSG_INFO, pSoldier, String("Basic weights: hide = %d, seek = %d, watch = %d, help = %d", m_bHidePts, m_bSeekPts, m_bWatchPts, m_bHelpPts));

		// sevenfm_AI: in real-time, garrison defenders may move to a chosen defensive/tactical SEEK_POSITION
		// (e.g. entering a building or cover), but still block SEEK_NORMAL charging and non-medic Help
		if (HoldGarrisonDefenseInRealtime(pSoldier))
		{
			if (m_ubSeekType != SEEK_POSITION || m_fOptimalSeekPosition)
			{
				m_bSeekPts = -99;
			}
			if (!AIRoleMedic(pSoldier))
			{
				m_bHelpPts = -99;
			}
			DebugAI(AI_MSG_INFO, pSoldier, String("garrison defense in realtime - block non-positional seek and non-medic help"));
		}

		// sevenfm: snipers and soldiers with scoped guns should decide watch more often
		if( AIGunScoped(pSoldier) )
		{
			m_bWatchPts++;
		}
		if( AIRoleSniper(pSoldier) )
		{
			m_bWatchPts++;
		}

		// sevenfm: use watching more often when using focus skill and in safe spot
		if (pSoldier->IsFocusing() && m_fSafeSpot)
		{
			m_bWatchPts++;
		}

		// sevenfm: disable seek/help when in building and seen enemy recently
		// check that closest reachable enemy is not in the same building
		// check that we can attack enemy with current gun
		// sevenfm_AI: check enemy disturbance (and don't suppress SEEK_POSITION moving to a better tactical spot); early-exit query
		if( (GuySawEnemy(pSoldier) && RangeChangeDesire(pSoldier) < 4 || AIQuery::HasSeenEnemiesLastTurn(pSoldier) ) &&
			InARoom(pSoldier->sGridNo, NULL) &&
			m_ubSeekType != SEEK_POSITION &&
			!TileIsOutOfBounds(m_sClosestDisturbance) &&
			!SameBuilding(pSoldier->sGridNo, m_sClosestDisturbance) &&
			!pSoldier->RushAttackAdvance() &&
			AICheckHasGun(pSoldier) &&
			//!AICheckShortWeaponRange(pSoldier) &&
			AIGunRange(pSoldier) * 3 / 2 >= PythSpacesAway(pSoldier->sGridNo, m_sClosestDisturbance) )
		{					
			m_bSeekPts = -99;
			if(!AIRoleMedic(pSoldier))
				m_bHelpPts = -99;
			DebugAI( AI_MSG_INFO, pSoldier, String("disable seek/help when in a building and seen enemy recently"));
			DebugAI( AI_MSG_INFO, pSoldier, String("Weights: hide = %d, seek = %d, watch = %d, help = %d",m_bHidePts,m_bSeekPts,m_bWatchPts,m_bHelpPts));
		}

		BOOLEAN fAllowWatch = FALSE;
		// sevenfm: sometimes allow watch even in dangerous place to make AI behavior more diverse and surprise player
		if (Chance(10 * GetHighestWatchedLocPoints(pSoldier->ubID)))
		{
			fAllowWatch = TRUE;
		}

		// sevenfm: penalize watching if soldier is under fire or in dangerous place
		if( pSoldier->CheckInitialAP() &&
			(!m_fAnyCover && !m_fProneSightCover && pSoldier->pathing.bLevel == 0 && !fAllowWatch ||
			pSoldier->aiData.bUnderFire && !fAllowWatch ||
			InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) && !InARoom(pSoldier->sGridNo, NULL)) )
		{
			// prefer hiding when in dangerous place
			if (m_bHidePts > -90)
			{
				m_bWatchPts = min(m_bWatchPts, m_bHidePts - 1);
			}
			DebugAI( AI_MSG_INFO, pSoldier, String("prefer hiding when in dangerous place"));
			DebugAI( AI_MSG_INFO, pSoldier, String("Weights: hide = %d, seek = %d, watch = %d, help = %d",m_bHidePts,m_bSeekPts,m_bWatchPts,m_bHelpPts));
		}

		// sevenfm: don't watch when overcrowded and not in a building
		if (!InARoom(pSoldier->sGridNo, NULL) && !m_fAnyCover && !fAllowWatch)
		{
			m_bWatchPts -= CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 8);
			DebugAI( AI_MSG_INFO, pSoldier, String("Overcrowded: hide = %d, seek = %d, watch = %d, help = %d",m_bHidePts,m_bSeekPts,m_bWatchPts,m_bHelpPts));
		}								

		// penalty to watch decision weight from successful attack
		if( AICheckSuccessfulAttack(pSoldier, TRUE) && !AIRoleSniper(pSoldier) )
		{
			m_bWatchPts -= 1;
			DebugAI( AI_MSG_INFO, pSoldier, String("Successful attack: hide = %d, seek = %d, watch = %d, help = %d",m_bHidePts,m_bSeekPts,m_bWatchPts,m_bHelpPts));
		}

		// sevenfm: watching modifiers depending on watched spot and enemy
		m_bHighestWatchLoc = GetHighestVisibleWatchedLoc( pSoldier->ubID );
		if (m_bHighestWatchLoc != -1)
		{
			INT32 sWatchSpot = gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc];
			INT8 bWatchLevel = gbWatchedLocLevel[pSoldier->ubID][m_bHighestWatchLoc];

			if (!TileIsOutOfBounds(sWatchSpot))
			{
				if (pSoldier->aiData.bOrders != STATIONARY && !AIRoleSniper(pSoldier))
				{
					UINT8 ubFriendsBlackWatch = CountFriendsBlack(pSoldier, sWatchSpot);
					if (!fAllowWatch)
					{
						m_bWatchPts -= ubFriendsBlackWatch;
					}
					
					DebugAI(AI_MSG_INFO, pSoldier, String("Friends black at watched location %d", ubFriendsBlackWatch));
					DebugAI(AI_MSG_INFO, pSoldier, String("Weight: hide = %d, seek = %d, watch = %d, help = %d", m_bHidePts, m_bSeekPts, m_bWatchPts, m_bHelpPts));

					// penalize watching at night if soldier has no NVG and watched location is not in light
					if (NightLight() &&
						!InLightAtNight(sWatchSpot, bWatchLevel) &&
						!AICheckNVG(pSoldier) &&
						!InARoom(pSoldier->sGridNo, NULL))
					{
						m_bWatchPts -= 1;
						DebugAI(AI_MSG_INFO, pSoldier, String("penalize watching at night as soldier has no NVG and watched location is not in light"));
						DebugAI(AI_MSG_INFO, pSoldier, String("Weight: hide = %d, seek = %d, watch = %d, help = %d", m_bHidePts, m_bSeekPts, m_bWatchPts, m_bHelpPts));
					}

					// penalize watching if watched location is too far for weapon
					if (AIGunRange(pSoldier) < PythSpacesAway(pSoldier->sGridNo, sWatchSpot))
					{
						m_bWatchPts -= (PythSpacesAway(pSoldier->sGridNo, sWatchSpot) - AIGunRange(pSoldier)) / 4;
						DebugAI(AI_MSG_INFO, pSoldier, String("penalize watching because of short weapon range"));
						DebugAI(AI_MSG_INFO, pSoldier, String("Weight: hide = %d, seek = %d, watch = %d, help = %d", m_bHidePts, m_bSeekPts, m_bWatchPts, m_bHelpPts));
					}

					// penalize watching if enemy has high interrupt level and watching soldier has no prone sight cover
					INT8 bMaxEnemyLevel = FindMaxEnemyInterruptLevel(pSoldier, sWatchSpot, bWatchLevel, TACTICAL_RANGE / 8);
					INT8 bMyEffectiveLevel = AIEstimateInterruptLevel(pSoldier) + CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4);
					if (bMaxEnemyLevel > bMyEffectiveLevel &&
						!fAllowWatch &&
						LOS_LocationStance(sWatchSpot, bWatchLevel, ANIM_STAND, pSoldier->sGridNo, pSoldier->pathing.bLevel, ANIM_PRONE, MAX_VISION_RANGE))
					{
						m_bWatchPts -= bMaxEnemyLevel - bMyEffectiveLevel;
						DebugAI(AI_MSG_INFO, pSoldier, String("penalize watching - high enemy interrupt level and no prone cover from watched location"));
						DebugAI(AI_MSG_INFO, pSoldier, String("Weight: hide = %d, seek = %d, watch = %d, help = %d", m_bHidePts, m_bSeekPts, m_bWatchPts, m_bHelpPts));
					}

					// penalize watching if we outnumber enemy
					if (AICheckWeOutnumber(pSoldier, sWatchSpot) && !fAllowWatch)
					{
						m_bWatchPts -= 1;
						DebugAI(AI_MSG_INFO, pSoldier, String("We outnumber: hide = %d, seek = %d, watch = %d, help = %d", m_bHidePts, m_bSeekPts, m_bWatchPts, m_bHelpPts));
					}
				}
			}				

			// sevenfm: prefer hiding if soldier cannot interrupt
			if (pSoldier->CheckInitialAP() &&
				!pSoldier->CanInterrupt())
			{
				if (m_bHidePts > -90)
				{
					m_bWatchPts = min(m_bWatchPts, m_bHidePts - 1);
				}
				DebugAI(AI_MSG_INFO, pSoldier, String("soldier cannot interrupt, prefer hiding instead of watching"));
				DebugAI(AI_MSG_INFO, pSoldier, String("Weights: hide = %d, seek = %d, watch = %d, help = %d", m_bHidePts, m_bSeekPts, m_bWatchPts, m_bHelpPts));
			}
		}

		// penalize seek/help if target is too far
		INT32 sFromSpot;
		INT16 sCheckRange;
		INT16 sSeekRange = SeekRange(pSoldier, &sFromSpot);

		// sevenfm_AI: bypass seek/help distance penalty for aggressive garrison sectors (<GarrisonAI>2</GarrisonAI>)
		if( pSoldier->bTeam == ENEMY_TEAM &&
			pSoldier->ubSoldierClass != SOLDIER_CLASS_ADMINISTRATOR &&
			pSoldier->aiData.bOrders != SEEKENEMY &&
			!GarrisonAggressive(pSoldier) &&
			!pSoldier->RushAttackAdvance() &&
			(AICheckTown() || AICheckUnderground()) &&
			CountPublicKnownEnemies(pSoldier) < 10 - 2 * gGameOptions.ubDifficultyLevel &&
			!TileIsOutOfBounds(sFromSpot) && 
			sSeekRange > 0 )
		{
			// penalize seek
			if (m_ubSeekType != SEEK_POSITION && !TileIsOutOfBounds(m_sClosestSeekSpot))
			{
				sCheckRange = PythSpacesAway(sFromSpot, m_sClosestSeekSpot);
				m_bSeekPts -= sCheckRange / sSeekRange;
				DebugAI( AI_MSG_INFO, pSoldier, String("Penalize seek distance: hide = %d, seek = %d, watch = %d, help = %d",m_bHidePts,m_bSeekPts,m_bWatchPts,m_bHelpPts));
			}
			// penalize help
			if (!TileIsOutOfBounds(m_sClosestFriend))
			{
				sCheckRange = PythSpacesAway(sFromSpot, m_sClosestFriend);
				m_bHelpPts -= sCheckRange / sSeekRange;
				DebugAI( AI_MSG_INFO, pSoldier, String("Penalize help distance: hide = %d, seek = %d, watch = %d, help = %d",m_bHidePts,m_bSeekPts,m_bWatchPts,m_bHelpPts));
			}
		}

		if( pSoldier->RetreatActive() )
		{
			// no seeking when retreating
			m_bSeekPts = -99;
			// no helping when retreating
			m_bHelpPts = -99;

			if( m_bHidePts > -90 )
			{
				m_bWatchPts = min(m_bWatchPts, m_bHidePts - 1);
			}
		}

		if( pSoldier->RushAttackAdvance() )
		{
			m_bSeekPts += 4;
			m_bWatchPts -= 4;
		}

		// sevenfm: more active civilians
		/*if(pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral && pSoldier->ubCivilianGroup != NON_CIV_GROUP)
		{
			m_bSeekPts += 2;
			m_bWatchPts -= 2;
		}*/

		// AI medics prefer help over seek
		if (AIRoleMedic(pSoldier))
		{
			if (m_bHidePts > -90)
				m_bSeekPts = min(m_bSeekPts, m_bHidePts - 1);
		}

		// sevenfm_AI: in GARRISON_AI_DEFEND_BUILDINGS (when not rushing) or for AIRoleMedic, Help is allowed strictly if Help weight > Seek weight;
		// otherwise preserve existing SEEK_POSITION / optimal-position arbitration
		if ((GarrisonDefendBuildings(pSoldier) && !pSoldier->RushAttackActive()) || AIRoleMedic(pSoldier))
		{
			BOOLEAN fHelpBeatsSeek = (m_bHelpPts > -90 && m_bHelpPts > m_bSeekPts);
			if (m_fOptimalSeekPosition)
			{
				m_bSeekPts = -99;
				DebugAI(AI_MSG_INFO, pSoldier, String("current spot is optimal seek position - disable seek"));
			}
			if (!fHelpBeatsSeek)
			{
				m_bHelpPts = -99;
			}
		}
		else if (m_fOptimalSeekPosition)
		{
			m_bSeekPts = -99;
			m_bHelpPts = -99;
			DebugAI(AI_MSG_INFO, pSoldier, String("current spot is optimal seek position - disable seek and help"));
		}
		else if (m_ubSeekType == SEEK_POSITION || (m_bSeekPts > -90 && m_bSeekPts > m_bHelpPts))
		{
			m_bHelpPts = -99;
		}
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("Decision weights: hide = %d, seek = %d, watch = %d, help = %d",m_bHidePts,m_bSeekPts,m_bWatchPts,m_bHelpPts));

}

BOOLEAN LegacyDecideRed::TryRedSeekStartFlanking( BOOLEAN fAbortSeek, BOOLEAN fOvercrowded )
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	BOOLEAN fNoStartFlanking = FALSE;

	if (pSoldier->bTeam == ENEMY_TEAM &&
		m_fSectorAttack && 
		m_ubSectorLeader != NOBODY &&
		(m_ubSectorLeader % 3) == 1)
	{
		fNoStartFlanking = TRUE;
	}

	// sevenfm: no flanking when doing garrison defense
	if (GarrisonDefense(pSoldier))
	{
		fNoStartFlanking = TRUE;
	}

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Possibly start RED flanking]"));

	// sevenfm: possibly start RED flanking
	if (pSoldier->bTacticalOrder == TACTICAL_ORDER_NONE &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_DISABLE_FLANKING) &&
		!AICheckUnderground() &&
		!fNoStartFlanking &&
		pSoldier->bTeam == ENEMY_TEAM &&
		( pSoldier->aiData.bAttitude == CUNNINGAID || pSoldier->aiData.bAttitude == CUNNINGSOLO ||
		( pSoldier->aiData.bAttitude == BRAVESOLO || pSoldier->aiData.bAttitude == BRAVEAID ) && (fOvercrowded || pSoldier->RetreatActive()) ) &&									
		pSoldier->bActionPoints >= APBPConstants[AP_MINIMUM] &&
		pSoldier->CheckInitialAP() &&
		!pSoldier->RushAttackActive() &&
		pSoldier->ubSoldierClass != SOLDIER_CLASS_ADMINISTRATOR &&
		!AIRoleCommander(pSoldier) &&
		!AIRoleSniper(pSoldier) &&
		!AIRoleMachinegunner(pSoldier) &&
		!AIRoleMortarOperator(pSoldier) &&
		(gAnimControl[ pSoldier->usAnimState ].ubHeight != ANIM_PRONE || fOvercrowded || pSoldier->RetreatActive()) &&
		!pSoldier->aiData.bUnderFire &&
		pSoldier->pathing.bLevel == 0 &&
		( pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->aiData.bOrders == FARPATROL ||	pSoldier->aiData.bOrders == CLOSEPATROL && NightTime() ) &&
		(!GuySawEnemy( pSoldier ) || fOvercrowded || pSoldier->RetreatActive() || fAbortSeek) &&
		!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		(fAbortSeek || CountFriendsFlankSameSpot(pSoldier, m_sClosestSeekSpot) < CountNearbyFriends(pSoldier, m_sClosestSeekSpot, MAX_FLANK_DIST) / 2) &&
		PythSpacesAway ( pSoldier->sGridNo, m_sClosestSeekSpot ) > MIN_FLANK_DIST &&
		(PythSpacesAway(pSoldier->sGridNo, m_sClosestSeekSpot) < MAX_FLANK_DIST || fAbortSeek && pSoldier->aiData.bAttitude == CUNNINGSOLO) &&
		// sevenfm_AI: early-exit query
		(fAbortSeek || AIQuery::HasFriendsBetweenMeAndSpotFromSpot(pSoldier, m_sClosestSeekSpot) || NightTime() || fOvercrowded))
	{
		UINT8 ubFriends, ubFriendsLeft, ubFriendsRight;
		UINT8 ubDirection = AIDirection(m_sClosestSeekSpot, pSoldier->sGridNo);

		ubFriends = CountFriendsInDirectionFromSpot(pSoldier, m_sClosestSeekSpot, ubDirection, VISION_RANGE * 2);
		ubFriendsLeft = CountFriendsInDirectionFromSpot(pSoldier, m_sClosestSeekSpot, gOneCDirection[ubDirection], VISION_RANGE * 2) +
						CountFriendsInDirectionFromSpot(pSoldier, m_sClosestSeekSpot, gTwoCDirection[ubDirection], VISION_RANGE * 2);
		ubFriendsRight = CountFriendsInDirectionFromSpot(pSoldier, m_sClosestSeekSpot, gOneCCDirection[ubDirection], VISION_RANGE * 2) +
						CountFriendsInDirectionFromSpot(pSoldier, m_sClosestSeekSpot, gTwoCCDirection[ubDirection], VISION_RANGE * 2);

		BOOLEAN fLeftFlankPossible = FALSE;
		BOOLEAN fRightFlankPossible = FALSE;

		if (ubFriendsLeft < ubFriends)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("left flanking possible"));
			fLeftFlankPossible = TRUE;
		}

		if (ubFriendsRight < ubFriends)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("right flanking possible"));
			fRightFlankPossible = TRUE;
		}

		INT32 sFlankingSpot = NOWHERE;									
		INT8 bAction = AI_ACTION_NONE;

		// decide flanking direction
		if (fLeftFlankPossible && !fRightFlankPossible)
		{
			bAction = AI_ACTION_FLANK_LEFT;
		}
		else if (fRightFlankPossible && !fLeftFlankPossible)
		{
			bAction = AI_ACTION_FLANK_RIGHT;
		}
		else if (fLeftFlankPossible && fRightFlankPossible)
		{
			if (Random(6) < 3)
				bAction = AI_ACTION_FLANK_LEFT;
			else
				bAction = AI_ACTION_FLANK_RIGHT;
		}
		
		if(bAction != AI_ACTION_NONE)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("search flanking spot for %s [%d]", szAction[bAction], bAction));

			sFlankingSpot = FindFlankingSpot(pSoldier, m_sClosestSeekSpot, bAction);

			// if found good flank spot, start flanking
			if (!TileIsOutOfBounds(sFlankingSpot))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("found flanking spot %d", sFlankingSpot));

				INT8 bTacticalOrder;
				if (bAction == AI_ACTION_FLANK_LEFT)
					bTacticalOrder = TACTICAL_ORDER_FLANK_LEFT;
				else
					bTacticalOrder = TACTICAL_ORDER_FLANK_RIGHT;

				pSoldier->aiData.usActionData = sFlankingSpot;

				// start flanking order
				pSoldier->StartTacticalOrder(bTacticalOrder, m_sClosestSeekSpot, m_bClosestSeekLevel, AIDirection(pSoldier->sGridNo, m_sClosestSeekSpot), 0, FLANKING_DURATION);

				// prevent this soldier from flanking in the future
				pSoldier->usSoldierFlagMask2 |= SOLDIER_DISABLE_FLANKING;

				// sevenfm: change orders when starting to flank
				if (pSoldier->aiData.bOrders == CLOSEPATROL)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("change CLOSEPATROL to FARPATROL"));
					pSoldier->aiData.bOrders = FARPATROL;
				}

				DebugAI(AI_MSG_INFO, pSoldier, String("start %s flanking", pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_LEFT ? "left" : "right"));

				//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"[%d] starts %s flanking around %d friends flank %d", pSoldier->ubID, pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_LEFT ? L"left" : L"right", sClosestDisturbance, CountFriendsFlankSameSpot(pSoldier, sClosestDisturbance));
				//BeginMultiPurposeLocator(sClosestDisturbance, pSoldier->pathing.bLevel, FALSE);

				pSoldier->aiData.bAction = bAction;
				return TRUE;
			}
			else
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("cannot find flanking spot"));
			}
		}
		else
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("no valid flanking direction"));
		}
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedSeekCautiousOrDirectMove( INT32 sAdvanceSpot )
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;

	DebugAI( AI_MSG_INFO, pSoldier, String("seek move is possible"));

	if (m_fSeekClimb)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("move to climb spot"));
		// sevenfm_AI: mark committed seek position so mid-turn sighting interruption can resume in Black AI
		if (m_ubSeekType == SEEK_POSITION)
		{
			CommitSeekPosition(pSoldier);
		}
		pSoldier->aiData.bAction = AI_ACTION_SEEK_OPPONENT;
		return TRUE;
		//return AI_ACTION_MOVE_TO_CLIMB;
	}
	else
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("move to disturbance"));

		BOOLEAN fSkipCautiousMove = (m_ubSeekType == SEEK_POSITION || TileIsOutOfBounds(m_sClosestDisturbance));
		BOOLEAN fSlowMovement = FALSE;
		BOOLEAN fApproachWatchedLocation = FALSE;

		// reserve APs for a possible crouch plus a shot
		// sevenfm_AI: evaluate cautious approach against enemy disturbance, not SEEK_POSITION tile
		INT8 bReserveAP = 0;
		INT32 sCautiousMoveSpot = NOWHERE;

		if (!fSkipCautiousMove)
		{
			bReserveAP = (INT8)(MinAPsToAttack(pSoldier, m_sClosestDisturbance, ADDTURNCOST, 0, TRUE) + GetAPsCrouch(pSoldier, TRUE));

			// slow movement forces soldier to use walking mode instead of running when approaching enemy
			if (!pSoldier->RushAttackAdvance() &&
				!(pSoldier->aiData.bUnderFire && !GuySawEnemy(pSoldier)) &&
				// sevenfm_AI: early-exit query
				!AIQuery::HasFriendsBlack(pSoldier, m_sClosestDisturbance))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("use slow movement"));
				fSlowMovement = TRUE;
			}

			// determine cautious move spot
			sCautiousMoveSpot = InternalGoAsFarAsPossibleTowards(pSoldier, pSoldier->aiData.usActionData, bReserveAP, AI_ACTION_SEEK_OPPONENT, fSlowMovement ? FLAG_CAUTIOUS : 0);
			DebugAI(AI_MSG_INFO, pSoldier, String("found cautious move spot %d reserving %d AP moving to %d slow movement %d", sCautiousMoveSpot, bReserveAP, pSoldier->aiData.usActionData, fSlowMovement));

			// standard check for cautious move, only allow in safe place when not rushing and not advancing to cover spot
			if (TileIsOutOfBounds(sCautiousMoveSpot) ||
				sCautiousMoveSpot == pSoldier->aiData.usActionData ||
				PythSpacesAway(sCautiousMoveSpot, m_sClosestDisturbance) >= PythSpacesAway(pSoldier->sGridNo, m_sClosestDisturbance) ||
				pSoldier->RushAttackAdvance() ||
				!TileIsOutOfBounds(sAdvanceSpot) ||
				InLightAtNight(sCautiousMoveSpot, pSoldier->pathing.bLevel) ||
				// sevenfm_AI: early-exit query
				AIQuery::HasFriendsBlack(pSoldier, m_sClosestDisturbance) ||
				pSoldier->aiData.bUnderFire && !GuySawEnemy(pSoldier) ||
				FindBombNearby(pSoldier, sCautiousMoveSpot, BOMB_DETECTION_RANGE))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("moving to advance spot or new spot is dangerous - skip cautious move"));
				fSkipCautiousMove = TRUE;
			}
		}

		if (!TileIsOutOfBounds(sCautiousMoveSpot) &&
			!fSkipCautiousMove &&
			pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
			!pSoldier->aiData.bUnderFire &&
			!CorpseWarning(pSoldier, sCautiousMoveSpot, pSoldier->pathing.bLevel))
		{
			// check if we are approaching visible watched location
			INT8 bHighestWatchLoc = GetHighestVisibleWatchedLoc(pSoldier->ubID);
			INT32 sVisibleWatchSpot = NOWHERE;
			INT8 bVisibleWatchLevel = 0;
			INT8 bVisibleWatchPts = 0;

			if (bHighestWatchLoc >= 0)
			{
				sVisibleWatchSpot = gsWatchedLoc[pSoldier->ubID][bHighestWatchLoc];
				bVisibleWatchLevel = gbWatchedLocLevel[pSoldier->ubID][bHighestWatchLoc];
				bVisibleWatchPts = gubWatchedLocPoints[pSoldier->ubID][bHighestWatchLoc];

				// check if we are approaching visible watched spot
				if (Chance(bVisibleWatchPts * 10) &&
					PythSpacesAway(pSoldier->sGridNo, sVisibleWatchSpot) < AIGunRange(pSoldier) &&
					PythSpacesAway(sCautiousMoveSpot, sVisibleWatchSpot) < PythSpacesAway(pSoldier->sGridNo, sVisibleWatchSpot))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("moving closer to visible watched location"));
					fApproachWatchedLocation = TRUE;
				}
			}
		}

		// let's be a bit cautious about going right up to a location without enough APs to shoot
		if (!fSkipCautiousMove &&
			!TileIsOutOfBounds(sCautiousMoveSpot) &&
			(// moving very close to enemy, reserve AP for attack
			PythSpacesAway(pSoldier->aiData.usActionData, m_sClosestDisturbance) < 5 ||
			// approaching watched location, reserve AP to ambush enemy
			fApproachWatchedLocation ||
			// approaching enemy with raised weapon
			pSoldier->AnimEndHeight() == ANIM_STAND &&
			WeaponReady(pSoldier) &&
			!pSoldier->aiData.bUnderFire &&
			PythSpacesAway(pSoldier->aiData.usActionData, m_sClosestDisturbance) < AIGunRange(pSoldier) &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestDisturbance) < TACTICAL_RANGE ||
			// moving out of sight cover close to currently unseen enemy
			SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE) &&
			!SightCoverAtSpot(pSoldier, pSoldier->aiData.usActionData, ANIM_STAND, FALSE) &&
			PythSpacesAway(pSoldier->aiData.usActionData, m_sClosestDisturbance) < TACTICAL_RANGE / 2) &&
			// sevenfm_AI: early-exit query
			!AIQuery::HasFriendsBlack(pSoldier, m_sClosestDisturbance))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("cautious move to %d", sCautiousMoveSpot));
			DebugAI(AI_MSG_INFO, pSoldier, String("reserve %d AP for shot", bReserveAP));

			ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestDisturbance);

			// raise gun first
			if( PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) != INVALID_ANIMATION &&
				//pSoldier->ubDirection == ubOpponentDir &&												
				(!gfTurnBasedAI || pSoldier->bActionPoints == pSoldier->bInitialActionPoints) &&
				pSoldier->AnimEndHeight() == ANIM_STAND &&
				pSoldier->aiData.bLastAction != AI_ACTION_RAISE_GUN &&
				fSlowMovement &&
				!WeaponReady(pSoldier) &&
				(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30))
			{
				if( GetAPsToReadyWeapon( pSoldier, PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) ) <= pSoldier->bActionPoints )
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("raise gun and move cautious to %d", sCautiousMoveSpot));

					pSoldier->aiData.bNextAction = AI_ACTION_SEEK_OPPONENT;
					pSoldier->aiData.usNextActionData = sCautiousMoveSpot;
					pSoldier->aiData.ubAIFlags |= AI_CAUTIOUS;

					pSoldier->aiData.bAction = AI_ACTION_RAISE_GUN;
					return TRUE;
				}
			}
			
			DebugAI(AI_MSG_INFO, pSoldier, String("found cautious move spot %d", sCautiousMoveSpot));

			if (fSlowMovement)
			{
				pSoldier->aiData.ubAIFlags |= AI_CAUTIOUS;
			}

			pSoldier->aiData.usActionData = sCautiousMoveSpot;
			DebugAI(AI_MSG_INFO, pSoldier, String("end turn after movement"));
			pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
			pSoldier->aiData.usNextActionData = 0;

			DebugAI(AI_MSG_INFO, pSoldier, String("movement mode %d", DetermineMovementMode(pSoldier, AI_ACTION_SEEK_OPPONENT)));

			// alt movement mode when seeking opponent
			if (DecideSeekReverse(pSoldier, m_sClosestThreat, m_bClosestThreatLevel))
				return TRUE;

			pSoldier->aiData.bAction = AI_ACTION_SEEK_OPPONENT;
			return TRUE;
		}
		else
		{
			// not doing cautious move, seek opponent
			DebugAI(AI_MSG_INFO, pSoldier, String("not doing cautious move, seek to %d", pSoldier->aiData.usActionData));

			// sevenfm_AI: mark committed seek position so mid-turn sighting interruption can resume in Black AI
			if (m_ubSeekType == SEEK_POSITION)
			{
				CommitSeekPosition(pSoldier);
			}

			// alt movement mode when seeking opponent
			if (DecideSeekReverse(pSoldier, m_sClosestThreat, m_bClosestThreatLevel))
				return TRUE;

			pSoldier->aiData.bAction = AI_ACTION_SEEK_OPPONENT;
			return TRUE;
		}
	}
}

BOOLEAN LegacyDecideRed::TryRedSeekAbortedFallback( INT32 sDangerousSpot )
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_INFO, pSoldier, String("abort seek, maybe try to climb here?"));

	// increment seek counter
	pSoldier->StopSeekIncrement();

	// abort seek, maybe try to climb here?
	if( SoldierAI(pSoldier) &&
		(pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM ) && 
		RangeChangeDesire(pSoldier) < 4 &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->pathing.bLevel == 0 &&
		gfTurnBasedAI &&
		pSoldier->bActionPoints == pSoldier->bInitialActionPoints &&
		pSoldier->aiData.bLastAction != AI_ACTION_CLIMB_ROOF &&
		CountNearbyFriendsOnRoof(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE/4) < CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE/4) / 2 &&
		Chance(100 - 100 / (1 + 2*CountNearbyFriends(pSoldier, pSoldier->sGridNo, DAY_VISION_RANGE/4))) &&
		CanClimbFromHere(pSoldier) &&
		IsActionAffordable(pSoldier, AI_ACTION_CLIMB_ROOF) )
	{
		pSoldier->aiData.bAction = AI_ACTION_CLIMB_ROOF;
		return TRUE;
	}

	// try to use smoke to cover movement
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[try to use smoke to cover movement]"));

	if( !TileIsOutOfBounds(sDangerousSpot) &&
		!Water(sDangerousSpot, pSoldier->pathing.bLevel) &&
		(pSoldier->CheckInitialAP() || gfTurnBasedAI) &&
		!InSmoke(sDangerousSpot, pSoldier->pathing.bLevel, FALSE) &&
		!InSmokeNearby(sDangerousSpot, pSoldier->pathing.bLevel) &&
		(CorpseWarning(pSoldier, sDangerousSpot, pSoldier->pathing.bLevel) || 
		InLightAtNight(sDangerousSpot, pSoldier->pathing.bLevel) && !SightCoverAtSpot(pSoldier, sDangerousSpot, ANIM_STAND, FALSE) ||
		InARoom(sDangerousSpot, NULL)) &&
		(	pSoldier->RushAttackAdvance() ||
			InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, FALSE) ||
			Chance(min(SoldierDifficultyLevel(pSoldier) * 10, pSoldier->StopSeekValue() * 10)) || 
			Chance(TeamPercentKilled(pSoldier->bTeam)) || 
			Chance(10 * CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE / 2))) )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("check if soldier can cover movement path with smoke"));

		CheckTossGrenadeAt(pSoldier, &m_BestThrow, sDangerousSpot, pSoldier->pathing.bLevel, EXPLOSV_SMOKE);

		// check adjacent spots
		if (!m_BestThrow.ubPossible)
		{
			UINT8	ubMovementCost;
			INT32	sTempGridNo;
			UINT8	ubDirection;

			// check adjacent reachable tiles
			for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
			{
				sTempGridNo = NewGridNo(sDangerousSpot, DirectionInc(ubDirection));

				if (sTempGridNo != sDangerousSpot)
				{
					ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][pSoldier->pathing.bLevel];

					if (ubMovementCost < TRAVELCOST_BLOCKED )
					{
						CheckTossGrenadeAt(pSoldier, &m_BestThrow, sTempGridNo, pSoldier->pathing.bLevel, EXPLOSV_SMOKE);
						if (m_BestThrow.ubPossible)
						{
							break;
						}
					}
				}
			}
		}

		if ( m_BestThrow.ubPossible )
		{
			pSoldier->aiData.bAction = TryExecutePreparedThrow( m_BestThrow, FALSE );
			return TRUE;
		}
	}

	// possibly start rush attack
	// sevenfm_AI: evaluate local rush attack against enemy disturbance, not SEEK_POSITION; disabled in GARRISON_AI_DEFEND_BUILDINGS
	DebugAI(AI_MSG_TOPIC, pSoldier, String("[possibly start local rush attack]"));
	if (pSoldier->bTeam == ENEMY_TEAM &&										
		!GarrisonDefendBuildings(pSoldier) &&
		pSoldier->CheckInitialAP() &&
		IsActionAffordable(pSoldier, AI_ACTION_FAKE_ALERT) &&
		pSoldier->StopSeekValue() > 1 &&
		CanRushAttack(pSoldier) &&										
		!TileIsOutOfBounds(m_sClosestDisturbance) &&
		AICheckWeOutnumberLocal(pSoldier, m_sClosestDisturbance) &&
		pSoldier->pathing.bLevel == 0 &&
		PythSpacesAway(pSoldier->sGridNo, m_sClosestDisturbance) < TACTICAL_RANGE &&
		// sevenfm_AI: early-exit query
		!AIQuery::HasFriendsFlankSameSpot(pSoldier, m_sClosestDisturbance))
	{
		UINT8 ubCanRushFriends;
		UINT8 ubRushAttackFriends;										
		UINT8 ubFriendsUnderAttack;
		UINT8 ubCorpses;
		UINT8 ubKnownEnemies;
		UINT8 ubOutnumberBonus = 0;
		INT32 iPathCost = 0;

		iPathCost = EstimatePlotPath(pSoldier, m_sClosestDisturbance, FALSE, FALSE, FALSE, RUNNING, pSoldier->bStealthMode, FALSE, 0);
		ubCanRushFriends = CountCanRushAttackFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4, APBPConstants[AP_MAXIMUM], TRUE, FALSE);
		ubRushAttackFriends = CountRushAttackFriends(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE);
		ubFriendsUnderAttack = CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE / 4);
		ubCorpses = CountCorpses(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4, FALSE);
		ubKnownEnemies = CountPublicKnownEnemies(pSoldier, m_sClosestDisturbance, TACTICAL_RANGE / 4);

		if (ubCanRushFriends > ubKnownEnemies)
		{
			ubOutnumberBonus = ubCanRushFriends - ubKnownEnemies;
		}

		DebugAI(AI_MSG_INFO, pSoldier, String("ubCanRushFriends %d ubFriendsUnderAttack %d ubCorpses %d ubKnownEnemies %d", ubCanRushFriends, ubFriendsUnderAttack, ubCorpses, ubKnownEnemies));

		if (iPathCost > 0 &&
			iPathCost < APBPConstants[AP_MAXIMUM] * 2 &&
			ubCanRushFriends + ubRushAttackFriends > ubCorpses + ubCorpses * TeamPercentKilled(pSoldier->bTeam) / 100 &&
			ubCanRushFriends + ubRushAttackFriends > ubKnownEnemies + ubKnownEnemies * TeamPercentKilled(pSoldier->bTeam) / 100 &&
			Chance(10 * pSoldier->StopSeekValue() + ubRushAttackFriends * 10) &&
			(Chance(ubOutnumberBonus * 5) || Chance(ubFriendsUnderAttack * 10) || Chance(ubRushAttackFriends * 10)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("start local rush attack at spot %d", m_sClosestDisturbance));
			StartRushAttackFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4, APBPConstants[AP_MAXIMUM]);
			pSoldier->RushAttackStart();

			// simulate radio communication
			pSoldier->aiData.bAction = AI_ACTION_FAKE_ALERT;
			return TRUE;
		}										
	}

	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedSeekAction()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 sDangerousSpot;
	INT32 sLastSafeSpot;

	DebugAI( AI_MSG_INFO, pSoldier, String("[seek]"));

	// sevenfm: disable help if seek decided to prevent AI from going back and forth
	m_bHelpPts = -99;

	// if there is an opponent reachable					
	// sevenfm: allow seeking in prone stance if we haven't seen enemy for several turns
	// allow seeking if current spot is dangerous (no prone sight cover or under attack)
	if (!TileIsOutOfBounds(m_sClosestSeekSpot))
	{
		// sevenfm: before anything else, try to turn to closest disturbance
		/*DebugAI( AI_MSG_TOPIC, pSoldier, String("[turn to closest threat before seeking]"));
		if( !TileIsOutOfBounds(m_sClosestThreat) &&
			GuySawEnemy(pSoldier) &&
			pSoldier->AnimEndHeight() > ANIM_PRONE &&
			!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_UNSEEN) &&
			LOS_Virtual(pSoldier, m_sClosestThreat, m_bClosestThreatLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS) )
		{
			ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestThreat);

			// if soldier is not already facing in that direction,
			// and the opponent is close enough that he could possibly be seen
			if( pSoldier->ubDirection != ubOpponentDir &&
				pSoldier->InternalIsValidStance( ubOpponentDir, gAnimControl[ pSoldier->usAnimState ].ubEndHeight ) &&
				pSoldier->bActionPoints >= GetAPsToLook(pSoldier)  )
			{
				// turn
				pSoldier->aiData.usActionData = ubOpponentDir;
				pSoldier->aiData.bNextAction = AI_ACTION_NONE;
				pSoldier->aiData.usNextActionData = 0;

				// don't turn to unseen again this turn
				pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_UNSEEN;

				DebugAI( AI_MSG_INFO, pSoldier, String("turn to closest threat before seeking"));
				return(AI_ACTION_CHANGE_FACING);
			}
		}*/

		//////////////////////////////////////////////////////////////////////
		// SEEK CLOSEST DISTURBANCE: GO DIRECTLY TOWARDS CLOSEST KNOWN OPPONENT
		//////////////////////////////////////////////////////////////////////

		INT16 bReserveSeekAP = 0;
		UINT16 usMovementMode = DetermineMovementMode(pSoldier, AI_ACTION_SEEK_OPPONENT);
		INT32 sTestMoveSpot = InternalGoAsFarAsPossibleTowards(pSoldier, m_sClosestSeekSpot, bReserveSeekAP, AI_ACTION_SEEK_OPPONENT, 0);
		INT32 sEnemyRefSpot = !TileIsOutOfBounds(m_sClosestDisturbance) ? m_sClosestDisturbance : m_sClosestOpponent;

		// sevenfm_AI: compare sTestMoveSpot distance against enemy reference spot, not friendly SEEK_POSITION
		if(!TileIsOutOfBounds(sEnemyRefSpot) && 
			!TileIsOutOfBounds(sTestMoveSpot) &&
			PythSpacesAway(sTestMoveSpot, sEnemyRefSpot) <= DAY_VISION_RANGE &&
			!SightCoverAtSpot(pSoldier, sTestMoveSpot, ANIM_STAND, FALSE) &&
			!pSoldier->RushAttackAdvance() &&
			!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE))
		{
			if (usMovementMode == RUNNING || usMovementMode == WALKING)
			{
				bReserveSeekAP = APBPConstants[AP_CHANGE_FACING] + GetAPsCrouch(pSoldier, TRUE);
				if (!SightCoverAtSpot(pSoldier, sTestMoveSpot, ANIM_CROUCH, FALSE))
				{
					bReserveSeekAP += GetAPsProne(pSoldier, TRUE);
				}
			}
			else if (usMovementMode == SWATTING)
			{
				bReserveSeekAP = APBPConstants[AP_LOOK_CROUCHED] + GetAPsProne(pSoldier, TRUE);
			}
		}

		DebugAI( AI_MSG_INFO, pSoldier, String("ReserveSeekAP %d", bReserveSeekAP));

		// sevenfm: sClosestDisturbance is the climb point
		// if we already there, then try to climb
		if (pSoldier->sGridNo == m_sClosestSeekSpot)
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("at seek spot already"));
			if (m_fSeekClimb)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("climb spot"));

				// wait for next turn if turnbased (to climb with max APs)
				if (gfTurnBasedAI &&
					pSoldier->bActionPoints < pSoldier->bInitialActionPoints)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("wait for next turn to climb with full AP"));

					pSoldier->aiData.bNextAction = AI_ACTION_NONE;
					pSoldier->aiData.usNextActionData = 0;
					pSoldier->aiData.bAction = AI_ACTION_END_TURN;
					return TRUE;
				}

				// climb
				if (IsActionAffordable(pSoldier, AI_ACTION_CLIMB_ROOF))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("climb"));

					// sevenfm_AI: mark committed seek position so mid-turn sighting interruption can resume in Black AI
					if (m_ubSeekType == SEEK_POSITION)
					{
						CommitSeekPosition(pSoldier);
					}

					pSoldier->aiData.bNextAction = AI_ACTION_NONE;
					pSoldier->aiData.usNextActionData = 0;
					pSoldier->aiData.bAction = AI_ACTION_CLIMB_ROOF;
					return TRUE;
				}

				// cannot climb at all
				DebugAI(AI_MSG_INFO, pSoldier, String("cannot climb"));
			}
			else if(m_ubSeekType == SEEK_JUMP_WINDOW)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("jump window spot"));

				// wait for next turn if turnbased
				if (gfTurnBasedAI &&
					pSoldier->bActionPoints < pSoldier->bInitialActionPoints &&
					!IsActionAffordable(pSoldier, AI_ACTION_JUMP_WINDOW))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("wait for next turn to jump window with full AP"));

					pSoldier->aiData.bNextAction = AI_ACTION_NONE;
					pSoldier->aiData.usNextActionData = 0;
					pSoldier->aiData.bAction = AI_ACTION_END_TURN;
					return TRUE;
				}

				if (DecideJumpWindow(pSoldier, m_sClosestOpponent))
					return TRUE;

				DebugAI(AI_MSG_INFO, pSoldier, String("cannot jump window"));
			}
			else if (m_ubSeekType == SEEK_PLANT_BOMB)
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("plant bomb spot"));

				// wait for next turn if turnbased
				if (gfTurnBasedAI &&
					pSoldier->bActionPoints < pSoldier->bInitialActionPoints &&
					!IsActionAffordable(pSoldier, AI_ACTION_PLANT_BOMB))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("wait for next turn to plant bomb with full AP"));

					pSoldier->aiData.bNextAction = AI_ACTION_NONE;
					pSoldier->aiData.usNextActionData = 0;
					pSoldier->aiData.bAction = AI_ACTION_END_TURN;
					return TRUE;
				}

				if (DecideBlowUpObstacle(pSoldier, m_sClosestOpponent))
					return TRUE;
			}
		}
		else
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("try to move towards closest disturbance %d reserving %d AP", m_sClosestSeekSpot, bReserveSeekAP));

			INT32 sAdvanceSpot = NOWHERE;
			BOOLEAN fAdvanceSearchRan = FALSE;

			// sevenfm_AI: reuse sTestMoveSpot (and its stored path) when bReserveSeekAP remained 0
			INT32 sMoveSpot = (bReserveSeekAP == 0)
				? sTestMoveSpot
				: InternalGoAsFarAsPossibleTowards(pSoldier, m_sClosestSeekSpot, bReserveSeekAP, AI_ACTION_SEEK_OPPONENT, 0);
			DebugAI(AI_MSG_INFO, pSoldier, String("move spot %d", sMoveSpot));

			DebugAI(AI_MSG_INFO, pSoldier, String("possibly find unlimited sight cover advance spot"));
			// sevenfm: try to advance using sight cover
			if( gfTurnBasedAI &&
				AllowComplexAI(pSoldier) &&
				!TileIsOutOfBounds(sMoveSpot) &&
				TileIsOutOfBounds(sAdvanceSpot) &&
				UseSightCoverAdvance(pSoldier) &&
				!pSoldier->RushAttackAdvance() &&
				// sevenfm_AI: early-exit query
				(AICheckTown() || AICheckUnderground() || AICheckShortWeaponRange(pSoldier) || !AICheckHasGun(pSoldier) || AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE)) &&
				!AICheckSuccessfulAttack(pSoldier, TRUE) &&
				m_ubSeekType == SEEK_NORMAL &&
				!TileIsOutOfBounds(m_sClosestOpponent) &&
				//PythSpacesAway(sMoveSpot, sClosestOpponent) < AIMaxDistanceVisible(NULL, sMoveSpot, pSoldier->pathing.bLevel) &&
				(PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE || 
				(AISpecialRole(pSoldier) || TeamHighPercentKilled(pSoldier->bTeam) || pSoldier->aiData.bAIMorale < MORALE_CONFIDENT) && PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= MAX_VISION_RANGE) &&
				PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&								
				(!SightCoverAtSpot(pSoldier, sMoveSpot, ANIM_STAND, FALSE) || InLightAtNight(sMoveSpot, pSoldier->pathing.bLevel) || CorpseWarning(pSoldier, sMoveSpot, pSoldier->pathing.bLevel)))
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("find advance spot to %d", m_sClosestSeekSpot));
				fAdvanceSearchRan = TRUE;
				sAdvanceSpot = FindAdvanceSpot(pSoldier, m_sClosestSeekSpot, AI_ACTION_SEEK_OPPONENT, ADVANCE_SPOT_SIGHT_COVER, TRUE);
				
				if( !TileIsOutOfBounds(sAdvanceSpot) )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("found advance spot %d", sAdvanceSpot));
				}
				else if (pSoldier->bActionPoints < pSoldier->bInitialActionPoints && 
						(!pSoldier->RushAttackAdvance() || pSoldier->bActionPoints < APBPConstants[AP_MINIMUM] / 2) &&
						(pSoldier->aiData.bOrders != SEEKENEMY || pSoldier->aiData.bAIMorale < MORALE_FEARLESS) &&
						!AICheckUnderAttack(pSoldier, pSoldier->sGridNo, FALSE) &&
						PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE &&
						SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("has sight cover at current spot, wait for next turn to check with full AP"));
					pSoldier->aiData.bAction = AI_ACTION_END_TURN;
					return TRUE;
				}
			}

			// sevenfm: try to find advance spot with prone sight cover
			/*if (gfTurnBasedAI &&
				!TileIsOutOfBounds(sMoveSpot) &&
				TileIsOutOfBounds(sAdvanceSpot) &&
				UseSightCoverAdvance(pSoldier) &&
				!AICheckSuccessfulAttack(pSoldier, TRUE) &&
				m_ubSeekType == SEEK_NORMAL &&
				!TileIsOutOfBounds(m_sClosestOpponent) &&
				(PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE || 
				(AICheckSpecialRole(pSoldier) || TeamHighPercentKilled(pSoldier->bTeam) || pSoldier->aiData.bAIMorale < MORALE_CONFIDENT) && PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= MAX_VISION_RANGE) &&
				PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
				!SightCoverAtSpot(pSoldier, sMoveSpot, ANIM_PRONE, FALSE))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("find prone advance spot"));
				sAdvanceSpot = FindAdvanceSpot(pSoldier, m_sClosestDisturbance, AI_ACTION_SEEK_OPPONENT, ADVANCE_SPOT_PRONE_COVER, FALSE);

				if (!TileIsOutOfBounds(sAdvanceSpot))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("found prone advance spot %d", sAdvanceSpot));
				}
			}*/

			DebugAI(AI_MSG_INFO, pSoldier, String("possibly find any cover advance spot"));
			// sevenfm: try to find advance spot with any cover
			if( gfTurnBasedAI &&
				!TileIsOutOfBounds(sMoveSpot) &&
				!TileIsOutOfBounds(m_sClosestOpponent) &&
				TileIsOutOfBounds(sAdvanceSpot) &&
				UseSightCoverAdvance(pSoldier) &&	
				m_ubSeekType == SEEK_NORMAL &&
				//PythSpacesAway(pSoldier->sGridNo, sClosestOpponent) < DAY_VISION_RANGE * 2 &&
				(PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE || 
				(AISpecialRole(pSoldier) || TeamHighPercentKilled(pSoldier->bTeam) || pSoldier->aiData.bAIMorale < MORALE_CONFIDENT) && PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= MAX_VISION_RANGE) &&
				PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
				(!SightCoverAtSpot(pSoldier, sMoveSpot, ANIM_PRONE, FALSE) || InLightAtNight(sMoveSpot, pSoldier->pathing.bLevel) || CorpseWarning(pSoldier, sMoveSpot, pSoldier->pathing.bLevel)) &&
				!AnyCoverAtSpot(pSoldier, sMoveSpot) )
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("find any cover advance spot to %d", m_sClosestSeekSpot));
				fAdvanceSearchRan = TRUE;
				sAdvanceSpot = FindAdvanceSpot(pSoldier, m_sClosestSeekSpot, AI_ACTION_SEEK_OPPONENT, ADVANCE_SPOT_ANY_COVER, FALSE);
				DebugAI(AI_MSG_INFO, pSoldier, String("advance spot %d", sAdvanceSpot));

				if( !TileIsOutOfBounds(sAdvanceSpot) )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("found any cover advance spot %d", sAdvanceSpot));
				}
				else if (pSoldier->bActionPoints < pSoldier->bInitialActionPoints &&
					(!pSoldier->RushAttackAdvance() || pSoldier->bActionPoints < APBPConstants[AP_MINIMUM] / 2) &&
					(pSoldier->aiData.bOrders != SEEKENEMY || pSoldier->aiData.bAIMorale < MORALE_FEARLESS) &&
					!AICheckUnderAttack(pSoldier, pSoldier->sGridNo, FALSE) &&
					PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE &&
					AnyCoverAtSpot(pSoldier, pSoldier->sGridNo))
				{
					// if not already crouched, crouch down first
					if (pSoldier->AnimEndHeight() > ANIM_CROUCH &&
						IsValidStance(pSoldier, ANIM_CROUCH) &&
						GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints &&
						!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE))
					{
						pSoldier->aiData.usActionData = ANIM_CROUCH;
						pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
						pSoldier->aiData.usNextActionData = 0;
						pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
						return TRUE;
					}

					// if not prone, go prone first
					if (!MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE) &&										
						pSoldier->AnimEndHeight() > ANIM_PRONE &&
						IsValidStance(pSoldier, ANIM_PRONE) &&
						GetAPsToChangeStance(pSoldier, ANIM_PRONE) <= pSoldier->bActionPoints &&
						!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE))
					{
						pSoldier->aiData.usActionData = ANIM_PRONE;
						pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
						pSoldier->aiData.usNextActionData = 0;
						pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
						return TRUE;
					}

					DebugAI(AI_MSG_INFO, pSoldier, String("has any cover at current spot, wait for next turn to check with full AP"));
					pSoldier->aiData.bAction = AI_ACTION_END_TURN;
					return TRUE;
				}
			}

			DebugAI(AI_MSG_INFO, pSoldier, String("possibly find sight cover advance spot"));
			// try to find spot with sight cover - useful at night or when advancing using smoke
			if (gfTurnBasedAI &&
				AllowComplexAI(pSoldier) &&
				!TileIsOutOfBounds(sMoveSpot) &&
				TileIsOutOfBounds(sAdvanceSpot) &&
				UseSightCoverAdvance(pSoldier) &&
				!pSoldier->RushAttackAdvance() &&
				!AICheckSuccessfulAttack(pSoldier, TRUE) &&
				m_ubSeekType == SEEK_NORMAL &&
				!TileIsOutOfBounds(m_sClosestOpponent) &&
				(PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE || 
				(AISpecialRole(pSoldier) || TeamHighPercentKilled(pSoldier->bTeam) || pSoldier->aiData.bAIMorale < MORALE_CONFIDENT) && PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= MAX_VISION_RANGE) &&
				PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 4 &&
				pSoldier->aiData.bAIMorale >= MORALE_CONFIDENT &&
				//(NightLight() || FindClosestVisibleSmoke(pSoldier, sSmokeSpot, bSmokeLevel, FALSE)) &&
				FindClosestVisibleSmoke(pSoldier, m_sSmokeSpot, m_bSmokeLevel, FALSE) &&
				!SightCoverAtSpot(pSoldier, sMoveSpot, ANIM_STAND, FALSE))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("find sight advance spot"));
				fAdvanceSearchRan = TRUE;
				sAdvanceSpot = FindAdvanceSpot(pSoldier, m_sClosestSeekSpot, AI_ACTION_SEEK_OPPONENT, ADVANCE_SPOT_SIGHT_COVER, FALSE, SPOT_FLAG_SMOKE);

				if (!TileIsOutOfBounds(sAdvanceSpot))
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("found sight advance spot %d", sAdvanceSpot));
				}
				else if (pSoldier->bActionPoints < pSoldier->bInitialActionPoints &&
					(!pSoldier->RushAttackAdvance() || pSoldier->bActionPoints < APBPConstants[AP_MINIMUM] / 2) &&
					(pSoldier->aiData.bOrders != SEEKENEMY || pSoldier->aiData.bAIMorale < MORALE_FEARLESS) &&
					!AICheckUnderAttack(pSoldier, pSoldier->sGridNo, FALSE) &&
					PythSpacesAway(sMoveSpot, m_sClosestOpponent) <= DAY_VISION_RANGE &&
					SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) && 
					(InSmoke(pSoldier->sGridNo, pSoldier->pathing.bLevel, FALSE) || AnyCoverAtSpot(pSoldier, pSoldier->sGridNo)))
				{
					// if not already crouched, crouch down first
					if (pSoldier->AnimEndHeight() > ANIM_CROUCH &&
						IsValidStance(pSoldier, ANIM_CROUCH) &&
						GetAPsToChangeStance(pSoldier, ANIM_CROUCH) <= pSoldier->bActionPoints &&
						!SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE))
					{
						pSoldier->aiData.usActionData = ANIM_CROUCH;
						pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
						pSoldier->aiData.usNextActionData = 0;
						pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
						return TRUE;
					}

					DebugAI(AI_MSG_INFO, pSoldier, String("has sight cover at current spot, wait for next turn to check with full AP"));
					pSoldier->aiData.bAction = AI_ACTION_END_TURN;
					return TRUE;
				}
			}

			// update path							
			if( !TileIsOutOfBounds(sAdvanceSpot) )
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("find path to advance spot %d", sAdvanceSpot));
				pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier, sAdvanceSpot, 0, AI_ACTION_SEEK_OPPONENT, 0);
				DebugAI(AI_MSG_INFO, pSoldier, String("check path to advance spot %d path spot %d", sAdvanceSpot, pSoldier->aiData.usActionData));
			}
			else
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("find path to disturbance %d", m_sClosestSeekSpot));
				// sevenfm_AI: reuse sMoveSpot and its stored path when no FindAdvanceSpot search overwrote pSoldier->pathing
				if (fAdvanceSearchRan)
				{
					pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier, m_sClosestSeekSpot, bReserveSeekAP, AI_ACTION_SEEK_OPPONENT, 0);
				}
				else
				{
					pSoldier->aiData.usActionData = sMoveSpot;
				}
				DebugAI(AI_MSG_INFO, pSoldier, String("check path to disturbance spot %d reserving %d AP, path spot %d", m_sClosestSeekSpot, bReserveSeekAP, pSoldier->aiData.usActionData));
			}

			// if it's possible						
			if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
			{
				BOOLEAN fAbortSeek = FALSE;
				BOOLEAN fOvercrowded = FALSE;
				sDangerousSpot = NOWHERE;
				sLastSafeSpot = NOWHERE;

				DebugAI( AI_MSG_INFO, pSoldier, String("found seek spot %d", pSoldier->aiData.usActionData));

				// sevenfm_AI: pass enemy disturbance to AbortFinalSpot/AbortPath (not SEEK_POSITION)
				fAbortSeek = AbortFinalSpot(pSoldier, pSoldier->aiData.usActionData, AI_ACTION_SEEK_OPPONENT, m_sClosestDisturbance, m_bClosestDisturbanceLevel, sDangerousSpot);

				// sevenfm: need to check path for fresh corpses
				if(!fAbortSeek)
				{
					DebugAI(AI_MSG_INFO, pSoldier, String("check path for dangerous spots"));
					fAbortSeek = AbortPath(pSoldier, AI_ACTION_SEEK_OPPONENT, m_sClosestDisturbance, m_bClosestDisturbanceLevel, sDangerousSpot, sLastSafeSpot);
					if(fAbortSeek && sLastSafeSpot != NOWHERE)
					{
						fAbortSeek = FALSE;
						pSoldier->aiData.usActionData = sLastSafeSpot;
					}
				}

				if( CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4) > 2 )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("current location is overcrowded"));
					fOvercrowded = TRUE;
				}

				if ( TryRedSeekStartFlanking(fAbortSeek, fOvercrowded) )
					return TRUE;

				if ( !fAbortSeek )
				{
					if ( TryRedSeekCautiousOrDirectMove(sAdvanceSpot) )
						return TRUE;
				}
				else
				{
					if ( TryRedSeekAbortedFallback(sDangerousSpot) )
						return TRUE;
				}

				DebugAI( AI_MSG_INFO, pSoldier, String("found enemy, movement is possible but seek aborted, disable help decision also"));
				// found enemy, movement is possible but seek aborted (InLightAtNight or found fresh corpse)
			}
			else
			{
				// found reachable disturbance but cannot find path
				DebugAI( AI_MSG_INFO, pSoldier, String("found enemy, cannot find path"));
			}					
		}
	}
	else
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("no reachable disturbance or lying prone so cannot seek"));
	}

	// mark SEEKING as impossible for next time through while loop
	m_bSeekPts = -99;

	DebugAI( AI_MSG_INFO, pSoldier, String("seek failed"));
	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedWatchAction()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;

	DebugAI( AI_MSG_INFO, pSoldier, String("[watch]"));

	// take a look at our highest watch point... if it's still visible, turn to face it and then wait
	m_bHighestWatchLoc = GetHighestVisibleWatchedLoc( pSoldier->ubID );
	//sDistVisible =  DistanceVisible( pSoldier, DIRECTION_IRRELEVANT, DIRECTION_IRRELEVANT, gsWatchedLoc[ pSoldier->ubID ][ bHighestWatchLoc ] );

	if ( m_bHighestWatchLoc != -1 )
	{
		// see if we need turn to face that location
		ubOpponentDir = AIDirection(pSoldier->sGridNo, gsWatchedLoc[ pSoldier->ubID ][ m_bHighestWatchLoc ]);

		DebugAI(AI_MSG_INFO, pSoldier, String("Highest watch location: [%d] %d %d watch dir: %d", m_bHighestWatchLoc, gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc], gbWatchedLocLevel[pSoldier->ubID][m_bHighestWatchLoc], ubOpponentDir));

		// consider at least crouching
		if( gAnimControl[ pSoldier->usAnimState ].ubEndHeight == ANIM_STAND &&
			IsValidStance( pSoldier, ANIM_CROUCH ) &&
			pSoldier->bActionPoints >= GetAPsCrouch(pSoldier, TRUE) )
		{
			pSoldier->aiData.usActionData = ANIM_CROUCH;

			DebugAI( AI_MSG_INFO, pSoldier, String("crouch to watch"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
			return TRUE;
		}

		// raise weapon if not raised
		if( PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) != INVALID_ANIMATION &&
			!WeaponReady(pSoldier) &&
			(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30) &&
			pSoldier->bActionPoints >= GetAPsToReadyWeapon( pSoldier, PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) ) )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("raise weapon"));
			pSoldier->aiData.bAction = AI_ACTION_RAISE_GUN;
			return TRUE;
		}

		// if soldier is not already facing in that direction,
		// and the opponent is close enough that he could possibly be seen
		if( pSoldier->ubDirection != ubOpponentDir &&
			pSoldier->InternalIsValidStance( ubOpponentDir, gAnimControl[ pSoldier->usAnimState ].ubEndHeight ) &&
			pSoldier->bActionPoints >= GetAPsToLook(pSoldier)  )
		{
			// turn
			pSoldier->aiData.usActionData = ubOpponentDir;
			//pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
			DebugAI( AI_MSG_INFO, pSoldier, String("turn to watched location"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_FACING;
			return TRUE;
		}						

		// possibly go prone, check that we'll have line of sight to standing enemy at watched location
		// sevenfm_AI: allow going prone while watching in both turn-based and real-time
		if (gAnimControl[ pSoldier->usAnimState ].ubEndHeight == ANIM_CROUCH &&
			IsValidStance( pSoldier, ANIM_PRONE ) &&
			pSoldier->bActionPoints >= GetAPsProne(pSoldier, TRUE) &&
			(!InARoom(pSoldier->sGridNo, NULL) || pSoldier->pathing.bLevel > 0 || pSoldier->aiData.bUnderFire) &&
			LOS_LocationStance(pSoldier->sGridNo, pSoldier->pathing.bLevel, ANIM_PRONE, gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc], gbWatchedLocLevel[pSoldier->ubID][m_bHighestWatchLoc], ANIM_STAND, MAX_VISION_RANGE))
		{
			pSoldier->aiData.usActionData = ANIM_PRONE;

			if (PickSoldierReadyAnimation(pSoldier, FALSE, FALSE) != INVALID_ANIMATION &&
				pSoldier->bActionPoints >= GetAPsProne(pSoldier, TRUE) + GetAPsToReadyWeapon(pSoldier, PickSoldierReadyAnimation(pSoldier, FALSE, FALSE)))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("raise weapon after going prone"));
				pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
			}
			//pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
			//pSoldier->aiData.usNextActionData = 0;

			DebugAI( AI_MSG_INFO, pSoldier, String("go prone"));
			pSoldier->aiData.bAction = AI_ACTION_CHANGE_STANCE;
			return TRUE;
		}

		// possibly start focus on watched location
		/*if (pSoldier->ubDirection == ubOpponentDir &&
			WeaponReady(pSoldier) &&
			AIGunInHandScoped(pSoldier) &&
			!pSoldier->IsFocusing() &&
			pSoldier->bActionPoints >= GetAPsToFocus(pSoldier, gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc]) &&
			CheckFocusSpot(pSoldier, gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc], gbWatchedLocLevel[pSoldier->ubID][m_bHighestWatchLoc]) &&
			pSoldier->CanFocus(gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc], gbWatchedLocLevel[pSoldier->ubID][m_bHighestWatchLoc]))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("start focusing at watched location: spot %d level %d", gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc], gbWatchedLocLevel[pSoldier->ubID][m_bHighestWatchLoc]));

			pSoldier->ubAISkillUse = SKILLS_FOCUS;
			pSoldier->aiData.usActionData = gsWatchedLoc[pSoldier->ubID][m_bHighestWatchLoc];
			pSoldier->bTargetLevel = gbWatchedLocLevel[pSoldier->ubID][m_bHighestWatchLoc];
			return AI_ACTION_USE_SKILL;
		}*/

		// sevenfm: possibly use focus to scan area
		if ((gfTurnBasedAI || pSoldier->CheckInitialAP()) &&
			SoldierAI(pSoldier) &&
			WeaponReady(pSoldier) &&
			AIGunInHandScoped(pSoldier) &&
			pSoldier->bActionPoints >= APBPConstants[AP_SPOTTER] &&
			//!pSoldier->aiData.bUnderFire &&
			//!GuySawEnemy(pSoldier, SEEN_LAST_TURN) &&
			!TileIsOutOfBounds(m_sClosestOpponent) &&
			PythSpacesAway(pSoldier->sGridNo, m_sClosestOpponent) > TACTICAL_RANGE / 2 &&
			!pSoldier->IsFocusing() &&
			pSoldier->CanUseSkill(SKILLS_FOCUS, FALSE) &&
			(AIRoleSniper(pSoldier) || Chance(10 * SoldierDifficultyLevel(pSoldier))))
		{
			INT32 sFocusSpot;
			INT8 bFocusLevel;

			if (FindCombatFocusSpot(pSoldier, sFocusSpot, bFocusLevel))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("start focusing at location: spot %d level %d", sFocusSpot, bFocusLevel));

				pSoldier->ubAISkillUse = SKILLS_FOCUS;
				pSoldier->aiData.usActionData = sFocusSpot;
				pSoldier->bTargetLevel = bFocusLevel;

				if (!gfTurnBasedAI)
				{
					pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
					pSoldier->aiData.usNextActionData = RealtimeDelay(pSoldier);
				}

				pSoldier->aiData.bAction = AI_ACTION_USE_SKILL;
				return TRUE;
			}
		}

		//ScreenMsg(FONT_MCOLOR_LTBLUE, MSG_INTERFACE, L"[%d] watch", pSoldier->ubID);
		//BeginMultiPurposeLocator(gsWatchedLoc[ pSoldier->ubID ][ bHighestWatchLoc ], gbWatchedLocLevel[ pSoldier->ubID ][ bHighestWatchLoc ], FALSE);

		DebugAI( AI_MSG_INFO, pSoldier, String("watch at %d level %d", gsWatchedLoc[ pSoldier->ubID ][ m_bHighestWatchLoc ], gbWatchedLocLevel[ pSoldier->ubID ][ m_bHighestWatchLoc ]));
		pSoldier->aiData.bAction = AI_ACTION_NONE;
		return TRUE;
		//return(AI_ACTION_END_TURN);
	}

	m_bWatchPts = -99;
	DebugAI( AI_MSG_INFO, pSoldier, String("watch failed"));
	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedHelpAction()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 sDangerousSpot;
	INT32 sLastSafeSpot;

	DebugAI( AI_MSG_INFO, pSoldier, String("[help]"));

	// sevenfm: disable seek if help decided to prevent AI from going back and forth
	m_bSeekPts = -99;

	if (!TileIsOutOfBounds(m_sClosestFriend) )
	{
		//////////////////////////////////////////////////////////////////////
		// GO DIRECTLY TOWARDS CLOSEST FRIEND UNDER FIRE OR WHO LAST RADIOED
		//////////////////////////////////////////////////////////////////////
		DebugAI( AI_MSG_INFO, pSoldier, String("closest friend %d", m_sClosestFriend));

		INT16 bReserveAP = GetAPsCrouch( pSoldier, TRUE);
		if(m_fHelpClimb || DetermineMovementMode(pSoldier, AI_ACTION_SEEK_FRIEND) == RUNNING)
		{
			bReserveAP = 0;
		}
		DebugAI( AI_MSG_INFO, pSoldier, String("reserve %d AP", bReserveAP));

		pSoldier->aiData.usActionData = InternalGoAsFarAsPossibleTowards(pSoldier,m_sClosestFriend,bReserveAP, AI_ACTION_SEEK_FRIEND,0);
		DebugAI( AI_MSG_INFO, pSoldier, String("found help spot %d", pSoldier->aiData.usActionData));

		sDangerousSpot = NOWHERE;
		sLastSafeSpot = NOWHERE;

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData) && 
			AbortFinalSpot(pSoldier, pSoldier->aiData.usActionData, AI_ACTION_SEEK_FRIEND, m_sClosestFriend, m_bClosestDisturbanceLevel, sDangerousSpot))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("dangerous spot! abort!"));
			pSoldier->aiData.usActionData = NOWHERE;
		}

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData) &&
			AbortPath(pSoldier, AI_ACTION_SEEK_FRIEND, m_sClosestDisturbance, m_bClosestDisturbanceLevel, sDangerousSpot, sLastSafeSpot))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("dangerous spot! abort!"));
			pSoldier->aiData.usActionData = NOWHERE;
		}

		// if new spot is safe to move
		if( !TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			if ( m_fHelpClimb )
			{
				// need to climb AND have enough APs to get there this turn
				if (pSoldier->sGridNo == m_sClosestFriend)
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("at climb gridno"));

					// wait for next turn to have full APs
					if( gfTurnBasedAI && pSoldier->bActionPoints < pSoldier->bInitialActionPoints )
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("wait for next turn"));
						pSoldier->aiData.bAction = AI_ACTION_END_TURN;
						return TRUE;
					}
					// climb
					if( IsActionAffordable(pSoldier, AI_ACTION_CLIMB_ROOF) )
					{
						DebugAI( AI_MSG_INFO, pSoldier, String("climb"));

						pSoldier->aiData.bAction = AI_ACTION_CLIMB_ROOF;
						return TRUE;
					}
					// don't have enough AP for climbing
					DebugAI( AI_MSG_INFO, pSoldier, String("don't have enough AP for climbing"));
				}
				else
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("move to climbing spot"));
					// move to climbing spot
					pSoldier->aiData.bAction = AI_ACTION_SEEK_FRIEND;
					return TRUE;
					//return AI_ACTION_MOVE_TO_CLIMB;
				}
			}
			else
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("seek friend"));

				pSoldier->aiData.bAction = AI_ACTION_SEEK_FRIEND;
				return TRUE;
			}
		}
		else
		{
			// help aborted
		}
	}

	// mark HELPING as impossible for next time through while loop
	DebugAI( AI_MSG_INFO, pSoldier, String("help failed"));
	m_bHelpPts = -99;
	return FALSE;
}

BOOLEAN LegacyDecideRed::TryRedHideAction()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	INT32 sDangerousSpot;
	INT32 sLastSafeSpot;
	INT32 iDummy;
	INT32 sCheckGridNo;

	DebugAI( AI_MSG_INFO, pSoldier, String("[hide]"));

	// disable help if hiding is preferred action
	m_bHelpPts = -99;
	// disable seek if soldier is in safe spot
	if (m_fSafeSpot || InARoom(pSoldier->sGridNo, NULL) && (m_fAnyCover || m_fProneSightCover))
	{
		m_bSeekPts = -99;
	}

	// sevenfm_AI: in real-time, skip expensive cover search unless recently in contact (1/3 chance),
	// and disable Seek so defensive/worried soldiers hold position (or fall through to Watch) instead of seeking
	if (!gfTurnBasedAI && !(pSoldier->CheckInitialAP() && (GuySawEnemy(pSoldier) || GuyHeardEnemy(pSoldier, HEARD_2_TURNS_AGO)) && Random(3) == 0))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("skip cover search in realtime - hold position instead of seeking"));
		m_bSeekPts = -99;
		m_bHidePts = -99;
		return FALSE;
	}

	//////////////////////////////////////////////////////////////////////
	// TAKE BEST NEARBY COVER FROM ALL KNOWN OPPONENTS
	//////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_INFO, pSoldier, String("closest opponent %d", m_sClosestOpponent));

	pSoldier->aiData.usActionData = FindBestNearbyCover(pSoldier, &iDummy);

	DebugAI( AI_MSG_INFO, pSoldier, String("found cover %d", pSoldier->aiData.usActionData));

	sDangerousSpot = NOWHERE;
	sLastSafeSpot = NOWHERE;

	if (!TileIsOutOfBounds(pSoldier->aiData.usActionData) && 
		AbortFinalSpot(pSoldier, pSoldier->aiData.usActionData, AI_ACTION_TAKE_COVER, m_sClosestDisturbance, m_bClosestDisturbanceLevel, sDangerousSpot))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("dangerous spot! abort!"));
		// abort! abort!
		pSoldier->aiData.usActionData = NOWHERE;
	}
	
	// also check path for dangerous places
	if( !TileIsOutOfBounds(pSoldier->aiData.usActionData) )
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("check path for dangerous places"));
		// try to move towards him
		INT32 sDestGridNo = InternalGoAsFarAsPossibleTowards(pSoldier,pSoldier->aiData.usActionData, 0, AI_ACTION_TAKE_COVER, 0);
		DebugAI( AI_MSG_INFO, pSoldier, String("found move spot %d", sDestGridNo));

		//if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		if (!TileIsOutOfBounds(sDestGridNo))
		{
			sCheckGridNo = pSoldier->sGridNo;

			DebugAI( AI_MSG_INFO, pSoldier, String("check path for dangerous places"));
			if (AbortPath(pSoldier, AI_ACTION_TAKE_COVER, m_sClosestDisturbance, m_bClosestDisturbanceLevel, sDangerousSpot, sLastSafeSpot))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("dangerous path! abort!"));
				pSoldier->aiData.usActionData = NOWHERE;
			}
		}	
	}						

	// sevenfm: moved APs to attack check and prone sight cover check to FindBestNearbyCover
	if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
	{
		// alt movement mode
		if (DecideCoverReverse(pSoldier, m_sClosestThreat, m_bClosestThreatLevel))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("move to cover spot using reverse mode"));
			return TRUE;
		}

		DebugAI( AI_MSG_INFO, pSoldier, String("move to cover spot"));
		pSoldier->aiData.bAction = AI_ACTION_TAKE_COVER;
		return TRUE;
	}				

	// mark HIDING as impossible for next time through while loop
	m_bHidePts = -99;					
	
	DebugAI( AI_MSG_INFO, pSoldier, String("hide failed"));
	return FALSE;
}

BOOLEAN LegacyDecideRed::ExecuteRedMainDecision()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[Main Red decisions]") );

	if ( m_ubCanMove && pSoldier->bActionPoints > APBPConstants[MAX_AP_CARRIED] )
	{
		ComputeRedActionScores();

		// while any of the main actions is still possible
		// sevenfm_AI: include Watch in the loop condition so Watch still runs when Seek/Help/Hide are disabled
		while ( (m_bSeekPts > -90) || (m_bHelpPts > -90) || (m_bHidePts > -90) || (m_bWatchPts > -90) )
		{
			// if SEEKING is possible and at least as desirable as helping or hiding
			if ( (m_bSeekPts > -90) && (m_bSeekPts >= m_bHelpPts) && (m_bSeekPts >= m_bHidePts) && (m_bSeekPts >= m_bWatchPts) )
			{
				if ( TryRedSeekAction() )
					return TRUE;
			}

			// if WATCHING is possible and at least as desirable as anything else
			if ( (m_bWatchPts > -90) && (m_bWatchPts >= m_bSeekPts) && (m_bWatchPts >= m_bHelpPts) && (m_bWatchPts >= m_bHidePts) )
			{
				if ( TryRedWatchAction() )
					return TRUE;
			}

			// if HELPING is possible and at least as desirable as seeking or hiding
			if ( (m_bHelpPts > -90) && (m_bHelpPts >= m_bSeekPts) && (m_bHelpPts >= m_bHidePts) && (m_bHelpPts >= m_bWatchPts) )
			{
				if ( TryRedHelpAction() )
					return TRUE;
			}

			// if HIDING is possible and at least as desirable as seeking or helping
			if ( (m_bHidePts > -90) && (m_bHidePts >= m_bSeekPts) && (m_bHidePts >= m_bHelpPts) && (m_bHidePts >= m_bWatchPts) )
			{
				if ( TryRedHideAction() )
					return TRUE;
			}
		}
	}

	return FALSE;
}

INT8 LegacyDecideRed::TryRedFallbackAndStance()
{
	SOLDIERTYPE *pSoldier = m_pSoldier;
	UINT8 ubOpponentDir;
	INT32 iChance;

	DebugAI( AI_MSG_INFO, pSoldier, String("Nothing to do!"));

	////////////////////////////////////////////////////////////////////////////
	// NOTHING USEFUL POSSIBLE!  IF NPC IS CURRENTLY UNDER FIRE, TRY TO RUN AWAY
	////////////////////////////////////////////////////////////////////////////
	
	// if we're currently under fire (presumably, attacker is hidden)
	if (pSoldier->aiData.bUnderFire)
	{
		// sevenfm: disabled
		/*if (pSoldier->ShockLevelPercent() > 50 + 10 * SoldierDifficultyLevel(pSoldier))
		{
			// look for best place to RUN AWAY to (farthest from the closest threat)
			pSoldier->aiData.usActionData = FindSpotMaxDistFromOpponents(pSoldier);

		if (!TileIsOutOfBounds(pSoldier->aiData.usActionData))
		{
			return(AI_ACTION_RUN_AWAY);
		}
		}*/

		////////////////////////////////////////////////////////////////////////////
		// UNDER FIRE, DON'T WANNA/CAN'T RUN AWAY, SO CROUCH
		////////////////////////////////////////////////////////////////////////////

		DebugAI( AI_MSG_TOPIC, pSoldier, String("[soldier is under fire, try to crouch]"));

		// if not in water and not already crouched
		if (!m_bInWater)
		{
			if( gAnimControl[ pSoldier->usAnimState ].ubEndHeight == ANIM_STAND &&
				IsValidStance( pSoldier, ANIM_CROUCH ) )
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("current stance %d", gAnimControl[pSoldier->usAnimState].ubEndHeight));

				if( GetAPsToChangeStance( pSoldier, ANIM_CROUCH ) <= pSoldier->bActionPoints )
				{
					pSoldier->aiData.usActionData = ANIM_CROUCH;
					return(AI_ACTION_CHANGE_STANCE);
				}
			}
		}
	}		

	DebugAI( AI_MSG_TOPIC, pSoldier, String("[look around towards opponent]"));
	////////////////////////////////////////////////////////////////////////////
	// LOOK AROUND TOWARD CLOSEST KNOWN OPPONENT, IF KNOWN
	////////////////////////////////////////////////////////////////////////////

	// sevenfm: turn to closest threat
	if( SoldierAI(pSoldier) &&
		GetAPsToLook( pSoldier ) <= pSoldier->bActionPoints &&
		!TileIsOutOfBounds(m_sClosestThreat) &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_THREAT) &&
		pSoldier->aiData.bLastAction != AI_ACTION_CHANGE_FACING )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("soldier dir %d", pSoldier->ubDirection));

		// determine direction from this soldier to the closest opponent
		ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestThreat);

		// when in a room, turn to closest spot where enemy can be seen
		if (InARoom(pSoldier->sGridNo, NULL) &&
			pSoldier->pathing.bLevel == 0 &&
			!TileIsOutOfBounds(m_sClosestSeenPathSpot))
		{
			ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestSeenPathSpot);
			DebugAI(AI_MSG_INFO, pSoldier, String("use closest seen path spot %d dir %d", m_sClosestSeenPathSpot, ubOpponentDir));
		}

		DebugAI( AI_MSG_INFO, pSoldier, String("closest threat dir %d", ubOpponentDir));

		// if soldier is not already facing in that direction,
		// and the opponent is close enough that he could possibly be seen
		if( pSoldier->ubDirection != ubOpponentDir )
		{
			// set base chance according to orders
			if( pSoldier->aiData.bOrders == STATIONARY || pSoldier->aiData.bOrders == ONGUARD )
				iChance = 50;
			else           // all other orders
				iChance = 25;

			if (pSoldier->aiData.bAttitude == DEFENSIVE)
				iChance += 25;

			if (GuySawEnemy(pSoldier))
			{
				iChance = 100;
			}

			DebugAI(AI_MSG_INFO, pSoldier, String("chance to turn %d", iChance));

			if( (INT16)PreRandom(100) < iChance &&
				pSoldier->InternalIsValidStance( ubOpponentDir, gAnimControl[ pSoldier->usAnimState ].ubEndHeight ) )
			{
				pSoldier->aiData.usActionData = ubOpponentDir;
				pSoldier->aiData.bNextAction = AI_ACTION_NONE;
				pSoldier->aiData.usNextActionData = 0;

				// don't turn to unseen again this turn
				pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_THREAT;

				return(AI_ACTION_CHANGE_FACING);
			}
		}
	}
	
	////////////////////////////////////////////////////////////////////////////
	// LEAVE THE SECTOR
	////////////////////////////////////////////////////////////////////////////

	// NOT IMPLEMENTED

	////////////////////////////////////////////////////////////////////////////
	// PICKUP A NEARBY ITEM THAT'S USEFUL
	////////////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[pick up useful item]"));

	if( m_ubCanMove &&
		//gfTurnBasedAI &&
		SoldierAI(pSoldier) &&
		!( pSoldier->usSoldierFlagMask & SOLDIER_SEARCH_ITEMS ) )
	{
		// limit searching to 1 time per turn
		pSoldier->usSoldierFlagMask |= SOLDIER_SEARCH_ITEMS;

		INT8 bSearchAction = SearchForItems( pSoldier, SEARCH_GENERAL_ITEMS, pSoldier->inv[HANDPOS].usItem );

		// sevenfm: check that location is safe
		if( bSearchAction != AI_ACTION_NONE &&
			!TileIsOutOfBounds(pSoldier->aiData.usActionData) &&
			pSoldier->aiData.usActionData != pSoldier->sGridNo &&
			(	CorpseWarning(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) ||
				EnemyCanAttackSpot(pSoldier, pSoldier->aiData.usActionData, pSoldier->pathing.bLevel) ||
				FindBombNearby(pSoldier, pSoldier->aiData.usActionData, BOMB_DETECTION_RANGE) ||
				InLightAtNight( pSoldier->aiData.usActionData, pSoldier->pathing.bLevel ) && !InLightAtNight(pSoldier->aiData.usActionData, pSoldier->pathing.bLevel)
			) &&
			!InSmoke(pSoldier->aiData.usActionData, pSoldier->pathing.bLevel, FALSE) )
		{
			// abort! abort!
			bSearchAction = AI_ACTION_NONE;
		}

		if (bSearchAction != AI_ACTION_NONE)
		{
			return( bSearchAction );
		}
	}

	////////////////////////////////////////////////////////////////////////////
	// SEEK CLOSEST FRIENDLY MEDIC
	////////////////////////////////////////////////////////////////////////////

	// NOT IMPLEMENTED


	////////////////////////////////////////////////////////////////////////////
	// GIVE FIRST AID TO A NEARBY INJURED/DYING FRIEND
	////////////////////////////////////////////////////////////////////////////
	// - must be BRAVEAID or CUNNINGAID (medic) ?

	// NOT IMPLEMENTED

	////////////////////////////////////////////////////////////////////////////
	// SWITCH TO GREEN: soldier does ordinary regular patrol, seeks friends
	////////////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[switch to green]"));

	// if not in combat or under fire, and we COULD have moved, just chose not to	
	// sevenfm: check not only reachable disturbance, but any known opponent (if we are in a closed room for example)
	if( pSoldier->aiData.bAlertStatus != STATUS_BLACK &&
		!pSoldier->aiData.bUnderFire &&
		!pSoldier->bBlindedCounter &&
		// sevenfm_AI: early-exit query
		!AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE / 2) &&
		m_ubCanMove &&
		(!gfTurnBasedAI || pSoldier->bActionPoints == pSoldier->bInitialActionPoints) &&
		TileIsOutOfBounds(m_sClosestOpponent) &&
		!CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		!HoldGarrisonDefenseInRealtime(pSoldier))
	{
		// addition:  if soldier is bleeding then reduce bleeding and do nothing
		if ( pSoldier->bBleeding > MIN_BLEEDING_THRESHOLD )
		{
			// reduce bleeding by 1 point per AP (in RT, APs will get recalculated so it's okay)
			pSoldier->bBleeding = max( 0, pSoldier->bBleeding - (pSoldier->bActionPoints/2) );
			pSoldier->bPoisonBleeding = max(0, pSoldier->bPoisonBleeding - max( 0, pSoldier->bBleeding - (pSoldier->bActionPoints/2) ) );
			return( AI_ACTION_NONE ); // will end-turn/wait depending on whether we're in TB or realtime
		}

		// Skip RED until new situation/next turn, 30% extra chance to do GREEN actions
		pSoldier->aiData.bBypassToGreen = 30;
		if( !TileIsOutOfBounds(m_sClosestNoise) )
			return(DecideActionYellow(pSoldier));
		else
			return(DecideActionGreen(pSoldier));
	}

	////////////////////////////////////////////////////////////////////////////
	// CROUCH IF NOT CROUCHING ALREADY
	////////////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[crouch if not crouched already]"));

	// if not in water and not already crouched, try to crouch down first
	if( !m_bInWater &&
		gAnimControl[ pSoldier->usAnimState ].ubEndHeight == ANIM_STAND &&
		IsValidStance( pSoldier, ANIM_CROUCH ) &&
		ConsiderCrouch(pSoldier) &&
		GetAPsToChangeStance( pSoldier, ANIM_CROUCH ) <= pSoldier->bActionPoints )
	{		
		pSoldier->aiData.usActionData = ANIM_CROUCH;
		return(AI_ACTION_CHANGE_STANCE);
	}

	////////////////////////////////////////////////////////////////////////////
	// TURN TO CLOSEST COVERT OPPONENT
	////////////////////////////////////////////////////////////////////////////
	DebugAI(AI_MSG_TOPIC, pSoldier, String("[turn to covert]"));

	if (pSoldier->bTeam == ENEMY_TEAM &&
		SoldierAI(pSoldier) &&
		!pSoldier->aiData.bUnderFire &&
		!GuySawEnemy(pSoldier, SEEN_LAST_TURN) &&
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_COVERT) &&
		!m_bInWater &&
		!m_bInGas)
	{
		UINT8 ubPerson = GetClosestFlaggedSoldierID(pSoldier, VISION_RANGE, OUR_TEAM, SOLDIER_COVERT_SOLDIER | SOLDIER_COVERT_CIV, FALSE);

		// lower chance to turn if soldier is prone or recently seen enemy
		if (ubPerson != NOBODY &&
			// sevenfm_AI: early-exit query
			!AIQuery::HasTeamSeeSoldier(pSoldier->bTeam, MercPtrs[ubPerson]) &&
			Chance(25 + 75 * MercPtrs[ubPerson]->SuspicionPercent() / (100 + 50 * CountSeenEnemiesLastTurn(pSoldier, FALSE) + 200 / (ANIM_PRONE + gAnimControl[pSoldier->usAnimState].ubHeight))) &&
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

				// end turn when in turnbased
				if(gfTurnBasedAI)
				{
					pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
					pSoldier->aiData.usNextActionData = 0;
					DebugAI(AI_MSG_INFO, pSoldier, String("end turn after turning"));
				}
				// in realtime, possibly raise weapon
				else if (pSoldier->aiData.bAlertStatus >= STATUS_RED &&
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

				// don't turn to covert again this turn
				pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_COVERT;

				DebugAI(AI_MSG_INFO, pSoldier, String("turn to closest covert opponent"));
				return(AI_ACTION_CHANGE_FACING);
			}
		}
	}

	////////////////////////////////////////////////////////////////////////////
	// IF UNDER FIRE, FACE THE MOST IMPORTANT NOISE WE KNOW AND GO PRONE
	////////////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[if under fire, face most important noise and go prone]"));

	if( !m_bInWater &&
		!TileIsOutOfBounds(m_sClosestNoise) && 
		!(pSoldier->usSoldierFlagMask2 & SOLDIER_AI_TURN_THREAT) &&
		(pSoldier->aiData.bUnderFire || RedSmokeDanger(pSoldier->sGridNo, pSoldier->pathing.bLevel)))
	{
		// if not facing closest opponent - turn
		ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestNoise);

		// when in a room, turn to closest spot where enemy can be seen
		if (InARoom(pSoldier->sGridNo, NULL) &&
			pSoldier->pathing.bLevel == 0 &&
			!TileIsOutOfBounds(m_sClosestSeenPathSpot))
		{
			ubOpponentDir = AIDirection(pSoldier->sGridNo, m_sClosestSeenPathSpot);
			DebugAI(AI_MSG_INFO, pSoldier, String("use closest seen path spot %d dir %d", m_sClosestSeenPathSpot, ubOpponentDir));
		}

		if( pSoldier->ubDirection != ubOpponentDir &&
			pSoldier->InternalIsValidStance( ubOpponentDir, gAnimControl[ pSoldier->usAnimState ].ubEndHeight ) &&
			GetAPsToLook( pSoldier ) <= pSoldier->bActionPoints )
		{
			pSoldier->aiData.usActionData = ubOpponentDir;
			//pSoldier->aiData.bNextAction = AI_ACTION_NONE;

			pSoldier->usSoldierFlagMask2 |= SOLDIER_AI_TURN_THREAT;
			return( AI_ACTION_CHANGE_FACING );
		}

		// go prone
		if( m_fAllowProne &&
			gAnimControl[ pSoldier->usAnimState ].ubEndHeight != ANIM_PRONE &&
			GetAPsToChangeStance( pSoldier, ANIM_PRONE ) <= pSoldier->bActionPoints &&
			IsValidStance( pSoldier, ANIM_PRONE ) )
		{
			// go prone, end turn
			pSoldier->aiData.bNextAction = AI_ACTION_END_TURN;
			pSoldier->aiData.usActionData = ANIM_PRONE;
			return( AI_ACTION_CHANGE_STANCE );
		}
	}

	// possibly raise gun
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[possibly raise gun]"));

	if( !m_bInWater &&
		!pSoldier->bBlindedCounter &&
		PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) != INVALID_ANIMATION &&
		!WeaponReady(pSoldier) &&
		pSoldier->aiData.bLastAction != AI_ACTION_RAISE_GUN &&
		pSoldier->bActionPoints > APBPConstants[MIN_APS_TO_INTERRUPT] &&
		GetAPsToReadyWeapon( pSoldier, PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) ) <= pSoldier->bActionPoints )
	{
		if( AIRoleSniper(pSoldier) ||
			AIGunInHandScoped(pSoldier) ||
			AIRoleMachinegunner(pSoldier) && gAnimControl[ pSoldier->usAnimState ].ubEndHeight <= ANIM_CROUCH ||			
			!AIGunInHandScoped(pSoldier) && Random(100) < 30 )
		{
			//pSoldier->aiData.bNextAction = AI_ACTION_RAISE_GUN;
			return AI_ACTION_RAISE_GUN;
		}
	}

	// sevenfm: possibly use focus to scan area
	if ((gfTurnBasedAI || pSoldier->CheckInitialAP()) &&
		SoldierAI(pSoldier) &&
		!pSoldier->bBlindedCounter &&
		WeaponReady(pSoldier) &&
		AIGunInHandScoped(pSoldier) &&
		pSoldier->bActionPoints >= APBPConstants[AP_SPOTTER] &&
		!pSoldier->IsFocusing() &&
		pSoldier->CanUseSkill(SKILLS_FOCUS, FALSE) &&
		(AIRoleSniper(pSoldier) || Chance(10 * SoldierDifficultyLevel(pSoldier))))
	{
		INT32 sFocusSpot;
		INT8 bFocusLevel;

		if (FindCombatFocusSpot(pSoldier, sFocusSpot, bFocusLevel) || FindRandomFocusSpot(pSoldier, sFocusSpot, bFocusLevel, Chance(75)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("start focusing at location: spot %d level %d", sFocusSpot, bFocusLevel));

			pSoldier->ubAISkillUse = SKILLS_FOCUS;
			pSoldier->aiData.usActionData = sFocusSpot;
			pSoldier->bTargetLevel = bFocusLevel;

			if (!gfTurnBasedAI)
			{
				pSoldier->aiData.bNextAction = AI_ACTION_WAIT;
				pSoldier->aiData.usNextActionData = RealtimeDelay(pSoldier);
			}

			return AI_ACTION_USE_SKILL;
		}
	}

	////////////////////////////////////////////////////////////////////////////
	// If sniper and nothing else to do then raise gun
	////////////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_TOPIC, pSoldier, String("[sniper raise gun]"));

	if (SoldierAI(pSoldier) &&
		!pSoldier->bBlindedCounter &&
		AIRoleSniper(pSoldier) )
	{
		if( PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) != INVALID_ANIMATION &&
			!WeaponReady(pSoldier) &&
			pSoldier->aiData.bLastAction != AI_ACTION_RAISE_GUN &&
			GetAPsToReadyWeapon( pSoldier, PickSoldierReadyAnimation( pSoldier, FALSE, FALSE ) ) <= pSoldier->bActionPoints &&
			(pSoldier->bBreath > OKBREATH * 2 || GetBPCostPer10APsForGunHolding(pSoldier, TRUE) < 30))
		{
			DebugMsg(TOPIC_JA2,DBG_LEVEL_3,String("DecideActionRed: sniper raising gun..."));
			return AI_ACTION_RAISE_GUN;
		}

		// if weapon is raised and still cannot see anybody - go to yellow
		// sevenfm_AI: keep alerted garrison defense snipers from wandering into Yellow/Green in real-time
		if( pSoldier->aiData.bAlertStatus != STATUS_BLACK &&
			WeaponReady(pSoldier) &&
			// sevenfm_AI: early-exit query
			!AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, DAY_VISION_RANGE / 2) &&
			!CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
			!HoldGarrisonDefenseInRealtime(pSoldier))
		{
			return DecideActionYellow(pSoldier);
		}
	}

	////////////////////////////////////////////////////////////////////////////
	// DO NOTHING: Not enough points left to move, so save them for next turn
	////////////////////////////////////////////////////////////////////////////
	DebugAI( AI_MSG_INFO, pSoldier, String("[END: nothing to do]"));

	pSoldier->aiData.usActionData = NOWHERE;
	return(AI_ACTION_NONE);
}

INT8 LegacyDecideRed::Execute()
{
	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("DecideActionRed: soldier orders = %d", m_pSoldier->aiData.bOrders) );
	DebugAI( AI_MSG_START, m_pSoldier, String("[Red]") );
	LogDecideInfo( m_pSoldier );

	if ( !InitCommonState() )
	{
		return AI_ACTION_NONE;
	}

	AssessRedSituation();

	if ( TryRedPreCombatAlertsAndEnv() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedRetreatBreathAndDrugs() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedSniperMortarAndSuppression() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedReloadSkillsMedicAndAlert() )
		return m_pSoldier->aiData.bAction;

	if ( FindRedDisturbanceAndSeenPath() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedContinueFlanking() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedOfficerRushAndBreaching() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedDefensiveSmokeAndRetreat() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedOffensiveGrenadesAndFlashlight() )
		return m_pSoldier->aiData.bAction;

	if ( TryRedPostureAndLook() )
		return m_pSoldier->aiData.bAction;

	if ( ExecuteRedMainDecision() )
		return m_pSoldier->aiData.bAction;

	return TryRedFallbackAndStance();
}

INT8 DecideActionRed( SOLDIERTYPE *pSoldier )
{
	LegacyDecideRed decider( pSoldier );
	return decider.Execute();
}
