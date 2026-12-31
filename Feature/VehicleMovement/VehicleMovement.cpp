#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "Feature/VehicleMovement/VehicleMovement.h"
#include "Feature/VehicleMovement/VehicleMovementCore.h"

#include "Assignments.h"
#include "Campaign Types.h"
#include "GameSettings.h"
#include "Isometric Utils.h"
#include "Map Screen Helicopter.h"
#include "Map Screen Interface Map.h"
#include "Overhead.h"
#include "Soldier Add.h"
#include "Soldier Control.h"
#include "Soldier Create.h"
#include "strategic.h"
#include "Vehicles.h"
#include "Animation Control.h"
#include "Animation Data.h"
#include "strategicmap.h"
#include "structure.h"
#include "worlddef.h"
#include "worldman.h"

extern BOOLEAN sBadSectorsList[WORLD_MAP_X][WORLD_MAP_X];
extern BOOLEAN InternalOkayToAddStructureToWorld(INT32 sBaseGridNo, INT8 bLevel, DB_STRUCTURE_REF * pDBStructureRef, INT16 sExclusionID, BOOLEAN fIgnorePeople, BOOLEAN fAddingForReal, INT16 sSoldierID);

namespace VehicleMovement
{
	namespace
	{
		std::array<uint8_t, 256> gSectorRailMask = {};
		std::array<int32_t, 256> gSectorRailGridNo = {};
		std::array<int8_t, 256>  gSectorRailDir = {};
		bool gSectorRailInitialized = false;

		void EnsureInitialized()
		{
			if (!gSectorRailInitialized)
			{
				gSectorRailMask.fill(0);
				gSectorRailGridNo.fill(NOWHERE);
				gSectorRailDir.fill(-1);
				gSectorRailInitialized = true;
			}
		}

		bool CollectFootprintTiles(SOLDIERTYPE* pSoldier, INT32 sBaseGridNo, UINT8 ubDirection, std::vector<INT32>& outTiles)
		{
			outTiles.clear();
			if (pSoldier == nullptr || TileIsOutOfBounds(sBaseGridNo))
			{
				return false;
			}

			outTiles.push_back(sBaseGridNo);

			if ((pSoldier->flags.uiStatusFlags & SOLDIER_MULTITILE) != 0)
			{
				const UINT16 usAnimSurface = DetermineSoldierAnimationSurface(pSoldier, STANDING);
				STRUCTURE_FILE_REF* pStructureFileRef = GetAnimationStructureRef(pSoldier->ubID, usAnimSurface, STANDING);
				if (pStructureFileRef != nullptr)
				{
					const UINT8 ubDirIndex = static_cast<UINT8>(ubDirection % NUM_WORLD_DIRECTIONS);
					const DB_STRUCTURE_REF* pDBStructRef = &(pStructureFileRef->pDBStructureRef[ubDirIndex]);
					if (pDBStructRef->pDBStructure != nullptr && pDBStructRef->ppTile != nullptr)
					{
						const UINT8 ubNumTiles = pDBStructRef->pDBStructure->ubNumberOfTiles;
						for (UINT8 i = 0; i < ubNumTiles; ++i)
						{
							if (pDBStructRef->ppTile[i] != nullptr)
							{
								const INT32 sTile = sBaseGridNo + pDBStructRef->ppTile[i]->sPosRelToBase;
								if (!TileIsOutOfBounds(sTile) &&
									std::find(outTiles.begin(), outTiles.end(), sTile) == outTiles.end())
								{
									outTiles.push_back(sTile);
								}
							}
						}
					}
				}
			}

			return true;
		}

		bool TileOverlapsList(const std::vector<INT32>& a, const std::vector<INT32>& b)
		{
			for (INT32 tile : a)
			{
				if (std::find(b.begin(), b.end(), tile) != b.end())
				{
					return true;
				}
			}
			return false;
		}

		bool IsAllWaterFootprint(SOLDIERTYPE* pWaterVehicle, INT32 sBaseGridNo, UINT8 ubDirection)
		{
			if (!Water(sBaseGridNo, 0))
			{
				return false;
			}
			std::vector<INT32> tiles;
			if (!CollectFootprintTiles(pWaterVehicle, sBaseGridNo, ubDirection, tiles))
			{
				return false;
			}
			for (INT32 tile : tiles)
			{
				if (!GridNoOnVisibleWorldTile(tile) || !Water(tile, 0))
				{
					return false;
				}
			}
			return true;
		}

		INT32 FindRelocationTileAvoiding(SOLDIERTYPE* pBlocker, INT32 sOriginGridNo, const std::vector<INT32>& forbiddenTiles, UINT8* pubBestDir)
		{
			const int kMaxRadius = 14;
			INT32 sBestGridNo = NOWHERE;
			INT32 iBestDist = 999999;
			UINT8 ubBestDir = pBlocker->ubDirection;

			const INT32 originX = sOriginGridNo % WORLD_COLS;
			const INT32 originY = sOriginGridNo / WORLD_COLS;
			const bool isMultitile = (pBlocker->flags.uiStatusFlags & SOLDIER_MULTITILE) != 0;

			std::vector<INT32> candTiles;
			candTiles.reserve(16);

			for (int dy = -kMaxRadius; dy <= kMaxRadius; ++dy)
			{
				const INT32 y = originY + dy;
				if (y < 0 || y >= WORLD_ROWS)
				{
					continue;
				}
				for (int dx = -kMaxRadius; dx <= kMaxRadius; ++dx)
				{
					const INT32 x = originX + dx;
					if (x < 0 || x >= WORLD_COLS)
					{
						continue;
					}
					const INT32 sCand = y * WORLD_COLS + x;
					if (TileIsOutOfBounds(sCand) || !GridNoOnVisibleWorldTile(sCand))
					{
						continue;
					}
					const INT32 dist = PythSpacesAway(sOriginGridNo, sCand);
					if (dist >= iBestDist)
					{
						continue;
					}
					if (!NewOKDestination(pBlocker, sCand, TRUE, pBlocker->pathing.bLevel))
					{
						continue;
					}

					if (isMultitile)
					{
						const UINT16 usAnimSurface = DetermineSoldierAnimationSurface(pBlocker, STANDING);
						STRUCTURE_FILE_REF* pStructureFileRef = GetAnimationStructureRef(pBlocker->ubID, usAnimSurface, STANDING);
						if (pStructureFileRef == nullptr)
						{
							continue;
						}
						bool placedDir = false;
						for (UINT8 dirOffset = 0; dirOffset < NUM_WORLD_DIRECTIONS; ++dirOffset)
						{
							const UINT8 dir = static_cast<UINT8>((pBlocker->ubDirection + dirOffset) % NUM_WORLD_DIRECTIONS);
							if (!InternalOkayToAddStructureToWorld(sCand, pBlocker->pathing.bLevel,
								&(pStructureFileRef->pDBStructureRef[dir]), INVALID_STRUCTURE_ID, FALSE, FALSE, pBlocker->ubID))
							{
								continue;
							}
							CollectFootprintTiles(pBlocker, sCand, dir, candTiles);
							if (!TileOverlapsList(candTiles, forbiddenTiles))
							{
								sBestGridNo = sCand;
								iBestDist = dist;
								ubBestDir = dir;
								placedDir = true;
								break;
							}
						}
						if (!placedDir)
						{
							continue;
						}
					}
					else
					{
						if (std::find(forbiddenTiles.begin(), forbiddenTiles.end(), sCand) != forbiddenTiles.end())
						{
							continue;
						}
						sBestGridNo = sCand;
						iBestDist = dist;
						ubBestDir = pBlocker->ubDirection;
					}
				}
			}

			if (pubBestDir != nullptr)
			{
				*pubBestDir = ubBestDir;
			}
			return sBestGridNo;
		}
	}

	void ResetSectorRailData()
	{
		gSectorRailMask.fill(0);
		gSectorRailGridNo.fill(NOWHERE);
		gSectorRailDir.fill(-1);
		gSectorRailInitialized = true;
	}

	void SetSectorRailData(UINT8 ubSector, const CHAR8* szRailEdges, INT32 sRailGridNo, const CHAR8* szRailDir)
	{
		EnsureInitialized();
		gSectorRailMask[ubSector] = VehicleMovementCore::ParseRailDirectionMask(szRailEdges);
		gSectorRailGridNo[ubSector] = (sRailGridNo >= 0) ? sRailGridNo : NOWHERE;
		gSectorRailDir[ubSector] = VehicleMovementCore::ParseRailDirection(szRailDir);
	}

	BOOLEAN SectorHasRailEdge(UINT8 ubSector, UINT8 ubDirection)
	{
		EnsureInitialized();
		return VehicleMovementCore::HasRailEdge(gSectorRailMask[ubSector], ubDirection) ? TRUE : FALSE;
	}

	BOOLEAN GetSectorRailSpawn(UINT8 ubSector, INT32* psGridNo, INT8* pbDir)
	{
		EnsureInitialized();
		const INT32 sGridNo = gSectorRailGridNo[ubSector];
		if (TileIsOutOfBounds(sGridNo))
		{
			return FALSE;
		}
		if (psGridNo != nullptr)
		{
			*psGridNo = sGridNo;
		}
		if (pbDir != nullptr)
		{
			*pbDir = gSectorRailDir[ubSector];
		}
		return TRUE;
	}

	BOOLEAN IsWaterNavigableSector(UINT8 ubSector)
	{
		const UINT8 ubHere = SectorInfo[ubSector].ubTraversability[THROUGH_STRATEGIC_MOVE];
		return (ubHere == WATER || ubHere == COASTAL || ubHere == COASTAL_ROAD) ? TRUE : FALSE;
	}

	BOOLEAN IsRailVehicleType(UINT8 ubVehicleType)
	{
		if (ubVehicleType >= NUM_PROFILES)
		{
			return FALSE;
		}
		return VehicleMovementCore::IsRailMvtType(gNewVehicle[ubVehicleType].iNewMvtTypes) ? TRUE : FALSE;
	}

	BOOLEAN IsWaterVehicleType(UINT8 ubVehicleType)
	{
		if (ubVehicleType >= NUM_PROFILES)
		{
			return FALSE;
		}
		return VehicleMovementCore::IsWaterMvtType(gNewVehicle[ubVehicleType].iNewMvtTypes) ? TRUE : FALSE;
	}

	BOOLEAN IsRailVehicle(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || (pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE) == 0)
		{
			return FALSE;
		}
		if (!VehicleIdIsValid(pSoldier->bVehicleID))
		{
			return FALSE;
		}
		return IsRailVehicleType(pVehicleList[pSoldier->bVehicleID].ubVehicleType);
	}

	BOOLEAN IsWaterVehicle(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || (pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE) == 0)
		{
			return FALSE;
		}
		if (!VehicleIdIsValid(pSoldier->bVehicleID))
		{
			return FALSE;
		}
		return IsWaterVehicleType(pVehicleList[pSoldier->bVehicleID].ubVehicleType);
	}

	BOOLEAN CanVehicleBeDrivenInTactical(INT32 iVehicleId)
	{
		if (!VehicleIdIsValid(iVehicleId))
		{
			return gGameExternalOptions.fAllowDrivingVehiclesInTactical ? TRUE : FALSE;
		}
		const UINT8 ubVehicleType = pVehicleList[iVehicleId].ubVehicleType;
		const INT32 iMvtType = (ubVehicleType < NUM_PROFILES)
			? gNewVehicle[ubVehicleType].iNewMvtTypes
			: VehicleMovementCore::kMvtTypeCar;
		return VehicleMovementCore::CanMvtTypeDriveInTactical(
			iMvtType,
			gGameExternalOptions.fAllowDrivingVehiclesInTactical != FALSE) ? TRUE : FALSE;
	}

	BOOLEAN CanSoldierDriveInTactical(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return FALSE;
		}
		if ((pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE) != 0)
		{
			return CanVehicleBeDrivenInTactical(pSoldier->bVehicleID);
		}
		if ((pSoldier->flags.uiStatusFlags & SOLDIER_DRIVER) != 0)
		{
			return CanVehicleBeDrivenInTactical(pSoldier->iVehicleId);
		}
		return TRUE;
	}

	BOOLEAN IsPlayableSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ)
	{
		if (sSectorX < 1 || sSectorX > 16 || sSectorY < 1 || sSectorY > 16 || bSectorZ < 0 || bSectorZ > 3)
		{
			return FALSE;
		}
		if (bSectorZ == 0 && sBadSectorsList[sSectorX][sSectorY])
		{
			return FALSE;
		}

		CHAR8 szMapFilename[64];
		GetMapFileName(sSectorX, sSectorY, bSectorZ, szMapFilename, FALSE, TRUE);
		return MapExists(reinterpret_cast<UINT8*>(szMapFilename)) ? TRUE : FALSE;
	}

	BOOLEAN IsSoldierInUnplayableSectorVehicle(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return FALSE;
		}
		if (pSoldier->bAssignment != VEHICLE)
		{
			return FALSE;
		}
		if (iHelicopterVehicleId != -1 && pSoldier->iVehicleId == iHelicopterVehicleId)
		{
			return FALSE;
		}
		if (!VehicleIdIsValid(pSoldier->iVehicleId))
		{
			return FALSE;
		}
		return !IsPlayableSector(pSoldier->sSectorX, pSoldier->sSectorY, pSoldier->bSectorZ) ? TRUE : FALSE;
	}

	void ClearRailSpawnBlockers(SOLDIERTYPE* pRailVehicle, INT32 sTargetGridNo, UINT8 ubDirection)
	{
		if (pRailVehicle == nullptr || TileIsOutOfBounds(sTargetGridNo) || !IsRailVehicle(pRailVehicle))
		{
			return;
		}

		std::vector<INT32> railFootprint;
		if (!CollectFootprintTiles(pRailVehicle, sTargetGridNo, ubDirection, railFootprint))
		{
			return;
		}

		std::vector<SOLDIERTYPE*> blockers;
		for (INT32 tile : railFootprint)
		{
			const UINT16 ubOcc = WhoIsThere2(tile, 0);
			if (ubOcc == NOBODY || ubOcc == pRailVehicle->ubID)
			{
				continue;
			}
			SOLDIERTYPE* pBlocker = MercPtrs[ubOcc];
			if (pBlocker == nullptr || !pBlocker->bActive || !pBlocker->bInSector || pBlocker->stats.bLife <= 0)
			{
				continue;
			}
			if (IsRailVehicle(pBlocker))
			{
				continue;
			}
			if (std::find(blockers.begin(), blockers.end(), pBlocker) == blockers.end())
			{
				blockers.push_back(pBlocker);
			}
		}

		for (SOLDIERTYPE* pBlocker : blockers)
		{
			const INT32 sOldGridNo = pBlocker->sGridNo;
			const UINT8 ubOldDir = pBlocker->ubDirection;

			pBlocker->RemoveSoldierFromGridNo();

			UINT8 ubNewDir = ubOldDir;
			const INT32 sNewGridNo = FindRelocationTileAvoiding(pBlocker, sTargetGridNo, railFootprint, &ubNewDir);

			if (!TileIsOutOfBounds(sNewGridNo))
			{
				pBlocker->sInsertionGridNo = sNewGridNo;
				pBlocker->usStrategicInsertionData = sNewGridNo;
				pBlocker->ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
				pBlocker->EVENT_SetSoldierDirection(ubNewDir);
				pBlocker->EVENT_SetSoldierDesiredDirection(ubNewDir);
				pBlocker->EVENT_SetSoldierPosition(CenterX(sNewGridNo), CenterY(sNewGridNo));

				if ((pBlocker->flags.uiStatusFlags & SOLDIER_VEHICLE) != 0)
				{
					if (VehicleIdIsValid(pBlocker->bVehicleID))
					{
						pVehicleList[pBlocker->bVehicleID].sGridNo = sNewGridNo;
					}
					UpdateAllVehiclePassengersGridNo(pBlocker);
				}
			}
			else if (!TileIsOutOfBounds(sOldGridNo))
			{
				pBlocker->EVENT_SetSoldierPosition(CenterX(sOldGridNo), CenterY(sOldGridNo));
			}
		}
	}

	INT32 FindNearestWaterSpawnGridNo(SOLDIERTYPE* pWaterVehicle, INT32 sPreferredGridNo, UINT8* pubDirection)
	{
		if (pWaterVehicle == nullptr || !IsWaterVehicle(pWaterVehicle))
		{
			return NOWHERE;
		}

		const INT32 sRefGridNo = TileIsOutOfBounds(sPreferredGridNo)
			? ((WORLD_ROWS / 2) * WORLD_COLS + WORLD_COLS / 2)
			: sPreferredGridNo;

		const UINT16 usAnimSurface = DetermineSoldierAnimationSurface(pWaterVehicle, STANDING);
		STRUCTURE_FILE_REF* pStructureFileRef = GetAnimationStructureRef(pWaterVehicle->ubID, usAnimSurface, STANDING);

		INT32 sBestGridNo = NOWHERE;
		INT32 iBestDist = 999999;
		UINT8 ubBestDir = pWaterVehicle->ubInsertionDirection % NUM_WORLD_DIRECTIONS;

		// Pass 1: prefer spots where the entire vehicle footprint sits on water;
		// Pass 2: fallback to any NewOKDestination-valid water base tile.
		for (int pass = 0; pass < 2 && TileIsOutOfBounds(sBestGridNo); ++pass)
		{
			const bool requireFullWater = (pass == 0);
			for (INT32 sGridNo = 0; sGridNo < WORLD_MAX; ++sGridNo)
			{
				if (!GridNoOnVisibleWorldTile(sGridNo) || !Water(sGridNo, 0))
				{
					continue;
				}
				const INT32 dist = PythSpacesAway(sRefGridNo, sGridNo);
				if (dist >= iBestDist)
				{
					continue;
				}
				if (!NewOKDestination(pWaterVehicle, sGridNo, TRUE, 0))
				{
					continue;
				}

				if (pStructureFileRef != nullptr)
				{
					bool dirFound = false;
					for (UINT8 dirOffset = 0; dirOffset < NUM_WORLD_DIRECTIONS; ++dirOffset)
					{
						const UINT8 dir = static_cast<UINT8>((pWaterVehicle->ubInsertionDirection + dirOffset) % NUM_WORLD_DIRECTIONS);
						if (!InternalOkayToAddStructureToWorld(sGridNo, 0,
							&(pStructureFileRef->pDBStructureRef[dir]), INVALID_STRUCTURE_ID, FALSE, FALSE, pWaterVehicle->ubID))
						{
							continue;
						}
						if (requireFullWater && !IsAllWaterFootprint(pWaterVehicle, sGridNo, dir))
						{
							continue;
						}
						sBestGridNo = sGridNo;
						iBestDist = dist;
						ubBestDir = dir;
						dirFound = true;
						break;
					}
					if (!dirFound)
					{
						continue;
					}
				}
				else
				{
					sBestGridNo = sGridNo;
					iBestDist = dist;
				}
			}
		}

		if (pubDirection != nullptr && !TileIsOutOfBounds(sBestGridNo))
		{
			*pubDirection = ubBestDir;
		}
		return sBestGridNo;
	}
}
