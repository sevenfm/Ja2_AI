#ifndef __SQUAD_LOADOUT_H
#define __SQUAD_LOADOUT_H

#include "types.h"

class SOLDIERTYPE;

// travnik: Auto-Restock + Camouflage feature (one Assignment-menu entry per
// action group, applied to the currently selected mercs).
//
// The module only owns the logic; the Assignment menu, the hotkey and the XML
// loader are thin hooks elsewhere. The engine is reused where it fits:
//   * Tactical/Items.cpp : ApplyCammo() for actually painting camouflage; the
//     reload path mirrors ReloadGun()'s rules in FinalizeGunReload() rather than
//     calling it (the module drives many guns/slots itself).
//   * Strategic/GearTemplate.cpp : the "take the better object from the sector
//     inventory pool" idea, re-implemented here as FindBestUpgradeInstance() /
//     FindBetterPoolObject() over the SourceList (sector + vehicles).
// All access to the sector-inventory panel internals goes through the
// SquadLoadoutPool adapter (SquadLoadoutPool.h), and the sub-menu UI lives in
// SquadLoadoutMenu.h, so this file stays free of both.
namespace SquadLoadout
{
	// travnik: master switch (Ja2_Options.ini [Squad Loadout] ENABLE_SQUAD_LOADOUT).
	BOOLEAN IsEnabled();

	// travnik: force the cached availability flags to be recomputed. Call after any
	// change the cheap selection signature cannot see (save load / new game, manual
	// sector-inventory edits, combat start, camo applied, etc.).
	void InvalidateQueryCache();

	// travnik: TRUE when at least one selected merc stands in a usable sector
	// (ours, no enemy, not in combat). Used by the "from packs" entry, which only
	// needs the merc's own carried ammo, not any sector content.
	BOOLEAN HasUsableSelectedMercs();

	// travnik: TRUE when a usable sector holds at least one enabled refillable item
	// (ammo/grenades/kits/camo). Used by the sector entries so they stay available
	// even when the sector has no ammunition at all.
	BOOLEAN SectorHasRefillableItemsSelectedMercs();

	// travnik: TRUE when a usable sector holds ammunition. Used only by the
	// "reload magazines from sector" entry (which cannot do anything without ammo).
	BOOLEAN SectorHasAmmoSelectedMercs();

	// travnik: TRUE when the "top up combat load" action could upgrade at least one
	// selected merc's worn gear/attachments from a usable sector, even when that
	// sector holds no ammo/grenades/kits. Keeps the entry from being greyed out.
	BOOLEAN SectorCanUpgradeSelectedMercs();

	// travnik: TRUE when at least one selected merc wears camo AND carries a kit of
	// that exact type, so the "same camouflage" action would actually do something.
	BOOLEAN CanApplySameCamoSelectedMercs();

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
