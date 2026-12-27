#include <cstring>
#include <vector>

#include "Feature/Legion2/Legion2SaveState.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "Feature/SaveSections/SaveSections.h"
#include "FileMan.h"
#endif

namespace Legion2
{
	namespace
	{
		// Flat wire layout for LEGION2_SAVE_FORMAT_VERSION == 1:
		//   ubAtakSektor[256][256] = 65536 bytes
		//   ubAltNewSectors[256]   =   256 bytes
		//   5 state bytes + 16 reserved bytes = 21 bytes
		// Total = 65813 bytes (platform-independent byte array, no struct padding hazards).
		const UINT32 WIRE_ATAK_SIZE     = NUM_SECTORS * MAX_CIV_GROUPS;
		const UINT32 WIRE_ALT_SIZE      = NUM_SECTORS;
		const UINT32 WIRE_SCALAR_SIZE   = 5u + 16u;
		const UINT32 WIRE_V1_TOTAL_SIZE = WIRE_ATAK_SIZE + WIRE_ALT_SIZE + WIRE_SCALAR_SIZE;
	}

	void ResetSaveState(Legion2SaveState& state, UINT8 ubDefaultEndDay) noexcept
	{
		std::memset(&state, 0, sizeof(state));
		state.ubGameEndDay = (ubDefaultEndDay <= GAME_END_DAY_UNLIMITED) ? ubDefaultEndDay : GAME_END_DAY_UNLIMITED;
		state.ubLaptopEnabled = 1u;
		state.ubLaptopRandomBroken = 1u; // Legion 2 polarity: TRUE (1) = internet connected, FALSE (0) = no signal
		state.ubAltMercNames = 0u;
		state.ubHiddenMercNames = 0u;
		state.uiEndDayCount = 200u;
	}

	UINT32 GetSerializedSaveStateSize() noexcept
	{
		return WIRE_V1_TOTAL_SIZE;
	}

	BOOLEAN SerializeSaveStateToBuffer(const Legion2SaveState& state, UINT8* pBuf, UINT32 uiBufSize) noexcept
	{
		if (pBuf == nullptr || uiBufSize < WIRE_V1_TOTAL_SIZE)
		{
			return FALSE;
		}

		UINT32 uiOffset = 0u;
		std::memcpy(pBuf + uiOffset, state.ubAtakSektor, WIRE_ATAK_SIZE);
		uiOffset += WIRE_ATAK_SIZE;

		std::memcpy(pBuf + uiOffset, state.ubAltNewSectors, WIRE_ALT_SIZE);
		uiOffset += WIRE_ALT_SIZE;

		pBuf[uiOffset++] = state.ubGameEndDay;
		pBuf[uiOffset++] = state.ubLaptopEnabled;
		pBuf[uiOffset++] = state.ubLaptopRandomBroken;
		pBuf[uiOffset++] = state.ubAltMercNames;
		pBuf[uiOffset++] = state.ubHiddenMercNames;

		UINT8 ubReservedWire[16];
		std::memcpy(ubReservedWire, state.ubReserved, sizeof(ubReservedWire));
		ubReservedWire[0] = static_cast<UINT8>(state.uiEndDayCount & 0xFFu);
		ubReservedWire[1] = static_cast<UINT8>((state.uiEndDayCount >> 8) & 0xFFu);
		ubReservedWire[2] = static_cast<UINT8>((state.uiEndDayCount >> 16) & 0xFFu);
		ubReservedWire[3] = static_cast<UINT8>((state.uiEndDayCount >> 24) & 0xFFu);
		std::memcpy(pBuf + uiOffset, ubReservedWire, sizeof(ubReservedWire));
		return TRUE;
	}

	BOOLEAN DeserializeSaveStateFromBuffer(Legion2SaveState& state, const UINT8* pBuf, UINT32 uiBufSize, UINT32 uiVersion) noexcept
	{
		ResetSaveState(state, GAME_END_DAY_UNLIMITED);

		if (pBuf == nullptr || uiVersion == 0u || uiBufSize < WIRE_V1_TOTAL_SIZE)
		{
			return FALSE;
		}

		UINT32 uiOffset = 0u;
		std::memcpy(state.ubAtakSektor, pBuf + uiOffset, WIRE_ATAK_SIZE);
		uiOffset += WIRE_ATAK_SIZE;

		std::memcpy(state.ubAltNewSectors, pBuf + uiOffset, WIRE_ALT_SIZE);
		uiOffset += WIRE_ALT_SIZE;

		state.ubGameEndDay = pBuf[uiOffset++];
		if (state.ubGameEndDay > GAME_END_DAY_UNLIMITED)
		{
			state.ubGameEndDay = GAME_END_DAY_UNLIMITED;
		}
		state.ubLaptopEnabled = pBuf[uiOffset++] ? 1u : 0u;
		state.ubLaptopRandomBroken = pBuf[uiOffset++] ? 1u : 0u;
		state.ubAltMercNames = pBuf[uiOffset++] ? 1u : 0u;
		state.ubHiddenMercNames = pBuf[uiOffset++] ? 1u : 0u;

		std::memcpy(state.ubReserved, pBuf + uiOffset, sizeof(state.ubReserved));
		const UINT32 uiPackedEndDay =
			static_cast<UINT32>(state.ubReserved[0]) |
			(static_cast<UINT32>(state.ubReserved[1]) << 8) |
			(static_cast<UINT32>(state.ubReserved[2]) << 16) |
			(static_cast<UINT32>(state.ubReserved[3]) << 24);
		state.uiEndDayCount = (uiPackedEndDay > 0u) ? uiPackedEndDay : 200u;
		return TRUE;
	}

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	BOOLEAN WriteSaveStateToFile(HWFILE hFile, const Legion2SaveState& state)
	{
		std::vector<UINT8> buf(WIRE_V1_TOTAL_SIZE, 0u);
		if (!SerializeSaveStateToBuffer(state, &buf[0], WIRE_V1_TOTAL_SIZE))
		{
			return FALSE;
		}
		return SaveSections::WriteBlob(hFile, &buf[0], WIRE_V1_TOTAL_SIZE);
	}

	BOOLEAN ReadSaveStateFromFile(HWFILE hFile, Legion2SaveState& state, UINT32 uiVersion, UINT32 uiPayloadSize)
	{
		ResetSaveState(state, GAME_END_DAY_UNLIMITED);

		if (uiVersion == 0u || uiPayloadSize < WIRE_V1_TOTAL_SIZE)
		{
			return SaveSections::SkipBytes(hFile, uiPayloadSize);
		}

		std::vector<UINT8> buf(WIRE_V1_TOTAL_SIZE, 0u);
		UINT32 uiBytesRead = 0u;
		if (!FileRead(hFile, &buf[0], WIRE_V1_TOTAL_SIZE, &uiBytesRead) || uiBytesRead != WIRE_V1_TOTAL_SIZE)
		{
			return FALSE;
		}

		if (uiPayloadSize > WIRE_V1_TOTAL_SIZE)
		{
			if (!SaveSections::SkipBytes(hFile, uiPayloadSize - WIRE_V1_TOTAL_SIZE))
			{
				return FALSE;
			}
		}

		return DeserializeSaveStateFromBuffer(state, &buf[0], WIRE_V1_TOTAL_SIZE, uiVersion);
	}
#endif
}
