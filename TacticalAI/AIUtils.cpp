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
#include "Points.h"
#include "GameSettings.h"
#include "Buildings.h"
#include "Soldier macros.h"
#include "Render Fun.h"
#include "strategicmap.h"
#include "environment.h"
#include "lighting.h"
#include "Soldier Create.h"
#include "SkillCheck.h"		// added by SANDRO
#include "Vehicles.h"		// added by silversurfer

// sevenfm:
#include "Game Clock.h"
#include "Rotting Corpses.h"
#include "wcheck.h"
#include "Drugs And Alcohol.h"
#include "Sound Control.h"
#include "SmokeEffects.h"
#include "strategicmap.h"
#include "interface.h"
#include "Structure Wrap.h"
#include "Keys.h"
#include "Rain.h"
#include "Feature/WindowPathing/WindowPathing.h"
#include "Feature/JumpOverPathing/JumpOverPathing.h"
#include "Feature/WireFencePathing/WireFencePathing.h"

//////////////////////////////////////////////////////////////////////////////
// SANDRO - In this file, all APBPConstants[AP_CROUCH] and APBPConstants[AP_PRONE] were changed to GetAPsCrouch() and GetAPsProne()
//			On the bottom here, there are these functions made
//////////////////////////////////////////////////////////////////////

//
// CJC's DG->JA2 conversion notes
//
// Commented out:
//
// InWaterOrGas - gas stuff
// RoamingRange - point patrol stuff


UINT8 Urgency[NUM_STATUS_STATES][NUM_MORALE_STATES] =
{
	{URGENCY_LOW,  URGENCY_LOW,  URGENCY_LOW,  URGENCY_LOW,  URGENCY_LOW}, // green
	{URGENCY_HIGH, URGENCY_MED,  URGENCY_MED,  URGENCY_LOW,  URGENCY_LOW}, // yellow
	{URGENCY_HIGH, URGENCY_MED,  URGENCY_MED,  URGENCY_MED,  URGENCY_MED}, // red
	{URGENCY_HIGH, URGENCY_HIGH, URGENCY_HIGH, URGENCY_MED,  URGENCY_MED}  // black
};

UINT16 MovementMode[LAST_MOVEMENT_ACTION + 1][NUM_URGENCY_STATES] =
{
	{WALKING,	 WALKING,  WALKING }, // AI_ACTION_NONE

	{WALKING,  WALKING,  WALKING }, // AI_ACTION_RANDOM_PATROL
	{WALKING,  RUNNING,  RUNNING }, // AI_ACTION_SEEK_FRIEND
	{WALKING,  RUNNING,  RUNNING }, // AI_ACTION_SEEK_OPPONENT
	{RUNNING,  RUNNING,  RUNNING }, // AI_ACTION_TAKE_COVER
	{WALKING,  RUNNING,  RUNNING }, // AI_ACTION_GET_CLOSER

	{WALKING,  WALKING,  WALKING }, // AI_ACTION_POINT_PATROL,
	{WALKING,  RUNNING,  RUNNING }, // AI_ACTION_LEAVE_WATER_GAS,
	{WALKING,  SWATTING,  RUNNING }, // AI_ACTION_SEEK_NOISE,
	{RUNNING,  RUNNING,  RUNNING }, // AI_ACTION_ESCORTED_MOVE,
	{WALKING,  RUNNING,  RUNNING }, // AI_ACTION_RUN_AWAY,

	{RUNNING,  RUNNING,  RUNNING }, // AI_ACTION_KNIFE_MOVE
	{WALKING,  WALKING,  WALKING }, // AI_ACTION_APPROACH_MERC
	{RUNNING,  RUNNING,  RUNNING }, // AI_ACTION_TRACK
	{RUNNING,	 RUNNING,  RUNNING },	// AI_ACTION_EAT 
	{WALKING,	 RUNNING,  RUNNING},	// AI_ACTION_PICKUP_ITEM

	{WALKING,	 WALKING,  WALKING},	// AI_ACTION_SCHEDULE_MOVE
	{WALKING,	 WALKING,  WALKING},	// AI_ACTION_WALK
	{WALKING,	 RUNNING,  RUNNING},	// withdraw
	{RUNNING,	 RUNNING,  SWATTING},	// flank left
	{RUNNING,	 RUNNING,  SWATTING},	// flank right
	{RUNNING,	 RUNNING,  RUNNING},	// AI_ACTION_MOVE_TO_CLIMB
};


BOOLEAN ConsiderCrouch(SOLDIERTYPE * pSoldier)
{
	INT32 sOpponentGridNo;
	INT8 bOpponentLevel;
	INT32 sClosestOpponent = ClosestKnownOpponent(pSoldier, &sOpponentGridNo, &bOpponentLevel);

	if (TileIsOutOfBounds(sOpponentGridNo))
		return FALSE;

	if (!AICheckHasGun(pSoldier))
		return FALSE;

	if (pSoldier->aiData.bUnderFire || CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE / 4))
		return TRUE;

	if (pSoldier->RushAttackAdvance() || pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE])
		return FALSE;

	if (!TileIsOutOfBounds(sOpponentGridNo) &&
		PythSpacesAway(pSoldier->sGridNo, sOpponentGridNo) > MAX_VISION_RANGE)
		return FALSE;

	if (SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE) && 
		!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		!CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		!AICheckSpotUnderAttack(pSoldier, pSoldier->sGridNo, FALSE))
		return FALSE;

	return TRUE;
}

BOOLEAN ConsiderProne( SOLDIERTYPE * pSoldier )
{
	INT32 sOpponentGridNo;
	INT8 bOpponentLevel;
	INT32 sClosestOpponent = ClosestKnownOpponent(pSoldier, &sOpponentGridNo, &bOpponentLevel);

	if (RedSmokeDanger(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
		(TileIsOutOfBounds(sOpponentGridNo) || PythSpacesAway(pSoldier->sGridNo, sOpponentGridNo) > DAY_VISION_RANGE / 4))
	{
		return TRUE;
	}

	// if have no weapon - no prone
	if ( !AICheckHasGun(pSoldier) )
	{
		return FALSE;
	}

	// don't go prone when under adrenaline
	if (pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] && !pSoldier->aiData.bUnderFire)
	{
		return FALSE;
	}

	if (pSoldier->ShockLevelPercent() < 5 * RangeChangeDesire(pSoldier) &&
		!pSoldier->aiData.bUnderFire &&
		CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE / 4) == 0 &&
		pSoldier->stats.bLife > 3*pSoldier->stats.bLifeMax/4 && 
		(	RangeChangeDesire(pSoldier) > 4 || 
			pSoldier->LastAttackHit() ||
			pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR ||
			pSoldier->ubSoldierClass == SOLDIER_CLASS_GREEN_MILITIA	)	)
	{
		return( FALSE );
	}

	// We don't want to go prone if there is a nearby enemy
	if (!TileIsOutOfBounds(sOpponentGridNo) && 
		PythSpacesAway(pSoldier->sGridNo, sOpponentGridNo) < TACTICAL_RANGE / 2)
	{
		return( FALSE );
	}

	return( TRUE );
}


UINT16 DetermineMovementMode(SOLDIERTYPE * pSoldier, INT8 bAction, BOOLEAN fReverse)
{
	// always return RUNNING for player mercs
	if( pSoldier->IsSoldierPC() && pSoldier->IsMercBodyType() )
	{
		return RUNNING;
	}

	// zombies always run if they know enemy location
	if (pSoldier->IsZombie() && pSoldier->IsMercBodyType())
	{
		INT32 sClosestThreat =	ClosestKnownOpponent( pSoldier, NULL, NULL );

		if( !TileIsOutOfBounds(sClosestThreat) )
		{
			return RUNNING;
		}
		else
		{
			return WALKING;
		}
	}

	if ( pSoldier->flags.fUIMovementFast )
	{
		return( RUNNING );
	}
	else if ( CREATURE_OR_BLOODCAT( pSoldier ) )
	{
		if (pSoldier->aiData.bAlertStatus == STATUS_GREEN)
		{
			return( WALKING );
		}
		else
		{
			return( RUNNING );
		}
	}
	else if (pSoldier->ubBodyType == COW || pSoldier->ubBodyType == CROW)
	{
		return( WALKING );
	}
	else
	{
		// sevenfm: movement mode when deciding reverse movement
		if (pSoldier->bReverse || fReverse)
		{
			switch (pSoldier->AnimEndHeight())
			{
			case ANIM_STAND:
				return WALKING;
			case ANIM_CROUCH:
				return SWATTING;
			case ANIM_PRONE:
				return CRAWLING;
			default: return WALKING;
			}
		}
		else if ( (pSoldier->aiData.ubAIFlags & AI_CAUTIOUS) )
		{
			// if soldier is already crouched/prone, use SWATTING
			if (pSoldier->IsMercBodyType() &&
				(pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM) &&
				gAnimControl[ pSoldier->usAnimState ].ubEndHeight <= ANIM_CROUCH )
			{
				if (pSoldier->AnimEndHeight() == ANIM_PRONE &&
					CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0)
					return CRAWLING;

				return SWATTING;
			}
			// use WALKING instead of RUNNING
			if( MovementMode[bAction][Urgency[pSoldier->aiData.bAlertStatus][pSoldier->aiData.bAIMorale]] == RUNNING )
			{
				return( WALKING );
			}

			// if not RUNNING, use default movement mode
			return MovementMode[bAction][Urgency[pSoldier->aiData.bAlertStatus][pSoldier->aiData.bAIMorale]];
		}
		else if ( bAction == AI_ACTION_SEEK_NOISE && pSoldier->bTeam == CIV_TEAM && !IS_MERC_BODY_TYPE( pSoldier ) )
		{
			return( WALKING );
		}
		else if ( (pSoldier->ubBodyType == HATKIDCIV || pSoldier->ubBodyType == KIDCIV) && (pSoldier->aiData.bAlertStatus == STATUS_GREEN) && Random( 10 ) == 0 )
		{
			return( KID_SKIPPING );
		}
		else
		{
			// sevenfm: movement mode tweaks
			INT32 sClosestThreat =	ClosestKnownOpponent( pSoldier, NULL, NULL );			

			// use walking mode if no enemy known
			if( pSoldier->aiData.bAlertStatus < STATUS_RED &&
				TileIsOutOfBounds(sClosestThreat) &&
				!pSoldier->aiData.bUnderFire &&
				(bAction == AI_ACTION_SEEK_FRIEND || bAction == AI_ACTION_SEEK_NOISE || bAction == AI_ACTION_TAKE_COVER) )
			{
				return WALKING;
			}

			// use swatting when blinded
			if (pSoldier->IsMercBodyType() &&
				pSoldier->bBlindedCounter > 0)
			{
				if (pSoldier->AnimEndHeight() == ANIM_PRONE &&
					CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0)
					return CRAWLING;
				else
					return SWATTING;
			}

			if (pSoldier->IsMercBodyType() &&
				pSoldier->aiData.bAlertStatus >= STATUS_RED &&
				!InWaterOrGas( pSoldier, pSoldier->sGridNo ) &&
				!(pSoldier->IsBoxer()) &&
				!TileIsOutOfBounds(sClosestThreat) &&
				(pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == MILITIA_TEAM))
			{
				// determine max visible distance
				//INT16 sDistanceVisible = DistanceVisible( pSoldier, DIRECTION_IRRELEVANT, DIRECTION_IRRELEVANT, pSoldier->sGridNo, pSoldier->pathing.bLevel );
				INT16 sDistanceVisible = VISION_RANGE;
				BOOLEAN fSawEnemyRecently = GuySawEnemy(pSoldier);
				BOOLEAN fHeardEnemyRecently = GuyHeardEnemy(pSoldier);
				UINT8 ubFriendsNearby = CountNearbyFriends(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4);
				UINT8 ubFriendsBlack = CountFriendsBlack(pSoldier);
				INT16 sClosestThreatDistance = PythSpacesAway(pSoldier->sGridNo, sClosestThreat);
				UINT8 ubStance = pSoldier->AnimEndHeight();
				INT32 iRCD = RangeChangeDesire(pSoldier);
				INT8 bAIMorale = pSoldier->aiData.bAIMorale;
				INT8 bAttitude = pSoldier->aiData.bAttitude;
				INT8 bOrders = pSoldier->aiData.bOrders;
				BOOLEAN fSuccessfulAttack = AICheckSuccessfulAttack(pSoldier, TRUE);
				BOOLEAN fWeOutnumberPublic = AICheckWeOutnumberPublic(pSoldier, sClosestThreat);
				BOOLEAN fUnderAttack = (pSoldier->ShockLevelPercent() > 25);
				BOOLEAN fUnderHeavyAttack = (pSoldier->ShockLevelPercent() > 50);
				BOOLEAN fUnderFire = pSoldier->aiData.bUnderFire;
				BOOLEAN fSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE);
				BOOLEAN fUnlimitedSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE);
				BOOLEAN fProneSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE);
				BOOLEAN fUnlimitedProneSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE);
				BOOLEAN fCrouchedSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_CROUCH, FALSE);
				BOOLEAN fUnlimitedCrouchedSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_CROUCH, TRUE);
				UINT8	ubFriendsUnderAttack = CountTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE / 4);
				BOOLEAN fSeekEnemy = (pSoldier->aiData.bOrders == SEEKENEMY);
				BOOLEAN fCorpseWarning = CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);
				UINT8 ubCorpsesNearby = CountCorpses(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 2, FALSE);
				BOOLEAN fSectorAttack = SectorAttack(pSoldier->bTeam);
				BOOLEAN fAdrenaline = (pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] > 0);
				BOOLEAN fStationary = (bOrders == STATIONARY);
				BOOLEAN fRoom = InARoom(pSoldier->sGridNo, NULL) && fProneSightCover;
				BOOLEAN fOnRoof = (pSoldier->pathing.bLevel > 0);
				UINT8 ubTeamPercentKilled = TeamPercentKilled(pSoldier->bTeam);

				INT16 sStartAP, sEndAP;
				INT16 sCrawlMoveAP, sSwatMoveAP, sRunMoveAP;
				INT16 sCrawlTiles, sSwatTiles, sRunTiles;
				// check if moving in current stance is more effective than running
				if( ubStance == ANIM_PRONE )
				{
					// crawl
					sStartAP = 0;
					sEndAP = 0;
					sCrawlMoveAP = APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_CRAWL];
					sCrawlTiles = (pSoldier->bActionPoints - sStartAP - sEndAP) / sCrawlMoveAP;

					// swat
					sStartAP = GetAPsProne(pSoldier, TRUE);
					sEndAP = GetAPsProne(pSoldier, TRUE);
					sSwatMoveAP = APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_SWAT];
					sSwatTiles = (pSoldier->bActionPoints - sStartAP - sEndAP) / sSwatMoveAP;

					// run
					sStartAP = GetAPsProne(pSoldier, TRUE) + GetAPsCrouch(pSoldier, TRUE) + APBPConstants[AP_MODIFIER_RUN];
					sEndAP = GetAPsCrouch(pSoldier, TRUE);
					sRunMoveAP = APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_RUN];
					sRunTiles = (pSoldier->bActionPoints - sStartAP - sEndAP) / sRunMoveAP;

					if (sCrawlTiles > 0 && sCrawlTiles >= sSwatTiles && sCrawlTiles >= sRunTiles)
					{
						if (sClosestThreatDistance > TACTICAL_RANGE / 4)// && CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0)
							return CRAWLING;
						else
							return SWATTING;
					}
					if (sSwatTiles > 0 && sSwatTiles >= sCrawlTiles && sSwatTiles >= sRunTiles)
					{
						return SWATTING;
					}
				}
				else if ( ubStance == ANIM_CROUCH )
				{
					// swat
					sStartAP = 0;
					sEndAP = 0;
					sSwatMoveAP = APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_SWAT];
					sSwatTiles = (pSoldier->bActionPoints - sStartAP - sEndAP) / sSwatMoveAP;

					// run
					sStartAP = GetAPsCrouch(pSoldier, TRUE) + APBPConstants[AP_MODIFIER_RUN];
					sEndAP = GetAPsCrouch(pSoldier, TRUE);
					sRunMoveAP = APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_RUN];
					sRunTiles = (pSoldier->bActionPoints - sStartAP - sEndAP) / sRunMoveAP;

					if (sSwatTiles > 0 && sSwatTiles >= sRunTiles)
					{
						return SWATTING;
					}
				}

				// always use running when under adrenaline
				if (fAdrenaline &&
					!fStationary &&
					(bAction == AI_ACTION_SEEK_OPPONENT || 
					bAction == AI_ACTION_GET_CLOSER ||
					bAction == AI_ACTION_SEEK_FRIEND ||
					bAction == AI_ACTION_TAKE_COVER) &&
					pSoldier->bBreath > 25 &&
					ubStance > ANIM_PRONE)
				{
					return RUNNING;
				}

				// rush attack
				if( pSoldier->RushAttackAdvance() &&
					!fStationary &&
					(bAction == AI_ACTION_SEEK_OPPONENT || 
					bAction == AI_ACTION_GET_CLOSER ||
					bAction == AI_ACTION_TAKE_COVER) &&
					pSoldier->bBreath > 25 &&
					!pSoldier->TakenLargeHit() &&
					!fUnderHeavyAttack &&
					(ubStance > ANIM_PRONE || pSoldier->bActionPoints > APBPConstants[AP_MINIMUM]) )
				{
					return RUNNING;
				}

				// use crawling/swatting when on roof on in a room with STATIONARY/ONGUARD orders
				if ((bOrders == STATIONARY || bOrders == ONGUARD || AIRoleSniper(pSoldier) || bAIMorale < MORALE_FEARLESS && fProneSightCover) &&
					sClosestThreatDistance < TACTICAL_RANGE * 2 &&
					(bAction == AI_ACTION_SEEK_OPPONENT ||
					bAction == AI_ACTION_GET_CLOSER ||
					bAction == AI_ACTION_SEEK_FRIEND ||
					bAction == AI_ACTION_TAKE_COVER ||
					bAction == AI_ACTION_PICKUP_ITEM) &&
					(fUnderFire || fSawEnemyRecently || fHeardEnemyRecently || ubFriendsUnderAttack > 0 || fCorpseWarning) &&
					(fOnRoof || fRoom))
				{
					if (ubStance == ANIM_PRONE &&
						fProneSightCover &&
						sClosestThreatDistance > TACTICAL_RANGE / 8 &&
						(fOnRoof || CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0))
						return CRAWLING;
					else
						return SWATTING;
				}

				// use running when in light at night (moving slowly in light at night is dangerous)
				if (NightLight() &&
					InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
					!fStationary &&
					!fRoom &&
					!fOnRoof &&
					(bAction == AI_ACTION_SEEK_OPPONENT ||
					bAction == AI_ACTION_GET_CLOSER ||
					bAction == AI_ACTION_SEEK_FRIEND ||
					bAction == AI_ACTION_TAKE_COVER))
				{
					return RUNNING;
				}

				// use swatting\crawling when approaching enemy
				if ((NightLight() || 
					RainIntensity() > 0 || 
					ubCorpsesNearby > ubFriendsNearby ||
					ubTeamPercentKilled > 25 ||
					!TeamSawEnemy(pSoldier->bTeam, SEEN_3_TURNS_AGO) ||
					TerrainDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, 5, TRUE) >= 20) &&
					!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
					!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) && 
					!pSoldier->aiData.bUnderFire &&
					!AICheckUnderground() &&
					!InARoom(pSoldier->sGridNo, NULL) &&
					!pSoldier->RushAttackAdvance() &&
					!fAdrenaline &&
					(!fSectorAttack || !fWeOutnumberPublic) &&
					sClosestThreatDistance <= (INT16)(TACTICAL_RANGE * 2) &&
					fProneSightCover &&
					!fUnlimitedSightCover &&
					//!fSightCover &&
					pSoldier->aiData.bAlertStatus >= STATUS_RED &&
					!GuySawEnemy(pSoldier, SEEN_THIS_TURN) &&
					ubFriendsBlack == 0 &&
					!fSuccessfulAttack &&
					(ubCorpsesNearby > 0 || ubTeamPercentKilled > 25 || bAIMorale < MORALE_FEARLESS || !TeamSawEnemy(pSoldier->bTeam, SEEN_3_TURNS_AGO)) &&
					(bAction == AI_ACTION_SEEK_OPPONENT ||
					bAction == AI_ACTION_GET_CLOSER ||
					bAction == AI_ACTION_TAKE_COVER))
				{
					if (fProneSightCover &&
						(bAIMorale < MORALE_FEARLESS || ubTeamPercentKilled > 50) &&
						sClosestThreatDistance > TACTICAL_RANGE / 4 &&
						(ubStance <= ANIM_CROUCH || !gfTurnBasedAI) &&
						(ubStance == ANIM_PRONE || IsValidStance(pSoldier, ANIM_PRONE)) &&
						(bAction == AI_ACTION_GET_CLOSER ||	bAction == AI_ACTION_TAKE_COVER) &&	// no crawling for SEEK_OPPONENT
						(bAction == AI_ACTION_TAKE_COVER || CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel)) == 0)
					{
						return CRAWLING;
					}
					return SWATTING;
				}

				// use swatting/crawling for covert approach
				// (more chance for AI to sneak unseen and get interrupt)
				if( !InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
					pSoldier->aiData.bAlertStatus == STATUS_RED &&
					!fSawEnemyRecently &&
					!pSoldier->aiData.bUnderFire &&					
					fProneSightCover &&
					!fUnlimitedSightCover &&
					!fAdrenaline &&
					!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
					!pSoldier->RushAttackAdvance() &&
					ubFriendsNearby < 3 &&
					ubFriendsUnderAttack == 0 &&
					(!fSectorAttack || !fWeOutnumberPublic) &&
					sClosestThreatDistance <= (INT16)(TACTICAL_RANGE * 2) &&
					ubFriendsBlack == 0 &&
					!fSuccessfulAttack &&
					bAIMorale < MORALE_FEARLESS &&
					pSoldier->ubSoldierClass != SOLDIER_CLASS_ADMINISTRATOR &&
					pSoldier->ubSoldierClass != SOLDIER_CLASS_GREEN_MILITIA &&
					(pSoldier->pathing.bLevel > 0 || 
					NightLight() || 
					pSoldier->bStealthMode || 
					ubTeamPercentKilled > 25 ||
					RainIntensity() > 0 ||
					pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_APPROACH ||
					TerrainDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, 5, TRUE) >= 20 ||
					pSoldier->HighWoodCamo() && TerrainJungleDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
					pSoldier->HighDesertCamo() && TerrainDesertDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
					pSoldier->HighUrbanCamo() && TerrainUrbanDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
					pSoldier->HighSnowCamo() && TerrainSnowDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
					pSoldier->HighWornStealth() && TerrainDarknessDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30) &&
					(bAction == AI_ACTION_SEEK_OPPONENT || bAction == AI_ACTION_TAKE_COVER) )
				{
					if (fProneSightCover &&	
						sClosestThreatDistance > TACTICAL_RANGE / 4 &&						
						(!InARoom( pSoldier->sGridNo, NULL ) || pSoldier->pathing.bLevel > 0) &&
						(ubStance == ANIM_PRONE || !gfTurnBasedAI) &&
						(ubStance == ANIM_PRONE || IsValidStance(pSoldier, ANIM_PRONE)) &&
						(bAction == AI_ACTION_GET_CLOSER || bAction == AI_ACTION_TAKE_COVER) &&	// no crawling for SEEK_OPPONENT
						(bAction == AI_ACTION_TAKE_COVER || CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0))
						//LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, sClosestThreat, pSoldier->pathing.bLevel, NO_DISTANCE_LIMIT))
					{
						return CRAWLING;
					}

					return SWATTING;
				}

				// use SWATTING/CRAWLING when under fire
				// (use suppression fire to slow down enemy)
				if( pSoldier->aiData.bAlertStatus >= STATUS_RED &&
					fUnderAttack && 
					sClosestThreatDistance > TACTICAL_RANGE / 8 &&
					sClosestThreatDistance < 2 * sDistanceVisible &&
					ubStance <= ANIM_CROUCH &&
					(!fAdrenaline || fUnderHeavyAttack)  &&
					!pSoldier->LastAttackHit() &&
					( bAction == AI_ACTION_SEEK_OPPONENT || 
					bAction == AI_ACTION_GET_CLOSER ||
					bAction == AI_ACTION_SEEK_FRIEND ||
					bAction == AI_ACTION_TAKE_COVER ) )
				{
					if( fUnderHeavyAttack &&
						ubStance == ANIM_PRONE &&
						!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
						(bAction == AI_ACTION_TAKE_COVER || CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0) &&
						(!InARoom( pSoldier->sGridNo, NULL ) || pSoldier->pathing.bLevel > 0) &&
						(bAction == AI_ACTION_GET_CLOSER || bAction == AI_ACTION_TAKE_COVER) &&	// no crawling for SEEK_OPPONENT
						sClosestThreatDistance > TACTICAL_RANGE / 2 )
					{
						return CRAWLING;
					}

					return SWATTING;
				}

				// use SWATTING when in a room and seen enemy recently or under fire
				// (better cover for AI hiding behind windows)
				if ((fRoom || fOnRoof) &&
					(fStationary || AIRoleSniper(pSoldier)) &&
					sClosestThreatDistance > TACTICAL_RANGE / 8 &&
					(bAction == AI_ACTION_TAKE_COVER || bAction == AI_ACTION_GET_CLOSER))
				{
					if ((fUnderFire || fSawEnemyRecently || !fSightCover || ubFriendsUnderAttack > 0 || fCorpseWarning) &&
						ubStance <= ANIM_CROUCH &&
						!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
						(ubStance == ANIM_PRONE || IsValidStance(pSoldier, ANIM_PRONE)) &&
						fProneSightCover &&
						(bAction == AI_ACTION_TAKE_COVER || CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0) &&
						sClosestThreatDistance > TACTICAL_RANGE / 4)
					{
						return CRAWLING;
					}

					return SWATTING;
				}

				// use SWATTING when in a room and seen enemy recently or under fire
				// (better cover for AI hiding behind windows)
				if ((fRoom || fOnRoof) &&
					pSoldier->aiData.bAlertStatus >= STATUS_RED &&
					(fProneSightCover || sClosestThreatDistance > TACTICAL_RANGE / 2) &&
					(bAIMorale < MORALE_FEARLESS && fSawEnemyRecently || pSoldier->aiData.bShock > 0 || ubFriendsUnderAttack > 0 || fCorpseWarning) &&
					sClosestThreatDistance > TACTICAL_RANGE / 8 &&
					(bAction == AI_ACTION_TAKE_COVER || bAction == AI_ACTION_GET_CLOSER || bAction == AI_ACTION_SEEK_OPPONENT && !fSuccessfulAttack || bAction == AI_ACTION_SEEK_FRIEND))
				{
					if ((fUnderFire || fSawEnemyRecently || !fSightCover) &&
						!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
						bAIMorale < MORALE_FEARLESS &&
						(ubStance == ANIM_PRONE || ubStance == ANIM_CROUCH && (pSoldier->aiData.bUnderFire || ubFriendsUnderAttack > 0)) &&
						(ubStance == ANIM_PRONE || IsValidStance(pSoldier, ANIM_PRONE)) &&
						(bAction == AI_ACTION_TAKE_COVER || CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0) &&
						(bAction == AI_ACTION_GET_CLOSER || bAction == AI_ACTION_TAKE_COVER) &&	// no crawling for SEEK_OPPONENT or SEEK_FRIEND
						sClosestThreatDistance > TACTICAL_RANGE / 4)
					{
						return CRAWLING;
					}

					return SWATTING;
				}

				// use running for taking cover when not under attack
				if (!fUnderFire &&
					bAction == AI_ACTION_TAKE_COVER &&
					pSoldier->bInitialActionPoints > APBPConstants[AP_MINIMUM] &&
					(!fRoom || sClosestThreatDistance > TACTICAL_RANGE * 2) &&
					bAIMorale > MORALE_NORMAL &&
					pSoldier->bBreath > 25 &&
					pSoldier->pathing.bLevel == 0 &&
					!fStationary &&
					(ubStance > ANIM_PRONE || pSoldier->bActionPoints > APBPConstants[AP_MINIMUM]))
				{
					return RUNNING;
				}

				// decide movement mode when getting closer
				if (bAction == AI_ACTION_GET_CLOSER)
				{
					if (ubStance == ANIM_STAND)
					{
						if (WeaponReady(pSoldier) && !pSoldier->aiData.bUnderFire && pSoldier->aiData.bAlertStatus >= STATUS_RED)
							return WALKING;
						else
							return RUNNING;
					}
					else if (ubStance == ANIM_CROUCH)
					{
						if (fUnderAttack && sClosestThreatDistance > TACTICAL_RANGE / 8)
							return SWATTING;
						else
							return RUNNING;
					}
					else if (ubStance == ANIM_PRONE)
					{
						if (fUnderAttack && sClosestThreatDistance > TACTICAL_RANGE / 4 &&
							CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0 &&
							!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel))
							return CRAWLING;
						else if (pSoldier->aiData.bUnderFire && !pSoldier->LastAttackHit() && sClosestThreatDistance > TACTICAL_RANGE / 8)
							return SWATTING;
						else
							return RUNNING;
					}
				}

				// use walking/swatting when flanking in realtime
				// (better cover at night, save BP in realtime at daytime)
				if(pSoldier->IsFlanking() && !gfTurnBasedAI)
				{
					if( !gfTurnBasedAI &&
						sClosestThreatDistance < TACTICAL_RANGE * 3 / 2 &&
						!InARoom( pSoldier->sGridNo, NULL ) &&
						!Water(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
						ubFriendsNearby < 3 &&
						bAIMorale < MORALE_FEARLESS &&
						(ubStance == ANIM_PRONE || IsValidStance(pSoldier, ANIM_PRONE)) &&
						CountNearbyFences(pSoldier->sGridNo, pSoldier->pathing.bLevel) == 0 &&
						!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
						(bAction == AI_ACTION_FLANK_LEFT || bAction == AI_ACTION_FLANK_RIGHT || bAction == AI_ACTION_GET_CLOSER) &&	// no crawling for SEEK_OPPONENT
						(TerrainDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, 2, TRUE) >= 20 || 
						NightLight() ||
						pSoldier->HighWoodCamo() && TerrainJungleDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
						pSoldier->HighDesertCamo() && TerrainDesertDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
						pSoldier->HighUrbanCamo() && TerrainUrbanDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
						pSoldier->HighSnowCamo() && TerrainSnowDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30 ||
						pSoldier->HighWornStealth() && TerrainDarknessDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, TACTICAL_RANGE / 4) > 30))
					{
						return CRAWLING;
					}
					if( !gfTurnBasedAI &&
						(NightLight() || TerrainDensity(pSoldier->sGridNo, pSoldier->pathing.bLevel, 2, TRUE) >= 20) && 
						!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
						sClosestThreatDistance < TACTICAL_RANGE * 3 / 2)
					{
						return SWATTING;
					}
					if(pSoldier->bBreath < pSoldier->bBreathMax/2)
					{
						return WALKING;
					}					
				}
			}

			return( MovementMode[bAction][Urgency[pSoldier->aiData.bAlertStatus][pSoldier->aiData.bAIMorale]] );
		}
	}
}

BOOLEAN CheckPathForObstacles(SOLDIERTYPE *pSoldier)
{
	INT16 sLoop;
	INT32 sCheckGridNo = pSoldier->sGridNo;
	UINT8 ubDirection;
	UINT8 ubCost;

	for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
	{
		INT32 sPrevGridNo = sCheckGridNo;
		ubDirection = (UINT8)pSoldier->pathing.usPathingData[sLoop];
		sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc(ubDirection));

		ubCost = gubWorldMovementCosts[sCheckGridNo][ubDirection][pSoldier->pathing.bLevel];

		if (ubCost == TRAVELCOST_FENCE ||
			ubCost >= TRAVELCOST_SHORE && ubCost <= TRAVELCOST_DEEPWATER ||
			ubCost == TRAVELCOST_DOOR ||
			ubCost >= TRAVELCOST_DOOR_CLOSED_HERE && ubCost <= TRAVELCOST_DOOR_OPEN_NW_W ||
			// sevenfm_AI: recognize AI window-jump, 2-tile jump-over, and wire-fence cut steps as path obstacles
			(ubCost == TRAVELCOST_WALL &&
			WindowPathing::IsSoldierWindowStep(pSoldier, sCheckGridNo, (INT8)ubDirection, pSoldier->pathing.bLevel, pSoldier->usMovementMode, NULL)) ||
			(ubCost != TRAVELCOST_WALL &&
			(sLoop + 1) < pSoldier->pathing.usPathDataSize &&
			pSoldier->pathing.usPathingData[sLoop + 1] == pSoldier->pathing.usPathingData[sLoop] &&
			JumpOverPathing::IsSoldierJumpOverStep(pSoldier, sPrevGridNo, sCheckGridNo, (INT8)ubDirection, pSoldier->pathing.bLevel, pSoldier->usMovementMode, TRUE)) ||
			(ubCost == TRAVELCOST_OBSTACLE &&
			WireFencePathing::IsSoldierCutFenceStep(pSoldier, sCheckGridNo, (INT8)ubDirection, pSoldier->pathing.bLevel, pSoldier->usMovementMode, NULL)))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN CheckPathForGas(SOLDIERTYPE *pSoldier)
{
	INT16 sLoop;
	INT32 sCheckGridNo = pSoldier->sGridNo;
	UINT8 ubDirection;

	for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
	{
		ubDirection = (UINT8)pSoldier->pathing.usPathingData[sLoop];
		sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc(ubDirection));

		if (!TileIsOutOfBounds(sCheckGridNo) && InGasSpot(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel, FALSE))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN CheckNextPathForObstacles(SOLDIERTYPE *pSoldier)
{
	INT32 sCheckGridNo = pSoldier->sGridNo;
	UINT8 ubDirection;
	UINT8 ubCost;

	ubDirection = (UINT8)pSoldier->pathing.usPathingData[pSoldier->pathing.usPathIndex];
	sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc(ubDirection));

	ubCost = gubWorldMovementCosts[sCheckGridNo][ubDirection][pSoldier->pathing.bLevel];

	if (ubCost == TRAVELCOST_FENCE ||
		ubCost >= TRAVELCOST_SHORE && ubCost <= TRAVELCOST_DEEPWATER ||
		ubCost == TRAVELCOST_DOOR ||
		ubCost >= TRAVELCOST_DOOR_CLOSED_HERE && ubCost <= TRAVELCOST_DOOR_OPEN_NW_W ||
		// sevenfm_AI: recognize next-step AI window jump, 2-tile jump-over, and wire-fence cut as path obstacles
		(ubCost == TRAVELCOST_WALL &&
		WindowPathing::IsSoldierWindowStep(pSoldier, sCheckGridNo, (INT8)ubDirection, pSoldier->pathing.bLevel, pSoldier->usMovementMode, NULL)) ||
		(ubCost != TRAVELCOST_WALL &&
		(pSoldier->pathing.usPathIndex + 1) < pSoldier->pathing.usPathDataSize &&
		pSoldier->pathing.usPathingData[pSoldier->pathing.usPathIndex + 1] == pSoldier->pathing.usPathingData[pSoldier->pathing.usPathIndex] &&
		JumpOverPathing::IsSoldierJumpOverStep(pSoldier, pSoldier->sGridNo, sCheckGridNo, (INT8)ubDirection, pSoldier->pathing.bLevel, pSoldier->usMovementMode, TRUE)) ||
		(ubCost == TRAVELCOST_OBSTACLE &&
		WireFencePathing::IsSoldierCutFenceStep(pSoldier, sCheckGridNo, (INT8)ubDirection, pSoldier->pathing.bLevel, pSoldier->usMovementMode, NULL)))
	{
		return TRUE;
	}

	return FALSE;
}

void NewDest(SOLDIERTYPE *pSoldier, INT32 usGridNo)
{	
	// sevenfm: always use DetermineMovementMode
	pSoldier->usMovementMode = DetermineMovementMode(pSoldier, pSoldier->aiData.bAction);
	// check for non merc bodytypes
	if ((pSoldier->usMovementMode == SWATTING || pSoldier->usMovementMode == SWATTING_WK) && !IS_MERC_BODY_TYPE(pSoldier))
	{
		pSoldier->usMovementMode = WALKING;
	}
	DebugAI(AI_MSG_INFO, pSoldier, String("NewDest: movement mode %d action %d", pSoldier->usMovementMode, pSoldier->aiData.bAction));

	// sevenfm: check AI crawling
	if (!pSoldier->IsSoldierPC() && 
		pSoldier->usMovementMode == CRAWLING &&
		CheckPathForObstacles(pSoldier))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("NewDest: found obstacle, switch movement mode to SWATTING"));
		pSoldier->usMovementMode = SWATTING;
	}

	// sevenfm: check path for gas spots
	if (SoldierAI(pSoldier) &&
		!pSoldier->WearsGasMask() && 
		pSoldier->HasGasMask() &&
		CheckPathForGas(pSoldier))
	{
		WearGasMaskIfAvailable(pSoldier);
	}

	//pSoldier->EVENT_GetNewSoldierPath( pSoldier->pathing.sDestination, pSoldier->usMovementMode );
	// ATE: Using this more versatile version
	// Last parameter says whether to re-start the soldier's animation
	// This should be done if buddy was paused for fNoApstofinishMove...
	pSoldier->EVENT_InternalGetNewSoldierPath(usGridNo, pSoldier->usMovementMode, FALSE, pSoldier->flags.fNoAPToFinishMove);
}


BOOLEAN IsActionAffordable(SOLDIERTYPE *pSoldier, INT8 bAction)
{
	INT16	bMinPointsNeeded = 0;
	// sevenfm: r7972 fix
	INT8 bAPForStandUp = 0;
	INT8 bAPToLookAtWall = 0;

	//NumMessage("AffordableAction - Guy#",pSoldier->ubID);

	if( bAction == AI_ACTION_NONE )
	{
		bAction = pSoldier->aiData.bAction;
	}

	switch (bAction)
	{
	case AI_ACTION_NONE:                  // maintain current position & facing		
		// no cost for doing nothing!
		bMinPointsNeeded = 0;
		break;
	case AI_ACTION_CHANGE_FACING:         // turn to face another direction
		bMinPointsNeeded = (INT8) GetAPsToLook( pSoldier );
		break;
	case AI_ACTION_RANDOM_PATROL:         // move towards a particular location
	case AI_ACTION_SEEK_FRIEND:           // move towards friend in trouble
	case AI_ACTION_SEEK_OPPONENT:         // move towards a reported opponent
	case AI_ACTION_TAKE_COVER:            // run for nearest cover from threat
	case AI_ACTION_GET_CLOSER:            // move closer to a strategic location
	case AI_ACTION_POINT_PATROL:          // move towards next patrol point
	case AI_ACTION_LEAVE_WATER_GAS:       // seek nearest spot of ungassed land
	case AI_ACTION_SEEK_NOISE:            // seek most important noise heard
	case AI_ACTION_ESCORTED_MOVE:         // go where told to by escortPlayer
	case AI_ACTION_RUN_AWAY:              // run away from nearby opponent(s)
	case AI_ACTION_APPROACH_MERC:
	case AI_ACTION_TRACK:
	case AI_ACTION_EAT:
	case AI_ACTION_SCHEDULE_MOVE:
	case AI_ACTION_WALK:
	case AI_ACTION_MOVE_TO_CLIMB:
		// for movement, must have enough APs to move at least 1 tile's worth
		bMinPointsNeeded = MinPtsToMove(pSoldier);
		break;
	case AI_ACTION_PICKUP_ITEM:           // grab things lying on the ground
		bMinPointsNeeded = max( MinPtsToMove( pSoldier ), GetBasicAPsToPickupItem( pSoldier ) ); // SANDRO
		break;
	case AI_ACTION_OPEN_OR_CLOSE_DOOR:
	case AI_ACTION_UNLOCK_DOOR:
	case AI_ACTION_LOCK_DOOR:
		bMinPointsNeeded = MinPtsToMove(pSoldier);
		break;
	case AI_ACTION_DROP_ITEM:
		bMinPointsNeeded = GetBasicAPsToPickupItem( pSoldier ); // SANDRO
		break;
	case AI_ACTION_FIRE_GUN:              // shoot at nearby opponent
	case AI_ACTION_TOSS_PROJECTILE:       // throw grenade at/near opponent(s)
	case AI_ACTION_KNIFE_MOVE:            // preparing to stab adjacent opponent
	case AI_ACTION_THROW_KNIFE:
		// only FIRE_GUN currently actually pays extra turning costs!
		bMinPointsNeeded = MinAPsToAttack(pSoldier,pSoldier->aiData.usActionData,ADDTURNCOST,pSoldier->aiData.bAimTime);
#ifdef BETAVERSION
		if (ptsNeeded > pSoldier->bActionPoints)
		{
			/*
			sprintf(tempstr,"AI ERROR: %s has insufficient points for attack action %d at grid %d",
			pSoldier->name,pSoldier->aiData.bAction,pSoldier->aiData.usActionData);
			PopMessage(tempstr);
			*/
		}
#endif
		break;
	case AI_ACTION_PULL_TRIGGER:          // activate an adjacent panic trigger
		bMinPointsNeeded = APBPConstants[AP_PULL_TRIGGER];
		break;
	case AI_ACTION_USE_DETONATOR:         // grab detonator and set off bomb(s)
		bMinPointsNeeded = APBPConstants[AP_USE_REMOTE];
		break;
	case AI_ACTION_YELLOW_ALERT:		// tell friends opponent(s) heard
	case AI_ACTION_RED_ALERT:			// tell friends opponent(s) seen
	case AI_ACTION_CREATURE_CALL:		// for now
		bMinPointsNeeded = APBPConstants[AP_RADIO];
		break;
	case AI_ACTION_CHANGE_STANCE:                // crouch
		bMinPointsNeeded = GetAPsCrouch(pSoldier, TRUE);
		break;
	case AI_ACTION_GIVE_AID:              // help injured/dying friend
		bMinPointsNeeded = 0;
		break;
	case AI_ACTION_CLIMB_ROOF:
		// sevenfm: r7972 fix
		bAPForStandUp = 0;
		bAPToLookAtWall = (FindDirectionForClimbing( pSoldier, pSoldier->sGridNo ) == pSoldier->ubDirection) ? 0 : GetAPsToLook( pSoldier );
		// SANDRO - improved this a bit
		if (pSoldier->pathing.bLevel == 0)
		{
			if( PTR_CROUCHED ) bAPForStandUp = (INT8)(GetAPsCrouch(pSoldier, TRUE));
			else if( PTR_PRONE ) bAPForStandUp = GetAPsCrouch(pSoldier, TRUE) + GetAPsProne(pSoldier, TRUE);
			bMinPointsNeeded = GetAPsToClimbRoof( pSoldier, FALSE ) + bAPForStandUp + bAPToLookAtWall;
		}
		else
		{
			if( !PTR_CROUCHED ) bAPForStandUp = (INT8)(GetAPsCrouch(pSoldier, TRUE));
			bMinPointsNeeded = GetAPsToClimbRoof( pSoldier, TRUE ) + bAPForStandUp + bAPToLookAtWall;
		}			
		break;
	case AI_ACTION_COWER:
	case AI_ACTION_STOP_COWERING:
	case AI_ACTION_LOWER_GUN:
	case AI_ACTION_END_COWER_AND_MOVE:
	case AI_ACTION_TRAVERSE_DOWN:
	case AI_ACTION_OFFER_SURRENDER:
		bMinPointsNeeded = 0;
		break;
	case AI_ACTION_STEAL_MOVE: // added by SANDRO
		//bMinPointsNeeded = GetAPsToStealItem( pSoldier, NULL, pSoldier->aiData.usActionData );;
		break;
	case AI_ACTION_JUMP_WINDOW:
		if (pSoldier->inv[BPACKPOCKPOS].exists())
			bMinPointsNeeded = GetAPsToJumpThroughWindows(pSoldier, TRUE);
		else
			bMinPointsNeeded = GetAPsToJumpThroughWindows(pSoldier, FALSE);
			//bMinPointsNeeded = GetAPsToJumpFence( pSoldier, FALSE );
		break;
	case AI_ACTION_FREE_PRISONER:
		bMinPointsNeeded = APBPConstants[AP_HANDCUFF];
		break;
	case AI_ACTION_USE_SKILL:
		// sevenfm_AI: check actual configured AP cost for AI radio skills (ported from 1dot13)
		if (pSoldier->ubAISkillUse >= SKILLS_RADIO_FIRST && pSoldier->ubAISkillUse <= SKILLS_RADIO_LAST)
			bMinPointsNeeded = GetAPsToUseRadioSet(pSoldier->ubAISkillUse);
		else
			bMinPointsNeeded = GetAPsToUseSkill();
		break;
	case AI_ACTION_DOCTOR:
	case AI_ACTION_DOCTOR_SELF:
		bMinPointsNeeded = APBPConstants[AP_START_FIRST_AID];
		break;
	case AI_ACTION_SELFDETONATE:
		bMinPointsNeeded = GetAPsToSelfDetonate();
		break;
	case AI_ACTION_SWITCH_FLASHLIGHT:
		bMinPointsNeeded = GetAPsToUseFlashlight();
		break;
	case AI_ACTION_FAKE_ALERT:
		bMinPointsNeeded = APBPConstants[AP_RADIO];
		break;
	case AI_ACTION_STOP_MEDIC:
		bMinPointsNeeded = 0;
		break;
	case AI_ACTION_DRINK_CANTEEN:
		bMinPointsNeeded = APBPConstants[AP_DRINK];
		break;
	case AI_ACTION_USE_DRUG:
		bMinPointsNeeded = APBPConstants[AP_DRINK];
		break;
	case AI_ACTION_CANCEL_DRAG:
		bMinPointsNeeded = 0;
		break;
	case AI_ACTION_HANDLE_ITEM:
		bMinPointsNeeded = 0;
		break;
	case AI_ACTION_PLANT_BOMB:
		bMinPointsNeeded = APBPConstants[AP_INVENTORY_ARM] + APBPConstants[AP_DROP_BOMB];
		break;
	case AI_ACTION_STOP_FOCUS:
		bMinPointsNeeded = 0;
		break;
	default:
#ifdef BETAVERSION
		//NumMessage("AffordableAction - Illegal action type = ",pSoldier->aiData.bAction);
#endif
		break;
	}

	// check whether or not we can afford to do this action
	if (bMinPointsNeeded > pSoldier->bActionPoints)
	{
		return(FALSE);
	}
	else
	{
		return(TRUE);
	}
}

INT16 RandomFriendWithin(SOLDIERTYPE *pSoldier)
{
	UINT32				uiLoop;
	UINT16				usMaxDist;
	UINT8					ubFriendCount, ubFriendIDs[MAXMERCS], ubFriendID;
	UINT8				ubDirection;
	UINT8					ubDirsLeft;
	BOOLEAN				fDirChecked[8];
	BOOLEAN				fRangeRestricted = FALSE, fFound = FALSE;
	INT32				usDest, usOrigin;
	SOLDIERTYPE *	pFriend;

	// obtain maximum roaming distance from soldier's origin
	usMaxDist = RoamingRange(pSoldier,&usOrigin);

	// sevenfm: limit max search range to day vision range
	usMaxDist = min( usMaxDist, TACTICAL_RANGE );

	// if range is restricted, make sure origin is a legal gridno!
	if ((usOrigin < 0) || (usOrigin >= GRIDSIZE))
	{
#ifdef BETAVERSION
		NameMessage(pSoldier,"has illegal origin, but his roaming range is restricted!",1000);
#endif
		return(FALSE);
	}

	ubFriendCount = 0;

	// build a list of the guynums of all active, eligible friendly mercs

	// go through each soldier, looking for "friends" (soldiers on same side)
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pFriend = MercSlots[ uiLoop ];

		// if this merc is inactive, not in sector, or dead
		if (!pFriend)
		{
			continue;
		}

		// skip ourselves
		if (pFriend->ubID == pSoldier->ubID)
		{
			continue;
		}

		// if this man not neutral, but is on my side, OR if he is neutral, but
		// so am I, then he's a "friend" for the purposes of random visitations
		if ((!pFriend->aiData.bNeutral && (pSoldier->bSide == pFriend->bSide)) ||
			(pFriend->aiData.bNeutral && pSoldier->aiData.bNeutral))
		{
			// if we're not already neighbors
			if (SpacesAway(pSoldier->sGridNo,pFriend->sGridNo) > 1)
			{
				// remember his guynum, increment friend counter
				ubFriendIDs[ubFriendCount++] = pFriend->ubID;
			}
		}
	}

	while (ubFriendCount && !fFound)
	{
		// randomly select one of the remaining friends in the list
		ubFriendID = ubFriendIDs[PreRandom(ubFriendCount)];

		// if our movement range is NOT restricted, or this friend's within range
		// use distance - 1, because there must be at least 1 tile 1 space closer
		if ( SpacesAway(usOrigin,Menptr[ubFriendID].sGridNo) - 1 <= usMaxDist)
		{
			// should be close enough, try to find a legal->pathing.sDestination within 1 tile

			// clear dirChecked flag for all 8 directions
			for (ubDirection = 0; ubDirection < 8; ubDirection++)
			{
				fDirChecked[ubDirection] = FALSE;
			}

			ubDirsLeft = 8;

			// examine all 8 spots around 'ubFriendID'
			// keep looking while directions remain and a satisfactory one not found
			while ((ubDirsLeft--) && !fFound)
			{
				// randomly select a direction which hasn't been 'checked' yet
				do
				{
					ubDirection = (UINT8) Random(8);
				}
				while (fDirChecked[ubDirection]);

				fDirChecked[ubDirection] = TRUE;

				// determine the gridno 1 tile away from current friend in this direction
				usDest = NewGridNo(Menptr[ubFriendID].sGridNo,DirectionInc(ubDirection));

				// if that's out of bounds, ignore it & check next direction
				if (usDest == Menptr[ubFriendID].sGridNo)
				{
					continue;
				}

				if(SpacesAway(usOrigin, usDest) > usMaxDist)
				{
					continue;
				}

				if (SpotDangerLevel(pSoldier, usDest, pSoldier->pathing.bLevel) > 0)
				{
					continue;
				}

				if (LegalNPCDestination(pSoldier, usDest, pSoldier->pathing.bLevel, ENSURE_PATH, NOWATER, 0))
				{
					fFound = TRUE;			// found a spot
					pSoldier->aiData.usActionData = usDest;	// store this->pathing.sDestination
					pSoldier->pathing.bPathStored = TRUE;	// optimization - Ian
					break;					// stop checking in other directions
				}
			}
		}

		if (!fFound)
		{
			ubFriendCount--;

			// if we hadn't already picked the last friend currently in the list
			if (ubFriendCount != ubFriendID)
			{
				ubFriendIDs[ubFriendID] = ubFriendIDs[ubFriendCount];
			}
		}
	}

	return(fFound);
}


INT32 RandDestWithinRange(SOLDIERTYPE *pSoldier)
{
	INT32 sRandDest = NOWHERE;
	INT32 usOrigin, usMaxDist;
	UINT8	ubTriesLeft;
	BOOLEAN fLimited = FALSE, fFound = FALSE;
	INT16 sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXRange, sYRange, sXOffset, sYOffset;
	INT16 sOrigX, sOrigY;
	INT16 sX, sY;
	UINT16 usRoom = 0, usTempRoom;
	sOrigX = sOrigY = -1;
	sMaxLeft = sMaxRight = sMaxUp = sMaxDown = sXRange = sYRange = -1;

	// sevenfm:
	INT16 sFriendDist;

	// Try to find a random->pathing.sDestination that's no more than maxDist away from
	// the given gridno of origin

	if (gfTurnBasedAI)
	{
		ubTriesLeft = 10;
	}
	else
	{
		ubTriesLeft = 1;
	}

	usMaxDist = RoamingRange(pSoldier,&usOrigin);

	if ( pSoldier->aiData.bOrders <= CLOSEPATROL && (pSoldier->bTeam == CIV_TEAM || pSoldier->ubProfile != NO_PROFILE ) )
	{
		// any other combo uses the default of ubRoom == 0, set above
		if ( !InARoom( pSoldier->aiData.sPatrolGrid[0], &usRoom ) )
		{
			usRoom = 0;
		}
	}

	// sevenfm: limit max search range to day vision range
	//usMaxDist = min( usMaxDist, WORLD_COLS / 4 );
	usMaxDist = min( usMaxDist, DAY_VISION_RANGE );

	// if the maxDist is truly a restriction
	if (usMaxDist < (MAXCOL - 1))
	{
		fLimited = TRUE;

		// determine maximum horizontal limits
		sOrigX = usOrigin % MAXCOL;
		sOrigY = usOrigin / MAXCOL;

		sMaxLeft	= min(usMaxDist, sOrigX);
		sMaxRight = min(usMaxDist,MAXCOL - (sOrigX + 1));

		// determine maximum vertical limits
		sMaxUp	= min(usMaxDist, sOrigY);
		sMaxDown = min(usMaxDist,MAXROW - (sOrigY + 1));

		sXRange = sMaxLeft + sMaxRight + 1;
		sYRange = sMaxUp + sMaxDown + 1;
	}

	if (pSoldier->ubBodyType == LARVAE_MONSTER)
	{
		// only crawl 1 tile, within our roaming range
		while ((ubTriesLeft--) && !fFound)
		{
			sXOffset = (INT16) Random( 3 ) - 1; // generates -1 to +1
			sYOffset = (INT16) Random( 3 ) - 1;

			if (fLimited)
			{
				sX = pSoldier->sGridNo % MAXCOL + sXOffset;
				sY = pSoldier->sGridNo / MAXCOL + sYOffset;
				if (sX < sOrigX - sMaxLeft || sX > sOrigX + sMaxRight)
				{
					continue;
				}
				if (sY < sOrigY - sMaxUp || sY > sOrigY + sMaxDown)
				{
					continue;
				}
				sRandDest = usOrigin + sXOffset + (MAXCOL * sYOffset);
			}
			else
			{
				sRandDest = usOrigin + sXOffset + (MAXCOL * sYOffset);
			}

			if (!LegalNPCDestination(pSoldier,sRandDest, pSoldier->pathing.bLevel, ENSURE_PATH,NOWATER,0))
			{
				sRandDest = NOWHERE;
				continue;					// try again!
			}

			// passed all the tests,->pathing.sDestination is acceptable
			fFound = TRUE;
			pSoldier->pathing.bPathStored = TRUE;	// optimization - Ian
		}
	}
	else
	{
		// keep rolling random->pathing.sDestinations until one's satisfactory or retries used
		while ((ubTriesLeft--) && !fFound)
		{
			if (fLimited)
			{
				UINT8 ubTriesLeft2 = 128;
				//dnl ch53 111009 This loop should increase search performance, but probably need some counter to prevent eventual endless loop
				do
				{
					sXOffset = ((INT16)Random(sXRange)) - sMaxLeft;
					sYOffset = ((INT16)Random(sYRange)) - sMaxUp;
					sRandDest = usOrigin + sXOffset + (MAXCOL * sYOffset);
				}while(!GridNoOnVisibleWorldTile(sRandDest) && --ubTriesLeft2);
#ifdef BETAVERSION
				if ((sRandDest < 0) || (sRandDest >= GRIDSIZE))
				{
					NumMessage("RandDestWithinRange: ERROR - Gridno out of range! = ",sRandDest);
					sRandDest = random(GRIDSIZE);
				}
#endif
			}
			else
			{
				UINT8 ubTriesLeft2 = 128;
				//dnl ch53 111009 This loop should increase search performance, but probably need some counter to prevent eventual endless loop
				do
				{
					sRandDest = PreRandom(GRIDSIZE);
				}while(!GridNoOnVisibleWorldTile(sRandDest) && --ubTriesLeft2);
			}

			if (usRoom && InARoom(sRandDest, &usTempRoom) && usTempRoom != usRoom)
			{
				// outside of room available for patrol!
				sRandDest = NOWHERE;
				continue;
			}

			if (SpotDangerLevel(pSoldier, sRandDest, pSoldier->pathing.bLevel) > 0)
			{
				sRandDest = NOWHERE;
				continue;
			}

			sFriendDist = DistanceToClosestNotSeekEnemyFriend(pSoldier, sRandDest);
			// sevenfm: don't go too far from closest not SEEKENEMY friend if alert is not raised yet
			if( pSoldier->aiData.bAlertStatus < STATUS_RED &&
				(sFriendDist > DAY_VISION_RANGE || NightLight() && sFriendDist > DAY_VISION_RANGE / 2) )
			{
				sRandDest = NOWHERE;
				continue;
			}

			// sevenfm: limit going from/into room if alert is not raised
			/*if( pSoldier->aiData.bAlertStatus < STATUS_RED &&
				InARoom(pSoldier->sGridNo, NULL) != InARoom(sRandDest, NULL) )
			{
				sRandDest = NOWHERE;
				continue;
			}*/

			if (!LegalNPCDestination(pSoldier,sRandDest, pSoldier->pathing.bLevel, ENSURE_PATH,NOWATER,0))
			{
				sRandDest = NOWHERE;
				continue;					// try again!
			}

			// passed all the tests,->pathing.sDestination is acceptable
			fFound = TRUE;
			pSoldier->pathing.bPathStored = TRUE;	// optimization - Ian
		}
	}

	return(sRandDest); // defaults to NOWHERE
}


INT32 FindClosestClimbPointAvailableToAI( SOLDIERTYPE * pSoldier, INT32 sStartGridNo, INT32 sDesiredGridNo, BOOLEAN fClimbUp )
{
	//INT32	sGridNo;
	//INT32	sRoamingOrigin;
	//INT16	sRoamingRange;

	// sevenfm: safety check
	if (!pSoldier)
	{
		return NOWHERE;
	}

	// sevenfm: don't check roaming range
	return FindClosestBuildingClimbPoint(pSoldier, sStartGridNo, sDesiredGridNo, fClimbUp);

	/*if ( pSoldier->flags.uiStatusFlags & SOLDIER_PC )
	{
		sRoamingOrigin = pSoldier->sGridNo;
		sRoamingRange = MAX_ROAMING_RANGE;
	}
	else
	{
		sRoamingRange = RoamingRange( pSoldier, &sRoamingOrigin );
	}

	// since climbing necessary involves going an extra tile, we compare against 1 less than the roam range...
	// or add 1 to the distance to the climb point

	sGridNo = FindClosestBuildingClimbPoint( pSoldier, sStartGridNo, sDesiredGridNo, fClimbUp );

	if ( PythSpacesAway( sRoamingOrigin, sGridNo ) + 1 > sRoamingRange )
	{
		return( NOWHERE );
	}
	else
	{
		return( sGridNo );
	}*/
}

BOOLEAN ClimbingNecessary( SOLDIERTYPE * pSoldier, INT32 sDestGridNo, INT8 bDestLevel )
{
	if (pSoldier->pathing.bLevel == bDestLevel)
	{
		if ( (pSoldier->pathing.bLevel == 0) || ( gubBuildingInfo[ pSoldier->sGridNo ] == gubBuildingInfo[ sDestGridNo ] ) )
		{
			return( FALSE );
		}
		else // different buildings!
		{
			return( TRUE );
		}
	}
	else
	{
		return( TRUE );
	}
}

INT32 GetInterveningClimbingLocation( SOLDIERTYPE * pSoldier, INT32 sDestGridNo, INT8 bDestLevel, BOOLEAN * pfClimbingNecessary )
{
	if (pSoldier->pathing.bLevel == bDestLevel)
	{
		if ( (pSoldier->pathing.bLevel == 0) || ( gubBuildingInfo[ pSoldier->sGridNo ] == gubBuildingInfo[ sDestGridNo ] ) )
		{
			// on ground or same building... normal!
			*pfClimbingNecessary = FALSE;
			return( NOWHERE );
		}
		else
		{
			// different buildings!
			// yes, pass in same gridno twice... want closest climb-down spot for building we are on!
			*pfClimbingNecessary = TRUE;
			return( FindClosestClimbPointAvailableToAI( pSoldier, pSoldier->sGridNo, pSoldier->sGridNo, FALSE ) );
		}
	}
	else
	{
		*pfClimbingNecessary = TRUE;
		// different levels
		if (pSoldier->pathing.bLevel == 0)
		{
			// got to go UP onto building
			return( FindClosestClimbPointAvailableToAI( pSoldier, pSoldier->sGridNo, sDestGridNo, TRUE ) );
		}
		else
		{
			// got to go DOWN off building
			return( FindClosestClimbPointAvailableToAI( pSoldier, pSoldier->sGridNo, pSoldier->sGridNo, FALSE ) );
		}
	}
}

INT16 EstimatePathCostToLocation( SOLDIERTYPE * pSoldier, INT32 sDestGridNo, INT8 bDestLevel, BOOLEAN fAddCostAfterClimbingUp, BOOLEAN * pfClimbingNecessary, INT32 * psClimbGridNo )
{
	INT16	sPathCost;
	INT32 sClimbGridNo;

	if (pSoldier->pathing.bLevel == bDestLevel)
	{
		if ( (pSoldier->pathing.bLevel == 0) || ( gubBuildingInfo[ pSoldier->sGridNo ] == gubBuildingInfo[ sDestGridNo ] ) )
		{
			// on ground or same building... normal!
			sPathCost = EstimatePlotPath( pSoldier, sDestGridNo, FALSE, FALSE, FALSE, WALKING, FALSE, FALSE, 0);
			if (pfClimbingNecessary)
				*pfClimbingNecessary = FALSE;
			if (psClimbGridNo)
				*psClimbGridNo = NOWHERE;
		}
		else
		{
			// different buildings!
			// yes, pass in same gridno twice... want closest climb-down spot for building we are on!
			sClimbGridNo = FindClosestClimbPointAvailableToAI( pSoldier, sDestGridNo, pSoldier->sGridNo, FALSE );			
			if (TileIsOutOfBounds(sClimbGridNo))
			{
				sPathCost = 0;
			}
			else
			{
				sPathCost = PlotPath( pSoldier, sClimbGridNo, FALSE, FALSE, FALSE, WALKING, FALSE, FALSE, 0 );
				// sevenfm: check if we are already standing at climb gridno
				if (sPathCost != 0 || pSoldier->sGridNo == sClimbGridNo)
				{
					// add in cost of climbing down
					if (fAddCostAfterClimbingUp)
					{
						// add in cost of later climbing up, too
						sPathCost += APBPConstants[AP_CLIMBOFFROOF] + APBPConstants[AP_CLIMBROOF];
						// add in an estimate of getting there after climbing down
						sPathCost += (APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK]) * PythSpacesAway( sClimbGridNo, sDestGridNo );
					}
					else
					{
						sPathCost += APBPConstants[AP_CLIMBOFFROOF];
						// add in an estimate of getting there after climbing down, *but not on top of roof*
						sPathCost += (APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK]) * PythSpacesAway( sClimbGridNo, sDestGridNo ) / 2;
					}
					if(pfClimbingNecessary)
						*pfClimbingNecessary = TRUE;
					if(psClimbGridNo)
						*psClimbGridNo = sClimbGridNo;
				}
			}
		}
	}
	else
	{
		// sevenfm: check if zombie cannot climb
		if( pSoldier->IsZombie() && !gGameExternalOptions.fZombieCanClimb )
		{
			return 0;
		}

		// different levels
		if (pSoldier->pathing.bLevel == 0)
		{
			//got to go UP onto building
			sClimbGridNo = FindClosestClimbPointAvailableToAI(pSoldier, pSoldier->sGridNo, sDestGridNo, TRUE);
		}
		else
		{
			// got to go DOWN off building
			sClimbGridNo = FindClosestClimbPointAvailableToAI(pSoldier, sDestGridNo, pSoldier->sGridNo, FALSE);
		}

		if (TileIsOutOfBounds(sClimbGridNo))
		{
			sPathCost = 0;
		}
		else
		{
			sPathCost = PlotPath( pSoldier, sClimbGridNo, FALSE, FALSE, FALSE, WALKING, FALSE, FALSE, 0);
			// sevenfm: check if we are already standing at climb gridno
			if (sPathCost != 0 || pSoldier->sGridNo == sClimbGridNo)
			{
				// add in the cost of climbing up or down
				if (pSoldier->pathing.bLevel == 0)
				{
					// must climb up
					sPathCost += APBPConstants[AP_CLIMBROOF];
					if (fAddCostAfterClimbingUp)
					{
						// add to path a rough estimate of how far to go from the climb gridno to the friend
						// estimate walk cost
						sPathCost += (APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK]) * PythSpacesAway( sClimbGridNo, sDestGridNo );
					}
				}
				else
				{
					// must climb down
					sPathCost += APBPConstants[AP_CLIMBOFFROOF];
					// add to path a rough estimate of how far to go from the climb gridno to the friend
					// estimate walk cost
					sPathCost += (APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK]) * PythSpacesAway( sClimbGridNo, sDestGridNo );
				}
				if(pfClimbingNecessary)
					*pfClimbingNecessary = TRUE;
				if(psClimbGridNo)
					*psClimbGridNo = sClimbGridNo;
			}
		}
	}

	return( sPathCost );
}


// sevenfm: ONGUARD, POINTPATROL, RNDPTPATROL - max roaming if seen enemy recently or under fire
// STATIONARY/SNIPER - 5 tiles roaming
// other orders - max roaming if enemy position is known
INT16 RoamingRange(SOLDIERTYPE *pSoldier, INT32 * pusFromGridNo)
{
	BOOLEAN fInCombat = FALSE;
	BOOLEAN fRedAlert = FALSE;
	BOOLEAN fPublicNoise = FALSE;
	//BOOLEAN fFriendsNeedHelp = FALSE;

	// sevenfm: in case we want to call this for player mercs
	if ( pSoldier->flags.uiStatusFlags & SOLDIER_PC )
	{
		*pusFromGridNo = pSoldier->sGridNo;
		return MAX_ROAMING_RANGE;
	}

	// sevenfm: for zombies, allow max range
	if( pSoldier->IsZombie() )
	{
		*pusFromGridNo = pSoldier->sGridNo;
		return MAX_ROAMING_RANGE;
	}

	if ( CREATURE_OR_BLOODCAT( pSoldier ) )
	{
		//if ( pSoldier->aiData.bAlertStatus == STATUS_BLACK )
		if (pSoldier->aiData.bAlertStatus >= STATUS_RED)
		{
			*pusFromGridNo = pSoldier->sGridNo; // from current position!
			return(MAX_ROAMING_RANGE);
		}
	}
	if ( pSoldier->aiData.bOrders == POINTPATROL || pSoldier->aiData.bOrders == RNDPTPATROL )
	{
		// roam near NEXT PATROL POINT, not from where merc starts out
		*pusFromGridNo = pSoldier->aiData.sPatrolGrid[pSoldier->aiData.bNextPatrolPnt];
	}
	else
	{
		// roam around where mercs started
		//*pusFromGridNo = pSoldier->sInitialGridNo;
		*pusFromGridNo = pSoldier->aiData.sPatrolGrid[0];
	}

	if( pSoldier->aiData.bAlertStatus >= STATUS_RED )
	{
		fRedAlert = TRUE;
	}
	if (pSoldier->aiData.bAlertStatus == STATUS_YELLOW &&
		gubPublicNoiseVolume[pSoldier->bTeam] != 0 &&
		gsPublicNoiseGridNo[pSoldier->bTeam] != NOWHERE)
	{
		fPublicNoise = TRUE;
	}
	if (pSoldier->aiData.bUnderFire || GuySawEnemy(pSoldier))
	{
		fInCombat = TRUE;
	}

	// sevenfm_AI: lift alert roaming caps for non-STATIONARY soldiers when RESTRICTED_ROAMING_RANGE is disabled,
	// or for defenders in surface sectors with <GarrisonAI>2</GarrisonAI> / active overrun rush in <GarrisonAI>3</GarrisonAI>
	BOOLEAN fUnrestrictedRoaming = (!gGameExternalOptions.fRestrictedRoamingRange ||
		GarrisonAggressive(pSoldier) ||
		(GarrisonDefendBuildings(pSoldier) && pSoldier->RushAttackActive()));

	switch (pSoldier->aiData.bOrders)
	{
		// JA2 GOLD: give non-NPCs a 5 tile roam range for cover in combat when being shot at
	case STATIONARY:
		if (pSoldier->ubProfile != NO_PROFILE || !fInCombat)
			return 0;
		else
			return 5;

	case ONGUARD:
		if (!fRedAlert)
			return 5;
		else
		{
			if (fUnrestrictedRoaming)
				return MAX_ROAMING_RANGE;
			if (fInCombat)
				return TACTICAL_RANGE;
			else
				return TACTICAL_RANGE / 4;
		}

	case CLOSEPATROL:
		if (!fRedAlert)
			return 15;
		else
		{
			if (fUnrestrictedRoaming)
				return MAX_ROAMING_RANGE;
			if (fInCombat)
				return TACTICAL_RANGE;
			else
				return TACTICAL_RANGE / 2;
		}

	case POINTPATROL:
	case RNDPTPATROL:
		if (!fRedAlert)
			return 10;	// from nextPatrolGrid, not whereIWas
		else
		{
			if (fInCombat || fUnrestrictedRoaming)
				return MAX_ROAMING_RANGE;
			else
				return TACTICAL_RANGE / 2;
		}

	case FARPATROL:
		if (!fRedAlert && !fPublicNoise)
			return 25;
		else
		{
			if (fInCombat || fUnrestrictedRoaming)
				return MAX_ROAMING_RANGE;
			else
				return TACTICAL_RANGE * 2;
		}

	case ONCALL:
		if (!fRedAlert && !fPublicNoise)
			return 10;
		else
		{
			if (fInCombat || fUnrestrictedRoaming)
				return MAX_ROAMING_RANGE;
			else
				return TACTICAL_RANGE;
		}

	case SEEKENEMY:		*pusFromGridNo = pSoldier->sGridNo; // from current position!
		return MAX_ROAMING_RANGE;
	default:
#ifdef BETAVERSION
		sprintf(tempstr, "%s has invalid orders = %d", pSoldier->GetName(), pSoldier->aiData.bOrders);
		PopMessage(tempstr);
#endif
		return 0;
	}
}

void RearrangePocket(SOLDIERTYPE *pSoldier, INT8 bPocket1, INT8 bPocket2, UINT8 bPermanent)
{
	DebugMsg (TOPIC_JA2,DBG_LEVEL_3,"RearrangePocket");
	// NB there's no such thing as a temporary swap for now...
	// 0verhaul:  There is now!  If not permanent, don't lose weapon ready status because the
	// weapon will be restored after the trial situation is finished.
	//SwapObjs( &(pSoldier->inv[bPocket1]), &(pSoldier->inv[bPocket2]) );
	SwapObjs( pSoldier, bPocket1, bPocket2, bPermanent );

	DebugMsg (TOPIC_JA2,DBG_LEVEL_3,"RearrangePocket done");
}

BOOLEAN FindBetterSpotForItem( SOLDIERTYPE * pSoldier, INT8 bSlot )
{
	// looks for a place in the slots to put an item in a hand or armour
	// position, and moves it there.
	if (bSlot >= BIGPOCKSTART)
	{
		return( FALSE );
	}
	if (pSoldier->inv[bSlot].exists() == false)
	{
		// well that's just fine then!
		return( TRUE );
	}

	// try a small pocket first
	bSlot = FindEmptySlotWithin( pSoldier, SMALLPOCKSTART, NUM_INV_SLOTS );
	if (bSlot == NO_SLOT)
	{
		bSlot = FindEmptySlotWithin( pSoldier, BIGPOCKSTART, MEDPOCKFINAL );
	}

	if (bSlot == NO_SLOT)
	{
		return( FALSE );
	}

	DebugMsg (TOPIC_JA2,DBG_LEVEL_3,"findbetterspotforitem: swapping items");
	RearrangePocket(pSoldier, HANDPOS, bSlot, FOREVER );		
	return( TRUE );
}

UINT8 GetTraversalQuoteActionID( INT8 bDirection )
{
	switch( bDirection )
	{
	case NORTHEAST: // east
		return( QUOTE_ACTION_ID_TRAVERSE_EAST );

	case SOUTHEAST: // south
		return( QUOTE_ACTION_ID_TRAVERSE_SOUTH );

	case SOUTHWEST: // west
		return( QUOTE_ACTION_ID_TRAVERSE_WEST );

	case NORTHWEST: // north
		return( QUOTE_ACTION_ID_TRAVERSE_NORTH );

	default:
		return( 0 );
	}
}


BOOLEAN ValidCreatureTurn( SOLDIERTYPE * pCreature, INT8 bNewDirection )
{
	INT8	bDirChange;
	INT8	bTempDir;
	INT8	bLoop;
	BOOLEAN	fFound;

	bDirChange = (INT8) QuickestDirection( pCreature->ubDirection, bNewDirection );

	for( bLoop = 0; bLoop < 2; bLoop++ )
	{
		fFound = TRUE;

		bTempDir = pCreature->ubDirection;

		do
		{

			bTempDir += bDirChange;
			if (bTempDir < NORTH)
			{
				bTempDir = NORTHWEST;
			}
			else if (bTempDir > NORTHWEST)
			{
				bTempDir = NORTH;
			}
			if (!pCreature->InternalIsValidStance( bTempDir, ANIM_STAND ))
			{
				fFound = FALSE;
				break;
			}

		} while ( bTempDir != bNewDirection );

		if ( fFound )
		{
			break;
		}
		else if ( bLoop > 0 )
		{
			// can't find a dir!
			return( FALSE );
		}
		else
		{
			// try the other direction
			bDirChange = bDirChange * -1;
		}
	}

	return( TRUE );
}


#ifdef DEBUGDECISIONS
void AIPopMessage ( STR16 str )
{
	DebugAI(str);
}

void AIPopMessage ( const STR8	str )
{
	STR tempstr;
	sprintf( tempstr,"%s", str);
	DebugAI(tempstr);
}

void AINumMessage(const STR8	str, INT32 num)
{
	STR tempstr;
	sprintf( tempstr,"%s %d", str, num);
	DebugAI(tempstr);
}

void AINameMessage(SOLDIERTYPE * pSoldier,const STR8	str,INT32 num)
{
	STR tempstr;
	sprintf( tempstr,"%d %s %d",pSoldier->GetName() , str, num);
	DebugAI( tempstr );
}
#endif


BOOLEAN CanClimbFlank(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if(TileIsOutOfBounds(pSoldier->sTacticalSpot))
	{
		return FALSE;
	}

	// get direction of position to flank from soldier's position
	//UINT8 ubDir = GetDirectionFromGridNo ( sPos, pSoldier) ;
	UINT8 ubDir = AIDirection(pSoldier->sGridNo, pSoldier->sTacticalSpot);
	UINT8 ubDesiredDir;

	// determine desired direction
	if (pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_LEFT)
		ubDesiredDir = gTwoCCDirection[ubDir];
	else
		ubDesiredDir = gTwoCDirection[ubDir];

	UINT8 ubClimbDir = FindDirectionForClimbing( pSoldier, pSoldier->sGridNo);

	// allow two additional direction
	if( ubClimbDir == ubDesiredDir ||
		ubClimbDir == gOneCDirection[ubDesiredDir] ||
		ubClimbDir == gOneCCDirection[ubDesiredDir])
	{
		return TRUE;
	}

	return FALSE;
}


/*INT32	RandomizeLocation(INT32 sSpot, INT8 bLevel, UINT8 ubTimes, SOLDIERTYPE *pSightSoldier)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return NOWHERE;
	}

	UINT8 ubDirection;
	UINT8 ubMovementCost;
	INT32 sTempSpot;
	INT32 sSpotArray[NUM_WORLD_DIRECTIONS + 1];
	UINT8 ubSpots;

	for (UINT8 ubCnt = 0; ubCnt < ubTimes; ubCnt++)
	{
		// store original location
		ubSpots = 1;
		sSpotArray[0] = sSpot;

		// find adjacent locations
		for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
		{
			sTempSpot = NewGridNo(sSpot, DirectionInc(ubDirection));

			if (sTempSpot != sSpot)
			{
				ubMovementCost = gubWorldMovementCosts[sTempSpot][ubDirection][bLevel];

				if (ubMovementCost < TRAVELCOST_BLOCKED &&
					IsLocationSittableExcludingPeople(sTempSpot, bLevel) &&
					(!pSightSoldier || LOS_Virtual(pSightSoldier, sTempSpot, bLevel, ANIM_STAND, LOS_NORMAL, NO_DISTANCE_LIMIT)))
				{
					sSpotArray[ubSpots] = sTempSpot;
					ubSpots++;
				}
			}
		}
		// find random location
		sSpot = sSpotArray[Random(ubSpots)];
		// stop if could not find any adjacent spot
		if (ubSpots < 2)
		{
			break;
		}
	}

	return sSpot;
}*/

INT32	RandomizeLocation(INT32 sSpot, INT8 bLevel, UINT8 ubTimes, SOLDIERTYPE *pSightSoldier)
{
	if( TileIsOutOfBounds(sSpot) )
	{
		return NOWHERE;
	}

	//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"RandomizeLocation spot %d times %d", sSpot, ubTimes);

	UINT8 ubDirection;
	UINT8 ubMovementCost;
	INT32 sTempSpot;

	std::vector<INT32> spots;
	std::vector<INT32> spots_edge;
	std::vector<INT32> spots_new;
	std::vector<INT32>::iterator iter;

	// store original location
	spots.push_back(sSpot);
	spots_edge.push_back(sSpot);

	// find all spots reachable within ubTimes steps
	for (UINT8 ubCnt = 0; ubCnt < ubTimes; ubCnt++)
	{
		//ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"ubCnt %d size %d edge size %d", ubCnt, spots.size(), spots_edge.size());
		spots_new.clear();

		for (iter = spots_edge.begin(); iter != spots_edge.end(); iter++)
		{
			// find adjacent locations
			for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
			{
				sTempSpot = NewGridNo(*iter, DirectionInc(ubDirection));

				if (sTempSpot != *iter)
				{
					ubMovementCost = gubWorldMovementCosts[sTempSpot][ubDirection][bLevel];

					if (ubMovementCost < TRAVELCOST_BLOCKED &&
						std::find(spots.begin(), spots.end(), sTempSpot) == spots.end() &&						
						IsLocationSittableExcludingPeople(sTempSpot, bLevel) &&						
						(!pSightSoldier || LOS_Virtual(pSightSoldier, sTempSpot, bLevel, ANIM_STAND, LOS_NORMAL, NO_DISTANCE_LIMIT)))
					{
						spots_new.push_back(sTempSpot);
						spots.push_back(sTempSpot);
					}
				}
			}
		}

		spots_edge.clear();
		spots_edge = spots_new;
	}

	//ScreenMsg(FONT_LTGREEN, MSG_INTERFACE, L"finished size %d", spots.size());
	return spots[Random(spots.size())];
}

INT32	RandomizeOpponentLocation(INT32 sSpot, SOLDIERTYPE *pOpponent, INT16 sMaxDistance)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return NOWHERE;
	}

	INT8 bXOffset, bYOffset;
	INT32 sRandomSpot;

	if (sMaxDistance > 0)
	{
		for (INT cnt = 0; cnt < min(sMaxDistance * 2, 100); cnt++)
		{
			bXOffset = Random(sMaxDistance * 2 + 1) - sMaxDistance;
			bYOffset = Random(sMaxDistance * 2 + 1) - sMaxDistance;

			sRandomSpot = sSpot + bXOffset + (MAXCOL * bYOffset);

			if (!TileIsOutOfBounds(sRandomSpot) &&
				PythSpacesAway(sSpot, sRandomSpot) < sMaxDistance &&
				NewOKDestination(pOpponent, sRandomSpot, FALSE, pOpponent->pathing.bLevel))
			{
				return sRandomSpot;
			}
		}
	}

	return sSpot;
}


void PlayLNL( SOLDIERTYPE* pSoldier )
{
	CHECKV(pSoldier);

	// check main hand
	if( pSoldier->inv[ HANDPOS ].exists() &&
		Item[ pSoldier->inv[ HANDPOS ].usItem ].usItemClass == IC_GUN )
	{
		UINT16	usItem = pSoldier->inv[ HANDPOS ].usItem;
		UINT16	usWeapon = Item[ usItem ].ubClassIndex;		

		pSoldier->PlayLNL(usWeapon);
	}
}


BOOLEAN AllowDeepWater( SOLDIERTYPE *pSoldier )
{
	// check if soldier is non swimmer or has high carried weight
	if (pSoldier->ubProfile != NO_PROFILE && gMercProfiles[pSoldier->ubProfile].bDisability == NONSWIMMER || 
		pSoldier->sWeightCarriedAtTurnStart > 70 ||
		pSoldier->bBreath < 50)
	{
		return FALSE;
	}

	return TRUE;
}


// check if soldier is standing at any public gridno
/*BOOLEAN SoldierIsStandingAtPublicKnownSpot( SOLDIERTYPE *pSoldier )
{
	UINT32		uiLoop;
	SOLDIERTYPE *pEnemy;
	INT8		*pbPublOL;
	BOOLEAN		fFound = FALSE;
	INT8		bKnowledge;
	INT32		sSpot;
	INT8		bLevel;

	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pEnemy = MercSlots[uiLoop];

		// for every active, living soldier of ANOTHER team
		if( pEnemy && 
			pEnemy->stats.bLife && 
			pEnemy->bTeam != pSoldier->bTeam &&
			ValidOpponent(pSoldier, pEnemy) )
		{
			bKnowledge = PublicKnowledge(pSoldier->bTeam, pEnemy->ubID);

			// check for oldest knowledge
			if( bKnowledge != HEARD_3_TURNS_AGO )
			{
				continue;
			}

			// check gridno and level
			sSpot = KnownPublicLocation(pSoldier->bTeam, pEnemy->ubID);
			bLevel = KnownPublicLevel(pSoldier->bTeam, pEnemy->ubID);

			if( pSoldier->sGridNo != sSpot || 
				pSoldier->pathing.bLevel != bLevel )
			{
				continue;
			}
			
			DebugAI( AI_MSG_INFO, pSoldier, String("standing at obsolete HEARD_3_TURNS_AGO public spot: [%d] knowledge %d spot %d level %d", pEnemy->ubID, bKnowledge, sSpot, bLevel));

			// soldier is standing at public gridno and knowledge is HEARD_3_TURNS_AGO
			// remove public information
			DebugAI( AI_MSG_INFO, pSoldier, String("remove public information for [%d]", pEnemy->ubID));
			UpdatePublic(pSoldier->bTeam, pEnemy->ubID, NOT_HEARD_OR_SEEN, NOWHERE, 0);

			fFound = TRUE;
		}
	}

	return fFound;
}*/


// limit seek range for soldiers when defending
INT16 SeekRange(SOLDIERTYPE *pSoldier, INT32 *pusFromGridNo)
{
	BOOLEAN fOppPosKnown = FALSE;
	BOOLEAN fInCombat = FALSE;
	BOOLEAN fRedAlert = FALSE;

	if (pSoldier->bTeam != ENEMY_TEAM)
	{
		*pusFromGridNo = pSoldier->sGridNo;
		return MAX_ROAMING_RANGE;
	}

	// sevenfm: for zombies, allow max range
	if (pSoldier->IsZombie())
	{
		*pusFromGridNo = pSoldier->sGridNo;
		return MAX_ROAMING_RANGE;
	}

	if (CREATURE_OR_BLOODCAT(pSoldier))
	{
		//if ( pSoldier->aiData.bAlertStatus == STATUS_BLACK )
		if (pSoldier->aiData.bAlertStatus >= STATUS_RED)
		{
			*pusFromGridNo = pSoldier->sGridNo; // from current position!
			return(MAX_ROAMING_RANGE);
		}
	}

	if (pSoldier->aiData.bOrders == POINTPATROL || pSoldier->aiData.bOrders == RNDPTPATROL)
	{
		// roam near NEXT PATROL POINT, not from where merc starts out
		*pusFromGridNo = pSoldier->aiData.sPatrolGrid[pSoldier->aiData.bNextPatrolPnt];
	}
	else
	{
		// roam around where mercs started
		//*pusFromGridNo = pSoldier->sInitialGridNo;
		*pusFromGridNo = pSoldier->aiData.sPatrolGrid[0];
	}

	// if soldier is under attack or in contact with enemy - use current spot
	if (pSoldier->aiData.bUnderFire || GuySawEnemy(pSoldier))
	{
		*pusFromGridNo = pSoldier->sGridNo;
	}

	switch (pSoldier->aiData.bOrders)
	{
	case STATIONARY:	return TACTICAL_RANGE / 2;
	case ONGUARD:		return TACTICAL_RANGE;
	case CLOSEPATROL:
	case POINTPATROL:
	case RNDPTPATROL:	return NightLight() ? TACTICAL_RANGE : TACTICAL_RANGE * 2;
	case FARPATROL:
	case ONCALL:		return NightLight() ? TACTICAL_RANGE * 2 : TACTICAL_RANGE * 4;
	case SEEKENEMY:		return MAX_ROAMING_RANGE;
	default:			return MAX_ROAMING_RANGE;
	}
}


BOOLEAN AICheckSpotTooFar(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	CHECKF(pSoldier);

	// sevenfm: disable
	return FALSE;

	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	// only for enemy team
	if (pSoldier->bTeam != ENEMY_TEAM)
	{
		return FALSE;
	}

	if (pSoldier->aiData.bOrders == SEEKENEMY)
	{
		return FALSE;
	}

	// always allow max range if soldier is under fire or seen enemy recently
	if ((pSoldier->aiData.bUnderFire || GuySawEnemy(pSoldier) || GuyHeardEnemy(pSoldier, HEARD_2_TURNS_AGO)) &&
		pSoldier->aiData.bOrders != STATIONARY &&
		pSoldier->aiData.bOrders != ONGUARD)
	{
		return FALSE;
	}

	if (TeamHighPercentKilled(pSoldier->bTeam))
	{
		return FALSE;
	}

	if (pSoldier->aiData.bOrders == SEEKENEMY)
	{
		return FALSE;
	}

	if (!AICheckTown())
	{
		return FALSE;
	}

	if (!InARoom(sSpot))
	{
		return FALSE;
	}

	INT32 sMaxDist = DAY_VISION_RANGE * 4;

	if (NightLight())
	{
		sMaxDist = sMaxDist / 2;
	}

	if (PythSpacesAway(pSoldier->sGridNo, sSpot) > sMaxDist)
	{
		return TRUE;
	}

	INT32 sFromSpot;
	INT16 sSeekRange;
	sSeekRange = SeekRange(pSoldier, &sFromSpot);

	if (SpacesAway(sSpot, sFromSpot) > sSeekRange)
	{
		return TRUE;
	}

	return FALSE;
}

// returns TRUE if target is within allowed roaming range
BOOLEAN AICheckRoamingRange(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	CHECKF(pSoldier);
	CHECKF(!TileIsOutOfBounds(sSpot));

	INT32 sFromSpot;
	INT16 sSeekRange;

	sSeekRange = RoamingRange(pSoldier, &sFromSpot);

	if (SpacesAway(sSpot, sFromSpot) > sSeekRange)
	{
		return FALSE;
	}

	return TRUE;
}


BOOLEAN CheckFocusSpot(SOLDIERTYPE *pSoldier, INT32 sTargetSpot, INT8 bTargetLevel)
{
	CHECKF(pSoldier);
	CHECKF(!TileIsOutOfBounds(sTargetSpot));

	INT16 sDistance;
	INT16 sDistanceScope;
	INT16 sDistanceNoScope;
	INT32 iSightScope;

	sDistance = PythSpacesAway(pSoldier->sGridNo, sTargetSpot);

	gbForceWeaponNotReady = true;
	sDistanceNoScope = pSoldier->GetMaxDistanceVisible(sTargetSpot, bTargetLevel, CALC_FROM_ALL_DIRS);
	gbForceWeaponNotReady = false;

	gbForceWeaponReady = true;
	sDistanceScope = pSoldier->GetMaxDistanceVisible(sTargetSpot, bTargetLevel, CALC_FROM_ALL_DIRS);
	gbForceWeaponReady = false;

	if (sDistanceNoScope < sDistanceScope &&
		sDistanceScope >= sDistance &&
		pSoldier->ubDirection == AIDirection(pSoldier->sGridNo, sTargetSpot))
	{
		gbForceWeaponReady = true;
		iSightScope = SoldierToVirtualSoldierLineOfSightTest(pSoldier, sTargetSpot, bTargetLevel, ANIM_STAND, TRUE, CALC_FROM_ALL_DIRS);
		gbForceWeaponReady = false;

		if (iSightScope)
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN FindRandomFocusSpot(SOLDIERTYPE *pSoldier, INT32 &sFocusSpot, INT8 &bFocusLevel, BOOLEAN fCover)
{
	CHECKF(pSoldier);

	sFocusSpot = NOWHERE;
	bFocusLevel = 0;

	if (!WeaponReady(pSoldier) ||
		!AIGunInHandScoped(pSoldier))
	{
		return FALSE;
	}

	std::vector<std::pair<INT32, INT8>> focus_vector;

	// sevenfm_AI: bounded random sampling inside the facing cone instead of scanning WORLD_MAX x 2 levels
	if (TileIsOutOfBounds(pSoldier->sGridNo) || pSoldier->ubDirection >= NUM_WORLD_DIRECTIONS)
	{
		return FALSE;
	}

	INT32 iMinRange = (INT32)(TACTICAL_RANGE / 4);
	INT32 iMaxRange = (INT32)MAX_VISION_RANGE;
	if (iMaxRange < iMinRange)
	{
		return FALSE;
	}

	static const INT8 sbDirX[NUM_WORLD_DIRECTIONS] = {  0,  1,  1,  1,  0, -1, -1, -1 };
	static const INT8 sbDirY[NUM_WORLD_DIRECTIONS] = { -1, -1,  0,  1,  1,  1,  0, -1 };

	UINT8 ubDir = pSoldier->ubDirection;
	INT32 iFx = sbDirX[ubDir];
	INT32 iFy = sbDirY[ubDir];
	BOOLEAN fDiagonal = ((ubDir & 1) != 0);
	INT32 iOrigX = pSoldier->sGridNo % MAXCOL;
	INT32 iOrigY = pSoldier->sGridNo / MAXCOL;
	INT32 iMaxSamples = gfTurnBasedAI ? 48 : 20;

	for (INT32 iSample = 0; iSample < iMaxSamples && focus_vector.size() < 4; iSample++)
	{
		INT32 iDist = iMinRange + (INT32)Random((UINT32)(iMaxRange - iMinRange + 1));
		INT32 iFwd = fDiagonal ? max(1, iDist * 7 / 10) : iDist;
		INT32 iMaxLat = fDiagonal ? max(1, iDist * 3 / 10) : max(1, iDist * 4 / 10);
		INT32 iLat = (INT32)Random((UINT32)(2 * iMaxLat + 1)) - iMaxLat;

		INT32 iCandX = iOrigX + iFx * iFwd - iFy * iLat;
		INT32 iCandY = iOrigY + iFy * iFwd + iFx * iLat;
		if (iCandX < 0 || iCandX >= MAXCOL || iCandY < 0 || iCandY >= MAXROW)
		{
			continue;
		}

		INT32 cnt = iCandY * MAXCOL + iCandX;
		if (TileIsOutOfBounds(cnt) ||
			!GridNoOnVisibleWorldTile(cnt) ||
			PythSpacesAway(pSoldier->sGridNo, cnt) < (INT16)iMinRange ||
			pSoldier->ubDirection != AIDirection(pSoldier->sGridNo, cnt) ||
			pSoldier->bActionPoints < GetAPsToFocus(pSoldier, cnt))
		{
			continue;
		}

		for (INT8 bLevel = 0; bLevel < 2; bLevel++)
		{
			if (bLevel > 0 && !FlatRoofAboveGridNo(cnt))
			{
				continue;
			}

			if ((!fCover || bLevel > 0 && RoofEdge(cnt) || AnyCoverFromSpot(cnt, bLevel, pSoldier->sGridNo, pSoldier->pathing.bLevel)) &&
				CheckFocusSpot(pSoldier, cnt, bLevel) &&
				pSoldier->CanFocus(cnt, bLevel))
			{
				focus_vector.push_back(std::make_pair(cnt, bLevel));
				if (focus_vector.size() >= 4)
				{
					break;
				}
			}
		}
	}

	UINT32 vector_size = focus_vector.size();
	if (vector_size > 0)
	{
		UINT32 random_spot = Random(vector_size);
		sFocusSpot = focus_vector[random_spot].first;
		bFocusLevel = focus_vector[random_spot].second;

		return TRUE;
	}

	return FALSE;
}

BOOLEAN FindCombatFocusSpot(SOLDIERTYPE *pSoldier, INT32 &sFocusSpot, INT8 &bFocusLevel)
{
	CHECKF(pSoldier);

	sFocusSpot = NOWHERE;
	bFocusLevel = 0;

	if (!WeaponReady(pSoldier) ||
		!AIGunInHandScoped(pSoldier))
	{
		return FALSE;
	}

	std::vector<std::pair<INT32, INT8>> focus_vector;

	// check all known opponents
	// look through this man's personal & public opplists for opponents known
	SOLDIERTYPE *pOpponent;
	INT32 sGridNo;
	INT8 bLevel;

	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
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

		if (!TileIsOutOfBounds(sGridNo) &&
			GridNoOnVisibleWorldTile(sGridNo) &&
			PythSpacesAway(pSoldier->sGridNo, sGridNo) >= (INT16)(TACTICAL_RANGE / 4) &&
			pSoldier->ubDirection == AIDirection(pSoldier->sGridNo, sGridNo) &&
			Knowledge(pSoldier, pOpponent->ubID) != SEEN_CURRENTLY &&
			pSoldier->bActionPoints >= GetAPsToFocus(pSoldier, sGridNo))
		{
			if (CheckFocusSpot(pSoldier, sGridNo, bLevel) &&
				pSoldier->CanFocus(sGridNo, bLevel))
			{
				focus_vector.push_back(std::make_pair(sGridNo, bLevel));
			}
		}
	}

	// check all watched locations
	for (UINT8 ubWatchLoc = 0; ubWatchLoc < NUM_WATCHED_LOCS; ubWatchLoc++)
	{
		sGridNo = gsWatchedLoc[pSoldier->ubID][ubWatchLoc];
		bLevel = gbWatchedLocLevel[pSoldier->ubID][ubWatchLoc];

		if (!TileIsOutOfBounds(sGridNo) &&
			GridNoOnVisibleWorldTile(sGridNo) &&
			PythSpacesAway(pSoldier->sGridNo, sGridNo) >= (INT16)(TACTICAL_RANGE / 4) &&
			pSoldier->ubDirection == AIDirection(pSoldier->sGridNo, sGridNo) &&
			Knowledge(pSoldier, pOpponent->ubID) != SEEN_CURRENTLY &&
			pSoldier->bActionPoints >= GetAPsToFocus(pSoldier, sGridNo))
		{
			if (CheckFocusSpot(pSoldier, sGridNo, bLevel) &&
				pSoldier->CanFocus(sGridNo, bLevel))
			{
				focus_vector.push_back(std::make_pair(sGridNo, bLevel));
			}
		}
	}

	UINT32 vector_size = focus_vector.size();
	if (vector_size > 0)
	{
		UINT32 random_spot = Random(vector_size);
		sFocusSpot = focus_vector[random_spot].first;
		bFocusLevel = focus_vector[random_spot].second;

		return TRUE;
	}

	return FALSE;
}

BOOLEAN AllowDeepWaterFlanking(SOLDIERTYPE *pSoldier)
{
	if( SoldierAI(pSoldier) &&
		pSoldier->bTeam == ENEMY_TEAM &&
		pSoldier->aiData.bOrders == SEEKENEMY &&
		(pSoldier->aiData.bAttitude == CUNNINGSOLO || HAS_SKILL_TRAIT(pSoldier, ATHLETICS_NT)) &&
		pSoldier->aiData.bAlertStatus >= STATUS_RED &&
		!pSoldier->aiData.bUnderFire &&
		!GuySawEnemy(pSoldier) &&		
		AllowDeepWater(pSoldier))
	{
		return TRUE;
	}

	return FALSE;
}

UINT8 FlankingDirection(SOLDIERTYPE *pSoldier)
{
	if(!pSoldier)
	{
		return DIRECTION_IRRELEVANT;
	}

	if (!pSoldier->IsFlanking() || TileIsOutOfBounds(pSoldier->sTacticalSpot))
	{
		return DIRECTION_IRRELEVANT;
	}

	UINT8 ubDir = AIDirection(pSoldier->sGridNo, pSoldier->sTacticalSpot);

	// determine desired direction
	if (pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_LEFT)
	{
		return gTwoCCDirection[ubDir];
	}
	else
	{
		return gTwoCDirection[ubDir];
	}
}


BOOLEAN AbortFinalSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bAction, INT32 sClosestDisturbance, INT8 bDisturbanceLevel, INT32& sDangerousSpot)
{
	sDangerousSpot = NOWHERE;

	if(!pSoldier || TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	INT8 bLevel = pSoldier->pathing.bLevel;

	INT32	sOpponentGridNo;
	INT8	bOpponentLevel;
	INT32	sClosestOpponent = ClosestKnownOpponent(pSoldier, &sOpponentGridNo, &bOpponentLevel);

	if (TileIsOutOfBounds(sClosestDisturbance))
	{
		sClosestDisturbance = sClosestOpponent;
		bDisturbanceLevel = bOpponentLevel;
	}

	if (TileIsOutOfBounds(sClosestDisturbance))
	{
		return FALSE;
	}

	BOOLEAN fSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE);
	BOOLEAN fSightCoverUnlimited = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE);
	BOOLEAN fProneSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE);
	BOOLEAN fProneSightCoverUnlimited = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE);
	BOOLEAN fAnyCover = AnyCoverAtSpot(pSoldier, pSoldier->sGridNo);
	BOOLEAN fSightCoverSpot = SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, FALSE);
	BOOLEAN fProneSightCoverSpot = SightCoverAtSpot(pSoldier, sSpot, ANIM_PRONE, FALSE);
	BOOLEAN fDangerousSpot = DangerousSpot(pSoldier);
	BOOLEAN fSafeSpot = SafeSpot(pSoldier);
	BOOLEAN fTerrainCover = TerrainCamoAtSpot(pSoldier, sSpot, pSoldier->pathing.bLevel);
	BOOLEAN fUnderAttack = AICheckSpotUnderAttack(pSoldier, pSoldier->sGridNo, FALSE);
	BOOLEAN fUnderSuccessfulAttack = AICheckSpotUnderAttack(pSoldier, pSoldier->sGridNo, TRUE);
	BOOLEAN fWeOutnumber = AICheckWeOutnumber(pSoldier, sClosestDisturbance);
	BOOLEAN fWeOutnumberSector = AICheckWeOutnumberSector(pSoldier);
	BOOLEAN fSectorAttack = SectorAttack(pSoldier->bTeam);
	BOOLEAN fSpecialRole = AISpecialRole(pSoldier);
	BOOLEAN fRushAttack = (pSoldier->RushAttackAdvance() || MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE));
	BOOLEAN fRetreat = pSoldier->RetreatActive();
	BOOLEAN fFlankingFriends = (CountFriendsFlankSameSpot(pSoldier, sClosestDisturbance) > 0);
	BOOLEAN fFriendsBlack = (CountFriendsBlack(pSoldier, sClosestDisturbance) > 0);
	BOOLEAN fSuccessfulAttack = AICheckSuccessfulAttack(pSoldier, TRUE);
	BOOLEAN fTakenLargeHit = pSoldier->TakenLargeHit();
	BOOLEAN fSeekEnemy = (pSoldier->aiData.bOrders == SEEKENEMY);
	BOOLEAN fCanAttackEnemy = CanAttackEnemy(pSoldier, ANIM_STAND, FALSE);
	BOOLEAN fInARoom = (InARoom(pSoldier->sGridNo, NULL) && bLevel == 0);
	BOOLEAN fInARoomSpot = (InARoom(sSpot, NULL) && bLevel == 0);
	BOOLEAN fWeAttack = WeAttack(pSoldier->bTeam);
	BOOLEAN fAggressive = AggressiveAI(pSoldier);
	INT8	bMorale = pSoldier->aiData.bAIMorale;	

	// abort seek if we see bomb
	if (FindBombNearby(pSoldier, sSpot, BOMB_DETECTION_RANGE))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("found bomb! abort!"));
		return TRUE;
	}

	// abort if moving into red smoke
	if (RedSmokeDanger(sSpot, bLevel) &&
		!RedSmokeDanger(pSoldier->sGridNo, bLevel))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("moving into red smoke! abort!"));
		return TRUE;
	}

	// don't go into light at night
	if (!fRushAttack &&
		InLightAtNight(sSpot, bLevel) &&
		!InLightAtNight(pSoldier->sGridNo, bLevel) &&
		!InSmoke(sSpot, bLevel, FALSE) &&
		(fFlankingFriends || !fSeekEnemy) &&
		(!fFriendsBlack || !fSeekEnemy) &&
		(CorpseWarning(pSoldier, sSpot, bLevel) > 0 || !fSightCoverSpot))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("in light at night! abort!"));
		sDangerousSpot = sSpot;
		return TRUE;
	}

	// abort seeking when soldier sees fresh corpse
	if (!fRushAttack &&
		CorpseWarning(pSoldier, sSpot, bLevel) &&
		!InSmoke(sSpot, bLevel, FALSE) &&
		!fFriendsBlack &&
		(!fSeekEnemy || !fWeAttack || !fWeOutnumberSector || fSpecialRole || fInARoomSpot || bMorale < MORALE_FEARLESS) &&
		(fFlankingFriends || !fSeekEnemy || fInARoomSpot || EnemyCanAttackSpot(pSoldier, sSpot, bLevel)))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("fresh corpse! abort!"));

		if (!fSightCoverSpot || fInARoomSpot)
		{
			sDangerousSpot = sSpot;
		}
		return TRUE;
	}	

	// check if enemy can attack spot
	if (!fRushAttack &&
		//!fAggressive &&
		!InSmoke(sSpot, bLevel, FALSE) &&
		pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
		(!fSeekEnemy || fFlankingFriends) &&
		!TileIsOutOfBounds(sClosestDisturbance) &&
		PythSpacesAway(sSpot, sClosestDisturbance) <= (INT16)MAX_VISION_RANGE &&
		fSafeSpot &&
		!fFriendsBlack &&
		(!fSeekEnemy || !fWeAttack || !fWeOutnumberSector || fSpecialRole || fInARoomSpot) &&
		!fSightCoverSpot &&
		EnemyCanAttackSpot(pSoldier, sSpot, bLevel))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("enemy can attack spot! abort!"));
		return TRUE;
	}

	// abort if moving out of sight cover and can attack enemy
	if (!fRushAttack &&
		bAction == AI_ACTION_SEEK_OPPONENT &&
		!TileIsOutOfBounds(sClosestDisturbance) &&
		PythSpacesAway(sSpot, sClosestDisturbance) <= (INT16)MAX_VISION_RANGE &&
		//fSightCover &&
		fSafeSpot &&
		(AIRoleSniper(pSoldier) || AIRoleMachinegunner(pSoldier) || AIRoleMarksman(pSoldier) || AIRoleGLOperator(pSoldier) || AIRoleMortarOperator(pSoldier)) &&
		fCanAttackEnemy &&
		!fSightCoverSpot &&
		!(fProneSightCoverSpot && AnyCoverAtSpot(pSoldier, sSpot)))
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("moving out of sight cover, can attack enemy! abort!"));
		return TRUE;
	}

	return FALSE;
}

// needs prepared path before calling this function
BOOLEAN AbortPath(SOLDIERTYPE *pSoldier, INT8 bAction, INT32 sClosestDisturbance, INT8 bDisturbanceLevel, INT32& sDangerousSpot, INT32 &sLastSafeSpot)
{
	sDangerousSpot = NOWHERE;
	sLastSafeSpot = NOWHERE;

	if (!pSoldier)
	{
		return FALSE;
	}

	INT32	sOpponentGridNo;
	INT8	bOpponentLevel;
	INT32	sClosestOpponent = ClosestKnownOpponent(pSoldier, &sOpponentGridNo, &bOpponentLevel);

	if (TileIsOutOfBounds(sClosestDisturbance))
	{
		sClosestDisturbance = sClosestOpponent;
		bDisturbanceLevel = bOpponentLevel;
	}

	if(TileIsOutOfBounds(sClosestDisturbance))
	{
		return FALSE;
	}

	INT8 bLevel = pSoldier->pathing.bLevel;
	BOOLEAN fSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, FALSE);
	BOOLEAN fSightCoverUnlimited = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_STAND, TRUE);
	BOOLEAN fProneSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE);
	BOOLEAN fProneSightCoverUnlimited = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE);

	BOOLEAN fAnyCover = AnyCoverAtSpot(pSoldier, pSoldier->sGridNo);
	BOOLEAN fDangerousSpot = DangerousSpot(pSoldier);
	BOOLEAN fSafeSpot = SafeSpot(pSoldier);

	BOOLEAN fFlankingFriends = (CountFriendsFlankSameSpot(pSoldier, sClosestDisturbance) > 0);
	BOOLEAN fFriendsBlack = (CountFriendsBlack(pSoldier, sClosestDisturbance) > 0);
	BOOLEAN fSuccessfulAttack = AICheckSuccessfulAttack(pSoldier, TRUE);
	BOOLEAN fSeekEnemy = (pSoldier->aiData.bOrders == SEEKENEMY);
	BOOLEAN fInARoom = (InARoom(pSoldier->sGridNo, NULL) && bLevel == 0);
	BOOLEAN fWeOutnumberSector = AICheckWeOutnumberSector(pSoldier);
	BOOLEAN fSectorAttack = SectorAttack(pSoldier->bTeam);
	BOOLEAN fSpecialRole = AISpecialRole(pSoldier);
	BOOLEAN fWeAttack = WeAttack(pSoldier->bTeam);
	INT8	bMorale = pSoldier->aiData.bAIMorale;
	BOOLEAN fRushAttack = (pSoldier->RushAttackAdvance() || MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE));
	BOOLEAN fAggressive = AggressiveAI(pSoldier);

	INT16 sLoop;
	INT32 sCheckGridNo = pSoldier->sGridNo;	

	for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
	{
		sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc((UINT8)(pSoldier->pathing.usPathingData[sLoop])));

		// sevenfm: don't check fences
		if (IsJumpableFencePresentAtGridNo(sCheckGridNo))
		{
			continue;
		}

		// don't go into light at night (includes smoke check)
		if (!fRushAttack &&
			InLightAtNight(sCheckGridNo, bLevel) &&
			!InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) &&
			!InSmoke(sCheckGridNo, bLevel, FALSE) &&
			(fFlankingFriends || !fSeekEnemy) &&
			(!fFriendsBlack || !fSeekEnemy) &&
			(CorpseWarning(pSoldier, sCheckGridNo, bLevel) > 0 || !SightCoverAtSpot(pSoldier, sCheckGridNo, ANIM_STAND, FALSE)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("in light at night! abort!"));
			sDangerousSpot = sCheckGridNo;
			return TRUE;
		}

		// check for fresh corpses
		if (!fRushAttack &&
			CorpseWarning(pSoldier, sCheckGridNo, bLevel) &&
			!InSmoke(sCheckGridNo, pSoldier->pathing.bLevel, FALSE) &&
			!fFriendsBlack &&
			(!fSeekEnemy || !fWeAttack || !fWeOutnumberSector || fSpecialRole || InARoom(sCheckGridNo, NULL) && bLevel == 0 || bMorale < MORALE_FEARLESS) &&
			(fFlankingFriends || !fSeekEnemy || InARoom(sCheckGridNo, NULL) && bLevel == 0 || EnemyCanAttackSpot(pSoldier, sCheckGridNo, bLevel)))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("fresh corpse! abort!"));

			if (!SightCoverAtSpot(pSoldier, sCheckGridNo, ANIM_STAND, FALSE) || InARoom(sCheckGridNo, NULL) && bLevel == 0)
			{
				sDangerousSpot = sCheckGridNo;
			}
			return TRUE;
		}

		// check if enemy can attack spot
		if (!fRushAttack &&
			//!fAggressive &&
			!InSmoke(sCheckGridNo, pSoldier->pathing.bLevel, FALSE) &&
			pSoldier->aiData.bAIMorale < MORALE_FEARLESS &&
			(!fSeekEnemy || fFlankingFriends) &&
			!TileIsOutOfBounds(sClosestDisturbance) &&
			PythSpacesAway(sCheckGridNo, sClosestDisturbance) <= (INT16)MAX_VISION_RANGE &&
			fSafeSpot &&
			!fFriendsBlack &&
			(!fSeekEnemy || !fWeAttack || !fWeOutnumberSector || fSpecialRole || bMorale < MORALE_FEARLESS || InARoom(sCheckGridNo, NULL) && bLevel == 0) &&
			!SightCoverAtSpot(pSoldier, sCheckGridNo, ANIM_STAND, FALSE) &&
			EnemyCanAttackSpot(pSoldier, sCheckGridNo, bLevel))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("enemy can attack spot! abort!"));
			return TRUE;
		}

		if (SafeSpot(pSoldier, sCheckGridNo))
		{
			sLastSafeSpot = sCheckGridNo;
		}		
	}

	return FALSE;
}

UINT8 CountPathCorpses(SOLDIERTYPE *pSoldier)
{
	UINT8 ubCorpses = 0;

	if (!pSoldier)
	{
		return 0;
	}

	INT16 sLoop;
	INT32 sCheckGridNo = pSoldier->sGridNo;

	for (sLoop = pSoldier->pathing.usPathIndex; sLoop < pSoldier->pathing.usPathDataSize; sLoop++)
	{
		sCheckGridNo = NewGridNo(sCheckGridNo, DirectionInc((UINT8)(pSoldier->pathing.usPathingData[sLoop])));

		// check for fresh corpses
		if (CorpseWarning(pSoldier, sCheckGridNo, pSoldier->pathing.bLevel))
		{
			ubCorpses++;
		}
	}

	return ubCorpses;
}
