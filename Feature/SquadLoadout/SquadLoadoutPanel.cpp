// travnik: Auto-Restock + Camouflage (Squad Loadout) panel buttons.
// Owns the three icon buttons shown on the strip drawn just below the detailed
// merc inventory panel on the strategic map. See SquadLoadoutPanel.h for the
// design; the actual work is delegated to the SquadLoadout namespace.

#include "Feature/SquadLoadout/SquadLoadoutPanel.h"
#include "Feature/SquadLoadout/SquadLoadout.h"

#include "Button System.h"
#include "vobject.h"
#include "vsurface.h"
#include "mousesystem.h"
#include "message.h"
#include "Text.h"
#include "local.h"
#include "sysutil.h"
#include "himage.h"
#include "Interface Items.h"
#include "Game Clock.h"
#include "PreBattle Interface.h"
#include "Map Screen Interface.h"
#include "input.h"
#include "video.h"
#include "FileMan.h"
#include "Overhead.h"
#include "Soldier Control.h"
#include "Soldier macros.h"
#include "Map Screen Interface Map.h"

// travnik: map-screen panel geometry (defined in mapscreen.cpp).
extern int PLAYER_INFO_X;
extern int PLAYER_INFO_Y;

// travnik: the loaded map inventory panel image (MAPINV_*.sti), so the strip can
// be placed below the ACTUAL panel height instead of a hardcoded constant (the
// Data-User +AI image is 493 tall, not 490).
extern UINT32 guiMAPINV;

// travnik: selected map-screen character and per-slot validity (drives the
// "is this a vehicle?" check so the strip is not drawn under a vehicle).
extern INT8 bSelectedInfoChar;
extern MapScreenCharacterSt gCharactersList[];

// travnik: bottom-panel dirty flag - set when the strip must be erased because the
// inventory panel closed without a full team-panel redraw.
extern BOOLEAN fMapScreenBottomDirty;

// travnik: team-panel dirty flag - set after (re)creating the strip so the next
// frame's BltCharInvPanel()/DrawBackground() paints it.
extern BOOLEAN fTeamPanelDirty;

// travnik: is the strategic inventory panel currently open? The strip only exists
// while it is (UpdateButtonStates runs every frame).
extern BOOLEAN fShowInventoryFlag;

namespace
{
	// travnik: fallback height of the merc inventory panel image (MAPINV_*.sti
	// sub-image used for soldiers) when the actual object is not loaded yet.
	const INT16 PANEL_IMAGE_HEIGHT_FALLBACK = 490;

	// travnik: width of the merc inventory panel.
	const INT16 PANEL_IMAGE_WIDTH = 261;

	// travnik: sub-image index of the map inventory panel used for soldiers (the
	// same index BltCharInvPanel passes to Blt8BPPDataTo16BPPBufferTransparent).
	const INT16 PANEL_SUBIMAGE_SOLDIER = 1;

	// travnik: geometry of the extension strip and the icon buttons on it.
	const INT16 STRIP_HEIGHT = 32;
	const INT16 BUTTON_ICON_SIZE = 28;
	const INT16 BUTTON_SPACING = 4;

	// travnik: button icon files (built by tools/make_squadloadout_icons.py).
	// Both are indexed ETRLE STI with sub-images ordered [raised, sunken, grayed].
	// (char[], not const char*, because LoadButtonImage() takes a legacy STR8.)
	char BUTTON_IMAGE_RELOAD[] = "INTERFACE\\SquadLoadout_Reload.sti";
	char BUTTON_IMAGE_RELOAD_ALL[] = "INTERFACE\\SquadLoadout_ReloadAll.sti";

	// travnik: sub-image order inside the icon STIs.
	const INT16 BUTTON_ICON_RAISED = 0;	// raised bevel (shown while held)
	const INT16 BUTTON_ICON_SUNKEN = 1;	// sunken bevel (resting look)
	const INT16 BUTTON_ICON_GRAYED = 2;	// dimmed sunken (disabled)

	// travnik: icon file per button (reload from packs / from sector share the
	// plain reload icon; restock combat load uses the "all reload" icon).
	char* const BUTTON_IMAGE_FILES[3] =
	{
		BUTTON_IMAGE_RELOAD,
		BUTTON_IMAGE_RELOAD,
		BUTTON_IMAGE_RELOAD_ALL
	};

	// travnik: interior color of the merc panel, used to fill the strip so it
	// reads as an extension of the panel.
	const UINT8 STRIP_RED = 24;
	const UINT8 STRIP_GREEN = 16;
	const UINT8 STRIP_BLUE = 8;

	// travnik: the three actions, in button order.
	enum
	{
		PANEL_BTN_RELOAD_PACKS = 0,
		PANEL_BTN_RELOAD_SECTOR,
		PANEL_BTN_RESTOCK_AMMO,

		PANEL_BTN_COUNT
	};

	// travnik: module-private state (Tier 3 - no per-instance object state).
	// NOTE: hButton/hButtonImage MUST start at -1 (no button), not 0: index 0 is a
	// VALID Button System handle owned by other map/interface code, so a 0 default
	// would let a failed CreateButtons() (missing .sti / LoadButtonImage() error)
	// later RemoveButton(0)/UnloadButtonImage(0) and destroy someone else's button.
	BOOLEAN fCreated = FALSE;
	INT32 hButton[PANEL_BTN_COUNT] = { -1, -1, -1 };
	INT32 hButtonImage[PANEL_BTN_COUNT] = { -1, -1, -1 };
	// travnik: last applied enabled state, so UpdateButtonStates() does not mark
	// the buttons dirty on every frame.
	BOOLEAN fEnabled[PANEL_BTN_COUNT];
	// travnik: last applied visibility state, so the modal popup/description
	// guard does not touch the buttons on every frame.
	BOOLEAN fShown = FALSE;
	// travnik: previous "selected merc is restockable" state, so the per-frame
	// reconcile only (re)creates the strip on the rising edge (soldier after a
	// vehicle) instead of retrying CreateButtons() every frame.
	BOOLEAN fRestockablePrev = FALSE;

	// travnik: actual height of the soldier inventory panel sub-image, read from
	// the loaded MAPINV object (Data-User +AI uses 493, vanilla 490). Falls back to
	// the vanilla constant if the object is not available.
	INT16 PanelHeight()
	{
		HVOBJECT hPanel = NULL;
		if (GetVideoObject(&hPanel, guiMAPINV) && hPanel != NULL &&
			hPanel->pETRLEObject != NULL && hPanel->usNumberOfObjects > PANEL_SUBIMAGE_SOLDIER)
		{
			return (INT16)hPanel->pETRLEObject[PANEL_SUBIMAGE_SOLDIER].usHeight;
		}

		return PANEL_IMAGE_HEIGHT_FALLBACK;
	}

	// travnik: top Y of the strip (just below the merc panel). Returns -1 when the
	// screen has no room below the panel (e.g. 800x600), so the buttons are simply
	// not created there rather than overlapping the panel's pockets.
	INT16 ComputeStripY()
	{
		// travnik: hang the strip directly below the panel (its real height, not a
		// hardcoded 490 - the +AI Data-User image is 493 tall). The bottom message
		// bar is hidden while the inventory panel is open for every resolution
		// except the very large ones (> 1280x720, see
		// RenderMapScreenInterfaceBottom), so only reserve its 121px there.
		const INT16 panelBottom = (INT16)(PLAYER_INFO_Y + PanelHeight());
		const INT16 maxY = (iResolution > _1280x720)
			? (INT16)(SCREEN_HEIGHT - 121 - STRIP_HEIGHT)
			: (INT16)(SCREEN_HEIGHT - STRIP_HEIGHT);

		// travnik: no room below the panel (800x600, where the panel nearly fills
		// the screen) - report "no strip" so the buttons are not created on top of
		// the panel's pockets.
		if (panelBottom > maxY)
			return -1;

		return panelBottom;
	}

	// travnik: TRUE when the selected merc is a soldier that can be restocked (not
	// a vehicle, robot or EPC). Guards the strip against being drawn under a
	// vehicle's trunk, including when the panel is switched from a soldier to a
	// vehicle while it stays open (CreateButtons is not re-invoked in that case).
	BOOLEAN IsSelectedMercRestockable()
	{
		if (bSelectedInfoChar < 0 || !gCharactersList[bSelectedInfoChar].fValid)
			return FALSE;

		SOLDIERTYPE* pSel = MercPtrs[gCharactersList[bSelectedInfoChar].usSolID];
		if (pSel == NULL)
			return FALSE;

		return (BOOLEAN)(!((pSel->flags.uiStatusFlags & SOLDIER_VEHICLE) || AM_A_ROBOT(pSel) || AM_AN_EPC(pSel)));
	}

	// travnik: enable/disable one button, marking it dirty only when the state
	// actually changes.
	void SetButtonEnabled(INT32 index, BOOLEAN fEnable)
	{
		if (hButton[index] < 0)
			return;

		// travnik: only touch the button (and its dirty flag) when the state really
		// changes, so the per-frame update does not force a redraw every frame.
		if (fEnabled[index] == fEnable)
			return;

		fEnabled[index] = fEnable;

		if (fEnable)
			EnableButton(hButton[index]);
		else
			DisableButton(hButton[index]);
	}

	// travnik: button click callbacks (plain functions so they fit the function
	// pointer expected by QuickCreateButton).
	void ReloadFromPacksCallback(_GUI_BUTTON* btn, INT32 reason)
	{
		// travnik: defense-in-depth - never run the action while a modal popup /
		// description box / held-item cursor is active (the buttons are hidden then,
		// but a click that started before the modal opened could still land here).
		if (!SquadLoadoutPanel::IsMapScreenInteractive())
			return;

		if (reason & MSYS_CALLBACK_REASON_LBUTTON_UP)
			SquadLoadout::ReportRestock(SquadLoadout::RestockMagazinesFromPacks());
	}

	void ReloadFromSectorCallback(_GUI_BUTTON* btn, INT32 reason)
	{
		if (!SquadLoadoutPanel::IsMapScreenInteractive())
			return;

		if (reason & MSYS_CALLBACK_REASON_LBUTTON_UP)
			SquadLoadout::ReportRestock(SquadLoadout::RestockMagazinesFromSector());
	}

	void RestockAmmoCallback(_GUI_BUTTON* btn, INT32 reason)
	{
		if (!SquadLoadoutPanel::IsMapScreenInteractive())
			return;

		if (reason & MSYS_CALLBACK_REASON_LBUTTON_UP)
			SquadLoadout::ReportRestock(SquadLoadout::RestockAmmoFromSector());
	}
}

// travnik: shared "is the strategic map screen safe for a restock right now?"
// check. Mirrors the modal guards already used by the strategic restock hotkey
// (GetMapKeyboardInput): a restock mutates the merc's inventory and the live
// sector-inventory pool, so it must not run while a popup, item-description box,
// key-ring, assignment/contract menu, help screen or text input is up, while an
// item is held in the cursor, while paused or while time is being compressed.
BOOLEAN SquadLoadoutPanel::IsMapScreenInteractive()
{
	return (BOOLEAN)(
		!gfPauseDueToPlayerGamePause &&
		!IsMapScreenHelpTextUp() &&
		!fShowAssignmentMenu &&
		!fShowContractMenu &&
		!fLockOutMapScreenInterface &&
		!gfPreBattleInterfaceActive &&
		gpItemPointer == NULL &&
		!InSectorStackPopup() &&
		!InItemStackPopup() &&
		!InItemDescriptionBox() &&
		!InKeyRingPopup() &&
		!StringInputHasFocus() &&
		!IsTimeBeingCompressed());
}

void SquadLoadoutPanel::CreateButtons()
{
	if (fCreated)
		return;

	// travnik: defense-in-depth - guarantee "no button" sentinels before (re)creating.
	// A 0 handle is a valid Button System slot owned by other map/interface code, so
	// leaving it set on a partial/failed load would let DestroyButtons() remove it.
	for (INT32 i = 0; i < PANEL_BTN_COUNT; ++i)
	{
		hButton[i] = -1;
		hButtonImage[i] = -1;
	}

	// travnik: no buttons while the feature is switched off.
	if (!SquadLoadout::IsEnabled())
		return;

	// travnik: a vehicle inventory has no restock actions (all three buttons would
	// always be disabled), so do not draw the strip under a vehicle's trunk.
	if (!IsSelectedMercRestockable())
		return;

	const INT16 stripY = ComputeStripY();
	if (stripY < 0)
		return;

	// travnik: graceful degradation (CODING_GUIDELINES.md §8) - the icon STIs are
	// new assets a user may not have (an old Data-User install). Bail out cleanly
	// before drawing anything if none of them is present, so no empty strip and no
	// per-frame availability probing is left behind.
	BOOLEAN fAnyIconPresent = FALSE;
	for (INT32 i = 0; i < PANEL_BTN_COUNT; ++i)
	{
		if (FileExists(BUTTON_IMAGE_FILES[i]))
		{
			fAnyIconPresent = TRUE;
			break;
		}
	}
	if (!fAnyIconPresent)
		return;

	const INT16 buttonY = (INT16)(stripY + (STRIP_HEIGHT - BUTTON_ICON_SIZE) / 2);
	const INT16 totalWidth = (INT16)(PANEL_BTN_COUNT * BUTTON_ICON_SIZE + (PANEL_BTN_COUNT - 1) * BUTTON_SPACING);
	const INT16 startX = (INT16)(PLAYER_INFO_X + (PANEL_IMAGE_WIDTH - totalWidth) / 2);

	GUI_CALLBACK callbacks[PANEL_BTN_COUNT] =
	{
		(GUI_CALLBACK)ReloadFromPacksCallback,
		(GUI_CALLBACK)ReloadFromSectorCallback,
		(GUI_CALLBACK)RestockAmmoCallback
	};

	for (INT32 i = 0; i < PANEL_BTN_COUNT; ++i)
	{
		// travnik: skip a button whose icon file is missing rather than letting
		// LoadButtonImage() fail - the other buttons still work.
		if (!FileExists(BUTTON_IMAGE_FILES[i]))
			continue;

		// travnik: buttons 1 and 2 share the same icon file - load it from disk
		// once and duplicate the already-loaded image for the second button
		// (UseLoadedButtonImage clones the vobject instead of re-reading the file).
		INT32 reuseImage = -1;
		for (INT32 j = 0; j < i; ++j)
		{
			if (hButtonImage[j] >= 0 && BUTTON_IMAGE_FILES[j] == BUTTON_IMAGE_FILES[i])
			{
				reuseImage = hButtonImage[j];
				break;
			}
		}

		if (reuseImage >= 0)
		{
			// travnik: UseLoadedButtonImage(image, grayed, offNormal, offHilite, onNormal, onHilite).
			hButtonImage[i] = UseLoadedButtonImage(reuseImage,
				BUTTON_ICON_GRAYED, BUTTON_ICON_SUNKEN, -1, BUTTON_ICON_RAISED, -1);
		}
		else
		{
			// travnik: LoadButtonImage(file, grayed, offNormal, offHilite, onNormal, onHilite).
			// Resting image = sunken bevel, held image = raised bevel (press
			// feedback), grayed image = dimmed sunken (disabled state).
			hButtonImage[i] = LoadButtonImage(BUTTON_IMAGE_FILES[i],
				BUTTON_ICON_GRAYED, BUTTON_ICON_SUNKEN, -1, BUTTON_ICON_RAISED, -1);
		}
		if (hButtonImage[i] < 0)
			continue;

		// travnik: DEFAULT_MOVE_CALLBACK gives the standard press feedback (the
		// button shows its "on" image while held); the click callback fires on
		// the left-button release. Priority is MSYS_PRIORITY_HIGHEST - 1, the same
		// as the map inventory "Done" button, so modal popups / item-description
		// boxes / the held-item cursor (higher priorities) stay on top and receive
		// their clicks.
		hButton[i] = QuickCreateButton(hButtonImage[i],
			(INT16)(startX + i * (BUTTON_ICON_SIZE + BUTTON_SPACING)), buttonY,
			BUTTON_NO_TOGGLE, MSYS_PRIORITY_HIGHEST - 1,
			(GUI_CALLBACK)DEFAULT_MOVE_CALLBACK, callbacks[i]);

		if (hButton[i] < 0)
		{
			// travnik: the image loaded but the button slot failed - unload it so
			// the image slot is not leaked.
			UnloadButtonImage(hButtonImage[i]);
			hButtonImage[i] = -1;
			continue;
		}

		// travnik: reuse the already localized "Equipment" sub-menu tooltips and
		// keep them visible even while the button is greyed out.
		SetButtonFastHelpText(hButton[i], szSquadLoadoutMenuDescText[SLD_MENU_EQUIP_RELOAD_PACKS + i]);
		AllowDisabledButtonFastHelp(hButton[i], TRUE);

		// travnik: QuickCreateButton() leaves the button enabled; remember that
		// so the first UpdateButtonStates() correctly disables it when needed.
		fEnabled[i] = TRUE;
	}

	// travnik: only claim the strip is live when at least one button was created,
	// so a partial/failed load never draws an empty strip or runs the probes.
	// (If every button failed, any loaded image was already unloaded above, so
	// this just resets the state without depending on fCreated.)
	if (hButton[PANEL_BTN_RELOAD_PACKS] < 0 &&
		hButton[PANEL_BTN_RELOAD_SECTOR] < 0 &&
		hButton[PANEL_BTN_RESTOCK_AMMO] < 0)
	{
		for (INT32 i = 0; i < PANEL_BTN_COUNT; ++i)
		{
			if (hButtonImage[i] >= 0)
			{
				UnloadButtonImage(hButtonImage[i]);
				hButtonImage[i] = -1;
			}
			fEnabled[i] = FALSE;
		}
		return;
	}

	// travnik: the buttons start shown; UpdateButtonStates() hides them while a
	// modal popup/description/held-item state is active.
	fShown = TRUE;
	fRestockablePrev = TRUE;

	fCreated = TRUE;
}

void SquadLoadoutPanel::DestroyButtons()
{
	if (!fCreated)
		return;

	for (INT32 i = 0; i < PANEL_BTN_COUNT; ++i)
	{
		if (hButton[i] >= 0)
		{
			RemoveButton(hButton[i]);
			hButton[i] = -1;
		}
		if (hButtonImage[i] >= 0)
		{
			UnloadButtonImage(hButtonImage[i]);
			hButtonImage[i] = -1;
		}
		fEnabled[i] = FALSE;
	}

	fShown = FALSE;
	fCreated = FALSE;
	fRestockablePrev = FALSE;

	// travnik: the strip lives on the save buffer below the merc panel. For every
	// resolution up to 1280x720 the bottom interface is NOT redrawn while the
	// inventory panel is open, so the strip occupies that area; when the panel
	// closes via a path that does not redraw the bottom interface (e.g.
	// ChangeSelectedInfoChar / CheckForInventoryModeCancellation) the strip would
	// stay painted. Force the bottom panel to redraw and erase it. Above 1280x720
	// the bottom panel is always drawn and the strip sits just above it, so no
	// forced redraw is needed.
	if (iResolution <= _1280x720)
		fMapScreenBottomDirty = TRUE;
}

void SquadLoadoutPanel::DrawBackground()
{
	// travnik: BltCharInvPanel() calls this only while the strategic inventory panel
	// is open. Paint the band below the panel UNCONDITIONALLY, so it never keeps a
	// stale strip when the panel is switched between a soldier and a vehicle while
	// it stays open:
	//   * restockable soldier with buttons -> the brown strip (panel extension),
	//   * vehicle / robot / EPC / no buttons -> the map-screen left-column
	//     background (erase).
	// The inventory panel image (490/493 tall) does not reach this band, and the map
	// starts to the right of the panel column (MAP_VIEW_START_X), so nothing else
	// repaints it. The erase color matches the map screen's left-column fill
	// (RGB_NEAR_BLACK = FROMRGB(0,0,1) in mapscreen.cpp).
	if (!SquadLoadout::IsEnabled())
		return;

	const INT16 stripY = ComputeStripY();
	if (stripY < 0)
		return;

	const BOOLEAN fShowStrip = (fCreated && IsSelectedMercRestockable()) ? TRUE : FALSE;
	const UINT16 color = fShowStrip
		? Get16BPPColor(FROMRGB(STRIP_RED, STRIP_GREEN, STRIP_BLUE))
		: Get16BPPColor(FROMRGB(0, 0, 1));

	ColorFillVideoSurfaceArea(guiSAVEBUFFER,
		PLAYER_INFO_X, stripY, PLAYER_INFO_X + PANEL_IMAGE_WIDTH, stripY + STRIP_HEIGHT,
		color);
}

void SquadLoadoutPanel::UpdateButtonStates()
{
	// travnik: the strip only exists while the strategic inventory panel is open.
	if (!fShowInventoryFlag)
	{
		if (fCreated)
			DestroyButtons();
		return;
	}

	// travnik: reconcile visibility with the selected merc. If the panel was
	// switched from a soldier to a vehicle/robot/EPC while it stays open, the
	// strip must be torn down (CreateButtons is only called on open). Conversely,
	// if it becomes restockable again while still open, create the buttons - but
	// only on the rising edge, so a missing-asset CreateButtons() failure is not
	// retried every frame.
	const BOOLEAN fRestockable = IsSelectedMercRestockable();

	if (fCreated && !fRestockable)
	{
		DestroyButtons();
		return;
	}

	if (!fCreated)
	{
		if (fRestockable && !fRestockablePrev)
		{
			CreateButtons();
			// travnik: BltCharInvPanel()/DrawBackground() already ran earlier this
			// frame (with fCreated still FALSE), so without re-dirtying the team
			// panel the strip would never be painted (buttons on a bare background).
			// Dirty it so the next frame redraws the strip behind the new buttons.
			if (fCreated)
				fTeamPanelDirty = TRUE;
		}
		fRestockablePrev = fRestockable;
		if (!fCreated)
			return;
	}

	// travnik: hide the whole strip while a modal popup / item-description box /
	// key-ring / menu / held-item cursor is active, so the buttons can never be
	// clicked on top of them (which would mutate the merc's inventory or the live
	// sector pool under an open window - OOB/UAF). Showing/hiding is only applied
	// on an actual change so the per-frame update does not churn the buttons.
	//
	// Note: HideButton() alone does NOT stop clicks here - AllowDisabledButtonFastHelp()
	// set MSYS_ALLOW_DISABLED_FASTHELP on the region, and the mouse hit-test
	// (mousesystem.cpp) treats that flag like MSYS_REGION_ENABLED. So a hidden button
	// (priority MSYS_PRIORITY_HIGHEST - 1) would still be picked as the current
	// region and SHADOW a modal drawn over the same area - e.g. the map
	// item-description box (MSYS_PRIORITY_HIGHEST - 2) or the item-stack popup
	// (MSYS_PRIORITY_HIGH), swallowing their clicks. We therefore disable the button
	// AND clear the fast-help flag while hidden, restoring it on show so a greyed
	// button still shows its tooltip.
	const BOOLEAN fInteractive = IsMapScreenInteractive();

	if (fInteractive != fShown)
	{
		for (INT32 i = 0; i < PANEL_BTN_COUNT; ++i)
		{
			if (hButton[i] < 0)
				continue;

			GUI_BUTTON *pButton = GetButtonPtr(hButton[i]);
			if (pButton == NULL)
				continue;

			if (fInteractive)
			{
				ShowButton(hButton[i]);
				MSYS_AllowDisabledRegionFastHelp(&pButton->Area, TRUE);
			}
			else
			{
				SetButtonEnabled(i, FALSE);
				HideButton(hButton[i]);
				MSYS_AllowDisabledRegionFastHelp(&pButton->Area, FALSE);
			}
		}
		fShown = fInteractive;
	}

	// travnik: while hidden the buttons stay disabled (see above); the
	// enable/disable pass only runs when shown.
	if (!fInteractive)
		return;

	// travnik: availability uses the strict "would the action actually change
	// something?" probes, so a button is greyed out (and non-clickable) exactly
	// when clicking it would only report "nothing to restock".
	SetButtonEnabled(PANEL_BTN_RELOAD_PACKS, SquadLoadout::CanRestockMagazinesFromPacksSelectedMercs());
	SetButtonEnabled(PANEL_BTN_RELOAD_SECTOR, SquadLoadout::CanRestockMagazinesFromSectorSelectedMercs());
	SetButtonEnabled(PANEL_BTN_RESTOCK_AMMO, SquadLoadout::CanRestockAmmoFromSectorSelectedMercs());
}
