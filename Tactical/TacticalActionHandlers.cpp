#ifdef PRECOMPILEDHEADERS
#include "Tactical All.h"
#include "Language Defines.h"
#include "HelpScreen.h"
#include "Prebattle Interface.h"
#include "ambient control.h"
#include "DisplayCover.h"
#include "_Ja25Englishtext.h"
#else
#include "builddefines.h"
#include <stdio.h>
#include <string.h>
#include "stdlib.h"
#include "debug.h"
#include "math.h"
#include "jascreens.h"
#include "pathai.h"
#include "Animation Control.h"
#include "Animation Data.h"
#include "Event Pump.h"
#include "Timer Control.h"
#include "Handle UI.h"
#include "Isometric Utils.h"
#include "input.h"
#include "overhead.h"
#include "Sys Globals.h"
#include "screenids.h"
#include "interface.h"
#include "cursor control.h"
#include "points.h"
#include "Interactive Tiles.h"
#include "interface cursors.h"
#include "weapons.h"
#include "lighting.h"
#include "sound control.h"
#include "environment.h"
#include "Music Control.h"
#include "ai.h"
#include "renderworld.h"
#include "font control.h"
#include "worldman.h"
#include "Handle UI Plan.h"
#include "message.h"
#ifdef NETWORKED
#include "Networking.h"
#include "Communication.h"
#endif
#include "overhead map.h"
#include "world items.h"
#include "Game Clock.h"
#include "interface items.h"
#include "physics.h"
#include "ui cursors.h"
#include "strategicmap.h"
#include "soldier profile.h"
#include "soldier create.h"
#include "soldier add.h"
#include "dialogue control.h"
#include "interface dialogue.h"
#include "opplist.h"
#include "messageboxscreen.h"
#include "gameloop.h"
#include "spread burst.h"
#include "explosion control.h"
#include "QuestDebug.h"
#include "assignments.h"
#include "EditScreen.h"
#include "SaveLoadGame.h"
#include "los.h"
#include "Exit Grids.h"
#include "Strategic Exit GUI.h"
#include "auto bandage.h"
#include "Options Screen.h"
#include "squads.h"
#include "interface panels.h"
#include "soldier tile.h"
#include "Soldier functions.h"
#include "Game Events.h"
#include "english.h"
#include "Random.h"
#include "Map Screen Interface.h"
#include "Quest Debug System.h"
#include "Arms Dealer Init.h"
#include "ShopKeeper Interface.h"
#include "GameSettings.h"
#include "vehicles.h"
#include "SaveLoadScreen.h"
#include "Air raid.h"
#include "meanwhile.h"
#include "text.h"
#include "Inventory Choosing.h"
#include "soldier macros.h"
#include "HelpScreen.h"
#include "cheats.h"
#include "displaycover.h"
#include "Tactical Save.h"
#include "history.h"
#include "Queen Command.h"
#include "PreBattle Interface.h"
#include "_Ja25EnglishText.h"
#include "Militia Control.h"
#include "Ambient Control.h"
#include "Strategic AI.h"
#endif

#include "TacticalActionHandlers.h"
#include "connect.h"
#include "fresh_header.h"
#include "IMP Skill Trait.h"
#include "SkillMenu.h"
#include "Map Screen Interface Map Inventory.h"
#include "InterfaceItemImages.h"
#include "AIInternals.h"
#include "buildings.h"
#include "Render Fun.h"
#include "SkillCheck.h"
#include "Campaign.h"
#include "WCheck.h"
#include "SmokeEffects.h"
#include "Handle Items.h"
#include "drugs and alcohol.h"
#include "structure wrap.h"
#include "CampaignStats.h"
#include "Boxing.h"
#include "Quests.h"
#include "food.h"
#include "VehicleMenu.h"
#include "Strategic.h"
#include "SaveLoadMap.h"
#include "Map Information.h"
#include "Keys.h"
#include "Rain.h"

// Gemini: extracted shared tactical action handlers from Tactical/Turn Based Input.cpp

extern SOLDIERTYPE *gpSMCurrentMerc;
extern COVER_DRAW_MODE gubDrawMode;
extern MINES_DRAW_MODE gubDrawModeMine;
extern SkillSelection gSkillSelection;
extern MOUSE_REGION gMPanelRegion;
extern INT32 iSMPanelButtons[NUM_SM_BUTTONS];
extern INT16 brstmode;
extern OBJECTTYPE *gpItemDescObject;
extern BOOLEAN gfNextFireJam;

extern BOOLEAN HandleUIReloading(SOLDIERTYPE *pSoldier);
extern SOLDIERTYPE *FindNextActiveSquad(SOLDIERTYPE *pSoldier);
extern SOLDIERTYPE *FindPrevActiveSquad(SOLDIERTYPE *pSoldier);
extern void SwapGoggles(SOLDIERTYPE *pTeamSoldier);
extern void SwapGogglesUniformly(SOLDIERTYPE *pTeamSoldier, BOOLEAN fToNightVision);
extern void SetBurstMode();
extern void HandleStealthChangeFromUIKeys();
extern void HandleStanceChangeFromUIKeys(UINT8 ubAnimHeight);
extern BOOLEAN CompatibleAmmoForGun(OBJECTTYPE *pTryObject, OBJECTTYPE *pTestObject);
extern BOOLEAN WeSeeNoOne(void);
extern void ToggleTurnMode();
extern void SeparateItems();
extern void StackAndSort(BOOLEAN fRestrictToAmmo);

// sevenfm: common TurnBased functionality
void HandleTBLook( UINT32 *puiNewEvent )
{
	//*puiNewEvent = LC_LOOK;
	if(gCurrentUIMode == CONFIRM_ACTION_MODE)
		brstmode=(brstmode==1)?0:1;
	else
	{
		ErasePath( TRUE );
		*puiNewEvent = LC_ON_TERRAIN;
	}
}

void HandleTBBreakWindow(void)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->CanBreakWindow())
	{
		pSoldier->BreakWindow();
	}
}

void HandleTBStartDrag(void)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->CanStartDrag())
	{
		pSoldier->StartDrag();
	}
}

void HandleTBStopDrag(void)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->IsDragging())
	{
		pSoldier->CancelDrag();
	}
}

void HandleTBStartCower(void)
{
	if (gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
		BOOLEAN fCower = FALSE;

		if (pSoldier->IsMercBodyType() &&
			!pSoldier->MercInWater() &&
			!pSoldier->bCollapsed &&
			!pSoldier->bBreathCollapsed &&
			!pSoldier->IsCowering() &&
			EnoughPoints(pSoldier, APBPConstants[MAX_AP_CARRIED], 0, TRUE))
		{
			// start cowering
			if (pSoldier->AnimEndHeight() == ANIM_STAND || pSoldier->AnimEndHeight() == ANIM_CROUCH)
			{
				pSoldier->usPendingAnimation = NO_PENDING_ANIMATION;
				pSoldier->EVENT_InitNewSoldierAnim(START_COWER_CROUCHED, 0, FALSE);
				fCower = TRUE;
			}
			else if (pSoldier->AnimEndHeight() == ANIM_PRONE)
			{
				pSoldier->usPendingAnimation = NO_PENDING_ANIMATION;
				pSoldier->EVENT_InitNewSoldierAnim(START_COWER_PRONE, 0, FALSE);
				fCower = TRUE;
			}

			// stop any activity if suppressed
			if (fCower)
			{
				pSoldier->bActionPoints = min(pSoldier->bActionPoints, 0);
				pSoldier->usSoldierFlagMask2 |= SOLDIER_COWER_THIS_TURN;
				// indicate that this soldier is cowering intentionally
				pSoldier->usSoldierFlagMask2 |= SOLDIER_STARTED_COWERING;

				pSoldier->StopSpotting();
				pSoldier->StopFocusing();

				// switch off radio, so the soldier will have to spend AP again to start listening
				if (pSoldier->IsListening())
					pSoldier->SwitchOffRadio();

				DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
			}
		}
	}
}

void HandleTBStopCower(void)
{
	if (gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
		BOOLEAN fCower = FALSE;

		if (pSoldier->IsMercBodyType() &&
			!pSoldier->MercInWater() &&
			!pSoldier->bCollapsed &&
			!pSoldier->bBreathCollapsed &&
			pSoldier->IsCowering() &&
			pSoldier->bActionPoints > 0)
			//EnoughPoints(pSoldier, APBPConstants[MAX_AP_CARRIED], 0, TRUE))
		{
			// stop cowering if we have enough AP
			//DeductPoints(pSoldier, APBPConstants[MAX_AP_CARRIED], 0);
			StopCoweringAnimation(pSoldier);
			DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
			HandleSight(pSoldier, SIGHT_LOOK);
		}
	}
}

void HandleTBClimb(void)
{
	SOLDIERTYPE *pjSoldier;

	if (GetSoldier(&pjSoldier, gusSelectedSoldier))
	{
		BOOLEAN	fNearHeigherLevel;
		BOOLEAN	fNearLowerLevel;
		INT8	bDirection;

		// Make sure the merc is not collapsed!
		if (!IsValidStance(pjSoldier, ANIM_CROUCH))
		{
			if (pjSoldier->bCollapsed && pjSoldier->bBreath < OKBREATH)
				ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_UI_FEEDBACK, gzLateLocalizedString[4], pjSoldier->GetName());

			return;
		}

		// Climb on roofs
		GetMercClimbDirection(pjSoldier->ubID, &fNearLowerLevel, &fNearHeigherLevel);

		if (fNearLowerLevel)
		{
			if (EnoughPoints(pjSoldier, GetAPsToClimbRoof(pjSoldier, TRUE), GetBPsToClimbRoof(pjSoldier, TRUE), FALSE))
			{
				pjSoldier->BeginSoldierClimbDownRoof();
			}
		}

		if (fNearHeigherLevel)
		{
			if (EnoughPoints(pjSoldier, GetAPsToClimbRoof(pjSoldier, FALSE), GetBPsToClimbRoof(pjSoldier, FALSE), FALSE))
			{
				pjSoldier->BeginSoldierClimbUpRoof();
			}
		}

		// Climb on walls
		if (gGameExternalOptions.fCanClimbOnWalls == TRUE)
		{
			if (FindWallJumpDirection(pjSoldier, pjSoldier->sGridNo, pjSoldier->ubDirection, &bDirection))
			{
				if (EnoughPoints(pjSoldier, GetAPsToJumpWall(pjSoldier, FALSE), GetBPsToJumpWall(pjSoldier, FALSE), FALSE))
				{
					pjSoldier->BeginSoldierClimbWall();
				}
			}
		}
	}
}

void HandleTBJumpThroughWindow(void){
	// WANNE: Jump through window?
	if (gGameExternalOptions.fCanJumpThroughWindows == TRUE)
	{
		INT16		sAPCost;
		INT16		sBPCost;
		SOLDIERTYPE *pjSoldier;
		INT8	bDirection;

		if (GetSoldier(&pjSoldier, gusSelectedSoldier))
		{
			if (FindWindowJumpDirection(pjSoldier, pjSoldier->sGridNo, pjSoldier->ubDirection, &bDirection))
			{
				if ((UsingNewInventorySystem() == true) && pjSoldier->inv[BPACKPOCKPOS].exists() == true)
				{
					//sAPCost = GetAPsToJumpThroughWindows( pjSoldier, TRUE );
					//sBPCost = GetBPsToJumpThroughWindows( pjSoldier, TRUE );

					sAPCost = GetAPsToJumpFence(pjSoldier, TRUE);
					sBPCost = GetBPsToJumpFence(pjSoldier, TRUE);
				}
				else
				{
					sAPCost = GetAPsToJumpFence(pjSoldier, FALSE);
					sBPCost = GetBPsToJumpFence(pjSoldier, FALSE);
				}
				if (EnoughPoints(pjSoldier, sAPCost, sBPCost, FALSE))
				{
					pjSoldier->BeginSoldierClimbWindow();
				}
			}
		}
	}
}

void HandleTBToggleStealthAll( void )
{
	// Toggle squad's stealth mode.....
	// For each guy on squad...
	SOLDIERTYPE				*pTeamSoldier;
	INT8					bLoop;
	BOOLEAN					fStealthOn = FALSE;

	// Check if at least one guy is on stealth....
	for (bLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID, pTeamSoldier = MercPtrs[bLoop]; bLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; bLoop++, pTeamSoldier++)
	{
		if (OK_CONTROLLABLE_MERC(pTeamSoldier) && pTeamSoldier->bAssignment == CurrentSquad())
		{
			if (pTeamSoldier->bStealthMode)
				fStealthOn = TRUE;
		}
	}

	fStealthOn = !fStealthOn;

	for (bLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID, pTeamSoldier = MercPtrs[bLoop]; bLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; bLoop++, pTeamSoldier++)
	{
		if (OK_CONTROLLABLE_MERC(pTeamSoldier) && pTeamSoldier->bAssignment == CurrentSquad() && !AM_A_ROBOT(pTeamSoldier))
		{
			if (gpSMCurrentMerc != NULL && bLoop == gpSMCurrentMerc->ubID)
				gfUIStanceDifferent = TRUE;
			pTeamSoldier->bStealthMode = fStealthOn;

			// stop shadow hiding
			//pTeamSoldier->UpdateShadowHiding();
		}
	}

	fInterfacePanelDirty = DIRTYLEVEL2;

	// OK, display message
	if (fStealthOn)
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pMessageStrings[MSG_SQUAD_ON_STEALTHMODE]);
	else
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pMessageStrings[MSG_SQUAD_OFF_STEALTHMODE]);
}
void HandleTBToggleFireMode( void )
{
	// toggle fire mode
	if ( ( gpItemPointer == NULL ) &&
		( ( gsCurInterfacePanel != SM_PANEL ) || ( ButtonList[ iSMPanelButtons[ BURSTMODE_BUTTON ] ]->uiFlags & BUTTON_ENABLED ) ) )
		SetBurstMode();
}

void HandleTBSkillsMenu(void)
{
	if (gpItemPointer)
		return;

	// Flugente: trait skill selection menu.
	INT32 usMapPos;
	if (GetMouseMapPos(&usMapPos))
	{
		TraitsMenu(usMapPos);
	}
	else if (gusSelectedSoldier != NOBODY && MercPtrs[gusSelectedSoldier] && !TileIsOutOfBounds(MercPtrs[gusSelectedSoldier]->sGridNo))
	{
		LocateGridNo(MercPtrs[gusSelectedSoldier]->sGridNo);
		TraitsMenu(MercPtrs[gusSelectedSoldier]->sGridNo);
	}
}

void HandleTBSectorMenu(void)
{
	if(gpItemPointer)
		return;

	HandleTBSkillsMenu();

	gSkillSelection.Setup(SECTORSKILLS);
}

BOOLEAN HandleTBCheckOptionsMenu(void)
{
	if ((gpItemPointer == NULL) && !gfDisableTacticalPanelButtons &&
		((gsCurInterfacePanel != SM_PANEL) || (ButtonList[iSMPanelButtons[OPTIONS_BUTTON]]->uiFlags & BUTTON_ENABLED)) &&
		!fDisableMapInterfaceDueToBattle)
	{
		return TRUE;
	}
	return FALSE;
}

void HandleTBOptionsMenu(void)
{
	// nothing in hand and the Options Screen button for whichever panel we're in must be enabled
	if ((gpItemPointer == NULL) && !gfDisableTacticalPanelButtons &&
		((gsCurInterfacePanel != SM_PANEL) || (ButtonList[iSMPanelButtons[OPTIONS_BUTTON]]->uiFlags & BUTTON_ENABLED)))
	{
		if (!fDisableMapInterfaceDueToBattle)
		{
			// go to Options screen
			guiPreviousOptionScreen = GAME_SCREEN;
			LeaveTacticalScreen(OPTIONS_SCREEN);
		}
	}
}

void HandleTBSelectAllMercs( void )
{
	SOLDIERTYPE *		pSoldier;
	INT32						cnt;

	cnt = gTacticalStatus.Team[ gbPlayerNum ].bFirstID;
	for ( pSoldier = MercPtrs[ cnt ]; cnt <= gTacticalStatus.Team[ gbPlayerNum ].bLastID; cnt++, pSoldier++ )
				{

		// Check if this guy is OK to control....
		if ( OK_CONTROLLABLE_MERC( pSoldier ) && !( pSoldier->flags.uiStatusFlags & ( SOLDIER_VEHICLE | SOLDIER_PASSENGER | SOLDIER_DRIVER ) ) )
		{
			pSoldier->flags.uiStatusFlags |= SOLDIER_MULTI_SELECTED;
				}
			}
	EndMultiSoldierSelection( TRUE );
}
void HandleTBCycleThroughKnownEnemies( void )
{
	if ( gTacticalStatus.uiFlags & TURNBASED && (gTacticalStatus.uiFlags & INCOMBAT) )
	{
	//	if ( (InputEvent.usEvent == KEY_DOWN ) && InputEvent.usParam == ENTER	)
			CycleThroughKnownEnemies( );
		}
}
void HandleTBCycleThroughKnownEnemiesBackward( void )
{
	if ( gTacticalStatus.uiFlags & TURNBASED && (gTacticalStatus.uiFlags & INCOMBAT) )
	{
	//	if ( (InputEvent.usEvent == KEY_DOWN ) && InputEvent.usParam == ENTER	)
			CycleThroughKnownEnemies( TRUE );
	}
}
void HandleTBCycleThroughVisibleEnemies( void )
{
	SOLDIERTYPE *pSoldier;
		
	if ( gusSelectedSoldier != NOBODY )
	{
		pSoldier = MercPtrs[ gusSelectedSoldier ];

		if ( pSoldier->aiData.bOppCnt > 0 )
		{
			// Cycle....
			CycleVisibleEnemies( pSoldier );
	}
		else
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_UI_FEEDBACK, TacticalStr[ NO_ENEMIES_IN_SIGHT_STR ] );
		}
	}
}
void HandleTBCycleThroughVisibleEnemiesBackward( void )
{
	SOLDIERTYPE *pSoldier;
	
	if ( gusSelectedSoldier != NOBODY )
	{
		pSoldier = MercPtrs[ gusSelectedSoldier ];

		if ( pSoldier->aiData.bOppCnt > 0 )
		{
			// Cycle....
			CycleVisibleEnemiesBackward( pSoldier );
		}
		else
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_UI_FEEDBACK, TacticalStr[ NO_ENEMIES_IN_SIGHT_STR ] );
		}
	}
}
void HandleTBLocateSoldier( void )
{
	if ( gusSelectedSoldier != NOBODY )
	{
		LocateSoldier( gusSelectedSoldier, 10 );
	}
}
void HandleTBChangeLevel( void )
{
	if ( gpItemPointer == NULL ) 
		UIHandleChangeLevel( NULL );
}
void HandleTBSwapHands( void )
{
	// swap primary & secondary hand
	if ( gusSelectedSoldier != NOBODY && !AM_A_ROBOT( MercPtrs[ gusSelectedSoldier ] ))
	{
		SOLDIERTYPE *pSoldier = MercPtrs[ gusSelectedSoldier ];
		UINT16 usOldHandItem = pSoldier->inv[HANDPOS].usItem;
		SwapHandItems( pSoldier );
		pSoldier->ReLoadSoldierAnimationDueToHandItemChange( usOldHandItem, pSoldier->inv[HANDPOS].usItem );

		fCharacterInfoPanelDirty = TRUE;
		fInterfacePanelDirty = DIRTYLEVEL2;
	}
}
void HandleTBSwapGunsling( void )
{
	SOLDIERTYPE *pSoldier;

	if ( gusSelectedSoldier != NOBODY && UsingNewInventorySystem() == true)
	{
		pSoldier = MercPtrs[ gusSelectedSoldier ];
		pSoldier->SwitchWeapons( );
	}
}
void HandleTBSwapKnife( void )
{
	if ( gusSelectedSoldier != NOBODY && UsingNewInventorySystem() == true)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[ gusSelectedSoldier ];
		pSoldier->SwitchWeapons( TRUE );
	}
}
void HandleTBSwapSidearm( void )
{
	if ( gusSelectedSoldier != NOBODY && UsingNewInventorySystem() == true)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[ gusSelectedSoldier ];
		pSoldier->SwitchWeapons( FALSE, TRUE );
	}
}
void HandleTBSwapGoggles( void )
{
	SOLDIERTYPE	*pTeamSoldier;
	INT8		bLoop;

	for (bLoop=gTacticalStatus.Team[gbPlayerNum].bFirstID, pTeamSoldier=MercPtrs[bLoop]; bLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; bLoop++, pTeamSoldier++)
	{
		// HEADROCK HAM 3.5: When this INI setting is enabled, ALL mercs in the current sector will do a goggle swap.
		if (gGameExternalOptions.fGoggleSwapAffectsAllMercsInSector)
		{
			if ( OK_CONTROLLABLE_MERC( pTeamSoldier ) && pTeamSoldier->sSectorX == gWorldSectorX && pTeamSoldier->sSectorY == gWorldSectorY && pTeamSoldier->bSectorZ == gbWorldSectorZ && !AM_A_ROBOT( pTeamSoldier ) )
			{
				SwapGoggles(pTeamSoldier);
			}
		}
		else
		{
			if ( OK_CONTROLLABLE_MERC( pTeamSoldier ) && pTeamSoldier->bAssignment == CurrentSquad( ) && !AM_A_ROBOT( pTeamSoldier ) )
			{
				SwapGoggles(pTeamSoldier);
			}
		}
	}
}
void HandleTBToggleFormation( void )
{
	// Flugente: toggle formation
	if ( gGameSettings.fOptions[TOPTION_MERCENARY_FORMATIONS] )
	{
		gGameSettings.fOptions[TOPTION_MERCENARY_FORMATIONS] = FALSE;
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pMessageStrings[ MSG_FORMATIONS_OFF ] );
	}
	else
	{
		gGameSettings.fOptions[TOPTION_MERCENARY_FORMATIONS] = TRUE;
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pMessageStrings[ MSG_FORMATIONS_ON ] );
	}
}
void HandleTBEnterTurnbased( void )
{
	if (!is_networked)
	{
		// ctrl-x: enter turn based while sneaking - check if RT sneak is on, iw we're not already in combat and if we actually see any enemies
		if (gGameSettings.fOptions[TOPTION_ALLOW_REAL_TIME_SNEAK]) // changed by SANDRO
		{
			BOOLEAN fSneakingInRealTime = true;

			if( gTacticalStatus.uiFlags & INCOMBAT )
			{	// Don't allow this in combat
				if (!gGameExternalOptions.fQuietRealTimeSneak)
					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_RTM_IN_COMBAT_ALREADY]);
				fSneakingInRealTime = false;
			}

			if( WeSeeNoOne() )
			{	
				// Don't allow this if no enemies are seen - we have the forced turn mode for that
				if (!gGameExternalOptions.fQuietRealTimeSneak)
					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_RTM_NO_ENEMIES]);
				fSneakingInRealTime = false;
			}
							
			if (fSneakingInRealTime)
			{
				EnterCombatMode(gbPlayerNum);
			}
		}
	}
}
void HandleTBToggleSneak( void )
{
	if (!is_networked)
	{
		// SANDRO - changed the real time sneak switch to be in the preferences
		if (gGameSettings.fOptions[TOPTION_ALLOW_REAL_TIME_SNEAK])
		{
			gGameSettings.fOptions[TOPTION_ALLOW_REAL_TIME_SNEAK] = false;
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_RTM_SNEAKING_OFF]);
							
			if (!WeSeeNoOne())	// if we're sneaking up on someone, enter turn-based
			{
				EnterCombatMode(gbPlayerNum);
			}
		}
		else
		{
			gGameSettings.fOptions[TOPTION_ALLOW_REAL_TIME_SNEAK] = true;
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_RTM_SNEAKING_ON]);
		}
	}
}
void HandleTBToggleStealth( void )
{
	// nothing in hand and either not in SM panel, or the matching button is enabled if we are in SM panel
	if ( ( gpItemPointer == NULL ) )
	{
		HandleStealthChangeFromUIKeys( );
	}
}
void HandleTBReload( void )
{
	AutoReload( MercPtrs[ gusSelectedSoldier ] );
}
void HandleTBReloadAll( void )
{
	if (!(gTacticalStatus.fEnemyInSector))
	{
		SOLDIERTYPE	*pTeamSoldier;
		UINT8		bLoop;
		UINT16		bullets;
		OBJECTTYPE *pGun, *pAmmo, *pAmmoMags;

		// Search for soldier
		for (bLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID, pTeamSoldier = MercPtrs[bLoop]; bLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; bLoop++, pTeamSoldier++)
		{
			if (OK_CONTROLLABLE_MERC(pTeamSoldier) && pTeamSoldier->bAssignment == CurrentSquad() && !AM_A_ROBOT(pTeamSoldier))
			{
				// Search for gun in soldier inventory
				UINT32 invsize = pTeamSoldier->inv.size();
				for (UINT32 bLoop2 = 0; bLoop2 < invsize; ++bLoop2)
				{
					if ((Item[pTeamSoldier->inv[bLoop2].usItem].usItemClass & (IC_GUN | IC_LAUNCHER)))
					{
						pGun = &(pTeamSoldier->inv[bLoop2]);
						//if magazine is not full
						if ((*pGun)[0]->data.gun.ubGunShotsLeft < GetMagSize(pGun))
						{
							// Search for ammo in sector
							for (UINT32 uiLoop = 0; uiLoop < guiNumWorldItems; ++uiLoop)
							{
								if ((gWorldItems[uiLoop].bVisible == TRUE) && (gWorldItems[uiLoop].fExists) && (gWorldItems[uiLoop].usFlags & WORLD_ITEM_REACHABLE) && !(gWorldItems[uiLoop].usFlags & WORLD_ITEM_ARMED_BOMB))//item exists, is reachable, is visible and is not trapped
								{
									if ((Item[gWorldItems[uiLoop].object.usItem].usItemClass & IC_AMMO)) // the item is ammo
									{
										pAmmo = &(gWorldItems[uiLoop].object);

										if (CompatibleAmmoForGun(pAmmo, pGun)) // can use the ammo with this gun
										{
											// same ammo type in gun and magazine
											if (Magazine[Item[(*pGun)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubAmmoType == Magazine[Item[pAmmo->usItem].ubClassIndex].ubAmmoType)
											{
												ReloadGun(pTeamSoldier, pGun, pAmmo);

												// sevenfm: update interface after reloading
												fCharacterInfoPanelDirty = TRUE;
												fInterfacePanelDirty = DIRTYLEVEL2;
											}

											if ((*pAmmo)[0]->data.ubShotsLeft == 0)
											{
												RemoveItemFromPool(gWorldItems[uiLoop].sGridNo, uiLoop, gWorldItems[uiLoop].ubLevel);
											}
										}
									}
								}
							}
						}
						//CHRISL: if not enough ammo in sector, reload using ammo carried in inventory
						if ((*pGun)[0]->data.gun.ubGunShotsLeft < GetMagSize(pGun))
						{
							AutoReload(pTeamSoldier);
						}
					}
				}
			}
		}

		//MM: loop thru the soldiers again (lazy copy/paste :p).  could do it all at once, but then there may not be enough ammo from the world items to fill everyone's guns first
		for (bLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID, pTeamSoldier = MercPtrs[bLoop]; bLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; bLoop++, pTeamSoldier++)
		{
			if (OK_CONTROLLABLE_MERC(pTeamSoldier) && pTeamSoldier->bAssignment == CurrentSquad() && !AM_A_ROBOT(pTeamSoldier))
			{
				// Search for ammo in soldier inventory
				UINT32 invsize = pTeamSoldier->inv.size();
				for (UINT32 bLoop2 = 0; bLoop2 < invsize; ++bLoop2)
				{
					if (Item[pTeamSoldier->inv[bLoop2].usItem].usItemClass & IC_AMMO)
					{
						pAmmoMags = &(pTeamSoldier->inv[bLoop2]);

						for (UINT16 stackMag = 0; stackMag < (*pAmmoMags).ubNumberOfObjects; stackMag++)
						{
							if ((*pAmmoMags)[stackMag]->data.ubShotsLeft < Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubMagSize)
							{
								// Search for ammo in sector
								for (UINT32 uiLoop = 0; uiLoop < guiNumWorldItems; ++uiLoop)
								{
									if ((gWorldItems[uiLoop].bVisible == TRUE) && (gWorldItems[uiLoop].fExists) && (gWorldItems[uiLoop].usFlags & WORLD_ITEM_REACHABLE) && !(gWorldItems[uiLoop].usFlags & WORLD_ITEM_ARMED_BOMB))//item exists, is reachable, is visible and is not trapped
									{
										if ((Item[gWorldItems[uiLoop].object.usItem].usItemClass & IC_AMMO)) // the item is ammo
										{
											pAmmo = &(gWorldItems[uiLoop].object);

											if (Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubCalibre == Magazine[Item[pAmmo->usItem].ubClassIndex].ubCalibre) // same calibre
											{
												// same ammo type
												if (Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubAmmoType == Magazine[Item[pAmmo->usItem].ubClassIndex].ubAmmoType)
												{
													bullets = Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubMagSize - (*pAmmoMags)[stackMag]->data.ubShotsLeft;

													if ((*pAmmo)[0]->data.ubShotsLeft < bullets)
														bullets = (*pAmmo)[0]->data.ubShotsLeft;

													(*pAmmoMags)[stackMag]->data.ubShotsLeft += bullets;
													(*pAmmo)[0]->data.ubShotsLeft -= bullets;

													fCharacterInfoPanelDirty = TRUE;
													fInterfacePanelDirty = DIRTYLEVEL2;
												}

												if ((*pAmmo)[0]->data.ubShotsLeft == 0)
												{
													RemoveItemFromPool(gWorldItems[uiLoop].sGridNo, uiLoop, gWorldItems[uiLoop].ubLevel);
												}
											}
										}
									}
								}

								//MM: if magazines still are partly empty, look through inventory for boxes and crates
								if ((*pAmmoMags)[stackMag]->data.ubShotsLeft < Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubMagSize)
								{
									UINT32 invsize = pTeamSoldier->inv.size();
									for (UINT32 uiLoop = 0; uiLoop < invsize; ++uiLoop)
									{
										if ((Item[pTeamSoldier->inv[uiLoop].usItem].usItemClass & IC_AMMO) && Magazine[Item[pTeamSoldier->inv[uiLoop].usItem].ubClassIndex].ubMagType >= AMMO_BOX)
										{
											pAmmo = &(pTeamSoldier->inv[uiLoop]);

											if (Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubCalibre == Magazine[Item[pAmmo->usItem].ubClassIndex].ubCalibre) // same calibre
											{
												// same ammo type
												if (Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubAmmoType == Magazine[Item[pAmmo->usItem].ubClassIndex].ubAmmoType)
												{
													bullets = Magazine[Item[pAmmoMags->usItem].ubClassIndex].ubMagSize - (*pAmmoMags)[stackMag]->data.ubShotsLeft;

													if ((*pAmmo)[0]->data.ubShotsLeft < bullets)
														bullets = (*pAmmo)[0]->data.ubShotsLeft;

													(*pAmmoMags)[stackMag]->data.ubShotsLeft += bullets;
													(*pAmmo)[0]->data.ubShotsLeft -= bullets;

													fCharacterInfoPanelDirty = TRUE;
													fInterfacePanelDirty = DIRTYLEVEL2;
												}

												if ((*pAmmo)[0]->data.ubShotsLeft == 0)
													DeleteObj(pAmmo);
											}
										}
									}
								}
							}
						}
						if (IsWeaponAttached(pGun, IC_GUN))
						{
							OBJECTTYPE *pGun2 = FindAttachedWeapon(pGun, IC_GUN);
							if ((*pGun2)[0]->data.gun.ubGunShotsLeft < GetMagSize(pGun2))
							{
								// Search for ammo in sector
								for (UINT32 uiLoop = 0; uiLoop < guiNumWorldItems; ++uiLoop)
								{
									if ((gWorldItems[uiLoop].bVisible == TRUE) && (gWorldItems[uiLoop].fExists) && (gWorldItems[uiLoop].usFlags & WORLD_ITEM_REACHABLE) && !(gWorldItems[uiLoop].usFlags & WORLD_ITEM_ARMED_BOMB))//item exists, is reachable, is visible and is not trapped
									{
										if ((Item[gWorldItems[uiLoop].object.usItem].usItemClass & IC_AMMO)) // the item is ammo
										{
											pAmmo = &(gWorldItems[uiLoop].object);

											if (CompatibleAmmoForGun(pAmmo, pGun2)) // can use the ammo with this gun
											{
												// same ammo type in gun and magazine
												if (Magazine[Item[(*pGun2)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubAmmoType == Magazine[Item[pAmmo->usItem].ubClassIndex].ubAmmoType)
												{
													ReloadGun(pTeamSoldier, pGun2, pAmmo);

													// sevenfm: update interface after reloading
													fCharacterInfoPanelDirty = TRUE;
													fInterfacePanelDirty = DIRTYLEVEL2;
												}

												if ((*pAmmo)[0]->data.ubShotsLeft == 0)
												{
													RemoveItemFromPool(gWorldItems[uiLoop].sGridNo, uiLoop, gWorldItems[uiLoop].ubLevel);
												}
											}
										}
									}
								}
							}
							//CHRISL: if not enough ammo in sector, reload using ammo carried in inventory
							if ((*pGun2)[0]->data.gun.ubGunShotsLeft < GetMagSize(pGun2))
							{
								AutoReload(pTeamSoldier);
							}
						}
					}
				}
			}
		}
	}
	else
	{
		SOLDIERTYPE	*pTeamSoldier;
		UINT8		bLoop;
		OBJECTTYPE *pGun, *pAmmo;

		for (bLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID, pTeamSoldier = MercPtrs[bLoop]; bLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; ++bLoop, pTeamSoldier++)
		{
			if (OK_CONTROLLABLE_MERC(pTeamSoldier) && pTeamSoldier->bAssignment == CurrentSquad() && !AM_A_ROBOT(pTeamSoldier))
			{
				if ((Item[pTeamSoldier->inv[HANDPOS].usItem].usItemClass & IC_GUN) || (Item[pTeamSoldier->inv[HANDPOS].usItem].usItemClass == IC_LAUNCHER))
				{
					if ((gTacticalStatus.uiFlags & INCOMBAT))
					{
						// Flugente: check for underbarrel weapons and use that object if necessary
						pGun = pTeamSoldier->GetUsedWeapon(&(pTeamSoldier->inv[HANDPOS]));

						//magazine is not full
						if ((*pGun)[0]->data.gun.ubGunShotsLeft < GetMagSize(pGun))
						{
							AutoReload(pTeamSoldier);
						}
					}
					else
					{
						// Search for gun in soldier inventory
						UINT32 invsize = pTeamSoldier->inv.size();
						for (UINT32 bLoop2 = 0; bLoop2 < invsize; ++bLoop2)
						{
							if ((Item[pTeamSoldier->inv[bLoop2].usItem].usItemClass & IC_GUN) || (Item[pTeamSoldier->inv[bLoop2].usItem].usItemClass == IC_LAUNCHER))
							{
								pGun = &(pTeamSoldier->inv[bLoop2]);
								//if magazine is not full
								if ((*pGun)[0]->data.gun.ubGunShotsLeft < GetMagSize(pGun))
								{
									// Search for ammo in soldier inventory
									for (UINT32 uiLoop = 0; uiLoop < invsize; ++uiLoop)
									{
										if ((Item[pTeamSoldier->inv[uiLoop].usItem].usItemClass & IC_AMMO)) // the item is ammo
										{
											pAmmo = &(pTeamSoldier->inv[uiLoop]);

											if (CompatibleAmmoForGun(pAmmo, pGun)) // can use the ammo with this gun
											{
												// same ammo type in gun and magazine
												if (Magazine[Item[(*pGun)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubAmmoType == Magazine[Item[pAmmo->usItem].ubClassIndex].ubAmmoType)
												{
													ReloadGun(pTeamSoldier, pGun, pAmmo);

													fCharacterInfoPanelDirty = TRUE;
													fInterfacePanelDirty = DIRTYLEVEL2;
												}
											}
										}
									}
								}
							}
						}
					}
				}
			}
		}
	}
}
void HandleTBShowCover( void )
{
	ToggleEnemyView();
}
void HandleTBShowMines( void )
{
	ToggleHostileTrapsView();
}
void HandleTBShowLOS( void )
{
	ToggleMercView();
}

void HandleTBToggleTrapNetworkView( void )
{
	ToggleTrapNetworkView();
}


void HandleTBGotoHigherStance( void )
{
	if ( (gusSelectedSoldier != NOBODY) && ( gpItemPointer == NULL ) )
		GotoHeigherStance(MercPtrs[ gusSelectedSoldier ]);
}
void HandleTBGotoLowerStance( void )
{
	if ( (gusSelectedSoldier != NOBODY) && ( gpItemPointer == NULL ) )
		GotoLowerStance( MercPtrs[ gusSelectedSoldier ] );
}
void HandleTBLocateNextMerc( void )
{
	UINT8	bID;
	if ( gusSelectedSoldier != NOBODY )
	{ 
		//Select next merc
		bID = FindNextMercInTeamPanel( MercPtrs[ gusSelectedSoldier ], FALSE, FALSE );
		HandleLocateSelectMerc( bID, LOCATEANDSELECT_MERC );

		// sevenfm: erase path when changing merc
		ErasePath(TRUE);
		gfPlotNewMovement = TRUE;

		// Center to guy....
		LocateSoldier( gusSelectedSoldier, SETLOCATOR );
	}
}
void HandleTBLocatePrevMerc( void )
{
	UINT8	bID;
	if ( gusSelectedSoldier != NOBODY )
	{ 
		bID = FindPrevActiveAndAliveMerc( MercPtrs[ gusSelectedSoldier ], TRUE, TRUE );
		HandleLocateSelectMerc( bID, LOCATEANDSELECT_MERC );

		// sevenfm: erase path when changing merc
		ErasePath(TRUE);
		gfPlotNewMovement = TRUE;

		// Center to guy....
		LocateSoldier( gusSelectedSoldier, SETLOCATOR );
	}
}

void HandleTBLevelDown(void)
{
	if (gsInterfaceLevel > 0 &&
		gpItemPointer == NULL &&
		(gsCurInterfacePanel != SM_PANEL || ButtonList[iSMPanelButtons[UPDOWN_BUTTON]]->uiFlags & BUTTON_ENABLED))
	{
		UIHandleChangeLevel(NULL);

		if (gsCurInterfacePanel == SM_PANEL)
		{
			// Remember soldier's new value
			gpSMCurrentMerc->bUIInterfaceLevel = (INT8)gsInterfaceLevel;
		}
	}
}

void HandleTBLevelUp(void)
{
	if (gsInterfaceLevel == 0 &&
		gpItemPointer == NULL &&
		(gsCurInterfacePanel != SM_PANEL || ButtonList[iSMPanelButtons[UPDOWN_BUTTON]]->uiFlags & BUTTON_ENABLED))
	{
		UIHandleChangeLevel(NULL);

		if (gsCurInterfacePanel == SM_PANEL)
		{
			// Remember soldier's new value
			gpSMCurrentMerc->bUIInterfaceLevel = (INT8)gsInterfaceLevel;
		}
	}
}

void HandleTBDropBackpack(void)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier))
	{
		if (pSoldier->inv[BPACKPOCKPOS].exists() == true && !pSoldier->flags.DropPackFlag)
		{
			ChangeDropPackStatus(pSoldier, TRUE);
		}
	}
}

void HandleTBPickupBackpack(void)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier))
	{
		if (pSoldier->inv[BPACKPOCKPOS].exists() == false && pSoldier->flags.DropPackFlag)
		{
			ChangeDropPackStatus(pSoldier, FALSE);
		}
	}
}

BOOLEAN HandleTBCheckSkillsMenu(void)
{
	if (gpItemPointer == 0 && 
		gusSelectedSoldier != NOBODY && 
		MercPtrs[gusSelectedSoldier] && 
		!TileIsOutOfBounds(MercPtrs[gusSelectedSoldier]->sGridNo))
		return TRUE;

	return FALSE;
}

BOOLEAN HandleTBCheckDropBackpacks(BOOLEAN fAll)
{
	if (UsingNewInventorySystem() && gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
		SOLDIERTYPE	*pTeamSoldier;
		UINT8		ubLoop;

		INT16	sAPCost = APBPConstants[AP_BACK_PACK];
		INT32	iBPCost = APBPConstants[BP_BACK_PACK];

		for (ubLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID; ubLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; ubLoop++)
		{
			pTeamSoldier = MercPtrs[ubLoop];

			if (OK_CONTROLLABLE_MERC(pTeamSoldier) &&
				OK_INTERRUPT_MERC(pTeamSoldier) &&
				!AM_A_ROBOT(pTeamSoldier) &&
				EnoughPoints(pTeamSoldier, sAPCost, iBPCost, FALSE) &&
				(pTeamSoldier->bAssignment == pSoldier->bAssignment || fAll && pTeamSoldier->bAssignment < ON_DUTY) &&
				pTeamSoldier->inv[BPACKPOCKPOS].exists() &&
				!pTeamSoldier->flags.DropPackFlag)
			{
				return TRUE;
			}
		}
	}
	return FALSE;
}

void HandleTBDropBackpacks(BOOLEAN fAll)
{
	if( UsingNewInventorySystem() && gusSelectedSoldier != NOBODY )
	{
		SOLDIERTYPE *pSoldier = MercPtrs[ gusSelectedSoldier ];
		SOLDIERTYPE	*pTeamSoldier;
		UINT8		ubLoop;

		INT16	sAPCost = APBPConstants[AP_BACK_PACK];
		INT32	iBPCost = APBPConstants[BP_BACK_PACK];

		for( ubLoop = gTacticalStatus.Team[ gbPlayerNum ].bFirstID; ubLoop <= gTacticalStatus.Team[ gbPlayerNum ].bLastID; ubLoop++ )
		{
			pTeamSoldier=MercPtrs[ ubLoop ];

			if( OK_CONTROLLABLE_MERC( pTeamSoldier ) &&
				OK_INTERRUPT_MERC( pTeamSoldier ) &&
				!AM_A_ROBOT( pTeamSoldier ) &&
				EnoughPoints(pTeamSoldier, sAPCost, iBPCost, FALSE) &&
				(pTeamSoldier->bAssignment == pSoldier->bAssignment || fAll && pTeamSoldier->bAssignment < ON_DUTY) &&
				pTeamSoldier->inv[BPACKPOCKPOS].exists() &&
				!pTeamSoldier->flags.DropPackFlag )
			{				
				if( ChangeDropPackStatus(pTeamSoldier, TRUE) )
				{
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_DROP_BACKPACK], pTeamSoldier->GetName());
				}
			}
		}

		fCharacterInfoPanelDirty = TRUE;
		fInterfacePanelDirty = DIRTYLEVEL2;
		//ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, NewInvMessage[NIV_ALL_DROP] );
	}
}
BOOLEAN HandleTBCheckPickUpBackpacks(BOOLEAN fAll)
{
	if (UsingNewInventorySystem() && (fAll || gusSelectedSoldier != NOBODY))
	{
		SOLDIERTYPE *pSoldier = NULL;
		SOLDIERTYPE	*pTeamSoldier;
		UINT8		ubLoop;

		if (gusSelectedSoldier != NOBODY)
		{
			pSoldier = MercPtrs[gusSelectedSoldier];
		}

		INT16	sAPCost = APBPConstants[AP_BACK_PACK];
		INT32	iBPCost = APBPConstants[BP_BACK_PACK];

		for (ubLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID; ubLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; ubLoop++)
		{
			pTeamSoldier = MercPtrs[ubLoop];

			if (pTeamSoldier &&
				OK_CONTROLLABLE_MERC(pTeamSoldier) &&
				OK_INTERRUPT_MERC(pTeamSoldier) &&
				!AM_A_ROBOT(pTeamSoldier) &&
				!pTeamSoldier->IsBoxer() &&
				EnoughPoints(pTeamSoldier, sAPCost, iBPCost, FALSE) &&
				(fAll || pTeamSoldier->bAssignment == pSoldier->bAssignment) &&
				!pTeamSoldier->inv[BPACKPOCKPOS].exists() &&
				pTeamSoldier->flags.DropPackFlag)
			{
				return TRUE;
			}
		}
	}
	return FALSE;
}

void HandleTBPickUpBackpacks( BOOLEAN fAll )
{
	if( UsingNewInventorySystem() && (fAll || gusSelectedSoldier != NOBODY) )
	{
		SOLDIERTYPE *pSoldier = NULL;
		SOLDIERTYPE	*pTeamSoldier;
		UINT8		ubLoop;

		if( gusSelectedSoldier != NOBODY )
		{
			pSoldier = MercPtrs[ gusSelectedSoldier ];
		}

		INT16	sAPCost = APBPConstants[AP_BACK_PACK];
		INT32	iBPCost = APBPConstants[BP_BACK_PACK];

		for( ubLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID; ubLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; ubLoop++ )
		{
			pTeamSoldier=MercPtrs[ubLoop];

			if (pTeamSoldier &&
				OK_CONTROLLABLE_MERC( pTeamSoldier ) &&
				OK_INTERRUPT_MERC( pTeamSoldier ) &&
				!AM_A_ROBOT( pTeamSoldier ) &&
				!pTeamSoldier->IsBoxer() &&
				EnoughPoints(pTeamSoldier, sAPCost, iBPCost, FALSE) &&
				(fAll || pTeamSoldier->bAssignment == pSoldier->bAssignment) &&
				!pTeamSoldier->inv[BPACKPOCKPOS].exists() &&
				pTeamSoldier->flags.DropPackFlag )
			{				
				if( ChangeDropPackStatus(pTeamSoldier, FALSE) )
				{
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_PICKUP_BACKPACK], pTeamSoldier->GetName());
				}
			}
		}

		fCharacterInfoPanelDirty = TRUE;
		fInterfacePanelDirty = DIRTYLEVEL2;
		//ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, NewInvMessage[NIV_ALL_PICKUP] );
	}
}
void HandleTBSoldierRun(void)
{
	SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
	if (pSoldier->flags.uiStatusFlags & (SOLDIER_DRIVER))
	{
		pSoldier = GetSoldierStructureForVehicle(pSoldier->iVehicleId);
	}
	if (!pSoldier->MercInWater() && !(pSoldier->flags.uiStatusFlags & SOLDIER_ROBOT))
	{
		//change selected merc to run
		if (pSoldier->usMovementMode != WALKING
			&& pSoldier->usMovementMode != RUNNING
			&& pSoldier->usMovementMode != WALKING_WEAPON_RDY
			&& pSoldier->usMovementMode != WALKING_DUAL_RDY
			&& pSoldier->usMovementMode != WALKING_ALTERNATIVE_RDY)
		{
			UIHandleSoldierStanceChange((UINT8)pSoldier->ubID, ANIM_STAND);
			pSoldier->flags.fUIMovementFast = 1;
		}
		else
		{
			pSoldier->flags.fUIMovementFast = 1;
			pSoldier->usMovementMode = RUNNING;
			gfPlotNewMovement = TRUE;
		}
	}
}

void HandleTacticalAmmoCrates( UINT8 magType )
{
	if(gTacticalStatus.fEnemyInSector)
		return;

	INT32		crateItem;
	INT32		worldItem;
	//UINT8		magType;
	bool		mergeSuccessful, ammoPresent;
	int loopCount = 0;
	OBJECTTYPE	newCrate;
	ammoPresent = true;

	while (ammoPresent && loopCount <= 10)
	{
		//look through all sector items for ammo.
		for(unsigned int wItem = 0; wItem < guiNumWorldItems; wItem++)
		{
			crateItem = 0;
			mergeSuccessful = false;
			if(Item[gWorldItems[wItem].object.usItem].usItemClass == IC_AMMO && gWorldItems[wItem].bVisible == TRUE && gWorldItems[wItem].fExists && (gWorldItems[wItem].usFlags & WORLD_ITEM_REACHABLE) && !(gWorldItems[wItem].usFlags & WORLD_ITEM_ARMED_BOMB))
			{
				worldItem = gWorldItems[wItem].object.usItem;
				//we don't want to do anything if the world item is already an ammo crate/box
				if(Magazine[Item[worldItem].ubClassIndex].ubMagType == magType)
					continue;

				//we have a valid, ammo item.  Look through Items.xml and see if we have an ammo crate for
				//	this ammo type
				for (UINT32 iLoop = 0; iLoop < gMAXITEMS_READ; iLoop++)
				{
					if (Item[iLoop].usItemClass == 0)
						break; //no more valid items after this point

					//if ammo crate && calibers match && Ammo Types match
					if(Item[iLoop].usItemClass == IC_AMMO && Magazine[Item[iLoop].ubClassIndex].ubMagType == magType && Magazine[Item[iLoop].ubClassIndex].ubCalibre == Magazine[Item[worldItem].ubClassIndex].ubCalibre && Magazine[Item[iLoop].ubClassIndex].ubAmmoType == Magazine[Item[worldItem].ubClassIndex].ubAmmoType)
					{
						crateItem = iLoop;
						break;
					}
				}

				//if we found a crateItem in the list, we first want to see if we already have an item created
				if(crateItem != 0)
				{
					//look through world items first
					for(unsigned int loop=0; loop < guiNumWorldItems; loop++)
					{
						if(gWorldItems[loop].object.usItem == crateItem)
						{
							DistributeStatus(&gWorldItems[wItem].object, &gWorldItems[loop].object, Magazine[Item[crateItem].ubClassIndex].ubMagSize);
							if(gWorldItems[wItem].object.ubNumberOfObjects < 1)
							{
								mergeSuccessful = true;
								RemoveItemFromPool(gWorldItems[wItem].sGridNo,(wItem),gWorldItems[wItem].ubLevel);
								RemoveItemFromWorld(wItem);
								break;
							}
						}

					}
					//no crates in sector inventory.  search merc inventories
					if(!mergeSuccessful)
					{
						for(int loop=0; loop<(int)OUR_TEAM_SIZE_NO_VEHICLE; ++loop)
						{
							if(MercPtrs[loop]->bActive && MercPtrs[loop]->bInSector)
							{
								UINT32 invsize = MercPtrs[loop]->inv.size();
								for(UINT32 pocket=0; pocket < invsize; ++pocket)
								{
									if(MercPtrs[loop]->inv[pocket].usItem == crateItem)
									{
										DistributeStatus(&gWorldItems[wItem].object, &MercPtrs[loop]->inv[pocket], Magazine[Item[crateItem].ubClassIndex].ubMagSize);
										if(gWorldItems[wItem].object.ubNumberOfObjects < 1)
										{
											mergeSuccessful = true;
											RemoveItemFromPool(gWorldItems[wItem].sGridNo,(wItem),gWorldItems[wItem].ubLevel);
											RemoveItemFromWorld(wItem);
											break;
										}
									}
								}
								if(mergeSuccessful == true)
									break;
							}
						}
					}
					//no crates in merc inventory.  create a new sector item
					if(!mergeSuccessful)
					{
						CreateAmmo(crateItem, &newCrate, 0);
						DistributeStatus(&gWorldItems[wItem].object, &newCrate, Magazine[Item[crateItem].ubClassIndex].ubMagSize);
						AddItemToPool(gWorldItems[wItem].sGridNo, &newCrate, 1, gWorldItems[wItem].ubLevel, gWorldItems[wItem].usFlags, gWorldItems[wItem].bRenderZHeightAboveLevel);
						if(gWorldItems[wItem].object.ubNumberOfObjects < 1)
						{
							mergeSuccessful = true;
							RemoveItemFromPool(gWorldItems[wItem].sGridNo,(wItem),gWorldItems[wItem].ubLevel);
							RemoveItemFromWorld(wItem);
						}
					}
				}
			}
		}

		// if we added to / created a box/crate, then we're fine to reset this
		if ( mergeSuccessful )
			loopCount = 0;

		//MM: loop through ammo multiple times, as boxes and crates may take a few passes to fill
		ammoPresent = false;
		for(unsigned int wItem = 0; wItem < guiNumWorldItems; wItem++)
		{
			if(Item[gWorldItems[wItem].object.usItem].usItemClass == IC_AMMO && gWorldItems[wItem].bVisible == TRUE && gWorldItems[wItem].fExists && (gWorldItems[wItem].usFlags & WORLD_ITEM_REACHABLE) && !(gWorldItems[wItem].usFlags & WORLD_ITEM_ARMED_BOMB))
			{
				worldItem = gWorldItems[wItem].object.usItem;
				if(Magazine[Item[worldItem].ubClassIndex].ubMagType == magType)
					continue;

				loopCount++;
				ammoPresent = true;
				break;
			}
		}

		StackAndSort(TRUE);
	}
	ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pImpButtonText[11] );
}

void HandleTacticalInventoryMenu( void )
{
	/*for( INT32 cnt = 0; cnt < TACTICAL_INVENTORY_DIALOG_NUM; cnt++)
	{
		wcscpy( gzUserDefinedButton[cnt], szTacticalInventoryDialogString[cnt+1] );		
		gzUserDefinedButtonColor[cnt] = 0;
	}

	gzUserDefinedButtonColor[0] = FONT_MCOLOR_LTGRAY;
	gzUserDefinedButtonColor[1] = FONT_MCOLOR_LTGRAY;
	gzUserDefinedButtonColor[2] = FONT_MCOLOR_LTGRAY;
	gzUserDefinedButtonColor[3] = FONT_MCOLOR_LTGRAY;
	gzUserDefinedButtonColor[4] = FONT_ORANGE;
	gzUserDefinedButtonColor[5] = FONT_ORANGE;
	gzUserDefinedButtonColor[6] = FONT_ORANGE;
	gzUserDefinedButtonColor[7] = FONT_ORANGE;

	gzUserDefinedButtonColor[8] = FONT_MCOLOR_LTGREEN;
	gzUserDefinedButtonColor[9] = FONT_MCOLOR_LTGREEN;
	gzUserDefinedButtonColor[10] = FONT_MCOLOR_LTYELLOW;
	gzUserDefinedButtonColor[11] = FONT_MCOLOR_LTYELLOW;

	DoMessageBox( MSG_BOX_BASIC_STYLE,  szTacticalInventoryDialogString[0], GAME_SCREEN, MSG_BOX_FLAG_GENERIC_SIXTEEN_BUTTONS, TacticalInventoryMessageBoxCallBack, NULL );*/

	if (gpItemPointer)
		return;

	HandleTBSkillsMenu();

	gSkillSelection.Setup(INVENTORYSKILLS);
}

void TacticalInventoryMessageBoxCallBack( UINT8 ubExitValue )
{
	switch( ubExitValue )
	{
	case 1:		// switch NVG
		HandleTBSwapGoggles();
		break;
	case 2:		// reload ALL
		HandleTBReloadAll();
		break;
	case 3:		// move items (Shift+m)
		HandleTacticalMoveItems();
		break;
	case 4:		
		break;
	case 5:		// sort items
		StackAndSort(TRUE);
		break;
	case 6:		// merge items
		StackAndSort(FALSE);
		break;
	case 7:		// remove att
		SeparateItems();
		break;
	case 8:		// organize items
		SeparateItems();
		StackAndSort(FALSE);
		break;
	case 9:		// ammo crates
		HandleTacticalAmmoCrates(AMMO_CRATE);
		break;
	case 10:	// ammo boxes
		HandleTacticalAmmoCrates(AMMO_BOX);
		break;
	case 11:	// drop backpacks
		HandleTBDropBackpacks(TRUE);
		break;
	case 12:	// pickup backpacks
		HandleTBPickUpBackpacks(TRUE);
		break;
	case 13:
		break;
	case 14:
		break;
	case 15:
		break;
	case 16:
		break;
	}
}

void HandleTacticalCoverMenu( void )
{
	/*for( INT32 cnt = 0; cnt < TACTICAL_COVER_DIALOG_NUM; cnt++)
	{
		wcscpy( gzUserDefinedButton[cnt], szTacticalCoverDialogString[cnt+1] );		
		gzUserDefinedButtonColor[cnt] = 0;
	}
	gzUserDefinedButtonColor[0] = 0;
	gzUserDefinedButtonColor[1] = FONT_MCOLOR_LTYELLOW;
	gzUserDefinedButtonColor[2] = FONT_MCOLOR_LTYELLOW;	
	gzUserDefinedButtonColor[8] = FONT_ORANGE;
	gzUserDefinedButtonColor[9] = FONT_ORANGE;
	gzUserDefinedButtonColor[10] = FONT_ORANGE;
	gzUserDefinedButtonColor[12] = FONT_MCOLOR_LTGREEN;
	gzUserDefinedButtonColor[13] = FONT_MCOLOR_LTGREEN;
	gzUserDefinedButtonColor[14] = FONT_MCOLOR_LTGREEN;
	gzUserDefinedButtonColor[15] = FONT_MCOLOR_LTGREEN;

	DoMessageBox( MSG_BOX_BASIC_STYLE,  szTacticalCoverDialogString[0], GAME_SCREEN, MSG_BOX_FLAG_GENERIC_SIXTEEN_BUTTONS, TacticalCoverMessageBoxCallBack, NULL );*/

	if (gpItemPointer)
		return;

	HandleTBSkillsMenu();

	gSkillSelection.Setup(DISPLAYSKILLS);
}

void TacticalCoverMessageBoxCallBack( UINT8 ubExitValue )
{
	gubDrawModeMine = MINES_DRAW_OFF;
	gubDrawMode = COVER_DRAW_OFF;
	switch( ubExitValue )
	{
	case 1:
		gubDrawModeMine = MINES_DRAW_OFF;
		gubDrawMode = COVER_DRAW_OFF;
		DisplayMines(TRUE);
		break;
	case 2:
		gubDrawMode = COVER_DRAW_ENEMY_VIEW;
		DisplayCover(TRUE);
		break;
	case 3:
		gubDrawMode = COVER_DRAW_MERC_VIEW;
		DisplayCover(TRUE);
		break;
	case 4:
		break;
	case 5:		
		break;
	case 6:		
		break;
	case 7:
		break;
	case 8:
		break;
	case 9:
		gubDrawModeMine = MINES_DRAW_PLAYERTEAM_NETWORKS;
		DisplayMines(TRUE);
		break;
	case 10:
		gubDrawModeMine = MINES_DRAW_NETWORKCOLOURING;
		DisplayMines(TRUE);
		break;
	case 11:
		gubDrawModeMine = MINES_DRAW_DETECT_ENEMY;
		DisplayMines(TRUE);
		break;
	case 12:
		break;
	case 13:
		gubDrawModeMine = MINES_DRAW_NET_A;
		DisplayMines(TRUE);
		break;
	case 14:
		gubDrawModeMine = MINES_DRAW_NET_B;
		DisplayMines(TRUE);
		break;
	case 15:
		gubDrawModeMine = MINES_DRAW_NET_C;
		DisplayMines(TRUE);
		break;
	case 16:
		gubDrawModeMine = MINES_DRAW_NET_D;
		DisplayMines(TRUE);
		break;
	}
	if( ubExitValue <= TACTICAL_COVER_DIALOG_NUM )
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szTacticalCoverDialogPrintString[ubExitValue-1]);
}

extern OBJECTTYPE	*gpItemDescOrigAttachmentObject;

void HandleTacticalTransformItem()
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;	

	SOLDIERTYPE* pSoldier;
	if( !GetSoldier( &pSoldier, gusSelectedSoldier ) )
		return;
	
	if( !pSoldier->inv[ HANDPOS ].exists() )
		return;

	// ATE: Don't do this if in a fire animation.....
	if (gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE)
		return;

	// don't do this when EDB is active
	if( gpItemDescObject )
		return;

	usItem = pSoldier->inv[ HANDPOS ].usItem;

	if (FindTransformation(usItem, &pTransformation, TRUE))
	{
		if ( pTransformation->usAPCost > 0 && gTacticalStatus.uiFlags & INCOMBAT && gTacticalStatus.uiFlags & TURNBASED )
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s (%d AP)", pTransformation->szMenuRowText, pTransformation->usAPCost );
		else
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pTransformation->szMenuRowText);

		// let's pretend we are calling this from EDB
		gpItemDescObject = &pSoldier->inv[ HANDPOS ];

		gpItemDescObject->TransformObject( pSoldier, 0, pTransformation, NULL );

		// cleanup
		gpItemDescObject = NULL;

		DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
		gfUIForceReExamineCursorData = TRUE;
	}
}

void HandleTacticalTransformFlashlight( void )
{	
	UINT16 usItem;
	TransformInfoStruct *pTransformation;	
	OBJECTTYPE* pObj;

	SOLDIERTYPE* pSoldier;
	if( !GetSoldier( &pSoldier, gusSelectedSoldier ) )
		return;
	
	if( !pSoldier->inv[ HANDPOS ].exists() )
		return;

	// ATE: Don't do this if in a fire animation.....
	if (gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE)
		return;

	// don't do this when EDB is active
	if( gpItemDescObject )
		return;

	usItem = pSoldier->inv[ HANDPOS ].usItem;

	// first try a transformation of item
	if( FindTransformation( usItem, &pTransformation ) &&
		Item[usItem].usFlashLightRange != Item[pTransformation->usResult[0]].usFlashLightRange )
	{
		if ( pTransformation->usAPCost > 0 && gTacticalStatus.uiFlags & INCOMBAT && gTacticalStatus.uiFlags & TURNBASED )
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s (%d AP)", pTransformation->szMenuRowText, pTransformation->usAPCost );
		else
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pTransformation->szMenuRowText);

		// let's pretend we are calling this from EDB
		gpItemDescObject = &pSoldier->inv[ HANDPOS ];

		gpItemDescObject->TransformObject( pSoldier, 0, pTransformation, NULL );

		// cleanup
		gpItemDescObject = NULL;

		DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
		gfUIForceReExamineCursorData = TRUE;

		return;
	}

	// check attachments
	attachmentList::iterator iter;
	pObj = &(pSoldier->inv[ HANDPOS ]);

	// check all attachments, search for available transformations
	for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter) 
	{
		if ( iter->exists() && Item[iter->usItem].usItemClass == IC_MISC )
		{
			usItem = Item[iter->usItem].uiIndex;

			// check flashlight transformation
			if( FindTransformation( usItem, &pTransformation ) && 
				Item[usItem].usFlashLightRange != Item[pTransformation->usResult[0]].usFlashLightRange)
			{
				if ( pTransformation->usAPCost > 0 && gTacticalStatus.uiFlags & INCOMBAT && gTacticalStatus.uiFlags & TURNBASED )
					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s (%d AP)", pTransformation->szMenuRowText, pTransformation->usAPCost );
				else
					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pTransformation->szMenuRowText);

				// let's pretend we are calling this from EDB
				gpItemDescObject = pObj;
				gpItemDescOrigAttachmentObject = &(*iter);				

				gpItemDescOrigAttachmentObject->TransformObject( pSoldier, 0, pTransformation, gpItemDescObject );

				// cleanup
				gpItemDescObject = NULL;
				gpItemDescOrigAttachmentObject = NULL;

				DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
				gfUIForceReExamineCursorData = TRUE;

				break;
			}
		}
	}
}

void HandleTacticalTransformLaser(void)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	OBJECTTYPE* pObj;

	SOLDIERTYPE* pSoldier;
	if (!GetSoldier(&pSoldier, gusSelectedSoldier))
		return;
	
	if (!pSoldier->inv[HANDPOS].exists())
		return;

	// ATE: Don't do this if in a fire animation.....
	if (gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE)
		return;

	// don't do this when EDB is active
	if (gpItemDescObject)
		return;

	usItem = pSoldier->inv[HANDPOS].usItem;

	// check attachments
	attachmentList::iterator iter;
	pObj = &(pSoldier->inv[HANDPOS]);

	// check all attachments, search for available transformations
	for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
	{		
		if (iter->exists() && Item[iter->usItem].usItemClass == IC_MISC && Item[iter->usItem].attachmentclass & AC_LASER)
		{
			usItem = Item[iter->usItem].uiIndex;

			// check flashlight transformation
			if (FindLaserTransformation(usItem, &pTransformation))
			{
				if (pTransformation->usAPCost > 0 && gTacticalStatus.uiFlags & INCOMBAT && gTacticalStatus.uiFlags & TURNBASED)
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s (%d AP)", pTransformation->szMenuRowText, pTransformation->usAPCost);
				else
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pTransformation->szMenuRowText);

				// let's pretend we are calling this from EDB
				gpItemDescObject = pObj;
				gpItemDescOrigAttachmentObject = &(*iter);

				gpItemDescOrigAttachmentObject->TransformObject(pSoldier, 0, pTransformation, gpItemDescObject);

				// cleanup
				gpItemDescObject = NULL;
				gpItemDescOrigAttachmentObject = NULL;
				
				DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
				gfUIForceReExamineCursorData = TRUE;

				break;
			}
		}
	}
}

void HandleTacticalTransformStock(void)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	OBJECTTYPE* pObj;

	SOLDIERTYPE* pSoldier;
	if (!GetSoldier(&pSoldier, gusSelectedSoldier))
		return;

	if (!pSoldier->inv[HANDPOS].exists())
		return;

	// ATE: Don't do this if in a fire animation.....
	if (gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE)
		return;

	// don't do this when EDB is active
	if (gpItemDescObject)
		return;

	usItem = pSoldier->inv[HANDPOS].usItem;

	// check if can transform item
	if (FindStockTransformation(usItem, &pTransformation))
	{
		if (pTransformation->usAPCost > 0 && (gTacticalStatus.uiFlags & INCOMBAT && gTacticalStatus.uiFlags & TURNBASED))
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s (%d AP)", pTransformation->szMenuRowText, pTransformation->usAPCost);
		else
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pTransformation->szMenuRowText);

		// let's pretend we are calling this from EDB
		gpItemDescObject = &pSoldier->inv[HANDPOS];
		gpItemDescObject->TransformObject(pSoldier, 0, pTransformation, NULL);

		// cleanup
		gpItemDescObject = NULL;

		DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
		gfUIForceReExamineCursorData = TRUE;

		return;
	}

	// check attachments
	attachmentList::iterator iter;
	pObj = &(pSoldier->inv[HANDPOS]);

	// check all attachments, search for available transformations
	for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
	{
		if (iter->exists() && Item[iter->usItem].usItemClass == IC_MISC && Item[iter->usItem].attachmentclass & AC_STOCK)
		{
			usItem = Item[iter->usItem].uiIndex;

			// check flashlight transformation
			if (FindStockTransformation(usItem, &pTransformation))
			{
				if (pTransformation->usAPCost > 0 && gTacticalStatus.uiFlags & INCOMBAT && gTacticalStatus.uiFlags & TURNBASED)
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s (%d AP)", pTransformation->szMenuRowText, pTransformation->usAPCost);
				else
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pTransformation->szMenuRowText);

				// let's pretend we are calling this from EDB
				gpItemDescObject = pObj;
				gpItemDescOrigAttachmentObject = &(*iter);

				gpItemDescOrigAttachmentObject->TransformObject(pSoldier, 0, pTransformation, gpItemDescObject);

				// cleanup
				gpItemDescObject = NULL;
				gpItemDescOrigAttachmentObject = NULL;

				DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
				gfUIForceReExamineCursorData = TRUE;

				return;
			}
		}
	}
}

void HandleTacticalTransformScope(void)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	OBJECTTYPE* pObj;

	SOLDIERTYPE* pSoldier;
	if (!GetSoldier(&pSoldier, gusSelectedSoldier))
		return;
	
	if (!pSoldier->inv[HANDPOS].exists())
		return;

	// ATE: Don't do this if in a fire animation.....
	if (gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE)
		return;

	// don't do this when EDB is active
	if (gpItemDescObject)
		return;

	usItem = pSoldier->inv[HANDPOS].usItem;
	//GetMouseMapPos(&usGridNo);

	// check attachments
	attachmentList::iterator iter;
	pObj = &(pSoldier->inv[HANDPOS]);

	// check all attachments, search for available transformations
	for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
	{
		if (iter->exists() && Item[iter->usItem].usItemClass == IC_MISC && Item[iter->usItem].attachmentclass & AC_SCOPE)
		{
			usItem = Item[iter->usItem].uiIndex;

			// check flashlight transformation
			if (FindScopeTransformation(usItem, &pTransformation))
			{
				if (pTransformation->usAPCost > 0 && gTacticalStatus.uiFlags & INCOMBAT && gTacticalStatus.uiFlags & TURNBASED)
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s (%d AP)", pTransformation->szMenuRowText, pTransformation->usAPCost);
				else
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pTransformation->szMenuRowText);

				// let's pretend we are calling this from EDB
				gpItemDescObject = pObj;
				gpItemDescOrigAttachmentObject = &(*iter);
				
				gpItemDescOrigAttachmentObject->TransformObject(pSoldier, 0, pTransformation, gpItemDescObject);

				// cleanup
				gpItemDescObject = NULL;
				gpItemDescOrigAttachmentObject = NULL;

				pSoldier->aiData.bShownAimTime = 0;
				DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
				gfUIForceReExamineCursorData = TRUE;
				
				break;
			}
		}
	}
}

BOOLEAN FindTransformation(UINT16 usItem, TransformInfoStruct **pTransformation, BOOLEAN fTactical)
{
	// find transformation
	for (INT32 x = 0; x < MAXITEMS + 1; x++)
	{
		if ( Transform[x].usItem == (UINT16)-1 )
		{
			break;
		}
		if (Transform[x].usItem == usItem && 
			Transform[x].usResult[0] != 0 &&
			(!fTactical || 
			HasItemFlag(usItem, CORPSE) ||
			Transform[x].usResult[0] != usItem && Item[Transform[x].usResult[0]].usItemClass == Item[usItem].usItemClass ||
			Transform[x].usResult[0] != usItem && Item[Transform[x].usResult[0]].ItemSize == Item[usItem].ItemSize))
		{
			*pTransformation = &Transform[x];
			return TRUE;
		}
	}
	return FALSE;
}

BOOLEAN FindLaserTransformation(UINT16 usItem, TransformInfoStruct **pTransformation)
{
	// find transformation
	for (INT32 x = 0; x < MAXITEMS + 1; x++)
	{
		if (Transform[x].usItem == (UINT16)-1)
		{
			break;
		}
		if (Transform[x].usItem == usItem &&
			Transform[x].usResult[0] != 0 && 
			Item[Transform[x].usResult[0]].usItemClass & IC_MISC &&
			Item[Transform[x].usResult[0]].attachmentclass & AC_LASER &&
			Item[usItem].bestlaserrange != Item[Transform[x].usResult[0]].bestlaserrange)
		{
			*pTransformation = &Transform[x];
			return TRUE;
		}
	}
	return FALSE;
}

BOOLEAN FindStockTransformation(UINT16 usItem, TransformInfoStruct **pTransformation)
{
	// find transformation
	for (INT32 x = 0; x < MAXITEMS + 1; x++)
	{
		if (Transform[x].usItem == (UINT16)-1)
		{
			break;
		}
		if (Transform[x].usItem == usItem &&
			Transform[x].usResult[0] != 0 &&
			Transform[x].usResult[0] != usItem &&
			(Item[Transform[x].usResult[0]].usItemClass == Item[usItem].usItemClass && 	Transform[x].usResult[0] != usItem && Item[Transform[x].usResult[0]].ItemSize != Item[usItem].ItemSize ||
			Item[Transform[x].usResult[0]].usItemClass & IC_MISC &&	Item[Transform[x].usResult[0]].attachmentclass & AC_STOCK))
		{
			*pTransformation = &Transform[x];
			return TRUE;
		}
	}
	return FALSE;
}

BOOLEAN FindFlashlightTransformation(UINT16 usItem, TransformInfoStruct **pTransformation)
{
	// find transformation
	for (INT32 x = 0; x < MAXITEMS + 1; x++)
	{
		if (Transform[x].usItem == (UINT16)-1)
		{
			break;
		}
		if (Transform[x].usItem == usItem &&
			Transform[x].usResult[0] != 0 &&
			Transform[x].usResult[0] != usItem &&
			Item[Transform[x].usResult[0]].usFlashLightRange != Item[usItem].usFlashLightRange)
		{
			*pTransformation = &Transform[x];
			return TRUE;
		}
	}
	return FALSE;
}

BOOLEAN FindScopeTransformation(UINT16 usItem, TransformInfoStruct **pTransformation)
{
	INT32 iFoundIndex;
	FLOAT scope;

	// search for higher magnification first
	iFoundIndex = MAXITEMS;
	scope = Item[usItem].scopemagfactor;
	for (INT32 x = 0; x < MAXITEMS + 1; x++)
	{
		if (Transform[x].usItem == (UINT16)-1)
		{
			break;
		}

		if (Transform[x].usItem == usItem && 
			Transform[x].usResult[0] !=0 &&
			Item[Transform[x].usResult[0]].usItemClass & IC_MISC &&
			Item[Transform[x].usResult[0]].attachmentclass & AC_SCOPE &&
			Item[Transform[x].usResult[0]].scopemagfactor > Item[usItem].scopemagfactor &&
			(iFoundIndex == MAXITEMS || Item[Transform[x].usResult[0]].scopemagfactor < scope))
		{
			scope = Item[Transform[x].usResult[0]].scopemagfactor;
			iFoundIndex = x;
		}
	}
	if (iFoundIndex != MAXITEMS)
	{
		*pTransformation = &Transform[iFoundIndex];
		return TRUE;
	}

	// search for lowest magnification
	iFoundIndex = MAXITEMS;
	scope = Item[usItem].scopemagfactor;
	for (INT32 x = 0; x < MAXITEMS + 1; x++)
	{
		if (Transform[x].usItem == (UINT16)-1)
		{
			break;
		}

		if (Transform[x].usItem == usItem &&
			Transform[x].usResult[0] != 0 &&
			Item[Transform[x].usResult[0]].usItemClass & IC_MISC &&
			Item[Transform[x].usResult[0]].attachmentclass & AC_SCOPE &&
			Item[Transform[x].usResult[0]].scopemagfactor < scope)
		{
			scope = Item[Transform[x].usResult[0]].scopemagfactor;
			iFoundIndex = x;
		}
	}
	if (iFoundIndex != MAXITEMS)
	{
		*pTransformation = &Transform[iFoundIndex];
		return TRUE;
	}

	// search for any transformation
	for (INT32 x = 0; x < MAXITEMS + 1; x++)
	{
		if (Transform[x].usItem == (UINT16)-1)
		{
			break;
		}

		if (Transform[x].usItem == usItem &&
			Transform[x].usResult[0] != 0 &&
			Item[Transform[x].usResult[0]].usItemClass & IC_MISC &&
			Item[Transform[x].usResult[0]].attachmentclass & AC_SCOPE)
		{
			*pTransformation = &Transform[x];
			return TRUE;
		}
	}

	return FALSE;
}

void HandleTacticalMoveItems( void )
{
	// Move all sector items to current mercs feet
	if ( !(gTacticalStatus.fEnemyInSector) )
	{
		HandleAllReachAbleItemsInTheSector( gWorldSectorX, gWorldSectorY, gbWorldSectorZ );

		SOLDIERTYPE *pSoldier;
		if ( GetSoldier( &pSoldier, gusSelectedSoldier ) )
		{

			for ( UINT32 uiLoop = 0; uiLoop < guiNumWorldItems; uiLoop++ ) //for all items in sector
			{
				if ( (gWorldItems[ uiLoop ].bVisible == TRUE) && (gWorldItems[ uiLoop ].fExists) && (gWorldItems[ uiLoop ].usFlags & WORLD_ITEM_REACHABLE) && !(gWorldItems[ uiLoop ].usFlags & WORLD_ITEM_ARMED_BOMB) && (gWorldItems[ uiLoop ].sGridNo != pSoldier->sGridNo) )//item exists and is reachable and is not already on soldiers tile
				{
					MoveItemPools(gWorldItems[ uiLoop ].sGridNo, pSoldier->sGridNo, gWorldItems[ uiLoop ].ubLevel, pSoldier->pathing.bLevel);
				}
			}

			NotifySoldiersToLookforItems( );
		}
	}
}

void HandleTacticalStoreInvItem( void )
{
	SOLDIERTYPE *pSoldier;
	UINT8 ubStoreSlot = 0;
	UINT16 APTotalCost = 0;

	if( gusSelectedSoldier != NOBODY )
		pSoldier = MercPtrs[ gusSelectedSoldier ];
	else
		return;

	if ( !UsingNewInventorySystem() )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEMS_ONLY_NIV ] );
		return;
	}
	
	if( !pSoldier->inv[HANDPOS].exists() )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEMS_NO_ITEM_IN_HAND ] );
		return;
	}

	if( pSoldier->usQuickItemId == pSoldier->inv[HANDPOS].usItem &&
		( CanItemFitInPosition(pSoldier, &pSoldier->inv[HANDPOS], pSoldier->ubQuickItemSlot, FALSE) && !pSoldier->inv[pSoldier->ubQuickItemSlot].exists() ) )
		ubStoreSlot = pSoldier->ubQuickItemSlot;

	// find slot to store HANDPOS in
	for(UINT8 i = GUNSLINGPOCKPOS; i < NUM_INV_SLOTS && ubStoreSlot == 0; ++i)
	{
		// take first slot that hand item would fit
		if ( ( CanItemFitInPosition(pSoldier, &pSoldier->inv[HANDPOS], i, FALSE) && !pSoldier->inv[i].exists() ) )
		{
			ubStoreSlot = i;
			break;
		}
	}

	if( ubStoreSlot == 0 )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEMS_NOWHERE_TO_PLACE ] );
		return;
	}
	
	// calculate needed APs
	if (gGameOptions.fInventoryCostsAP)	
	{		
		APTotalCost += GetInvMovementCost(&pSoldier->inv[HANDPOS], HANDPOS, ubStoreSlot  );
		if( !EnoughPoints( pSoldier, APTotalCost, 0, TRUE ) )
			return;		
	}

	// move item from HANDPOS to found ubStoreSlot
	if (gGameOptions.fInventoryCostsAP)
		DeductPoints( pSoldier, APTotalCost, 0 );

	pSoldier->inv[HANDPOS].MoveThisObjectTo(pSoldier->inv[ubStoreSlot], 1, pSoldier);
	
	// swap hands
	if( pSoldier->inv[SECONDHANDPOS].exists() )
		SwapHandItems( pSoldier );

	// update interface
	fCharacterInfoPanelDirty = TRUE;
	fInterfacePanelDirty = DIRTYLEVEL2;
	pSoldier->HandleFlashLights();
	// sevenfm: update sight
	HandleSight(pSoldier, SIGHT_LOOK);
}

void HandleTacticalTakeInvItem( INT32 iType )
{
	SOLDIERTYPE *pSoldier;
	UINT8 ubItemSlot = HANDPOS;
	UINT16 APTotalCost = 0;

	if( iType == 0 )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEM_NO_DEFINED_ITEM ] );
		return;
	}

	if (gusSelectedSoldier == NOBODY)
		return;

	pSoldier = MercPtrs[ gusSelectedSoldier ];
	
	if (!pSoldier)
		return;

	if ( !UsingNewInventorySystem() )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEMS_ONLY_NIV ] );
		return;
	}

	// check if item is already in main hand
	if (pSoldier->inv[HANDPOS].exists() && (iType > 0 ? (pSoldier->inv[HANDPOS].usItem == iType) : (InvItemType(pSoldier->inv[HANDPOS].usItem) == iType)))
		return;

	if( pSoldier->inv[HANDPOS].exists() && pSoldier->inv[SECONDHANDPOS].exists() )
	{
		// try to free HANDPOS for new item
		HandleTacticalStoreInvItem();
	}

	// both hands are full
	if( pSoldier->inv[HANDPOS].exists() && pSoldier->inv[SECONDHANDPOS].exists() )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEM_NO_FREE_HAND ] );
		return;
	}

	// search for type of item
	for(UINT8 i = GUNSLINGPOCKPOS; i < NUM_INV_SLOTS; ++i)
	{
		if ( pSoldier->inv[i].exists() &&
			!Item[ pSoldier->inv[i].usItem ].twohanded &&
			//(!IsBackpackSlot(i) || !(gTacticalStatus.uiFlags & INCOMBAT) || !pSoldier->flags.ZipperFlag) &&
			//( i != BPACKPOCKPOS || !(gTacticalStatus.uiFlags & INCOMBAT) || pSoldier->flags.ZipperFlag) &&
			//pSoldier->flags.ZipperFlag &&
			!IsBackpackSlot(i) &&
			( iType > 0 ? ( pSoldier->inv[i].usItem == iType ) : ( InvItemType( pSoldier->inv[i].usItem ) == iType ) ) )
		{
			ubItemSlot = i;
			break;
		}
	}
	// if not found item
	if( ubItemSlot == HANDPOS )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEM_NOT_FOUND ]);
		return;
	}

	// remember item slot and id
	pSoldier->usQuickItemId = pSoldier->inv[ubItemSlot].usItem;
	pSoldier->ubQuickItemSlot = ubItemSlot; 	

	if (gGameOptions.fInventoryCostsAP)
	{		
		APTotalCost += GetInvMovementCost(&pSoldier->inv[ubItemSlot], ubItemSlot, HANDPOS);
		if( !EnoughPoints( pSoldier, APTotalCost, 0, TRUE ) )
			return;
	}

	if( !CanItemFitInPosition( pSoldier, &pSoldier->inv[ubItemSlot], HANDPOS, FALSE ) )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[ QUICK_ITEM_CANNOT_TAKE ] );
		return;
	}

	// if item in main hand exists -> move it to second hand
	if( pSoldier->inv[HANDPOS].exists() )
		HandleTBSwapHands();

	// move item to handpos
	if (gGameOptions.fInventoryCostsAP)
		DeductPoints( pSoldier, APTotalCost, 0 );
	pSoldier->inv[ubItemSlot].MoveThisObjectTo(pSoldier->inv[HANDPOS], 1, pSoldier);

	// update interface
	fCharacterInfoPanelDirty = TRUE;
	fInterfacePanelDirty = DIRTYLEVEL2;
	pSoldier->HandleFlashLights();
	// sevenfm: update sight
	HandleSight(pSoldier, SIGHT_LOOK);
}

INT32 InvItemType( UINT16 usItem )
{
	if( usItem == XRAY_DEVICE )
		return INV_ITEM_TYPE_XRAY;
	if( Item[ usItem ].firstaidkit )
		return INV_ITEM_TYPE_FIRSTAID;
	if( Item[ usItem ].usItemClass == IC_BLADE )
		return INV_ITEM_TYPE_MELEE;
	if (Item[usItem].usItemClass == IC_PUNCH && !HasItemFlag(usItem, TASER))
		return INV_ITEM_TYPE_HTH;
	if( HasItemFlag( usItem, HANDCUFFS ) )
		return INV_ITEM_TYPE_HANDCUFFS;
	if (Item[usItem].usItemClass == IC_MISC && Item[usItem].dayvisionrangebonus && Item[usItem].usSpotting > 0)
		return INV_ITEM_TYPE_BINOCULARS;
	if (HasItemFlag(usItem, TASER))
		return INV_ITEM_TYPE_TASER;
	if( Item[ usItem ].usItemClass == IC_GUN && !Item[ usItem ].twohanded && Weapon[Item[ usItem ].ubClassIndex].ubWeaponType <= GUN_SMG )
		return INV_ITEM_TYPE_SIDEARM;
	if( Item[ usItem ].usItemClass == IC_MISC && Item[ usItem ].metaldetector )
		return INV_ITEM_TYPE_METALDETECTOR;
	if (Item[usItem].usItemClass == IC_THROWING_KNIFE)
		return INV_ITEM_TYPE_THROWN;
		
	return INV_ITEM_TYPE_UNKNOWN;
}

void HandleTacticalDropItem( UINT8 ubSlot )
{
	SOLDIERTYPE *pSoldier;
	UINT16 APTotalCost = 0;
	
	if( gusSelectedSoldier != NOBODY )
		pSoldier = MercPtrs[ gusSelectedSoldier ];
	else
		return;

	if( pSoldier->inv[ ubSlot ].exists() )
	{		
		if (gGameOptions.fInventoryCostsAP)
		{		
			APTotalCost += GetInvMovementCost(&pSoldier->inv[ubSlot], ubSlot, HANDPOS);

			//APTotalCost += GetBasicAPsToPickupItem( pSoldier );
			APTotalCost += GetBasicAPsToDropItem( pSoldier );

			if( !EnoughPoints( pSoldier, APTotalCost, 0, TRUE ) )
				return;

			DeductPoints( pSoldier, APTotalCost, 0 );
		}

		SoldierDropItem( pSoldier, &pSoldier->inv[ ubSlot ] );
		DeleteObj( &(pSoldier->inv[ ubSlot ]) );

		pSoldier->HandleFlashLights();
		// sevenfm: update sight
		HandleSight(pSoldier, SIGHT_LOOK);
	}
}

void HandleTacticalTakeItem( void )
{
	SOLDIERTYPE *pSoldier;
	
	if( gusSelectedSoldier != NOBODY )
		pSoldier = MercPtrs[ gusSelectedSoldier ];
	else
		return;

	if( gpItemPointer == NULL )
	{
		//not holding anything
		if( pSoldier->inv[HANDPOS].exists() )
		{
			pSoldier->inv[HANDPOS].MoveThisObjectTo(gItemPointer);
			gpItemPointer = &gItemPointer;
		}
	}

	// update interface
	fCharacterInfoPanelDirty = TRUE;
	fInterfacePanelDirty = DIRTYLEVEL2;
	pSoldier->HandleFlashLights();

	// sevenfm: update sight
	HandleSight(pSoldier, SIGHT_LOOK);

	// Set mouse
	if( gpItemPointer->exists() )
	{
		guiExternVo = GetInterfaceGraphicForItem( &(Item[ gpItemPointer->usItem ]) );
		gusExternVoSubIndex = g_bUsePngItemImages ? 0 : Item[ gpItemPointer->usItem ].ubGraphicNum;

		MSYS_ChangeRegionCursor( &gMPanelRegion , EXTERN_CURSOR );
		MSYS_SetCurrentCursor( EXTERN_CURSOR );

		fMapInventoryItem=TRUE;
		fTeamPanelDirty=TRUE;
	}

}

void HandleTacticalDrinkCanteen(void)
{
	SOLDIERTYPE *pSoldier;

	// try to drink to restore breath
	if (gusSelectedSoldier != NOBODY &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		//!(gTacticalStatus.uiFlags & INCOMBAT) &&
		//!gTacticalStatus.fEnemyInSector &&
		!gGameOptions.fFoodSystem &&
		!pSoldier->IsPOW() &&
		pSoldier->IsMercBodyType() &&
		pSoldier->stats.bLife >= OKLIFE &&
		!pSoldier->IsUnconscious() &&
		pSoldier->bBreath < pSoldier->bBreathMax)
	{
		// first try to drink from hydration bladder
		DrinkFromHydrationBladder(pSoldier);

		if (//!(pSoldier->usSoldierFlagMask2 & SOLDIER_USED_CANTEEN) &&
			EnoughPoints(pSoldier, APBPConstants[AP_DRINK], 0, TRUE))
		{
			DrinkFromInventory(pSoldier);
		}		
	}
}

void HandleTacticalReload( )
{
	SOLDIERTYPE *pSoldier;
	INT16 bAPs = 0;

	if( gusSelectedSoldier != NOBODY )
		pSoldier = MercPtrs[ gusSelectedSoldier ];
	else
		return;

	// Do we have the ammo to reload?
	// Check APs to reload...
	bAPs = GetAPsToAutoReload( pSoldier );

	if ( EnoughPoints( pSoldier, bAPs, 0,TRUE ) )
	{
		// OK, we have some ammo we can reload.... reload now!
		if ( !AutoReload( pSoldier ) )
		{
			// Do we say we could not reload gun...?
			pSoldier->DoMercBattleSound( BATTLE_SOUND_CURSE1 );
			//TacticalCharacterDialogue( pSoldier, QUOTE_OUT_OF_AMMO );
		}

		// ATE: Re-examine cursor info!
		gfUIForceReExamineCursorData = TRUE;
	}
}

void HandleTacticalUnJam( SOLDIERTYPE* pSoldier, OBJECTTYPE* pObj )
{
	CHECKV(pSoldier);
	CHECKV(pObj);
	
	INT8 bChanceMod;
	INT16 sAP;
	
	UINT16	usItem = pObj->usItem;
	UINT16	usWeapon = Item[pObj->usItem].ubClassIndex;

	sAP = GetAPsToUnjamGun(pSoldier, pObj);

	// first, check if gun is jammed
	if( (*pObj)[0]->data.gun.bGunAmmoStatus < 0 )
	{
		if(EnoughPoints(pSoldier, sAP, APBPConstants[BP_UNJAM], TRUE))
		{
			DeductPoints(pSoldier, sAP, APBPConstants[BP_UNJAM]);		

			if ( Weapon[pObj->usItem].EasyUnjam )
				bChanceMod = 100;
			else
				bChanceMod = (INT8) (GetReliability( pObj )* 4);

			int iResult = SkillCheck( pSoldier, UNJAM_GUN_CHECK, bChanceMod); 

			if (iResult > 0) 
			{ 
				// yay! unjammed the gun 
				(*pObj)[0]->data.gun.bGunAmmoStatus *= -1;

				// deduct ammo
				if( (*pObj)[0]->data.gun.ubGunShotsLeft > 0 )
				{
					// Flugente: external feeding allows us to take ammo from somewhere other than our magazine, like a belt in our inventory our even another mercs
					if ( gGameExternalOptions.ubExternalFeeding > 0 )
					{
						if ( !DeductBulletViaExternalFeeding(pSoldier, pObj) )
						{
							// bullet couldn't be fed externally -> remove bullet from the weapon's magazine
							// OK, let's see, don't overrun...
							if ( (*pObj)[0]->data.gun.ubGunShotsLeft != 0 )
							{
								(*pObj)[0]->data.gun.ubGunShotsLeft--;
							}	
						}
					}
					else
					{
						// OK, let's see, don't overrun...
						if ( (*pObj)[0]->data.gun.ubGunShotsLeft != 0 )
						{
							(*pObj)[0]->data.gun.ubGunShotsLeft--;
						}	
					}
				}

				// MECHANICAL/DEXTERITY GAIN: Unjammed a gun 				
				if ((INT32)Random(100) > bChanceMod)
				{
					// sevenfm: lower chance to gain experience
					StatChange( pSoldier, MECHANAMT, 1, FALSE ); 
					//StatChange( pSoldier, DEXTAMT, 5, FALSE ); 
				}

				if( Random(2) )
					pSoldier->DoMercBattleSound( BATTLE_SOUND_HUMM );
				else
					pSoldier->DoMercBattleSound( BATTLE_SOUND_COOL1 );			
			}
			else
			{
				// possibly damage gun
				if( (*pObj)[0]->data.objectStatus > 0 &&
					(INT32)Random(100) > (*pObj)[0]->data.objectStatus + GetReliability( pObj )* 4 )
				{
					(*pObj)[0]->data.objectStatus--;
					pSoldier->DoMercBattleSound( BATTLE_SOUND_CURSE1 );
				}			
			}

			pSoldier->PlayLNL(usWeapon);
			MakeNoise(pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, WEAPON_LNL_VOLUME, NOISE_BULLET_IMPACT);
		}
	}
	// check if gun needs manual rechambering
	else if( Weapon[Item[(pObj)->usItem].ubClassIndex].APsToReloadManually &&
			(*pObj)[0]->data.gun.ubGunShotsLeft &&
			!((*pObj)[0]->data.gun.ubGunState & GS_CARTRIDGE_IN_CHAMBER) )
	{
		if(EnoughPoints(pSoldier, sAP, 0, TRUE))
		{
			DeductPoints(pSoldier, sAP, 0);

			(*pObj)[0]->data.gun.ubGunState |= GS_CARTRIDGE_IN_CHAMBER;
			(*pObj)[0]->data.gun.ubGunState &= ~GS_WEAPON_BEING_RELOADED;
			
			pSoldier->PlayLNL(pObj->usItem);
			MakeNoise(pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, WEAPON_LNL_VOLUME, NOISE_BULLET_IMPACT);
		}		
	}
	// play LNL sound, deduct ammo
	else	
	{
		if(EnoughPoints(pSoldier, sAP, APBPConstants[BP_UNJAM], TRUE))
		{
			DeductPoints(pSoldier, sAP, APBPConstants[BP_UNJAM]);

			// deduct ammo
			if( (*pObj)[0]->data.gun.ubGunShotsLeft > 0 )
			{
				// Flugente: external feeding allows us to take ammo from somewhere other than our magazine, like a belt in our inventory our even another mercs
				if ( gGameExternalOptions.ubExternalFeeding > 0 )
				{
					if ( !DeductBulletViaExternalFeeding(pSoldier, pObj) )
					{
						// bullet couldn't be fed externally -> remove bullet from the weapon's magazine
						// OK, let's see, don't overrun...
						if ( (*pObj)[0]->data.gun.ubGunShotsLeft != 0 )
						{
							(*pObj)[0]->data.gun.ubGunShotsLeft--;
						}	
					}
				}
				else
				{
					// OK, let's see, don't overrun...
					if ( (*pObj)[0]->data.gun.ubGunShotsLeft != 0 )
					{
						(*pObj)[0]->data.gun.ubGunShotsLeft--;
					}	
				}
			}

			pSoldier->PlayLNL(usWeapon);
			MakeNoise(pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, WEAPON_LNL_VOLUME, NOISE_BULLET_IMPACT);
		}
	}	

	gfUIForceReExamineCursorData = TRUE;
	DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);	
}

UINT8 FindNextSmartSelectMerc(BOOLEAN fAll)
{
	INT32 cnt;
	SOLDIERTYPE *pSoldier;
	UINT8 ubFoundID = NOBODY;

	if (gusSelectedSoldier == NOBODY)
	{
		return NOBODY;
	}

	// find closest not considered soldier
	for (cnt = gTacticalStatus.Team[gbPlayerNum].bFirstID; cnt <= gTacticalStatus.Team[gbPlayerNum].bLastID; cnt++)
	{
		pSoldier = MercPtrs[cnt];

		if (pSoldier &&
			pSoldier->ubID != gusSelectedSoldier &&
			//pSoldier->bActionPoints > 0 &&
			OK_CONTROLLABLE_MERC(pSoldier) &&
			OK_INTERRUPT_MERC(pSoldier) &&
			(!(pSoldier->usSoldierFlagMask2 & SOLDIER_CONSIDERED) || fAll) &&
			(ubFoundID == NOBODY || PythSpacesAway(MercPtrs[gusSelectedSoldier]->sGridNo, pSoldier->sGridNo) < PythSpacesAway(MercPtrs[gusSelectedSoldier]->sGridNo, MercPtrs[ubFoundID]->sGridNo)))
		{
			ubFoundID = pSoldier->ubID;
		}
	}

	return ubFoundID;
}

void HandleTBSmartSelectNextMerc(void)
{
	// locate next closest soldier, marking this as considered
	if (gusSelectedSoldier != NOBODY)
	{
		INT32 cnt;
		UINT8 ubFoundID;

		// first, mark this soldier as considered
		MercPtrs[gusSelectedSoldier]->usSoldierFlagMask2 |= SOLDIER_CONSIDERED;

		// find closest not considered soldier
		ubFoundID = FindNextSmartSelectMerc();

		// if all soldiers are marked as considered
		if (ubFoundID == NOBODY)
		{
			// mark all soldiers except selected as not considered yet
			for (cnt = gTacticalStatus.Team[gbPlayerNum].bFirstID; cnt <= gTacticalStatus.Team[gbPlayerNum].bLastID; cnt++)
			{
				if (cnt != gusSelectedSoldier && MercPtrs[cnt] && MercPtrs[cnt]->bActive)
				{
					MercPtrs[cnt]->usSoldierFlagMask2 &= ~SOLDIER_CONSIDERED;
				}
			}

			// and start again
			ubFoundID = FindNextSmartSelectMerc();
		}

		// if found, locate
		if (ubFoundID != NOBODY)
		{
			HandleLocateSelectMerc(ubFoundID, LOCATEANDSELECT_MERC, FALSE);

			// sevenfm: erase path when changing merc
			ErasePath(TRUE);
			gfPlotNewMovement = TRUE;
		}
		else
		{
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_NOBODY_TO_SWITCH]);
		}
	}
}

void HandleTBSmartSelectPrevMerc(void)
{
	// locate previously selected soldier
	if (gusSelectedSoldier != NOBODY)
	{
		UINT8 ubFoundID;

		ubFoundID = MercPtrs[gusSelectedSoldier]->ubPreviousSelected;

		// if found, locate
		if (ubFoundID != NOBODY)
		{
			// mark currently selected soldier as not considered
			MercPtrs[gusSelectedSoldier]->usSoldierFlagMask2 &= ~SOLDIER_CONSIDERED;

			HandleLocateSelectMerc(ubFoundID, LOCATEANDSELECT_MERC, FALSE);
			MercPtrs[ubFoundID]->ubPreviousSelected = NOBODY;

			// sevenfm: erase path when changing merc
			ErasePath(TRUE);
			gfPlotNewMovement = TRUE;
		}
		else
		{
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_NOBODY_TO_SWITCH]);
		}
	}
}

UINT8 FindNextMercInDirection(UINT8 ubDirection)
{
	INT32 cnt;
	SOLDIERTYPE *pSoldier;
	UINT8 ubCheckDir;
	UINT8 ubClosestID = NOBODY;

	if (gusSelectedSoldier == NOBODY)
	{
		return NOBODY;
	}

	for (cnt = gTacticalStatus.Team[gbPlayerNum].bFirstID; cnt <= gTacticalStatus.Team[gbPlayerNum].bLastID; cnt++)
	{
		pSoldier = MercPtrs[cnt];

		if (pSoldier &&
			pSoldier->ubID != gusSelectedSoldier &&
			//pSoldier->bActionPoints > 0 &&
			OK_CONTROLLABLE_MERC(pSoldier) &&
			OK_INTERRUPT_MERC(pSoldier))
		{
			ubCheckDir = AIDirection(MercPtrs[gusSelectedSoldier]->sGridNo, pSoldier->sGridNo);

			if ((ubCheckDir == ubDirection ||
				ubCheckDir == gOneCDirection[ubDirection] ||
				ubCheckDir == gOneCCDirection[ubDirection]) &&
				(ubClosestID == NOBODY || PythSpacesAway(MercPtrs[gusSelectedSoldier]->sGridNo, pSoldier->sGridNo) < PythSpacesAway(MercPtrs[gusSelectedSoldier]->sGridNo, MercPtrs[ubClosestID]->sGridNo)))
			{
				ubClosestID = pSoldier->ubID;
			}
		}		
	}

	return ubClosestID;
}

UINT8 FindNextUnusedMerc(void)
{
	// find next soldier who haven't spent any APs yet
	INT32 cnt;
	SOLDIERTYPE *pSoldier;
	BOOLEAN fFound = FALSE;
	UINT8 ubStartID = gTacticalStatus.Team[gbPlayerNum].bFirstID;

	if (gusSelectedSoldier != NOBODY)
	{
		ubStartID = gusSelectedSoldier + 1;
	}

	for (cnt = ubStartID; cnt <= gTacticalStatus.Team[gbPlayerNum].bLastID; cnt++)
	{
		pSoldier = MercPtrs[cnt];

		if (pSoldier &&
			pSoldier->ubID != gusSelectedSoldier &&
			pSoldier->bActionPoints > 0 &&
			OK_CONTROLLABLE_MERC(pSoldier) &&
			OK_INTERRUPT_MERC(pSoldier) &&
			!(pSoldier->usSoldierFlagMask2 & SOLDIER_DID_SOMETHING))
		{
			return pSoldier->ubID;
		}
	}
	if (!fFound)
	{
		for (cnt = gTacticalStatus.Team[gbPlayerNum].bFirstID; cnt < ubStartID; cnt++)
		{
			pSoldier = MercPtrs[cnt];

			if (pSoldier &&
				pSoldier->ubID != gusSelectedSoldier &&
				pSoldier->bActionPoints > 0 &&
				OK_CONTROLLABLE_MERC(pSoldier) &&
				OK_INTERRUPT_MERC(pSoldier) &&
				!(pSoldier->usSoldierFlagMask2 & SOLDIER_DID_SOMETHING))
			{
				return pSoldier->ubID;
			}
		}
	}

	return NOBODY;
}

void HandleTBSelectNextUnusedMerc(void)
{
	// locate next soldier who haven't spent any APs yet
	UINT8 ubFoundID = FindNextUnusedMerc();

	if(ubFoundID != NOBODY)
	{
		HandleLocateSelectMerc(ubFoundID, LOCATEANDSELECT_MERC);

		// sevenfm: erase path when changing merc
		ErasePath(TRUE);
		gfPlotNewMovement = TRUE;
	}
	else
	{
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[MSG113_ALL_MERCS_MOVED]);
	}
}

BOOLEAN HandleTBCheckAutoBandage(void)
{
	if (!(gTacticalStatus.uiFlags & INCOMBAT) && NumEnemyInSector() == 0 && DialogueQueueIsEmpty())	//shadooow: trying to use autobandage during conversation will mess up game
	{
		return TRUE;
	}
	return FALSE;
}

BOOLEAN HandleTBCheckWaterDrum(void)
{
	OBJECTTYPE* pWaterDrum = GetUsableWaterDrumInSector();
	if (pWaterDrum && (pWaterDrum->exists()))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN HandleTBCheckBadWater(void)
{
	if (gGameOptions.fFoodSystem && GetWaterQuality(gWorldSectorX, gWorldSectorY, gbWorldSectorZ) == WATER_POISONOUS)
	{
		return TRUE;
	}
	return FALSE;
}

BOOLEAN HandleTBCheckCanDisguise(void)
{
	if(gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];

		if (!(pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER)))
			//!(pSoldier->usSoldierFlagMask & (SOLDIER_DAMAGED_VEST | SOLDIER_DAMAGED_PANTS)))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckCanLoseDisguise(void)
{
	if (gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];

		if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckCanTestDisguise(void)
{
	if (gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];

		if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckCanCleanGun(BOOLEAN fAPCheck)
{
	if (gGameExternalOptions.fDirtSystem && 
		gusSelectedSoldier != NOBODY &&
		MercPtrs[gusSelectedSoldier]->bActive &&
		(!fAPCheck || EnoughPoints(MercPtrs[gusSelectedSoldier], APBPConstants[AP_CLEANINGKIT], 0, FALSE)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN HandleTBCheckCanCleanAllGuns(void)
{
	if (gGameExternalOptions.fDirtSystem && 
		gusSelectedSoldier != NOBODY &&
		MercPtrs[gusSelectedSoldier]->bActive &&
		!(gTacticalStatus.uiFlags & INCOMBAT))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN HandleTBCheckMilitiaDropGear(void)
{
	if (gGameExternalOptions.fMilitiaUseSectorInventory)
		return TRUE;

	return FALSE;
}

BOOLEAN HandleTBCheckMilitiaTakeGear(void)
{
	if (gGameExternalOptions.fMilitiaUseSectorInventory)
		return TRUE;

	return FALSE;
}

BOOLEAN HandleTBCheckSwapGoggles(void)
{
	SOLDIERTYPE* pSoldier;
	for (UINT32 cnt = 0; cnt < guiNumMercSlots; cnt++)
	{
		pSoldier = MercSlots[cnt];
		if (pSoldier && pSoldier->bActive && (pSoldier->bTeam == OUR_TEAM) && BadGoggles(pSoldier))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckActiveMerc(void)
{
	if (gusSelectedSoldier != NOBODY &&
		MercPtrs[gusSelectedSoldier]->bActive)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN HandleTBCheckManageItems(void)
{
	if (!(gTacticalStatus.fEnemyInSector))
		return TRUE;

	return FALSE;
}

extern INT16 uiNIVSlotType[NUM_INV_SLOTS];

BOOLEAN HandleTBCheckDrinkCanteen(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	// try to drink to restore breath
	if (gusSelectedSoldier != NOBODY &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		!gGameOptions.fFoodSystem &&
		//!(pSoldier->usSoldierFlagMask2 & SOLDIER_USED_CANTEEN) &&		
		!pSoldier->IsPOW() &&
		pSoldier->IsMercBodyType() &&
		pSoldier->stats.bLife >= OKLIFE &&
		!pSoldier->IsUnconscious() &&
		pSoldier->bBreath < pSoldier->bBreathMax)
	{
		// search first for hydration bladder
		INT8 invsize = (INT8)pSoldier->inv.size();
		for (INT8 bLoop = 0; bLoop < invsize; ++bLoop)
		{
			if (pSoldier->inv[bLoop].exists() && Item[pSoldier->inv[bLoop].usItem].canteen && Item[pSoldier->inv[bLoop].usItem].HydrationBladder)
			{
				OBJECTTYPE * pObj = &(pSoldier->inv[bLoop]);
				//if (pObj && TotalPoints(pObj) > 1 && uiNIVSlotType[bLoop] == 5)
				//if (pObj && TotalPoints(pObj) > 1 && LBEPocketType[GetPocketIndex(pSoldier, bLoop)].pSilhouette == 91)
				if (pObj && TotalPoints(pObj) > 1 && LBEPocketType[GetPocketIndex(pSoldier, bLoop)].pHydrationBladder)
				{
					return TRUE;
				}
			}
		}

		// regular canteen requires AP check
		if ((!fAPCheck || EnoughPoints(pSoldier, APBPConstants[AP_DRINK], 0, FALSE)))
		{
			// search for canteen in our inventory
			INT8 invsize = (INT8)pSoldier->inv.size();
			for (INT8 bLoop = 0; bLoop < invsize; ++bLoop)
			{
				if (pSoldier->inv[bLoop].exists() && Item[pSoldier->inv[bLoop].usItem].canteen)
				{
					OBJECTTYPE * pObj = &(pSoldier->inv[bLoop]);
					if (pObj && TotalPoints(pObj) > 1)
					{
						return TRUE;
					}
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckUnjamGun(BOOLEAN fAPCheck)
{
	if (gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE* pSoldier = MercPtrs[gusSelectedSoldier];
		OBJECTTYPE* pObj;

		// check main hand
		if (pSoldier->inv[HANDPOS].exists())
		{
			pObj = pSoldier->GetUsedWeapon(&pSoldier->inv[HANDPOS]);
			if (pObj->exists() &&
				Item[pObj->usItem].usItemClass == IC_GUN &&
				!EXPLOSIVE_GUN(pObj->usItem) &&
				(*pObj)[0]->data.gun.bGunAmmoStatus < 0 &&
				(!fAPCheck || EnoughPoints(pSoldier, APBPConstants[AP_UNJAM], APBPConstants[BP_UNJAM], FALSE)))
			{
				return TRUE;
			}
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckTransformItem(BOOLEAN fAPCheck)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	SOLDIERTYPE* pSoldier;

	if (gusSelectedSoldier != NOBODY &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&
		!(gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE) &&
		!gpItemDescObject)
	{
		usItem = pSoldier->inv[HANDPOS].usItem;

		if (FindTransformation(usItem, &pTransformation, TRUE) &&
			(!fAPCheck || EnoughPoints(pSoldier, pTransformation->usAPCost, pTransformation->iBPCost, FALSE)))
		{
			return TRUE;
		}
	}
	
	return FALSE;
}

BOOLEAN HandleTBCheckTransformLaser(BOOLEAN fAPCheck)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	SOLDIERTYPE* pSoldier;
	OBJECTTYPE* pObj;

	if (gusSelectedSoldier != NOBODY &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&
		!(gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE) &&
		!gpItemDescObject)
	{
		usItem = pSoldier->inv[HANDPOS].usItem;

		// check attachments
		attachmentList::iterator iter;
		pObj = &(pSoldier->inv[HANDPOS]);

		// check all attachments, search for available transformations
		for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
		{
			if (iter->exists() && Item[iter->usItem].usItemClass == IC_MISC && Item[iter->usItem].attachmentclass & AC_LASER)
			{
				usItem = Item[iter->usItem].uiIndex;

				// check flashlight transformation
				if (FindLaserTransformation(usItem, &pTransformation) &&
					(!fAPCheck || EnoughPoints(pSoldier, pTransformation->usAPCost, pTransformation->iBPCost, FALSE)))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckTransformStock(BOOLEAN fAPCheck)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	OBJECTTYPE* pObj;
	SOLDIERTYPE* pSoldier;

	if (gusSelectedSoldier != NOBODY &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&
		!(gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE) &&
		!gpItemDescObject)
	{
		usItem = pSoldier->inv[HANDPOS].usItem;

		// check if can transform item
		if (FindStockTransformation(usItem, &pTransformation) &&
			(!fAPCheck || EnoughPoints(pSoldier, pTransformation->usAPCost, pTransformation->iBPCost, FALSE)))
		{
			return TRUE;
		}

		// check attachments
		attachmentList::iterator iter;
		pObj = &(pSoldier->inv[HANDPOS]);

		// check all attachments, search for available transformations
		for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
		{
			if (iter->exists() && Item[iter->usItem].usItemClass == IC_MISC && Item[iter->usItem].attachmentclass & AC_STOCK)
			{
				usItem = Item[iter->usItem].uiIndex;

				// check flashlight transformation
				if (FindStockTransformation(usItem, &pTransformation) &&
					(!fAPCheck || EnoughPoints(pSoldier, pTransformation->usAPCost, pTransformation->iBPCost, FALSE)))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckTransformScope(BOOLEAN fAPCheck)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	SOLDIERTYPE* pSoldier;
	OBJECTTYPE* pObj;

	if (gusSelectedSoldier != NOBODY &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&
		!(gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE) &&
		!gpItemDescObject)
	{
		usItem = pSoldier->inv[HANDPOS].usItem;

		// check attachments
		attachmentList::iterator iter;
		pObj = &(pSoldier->inv[HANDPOS]);

		// check all attachments, search for available transformations
		for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
		{
			if (iter->exists() && Item[iter->usItem].usItemClass == IC_MISC && Item[iter->usItem].attachmentclass & AC_SCOPE)
			{
				usItem = Item[iter->usItem].uiIndex;

				if (FindScopeTransformation(usItem, &pTransformation) &&
					pTransformation->usResult[0] != 0 &&
					(!fAPCheck || EnoughPoints(pSoldier, pTransformation->usAPCost, pTransformation->iBPCost, FALSE)) &&
					Item[usItem].scopemagfactor != Item[pTransformation->usResult[0]].scopemagfactor)
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN HandleTBCheckTransformFlashlight(BOOLEAN fAPCheck)
{
	UINT16 usItem;
	TransformInfoStruct *pTransformation;
	SOLDIERTYPE* pSoldier;
	OBJECTTYPE* pObj;

	if (gusSelectedSoldier != NOBODY &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&
		!(gAnimControl[pSoldier->usAnimState].uiFlags & ANIM_FIRE) &&
		!gpItemDescObject)
	{
		usItem = pSoldier->inv[HANDPOS].usItem;

		// first try a transformation of item
		if (FindFlashlightTransformation(usItem, &pTransformation) &&
			(!fAPCheck || EnoughPoints(pSoldier, pTransformation->usAPCost, pTransformation->iBPCost, FALSE)))
		{
			return TRUE;
		}

		// check attachments
		attachmentList::iterator iter;
		pObj = &(pSoldier->inv[HANDPOS]);

		// check all attachments, search for available transformations
		for (iter = (*pObj)[0]->attachments.begin(); iter != (*pObj)[0]->attachments.end(); ++iter)
		{
			if (iter->exists() && Item[iter->usItem].usItemClass == IC_MISC)
			{
				usItem = Item[iter->usItem].uiIndex;

				// check flashlight transformation
				if (FindFlashlightTransformation(usItem, &pTransformation) &&
					(!fAPCheck || EnoughPoints(pSoldier, pTransformation->usAPCost, pTransformation->iBPCost, FALSE)))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

void HandleTBUnjamGun(void)
{
	if (gusSelectedSoldier != NOBODY)
	{
		SOLDIERTYPE* pSoldier = MercPtrs[gusSelectedSoldier];
		OBJECTTYPE* pObj;

		// check main hand
		if (pSoldier->inv[HANDPOS].exists())
		{
			pObj = pSoldier->GetUsedWeapon(&pSoldier->inv[HANDPOS]);
			if (pObj->exists() &&
				Item[pObj->usItem].usItemClass == IC_GUN &&
				!EXPLOSIVE_GUN(pObj->usItem))
			{
				HandleTacticalUnJam(MercPtrs[gusSelectedSoldier], pObj);
			}
		}
	}
}


extern void GetMercClimbDirection(UINT8 ubSoldierID, BOOLEAN *pfGoDown, BOOLEAN *pfGoUp);

BOOLEAN CheckCanClimb(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		!AM_A_ROBOT(pSoldier) &&
		IsValidStance(pSoldier, ANIM_CROUCH) &&
		!(pSoldier->bCollapsed && pSoldier->bBreath < OKBREATH))
	{
		BOOLEAN	fNearHeigherLevel;
		BOOLEAN	fNearLowerLevel;
		INT8 bDirection;

		GetMercClimbDirection(pSoldier->ubID, &fNearLowerLevel, &fNearHeigherLevel);

		if ((fNearLowerLevel && (!fAPCheck || EnoughPoints(pSoldier, GetAPsToClimbRoof(pSoldier, TRUE), GetBPsToClimbRoof(pSoldier, TRUE), FALSE)) ||
			fNearHeigherLevel && (!fAPCheck || EnoughPoints(pSoldier, GetAPsToClimbRoof(pSoldier, FALSE), GetBPsToClimbRoof(pSoldier, FALSE), FALSE))))
		{
			return TRUE;
		}

		if (gGameExternalOptions.fCanClimbOnWalls == TRUE)
		{
			if (FindWallJumpDirection(pSoldier, pSoldier->sGridNo, pSoldier->ubDirection, &bDirection))
			{
				if (!fAPCheck || EnoughPoints(pSoldier, GetAPsToJumpWall(pSoldier, FALSE), GetBPsToJumpWall(pSoldier, FALSE), FALSE))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN CheckCanJumpWindow(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;
	INT8 bDirection;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		!AM_A_ROBOT(pSoldier) &&
		FindWindowJumpDirection(pSoldier, pSoldier->sGridNo, pSoldier->ubDirection, &bDirection))
	{
		INT16 sAPCost, sBPCost;
		if ((UsingNewInventorySystem() == true) && pSoldier->inv[BPACKPOCKPOS].exists() == true)
		{
			sAPCost = GetAPsToJumpFence(pSoldier, TRUE);
			sBPCost = GetBPsToJumpFence(pSoldier, TRUE);
		}
		else
		{
			sAPCost = GetAPsToJumpFence(pSoldier, FALSE);
			sBPCost = GetBPsToJumpFence(pSoldier, FALSE);
		}

		if ((!fAPCheck || EnoughPoints(pSoldier, sAPCost, sBPCost, FALSE)))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN CheckCanBreakWindow(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;	

	if (GetSoldier(&pSoldier, gusSelectedSoldier) && 
		pSoldier->CanBreakWindow() &&
		(!fAPCheck || EnoughPoints(pSoldier, GetAPsToBreakWindow(pSoldier, TRUE), BP_USE_CROWBAR, FALSE)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanStartDrag(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->CanStartDrag() &&
		(!fAPCheck || EnoughPoints(pSoldier, GetAPsToStartDrag(pSoldier, TRUE), 0, FALSE)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanStopDrag(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->IsDragging())
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanStartCower(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->IsMercBodyType() &&
		!pSoldier->MercInWater() &&
		!pSoldier->bCollapsed &&
		!pSoldier->bBreathCollapsed &&
		!pSoldier->IsCowering() &&
		(!fAPCheck || EnoughPoints(pSoldier, APBPConstants[MAX_AP_CARRIED], 0, FALSE)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanStopCower(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->IsMercBodyType() &&
		!pSoldier->MercInWater() &&
		!pSoldier->bCollapsed &&
		!pSoldier->bBreathCollapsed &&
		pSoldier->IsCowering() &&
		(!fAPCheck || pSoldier->bActionPoints > 0))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanDropBackpack(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	INT16	sAPCost = APBPConstants[AP_BACK_PACK];
	INT32	iBPCost = APBPConstants[BP_BACK_PACK];

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[BPACKPOCKPOS].exists() == true && 
		!pSoldier->flags.DropPackFlag &&
		!pSoldier->flags.ZipperFlag &&
		(!fAPCheck || EnoughPoints(pSoldier, sAPCost, iBPCost, FALSE)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanPickupBackpack(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	INT16	sAPCost = APBPConstants[AP_BACK_PACK];
	INT32	iBPCost = APBPConstants[BP_BACK_PACK];

	// don't allow when in combat
	if ((gTacticalStatus.uiFlags & INCOMBAT) || (gTacticalStatus.fEnemyInSector))
	{
		return FALSE;
	}

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[BPACKPOCKPOS].exists() == false && 
		pSoldier->flags.DropPackFlag &&
		(!fAPCheck || EnoughPoints(pSoldier, sAPCost, iBPCost, FALSE)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanSwitchFireMode(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&		
		Item[pSoldier->inv[HANDPOS].usItem].usItemClass & IC_GUN &&
		FindAnotherWeaponMode(pSoldier))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanSwitchScopeMode(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (gGameExternalOptions.fScopeModes &&
		GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&		
		(Item[pSoldier->inv[HANDPOS].usItem].usItemClass == IC_GUN || Item[pSoldier->inv[HANDPOS].usItem].usItemClass == IC_LAUNCHER) &&
		!Item[pSoldier->inv[HANDPOS].usItem].mortar &&
		(pSoldier->bWeaponMode == WM_NORMAL || pSoldier->bWeaponMode == WM_BURST || pSoldier->bWeaponMode == WM_AUTOFIRE) &&
		(FindInterfaceScopeMode(pSoldier, INTERFACE_SCOPE_MODE_ALT) || FindInterfaceScopeMode(pSoldier, INTERFACE_SCOPE_MODE_IRON) || FindInterfaceScopeMode(pSoldier, INTERFACE_SCOPE_MODE_REFLEX) || FindInterfaceScopeMode(pSoldier, INTERFACE_SCOPE_MODE_SCOPE)))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckCanReload(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier) &&
		pSoldier->inv[HANDPOS].exists() &&
		(Item[pSoldier->inv[HANDPOS].usItem].usItemClass == IC_GUN || Item[pSoldier->inv[HANDPOS].usItem].usItemClass == IC_LAUNCHER) &&
		pSoldier->bActionPoints > 0)
	{
		INT16 bAPs = 0;

		bAPs = GetAPsToAutoReload(pSoldier);

		if (!fAPCheck || EnoughPoints(pSoldier, bAPs, 0, FALSE))
		{
			// check that we have ammo to reload
			if (CanAutoReload(pSoldier))
			{
				return TRUE;
			}
		}		
	}

	return FALSE;
}

BOOLEAN CheckCanUnjam(BOOLEAN fAPCheck)
{
	SOLDIERTYPE *pSoldier;

	if (GetSoldier(&pSoldier, gusSelectedSoldier))
	{
		OBJECTTYPE* pObj;

		// check main hand
		if (pSoldier->inv[HANDPOS].exists())
		{
			pObj = pSoldier->GetUsedWeapon(&pSoldier->inv[HANDPOS]);
			if (pObj->exists() &&
				Item[pObj->usItem].usItemClass == IC_GUN &&
				!EXPLOSIVE_GUN(pObj->usItem))
			{
				INT16 sAP = GetAPsToUnjamGun(pSoldier, pObj);

				if ((*pObj)[0]->data.gun.bGunAmmoStatus < 0 && (!fAPCheck || EnoughPoints(pSoldier, sAP, APBPConstants[BP_UNJAM], FALSE)) ||
					Weapon[Item[(pObj)->usItem].ubClassIndex].APsToReloadManually &&
					(*pObj)[0]->data.gun.ubGunShotsLeft &&
					!((*pObj)[0]->data.gun.ubGunState & GS_CARTRIDGE_IN_CHAMBER) &&
					(!fAPCheck || EnoughPoints(pSoldier, sAP, APBPConstants[BP_UNJAM], FALSE)))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}


BOOLEAN CheckCanTransform(BOOLEAN fAPCheck)
{
	return HandleTBCheckTransformItem(fAPCheck);
}

BOOLEAN CheckCanSwitchLaser(BOOLEAN fAPCheck)
{
	return HandleTBCheckTransformLaser(fAPCheck);
}

BOOLEAN CheckCanSwitchFlashlight(BOOLEAN fAPCheck)
{
	return HandleTBCheckTransformFlashlight(fAPCheck);
}

BOOLEAN CheckCanSwithScope(BOOLEAN fAPCheck)
{
	return HandleTBCheckTransformScope(fAPCheck);
}

BOOLEAN CheckCanSwitchStock(BOOLEAN fAPCheck)
{
	return HandleTBCheckTransformStock(fAPCheck);
}

BOOLEAN CheckCanSquadToggleStealth(void)
{
	SOLDIERTYPE				*pTeamSoldier;
	INT8					bLoop;
	BOOLEAN					fStealthOn = FALSE;

	// Check if at least one guy is controllable
	for (bLoop = gTacticalStatus.Team[gbPlayerNum].bFirstID, pTeamSoldier = MercPtrs[bLoop]; bLoop <= gTacticalStatus.Team[gbPlayerNum].bLastID; bLoop++, pTeamSoldier++)
	{
		if (OK_CONTROLLABLE_MERC(pTeamSoldier) && 
			!AM_A_ROBOT(pTeamSoldier) &&
			pTeamSoldier->bAssignment == CurrentSquad())
		{
			return TRUE;
		}
	}

	return FALSE;
}


BOOLEAN CheckCanSquadDropBackpacks(void)
{
	return HandleTBCheckDropBackpacks(FALSE);
}

BOOLEAN CheckCanSquadPickupBackpacks(void)
{
	return HandleTBCheckPickUpBackpacks(FALSE);
}


// Gemini: moved ExecuteTacticalAction / TacticalActionActive from Tactical/Interface Panels.cpp
extern void HandleCleanWeapons(BOOLEAN fEntireTeam);
extern void BeginAutoBandage();
extern BOOLEAN ShouldTheHelpScreenComeUp(UINT8 ubScreenID, BOOLEAN fForceHelpScreenToComeUp);
extern void DisplayMines(const BOOLEAN& forceUpdate);

void ExecuteTacticalAction(UINT32 action_id)
{
	switch(action_id)
	{
	case TACTICAL_ACTION_DROP_BACKPACK:
		HandleTBDropBackpacks(FALSE);
		break;
	case TACTICAL_ACTION_PICKUP_BACKPACK:
		HandleTBPickUpBackpacks(FALSE);
		break;
	case TACTICAL_ACTION_SKILL_MENU:
		if (gusSelectedSoldier != NOBODY && MercPtrs[gusSelectedSoldier] && !TileIsOutOfBounds(MercPtrs[gusSelectedSoldier]->sGridNo))
		{
			LocateGridNo(MercPtrs[gusSelectedSoldier]->sGridNo);
			TraitsMenu(MercPtrs[gusSelectedSoldier]->sGridNo);
		}
		break;
	case TACTICAL_ACTION_SECTOR_MENU:
		if (gusSelectedSoldier != NOBODY)
		{
			//HandleTacticalFunctionSelection(MercPtrs[gusSelectedSoldier]);
			HandleTBSectorMenu();
		}
		break;
	case TACTICAL_ACTION_AUTO_BANDAGE:
		BeginAutoBandage();
		break;
	case TACTICAL_ACTION_COVER_MENU:
		HandleTacticalCoverMenu();
		break;
	case TACTICAL_ACTION_INVENTORY_MENU:
		HandleTacticalInventoryMenu();
		break;
	case TACTICAL_ACTION_HELP_MENU:
		ShouldTheHelpScreenComeUp(HELP_SCREEN_TACTICAL, TRUE);
		break;
	case TACTICAL_ACTION_WATER_DRUM:
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[WATER_DRUM_REFILL]);
		SectorFillCanteensFromWaterDrum();
		break;
	case TACTICAL_ACTION_BAD_WATER:
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, TacticalStr[BAD_WATER_REFILL]);
		SectorFillCanteens(TRUE);
		break;
	case TACTICAL_ACTION_DISGUISE:
		if(gusSelectedSoldier != NOBODY)
		{
			SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];

			pSoldier->Disguise(TRUE);

			if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
			{
				pSoldier->usSoldierFlagMask2 |= SOLDIER_COVERT_AUTO_DISGUISE;
				pSoldier->SpySelfTest();
			}
		}		
		break;
	case TACTICAL_ACTION_LOSE_DISGUISE:
		if (gusSelectedSoldier != NOBODY)
		{
			SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];

			if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
			{
				pSoldier->usSoldierFlagMask2 &= ~SOLDIER_COVERT_AUTO_DISGUISE;
				pSoldier->LooseDisguise();
			}
		}
		break;
	case TACTICAL_ACTION_TEST_DISGUISE:
		if (gusSelectedSoldier != NOBODY)
		{
			SOLDIERTYPE *pSoldier = MercPtrs[gusSelectedSoldier];
			if (pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
				pSoldier->SpySelfTest();
		}
		break;
	case TACTICAL_ACTION_DRINK_CANTEEN:
		HandleTacticalDrinkCanteen();
		break;
	case TACTICAL_ACTION_CLEAN_GUN:
		HandleCleanWeapons(FALSE);
		break;
	case TACTICAL_ACTION_CLEAN_ALL_GUNS:
		HandleCleanWeapons(TRUE);
		break;
	case TACTICAL_ACTION_MILITIA_DROP_GEAR:
		TeamDropAll(MILITIA_TEAM);
		break;
	case TACTICAL_ACTION_MILITIA_TAKE_GEAR:
		TeamRestock(MILITIA_TEAM);
		break;
	case TACTICAL_ACTION_SWAP_GOGGLES:
		HandleTBSwapGoggles();
		break;
	case TACTICAL_ACTION_RELOAD:
		HandleTBReload();
		break;
	case TACTICAL_ACTION_RELOAD_ALL:
		HandleTBReloadAll();
		break;
	case TACTICAL_ACTION_MOVE_ITEMS:
		HandleTacticalMoveItems();
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pImpButtonText[11]);
		break;
	case TACTICAL_ACTION_SORT_ITEMS:
		StackAndSort(TRUE);
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pImpButtonText[11]);
		break;
	case TACTICAL_ACTION_MERGE_ITEMS:
		StackAndSort(FALSE);
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, pImpButtonText[11]);
		break;
	case TACTICAL_ACTION_REMOVE_UNLOAD:
		SeparateItems();
		break;
	case TACTICAL_ACTION_ORGANIZE_ITEMS:
		SeparateItems();
		StackAndSort(TRUE);
		break;
	case TACTICAL_ACTION_MAKE_BOXES:
		HandleTacticalAmmoCrates(AMMO_BOX);
		break;
	case TACTICAL_ACTION_MAKE_CRATES:
		HandleTacticalAmmoCrates(AMMO_CRATE);
		break;
	case TACTICAL_ACTION_DISPLAY_OFF:
		gubDrawModeMine = MINES_DRAW_OFF;
		gubDrawMode = COVER_DRAW_OFF;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_ENEMY:
		gubDrawMode = COVER_DRAW_ENEMY_VIEW;
		gubDrawModeMine = MINES_DRAW_OFF;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_MERC:
		gubDrawMode = COVER_DRAW_MERC_VIEW;
		gubDrawModeMine = MINES_DRAW_OFF;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_TRAPS:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_PLAYERTEAM_NETWORKS;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_NETWORK:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NETWORKCOLOURING;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_DETECTOR:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_DETECT_ENEMY;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_NETWORK_A:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_A;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_NETWORK_B:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_B;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_NETWORK_C:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_C;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_DISPLAY_NETWORK_D:
		gubDrawMode = COVER_DRAW_OFF;
		gubDrawModeMine = MINES_DRAW_NET_D;
		DisplayMines(TRUE);
		break;
	case TACTICAL_ACTION_UNJAM_GUN:
		HandleTBUnjamGun();
		break;
	case TACTICAL_ACTION_TRANSFORM_ITEM:
		HandleTacticalTransformItem();
		break;
	case TACTICAL_ACTION_TRANSFORM_LASER:
		HandleTacticalTransformLaser();
		break;
	case TACTICAL_ACTION_TRANSFORM_SCOPE:
		HandleTacticalTransformScope();
		break;
	case TACTICAL_ACTION_TRANSFORM_FLASHLIGHT:
		HandleTacticalTransformFlashlight();
		break;
	case TACTICAL_ACTION_TRANSFORM_STOCK:
		HandleTacticalTransformStock();
		break;
	}
}

BOOLEAN TacticalActionAvailable(UINT32 action_id)
{
	switch (action_id)
	{
	case TACTICAL_ACTION_DROP_BACKPACK:
		return HandleTBCheckDropBackpacks(FALSE);
	case TACTICAL_ACTION_PICKUP_BACKPACK:		
		return HandleTBCheckPickUpBackpacks(FALSE);
	case TACTICAL_ACTION_SKILL_MENU:
		return HandleTBCheckSkillsMenu();
	case TACTICAL_ACTION_SECTOR_MENU:
		return HandleTBCheckSkillsMenu();
	case TACTICAL_ACTION_AUTO_BANDAGE:
		return HandleTBCheckAutoBandage();
	case TACTICAL_ACTION_COVER_MENU:
		return HandleTBCheckSkillsMenu();
	case TACTICAL_ACTION_INVENTORY_MENU:
		return HandleTBCheckSkillsMenu();
	case TACTICAL_ACTION_HELP_MENU:
		return (gpItemPointer == 0);
	case TACTICAL_ACTION_WATER_DRUM:
		return HandleTBCheckWaterDrum();
	case TACTICAL_ACTION_BAD_WATER:
		return HandleTBCheckBadWater();
	case TACTICAL_ACTION_DISGUISE:
		return HandleTBCheckCanDisguise();
	case TACTICAL_ACTION_LOSE_DISGUISE:
		return HandleTBCheckCanLoseDisguise();
	case TACTICAL_ACTION_TEST_DISGUISE:
		return HandleTBCheckCanTestDisguise();
	case TACTICAL_ACTION_DRINK_CANTEEN:
		return HandleTBCheckDrinkCanteen(TRUE);
	case TACTICAL_ACTION_CLEAN_GUN:
		return HandleTBCheckCanCleanGun(TRUE);
	case TACTICAL_ACTION_CLEAN_ALL_GUNS:
		return HandleTBCheckCanCleanAllGuns();
	case TACTICAL_ACTION_MILITIA_DROP_GEAR:
		return HandleTBCheckMilitiaDropGear();
	case TACTICAL_ACTION_MILITIA_TAKE_GEAR:
		return HandleTBCheckMilitiaTakeGear();
	case TACTICAL_ACTION_SWAP_GOGGLES:
		return HandleTBCheckSwapGoggles();
	case TACTICAL_ACTION_RELOAD:
		return HandleTBCheckActiveMerc();
	case TACTICAL_ACTION_RELOAD_ALL:
		return HandleTBCheckActiveMerc();
	case TACTICAL_ACTION_MOVE_ITEMS:
	case TACTICAL_ACTION_SORT_ITEMS:
	case TACTICAL_ACTION_MERGE_ITEMS:
	case TACTICAL_ACTION_REMOVE_UNLOAD:
	case TACTICAL_ACTION_ORGANIZE_ITEMS:
	case TACTICAL_ACTION_MAKE_BOXES:
	case TACTICAL_ACTION_MAKE_CRATES:
		return HandleTBCheckManageItems();
	case TACTICAL_ACTION_DISPLAY_OFF:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_OFF);
	case TACTICAL_ACTION_DISPLAY_ENEMY:
		return !(gubDrawMode == COVER_DRAW_ENEMY_VIEW && gubDrawModeMine == MINES_DRAW_OFF);
	case TACTICAL_ACTION_DISPLAY_MERC:
		return !(gubDrawMode == COVER_DRAW_MERC_VIEW && gubDrawModeMine == MINES_DRAW_OFF);
	case TACTICAL_ACTION_DISPLAY_TRAPS:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_PLAYERTEAM_NETWORKS);
	case TACTICAL_ACTION_DISPLAY_NETWORK:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NETWORKCOLOURING);
	case TACTICAL_ACTION_DISPLAY_DETECTOR:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_DETECT_ENEMY);
	case TACTICAL_ACTION_DISPLAY_NETWORK_A:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_A);
	case TACTICAL_ACTION_DISPLAY_NETWORK_B:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_B);
	case TACTICAL_ACTION_DISPLAY_NETWORK_C:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_C);
	case TACTICAL_ACTION_DISPLAY_NETWORK_D:
		return !(gubDrawMode == COVER_DRAW_OFF && gubDrawModeMine == MINES_DRAW_NET_D);
	case TACTICAL_ACTION_UNJAM_GUN:
		return HandleTBCheckUnjamGun(TRUE);
	case TACTICAL_ACTION_TRANSFORM_ITEM:
		return HandleTBCheckTransformItem(TRUE);
	case TACTICAL_ACTION_TRANSFORM_LASER:
		return HandleTBCheckTransformLaser(TRUE);
	case TACTICAL_ACTION_TRANSFORM_SCOPE:
		return HandleTBCheckTransformScope(TRUE);
	case TACTICAL_ACTION_TRANSFORM_FLASHLIGHT:
		return HandleTBCheckTransformFlashlight(TRUE);
	case TACTICAL_ACTION_TRANSFORM_STOCK:
		return HandleTBCheckTransformStock(TRUE);
	}
	return FALSE;
}

BOOLEAN TacticalActionActive(UINT32 action_id)
{
	// allow only at player's turn
	if (gTacticalStatus.ubCurrentTeam != gbPlayerNum)
		return FALSE;

	return TacticalActionAvailable(action_id);
}
