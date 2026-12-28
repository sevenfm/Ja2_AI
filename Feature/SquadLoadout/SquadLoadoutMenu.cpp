// travnik: UI controller for the Auto-Restock + Camouflage sub-menus.
// Extracted from Strategic/Assignments.cpp (the ~170 feature lines that used to
// live there) so that large legacy file only keeps thin dispatch calls. See
// SquadLoadoutMenu.h for the design and StrategicMilitiaCall for the pattern.

#include "Feature/SquadLoadout/SquadLoadoutMenu.h"
#include "Feature/SquadLoadout/SquadLoadout.h"

#include <cstring>

#include "Assignments.h"
#include "Text.h"
#include "PopUpBox.h"
#include "Font Control.h"
#include "Font.h"
#include "vsurface.h"
#include "mousesystem.h"
#include "message.h"
#include "mapscreen.h"
#include "local.h"
#include "Map Screen Interface.h"

// travnik: assignment-menu state / dirty flags that have no header declaration.
extern BOOLEAN fShowAssignmentMenu;
extern BOOLEAN gfRenderPBInterface;
extern BOOLEAN fMapScreenBottomDirty;
extern INT32   ghAssignmentBox;

// travnik: region helpers shared with the other assignment sub-menus (declared
// in Assignments.h).
void DefineRadioBoxRegions( INT32 hBox, MOUSE_REGION *pRegions, MOUSE_CALLBACK pMvtCallback, MOUSE_CALLBACK pBtnCallback );
void RemoveRadioBoxRegions( INT32 hBox, MOUSE_REGION *pRegions, UINT32 uiNumRegions );

SquadLoadoutMenu g_SquadLoadoutMenu;

SquadLoadoutMenu::SquadLoadoutMenu()
	: m_hEquipBox(-1), m_hCamoBox(-1), m_fShowEquip(FALSE), m_fShowCamo(FALSE),
	  m_fEquipRegionsCreated(FALSE), m_fCamoRegionsCreated(FALSE)
{
	// travnik: the MOUSE_REGION arrays have no default constructor, so zero them
	// explicitly to make the class self-contained (no reliance on the static-zeroed
	// storage of the global instance).
	std::memset(m_equipRegion, 0, sizeof(m_equipRegion));
	std::memset(m_camoRegion, 0, sizeof(m_camoRegion));

	m_equipPosition.iX = 320; m_equipPosition.iY = 150;
	m_equipOrigPosition.iX = 320; m_equipOrigPosition.iY = 150;
	m_camoPosition.iX = 320; m_camoPosition.iY = 150;
	m_camoOrigPosition.iX = 320; m_camoOrigPosition.iY = 150;
}

// -------------------------------------------------------------------------
// box creation / teardown
// -------------------------------------------------------------------------

void SquadLoadoutMenu::CreateMenuBox(INT32* pBox, SGPPoint* pPosition, SGPPoint* pOrigPosition, INT32 iLineOffset, INT32 iStringStart, INT32 iStringCount)
{
	UINT32 hStringHandle;
	INT32 uiCounter;

	// travnik: CreatePopUpBox allocates a free box slot and overwrites the handle,
	// exactly like the other assignment sub-menus (Snitch/Radio/etc.) do. Use the
	// passed-in original position so the Camo box does not reuse the Equip origin.
	pPosition->iX = pOrigPosition->iX;
	if (giBoxY != 0)
	{
		pPosition->iY = giBoxY + (iLineOffset * GetFontHeight(MAP_SCREEN_FONT));
	}

	SGPRect dimensions;
	dimensions.iLeft = 0; dimensions.iTop = 0; dimensions.iRight = 80; dimensions.iBottom = 80;

	CreatePopUpBox(pBox, dimensions, *pPosition, (POPUP_BOX_FLAG_CLIP_TEXT | POPUP_BOX_FLAG_CENTER_TEXT | POPUP_BOX_FLAG_RESIZE));

	SetBoxBuffer(*pBox, FRAME_BUFFER);
	SetBorderType(*pBox, guiPOPUPBORDERS);
	SetBackGroundSurface(*pBox, guiPOPUPTEX);
	SetMargins(*pBox, 6, 6, 4, 4);
	SetLineSpace(*pBox, 2);
	SetCurrentBox(*pBox);

	for (uiCounter = 0; uiCounter < iStringCount; uiCounter++)
	{
		AddMonoString(&hStringHandle, szSquadLoadoutMenuText[iStringStart + uiCounter]);
		UnHighLightLine(hStringHandle);
	}

	SetBoxFont(*pBox, MAP_SCREEN_FONT);
	SetBoxHighLight(*pBox, FONT_WHITE);
	SetBoxForeground(*pBox, FONT_LTGREEN);
	SetBoxBackground(*pBox, FONT_BLACK);
	SetBoxShade(*pBox, FONT_GRAY7);

	ResizeBoxToText(*pBox);

	DetermineBoxPositions();
}

void SquadLoadoutMenu::CreateBoxes()
{
	CreateMenuBox(&m_hEquipBox, &m_equipPosition, &m_equipOrigPosition, ASSIGN_MENU_EQUIPMENT, SLD_MENU_EQUIP_RELOAD_PACKS, MAX_SLD_EQUIP_STRING_COUNT);
	CreateMenuBox(&m_hCamoBox, &m_camoPosition, &m_camoOrigPosition, ASSIGN_MENU_CAMO, SLD_MENU_CAMO_JUNGLE, MAX_SLD_CAMO_STRING_COUNT);
}

void SquadLoadoutMenu::CloseBoxes()
{
	if (m_hEquipBox != -1)
	{
		RemoveBox(m_hEquipBox);
		m_hEquipBox = -1;
	}
	if (m_hCamoBox != -1)
	{
		RemoveBox(m_hCamoBox);
		m_hCamoBox = -1;
	}
}

// -------------------------------------------------------------------------
// mouse regions
// -------------------------------------------------------------------------

void SquadLoadoutMenu::CreateDestroyRegions()
{
	if ((m_fShowEquip == TRUE) && (m_fEquipRegionsCreated == FALSE) && (m_hEquipBox != -1))
	{
		DetermineBoxPositions();
		DefineRadioBoxRegions(m_hEquipBox, m_equipRegion, EquipMenuMvtCallback, EquipMenuBtnCallback);
		// travnik: attach the per-entry tooltip to each line's mouse region.
		for (UINT32 iCounter = 0; iCounter < MAX_SLD_EQUIP_STRING_COUNT; iCounter++)
		{
			SetRegionFastHelpText(&m_equipRegion[iCounter], szSquadLoadoutMenuDescText[SLD_MENU_EQUIP_RELOAD_PACKS + iCounter]);
		}
		m_fEquipRegionsCreated = TRUE;
	}
	else if (((fShowAssignmentMenu == FALSE) || (m_fShowEquip == FALSE)) && (m_fEquipRegionsCreated == TRUE))
	{
		RemoveRadioBoxRegions(m_hEquipBox, m_equipRegion, MAX_SLD_EQUIP_STRING_COUNT);
		m_fEquipRegionsCreated = FALSE;
		if (fShowAssignmentMenu)
		{
			UnHighLightBox(ghAssignmentBox);
		}
	}

	if ((m_fShowCamo == TRUE) && (m_fCamoRegionsCreated == FALSE) && (m_hCamoBox != -1))
	{
		DetermineBoxPositions();
		DefineRadioBoxRegions(m_hCamoBox, m_camoRegion, CamoMenuMvtCallback, CamoMenuBtnCallback);
		for (UINT32 iCounter = 0; iCounter < MAX_SLD_CAMO_STRING_COUNT; iCounter++)
		{
			SetRegionFastHelpText(&m_camoRegion[iCounter], szSquadLoadoutMenuDescText[SLD_MENU_CAMO_JUNGLE + iCounter]);
		}
		m_fCamoRegionsCreated = TRUE;
	}
	else if (((fShowAssignmentMenu == FALSE) || (m_fShowCamo == FALSE)) && (m_fCamoRegionsCreated == TRUE))
	{
		RemoveRadioBoxRegions(m_hCamoBox, m_camoRegion, MAX_SLD_CAMO_STRING_COUNT);
		m_fCamoRegionsCreated = FALSE;
		if (fShowAssignmentMenu)
		{
			UnHighLightBox(ghAssignmentBox);
		}
	}
}

// -------------------------------------------------------------------------
// show / hide + shading
// -------------------------------------------------------------------------

void SquadLoadoutMenu::ShowHideBoxes()
{
	if (m_fShowEquip == TRUE)
	{
		HandleShading();
		ShowBox(m_hEquipBox);
	}
	else if (IsBoxShown(m_hEquipBox))
	{
		HideBox(m_hEquipBox);
		fTeamPanelDirty = TRUE;
		fMapPanelDirty = TRUE;
		gfRenderPBInterface = TRUE;
	}

	if (m_fShowCamo == TRUE)
	{
		HandleShading();
		ShowBox(m_hCamoBox);
	}
	else if (IsBoxShown(m_hCamoBox))
	{
		HideBox(m_hCamoBox);
		fTeamPanelDirty = TRUE;
		fMapPanelDirty = TRUE;
		gfRenderPBInterface = TRUE;
	}
}

void SquadLoadoutMenu::HideBoxes()
{
	// travnik: called from the assignment-menu teardown path, where the other
	// sub-menus are hidden unconditionally.
	if (IsBoxShown(m_hEquipBox))
	{
		HideBox(m_hEquipBox);
		fTeamPanelDirty = TRUE;
		gfRenderPBInterface = TRUE;
	}
	if (IsBoxShown(m_hCamoBox))
	{
		HideBox(m_hCamoBox);
		fTeamPanelDirty = TRUE;
		gfRenderPBInterface = TRUE;
	}
}

void SquadLoadoutMenu::ForceUpdate()
{
	// travnik: mirror the other assignment sub-menus' ForceUpDateOfBox() call so
	// the open Squad Loadout box is redrawn with the rest of the menu.
	if (m_fShowEquip == TRUE)
		ForceUpDateOfBox(m_hEquipBox);
	else if (m_fShowCamo == TRUE)
		ForceUpDateOfBox(m_hCamoBox);
}

void SquadLoadoutMenu::HandleShading()
{
	// travnik: grey out "Equipment" entries that cannot act on the selection.
	if ((m_fShowEquip == TRUE) && (m_hEquipBox != -1))
	{
		// travnik: the "from packs" entry only needs a usable sector (the merc's own
		// carried ammo). The "reload magazines from sector" entry additionally needs
		// ammunition in the sector. The "top up combat load" entry needs either any
		// refillable item OR a possible gear/attachment upgrade.
		if (SquadLoadout::HasUsableSelectedMercs())
			UnShadeStringInBox(m_hEquipBox, SLD_EQUIP_RELOAD_PACKS);
		else
			ShadeStringInBox(m_hEquipBox, SLD_EQUIP_RELOAD_PACKS);

		if (SquadLoadout::SectorHasAmmoSelectedMercs())
			UnShadeStringInBox(m_hEquipBox, SLD_EQUIP_RELOAD_SECTOR);
		else
			ShadeStringInBox(m_hEquipBox, SLD_EQUIP_RELOAD_SECTOR);

		if (SquadLoadout::SectorHasRefillableItemsSelectedMercs() || SquadLoadout::SectorCanUpgradeSelectedMercs())
			UnShadeStringInBox(m_hEquipBox, SLD_EQUIP_AMMO_SECTOR);
		else
			ShadeStringInBox(m_hEquipBox, SLD_EQUIP_AMMO_SECTOR);

		// travnik: the Cancel entry is always available.
		UnShadeStringInBox(m_hEquipBox, SLD_EQUIP_CANCEL);
	}

	// travnik: grey out "Camouflage" entries without a suitable kit.
	if ((m_fShowCamo == TRUE) && (m_hCamoBox != -1))
	{
		if (SquadLoadout::CanApplyCamoTypeSelectedMercs(0))
			UnShadeStringInBox(m_hCamoBox, SLD_CAMO_JUNGLE);
		else
			ShadeStringInBox(m_hCamoBox, SLD_CAMO_JUNGLE);

		if (SquadLoadout::CanApplyCamoTypeSelectedMercs(2))
			UnShadeStringInBox(m_hCamoBox, SLD_CAMO_DESERT);
		else
			ShadeStringInBox(m_hCamoBox, SLD_CAMO_DESERT);

		if (SquadLoadout::CanApplyCamoTypeSelectedMercs(1))
			UnShadeStringInBox(m_hCamoBox, SLD_CAMO_URBAN);
		else
			ShadeStringInBox(m_hCamoBox, SLD_CAMO_URBAN);

		// travnik: "same camouflage" needs a worn camo AND a kit of that exact type.
		if (SquadLoadout::CanApplySameCamoSelectedMercs())
			UnShadeStringInBox(m_hCamoBox, SLD_CAMO_SAME);
		else
			ShadeStringInBox(m_hCamoBox, SLD_CAMO_SAME);

		// travnik: the Cancel entry is always available.
		UnShadeStringInBox(m_hCamoBox, SLD_CAMO_CANCEL);
	}
}

// -------------------------------------------------------------------------
// positioning
// -------------------------------------------------------------------------

void SquadLoadoutMenu::PositionMenus(INT16 sBaseX, INT16 sBaseY)
{
	SGPPoint pNewPoint;
	SGPRect  pDimensions;

	SGPRect assignmentSize;
	GetBoxSize(ghAssignmentBox, &assignmentSize);

	// travnik: hang the sub-menu right beside the assignment box, exactly as the
	// other assignment sub-menus do.
	pNewPoint.iX = sBaseX + assignmentSize.iRight;
	pNewPoint.iY = sBaseY;

	if ((m_fShowEquip == TRUE) && (m_hEquipBox != -1))
	{
		pNewPoint.iY += ((GetFontHeight(MAP_SCREEN_FONT) + 2) * ASSIGN_MENU_EQUIPMENT);

		SetBoxPosition(m_hEquipBox, pNewPoint);
		ResizeBoxToText(m_hEquipBox);

		// travnik: clamp to the screen bottom - on the lower roster lines (esp.
		// 640x480 / 800x600) the box would otherwise run off the bottom edge.
		GetBoxSize(m_hEquipBox, &pDimensions);
		if (pNewPoint.iY + pDimensions.iBottom > SCREEN_HEIGHT)
		{
			pNewPoint.iY = SCREEN_HEIGHT - pDimensions.iBottom;
			if (pNewPoint.iY < 0)
				pNewPoint.iY = 0;
			SetBoxPosition(m_hEquipBox, pNewPoint);
		}

		m_equipPosition.iX = pNewPoint.iX;
		m_equipPosition.iY = pNewPoint.iY;
		m_equipOrigPosition.iY = pNewPoint.iY;
		m_equipOrigPosition.iX = pNewPoint.iX;
	}

	if ((m_fShowCamo == TRUE) && (m_hCamoBox != -1))
	{
		pNewPoint.iY += ((GetFontHeight(MAP_SCREEN_FONT) + 2) * ASSIGN_MENU_CAMO);

		SetBoxPosition(m_hCamoBox, pNewPoint);
		ResizeBoxToText(m_hCamoBox);

		GetBoxSize(m_hCamoBox, &pDimensions);
		if (pNewPoint.iY + pDimensions.iBottom > SCREEN_HEIGHT)
		{
			pNewPoint.iY = SCREEN_HEIGHT - pDimensions.iBottom;
			if (pNewPoint.iY < 0)
				pNewPoint.iY = 0;
			SetBoxPosition(m_hCamoBox, pNewPoint);
		}

		m_camoPosition.iX = pNewPoint.iX;
		m_camoPosition.iY = pNewPoint.iY;
		m_camoOrigPosition.iY = pNewPoint.iY;
		m_camoOrigPosition.iX = pNewPoint.iX;
	}
}

void SquadLoadoutMenu::RestorePositions()
{
	m_equipPosition.iX = m_equipOrigPosition.iX;
	m_camoPosition.iX = m_camoOrigPosition.iX;
}

// -------------------------------------------------------------------------
// state
// -------------------------------------------------------------------------

void SquadLoadoutMenu::CloseAll()
{
	m_fShowEquip = FALSE;
	m_fShowCamo = FALSE;
}

void SquadLoadoutMenu::SetShown(BOOLEAN fShowMenu)
{
	m_fShowEquip = fShowMenu;
	m_fShowCamo = fShowMenu;
}

void SquadLoadoutMenu::OpenEquip()
{
	m_fShowEquip = TRUE;
	m_fShowCamo = FALSE;
}

void SquadLoadoutMenu::OpenCamo()
{
	m_fShowEquip = FALSE;
	m_fShowCamo = TRUE;
}

void SquadLoadoutMenu::CloseEquip() { m_fShowEquip = FALSE; }
void SquadLoadoutMenu::CloseCamo()  { m_fShowCamo = FALSE; }

// -------------------------------------------------------------------------
// mouse callbacks
// -------------------------------------------------------------------------

void SquadLoadoutMenu::EquipMenuMvtCallback(MOUSE_REGION* pRegion, INT32 iReason)
{
	INT32 iValue = MSYS_GetRegionUserData(pRegion, 0);

	if (iReason & MSYS_CALLBACK_REASON_GAIN_MOUSE)
	{
		if (GetBoxShadeFlag(g_SquadLoadoutMenu.m_hEquipBox, iValue) == FALSE)
		{
			HighLightBoxLine(g_SquadLoadoutMenu.m_hEquipBox, iValue);
		}
	}
	else if (iReason & MSYS_CALLBACK_REASON_LOST_MOUSE)
	{
		UnHighLightBox(g_SquadLoadoutMenu.m_hEquipBox);
	}
}

void SquadLoadoutMenu::CamoMenuMvtCallback(MOUSE_REGION* pRegion, INT32 iReason)
{
	INT32 iValue = MSYS_GetRegionUserData(pRegion, 0);

	if (iReason & MSYS_CALLBACK_REASON_GAIN_MOUSE)
	{
		if (GetBoxShadeFlag(g_SquadLoadoutMenu.m_hCamoBox, iValue) == FALSE)
		{
			HighLightBoxLine(g_SquadLoadoutMenu.m_hCamoBox, iValue);
		}
	}
	else if (iReason & MSYS_CALLBACK_REASON_LOST_MOUSE)
	{
		UnHighLightBox(g_SquadLoadoutMenu.m_hCamoBox);
	}
}

void SquadLoadoutMenu::EquipMenuBtnCallback(MOUSE_REGION* pRegion, INT32 iReason)
{
	INT32 iValue = MSYS_GetRegionUserData(pRegion, 0);
	UINT32 uiChanged = 0;

	if (iReason & MSYS_CALLBACK_REASON_LBUTTON_UP)
	{
		// travnik: "Cancel" returns to the assignment menu without closing it.
		if (iValue == SLD_EQUIP_CANCEL)
		{
			g_SquadLoadoutMenu.m_fShowEquip = FALSE;
			UnHighLightBox(g_SquadLoadoutMenu.m_hEquipBox);
			DetermineBoxPositions();

			fTeamPanelDirty = TRUE;
			fMapScreenBottomDirty = TRUE;
			gfRenderPBInterface = TRUE;
			return;
		}

		if (GetBoxShadeFlag(g_SquadLoadoutMenu.m_hEquipBox, iValue) == FALSE)
		{
			switch (iValue)
			{
				case(SLD_EQUIP_RELOAD_PACKS):
					uiChanged = SquadLoadout::RestockMagazinesFromPacks();
					break;
				case(SLD_EQUIP_RELOAD_SECTOR):
					uiChanged = SquadLoadout::RestockMagazinesFromSector();
					break;
				case(SLD_EQUIP_AMMO_SECTOR):
					uiChanged = SquadLoadout::RestockAmmoFromSector();
					break;
				default:
					break;
			}

			if (uiChanged > 0)
			{
				ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, szSquadLoadoutText[SLD_RESTOCK_DONE], uiChanged);
			}
			else
			{
				ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szSquadLoadoutText[SLD_RESTOCK_NOTHING]);
			}

			// travnik: close the sub-menu and the assignment menu after an action.
			g_SquadLoadoutMenu.m_fShowEquip = FALSE;
			fShowAssignmentMenu = FALSE;
			giAssignHighLine = -1;
			fTeamPanelDirty = TRUE;
			fMapScreenBottomDirty = TRUE;
			gfRenderPBInterface = TRUE;
		}
	}
}

void SquadLoadoutMenu::CamoMenuBtnCallback(MOUSE_REGION* pRegion, INT32 iReason)
{
	INT32 iValue = MSYS_GetRegionUserData(pRegion, 0);
	UINT32 uiChanged = 0;

	if (iReason & MSYS_CALLBACK_REASON_LBUTTON_UP)
	{
		// travnik: "Cancel" returns to the assignment menu without closing it.
		if (iValue == SLD_CAMO_CANCEL)
		{
			g_SquadLoadoutMenu.m_fShowCamo = FALSE;
			UnHighLightBox(g_SquadLoadoutMenu.m_hCamoBox);
			DetermineBoxPositions();

			fTeamPanelDirty = TRUE;
			fMapScreenBottomDirty = TRUE;
			gfRenderPBInterface = TRUE;
			return;
		}

		if (GetBoxShadeFlag(g_SquadLoadoutMenu.m_hCamoBox, iValue) == FALSE)
		{
			switch (iValue)
			{
				case(SLD_CAMO_JUNGLE):
					uiChanged = SquadLoadout::ApplyCamo(0);
					break;
				case(SLD_CAMO_DESERT):
					uiChanged = SquadLoadout::ApplyCamo(2);
					break;
				case(SLD_CAMO_URBAN):
					uiChanged = SquadLoadout::ApplyCamo(1);
					break;
				case(SLD_CAMO_SAME):
					uiChanged = SquadLoadout::ApplySameCamo();
					break;
				default:
					break;
			}

			if (uiChanged > 0)
			{
				ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, szSquadLoadoutText[SLD_CAMO_DONE], uiChanged);
			}
			else
			{
				ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szSquadLoadoutText[SLD_CAMO_NOTHING]);
			}

			g_SquadLoadoutMenu.m_fShowCamo = FALSE;
			fShowAssignmentMenu = FALSE;
			giAssignHighLine = -1;
			fTeamPanelDirty = TRUE;
			fMapScreenBottomDirty = TRUE;
			gfRenderPBInterface = TRUE;
		}
	}
}
