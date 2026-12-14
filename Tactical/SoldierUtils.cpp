#ifdef PRECOMPILEDHEADERS
#include "Tactical All.h"
#else
#include "builddefines.h"
#include <wchar.h>
#include <stdio.h>
#include <string.h>
#include "wcheck.h"
#include "Render Fun.h"
#include "stdlib.h"
#include "debug.h"
#include "MemMan.h"
#include "Overhead Types.h"
//#include "Soldier Control.h"
#include "Animation Cache.h"
#include "Animation Data.h"
#include "Animation Control.h"
#include "container.h"
#include <math.h>
#include "pathai.h"
#include "Random.h"
#include "worldman.h"
#include "Isometric Utils.h"
#include "renderworld.h"
#include "video.h"
#include "points.h"
#include "Sound Control.h"
#include "weapons.h"
#include "vobject_blitters.h"
#include "Handle UI.h"
#include "soldier ani.h"
#include "Event pump.h"
#include "opplist.h"
#include "ai.h"
#include "interface.h"
#include "lighting.h"
#include "faces.h"
#include "Soldier Profile.h"
#include "gap.h"
#include "campaign.h"
#include "soldier macros.h"
#include "english.h"
#include "Squads.h"

#ifdef NETWORKED
#include "Networking.h"
#include "NetworkEvent.h"
#endif
#include "structure wrap.h"
#include "items.h"
#include "Soundman.h"
#include "utilities.h"
#include "Strategic.h"
#include "soldier tile.h"
#include "Smell.h"
#include "Keys.h"
#include "dialogue control.h"
#include "soldier functions.h"
#include "rt time defines.h"
#include "Exit Grids.h"
#include "Quests.h"
#include "message.h"
#include "NPC.h"
#include "SkillCheck.h"
#include "handle doors.h"
#include "interface dialogue.h"
#include "smokeeffects.h"
#include	"GameSettings.h"
#include "tile animation.h"
#include "ShopKeeper Interface.h"
#include "vehicles.h"
#include "rotting corpses.h"
#include "Interface Control.h"
#include "strategicmap.h"
#include "morale.h"
#include "meanwhile.h"
#include "drugs and alcohol.h"
#include "SkillCheck.h"
#include "boxing.h"
#include "overhead map.h"
#include "Map Information.h"
#include "environment.h"
#include "Game Clock.h"
#include "Explosion Control.h"
#include "Buildings.h"
#include "Text.h"
#include "Strategic Merc Handler.h"
#include "Campaign Types.h"
#include "Strategic Status.h"
#include "civ quotes.h"
#include "Strategic Pathing.h"
#include "Debug Control.h"
#include "LOS.h"				// added by SANDRO
#include "CampaignStats.h"		// added by Flugente
#include "qarray.h"				// added by Flugente
#include "Interface Panels.h"
// sevenfm
#include "ai.h"
#include "DisplayCover.h"
#include "Queen Command.h"		// r8380
#include "SaveLoadMap.h"
#include "Interface.h"
#include "Music Control.h"
#include "Ambient Control.h"
#endif

#include "ub_config.h"
#include "../ModularizedTacticalAI/include/Plan.h" // for plan destructor call

#ifdef JA2UB
#include "Ja25_Tactical.h"
#include "Ja25 Strategic Ai.h"
#endif

#include "fresh_header.h"

#include "Dialogue Control.h"

#include "IMP Skill Trait.h"	// added by Flugente
#include "Food.h"				// added by Flugente
#include "Tactical Save.h"		// added by Flugente for AddItemsToUnLoadedSector()
#include "LightEffects.h"		// added by Flugente for CreatePersonalLight()
#include "physics.h"
#include "finances.h"
#include "LaptopSave.h"

// travnik: artillery strike via captured SAM site
#include "ArtillerySAM.h"
#include "AIInternals.h"
#include "Militia Control.h"
#include "Map Screen Helicopter.h"

//forward declarations of common classes to eliminate includes
class OBJECTTYPE;
#include "connect.h"

BOOLEAN SOLDIERTYPE::HasItem(UINT16 usItem)
{
	for (size_t bLoop = 0, invsize = inv.size(); bLoop < invsize; ++bLoop)
	{
		if ( inv[bLoop].exists( ) == true && inv[bLoop].usItem == usItem )
			return TRUE;
	}

	return FALSE;
}

// AI-only: detonate grenade. Do NOT, repeat, NOT use this with mercs!
BOOLEAN		SOLDIERTYPE::SelfDetonate( )
{
	if ( !(this->flags.uiStatusFlags & SOLDIER_UNDERAICONTROL) )
		return FALSE;

	for (size_t bLoop = 0, invsize = inv.size(); bLoop < invsize; ++bLoop)
	{
		if ( inv[bLoop].exists( ) == true && inv[bLoop].usItem == this->aiData.usActionData )
		{
			IgniteExplosion( this->ubID, this->sX, this->sY, (INT16)(gpWorldLevelData[this->sGridNo].ubHeight), this->sGridNo, inv[bLoop].usItem, this->pathing.bLevel, this->ubDirection );

			// Remove item!
			DeleteObj( &(this->inv[bLoop]) );

			return TRUE;
		}
	}

	return FALSE;
}

// AI-only: can we heal a wounded ally? Do NOT, repeat, NOT use this with mercs!
BOOLEAN	SOLDIERTYPE::CanMedicAI()
{
	// sevenfm: allow militia to become medics
	if ( this->bTeam != ENEMY_TEAM && this->bTeam != MILITIA_TEAM )
		return FALSE;

	// this is not for tanks
	// sevenfm: changed to merc bodytype check
	//if ( TANK(this) )
	if(!this->IsMercBodyType())	
		return FALSE;

	// sevenfm: AI medics need doctor skill and medical bag
	if (HAS_SKILL_TRAIT(this, DOCTOR_NT) && FindMedKit(this) != NO_SLOT)
		return TRUE;

	return FALSE;
}

// sevenfm: can bandage but not heal
BOOLEAN SOLDIERTYPE::CanFirstAidAI()
{
	if (this->bTeam != ENEMY_TEAM && this->bTeam != MILITIA_TEAM)
		return FALSE;

	if (!this->IsMercBodyType())
		return FALSE;

	// sevenfm: AI can use first aid without medical skill
	if (FindFirstAidKit(this) != NO_SLOT)
		return TRUE;

	return FALSE;
}

// AI-only: heal a nearby friend. Do NOT, repeat, NOT use this with mercs!
BOOLEAN		SOLDIERTYPE::AIDoctorFriend()
{
	if (this->bTeam != ENEMY_TEAM && this->bTeam != MILITIA_TEAM)
		return FALSE;

	// we can only free people we are facing
	INT32 nextGridNoinSight = NewGridNo( this->sGridNo, DirectionInc( this->ubDirection ) );

	UINT8 target = WhoIsThere2( nextGridNoinSight, this->pathing.bLevel );

	// is there somebody?
	if ( target != NOBODY )
	{
		SOLDIERTYPE* pSoldier = MercPtrs[target];

		if ( pSoldier->bTeam != ENEMY_TEAM && pSoldier->bTeam != MILITIA_TEAM )
			return FALSE;

		// this is only for humans with merc bodytype
		if ( !pSoldier->IsMercBodyType() )
			return FALSE;

		// if this guy is wounded should always be the case, otherwise this function was called needlessly
		if ( pSoldier->iHealableInjury > 0 )
		{
			// move medkit into hand - if we don't have a medkit in our hands, abort
			if (!MakeSureMedKitIsInHand(this, true))
				return FALSE;

			// sevenfm: first change to stationary
			this->SoldierGotoStationaryStance();

			// sevenfm: change target to stationary
			if (pSoldier->stats.bLife >= OKLIFE && pSoldier->bBreath >= OKBREATH && !pSoldier->bCollapsed)
				pSoldier->SoldierGotoStationaryStance();
			else if (pSoldier->stats.bLife > 0)
				pSoldier->ChangeSoldierState(PRONE_LAY_FROMHIT, 0, FALSE);

			if( gAnimControl[ this->usAnimState ].ubEndHeight == ANIM_CROUCH )
			{
				this->EVENT_InitNewSoldierAnim( START_AID, 0 , FALSE );
			}
			else
			{
				// sevenfm: just deduct APs
				DeductPoints(this, APBPConstants[AP_START_FIRST_AID], 0);
			}

			// AI medics always perform surgery
			// sevenfm: only if has medical kit and skills
			if (Item[this->inv[HANDPOS].usItem].medicalkit &&
				gGameOptions.fNewTraitSystem &&
				//NUM_SKILL_TRAITS(this, DOCTOR_NT) >= gSkillTraitValues.ubDONumberTraitsNeededForSurgery)
				HAS_SKILL_TRAIT(this, DOCTOR_NT))
			{
				this->fDoingSurgery = TRUE;
			}

			//this->fDoingSurgery = TRUE;

			UINT16 usKitPts = TotalPoints( &(this->inv[ HANDPOS ] ) );

			// note the current hp
			INT8 oldlife = pSoldier->stats.bLife;

			UINT16 uiPointsUsed = this->SoldierDressWound( pSoldier, usKitPts, usKitPts );

			this->fDoingSurgery = FALSE;

			UseKitPoints( &(this->inv[ HANDPOS ] ), (UINT16)(uiPointsUsed * 0.1), this );

			// healing done will be displayed the next time the player sees this soldier
			pSoldier->flags.fDisplayDamage = TRUE;
			pSoldier->sDamage -= pSoldier->stats.bLife - oldlife;

			// alert both soldiers
			this->aiData.bAlertStatus	  = max(this->aiData.bAlertStatus,  STATUS_RED);
			pSoldier->aiData.bAlertStatus = max(pSoldier->aiData.bAlertStatus,  STATUS_RED);

			return TRUE;
		}
	}

	return FALSE;
}

// AI-only: heal self. Do NOT, repeat, NOT use this with mercs!
BOOLEAN		SOLDIERTYPE::AIDoctorSelf()
{
	if ( this->bTeam != ENEMY_TEAM && this->bTeam != MILITIA_TEAM )
		return FALSE;

	// if this guy is wounded, heal him (should always be the case, otherwise this function was called needlessly)
	if ( this->iHealableInjury > 0 )
	{
		// move medkit into hand - if we don't have a medkit in our hands, abort
		if (!MakeSureMedKitIsInHand(this, true))
			return FALSE;

		// sevenfm: first change to stationary
		this->SoldierGotoStationaryStance();

		if( gAnimControl[ this->usAnimState ].ubEndHeight == ANIM_CROUCH )
		{
			this->EVENT_InitNewSoldierAnim( START_AID, 0 , FALSE );
		}
		else
		{
			// sevenfm: just deduct APs
			DeductPoints(this, APBPConstants[AP_START_FIRST_AID], 0);
		}

		// AI medics always perform surgery
		// sevenfm: only if has medical kit and skills
		if (Item[this->inv[HANDPOS].usItem].medicalkit &&
			gGameOptions.fNewTraitSystem && 
			//NUM_SKILL_TRAITS(this, DOCTOR_NT) >= gSkillTraitValues.ubDONumberTraitsNeededForSurgery)
			HAS_SKILL_TRAIT(this, DOCTOR_NT))
		{
			this->fDoingSurgery = TRUE;
		}

		//this->fDoingSurgery = TRUE;

		UINT16 usKitPts = TotalPoints( &(this->inv[ HANDPOS ] ) );

		// note the current hp
		INT8 oldlife = this->stats.bLife;

		UINT16 uiPointsUsed = this->SoldierDressWound( this, usKitPts, usKitPts );

		this->fDoingSurgery = FALSE;

		UseKitPoints( &(this->inv[ HANDPOS ] ), (UINT16)(uiPointsUsed * 0.1), this );

		// healing done will be displayed the next time the player sees this soldier
		this->flags.fDisplayDamage = TRUE;
		this->sDamage -= this->stats.bLife - oldlife;

		// alert ourself
		this->aiData.bAlertStatus	  =max(this->aiData.bAlertStatus,  STATUS_RED);

		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::InHelicopter(void)
{
	if (this->bAssignment == VEHICLE && iHelicopterVehicleId != -1 && this->iVehicleId == iHelicopterVehicleId)
	{
			return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsPOW( void )
{
	if( this->usSoldierFlagMask & SOLDIER_POW )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsEmptyVehicle( void )
{
	if( this->IsVehicle() && GetNumberInVehicle( this->bVehicleID ) == 0 )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsVehicle( void )
{
	if (this->ubWhatKindOfMercAmI == MERC_TYPE__VEHICLE || this->flags.uiStatusFlags & SOLDIER_VEHICLE)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsTank( void )
{
	if( TANK(this) )
		return TRUE;
	
	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCivilian(void)
{
	//BOOLEAN fCivilian = (this->bTeam == CIV_TEAM && (this->ubCivilianGroup == NON_CIV_GROUP || this->aiData.bNeutral || (this->ubBodyType >= FATCIV && this->ubBodyType <= CRIPPLECIV)));
	BOOLEAN fCivilian = (this->bTeam == CIV_TEAM && 
						(this->ubCivilianGroup == NON_CIV_GROUP || this->aiData.bNeutral && gTacticalStatus.fCivGroupHostile[this->ubCivilianGroup] == CIV_GROUP_NEUTRAL ||	this->ubBodyType >= FATCIV && this->ubBodyType <= CRIPPLECIV));

	return fCivilian;
}

BOOLEAN SOLDIERTYPE::IsBoxer( void )
{
	if( this->flags.uiStatusFlags & SOLDIER_BOXER )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE:: IsDragged(void)
{
	SOLDIERTYPE *pSoldier;
	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pSoldier = MercPtrs[uiLoop];
		if (pSoldier && pSoldier->ubDragPersonID == this->ubID)
		{
			return TRUE;
		}
	}
	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCrow(void)
{
	if (this->ubBodyType == CROW)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsRobot( void )
{
	if( AM_A_ROBOT( this ) )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCovert( void )
{
	if( this->IsCovertCiv() || this->IsCovertSoldier() )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCovertCiv( void )
{
	if( this->usSoldierFlagMask & SOLDIER_COVERT_CIV )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCovertCivSpecial( void )
{
	if( this->usSoldierFlagMask & SOLDIER_COVERT_CIV && this->usSoldierFlagMask & SOLDIER_COVERT_NPC_SPECIAL )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCovertSoldier( void )
{
	if( this->usSoldierFlagMask & SOLDIER_COVERT_SOLDIER )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsMercBodyType( void )
{
	if (IS_MERC_BODY_TYPE(this))
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsMaleBodyType(void)
{
	if (this->ubBodyType == REGMALE || this->ubBodyType == STOCKYMALE || this->ubBodyType == BIGMALE)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsFemaleBodyType(void)
{
	if (this->ubBodyType == REGFEMALE)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsKidBodyType(void)
{
	if (this->ubBodyType == KIDCIV || this->ubBodyType == HATKIDCIV)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCivBodyType(void)
{
	if (IS_CIV_BODY_TYPE(this))
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCivMaleBodyType(void)
{
	if (this->ubBodyType == FATCIV || this->ubBodyType == MANCIV || this->ubBodyType == CRIPPLECIV)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCivFemaleBodyType(void)
{
	if (this->ubBodyType == MINICIV || this->ubBodyType == DRESSCIV)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsHumanBodyType(void)
{
	if (IsMercBodyType() || IsCivBodyType())
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsMonster( void )
{
	if( this->flags.uiStatusFlags & SOLDIER_MONSTER )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsSoldierPC( void )
{
	if( this->flags.uiStatusFlags & SOLDIER_PC )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsCowering( void )
{
	if( this->usAnimState == COWERING || this->usAnimState == COWERING_PRONE )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsUnconscious(void)
{
	if (this->bCollapsed && this->bBreath < OKBREATH)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsGivingAid(void)
{
	if (this->usAnimState == GIVING_AID || this->usAnimState == GIVING_AID_PRN || this->usAnimState == START_AID || this->usAnimState == START_AID_PRN)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsGassed(void)
{
	if (this->flags.uiStatusFlags & SOLDIER_GASSED)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::HighWoodCamo(void)
{
	if (this->wornCamo >= 65)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::HighDesertCamo(void)
{
	if (this->wornDesertCamo >= 65)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::HighUrbanCamo(void)
{
	if (this->wornUrbanCamo >= 65)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::HighSnowCamo(void)
{
	if (this->wornSnowCamo >= 65)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::HighWornStealth(void)
{
	if (GetWornStealth(this) >= 65)
		return TRUE;

	return FALSE;
}

extern BOOLEAN InLightAtNight(INT32 sGridNo, INT8 bLevel);

BOOLEAN SOLDIERTYPE::IsHidingInShadow(BOOLEAN fStartCheck)
{
	if (this->bInSector &&
		this->HasBackgroundFlag(BACKGROUND_SHADOW_HIDING) &&
		this->AnimEndHeight() < ANIM_STAND &&
		(!fStartCheck || this->bStealthMode) &&
		this->GetBestEquippedFlashLightRange() == 0 &&
		!InLightAtNight(this->sGridNo, this->pathing.bLevel) &&
		!this->IsWearingBackpack() &&
		FindShadowAtSpot(this->sGridNo, this->pathing.bLevel) &&
		(!fStartCheck || CheckMercsNearForCharTraits(this->ubProfile, CHAR_TRAIT_LONER) == 0) &&
		!(this->usSoldierFlagMask & SOLDIER_ENEMY_OBSERVEDTHISTURN) &&
		!EnemySeenSoldierRecently(this, SEEN_LAST_TURN, FALSE) &&
		!EnemyHeardSoldierRecently(this, HEARD_LAST_TURN, FALSE) &&
		!(this->usSoldierFlagMask & SOLDIER_SPENT_AP) &&
		this->bBleeding <= MIN_BLEEDING_THRESHOLD)
		return TRUE;

	return FALSE;
}

void SOLDIERTYPE::UpdateShadowHiding()
{
	if (this->usSkillCounter[SOLDIER_COUNTER_SHADOW_HIDING] > 0 &&
		!this->IsHidingInShadow())
	{
		this->usSkillCounter[SOLDIER_COUNTER_SHADOW_HIDING] = 0;
		// Reload palettes....
		if (this->bInSector)
		{
			this->CreateSoldierPalettes();
		}
		// sevenfm: refresh sight
		//HandleSight(this, SIGHT_INTERRUPT);
	}
}

BOOLEAN SOLDIERTYPE::IsShadowHidingActive(void)
{
	if (InTurnbasedCombat() && this->usSkillCounter[SOLDIER_COUNTER_SHADOW_HIDING] > 0 ||
		this->usSkillCounter[SOLDIER_COUNTER_SHADOW_HIDING] > 1)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::HasStunningLooks(void)
{
	if (!this->IsFemaleBodyType())
		return FALSE;

	if (!this->HasBackgroundFlag(BACKGROUND_STUNNING_LOOKS))
		return FALSE;

	if (this->WearsGasMask())
		return FALSE;

	if (this->inv[HELMETPOS].exists() && (Armour[Item[this->inv[HELMETPOS].usItem].ubClassIndex].ubProtection > 1))
		//(Armour[Item[this->inv[HELMETPOS].usItem].ubClassIndex].ubProtection > 1 || Armour[Item[this->inv[HELMETPOS].usItem].ubClassIndex].ubCoverage))
	{
		return FALSE;
	}

	return TRUE;
}

void SOLDIERTYPE::StartBloodlust(UINT8 ubTargetID)
{
	if (ubTargetID != NOBODY)
	{
		this->ubLastTargetID = ubTargetID;
		this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] = 1;

		fInterfacePanelDirty = DIRTYLEVEL2;

		if (this->ubProfile == LEECH)
		{
			UINT8 ubRandom = Random(3);
			if (ubRandom == 0)
				this->DoMercBattleSound(BATTLE_SOUND_COOL1);
			else if (ubRandom == 1)
				this->DoMercBattleSound(BATTLE_SOUND_HUMM);
			else if (ubRandom == 2)
				this->DoMercBattleSound(BATTLE_SOUND_LAUGH1);
		}
	}
}

void SOLDIERTYPE::StopBloodlust(void)
{
	if (this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] > 0)
		fInterfacePanelDirty = DIRTYLEVEL2;

	this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] = 0;
	this->ubLastTargetID = NOBODY;
}

UINT16 SOLDIERTYPE::Bloodlustlevel(void)
{
	if (this->ubLastTargetID == NOBODY ||
		!MercPtrs[this->ubLastTargetID] ||
		!MercPtrs[this->ubLastTargetID]->bActive ||
		//MercPtrs[this->ubLastTargetID]->stats.bLife < OKLIFE ||
		MercPtrs[this->ubLastTargetID]->stats.bLife <= 0 ||
		MercPtrs[this->ubLastTargetID]->IsPOW() ||
		MercUnderTheInfluence(this, DRUG_TYPE_ALCOHOL))
	{
		if (this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] > 0 ||
			this->ubLastTargetID != NOBODY)
			this->StopBloodlust();
	}

	return this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST];
}

void SOLDIERTYPE::UpdateBloodlustLevel(void)
{
	if (this->Bloodlustlevel() > 0 &&
		this->ubLastTargetID != NOBODY &&
		MercPtrs[this->ubLastTargetID])
	{
		if (!LOS_Soldier(this, MercPtrs[this->ubLastTargetID], LOS_NORMAL, CALC_FROM_ALL_DIRS) &&
			Chance(100 - this->aiData.bMorale / 2))
		{
			this->StopBloodlust();
		}
	}
}

void SOLDIERTYPE::IncrementBloodlustLevel(void)
{
	UINT16 usOldLevel = this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST];

	this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] = min(3, this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] + 1);
	/*if (this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] == 2 &&
	this->ubProfile == LEECH)
	{
	TacticalCharacterDialogue(this, QUOTE_AIR_RAID);
	// QUOTE_NEGATIVE_COMPANY
	// QUOTE_ASSIGNMENT_COMPLETE
	}*/
	if (usOldLevel < 3 &&
		this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] == 3 &&
		this->ubProfile == LEECH)
	{
		UINT8 ubQuote = Random(10);
		if (ubQuote == 0)
			TacticalCharacterDialogue(this, QUOTE_ENEMY_PRESENCE);
		else if (ubQuote == 1)
			TacticalCharacterDialogue(this, QUOTE_NEGATIVE_COMPANY);
		else if (ubQuote == 2)
			TacticalCharacterDialogue(this, QUOTE_AIR_RAID);
	}
	fInterfacePanelDirty = DIRTYLEVEL2;
}

BOOLEAN SOLDIERTYPE::IsWearingBackpack()
{
	if (FindBackpackOnSoldier(this) != ITEM_NOT_FOUND)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CanInterrupt()
{
	if (this->stats.bLife < OKLIFE ||
		this->bBreath < OKBREATH ||
		this->bActionPoints < APBPConstants[MIN_APS_TO_INTERRUPT] ||
		this->IsUnconscious() ||
		this->IsCowering() ||
		this->IsSpotting() ||
		this->IsCovert() ||
		this->IsPOW())
		//this->bCollapsed ||
		//this->bBreathCollapsed ||
		//this->IsGassed() ||
		//this->CoweringShockLevel() ||
		//this->TakenLargeHit() ||
		//this->usSoldierFlagMask2 & SOLDIER_COWER_THIS_TURN ||
		//DeepWater(this->sGridNo, this->pathing.bLevel) ||
		//this->IsSuppressed() ||
		//this->aiData.bUnderFire == 2 ||
		//this->ubSuppressionPoints > 0
		return FALSE;

	return TRUE;
}

BOOLEAN SOLDIERTYPE::IsDead( void )
{
	if( this->flags.uiStatusFlags & SOLDIER_DEAD )
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsDying(void)
{
	if (this->stats.bLife < OKLIFE)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsLightDeafened(void)
{
	if (this->usSkillCounter[SOLDIER_COUNTER_NOISE_VOLUME] > MAX_MOVEMENT_NOISE * 2)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsDriver(void)
{
	if (this->flags.uiStatusFlags & (SOLDIER_DRIVER))
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsPassenger(void)
{
	if (this->flags.uiStatusFlags & (SOLDIER_PASSENGER))
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsListening()
{
	if ((usSoldierFlagMask & SOLDIER_RADIO_LISTENING) && CanUseRadio(FALSE))
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CheckInitialAP( void )
{
	if( this->bActionPoints < this->bInitialActionPoints || this->usSoldierFlagMask & SOLDIER_SPENT_AP )
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN SOLDIERTYPE::LastAttackHit(void)
{
	if (this->aiData.bLastAttackHit && this->sLastTarget != NOWHERE)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::FiredThisTurn(void)
{
	if (this->usSoldierFlagMask2 & SOLDIER_FIRED_THIS_TURN)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::TakenLargeHit(void)
{
	if (this->usSoldierFlagMask2 & SOLDIER_TAKEN_LARGE_HIT)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::TakenHit(void)
{
	if (this->usSoldierFlagMask2 & SOLDIER_TAKEN_HIT)
		return TRUE;

	return FALSE;	
}

BOOLEAN SOLDIERTYPE::SuppressedThisTurn(void)
{
	if (this->usSoldierFlagMask2 & SOLDIER_SUPRESSED_THIS_TURN)
		return TRUE;

	return FALSE;
}

// check for positive effect only, ignore side effect
BOOLEAN SOLDIERTYPE::HasAdrenalineEffect(void)
{
	if (this->drugs.bDrugEffect[DRUG_TYPE_ADRENALINE] > 0)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsNervousAndAlone(void)
{
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		(gMercProfiles[this->ubProfile].bDisability == NERVOUS || MercUnderTheInfluence(this, DRUG_TYPE_NERVOUS)) &&
		this->aiData.bMorale < 50 &&
		(this->ubGroupID != 0 && this->bAssignment < ON_DUTY && PlayerIDGroupInMotion(this->ubGroupID) && NumberOfPeopleInSquad(this->bAssignment) == 1 ||
		this->bActive && this->bInSector && DistanceToClosestFriend(this) > NERVOUS_RADIUS ||
		NumPlayerTeamMembersInSector(this->sSectorX, this->sSectorY, this->bSectorZ) == 1))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsSociableAndAlone(void)
{
	// sociable
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_SOCIABLE)
	{
		INT8 bNumMercs = CheckMercsNearForCharTraits(this->ubProfile, CHAR_TRAIT_SOCIABLE);
		if (bNumMercs == 0)	// -5
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsSociableAndNotEnoughFriends(void)
{
	// sociable
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_SOCIABLE)
	{
		INT8 bNumMercs = CheckMercsNearForCharTraits(this->ubProfile, CHAR_TRAIT_SOCIABLE);
		if (bNumMercs == 1)	// -2
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsLonerAndNotAlone(void)
{
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_LONER)
	{
		INT8 bNumMercs = CheckMercsNearForCharTraits(this->ubProfile, CHAR_TRAIT_LONER);
		if (bNumMercs == 1)
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsLonerAndCrowded(void)
{
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_LONER)
	{
		INT8 bNumMercs = CheckMercsNearForCharTraits(this->ubProfile, CHAR_TRAIT_LONER);
		if (bNumMercs > 1)
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsShowOffFriendNearBy(void)
{
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		IsShowOffNearBy(this))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsHeatIntolerantActive(void)
{
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		(gMercProfiles[this->ubProfile].bDisability == HEAT_INTOLERANT || MercUnderTheInfluence(this, DRUG_TYPE_HEATINTOLERANT)) &&
		MercIsHot(this))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsClaustrophobicActive(void)
{
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		(gMercProfiles[this->ubProfile].bDisability == CLAUSTROPHOBIC || MercUnderTheInfluence(this, DRUG_TYPE_CLAUSTROPHOBIC)) &&
		gbWorldSectorZ > 0)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsFearOfInsectsActive(void)
{
	// fear of insects
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		(gMercProfiles[this->ubProfile].bDisability == FEAR_OF_INSECTS || MercUnderTheInfluence(this, DRUG_TYPE_FEAROFINSECTS)) &&
		MercSeesCreature(this))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsBloodlustActive(void)
{
	// bloodlust
	if (this->bActive &&
		this->bInSector &&
		this->ubProfile != NO_PROFILE &&
		this->usSkillCounter[SOLDIER_COUNTER_BLOODLUST] > 0 &&
		this->HasBackgroundFlag(BACKGROUND_BLOODLUST))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsOverweight(void)
{	
	if (CalculateCarriedWeight(this, TRUE) > 100)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsOverweightHeavy(void)
{
	if (CalculateCarriedWeight(this, TRUE) > 150)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::InShock(void)
{
	UINT8 ubShock = this->ShockLevelPercent();
	UINT8 ubMoraleLevel = this->aiData.bMorale;
	UINT8 ubShockLevel = 10 + EffectiveExpLevel(this, TRUE) * 5;
	INT8 bDrunkLevel = GetDrunkLevel(this);
	
	if (bDrunkLevel == HUNGOVER)
		ubShockLevel -= 10;
	else if (bDrunkLevel > SOBER)
		ubShockLevel += bDrunkLevel * 10;
	else if (this->ubProfile != NO_PROFILE && gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_DAUNTLESS)
		ubShockLevel += 10;

	if (ubShock >= ubShockLevel || ubShock >= ubMoraleLevel)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsInspired(void)
{
	//if (this->InShock())
	//return FALSE;

	if (MercUnderTheInfluence(this))
		return FALSE;

	if (usSkillCounter[SOLDIER_COUNTER_INSPIRED] > 0)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CanInspire(SOLDIERTYPE *pTarget)
{
	//ScreenMsg(FONT_LTGREEN, MSG_INTERFACE, L"CanInspire: %s morale %d", this->GetName(), this->aiData.bMorale);

	//if ((this->bTeam == pTarget->bTeam || this->bTeam == gbPlayerNum && pTarget->bTeam == MILITIA_TEAM) &&
	if (this->bTeam == pTarget->bTeam &&
		this->stats.bLife >= OKLIFE &&
		!this->IsUnconscious() &&
		!this->IsPOW() &&
		!this->IsSpotting() &&
		!this->IsFocusing() &&
		this->aiData.bMorale > MIN_INSPIRE_MORALE &&
		pTarget->stats.bLife >= OKLIFE &&
		!pTarget->IsUnconscious() &&
		!pTarget->IsPOW() &&
		!pTarget->IsInspired() &&
		!MercUnderTheInfluence(pTarget, DRUG_TYPE_ALCOHOL) &&
		!MercUnderTheInfluence(pTarget, DRUG_TYPE_ADRENALINE) &&
		(this->HasStunningLooks() && pTarget->IsMaleBodyType() ||
		gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(this, SQUADLEADER_NT) ||
		SoldierRelation(this, pTarget) >= BUDDY_OPINION && SoldierRelation(pTarget, this) >= BUDDY_OPINION))
	{
		return TRUE;
	}

	return FALSE;
}

extern void HandleMoraleEventForSoldier(SOLDIERTYPE * pSoldier, INT8 bMoraleEvent);

void SOLDIERTYPE::Inspire(UINT8 ubValue, BOOLEAN fInspire)
{
	if (this->IsCowering())
	{
		// stop cowering, reduce shock
		StopCoweringAnimation(this);
		this->aiData.bShock = this->aiData.bShock / 2;
		this->DoMercBattleSound(BATTLE_SOUND_LOWMARALE_OK1);
		HandleMoraleEventForSoldier(this, MORALE_SEX);
	}
	else if (this->InShock())
	{
		// reduce shock
		this->aiData.bShock = this->aiData.bShock / 2;
		this->DoMercBattleSound(BATTLE_SOUND_HUMM);
		HandleMoraleEventForSoldier(this, MORALE_SEX);
	}
	//else if (fInspire && this->bBleeding < MIN_BLEEDING_THRESHOLD && this->stats.bLife > this->stats.bLifeMax * 3 / 4)
	if (fInspire && this->bBleeding < MIN_BLEEDING_THRESHOLD)
	{
		// inspire
		usSkillCounter[SOLDIER_COUNTER_INSPIRED] += ubValue;
		DirtyMercPanelInterface(this, DIRTYLEVEL1);
		this->DoMercBattleSound(BATTLE_SOUND_COOL1);
		HandleMoraleEventForSoldier(this, MORALE_SEX);
	}
	else
	{
		HandleMoraleEventForSoldier(this, MORALE_SEX);
		this->DoMercBattleSound(BATTLE_SOUND_HUMM);
	}
}

void SOLDIERTYPE::Rally(void)
{
	if (this->IsCowering())
	{
		// stop cowering, reduce shock
		StopCoweringAnimation(this);
		this->aiData.bShock = this->aiData.bShock / 2;
		this->DoMercBattleSound(BATTLE_SOUND_LOWMARALE_OK1);
		HandleMoraleEventForSoldier(this, MORALE_SPECIAL_POSITIVE);
	}
	else if (this->InShock())
	{
		// reduce shock
		this->aiData.bShock = this->aiData.bShock / 2;
		this->DoMercBattleSound(BATTLE_SOUND_HUMM);
		HandleMoraleEventForSoldier(this, MORALE_SPECIAL_POSITIVE);
	}
	else
	{
		// apply adrenaline effect
		if (this->stats.bLife >= OKLIFE &&
			this->bBreath >= OKBREATH &&
			!this->IsUnconscious() &&
			!this->IsBoxer() &&
			!this->IsPOW() &&
			this->ubProfile != NO_PROFILE)
		{
			// FLO may lose consciousness when rallied
			if (this->ubProfile == FLO)	// gMercProfiles[this->ubProfile].bDisability == NERVOUS
			{
				this->AddDrugValues(DRUG_TYPE_KNOCKOUT, 1, 1, 1 + Random(3));
				this->DoMercBattleSound(BATTLE_SOUND_LOWMARALE_OK1);
			}
			else
			{
				if (!MercUnderTheInfluence(this, DRUG_TYPE_ADRENALINE))
				{
					// AP bonus
					/*const INT16 sMaxAP = APBPConstants[AP_MAXIMUM];
					if (this->bActionPoints > 0 && this->bActionPoints < sMaxAP && sMaxAP > 0)
					{
						this->bActionPoints += (sMaxAP / 4) * (sMaxAP - this->bActionPoints) / sMaxAP;
					}*/
					
					// add adrenaline effect
					UINT8 ubEffect = min(APBPConstants[MAX_AP_CARRIED], Drug[DRUG_TYPE_ADRENALINE].ubDrugWearoffRate * 4);
					this->AddDrugValues(DRUG_TYPE_ADRENALINE, ubEffect, ubEffect / 2, 0);

					if (gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_AGGRESSIVE ||
						gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_DAUNTLESS)
					{
						// also add psycho effect
						this->AddDrugValues(DRUG_TYPE_PSYCHO, 5, 5, 0);
						this->DoMercBattleSound(BATTLE_SOUND_LAUGH1);
					}
					else
					{
						this->DoMercBattleSound(BATTLE_SOUND_OK1);
					}
				}
				else
				{
					// if merc has some active drug effect, just add morale boost
					HandleMoraleEventForSoldier(this, MORALE_SPECIAL_POSITIVE);
					this->DoMercBattleSound(BATTLE_SOUND_OK1);
				}
			}
		}
		/*else
		{
			HandleMoraleEventForSoldier(this, MORALE_SPECIAL_POSITIVE);
			this->DoMercBattleSound(BATTLE_SOUND_HUMM);
		}*/
	}
}

void SOLDIERTYPE::StopInspire()
{
	usSkillCounter[SOLDIER_COUNTER_INSPIRED] = 0;
	DirtyMercPanelInterface(this, DIRTYLEVEL1);
}

BOOLEAN SOLDIERTYPE::LastTargetCollapsed(void)
{
	UINT8 ubTarget;

	if (TileIsOutOfBounds(this->sLastTarget))
	{
		return FALSE;
	}

	// since we don't know the level of target, check both ground and roof levels
	ubTarget = WhoIsThere2(this->sLastTarget, 0);
	if (ubTarget == NOBODY)
	{
		ubTarget = WhoIsThere2(this->sLastTarget, 1);
	}

	// if still cannot find somebody, return FALSE
	if (ubTarget == NOBODY)
	{
		return FALSE;
	}

	// now check target state
	if (MercPtrs[ubTarget]->stats.bLife < OKLIFE ||
		MercPtrs[ubTarget]->IsUnconscious())
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::LastTargetSuppressed(void)
{
	UINT8 ubTarget;

	if (TileIsOutOfBounds(this->sLastTarget))
	{
		return FALSE;
	}

	// since we don't know the level of target, check both ground and roof levels
	ubTarget = WhoIsThere2(this->sLastTarget, 0);
	if (ubTarget == NOBODY)
	{
		ubTarget = WhoIsThere2(this->sLastTarget, 1);
	}

	// if still cannot find somebody, return FALSE
	if (ubTarget == NOBODY)
	{
		return FALSE;
	}

	// now check target state
	if (MercPtrs[ubTarget]->IsCowering())
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsFlanking(void)
{
	if (this->bTacticalOrder != TACTICAL_ORDER_FLANK_LEFT && this->bTacticalOrder != TACTICAL_ORDER_FLANK_RIGHT)
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN SOLDIERTYPE::CanHealStarveDamagedStat(void)
{
	if (this->bFoodLevel >= FoodMoraleMods[FOOD_LOW].bThreshold && this->bDrinkLevel >= FoodMoraleMods[FOOD_LOW].bThreshold ||
		this->bAssignment == ASSIGNMENT_HOSPITAL)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CanHaveSkill(void)
{
	if (this->ubProfile != NO_PROFILE ||
		this->IsBoxer() ||
		(this->bTeam == ENEMY_TEAM && gGameExternalOptions.fAssignTraitsToEnemy) ||
		(this->bTeam == MILITIA_TEAM && gGameExternalOptions.fAssignTraitsToMilitia))
	{
		return TRUE;
	}

	return FALSE;
}

void	SOLDIERTYPE::StopTacticalOrder(void)
{
	this->bTacticalOrder = TACTICAL_ORDER_NONE;
	this->sTacticalSpot = NOWHERE;
	this->bTacticalLevel = 0;
	this->sTacticalData = 0;
	this->flags.ubTacticalFlags = 0;
	this->ubTacticalTurns = 0;
}

void	SOLDIERTYPE::StartTacticalOrder(INT8 bOrder, INT32 sSpot, INT8 bLevel, INT16 sData, UINT8 ubFlags, UINT8 ubTurns)
{
	this->bTacticalOrder = bOrder;
	this->sTacticalSpot = sSpot;
	this->bTacticalLevel = bLevel;
	this->sTacticalData = sData;	
	this->flags.ubTacticalFlags = ubFlags;
	this->ubTacticalTurns = ubTurns;
}

BOOLEAN SOLDIERTYPE::NightSkillActive(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot) || TileIsOutOfBounds(this->sGridNo))
		return FALSE;

	if (gubEnvLightValue >= NORMAL_LIGHTLEVEL_NIGHT && LightTrueLevel(sSpot, bLevel) >= NORMAL_LIGHTLEVEL_NIGHT && LightTrueLevel(this->sGridNo, bLevel) >= NORMAL_LIGHTLEVEL_NIGHT)
		return TRUE;

	return FALSE;
}

UINT8 SOLDIERTYPE::TilesMoved(void)
{
	return (UINT8)usSkillCounter[SOLDIER_COUNTER_MOVEMENT];
}

void SOLDIERTYPE::InitializeExtraData(void)
{
	this->ubLastShock = 0;
	this->ubLastSuppression = 0;
	this->ubLastAP = 0;
	this->ubLastMorale = 0;
	this->ubLastShockFromHit = 0;
	this->ubLastMoraleFromHit = 0;
	this->ubLastAPFromHit = 0;
	this->iLastBulletImpact = 0;
	this->iLastArmourProtection = 0;

	this->usQuickItemId = 0;
	this->ubQuickItemSlot = 0;

	//this->fCacheLOS = FALSE;
	//this->InitializeCache();

	this->usGrenadeItem = 0;
	this->usGrenadeItem2 = 0;

	this->ubClosestReachableOpponentID = NOBODY;
	this->ubClosestReachableFriendID = NOBODY;

	this->ubPreviousSelected = NOBODY;	

	this->iTargetMuzFlash = -1;
	this->bTargetMuzFlashCount = 0;

	this->ResetVisionRangeCache();

	this->delayedDamageFunction = nullptr;

	this->pTempObject2 = NULL;
	this->pThrowParams2 = NULL;

	this->sLastListenPosition = NOWHERE;
	this->sLastScanPosition = NOWHERE;

	// sevenfm: init tactical data
	/*this->bTacticalOrder = TACTICAL_ORDER_NONE;
	this->sTacticalData = 0;
	this->sTacticalSpot = NOWHERE;
	this->bTacticalLevel = 0;
	this->flags.ubTacticalFlags = 0;
	this->ubTacticalTurns = 0;*/
}

// clear vision range cache
void	SOLDIERTYPE::ResetVisionRangeCache(void)
{
	this->mapVisionRangeCache.clear();
	this->mapTunnelVisionCache.clear();
	this->mapThermalOpticsCache.clear();
}

UINT8 SOLDIERTYPE::AnimHeight( void )
{
	return gAnimControl[ this->usAnimState ].ubHeight;
}

UINT8 SOLDIERTYPE::AnimEndHeight( void )
{
	return gAnimControl[ this->usAnimState ].ubEndHeight;
}

UINT8	SOLDIERTYPE::AnimMovementMode(void)
{
	switch (this->usAnimState)
	{
	case CRAWLING:
		return CRAWLING;
	case SWATTING:
	case SWAT_BACKWARDS:
	case SWATTING_WK:
	case SWAT_BACKWARDS_WK:
	case SWAT_BACKWARDS_NOTHING:
		return SWATTING;
	case RUNNING:
	case RUNNING_W_PISTOL:
		return RUNNING;
	default:
		return WALKING;
	}
}


BOOLEAN SOLDIERTYPE::HasGasMask(void)
{
	INT8 bPosOfMask = FindGasMask(this);

	if (bPosOfMask != NO_SLOT && this->inv[bPosOfMask][0]->data.objectStatus >= USABLE)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::WearsGasMask(BOOLEAN fCheckStatus)
{
	INT8 bPosOfMask = FindGasMask(this);

	if ((bPosOfMask == HEAD1POS || bPosOfMask == HEAD2POS) && 
		this->inv[bPosOfMask][0]->data.objectStatus >= USABLE &&
		(!fCheckStatus || this->inv[bPosOfMask][0]->data.objectStatus >= GASMASK_MIN_STATUS))
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::WearsBallisticGoggles(void)
{
	if (this->inv[HEAD1POS].exists() &&
		Item[this->inv[HEAD1POS].usItem].usItemClass == IC_FACE &&
		Item[this->inv[HEAD1POS].usItem].brightlightvisionrangebonus == 1)
	{
		return TRUE;
	}

	if (this->inv[HEAD2POS].exists() &&
		Item[this->inv[HEAD2POS].usItem].usItemClass == IC_FACE &&
		Item[this->inv[HEAD2POS].usItem].brightlightvisionrangebonus == 1)
	{
		return TRUE;
	}

	if (this->inv[HELMETPOS].exists() &&
		Item[this->inv[HELMETPOS].usItem].usItemClass == IC_ARMOUR &&
		(Item[this->inv[HELMETPOS].usItem].nightvisionrangebonus == 1 || Item[this->inv[HEAD2POS].usItem].cavevisionrangebonus == 1))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::WearsSunGoggles( void )
{
	if( this->inv[HEAD1POS].exists() && 
		Item[ this->inv[HEAD1POS].usItem ].usItemClass == IC_FACE &&
		Item[ this->inv[HEAD1POS].usItem ].brightlightvisionrangebonus > 1 )
	{
		return TRUE;
	}

	if( this->inv[HEAD2POS].exists() &&
		Item[ this->inv[HEAD2POS].usItem ].usItemClass == IC_FACE &&
		Item[ this->inv[HEAD2POS].usItem ].brightlightvisionrangebonus > 1 )
	{
		return TRUE;
	}

	if (this->inv[HELMETPOS].exists() &&
		Item[this->inv[HELMETPOS].usItem].usItemClass == IC_ARMOUR &&
		(Item[this->inv[HELMETPOS].usItem].nightvisionrangebonus > 1 || Item[this->inv[HEAD2POS].usItem].cavevisionrangebonus > 1))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::WearsNVG( void )
{
	if( this->inv[HEAD1POS].exists() && 
		Item[ this->inv[HEAD1POS].usItem ].usItemClass == IC_FACE &&
		(Item[ this->inv[HEAD1POS].usItem ].nightvisionrangebonus > 0 || Item[ this->inv[HEAD1POS].usItem ].cavevisionrangebonus > 0) )
	{
		return TRUE;
	}

	if( this->inv[HEAD2POS].exists() &&
		Item[ this->inv[HEAD2POS].usItem ].usItemClass == IC_FACE &&
		(Item[ this->inv[HEAD2POS].usItem ].nightvisionrangebonus > 0 || Item[ this->inv[HEAD2POS].usItem ].cavevisionrangebonus > 0) )
	{
		return TRUE;
	}

	return FALSE;
}

UINT8 SOLDIERTYPE::AIFlashlightRange( void )
{
	if( this->aiData.bAlertStatus < STATUS_RED )
		return DAY_VISION_RANGE / 3;
	else
		return DAY_VISION_RANGE / 2;
}

UINT8 SOLDIERTYPE::ShockLevelPercent(void)
{
	if (gGameExternalOptions.ubMaxSuppressionShock == 0)
		return 0;

	return min(100, 100 * this->aiData.bShock / gGameExternalOptions.ubMaxSuppressionShock);
}

BOOLEAN SOLDIERTYPE::HighShockLevel(void)
{
	// if suppression shock is disabled
	if (gGameExternalOptions.ubMaxSuppressionShock == 0)
		return FALSE;

	if (this->ShockLevelPercent() >= this->aiData.bMorale)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::HighWoundShock(void)
{
	if (this->aiData.bWoundShock >= this->bBreath)
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CoweringShockLevel(void)
{
	// if suppression shock is disabled
	if (gGameExternalOptions.ubMaxSuppressionShock == 0)
		return FALSE;

	// check that character is cowering
	if (this->aiData.bShock >= gGameExternalOptions.ubMaxSuppressionShock)
	{
		return TRUE;
	}

	return FALSE;
}

// lower shock from suppression by this percent
INT8 SOLDIERTYPE::FearResistancePercent(void)
{
	INT8 bResistance = 0;

	if (gGameOptions.fNewTraitSystem)
	{
		// Squadleader's resistance to cowering
		if (HAS_SKILL_TRAIT(this, SQUADLEADER_NT))
		{
			bResistance += gSkillTraitValues.ubSLFearResistance * NUM_SKILL_TRAITS(this, SQUADLEADER_NT);
		}
		if (this->ubProfile != NO_PROFILE)
		{
			// Check for character traits
			if (gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_INTELLECTUAL)
			{
				bResistance -= 15;
			}
			else if (gMercProfiles[this->ubProfile].bCharacterTrait == CHAR_TRAIT_DAUNTLESS)
			{
				bResistance += 15;
			}
		}
	}

	// Flugente: personal fear resistance
	bResistance += this->GetFearResistanceBonus();

	// sevenfm: alcohol affects fear resistance
	if (GetDrunkLevel(this) == HUNGOVER)
		bResistance -= 25;
	else
		bResistance += 25 * GetDrunkLevel(this);

	bResistance = min(100, bResistance);
	bResistance = max(-100, bResistance);

	return bResistance;
}

UINT8 SoldierClassLevel(UINT8 ubSoldierClass)
{
	switch (ubSoldierClass)
	{
	case SOLDIER_CLASS_ELITE:
		return 3;
	case SOLDIER_CLASS_ARMY:
		return 2;
	case SOLDIER_CLASS_ADMINISTRATOR:
		return 1;
	case SOLDIER_CLASS_ELITE_MILITIA:
		return 3;
	case SOLDIER_CLASS_REG_MILITIA:
		return 2;
	case SOLDIER_CLASS_GREEN_MILITIA:
		return 1;
	}

	return 2;
}

UINT8 MaxMorale(UINT8 ubSoldierClass, INT8 bExpLevel)
{
	return 30 + 10 * SoldierClassLevel(ubSoldierClass) + 4 * bExpLevel;
}

/*
// Flugente: are we crouched against cover from a specific direction? WARNING: This does not suffice to determine our cover!
BOOLEAN	SOLDIERTYPE::IsCrouchedAgainstCoverFromDir( UINT8 aDirection )
{
// we must be active
if ( !bActive )
return FALSE;

// only valid directions, please
if ( aDirection >= NUM_WORLD_DIRECTIONS )
return FALSE;

// only possible if crouched
if ( gAnimControl[this->usAnimState].ubEndHeight != ANIM_CROUCH )
return FALSE;

// we must be in a sector
if ( !bInSector )
return FALSE;

// this is odd - invalid GridNo...
if ( TileIsOutOfBounds( this->sGridNo ) )
return FALSE;

// not in a car...
if ( this->flags.uiStatusFlags & (SOLDIER_DRIVER | SOLDIER_PASSENGER) )
return FALSE;

// we test whether we are crouched against cover in a specific direction, so determine the gridno to test
INT32 covergridno = NewGridNo( this->sGridNo, DirectionInc( aDirection ) );

// this is odd - invalid GridNo...
if ( TileIsOutOfBounds( covergridno ) )
return FALSE;

// people don't count
if ( WhoIsThere2( covergridno, this->pathing.bLevel ) != NOBODY )
return FALSE;

// if we can sit there, then it's obviously not dense enough for us to cover against it
if ( IsLocationSittable( covergridno, this->pathing.bLevel ) )
return FALSE;

INT8 adjacenttileheight = GetTallestStructureHeight( covergridno, this->pathing.bLevel );

if ( adjacenttileheight >= 2 )
return TRUE;

return FALSE;
}
*/
