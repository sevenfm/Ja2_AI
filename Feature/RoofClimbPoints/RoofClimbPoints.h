#ifndef FEATURE_ROOF_CLIMB_POINTS_H
#define FEATURE_ROOF_CLIMB_POINTS_H

#include "Types.h"

class SOLDIERTYPE;

namespace RoofClimbPoints
{
	typedef BOOLEAN (*AutoBandageOccupantAllowedFn)(SOLDIERTYPE* pOccupant);

	void ClearCache(void);

	BOOLEAN AreOnSameConnectedRoof(INT32 sGridNo1, INT32 sGridNo2);

	INT32 FindClosestClimbSpot(SOLDIERTYPE* pSoldier, INT32 sStartGridNo, INT32 sRoofGridNo, BOOLEAN fClimbUp);

	INT32 FindReachableClimbSpot(SOLDIERTYPE* pSoldier, INT32 sStartGridNo, INT32 sRoofGridNo, BOOLEAN fClimbUp, INT16* psOutPathCost);

	INT16 EstimateCrossLevelPath(SOLDIERTYPE* pSoldier, INT32 sDestGridNo, INT8 bDestLevel, BOOLEAN fAddCostAfterClimbingUp, INT32* psOutClimbGridNo);

	INT32 FindClosestNearbyClimbUpSpot(SOLDIERTYPE* pSoldier);

	BOOLEAN HasAutobandageClimbPoint(INT32 sRoofGridNo, AutoBandageOccupantAllowedFn fnOccupantAllowed);
}

#endif
