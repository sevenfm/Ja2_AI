#pragma once

#include <cstdint>

namespace WireFencePathing
{
	// Per-tile bitmask stored in the runtime sidecar (ground level bLevel == 0 only).
	constexpr uint8_t kFlagCuttableWireNS = 0x01u;     // TOP_LEFT wire fence: crossed NORTH/SOUTH
	constexpr uint8_t kFlagCuttableWireEW = 0x02u;     // TOP_RIGHT wire fence: crossed EAST/WEST
	constexpr uint8_t kFlagCuttableConcertina = 0x04u; // Cuttable concertina wire: crossed N/E/S/W

	constexpr uint8_t kFlagCuttableWireMask = kFlagCuttableWireNS | kFlagCuttableWireEW;

	// High A* travel cost penalty (~15 flat tiles detour) so AI prefers open gates/gaps
	// and cuts intact fences only when the detour is large or the route is sealed off.
	constexpr uint8_t kTravelCostCutWireFence = 150u;

	// Cardinal direction values matching JA2 WorldDirections (NORTH=0, EAST=2, SOUTH=4, WEST=6).
	constexpr int kDirNorth = 0;
	constexpr int kDirEast = 2;
	constexpr int kDirSouth = 4;
	constexpr int kDirWest = 6;

	struct WirecutterEligibilityInput
	{
		bool fEnabled;
		bool fPathingForPlayer;
		bool fIsCombatHumanAI;
		bool fSupportsCutAnim;
		bool fHasWirecutters;
		bool fBlinded;
		bool fDragging;
		bool fInWater;
		bool fIsProne;
		bool fIsCrawlingMode;
		int8_t bLevel;
		bool fAlertRedOrBlack;
		bool fIsSeekEnemyOrder;
		bool fIsStaticOrOnCallOrder;
		bool fRushAttack;
		bool fDefendingGarrison;
		bool fGarrisonAggressive;
	};

	inline bool IsCardinalDirection(int iDir)
	{
		return iDir == kDirNorth || iDir == kDirEast || iDir == kDirSouth || iDir == kDirWest;
	}

	inline bool CanUseWirecutterPathing(const WirecutterEligibilityInput& input)
	{
		if (!input.fEnabled ||
			input.fPathingForPlayer ||
			!input.fIsCombatHumanAI ||
			!input.fSupportsCutAnim ||
			!input.fHasWirecutters ||
			input.fBlinded ||
			input.fDragging ||
			input.fInWater ||
			input.fIsProne ||
			input.fIsCrawlingMode ||
			input.bLevel != 0 ||
			!input.fAlertRedOrBlack)
		{
			return false;
		}

		if (input.fDefendingGarrison)
		{
			return input.fRushAttack || (input.fGarrisonAggressive && !input.fIsStaticOrOnCallOrder);
		}

		return input.fIsSeekEnemyOrder || input.fRushAttack;
	}

	inline bool CanEnterCuttableTile(uint8_t ubTileFlags, int iDir)
	{
		if (ubTileFlags == 0u || !IsCardinalDirection(iDir))
		{
			return false;
		}

		if ((ubTileFlags & kFlagCuttableConcertina) != 0u)
		{
			return true;
		}

		if ((ubTileFlags & kFlagCuttableWireNS) != 0u &&
			(iDir == kDirNorth || iDir == kDirSouth))
		{
			return true;
		}

		if ((ubTileFlags & kFlagCuttableWireEW) != 0u &&
			(iDir == kDirEast || iDir == kDirWest))
		{
			return true;
		}

		return false;
	}

	inline bool CanExitCuttableTile(uint8_t ubTileFlags, int iDir)
	{
		if (ubTileFlags == 0u || (ubTileFlags & kFlagCuttableConcertina) != 0u)
		{
			return true;
		}

		// Match post-cut worlddef.cpp TRAVELCOST_NOT_STANDING rules:
		// TOP_LEFT wire fences block EAST/WEST along the fence line;
		// TOP_RIGHT wire fences block NORTH/SOUTH along the fence line.
		if ((ubTileFlags & kFlagCuttableWireNS) != 0u &&
			(iDir == kDirEast || iDir == kDirWest))
		{
			return false;
		}

		if ((ubTileFlags & kFlagCuttableWireEW) != 0u &&
			(iDir == kDirNorth || iDir == kDirSouth))
		{
			return false;
		}

		return true;
	}

	inline bool IsCuttableWireFenceOnly(uint8_t ubTileFlags)
	{
		return (ubTileFlags & kFlagCuttableWireMask) != 0u;
	}

	inline uint8_t GetCuttableStepTravelCost(uint8_t ubTileFlags, int iDir)
	{
		return CanEnterCuttableTile(ubTileFlags, iDir) ? kTravelCostCutWireFence : 0u;
	}
}
