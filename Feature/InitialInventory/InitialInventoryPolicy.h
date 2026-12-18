#ifndef __FEATURE_INITIAL_INVENTORY_POLICY_H__
#define __FEATURE_INITIAL_INVENTORY_POLICY_H__

#include <cstdint>
#include <vector>

namespace InitialInventory
{
	constexpr uint32_t kDayStartHour = 7;
	constexpr uint32_t kDayEndHour = 21;

	inline bool IsDayTimeHour(uint32_t hour) noexcept
	{
		return (hour >= kDayStartHour && hour < kDayEndHour);
	}

	inline bool IsDayTimeMinute(uint32_t worldMinutes) noexcept
	{
		return IsDayTimeHour((worldMinutes % (24u * 60u)) / 60u);
	}

	inline bool AreLbePacksCompatible(uint32_t combatCombo, uint32_t backCombo) noexcept
	{
		return (combatCombo != 0u && backCombo != 0u && ((combatCombo & backCombo) != 0u));
	}

	struct FaceItemSpec
	{
		int32_t itemIndex = -1;
		int16_t nightVisionBonus = 0;
		int16_t dayVisionBonus = 0;
		int16_t brightLightVisionBonus = 0;
		int16_t caveVisionBonus = 0;
		int16_t visionBonus = 0;
		int16_t hearingBonus = 0;
		bool isGasMask = false;
		bool isScubaMask = false;
		bool isRobotRemote = false;
		bool isWalkman = false;
		uint8_t status = 100;
	};

	struct FaceItemSelection
	{
		int32_t head1ItemIndex = -1;
		int32_t head2ItemIndex = -1;
	};

	bool IsVisionGoggle(const FaceItemSpec& spec) noexcept;
	bool IsVisionGoggleBadForLight(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept;
	// Returns > 0 for vision goggles beneficial in the current light condition, or -1 if unsuitable/not a vision goggle.
	int32_t ScoreVisionGoggle(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept;

	bool IsFaceItemAllowedForLight(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept;
	int32_t ScoreFaceItem(const FaceItemSpec& spec, bool isDayTime, bool isUnderground) noexcept;

	// compatMatrix[i][j] != 0 means specs[i] and specs[j] are compatible face items.
	FaceItemSelection SelectBestFaceItems(
		const std::vector<FaceItemSpec>& specs,
		bool isDayTime,
		bool isUnderground,
		const std::vector<std::vector<uint8_t>>& compatMatrix);

	struct PocketSpec
	{
		int32_t invSlot = -1;
		bool isRestricted = false;
		bool isBackpackPocket = false;
	};

	struct PackItemSpec
	{
		int32_t itemIndex = -1;
		uint16_t itemId = 0;
		uint16_t itemSize = 0;
		uint8_t count = 1;
		bool stackable = false;
		bool preferNonBackpack = false;
		bool isUndroppable = false;
		// Indexed identically to the candidate's pockets vector:
		// 0 means the item cannot be placed in that pocket; >0 is the max stack count in that pocket.
		std::vector<uint8_t> slotCapacity;
	};

	struct PocketAssignment
	{
		int32_t itemIndex = -1;
		int32_t invSlot = -1;
		uint8_t count = 0;
	};

	struct OverflowItem
	{
		int32_t itemIndex = -1;
		uint8_t count = 0;
	};

	struct PocketPlan
	{
		std::vector<PocketAssignment> assignments;
		std::vector<OverflowItem> overflow;
		uint32_t undroppableOverflowObjects = 0;
		uint32_t overflowObjects = 0;
		uint32_t overflowItems = 0;
		uint32_t freeActivePockets = 0;
		uint32_t totalActivePockets = 0;
	};

	struct LbeLoadoutEvaluation
	{
		int32_t combatPackItemIndex = -1;
		int32_t backpackItemIndex = -1;
		PocketPlan plan;
	};

	PocketPlan BuildPocketPlan(
		const std::vector<PocketSpec>& pockets,
		const std::vector<PackItemSpec>& items);

	bool IsBetterLbeEvaluation(const LbeLoadoutEvaluation& candidate, const LbeLoadoutEvaluation& currentBest) noexcept;
}

#endif
