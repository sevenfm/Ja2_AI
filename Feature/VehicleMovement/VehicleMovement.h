#ifndef __VEHICLE_MOVEMENT_H
#define __VEHICLE_MOVEMENT_H

#include "types.h"

class SOLDIERTYPE;

namespace VehicleMovement
{
	// MovementCosts.xml rail metadata lifecycle (reset when MovementCosts.xml is reloaded)
	void ResetSectorRailData();
	void SetSectorRailData(UINT8 ubSector, const CHAR8* szRailEdges, INT32 sRailGridNo, const CHAR8* szRailDir);

	// Strategic movement queries
	BOOLEAN SectorHasRailEdge(UINT8 ubSector, UINT8 ubDirection);
	BOOLEAN GetSectorRailSpawn(UINT8 ubSector, INT32* psGridNo, INT8* pbDir);
	BOOLEAN IsWaterNavigableSector(UINT8 ubSector);

	// Vehicle type & soldier classification
	BOOLEAN IsRailVehicleType(UINT8 ubVehicleType);
	BOOLEAN IsWaterVehicleType(UINT8 ubVehicleType);
	BOOLEAN IsRailVehicle(const SOLDIERTYPE* pSoldier);
	BOOLEAN IsWaterVehicle(const SOLDIERTYPE* pSoldier);

	// Tactical drivability gates (enforces both ALLOW_DRIVING_VEHICLES_IN_TACTICAL and non-drivable rail types)
	BOOLEAN CanVehicleBeDrivenInTactical(INT32 iVehicleId);
	BOOLEAN CanSoldierDriveInTactical(const SOLDIERTYPE* pSoldier);

	// Unplayable / map-less ocean sector guards
	BOOLEAN IsPlayableSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ);
	BOOLEAN IsSoldierInUnplayableSectorVehicle(const SOLDIERTYPE* pSoldier);

	// Tactical placement helpers
	// Moves any non-rail vehicle or soldier occupying pRailVehicle's spawn footprint to a nearby valid tile.
	void ClearRailSpawnBlockers(SOLDIERTYPE* pRailVehicle, INT32 sTargetGridNo, UINT8 ubDirection);

	// Finds the closest valid water tile for a water vehicle when standard entry-point search fails.
	INT32 FindNearestWaterSpawnGridNo(SOLDIERTYPE* pWaterVehicle, INT32 sPreferredGridNo, UINT8* pubDirection);
}

#endif
