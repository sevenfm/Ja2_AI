#ifndef __FEATURE_REINFORCEMENT_STATE_H__
#define __FEATURE_REINFORCEMENT_STATE_H__

#include <cstdint>

#include "Types.h"
#include "Feature/Reinforcements/ReinforcementLogic.h"

namespace Reinforcements
{
	namespace State
	{
		static const uint16_t MAX_TRACKED_SOLDIERS = 256u;

		void ResetAll() noexcept;
		void ResetForBattle() noexcept;

		uint32_t GetBattleTurnCounter() noexcept;
		void IncrementBattleTurnCounter() noexcept;

		WaveTimerState& GetEnemyWaveTimer() noexcept;
		WaveTimerState& GetMilitiaWaveTimer() noexcept;

		// Counter-only militia reinforcement tracking for MILITIA_REINFORCEMENTS_RETURN_AFTER_BATTLE
		// (dir: 0=NORTH, 1=EAST, 2=SOUTH, 3=WEST; ranks: green/regular/elite)
		void AddNonReturningMilitia(uint16_t count) noexcept;
		uint16_t GetNonReturningMilitia() noexcept;
		void AddMilitiaSentFromDir(uint8_t dir, uint8_t greens, uint8_t regulars, uint8_t elites) noexcept;
		void CopyMilitiaSentFromDir(uint8_t outSent[4][3]) noexcept;
		bool HasAnyMilitiaSent() noexcept;
		void ClearMilitiaReturnCounters() noexcept;

		void MarkArrivalApPending(uint8_t ubID) noexcept;
		bool ConsumeArrivalApPending(uint8_t ubID) noexcept;
		void ClearSoldierTracking(uint8_t ubID) noexcept;

		// SaveSections TLV handlers (forward- and backward-compatible, no SAVE_GAME_VERSION bump)
		BOOLEAN WriteSaveSection(HWFILE hFile);
		BOOLEAN ReadSaveSection(HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize);
		void ResetSaveSection();
	}
}

#endif
