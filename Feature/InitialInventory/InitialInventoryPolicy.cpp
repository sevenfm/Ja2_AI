#include "InitialInventoryPolicy.h"

#include <algorithm>
#include <cstddef>
#include <numeric>

namespace InitialInventory
{
	bool IsVisionGoggle(const FaceItemSpec& spec) noexcept
	{
		if (spec.isGasMask || spec.isScubaMask || spec.isRobotRemote)
		{
			return false;
		}
		return (spec.nightVisionBonus != 0 ||
				spec.dayVisionBonus != 0 ||
				spec.brightLightVisionBonus != 0 ||
				spec.caveVisionBonus != 0);
	}

	bool IsVisionGoggleBadForLight(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept
	{
		if (!IsVisionGoggle(spec))
		{
			return false;
		}

		if (isUnderground)
		{
			if (spec.caveVisionBonus < 0)
			{
				return true;
			}
			if (spec.dayVisionBonus > 0 && spec.caveVisionBonus <= 0)
			{
				return true;
			}
			if (spec.nightVisionBonus > 0 && spec.caveVisionBonus <= 0 && spec.hearingBonus <= 0)
			{
				return true;
			}
			return false;
		}

		if (isDayTime)
		{
			if (spec.nightVisionBonus > 0 ||
				spec.dayVisionBonus < 0 ||
				spec.brightLightVisionBonus < 0 ||
				(spec.dayVisionBonus + spec.brightLightVisionBonus) < 0)
			{
				return true;
			}
			return false;
		}

		// Surface nighttime
		if (spec.nightVisionBonus < 0)
		{
			return true;
		}
		if (spec.dayVisionBonus > 0 && spec.nightVisionBonus <= 0)
		{
			return true;
		}
		return false;
	}

	int32_t ScoreVisionGoggle(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept
	{
		if (!IsVisionGoggle(spec) || spec.visionBonus < 0)
		{
			return -1;
		}
		if (IsVisionGoggleBadForLight(spec, isDayTime, isUnderground))
		{
			return -1;
		}

		int32_t lightBonus = 0;
		if (isUnderground)
		{
			lightBonus = static_cast<int32_t>(spec.caveVisionBonus);
		}
		else if (isDayTime)
		{
			lightBonus = static_cast<int32_t>(spec.dayVisionBonus) + static_cast<int32_t>(spec.brightLightVisionBonus);
		}
		else
		{
			lightBonus = static_cast<int32_t>(spec.nightVisionBonus);
		}

		if (lightBonus <= 0)
		{
			return -1;
		}

		return 100 + lightBonus * 10 + static_cast<int32_t>(spec.visionBonus) * 10 + static_cast<int32_t>(spec.status) / 10;
	}

	bool IsFaceItemAllowedForLight(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept
	{
		if (spec.isGasMask || spec.isScubaMask || spec.isRobotRemote)
		{
			return false;
		}

		if (spec.visionBonus < 0)
		{
			return false;
		}

		if (IsVisionGoggleBadForLight(spec, isDayTime, isUnderground))
		{
			return false;
		}

		// Also avoid equipping day-only bright-light goggles (e.g. ballistic goggles) as initial gear at night/underground
		if ((isUnderground && spec.brightLightVisionBonus > 0 && spec.caveVisionBonus <= 0) ||
			(!isUnderground && !isDayTime && spec.brightLightVisionBonus > 0 && spec.nightVisionBonus <= 0))
		{
			return false;
		}

		return true;
	}

	int32_t ScoreFaceItem(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept
	{
		if (!IsFaceItemAllowedForLight(spec, isDayTime, isUnderground))
		{
			return -1;
		}

		int32_t score = 100;

		if (isUnderground)
		{
			score += static_cast<int32_t>(spec.caveVisionBonus) * 10;
		}
		else if (isDayTime)
		{
			score += (static_cast<int32_t>(spec.dayVisionBonus) + static_cast<int32_t>(spec.brightLightVisionBonus)) * 10;
		}
		else
		{
			score += static_cast<int32_t>(spec.nightVisionBonus) * 10;
		}

		score += static_cast<int32_t>(spec.visionBonus) * 10;
		score += static_cast<int32_t>(spec.hearingBonus) * 25;

		if (spec.isWalkman)
		{
			score += 20;
		}

		score += static_cast<int32_t>(spec.status) / 10;
		return score;
	}

	FaceItemSelection SelectBestFaceItems(
		const std::vector<FaceItemSpec>& specs,
		bool isDayTime,
		bool isUnderground,
		const std::vector<std::vector<uint8_t>>& compatMatrix)
	{
		FaceItemSelection best;
		int32_t bestScore = -1;

		const size_t n = specs.size();
		std::vector<int32_t> scores(n, -1);
		for (size_t i = 0; i < n; ++i)
		{
			scores[i] = ScoreFaceItem(specs[i], isDayTime, isUnderground);
		}

		// Evaluate all single eligible items
		for (size_t i = 0; i < n; ++i)
		{
			if (scores[i] > bestScore)
			{
				bestScore = scores[i];
				best.head1ItemIndex = specs[i].itemIndex;
				best.head2ItemIndex = -1;
			}
		}

		// Evaluate all compatible eligible pairs
		for (size_t i = 0; i < n; ++i)
		{
			if (scores[i] < 0)
			{
				continue;
			}
			for (size_t j = i + 1; j < n; ++j)
			{
				if (scores[j] < 0)
				{
					continue;
				}
				const bool compat =
					(i < compatMatrix.size() && j < compatMatrix[i].size() && compatMatrix[i][j] != 0u);
				if (!compat)
				{
					continue;
				}

				const int32_t pairScore = scores[i] + scores[j];
				if (pairScore > bestScore)
				{
					bestScore = pairScore;
					if (scores[i] >= scores[j])
					{
						best.head1ItemIndex = specs[i].itemIndex;
						best.head2ItemIndex = specs[j].itemIndex;
					}
					else
					{
						best.head1ItemIndex = specs[j].itemIndex;
						best.head2ItemIndex = specs[i].itemIndex;
					}
				}
			}
		}

		return best;
	}

	namespace
	{
		struct PocketState
		{
			bool occupied = false;
			uint16_t itemId = 0;
			bool stackable = false;
			uint8_t usedCount = 0;
			uint8_t maxCapacity = 0;
		};

		uint32_t CountFittingPockets(const PackItemSpec& item, size_t numPockets) noexcept
		{
			uint32_t count = 0;
			const size_t limit = (std::min)(numPockets, item.slotCapacity.size());
			for (size_t p = 0; p < limit; ++p)
			{
				if (item.slotCapacity[p] > 0u)
				{
					++count;
				}
			}
			return count;
		}

		bool IsPreferredZone(const PocketSpec& pocket, bool preferNonBackpack) noexcept
		{
			return preferNonBackpack ? !pocket.isBackpackPocket : pocket.isBackpackPocket;
		}
	}

	PocketPlan BuildPocketPlan(
		const std::vector<PocketSpec>& pockets,
		const std::vector<PackItemSpec>& items)
	{
		PocketPlan plan;
		plan.totalActivePockets = static_cast<uint32_t>(pockets.size());

		const size_t numPockets = pockets.size();
		const size_t numItems = items.size();

		std::vector<uint32_t> fittingCounts(numItems, 0);
		for (size_t i = 0; i < numItems; ++i)
		{
			fittingCounts[i] = CountFittingPockets(items[i], numPockets);
		}

		// Most-constrained-first ordering:
		// 1. Undroppable items first so they are guaranteed active slots whenever possible
		// 2. Items with fewer fitting active pockets (MRV) so scarce large/specialized slots are reserved
		// 3. Larger itemSize first
		// 4. Larger stack count first
		// 5. Original itemIndex for determinism
		std::vector<size_t> order(numItems);
		std::iota(order.begin(), order.end(), 0);
		std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
			const PackItemSpec& ia = items[a];
			const PackItemSpec& ib = items[b];
			if (ia.isUndroppable != ib.isUndroppable)
			{
				return ia.isUndroppable;
			}
			const bool aFits = fittingCounts[a] > 0;
			const bool bFits = fittingCounts[b] > 0;
			if (aFits != bFits)
			{
				return aFits;
			}
			if (fittingCounts[a] != fittingCounts[b])
			{
				return fittingCounts[a] < fittingCounts[b];
			}
			if (ia.itemSize != ib.itemSize)
			{
				return ia.itemSize > ib.itemSize;
			}
			if (ia.count != ib.count)
			{
				return ia.count > ib.count;
			}
			return ia.itemIndex < ib.itemIndex;
		});

		std::vector<PocketState> pocketStates(numPockets);

		for (size_t idx : order)
		{
			const PackItemSpec& item = items[idx];
			uint8_t remaining = item.count;

			// 1. Stack onto already-occupied active pockets holding the same stackable item
			if (item.stackable && remaining > 0u)
			{
				while (remaining > 0u)
				{
					size_t bestStackPocket = numPockets;
					uint8_t bestFreeSpace = 0;
					bool bestPrefZone = false;

					for (size_t p = 0; p < numPockets; ++p)
					{
						const PocketState& ps = pocketStates[p];
						if (!ps.occupied || !ps.stackable || ps.itemId != item.itemId)
						{
							continue;
						}
						if (p >= item.slotCapacity.size() || item.slotCapacity[p] == 0u)
						{
							continue;
						}
						const uint8_t effectiveCap = (std::min)(ps.maxCapacity, item.slotCapacity[p]);
						if (ps.usedCount >= effectiveCap)
						{
							continue;
						}
						const uint8_t freeSpace = static_cast<uint8_t>(effectiveCap - ps.usedCount);
						const bool prefZone = IsPreferredZone(pockets[p], item.preferNonBackpack);

						bool better = (bestStackPocket == numPockets);
						if (!better)
						{
							const bool fitsAll = (freeSpace >= remaining);
							const bool bestFitsAll = (bestFreeSpace >= remaining);
							if (fitsAll != bestFitsAll)
							{
								better = fitsAll;
							}
							else if (prefZone != bestPrefZone)
							{
								better = prefZone;
							}
							else if (freeSpace != bestFreeSpace)
							{
								better = freeSpace > bestFreeSpace;
							}
						}

						if (better)
						{
							bestStackPocket = p;
							bestFreeSpace = freeSpace;
							bestPrefZone = prefZone;
						}
					}

					if (bestStackPocket == numPockets)
					{
						break;
					}

					const uint8_t take = (std::min)(remaining, bestFreeSpace);
					pocketStates[bestStackPocket].usedCount = static_cast<uint8_t>(pocketStates[bestStackPocket].usedCount + take);
					plan.assignments.push_back(PocketAssignment{ item.itemIndex, pockets[bestStackPocket].invSlot, take });
					remaining = static_cast<uint8_t>(remaining - take);
				}
			}

			// 2. Place remaining units into best empty active pockets
			while (remaining > 0u)
			{
				size_t bestPocket = numPockets;
				uint8_t bestCap = 0;
				bool bestRestricted = false;
				bool bestPrefZone = false;

				for (size_t p = 0; p < numPockets; ++p)
				{
					if (pocketStates[p].occupied)
					{
						continue;
					}
					if (p >= item.slotCapacity.size())
					{
						continue;
					}
					const uint8_t cap = item.slotCapacity[p];
					if (cap == 0u)
					{
						continue;
					}

					const bool fitsAll = (cap >= remaining);
					const bool restricted = pockets[p].isRestricted;
					const bool prefZone = IsPreferredZone(pockets[p], item.preferNonBackpack);

					bool better = (bestPocket == numPockets);
					if (!better)
					{
						const bool bestFitsAll = (bestCap >= remaining);
						if (fitsAll != bestFitsAll)
						{
							better = fitsAll;
						}
						else if (fitsAll)
						{
							// Both pockets hold the entire remaining stack:
							// 1. Prefer class-restricted specialized pockets over general pockets
							// 2. Prefer tightest-fit capacity so small items don't waste huge pockets
							// 3. Prefer tactical zone (vest/thigh for combat items, backpack for utility)
							if (restricted != bestRestricted)
							{
								better = restricted;
							}
							else if (cap != bestCap)
							{
								better = cap < bestCap;
							}
							else if (prefZone != bestPrefZone)
							{
								better = prefZone;
							}
							else
							{
								better = pockets[p].invSlot < pockets[bestPocket].invSlot;
							}
						}
						else
						{
							// Partial fit: prefer largest chunk to minimize splitting, then restricted, then zone
							if (cap != bestCap)
							{
								better = cap > bestCap;
							}
							else if (restricted != bestRestricted)
							{
								better = restricted;
							}
							else if (prefZone != bestPrefZone)
							{
								better = prefZone;
							}
							else
							{
								better = pockets[p].invSlot < pockets[bestPocket].invSlot;
							}
						}
					}

					if (better)
					{
						bestPocket = p;
						bestCap = cap;
						bestRestricted = restricted;
						bestPrefZone = prefZone;
					}
				}

				if (bestPocket == numPockets)
				{
					break;
				}

				const uint8_t take = (std::min)(remaining, bestCap);
				pocketStates[bestPocket].occupied = true;
				pocketStates[bestPocket].itemId = item.itemId;
				pocketStates[bestPocket].stackable = item.stackable;
				pocketStates[bestPocket].usedCount = take;
				pocketStates[bestPocket].maxCapacity = bestCap;

				plan.assignments.push_back(PocketAssignment{ item.itemIndex, pockets[bestPocket].invSlot, take });
				remaining = static_cast<uint8_t>(remaining - take);
			}

			if (remaining > 0u)
			{
				plan.overflow.push_back(OverflowItem{ item.itemIndex, remaining });
				++plan.overflowItems;
				plan.overflowObjects += remaining;
				if (item.isUndroppable)
				{
					plan.undroppableOverflowObjects += remaining;
				}
			}
		}

		uint32_t freeCount = 0;
		for (const PocketState& ps : pocketStates)
		{
			if (!ps.occupied)
			{
				++freeCount;
			}
		}
		plan.freeActivePockets = freeCount;

		return plan;
	}

	bool IsBetterLbeEvaluation(const LbeLoadoutEvaluation& candidate, const LbeLoadoutEvaluation& currentBest) noexcept
	{
		// 1. Never overflow undroppable items if avoidable
		if (candidate.plan.undroppableOverflowObjects != currentBest.plan.undroppableOverflowObjects)
		{
			return candidate.plan.undroppableOverflowObjects < currentBest.plan.undroppableOverflowObjects;
		}
		// 2. Minimize total overflow objects
		if (candidate.plan.overflowObjects != currentBest.plan.overflowObjects)
		{
			return candidate.plan.overflowObjects < currentBest.plan.overflowObjects;
		}
		// 3. Minimize distinct overflow item stacks
		if (candidate.plan.overflowItems != currentBest.plan.overflowItems)
		{
			return candidate.plan.overflowItems < currentBest.plan.overflowItems;
		}
		// 4. Prefer having a backpack equipped in BPACKPOCKPOS (enables Drop Backpack and larger capacity)
		const bool candHasBackpack = (candidate.backpackItemIndex >= 0);
		const bool bestHasBackpack = (currentBest.backpackItemIndex >= 0);
		if (candHasBackpack != bestHasBackpack)
		{
			return candHasBackpack;
		}
		// 5. Prefer equipping both compatible CPACK + BPACK over only one
		const uint32_t candPacks = (candidate.combatPackItemIndex >= 0 ? 1u : 0u) + (candHasBackpack ? 1u : 0u);
		const uint32_t bestPacks = (currentBest.combatPackItemIndex >= 0 ? 1u : 0u) + (bestHasBackpack ? 1u : 0u);
		if (candPacks != bestPacks)
		{
			return candPacks > bestPacks;
		}
		// 6. Prefer more remaining free active pockets
		if (candidate.plan.freeActivePockets != currentBest.plan.freeActivePockets)
		{
			return candidate.plan.freeActivePockets > currentBest.plan.freeActivePockets;
		}
		// 7. Prefer more total active pockets
		return candidate.plan.totalActivePockets > currentBest.plan.totalActivePockets;
	}
}
