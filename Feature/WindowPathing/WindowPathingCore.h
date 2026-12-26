#pragma once

#include <cstdint>

namespace WindowPathing
{
	namespace Core
	{
		// Per-tile runtime window-edge and ground-landing flags (stored separately
		// from gubWorldMovementCosts so TRAVELCOST_WALL stays intact for all
		// non-pathing callers).
		constexpr uint8_t kFlagTopLeftOpen = 0x01u;
		constexpr uint8_t kFlagTopLeftIntact = 0x02u;
		constexpr uint8_t kFlagTopRightOpen = 0x04u;
		constexpr uint8_t kFlagTopRightIntact = 0x08u;
		constexpr uint8_t kFlagLandingBlocked = 0x10u;

		// Cardinal direction indices matching JA2 world directions.
		constexpr int8_t kDirNorth = 0;
		constexpr int8_t kDirEast = 2;
		constexpr int8_t kDirSouth = 4;
		constexpr int8_t kDirWest = 6;

		// Alert status thresholds matching JA2 TacticalAI STATUS_*.
		constexpr int8_t kAlertGreen = 0;
		constexpr int8_t kAlertYellow = 1;
		constexpr int8_t kAlertRed = 2;
		constexpr int8_t kAlertBlack = 3;

		// A* travel cost weights (flat terrain = 10, fence = 40).
		constexpr uint8_t kTravelCostWindowOpen = 45u;
		constexpr uint8_t kTravelCostWindowIntact = 90u;

		// Minimum life above OKLIFE required before human AI will smash intact glass
		// (smashing deals 2..8 damage).
		constexpr int8_t kMinLifeMarginForIntactWindow = 15;

		enum class WindowStepKind : uint8_t
		{
			None = 0,
			Open = 1,
			Intact = 2
		};

		struct EligibilityInput
		{
			bool fFeatureEnabled;
			bool fCanJumpThroughWindows;
			bool fCanJumpThroughClosedWindows;
			bool fZombieCanJumpWindows;
			bool fPathingForPlayer;
			bool fIsZombie;
			bool fIsCombatHumanAI;
			int8_t bAlertStatus;
			bool fStealthMode;
			int8_t bLife;
			int8_t bOkLife;
			bool fBlinded;
			bool fDragging;
			bool fCrawlingOrProne;
		};

		struct Capabilities
		{
			bool fCanJumpOpen;
			bool fCanJumpIntact;
		};

		inline Capabilities EvaluateCapabilities(const EligibilityInput& input) noexcept
		{
			Capabilities caps = { false, false };

			if (!input.fFeatureEnabled || !input.fCanJumpThroughWindows || input.fPathingForPlayer)
			{
				return caps;
			}

			if (input.fBlinded || input.fDragging || input.fCrawlingOrProne)
			{
				return caps;
			}

			if (input.fIsZombie)
			{
				if (!input.fZombieCanJumpWindows)
				{
					return caps;
				}
				caps.fCanJumpOpen = true;
				caps.fCanJumpIntact = input.fCanJumpThroughClosedWindows;
				return caps;
			}

			if (!input.fIsCombatHumanAI)
			{
				return caps;
			}

			// Human AI: exclude GREEN patrols; allow open windows in YELLOW/RED/BLACK.
			if (input.bAlertStatus < kAlertYellow)
			{
				return caps;
			}

			caps.fCanJumpOpen = true;

			// Intact/closed windows require RED/BLACK combat, non-stealth, and sufficient HP.
			if (input.fCanJumpThroughClosedWindows &&
				input.bAlertStatus >= kAlertRed &&
				!input.fStealthMode &&
				input.bLife > (input.bOkLife + kMinLifeMarginForIntactWindow))
			{
				caps.fCanJumpIntact = true;
			}

			return caps;
		}

		// Turn-based full-AP hold for human AI: stop in front of a window if APs were already
		// spent this turn or if tiles were walked before reaching the window. Zombies and
		// real-time movement cross immediately.
		inline bool CanCrossWindowInStep(bool fIsTurnBased,
			bool fIsZombie,
			bool fHasFullAP,
			bool fAtStartOfMove) noexcept
		{
			if (!fIsTurnBased || fIsZombie)
			{
				return true;
			}

			return fHasFullAP && fAtStartOfMove;
		}

		// Given a cardinal step entering sDestGridNo in direction bDir, compute:
		// - *psWindowGridNo: tile owning the wall/window structure on that edge
		// - *psSrcGridNo: tile exited to enter sDestGridNo
		// - *pfTopLeftAxis: true for N/S (TOP_LEFT wall), false for E/W (TOP_RIGHT wall)
		// Returns false for diagonal directions or out-of-bounds coordinates.
		inline bool ResolveWindowEdge(int32_t sDestGridNo,
			int8_t bDir,
			int32_t iWorldCols,
			int32_t iWorldMax,
			int32_t* psWindowGridNo,
			int32_t* psSrcGridNo,
			bool* pfTopLeftAxis) noexcept
		{
			if (iWorldCols <= 0 || iWorldMax <= 0 || sDestGridNo < 0 || sDestGridNo >= iWorldMax)
			{
				return false;
			}

			const int32_t iDestCol = sDestGridNo % iWorldCols;
			int32_t sWindowGridNo = -1;
			int32_t sSrcGridNo = -1;
			bool fTopLeft = false;

			switch (bDir)
			{
			case kDirNorth:
				sWindowGridNo = sDestGridNo;
				sSrcGridNo = sDestGridNo + iWorldCols;
				fTopLeft = true;
				break;

			case kDirSouth:
				sWindowGridNo = sDestGridNo - iWorldCols;
				sSrcGridNo = sDestGridNo - iWorldCols;
				fTopLeft = true;
				break;

			case kDirWest:
				if (iDestCol + 1 >= iWorldCols)
				{
					return false;
				}
				sWindowGridNo = sDestGridNo;
				sSrcGridNo = sDestGridNo + 1;
				fTopLeft = false;
				break;

			case kDirEast:
				if (iDestCol <= 0)
				{
					return false;
				}
				sWindowGridNo = sDestGridNo - 1;
				sSrcGridNo = sDestGridNo - 1;
				fTopLeft = false;
				break;

			default:
				return false;
			}

			if (sWindowGridNo < 0 || sWindowGridNo >= iWorldMax ||
				sSrcGridNo < 0 || sSrcGridNo >= iWorldMax)
			{
				return false;
			}

			if (psWindowGridNo != nullptr)
			{
				*psWindowGridNo = sWindowGridNo;
			}
			if (psSrcGridNo != nullptr)
			{
				*psSrcGridNo = sSrcGridNo;
			}
			if (pfTopLeftAxis != nullptr)
			{
				*pfTopLeftAxis = fTopLeft;
			}
			return true;
		}

		// Query whether stepping into sDestGridNo in direction bDir crosses a jumpable window
		// onto a non-blocked landing tile.
		inline WindowStepKind QueryWindowStep(const uint8_t* pFlags,
			int32_t iWorldCols,
			int32_t iWorldMax,
			int32_t sDestGridNo,
			int8_t bDir) noexcept
		{
			if (pFlags == nullptr)
			{
				return WindowStepKind::None;
			}

			int32_t sWindowGridNo = -1;
			bool fTopLeft = false;
			if (!ResolveWindowEdge(sDestGridNo, bDir, iWorldCols, iWorldMax, &sWindowGridNo, nullptr, &fTopLeft))
			{
				return WindowStepKind::None;
			}

			if ((pFlags[sDestGridNo] & kFlagLandingBlocked) != 0u)
			{
				return WindowStepKind::None;
			}

			const uint8_t ubWindowFlags = pFlags[sWindowGridNo];
			if (fTopLeft)
			{
				if ((ubWindowFlags & kFlagTopLeftOpen) != 0u)
				{
					return WindowStepKind::Open;
				}
				if ((ubWindowFlags & kFlagTopLeftIntact) != 0u)
				{
					return WindowStepKind::Intact;
				}
			}
			else
			{
				if ((ubWindowFlags & kFlagTopRightOpen) != 0u)
				{
					return WindowStepKind::Open;
				}
				if ((ubWindowFlags & kFlagTopRightIntact) != 0u)
				{
					return WindowStepKind::Intact;
				}
			}

			return WindowStepKind::None;
		}

		inline uint8_t GetTravelCost(WindowStepKind eKind) noexcept
		{
			switch (eKind)
			{
			case WindowStepKind::Open:
				return kTravelCostWindowOpen;
			case WindowStepKind::Intact:
				return kTravelCostWindowIntact;
			default:
				return 0u;
			}
		}

		inline uint8_t ResolveAllowedTravelCost(WindowStepKind eKind,
			bool fCanJumpOpen,
			bool fCanJumpIntact) noexcept
		{
			if (eKind == WindowStepKind::Open && fCanJumpOpen)
			{
				return kTravelCostWindowOpen;
			}
			if (eKind == WindowStepKind::Intact && fCanJumpIntact)
			{
				return kTravelCostWindowIntact;
			}
			return 0u;
		}
	}
}
