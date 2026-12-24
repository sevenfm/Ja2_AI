#pragma once

#include <cstdint>
#include <vector>

namespace AIVisibilityGrid
{
	// Per-tile stance visibility bitmask (matching JA2 ANIM_PRONE / ANIM_CROUCH / ANIM_STAND).
	constexpr uint8_t VIS_NONE   = 0x00u;
	constexpr uint8_t VIS_PRONE  = 0x01u;
	constexpr uint8_t VIS_CROUCH = 0x02u;
	constexpr uint8_t VIS_STAND  = 0x04u;
	constexpr uint8_t VIS_ALL    = VIS_PRONE | VIS_CROUCH | VIS_STAND;

	// Directional edge opacity (stored on East/+X border for TOP_RIGHT walls, South/+Y border for TOP_LEFT walls).
	constexpr uint8_t EDGE_OPEN   = 0u;
	constexpr uint8_t EDGE_WINDOW = 1u;
	constexpr uint8_t EDGE_SOLID  = 2u;

	// TileSummary::flags bitfield.
	constexpr uint8_t TILE_HAS_ROOF         = 0x01u;
	constexpr uint8_t TILE_HAS_TREE         = 0x02u;
	constexpr uint8_t TILE_SMOKE_GROUND     = 0x04u;
	constexpr uint8_t TILE_SMOKE_ROOF       = 0x08u;
	constexpr uint8_t TILE_ROOF_EAST_SOLID  = 0x10u;
	constexpr uint8_t TILE_ROOF_SOUTH_SOLID = 0x20u;

	// JA2 LOS height constants (mirrors Tactical/LOS.h).
	constexpr float PRONE_Z         = 31.0f;
	constexpr float CROUCH_Z        = 111.0f;
	constexpr float STAND_Z         = 175.0f;
	constexpr float WALL_HEIGHT     = 256.0f;
	constexpr float CUBE_HEIGHT     = 64.0f;
	constexpr float WINDOW_BOTTOM_Z = 87.0f;
	constexpr float WINDOW_TOP_Z    = 220.0f;

	// Smoke sight attenuation per traversed smoke tile (in tiles) for non-thermal observers.
	constexpr float SMOKE_TILE_PENALTY = 5.0f;

	// Compact 8-byte per-tile geometry summary (200 KB on a 160x160 map).
	struct TileSummary
	{
		uint16_t landHeight;   // terrain elevation in JA2 height units
		uint8_t  groundCubes;  // 0..4 solid center-blocking height on ground level
		uint8_t  roofCubes;    // 0..4 solid center-blocking height on roof level
		uint8_t  eastEdge;     // EDGE_* on +X border (between (x, y) and (x+1, y)), ground level
		uint8_t  southEdge;    // EDGE_* on +Y border (between (x, y) and (x, y+1)), ground level
		uint8_t  flags;        // TILE_* bitmask
		uint8_t  treePenalty;  // sight reduction in 1/10ths of a tile (0 if no tree)
	};

	struct ObserverSpec
	{
		int32_t x;
		int32_t y;
		int8_t  level;         // 0 = ground, 1 = roof
		uint8_t sightRange;    // vision radius in tiles
		bool    thermalOptics; // true -> ignores smoke attenuation

		bool operator==(const ObserverSpec& other) const noexcept
		{
			return x == other.x &&
				y == other.y &&
				level == other.level &&
				sightRange == other.sightRange &&
				thermalOptics == other.thermalOptics;
		}

		bool operator<(const ObserverSpec& other) const noexcept
		{
			if (x != other.x) return x < other.x;
			if (y != other.y) return y < other.y;
			if (level != other.level) return level < other.level;
			if (sightRange != other.sightRange) return sightRange < other.sightRange;
			return thermalOptics < other.thermalOptics;
		}
	};

	inline size_t VisIndex(int32_t gridNo, int8_t level) noexcept
	{
		return static_cast<size_t>(gridNo) * 2u + static_cast<size_t>(level);
	}

	// Builds a combined 2.5D stance visibility map for all observers.
	// outVisMask is resized to 2 * cols * rows (indexed by VisIndex(gridNo, level)) and zeroed before accumulation.
	void BuildVisibilityMap(
		int32_t cols,
		int32_t rows,
		const TileSummary* tiles,
		const ObserverSpec* observers,
		size_t observerCount,
		uint16_t maxLandHeight,
		std::vector<uint8_t>& outVisMask);
}
