#ifndef __SQUAD_LOADOUT_MENU_H
#define __SQUAD_LOADOUT_MENU_H

#include "Types.h"
#include "mousesystem.h"
#include "Map Screen Interface.h"

// travnik: UI controller for the Assignment-menu "Equipment" (Auto-Restock) and
// "Camouflage" sub-menus, modelled on StrategicMilitiaCall: the controller owns
// the pop-up boxes, their mouse regions and positions, while Assignments.cpp
// keeps only thin dispatch calls. The actual restock/camo work lives in the
// SquadLoadout namespace (Feature/SquadLoadout/SquadLoadout.h).
//
// The two sub-menus are mutually exclusive; each is opened from a line of the
// assignment box and returns there on Cancel.
class SquadLoadoutMenu
{
public:
	SquadLoadoutMenu();

	// travnik: box lifecycle (called from CreateDestroyAssignmentPopUpBoxes).
	void CreateBoxes();
	void CloseBoxes();

	// travnik: mouse-region lifecycle, called every frame like the other menus.
	void CreateDestroyRegions();

	// travnik: per-frame show/hide and shading.
	void ShowHideBoxes();
	void HideBoxes();
	void ForceUpdate();
	void HandleShading();

	// travnik: reposition beside the assignment box (called from
	// DetermineBoxPositions) and restore the stored X on menu teardown.
	void PositionMenus(INT16 sBaseX, INT16 sBaseY);
	void RestorePositions();

	// travnik: reset both flags (menu closed / screen exit).
	void CloseAll();
	void SetShown(BOOLEAN fShowMenu);

	// travnik: open/close one sub-menu.
	void OpenEquip();
	void OpenCamo();
	void CloseEquip();
	void CloseCamo();

	// travnik: state queries used by the parent menu / map screen.
	BOOLEAN IsEquipShown() const { return m_fShowEquip; }
	BOOLEAN IsCamoShown() const { return m_fShowCamo; }
	BOOLEAN IsAnyShown() const { return (BOOLEAN)(m_fShowEquip || m_fShowCamo); }
	INT32   GetEquipBoxID() const { return m_hEquipBox; }
	INT32   GetCamoBoxID() const { return m_hCamoBox; }

	// travnik: mouse callbacks (passed to DefineRadioBoxRegions). Static so they
	// can be used as plain MOUSE_CALLBACK function pointers; they act on the
	// single g_SquadLoadoutMenu instance.
	static void EquipMenuMvtCallback(MOUSE_REGION* pRegion, INT32 iReason);
	static void EquipMenuBtnCallback(MOUSE_REGION* pRegion, INT32 iReason);
	static void CamoMenuMvtCallback(MOUSE_REGION* pRegion, INT32 iReason);
	static void CamoMenuBtnCallback(MOUSE_REGION* pRegion, INT32 iReason);

private:
	// travnik: shared pop-up box builder for both sub-menus.
	void CreateMenuBox(INT32* pBox, SGPPoint* pPosition, SGPPoint* pOrigPosition, INT32 iLineOffset, INT32 iStringStart, INT32 iStringCount);

	INT32 m_hEquipBox;
	INT32 m_hCamoBox;
	BOOLEAN m_fShowEquip;
	BOOLEAN m_fShowCamo;
	// travnik: whether the sub-menu mouse regions are currently defined (per
	// instance instead of function-local statics).
	BOOLEAN m_fEquipRegionsCreated;
	BOOLEAN m_fCamoRegionsCreated;

	SGPPoint m_equipPosition;
	SGPPoint m_equipOrigPosition;
	SGPPoint m_camoPosition;
	SGPPoint m_camoOrigPosition;

	MOUSE_REGION m_equipRegion[MAX_SLD_EQUIP_STRING_COUNT];
	MOUSE_REGION m_camoRegion[MAX_SLD_CAMO_STRING_COUNT];
};

// travnik: single global controller instance (mirrors g_StrategicMilitiaCall).
extern SquadLoadoutMenu g_SquadLoadoutMenu;

#endif
