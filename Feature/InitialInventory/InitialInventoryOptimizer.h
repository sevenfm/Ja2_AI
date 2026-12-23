#ifndef __FEATURE_INITIAL_INVENTORY_OPTIMIZER_H__
#define __FEATURE_INITIAL_INVENTORY_OPTIMIZER_H__

#include "types.h"

class SOLDIERTYPE;

namespace InitialInventory
{
	// Re-optimizes a newly hired player merc's inventory:
	// - Equips best armor, weapons, knife, and time-of-day-appropriate face items
	//   (never equipping NVGs during daytime, sun goggles at night, or gas/scuba masks by default).
	// - Mounts loose attachments (including MOLLE/LBE pouches and helmet-mountable off-time goggles).
	// - Evaluates all legal (CPACK, BPACK) LBE combinations and packs items into active pockets only,
	//   preferring specialized pockets and minimizing/eliminating overflow.
	// - When fDropOverflowToSector is TRUE (on arrival in sector), any items that still cannot fit
	//   into any active pocket are dropped onto the ground at the merc's arrival location.
	// - When fDropOverflowToSector is FALSE (during HireMerc while IN_TRANSIT), genuine overflow
	//   is temporarily held in unused slots so nothing is lost before arrival.
	void OptimizeHiredMercInventory(SOLDIERTYPE* pSoldier, BOOLEAN fIsDayTime, BOOLEAN fDropOverflowToSector);

	// Returns TRUE if the merc is currently wearing vision goggles unsuitable for the current
	// time of day / underground light condition (respects gGameExternalOptions.smartGoggleSwitch).
	BOOLEAN HasBadVisionGoggles(SOLDIERTYPE* pSoldier);

	// Smart vision-goggle swap (Shift+N / tactical action):
	// Equips the best light-appropriate vision goggles from pockets or attachments, or unequips
	// light-inappropriate goggles into HELMETPOS/pockets. Never touches non-goggle face items
	// (gas masks, scuba masks, Extended Ear, Walkman) or reorganizes the rest of the inventory.
	void SwapVisionGoggles(SOLDIERTYPE* pSoldier);
}

#endif
