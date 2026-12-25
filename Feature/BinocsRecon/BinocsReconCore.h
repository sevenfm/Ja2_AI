#ifndef FEATURE_BINOCS_RECON_CORE_H
#define FEATURE_BINOCS_RECON_CORE_H

namespace BinocsReconCore
{
	inline bool IsValidDirection(int dir) noexcept
	{
		return dir >= 0 && dir < 8;
	}

	// Returns true when targetDir is straight ahead or 45 degrees left/right of facingDir.
	inline bool IsWithinFrontThreeDirections(int facingDir, int targetDir) noexcept
	{
		if (!IsValidDirection(facingDir) || !IsValidDirection(targetDir))
		{
			return false;
		}

		const int cwDir = (facingDir + 1) & 7;
		const int ccwDir = (facingDir + 7) & 7;
		return targetDir == facingDir || targetDir == cwDir || targetDir == ccwDir;
	}

	// Turn-end auto-watch only spends surplus AP above AP carryover (the breath-restore pool).
	inline bool HasExtraAPForAutoWatch(int currentAP, int maxCarryOverAP, int watchAPCost) noexcept
	{
		if (watchAPCost < 0 || maxCarryOverAP < 0)
		{
			return false;
		}

		return (currentAP - maxCarryOverAP) >= watchAPCost;
	}

	// Never downgrade a currently visible opponent; upgrade only when new knowledge is fresher.
	inline bool ShouldUpgradeOpplistToSeenThisTurn(
		int currentOpplist,
		int seenCurrentlyVal,
		int knowledgeUpgradeDelta) noexcept
	{
		if (currentOpplist == seenCurrentlyVal)
		{
			return false;
		}

		return knowledgeUpgradeDelta > 0;
	}

	// Show tactical binocs portrait icon only on game screen while watching and not spotting.
	inline bool ShouldShowTacticalBinocsIcon(bool isGameScreen, bool isWatching, bool isSpotting) noexcept
	{
		return isGameScreen && isWatching && !isSpotting;
	}
}

#endif
