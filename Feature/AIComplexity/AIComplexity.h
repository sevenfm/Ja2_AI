#pragma once

#include "Types.h"

class SOLDIERTYPE;

namespace AIComplexity
{
	enum ComplexityLevel
	{
		LEVEL_MINIMAL  = 0,
		LEVEL_FAST     = 1,
		LEVEL_BALANCED = 2,
		LEVEL_FULL     = 3
	};

	struct AdaptiveState
	{
		UINT8 ubLevel;
		UINT8 ubOverStreak;
		UINT8 ubUnderStreak;
		UINT8 ubCooldown;
		UINT8 ubCooldownPeriod;
		UINT8 ubPeriodsSinceUpgrade;
	};

	// Pure adaptive controller helpers (exposed for deterministic unit tests)
	void InitAdaptiveState(AdaptiveState* pState);
	BOOLEAN StepTurnBasedState(AdaptiveState* pState,
		INT32 iMaxDecisionMs,
		INT32 iTotalDecisionMs,
		INT32 iActiveAgents,
		INT32 iBudgetMaxMs,
		INT32 iBudgetAvgSoldierMs);
	BOOLEAN StepRealTimeState(AdaptiveState* pState,
		INT32 iWindowMaxMs,
		INT32 iWindowOverCount,
		INT32 iBudgetMaxMs);

	// Lifecycle reset (called on InitAI / sector load / save load)
	void Reset();

	// High-resolution monotonic clock in microseconds (rebased against first call)
	INT64 GetPerfUs();

	// Runtime timing hooks (active even when AI logs are disabled)
	void RecordTurnBasedDecision(const SOLDIERTYPE* pSoldier, INT64 iDecisionUs, BOOLEAN fInterrupt);
	void OnTurnBasedRoundComplete();
	void RecordRealTimeDecision(const SOLDIERTYPE* pSoldier, INT64 iDecisionUs);

	// Current base complexity levels (0..3)
	UINT8 GetTurnBasedBaseLevel();
	UINT8 GetRealTimeBaseLevel();

	// Effective complexity level (0..3) for a soldier, applying Elite (+1) / Admin (-1) class offsets
	UINT8 GetSoldierLevel(const SOLDIERTYPE* pSoldier);

	// Consistent complexity-tiered queries (adjust precision/lookahead without reversing tactical goals)
	BOOLEAN AllowComplexBehavior(const SOLDIERTYPE* pSoldier);
	BOOLEAN AllowAdjacentCoverCheck(const SOLDIERTYPE* pSoldier);
	BOOLEAN AllowNearbyCTGTCheck(const SOLDIERTYPE* pSoldier);
	BOOLEAN AllowSmartFlanking(const SOLDIERTYPE* pSoldier);
	UINT32 GetCoverTopKLimit(const SOLDIERTYPE* pSoldier);
	UINT32 GetSeekTopKLimit(const SOLDIERTYPE* pSoldier);
	INT32 GetCoverSearchRange(const SOLDIERTYPE* pSoldier, INT32 iBaseRange, BOOLEAN fHiddenInterrupt);
	UINT32 GetCoverOpponentLimit(const SOLDIERTYPE* pSoldier, UINT32* pClosestQuota);
	INT32 GetRealTimeSearchMaxRange(const SOLDIERTYPE* pSoldier, INT32 iBaseRange);

	// Real-time overhead pacing
	UINT32 GetRTDelayBetweenAIHandlingMs();
	UINT32 GetRTAITimesliceMs();
}
