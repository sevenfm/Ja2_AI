#ifndef __JUMP_OVER_PATHING_H
#define __JUMP_OVER_PATHING_H

#include "types.h"

class SOLDIERTYPE;

namespace JumpOverPathing
{
	// World lifecycle & movement-cost compilation hooks (called from TileEngine/worlddef.cpp)
	void ResizeWorld(INT32 iWorldMax);
	void ClearAll();
	void Shutdown();
	void ClearTile(INT32 sGridNo);
	void CompileTile(INT32 sGridNo);

	// Capability evaluation for AI pathfinding, AP/BP costing, and execution.
	BOOLEAN CanSoldierJumpOver(SOLDIERTYPE* pSoldier,
		BOOLEAN fPathingForPlayer,
		UINT16 usMovementMode);

	// Fast O(1) query for a 2-tile jump A -> M -> B (caller already verified CanSoldierJumpOver).
	// Returns 0 if invalid/not a jump step, 45 for obstacle/gap/mine, or 150 for prone soldier.
	UINT8 GetJumpOverStepTravelCost(SOLDIERTYPE* pSoldier,
		INT32 sFromGridNo,
		INT32 sMidGridNo,
		INT8 bDir,
		INT8 bLevel,
		BOOLEAN fPathAroundPeople);

	// Convenience query combining capability evaluation and 2-tile jump check.
	BOOLEAN IsSoldierJumpOverStep(SOLDIERTYPE* pSoldier,
		INT32 sFromGridNo,
		INT32 sMidGridNo,
		INT8 bDir,
		INT8 bLevel,
		UINT16 usMovementMode,
		BOOLEAN fPathAroundPeople);

	// Pure tile-geometry check (independent of AI pathfinding INI toggle):
	// whether sMidGridNo is an allowed intermediate tile for a 2-tile jump at bLevel.
	// Shared with player manual Shift+Alt 2-tile jump validation in Handle UI.cpp.
	BOOLEAN CanJumpOverMidTile(INT32 sMidGridNo, INT8 bLevel);
}

#endif
