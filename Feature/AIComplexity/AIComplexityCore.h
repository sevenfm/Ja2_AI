#pragma once

#include <algorithm>
#include <cstdint>

namespace AIComplexity
{
	namespace Core
	{
		constexpr uint8_t kMinLevel = 0;
		constexpr uint8_t kMaxLevel = 3;

		constexpr int32_t kSeverePressurePermille = 1500;
		constexpr int32_t kOverPressurePermille = 1000;
		constexpr int32_t kUnderPressurePermille = 450;
		constexpr uint8_t kModerateDownStreak = 2;
		constexpr uint8_t kUpgradeUnderStreak = 4;
		constexpr uint8_t kInitialCooldownPeriods = 5;
		constexpr uint8_t kMaxCooldownPeriods = 16;
		constexpr uint8_t kBounceWindowPeriods = 4;
		constexpr uint8_t kNoRecentUpgrade = 255;

		constexpr int32_t kRTSeverePermille = 2000;
		constexpr int32_t kRTSevereOverCount = 3;

		struct State
		{
			uint8_t ubLevel;
			uint8_t ubOverStreak;
			uint8_t ubUnderStreak;
			uint8_t ubCooldown;
			uint8_t ubCooldownPeriod;
			uint8_t ubPeriodsSinceUpgrade;
		};

		inline void InitState(State* pState) noexcept
		{
			if (pState == nullptr)
			{
				return;
			}
			pState->ubLevel = kMaxLevel;
			pState->ubOverStreak = 0;
			pState->ubUnderStreak = 0;
			pState->ubCooldown = 0;
			pState->ubCooldownPeriod = kInitialCooldownPeriods;
			pState->ubPeriodsSinceUpgrade = kNoRecentUpgrade;
		}

		inline void ApplyDowngrade(State* pState) noexcept
		{
			if (pState->ubLevel > kMinLevel)
			{
				pState->ubLevel--;
			}
			pState->ubOverStreak = 0;
			pState->ubUnderStreak = 0;
			if (pState->ubPeriodsSinceUpgrade <= kBounceWindowPeriods)
			{
				const uint8_t ubDoubled = static_cast<uint8_t>(pState->ubCooldownPeriod * 2);
				pState->ubCooldownPeriod = (std::min)(kMaxCooldownPeriods, ubDoubled);
			}
			pState->ubCooldown = pState->ubCooldownPeriod;
			pState->ubPeriodsSinceUpgrade = kNoRecentUpgrade;
		}

		inline bool StepTurnBased(State* pState,
			int32_t iMaxDecisionMs,
			int32_t iTotalDecisionMs,
			int32_t iActiveAgents,
			int32_t iBudgetMaxMs,
			int32_t iBudgetAvgSoldierMs) noexcept
		{
			if (pState == nullptr)
			{
				return false;
			}

			if (pState->ubPeriodsSinceUpgrade < kNoRecentUpgrade)
			{
				pState->ubPeriodsSinceUpgrade++;
			}
			if (pState->ubCooldown > 0)
			{
				pState->ubCooldown--;
			}

			const int64_t iSafeAgents = (std::max)(1, iActiveAgents);
			const int64_t iSafeBudgetMax = (std::max)(1, iBudgetMaxMs);
			const int64_t iSafeBudgetTotal = static_cast<int64_t>((std::max)(1, iBudgetAvgSoldierMs)) * iSafeAgents;
			const int64_t iSafeMaxMs = (std::max)(0, iMaxDecisionMs);
			const int64_t iSafeTotalMs = (std::max)(0, iTotalDecisionMs);

			const int64_t iMaxPermille = (iSafeMaxMs * 1000LL) / iSafeBudgetMax;
			const int64_t iTotalPermille = (iSafeTotalMs * 1000LL) / iSafeBudgetTotal;
			const int64_t iPressure = (std::max)(iMaxPermille, iTotalPermille);

			if (iPressure >= kSeverePressurePermille)
			{
				if (pState->ubLevel > kMinLevel)
				{
					ApplyDowngrade(pState);
					return true;
				}
				pState->ubOverStreak = 0;
				pState->ubUnderStreak = 0;
				return false;
			}

			if (iPressure > kOverPressurePermille)
			{
				pState->ubUnderStreak = 0;
				if (pState->ubOverStreak < 255)
				{
					pState->ubOverStreak++;
				}
				if (pState->ubOverStreak >= kModerateDownStreak && pState->ubLevel > kMinLevel)
				{
					ApplyDowngrade(pState);
					return true;
				}
				return false;
			}

			if (iPressure <= kUnderPressurePermille)
			{
				pState->ubOverStreak = 0;
				if (pState->ubLevel < kMaxLevel && pState->ubCooldown == 0)
				{
					if (pState->ubUnderStreak < 255)
					{
						pState->ubUnderStreak++;
					}
					if (pState->ubUnderStreak >= kUpgradeUnderStreak)
					{
						pState->ubLevel++;
						pState->ubUnderStreak = 0;
						pState->ubPeriodsSinceUpgrade = 0;
						return true;
					}
				}
				else
				{
					pState->ubUnderStreak = 0;
				}
				return false;
			}

			// Deadband (45%..100%): hold steady
			pState->ubOverStreak = 0;
			pState->ubUnderStreak = 0;
			return false;
		}

		inline bool StepRealTime(State* pState,
			int32_t iWindowMaxMs,
			int32_t iWindowOverCount,
			int32_t iBudgetMaxMs) noexcept
		{
			if (pState == nullptr)
			{
				return false;
			}

			if (pState->ubPeriodsSinceUpgrade < kNoRecentUpgrade)
			{
				pState->ubPeriodsSinceUpgrade++;
			}
			if (pState->ubCooldown > 0)
			{
				pState->ubCooldown--;
			}

			const int64_t iSafeBudgetMax = (std::max)(1, iBudgetMaxMs);
			const int64_t iSafeMaxMs = (std::max)(0, iWindowMaxMs);
			const int64_t iMaxPermille = (iSafeMaxMs * 1000LL) / iSafeBudgetMax;

			if (iMaxPermille >= kRTSeverePermille || iWindowOverCount >= kRTSevereOverCount)
			{
				if (pState->ubLevel > kMinLevel)
				{
					ApplyDowngrade(pState);
					return true;
				}
				pState->ubOverStreak = 0;
				pState->ubUnderStreak = 0;
				return false;
			}

			if (iMaxPermille > kOverPressurePermille || iWindowOverCount >= 1)
			{
				pState->ubUnderStreak = 0;
				if (pState->ubOverStreak < 255)
				{
					pState->ubOverStreak++;
				}
				if (pState->ubOverStreak >= kModerateDownStreak && pState->ubLevel > kMinLevel)
				{
					ApplyDowngrade(pState);
					return true;
				}
				return false;
			}

			if (iMaxPermille <= kUnderPressurePermille && iWindowOverCount == 0)
			{
				pState->ubOverStreak = 0;
				if (pState->ubLevel < kMaxLevel && pState->ubCooldown == 0)
				{
					if (pState->ubUnderStreak < 255)
					{
						pState->ubUnderStreak++;
					}
					if (pState->ubUnderStreak >= kUpgradeUnderStreak)
					{
						pState->ubLevel++;
						pState->ubUnderStreak = 0;
						pState->ubPeriodsSinceUpgrade = 0;
						return true;
					}
				}
				else
				{
					pState->ubUnderStreak = 0;
				}
				return false;
			}

			pState->ubOverStreak = 0;
			pState->ubUnderStreak = 0;
			return false;
		}

		inline uint8_t ApplyClassOffset(uint8_t ubBaseLevel, int32_t iOffset) noexcept
		{
			const int32_t iAdjusted = static_cast<int32_t>(ubBaseLevel) + iOffset;
			const int32_t iClamped = (std::max)(static_cast<int32_t>(kMinLevel),
				(std::min)(static_cast<int32_t>(kMaxLevel), iAdjusted));
			return static_cast<uint8_t>(iClamped);
		}
	}
}
