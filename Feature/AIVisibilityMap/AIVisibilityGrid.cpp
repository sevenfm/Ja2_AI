#include "AIVisibilityGrid.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace AIVisibilityGrid
{
	namespace
	{
		constexpr float kNegInfSlope = -1.0e9f;
		constexpr float kCornerEps   = 1.0e-5f;
		constexpr float kMinEdgeDist = 0.25f;

		inline uint8_t GetGroundEdge(
			int32_t cols,
			const TileSummary* tiles,
			int32_t x1, int32_t y1,
			int32_t x2, int32_t y2) noexcept
		{
			if (x2 == x1 + 1 && y2 == y1)
			{
				return tiles[y1 * cols + x1].eastEdge;
			}
			if (x2 == x1 - 1 && y2 == y1)
			{
				return tiles[y2 * cols + x2].eastEdge;
			}
			if (y2 == y1 + 1 && x2 == x1)
			{
				return tiles[y1 * cols + x1].southEdge;
			}
			if (y2 == y1 - 1 && x2 == x1)
			{
				return tiles[y2 * cols + x2].southEdge;
			}
			return EDGE_OPEN;
		}

		inline bool GetRoofSolidEdge(
			int32_t cols,
			const TileSummary* tiles,
			int32_t x1, int32_t y1,
			int32_t x2, int32_t y2) noexcept
		{
			if (x2 == x1 + 1 && y2 == y1)
			{
				return (tiles[y1 * cols + x1].flags & TILE_ROOF_EAST_SOLID) != 0;
			}
			if (x2 == x1 - 1 && y2 == y1)
			{
				return (tiles[y2 * cols + x2].flags & TILE_ROOF_EAST_SOLID) != 0;
			}
			if (y2 == y1 + 1 && x2 == x1)
			{
				return (tiles[y1 * cols + x1].flags & TILE_ROOF_SOUTH_SOLID) != 0;
			}
			if (y2 == y1 - 1 && x2 == x1)
			{
				return (tiles[y2 * cols + x2].flags & TILE_ROOF_SOUTH_SOLID) != 0;
			}
			return false;
		}

		inline void ApplyEdgeOcclusion(
			uint8_t groundEdge,
			bool roofSolidEdge,
			float edgeLandZ,
			float eyeZ,
			float edgeDist,
			float& maxGroundSlope,
			float& maxRoofSlope) noexcept
		{
			const float safeDist = (edgeDist > kMinEdgeDist) ? edgeDist : kMinEdgeDist;

			if (groundEdge == EDGE_SOLID)
			{
				const float wallSlope = (edgeLandZ + WALL_HEIGHT - eyeZ) / safeDist;
				if (wallSlope > maxGroundSlope)
				{
					maxGroundSlope = wallSlope;
				}
			}
			else if (groundEdge == EDGE_WINDOW)
			{
				// Window sill blocks low/prone sightlines; lintel blocks upward roof sightlines.
				const float sillSlope = (edgeLandZ + WINDOW_BOTTOM_Z - eyeZ) / safeDist;
				if (sillSlope > maxGroundSlope)
				{
					maxGroundSlope = sillSlope;
				}
				const float lintelSlope = (edgeLandZ + WALL_HEIGHT - eyeZ) / safeDist;
				if (lintelSlope > maxRoofSlope)
				{
					maxRoofSlope = lintelSlope;
				}
			}

			if (roofSolidEdge)
			{
				const float roofWallSlope = (edgeLandZ + WALL_HEIGHT * 2.0f - eyeZ) / safeDist;
				if (roofWallSlope > maxRoofSlope)
				{
					maxRoofSlope = roofWallSlope;
				}
			}
		}

		void CastSingleRay(
			int32_t cols,
			int32_t rows,
			const TileSummary* tiles,
			const ObserverSpec& obs,
			int32_t targetX,
			int32_t targetY,
			float eyeZ,
			float maxPossibleZ,
			uint8_t* outVisMask) noexcept
		{
			const float dx = static_cast<float>(targetX - obs.x);
			const float dy = static_cast<float>(targetY - obs.y);
			const float rayLen = std::sqrt(dx * dx + dy * dy);
			if (rayLen <= 0.0f)
			{
				return;
			}

			const float invLen = 1.0f / rayLen;
			const float dirX = dx * invLen;
			const float dirY = dy * invLen;

			const int32_t stepX = (dx > 0.0f) ? 1 : ((dx < 0.0f) ? -1 : 0);
			const int32_t stepY = (dy > 0.0f) ? 1 : ((dy < 0.0f) ? -1 : 0);

			const float tDeltaX = (stepX != 0) ? (1.0f / std::fabs(dirX)) : 1.0e30f;
			const float tDeltaY = (stepY != 0) ? (1.0f / std::fabs(dirY)) : 1.0e30f;

			float tMaxX = (stepX != 0) ? (0.5f * tDeltaX) : 1.0e30f;
			float tMaxY = (stepY != 0) ? (0.5f * tDeltaY) : 1.0e30f;

			const float maxRange = static_cast<float>(obs.sightRange);
			float effSightLimit = maxRange;

			float maxGroundSlope = kNegInfSlope;
			float maxRoofSlope = kNegInfSlope;

			int32_t cx = obs.x;
			int32_t cy = obs.y;
			const TileSummary& startTile = tiles[cy * cols + cx];
			const bool startHasRoof = (startTile.flags & TILE_HAS_ROOF) != 0;

			// Track whether the previous tile had a roof so a roof observer stepping over a roof edge
			// picks up the exact roof-lip horizon slope at the crossed border.
			bool prevHasRoof = startHasRoof;
			float prevLandZ = static_cast<float>(startTile.landHeight);

			const int32_t maxSteps = (std::abs(targetX - obs.x) + std::abs(targetY - obs.y)) + 2;
			for (int32_t step = 0; step < maxSteps; ++step)
			{
				const int32_t oldX = cx;
				const int32_t oldY = cy;
				float edgeDist = 0.0f;
				bool steppedX = false;
				bool steppedY = false;

				if (tMaxX < tMaxY - kCornerEps)
				{
					edgeDist = tMaxX;
					tMaxX += tDeltaX;
					cx += stepX;
					steppedX = true;
				}
				else if (tMaxY < tMaxX - kCornerEps)
				{
					edgeDist = tMaxY;
					tMaxY += tDeltaY;
					cy += stepY;
					steppedY = true;
				}
				else
				{
					edgeDist = 0.5f * (tMaxX + tMaxY);
					tMaxX += tDeltaX;
					tMaxY += tDeltaY;
					cx += stepX;
					cy += stepY;
					steppedX = true;
					steppedY = true;
				}

				if (cx < 0 || cx >= cols || cy < 0 || cy >= rows)
				{
					break;
				}

				if (edgeDist > effSightLimit || edgeDist > maxRange)
				{
					break;
				}

				const int32_t curGridNo = cy * cols + cx;
				const TileSummary& curTile = tiles[curGridNo];
				const float curLandZ = static_cast<float>(curTile.landHeight);
				const float edgeLandZ = (curLandZ > prevLandZ) ? curLandZ : prevLandZ;

				// Roof-edge lip when a roof observer looks down across the border of a roofed tile.
				if (obs.level > 0 && prevHasRoof && (curTile.flags & TILE_HAS_ROOF) == 0)
				{
					const float safeEdgeDist = (edgeDist > kMinEdgeDist) ? edgeDist : kMinEdgeDist;
					const float roofLipSlope = (prevLandZ + WALL_HEIGHT - eyeZ) / safeEdgeDist;
					if (roofLipSlope > maxGroundSlope)
					{
						maxGroundSlope = roofLipSlope;
					}
				}

				// Directional wall/door/window edge crossing.
				uint8_t crossedGroundEdge = EDGE_OPEN;
				bool crossedRoofSolid = false;

				if (steppedX != steppedY)
				{
					crossedGroundEdge = GetGroundEdge(cols, tiles, oldX, oldY, cx, cy);
					crossedRoofSolid = GetRoofSolidEdge(cols, tiles, oldX, oldY, cx, cy);
				}
				else
				{
					// Exact diagonal corner crossing: passable only if at least one of the two
					// L-paths around the corner is clear (blocks both straight walls and L-corners).
					const uint8_t e1 = GetGroundEdge(cols, tiles, oldX, oldY, cx, oldY);
					const uint8_t e2 = GetGroundEdge(cols, tiles, cx, oldY, cx, cy);
					const uint8_t e3 = GetGroundEdge(cols, tiles, oldX, oldY, oldX, cy);
					const uint8_t e4 = GetGroundEdge(cols, tiles, oldX, cy, cx, cy);
					const uint8_t pathA = (e1 > e2) ? e1 : e2;
					const uint8_t pathB = (e3 > e4) ? e3 : e4;
					crossedGroundEdge = (pathA < pathB) ? pathA : pathB;

					const bool rA = GetRoofSolidEdge(cols, tiles, oldX, oldY, cx, oldY) ||
						GetRoofSolidEdge(cols, tiles, cx, oldY, cx, cy);
					const bool rB = GetRoofSolidEdge(cols, tiles, oldX, oldY, oldX, cy) ||
						GetRoofSolidEdge(cols, tiles, oldX, cy, cx, cy);
					crossedRoofSolid = rA && rB;
				}

				ApplyEdgeOcclusion(
					crossedGroundEdge,
					crossedRoofSolid,
					edgeLandZ,
					eyeZ,
					edgeDist,
					maxGroundSlope,
					maxRoofSlope);

				const float centerDx = static_cast<float>(cx - obs.x);
				const float centerDy = static_cast<float>(cy - obs.y);
				const float centerDist = std::sqrt(centerDx * centerDx + centerDy * centerDy);

				if (centerDist > effSightLimit || centerDist > maxRange)
				{
					break;
				}

				// Early exit if horizon is already steeper than the highest possible standing target.
				if (maxGroundSlope > 0.0f && (eyeZ + centerDist * maxGroundSlope) > maxPossibleZ)
				{
					break;
				}

				const bool curHasRoof = (curTile.flags & TILE_HAS_ROOF) != 0;

				// 1) Evaluate ground-level (bLevel == 0) stance visibility at curTile.
				// A roof observer cannot see through a roof deck onto the floor directly underneath it.
				if (!(obs.level > 0 && curHasRoof))
				{
					const float minGroundZ = eyeZ + centerDist * maxGroundSlope;
					uint8_t groundMask = VIS_NONE;
					if (curLandZ + PRONE_Z > minGroundZ)
					{
						groundMask |= VIS_PRONE;
					}
					if (curLandZ + CROUCH_Z > minGroundZ)
					{
						groundMask |= VIS_CROUCH;
					}
					if (curLandZ + STAND_Z > minGroundZ)
					{
						groundMask |= VIS_STAND;
					}
					if (groundMask != VIS_NONE)
					{
						outVisMask[VisIndex(curGridNo, 0)] |= groundMask;
					}
				}

				// 2) Evaluate roof-level (bLevel == 1) stance visibility if this tile has a roof.
				if (curHasRoof)
				{
					const float effRoofSlope = (obs.level == 0 && maxGroundSlope > maxRoofSlope)
						? maxGroundSlope
						: maxRoofSlope;
					const float minRoofZ = eyeZ + centerDist * effRoofSlope;
					const float roofBaseZ = curLandZ + WALL_HEIGHT;
					uint8_t roofMask = VIS_NONE;
					if (roofBaseZ + PRONE_Z > minRoofZ)
					{
						roofMask |= VIS_PRONE;
					}
					if (roofBaseZ + CROUCH_Z > minRoofZ)
					{
						roofMask |= VIS_CROUCH;
					}
					if (roofBaseZ + STAND_Z > minRoofZ)
					{
						roofMask |= VIS_STAND;
					}
					if (roofMask != VIS_NONE)
					{
						outVisMask[VisIndex(curGridNo, 1)] |= roofMask;
					}
				}

				// 3) Update horizon occlusion and sight attenuation from curTile's body for tiles behind it.
				if (curTile.groundCubes > 0)
				{
					const float obsTopZ = curLandZ + static_cast<float>(curTile.groundCubes) * CUBE_HEIGHT;
					const float obsSlope = (obsTopZ - eyeZ) / centerDist;
					if (obsSlope > maxGroundSlope)
					{
						maxGroundSlope = obsSlope;
					}
				}

				// Ground terrain elevation itself can form a hill crest hiding tiles behind it.
				{
					const float terrainSlope = (curLandZ - eyeZ) / centerDist;
					if (terrainSlope > maxGroundSlope)
					{
						maxGroundSlope = terrainSlope;
					}
				}

				// Ground observer looking up across a roof edge gets occluded by the roof deck for deeper roof tiles.
				if (obs.level == 0 && curHasRoof)
				{
					const float safeEdgeDist = (edgeDist > kMinEdgeDist) ? edgeDist : kMinEdgeDist;
					const float roofEdgeSlope = (curLandZ + WALL_HEIGHT - eyeZ) / safeEdgeDist;
					if (roofEdgeSlope > maxRoofSlope)
					{
						maxRoofSlope = roofEdgeSlope;
					}
				}

				if (curTile.roofCubes > 0)
				{
					const float roofObsTopZ = curLandZ + WALL_HEIGHT + static_cast<float>(curTile.roofCubes) * CUBE_HEIGHT;
					const float roofObsSlope = (roofObsTopZ - eyeZ) / centerDist;
					if (roofObsSlope > maxRoofSlope)
					{
						maxRoofSlope = roofObsSlope;
					}
				}

				// Trees attenuate sight range (do not hard-block at close range).
				if ((curTile.flags & TILE_HAS_TREE) != 0 && curTile.treePenalty > 0)
				{
					effSightLimit -= static_cast<float>(curTile.treePenalty) * 0.1f;
				}

				// Smoke attenuates non-thermal sightlines.
				if (!obs.thermalOptics)
				{
					const bool hasSmoke = (obs.level == 0)
						? ((curTile.flags & TILE_SMOKE_GROUND) != 0)
						: ((curTile.flags & (TILE_SMOKE_ROOF | TILE_SMOKE_GROUND)) != 0);
					if (hasSmoke)
					{
						effSightLimit -= SMOKE_TILE_PENALTY;
					}
				}

				if (effSightLimit <= centerDist)
				{
					break;
				}

				prevHasRoof = curHasRoof;
				prevLandZ = curLandZ;

				if (cx == targetX && cy == targetY)
				{
					break;
				}
			}
		}

		void CastObserverRays(
			int32_t cols,
			int32_t rows,
			const TileSummary* tiles,
			const ObserverSpec& obs,
			float maxPossibleZ,
			uint8_t* outVisMask) noexcept
		{
			if (obs.x < 0 || obs.x >= cols || obs.y < 0 || obs.y >= rows)
			{
				return;
			}
			if (obs.level < 0 || obs.level > 1 || obs.sightRange == 0)
			{
				return;
			}

			const int32_t obsGridNo = obs.y * cols + obs.x;
			outVisMask[VisIndex(obsGridNo, obs.level)] |= VIS_ALL;

			const float eyeZ = static_cast<float>(tiles[obsGridNo].landHeight) +
				static_cast<float>(obs.level) * WALL_HEIGHT +
				STAND_Z;

			const int32_t radius = static_cast<int32_t>(obs.sightRange);
			const int32_t minX = (std::max)(0, obs.x - radius);
			const int32_t maxX = (std::min)(cols - 1, obs.x + radius);
			const int32_t minY = (std::max)(0, obs.y - radius);
			const int32_t maxY = (std::min)(rows - 1, obs.y + radius);

			// Top and bottom perimeter edges of the clamped vision square.
			for (int32_t x = minX; x <= maxX; ++x)
			{
				CastSingleRay(cols, rows, tiles, obs, x, minY, eyeZ, maxPossibleZ, outVisMask);
				if (maxY != minY)
				{
					CastSingleRay(cols, rows, tiles, obs, x, maxY, eyeZ, maxPossibleZ, outVisMask);
				}
			}

			// Left and right perimeter edges (excluding corners already cast above).
			for (int32_t y = minY + 1; y < maxY; ++y)
			{
				CastSingleRay(cols, rows, tiles, obs, minX, y, eyeZ, maxPossibleZ, outVisMask);
				if (maxX != minX)
				{
					CastSingleRay(cols, rows, tiles, obs, maxX, y, eyeZ, maxPossibleZ, outVisMask);
				}
			}
		}
	}

	void BuildVisibilityMap(
		int32_t cols,
		int32_t rows,
		const TileSummary* tiles,
		const ObserverSpec* observers,
		size_t observerCount,
		uint16_t maxLandHeight,
		std::vector<uint8_t>& outVisMask)
	{
		if (cols <= 0 || rows <= 0 || tiles == nullptr)
		{
			outVisMask.clear();
			return;
		}

		const size_t totalEntries = static_cast<size_t>(cols) * static_cast<size_t>(rows) * 2u;
		outVisMask.assign(totalEntries, VIS_NONE);

		if (observers == nullptr || observerCount == 0)
		{
			return;
		}

		const float maxPossibleZ = static_cast<float>(maxLandHeight) + WALL_HEIGHT + STAND_Z + 1.0f;
		uint8_t* visPtr = outVisMask.data();

		for (size_t i = 0; i < observerCount; ++i)
		{
			CastObserverRays(cols, rows, tiles, observers[i], maxPossibleZ, visPtr);
		}
	}
}
