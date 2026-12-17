#include <cstring>

#include "Feature/Reinforcements/ReinforcementState.h"
#include "Feature/SaveSections/SaveSections.h"
#include "Feature/SaveSections/SaveSectionTypes.h"
#include "FileMan.h"

namespace Reinforcements
{
	namespace State
	{
		namespace
		{
			const UINT32 REINFORCEMENT_SECTION_VERSION = 1u;

			struct SavePayloadV1
			{
				uint32_t battleTurnCounter;
				uint32_t enemyNextWaveTurn;
				uint32_t militiaNextWaveTurn;
				uint16_t nonReturningMilitia;
				uint8_t enemyArmed;
				uint8_t militiaArmed;
				uint8_t militiaSentFromDir[4][3];
				uint8_t arrivalApPending[MAX_TRACKED_SOLDIERS];
			};

			static_assert(sizeof(SavePayloadV1) == 284u, "Reinforcement SavePayloadV1 layout must stay fixed");

			struct RuntimeBattleState
			{
				uint32_t battleTurnCounter;
				WaveTimerState enemyTimer;
				WaveTimerState militiaTimer;
				uint16_t nonReturningMilitia;
				uint8_t militiaSentFromDir[4][3];
				uint8_t arrivalApPending[MAX_TRACKED_SOLDIERS];
			};

			RuntimeBattleState g_state = {};

			uint8_t SaturateAddUint8(uint8_t current, uint8_t delta) noexcept
			{
				const uint32_t sum = static_cast<uint32_t>(current) + static_cast<uint32_t>(delta);
				return (sum > 255u) ? static_cast<uint8_t>(255u) : static_cast<uint8_t>(sum);
			}
		}

		void ResetAll() noexcept
		{
			std::memset(&g_state, 0, sizeof(g_state));
		}

		void ResetForBattle() noexcept
		{
			std::memset(&g_state, 0, sizeof(g_state));
		}

		uint32_t GetBattleTurnCounter() noexcept
		{
			return g_state.battleTurnCounter;
		}

		void IncrementBattleTurnCounter() noexcept
		{
			++g_state.battleTurnCounter;
		}

		WaveTimerState& GetEnemyWaveTimer() noexcept
		{
			return g_state.enemyTimer;
		}

		WaveTimerState& GetMilitiaWaveTimer() noexcept
		{
			return g_state.militiaTimer;
		}

		void AddNonReturningMilitia(uint16_t count) noexcept
		{
			const uint32_t sum = static_cast<uint32_t>(g_state.nonReturningMilitia) + static_cast<uint32_t>(count);
			g_state.nonReturningMilitia = (sum > 65535u) ? static_cast<uint16_t>(65535u) : static_cast<uint16_t>(sum);
		}

		uint16_t GetNonReturningMilitia() noexcept
		{
			return g_state.nonReturningMilitia;
		}

		void AddMilitiaSentFromDir(uint8_t dir, uint8_t greens, uint8_t regulars, uint8_t elites) noexcept
		{
			if (dir >= 4u)
			{
				return;
			}
			g_state.militiaSentFromDir[dir][0] = SaturateAddUint8(g_state.militiaSentFromDir[dir][0], greens);
			g_state.militiaSentFromDir[dir][1] = SaturateAddUint8(g_state.militiaSentFromDir[dir][1], regulars);
			g_state.militiaSentFromDir[dir][2] = SaturateAddUint8(g_state.militiaSentFromDir[dir][2], elites);
		}

		void CopyMilitiaSentFromDir(uint8_t outSent[4][3]) noexcept
		{
			std::memcpy(outSent, g_state.militiaSentFromDir, sizeof(g_state.militiaSentFromDir));
		}

		bool HasAnyMilitiaSent() noexcept
		{
			for (uint8_t dir = 0; dir < 4u; ++dir)
			{
				if (g_state.militiaSentFromDir[dir][0] || g_state.militiaSentFromDir[dir][1] || g_state.militiaSentFromDir[dir][2])
				{
					return true;
				}
			}
			return false;
		}

		void ClearMilitiaReturnCounters() noexcept
		{
			g_state.nonReturningMilitia = 0u;
			std::memset(g_state.militiaSentFromDir, 0, sizeof(g_state.militiaSentFromDir));
		}

		void MarkArrivalApPending(uint8_t ubID) noexcept
		{
			g_state.arrivalApPending[ubID] = 1u;
		}

		bool ConsumeArrivalApPending(uint8_t ubID) noexcept
		{
			if (g_state.arrivalApPending[ubID] != 0u)
			{
				g_state.arrivalApPending[ubID] = 0u;
				return true;
			}
			return false;
		}

		void ClearSoldierTracking(uint8_t ubID) noexcept
		{
			g_state.arrivalApPending[ubID] = 0u;
		}

		BOOLEAN WriteSaveSection(HWFILE hFile)
		{
			SaveSections::SectionWriteContext ctx = {};
			if (!SaveSections::BeginSection(hFile, SaveSectionsData::SAVE_SECTION_REINFORCEMENTS, REINFORCEMENT_SECTION_VERSION, &ctx))
			{
				return FALSE;
			}

			SavePayloadV1 payload = {};
			payload.battleTurnCounter = g_state.battleTurnCounter;
			payload.enemyNextWaveTurn = g_state.enemyTimer.nextWaveTurn;
			payload.militiaNextWaveTurn = g_state.militiaTimer.nextWaveTurn;
			payload.nonReturningMilitia = g_state.nonReturningMilitia;
			payload.enemyArmed = g_state.enemyTimer.armed ? 1u : 0u;
			payload.militiaArmed = g_state.militiaTimer.armed ? 1u : 0u;
			std::memcpy(payload.militiaSentFromDir, g_state.militiaSentFromDir, sizeof(payload.militiaSentFromDir));
			std::memcpy(payload.arrivalApPending, g_state.arrivalApPending, sizeof(payload.arrivalApPending));

			if (!SaveSections::WriteBlob(hFile, &payload, static_cast<UINT32>(sizeof(payload))))
			{
				return FALSE;
			}

			return SaveSections::EndSection(hFile, &ctx);
		}

		BOOLEAN ReadSaveSection(HWFILE hFile, UINT32 /*uiSectionVersion*/, UINT32 uiSize)
		{
			ResetAll();

			if (uiSize < static_cast<UINT32>(sizeof(SavePayloadV1)))
			{
				return SaveSections::SkipBytes(hFile, uiSize);
			}

			SavePayloadV1 payload = {};
			UINT32 uiBytesRead = 0;
			if (!FileRead(hFile, &payload, static_cast<UINT32>(sizeof(payload)), &uiBytesRead)
				|| uiBytesRead != static_cast<UINT32>(sizeof(payload)))
			{
				return FALSE;
			}

			g_state.battleTurnCounter = payload.battleTurnCounter;
			g_state.enemyTimer.armed = (payload.enemyArmed != 0u);
			g_state.enemyTimer.nextWaveTurn = payload.enemyNextWaveTurn;
			g_state.militiaTimer.armed = (payload.militiaArmed != 0u);
			g_state.militiaTimer.nextWaveTurn = payload.militiaNextWaveTurn;
			g_state.nonReturningMilitia = payload.nonReturningMilitia;
			std::memcpy(g_state.militiaSentFromDir, payload.militiaSentFromDir, sizeof(g_state.militiaSentFromDir));
			std::memcpy(g_state.arrivalApPending, payload.arrivalApPending, sizeof(g_state.arrivalApPending));

			const UINT32 uiTrailing = uiSize - static_cast<UINT32>(sizeof(SavePayloadV1));
			if (uiTrailing > 0u)
			{
				return SaveSections::SkipBytes(hFile, uiTrailing);
			}

			return TRUE;
		}

		void ResetSaveSection()
		{
			ResetAll();
		}
	}
}
