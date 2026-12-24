#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "Feature/AIVisibilityMap/AIVisibilityMap.h"
#include "Feature/AIVisibilityMap/AIVisibilityGrid.h"

#include "Types.h"
#include "worlddef.h"
#include "structure.h"
#include "Structure Internals.h"
#include "isometric utils.h"
#include "Overhead.h"
#include "Soldier Control.h"
#include "Animation Control.h"
#include "Items.h"
#include "LOS.h"
#include "GameSettings.h"
#include "ai.h"
#include "AIInternals.h"
#include "opplist.h"

namespace AIVisibilityMap
{
	namespace
	{
		constexpr size_t kDirtyListRebuildThreshold = 1024u;
		constexpr uint8_t kMinSolidShapeCells = 3u;

		std::vector<AIVisibilityGrid::TileSummary> sTiles;
		std::vector<uint8_t> sDirtyMask;
		std::vector<INT32> sDirtyList;
		bool sAllDirty = true;
		INT32 sBakedWorldMax = 0;
		uint16_t sMaxLandHeight = 0;
		uint32_t sGeometryVersion = 1;

		std::vector<uint8_t> sVisMask;
		std::vector<AIVisibilityGrid::ObserverSpec> sLastObservers;
		uint32_t sLastGeometryVersion = 0;
		INT32 sLastWorldMax = 0;
		INT32 sLastCols = 0;
		INT32 sLastRows = 0;
		bool sVisReady = false;

		uint8_t CountOccupiedShapeCells(const PROFILE* pShape) noexcept
		{
			if (pShape == nullptr)
			{
				return 0;
			}
			uint8_t count = 0;
			for (int x = 0; x < PROFILE_X_SIZE; ++x)
			{
				for (int y = 0; y < PROFILE_Y_SIZE; ++y)
				{
					if ((*pShape)[x][y] != 0)
					{
						++count;
						if (count >= kMinSolidShapeCells)
						{
							return count;
						}
					}
				}
			}
			return count;
		}

		void BakeTile(INT32 sGridNo)
		{
			AIVisibilityGrid::TileSummary summary = {};

			const MAP_ELEMENT& mapElem = gpWorldLevelData[sGridNo];
			const INT32 iLandHeight = CONVERT_PIXELS_TO_HEIGHTUNITS(mapElem.ubHeight);
			summary.landHeight = (iLandHeight > 0)
				? static_cast<uint16_t>((std::min)(iLandHeight, 65535))
				: 0u;
			if (summary.landHeight > sMaxLandHeight)
			{
				sMaxLandHeight = summary.landHeight;
			}

			if ((mapElem.usExtFlags[0] & (MAPELEMENT_EXT_SMOKE | MAPELEMENT_EXT_SIGNAL_SMOKE)) != 0)
			{
				summary.flags |= AIVisibilityGrid::TILE_SMOKE_GROUND;
			}
			if ((mapElem.usExtFlags[1] & (MAPELEMENT_EXT_SMOKE | MAPELEMENT_EXT_SIGNAL_SMOKE)) != 0)
			{
				summary.flags |= AIVisibilityGrid::TILE_SMOKE_ROOF;
			}

			for (STRUCTURE* pStructure = mapElem.pStructureHead; pStructure != NULL; pStructure = pStructure->pNext)
			{
				const UINT32 fFlags = pStructure->fFlags;

				if ((fFlags & (STRUCTURE_TRANSPARENT | STRUCTURE_PERSON | STRUCTURE_CORPSE)) != 0)
				{
					continue;
				}

				if ((fFlags & STRUCTURE_ROOF) != 0)
				{
					summary.flags |= AIVisibilityGrid::TILE_HAS_ROOF;
					continue;
				}

				if ((fFlags & STRUCTURE_TREE) != 0)
				{
					summary.flags |= AIVisibilityGrid::TILE_HAS_TREE;
					if (gGameExternalOptions.ubTreeCoverEffectiveness > 0)
					{
						const int scaled = (15 * static_cast<int>(gGameExternalOptions.ubTreeCoverEffectiveness) + 50) / 100;
						const uint8_t penalty = static_cast<uint8_t>((std::min)(scaled, 255));
						if (penalty > summary.treePenalty)
						{
							summary.treePenalty = penalty;
						}
					}
					continue;
				}

				// Open doors are transparent for LOS.
				if ((fFlags & STRUCTURE_ANYDOOR) != 0 && (fFlags & STRUCTURE_OPEN) != 0)
				{
					continue;
				}

				const bool fOnRoof = (pStructure->sCubeOffset == STRUCTURE_ON_ROOF);

				if ((fFlags & STRUCTURE_WALLSTUFF) != 0)
				{
					const bool fTopLeft = (pStructure->ubWallOrientation == INSIDE_TOP_LEFT ||
						pStructure->ubWallOrientation == OUTSIDE_TOP_LEFT);
					const bool fTopRight = (pStructure->ubWallOrientation == INSIDE_TOP_RIGHT ||
						pStructure->ubWallOrientation == OUTSIDE_TOP_RIGHT);

					if (fTopLeft || fTopRight)
					{
						if (fOnRoof)
						{
							if (fTopLeft)
							{
								summary.flags |= AIVisibilityGrid::TILE_ROOF_SOUTH_SOLID;
							}
							if (fTopRight)
							{
								summary.flags |= AIVisibilityGrid::TILE_ROOF_EAST_SOLID;
							}
						}
						else
						{
							const bool fWindow = ((fFlags & STRUCTURE_WALLNWINDOW) != 0) &&
								((fFlags & STRUCTURE_SPECIAL) == 0);
							const uint8_t edgeVal = fWindow
								? AIVisibilityGrid::EDGE_WINDOW
								: AIVisibilityGrid::EDGE_SOLID;

							if (fTopLeft && edgeVal > summary.southEdge)
							{
								summary.southEdge = edgeVal;
							}
							if (fTopRight && edgeVal > summary.eastEdge)
							{
								summary.eastEdge = edgeVal;
							}
						}
						continue;
					}
				}

				// Solid center obstacles (cavewalls, crates, rocks, vehicles, sandbags, hedges, fences).
				if ((fFlags & STRUCTURE_CAVEWALL) != 0 || CountOccupiedShapeCells(pStructure->pShape) >= kMinSolidShapeCells)
				{
					const INT8 bHeight = StructureHeight(pStructure);
					if (bHeight > 0)
					{
						const uint8_t cubes = static_cast<uint8_t>((std::min)(static_cast<int>(bHeight), 4));
						if (fOnRoof)
						{
							if (cubes > summary.roofCubes)
							{
								summary.roofCubes = cubes;
							}
						}
						else
						{
							if (cubes > summary.groundCubes)
							{
								summary.groundCubes = cubes;
							}
						}
					}
				}
			}

			sTiles[static_cast<size_t>(sGridNo)] = summary;
		}

		size_t RefreshDirtyTiles()
		{
			if (sBakedWorldMax != WORLD_MAX)
			{
				sBakedWorldMax = WORLD_MAX;
				sTiles.resize(static_cast<size_t>(WORLD_MAX));
				sDirtyMask.assign(static_cast<size_t>(WORLD_MAX), 0u);
				sDirtyList.clear();
				sAllDirty = true;
			}

			if (sAllDirty)
			{
				sMaxLandHeight = 0;
				for (INT32 gridNo = 0; gridNo < WORLD_MAX; ++gridNo)
				{
					BakeTile(gridNo);
				}
				std::fill(sDirtyMask.begin(), sDirtyMask.end(), static_cast<uint8_t>(0u));
				sDirtyList.clear();
				sAllDirty = false;
				return static_cast<size_t>(WORLD_MAX);
			}

			const size_t dirtyCount = sDirtyList.size();
			for (size_t i = 0; i < dirtyCount; ++i)
			{
				const INT32 gridNo = sDirtyList[i];
				if (gridNo >= 0 && gridNo < WORLD_MAX)
				{
					BakeTile(gridNo);
					sDirtyMask[static_cast<size_t>(gridNo)] = 0u;
				}
			}
			sDirtyList.clear();
			return dirtyCount;
		}
	}

	void ResetWorld()
	{
		sTiles.clear();
		sDirtyMask.clear();
		sDirtyList.clear();
		sAllDirty = true;
		sBakedWorldMax = 0;
		sMaxLandHeight = 0;
		++sGeometryVersion;
		if (sGeometryVersion == 0)
		{
			sGeometryVersion = 1;
		}

		sVisMask.clear();
		sLastObservers.clear();
		sLastGeometryVersion = 0;
		sLastWorldMax = 0;
		sLastCols = 0;
		sLastRows = 0;
		sVisReady = false;
	}

	void MarkTileDirty(INT32 sGridNo)
	{
		++sGeometryVersion;
		if (sGeometryVersion == 0)
		{
			sGeometryVersion = 1;
		}

		if (sAllDirty || sBakedWorldMax <= 0 || sGridNo < 0 || sGridNo >= sBakedWorldMax)
		{
			return;
		}

		const size_t idx = static_cast<size_t>(sGridNo);
		if (sDirtyMask[idx] == 0u)
		{
			sDirtyMask[idx] = 1u;
			sDirtyList.push_back(sGridNo);
			if (sDirtyList.size() > kDirtyListRebuildThreshold)
			{
				sAllDirty = true;
				sDirtyList.clear();
			}
		}
	}

	BOOLEAN PrepareForSoldier(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || gpWorldLevelData == nullptr ||
			WORLD_MAX <= 0 || WORLD_COLS <= 0 || WORLD_ROWS <= 0)
		{
			sVisReady = false;
			return FALSE;
		}

		std::vector<AIVisibilityGrid::ObserverSpec> observers;
		observers.reserve(16u);

		const int maxRangeCap = (std::min)(255, (std::max)(1, static_cast<int>(MAX_VISION_RANGE)));

		for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
		{
			SOLDIERTYPE* pOpponent = MercSlots[uiLoop];
			if (pOpponent == NULL || pOpponent->stats.bLife < OKLIFE)
			{
				continue;
			}
			if (!ValidOpponent(pSoldier, pOpponent))
			{
				continue;
			}
			if (pOpponent->IsCowering() || pOpponent->IsUnconscious() || pOpponent->IsEmptyVehicle())
			{
				continue;
			}
			if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
			{
				continue;
			}

			const INT32 sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
			const INT8 bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);
			if (TileIsOutOfBounds(sThreatLoc) || bThreatLevel < 0 || bThreatLevel > 1)
			{
				continue;
			}

			INT32 iSight = pOpponent->GetMaxDistanceVisible(sThreatLoc, bThreatLevel, CALC_FROM_ALL_DIRS);
			iSight = (std::max)(1, (std::min)(static_cast<int>(iSight), maxRangeCap));

			AIVisibilityGrid::ObserverSpec spec;
			spec.x = sThreatLoc % WORLD_COLS;
			spec.y = sThreatLoc / WORLD_COLS;
			spec.level = bThreatLevel;
			spec.sightRange = static_cast<uint8_t>(iSight);
			spec.thermalOptics = (HasThermalOptics(pOpponent, sThreatLoc, bThreatLevel) != FALSE);
			observers.push_back(spec);
		}

		if (observers.empty())
		{
			sVisReady = false;
			return FALSE;
		}

		std::sort(observers.begin(), observers.end());
		observers.erase(std::unique(observers.begin(), observers.end()), observers.end());

		if (sVisReady &&
			sLastWorldMax == WORLD_MAX &&
			sLastCols == WORLD_COLS &&
			sLastRows == WORLD_ROWS &&
			sLastGeometryVersion == sGeometryVersion &&
			sLastObservers == observers)
		{
			return TRUE;
		}

		const auto t0 = std::chrono::steady_clock::now();
		const size_t dirtyBaked = RefreshDirtyTiles();

		AIVisibilityGrid::BuildVisibilityMap(
			WORLD_COLS,
			WORLD_ROWS,
			sTiles.data(),
			observers.data(),
			observers.size(),
			sMaxLandHeight,
			sVisMask);

		const auto t1 = std::chrono::steady_clock::now();
		const long long elapsedUs = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();

		sLastObservers = std::move(observers);
		sLastGeometryVersion = sGeometryVersion;
		sLastWorldMax = WORLD_MAX;
		sLastCols = WORLD_COLS;
		sLastRows = WORLD_ROWS;
		sVisReady = true;

		CHAR8 szLog[160];
		std::snprintf(
			szLog,
			sizeof(szLog),
			"AIVisibilityMap: rebuilt %u obs (%u dirty tiles) in %lld us",
			static_cast<unsigned>(sLastObservers.size()),
			static_cast<unsigned>(dirtyBaked),
			elapsedUs);
		DebugAI(AI_MSG_INFO, pSoldier, szLog);

		return TRUE;
	}

	BOOLEAN IsSpotExposed(INT32 sSpot, INT8 bLevel, UINT8 ubStance)
	{
		if (!sVisReady || sSpot < 0 || sSpot >= sLastWorldMax || bLevel < 0 || bLevel > 1)
		{
			return FALSE;
		}

		const size_t idx = AIVisibilityGrid::VisIndex(sSpot, bLevel);
		if (idx >= sVisMask.size())
		{
			return FALSE;
		}

		uint8_t stanceBit = AIVisibilityGrid::VIS_STAND;
		if (ubStance == ANIM_PRONE)
		{
			stanceBit = AIVisibilityGrid::VIS_PRONE;
		}
		else if (ubStance == ANIM_CROUCH)
		{
			stanceBit = AIVisibilityGrid::VIS_CROUCH;
		}

		return ((sVisMask[idx] & stanceBit) != 0u) ? TRUE : FALSE;
	}
}
