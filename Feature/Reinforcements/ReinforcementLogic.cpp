#include <algorithm>
#include <cstdint>

#include "Feature/Reinforcements/ReinforcementLogic.h"

namespace Reinforcements
{
	uint8_t SaturateToUint8(uint32_t value) noexcept
	{
		return (value > 255u) ? static_cast<uint8_t>(255u) : static_cast<uint8_t>(value);
	}

	uint16_t TotalEnemies(const EnemyCounts& counts) noexcept
	{
		const uint32_t sum = static_cast<uint32_t>(counts.admins)
			+ static_cast<uint32_t>(counts.troops)
			+ static_cast<uint32_t>(counts.elites);
		return (sum > 65535u) ? static_cast<uint16_t>(65535u) : static_cast<uint16_t>(sum);
	}

	void AddStationaryExcessEnemies(EnemyCounts& target, const EnemyCounts& neighbor, uint8_t minGarrisonRemaining) noexcept
	{
		uint16_t elites = neighbor.elites;
		uint16_t troops = neighbor.troops;
		uint16_t admins = neighbor.admins;

		while (static_cast<uint32_t>(elites) + static_cast<uint32_t>(troops) + static_cast<uint32_t>(admins)
			> static_cast<uint32_t>(minGarrisonRemaining))
		{
			if (elites > 0)
			{
				target.elites = static_cast<uint16_t>(target.elites + 1u);
				--elites;
			}
			else if (troops > 0)
			{
				target.troops = static_cast<uint16_t>(target.troops + 1u);
				--troops;
			}
			else if (admins > 0)
			{
				target.admins = static_cast<uint16_t>(target.admins + 1u);
				--admins;
			}
		}
	}

	void ClampEnemyCountsToMax(EnemyCounts& counts, uint8_t maxTotal) noexcept
	{
		uint32_t total = static_cast<uint32_t>(counts.admins)
			+ static_cast<uint32_t>(counts.troops)
			+ static_cast<uint32_t>(counts.elites);

		if (total <= static_cast<uint32_t>(maxTotal))
		{
			return;
		}

		uint32_t excess = total - static_cast<uint32_t>(maxTotal);

		const uint32_t trimAdmins = (std::min)(excess, static_cast<uint32_t>(counts.admins));
		counts.admins = static_cast<uint16_t>(counts.admins - trimAdmins);
		excess -= trimAdmins;

		const uint32_t trimTroops = (std::min)(excess, static_cast<uint32_t>(counts.troops));
		counts.troops = static_cast<uint16_t>(counts.troops - trimTroops);
		excess -= trimTroops;

		const uint32_t trimElites = (std::min)(excess, static_cast<uint32_t>(counts.elites));
		counts.elites = static_cast<uint16_t>(counts.elites - trimElites);
	}

	bool IsSectorEligibleForReinforcement(bool sourceIsSam, bool allowOnlyInCities, bool battleIsTown, bool sourceIsTown) noexcept
	{
		if (sourceIsSam)
		{
			return false;
		}

		if (allowOnlyInCities && (!battleIsTown || !sourceIsTown))
		{
			return false;
		}

		return true;
	}

	bool IsOmertaReinforcementBlocked(bool battleIsOmerta, bool isInsaneDifficulty) noexcept
	{
		return battleIsOmerta && !isInsaneDifficulty;
	}

	uint8_t ComputeFreeMilitiaSlots(int32_t freeTeamSlots, int32_t maxRebelsInTactical, int32_t maxMilitiaPerSector) noexcept
	{
		if (freeTeamSlots <= 0 || maxRebelsInTactical <= 0 || maxMilitiaPerSector <= 0)
		{
			return 0;
		}

		const int32_t clampedFree = (std::min)(freeTeamSlots, maxRebelsInTactical);
		const int32_t activeMilitia = maxRebelsInTactical - clampedFree;
		const int32_t remainingSectorCap = maxMilitiaPerSector - activeMilitia;
		const int32_t allowed = (std::min)(clampedFree, remainingSectorCap);

		if (allowed <= 0)
		{
			return 0;
		}

		return SaturateToUint8(static_cast<uint32_t>(allowed));
	}

	bool ShouldDelayReinforcementWave(int32_t awareOfOpposition, uint16_t minDelay) noexcept
	{
		return awareOfOpposition < static_cast<int32_t>(minDelay);
	}

	uint8_t ComputeWaveBudget(uint8_t availableSlots, const WavePacingConfig& cfg, uint32_t rndEnterRoll, uint32_t rndDelayRoll) noexcept
	{
		if (availableSlots == 0)
		{
			return 0;
		}

		if (cfg.rndDelay > 1u && rndDelayRoll != 0u)
		{
			return 0;
		}

		const uint32_t minEnter = (std::max)(static_cast<uint32_t>(1u), static_cast<uint32_t>(cfg.minEnter));
		const uint32_t cappedRndEnter = (std::min)(rndEnterRoll, static_cast<uint32_t>(cfg.rndEnter));
		const uint32_t waveSize = minEnter + cappedRndEnter;
		const uint32_t budget = (std::min)(static_cast<uint32_t>(availableSlots), waveSize);

		return static_cast<uint8_t>(budget);
	}

	uint16_t ComputeNearbyReinforcementCount(uint16_t fiveSectorTotal, uint16_t currentSectorTotal, int8_t sectorZ) noexcept
	{
		if (sectorZ > 0 || fiveSectorTotal <= currentSectorTotal)
		{
			return 0;
		}

		return static_cast<uint16_t>(fiveSectorTotal - currentSectorTotal);
	}
}
