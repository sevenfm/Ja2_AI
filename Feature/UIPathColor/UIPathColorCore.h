#pragma once

#include <cstdint>

namespace UIPathColor
{
	enum Mode : uint8_t
	{
		kModeStance = 0,
		kModeAttackAP = 1,
		kModeCover = 2
	};

	// Matches sFootOrder[5] = { GREENSTEPSTART, PURPLESTEPSTART, BLUESTEPSTART, ORANGESTEPSTART, REDSTEPSTART }
	enum FootColorIndex : int16_t
	{
		kFootGreen = 0,
		kFootPurple = 1,
		kFootBlue = 2,
		kFootOrange = 3,
		kFootRed = 4
	};

	// Matches DisplayCover.h COVER_VALUES
	enum CoverLevel : int8_t
	{
		kCoverNone = 0,
		kCoverMin = 1,
		kCoverMed = 2,
		kCoverMax = 3
	};

	struct AttackAPThresholds
	{
		bool fValid;
		int16_t sHipAP;
		int16_t sRaisedAP;
		int16_t sFullAimAP;
	};

	inline uint8_t SanitizeMode(uint8_t ubRawMode) noexcept
	{
		return (ubRawMode <= kModeCover) ? ubRawMode : static_cast<uint8_t>(kModeStance);
	}

	inline int16_t SelectAttackStepColorIndex(
		int16_t sMoveAP,
		int16_t sAPBudget,
		const AttackAPThresholds& thresholds) noexcept
	{
		if (sMoveAP > sAPBudget)
		{
			return kFootRed;
		}

		const int16_t sRemaining = static_cast<int16_t>(sAPBudget - sMoveAP);

		if (thresholds.sFullAimAP >= 0 && sRemaining >= thresholds.sFullAimAP)
		{
			return kFootGreen;
		}

		if (thresholds.sRaisedAP >= 0 && sRemaining >= thresholds.sRaisedAP)
		{
			return kFootPurple;
		}

		if (thresholds.sHipAP >= 0 && sRemaining >= thresholds.sHipAP)
		{
			return kFootBlue;
		}

		return kFootOrange;
	}

	inline int16_t SelectCoverStepColorIndex(
		int16_t sMoveAP,
		int16_t sAPBudget,
		int8_t bCover,
		bool fStandingOnly) noexcept
	{
		if (sMoveAP > sAPBudget)
		{
			return kFootRed;
		}

		if (fStandingOnly)
		{
			return (bCover >= kCoverMax) ? kFootGreen : kFootOrange;
		}

		if (bCover >= kCoverMax)
		{
			return kFootGreen;
		}
		if (bCover == kCoverMed)
		{
			return kFootPurple;
		}
		if (bCover == kCoverMin)
		{
			return kFootBlue;
		}

		return kFootOrange;
	}
}
