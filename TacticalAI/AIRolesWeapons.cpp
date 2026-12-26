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
#include "Feature/AIComplexity/AIComplexity.h"

INT8 OKToAttack(SOLDIERTYPE * pSoldier, int target)
{
	DebugAI( AI_MSG_INFO, pSoldier, String("---OKToAttack [%d] target %d", pSoldier->ubID, target));

	// can't shoot yourself
	if (target == pSoldier->sGridNo)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---NOSHOOT_MYSELF"));
		return(NOSHOOT_MYSELF);
	}

	if (WaterTooDeepForAttacks(pSoldier->sGridNo, pSoldier->pathing.bLevel))
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---NOSHOOT_WATER"));
		return(NOSHOOT_WATER);
	}

	// make sure a weapon is in hand (FEB.8 ADDITION: tossable items are also OK)
	if (!WeaponInHand(pSoldier))
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---no weapon in hand! NOSHOOT_NOWEAPON"));
		return(NOSHOOT_NOWEAPON);
	}

	// JUST PUT THIS IN ON JULY 13 TO TRY AND FIX OUT-OF-AMMO SITUATIONS

	if ( Item[pSoldier->inv[HANDPOS].usItem].usItemClass == IC_GUN)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---found gun in a hand"));

		if ( Item[pSoldier->inv[HANDPOS].usItem].cannon )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("---cannon"));

			// look for another tank shell ELSEWHERE IN INVENTORY
			if ( FindNonSmokeLaunchable( pSoldier, pSoldier->inv[HANDPOS].usItem ) == NO_SLOT )
			{
				DebugAI( AI_MSG_INFO, pSoldier, String("---NOSHOOT_NOLOAD"));
				return(NOSHOOT_NOLOAD);
			}
		}
		else if (pSoldier->inv[HANDPOS][0]->data.gun.ubGunShotsLeft == 0 || 
				!(pSoldier->inv[HANDPOS][0]->data.gun.ubGunState & GS_CARTRIDGE_IN_CHAMBER) ||
				(pSoldier->IsValidSecondHandShotForReloadingPurposes( ) && (pSoldier->inv[SECONDHANDPOS][0]->data.gun.ubGunShotsLeft == 0 || !(pSoldier->inv[SECONDHANDPOS][0]->data.gun.ubGunState & GS_CARTRIDGE_IN_CHAMBER))))
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("---NOSHOOT_NOAMMO"));
			return(NOSHOOT_NOAMMO);
		}
	}
	else if (Item[pSoldier->inv[HANDPOS].usItem].usItemClass == IC_LAUNCHER)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---launcher"));

		if ( FindNonSmokeLaunchable( pSoldier, pSoldier->inv[HANDPOS].usItem ) == NO_SLOT )
		{
			DebugAI( AI_MSG_INFO, pSoldier, String("---NOSHOOT_NOLOAD"));
			return(NOSHOOT_NOLOAD);
		}
	}

	DebugAI( AI_MSG_INFO, pSoldier, String("---return TRUE"));
	return(TRUE);
}

UINT8 SoldierDifficultyLevel( SOLDIERTYPE * pSoldier )
{
	INT8 bDifficultyBase;
	INT8 bDifficulty;

	DebugMsg(TOPIC_JA2AI,DBG_LEVEL_3,String("SoldierDifficultyLevel"));
	// difficulty modifier ranges from 0 to 100
	// and we want to end up with a number between 0 and 4 (4=hardest)
	// to a base of 1, divide by 34 to get a range from 1 to 3
	bDifficultyBase = 1 + ( CalcDifficultyModifier( pSoldier->ubSoldierClass ) / 34 );

	switch( pSoldier->ubSoldierClass )
	{
	case SOLDIER_CLASS_ADMINISTRATOR:
		bDifficulty = bDifficultyBase - 1;
		break;

	case SOLDIER_CLASS_ARMY:
		bDifficulty = bDifficultyBase;
		break;

	case SOLDIER_CLASS_ELITE:
		bDifficulty = bDifficultyBase + 1;
		break;

		// hard code militia;
	case SOLDIER_CLASS_GREEN_MILITIA:
		bDifficulty = 2;
		break;

	case SOLDIER_CLASS_REG_MILITIA:
		bDifficulty = 3;
		break;

	case SOLDIER_CLASS_ELITE_MILITIA:
		bDifficulty = 4;
		break;

	case SOLDIER_CLASS_ZOMBIE:
		bDifficulty = bDifficultyBase;
		break;

	default:
		if (pSoldier->bTeam == CREATURE_TEAM)
		{
			bDifficulty = bDifficultyBase + pSoldier->pathing.bLevel / 4;
		}
		else // civ...
		{
			bDifficulty = (bDifficultyBase + pSoldier->pathing.bLevel / 4) - 1;
		}
		break;

	}

	bDifficulty = max( bDifficulty, 0 );
	bDifficulty = min( bDifficulty, 4 );

	return( (UINT8) bDifficulty );
}

INT32 RangeChangeDesire( SOLDIERTYPE * pSoldier )
{
	INT32 iRangeFactorMultiplier;

	iRangeFactorMultiplier = max(pSoldier->aiData.bAIMorale - 1, 0);

	// sevenfm: retreat
	if( pSoldier->RetreatActive())
	{
		return 0;
	}

	// civilians only run away
	if( pSoldier->aiData.bNeutral )
	{
		return 0;
	}

	INT8 bBonus = 0;
	// sevenfm: if we have no weapons, try to get closer to enemy
	if ( !AICheckHasGun(pSoldier) || pSoldier->RushAttackAdvance() )
	{
		bBonus = 2;
	}
	// bonus if weapon range is short
	else if (GuySawEnemy(pSoldier, SEEN_LAST_TURN) && AICheckShortWeaponRange(pSoldier) && !AISpecialRole(pSoldier) || pSoldier->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE])
	{
		bBonus = 1;
	}

	switch (pSoldier->aiData.bAttitude)
	{
	//case DEFENSIVE:		iRangeFactorMultiplier +=	max(-1, bBonus); break;
	case DEFENSIVE:		iRangeFactorMultiplier +=	max(0, bBonus); break;
	case BRAVESOLO:		iRangeFactorMultiplier +=	max(2, bBonus); break;
	case BRAVEAID:		iRangeFactorMultiplier +=	max(2, bBonus); break;
	case CUNNINGSOLO:	iRangeFactorMultiplier +=	max(0, bBonus); break;
	case CUNNINGAID:	iRangeFactorMultiplier +=	max(0, bBonus); break;
	case ATTACKSLAYONLY:
	case AGGRESSIVE:	iRangeFactorMultiplier +=	max(1, bBonus); break;
	}

	if ( (pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->bTeam != ENEMY_TEAM) &&
		gTacticalStatus.bConsNumTurnsWeHaventSeenButEnemyDoes > 0 )
	{
		iRangeFactorMultiplier += gTacticalStatus.bConsNumTurnsWeHaventSeenButEnemyDoes;
	}
	
	return iRangeFactorMultiplier;
}

BOOLEAN AISpecialRole(SOLDIERTYPE *pSoldier)
{
	if (AIRoleSniper(pSoldier) || 
		AIRoleMachinegunner(pSoldier) || 
		AIRoleMortarOperator(pSoldier) || 
		AIRoleRadioOperator(pSoldier) || 
		AIRoleCommander(pSoldier) || 
		AIRoleGLOperator(pSoldier) ||
		AIRoleDoctor(pSoldier))
		return TRUE;

	return FALSE;
}

BOOLEAN AggressiveAI(SOLDIERTYPE *pSoldier)
{
	if (pSoldier->aiData.bOrders == STATIONARY ||
		AISpecialRole(pSoldier) ||
		AIGunRange(pSoldier) > TACTICAL_RANGE ||
		AICheckUnderground() ||
		InARoom(pSoldier->sGridNo) && pSoldier->aiData.bOrders != SEEKENEMY ||
		pSoldier->RushAttackActive())
		return FALSE;

	return FALSE;
}

UINT8 CanAttackEnemy(SOLDIERTYPE *pSoldier, INT8 bStance, BOOLEAN fExactSight)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT8		bKnowledge;
	INT32		sThreatLoc;
	INT8		bThreatLevel;
	BOOLEAN		fStandingLOS;
	BOOLEAN		fMaxLOS;
	BOOLEAN		fUnlimitedLOS;
	BOOLEAN		fSeenRecently;
	UINT8		ubCTGT;
	INT16		sDistance;
	UINT16		usTrueState;

	UINT8	ubMovementCost;
	INT32	sTempGridNo;
	UINT8	ubDirection;

	if(!AICheckHasGun(pSoldier))
	{
		return FALSE;
	}	

	// loop through all the enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		bKnowledge = Knowledge(pSoldier, pOpponent->ubID);

		// check knowledge
		if (bKnowledge == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		sDistance = PythSpacesAway(pSoldier->sGridNo, sThreatLoc);

		/*if (sDistance > MAX_VISION_RANGE)
		{
			continue;
		}*/

		// check sight from standing stance
		usTrueState = pSoldier->usAnimState;
		pSoldier->usAnimState = STANDING;

		fStandingLOS = LOS_Virtual(pSoldier, sThreatLoc, bThreatLevel, bStance, LOS_READY, CALC_FROM_ALL_DIRS);
		// also check adjacent tiles
		if (!fStandingLOS && !fExactSight)
		{
			for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
			{
				sTempGridNo = NewGridNo(sThreatLoc, DirectionInc(ubDirection));

				if (sTempGridNo != sThreatLoc)
				{
					ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bThreatLevel];
					if (ubMovementCost < TRAVELCOST_BLOCKED)
					{
						fStandingLOS = LOS_Virtual(pSoldier, sTempGridNo, bThreatLevel, bStance, LOS_NORMAL, CALC_FROM_ALL_DIRS);
						if (fStandingLOS)
							break;
					}
				}
			}
		}

		fMaxLOS = LOS_Virtual(pSoldier, sThreatLoc, bThreatLevel, bStance, LOS_NORMAL, MAX_VISION_RANGE);
		// also check adjacent tiles
		if (!fMaxLOS && !fExactSight)
		{
			for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
			{
				sTempGridNo = NewGridNo(sThreatLoc, DirectionInc(ubDirection));

				if (sTempGridNo != sThreatLoc)
				{
					ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bThreatLevel];
					if (ubMovementCost < TRAVELCOST_BLOCKED)
					{
						fMaxLOS = LOS_Virtual(pSoldier, sTempGridNo, bThreatLevel, bStance, LOS_NORMAL, MAX_VISION_RANGE);
						if (fMaxLOS)
							break;
					}
				}
			}
		}
		pSoldier->usAnimState = usTrueState;

		fUnlimitedLOS = LOS_Virtual(pSoldier, sThreatLoc, bThreatLevel, bStance, LOS_NORMAL, NO_DISTANCE_LIMIT);
		// also check adjacent tiles
		if (!fUnlimitedLOS && !fExactSight)
		{
			for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
			{
				sTempGridNo = NewGridNo(sThreatLoc, DirectionInc(ubDirection));

				if (sTempGridNo != sThreatLoc)
				{
					ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bThreatLevel];
					if (ubMovementCost < TRAVELCOST_BLOCKED)
					{
						fUnlimitedLOS = LOS_Virtual(pSoldier, sTempGridNo, bThreatLevel, bStance, LOS_NORMAL, NO_DISTANCE_LIMIT);
						if (fUnlimitedLOS)
							break;
					}
				}
			}
		}

		// AI CTGT is checked from standing stance
		ubCTGT = AISoldierToLocationChanceToGetThrough(pSoldier, sThreatLoc, bThreatLevel, 3);

		fSeenRecently = FALSE;
		if (bKnowledge >= SEEN_CURRENTLY && bKnowledge <= SEEN_3_TURNS_AGO)
		{
			fSeenRecently = TRUE;
		}

		// check if we can attack this enemy
		if ((fStandingLOS || fSeenRecently) && AIGunRange(pSoldier) >= sDistance ||
			(fMaxLOS || fSeenRecently || ubCTGT > 25 || fUnlimitedLOS && sDistance <= (INT16)MAX_VISION_RANGE) && AIGunAutofireCapable(pSoldier) && (INT16)(AIGunRange(pSoldier) + DAY_VISION_RANGE / 2) >= sDistance ||
			ubCTGT > 0 && (pOpponent->ubPreviousAttackerID == pSoldier->ubID || pOpponent->ubNextToPreviousAttackerID == pSoldier->ubID) && (INT16)AIGunRange(pSoldier) >= sDistance)
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN AIRoleSniper(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if( !SoldierAI(pSoldier) )
	{
		return FALSE;
	}

	if ((AIGunRange(pSoldier) > DAY_VISION_RANGE || AICheckHasWeaponOfType(pSoldier, GUN_SN_RIFLE)) &&
		AIGunScoped(pSoldier) &&
		pSoldier->stats.bMarksmanship > 90 &&
		HAS_SKILL_TRAIT(pSoldier, SNIPER_NT))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleMarksman(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if( !SoldierAI(pSoldier) )
	{
		return FALSE;
	}

	if( !AICheckHasGun(pSoldier) )
	{
		return FALSE;
	}

	if( AIGunType(pSoldier) != GUN_SN_RIFLE && 
		AIGunType(pSoldier) != GUN_RIFLE &&
		AIGunType(pSoldier) != GUN_AS_RIFLE )
	{
		return FALSE;
	}

	if( AIGunRange(pSoldier) > DAY_VISION_RANGE * 3 / 4 &&
		(AIGunScoped(pSoldier) || 
		pSoldier->stats.bMarksmanship > 90 || 
		HAS_SKILL_TRAIT(pSoldier, SNIPER_NT) ||
		AIGunType(pSoldier) == GUN_RIFLE && HAS_SKILL_TRAIT(pSoldier, RANGER_NT)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleRadioOperator(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if( !SoldierAI(pSoldier) )
	{
		return FALSE;
	}

	if( pSoldier->CanUseRadio(FALSE) )
		return TRUE;

	return FALSE;
}

BOOLEAN AIRoleMedic(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if( !SoldierAI(pSoldier) )
	{
		return FALSE;
	}

	if (HAS_SKILL_TRAIT(pSoldier, DOCTOR_NT) && 
		pSoldier->CanMedicAI())
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleDoctor(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if (!SoldierAI(pSoldier))
	{
		return FALSE;
	}

	if (NUM_SKILL_TRAITS(pSoldier, DOCTOR_NT) > 1 && pSoldier->CanMedicAI())
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleRPGOperator(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	INT8 bPocket = FindRocketLauncher(pSoldier);
	if (bPocket != NO_SLOT && (EnoughAmmo(pSoldier, FALSE, bPocket) || FindLaunchable(pSoldier, bPocket) != NO_SLOT))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleMortarOperator(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	if ( pSoldier->HasMortar(TRUE) )
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleGLOperator(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	// find GL
	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_LAUNCHER);

	if(bWeaponIn != NO_SLOT && 
		(EnoughAmmo(pSoldier, FALSE, bWeaponIn) || FindAmmoToReload(pSoldier, bWeaponIn, NO_SLOT) != NO_SLOT))
	{
		return TRUE;
	}

	// check for attached GL
	INT8 bGunSlot = FindAIUsableObjClass(pSoldier, IC_GUN);
	INT8 bRealWeaponMode = pSoldier->bWeaponMode;
	pSoldier->bWeaponMode = WM_ATTACHED_GL;		// So that EnoughAmmo will check for a grenade not a bullet
	if (bGunSlot != NO_SLOT &&
		IsGrenadeLauncherAttached(&pSoldier->inv[bGunSlot]) &&
		(EnoughAmmo(pSoldier, FALSE, bGunSlot) || FindAmmoToReload(pSoldier, bGunSlot, NO_SLOT) != NO_SLOT))
	{
		pSoldier->bWeaponMode = bRealWeaponMode;
		return TRUE;
	}
	pSoldier->bWeaponMode = bRealWeaponMode;

	return FALSE;
}

BOOLEAN AIRoleOfficer(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	if (HAS_SKILL_TRAIT(pSoldier, SQUADLEADER_NT))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleCommander(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	if (NUM_SKILL_TRAITS(pSoldier, SQUADLEADER_NT) > 1)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleMachinegunner(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	if (AIGunType(pSoldier) == GUN_LMG && 
		AIGunRange(pSoldier) >= TACTICAL_RANGE)
	{
		return TRUE;
	}
	return FALSE;
}

BOOLEAN AIRoleSuppress(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	if (AISpecialRole(pSoldier))
	{
		return FALSE;
	}

	if ((AIGunType(pSoldier) == GUN_SMG || AIGunType(pSoldier) == GUN_AS_RIFLE) &&
		AIGunMagSize(pSoldier) >= 30 &&
		AIGunRange(pSoldier) >= TACTICAL_RANGE / 2 &&
		AIGunExtraAmmo(pSoldier))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AIRoleCQB(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);
	CHECKF(SoldierAI(pSoldier));

	if (AISpecialRole(pSoldier))
	{
		return FALSE;
	}

	if ((AIGunType(pSoldier) == GUN_SMG) && AIGunRange(pSoldier) < TACTICAL_RANGE / 2 || 
		AIGunType(pSoldier) == GUN_M_PISTOL ||
		AIGunType(pSoldier) == GUN_PISTOL ||
		AIGunType(pSoldier) == GUN_SHOTGUN)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckHasKey(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	// do we carry a key?
	for (int ubLoop = 0; ubLoop < NUM_KEYS; ++ubLoop)
	{
		if (SoldierHasKey(pSoldier, ubLoop))
			return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckHasTNT(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if (FindTNT(pSoldier) != NO_SLOT)
		return TRUE;

	return FALSE;
}

BOOLEAN AIGunInHandScoped(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	if( UsingNewCTHSystem() == false && IsScoped(&pSoldier->inv[HANDPOS]) )
	{
		return TRUE;
	}

	if( UsingNewCTHSystem() == true && NCTHIsScoped(&pSoldier->inv[HANDPOS]) )
	{
		return TRUE;
	}
	return FALSE;
}

BOOLEAN AIGunExtraAmmo(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);
	if (bWeaponIn != NO_SLOT && 
		pSoldier->inv[bWeaponIn].exists() &&
		FindAmmoToReload(pSoldier, bWeaponIn, NO_SLOT) != NO_SLOT)
	{
		return TRUE;
	}

	return FALSE;
}

// check if gun that AI can use is scoped
BOOLEAN AIGunScoped(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		if( UsingNewCTHSystem() )
		{
			return NCTHIsScoped(&pSoldier->inv[bWeaponIn]);
		}
		else
		{
			return IsScoped(&pSoldier->inv[bWeaponIn]);
		}
	}

	return FALSE;
}

// return range for the AI gun in tiles
UINT16 AIGunRange(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return GunRange(&pSoldier->inv[bWeaponIn], pSoldier) /  CELL_X_SIZE;
	}

	return 0;
}

UINT16 AIGunMagSize(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return GetMagSize(&pSoldier->inv[bWeaponIn]);
	}

	return 0;
}

UINT16 AIGunClass(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return Weapon[pSoldier->inv[bWeaponIn].usItem].ubWeaponClass;
	}

	return 0;
}

UINT16 AIGunType(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return Weapon[pSoldier->inv[bWeaponIn].usItem].ubWeaponType;
	}

	return 0;
}

// use soldier AI - merc bodytype, no robots/tanks/boxers/etc
BOOLEAN SoldierAI( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	//if( pSoldier->bTeam != ENEMY_TEAM && pSoldier->bTeam != MILITIA_TEAM )
	//return FALSE;

	if (pSoldier->IsCivilian())
		return FALSE;

	if (!pSoldier->IsMercBodyType())
		return FALSE;

	if (pSoldier->aiData.bNeutral)
		return FALSE;

	if (pSoldier->IsBoxer())
		return FALSE;

	if (pSoldier->IsTank())
		return FALSE;

	if (pSoldier->IsVehicle())
		return FALSE;

	if (pSoldier->IsRobot())
		return FALSE;

	/*if ((PTR_CIVILIAN && (pSoldier->ubCivilianGroup == NON_CIV_GROUP ||
		(pSoldier->aiData.bNeutral && gTacticalStatus.fCivGroupHostile[pSoldier->ubCivilianGroup] == CIV_GROUP_NEUTRAL) ||
		(pSoldier->ubBodyType >= FATCIV && pSoldier->ubBodyType <= CRIPPLECIV))))
		return FALSE;*/

	return TRUE;
}

BOOLEAN VeteranAI( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	if( !SoldierAI(pSoldier) )
		return FALSE;

	if( pSoldier->bTeam != ENEMY_TEAM )
		return FALSE;

	return TRUE;

	/*switch ( pSoldier->ubSoldierClass )
	{	
	case SOLDIER_CLASS_REG_MILITIA: 
	case SOLDIER_CLASS_ELITE_MILITIA:
	case SOLDIER_CLASS_ARMY:
	case SOLDIER_CLASS_ELITE:           
		return TRUE;
	case SOLDIER_CLASS_GREEN_MILITIA:
	case SOLDIER_CLASS_ADMINISTRATOR:
		return FALSE;
	}

	return FALSE;*/
}

BOOLEAN EliteAI( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	if( !SoldierAI(pSoldier) )
		return FALSE;

	if( pSoldier->bTeam != ENEMY_TEAM )
		return FALSE;

	if (pSoldier->ubSoldierClass != SOLDIER_CLASS_ELITE)
		return FALSE;

	return TRUE;

	/*switch ( pSoldier->ubSoldierClass )
	{	
	case SOLDIER_CLASS_ELITE_MILITIA:	
	case SOLDIER_CLASS_ELITE:           
		return TRUE;
	case SOLDIER_CLASS_GREEN_MILITIA:
	case SOLDIER_CLASS_REG_MILITIA: 
	case SOLDIER_CLASS_ADMINISTRATOR:
	case SOLDIER_CLASS_ARMY:
		return FALSE;
	}

	return TRUE;*/
}

INT16 AIGunMinAPsToShoot(SOLDIERTYPE *pSoldier, BOOLEAN fRaiseCost)
{
	CHECKF(pSoldier);

	INT16 sShootAP = 0;
	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);	

	if (bWeaponIn != NO_SLOT)
	{
		// temporarily move to handpos to call MinAPsToAttack
		if (bWeaponIn != HANDPOS)
		{
			RearrangePocket(pSoldier, HANDPOS, bWeaponIn, TEMPORARILY);
		}

		//sShootAP = MinAPsToAttack(pSoldier, pSoldier->sLastTarget, ADDTURNCOST, 0, bWeaponIn != HANDPOS ? TRUE: FALSE);
		sShootAP = MinAPsToAttack(pSoldier, pSoldier->sLastTarget, ADDTURNCOST, 0, fRaiseCost);

		// return to original position
		if (bWeaponIn != HANDPOS)
		{
			RearrangePocket(pSoldier, HANDPOS, bWeaponIn, TEMPORARILY);
		}
	}	

	return sShootAP;
}

UINT8 AIEstimateCTH(SOLDIERTYPE *pSoldier, SOLDIERTYPE *pTarget, INT32 sMySpot, INT32 sHisSpot, BOOLEAN fMovementPenalty)
{
	INT16 sCTH;

	CHECKF(pSoldier);
	CHECKF(pTarget);

	if (TileIsOutOfBounds(sMySpot) || TileIsOutOfBounds(sHisSpot))
	{
		return 0;
	}

	UINT16 usGunRange = max(100, AIGunRange(pSoldier) * CELL_X_SIZE);
	INT16 sDistance = PythSpacesAway(sMySpot, sHisSpot);
	INT32 iRange = GetRangeInCellCoordsFromGridNoDiff(sMySpot, sHisSpot);
	FLOAT fScopeMagFactor = AIGunScopeMagFactor(pSoldier);	
	//UINT16 usSightDistance = usDistance - usDistance * fScopeMagFactor / 20;	
	UINT16 usSightDistance = (UINT16)(sDistance / fScopeMagFactor);
	INT16 sDistanceVisible = AIMaxDistanceVisible(pSoldier, sHisSpot, pTarget->pathing.bLevel);

	// basic CTH is roughly equal to soldier's effective marksmanship
	sCTH = EffectiveMarksmanship(pSoldier);
	// modify chance to hit by morale
	sCTH += GetMoraleModifier( pSoldier );
	// penalize marksmanship for fatigue
	sCTH -= GetSkillCheckPenaltyForFatigue( pSoldier, sCTH );

	// add bonus for same target
	if (sHisSpot == pSoldier->sLastTarget)
	{
		sCTH += AIM_BONUS_SAME_TARGET;
	}

	if (pSoldier->pathing.bLevel > pTarget->pathing.bLevel)
	{
		sCTH += 10;
	}
	else if (pTarget->pathing.bLevel > pSoldier->pathing.bLevel)
	{
		sCTH -= 10;
	}

	// add bonus from skill
	sCTH += NUM_SKILL_TRAITS( pSoldier, SNIPER_NT ) * 10;

	// bonus/penalty from effective sight distance different from NORMAL_RANGE - 3% per tile
	//if( usSightDistance > NORMAL_RANGE )
	//{
	sCTH -= (INT16)(gGameExternalOptions.dBaseTilePenalty * (usSightDistance - NORMAL_RANGE));
	//}

	// base range penalty 1%/tile
	if (iRange > gGameExternalOptions.usNormalRange)
	{
		sCTH -= min(100, (iRange - gGameExternalOptions.usNormalRange) / CELL_X_SIZE);
	}

	// out of weapon range penalty
	if( iRange > usGunRange )
	{
		sCTH -= min(50, 2 * (iRange - usGunRange) / CELL_X_SIZE);
		// use square law
		sCTH = sCTH * usGunRange * usGunRange / (iRange * iRange);
	}

	// visibility penalty
	if (sDistance > sDistanceVisible && sDistanceVisible > 0)
	{
		sCTH -= min(gGameExternalOptions.iPenaltyShootUnSeen, gGameExternalOptions.iPenaltyShootUnSeen * (sDistance - sDistanceVisible) / sDistanceVisible);
	}

	// movement penalty
	if (!UsingNewCTHSystem() && 
		gGameExternalOptions.fDirectionalPenalty && 
		fMovementPenalty)
	{
		INT16 sDistanceMoved = 0;
		FLOAT dPenaltyCoeff = 0.0;
		UINT8 ubMoveDist;
		INT32 iPenalty = 0;
		INT32 iLongRange = CELL_X_SIZE * TACTICAL_RANGE;

		MovementPenaltyDir(pSoldier, pTarget, sDistanceMoved, dPenaltyCoeff);

		//ubMoveDist = min(sDistanceMoved, pTarget->bTilesMoved / 2);
		ubMoveDist = (UINT8)sDistanceMoved;

		if (ubMoveDist > 0)
		{
			// calculate base penalty from distance moved
			for (UINT8 cnt = 1; cnt <= ubMoveDist; cnt++)
			{
				// added penalty value is reduced when the distance from the starting point increases
				iPenalty += max(1, 32 / (1 + cnt));
			}

			//sevenfm: apply directional penalty				
			iPenalty = (INT32)(iPenalty * dPenaltyCoeff);

			// sevenfm: reduce penalty at close range
			if (iRange < iLongRange)
			{
				iPenalty = iPenalty * iRange / iLongRange;
			}
			else if (iRange > iLongRange)
			{
				iPenalty = iPenalty * iLongRange / iRange;
			}

			sCTH -= iPenalty;
		}
	}

	// check limits
	sCTH = max(1, sCTH);
	sCTH = min(100, sCTH);

	return (UINT8)sCTH;
}

// try to estimate possible suppression value from attack
UINT8 AIEstimateSuppression( SOLDIERTYPE *pSoldier, SOLDIERTYPE *pOpponent, INT16 sAP )
{
	CHECKF(pSoldier);
	CHECKF(pOpponent);

	// no suppression for zombies!
	if(pOpponent->IsZombie())
	{
		return 0;
	}
	
	// no suppression for creatures, tanks, vehicles and robots
	if( pOpponent->bTeam == CREATURE_TEAM ||
		TANK( pOpponent ) ||
		AM_A_ROBOT( pOpponent ) ||
		pOpponent->IsVehicle() )
	{
		return 0;
	}

	INT16 sMinAPsToAttack = (UINT8)MinAPsToAttack( pSoldier, pOpponent->sGridNo, ADDTURNCOST, 0, TRUE);

	// no suppression if there is no line of fire
	if( !LOS_Location(pSoldier->sGridNo, pSoldier->pathing.bLevel, pOpponent->sGridNo, pOpponent->pathing.bLevel, NO_DISTANCE_LIMIT) )
	{
		return 0;
	}

	if( sMinAPsToAttack >= sAP )
	{
		return 0;
	}

	if(!AIGunAutofireCapable(pSoldier))
	{
		return 0;
	}

	UINT16 usGunRange = AIGunRange(pSoldier) * CELL_X_SIZE;

	if( usGunRange == 0 )
	{
		return 0;
	}
	UINT16 usRange = PythSpacesAway(pSoldier->sGridNo, pOpponent->sGridNo) * CELL_X_SIZE;

	// estimate possible suppression points as remaining APs
	// take into account possible 100 AP system
	UINT8 ubSuppression = min( AIGunAmmo(pSoldier), 25 * (sAP - sMinAPsToAttack) / APBPConstants[AP_MAXIMUM] );

	// modify by suppression effectiveness value
	ubSuppression = ubSuppression * AISuppressionEffectiveness() / 100;

	// suppression effectiveness is reduced with distance
	if( usRange > usGunRange )
	{
		ubSuppression = ubSuppression * usGunRange * usGunRange / (usRange * usRange);
	}

	// suppression effectiveness is reduced with distance
	if( usRange > 100 )
	{
		ubSuppression = ubSuppression * 100 / usRange;
	}

	// modify by opponent's shock
	ubSuppression = ubSuppression * 100 / (100 + pOpponent->ShockLevelPercent());

	return ubSuppression;
}

FLOAT AIGunScopeMagFactor(SOLDIERTYPE *pSoldier)
{
	if( !pSoldier )
	{
		return 1.0f;
	}
	
	OBJECTTYPE *pObj;
	FLOAT BestFactor = 1.0;
	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT)
	{
		pObj = &pSoldier->inv[bWeaponIn];

		if (pObj->exists())
		{
			BestFactor = Item[pObj->usItem].scopemagfactor;

			for (attachmentList::iterator iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
			{
				if (iter->exists())
				{
					BestFactor = max(BestFactor, Item[iter->usItem].scopemagfactor);
				}
			}
		}
	}

	return( BestFactor );
}

UINT16 AIGunAmmo(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass( pSoldier, IC_GUN );

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return pSoldier->inv[bWeaponIn][0]->data.gun.ubGunShotsLeft;
	}

	return 0;
}

BOOLEAN AIGunAutofireCapable(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass( pSoldier, IC_GUN );

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return IsGunAutofireCapable( &pSoldier->inv[bWeaponIn] );
	}

	return FALSE;
}

UINT8 AIGunDeadliness(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return Weapon[ pSoldier->inv[bWeaponIn].usItem ].ubDeadliness;
	}

	return 0;
}

INT16 AIGunStatus(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	INT8 bWeaponIn = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bWeaponIn != NO_SLOT && pSoldier->inv[bWeaponIn].exists())
	{
		return pSoldier->inv[bWeaponIn][0]->data.objectStatus;
	}

	return 0;
}

// sevenfm_AI: route complex-AI gating through dynamic complexity controller (levels 1..3 = TRUE, level 0 = FALSE)
BOOLEAN AllowComplexAI(SOLDIERTYPE *pSoldier)
{
	return AIComplexity::AllowComplexBehavior(pSoldier);
}

UINT8 AISuppressionEffectiveness(void)
{
	if (gGameExternalOptions.ubMaxSuppressionShock == 0 || gGameExternalOptions.usSuppressionShockEffect == 0)
		return 0;

	return min(255, gGameExternalOptions.sSuppressionEffectiveness);
}

INT16 AICalcActionPoints( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);
	
	INT16 sAP;
	INT16 sPoints;
	INT16 sMinPoints;
	INT16 sCarriedPoints;

	sPoints = pSoldier->CalcActionPoints();
	sMinPoints = min(sPoints, pSoldier->CalcMinActionPoints(sPoints));
	sCarriedPoints = min(pSoldier->bActionPoints, APBPConstants[MAX_AP_CARRIED]);

	sAP = max(sCarriedPoints + sPoints, sMinPoints);
	sAP = max(sAP, APBPConstants[AP_MIN_LIMIT]);

	return sAP;
}

BOOLEAN AICheckIsBandaged( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	if( pSoldier->ubServiceCount > 0 )
	{
		return TRUE;
	}

	// check closest medic
	// disabled because of bug
	/*UINT8 ubMedic = GetClosestMedicSoldierID( pSoldier, 1, pSoldier->bTeam );
	INT32 sNextGridNo;
	if( ubMedic != NOBODY && MercPtrs[ubMedic]->aiData.bLastAction == AI_ACTION_DOCTOR && 
		(MercPtrs[ubMedic]->usAnimState == GIVING_AID) || (MercPtrs[ubMedic]->usAnimState == GIVING_AID_PRN ) )
	{
		sNextGridNo = NewGridNo( MercPtrs[ubMedic]->sGridNo, DirectionInc( MercPtrs[ubMedic]->ubDirection ) );
		if( pSoldier->sGridNo == sNextGridNo )
		{
			return TRUE;
		}		
	}*/

	return FALSE;
}

BOOLEAN AICheckHasWeaponOfType( SOLDIERTYPE *pSoldier, UINT8 ubWeaponType )
{
	CHECKF(pSoldier);

	INT8 invsize = (INT8)pSoldier->inv.size( );
	for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop )
	{
		if( pSoldier->inv[bLoop].exists( ) && 
			Item[pSoldier->inv[bLoop].usItem].usItemClass == IC_GUN && 
			Weapon[Item[pSoldier->inv[bLoop].usItem].ubClassIndex].ubWeaponType == ubWeaponType)
		{
			return TRUE;
		}
	}

	return FALSE;

}

BOOLEAN AICheckHasFlamethrowerInHands(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	//INT8 invsize = (INT8)pSoldier->inv.size();
	for (INT8 bLoop = HANDPOS; bLoop <= SECONDHANDPOS; bLoop++)
	{
		if (pSoldier->inv[bLoop].exists() &&
			Item[pSoldier->inv[bLoop].usItem].usItemClass == IC_GUN)
		{
			if (pSoldier->inv[bLoop].usItem == FLAMETHROWER ||
				(AmmoTypes[pSoldier->inv[bLoop][0]->data.gun.ubGunAmmoType].ammoflag & AMMOFLAG_FLAME))
			{
				return TRUE;
			}

			// sevenfm_AI: also check attached underbarrel weapons loaded with flame ammo
			for (attachmentList::iterator iter = pSoldier->inv[bLoop][0]->attachments.begin(); iter != pSoldier->inv[bLoop][0]->attachments.end(); ++iter)
			{
				if (iter->exists() && Item[iter->usItem].usItemClass == IC_GUN &&
					(iter->usItem == FLAMETHROWER || (AmmoTypes[(*iter)[0]->data.gun.ubGunAmmoType].ammoflag & AMMOFLAG_FLAME)))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN AICheckSuccessfulAttack( SOLDIERTYPE *pSoldier, BOOLEAN fGroup )
{
	CHECKF(pSoldier);

	if (pSoldier->LastAttackHit() && pSoldier->sLastTarget != NOWHERE || pSoldier->usSoldierFlagMask2 & SOLDIER_SUCCESSFUL_ATTACK)
	{
		return TRUE;
	}
	if (pSoldier->LastTargetCollapsed() || pSoldier->LastTargetSuppressed())
	{
		return TRUE;
	}
	// sevenfm_AI: early-exit queries
	if( fGroup && AIQuery::HasFriendsLastAttackHit(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE / 4) )
	{
		return TRUE;
	}

	INT32 sClosestOpponent = ClosestKnownOpponent( pSoldier, NULL, NULL );
	if( fGroup && 
		!TileIsOutOfBounds(sClosestOpponent) && 
		AIQuery::HasFriendsLastAttackHit(pSoldier, sClosestOpponent, TACTICAL_RANGE) )
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckHasGun( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	if( FindAIUsableObjClass( pSoldier, IC_GUN ) != NO_SLOT )
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckShortWeaponRange( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	if (!AICheckHasGun(pSoldier))
	{
		return TRUE;
	}

	// less aggressive squadleader/radio operator etc
	/*if (AISpecialRole(pSoldier))
	{
		return FALSE;
	}*/

	if (AIGunRange(pSoldier) < TACTICAL_RANGE / 2)
	{
		return TRUE;
	}

	return FALSE;
}

INT8 AIEstimateInterruptLevel( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	if (!pSoldier->CanInterrupt())
		return 0;

	INT8 bLevel = CalcInterruptDuelPts(pSoldier, NOBODY, FALSE, FALSE);

	if (bLevel == NO_INTERRUPT)
		bLevel = 0;

	return bLevel;
}

INT8 FindMaxEnemyInterruptLevel( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT8 blevel, UINT8 ubDistance )
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;
	INT8		bMaxInterruptLevel = 0;
	INT8		bInterruptLevel;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	UINT8 ubNum = 0;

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

		if(pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		// check personal/public knowledge
		if( Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN )
		{
			continue;
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		iThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		// if for some reason known location is bad - skip
		if( TileIsOutOfBounds(sThreatLoc) )
		{
			continue;
		}

		// check distance
		if( PythSpacesAway(sThreatLoc, sGridNo ) > ubDistance )
		{
			continue;
		}

		// check level
		if( iThreatLevel != blevel )
		{
			continue;
		}

		bInterruptLevel = AIEstimateInterruptLevel(pOpponent);
		if( bInterruptLevel > bMaxInterruptLevel )
		{
			bMaxInterruptLevel = bInterruptLevel;
		}
	}

	return bMaxInterruptLevel;
}

// try to estimate attack percent depending on distance
// use number of enemies this soldier has seen recently
UINT8 AIEstimateAttackWeight(SOLDIERTYPE *pAttacker, INT32 sAttackerSpot, SOLDIERTYPE *pMe, INT32 sMySpot)
{
	CHECKF(pAttacker);
	// sevenfm_AI: validate pMe and fix UINT8 ubTotalWeight overflow, unused sMySpot, and melee integer division
	CHECKF(pMe);
	CHECKF(!TileIsOutOfBounds(sAttackerSpot));

	UINT8	ubTeamLoop;
	UINT8	ubIDLoop;
	INT16	sDistance;
	UINT32	uiWeight;
	UINT32	uiMyWeight = 100;
	UINT32	uiTotalWeight = 0;
	UINT32	uiAttackWeight = 100;
	INT32	sTargetSpot;
	INT8	bTargetLevel;
	SOLDIERTYPE *pTarget;
	INT32	sCloseDistance = max(1, (INT32)(TACTICAL_RANGE / 4));
	BOOLEAN	fAttackerHasGun = AICheckHasGun(pAttacker);

	// find number of seen enemies
	// for each seen enemy, calculate his weight depending on distance
	for( ubTeamLoop = 0; ubTeamLoop < MAXTEAMS; ubTeamLoop++ )
	{
		if( !gTacticalStatus.Team[ubTeamLoop].bTeamActive )
			continue;

		if( gTacticalStatus.Team[ ubTeamLoop ].bSide != pAttacker->bSide )
		{
			// consider guys in this team, which isn't on our side
			for( ubIDLoop = gTacticalStatus.Team[ ubTeamLoop ].bFirstID; ubIDLoop <= gTacticalStatus.Team[ ubTeamLoop ].bLastID; ubIDLoop++ )
			{
				pTarget = MercPtrs[ubIDLoop];
				// if this enemy is seen recently or it is checked enemy
				if (pTarget &&
					pTarget->bActive &&
					ValidOpponent(pAttacker, pTarget) &&
					Knowledge(pAttacker, pTarget->ubID) != NOT_HEARD_OR_SEEN)
				{
					// find enemy spot and level (use evaluated sMySpot for pMe)
					if (pTarget->ubID == pMe->ubID && !TileIsOutOfBounds(sMySpot))
					{
						sTargetSpot = sMySpot;
						bTargetLevel = pMe->pathing.bLevel;
					}
					else
					{
						sTargetSpot = KnownLocation(pAttacker, pTarget->ubID);
						if (TileIsOutOfBounds(sTargetSpot))
						{
							sTargetSpot = pTarget->sGridNo;
						}
						bTargetLevel = KnownLevel(pAttacker, pTarget->ubID);
					}

					// find distance to enemy, all distances less than sCloseDistance are considered equal
					sDistance = max(PythSpacesAway(sAttackerSpot, sTargetSpot), (INT16)sCloseDistance);
					
					if (fAttackerHasGun)
					{
						// calculate weight based on estimated chance to hit
						uiWeight = AIEstimateCTH(pAttacker, pTarget, sAttackerSpot, sTargetSpot, FALSE);						

						INT8 bPersonal = PersonalKnowledge(pAttacker, pTarget->ubID);
						if (bPersonal != SEEN_CURRENTLY &&
							bPersonal != SEEN_THIS_TURN &&
							bPersonal != SEEN_LAST_TURN)
							//!LOS_Soldier(pAttacker, pTarget, LOS_READY, CALC_FROM_ALL_DIRS))
						{
							uiWeight = uiWeight / 2;
						}
						/*if (AnyCoverFromSpot(sAttackerSpot, pAttacker->pathing.bLevel, sTargetSpot, bTargetLevel))
						{
							uiWeight -= uiWeight  * 25 * min(DAY_VISION_RANGE, PythSpacesAway(sAttackerSpot, sTargetSpot)) / (DAY_VISION_RANGE * 100);
						}*/
						if (AnyCoverFromSpot(sTargetSpot, bTargetLevel, sAttackerSpot, pAttacker->pathing.bLevel))
						{
							uiWeight -= uiWeight * 25 * min(TACTICAL_RANGE, PythSpacesAway(sAttackerSpot, sTargetSpot)) / (TACTICAL_RANGE * 100);
						}
						if(pTarget->IsCowering() || pTarget->IsUnconscious())
						{
							uiWeight = uiWeight / 2;
						}
					}
					else
					{
						uiWeight = (UINT32)(100 * sCloseDistance / max((INT16)1, sDistance));
					}					

					// if attacking me, remember my weight
					if (pTarget->ubID == pMe->ubID)
					{
						uiMyWeight = uiWeight;
					}

					uiTotalWeight += uiWeight;
				}
			}
		}
	}

	// divide my weight on total weight to find chance that soldier will attack me
	if( uiTotalWeight > 0 )
	{
		uiAttackWeight = 100 * uiMyWeight / uiTotalWeight;
		uiAttackWeight = max((UINT32)1, min((UINT32)100, uiAttackWeight));
	}

	return (UINT8)uiAttackWeight;
}

BOOLEAN AICheckInterrupt(void)
{
	if (gTacticalStatus.ubTopMessageType == COMPUTER_INTERRUPT_MESSAGE ||
		gTacticalStatus.ubTopMessageType == PLAYER_INTERRUPT_MESSAGE ||
		gTacticalStatus.ubTopMessageType == MILITIA_INTERRUPT_MESSAGE)
	{
		return TRUE;
	}

	return FALSE;
}
