/** 
 * @file
 * @author Flugente (bears-pit.com)
 */

#include "SkillMenu.h"
#include "Soldier Profile Type.h"
#include "Overhead.h"
#include "Text.h"
#include "Isometric Utils.h"
#include "DisplayCover.h"
#include "worldman.h"
#include "Rotting Corpses.h"
#include "Handle Items.h"
#include "Items.h"

#include "Map Screen Interface.h"
#include "GearTemplate.h"// ���������� ����� �����
#include "message.h"

// ���������� gTemplateVector ��������� �����, ��� ��� ��� ������������ � �������� ����� �����
std::vector<std::string> gTemplateVector;

extern INT8 bSelectedInfoChar;
// sevenfm
#include "Interface.h"
#include "Cheats.h"
#include "HelpScreen.h"
#include "LaptopSave.h"

// travnik: SAM-site artillery
#include "ArtillerySAM.h"
#include "strategicmap.h"
#include "GameSettings.h"
#include "TacticalActionHandlers.h"
#include "Reinforcement.h"
//#include "renderworld.h"

// sevenfm: need this for correct calculation of traits menu position
extern INT16 gsInterfaceLevel;
// for calling help screen
extern BOOLEAN ShouldTheHelpScreenComeUp(UINT8 ubScreenID, BOOLEAN fForceHelpScreenToComeUp);

UINT16 usTraitMenuPosX = 0;
UINT16 usTraitMenuPosY = 0;

INT32	sTraitsMenuTargetGridNo = NOWHERE;
INT8	bTraitsMenuTargetLevel = 0;

void Hide( void )
{
	// set off display of trait range/target gridno
	ToggleTraitRangeView(FALSE);

	// Dirty!
	fMapPanelDirty = TRUE;
}

// Turns an option off by always returning FALSE
BOOLEAN Popup_OptionOff( void )	{ return FALSE; }

void
SkillMenuItem::SetupPopup(CHAR* name)
{
	// create a popup
	gPopup = new POPUP(name);
	
	// add a callback that lets the keyboard handler know we're done (and ready to pop up again)
	gPopup->setCallback(POPUP_CALLBACK_HIDE, new popupCallbackFunction<void, void>( &Hide ) );
}

//	Different SkillItem classes. We need wrappers for each one, as we cannot pass a pointer to a member function (we need a concrete object)

/////////////////////////////// Trait Selection ////////////////////////////////////////////
TraitSelection	gTraitSelection;

void Wrapper_Setup_TraitSelection( UINT32 aVal)			{	gTraitSelection.Setup(aVal);	}
void Wrapper_Cancel_TraitSelection( UINT32 aVal )		{	gTraitSelection.Cancel();	}
/////////////////////////////// Trait Selection ////////////////////////////////////////////

/////////////////////////////// Skill Selection ////////////////////////////////////////////
SkillSelection	gSkillSelection;

void Wrapper_Function_SkillSelection( UINT32 aVal)		{	gSkillSelection.Functions(aVal);	}
void Wrapper_Setup_SkillSelection( UINT32 aVal)			{	gSkillSelection.Setup(aVal);	}
void Wrapper_Setup_HelpSelection(UINT32 aVal)
{ 
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
	//SetRenderFlags(RENDER_FLAG_FULL);
	//RenderWorld();
	ShouldTheHelpScreenComeUp(HELP_SCREEN_TACTICAL, TRUE);
}
void Wrapper_Setup_OptionsSelection(UINT32 aVal)
{
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
	
	HandleTBOptionsMenu();
}
void Wrapper_Cancel_SkillSelection( UINT32 aVal )		{	gSkillSelection.Cancel();	}
/////////////////////////////// Skill Selection ////////////////////////////////////////////

/////////////////////////////// Artillery Sector Selection ////////////////////////////////////////////
ArtillerySector	gArtillerySector;

//void Wrapper_Function_ArtillerySector( UINT32 aVal)		{	gArtillerySector.Functions(aVal);	}
void Wrapper_Setup_ArtillerySector( UINT32 aVal)		{	gArtillerySector.Setup(aVal);	}
void Wrapper_Cancel_ArtillerySector( UINT32 aVal )		{	gArtillerySector.Cancel();	}
/////////////////////////////// Artillery Sector Selection ////////////////////////////////////////////

/////////////////////////////// Artillery Team Selection ////////////////////////////////////////////
ArtilleryTeam	gArtilleryTeam;

void Wrapper_Function_ArtilleryTeam( UINT32 aVal)		{	gArtilleryTeam.Functions(aVal);	}
void Wrapper_Setup_ArtilleryTeam( UINT32 aVal)			{	gArtilleryTeam.Setup(aVal);	}
void Wrapper_Cancel_ArtilleryTeam( UINT32 aVal )		{	gArtilleryTeam.Cancel();	}
/////////////////////////////// Artillery Team Selection ////////////////////////////////////////////

/////////////////////////////// Artillery Ammo Selection ////////////////////////////////////////////
ArtilleryAmmo	gArtilleryAmmo;

void Wrapper_Function_ArtilleryAmmo( UINT32 aVal)		{	gArtilleryAmmo.Functions(aVal);	}
void Wrapper_Cancel_ArtilleryAmmo( UINT32 aVal )		{	gArtilleryAmmo.Cancel();	}
/////////////////////////////// Artillery Ammo Selection ////////////////////////////////////////////

/////////////////////////////// Artillery SAM Selection ////////////////////////////////////////////
// travnik: SAM-site artillery menu
ArtillerySAM	gArtillerySAM;

void Wrapper_Function_ArtillerySAM( UINT32 aVal)		{	gArtillerySAM.Functions(aVal);	}
void Wrapper_Setup_ArtillerySAM( UINT32 aVal)			{	gArtillerySAM.Setup(aVal);	}
void Wrapper_Cancel_ArtillerySAM( UINT32 aVal )		{	gArtillerySAM.Cancel();	}
/////////////////////////////// Artillery SAM Selection ////////////////////////////////////////////

/////////////////////////////// Reinforcement Sector Selection ////////////////////////////////////////////
ReinforcementSector	gReinforcementSector;

//void Wrapper_Function_ReinforcementSector( UINT32 aVal)		{	gReinforcementSector.Functions(aVal);	}
void Wrapper_Setup_ReinforcementSector( UINT32 aVal)		{	gReinforcementSector.Setup(aVal);	}
void Wrapper_Cancel_ReinforcementSector( UINT32 aVal )		{	gReinforcementSector.Cancel();	}
/////////////////////////////// Reinforcement Sector Selection ////////////////////////////////////////////

/////////////////////////////// Reinforcement Number Selection ////////////////////////////////////////////
ReinforcementNumber	gReinforcementNumber;

void Wrapper_Function_ReinforcementNumber( UINT32 aVal)		{	gReinforcementNumber.Functions(aVal);	}
void Wrapper_Setup_ReinforcementNumber( UINT32 aVal)		{	gReinforcementNumber.Setup(aVal);	}
void Wrapper_Cancel_ReinforcementNumber( UINT32 aVal )		{	gReinforcementNumber.Cancel();	}
/////////////////////////////// Reinforcement Number Selection ////////////////////////////////////////////

/////////////////////////////// Soldier Target Selection ////////////////////////////////////////////
SoldierSelection	gSoldierSelection;

void Wrapper_Function_SoldierSelection( UINT32 aVal)	{	gSoldierSelection.Functions(aVal);	}
void Wrapper_Setup_SoldierSelection( UINT32 aVal)		{	gSoldierSelection.Setup(aVal);	}
void Wrapper_Cancel_SoldierSelection( UINT32 aVal )		{	gSoldierSelection.Cancel();	}
/////////////////////////////// Soldier Target Selection ////////////////////////////////////////////

/////////////////////////////// Drag Selection ////////////////////////////////////////////
DragSelection	gDragSelection;

void Wrapper_Function_DragSelection(UINT32 aVal)		{ gDragSelection.Functions(aVal); }
void Wrapper_Function_DragSelection_GridNo(INT32 aVal){ gDragSelection.FunctionsGridNo(aVal); }
void Wrapper_Setup_DragSelection(UINT32 aVal)			{ gDragSelection.Setup(aVal); }
void Wrapper_Cancel_DragSelection(UINT32 aVal)		{ gDragSelection.Cancel(); }
/////////////////////////////// Drag Selection ////////////////////////////////////////////

/////////////////////////////// Covert Selection ////////////////////////////////////////////
CovertSelection	gCovertSelection;

void Wrapper_Function_CovertSelection(UINT32 aVal)		{ gCovertSelection.Functions(aVal); }
//void Wrapper_Function_CovertSelection_GridNo(INT32 aVal){ gCovertSelection.FunctionsGridNo(aVal); }
void Wrapper_Setup_CovertSelection(UINT32 aVal)			{ gCovertSelection.Setup(aVal); }
void Wrapper_Cancel_CovertSelection(UINT32 aVal)		{ gCovertSelection.Cancel(); }
/////////////////////////////// Covert Selection ////////////////////////////////////////////

/////////////////////////////// Driver Selection ////////////////////////////////////////////
DriverSelection	gDriverSelection;

void Wrapper_Function_DriverSelection(UINT32 aVal)		{ gDriverSelection.Functions(aVal); }
//void Wrapper_Function_DriverSelection_GridNo(INT32 aVal){ gDriverSelection.FunctionsGridNo(aVal); }
void Wrapper_Setup_DriverSelection(UINT32 aVal)			{ gDriverSelection.Setup(aVal); }
void Wrapper_Cancel_DriverSelection(UINT32 aVal)		{ gDriverSelection.Cancel(); }
/////////////////////////////// Driver Selection ////////////////////////////////////////////

/////////////////////////////// Officer Selection ////////////////////////////////////////////
OfficerSelection	gOfficerSelection;

void Wrapper_Function_OfficerSelection(UINT32 aVal)		{ gOfficerSelection.Functions(aVal); }
//void Wrapper_Function_OfficerSelection_GridNo(INT32 aVal){ gOfficerSelection.FunctionsGridNo(aVal); }
void Wrapper_Setup_OfficerSelection(UINT32 aVal)			{ gOfficerSelection.Setup(aVal); }
void Wrapper_Cancel_OfficerSelection(UINT32 aVal)		{ gOfficerSelection.Cancel(); }
/////////////////////////////// Driver Selection ////////////////////////////////////////////


/////////////////////////////// Driver Selection ////////////////////////////////////////////
void
TraitSelection::Setup( UINT32 aVal )
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	SetupPopup("TraitSelection");

	POPUP_OPTION *pOption;
	
	CHAR16 pStr[300];

	// create entries for the sub-menus for each trait
	UINT8 ubNumSkills = 10;

	//if(CHEATER_CHEAT_LEVEL())
		//ubNumSkills++;

	UINT8 traitarray[11];
	traitarray[0] = ACTIONSKILLS;
	traitarray[1] = WEAPONSKILLS;
	traitarray[2] = RADIO_OPERATOR_NT;
	traitarray[3] = VARIOUSSKILLS;
	traitarray[4] = SQUADSKILLS;
	traitarray[5] = SECTORSKILLS;
	traitarray[6] = INVENTORYSKILLS;
	traitarray[7] = DISPLAYSKILLS;
	traitarray[8] = HELPSKILLS;
	traitarray[9] = OPTIONSSKILLS;
	traitarray[10] = CHEATSKILLS;

	for ( int i = 0; i < ubNumSkills; ++i)
	{
		swprintf( pStr, gzMercSkillTextNew[traitarray[i]] );

		if (traitarray[i] == HELPSKILLS)
		{
			pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_HelpSelection, traitarray[i]));
		}
		else if (traitarray[i] == OPTIONSSKILLS)
		{
			pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_OptionsSelection, traitarray[i]));
		}
		else
		{
			pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_SkillSelection, traitarray[i]));
		}		

		// if we cannot perform this skill, grey it out
		if ( !HAS_SKILL_TRAIT(pSoldier, traitarray[i]) )
		{
			// Set this option off.
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}

		GetPopup()->addOption( *pOption );
	}

	// cancel option
	swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
	pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void,UINT32>( &Wrapper_Cancel_TraitSelection, 0 ) );
	GetPopup()->addOption( *pOption );
		
	// grab soldier's x,y screen position
	INT16 sX, sY;
	// sevenfm: changed TraitsMenu position from soldier to mouse
	//GetSoldierScreenPos( pSoldier, &sX, &sY );
	GetGridNoScreenPos( sTraitsMenuTargetGridNo, (UINT8)gsInterfaceLevel, &sX, &sY );	
		
	if( sX < 0 ) sX = 0;
	if( sY < 0 ) sY = 0;

	usTraitMenuPosX = sX + 30;		
	usTraitMenuPosY = sY;

	// we want to display up to 5 menus, so we need some space. If we are too far to the right, shift to the left
	if ( ( usTraitMenuPosX + 400 ) > SCREEN_WIDTH )
	{
		if ( SCREEN_WIDTH > 400 )
			usTraitMenuPosX = SCREEN_WIDTH - 400;
		else
			usTraitMenuPosX = 0;
	}

	if ( ( usTraitMenuPosY + 130 ) > SCREEN_HEIGHT )
		usTraitMenuPosY = SCREEN_HEIGHT - 190;

	SetPos(usTraitMenuPosX, usTraitMenuPosY);
}
/////////////////////////////// Trait Selection ////////////////////////////////////////////


/////////////////////////////// Skill Selection ////////////////////////////////////////////
void
SkillSelection::Setup( UINT32 aVal )
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( HAS_SKILL_TRAIT(pSoldier, aVal) )
	{
		SetupPopup("SkillSelection");
		
		POPUP_OPTION *pOption;

		CHAR16 pStr[300];

		SetTraitToDisplay(aVal);
		SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);

		// this switch isn't really necessary. But dividing the skills into menus for each trait gives a better overview, and looks way better than a huge list
		switch ( aVal )
		{
		case RADIO_OPERATOR_NT:
			for (UINT32 uiCounter = SKILLS_RADIO_FIRST; uiCounter <= SKILLS_RADIO_LAST; ++uiCounter)
			{
				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				if (uiCounter == SKILLS_RADIO_ARTILLERY)
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_ArtillerySector, uiCounter));
				else if (uiCounter == SKILLS_RADIO_CALLREINFORCEMENTS)
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_ReinforcementSector, uiCounter));
				else
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}
			break;

		case VARIOUSSKILLS:
			for (UINT32 uiCounter = SKILLS_VARIOUS_FIRST; uiCounter <= SKILLS_VARIOUS_LAST; ++uiCounter)
			{
				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				if (uiCounter == SKILLS_DRAG)
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_DragSelection, uiCounter));
				else if (uiCounter == SKILLS_COVERT)
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_CovertSelection, uiCounter));
				else if (uiCounter == SKILLS_DRIVER)
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_DriverSelection, uiCounter));
				else if (uiCounter == SKILLS_OFFICER)
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Setup_OfficerSelection, uiCounter));
				else
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}

			SetTraitToDisplay(VARIOUSSKILLS);
			SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
			// sevenfm: disable showing trait range
			ToggleTraitRangeView(FALSE);
			break;

		case DISPLAYSKILLS:
			for (UINT32 uiCounter = SKILLS_DISPLAY_FIRST; uiCounter <= SKILLS_DISPLAY_LAST; ++uiCounter)
			{
				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}

			SetTraitToDisplay(DISPLAYSKILLS);
			SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
			break;

		case ACTIONSKILLS:
			for (UINT32 uiCounter = SKILLS_ACTION_FIRST; uiCounter <= SKILLS_ACTION_LAST; ++uiCounter)
			{
				if (uiCounter == SKILLS_ACTION_DRAG && pSoldier->IsDragging() ||
					uiCounter == SKILLS_ACTION_STOP_DRAGGING && !pSoldier->IsDragging())
					continue;

				if ((uiCounter == SKILLS_ACTION_CLEAN_GUN ||
					uiCounter == SKILLS_ACTION_COWER || uiCounter == SKILLS_ACTION_STOP_COWERING ||
					uiCounter == SKILLS_ACTION_DROP_BACKPACK || uiCounter == SKILLS_ACTION_PICKUP_BACKPACK) &&
					!(pSoldier->CanUseSkill(uiCounter, FALSE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
					continue;

				if (uiCounter == SKILLS_ACTION_DRINK_CANTEEN && gGameOptions.fFoodSystem)
					continue;

				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}

			SetTraitToDisplay(ACTIONSKILLS);
			SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
			break;

		case WEAPONSKILLS:
			for (UINT32 uiCounter = SKILLS_WEAPON_FIRST; uiCounter <= SKILLS_WEAPON_LAST; ++uiCounter)
			{
				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}

			SetTraitToDisplay(WEAPONSKILLS);
			SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
			break;

		case SQUADSKILLS:
			for (UINT32 uiCounter = SKILLS_SQUAD_FIRST; uiCounter <= SKILLS_SQUAD_LAST; ++uiCounter)
			{
				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}

			SetTraitToDisplay(SQUADSKILLS);
			SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
			break;

		case SECTORSKILLS:
			for (UINT32 uiCounter = SKILLS_SECTOR_FIRST; uiCounter <= SKILLS_SECTOR_LAST; ++uiCounter)
			{
				if ((uiCounter == SKILLS_SECTOR_CLEAN_ALL_GUNS || uiCounter == SKILLS_SECTOR_MILITIA_DROP_GEAR || uiCounter == SKILLS_SECTOR_MILITIA_TAKE_GEAR) &&
					!(pSoldier->CanUseSkill(uiCounter, FALSE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
					continue;

				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}

			SetTraitToDisplay(SECTORSKILLS);
			SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
			break;

		case INVENTORYSKILLS:
			for (UINT32 uiCounter = SKILLS_INVENTORY_FIRST; uiCounter <= SKILLS_INVENTORY_LAST; ++uiCounter)
			{
				swprintf(pStr, pTraitSkillsMenuStrings[uiCounter]);

				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_SkillSelection, uiCounter));

				// if we cannot perform this skill, grey it out
				if (!(pSoldier->CanUseSkill(uiCounter, TRUE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
				{
					// Set this option off.
					pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
				}

				GetPopup()->addOption(*pOption);
			}

			SetTraitToDisplay(INVENTORYSKILLS);
			SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
			break;
		
		default:
			break;
		}
				
		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void,UINT32>( &Wrapper_Cancel_SkillSelection, 0 ) );
		GetPopup()->addOption( *pOption );
	}

	// same y, different x
	SetPos(gTraitSelection.GetMaxPosX(), usTraitMenuPosY);

	if (HAS_SKILL_TRAIT(pSoldier, aVal))
	{
		UINT8 cnt = 0;
		switch (aVal)
		{
		case RADIO_OPERATOR_NT:
			for (UINT32 uiCounter = SKILLS_RADIO_FIRST; uiCounter <= SKILLS_RADIO_LAST; ++uiCounter)
			{
				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			break;

		case VARIOUSSKILLS:
			for (UINT32 uiCounter = SKILLS_VARIOUS_FIRST; uiCounter <= SKILLS_VARIOUS_LAST; ++uiCounter)
			{
				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			break;

		case DISPLAYSKILLS:
			for (UINT32 uiCounter = SKILLS_DISPLAY_FIRST; uiCounter <= SKILLS_DISPLAY_LAST; ++uiCounter)
			{
				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			break;

		case ACTIONSKILLS:
			for (UINT32 uiCounter = SKILLS_ACTION_FIRST; uiCounter <= SKILLS_ACTION_LAST; ++uiCounter)
			{
				if (uiCounter == SKILLS_ACTION_DRAG && pSoldier->IsDragging() ||
					uiCounter == SKILLS_ACTION_STOP_DRAGGING && !pSoldier->IsDragging())
					continue;

				if ((uiCounter == SKILLS_ACTION_CLEAN_GUN ||
					uiCounter == SKILLS_ACTION_COWER || uiCounter == SKILLS_ACTION_STOP_COWERING ||
					uiCounter == SKILLS_ACTION_DROP_BACKPACK || uiCounter == SKILLS_ACTION_PICKUP_BACKPACK) &&
					!(pSoldier->CanUseSkill(uiCounter, FALSE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
					continue;

				if (uiCounter == SKILLS_ACTION_DRINK_CANTEEN && gGameOptions.fFoodSystem)
					continue;

				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			break;

		case WEAPONSKILLS:
			for (UINT32 uiCounter = SKILLS_WEAPON_FIRST; uiCounter <= SKILLS_WEAPON_LAST; ++uiCounter)
			{
				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			// bugfix: prevent fallthrough into SQUADSKILLS tooltip setup
			break;

		case SQUADSKILLS:
			for (UINT32 uiCounter = SKILLS_SQUAD_FIRST; uiCounter <= SKILLS_SQUAD_LAST; ++uiCounter)
			{
				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			break;
		case SECTORSKILLS:
			for (UINT32 uiCounter = SKILLS_SECTOR_FIRST; uiCounter <= SKILLS_SECTOR_LAST; ++uiCounter)
			{
				if ((uiCounter == SKILLS_SECTOR_CLEAN_ALL_GUNS || uiCounter == SKILLS_SECTOR_MILITIA_DROP_GEAR || uiCounter == SKILLS_SECTOR_MILITIA_TAKE_GEAR) &&
					!(pSoldier->CanUseSkill(uiCounter, FALSE, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel)))
					continue;
				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			break;
		case INVENTORYSKILLS:
			for (UINT32 uiCounter = SKILLS_INVENTORY_FIRST; uiCounter <= SKILLS_INVENTORY_LAST; ++uiCounter)
			{
				SetRegionFastHelpText(&(GetPopup()->MenuRegion[cnt++]), pSoldier->PrintSkillDesc(uiCounter));
			}
			break;
		}
	}
}

void
SkillSelection::Functions( UINT32 aVal )
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;
	
	UINT8 ubID = WhoIsThere2(sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel);

	pSoldier->UseSkill(aVal, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel, ubID);
		
	Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Skill Selection ////////////////////////////////////////////

/////////////////////////////// Artillery Sector Selection ////////////////////////////////////////////
void
ArtillerySector::Setup( UINT32 aVal )
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) )
	{
		SetupPopup("ArtillerySector");
		
		POPUP_OPTION *pOption;
			
		CHAR16 pStr[300];
				
		// check whether we can call artillery from the 4 adjacent sectors
		for (UINT8 i = 0; i < 4; ++i)
		{
			INT16 loopX = pSoldier->sSectorX;
			INT16 loopY = pSoldier->sSectorY;

			if ( i == 0 )		++loopY;
			else if ( i == 1 )	++loopX;
			else if ( i == 2 )	--loopY;
			else if ( i == 3 )	--loopX;

			if ( loopX < 1 || loopX >= MAP_WORLD_X - 1 || loopY < 1 || loopY >= MAP_WORLD_Y - 1 )
				continue;

			UINT32 sectornr = (UINT32)SECTOR( loopX, loopY );
		
			swprintf( pStr, L"%c%d", loopY + 'A' - 1, loopX );

			pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Setup_ArtilleryTeam, sectornr ) );

			// grey out if no artillery can be called from this sector
			if ( !IsValidArtilleryOrderSector( loopX, loopY, pSoldier->bSectorZ, pSoldier->bTeam ) && !IsValidArtilleryOrderSector( loopX, loopY, pSoldier->bSectorZ, MILITIA_TEAM ) )
			{
				// Set this option off.
				pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
			}
			GetPopup()->addOption( *pOption );
		}

		// travnik: separate menu item for artillery strikes directed by a captured SAM site.
		// The submenu lists the sectors that host SAM sites, so the player picks the base itself.
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_SAM_SITE] );

		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Setup_ArtillerySAM, 0 ) );

		// travnik: grey out if no operational SAM site of ours can reach the radio operator's sector
		if ( !SAMArtillery::CanTeamOrderSAMArtilleryStrike( pSoldier->sSectorX, pSoldier->sSectorY, pSoldier->bTeam, pSoldier ) )
		{
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}
		GetPopup()->addOption( *pOption );

		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void,UINT32>( &Wrapper_Cancel_ArtillerySector, 0 ) );
		GetPopup()->addOption( *pOption );

		// certain traits have skills whose effects depend on whether someone is near to us (squadleader, commissar). We therefore display our radius of effect while this display is open
		SetTraitToDisplay(RADIO_OPERATOR_NT);
		SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
		// sevenfm: disable showing trait range
		ToggleTraitRangeView(FALSE);

		// same y, different x
		SetPos(gSkillSelection.GetMaxPosX(), usTraitMenuPosY);
	}
}

void
ArtillerySector::Cancel()
{
	gArtilleryTeam.Cancel();
	gArtillerySAM.Cancel();
	SkillMenuItem::Cancel();
}
/////////////////////////////// Artillery Sector Selection ////////////////////////////////////////////

/////////////////////////////// Artillery Team Selection ////////////////////////////////////////////
void
ArtilleryTeam::Setup( UINT32 aVal )
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) && pSoldier->bSectorZ == 0)
	{		
		usSector = aVal;
		
		SetupPopup("ArtilleryTeam");

		POPUP_OPTION *pOption;
			
		CHAR16 pStr[300];

		// determine sector coordinates
		INT16 sSectorX = SECTORX(usSector);
		INT16 sSectorY = SECTORY(usSector);
				
		// order artillery from militia
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_MILITIA] );

		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ArtilleryTeam, MILITIA_TEAM ) );

		// grey out if no ArtilleryTeam can be called from this sector
		if ( !IsValidArtilleryOrderSector( sSectorX, sSectorY, pSoldier->bSectorZ, MILITIA_TEAM ) )
		{
			// Set this option off.
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}
		GetPopup()->addOption( *pOption );

		// order artillery from our mercs
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_OTHERSQUADS] );

		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, INT8>( &Wrapper_Function_ArtilleryTeam, pSoldier->bTeam ) );

		// grey out if no ArtilleryTeam can be called from this sector
		if ( !IsValidArtilleryOrderSector( sSectorX, sSectorY, pSoldier->bSectorZ, pSoldier->bTeam ) )
		{
			// Set this option off.
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}
		GetPopup()->addOption( *pOption );

		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void,UINT32>( &Wrapper_Cancel_ArtilleryTeam, 0 ) );
		GetPopup()->addOption( *pOption );

		// certain traits have skills whose effects depend on whether someone is near to us (squadleader, commissar). We therefore display our radius of effect while this display is open
		SetTraitToDisplay(RADIO_OPERATOR_NT);
		SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
		// sevenfm: disable showing trait range
		ToggleTraitRangeView(FALSE);

		// same y, different x
		SetPos(gArtillerySector.GetMaxPosX(), usTraitMenuPosY);
	}
}

void
ArtilleryTeam::Cancel()
{
	gArtilleryAmmo.Cancel();
	SkillMenuItem::Cancel();
}

void
ArtilleryTeam::Functions( UINT32 aVal )
{
	// militia artillery: let the player choose the shell type first, keep this menu visible
	if ( aVal == MILITIA_TEAM )
	{
		gArtilleryAmmo.Setup( usSector );
		return;
	}

	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL || !pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) )
	{
		// sevenfm_AI: close parent popups on early return so they do not stay stuck open
		gArtillerySector.Cancel();
		gSkillSelection.Cancel();
		gTraitSelection.Cancel();
		return;
	}
	
	pSoldier->OrderArtilleryStrike(usSector, sTraitsMenuTargetGridNo, (UINT8)(aVal));

	Cancel();
	gArtillerySector.Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Artillery Team Selection ////////////////////////////////////////////

/////////////////////////////// Artillery Ammo Selection ////////////////////////////////////////////
void
ArtilleryAmmo::Setup( UINT32 aVal )
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) && pSoldier->bSectorZ == 0)
	{
		usSector = aVal;

		SetupPopup("ArtilleryAmmo");

		POPUP_OPTION *pOption;

		CHAR16 pStr[300];

		for ( UINT8 i = 0; i < ARTILLERY_AMMO_MAX; ++i )
		{
			UINT32 uiCost = GetArtilleryAmmoCost( i );

				swprintf( pStr, pSkillMenuStrings[SKILLMENU_ARTILLERY_HE + i], uiCost );

			pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ArtilleryAmmo, i ) );

			// grey out if disabled, not unlocked by progress, no such shell, or we cannot afford it
			// sevenfm_AI: allow free ($0) shells even when player balance is negative, matching OrderArtilleryStrike()
			if ( !IsArtilleryAmmoAllowed( i ) || ( uiCost > 0 && LaptopSaveInfo.iCurrentBalance < (INT32)uiCost ) )
			{
				pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
			}
			GetPopup()->addOption( *pOption );
		}

		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void,UINT32>( &Wrapper_Cancel_ArtilleryAmmo, 0 ) );
		GetPopup()->addOption( *pOption );

		SetTraitToDisplay(RADIO_OPERATOR_NT);
		SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
		ToggleTraitRangeView(FALSE);

		// same y, different x
		SetPos(gArtilleryTeam.GetMaxPosX(), usTraitMenuPosY);
	}
}

void
ArtilleryAmmo::Functions( UINT32 aVal )
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL || !pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) )
	{
		// sevenfm_AI: close parent popups on early return so they do not stay stuck open
		gArtilleryTeam.Cancel();
		gArtillerySector.Cancel();
		gSkillSelection.Cancel();
		gTraitSelection.Cancel();
		return;
	}

	pSoldier->OrderArtilleryStrike(usSector, sTraitsMenuTargetGridNo, MILITIA_TEAM, (INT8)aVal);

	Cancel();
	gArtilleryTeam.Cancel();
	gArtillerySector.Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Artillery Ammo Selection ////////////////////////////////////////////

/////////////////////////////// Artillery SAM Selection ////////////////////////////////////////////
// travnik: menu for ordering an artillery strike through a captured SAM site
void
ArtillerySAM::Setup( UINT32 aVal )
{
	// travnik: the SAM sector menu does not need any input value
	(void)aVal;

	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) && pSoldier->bSectorZ == 0 )
	{
		SetupPopup("ArtillerySAM");

		POPUP_OPTION *pOption;

		CHAR16 pStr[300];

		// travnik: list the sectors that host SAM sites under our control, so the player picks the base itself
		// sevenfm_AI: use UINT8 loop counter matching NUMBER_OF_SAMS
		UINT32 uiSamCost = SAMArtillery::GetSAMArtilleryCost();
		for ( UINT8 ubSamId = 1; ubSamId <= NUMBER_OF_SAMS; ++ubSamId )
		{
			if ( !SAMArtillery::IsSAMSiteControlledByTeam((INT8)ubSamId, pSoldier->bTeam) )
				continue;

			// travnik: option caption - SAM base sector coordinates and cost for player teams
			INT16 sSamX = gpSamSectorX[ubSamId - 1];
			INT16 sSamY = gpSamSectorY[ubSamId - 1];

			if ( pSoldier->bTeam == OUR_TEAM )
				swprintf( pStr, L"%c%d ($%d)", sSamY + 'A' - 1, sSamX, uiSamCost );
			else
				swprintf( pStr, L"%c%d", sSamY + 'A' - 1, sSamX );

			pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ArtillerySAM, ubSamId ) );

			// travnik: grey out if the computer is destroyed, the radio operator's sector is out of range or the player cannot afford it
			// sevenfm_AI: also check SAM site cooldown and allow free ($0) strikes when balance is negative
			if ( !SAMArtillery::IsSAMSiteOperationalForTeam( (INT8)ubSamId, pSoldier->bTeam ) ||
				!SAMArtillery::IsSectorInSAMRange( (INT8)ubSamId, pSoldier->sSectorX, pSoldier->sSectorY ) ||
				SAMArtillery::IsSAMSiteOnCooldown( (INT8)ubSamId ) ||
				( pSoldier->bTeam == OUR_TEAM && uiSamCost > 0 && LaptopSaveInfo.iCurrentBalance < (INT32)uiSamCost ) )
			{
				pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
			}
			GetPopup()->addOption( *pOption );
		}

		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void,UINT32>( &Wrapper_Cancel_ArtillerySAM, 0 ) );
		GetPopup()->addOption( *pOption );

		SetTraitToDisplay(RADIO_OPERATOR_NT);
		SetGridNoForTraitDisplay(sTraitsMenuTargetGridNo);
		ToggleTraitRangeView(FALSE);

		// same y, different x - this submenu opens from the artillery sector menu
		SetPos(gArtillerySector.GetMaxPosX(), usTraitMenuPosY);
	}
}

void
ArtillerySAM::Functions( UINT32 aVal )
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL || !pSoldier->CanUseSkill(SKILLS_RADIO_ARTILLERY, TRUE) )
	{
		// sevenfm_AI: close parent popups on early return so they do not stay stuck open
		gArtillerySector.Cancel();
		gSkillSelection.Cancel();
		gTraitSelection.Cancel();
		return;
	}

	// travnik: aVal is the SAM site id chosen in the menu
	INT8 ubSamId = (INT8)aVal;

	// travnik: validate the SAM site choice once more before executing
	if ( !SAMArtillery::IsSAMSiteOperationalForTeam( ubSamId, pSoldier->bTeam ) ||
		!SAMArtillery::IsSectorInSAMRange( ubSamId, pSoldier->sSectorX, pSoldier->sSectorY ) )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_SAM_ARTILLERY_UNAVAILABLE ] );
		// sevenfm_AI: close parent popups on early return
		gArtillerySector.Cancel();
		gSkillSelection.Cancel();
		gTraitSelection.Cancel();
		return;
	}

	// travnik: pass selected SAM site id so the strike fires from that specific site
	pSoldier->OrderSAMArtilleryStrike( sTraitsMenuTargetGridNo, ubSamId );

	Cancel();
	gArtillerySector.Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Artillery SAM Selection ////////////////////////////////////////////

/////////////////////////////// Reinforcement Sector Selection ////////////////////////////////////////////
extern UINT8 CountAllMilitiaInSector(INT16 sMapX, INT16 sMapY);

void
ReinforcementSector::Setup( UINT32 aVal )
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( pSoldier->CanUseSkill(aVal, TRUE) )
	{
		SetupPopup("Reinforcements sector");
		
		POPUP_OPTION *pOption;

		CHAR16 pStr[300];
				
		// check whether we can call artillery from the 4 adjacent sectors
		for (UINT8 i = 0; i < 4; ++i)
		{
			INT16 loopX = pSoldier->sSectorX;
			INT16 loopY = pSoldier->sSectorY;

			if ( i == 0 )		++loopY;
			else if ( i == 1 )	++loopX;
			else if ( i == 2 )	--loopY;
			else if ( i == 3 )	--loopX;

			if ( loopX < 1 || loopX >= MAP_WORLD_X - 1 || loopY < 1 || loopY >= MAP_WORLD_Y - 1 )
				continue;

			UINT32 sectornr = (UINT32)SECTOR( loopX, loopY );
		
			swprintf( pStr, L"%c%d", loopY + 'A' - 1, loopX );

			pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Setup_ReinforcementNumber, sectornr ) );

			// grey out if no reinforcements can be called from this sector
			// sevenfm_AI: check unified RadioCall scope policy (RADIO_CALL_IGNORE_SCOPE)
			if( !CountAllMilitiaInSector( loopX, loopY ) ||
				!CanSectorReinforce( pSoldier->sSectorX, pSoldier->sSectorY, loopX, loopY, Reinforcements::Faction::Militia, Reinforcements::Context::RadioCall, pSoldier->bSectorZ ) )
			{
				// Set this option off.
				pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
			}
			GetPopup()->addOption( *pOption );
		}

		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Cancel_ReinforcementSector, 0 ) );
		GetPopup()->addOption( *pOption );
	}

	// same y, different x
	SetPos(gSkillSelection.GetMaxPosX(), usTraitMenuPosY);
}
/////////////////////////////// Reinforcement Sector Selection ////////////////////////////////////////////

/////////////////////////////// Reinforcement Number Selection ////////////////////////////////////////////
void
ReinforcementNumber::Setup( UINT32 aVal )
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( pSoldier->CanUseSkill(SKILLS_RADIO_CALLREINFORCEMENTS, TRUE) )
	{
		usSector = aVal;

		SetupPopup("Reinforcements number submenu");
	
		POPUP_OPTION *pOption;

		CHAR16 pStr[300];
		
		UINT8 numberofmilitia = CountAllMilitiaInSector( SECTORX(usSector), SECTORY(usSector) );
		
		// 5 militia option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_X_MILITIA], 5 );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ReinforcementNumber, 5 ) );
		
		if ( numberofmilitia < 5 )
		{
			// Set this option off.
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}

		GetPopup()->addOption( *pOption );

		// 10 militia option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_X_MILITIA], 10 );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ReinforcementNumber, 10 ) );

		if ( numberofmilitia < 10 )
		{
			// Set this option off.
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}

		GetPopup()->addOption( *pOption );

		// 15 militia option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_X_MILITIA], 15 );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ReinforcementNumber, 15 ) );

		if ( numberofmilitia < 15 )
		{
			// Set this option off.
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}

		GetPopup()->addOption( *pOption );

		// 20 militia option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_X_MILITIA], 20 );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ReinforcementNumber, 20 ) );

		if ( numberofmilitia < 20 )
		{
			// Set this option off.
			pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
		}

		// sevenfm_AI: add missing 20-militia option to popup (fixes missing choice and memory leak)
		GetPopup()->addOption( *pOption );

		// 30 militia option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_X_MILITIA], 30 );
		pOption = new POPUP_OPTION( &std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ReinforcementNumber, 30 ) );

		if ( numberofmilitia < 30 )
		{
			// Set this option off.
			pOption->setAvail( new popupCallbackFunction<bool, void*>( &Popup_OptionOff, NULL ) );
		}

		// sevenfm_AI: add missing 30-militia option to popup (fixes missing choice and memory leak)
		GetPopup()->addOption( *pOption );

		// 40 militia option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_X_MILITIA], 40 );
		pOption = new POPUP_OPTION( &std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ReinforcementNumber, 40 ) );

		if ( numberofmilitia < 40 )
		{
			// Set this option off.
			pOption->setAvail( new popupCallbackFunction<bool, void*>( &Popup_OptionOff, NULL ) );
		}

		GetPopup()->addOption( *pOption );

		// all militia option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_ALL_MILITIA] );

		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Function_ReinforcementNumber, numberofmilitia ) );
		GetPopup()->addOption( *pOption );

		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT32>( &Wrapper_Cancel_ReinforcementNumber, 0 ) );
		GetPopup()->addOption( *pOption );
	}

	// same y, different x
	SetPos(gReinforcementSector.GetMaxPosX(), usTraitMenuPosY);
}

void
ReinforcementNumber::Functions( UINT32 aVal )
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );
		
	if ( pSoldier == NULL || !pSoldier->CanUseSkill(SKILLS_RADIO_CALLREINFORCEMENTS, TRUE) )
		return;
	
	pSoldier->RadioCallReinforcements(usSector, aVal);

	Cancel();
	gReinforcementSector.Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Reinforcement Number Selection ////////////////////////////////////////////

/////////////////////////////// Soldier Target Selection ////////////////////////////////////////////
void
SoldierSelection::Setup( UINT32 aVal )
{
	Destroy();
	
	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	if ( pSoldier->CanUseSkill(aVal, TRUE) )
	{
		usSkill = aVal;

		SetupPopup("SoldierSelection");
		
		POPUP_OPTION *pOption;
	
		CHAR16 pStr[300];

		// pretty simple: we find every soldier in a radius around the target position and add him to the list
		// loop through all soldiers around
		for ( UINT32 cnt = gTacticalStatus.Team[ OUR_TEAM ].bFirstID ; cnt <= gTacticalStatus.Team[ CIV_TEAM ].bLastID ; ++cnt )
		{
			INT32 iRange = GetRangeInCellCoordsFromGridNoDiff( sTraitsMenuTargetGridNo, MercPtrs[ cnt ]->sGridNo );

			if ( iRange < 100 )
			{
				if ( cnt != pSoldier->ubID )
				{
					swprintf( pStr, L"%s", MercPtrs[ cnt ]->GetName() );

					pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void, UINT8>( &Wrapper_Function_SoldierSelection, cnt ) );

					// grey out if no artillery can be called from this sector
					if ( 0 )
					{
						// Set this option off.
						pOption->setAvail(new popupCallbackFunction<bool,void*>( &Popup_OptionOff, NULL ));
					}
					GetPopup()->addOption( *pOption );
				}
			}
		}

		// cancel option
		swprintf( pStr, pSkillMenuStrings[SKILLMENU_CANCEL] );
		pOption = new POPUP_OPTION(&std::wstring( pStr ), new popupCallbackFunction<void,UINT32>( &Wrapper_Cancel_SoldierSelection, 0 ) );
		GetPopup()->addOption( *pOption );
	}

	// same y, different x
	SetPos(gSkillSelection.GetMaxPosX(), usTraitMenuPosY);
}

void
SoldierSelection::Functions( UINT32 aVal )
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier( &pSoldier, gusSelectedSoldier );

	if ( pSoldier == NULL )
		return;

	pSoldier->UseSkill(usSkill, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel, aVal);

	Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Soldier Target Selection ////////////////////////////////////////////

/////////////////////////////// Drag Selection ////////////////////////////////////////////
void
DragSelection::Setup(UINT32 aVal)
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier == NULL)
		return;

	if (pSoldier->CanUseSkill(aVal, TRUE))
	{
		usSkill = aVal;

		SetupPopup("DragSelection");

		POPUP_OPTION *pOption;

		CHAR16 pStr[300];

		// pretty simple: we find every soldier in a radius around the target position and add him to the list
		// loop through all soldiers around
		for (UINT32 cnt = gTacticalStatus.Team[OUR_TEAM].bFirstID; cnt <= gTacticalStatus.Team[CIV_TEAM].bLastID; ++cnt)
		{
			if (cnt != pSoldier->ubID && pSoldier->CanDragPerson(cnt))
			{
				swprintf(pStr, L"%s", MercPtrs[cnt]->GetName());

				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DragSelection, cnt));

				GetPopup()->addOption(*pOption);
			}
		}

		// corpses
		std::vector<INT16> corpseids = GetCorpseIDsNearGridNo(pSoldier->sGridNo, pSoldier->pathing.bLevel, 1);

		for (std::vector<INT16>::iterator it = corpseids.begin(); it != corpseids.end(); ++it)
		{
			ROTTING_CORPSE* pCorpse = GetRottingCorpse((*it));

			if (pCorpse && pSoldier->CanDragCorpse(pCorpse->iID))
			{
				swprintf(pStr, pSkillMenuStrings[SKILLMENU_CORPSES], pCorpse->name);

				// we have to use an offset of NOBODY in order to differentiate between person and corpse
				pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DragSelection, (*it) + NOBODY));

				GetPopup()->addOption(*pOption);
			}			
		}

		// gridno
		for (int ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ++ubDirection)
		{
			INT32 sTempGridNo = NewGridNo(pSoldier->sGridNo, DirectionInc(ubDirection));

			UINT32 tiletype;
			UINT16 structurenumber;
			UINT8 hitpoints;
			UINT8 decalflag;
			if (pSoldier->CanDragStructure(sTempGridNo)
				//&& IsDragStructurePresent(sTempGridNo, pSoldier->pathing.bLevel, tiletype, structurenumber))
				&& IsDragStructurePresent(sTempGridNo, pSoldier->pathing.bLevel, tiletype, structurenumber, hitpoints, decalflag))
			{
				int xmlentry;
				GetDragStructureXmlEntry(tiletype, structurenumber, xmlentry);

				if (xmlentry >= 0)
				{
					//swprintf(pStr, L"%hs %s", gStructureMovePossible[xmlentry].szTileSetDisplayName, FaceDirs[gOneCDirection[ubDirection]]);
					swprintf(pStr, L"%hs (%s)", gStructureMovePossible[xmlentry].szTileSetDisplayName, FaceDirs[gOneCDirection[ubDirection]]);

					// we have to use an offset of NOBODY in order to differentiate between person and corpse
					pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DragSelection_GridNo, sTempGridNo));

					GetPopup()->addOption(*pOption);
				}
			}
		}

		// cancel option
		swprintf(pStr, pSkillMenuStrings[SKILLMENU_CANCEL]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Cancel_DragSelection, 0));
		GetPopup()->addOption(*pOption);
	}

	// same y, different x
	SetPos(gSkillSelection.GetMaxPosX(), usTraitMenuPosY);
}

void
DragSelection::Functions(UINT32 aVal)
{
	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier)
	{
		BOOLEAN result = pSoldier->UseSkill(usSkill, NOWHERE, 0, aVal);
	}

	Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}

void
DragSelection::FunctionsGridNo(INT32 aVal)
{
	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier)
	{
		BOOLEAN result = pSoldier->UseSkill(usSkill, aVal, 0, 0);

		// additional dialogue
		//AdditionalTacticalCharacterDialogue_CallsLua(pSoldier, ADE_SKILL_RESULT, usSkill, result);
	}

	Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Drag Selection ////////////////////////////////////////////

/////////////////////////////// Covert Selection ////////////////////////////////////////////


void CovertSelection::Setup(UINT32 aVal)
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier == NULL)
		return;

	if (pSoldier->CanUseSkill(aVal, TRUE))
	{
		usSkill = aVal;

		SetupPopup("CovertSelection");

		POPUP_OPTION *pOption;
		CHAR16 pStr[300];

		swprintf(pStr, std::wstring(szActionNameStr[TACTICAL_ACTION_DISGUISE]).c_str());
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_CovertSelection, 1));		
		if (!HandleTBCheckCanDisguise())
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		swprintf(pStr, std::wstring(szActionNameStr[TACTICAL_ACTION_LOSE_DISGUISE]).c_str());
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_CovertSelection, 2));
		if (!HandleTBCheckCanLoseDisguise())
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		swprintf(pStr, std::wstring(szActionNameStr[TACTICAL_ACTION_TEST_DISGUISE]).c_str());
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_CovertSelection, 3));
		if (!HandleTBCheckCanTestDisguise())
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		// cancel option
		swprintf(pStr, pSkillMenuStrings[SKILLMENU_CANCEL]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Cancel_CovertSelection, 0));
		GetPopup()->addOption(*pOption);
	}

	// same y, different x
	SetPos(gSkillSelection.GetMaxPosX(), usTraitMenuPosY);
}

void CovertSelection::Functions(UINT32 aVal)
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier == NULL)
		return;

	pSoldier->UseSkill(usSkill, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel, aVal);

	Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Covert Selection ////////////////////////////////////////////

/////////////////////////////// Driver Selection ////////////////////////////////////////////


void DriverSelection::Setup(UINT32 aVal)
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier == NULL)
		return;

	if (pSoldier->CanUseSkill(aVal, TRUE))
	{
		usSkill = aVal;

		SetupPopup("DriverSelection");

		POPUP_OPTION *pOption;
		CHAR16 pStr[300];

		swprintf(pStr, pSkillMenuStrings[SKILLMENU_DRIVER_HORN]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DriverSelection, 1));
		if (!pSoldier->IsDriver())
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		swprintf(pStr, pSkillMenuStrings[SKILLMENU_DRIVER_LIGHTS]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DriverSelection, 2));
		if (!pSoldier->IsDriver())
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		swprintf(pStr, pSkillMenuStrings[SKILLMENU_DRIVER_RADIO]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DriverSelection, 3));
		if (!pSoldier->IsDriver() || !gGameExternalOptions.fEnableSSA || gGameExternalOptions.ubVolumeSSA == 0)
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		// cancel option
		swprintf(pStr, pSkillMenuStrings[SKILLMENU_CANCEL]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Cancel_DriverSelection, 0));
		GetPopup()->addOption(*pOption);
	}

	// same y, different x
	SetPos(gSkillSelection.GetMaxPosX(), usTraitMenuPosY);
}

void DriverSelection::Functions(UINT32 aVal)
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier == NULL)
		return;

	pSoldier->UseSkill(usSkill, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel, aVal);

	Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Driver Selection ////////////////////////////////////////////

/////////////////////////////// Officer Selection ////////////////////////////////////////////


void OfficerSelection::Setup(UINT32 aVal)
{
	Destroy();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier == NULL)
		return;

	if (pSoldier->CanUseSkill(aVal, TRUE))
	{
		usSkill = aVal;

		SetupPopup("OfficerSelection");

		POPUP_OPTION *pOption;
		CHAR16 pStr[300];

		swprintf(pStr, pSkillMenuStrings[SKILLMENU_OFFICER_MILITIA]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_OfficerSelection, 1));
		if (!HAS_SKILL_TRAIT(pSoldier, SQUADLEADER_NT))
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		/*swprintf(pStr, pSkillMenuStrings[SKILLMENU_DRIVER_LIGHTS]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DriverSelection, 2));
		if (!pSoldier->IsDriver())
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);

		swprintf(pStr, pSkillMenuStrings[SKILLMENU_DRIVER_RADIO]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_DriverSelection, 3));
		if (!pSoldier->IsDriver() || !gGameExternalOptions.fEnableSSA || gGameExternalOptions.ubVolumeSSA == 0)
			pOption->setAvail(new popupCallbackFunction<bool, void*>(&Popup_OptionOff, NULL));
		GetPopup()->addOption(*pOption);*/

		// cancel option
		swprintf(pStr, pSkillMenuStrings[SKILLMENU_CANCEL]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Cancel_OfficerSelection, 0));
		GetPopup()->addOption(*pOption);
	}

	// same y, different x
	SetPos(gSkillSelection.GetMaxPosX(), usTraitMenuPosY);
}

void OfficerSelection::Functions(UINT32 aVal)
{
	Cancel();

	SOLDIERTYPE * pSoldier = NULL;

	GetSoldier(&pSoldier, gusSelectedSoldier);

	if (pSoldier == NULL)
		return;

	pSoldier->UseSkill(usSkill, sTraitsMenuTargetGridNo, bTraitsMenuTargetLevel, aVal);

	Cancel();
	gSkillSelection.Cancel();
	gTraitSelection.Cancel();
}
/////////////////////////////// Officer Selection ////////////////////////////////////////////

/**
 *	Flugente: traits menu popup box
 *  This will create other boxes when needed
 */
void TraitsMenu( INT32 usMapPos )
{
	sTraitsMenuTargetGridNo = usMapPos;
	bTraitsMenuTargetLevel = (INT8)gsInterfaceLevel;

	gTraitSelection.Setup(0);
}


/////////////////////////////// Gear Templates //////////////////////////////////////////////

/////////////////////////////// Trait Selection ////////////////////////////////////////////
EquipmentSelection	gEquipmentSelection;

void Wrapper_Function_EquipmentSelection(UINT32 aVal) { gEquipmentSelection.Functions(aVal); }
void Wrapper_Setup_EquipmentSelection(UINT32 aVal) { gEquipmentSelection.Setup(aVal); }
void Wrapper_Cancel_EquipmentSelection(UINT32 aVal) { gEquipmentSelection.Cancel(); }

/////////////////////////////// Trait Selection ////////////////////////////////////////////
UINT32 gEquipmentSelectionFirstEntryShown = 0;
UINT32 gEquipmentSelectionLastEntryShown = 0;
UINT32 gEquipmentSelectionMaxEntriesShown = 0;

void
EquipmentSelection::Setup(UINT32 aVal)
{
	Destroy();

	SetupPopup("EquipmentSelection");

	INT16 sX = 261 + 406 + xResOffset + 30;
	INT16 sY = 0 + 10 + yResOffset + 30;

	if (sX < 0) sX = 0;
	if (sY < 0) sY = 0;

	usTraitMenuPosX = sX + 30;
	usTraitMenuPosY = sY;

	if ((usTraitMenuPosX + 400) > SCREEN_WIDTH)
		usTraitMenuPosX = SCREEN_WIDTH - 400;

	if ((usTraitMenuPosY + 130) > SCREEN_HEIGHT)
		usTraitMenuPosY = SCREEN_HEIGHT - 190;

	POPUP_OPTION* pOption;

	CHAR16 pStr[300];

	// create entries for the sub-menus for each trait
	GearTemplateManager gearManager;
	gearManager.RefreshTemplateList();

	// we limit the maximum number of entries shown at once - too many entries could theoretically cause the button system to freak out
	gEquipmentSelectionMaxEntriesShown = min(40, max(0, (SCREEN_HEIGHT - 150 - usTraitMenuPosY) / 12));

	gEquipmentSelectionLastEntryShown = min(gEquipmentSelectionFirstEntryShown + gEquipmentSelectionMaxEntriesShown, gTemplateVector.size());

	if (gEquipmentSelectionLastEntryShown < gEquipmentSelectionMaxEntriesShown)
		gEquipmentSelectionFirstEntryShown = 0;
	else
		gEquipmentSelectionFirstEntryShown = gEquipmentSelectionLastEntryShown - gEquipmentSelectionMaxEntriesShown;

	UINT32 cnt = gEquipmentSelectionFirstEntryShown;
	for (UINT32 i = gEquipmentSelectionFirstEntryShown; i < gEquipmentSelectionLastEntryShown; ++i)
	{
		//std::string str8 = (*it);
		std::string str8 = gTemplateVector[i];

		std::size_t found = str8.find_last_of(".");

		std::string str82 = str8.substr(0, found);

		const char* coca = str82.c_str();

		CHAR16 tmpchar[256];
		// sevenfm_AI: gTemplateVector stores UTF-8 names from VFS; decode consistently with bounded capacity
		int nChars = MultiByteToWideChar(CP_UTF8, 0, coca, -1, tmpchar, (int)(sizeof(tmpchar) / sizeof(tmpchar[0])));
		if (nChars <= 0)
			tmpchar[0] = L'\0';
		tmpchar[(sizeof(tmpchar) / sizeof(tmpchar[0])) - 1] = L'\0';

		pOption = new POPUP_OPTION(&std::wstring(tmpchar), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_EquipmentSelection, i));

		pOption->color_foreground = FONT_GREEN;

		GetPopup()->addOption(*pOption);
	}

	// 'more' option (moves down list)
	if (gEquipmentSelectionMaxEntriesShown < gTemplateVector.size())
	{
		swprintf(pStr, pSkillMenuStrings[SKILLMENU_MORE]);
		pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_EquipmentSelection, 99999));
		GetPopup()->addOption(*pOption);
	}

	// cancel option
	swprintf(pStr, pSkillMenuStrings[SKILLMENU_CANCEL]);
	pOption = new POPUP_OPTION(&std::wstring(pStr), new popupCallbackFunction<void, UINT32>(&Wrapper_Function_EquipmentSelection, 99998));
	GetPopup()->addOption(*pOption);

	SetPos(usTraitMenuPosX, usTraitMenuPosY);
}


void EquipmentSelection::Functions(UINT32 aVal)
{
	if (aVal == 99999)
	{
		gEquipmentSelectionFirstEntryShown += gEquipmentSelectionMaxEntriesShown;
		if (gEquipmentSelectionFirstEntryShown >= (UINT32)gTemplateVector.size())
			gEquipmentSelectionFirstEntryShown = 0;
		Cancel();
		EquipmentListMenu();
	}
	else if (aVal == 99998)
	{
		gEquipmentSelectionFirstEntryShown = 0;
		Cancel();
	}
	else if (aVal < (UINT32)gTemplateVector.size())
	{
		// sevenfm_AI: validate bSelectedInfoChar and usSolID bounds before indexing Menptr[]
		if (bSelectedInfoChar >= 0 && gCharactersList[bSelectedInfoChar].fValid &&
			gCharactersList[bSelectedInfoChar].usSolID < TOTAL_SOLDIERS)
		{
			SOLDIERTYPE* pSoldier = &Menptr[gCharactersList[bSelectedInfoChar].usSolID];
			if (pSoldier && pSoldier->bActive)
			{
				std::string name = gTemplateVector[aVal];
				GearTemplateManager gearManager;
				gearManager.ApplyToSoldier(pSoldier, name);
			}
		}
		Cancel();
	}
}

void EquipmentListMenu()
{
	gEquipmentSelection.Setup(0);
}

void EquipmentListMenuCancel()
{
	gEquipmentSelection.Cancel();
}
