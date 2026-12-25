#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace RoofClimbPointsCore
{
	static const uint16_t kUnvisitedComponent = 0;
	static const uint16_t kNotRoofComponent = 0xFFFFu;

	struct ClimbPair
	{
		int groundGridNo;
		int roofGridNo;
	};

	struct ClimbCandidate
	{
		int spotGridNo;
		int partnerGridNo;
		int distSq;
		int spotX;
		int spotY;
	};

	struct GroundGoalBox
	{
		int minX;
		int maxX;
		int minY;
		int maxY;
		bool valid;

		GroundGoalBox()
			: minX(0)
			, maxX(0)
			, minY(0)
			, maxY(0)
			, valid(false)
		{
		}
	};

	inline void ComputeBoundingBoxDelta(int x, int y, int minX, int maxX, int minY, int maxY, int& outDx, int& outDy)
	{
		if (x < minX)
		{
			outDx = minX - x;
		}
		else if (x > maxX)
		{
			outDx = x - maxX;
		}
		else
		{
			outDx = 0;
		}

		if (y < minY)
		{
			outDy = minY - y;
		}
		else if (y > maxY)
		{
			outDy = y - maxY;
		}
		else
		{
			outDy = 0;
		}
	}

	inline GroundGoalBox ComputeCandidateBoundingBox(const std::vector<ClimbCandidate>& candidates)
	{
		GroundGoalBox box;
		if (candidates.empty())
		{
			return box;
		}

		box.minX = candidates[0].spotX;
		box.maxX = candidates[0].spotX;
		box.minY = candidates[0].spotY;
		box.maxY = candidates[0].spotY;
		box.valid = true;

		for (size_t i = 1; i < candidates.size(); ++i)
		{
			if (candidates[i].spotX < box.minX) box.minX = candidates[i].spotX;
			if (candidates[i].spotX > box.maxX) box.maxX = candidates[i].spotX;
			if (candidates[i].spotY < box.minY) box.minY = candidates[i].spotY;
			if (candidates[i].spotY > box.maxY) box.maxY = candidates[i].spotY;
		}
		return box;
	}

	struct RoofComponentData
	{
		std::vector<int> roofTiles;
		std::vector<ClimbPair> climbPairs;
		int centerX;
		int centerY;

		RoofComponentData()
			: centerX(0)
			, centerY(0)
		{
		}
	};

	inline int ComputeQuadrantFromCenter(int spotX, int spotY, int centerX, int centerY)
	{
		const int dx = spotX - centerX;
		const int dy = spotY - centerY;
		const int absDx = std::abs(dx);
		const int absDy = std::abs(dy);

		if (absDy >= absDx)
		{
			return (dy <= 0) ? 0 : 2; // North : South
		}
		return (dx > 0) ? 1 : 3; // East : West
	}

	template <typename WalkableRoofPred, typename ValidGroundPred>
	RoofComponentData BuildRoofComponentBFS(
		int startRoofGridNo,
		int worldCols,
		int worldRows,
		uint16_t componentId,
		std::vector<uint16_t>& tileComponents,
		WalkableRoofPred isWalkableRoof,
		ValidGroundPred isValidGround)
	{
		RoofComponentData result;
		if (worldCols <= 0 || worldRows <= 0)
		{
			return result;
		}

		const int worldMax = worldCols * worldRows;
		if (startRoofGridNo < 0 || startRoofGridNo >= worldMax)
		{
			return result;
		}
		if (static_cast<int>(tileComponents.size()) < worldMax)
		{
			return result;
		}
		if (!isWalkableRoof(startRoofGridNo))
		{
			tileComponents[static_cast<size_t>(startRoofGridNo)] = kNotRoofComponent;
			return result;
		}

		// 8-directional offsets: even indices (0, 2, 4, 6) are cardinal N, E, S, W.
		static const int kDirDx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		static const int kDirDy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

		std::vector<int> queue;
		queue.reserve(64);
		result.roofTiles.reserve(64);
		result.climbPairs.reserve(32);

		tileComponents[static_cast<size_t>(startRoofGridNo)] = componentId;
		queue.push_back(startRoofGridNo);

		int64_t sumX = 0;
		int64_t sumY = 0;

		for (size_t head = 0; head < queue.size(); ++head)
		{
			const int curTile = queue[head];
			const int curX = curTile % worldCols;
			const int curY = curTile / worldCols;

			result.roofTiles.push_back(curTile);
			sumX += curX;
			sumY += curY;

			for (int dir = 0; dir < 8; ++dir)
			{
				const int nx = curX + kDirDx[dir];
				const int ny = curY + kDirDy[dir];
				if (nx < 0 || nx >= worldCols || ny < 0 || ny >= worldRows)
				{
					continue;
				}

				const int nextTile = ny * worldCols + nx;
				const uint16_t nextComp = tileComponents[static_cast<size_t>(nextTile)];

				if (nextComp == kUnvisitedComponent)
				{
					if (isWalkableRoof(nextTile))
					{
						tileComponents[static_cast<size_t>(nextTile)] = componentId;
						queue.push_back(nextTile);
						continue;
					}
					tileComponents[static_cast<size_t>(nextTile)] = kNotRoofComponent;
				}
				else if (nextComp == componentId)
				{
					continue;
				}

				// Cardinal boundary check matching FindHeigherLevel / FindLowerLevel.
				if ((dir & 1) == 0 && isValidGround(nextTile))
				{
					ClimbPair pair;
					pair.groundGridNo = nextTile;
					pair.roofGridNo = curTile;
					result.climbPairs.push_back(pair);
				}
			}
		}

		if (!result.roofTiles.empty())
		{
			const int64_t count = static_cast<int64_t>(result.roofTiles.size());
			result.centerX = static_cast<int>(sumX / count);
			result.centerY = static_cast<int>(sumY / count);
		}

		return result;
	}

	inline int SelectClosestSpot(const std::vector<ClimbCandidate>& candidates)
	{
		if (candidates.empty())
		{
			return -1;
		}

		size_t bestIdx = 0;
		for (size_t i = 1; i < candidates.size(); ++i)
		{
			if (candidates[i].distSq < candidates[bestIdx].distSq ||
				(candidates[i].distSq == candidates[bestIdx].distSq &&
					candidates[i].spotGridNo < candidates[bestIdx].spotGridNo))
			{
				bestIdx = i;
			}
		}
		return candidates[bestIdx].spotGridNo;
	}

	inline std::vector<int> SelectDiverseFallbackCandidates(
		const std::vector<ClimbCandidate>& candidates,
		int centerX,
		int centerY,
		int maxProbes,
		int minSeparationTiles)
	{
		std::vector<int> selectedSpots;
		if (candidates.empty() || maxProbes <= 0)
		{
			return selectedSpots;
		}

		std::vector<size_t> order(candidates.size());
		for (size_t i = 0; i < candidates.size(); ++i)
		{
			order[i] = i;
		}

		std::sort(order.begin(), order.end(), [&candidates](size_t a, size_t b)
		{
			if (candidates[a].distSq != candidates[b].distSq)
			{
				return candidates[a].distSq < candidates[b].distSq;
			}
			return candidates[a].spotGridNo < candidates[b].spotGridNo;
		});

		const size_t limit = static_cast<size_t>(maxProbes);
		selectedSpots.reserve(std::min(limit, order.size()));

		std::vector<size_t> chosenIndices;
		chosenIndices.reserve(std::min(limit, order.size()));

		std::vector<uint8_t> used(candidates.size(), 0);
		bool quadrantUsed[4] = { false, false, false, false };

		auto tryAddSpot = [&](size_t candIdx) -> bool
		{
			if (used[candIdx])
			{
				return false;
			}
			// Deduplicate identical spotGridNo (e.g. an inner corner ground tile adjacent to 2 roof tiles).
			const int spot = candidates[candIdx].spotGridNo;
			for (size_t s = 0; s < selectedSpots.size(); ++s)
			{
				if (selectedSpots[s] == spot)
				{
					used[candIdx] = 1;
					return false;
				}
			}
			used[candIdx] = 1;
			chosenIndices.push_back(candIdx);
			selectedSpots.push_back(spot);
			const int quad = ComputeQuadrantFromCenter(
				candidates[candIdx].spotX,
				candidates[candIdx].spotY,
				centerX,
				centerY);
			quadrantUsed[quad] = true;
			return true;
		};

		// 1. Always try the geographically closest live spot first.
		tryAddSpot(order[0]);

		// 2. Prioritize the closest candidate from each remaining compass quadrant around the roof.
		for (size_t i = 1; i < order.size() && selectedSpots.size() < limit; ++i)
		{
			const size_t idx = order[i];
			const int quad = ComputeQuadrantFromCenter(
				candidates[idx].spotX,
				candidates[idx].spotY,
				centerX,
				centerY);
			if (!quadrantUsed[quad])
			{
				tryAddSpot(idx);
			}
		}

		// 3. Fill remaining probe slots with well-separated candidates (avoid probing adjacent tiles behind the same obstacle).
		const int sep = (minSeparationTiles > 0) ? minSeparationTiles : 0;
		const int minSepSq = sep * sep;
		for (size_t i = 1; i < order.size() && selectedSpots.size() < limit; ++i)
		{
			const size_t idx = order[i];
			if (used[idx])
			{
				continue;
			}

			bool farEnough = true;
			for (size_t j = 0; j < chosenIndices.size(); ++j)
			{
				const ClimbCandidate& prev = candidates[chosenIndices[j]];
				const int dx = candidates[idx].spotX - prev.spotX;
				const int dy = candidates[idx].spotY - prev.spotY;
				if ((dx * dx + dy * dy) < minSepSq)
				{
					farEnough = false;
					break;
				}
			}

			if (farEnough)
			{
				tryAddSpot(idx);
			}
		}

		return selectedSpots;
	}
}
