#ifndef __SQUAD_LOADOUT_PANEL_H
#define __SQUAD_LOADOUT_PANEL_H

#include "types.h"

// travnik: Auto-Restock + Camouflage (Squad Loadout) panel buttons.
// Adds a row of icon buttons on a strip drawn just below the detailed merc
// inventory panel on the strategic map (the same panel whose body figure is the
// camouflage drag target). The three buttons mirror the "Equipment" sub-menu:
//   [0] reload magazines from the merc's own packs,
//   [1] reload magazines from the sector/vehicles,
//   [2] restock the whole combat load from the sector/vehicles.
// The buttons always rest in their "sunken" look and momentarily flip to the
// raised look on click (standard press feedback). While an action is
// unavailable (same predicates as the sub-menu) its button is disabled: it
// shows a dimmed frame and does not react to clicks.
//
// travnik: this is a stateless-at-module-level controller (CODING_GUIDELINES.md
// §1, Tier 3): a cohesive group of functions with no per-instance object state
// and no polymorphism, so it is a namespace rather than a class. All button
// handles, images and cached visibility/enabled state live in an anonymous
// namespace in the .cpp; the actual work stays in the SquadLoadout namespace.
namespace SquadLoadoutPanel
{
	// travnik: button lifecycle, called from CreateDestroyMapInvButton() when the
	// strategic inventory panel is opened/closed.
	void CreateButtons();
	void DestroyButtons();

	// travnik: draw the strip that extends the merc panel downwards (called from
	// BltCharInvPanel after the panel image is blitted, into guiSAVEBUFFER).
	void DrawBackground();

	// travnik: per-frame enable/disable based on the SquadLoadout predicates
	// (called from MapScreenHandle before RenderButtons).
	void UpdateButtonStates();

	// travnik: TRUE only when the map screen is safe for the panel actions: no
	// modal popup/menu/item-description/help open, no text input focused, no item
	// held in the cursor, the game is not paused and time is not being compressed.
	// The buttons are hidden (and the click callbacks bail out) while this is
	// FALSE, so a restock can never mutate the merc's inventory or the sector pool
	// under an open popup/description box (OOB/UAF). Shared with the strategic
	// restock hotkey context check.
	BOOLEAN IsMapScreenInteractive();
}

#endif
