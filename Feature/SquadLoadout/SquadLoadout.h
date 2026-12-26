#ifndef __SQUAD_LOADOUT_H
#define __SQUAD_LOADOUT_H

#include "types.h"

class SOLDIERTYPE;

// travnik: Auto-Restock + Camouflage feature (one Assignment-menu entry per
// action group, applied to the currently selected mercs).
//
// The module only owns the logic; the Assignment menu, the hotkey and the XML
// loader are thin hooks elsewhere. The engine itself is reused:
//   * Tactical/Items.cpp   : ReloadGun / AutoReload / ApplyCammo / FindCamoKit
//   * Strategic/GearTemplate.cpp : the "take the better object from the sector
//     inventory pool" pattern (pInventoryPoolList + GetBetterObject_InventoryPool)
namespace SquadLoadout
{
	// travnik: master switch (Ja2_Options.ini [Squad Loadout] ENABLE_SQUAD_LOADOUT).
	BOOLEAN IsEnabled();

	// travnik: TRUE when the currently selected sector can be used as a source:
	// sector must be ours, no enemy inside, not in combat.
	BOOLEAN IsSectorUsable();

	// travnik: TRUE when at least one of the currently selected mercs could have
	// something to do for the given action; used to grey out the menu entry.
	BOOLEAN CanRestockSelectedMercs();
	BOOLEAN CanApplyCamoSelectedMercs();

	// travnik: TRUE when the selected mercs already carry camo of the given type
	// (used by the "same camo" sub-entry); type 0 = jungle, 1 = urban, 2 = desert.
	BOOLEAN HasCamoOfTypeSelectedMercs(INT32 camoType);
	BOOLEAN HasAnyCamoSelectedMercs();

	// travnik: TRUE when a camo kit of the given type is available for at least one
	// selected merc (used to grey out the individual camouflage sub-entries).
	BOOLEAN CanApplyCamoTypeSelectedMercs(INT32 camoType);

	// travnik: restock actions. Each applies to the currently selected mercs.
	// Returns the number of mercs that were actually changed.
	UINT32 RestockMagazinesFromPacks();
	UINT32 RestockMagazinesFromSector();
	UINT32 RestockAmmoFromSector();

	// travnik: camouflage actions. camoType: 0 = jungle, 1 = urban, 2 = desert.
	// UseSameCamo applies each selected merc's own current camo type.
	// Returns the number of mercs that were actually painted.
	UINT32 ApplyCamo(INT32 camoType);
	UINT32 ApplySameCamo();

	// travnik: entry point for the strategic-screen hotkey. Applies the
	// "restock ammo of selected mercs from the sector" action.
	void HotkeyRestockSelectedMercs();
}

#endif
