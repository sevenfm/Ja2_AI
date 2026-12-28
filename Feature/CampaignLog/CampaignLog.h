#ifndef __CAMPAIGN_LOG_H
#define __CAMPAIGN_LOG_H

#include "Types.h"

namespace CampaignLog
{
	// SaveSections TLV handlers (forward- and backward-compatible, no SAVE_GAME_VERSION bump)
	BOOLEAN WriteSaveSection(HWFILE hFile);
	BOOLEAN ReadSaveSection(HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize);
	void ResetSaveSection();

	// Campaign lifecycle hooks
	void OnNewGame();
	void OnPostLoadSaveGame();

	// Typed event loggers (automatically stamp world time and current sector)
	void LogFactChanged(UINT16 usFact, BOOLEAN fNewValue, BOOLEAN fFromLua);
	void LogQuestChanged(UINT8 ubQuest, UINT8 ubOldState, UINT8 ubNewState, UINT8 ubSource);
	void LogNpcConverse(UINT8 ubNPC, UINT8 ubMerc, INT8 bApproach, UINT16 usMatchedRecord);
	void LogNpcTrigger(UINT8 ubTargetNPC, UINT8 ubRecord, UINT16 usApproach, UINT16 usFlags);
	void LogNpcAction(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum);
	void LogNpcItemGiven(UINT8 ubNPC, UINT16 usItem, INT8 bInvPos);
	void LogNpcRecruited(UINT8 ubProfileID);
	void LogNpcDied(UINT8 ubProfileID, INT8 bTeam, UINT8 ubAttackerProfile);
	void LogSectorEnter(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fVisitedBefore, UINT16 usNumEnemies);
	void LogBoxingState(INT8 bNewState, UINT8 ubMatchesWon, BOOLEAN fLastWonByPlayer);
	void LogStrategicEvent(UINT8 ubCallbackID, UINT32 uiParam, BOOLEAN fHandledByMod);
	void LogCustomEvent(UINT16 usCode, UINT16 usArg1, UINT16 usArg2, UINT16 usArg3);

	// On-demand in-game export to human-readable text file (e.g. "Logs\\SaveCampaignLog.txt").
	// Returns TRUE on success; if pOutEventCount is non-null, writes the number of stored records.
	BOOLEAN DumpToFile(const CHAR8* szPath, UINT32* pOutEventCount = NULL);

	// Convenience helper for the Ctrl+Alt+J debug hotkey (writes Logs\SaveCampaignLog.txt + ScreenMsg).
	void HandleDumpHotkey();
}

#endif
