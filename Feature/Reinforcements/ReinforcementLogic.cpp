#include <algorithm>
#include <cstdint>
#include <cstdio>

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

	uint16_t TotalMilitia(const MilitiaCounts& counts) noexcept
	{
		const uint32_t sum = static_cast<uint32_t>(counts.greens)
			+ static_cast<uint32_t>(counts.regulars)
			+ static_cast<uint32_t>(counts.elites);
		return (sum > 65535u) ? static_cast<uint16_t>(65535u) : static_cast<uint16_t>(sum);
	}

	void AddStationaryExcessEnemies(EnemyCounts& target, const EnemyCounts& neighbor, uint8_t minGarrisonRemaining)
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

	MilitiaCounts ComputeMilitiaExcess(const MilitiaCounts& neighbor, uint8_t minGarrisonRemaining)
	{
		MilitiaCounts excess = { 0, 0, 0 };
		uint16_t elites = neighbor.elites;
		uint16_t regulars = neighbor.regulars;
		uint16_t greens = neighbor.greens;

		while (static_cast<uint32_t>(elites) + static_cast<uint32_t>(regulars) + static_cast<uint32_t>(greens)
			> static_cast<uint32_t>(minGarrisonRemaining))
		{
			if (elites > 0)
			{
				excess.elites = static_cast<uint16_t>(excess.elites + 1u);
				--elites;
			}
			else if (regulars > 0)
			{
				excess.regulars = static_cast<uint16_t>(excess.regulars + 1u);
				--regulars;
			}
			else if (greens > 0)
			{
				excess.greens = static_cast<uint16_t>(excess.greens + 1u);
				--greens;
			}
		}

		return excess;
	}

	void ClampEnemyCountsToMax(EnemyCounts& counts, uint8_t maxTotal)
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

	bool IsOmertaReinforcementBlocked(bool battleIsOmerta, bool isInsaneDifficulty) noexcept
	{
		return battleIsOmerta && !isInsaneDifficulty;
	}

	bool CanSectorReinforce(const PolicyConfig& cfg, const BorderQuery& q, Faction faction, Context ctx)
	{
		if (!cfg.allowReinforcements || q.battleIsUnderground || !q.borderTraversable)
		{
			return false;
		}

		if (faction != Faction::Militia && IsOmertaReinforcementBlocked(q.battleIsOmerta, q.isInsaneDifficulty))
		{
			return false;
		}

		if (ctx == Context::AutoResolve && !cfg.autoresolveReinforcements)
		{
			return false;
		}

		if (ctx == Context::TacticalTurn && !cfg.tacticalReinforcements)
		{
			return false;
		}

		if (ctx == Context::BattleStart && faction != Faction::Militia && cfg.battleStartEnemyMode == 0)
		{
			return false;
		}

		// Manual player Radio Operator calls always override wilderness roaming restrictions;
		// when radioCallIgnoreScope is enabled, they also bypass scope / FROM_SAM / FROM_TOWN.
		if (ctx == Context::RadioCall && faction == Faction::Militia)
		{
			if (cfg.radioCallIgnoreScope)
			{
				return true;
			}
		}

		const bool srcIsTownOrSam = q.sourceIsTown || q.sourceIsSam;
		const bool dstIsTownOrSam = q.battleIsTown || q.battleIsSam;

		// Automatic wilderness militia reinforcements respect Green/Yellow/Red strategic map restrictions.
		if (faction == Faction::Militia
			&& ctx != Context::RadioCall
			&& cfg.respectRoamingRestrictions
			&& q.restrictRoamingEnabled)
		{
			if (!dstIsTownOrSam && !q.battleRoamingAllowed)
			{
				return false;
			}
			if (!srcIsTownOrSam && q.sourceNoLeave)
			{
				return false;
			}
		}

		// Independent SAM / Town exit gates.
		if (q.sourceIsSam && !cfg.fromSam)
		{
			return false;
		}

		if (q.sourceIsTown && !dstIsTownOrSam && !cfg.fromTown)
		{
			return false;
		}

		switch (cfg.scope)
		{
		case Scope::Disabled:
			return false;
		case Scope::TownAndSamOnly:
			return srcIsTownOrSam && dstIsTownOrSam;
		case Scope::TownSamAndRoads:
			return (srcIsTownOrSam && dstIsTownOrSam) || q.borderIsRoad;
		case Scope::Anywhere:
			return true;
		default:
			return false;
		}
	}

	bool CanMobileEnemyGroupReinforce(
		MovingEnemyMode mode,
		bool isBetweenSectors,
		uint8_t nextSectorX,
		uint8_t nextSectorY,
		int16_t battleSectorX,
		int16_t battleSectorY) noexcept
	{
		if (!isBetweenSectors)
		{
			return true;
		}

		switch (mode)
		{
		case MovingEnemyMode::Never:
			return false;
		case MovingEnemyMode::IntoBattleSector:
			return static_cast<int16_t>(nextSectorX) == battleSectorX
				&& static_cast<int16_t>(nextSectorY) == battleSectorY;
		case MovingEnemyMode::AnyDirection:
			return true;
		default:
			return false;
		}
	}

	bool DoesEnemyNeedRadioOperator(EnemyRadioMode mode, bool assignTraitsToEnemy, bool battleIsTown) noexcept
	{
		if (!assignTraitsToEnemy)
		{
			return false;
		}

		switch (mode)
		{
		case EnemyRadioMode::NotRequired:
			return false;
		case EnemyRadioMode::OutsideTowns:
			return !battleIsTown;
		case EnemyRadioMode::Everywhere:
			return true;
		default:
			return false;
		}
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

	bool EvaluateWaveTimer(
		WaveTimerState& state,
		uint32_t currentTurn,
		int32_t awareOfOpposition,
		uint8_t availableSlots,
		const WavePacingConfig& cfg,
		uint32_t rndDelayRoll,
		uint32_t rndEnterRoll,
		uint8_t& outWaveBudget)
	{
		outWaveBudget = 0;

		if (awareOfOpposition <= 0)
		{
			return false;
		}

		const uint32_t cappedRndDelay = (std::min)(rndDelayRoll, static_cast<uint32_t>(cfg.rndDelay));

		if (!state.armed)
		{
			state.armed = true;
			state.nextWaveTurn = currentTurn + static_cast<uint32_t>(cfg.minDelay) + cappedRndDelay;
		}

		if (currentTurn < state.nextWaveTurn)
		{
			return false;
		}

		if (availableSlots == 0)
		{
			// Keep timer due so reinforcements enter as soon as tactical slots open up.
			return false;
		}

		const uint32_t minEnter = (std::max)(static_cast<uint32_t>(1u), static_cast<uint32_t>(cfg.minEnter));
		const uint32_t cappedRndEnter = (std::min)(rndEnterRoll, static_cast<uint32_t>(cfg.rndEnter));
		const uint32_t waveSize = minEnter + cappedRndEnter;
		outWaveBudget = static_cast<uint8_t>((std::min)(static_cast<uint32_t>(availableSlots), waveSize));

		// Re-arm for subsequent waves (1 + Random(rndDelay + 1)).
		state.nextWaveTurn = currentTurn + 1u + cappedRndDelay;
		return outWaveBudget > 0;
	}

	int8_t ScaleArrivalActionPoints(int8_t fullAp, uint8_t arrivalApPercent) noexcept
	{
		if (fullAp <= 0)
		{
			return 0;
		}

		const uint32_t clampedPct = (arrivalApPercent > 100u) ? 100u : static_cast<uint32_t>(arrivalApPercent);
		const uint32_t scaled = (static_cast<uint32_t>(fullAp) * clampedPct) / 100u;
		return static_cast<int8_t>(scaled);
	}

	uint16_t ComputeNearbyReinforcementCount(uint16_t fiveSectorTotal, uint16_t currentSectorTotal, int8_t sectorZ) noexcept
	{
		if (sectorZ > 0 || fiveSectorTotal <= currentSectorTotal)
		{
			return 0;
		}

		return static_cast<uint16_t>(fiveSectorTotal - currentSectorTotal);
	}

	MilitiaReturnPlan ComputeMilitiaReturnPlan(const MilitiaReturnInput& input)
	{
		MilitiaReturnPlan plan = {};

		uint32_t totalSent = 0;
		uint32_t dirSent[4] = { 0, 0, 0, 0 };
		for (uint8_t dir = 0; dir < 4; ++dir)
		{
			dirSent[dir] = static_cast<uint32_t>(input.sentFromDir[dir][0])
				+ static_cast<uint32_t>(input.sentFromDir[dir][1])
				+ static_cast<uint32_t>(input.sentFromDir[dir][2]);
			totalSent += dirSent[dir];
		}

		uint16_t avail[3] = { input.surviving[0], input.surviving[1], input.surviving[2] };
		uint32_t totalSurviving = static_cast<uint32_t>(avail[0]) + static_cast<uint32_t>(avail[1]) + static_cast<uint32_t>(avail[2]);

		if (totalSent == 0u || totalSurviving == 0u)
		{
			return plan;
		}

		const uint32_t totalParticipating = static_cast<uint32_t>(input.nonReturningCount) + totalSent;
		uint32_t totalRemaining = totalSurviving;

		for (uint8_t dir = 0; dir < 4; ++dir)
		{
			if (dirSent[dir] == 0u || input.dirRoom[dir] == 0u || totalRemaining == 0u)
			{
				continue;
			}

			// Proportional surviving share for this neighbor direction, capped by original sent count, room, and remaining survivors.
			uint32_t target = (dirSent[dir] * totalSurviving + (totalParticipating / 2u)) / totalParticipating;
			target = (std::min)(target, dirSent[dir]);
			target = (std::min)(target, static_cast<uint32_t>(input.dirRoom[dir]));
			target = (std::min)(target, totalRemaining);

			// Pass 1: return matching originally-sent ranks first (elites -> regulars -> greens).
			for (int r = 2; r >= 0 && target > 0u; --r)
			{
				const uint32_t wantRank = (std::min)(target, static_cast<uint32_t>(input.sentFromDir[dir][r]));
				const uint32_t take = (std::min)(wantRank, static_cast<uint32_t>(avail[r]));
				plan.returnToDir[dir][r] = static_cast<uint8_t>(plan.returnToDir[dir][r] + take);
				avail[r] = static_cast<uint16_t>(avail[r] - take);
				target -= take;
				totalRemaining -= take;
			}

			// Pass 2: if promotions shifted ranks, fill any remaining return quota from highest available surviving rank.
			for (int r = 2; r >= 0 && target > 0u; --r)
			{
				const uint32_t take = (std::min)(target, static_cast<uint32_t>(avail[r]));
				plan.returnToDir[dir][r] = static_cast<uint8_t>(plan.returnToDir[dir][r] + take);
				avail[r] = static_cast<uint16_t>(avail[r] - take);
				target -= take;
				totalRemaining -= take;
			}
		}

		return plan;
	}

	uint8_t OriginDirToTravelArrowIndex(uint8_t originInsertCode) noexcept
	{
		switch (originInsertCode)
		{
		case 0u: // NORTH origin -> moving South (Down)
			return 2u;
		case 1u: // EAST origin -> moving West (Left)
			return 3u;
		case 2u: // SOUTH origin -> moving North (Up)
			return 0u;
		case 3u: // WEST origin -> moving East (Right)
			return 1u;
		default:
			return 2u;
		}
	}

	bool ComputeTurnsUntilNextWave(const WaveTimerState& state, uint32_t currentTurn, uint16_t& outTurns) noexcept
	{
		if (!state.armed)
		{
			outTurns = 0u;
			return false;
		}

		if (state.nextWaveTurn > currentTurn)
		{
			const uint32_t diff = state.nextWaveTurn - currentTurn;
			outTurns = (diff > 65535u) ? static_cast<uint16_t>(65535u) : static_cast<uint16_t>(diff);
		}
		else
		{
			outTurns = 1u;
		}
		return true;
	}

	bool ShouldRenderInsideTopBar(bool topBarActive, bool smallProgressBar, int32_t sideMarginPx, int32_t requiredWidthPx) noexcept
	{
		return topBarActive && !smallProgressBar && sideMarginPx > 0 && requiredWidthPx > 0 && sideMarginPx >= requiredWidthPx;
	}

	void FormatHudEntryLabel(
		HudDisplayMode mode,
		const HudDirectionEntry& entry,
		bool hasCountdown,
		uint16_t turnsRemaining,
		char* outBuf,
		size_t outBufSize)
	{
		if (outBuf == nullptr || outBufSize == 0u)
		{
			return;
		}
		outBuf[0] = '\0';

		if (mode == HudDisplayMode::Off || mode == HudDisplayMode::ArrowsOnly)
		{
			return;
		}

		if (mode == HudDisplayMode::ArrowsAndTurns)
		{
			if (hasCountdown)
			{
				std::snprintf(outBuf, outBufSize, "%u", static_cast<unsigned>(turnsRemaining));
			}
			return;
		}

		if (mode == HudDisplayMode::Full)
		{
			size_t pos = 0u;
			const auto appendToken = [&](const char* token)
			{
				if (pos >= outBufSize - 1u || token[0] == '\0')
				{
					return;
				}
				const int written = std::snprintf(
					outBuf + pos,
					outBufSize - pos,
					(pos > 0u) ? " %s" : "%s",
					token);
				if (written > 0)
				{
					const size_t step = static_cast<size_t>(written);
					pos = (pos + step < outBufSize) ? (pos + step) : (outBufSize - 1u);
				}
			};

			if (entry.originSectorX >= 1 && entry.originSectorX <= 16 &&
				entry.originSectorY >= 1 && entry.originSectorY <= 16)
			{
				char secBuf[16] = {};
				std::snprintf(secBuf, sizeof(secBuf), "%c%d",
					static_cast<char>('A' + entry.originSectorY - 1),
					static_cast<int>(entry.originSectorX));
				appendToken(secBuf);
			}

			if (hasCountdown)
			{
				char turnBuf[16] = {};
				std::snprintf(turnBuf, sizeof(turnBuf), "%u", static_cast<unsigned>(turnsRemaining));
				appendToken(turnBuf);
			}

			if (entry.countKnown && entry.count > 0u)
			{
				char cntBuf[24] = {};
				std::snprintf(cntBuf, sizeof(cntBuf), "(%u)", static_cast<unsigned>(entry.count));
				appendToken(cntBuf);
			}
		}
	}
}
