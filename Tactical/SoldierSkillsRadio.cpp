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

//forward declarations of common classes to eliminate includes
class OBJECTTYPE;
#include "connect.h"

extern COVER_DRAW_MODE gubDrawMode;
extern MINES_DRAW_MODE gubDrawModeMine;

extern BOOLEAN HandleTBCheckCanCleanGun(BOOLEAN fAPCheck);
extern BOOLEAN HandleTBCheckDropBackpacks(BOOLEAN fAll);
extern BOOLEAN HandleTBCheckPickUpBackpacks(BOOLEAN fAll);
extern BOOLEAN HandleTBCheckAutoBandage(void);
extern BOOLEAN HandleTBCheckWaterDrum(void);
extern BOOLEAN HandleTBCheckBadWater(void);
extern BOOLEAN HandleTBCheckSwapGoggles(void);
extern BOOLEAN HandleTBCheckActiveMerc(void);
extern BOOLEAN HandleTBCheckCanCleanAllGuns(void);
extern BOOLEAN HandleTBCheckManageItems(void);
extern BOOLEAN HandleTBCheckMilitiaDropGear(void);
extern BOOLEAN HandleTBCheckMilitiaTakeGear(void);
extern BOOLEAN HandleTBCheckDrinkCanteen(BOOLEAN fAPCheck);
extern BOOLEAN HandleTBCheckOptionsMenu(void);

// check if Soldier can use the spell skillwise, with fAPCheck = TRUE also check current APs
BOOLEAN	SOLDIERTYPE::CanUseSkill(INT8 iSkill, BOOLEAN fAPCheck, INT32 sGridNo, INT8 bLevel)
{
	if ( fAPCheck )
	{
		if ( this->bCollapsed )
			return FALSE;
	}

	BOOLEAN canuse = FALSE;

	switch (iSkill)
	{
		// radio operator
		case SKILLS_RADIO_ARTILLERY:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_ARTILLERY), APBPConstants[BP_RADIO], FALSE)) && CanUseRadio())
			{
				// we also have to check whether we can really order a strike from a sector
				UINT32 sector = 0;
				if (this->CanAnyArtilleryStrikeBeOrdered(&sector))
					canuse = TRUE;
				// travnik: a captured SAM site covering our sector can also direct a strike
				else if (SAMArtillery::CanTeamOrderSAMArtilleryStrike(this->sSectorX, this->sSectorY, this->bTeam, this))
					canuse = TRUE;
			}
			break;

		case SKILLS_RADIO_JAM:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_JAM), APBPConstants[BP_RADIO], FALSE)) && CanUseRadio() && !ArtilleryStrikeActive(this->bTeam))
				canuse = TRUE;
			break;
		case SKILLS_RADIO_SCAN_FOR_JAM:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_SCAN_FOR_JAM), APBPConstants[BP_RADIO], FALSE)) && CanUseRadio())
				canuse = TRUE;
			break;
		case SKILLS_RADIO_LISTEN:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_LISTEN), APBPConstants[BP_RADIO], FALSE)) && CanUseRadio())
				canuse = TRUE;
			break;
		case SKILLS_RADIO_CALLREINFORCEMENTS:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_CALLREINFORCEMENTS), APBPConstants[BP_RADIO], FALSE)) && CanUseRadio())
				canuse = TRUE;
			break;
		case SKILLS_RADIO_DEMANDSURRENDER:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_DEMANDSURRENDER), APBPConstants[BP_RADIO], FALSE)) && CanUseRadio())
				canuse = TRUE;
			if (!gGameExternalOptions.fEnemyCanSurrender || (gWorldSectorX == gModSettings.ubMeanwhilePalaceSectorX && gWorldSectorY == gModSettings.ubMeanwhilePalaceSectorY))
				canuse = FALSE;

			break;
		case SKILLS_RADIO_TURNOFF:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_TURNOFF), APBPConstants[BP_RADIO], FALSE)) && (IsJamming() || IsScanning() || IsListening()))
				canuse = TRUE;
		break;

		case SKILLS_SPOTTER:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToSpot(this, sGridNo), 0, FALSE)) && CanSpot(sGridNo, bLevel))
				canuse = TRUE;
		break;

		case SKILLS_FOCUS:
			if ((!fAPCheck || EnoughPoints(this, GetAPsToFocus(this, sGridNo), 0, FALSE)) && CanFocus(sGridNo, bLevel))
				canuse = TRUE;
			break;

		case SKILLS_DRAG:
			// TODO: a better check would be whether we can drag anything at the moment - CanDrag is more used for a specific person
			if ((!fAPCheck || EnoughPoints(this, GetAPsToStartDrag(this, sGridNo), 0, FALSE)) && CanDragInPrinciple())
				canuse = TRUE;
			break;

		case SKILLS_COVERT:
			if(this->IsMercBodyType())
				canuse = TRUE;
			break;

		case SKILLS_DRIVER:
			if ((!fAPCheck || EnoughPoints(this, APBPConstants[AP_RADIO], APBPConstants[BP_RADIO], FALSE)) && (this->flags.uiStatusFlags & SOLDIER_DRIVER))
				canuse = TRUE;
			break;

		case SKILLS_OFFICER:
			//if ((!fAPCheck || EnoughPoints(this, APBPConstants[AP_RADIO], APBPConstants[BP_RADIO], FALSE)) && (HAS_SKILL_TRAIT(this, SQUADLEADER_NT)))
			if (HAS_SKILL_TRAIT(this, SQUADLEADER_NT))
				canuse = TRUE;
			break;
		
		case SKILLS_DISPLAY_OFF:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_OFF);
			break;
		case SKILLS_DISPLAY_MERC_VIEW:
			canuse = !(gubDrawMode == COVER_DRAW_MERC_VIEW && gubDrawModeMine == MINES_DRAW_OFF);
			break;
		case SKILLS_DISPLAY_ENEMY_VIEW:
			canuse = !(gubDrawMode == COVER_DRAW_ENEMY_VIEW && gubDrawModeMine == MINES_DRAW_OFF);
			break;
		case SKILLS_DISPLAY_TRAPS:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_PLAYERTEAM_NETWORKS);
			break;
		case SKILLS_DISPLAY_NETWORK:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NETWORKCOLOURING);
			break;
		case SKILLS_DISPLAY_DETECTOR:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_DETECT_ENEMY);
			break;
		case  SKILLS_DISPLAY_NETWORK_A:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_A);
			break;
		case SKILLS_DISPLAY_NETWORK_B:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_B);
			break;
		case SKILLS_DISPLAY_NETWORK_C:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_C);
			break;
		case SKILLS_DISPLAY_NETWORK_D:
			canuse = !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_D);
			break;
		case SKILLS_ACTION_COWER:
			canuse = CheckCanStartCower(fAPCheck);
			break;
		case SKILLS_ACTION_STOP_COWERING:
			canuse = CheckCanStopCower(fAPCheck);
			break;
		case SKILLS_ACTION_DRINK_CANTEEN:
			canuse = HandleTBCheckDrinkCanteen(fAPCheck);
			break;
		case SKILLS_ACTION_CLIMB:
			canuse = CheckCanClimb(fAPCheck);
			break;
		case SKILLS_ACTION_JUMP:
			canuse = CheckCanJumpWindow(fAPCheck);
			break;
		case SKILLS_ACTION_BREAK_WINDOW:
			canuse = CheckCanBreakWindow(fAPCheck);
			break;
		case SKILLS_ACTION_DRAG:
			canuse = CheckCanStartDrag(fAPCheck);
			break;
		case SKILLS_ACTION_STOP_DRAGGING:
			canuse = CheckCanStopDrag(fAPCheck);
			break;
		case SKILLS_ACTION_DROP_BACKPACK:
			canuse = CheckCanDropBackpack(fAPCheck);
			break;
		case SKILLS_ACTION_PICKUP_BACKPACK:
			canuse = CheckCanPickupBackpack(fAPCheck);
			break;
		case SKILLS_ACTION_CLEAN_GUN:
			canuse = HandleTBCheckCanCleanGun(fAPCheck);
			break;
		case SKILLS_WEAPON_FIRE_MODE:
			canuse = CheckCanSwitchFireMode(fAPCheck);			
			break;
		case SKILLS_WEAPON_SCOPE_MODE:
			canuse = CheckCanSwitchScopeMode(fAPCheck);			
			break;
		case SKILLS_WEAPON_RELOAD:
			canuse = CheckCanReload(fAPCheck);			
			break;
		case SKILLS_WEAPON_UNJAM:
			canuse = CheckCanUnjam(fAPCheck);			
			break;
		case SKILLS_WEAPON_TRANSFORM:
			canuse = CheckCanTransform(fAPCheck);			
			break;
		case SKILLS_WEAPON_SWITCH_LASER:
			canuse = CheckCanSwitchLaser(fAPCheck);			
			break;
		case SKILLS_WEAPON_SWITCH_FLASHLIGHT:
			canuse = CheckCanSwitchFlashlight(fAPCheck);			
			break;
		case SKILLS_WEAPON_SWITCH_SCOPE:
			canuse = CheckCanSwithScope(fAPCheck);
			break;
		case SKILLS_WEAPON_SWITCH_STOCK:
			canuse = CheckCanSwitchStock(fAPCheck);
			break;
		case SKILLS_SQUAD_TOGGLE_STEALTH:
			canuse = CheckCanSquadToggleStealth();
			break;
		case SKILLS_SQUAD_DROP_BACKPACKS:
			canuse = CheckCanSquadDropBackpacks();
			break;
		case SKILLS_SQUAD_PICKUP_BACKPACKS:
			canuse = CheckCanSquadPickupBackpacks();
			break;
		case SKILLS_SECTOR_AUTO_BANDAGE:
			canuse = HandleTBCheckAutoBandage();
			break;
		case SKILLS_SECTOR_DROP_BACKPACKS:
			canuse = HandleTBCheckDropBackpacks(TRUE);
			break;
		case SKILLS_SECTOR_PICKUP_BACKPCAKS:
			canuse = HandleTBCheckPickUpBackpacks(TRUE);
			break;
		case SKILLS_SECTOR_RELOAD_ALL:
			canuse = HandleTBCheckActiveMerc();
			break;
		case SKILLS_SECTOR_SWAP_GOGGLES:
			canuse = HandleTBCheckSwapGoggles();
			break;
		case SKILLS_SECTOR_REFILL_BAD_WATER:
			canuse = HandleTBCheckBadWater();
			break;
		case SKILLS_SECTOR_REFILL_WATER_DRUM:
			canuse = HandleTBCheckWaterDrum();
			break;
		case SKILLS_SECTOR_CLEAN_ALL_GUNS:
			canuse = HandleTBCheckCanCleanAllGuns();
			break;
		case SKILLS_SECTOR_MILITIA_DROP_GEAR:
			canuse = HandleTBCheckMilitiaDropGear();
			break;
		case SKILLS_SECTOR_MILITIA_TAKE_GEAR:
			canuse = HandleTBCheckMilitiaTakeGear();
			break;
		case SKILLS_INVENTORY_MOVE_ITEMS:
		case SKILLS_INVENTORY_SORT_ITEMS:
		case SKILLS_INVENTORY_MERGE_ITEMS:
		case SKILLS_INVENTORY_REMOVE_UNLOAD:
		case SKILLS_INVENTORY_ORGANIZE_ITEMS:
		case SKILLS_INVENTORY_AMMO_BOXES:
		case SKILLS_INVENTORY_AMMO_CRATES:
			canuse = HandleTBCheckManageItems();
			break;
		default:
		break;
	}
	
	return( canuse );
}

extern void HandleTBClimb(void);
extern void HandleTBJumpThroughWindow(void);
extern void HandleTBBreakWindow(void);
extern void HandleTBStartDrag(void);
extern void HandleTBStopDrag(void);
extern void HandleTBStartCower(void);
extern void HandleTBStopCower(void);
extern void HandleTBDropBackpack(void);
extern void HandleTBPickupBackpack(void);
extern void HandleCleanWeapons(BOOLEAN fEntireTeam);
extern void SetScopeMode(INT32 usMapPos);
extern INT32 sTraitsMenuTargetGridNo;
extern void HandleTBReload(void);
extern void HandleTBUnjamGun(void);
extern void HandleTacticalTransformItem(void);
extern void HandleTacticalTransformLaser(void);
extern void HandleTacticalTransformFlashlight(void);
extern void HandleTacticalTransformScope(void);
extern void HandleTacticalTransformStock(void);
extern void HandleTBToggleStealthAll(void);
extern void HandleTBDropBackpacks(BOOLEAN fAll);
extern void HandleTBPickUpBackpacks(BOOLEAN fAll);
extern void BeginAutoBandage();
extern void HandleTBReloadAll(void);
extern void HandleTBSwapGoggles(void);
extern void HandleTBSwapGoggles(void);
extern void HandleTacticalMoveItems();
extern void StackAndSort(BOOLEAN fRestrictToAmmo);
extern void SeparateItems(void);
extern void HandleTacticalAmmoCrates(UINT8 magType);
extern void HandleTacticalDrinkCanteen(void);

// use a skill. For safety reasons, this calls CanUseSkill again
BOOLEAN SOLDIERTYPE::UseSkill(UINT8 iSkill, INT32 usMapPos, INT8 bLevel, UINT32 ID)
{
	if (!CanUseSkill(iSkill, TRUE, usMapPos))
	{
		if(this->bTeam == gbPlayerNum)
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_CANNOT_USE_SKILL ] );
		else
			DebugMiscInfo(String("[%d] cannot use skill %d: spot %d level %d if %d", this->ubID, iSkill, usMapPos, bLevel, ID));

		return FALSE;
	}

	switch ( iSkill )
	{
		// radio operator
	// the call for SKILLS_RADIO_ARTILLERY is only used by the AI
	case SKILLS_RADIO_ARTILLERY:
		{
			UINT32 sector = 0;
			if ( this->CanAnyArtilleryStrikeBeOrdered(&sector) )
			{
				return OrderArtilleryStrike(sector, usMapPos, this->bTeam );
			}
			// travnik: fallback - artillery strike via a captured SAM site covering this sector
			else if ( SAMArtillery::CanTeamOrderSAMArtilleryStrike( this->sSectorX, this->sSectorY, this->bTeam, this ) )
			{
				return OrderSAMArtilleryStrike( usMapPos );
			}
		}
		break;

	case SKILLS_RADIO_JAM:
		return JamCommunications();
		break;

	case SKILLS_RADIO_SCAN_FOR_JAM:
		return ScanForJam();
		break;

	case SKILLS_RADIO_LISTEN:
		return RadioListen();
		break;

	case SKILLS_RADIO_CALLREINFORCEMENTS:
		// called separately
		//return RadioCallReinforcements();
		break;

	case SKILLS_RADIO_DEMANDSURRENDER:
		return RadioDemandSurrender();
		break;

	case SKILLS_RADIO_TURNOFF:
		return SwitchOffRadio();
		break;

	case SKILLS_SPOTTER:
		return BecomeSpotter(usMapPos, bLevel);
		break;

	case SKILLS_FOCUS:
		// activating skill on same gridno again deactivates it
		return StartFocusing(usMapPos, bLevel);
		break;

	case SKILLS_DRAG:
		if (this->AnimEndHeight() != ANIM_CROUCH)
		{
			HandleStanceChangeFromUIKeys(ANIM_CROUCH);
		}
		if (usMapPos != NOWHERE)
			SetDragOrderStructure(usMapPos);
		else if (ID < NOBODY)
			SetDragOrderPerson(ID);
		else
			SetDragOrderCorpse(ID - NOBODY);

		return TRUE;
		break;

	case SKILLS_COVERT:
		//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"use covert skill ID %d", ID);
		if (ID == 1)
		{
			if (gusSelectedSoldier != NOBODY)
			{
				SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];

				pSoldier->Disguise(TRUE);

				if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
				{
					pSoldier->usSoldierFlagMask2 |= SOLDIER_COVERT_AUTO_DISGUISE;
					pSoldier->SpySelfTest();
				}
			}
		}
		else if (ID == 2)
		{
			if (gusSelectedSoldier != NOBODY)
			{
				SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];

				if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
				{
					pSoldier->usSoldierFlagMask2 &= ~SOLDIER_COVERT_AUTO_DISGUISE;
					pSoldier->LooseDisguise();
				}
			}
		}
		else if (ID == 3)
		{
			if (gusSelectedSoldier != NOBODY)
			{
				SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
				if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
					pSoldier->SpySelfTest();
			}
		}
		return TRUE;
		break;

	case SKILLS_DRIVER:
		if (ID == 1)
		{
			if (gusSelectedSoldier != NOBODY)
			{
				SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
				if (pSoldier && pSoldier->flags.uiStatusFlags & (SOLDIER_DRIVER))
				{
					DeductPoints(this, APBPConstants[AP_RADIO], APBPConstants[BP_RADIO], DISABLED_INTERRUPT);

					PlayMiscSound("CarHorn", MIDVOLUME, this->sGridNo);
				}
			}
		}
		else if (ID == 2)
		{
			if (gusSelectedSoldier != NOBODY)
			{
				SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
				if (pSoldier && pSoldier->flags.uiStatusFlags & (SOLDIER_DRIVER))
				{
					// find vehicle
					SOLDIERTYPE* pVehicle = GetSoldierStructureForVehicle(pSoldier->iVehicleId);

					if (pVehicle)
					{
						DeductPoints(this, APBPConstants[AP_RADIO], APBPConstants[BP_RADIO], DISABLED_INTERRUPT);

						if (pVehicle->usSoldierFlagMask2 & SOLDIER_VEHICLE_FLASHLIGHT)
						{
							PlayJA2Sample(SM_SWITCH2_OUT, RATE_11025, MIDVOLUME, 1, SoundDir(this->sGridNo));
							pVehicle->usSoldierFlagMask2 &= ~SOLDIER_VEHICLE_FLASHLIGHT;
						}
						else
						{
							PlayJA2Sample(SM_SWITCH2_IN, RATE_11025, MIDVOLUME, 1, SoundDir(this->sGridNo));
							pVehicle->usSoldierFlagMask2 |= SOLDIER_VEHICLE_FLASHLIGHT;
						}

						pVehicle->HandleFlashLights();
						HandleSight(pVehicle, SIGHT_LOOK);
					}					
				}
			}
		}
		else if (ID == 3)
		{
			if (gusSelectedSoldier != NOBODY)
			{
				SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
				if (pSoldier && pSoldier->flags.uiStatusFlags & (SOLDIER_DRIVER))
				{
					// find vehicle
					SOLDIERTYPE* pVehicle = GetSoldierStructureForVehicle(pSoldier->iVehicleId);

					if (pVehicle)
					{
						DeductPoints(this, APBPConstants[AP_RADIO], APBPConstants[BP_RADIO], DISABLED_INTERRUPT);

						if (pVehicle->usSoldierFlagMask2 & SOLDIER_VEHICLE_MUSIC)
						{
							PlayJA2Sample(SM_SWITCH2_OUT, RATE_11025, MIDVOLUME, 1, SoundDir(this->sGridNo));
							pVehicle->usSoldierFlagMask2 &= ~SOLDIER_VEHICLE_MUSIC;
						}
						else
						{
							PlayJA2Sample(SM_SWITCH2_IN, RATE_11025, MIDVOLUME, 1, SoundDir(this->sGridNo));
							pVehicle->usSoldierFlagMask2 |= SOLDIER_VEHICLE_MUSIC;							
						}
						MusicPlay("CarMusic");
						/*if (MusicGetVolume() == 0)
							MusicSetVolume(25)*/
						/*MusicSetVolume(0);
						SetSSA();*/
					}
				}
			}
		}
		break;

	case SKILLS_OFFICER:
		if (ID == 1)
		{
			//DeductPoints(this, APBPConstants[AP_RADIO], APBPConstants[BP_RADIO], DISABLED_INTERRUPT);
			gubRadioCursorMode = 2;
			guiPendingOverrideEvent = R_CHANGE_TO_RADIO;
			//return TRUE;
		}

		break;

	case SKILLS_DISPLAY_OFF:
		gubDrawModeMine = MINES_DRAW_OFF;
		gubDrawMode = COVER_DRAW_OFF;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_MERC_VIEW:
		gubDrawMode = COVER_DRAW_MERC_VIEW;
		gubDrawModeMine = MINES_DRAW_OFF;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_ENEMY_VIEW:
		gubDrawMode = COVER_DRAW_ENEMY_VIEW;
		gubDrawModeMine = MINES_DRAW_OFF;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_TRAPS:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_PLAYERTEAM_NETWORKS;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_NETWORK:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NETWORKCOLOURING;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_DETECTOR:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_DETECT_ENEMY;
		DisplayMines(TRUE);
		break;
	case  SKILLS_DISPLAY_NETWORK_A:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_A;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_NETWORK_B:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_B;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_NETWORK_C:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_C;
		DisplayMines(TRUE);
		break;
	case SKILLS_DISPLAY_NETWORK_D:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_D;
		DisplayMines(TRUE);
		break;
	case SKILLS_ACTION_COWER:
		HandleTBStartCower();
		break;
	case SKILLS_ACTION_STOP_COWERING:
		HandleTBStopCower();
		break;
	case SKILLS_ACTION_DRINK_CANTEEN:
		HandleTacticalDrinkCanteen();
		break;
	case SKILLS_ACTION_CLIMB:
		if (gusSelectedSoldier != NOBODY && MercPtrs[gusSelectedSoldier])
		{
			MercPtrs[gusSelectedSoldier]->SoldierGotoStationaryStance();
			HandleTBClimb();
			//guiPendingOverrideEvent = A_CHANGE_TO_MOVE;
		}
		break;
	case SKILLS_ACTION_JUMP:
		HandleTBJumpThroughWindow();
		break;
	case SKILLS_ACTION_BREAK_WINDOW:
		HandleTBBreakWindow();
		break;
	case SKILLS_ACTION_DRAG:
		HandleTBStartDrag();
		break;
	case SKILLS_ACTION_STOP_DRAGGING:
		HandleTBStopDrag();
		break;
	case SKILLS_ACTION_DROP_BACKPACK:
		HandleTBDropBackpack();		
		break;
	case SKILLS_ACTION_PICKUP_BACKPACK:
		HandleTBPickupBackpack();
		break;
	case SKILLS_ACTION_CLEAN_GUN:
		CleanWeapons(FALSE);
		break;
	case SKILLS_WEAPON_FIRE_MODE:
		if (gusSelectedSoldier != NOBODY)
		{
			ChangeWeaponMode(MercPtrs[gusSelectedSoldier]);
		}
		break;
	case SKILLS_WEAPON_SCOPE_MODE:
		SetScopeMode(sTraitsMenuTargetGridNo);
		break;
	case SKILLS_WEAPON_RELOAD:
		HandleTBReload();
		break;
	case SKILLS_WEAPON_UNJAM:
		HandleTBUnjamGun();
		break;
	case SKILLS_WEAPON_TRANSFORM:
		HandleTacticalTransformItem();
		break;
	case SKILLS_WEAPON_SWITCH_LASER:
		HandleTacticalTransformLaser();
		break;
	case SKILLS_WEAPON_SWITCH_FLASHLIGHT:
		HandleTacticalTransformFlashlight();
		break;
	case SKILLS_WEAPON_SWITCH_SCOPE:
		HandleTacticalTransformScope();
		break;
	case SKILLS_WEAPON_SWITCH_STOCK:
		HandleTacticalTransformStock();
		break;
	case SKILLS_SQUAD_TOGGLE_STEALTH:
		HandleTBToggleStealthAll();
		break;
	case SKILLS_SQUAD_DROP_BACKPACKS:
		HandleTBDropBackpacks(FALSE);
		break;
	case SKILLS_SQUAD_PICKUP_BACKPACKS:
		HandleTBPickUpBackpacks(FALSE);
		break;
	case SKILLS_SECTOR_AUTO_BANDAGE:
		BeginAutoBandage();
		break;
	case SKILLS_SECTOR_DROP_BACKPACKS:
		HandleTBDropBackpacks(TRUE);
		break;
	case SKILLS_SECTOR_PICKUP_BACKPCAKS:
		HandleTBPickUpBackpacks(TRUE);
		break;
	case SKILLS_SECTOR_RELOAD_ALL:
		HandleTBReloadAll();
		break;
	case SKILLS_SECTOR_SWAP_GOGGLES:
		HandleTBSwapGoggles();
		break;
	case SKILLS_SECTOR_REFILL_BAD_WATER:
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[BAD_WATER_REFILL]);
		SectorFillCanteens(TRUE);
		break;
	case SKILLS_SECTOR_REFILL_WATER_DRUM:
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[WATER_DRUM_REFILL]);
		SectorFillCanteensFromWaterDrum();
		break;
	case SKILLS_SECTOR_CLEAN_ALL_GUNS:
		HandleCleanWeapons(TRUE);
		break;
	case SKILLS_SECTOR_MILITIA_DROP_GEAR:
		TeamDropAll(MILITIA_TEAM);
		break;
	case SKILLS_SECTOR_MILITIA_TAKE_GEAR:
		TeamRestock(MILITIA_TEAM);
		break;
	case SKILLS_INVENTORY_MOVE_ITEMS:
		HandleTacticalMoveItems();
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pImpButtonText[11]);
		break;
	case SKILLS_INVENTORY_SORT_ITEMS:
		StackAndSort(TRUE);
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pImpButtonText[11]);
		break;
	case SKILLS_INVENTORY_MERGE_ITEMS:
		StackAndSort(FALSE);
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pImpButtonText[11]);
		break;
	case SKILLS_INVENTORY_REMOVE_UNLOAD:
		SeparateItems();
		break;
	case SKILLS_INVENTORY_ORGANIZE_ITEMS:
		SeparateItems();
		StackAndSort(TRUE);
		break;
	case SKILLS_INVENTORY_AMMO_BOXES:
		HandleTacticalAmmoCrates(AMMO_BOX);
		break;
	case SKILLS_INVENTORY_AMMO_CRATES:
		HandleTacticalAmmoCrates(AMMO_CRATE);
		break;
	default:
		break;
	}

	return FALSE;
}

// is the AI allowed to use a skill? we have to check how much breath and life using this skill would cost, as otherwise the AI might commit suicide by casting
BOOLEAN SOLDIERTYPE::IsAIAllowedtoUseSkill( INT8 iSkill )
{
	if ( CanUseSkill(iSkill, TRUE, NOWHERE, 0) )
	{
		return TRUE;
	}

	return FALSE;
}

static CHAR16 skilldescarray[500];

// print a small description of the skill if we can use it, or its requirements if we cannot
STR16	SOLDIERTYPE::PrintSkillDesc( INT8 iSkill )
{		
	if (CanUseSkill(iSkill, TRUE) || iSkill >= SKILLS_ACTION_FIRST)
	{
		return pTraitSkillsMenuDescStrings[iSkill];
	}
	else
	{
		CHAR16	atStr[200];
		swprintf(skilldescarray, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_REQ]);

		if ( iSkill >= SKILLS_RADIO_FIRST && iSkill <= SKILLS_RADIO_LAST )
		{
			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_AP], GetAPsToUseRadioSet(iSkill));
			wcscat( skilldescarray, atStr );
		}

		switch (iSkill)
		{
			// radio operator
		case SKILLS_RADIO_ARTILLERY:
		case SKILLS_RADIO_JAM:
		case SKILLS_RADIO_SCAN_FOR_JAM:
		case SKILLS_RADIO_LISTEN:
		case SKILLS_RADIO_CALLREINFORCEMENTS:
		case SKILLS_RADIO_DEMANDSURRENDER:
		case SKILLS_RADIO_TURNOFF:
			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_TXT], gzMercSkillTextNew[RADIO_OPERATOR_NT]);
			wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_TXT], New113Message[MSG113_WORKING_RADIO_SET]);
			wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_DEAFENED]);
			wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_WALKMAN]);
			wcscat(skilldescarray, atStr);
			break;

		case SKILLS_SPOTTER:
			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_AP], APBPConstants[AP_SPOTTER]);
			wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_TXT], New113Message[MSG113_BINOCULAR]);
			wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_TXT], New113Message[MSG113_PATIENCE]);
			wcscat(skilldescarray, atStr);
			break;

		case SKILLS_FOCUS:

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_VISIBLE_SPOT]);
			wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_AIMEDGUN]);
			wcscat(skilldescarray, atStr);
			break;

		case SKILLS_DRAG:
			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_PRONEPERSONORCORPSE]);
			wcscat(skilldescarray, atStr);
			break;

		case SKILLS_DRIVER:
			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_AP], APBPConstants[AP_RADIO]);
			wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_VEHICLE]);
			wcscat(skilldescarray, atStr);
			break;

		case SKILLS_OFFICER:
			//swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_X_AP], APBPConstants[AP_RADIO]);
			//wcscat(skilldescarray, atStr);

			swprintf(atStr, pTraitSkillsDenialStrings[TEXT_SKILL_DENIAL_SQUADLEADER]);
			wcscat(skilldescarray, atStr);

			break;

		default:
			break;
		}
	}
	
	return skilldescarray;
}

BOOLEAN SOLDIERTYPE::CanUseRadio(BOOLEAN fCheckForAP)
{
	// new inventory system required, as the radio set has to be in a specific slot
	if ( !UsingNewInventorySystem() )
		return FALSE;

	if (!gGameOptions.fNewTraitSystem)
		return FALSE;

	// only radio operators can use this equipment
	if (!NUM_SKILL_TRAITS(this, RADIO_OPERATOR_NT))
		return FALSE;

	// sevenfm: cannot use radio when deafened or listening to music
	if (this->bDeafenedCounter > 0 || HasWalkmanOn(this) && this->IsSoldierPC() || this->bBlindedCounter)
		return FALSE;

	// if we check whether we have enough AP, exit if we don't
	if (fCheckForAP && !EnoughPoints(this, GetAPsToUseRadioSet(SKILLS_RADIO_TURNOFF), 0, FALSE))
		return FALSE;

	// only player mercs use new inventory system
	if ( this->bTeam == OUR_TEAM )
	{
		OBJECTTYPE* pObj = &(inv[CPACKPOCKPOS]);

		if ( pObj && HasItemFlag(pObj->usItem, RADIO_SET) )
		{
			//search power pack
			attachmentList::iterator iterend = (*pObj)[0]->attachments.end();
			for (attachmentList::iterator iter = (*pObj)[0]->attachments.begin(); iter != iterend; ++iter)
			{
				// do we have a power pack on our armor?
				if ( iter->exists() && HasItemFlag(iter->usItem, POWER_PACK) )
				{
					// Hack (or clever use of unused memory, depending on your view):
					// data.bTemperature has to exist on all items, as it is used on weapons and certain attachments (barrels)
					// It isn't used on armor... that's why we can use it now. The idea is that the temperature of the power pack represents its available energy.
					// The cooling down represents its energy depleting.
					if ( (*iter)[0]->data.bTemperature > 0.0f )
						return( TRUE );
				}
			}
		}
	}
	else
	{
		INT8 invsize = (INT8)inv.size();									// remember inventorysize, so we don't call size() repeatedly
		for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop)
		{
			if (inv[bLoop].exists() )
			{
				OBJECTTYPE* pObj = &(inv[bLoop]);

				if ( pObj && HasItemFlag(pObj->usItem, RADIO_SET) )
				{
					//search power pack
					attachmentList::iterator iterend = (*pObj)[0]->attachments.end();
					for (attachmentList::iterator iter = (*pObj)[0]->attachments.begin(); iter != iterend; ++iter)
					{
						// do we have a power pack on our armor?
						if ( iter->exists() && HasItemFlag(iter->usItem, POWER_PACK) )
						{
							// Hack (or clever use of unused memory, depending on your view):
							// data.bTemperature has to exist on all items, as it is used on weapons and certain attachments (barrels)
							// It isn't used on armor... that's why we can use it now. The idea is that the temperature of the power pack represents its available energy.
							// The cooling down represents its energy depleting.
							if ( (*iter)[0]->data.bTemperature > 0.0f )
								return( TRUE );
						}
					}
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::UseRadio(INT8 bSkill)
{
	BOOLEAN success = FALSE;

	// new inventory system required, as the radio set has to be in a specific slot
	if ( UsingNewInventorySystem() )
	{
		// only player mercs use new inventory system
		if ( this->bTeam == OUR_TEAM )
		{
			// check for fail depending on status of radio set
			OBJECTTYPE* pObj = &(inv[CPACKPOCKPOS]);

			if ( pObj && HasItemFlag(pObj->usItem, RADIO_SET) )
			{
				// status % chance of success
				if ( Chance( (*pObj)[0]->data.objectStatus ) )
					success = TRUE;
			}
		}
		else
		{
			INT8 invsize = (INT8)inv.size();									// remember inventory size, so we don't call size() repeatedly
			for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop)
			{
				if (inv[bLoop].exists() )
				{
					OBJECTTYPE* pObj = &(inv[bLoop]);

					if ( pObj && HasItemFlag(pObj->usItem, RADIO_SET) )
					{
						// status % chance of success
						if ( Chance( (*pObj)[0]->data.objectStatus ) )
							success = TRUE;

						break;
					}
				}
			}
		}
	}

	// even if we fail, we still use up AP, use animation an use up batteries
	DepleteActiveRadioSetEnergy(TRUE);

	this->StartRadioAnimation();

	DeductPoints(this, GetAPsToUseRadioSet(bSkill), APBPConstants[BP_RADIO], 0);

	// we gain a bit of experience... - even more if we are the one who began the communication
	StatChange( this, EXPERAMT, this->bInSector ? 8 : 4, TRUE );
	StatChange( this, MECHANAMT,	1, TRUE );
	
	if ( !success )
	{
		RadioFail();
		return FALSE;
	}

	return TRUE;
}

BOOLEAN SOLDIERTYPE::HasMortar(BOOLEAN fCheckAmmo)
{
	INT8 invsize = (INT8)inv.size();									// remember inventorysize, so we don't call size() repeatedly
	for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop)
	{
		if (inv[bLoop].exists() == true && 
			Item[inv[bLoop].usItem].mortar &&
			(!fCheckAmmo || EnoughAmmo(this, FALSE, bLoop) || FindLaunchable(this, bLoop) != NO_SLOT))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::GetSlotOfSignalShellIfMortar(UINT8* pbLoop)
{
	UINT16 mortaritem = 0;

	INT8 invsize = (INT8)inv.size();									// remember inventorysize, so we don't call size() repeatedly
	for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop)
	{
		if (inv[bLoop].exists() == true && Item[inv[bLoop].usItem].mortar )
		{
			mortaritem = inv[bLoop].usItem;
			break;
		}
	}

	if ( mortaritem )
	{
		for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop)
		{
			if (inv[bLoop].exists() == true )
			{
				if ( Item[inv[bLoop].usItem].usItemClass == IC_BOMB && HasItemFlag(inv[bLoop].usItem, SIGNAL_SHELL) && ValidLaunchable( inv[bLoop].usItem, mortaritem ) )
				{
					(*pbLoop) = bLoop;
					return TRUE;
				}

				if ( Item[inv[bLoop].usItem].mortar )
				{
					OBJECTTYPE* pAttObj =  FindAttachmentByClass( &(inv[bLoop]), IC_BOMB );

					if ( pAttObj )
					{
						if ( HasItemFlag(inv[bLoop].usItem, SIGNAL_SHELL) )
						{
							(*pbLoop) = bLoop;
							return TRUE;
						}
					}
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CanAnyArtilleryStrikeBeOrdered(UINT32* pSectorID)		// can any artillery strikes be ordered by this guy's team from the neighbouring sectors?
{
	if ( !gSkillTraitValues.fROAllowArtillery )
		return FALSE;

	if ( this->bSectorZ )
		return FALSE;

	// if we are AI-controlled, we have to wait for our timer to run out
	if ( this->bTeam != gbPlayerNum && this->usSkillCounter[SOLDIER_COUNTER_RADIO_ARTILLERY] )
		return FALSE;

	// check whether we can call artillery from the 4 adjacent sectors
	for (UINT8 i = 0; i < 4; ++i)
	{
		INT16 loopX = this->sSectorX;
		INT16 loopY = this->sSectorY;

		if ( i == 0 )		++loopY;
		else if ( i == 1 )	++loopX;
		else if ( i == 2 )	--loopY;
		else if ( i == 3 )	--loopX;

		if ( loopX < 1 || loopX >= MAP_WORLD_X - 1 || loopY < 1 || loopY >= MAP_WORLD_Y - 1 )
			continue;
		
		// as the player team can order artillery from the militia, we have to check that too.
		if ( IsValidArtilleryOrderSector( loopX, loopY, this->bSectorZ, this->bTeam ) || (this->bTeam == gbPlayerNum && IsValidArtilleryOrderSector( loopX, loopY, this->bSectorZ, MILITIA_TEAM )) )
		{
			*pSectorID = (UINT32)SECTOR( loopX, loopY );
			return TRUE;
		}
	}

	return FALSE;
}

UINT16 GetArtilleryAmmoExplosiveType( UINT8 ubAmmoIndex )
{
	switch ( ubAmmoIndex )
	{
	case ARTILLERY_AMMO_SMOKE:		return EXPLOSV_SMOKE;
	case ARTILLERY_AMMO_TEARGAS:	return EXPLOSV_TEARGAS;
	case ARTILLERY_AMMO_MUSTARDGAS:	return EXPLOSV_MUSTGAS;
	case ARTILLERY_AMMO_NAPALM:		return EXPLOSV_BURNABLEGAS;
	case ARTILLERY_AMMO_HE:
	default:						return EXPLOSV_NORMAL;
	}
}

UINT32 GetArtilleryAmmoCost( UINT8 ubAmmoIndex )
{
	if ( ubAmmoIndex >= ARTILLERY_AMMO_MAX )
		return 0;

	// base cost scaled linearly by player progress: at 100% progress it is changed by sVOArtilleryAmmoCostProgress percent
	INT64 llPercent = 100 + (INT64)gSkillTraitValues.sVOArtilleryAmmoCostProgress[ubAmmoIndex] * HighestPlayerProgressPercentage() / 100;
	if ( llPercent < 0 )
		llPercent = 0;

	return (UINT32)( (INT64)gSkillTraitValues.usVOArtilleryAmmoCost[ubAmmoIndex] * llPercent / 100 );
}

BOOLEAN IsArtilleryAmmoAllowed( UINT8 ubAmmoIndex )
{
	if ( ubAmmoIndex >= ARTILLERY_AMMO_MAX )
		return FALSE;

	if ( !gSkillTraitValues.fVOArtilleryAmmoAllowed[ubAmmoIndex] )
		return FALSE;

	if ( HighestPlayerProgressPercentage() < gSkillTraitValues.ubVOArtilleryAmmoMinProgress[ubAmmoIndex] )
		return FALSE;

	// a shell of this type must exist. HE falls back to the hardcoded mortar shell
	UINT16 usItem = GetMortarShellOfType( GetArtilleryAmmoExplosiveType( ubAmmoIndex ) );
	if ( usItem == 0 && ubAmmoIndex == ARTILLERY_AMMO_HE )
		usItem = MORTAR_SHELL;

	return usItem != 0 && ItemIsMortarShell( usItem );
}

BOOLEAN SOLDIERTYPE::OrderArtilleryStrike( UINT32 usSectorNr, INT32 sTargetGridNo, UINT8 bTeam, INT8 bAmmoIndex )
{
	if ( !CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_CANNOT_USE_SKILL ] );
		return FALSE;
	}

	// militia strike with a chosen shell type: check config, progress and funds before anything is used up
	UINT32 uiArtilleryCost = 0;
	if ( bTeam == MILITIA_TEAM && bAmmoIndex >= 0 )
	{
		if ( bAmmoIndex >= ARTILLERY_AMMO_MAX || !IsArtilleryAmmoAllowed( (UINT8)bAmmoIndex ) )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ARTILLERY_AMMO_UNAVAILABLE ] );
			return FALSE;
		}

		uiArtilleryCost = GetArtilleryAmmoCost( (UINT8)bAmmoIndex );
		if ( uiArtilleryCost > 0 && LaptopSaveInfo.iCurrentBalance < (INT32)uiArtilleryCost )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ARTILLERY_NOT_ENOUGH_MONEY ] );
			return FALSE;
		}
	}

	// check whether radio frequencies are jammed. Not possible to do this in CanUseSkill(), as CanUseRadio() only checks if we theoretically
	if ( SectorJammed() )
	{
		// only display message and play sound on our team - no need to signify to player that AI is trying to call in artillery
		if ( bTeam == OUR_TEAM ||  bTeam == MILITIA_TEAM )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_RADIO_JAMMED_NO_COMMUNICATION ] );		
			PlayJA2SampleFromFile( "Sounds\\radioerror.wav", RATE_11025, SoundVolume( MIDVOLUME, this->sGridNo ), 1, SoundDir( this->sGridNo ) );
		}
		
		return FALSE;
	}

	// sector number is in UINT32, even though INT16 would be normal
	INT16 sSectorX = SECTORX( (UINT8)usSectorNr );
	INT16 sSectorY = SECTORY( (UINT8)usSectorNr );

	// just to make sure...
	if ( !IsValidArtilleryOrderSector( sSectorX, sSectorY, this->bSectorZ, bTeam ) )
		return FALSE;

	// use the radio, this handles animation, batteries etc.
	if (!UseRadio(SKILLS_RADIO_ARTILLERY))
		return FALSE;

	// stop other radio activities
	SwitchOffRadio();

	// determine from where the shells will come
	INT32 sStartingGridNo = gMapInformation.sNorthGridNo;
	if ( sSectorX < this->sSectorX )
		sStartingGridNo = gMapInformation.sWestGridNo;
	else if ( sSectorX > this->sSectorX )
		sStartingGridNo = gMapInformation.sEastGridNo;
	else if ( sSectorY > this->sSectorY )
		sStartingGridNo = gMapInformation.sSouthGridNo;

	if (sStartingGridNo == -1)
		sStartingGridNo = gMapInformation.sCenterGridNo;
	
	if ( TileIsOutOfBounds(sStartingGridNo) )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[ MSG113_INCORRECT_GRIDNO_ARTILLERY ]);
		return FALSE;
	}

	static UINT16 usSignalShellIndex = 1700;
	if (!HasItemFlag(usSignalShellIndex, SIGNAL_SHELL) && !GetFirstItemWithFlag(&usSignalShellIndex, SIGNAL_SHELL))
	{
		ScreenMsg(FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_NO_SIGNAL_SHELL]);
		return FALSE;
	}

	// if a strike is ordered from the ENEMY_TEAM or MILITIA_TEAM, the number of mortars depends on the number of enemies/militia in that sector
	// number of waves depends on the number and quality of enemies/soldiers
	// only HE shells will be fired this way
	if ( bTeam == ENEMY_TEAM || bTeam == MILITIA_TEAM )
	{
		INT16 nummortars = 0;	// number of mortars determines size of wave (1 - 4)
		INT16 numwaves	 = 0;	// number of waves
		INT16 numshells  = 0;	// number of shells
		INT16 numwavesMax = (INT16)Explosive[Item[usSignalShellIndex].ubClassIndex].ubDuration;
			
		SECTORINFO *pSector = &SectorInfo[ SECTOR( sSectorX, sSectorY ) ];

		if ( bTeam == ENEMY_TEAM )
		{
			// we also have to account for mobile groups
			GROUP *pGroup = gpGroupList;
			while( pGroup )
			{
				if( !pGroup->fPlayer && !pGroup->fVehicle && pGroup->ubSectorX == sSectorX && pGroup->ubSectorY == sSectorY )
				{
					nummortars += pGroup->ubGroupSize;
					numshells  += gSkillTraitValues.usVOMortarPointsTroop * pGroup->ubGroupSize;
				}
				pGroup = pGroup->next;
			}

			nummortars	+= pSector->ubNumAdmins + pSector->ubNumTroops + pSector->ubNumElites;
			nummortars  /= gSkillTraitValues.usVOMortarCountDivisor;
			numshells   +=  gSkillTraitValues.usVOMortarPointsAdmin * pSector->ubNumAdmins + gSkillTraitValues.usVOMortarPointsTroop * pSector->ubNumTroops + gSkillTraitValues.usVOMortarPointsElite * pSector->ubNumElites;
		}
		else if ( bTeam == MILITIA_TEAM )
		{
			nummortars	= (SectorInfo[usSectorNr].ubNumberOfCivsAtLevel[ GREEN_MILITIA ] + SectorInfo[usSectorNr].ubNumberOfCivsAtLevel[ REGULAR_MILITIA ] + SectorInfo[usSectorNr].ubNumberOfCivsAtLevel[ ELITE_MILITIA ]) / gSkillTraitValues.usVOMortarCountDivisor;
			numshells   = gSkillTraitValues.usVOMortarPointsAdmin * SectorInfo[usSectorNr].ubNumberOfCivsAtLevel[ GREEN_MILITIA ] + gSkillTraitValues.usVOMortarPointsTroop * SectorInfo[usSectorNr].ubNumberOfCivsAtLevel[ REGULAR_MILITIA ] + gSkillTraitValues.usVOMortarPointsElite * SectorInfo[usSectorNr].ubNumberOfCivsAtLevel[ ELITE_MILITIA ];
		}

		if ( gSkillTraitValues.usVOMortarShellDivisor * nummortars < 1 )
		{
			if (bTeam == MILITIA_TEAM)  // player does not care if enemy team has not enough men to strike
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_NOT_ENOUGH_MORTAR_SHELLS ]);
			return FALSE;
		}

		numwaves = numshells / (gSkillTraitValues.usVOMortarShellDivisor * nummortars);

		// if delay between waves is enabled, we shouldn't overextend, so trim to signal duration; it doesn't matter if delay is disabled.
		if (gSkillTraitValues.fROArtilleryDistributedOverTurns)
			numwaves = min(numwaves, numwavesMax);

		if ( !numwaves )
		{
			if (bTeam == MILITIA_TEAM)  // player does not care if enemy team has not enough men to strike
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_NOT_ENOUGH_MORTAR_SHELLS ]);
			return FALSE;
		}

		// send a signal shell at first. This marks the area that the shells will come in
		ArtilleryStrike( usSignalShellIndex, this->ubID + 2, sStartingGridNo, sTargetGridNo );

		// we just 'plant' the mortar shells as bombs. We time them so that they will be fired at the beginning of the next turn
		// for every 'wave' of shells, we just plant one and then clone them when firing
		// create mortar shell item
		OBJECTTYPE shellobj;
		// sevenfm: find first mortar shell item instead of using hardcoded item
		UINT16 usMortarItem = 0;
		UINT8 ubProgress = HighestPlayerProgressPercentage();

		if (bTeam == MILITIA_TEAM && bAmmoIndex >= 0)
		{
			// shell type chosen by the player
			usMortarItem = GetMortarShellOfType( GetArtilleryAmmoExplosiveType( (UINT8)bAmmoIndex ) );
		}
		else
		{
			if (ubProgress < 25 && Chance(25))
				usMortarItem = GetMortarShellOfType(EXPLOSV_SMOKE);

			if (usMortarItem == 0 && ubProgress < 50 && Chance(50))
				usMortarItem = GetMortarShellOfType(EXPLOSV_TEARGAS);

			if (usMortarItem == 0 && ubProgress > 50 && Chance(25))
				usMortarItem = GetMortarShellOfType(EXPLOSV_MUSTGAS);

			if (usMortarItem == 0)
				usMortarItem = GetMortarShellOfType(EXPLOSV_NORMAL);
		}

		// if all fails, use default hardcoded item (only for HE or random choice)
		if (usMortarItem == 0 && (bTeam != MILITIA_TEAM || bAmmoIndex < 0 || bAmmoIndex == ARTILLERY_AMMO_HE))
			usMortarItem = MORTAR_SHELL;

		if (usMortarItem == 0 || !ItemIsMortarShell(usMortarItem))
		{
			ScreenMsg(FONT_ORANGE, MSG_INTERFACE, New113Message[MSG113_NO_MORTAR_SHELL]);
			return FALSE;
		}

		// the militia strike costs money
		if ( uiArtilleryCost > 0 )
		{
			AddTransactionToPlayersBook( FACILITY_OPERATIONS, 0, GetWorldTotalMin(), -(INT32)uiArtilleryCost );
		}

		CreateItem(usMortarItem, 100, &shellobj);	// 140 is mortar HE shell

		shellobj.fFlags |= OBJECT_ARMED_BOMB;
		shellobj[0]->data.misc.bDetonatorType = BOMB_TIMED;
		shellobj[0]->data.misc.usBombItem = shellobj.usItem;
		shellobj[0]->data.misc.ubBombOwner = this->ubID + 2;
		
		// delay in RT is one turn. In TB we have to make that 2 turns, as otherwise the attack can happen instantly.
		// Also use 2 if we are AI, otherwise the shells will fly immediately at the player's turn, giving him no chance to react (blame the way turns are handled)
		// sevenfm: also add turn if we are ordering strike during interrupt
		shellobj[0]->data.misc.bDelay = 1;
		if (bTeam == ENEMY_TEAM ||
			!(gTacticalStatus.uiFlags & TURNBASED && gTacticalStatus.uiFlags & INCOMBAT) ||
			(gTacticalStatus.ubTopMessageType == COMPUTER_INTERRUPT_MESSAGE || gTacticalStatus.ubTopMessageType == PLAYER_INTERRUPT_MESSAGE || gTacticalStatus.ubTopMessageType == MILITIA_INTERRUPT_MESSAGE))
		{
			shellobj[0]->data.misc.bDelay += 1;
		}

		// now set special flags - we simply abuse the ubWireNetworkFlag
		switch ( nummortars )
		{
		case 1: 
			shellobj[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_1;
			break;

		case 2: 
			shellobj[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_2;
			break;

		case 3: 
			shellobj[0]->data.ubWireNetworkFlag = (ARTILLERY_STRIKE_COUNT_1|ARTILLERY_STRIKE_COUNT_2);
			break;

		case 4: 
		default:
			shellobj[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_4;
			break;
		}
				
		for (INT16 i = 0; i < numwaves; ++i)
		{
			AddItemToPool( sStartingGridNo, &shellobj, HIDDEN_ITEM, 1, WORLD_ITEM_ARMED_BOMB, 0 );

			// if option is set, delay each wave by one turn
			if ( gSkillTraitValues.fROArtilleryDistributedOverTurns )
				shellobj[0]->data.misc.bDelay += 1;
		}

		// update the sector Artillery time
		pSector->uiTimeAIArtillerywasOrdered = GetWorldTotalMin();

		// extra xp for successfully ordering an artillery strike
		StatChange( this, EXPERAMT, 10, TRUE );
		
		// we add a bit to the counter, thus the AI has to wait a bit between ordering strikes (otherwise they'll instantly order all available strikes)
		this->usSkillCounter[SOLDIER_COUNTER_RADIO_ARTILLERY] = 2;
	}
	else if ( bTeam == OUR_TEAM )
	{
		// if we call a strike from our mercs, everything gets more complicated. We don't calculate the number of mortars or shells as an estimate, we have to search the inventory 
		// of every merc fit for shelling in that sector for mortars and shells. But thanks to this, we can also other shell-types, like mustard or phosphor
		// we already know from IsValidArtilleryOrderSector(..) that someone in there must have a radio set and a mortar, no need to check that again
		// sadly, we have to run over this 2 times. On the first run, we have to search for all mortar items and remember them (there can be different mortar systems, can't fire a 40mm shell with a 60mm mortar)

		// as of 2013-09-25, I say it is no longer necessary to fire a signal shell first. The player can fire a signal shell (by mortar or hand) manually to mark one or more targets if he wants
		// if he does not do so, active vox operators will be targetted. Who knows, the vox operator might be doing a heroic last stand for all we know...
		const UINT8 maxFiringMortarsAmount = 5;
		UINT8	radiooperatorID = 0;
		UINT8 mortaritemcnt = 0;
		UINT16 mortararray[maxFiringMortarsAmount] = { 0 };
				
		SOLDIERTYPE* pSoldier = NULL;
		INT32 cnt = gTacticalStatus.Team[ bTeam ].bFirstID;
		INT32 lastid = gTacticalStatus.Team[ bTeam ].bLastID;
		for (pSoldier = MercPtrs[cnt]; (cnt < lastid) && (mortaritemcnt < maxFiringMortarsAmount); ++cnt, ++pSoldier)
		{
			// check if soldier exists in this sector
			if ( !pSoldier || !pSoldier->bActive || pSoldier->sSectorX != sSectorX || pSoldier->sSectorY != sSectorY || pSoldier->bSectorZ != bSectorZ|| pSoldier->bAssignment > ON_DUTY )
				continue;

			if ( pSoldier->CanUseRadio() )
				radiooperatorID = cnt;

			INT8 invsize = (INT8)pSoldier->inv.size();									// remember inventory size, so we don't call size() repeatedly

			for (INT8 bLoop = 0; (bLoop < invsize) && (mortaritemcnt < maxFiringMortarsAmount); ++bLoop)
			{
				if (pSoldier->inv[bLoop].exists() == true && Item[pSoldier->inv[bLoop].usItem].mortar)
				{
					// if not already in list, remember this mortar
					bool alreadyInList = false;
					for (INT8 i = 0; i < mortaritemcnt; i++)
					if (mortararray[i] == pSoldier->inv[bLoop].usItem)
					{
						alreadyInList = true;
						break;
					}

					if (alreadyInList == false)
						mortararray[mortaritemcnt++] = pSoldier->inv[bLoop].usItem;
				}
			}
		}

		// safety check, this shouldn't be happening
		if ( !mortaritemcnt )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_NO_MORTARS ]);
			return FALSE;
		}

		// depending on whether the mortars have ammunition, a radio operator will give a different dialogue
		BOOLEAN shellsfired = FALSE;
		
		// second loop: check for all mortar shells and 'fire' them		
		cnt = gTacticalStatus.Team[ bTeam ].bFirstID;
		for ( pSoldier = MercPtrs[ cnt ]; cnt <= lastid; ++cnt, ++pSoldier)
		{
			// check if soldier exists in this sector
			if ( !pSoldier || !pSoldier->bActive || pSoldier->sSectorX != sSectorX || pSoldier->sSectorY != sSectorY || pSoldier->bSectorZ != bSectorZ|| pSoldier->bAssignment > ON_DUTY )
				continue;

			INT8 shelldelay = 1;
			// In realtime the player could choose to put down a bomb right before a turn expires, so add 1 to the setting in RT
			if ( !(gTacticalStatus.uiFlags & TURNBASED && gTacticalStatus.uiFlags & INCOMBAT) )
				++shelldelay;
									
			INT8 invsize = (INT8)pSoldier->inv.size();									// remember inventorysize, so we don't call size() repeatedly
			for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop)
			{
				if (pSoldier->inv[bLoop].exists() == true )
				{
					if ( Item[pSoldier->inv[bLoop].usItem].mortar )
					{
						OBJECTTYPE* pAttObj =  FindAttachmentByClass( &(pSoldier->inv[bLoop]), IC_BOMB );

						// as of 2013-09-25, also fire these, as they are no longer necessary for a barrage
						// only fire if not signal shell, we already fired one, no need to do so again
						if (pAttObj && HasItemFlag(pAttObj->usItem, SIGNAL_SHELL) == FALSE)
						{
							// if option is set, delay each wave by one turn
							if ( gSkillTraitValues.fROArtilleryDistributedOverTurns )
								++shelldelay;

							// create mortar shell item
							OBJECTTYPE shellobj;
							CreateItem( pAttObj->usItem, 100, &shellobj );

							// plant bomb data
							shellobj.fFlags |= OBJECT_ARMED_BOMB;
							shellobj[0]->data.misc.bDetonatorType = BOMB_TIMED;								
							shellobj[0]->data.misc.usBombItem = shellobj.usItem;
							shellobj[0]->data.misc.ubBombOwner = this->ubID + 2;

							shellobj[0]->data.misc.bDelay = shelldelay;

							shellobj[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_1;

							AddItemToPool( sStartingGridNo, &shellobj, HIDDEN_ITEM, 1, WORLD_ITEM_ARMED_BOMB, 0 );

							shellsfired = TRUE;

							DeductAmmo( pSoldier, bLoop );
						}
					}

					if ( Item[pSoldier->inv[bLoop].usItem].usItemClass == IC_BOMB )
					{					
						// found a bomb - if this fits any found mortar, fire it
						for ( UINT8 i = 0; i < mortaritemcnt; ++i)
						{
							if ( ValidLaunchable( pSoldier->inv[bLoop].usItem, mortararray[i] ) )
							{
								OBJECTTYPE* pShellObj = &(pSoldier->inv[bLoop]);							// ... get pointer for this item ...

								// only fire if not signal shell, we already fired one, no need to do so again
								if ( pShellObj && !HasItemFlag(pShellObj->usItem, SIGNAL_SHELL) )
								{
									// if option is set, delay each wave by one turn
									if ( gSkillTraitValues.fROArtilleryDistributedOverTurns )
										++shelldelay;

									// create mortar shell item
									OBJECTTYPE shellobj;
									CreateItem( pShellObj->usItem, 100, &shellobj );

									// plant bomb data
									shellobj.fFlags |= OBJECT_ARMED_BOMB;
									shellobj[0]->data.misc.bDetonatorType = BOMB_TIMED;								
									shellobj[0]->data.misc.usBombItem = shellobj.usItem;
									shellobj[0]->data.misc.ubBombOwner = this->ubID + 2;

									shellobj[0]->data.misc.bDelay = shelldelay;

									shellobj[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_1;

									for(INT16 j = 0; j < pShellObj->ubNumberOfObjects; ++j)	
									{
										AddItemToPool( sStartingGridNo, &shellobj, HIDDEN_ITEM, 1, WORLD_ITEM_ARMED_BOMB, 0 );

										shellsfired = TRUE;
									}

									// remove the shells: Delete object
									DeleteObj( pShellObj );
								}
							}
						}
					}
				}
			}
		}

		if ( radiooperatorID )
		{
			pSoldier = MercPtrs[ radiooperatorID ];

			// also drain the other guy's radio batteries
			pSoldier->UseRadio(SKILLS_RADIO_ARTILLERY);

			if ( shellsfired )
				TacticalCharacterDialogueWithSpecialEvent( pSoldier, 0, DIALOGUE_SPECIAL_EVENT_DO_BATTLE_SND, BATTLE_SOUND_OK1 , 500 );
			else
				DelayedTacticalCharacterDialogue( pSoldier, QUOTE_OUT_OF_AMMO );
		}

		if ( shellsfired )
		{
			// extra xp for successfully ordering an artillery strike
			StatChange( this, EXPERAMT, 10, TRUE );

			// we add a bit to the counter, thus the AI has to wait a bit between ordering strikes (otherwise they'll instantly order all available strikes)
			this->usSkillCounter[SOLDIER_COUNTER_RADIO_ARTILLERY] = 2;
		}
	}
	else
		// how did this even happen?
		return FALSE;

	if ( bTeam == ENEMY_TEAM )
		gCurrentIncident.usIncidentFlags |= INCIDENT_ARTILLERY_ENEMY;
	else
		gCurrentIncident.usIncidentFlags |= INCIDENT_ARTILLERY_PLAYERSIDE;
	
	return TRUE;
}

// travnik: artillery strike guided by a captured SAM site - see ArtillerySAM.h for the rules
BOOLEAN SOLDIERTYPE::OrderSAMArtilleryStrike( INT32 sTargetGridNo, INT8 ubSamId )
{
	// travnik: Ð¼ÐµÑÐ°Ð½Ð¸ÐºÐ° Ð´Ð¾Ð»Ð¶Ð½Ð° Ð±ÑÑÑ Ð²ÐºÐ»ÑÑÐµÐ½Ð° Ð½Ð°ÑÑÑÐ¾Ð¹ÐºÐ¾Ð¹
	if ( !SAMArtillery::IsEnabled() )
		return FALSE;

	// travnik: Ð½Ð°Ð»ÑÑÑ Ð²Ð¾Ð·Ð¼Ð¾Ð¶Ð½Ñ ÑÐ¾Ð»ÑÐºÐ¾ Ð½Ð° Ð¿Ð¾Ð²ÐµÑÑÐ½Ð¾ÑÑÐ¸
	if ( this->bSectorZ > 0 )
		return FALSE;

	// travnik: Ð¾Ð¿Ð¾Ð»ÑÐµÐ½Ð¸Ðµ Ð½Ðµ Ð·Ð°ÐºÐ°Ð·ÑÐ²Ð°ÐµÑ Ð½Ð°Ð»ÑÑÑ ÐÐÐ - Ð·Ð°ÑÐ¸ÑÐ° Ð¾Ñ Ð¿ÑÑÐ¼Ð¾Ð³Ð¾ Ð²ÑÐ·Ð¾Ð²Ð°
	// Ð² Ð¾Ð±ÑÐ¾Ð´ CanTeamOrderSAMArtilleryStrike
	if ( this->bTeam == MILITIA_TEAM )
		return FALSE;

	// travnik: ÐÐ Ð½Ðµ Ð´Ð¾Ð»Ð¶ÐµÐ½ Ð¿Ð¾Ð²ÑÐ¾ÑÐ½Ð¾ Ð²ÑÐ·ÑÐ²Ð°ÑÑ Ð½Ð°Ð»ÑÑ, Ð¿Ð¾ÐºÐ° Ð½Ðµ Ð¸ÑÑÑÐº Ð¸Ð½Ð´Ð¸Ð²Ð¸Ð´ÑÐ°Ð»ÑÐ½ÑÐ¹ ÐºÑÐ»Ð´Ð°ÑÐ½ ÑÐ°Ð´Ð¸ÑÑÐ°
	// (Ð´Ð»Ñ Ð¸Ð³ÑÐ¾ÐºÐ° Ð¾Ð³ÑÐ°Ð½Ð¸ÑÐµÐ½Ð¸ÐµÐ¼ ÑÐ»ÑÐ¶Ð¸Ñ ÑÐ°Ð¹Ð¼ÐµÑ Ð¿ÐµÑÐµÐ·Ð°ÑÑÐ´ÐºÐ¸ Ð°ÑÑÐ¸Ð»Ð»ÐµÑÐ¸Ð¸ ÑÐµÐºÑÐ¾ÑÐ° Ð½Ð¸Ð¶Ðµ)
	if ( this->bTeam != gbPlayerNum && this->usSkillCounter[SOLDIER_COUNTER_RADIO_ARTILLERY] )
		return FALSE;

	if ( ubSamId > 0 )
	{
		// travnik: Ð¸Ð³ÑÐ¾Ðº Ð²ÑÐ±ÑÐ°Ð» ÐºÐ¾Ð½ÐºÑÐµÑÐ½ÑÑ Ð±Ð°Ð·Ñ ÐÐÐ Ð² Ð¼ÐµÐ½Ñ - Ð¸ÑÐ¿Ð¾Ð»ÑÐ·ÑÐµÐ¼ Ð¸Ð¼ÐµÐ½Ð½Ð¾ ÐµÑ, Ð° Ð½Ðµ Ð¿ÐµÑÐ²ÑÑ Ð¿Ð¾Ð´ÑÐ¾Ð´ÑÑÑÑ
		if ( !SAMArtillery::IsSAMSiteOperationalForTeam( ubSamId, this->bTeam ) ||
			!SAMArtillery::IsSectorInSAMRange( ubSamId, this->sSectorX, this->sSectorY ) )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_SAM_ARTILLERY_UNAVAILABLE ] );
			return FALSE;
		}
	}
	else
	{
		// travnik: Ð·Ð°ÐºÐ°Ð· Ð±ÐµÐ· ÑÐºÐ°Ð·Ð°Ð½Ð¸Ñ Ð±Ð°Ð·Ñ (AI/fallback) - Ð±ÐµÑÑÐ¼ Ð¿ÐµÑÐ²ÑÑ ÑÐ°Ð±Ð¾ÑÐ°ÑÑÑÑ ÐÐÐ, Ð½Ð°ÐºÑÑÐ²Ð°ÑÑÑÑ ÑÐµÐºÑÐ¾Ñ ÑÐ°Ð´Ð¸ÑÑÐ°
		ubSamId = SAMArtillery::FindOperationalSAMIdForTeamAtSector( this->bTeam, this->sSectorX, this->sSectorY );
		if ( ubSamId <= 0 )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_SAM_ARTILLERY_UNAVAILABLE ] );
			return FALSE;
		}
	}

	// travnik: ÑÐµÐ»Ñ Ð´Ð¾Ð»Ð¶Ð½Ð° Ð±ÑÑÑ Ð·Ð°Ð´Ð°Ð½Ð°
	if ( TileIsOutOfBounds(sTargetGridNo) )
		return FALSE;

	// travnik: ÑÐ°ÑÑÐ¾ÑÐ° Ð½Ð°Ð»ÑÑÐ¾Ð² Ð¾Ð³ÑÐ°Ð½Ð¸ÑÐµÐ½Ð° Ð½Ð°ÑÑÑÐ¾Ð¹ÐºÐ¾Ð¹ (ÐµÐ´Ð¸Ð½ÑÐ¹ ÑÐ°Ð¹Ð¼ÐµÑ Ð°ÑÑÐ¸Ð»Ð»ÐµÑÐ¸Ð¸ ÑÐµÐºÑÐ¾ÑÐ°)
	SECTORINFO *pSector = &SectorInfo[ SECTOR( this->sSectorX, this->sSectorY ) ];
	if ( GetWorldTotalMin() < pSector->uiTimeAIArtillerywasOrdered + gSkillTraitValues.bVOArtillerySectorFrequency )
	{
		// travnik: Ð¸Ð³ÑÐ¾ÐºÑ ÑÐ¾Ð¾Ð±ÑÐ°ÐµÐ¼ Ð¾ Ð½ÐµÐ³Ð¾ÑÐ¾Ð²Ð½Ð¾ÑÑÐ¸, AI Ð¿ÑÐ¾ÑÑÐ¾ Ð½Ðµ Ð¼Ð¾Ð¶ÐµÑ Ð²ÑÐ·Ð²Ð°ÑÑ Ð½Ð°Ð»ÑÑ
		if ( this->bTeam == gbPlayerNum )
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ARTILLERY_NOT_READY_YET ] );

		return FALSE;
	}

	// travnik: Ð¿ÑÐ¾Ð²ÐµÑÐ¸ÑÑ, ÑÑÐ¾ Ð±Ð¾ÐµÐ¿ÑÐ¸Ð¿Ð°Ñ Ð´Ð¾ÑÑÑÐ¿ÐµÐ½ Ð¸ Ð´ÐµÐ½ÐµÐ³ ÑÐ²Ð°ÑÐ°ÐµÑ (Ð±ÐµÐ· ÑÐ¿Ð¸ÑÐ°Ð½Ð¸Ñ)
	if ( !SAMArtillery::VerifyCost( this->bTeam ) )
		return FALSE;

	// travnik: Ð¸ÑÐ¿Ð¾Ð»ÑÐ·Ð¾Ð²Ð°ÑÑ ÑÐ°Ð´Ð¸Ð¾ (Ð°Ð½Ð¸Ð¼Ð°ÑÐ¸Ñ, Ð±Ð°ÑÐ°ÑÐµÐ¸)
	if ( !UseRadio(SKILLS_RADIO_ARTILLERY) )
		return FALSE;

	// travnik: Ð¾ÑÑÐ°Ð½Ð¾Ð²Ð¸ÑÑ Ð¿ÑÐ¾ÑÑÑ ÑÐ°Ð´Ð¸Ð¾Ð°ÐºÑÐ¸Ð²Ð½Ð¾ÑÑÑ
	SwitchOffRadio();

	// travnik: Ð¿ÑÐµÐ´Ð¼ÐµÑ ÑÐ½Ð°ÑÑÐ´Ð° Ð¸Ð· Ð½Ð°ÑÑÑÐ¾ÐµÐº
	UINT16 usMortarItem = SAMArtillery::GetShellItem();
	if ( usMortarItem == 0 || !ItemIsMortarShell(usMortarItem) )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[ MSG113_NO_MORTAR_SHELL ] );
		return FALSE;
	}

	// travnik: Ð½ÑÐ¶ÐµÐ½ ÑÐ¸Ð³Ð½Ð°Ð»ÑÐ½ÑÐ¹ ÑÐ½Ð°ÑÑÐ´ - Ð¾Ð½ Ð¿ÐµÑÐ²ÑÐ¼ Ð¿ÑÐ¸Ð»ÐµÑÐ°ÐµÑ Ð² Ð·Ð¾Ð½Ñ Ð²ÑÐ·Ð¾Ð²Ð° Ð¸ Ð¾Ð±Ð¾Ð·Ð½Ð°ÑÐ°ÐµÑ ÑÐµÐ»Ñ
	static UINT16 usSignalShellIndex = 1700;
	if ( !HasItemFlag(usSignalShellIndex, SIGNAL_SHELL) && !GetFirstItemWithFlag(&usSignalShellIndex, SIGNAL_SHELL) )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[ MSG113_NO_SIGNAL_SHELL ] );
		return FALSE;
	}

	// travnik: ÑÐ½Ð°ÑÑÐ´Ñ Ð¿ÑÐ¸Ð»ÐµÑÐ°ÑÑ Ð¾Ñ ÐºÑÐ°Ñ ÐºÐ°ÑÑÑ ÑÐ¾ ÑÑÐ¾ÑÐ¾Ð½Ñ Ð±Ð°Ð·Ñ ÐÐÐ
	INT32 sStartingGridNo = SAMArtillery::GetLaunchGridNoTowardsSAM( this, ubSamId );
	if ( TileIsOutOfBounds(sStartingGridNo) )
	{
		ScreenMsg( FONT_ORANGE, MSG_INTERFACE, New113Message[ MSG113_INCORRECT_GRIDNO_ARTILLERY ] );
		return FALSE;
	}

	// travnik: Ð¿Ð°ÑÐ°Ð¼ÐµÑÑÑ Ð·Ð°Ð»Ð¿Ð°
	INT16 sNumMortars = 0;
	INT16 sNumWaves = 0;
	SAMArtillery::GetStrikeParams( &sNumMortars, &sNumWaves );

	// travnik: Ð¿ÑÐ¸ ÑÐ°ÑÐ¿ÑÐµÐ´ÐµÐ»ÐµÐ½Ð¸Ð¸ Ð¿Ð¾ ÑÐ¾Ð´Ð°Ð¼ Ð½Ðµ Ð²ÑÑÐ¾Ð´Ð¸ÑÑ Ð·Ð° Ð´Ð»Ð¸ÑÐµÐ»ÑÐ½Ð¾ÑÑÑ Ð´ÑÐ¼Ð¾Ð²Ð¾Ð¹ Ð·Ð°Ð²ÐµÑÑ ÑÐ¸Ð³Ð½Ð°Ð»ÑÐ½Ð¾Ð³Ð¾ ÑÐ½Ð°ÑÑÐ´Ð°
	if ( gSkillTraitValues.fROArtilleryDistributedOverTurns )
	{
		INT16 numwavesMax = (INT16)Explosive[Item[usSignalShellIndex].ubClassIndex].ubDuration;
		sNumWaves = min( sNumWaves, numwavesMax );
	}

	// travnik: Ð²ÑÐµ Ð¿ÑÐ¾Ð²ÐµÑÐºÐ¸ Ð¿ÑÐ¾Ð¹Ð´ÐµÐ½Ñ, Ð½Ð°Ð»ÑÑ ÑÐ¾ÑÐ½Ð¾ ÑÐ¾ÑÑÐ¾Ð¸ÑÑÑ - ÑÐ¿Ð¸ÑÑÐ²Ð°ÐµÐ¼ Ð´ÐµÐ½ÑÐ³Ð¸
	SAMArtillery::ChargeCost( this->bTeam );

	// travnik: ÑÐ½Ð°ÑÐ°Ð»Ð° Ð¿ÑÑÐºÐ°ÐµÐ¼ ÑÐ¸Ð³Ð½Ð°Ð»ÑÐ½ÑÐ¹ ÑÐ½Ð°ÑÑÐ´, ÐºÐ°Ðº Ð¿ÑÐ¸ Ð½Ð°Ð»ÑÑÐµ Ð¾Ð¿Ð¾Ð»ÑÐµÐ½Ð¸Ñ.
	// ÐÐ½ Ð¿ÑÐ¸Ð»ÐµÑÐ°ÐµÑ Ð² ÑÐ¾ÑÐºÑ Ð²ÑÐ·Ð¾Ð²Ð° Ð¸ Ð¿Ð¾Ð¼ÐµÑÐ°ÐµÑ Ð·Ð¾Ð½Ñ, Ð¿Ð¾ ÐºÐ¾ÑÐ¾ÑÐ¾Ð¹ Ð·Ð°ÑÐµÐ¼ Ð±ÑÑÑ Ð°ÑÑÐ¸Ð»Ð»ÐµÑÐ¸Ñ.
	ArtilleryStrike( usSignalShellIndex, this->ubID + 2, sStartingGridNo, sTargetGridNo );

	// travnik: ÑÐ¾Ð·Ð´Ð°ÑÑ Ð±Ð¾ÐµÐ¿ÑÐ¸Ð¿Ð°Ñ
	OBJECTTYPE shellobj;
	CreateItem( usMortarItem, 100, &shellobj );

	shellobj.fFlags |= OBJECT_ARMED_BOMB;
	shellobj[0]->data.misc.bDetonatorType = BOMB_TIMED;
	shellobj[0]->data.misc.usBombItem = shellobj.usItem;
	shellobj[0]->data.misc.ubBombOwner = this->ubID + 2;

	// travnik: Ð·Ð°Ð´ÐµÑÐ¶ÐºÐ° ÐºÐ°Ðº Ñ Ð¾Ð±ÑÑÐ½Ð¾Ð³Ð¾ Ð°ÑÑÐ½Ð°Ð»ÑÑÐ°
	shellobj[0]->data.misc.bDelay = 1;
	if ( this->bTeam == ENEMY_TEAM ||
		!(gTacticalStatus.uiFlags & TURNBASED && gTacticalStatus.uiFlags & INCOMBAT) ||
		(gTacticalStatus.ubTopMessageType == COMPUTER_INTERRUPT_MESSAGE || gTacticalStatus.ubTopMessageType == PLAYER_INTERRUPT_MESSAGE || gTacticalStatus.ubTopMessageType == MILITIA_INTERRUPT_MESSAGE) )
	{
		shellobj[0]->data.misc.bDelay += 1;
	}

	// travnik: ÑÐ¸ÑÐ»Ð¾ Ð¼Ð¸Ð½Ð¾Ð¼ÑÑÐ¾Ð² Ð¾Ð¿ÑÐµÐ´ÐµÐ»ÑÐµÑ ÑÐ°Ð·Ð¼ÐµÑ Ð²Ð¾Ð»Ð½Ñ
	SAMArtillery::SetShellCountFlags( &shellobj, sNumMortars );

	// travnik: Ð²ÑÐ»Ð¾Ð¶Ð¸ÑÑ Ð²Ð¾Ð»Ð½Ñ
	for ( INT16 i = 0; i < sNumWaves; ++i )
	{
		AddItemToPool( sStartingGridNo, &shellobj, HIDDEN_ITEM, 1, WORLD_ITEM_ARMED_BOMB, 0 );

		// travnik: ÐµÑÐ»Ð¸ Ð²ÐºÐ»ÑÑÐµÐ½Ð¾ ÑÐ°ÑÐ¿ÑÐµÐ´ÐµÐ»ÐµÐ½Ð¸Ðµ Ð¿Ð¾ ÑÐ¾Ð´Ð°Ð¼, ÐºÐ°Ð¶Ð´Ð°Ñ ÑÐ»ÐµÐ´ÑÑÑÐ°Ñ Ð²Ð¾Ð»Ð½Ð° Ð·Ð°Ð´ÐµÑÐ¶Ð¸Ð²Ð°ÐµÑÑÑ Ð½Ð° ÑÐ¾Ð´
		if ( gSkillTraitValues.fROArtilleryDistributedOverTurns )
			shellobj[0]->data.misc.bDelay += 1;
	}

	// travnik: Ð¾Ð±Ð½Ð¾Ð²Ð¸ÑÑ ÑÐ°Ð¹Ð¼ÐµÑ Ð°ÑÑÐ¸Ð»Ð»ÐµÑÐ¸Ð¸ Ð² ÑÐµÐºÑÐ¾ÑÐµ
	pSector->uiTimeAIArtillerywasOrdered = GetWorldTotalMin();

	// travnik: Ð¿Ð¾Ð¼ÐµÑÐ¸ÑÑ Ð¸Ð½ÑÐ¸Ð´ÐµÐ½Ñ ÐºÐ°Ðº Ð°ÑÑÐ½Ð°Ð»ÑÑ
	if ( this->bTeam == ENEMY_TEAM )
		gCurrentIncident.usIncidentFlags |= INCIDENT_ARTILLERY_ENEMY;
	else
		gCurrentIncident.usIncidentFlags |= INCIDENT_ARTILLERY_PLAYERSIDE;

	// travnik: Ð´Ð¾Ð¿Ð¾Ð»Ð½Ð¸ÑÐµÐ»ÑÐ½ÑÐ¹ Ð¾Ð¿ÑÑ Ð·Ð° Ð²ÑÐ·Ð¾Ð² Ð½Ð°Ð»ÑÑÐ°
	StatChange( this, EXPERAMT, 10, TRUE );

	// travnik: Ð·Ð°Ð´ÐµÑÐ¶ÐºÐ° Ð¼ÐµÐ¶Ð´Ñ Ð½Ð°Ð»ÑÑÐ°Ð¼Ð¸ ÑÑÐ¾Ð³Ð¾ ÑÐ°Ð´Ð¸ÑÑÐ° (ÐºÐ°Ðº Ñ AI)
	this->usSkillCounter[SOLDIER_COUNTER_RADIO_ARTILLERY] = 2;

	return TRUE;
}

BOOLEAN SOLDIERTYPE::IsJamming()
{
	if (usSoldierFlagMask & SOLDIER_RADIO_JAMMING)
	{
		if (CanUseRadio(FALSE))
			return TRUE;
		// if we cannot use the radio, remove that flag while we're at it
		//else
			//usSoldierFlagMask &= ~SOLDIER_RADIO_OPERATOR_JAMMING;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::JamCommunications()
{
	// not possible if already jamming
	if ( usSoldierFlagMask & SOLDIER_RADIO_JAMMING )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ALREADY_JAMMING ]);
		return FALSE;
	}
	
	// use the radio, this handles animation, batteries etc.
	if (!UseRadio(SKILLS_RADIO_JAM))
		return FALSE;

	// stop other radio activities
	SwitchOffRadio();

	// add flag
	usSoldierFlagMask |= SOLDIER_RADIO_JAMMING;

	// play sound
	PlayJA2SampleFromFile( "Sounds\\radioerror2.wav", RATE_11025, SoundVolume( MIDVOLUME, this->sGridNo ), 1, SoundDir( this->sGridNo ) );

	return TRUE;
}

BOOLEAN SOLDIERTYPE::IsScanning()
{
	if (usSoldierFlagMask & SOLDIER_RADIO_SCANNING)
	{
		if (CanUseRadio(FALSE))
			return TRUE;
		// if we cannot use the radio, remove that flag while we're at it
		//else
			//usSoldierFlagMask &= ~SOLDIER_RADIO_OPERATOR_SCANNING;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::ScanForJam()
{
	// not possible if already scanning
	if ( usSoldierFlagMask & SOLDIER_RADIO_SCANNING )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ALREADY_SCANNING ]);
		return FALSE;
	}
	
	// use the radio, this handles animation, batteries etc.
	if (!UseRadio(SKILLS_RADIO_SCAN_FOR_JAM))
		return FALSE;

	// stop other radio activities
	SwitchOffRadio();

	// add flag
	usSoldierFlagMask |= SOLDIER_RADIO_SCANNING;

	// play sound
	PlayJA2SampleFromFile( "Sounds\\scan1.wav", RATE_11025, SoundVolume( MIDVOLUME, this->sGridNo ), 1, SoundDir( this->sGridNo ) );

	return TRUE;
}

BOOLEAN SOLDIERTYPE::RadioListen()
{
	// not possible if already listening
	if ( usSoldierFlagMask & SOLDIER_RADIO_LISTENING )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ALREADY_LISTENING ]);
		return FALSE;
	}
	
	// use the radio, this handles animation, batteries etc.
	if (!UseRadio(SKILLS_RADIO_LISTEN))
		return FALSE;

	// stop other radio activities
	SwitchOffRadio();

	// add flag
	usSoldierFlagMask |= SOLDIER_RADIO_LISTENING;

	// sevenfm: clear AP and turn counter
	this->usSkillCounter[SOLDIER_COUNTER_LISTEN_TURNS] = 0;
	this->usSkillCounter[SOLDIER_COUNTER_LISTEN_AP] = 0;

	// play sound
	PlayJA2SampleFromFile( "Sounds\\scan1.wav", RATE_11025, SoundVolume( MIDVOLUME, this->sGridNo ), 1, SoundDir( this->sGridNo ) );

	return TRUE;
}

BOOLEAN SOLDIERTYPE::RadioDemandSurrender()
{
	if (!gGameExternalOptions.fEnemyCanSurrender)
	{
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szPrisonerTextStr[SRT_PRISONER_INI_SETTING_OFF]);
		return FALSE;
	}

	// check whether radio frequencies are jammed
	if (SectorJammed())
	{
		// only display message and play sound on our team - no need to signify to player that AI is trying to call in artillery
		if (bTeam == OUR_TEAM || bTeam == MILITIA_TEAM)
		{
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_RADIO_JAMMED_NO_COMMUNICATION]);
			PlayJA2SampleFromFile("Sounds\\radioerror.wav", RATE_11025, SoundVolume(MIDVOLUME, this->sGridNo), 1, SoundDir(this->sGridNo));
		}

		return FALSE;
	}

	if (!UseRadio(SKILLS_RADIO_DEMANDSURRENDER))
		return FALSE;

	// stop other radio activities
	SwitchOffRadio();

	if (CountActiveSoldiers(ENEMY_TEAM) == 0)
	{
		// no active soldiers at the moment
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szPrisonerTextStr[STR_PRISONER_NOBODY]);
		return FALSE;
	}

	if (gTacticalStatus.fEnemyFlags & PLAYER_OFFERED_SURRENDER)
	{
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szPrisonerTextStr[STR_PRISONER_REFUSE_TALK]);
		return FALSE;
	}

	gTacticalStatus.fEnemyFlags |= PLAYER_OFFERED_SURRENDER;

	// we determine the chance that enemy will surrender. This depends on the strength of our and their side
	UINT32 playersidestrength;
	UINT32 enemysidestrength;

	CalculateSurrenderStrength(this, playersidestrength, enemysidestrength);

	// print out values
	if (gGameExternalOptions.fDisplaySurrenderSValues)
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_SURRENDER_VALUES], playersidestrength, gGameExternalOptions.fSurrenderMultiplier * enemysidestrength);

	// perhaps this can be fleshed out more, for now, let's see if this is acceptable behaviour
	if (playersidestrength >= gGameExternalOptions.fSurrenderMultiplier * enemysidestrength)
	{
		CaptureEnemyTeam();
	}
	else
	{
		// sevenfm: morale hit from unsuccessful surrender demand
		HandleMoraleEvent(this, MORALE_SUPPRESSED, this->sSectorX, this->sSectorY, this->bSectorZ);

		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szPrisonerTextStr[STR_PRISONER_REFUSE_SURRENDER]);
	}

	// play sound
	PlayJA2SampleFromFile("Sounds\\scan1.wav", RATE_11025, SoundVolume(MIDVOLUME, this->sGridNo), 1, SoundDir(this->sGridNo));

	return TRUE;
}

// Flugente: order reinforcements from src sector to target sector
extern BOOLEAN CallMilitiaReinforcements( INT16 sTargetMapX, INT16 sTargetMapY, INT16 sSrcMapX, INT16 sSrcMapY, UINT16 sNumber );

BOOLEAN SOLDIERTYPE::RadioCallReinforcements( UINT32 usSector, UINT16 sNumber )
{
	if( !gGameExternalOptions.gfAllowReinforcements )
		return FALSE;

	// use the radio, this handles animation, batteries etc.
	if (!UseRadio(SKILLS_RADIO_CALLREINFORCEMENTS))
		return FALSE;

	// check wether radio frequencies are jammed. Not possible to do this in CanUseSkill(), as CanUseRadio() only checks if we can theoretically order
	if (SectorJammed())
	{
		// only display message and play sound on our team - no need to signify to player that AI is trying to call in artillery
		if (bTeam == OUR_TEAM || bTeam == MILITIA_TEAM)
		{
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_RADIO_JAMMED_NO_COMMUNICATION]);
			PlayJA2SampleFromFile("Sounds\\radioerror.wav", RATE_11025, SoundVolume(MIDVOLUME, this->sGridNo), 1, SoundDir(this->sGridNo));
		}

		return FALSE;
	}

	// stop other radio activities
	SwitchOffRadio();

	// Flugente: order reinforcements from src sector to target sector
	if ( CallMilitiaReinforcements( this->sSectorX, this->sSectorY, SECTORX( usSector ), SECTORY( usSector ), sNumber ) )
	{
		CHAR16 pStr2[128];
		GetSectorIDString( SECTORX( usSector ), SECTORY( usSector ), 0, pStr2, FALSE );

		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ORDERS_REINFORCEMENTS ], this->name, pStr2 );

		// play sound
		PlayJA2SampleFromFile( "Sounds\\scan1.wav", RATE_11025, SoundVolume( MIDVOLUME, this->sGridNo ), 1, SoundDir( this->sGridNo ) );

		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::SwitchOffRadio(BOOLEAN fUseAP)
{
	// sevenfm: switching off radio uses AP
	if (fUseAP)
	{
		DeductPoints(this, APBPConstants[AP_RADIO], APBPConstants[BP_RADIO], DISABLED_INTERRUPT);
	}

	// erasing the flags is enough
	usSoldierFlagMask &= ~(SOLDIER_RADIO_JAMMING|SOLDIER_RADIO_SCANNING|SOLDIER_RADIO_LISTENING);

	this->usSkillCounter[SOLDIER_COUNTER_LISTEN_TURNS] = 0;
	this->usSkillCounter[SOLDIER_COUNTER_LISTEN_AP] = 0;

	return TRUE;
}

BOOLEAN SOLDIERTYPE::IsUsingRadio()
{
	if (usSoldierFlagMask & (SOLDIER_RADIO_JAMMING | SOLDIER_RADIO_SCANNING | SOLDIER_RADIO_LISTENING))
	{
		return TRUE;
	}

	return FALSE;
}

// display and error sound used either when the radio set fails or the sector is jammed - the player knows of the error, but cannot be sure of the cause
void
SOLDIERTYPE::RadioFail()
{
	// only display message and play sound if on player team
	if ( this->bTeam == gbPlayerNum && this->bInSector )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_RADIO_ACTION_FAILED ] );
		
		PlayJA2SampleFromFile( "Sounds\\radioerror.wav", RATE_11025, SoundVolume( MIDVOLUME, this->sGridNo ), 1, SoundDir( this->sGridNo ) );
	}
}

void SOLDIERTYPE::DepleteActiveRadioSetEnergy(BOOLEAN fActivation, BOOLEAN fAssignment)
{
	if ( !CanUseRadio(FALSE) )
		return;
	
	FLOAT cost = 0;
	if (fActivation)
		cost = gItemSettings.energy_cost_radioset_activate;
	else if (fAssignment)
		cost = gItemSettings.energy_cost_radioset_scan_assignment;
	else if (usSoldierFlagMask & SOLDIER_RADIO_JAMMING)
		cost = gItemSettings.energy_cost_radioset_jam;
	else if (usSoldierFlagMask & (SOLDIER_RADIO_SCANNING | SOLDIER_RADIO_LISTENING))
		cost = gItemSettings.energy_cost_radioset_scan;
	else
		return;

	// sevenfm: less power consumption in realtime
	if (!fActivation && !fAssignment && !((gTacticalStatus.uiFlags & TURNBASED) && (gTacticalStatus.uiFlags & INCOMBAT)))
	{
		cost = cost / 4;
	}

	OBJECTTYPE* pObj = &(inv[CPACKPOCKPOS]);

	if ( pObj && HasItemFlag(pObj->usItem, RADIO_SET) )
	{
		//search power pack
		attachmentList::iterator iterend = (*pObj)[0]->attachments.end();
		for (attachmentList::iterator iter = (*pObj)[0]->attachments.begin(); iter != iterend; ++iter)
		{
			// do we have a power pack on our armor?
			if ( iter->exists() && HasItemFlag(iter->usItem, POWER_PACK) )
			{
				(*iter)[0]->data.bTemperature = max(0.0f, (*iter)[0]->data.bTemperature - cost);

				if ( (*iter)[0]->data.bTemperature <= 0.0f )
				{
					// destroy batteries
					iter->RemoveObjectsFromStack(1);
					if (iter->exists() == false)
						pObj->RemoveAttachment( &(*iter) );

					if(this->IsSoldierPC())
					{
						ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_RADIO_NO_ENERGY], this->GetName());
					}					
				}

				// there can only be one battery on a radio set
				return;
			}
		}
	}
}

// sevenfm: spotting bonus for item in main hand
UINT16 SOLDIERTYPE::SpottingBonus()
{
	UINT16 itembonus = 0;   

	if( !this->inv[HANDPOS].exists() )
		return 0;

	if( IsWeapon(this->inv[HANDPOS].usItem) )
		return 0;

	itembonus += min(100, GetObjectModifier( this, &(this->inv[ HANDPOS ]), gAnimControl[ this->usAnimState ].ubEndHeight, ITEMMODIFIER_SPOTTER ) );

	return itembonus;
}

// sevenfm: max vision bonus for item in main hand
INT16 SOLDIERTYPE::MaxVisionBonus()
{
	INT16 sBonus = 0;

	if ( !this->inv[HANDPOS].exists() )
		return 0;

	if( IsWeapon(this->inv[HANDPOS].usItem) )
		return 0;

	sBonus = __max( sBonus, Item[this->inv[HANDPOS].usItem].visionrangebonus );
	sBonus = __max( sBonus, Item[this->inv[HANDPOS].usItem].dayvisionrangebonus );
	sBonus = __max( sBonus, Item[this->inv[HANDPOS].usItem].brightlightvisionrangebonus );
	sBonus = __max( sBonus, Item[this->inv[HANDPOS].usItem].nightvisionrangebonus );
	sBonus = __max( sBonus, Item[this->inv[HANDPOS].usItem].cavevisionrangebonus );

	return sBonus;
}

BOOLEAN SOLDIERTYPE::IsFocusing(void)
{
	if (this->usSkillCounter[SOLDIER_COUNTER_FOCUS] &&
		!TileIsOutOfBounds(this->sFocusGridNo))// &&
		//this->inv[HANDPOS].exists() &&
		//IsWeapon(this->inv[HANDPOS].usItem) &&
		//WeaponReady(this))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::IsFocusing(INT32 sSpot, INT8 bLevel)
{
	UINT8 ubActive = (gTacticalStatus.uiFlags & TURNBASED) && (gTacticalStatus.uiFlags & INCOMBAT) ? 1 : 2;

	if (this->IsFocusing() &&
		this->usSkillCounter[SOLDIER_COUNTER_FOCUS] >= ubActive &&
		!TileIsOutOfBounds(sSpot) &&
		!TileIsOutOfBounds(this->sFocusGridNo) &&
		this->bFocusLevel == bLevel &&
		SpacesAway(sSpot, this->sFocusGridNo) <= 1)
		return TRUE;

	return FALSE;
}

void SOLDIERTYPE::StopFocusing(void)
{
	this->usSkillCounter[SOLDIER_COUNTER_FOCUS] = 0;
	this->sFocusGridNo = NOWHERE;
	this->bFocusLevel = 0;

	// sevenfm: update vision
	//HandleSight(this, SIGHT_LOOK);
	if (this->bTeam == gbPlayerNum)
		DirtyMercPanelInterface(this, DIRTYLEVEL1);
}

BOOLEAN SOLDIERTYPE::StartFocusing(INT32 sSpot, INT8 bLevel)
{
	if (!TileIsOutOfBounds(sSpot) && EnoughPoints(this, GetAPsToFocus(this, sSpot), 0, FALSE))
	{
		// deduct APs
		DeductPoints(this, GetAPsToFocus(this, sSpot), 0, 0);

		this->usSkillCounter[SOLDIER_COUNTER_FOCUS] = 1;
		this->sFocusGridNo = sSpot;
		this->bFocusLevel = bLevel;
		
		HandleSight(this, SIGHT_LOOK);

		DirtyMercPanelInterface(this, DIRTYLEVEL1);

		return TRUE;
	}	

	return FALSE;
}

// Flugente: spotter
BOOLEAN SOLDIERTYPE::IsSpotting()
{
	if (this->usSkillCounter[SOLDIER_COUNTER_SPOTTER] > 0 && 
		!TileIsOutOfBounds(this->sFocusGridNo))// &&
		//CanSpot())
	{
		return TRUE;
	}

	return FALSE;
}

// sevenfm: check if spotting at certain spot
BOOLEAN SOLDIERTYPE::IsSpotting(INT32 sSpot, INT8 bLevel)
{
	UINT8 ubActive = (gTacticalStatus.uiFlags & TURNBASED) && (gTacticalStatus.uiFlags & INCOMBAT) ? 1 : 2;

	if (this->IsSpotting() && 
		this->usSkillCounter[SOLDIER_COUNTER_SPOTTER] >= ubActive && 
		!TileIsOutOfBounds(sSpot) && 
		!TileIsOutOfBounds(this->sFocusGridNo) && 
		this->bFocusLevel == bLevel &&
		PythSpacesAway(sSpot, this->sFocusGridNo) <= this->GetSpottingRadius())
		return TRUE;

	return FALSE;
}

void SOLDIERTYPE::StopSpotting(void)
{
	this->usSkillCounter[SOLDIER_COUNTER_SPOTTER] = 0;
	this->sFocusGridNo = NOWHERE;
	this->bFocusLevel = 0;

	// sevenfm: update vision
	//HandleSight(this, SIGHT_LOOK);
	if(this->bTeam == gbPlayerNum)
		DirtyMercPanelInterface(this, DIRTYLEVEL1);
}

UINT8 SOLDIERTYPE::GetSpottingRadius(void)
{
	UINT8 ubRadius = 1;

	if (!TileIsOutOfBounds(this->sFocusGridNo) &&
		PythSpacesAway(this->sGridNo, this->sFocusGridNo) > DAY_VISION_RANGE / 2 &&
		gGameOptions.fNewTraitSystem && 
		gSkillTraitValues.fSCSpottingRadiusIncreased &&
		HAS_SKILL_TRAIT(this, SCOUTING_NT))
	{
		ubRadius += 1;
	}

	return ubRadius;
}

BOOLEAN SOLDIERTYPE::CanFocus(INT32 sTargetGridNo, INT8 bTargetLevel)
{	
	if (this->stats.bLife < OKLIFE || this->flags.fMercAsleep || this->bCollapsed || (this->usSoldierFlagMask & SOLDIER_POW))
		return FALSE;

	// sevenfm: cannot focus while cowering or in shock
	//if(this->IsCowering() || this->InShock())
		//return FALSE;

	// requires aimed gun and only works on gridnos in our direction
	if (gGameOptions.fNewTraitSystem &&
		this->inv[HANDPOS].exists() && 
		Item[this->inv[HANDPOS].usItem].usItemClass & IC_GUN && 
		WeaponReady(this) &&
		this->bScopeMode != USE_ALT_WEAPON_HOLD)
	{
		// additional checks if we want to know whether we can target a specific location
		if (!TileIsOutOfBounds(sTargetGridNo))
		{
			if (this->ubDirection != AIDirection(this->sGridNo, sTargetGridNo))
				return FALSE;

			gbForceWeaponReady = true;
			// sevenfm: check if we can see spot after activating binocs
			//UINT16 usSightLimit = this->GetMaxDistanceVisible(sTargetGridNo, this->pathing.bLevel, CALC_FROM_WANTED_DIR);
			INT32 val = SoldierToVirtualSoldierLineOfSightTest(this, sTargetGridNo, bTargetLevel, ANIM_STAND, TRUE, CALC_FROM_WANTED_DIR);
			gbForceWeaponReady = false;

			// error if we cannot see the target
			if (!val)
				return FALSE;
		}

		return TRUE;
	}

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CanSpot(INT32 sTargetGridNo, INT8 bTargetLevel)
{
	if ( this->stats.bLife < OKLIFE || this->flags.fMercAsleep || this->bCollapsed  || (this->usSoldierFlagMask & SOLDIER_POW) )
		return FALSE;

	// additional checks if we want to know whether we can target a specific location
	if (!TileIsOutOfBounds(sTargetGridNo))
	{
		//if (PythSpacesAway(this->sGridNo, sTargetGridNo) < 2 * gGameExternalOptions.usSpotterRange)
			//return FALSE;

		gbForceBinocsReady = true;
		// sevenfm: check if we can see spot after activating binocs
		//UINT16 usSightLimit = this->GetMaxDistanceVisible(sTargetGridNo, this->pathing.bLevel, CALC_FROM_WANTED_DIR);
		INT32 val = SoldierToVirtualSoldierLineOfSightTest(this, sTargetGridNo, bTargetLevel, ANIM_STAND, TRUE, CALC_FROM_WANTED_DIR);
		gbForceBinocsReady = false;

		// error if we cannot see the target
		if ( !val )
			return FALSE;
	}

	// no item -> no spotting
	if( !this->inv[HANDPOS].exists() )
		return FALSE;

	// cannot spot with weapons
	if( IsWeapon(this->inv[HANDPOS].usItem) )
		return FALSE;

	// sevenfm: can spot from main hand only
	if( GetObjectModifier( this, &(this->inv[ HANDPOS ]), gAnimControl[ this->usAnimState ].ubEndHeight, ITEMMODIFIER_SPOTTER ) == 0 )
		return FALSE;

	return TRUE;
}

BOOLEAN SOLDIERTYPE::BecomeSpotter(INT32 sTargetGridNo, INT8 bTargetLevel)
{
	// not possible if already spotting
	if (this->IsSpotting() && this->sFocusGridNo == sTargetGridNo && this->bFocusLevel == bTargetLevel)
	{
		if (this->bTeam == gbPlayerNum)
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ALREADY_SPOTTING ]);

		return FALSE;
	}

	if (!CanSpot(sTargetGridNo, bTargetLevel))
	{
		if (this->bTeam == gbPlayerNum)
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_CANNOT_SPOT_LOCATION]);

		return FALSE;
	}

	// deduct APs
	DeductPoints(this, GetAPsToSpot(this, sTargetGridNo), 0, 0);

	// add to counter
	this->usSkillCounter[SOLDIER_COUNTER_SPOTTER] = 1;
	this->sFocusGridNo = sTargetGridNo;
	this->bFocusLevel = bTargetLevel;

	// sevenfm: update vision
	HandleSight(this, SIGHT_LOOK | SIGHT_INTERRUPT);

	DirtyMercPanelInterface(this, DIRTYLEVEL1);

	return TRUE;
}

BOOLEAN SOLDIERTYPE::CanDoubleToss(void)
{
	if (this->HasBackgroundFlag(BACKGROUND_DOUBLE_TOSS) &&
		this->inv[HANDPOS].exists() &&
		this->inv[SECONDHANDPOS].exists() &&
		Item[this->inv[HANDPOS].usItem].usItemClass == IC_GRENADE &&
		Item[this->inv[HANDPOS].usItem].ubCursor == TOSSCURS &&
		Item[this->inv[SECONDHANDPOS].usItem].usItemClass == IC_GRENADE &&
		Item[this->inv[SECONDHANDPOS].usItem].ubCursor == TOSSCURS)
		return TRUE;
	return FALSE;
}

BOOLEAN HAS_SKILL_TRAIT( SOLDIERTYPE * pSoldier, UINT8 uiSkillTraitNumber )
{
	if ( pSoldier == NULL )
		return( FALSE );

	if(uiSkillTraitNumber == OPTIONSSKILLS)
	{
		return HandleTBCheckOptionsMenu();
	}

	// Flugente: compatibility with skills
	if ( uiSkillTraitNumber >= VARIOUSSKILLS)
		return TRUE;

	INT8 bNumMajorTraitsCounted = 0;
	INT8 bMaxTraits = gSkillTraitValues.ubMaxNumberOfTraits;
	INT8 bMaxMajorTraits = gSkillTraitValues.ubNumberOfMajorTraitsAllowed;

	// check old/new traits
	if (gGameOptions.fNewTraitSystem)
	{
		// exception for special merc
		//if ( gSkillTraitValues.fAllowSpecialMercTraitsException && pSoldier->ubProfile == gSkillTraitValues.ubSpecialMercID)
		//{
		//	bMaxTraits++;
		//	bMaxMajorTraits++;
		//}
		
		for ( INT8 bCnt = 0; bCnt < min(30,bMaxTraits); bCnt++ )
		{
			if ( TwoStagedTrait( uiSkillTraitNumber ) )
			{
				if (pSoldier->stats.ubSkillTraits[ bCnt ] == uiSkillTraitNumber)
				{
					return( TRUE );
				}
				else if ( TwoStagedTrait(pSoldier->stats.ubSkillTraits[ bCnt ]) )
				{
					bNumMajorTraitsCounted++;
				}
				// if we exceeded the allowed number of major traits, ignore the rest of them
				if ( bNumMajorTraitsCounted >= min(20,bMaxMajorTraits) )
				{
					break;
				}
			}
			else
			{
				if (pSoldier->stats.ubSkillTraits[ bCnt ] == uiSkillTraitNumber)
				{
					return( TRUE );
				}
			}
		}
	}
	else
	{
		if (pSoldier->stats.ubSkillTraits[ 0 ] == uiSkillTraitNumber)
			return( TRUE );
		if (pSoldier->stats.ubSkillTraits[ 1 ] == uiSkillTraitNumber)
			return( TRUE );
	}
	return( FALSE );
}

UINT8 NUM_SKILL_TRAITS( SOLDIERTYPE * pSoldier, UINT8 uiSkillTraitNumber )
{
	if ( pSoldier == NULL )
		return( 0 );

	UINT8 ubNumberOfTraits = 0;
	UINT8 ubNumMajorTraitsCounted = 0;
	UINT8 ubMaxTraits = gSkillTraitValues.ubMaxNumberOfTraits;
	UINT8 ubMaxMajorTraits = gSkillTraitValues.ubNumberOfMajorTraitsAllowed;

	// check old/new traits
	if (gGameOptions.fNewTraitSystem)
	{
		// exception for special merc
		//if ( gSkillTraitValues.fAllowSpecialMercTraitsException && pSoldier->ubProfile == gSkillTraitValues.ubSpecialMercID)
		//{
		//	bMaxTraits++;
		//	bMaxMajorTraits++;
		//}
		
		for ( UINT8 ubCnt = 0; ubCnt < min(30,ubMaxTraits); ubCnt++ )
		{
			if ( TwoStagedTrait( uiSkillTraitNumber ) )
			{
				if ( pSoldier->stats.ubSkillTraits[ ubCnt ] == uiSkillTraitNumber )
				{
					ubNumberOfTraits++;
					ubNumMajorTraitsCounted++;
				}
				else if ( TwoStagedTrait( pSoldier->stats.ubSkillTraits[ ubCnt ] ) )
				{
					ubNumMajorTraitsCounted++;
				}
				// if we exceeded the allowed number of major traits, ignore the rest of them
				if ( ubNumMajorTraitsCounted >= min(20,ubMaxMajorTraits) )
				{
					break;
				}
			}
			else
			{
				if ( pSoldier->stats.ubSkillTraits[ ubCnt ] == uiSkillTraitNumber )
				{
					ubNumberOfTraits++;
				}
			}
		}
		// cannot have more than one same minor trait
		if( !TwoStagedTrait(uiSkillTraitNumber) )
			return ( min(1, ubNumberOfTraits) );
		else
			return ( min(2, ubNumberOfTraits) );
	}
	else
	{
		if (pSoldier->stats.ubSkillTraits[ 0 ] == uiSkillTraitNumber)
			ubNumberOfTraits++;
		if (pSoldier->stats.ubSkillTraits[ 1 ] == uiSkillTraitNumber)
			ubNumberOfTraits++;	

		// Electronics, Ambidextrous and Camouflaged can only be of one grade
		if( uiSkillTraitNumber == ELECTRONICS_OT || 
			 uiSkillTraitNumber == AMBIDEXT_OT ||
			  uiSkillTraitNumber == CAMOUFLAGED_OT )
			return ( min(1, ubNumberOfTraits) );
		else
			return ( ubNumberOfTraits );
	}
}

UINT8 GetSquadleadersCountInVicinity( SOLDIERTYPE * pSoldier, BOOLEAN fWithHigherLevel, BOOLEAN fDontCheckDistance )
{
	UINT8 cnt = 0;
	UINT8 ubNumberSL = 0;

	// loop through all soldiers around
	for ( cnt = gTacticalStatus.Team[ pSoldier->bTeam ].bFirstID ; cnt <= gTacticalStatus.Team[ pSoldier->bTeam ].bLastID ; cnt++ )
	{
		// Get active conscious soldier
		if (MercPtrs[cnt] != pSoldier &&
			MercPtrs[cnt]->bActive &&
			MercPtrs[cnt]->stats.bLife >= OKLIFE &&
			!MercPtrs[cnt]->IsUnconscious() &&
			!MercPtrs[cnt]->IsPOW() &&
			HAS_SKILL_TRAIT(MercPtrs[cnt], SQUADLEADER_NT))
		{
			// check if within distance
			// if both have extended ear, the distance is bigger and they don't need to see each other 
			// note that enemy always get the bonus if within distance, regardless of extended ears
			// Flugente: moved around arguments for speed reason
			if (fDontCheckDistance ||
				(PythSpacesAway(pSoldier->sGridNo, MercPtrs[cnt]->sGridNo) <= gSkillTraitValues.usSLRadiusExtendedEar &&
				HasExtendedEarOn(pSoldier, TRUE) &&
				HasExtendedEarOn(MercPtrs[cnt], TRUE) &&
				!SectorJammed() &&
				pSoldier->bDeafenedCounter == 0 &&
				MercPtrs[cnt]->bDeafenedCounter == 0) ||
				(PythSpacesAway(pSoldier->sGridNo, MercPtrs[cnt]->sGridNo) <= gSkillTraitValues.usSLRadiusNormal))
				// sevenfm: disabled for speed reason
				//SoldierToSoldierLineOfSightTest(pSoldier, MercPtrs[cnt], TRUE, CALC_FROM_ALL_DIRS) &&
				//SoldierToSoldierLineOfSightTest(MercPtrs[cnt], pSoldier, TRUE, CALC_FROM_ALL_DIRS)))
			{
				// If checking for higher level SL
				// also count in already acquired level increases from other SLs
				if (fWithHigherLevel)
				{
					if ( MercPtrs[ cnt ]->stats.bExpLevel > (pSoldier->stats.bExpLevel+(ubNumberSL*gSkillTraitValues.ubSLEffectiveLevelInRadius)) )
						ubNumberSL += min( (max(0,(MercPtrs[ cnt ]->stats.bExpLevel - (pSoldier->stats.bExpLevel+(ubNumberSL*gSkillTraitValues.ubSLEffectiveLevelInRadius))))), (NUM_SKILL_TRAITS( MercPtrs[ cnt ], SQUADLEADER_NT )));
				}
				else
				{
					ubNumberSL += NUM_SKILL_TRAITS( MercPtrs[ cnt ], SQUADLEADER_NT );
				}

				if (ubNumberSL >= gSkillTraitValues.ubSLMaxBonuses)
					break;
			}
		}
	}

	// special loop for militia - they can get a bonus from our mercs
	if ( pSoldier->bTeam == MILITIA_TEAM && ubNumberSL < gSkillTraitValues.ubSLMaxBonuses )
	{
		for ( cnt = gTacticalStatus.Team[ OUR_TEAM ].bFirstID ; cnt <= gTacticalStatus.Team[ OUR_TEAM ].bLastID ; ++cnt )
		{
			// Get active conscious soldier
			if (MercPtrs[ cnt ] != pSoldier && 
				MercPtrs[ cnt ]->bActive &&
				MercPtrs[ cnt ]->stats.bLife >= OKLIFE && 
				!MercPtrs[cnt]->IsUnconscious() &&
				HAS_SKILL_TRAIT( MercPtrs[ cnt ], SQUADLEADER_NT ))
			{
				// check if within distance
				// Flugente: moved around arguments for speed reason
				if (fDontCheckDistance ||
					(PythSpacesAway(pSoldier->sGridNo, MercPtrs[cnt]->sGridNo) <= gSkillTraitValues.usSLRadiusExtendedEar &&
					HasExtendedEarOn(pSoldier, TRUE) &&
					HasExtendedEarOn(MercPtrs[cnt], TRUE) &&
					!SectorJammed() &&
					pSoldier->bDeafenedCounter == 0 &&
					MercPtrs[cnt]->bDeafenedCounter == 0) ||
					(PythSpacesAway(pSoldier->sGridNo, MercPtrs[cnt]->sGridNo) <= gSkillTraitValues.usSLRadiusNormal))
					// sevenfm: disabled for speed reason
					//SoldierToSoldierLineOfSightTest(pSoldier, MercPtrs[cnt], TRUE, CALC_FROM_ALL_DIRS) &&
					//SoldierToSoldierLineOfSightTest(MercPtrs[cnt], pSoldier, TRUE, CALC_FROM_ALL_DIRS)))
				{
					// If checking for higher level SL
					// also count in already acquired level increases from other SLs
					if (fWithHigherLevel)
					{
						if ( MercPtrs[ cnt ]->stats.bExpLevel > (pSoldier->stats.bExpLevel+(ubNumberSL*gSkillTraitValues.ubSLEffectiveLevelInRadius)) )
							ubNumberSL += min( (max(0,(MercPtrs[ cnt ]->stats.bExpLevel - (pSoldier->stats.bExpLevel+(ubNumberSL*gSkillTraitValues.ubSLEffectiveLevelInRadius))))), (NUM_SKILL_TRAITS( MercPtrs[ cnt ], SQUADLEADER_NT )));
					}
					else
					{
						ubNumberSL += NUM_SKILL_TRAITS( MercPtrs[ cnt ], SQUADLEADER_NT );
					}

					if (ubNumberSL >= gSkillTraitValues.ubSLMaxBonuses)
						break;
				}
			}
		}
	}

	// 3 bonuses are a max by default
	return( min( gSkillTraitValues.ubSLMaxBonuses, ubNumberSL));
}

BOOLEAN TwoStagedTrait( UINT8 uiSkillTraitNumber )
{
	return( uiSkillTraitNumber > 0 && (uiSkillTraitNumber <= NUM_ORIGINAL_MAJOR_TRAITS || uiSkillTraitNumber == COVERT_NT) );
}

BOOLEAN GetRadioOperatorSignal(UINT8 usOwner, INT32* psTargetGridNo)
{
	// get the 'real owner'
	if ( usOwner > 1 )
	{
		// a merc planted this - if he's a radio operator, use his gridno
		SOLDIERTYPE* pSoldier = MercPtrs[usOwner - 2];

		if ( pSoldier && pSoldier->CanUseRadio(FALSE) && pSoldier->bActive && pSoldier->bInSector && ( pSoldier->sSectorX == gWorldSectorX ) && ( pSoldier->sSectorY == gWorldSectorY ) && ( pSoldier->bSectorZ == gbWorldSectorZ) )
		{
			*psTargetGridNo = pSoldier->sGridNo;
			//! sevenfm: what's this for?
			// pSoldier->bSide;
			return TRUE;
		}
	}
	// check for the side that ordered this
	else
	{
		UINT8 bTeam = MILITIA_TEAM;
		if ( usOwner )
			bTeam = ENEMY_TEAM;

		SOLDIERTYPE* pSoldier = NULL;
		INT32 cnt = gTacticalStatus.Team[ bTeam ].bFirstID;
		INT32 lastid = gTacticalStatus.Team[ bTeam ].bLastID;
		for ( pSoldier = MercPtrs[ cnt ]; cnt <= lastid; ++cnt, ++pSoldier)
		{
			if ( pSoldier && pSoldier->CanUseRadio(FALSE) && pSoldier->bActive && pSoldier->bInSector && ( pSoldier->sSectorX == gWorldSectorX ) && ( pSoldier->sSectorY == gWorldSectorY ) && ( pSoldier->bSectorZ == gbWorldSectorZ) )
			{
				*psTargetGridNo = pSoldier->sGridNo;
				//! sevenfm: what's this for?
				//pSoldier->bSide;
				return TRUE;
			}
		}
	}

	return FALSE;
}

BOOLEAN IsValidArtilleryOrderSector( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, UINT8 bTeam )
{
	// is the sector valid?
	if ( bSectorZ > 0 || sSectorX < 1 || sSectorX >= MAP_WORLD_X - 1 || sSectorY < 1 || sSectorY >= MAP_WORLD_Y - 1 )
		return FALSE;

	UINT16 usEnemies = (UINT16)NumEnemiesInAnySector( sSectorX, sSectorY, bSectorZ );
	UINT16 usMilitia = (UINT16)GetNumberOfMilitiaInSector( sSectorX, sSectorY, (INT16)bSectorZ );
	// sevenfm: r8380
	//UINT16 usMercs   = (UINT16)PlayerMercsInSector( (UINT8)sSectorX, (UINT8)sSectorY, (UINT8)bSectorZ );
	// sevenfm: r8399
	//UINT16 usMercs = NumPlayerTeamMembersInSector( sSectorX, sSectorY, bSectorZ );
	UINT16 usMercs = (UINT16)PlayerMercsInSector( (UINT8)sSectorX, (UINT8)sSectorY, (UINT8)bSectorZ );

	SECTORINFO *pSectorInfo = &(SectorInfo[SECTOR( sSectorX, sSectorY )]);

	// sector must be free of members of an opposing team
	if ( bTeam == ENEMY_TEAM )
	{
		if ( !usEnemies || usMilitia || usMercs )
			return FALSE;

		// there have to be enough guys here to fire at least one shot
		if ( usEnemies < gSkillTraitValues.usVOMortarCountDivisor )
			return FALSE;

		if ( (usEnemies * gSkillTraitValues.usVOMortarPointsAdmin) < (gSkillTraitValues.usVOMortarShellDivisor * (usEnemies / gSkillTraitValues.usVOMortarCountDivisor)) )
			return FALSE;

		// cannot fire if artillery was used recently
		if ( GetWorldTotalMin( ) < pSectorInfo->uiTimeAIArtillerywasOrdered + gSkillTraitValues.bVOArtillerySectorFrequency )
			return FALSE;
	}
	else if ( bTeam == MILITIA_TEAM )
	{
		if ( usEnemies || !usMilitia )
			return FALSE;

		// there have to be enough guys here to fire at least one shot
		if ( usMilitia < gSkillTraitValues.usVOMortarCountDivisor )
			return FALSE;

		if ( (usMilitia * gSkillTraitValues.usVOMortarPointsAdmin) < (gSkillTraitValues.usVOMortarShellDivisor * (usMilitia / gSkillTraitValues.usVOMortarCountDivisor)) )
			return FALSE;

		// cannot fire if artillery was used recently
		if ( GetWorldTotalMin( ) < pSectorInfo->uiTimeAIArtillerywasOrdered + gSkillTraitValues.bVOArtillerySectorFrequency )
			return FALSE;
	}
	else if ( bTeam == OUR_TEAM )
	{
		if ( usEnemies || !usMercs )
			return FALSE;

		// we can relay orders only if someone in the sector has a working radio set and a mortar
		BOOLEAN activeradio = FALSE;
		BOOLEAN mortarfound = FALSE;
		SOLDIERTYPE* pSoldier = NULL;
		INT32 cnt = gTacticalStatus.Team[ bTeam ].bFirstID;
		INT32 lastid = gTacticalStatus.Team[ bTeam ].bLastID;
		for ( pSoldier = MercPtrs[ cnt ]; cnt <= lastid; ++cnt, ++pSoldier)
		{
			// check if soldier exists in this sector, and is on duty
			if ( !pSoldier || !pSoldier->bActive || pSoldier->sSectorX != sSectorX || pSoldier->sSectorY != sSectorY || pSoldier->bSectorZ != bSectorZ || pSoldier->bAssignment > ON_DUTY )
				continue;

			if ( pSoldier->CanUseRadio(FALSE) )
				activeradio = TRUE;

			if ( pSoldier->HasMortar() )
				mortarfound = TRUE;
		}

		if ( !activeradio || !mortarfound )
			return FALSE;
	}

	return TRUE;
}

BOOLEAN SectorJammed()
{
	// check every soldier: are we jamming frequencies?
	SOLDIERTYPE* pSoldier = NULL;
	INT32 cnt = gTacticalStatus.Team[ OUR_TEAM ].bFirstID;
	INT32 lastid = MAX_NUM_SOLDIERS;
	for ( pSoldier = MercPtrs[ cnt ]; cnt < lastid; ++cnt, ++pSoldier)
	{
		if ( pSoldier->sSectorX == gWorldSectorX && pSoldier->sSectorY == gWorldSectorY && pSoldier->bSectorZ == gbWorldSectorZ && pSoldier->stats.bLife > 0 && pSoldier->IsJamming() )
			return TRUE;
	}

	return FALSE;
}

BOOLEAN TeamIsScanning(INT8 bTeam)
{
	if( bTeam >= MAXTEAMS )
	{
		return FALSE;
	}

	// check every soldier: are we jamming frequencies?
	SOLDIERTYPE* pSoldier = NULL;
	INT32 cnt = gTacticalStatus.Team[ bTeam ].bFirstID;
	INT32 lastid = gTacticalStatus.Team[ bTeam ].bLastID;
	for ( pSoldier = MercPtrs[ cnt ]; cnt <= lastid; ++cnt, ++pSoldier)
	{
		if ( pSoldier->sSectorX == gWorldSectorX && pSoldier->sSectorY == gWorldSectorY && pSoldier->bSectorZ == gbWorldSectorZ && pSoldier->stats.bLife > 0 && pSoldier->IsScanning() )
			return TRUE;
	}

	return FALSE;
}

// bonus for snipers firing at this location (we get this if there are spotters)
UINT16	GridNoSpotterCTHBonus( SOLDIERTYPE* pSniper, INT32 sGridNo, INT8 bTeam)
{
	CHECKF(pSniper);
	CHECKF(!TileIsOutOfBounds(sGridNo));

	UINT16 bestvalue = 0;
	UINT16 usCounter;

	SOLDIERTYPE* pSoldier = NULL;
	INT32 cnt = gTacticalStatus.Team[ bTeam ].bFirstID;
	INT32 lastid = gTacticalStatus.Team[ bTeam ].bLastID;

	for ( pSoldier = MercPtrs[ cnt ]; cnt <= lastid; ++cnt, ++pSoldier)
	{
		if ( pSoldier != pSniper && 
			pSoldier->sSectorX == gWorldSectorX && 
			pSoldier->sSectorY == gWorldSectorY && 
			pSoldier->bSectorZ == gbWorldSectorZ &&
			pSoldier->IsSpotting() &&
			!TileIsOutOfBounds(pSoldier->sFocusGridNo) &&
			PythSpacesAway(pSoldier->sFocusGridNo, sGridNo) <= pSoldier->GetSpottingRadius() &&
			PythSpacesAway(pSoldier->sGridNo, pSniper->sGridNo) <= gGameExternalOptions.usSpotterRange)
		{
			BOOLEAN targetseen = FALSE;

			UINT usID = WhoIsThere2( sGridNo, pSniper->bTargetLevel );

			// is someone is at the sGridNo, check whether the spotter can see any part of him check whether head can be seen)
			if ( usID != NOBODY && SoldierToSoldierLineOfSightTest( pSoldier, MercPtrs[usID], 0, NO_DISTANCE_LIMIT, AIM_SHOT_HEAD ) > 0 )
				targetseen = TRUE;
			// otherwise check whether we can see the ground floor
			else if ( SoldierToVirtualSoldierLineOfSightTest( pSoldier, sGridNo, pSniper->pathing.bLevel, ANIM_PRONE, FALSE, NO_DISTANCE_LIMIT ) > 0 )
				targetseen = TRUE;

			if ( targetseen )
			{
				// spotter items are used to determine effectiveness. cap each hand item to a maximum of 100 pts (to keep players from using guns with tons of attachments that have been declared 'spotter items')
				UINT16 itembonus = 0;
				if ( pSoldier->inv[HANDPOS].exists() )
					itembonus += min(100, GetObjectModifier( pSoldier, &(pSoldier->inv[ HANDPOS ]), gAnimControl[ pSoldier->usAnimState ].ubEndHeight, ITEMMODIFIER_SPOTTER ) );
				
				usCounter = pSoldier->usSkillCounter[SOLDIER_COUNTER_SPOTTER];

				// base spotter effectivity depends on 40% items, 30% experience, 20% marksmanship an 10% leadership 
				// the nominal value is between 0 and 1000 (though the actual value can be raised higher, due to effective stat and level boni)
				// sevenfm: use Wisdom instead of leadership, also doubled value of itembonus to actually reach theoretical value 1000
				//UINT32 value = 4 * itembonus + 30 * EffectiveExpLevel(pSoldier, TRUE) + EffectiveMarksmanship(pSoldier) + EffectiveWisdom(pSoldier) + EffectiveLeadership(pSoldier);
				UINT32 value = 4 * itembonus + 30 * EffectiveExpLevel(pSoldier, TRUE) + EffectiveMarksmanship(pSoldier) + 2 * EffectiveWisdom(pSoldier);

				// sevenfm: bonus for scout trait
				if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(pSoldier, SCOUTING_NT))
				{
					value += 200;
				}
				
				// lowered effectivity if we're fatigued
				ReducePointsForFatigue( pSoldier, &value );

				// lowered effectivity if we're wounded
				value = (value * pSoldier->stats.bLife / pSoldier->stats.bLifeMax);
				
				// effectivity of spotter and sniper working together in percent
				UINT16 effectivity = 100;

				// sociable mercs get a bonus, loners get a malus
				if ( OKToCheckOpinion(pSoldier->ubProfile) )
				{
					MERCPROFILESTRUCT*	pProfile = &(gMercProfiles[ pSoldier->ubProfile ]);

					switch( pProfile->bCharacterTrait )
					{
					case CHAR_TRAIT_SOCIABLE:
						effectivity += 10;
						break;

					case CHAR_TRAIT_LONER:
						effectivity -= 10;
						break;
					}
				}

				if ( OKToCheckOpinion(pSniper->ubProfile) )
				{
					MERCPROFILESTRUCT*	pProfile_Sniper = &(gMercProfiles[ pSniper->ubProfile ]);

					switch( pProfile_Sniper->bCharacterTrait )
					{
					case CHAR_TRAIT_SOCIABLE:
						effectivity += 10;
						break;

					case CHAR_TRAIT_LONER:
						effectivity -= 10;
						break;
					}
				}

				// relation between sniper and spotter is important - they need to trust each other (-50 to 50)
				INT8 relation = min( 2*BUDDY_OPINION, max( 2*HATED_OPINION, SoldierRelation(pSoldier, pSniper) + SoldierRelation(pSniper, pSoldier) ) );

				// relation counts twice. Also account for special background. Effectivity cannot be lower than 0%!
				effectivity = max(0, effectivity + 2 * relation + pSoldier->GetBackgroundValue(BG_PERC_SPOTTER) );
				
				// a good relation boosts value tremendously - a bad relation makes spotting useless
				// the spotter background also alters effectiveness
				// -> value between 0 and 2000
				value = (value * effectivity ) / 100;

				// longer spotting gives a linear bonus - up to 100% -> value between 0 and 4600
				value = value * min(usCounter, gGameExternalOptions.usSpotterPreparationTurns) / gGameExternalOptions.usSpotterPreparationTurns;
				
				// sevenfm: reduce effect on close distance
				if (PythSpacesAway(pSoldier->sGridNo, sGridNo) < 2 * gGameExternalOptions.usSpotterRange)
					value = value * PythSpacesAway(pSoldier->sGridNo, sGridNo) / (2 * gGameExternalOptions.usSpotterRange);

				value = (value * gGameExternalOptions.usSpotterMaxCTHBoost) / 2000;
								
				if ( value > bestvalue )
					bestvalue = value;
			}
		}
	}

	// limit value
	bestvalue = min(gGameExternalOptions.usSpotterMaxCTHBoost, bestvalue);

	return bestvalue;
}

BOOLEAN	HasSpotterNearby(SOLDIERTYPE* pSniper, INT8 bTeam)
{
	CHECKF(pSniper);

	SOLDIERTYPE* pSoldier = NULL;
	INT32 cnt = gTacticalStatus.Team[bTeam].bFirstID;
	INT32 lastid = gTacticalStatus.Team[bTeam].bLastID;

	for (pSoldier = MercPtrs[cnt]; cnt <= lastid; ++cnt, ++pSoldier)
	{
		if (pSoldier != pSniper &&
			pSoldier->sSectorX == gWorldSectorX &&
			pSoldier->sSectorY == gWorldSectorY &&
			pSoldier->bSectorZ == gbWorldSectorZ &&
			pSoldier->IsSpotting() &&
			PythSpacesAway(pSoldier->sGridNo, pSniper->sGridNo) <= gGameExternalOptions.usSpotterRange)
		{
			return TRUE;
		}
	}

	return FALSE;
}

void SOLDIERTYPE::StartRadioAnimation(void)
{
	if (this->bInSector)
	{
		if ((this->ubBodyType == REGMALE || this->ubBodyType == BIGMALE) &&
			!Water(this->sGridNo, this->pathing.bLevel) &&
			this->bVisible == TRUE)
		{
			switch (gAnimControl[this->usAnimState].ubEndHeight)
			{
			case ANIM_STAND:
				this->EVENT_InitNewSoldierAnim(AI_RADIO, 0, FALSE);
				break;

			case ANIM_CROUCH:
				this->EVENT_InitNewSoldierAnim(AI_CR_RADIO, 0, FALSE);
				break;
			}
		}

		if (WeaponReady(this) && PickSoldierReadyAnimation(this, TRUE, FALSE) != INVALID_ANIMATION)
		{
			this->InternalSoldierReadyWeapon(this->ubDirection, TRUE, FALSE);
			//HandleSight(pSoldier, SIGHT_LOOK);
		}
	}	
}

BOOLEAN SOLDIERTYPE::CanOrderSectorMilitia(void)
{
	if (this->bDeafenedCounter || SectorJammed())
		return FALSE;

	if (HasExtendedEarOn(this, TRUE) || this->CanUseRadio(FALSE))
		return TRUE;

	return FALSE;
}

BOOLEAN SOLDIERTYPE::CanOrderMilitia(SOLDIERTYPE *pTarget, BOOLEAN fRadio)
{
	CHECKF(pTarget);

	if (pTarget->stats.bLife < OKLIFE || pTarget->IsUnconscious() || pTarget->bDeafenedCounter > 0)
		return FALSE;

	//if (fRadio && HasExtendedEarOn(this, TRUE) && !SectorJammed() && (!gTacticalStatus.fEnemyInSector || gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(this, SQUADLEADER_NT)) ||
	if (fRadio && HasExtendedEarOn(this, TRUE) && !SectorJammed() && gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(this, SQUADLEADER_NT) ||
		fRadio && this->CanUseRadio(FALSE) && !SectorJammed() ||
		SoldierToSoldierLineOfSightTest(this, pTarget, TRUE, CALC_FROM_ALL_DIRS) && (fRadio && HasExtendedEarOn(this, TRUE) && !SectorJammed() || LOS_Soldier(this, pTarget, LOS_UNREADY, CALC_FROM_ALL_DIRS)))
		return TRUE;
	
	return FALSE;
}
