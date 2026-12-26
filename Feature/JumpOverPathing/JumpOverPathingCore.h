#ifndef __JUMP_OVER_PATHING_CORE_H
#define __JUMP_OVER_PATHING_CORE_H

#include <cstdint>

namespace JumpOverPathing
{
	namespace Core
	{
		// JA2 cardinal direction indices (matching Isometric Utils.h)
		static const int8_t kDirNorth = 0;
		static const int8_t kDirEast = 2;
		static const int8_t kDirSouth = 4;
		static const int8_t kDirWest = 6;

		// JA2 alert status threshold (STATUS_YELLOW == 1)
		static const int8_t kAlertYellow = 1;

		// Per-tile 7-bit runtime sidecar bitmask (1 byte per tile)
		static const uint8_t kFlagGroundMidJumpable    = 0x01u;
		static const uint8_t kFlagGroundHasLowObstacle = 0x02u;
		static const uint8_t kFlagGroundWallTopLeft    = 0x04u;
		static const uint8_t kFlagGroundWallTopRight   = 0x08u;
		static const uint8_t kFlagGroundLandingValid   = 0x10u;
		static const uint8_t kFlagRoofMidJumpable      = 0x20u;
		static const uint8_t kFlagRoofLandingValid     = 0x40u;

		// A* travel costs for 2-tile AI jumps (A -> M -> B)
		// Slightly above TRAVELCOST_FENCE (40) for normal obstacles/gaps/mines;
		// high cost for prone soldiers so AI walks around whenever a reasonable detour exists.
		static const uint8_t kTravelCostJumpOver      = 45u;
		static const uint8_t kTravelCostJumpOverProne = 150u;

		inline bool IsCardinalDir(int8_t bDir)
		{
			return (bDir == kDirNorth || bDir == kDirEast || bDir == kDirSouth || bDir == kDirWest);
		}

		// Checks whether a ground wall or closed door blocks either edge (A->M or M->B)
		// of a 2-tile cardinal jump.
		//
		// JA2 wall edge ownership (TileEngine/worlddef.cpp):
		//   Entering dst heading NORTH crosses TOP_LEFT on dst.
		//   Entering dst heading SOUTH crosses TOP_LEFT on src (dst - WORLD_COLS).
		//   Entering dst heading WEST  crosses TOP_RIGHT on dst.
		//   Entering dst heading EAST  crosses TOP_RIGHT on src (dst - 1).
		inline bool HasGroundWallBlockingJump(uint8_t ubFromFlags,
			uint8_t ubMidFlags,
			uint8_t ubLandFlags,
			int8_t bDir)
		{
			switch (bDir)
			{
			case kDirNorth:
				return ((ubMidFlags & kFlagGroundWallTopLeft) != 0u) ||
					((ubLandFlags & kFlagGroundWallTopLeft) != 0u);
			case kDirSouth:
				return ((ubFromFlags & kFlagGroundWallTopLeft) != 0u) ||
					((ubMidFlags & kFlagGroundWallTopLeft) != 0u);
			case kDirWest:
				return ((ubMidFlags & kFlagGroundWallTopRight) != 0u) ||
					((ubLandFlags & kFlagGroundWallTopRight) != 0u);
			case kDirEast:
				return ((ubFromFlags & kFlagGroundWallTopRight) != 0u) ||
					((ubMidFlags & kFlagGroundWallTopRight) != 0u);
			default:
				return true;
			}
		}

		struct EligibilityInput
		{
			bool fFeatureEnabled;
			bool fPathingForPlayer;
			bool fIsCombatHumanAI;
			bool fHasHopFenceAnim;
			int8_t bAlertStatus;
			bool fBlinded;
			bool fDragging;
			bool fInWater;
			bool fCrawlingOrProne;
		};

		inline bool CanUseJumpOverPathing(const EligibilityInput& input)
		{
			if (!input.fFeatureEnabled || input.fPathingForPlayer)
			{
				return false;
			}

			if (!input.fIsCombatHumanAI || !input.fHasHopFenceAnim)
			{
				return false;
			}

			if (input.bAlertStatus < kAlertYellow)
			{
				return false;
			}

			if (input.fBlinded || input.fDragging || input.fInWater || input.fCrawlingOrProne)
			{
				return false;
			}

			return true;
		}

		struct JumpStepInput
		{
			int8_t bDir;
			int8_t bLevel;
			uint8_t ubFromFlags;
			uint8_t ubMidFlags;
			uint8_t ubLandFlags;
			uint8_t ubFromHeight;
			uint8_t ubMidHeight;
			uint8_t ubLandHeight;
			bool fFromIsWater;
			bool fLandIsWater;
			bool fLandMoveCostPassable;
			bool fMidIsObstacle;
			bool fMidIsDeepOrKneeWater;
			bool fMidIsKnownMine;
			bool fPathAroundPeople;
			bool fMidHasProneSoldier;
			bool fMidHasBlockingNonProneSoldier;
		};

		// Evaluates whether a 2-tile jump A -> M -> B is a valid jump-over step.
		// Returns 0 if not a jump-over step (or invalid), kTravelCostJumpOver (45) for
		// roof gaps/obstacles, low ground obstacles, terrain ditches, 1-tile water gaps,
		// and known mines, or kTravelCostJumpOverProne (150) for prone blocking soldiers.
		inline uint8_t EvaluateJumpOverStep(const JumpStepInput& input)
		{
			if (!IsCardinalDir(input.bDir) || (input.bLevel != 0 && input.bLevel != 1))
			{
				return 0u;
			}

			if (input.ubLandHeight != input.ubFromHeight)
			{
				return 0u;
			}

			if (input.fMidHasBlockingNonProneSoldier)
			{
				return 0u;
			}

			if (!input.fLandMoveCostPassable)
			{
				return 0u;
			}

			if (input.bLevel == 0)
			{
				if (input.fFromIsWater)
				{
					return 0u;
				}

				if ((input.ubLandFlags & kFlagGroundLandingValid) == 0u)
				{
					return 0u;
				}

				if (HasGroundWallBlockingJump(input.ubFromFlags, input.ubMidFlags, input.ubLandFlags, input.bDir))
				{
					return 0u;
				}

				if ((input.ubMidFlags & kFlagGroundMidJumpable) == 0u)
				{
					return 0u;
				}

				// 1-tile low ground obstacle
				if (input.fMidIsObstacle && ((input.ubMidFlags & kFlagGroundHasLowObstacle) != 0u))
				{
					return kTravelCostJumpOver;
				}

				// 1-tile lower terrain ditch/pit (never jump through a higher cliff ridge)
				if (input.ubMidHeight < input.ubFromHeight)
				{
					return kTravelCostJumpOver;
				}

				// 1-tile waist-deep or deep-water gap between dry land
				if (input.fMidIsDeepOrKneeWater && !input.fLandIsWater)
				{
					return kTravelCostJumpOver;
				}

				// 1-tile known mine / blue flag
				if (input.fMidIsKnownMine)
				{
					return kTravelCostJumpOver;
				}

				// 1-tile prone soldier blocking access (high cost: walk around when possible)
				if (input.fPathAroundPeople && input.fMidHasProneSoldier)
				{
					return kTravelCostJumpOverProne;
				}

				return 0u;
			}

			// Roof level (bLevel == 1)
			if ((input.ubLandFlags & kFlagRoofLandingValid) == 0u)
			{
				return 0u;
			}

			if ((input.ubMidFlags & kFlagRoofMidJumpable) == 0u)
			{
				return 0u;
			}

			// 1-tile roof gap or low roof obstacle
			if (input.fMidIsObstacle)
			{
				return kTravelCostJumpOver;
			}

			// 1-tile known mine / blue flag on roof
			if (input.fMidIsKnownMine)
			{
				return kTravelCostJumpOver;
			}

			// 1-tile prone soldier blocking roof passage
			if (input.fPathAroundPeople && input.fMidHasProneSoldier)
			{
				return kTravelCostJumpOverProne;
			}

			return 0u;
		}
	}
}

#endif
