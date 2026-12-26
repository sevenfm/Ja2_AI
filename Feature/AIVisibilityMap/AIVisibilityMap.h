#pragma once

#include "Types.h"

class SOLDIERTYPE;

namespace AIVisibilityMap
{
	// Clears cached geometry and visibility buffers when a sector is unloaded/reinitialized.
	void ResetWorld();

	// Marks a tile's cached geometry summary dirty (called on non-person structure or smoke changes).
	void MarkTileDirty(INT32 sGridNo);

	// Prepares (or reuses cached) 2.5D enemy visibility map for pSoldier's known opponents.
	// Returns TRUE if at least one known opponent exists and the map is ready for O(1) queries.
	BOOLEAN PrepareForSoldier(SOLDIERTYPE* pSoldier);

	// O(1) stance-matched exposure check against the currently prepared visibility map.
	// ubStance: ANIM_PRONE, ANIM_CROUCH, or ANIM_STAND.
	BOOLEAN IsSpotExposed(INT32 sSpot, INT8 bLevel, UINT8 ubStance);
}
