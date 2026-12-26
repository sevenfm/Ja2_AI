#ifndef __LEGION2_SAVE_STATE_H
#define __LEGION2_SAVE_STATE_H

#include "Feature/Legion2/Legion2Types.h"

namespace Legion2
{
	const UINT32 LEGION2_SAVE_FORMAT_VERSION = 1u;

	void ResetSaveState(Legion2SaveState& state, UINT8 ubDefaultEndDay) noexcept;

	// Binary buffer helpers (also used by standalone ASan unit tests without HWFILE).
	UINT32 GetSerializedSaveStateSize() noexcept;
	BOOLEAN SerializeSaveStateToBuffer(const Legion2SaveState& state, UINT8* pBuf, UINT32 uiBufSize) noexcept;
	BOOLEAN DeserializeSaveStateFromBuffer(Legion2SaveState& state, const UINT8* pBuf, UINT32 uiBufSize, UINT32 uiVersion) noexcept;

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	BOOLEAN WriteSaveStateToFile(HWFILE hFile, const Legion2SaveState& state);
	BOOLEAN ReadSaveStateFromFile(HWFILE hFile, Legion2SaveState& state, UINT32 uiVersion, UINT32 uiPayloadSize);
#endif
}

#endif
