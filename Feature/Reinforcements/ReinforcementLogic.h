#ifndef __FEATURE_REINFORCEMENT_LOGIC_H__
#define __FEATURE_REINFORCEMENT_LOGIC_H__

#include <cstdint>

namespace Reinforcements
{
	struct EnemyCounts
	{
		uint16_t admins;
		uint16_t troops;
		uint16_t elites;
	};

	struct WavePacingConfig
	{
		uint16_t minDelay;
		uint16_t rndDelay;
		uint16_t minEnter;
		uint16_t rndEnter;
	};

	uint8_t SaturateToUint8(uint32_t value) noexcept;

	uint16_t TotalEnemies(const EnemyCounts& counts) noexcept;

	// Adds neighboring stationary enemies above minGarrisonRemaining (elites -> troops -> admins).
	void AddStationaryExcessEnemies(EnemyCounts& target, const EnemyCounts& neighbor, uint8_t minGarrisonRemaining) noexcept;

	// Trims enemy counts so TotalEnemies(counts) <= maxTotal (trims admins -> troops -> elites).
	void ClampEnemyCountsToMax(EnemyCounts& counts, uint8_t maxTotal) noexcept;

	// Matches legacy AllowReinforceSector(): no SAM source, optional city-to-city restriction.
	bool IsSectorEligibleForReinforcement(bool sourceIsSam, bool allowOnlyInCities, bool battleIsTown, bool sourceIsTown) noexcept;

	// Enemy reinforcements are disabled in Omerta unless playing on Insane difficulty.
	bool IsOmertaReinforcementBlocked(bool battleIsOmerta, bool isInsaneDifficulty) noexcept;

	// Computes free tactical militia reinforcement slots without unsigned underflow.
	uint8_t ComputeFreeMilitiaSlots(int32_t freeTeamSlots, int32_t maxRebelsInTactical, int32_t maxMilitiaPerSector) noexcept;

	// Returns true when the team has not yet been aware of opposition long enough to reinforce.
	bool ShouldDelayReinforcementWave(int32_t awareOfOpposition, uint16_t minDelay) noexcept;

	// Computes how many units may enter on this wave tick.
	// rndEnterRoll must be in [0, cfg.rndEnter]; rndDelayRoll must be in [0, cfg.rndDelay - 1] (or 0 when rndDelay <= 1).
	uint8_t ComputeWaveBudget(uint8_t availableSlots, const WavePacingConfig& cfg, uint32_t rndEnterRoll, uint32_t rndDelayRoll) noexcept;

	// Computes neighboring reinforcement count (five-sector minus current sector), safely returning 0 underground or on underflow.
	uint16_t ComputeNearbyReinforcementCount(uint16_t fiveSectorTotal, uint16_t currentSectorTotal, int8_t sectorZ) noexcept;
}

#endif
