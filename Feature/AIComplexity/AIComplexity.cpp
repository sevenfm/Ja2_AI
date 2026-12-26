#include <algorithm>
#include <cstdio>
#include <cstring>

#include "Feature/AIComplexity/AIComplexity.h"
#include "Feature/AIComplexity/AIComplexityCore.h"

#include "sgp.h"
#include "GameSettings.h"
#include "Overhead.h"
#include "Soldier Control.h"
#include "Soldier macros.h"
#include "Timer Control.h"
#include "strategicmap.h"
#include "TacticalAI/ai.h"
#include "TacticalAI/AIInternals.h"

namespace AIComplexity
{
	namespace
	{
		constexpr UINT8 kMinLevel = Core::kMinLevel;
		constexpr UINT8 kMaxLevel = Core::kMaxLevel;

		// Real-time controller windowing constants
		constexpr INT64 kRTWindowDurationUs = 3000000LL;
		constexpr INT64 kRTMinEarlyFlushUs = 1000000LL;
		constexpr UINT32 kRTMinWindowDecisions = 4;

		struct TBRoundAccumulator
		{
			INT32 iCombatTurn;
			INT64 iTotalUs;
			INT64 iMaxUs;
			UINT32 uiDecisions;
			UINT8 ubUniqueDeciders;
			BOOLEAN fDeciderSeen[MAXMERCS];
		};

		struct RTWindowAccumulator
		{
			INT64 iWindowStartUs;
			INT64 iMaxUs;
			UINT32 uiDecisions;
			INT32 iOverCount;
		};

		AdaptiveState sTBState = { kMaxLevel, 0, 0, 0, Core::kInitialCooldownPeriods, Core::kNoRecentUpgrade };
		AdaptiveState sRTState = { kMaxLevel, 0, 0, 0, Core::kInitialCooldownPeriods, Core::kNoRecentUpgrade };
		TBRoundAccumulator sTBRound = {};
		RTWindowAccumulator sRTWindow = {};

		Core::State ToCoreState(const AdaptiveState& src) noexcept
		{
			Core::State dst = {
				src.ubLevel,
				src.ubOverStreak,
				src.ubUnderStreak,
				src.ubCooldown,
				src.ubCooldownPeriod,
				src.ubPeriodsSinceUpgrade
			};
			return dst;
		}

		void FromCoreState(const Core::State& src, AdaptiveState* pDst) noexcept
		{
			pDst->ubLevel = src.ubLevel;
			pDst->ubOverStreak = src.ubOverStreak;
			pDst->ubUnderStreak = src.ubUnderStreak;
			pDst->ubCooldown = src.ubCooldown;
			pDst->ubCooldownPeriod = src.ubCooldownPeriod;
			pDst->ubPeriodsSinceUpgrade = src.ubPeriodsSinceUpgrade;
		}

		INT16 sTrackedSectorX = -1;
		INT16 sTrackedSectorY = -1;
		INT8 sTrackedSectorZ = -1;

		void ClearTBRound() noexcept
		{
			sTBRound.iCombatTurn = -1;
			sTBRound.iTotalUs = 0;
			sTBRound.iMaxUs = 0;
			sTBRound.uiDecisions = 0;
			sTBRound.ubUniqueDeciders = 0;
			std::memset(sTBRound.fDeciderSeen, 0, sizeof(sTBRound.fDeciderSeen));
		}

		void ClearRTWindow(INT64 iNowUs) noexcept
		{
			sRTWindow.iWindowStartUs = iNowUs;
			sRTWindow.iMaxUs = 0;
			sRTWindow.uiDecisions = 0;
			sRTWindow.iOverCount = 0;
		}

		void EnsureSectorSynced()
		{
			if (sTrackedSectorX != gWorldSectorX ||
				sTrackedSectorY != gWorldSectorY ||
				sTrackedSectorZ != gbWorldSectorZ)
			{
				Reset();
				sTrackedSectorX = gWorldSectorX;
				sTrackedSectorY = gWorldSectorY;
				sTrackedSectorZ = gbWorldSectorZ;
			}
		}

		INT32 CountActiveCombatAIAgents()
		{
			INT32 iCount = 0;
			for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
			{
				SOLDIERTYPE* pMerc = MercSlots[uiLoop];
				if (pMerc == nullptr || !pMerc->bActive || !pMerc->bInSector)
				{
					continue;
				}
				if (pMerc->bTeam == OUR_TEAM)
				{
					continue;
				}
				// Count active combat AI teams; ignore peaceful civilians so large towns don't inflate the budget
				if (pMerc->bTeam == CIV_TEAM && pMerc->aiData.bNeutral)
				{
					continue;
				}
				if (pMerc->stats.bLife < OKLIFE || pMerc->bCollapsed || pMerc->IsPOW())
				{
					continue;
				}
				if ((pMerc->flags.uiStatusFlags & SOLDIER_VEHICLE) && !TANK(pMerc))
				{
					continue;
				}
				++iCount;
			}
			return iCount;
		}

		INT64 ClampDecisionUs(INT64 iDecisionUs, INT32 iBudgetMaxMs, INT32 iMultiplier, INT32 iFloorMs) noexcept
		{
			if (iDecisionUs < 0)
			{
				return 0;
			}
			const INT64 iCapMs = (std::max)(static_cast<INT64>(iFloorMs), static_cast<INT64>(iBudgetMaxMs) * iMultiplier);
			const INT64 iCapUs = iCapMs * 1000LL;
			return (std::min)(iDecisionUs, iCapUs);
		}

		void EvaluateCompletedTBRound()
		{
			if (sTBRound.uiDecisions == 0)
			{
				ClearTBRound();
				return;
			}

			if (!gGameExternalOptions.fDynamicAIComplexity)
			{
				ClearTBRound();
				return;
			}

			const INT32 iBudgetMaxMs = (std::max)(50, static_cast<INT32>(gGameExternalOptions.usDynamicAITBMaxDecisionMs));
			const INT32 iBudgetAvgMs = (std::max)(20, static_cast<INT32>(gGameExternalOptions.usDynamicAITBAvgSoldierMs));
			const INT32 iActiveAgents = (std::max)(1, (std::max)(CountActiveCombatAIAgents(), static_cast<INT32>(sTBRound.ubUniqueDeciders)));
			const INT32 iMaxMs = static_cast<INT32>((sTBRound.iMaxUs + 500LL) / 1000LL);
			const INT32 iTotalMs = static_cast<INT32>((sTBRound.iTotalUs + 500LL) / 1000LL);
			const UINT8 ubOldLevel = sTBState.ubLevel;
			const INT32 iLoggedTurn = (sTBRound.iCombatTurn >= 0) ? sTBRound.iCombatTurn : static_cast<INT32>(gTacticalStatus.ubCombatTurn);

			const BOOLEAN fChanged = StepTurnBasedState(&sTBState, iMaxMs, iTotalMs, iActiveAgents, iBudgetMaxMs, iBudgetAvgMs);
			if (fChanged)
			{
				const INT32 iTotalBudgetMs = iBudgetAvgMs * iActiveAgents;
				CHAR8 szBuf[256];
				std::snprintf(szBuf, sizeof(szBuf),
					"=== Dynamic AI complexity (TB): level %u -> %u (turn %d, max %d/%d ms, total %d/%d ms, agents %d, cooldown %u) ===",
					static_cast<unsigned>(ubOldLevel),
					static_cast<unsigned>(sTBState.ubLevel),
					iLoggedTurn,
					iMaxMs,
					iBudgetMaxMs,
					iTotalMs,
					iTotalBudgetMs,
					iActiveAgents,
					static_cast<unsigned>(sTBState.ubCooldown));
				LogAIComplexityMessage(szBuf);
			}

			ClearTBRound();
		}
	}

	void InitAdaptiveState(AdaptiveState* pState)
	{
		if (pState == nullptr)
		{
			return;
		}
		Core::State core = {};
		Core::InitState(&core);
		FromCoreState(core, pState);
	}

	BOOLEAN StepTurnBasedState(AdaptiveState* pState,
		INT32 iMaxDecisionMs,
		INT32 iTotalDecisionMs,
		INT32 iActiveAgents,
		INT32 iBudgetMaxMs,
		INT32 iBudgetAvgSoldierMs)
	{
		if (pState == nullptr)
		{
			return FALSE;
		}
		Core::State core = ToCoreState(*pState);
		const bool fChanged = Core::StepTurnBased(&core, iMaxDecisionMs, iTotalDecisionMs, iActiveAgents, iBudgetMaxMs, iBudgetAvgSoldierMs);
		FromCoreState(core, pState);
		return fChanged ? TRUE : FALSE;
	}

	BOOLEAN StepRealTimeState(AdaptiveState* pState,
		INT32 iWindowMaxMs,
		INT32 iWindowOverCount,
		INT32 iBudgetMaxMs)
	{
		if (pState == nullptr)
		{
			return FALSE;
		}
		Core::State core = ToCoreState(*pState);
		const bool fChanged = Core::StepRealTime(&core, iWindowMaxMs, iWindowOverCount, iBudgetMaxMs);
		FromCoreState(core, pState);
		return fChanged ? TRUE : FALSE;
	}

	void Reset()
	{
		InitAdaptiveState(&sTBState);
		InitAdaptiveState(&sRTState);
		ClearTBRound();
		ClearRTWindow(0);
		sTrackedSectorX = gWorldSectorX;
		sTrackedSectorY = gWorldSectorY;
		sTrackedSectorZ = gbWorldSectorZ;
	}

	INT64 GetPerfUs()
	{
		static LARGE_INTEGER sFreq = { 0 };
		static LARGE_INTEGER sBase = { 0 };
		static BOOLEAN sfInit = FALSE;
		if (!sfInit)
		{
			QueryPerformanceFrequency(&sFreq);
			QueryPerformanceCounter(&sBase);
			sfInit = TRUE;
		}
		if (sFreq.QuadPart > 0)
		{
			LARGE_INTEGER liNow;
			QueryPerformanceCounter(&liNow);
			return ((liNow.QuadPart - sBase.QuadPart) * 1000000LL) / sFreq.QuadPart + 1LL;
		}
		return static_cast<INT64>(GetJA2Clock()) * 1000LL + 1LL;
	}

	void RecordTurnBasedDecision(const SOLDIERTYPE* pSoldier, INT64 iDecisionUs, BOOLEAN fInterrupt)
	{
		if (pSoldier == nullptr || pSoldier->bTeam == OUR_TEAM)
		{
			return;
		}

		EnsureSectorSynced();

		if (!gGameExternalOptions.fDynamicAIComplexity || fInterrupt)
		{
			return;
		}

		// Ignore peaceful civilian decisions so idle town turns never distort combat budgeting
		if (pSoldier->bTeam == CIV_TEAM && pSoldier->aiData.bNeutral)
		{
			return;
		}

		const INT32 iTurn = static_cast<INT32>(gTacticalStatus.ubCombatTurn);
		if (sTBRound.iCombatTurn >= 0 && sTBRound.iCombatTurn != iTurn && sTBRound.uiDecisions > 0)
		{
			EvaluateCompletedTBRound();
		}

		if (sTBRound.iCombatTurn < 0)
		{
			sTBRound.iCombatTurn = iTurn;
		}

		const INT32 iBudgetMaxMs = (std::max)(50, static_cast<INT32>(gGameExternalOptions.usDynamicAITBMaxDecisionMs));
		const INT64 iClampedUs = ClampDecisionUs(iDecisionUs, iBudgetMaxMs, 5, 2500);

		sTBRound.iTotalUs += iClampedUs;
		if (iClampedUs > sTBRound.iMaxUs)
		{
			sTBRound.iMaxUs = iClampedUs;
		}
		sTBRound.uiDecisions++;

		if (pSoldier->ubID < MAXMERCS && !sTBRound.fDeciderSeen[pSoldier->ubID])
		{
			sTBRound.fDeciderSeen[pSoldier->ubID] = TRUE;
			if (sTBRound.ubUniqueDeciders < 255)
			{
				sTBRound.ubUniqueDeciders++;
			}
		}
	}

	void OnTurnBasedRoundComplete()
	{
		EnsureSectorSynced();
		EvaluateCompletedTBRound();
	}

	void RecordRealTimeDecision(const SOLDIERTYPE* pSoldier, INT64 iDecisionUs)
	{
		if (pSoldier == nullptr || pSoldier->bTeam == OUR_TEAM)
		{
			return;
		}

		EnsureSectorSynced();

		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return;
		}

		const INT64 iNowUs = GetPerfUs();
		if (sRTWindow.iWindowStartUs <= 0 || iNowUs < sRTWindow.iWindowStartUs)
		{
			ClearRTWindow(iNowUs);
		}

		const INT32 iBudgetMaxMs = (std::max)(10, static_cast<INT32>(gGameExternalOptions.usDynamicAIRTMaxDecisionMs));
		const INT64 iClampedUs = ClampDecisionUs(iDecisionUs, iBudgetMaxMs, 10, 1000);

		if (iClampedUs > sRTWindow.iMaxUs)
		{
			sRTWindow.iMaxUs = iClampedUs;
		}
		if (iClampedUs > static_cast<INT64>(iBudgetMaxMs) * 1000LL)
		{
			sRTWindow.iOverCount++;
		}
		sRTWindow.uiDecisions++;

		const INT64 iElapsedUs = iNowUs - sRTWindow.iWindowStartUs;
		const BOOLEAN fSevereEarly = (iElapsedUs >= kRTMinEarlyFlushUs &&
			(sRTWindow.iMaxUs >= static_cast<INT64>(iBudgetMaxMs) * 2000LL || sRTWindow.iOverCount >= Core::kRTSevereOverCount)) ? TRUE : FALSE;
		const BOOLEAN fWindowReady = (iElapsedUs >= kRTWindowDurationUs && sRTWindow.uiDecisions >= kRTMinWindowDecisions) ? TRUE : FALSE;

		if (fSevereEarly || fWindowReady)
		{
			const INT32 iMaxMs = static_cast<INT32>((sRTWindow.iMaxUs + 500LL) / 1000LL);
			const UINT8 ubOldLevel = sRTState.ubLevel;
			const BOOLEAN fChanged = StepRealTimeState(&sRTState, iMaxMs, sRTWindow.iOverCount, iBudgetMaxMs);
			if (fChanged)
			{
				CHAR8 szBuf[256];
				std::snprintf(szBuf, sizeof(szBuf),
					"=== Dynamic AI complexity (RT): level %u -> %u (max %d/%d ms, over %d/%u, cooldown %u) ===",
					static_cast<unsigned>(ubOldLevel),
					static_cast<unsigned>(sRTState.ubLevel),
					iMaxMs,
					iBudgetMaxMs,
					sRTWindow.iOverCount,
					static_cast<unsigned>(sRTWindow.uiDecisions),
					static_cast<unsigned>(sRTState.ubCooldown));
				LogAIComplexityMessage(szBuf);
			}
			ClearRTWindow(iNowUs);
		}
	}

	UINT8 GetTurnBasedBaseLevel()
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return kMaxLevel;
		}
		return sTBState.ubLevel;
	}

	UINT8 GetRealTimeBaseLevel()
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return kMaxLevel;
		}
		return sRTState.ubLevel;
	}

	UINT8 GetSoldierLevel(const SOLDIERTYPE* pSoldier)
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return kMaxLevel;
		}

		const UINT8 ubBaseLevel = gfTurnBasedAI ? sTBState.ubLevel : sRTState.ubLevel;
		INT32 iOffset = 0;
		if (pSoldier != nullptr && pSoldier->bTeam == ENEMY_TEAM)
		{
			if (pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE)
			{
				iOffset = 1;
			}
			else if (pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR)
			{
				iOffset = -1;
			}
		}

		return Core::ApplyClassOffset(ubBaseLevel, iOffset);
	}

	BOOLEAN AllowComplexBehavior(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || pSoldier->bTeam != ENEMY_TEAM || !gfTurnBasedAI)
		{
			return FALSE;
		}
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return TRUE;
		}
		return (GetSoldierLevel(pSoldier) >= LEVEL_FAST) ? TRUE : FALSE;
	}

	BOOLEAN AllowAdjacentCoverCheck(const SOLDIERTYPE* pSoldier)
	{
		if (!AllowComplexBehavior(pSoldier))
		{
			return FALSE;
		}
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return TRUE;
		}
		return (GetSoldierLevel(pSoldier) >= LEVEL_BALANCED) ? TRUE : FALSE;
	}

	BOOLEAN AllowNearbyCTGTCheck(const SOLDIERTYPE* pSoldier)
	{
		if (!AllowComplexBehavior(pSoldier))
		{
			return FALSE;
		}
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return TRUE;
		}
		return (GetSoldierLevel(pSoldier) >= LEVEL_FULL) ? TRUE : FALSE;
	}

	BOOLEAN AllowSmartFlanking(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || pSoldier->bTeam != ENEMY_TEAM || !gfTurnBasedAI)
		{
			return FALSE;
		}
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return TRUE;
		}
		// Never strip sneaky pathing from a soldier already executing a flanking order
		if (pSoldier->bTacticalOrder == TACTICAL_ORDER_FLANK_APPROACH)
		{
			return TRUE;
		}
		return (GetSoldierLevel(pSoldier) >= LEVEL_FAST) ? TRUE : FALSE;
	}

	UINT32 GetCoverTopKLimit(const SOLDIERTYPE* pSoldier)
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return 20;
		}
		const UINT8 ubLevel = GetSoldierLevel(pSoldier);
		if (gfTurnBasedAI)
		{
			switch (ubLevel)
			{
			case LEVEL_FULL:     return 20;
			case LEVEL_BALANCED: return 12;
			case LEVEL_FAST:     return 8;
			default:             return 6;
			}
		}
		switch (ubLevel)
		{
		case LEVEL_FULL:     return 16;
		case LEVEL_BALANCED: return 12;
		case LEVEL_FAST:     return 8;
		default:             return 6;
		}
	}

	UINT32 GetSeekTopKLimit(const SOLDIERTYPE* pSoldier)
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return 64;
		}
		switch (GetSoldierLevel(pSoldier))
		{
		case LEVEL_FULL:     return 64;
		case LEVEL_BALANCED: return 32;
		case LEVEL_FAST:     return 20;
		default:             return 12;
		}
	}

	INT32 GetCoverSearchRange(const SOLDIERTYPE* pSoldier, INT32 iBaseRange, BOOLEAN fHiddenInterrupt)
	{
		if (!gfTurnBasedAI)
		{
			INT32 iRange = iBaseRange / 2;
			if (gGameExternalOptions.fDynamicAIComplexity)
			{
				const UINT8 ubLevel = GetSoldierLevel(pSoldier);
				if (ubLevel == LEVEL_FAST)
				{
					iRange = (iRange * 3) / 4;
				}
				else if (ubLevel == LEVEL_MINIMAL)
				{
					iRange = (iRange * 5) / 8;
				}
			}
			return (std::max)(4, iRange);
		}

		if (fHiddenInterrupt || !AllowComplexBehavior(pSoldier))
		{
			return (std::max)(4, iBaseRange / 2);
		}

		if (gGameExternalOptions.fDynamicAIComplexity && GetSoldierLevel(pSoldier) <= LEVEL_FAST)
		{
			return (std::max)(4, (iBaseRange * 3) / 4);
		}

		return iBaseRange;
	}

	UINT32 GetCoverOpponentLimit(const SOLDIERTYPE* pSoldier, UINT32* pClosestQuota)
	{
		if (!gfTurnBasedAI)
		{
			UINT32 uiMax = 8;
			UINT32 uiClosest = 4;
			if (gGameExternalOptions.fDynamicAIComplexity)
			{
				switch (GetSoldierLevel(pSoldier))
				{
				case LEVEL_FULL:     uiMax = 8; uiClosest = 4; break;
				case LEVEL_BALANCED: uiMax = 6; uiClosest = 3; break;
				default:             uiMax = 4; uiClosest = 2; break;
				}
			}
			if (pClosestQuota != nullptr)
			{
				*pClosestQuota = uiClosest;
			}
			return uiMax;
		}

		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			if (pClosestQuota != nullptr)
			{
				*pClosestQuota = 0;
			}
			return 0;
		}

		const UINT8 ubLevel = GetSoldierLevel(pSoldier);
		if (ubLevel >= LEVEL_BALANCED)
		{
			if (pClosestQuota != nullptr)
			{
				*pClosestQuota = 0;
			}
			return 0;
		}

		const UINT32 uiMax = (ubLevel == LEVEL_FAST) ? 12U : 8U;
		const UINT32 uiClosest = (ubLevel == LEVEL_FAST) ? 6U : 4U;
		if (pClosestQuota != nullptr)
		{
			*pClosestQuota = uiClosest;
		}
		return uiMax;
	}

	INT32 GetRealTimeSearchMaxRange(const SOLDIERTYPE* pSoldier, INT32 iBaseRange)
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return iBaseRange;
		}
		switch (GetSoldierLevel(pSoldier))
		{
		case LEVEL_FULL:     return iBaseRange;
		case LEVEL_BALANCED: return (std::max)(6, (iBaseRange * 4) / 5);
		case LEVEL_FAST:     return (std::max)(6, (iBaseRange * 2) / 3);
		default:             return (std::max)(6, iBaseRange / 2);
		}
	}

	UINT32 GetRTDelayBetweenAIHandlingMs()
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return 50;
		}
		switch (sRTState.ubLevel)
		{
		case LEVEL_FULL:
		case LEVEL_BALANCED: return 50;
		case LEVEL_FAST:     return 75;
		default:             return 100;
		}
	}

	UINT32 GetRTAITimesliceMs()
	{
		if (!gGameExternalOptions.fDynamicAIComplexity)
		{
			return 10;
		}
		switch (sRTState.ubLevel)
		{
		case LEVEL_FULL:
		case LEVEL_BALANCED: return 10;
		case LEVEL_FAST:     return 8;
		default:             return 6;
		}
	}
}
