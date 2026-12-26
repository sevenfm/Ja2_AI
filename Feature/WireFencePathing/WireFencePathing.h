#ifndef FEATURE_WIRE_FENCE_PATHING_H
#define FEATURE_WIRE_FENCE_PATHING_H

#include "Types.h"

class SOLDIERTYPE;

namespace WireFencePathing
{
	void ResizeWorld(INT32 iWorldMax);
	void ClearAll();
	void Shutdown();
	void ClearTile(INT32 sGridNo);
	void CompileTile(INT32 sGridNo);

	BOOLEAN CanSoldierCutFences(
		const SOLDIERTYPE* pSoldier,
		BOOLEAN fPathingForPlayer,
		INT8 bLevel,
		UINT16 usMovementMode);

	UINT8 GetCutFenceStepTravelCost(
		const SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		BOOLEAN fCanCutFences);

	BOOLEAN CanExitCutFenceTile(
		INT32 sCurGridNo,
		INT8 bDir,
		INT8 bLevel);

	BOOLEAN IsSoldierCutFenceStep(
		const SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		UINT16 usMovementMode,
		BOOLEAN* pfIsWireFenceOnly);

	BOOLEAN IsCuttableWireFenceTile(
		INT32 sGridNo,
		INT8 bLevel);
}

#endif
