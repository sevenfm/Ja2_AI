#ifndef __VEHICLE_MOVEMENT_CORE_H
#define __VEHICLE_MOVEMENT_CORE_H

#include <cctype>
#include <cstdint>
#include <cstring>

namespace VehicleMovementCore
{
	// Bit indices matching Strategic Movement.h direction enum:
	// NORTH_STRATEGIC_MOVE=0, EAST_STRATEGIC_MOVE=1, SOUTH_STRATEGIC_MOVE=2, WEST_STRATEGIC_MOVE=3
	constexpr uint8_t kRailEdgeNorth = (1u << 0);
	constexpr uint8_t kRailEdgeEast  = (1u << 1);
	constexpr uint8_t kRailEdgeSouth = (1u << 2);
	constexpr uint8_t kRailEdgeWest  = (1u << 3);

	// MvtTypes enum values from TableData/Vehicles.xml
	constexpr int32_t kMvtTypeFoot    = 0;
	constexpr int32_t kMvtTypeCar     = 1;
	constexpr int32_t kMvtTypeTruck   = 2;
	constexpr int32_t kMvtTypeTracked = 3;
	constexpr int32_t kMvtTypeAir     = 4;
	constexpr int32_t kMvtTypeRail    = 5;
	constexpr int32_t kMvtTypeWater   = 6;

	// Strategic travel times (minutes per sector)
	constexpr int32_t kRailTravelTimeMinutes = 25;
	constexpr int32_t kBoatTravelTimeMinutes = 35;

	inline bool IsRailMvtType(int32_t mvtType) noexcept
	{
		return mvtType == kMvtTypeRail;
	}

	inline bool IsWaterMvtType(int32_t mvtType) noexcept
	{
		return mvtType == kMvtTypeWater;
	}

	inline bool CanMvtTypeDriveInTactical(int32_t mvtType, bool globalAllowDriving) noexcept
	{
		if (!globalAllowDriving)
		{
			return false;
		}
		if (IsRailMvtType(mvtType))
		{
			return false;
		}
		return true;
	}

	// Parses directional rail string such as "N,S", "E,W", "N|E|S|W", "NORTH,SOUTH", or compact "NS"/"NESW" (case-insensitive).
	// Unrecognized tokens such as "NONE" or "0" produce 0.
	inline uint8_t ParseRailDirectionMask(const char* text) noexcept
	{
		if (text == nullptr)
		{
			return 0;
		}

		uint8_t mask = 0;
		const char* p = text;
		while (*p != '\0')
		{
			while (*p != '\0' && (std::isspace(static_cast<unsigned char>(*p)) || *p == ',' || *p == '|' || *p == ';'))
			{
				++p;
			}
			if (*p == '\0')
			{
				break;
			}

			char tok[16];
			std::size_t len = 0;
			while (*p != '\0' && !std::isspace(static_cast<unsigned char>(*p)) && *p != ',' && *p != '|' && *p != ';')
			{
				if (len + 1 < sizeof(tok))
				{
					tok[len++] = static_cast<char>(std::toupper(static_cast<unsigned char>(*p)));
				}
				++p;
			}
			tok[len] = '\0';

			if (std::strcmp(tok, "NORTH") == 0)      { mask |= kRailEdgeNorth; continue; }
			if (std::strcmp(tok, "EAST") == 0)       { mask |= kRailEdgeEast;  continue; }
			if (std::strcmp(tok, "SOUTH") == 0)      { mask |= kRailEdgeSouth; continue; }
			if (std::strcmp(tok, "WEST") == 0)       { mask |= kRailEdgeWest;  continue; }

			// Compact token made exclusively of N/E/S/W letters (e.g. "N", "NS", "NESW")
			bool allDirLetters = (len > 0);
			uint8_t tokMask = 0;
			for (std::size_t i = 0; i < len; ++i)
			{
				switch (tok[i])
				{
				case 'N': tokMask |= kRailEdgeNorth; break;
				case 'E': tokMask |= kRailEdgeEast;  break;
				case 'S': tokMask |= kRailEdgeSouth; break;
				case 'W': tokMask |= kRailEdgeWest;  break;
				default:  allDirLetters = false;     break;
				}
			}
			if (allDirLetters)
			{
				mask |= tokMask;
			}
		}
		return mask;
	}

	// Parses optional <RailDir> text ("0".."7" or N/NE/E/SE/S/SW/W/NW) into JA2 WorldDirections (0..7), or -1 if invalid.
	// JA2 WorldDirections: NORTH=0, NORTHEAST=1, EAST=2, SOUTHEAST=3, SOUTH=4, SOUTHWEST=5, WEST=6, NORTHWEST=7.
	inline int8_t ParseRailDirection(const char* text) noexcept
	{
		if (text == nullptr)
		{
			return -1;
		}

		while (*text != '\0' && std::isspace(static_cast<unsigned char>(*text)))
		{
			++text;
		}
		if (*text == '\0')
		{
			return -1;
		}

		// Trim trailing whitespace into small stack buffer
		char buf[16];
		std::size_t len = 0;
		while (text[len] != '\0' && !std::isspace(static_cast<unsigned char>(text[len])) && len + 1 < sizeof(buf))
		{
			buf[len] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[len])));
			++len;
		}
		buf[len] = '\0';

		if (len == 1 && buf[0] >= '0' && buf[0] <= '7')
		{
			return static_cast<int8_t>(buf[0] - '0');
		}
		if (std::strcmp(buf, "N") == 0 || std::strcmp(buf, "NORTH") == 0)         return 0;
		if (std::strcmp(buf, "NE") == 0 || std::strcmp(buf, "NORTHEAST") == 0)    return 1;
		if (std::strcmp(buf, "E") == 0 || std::strcmp(buf, "EAST") == 0)          return 2;
		if (std::strcmp(buf, "SE") == 0 || std::strcmp(buf, "SOUTHEAST") == 0)    return 3;
		if (std::strcmp(buf, "S") == 0 || std::strcmp(buf, "SOUTH") == 0)         return 4;
		if (std::strcmp(buf, "SW") == 0 || std::strcmp(buf, "SOUTHWEST") == 0)    return 5;
		if (std::strcmp(buf, "W") == 0 || std::strcmp(buf, "WEST") == 0)          return 6;
		if (std::strcmp(buf, "NW") == 0 || std::strcmp(buf, "NORTHWEST") == 0)    return 7;

		return -1;
	}

	inline bool HasRailEdge(uint8_t sectorRailMask, uint8_t strategicDir) noexcept
	{
		if (strategicDir > 3)
		{
			return false;
		}
		return (sectorRailMask & static_cast<uint8_t>(1u << strategicDir)) != 0;
	}

	// Computes adjacent sector index (0..255, layout: (y-1)*16 + (x-1)) for strategicDir 0..3 (N,E,S,W).
	// Returns false if moving in strategicDir steps off the 16x16 strategic map.
	inline bool TryGetAdjacentSectorId(uint8_t ubSector, uint8_t strategicDir, uint8_t* pDestSector) noexcept
	{
		if (pDestSector == nullptr || strategicDir > 3)
		{
			return false;
		}
		const int x = (ubSector & 0x0F);
		const int y = (ubSector >> 4);
		int nx = x;
		int ny = y;
		switch (strategicDir)
		{
		case 0: ny -= 1; break; // NORTH
		case 1: nx += 1; break; // EAST
		case 2: ny += 1; break; // SOUTH
		case 3: nx -= 1; break; // WEST
		default: return false;
		}
		if (nx < 0 || nx >= 16 || ny < 0 || ny >= 16)
		{
			return false;
		}
		*pDestSector = static_cast<uint8_t>((ny << 4) | nx);
		return true;
	}

	// Water vehicles can move on water->water and escape ground->water, but can never step water->ground.
	inline bool CanWaterVehicleStep(bool fCurIsWater, bool fNextIsWater) noexcept
	{
		if (fCurIsWater && !fNextIsWater)
		{
			return false;
		}
		return true;
	}
}

#endif
