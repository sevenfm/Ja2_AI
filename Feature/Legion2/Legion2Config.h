#ifndef __LEGION2_CONFIG_H
#define __LEGION2_CONFIG_H

#include "Feature/Legion2/Legion2Types.h"

namespace Legion2
{
	void InitDefaultOptions(Legion2Options& out) noexcept;
	void InitDefaultSlotRules(SlotRule* pRules, UINT32 uiCount) noexcept;

	// Pure line-based parser helpers (used by both game VFS loader and standalone unit tests).
	// Resilient to missing ';' on comment lines (e.g. Legion2_Options.ini L126, prof031.ini L1).
	void ParseOptionsFromText(const char* szIniText, Legion2Options& out) noexcept;
	void MergeOptionsFromText(const char* szIniText, Legion2Options& out) noexcept;

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	// Load Legion2_Options.ini from VFS (falls back cleanly to defaults if missing).
	BOOLEAN LoadOptionsFromVfs(Legion2Options& out);

	// Apply ONLY campaign-essential overrides to gGameExternalOptions (arrival K6, NUM_P_ITEMS=4,
	// BRIEFING_ROOM, RECRUITABLE_JOHN_KULBA=FALSE). Leaves gameplay/UI preferences to Ja2_Options.ini.
	void ApplyEssentialExternalOptions(const Legion2Options& opt);

	// Load TableData\Profile\aim\prof%03d.ini slot restriction rules (HandleSlotA / HandleSlotB).
	void LoadProfileSlotRules(SlotRule* pRules, UINT32 uiCount);

	// Load a single profile .ini file (replacing Legion 2's MERC_INIT).
	BOOLEAN LoadProfileIni(const char* szFilePath, UINT32 uiProfileId, const char* szSection);
#endif
}

#endif
