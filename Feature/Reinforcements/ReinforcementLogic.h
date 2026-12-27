#ifndef __FEATURE_REINFORCEMENT_LOGIC_H__
#define __FEATURE_REINFORCEMENT_LOGIC_H__

#include <cstdint>

namespace Reinforcements
{
	enum class Faction : uint8_t
	{
		EnemyStationary = 0,
		EnemyMobile = 1,
		Militia = 2
	};

	enum class Context : uint8_t
	{
		AutoResolve = 0,
		BattleStart = 1,
		TacticalTurn = 2,
		RadioCall = 3
	};

	enum class Scope : uint8_t
	{
		Disabled = 0,
		TownAndSamOnly = 1,
		TownSamAndRoads = 2,
		Anywhere = 3
	};

	enum class EnemyRadioMode : uint8_t
	{
		NotRequired = 0,
		OutsideTowns = 1,
		Everywhere = 2
	};

	struct EnemyCounts
	{
		uint16_t admins;
		uint16_t troops;
		uint16_t elites;
	};

	struct MilitiaCounts
	{
		uint16_t greens;
		uint16_t regulars;
		uint16_t elites;
	};

	struct MilitiaReturnInput
	{
		uint16_t surviving[3];      // [0=GREEN, 1=REGULAR, 2=ELITE] in battle sector after promotions
		uint16_t nonReturningCount; // local garrison + manual radio-called militia
		uint8_t sentFromDir[4][3];  // [dir 0..3][0=GREEN, 1=REGULAR, 2=ELITE] automatic/pre-battle reinforcements
		uint16_t dirRoom[4];        // free militia capacity in each neighbor (0 if enemy-held/OOB/full)
	};

	struct MilitiaReturnPlan
	{
		uint8_t returnToDir[4][3];  // [dir 0..3][0=GREEN, 1=REGULAR, 2=ELITE] to move back
	};

	struct WavePacingConfig
	{
		uint16_t minDelay;
		uint16_t rndDelay;
		uint16_t minEnter;
		uint16_t rndEnter;
	};

	struct WaveTimerState
	{
		bool armed;
		uint32_t nextWaveTurn;
	};

	struct PolicyConfig
	{
		bool allowReinforcements;
		Scope scope;
		bool fromSam;
		bool fromTown;
		bool autoresolveReinforcements;
		bool tacticalReinforcements;
		uint8_t battleStartEnemyMode; // 0 = never, 1 = enemy invasion only, 2 = invasion + player attack
		EnemyRadioMode enemyRadioMode;
		bool radioCallIgnoreScope;
		bool respectRoamingRestrictions;
		uint8_t minEnemyGarrisonRemaining;
		uint8_t minMilitiaGarrisonRemaining;
	};

	struct BorderQuery
	{
		bool borderTraversable;
		bool borderIsRoad;
		bool battleIsTown;
		bool battleIsSam;
		bool battleIsOmerta;
		bool battleIsUnderground;
		bool sourceIsTown;
		bool sourceIsSam;
		bool isInsaneDifficulty;
		bool restrictRoamingEnabled;
		bool battleRoamingAllowed;
		bool sourceNoLeave;
	};

	uint8_t SaturateToUint8(uint32_t value) noexcept;

	uint16_t TotalEnemies(const EnemyCounts& counts) noexcept;
	uint16_t TotalMilitia(const MilitiaCounts& counts) noexcept;

	// Adds neighboring stationary enemies above minGarrisonRemaining (elites -> troops -> admins).
	void AddStationaryExcessEnemies(EnemyCounts& target, const EnemyCounts& neighbor, uint8_t minGarrisonRemaining);

	// Returns neighboring militia above minGarrisonRemaining (elites -> regulars -> greens).
	MilitiaCounts ComputeMilitiaExcess(const MilitiaCounts& neighbor, uint8_t minGarrisonRemaining);

	// Trims enemy counts so TotalEnemies(counts) <= maxTotal (trims admins -> troops -> elites).
	void ClampEnemyCountsToMax(EnemyCounts& counts, uint8_t maxTotal);

	// Enemy reinforcements are disabled in Omerta unless playing on Insane difficulty.
	bool IsOmertaReinforcementBlocked(bool battleIsOmerta, bool isInsaneDifficulty) noexcept;

	// Unified eligibility check for all reinforcement contexts (Auto-Resolve, Battle-Start, Tactical, Radio).
	bool CanSectorReinforce(const PolicyConfig& cfg, const BorderQuery& q, Faction faction, Context ctx);

	// Adjacent mobile enemy groups can reinforce only when stationary in their sector
	// or actively marching into the battle sector (groups marching elsewhere do not reinforce).
	bool CanMobileEnemyGroupReinforce(
		bool isBetweenSectors,
		uint8_t nextSectorX,
		uint8_t nextSectorY,
		int16_t battleSectorX,
		int16_t battleSectorY) noexcept;

	// Returns true when an active enemy Radio Operator is required for enemy tactical reinforcements.
	bool DoesEnemyNeedRadioOperator(EnemyRadioMode mode, bool assignTraitsToEnemy, bool battleIsTown) noexcept;

	// Computes free tactical militia reinforcement slots without unsigned underflow.
	uint8_t ComputeFreeMilitiaSlots(int32_t freeTeamSlots, int32_t maxRebelsInTactical, int32_t maxMilitiaPerSector) noexcept;

	// Deterministic per-battle wave countdown evaluator.
	// Arms on first aware tick: currentTurn + minDelay + rndDelayRoll.
	// When currentTurn >= nextWaveTurn and availableSlots > 0, returns true with outWaveBudget > 0 and re-arms for currentTurn + 1 + rndDelayRoll.
	// If ready while availableSlots == 0, keeps timer armed/due without pushing it back so troops enter once slots open.
	bool EvaluateWaveTimer(
		WaveTimerState& state,
		uint32_t currentTurn,
		int32_t awareOfOpposition,
		uint8_t availableSlots,
		const WavePacingConfig& cfg,
		uint32_t rndDelayRoll,
		uint32_t rndEnterRoll,
		uint8_t& outWaveBudget);

	// Scales arrival APs by arrivalApPercent (0..100), preserving 0 when fullAp <= 0.
	int8_t ScaleArrivalActionPoints(int8_t fullAp, uint8_t arrivalApPercent) noexcept;

	// Computes neighboring reinforcement count (five-sector minus current sector), safely returning 0 underground or on underflow.
	uint16_t ComputeNearbyReinforcementCount(uint16_t fiveSectorTotal, uint16_t currentSectorTotal, int8_t sectorZ) noexcept;

	// Computes how many surviving militia (by rank) return to each adjacent origin direction after victory.
	// Uses counter-only proportional survivor sharing (no per-soldier tracking required).
	MilitiaReturnPlan ComputeMilitiaReturnPlan(const MilitiaReturnInput& input);
}

#endif
