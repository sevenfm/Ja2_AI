#ifndef __WINDOW_PATHING_H
#define __WINDOW_PATHING_H

#include "types.h"

class SOLDIERTYPE;

namespace WindowPathing
{
	// World lifecycle & movement-cost compilation hooks (called from TileEngine/worlddef.cpp)
	void ResizeWorld(INT32 iWorldMax);
	void ClearAll();
	void Shutdown();
	void ClearTile(INT32 sGridNo);
	void CompileTile(INT32 sGridNo);

	// Capability evaluation for pathfinding, AP/BP costing, and execution
	BOOLEAN CanSoldierJumpWindows(SOLDIERTYPE* pSoldier,
		BOOLEAN fPathingForPlayer,
		UINT16 usMovementMode,
		BOOLEAN* pfCanJumpOpen,
		BOOLEAN* pfCanJumpIntact);

	// Fast O(1) pathfinding query for a step entering sDestGridNo in direction bDir.
	// Returns non-zero travel cost (open or intact) if jumpable, or 0 otherwise.
	UINT8 GetWindowStepTravelCost(SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		BOOLEAN fCanJumpOpen,
		BOOLEAN fCanJumpIntact,
		BOOLEAN* pfIsIntact);

	// Convenience query combining capability evaluation and edge lookup.
	BOOLEAN IsSoldierWindowStep(SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		UINT16 usMovementMode,
		BOOLEAN* pfIsIntact);

	// Turn-based full-AP hold for human AI (zombies and real-time always return TRUE).
	BOOLEAN IsWindowJumpAllowedNow(SOLDIERTYPE* pSoldier,
		BOOLEAN fIsTurnBased,
		BOOLEAN fAtStartOfMove);

	// O(1) check whether moving in ubDir from sFromGridNo crosses a jumpable window
	// (ignores soldier eligibility / INI pathfinding toggle; mirrors CheckWindow()).
	BOOLEAN HasJumpableWindowFromTile(INT32 sFromGridNo, UINT8 ubDir, BOOLEAN fAllowClosed);

	// Resolves the tile that owns the STRUCTURE_WALLNWINDOW for step (sDestGridNo, bDir),
	// or NOWHERE if invalid.
	INT32 GetWindowStructureGridNo(INT32 sDestGridNo, INT8 bDir);
}

#endif
