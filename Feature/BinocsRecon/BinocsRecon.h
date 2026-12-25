#ifndef FEATURE_BINOCS_RECON_H
#define FEATURE_BINOCS_RECON_H

#include "Types.h"

class SOLDIERTYPE;

namespace BinocsRecon
{
	bool IsWatchingCheck() noexcept;

	BOOLEAN IsWatching(const SOLDIERTYPE* pSoldier);
	BOOLEAN CanWatch(SOLDIERTYPE* pSoldier);
	INT16 GetWatchAPCost() noexcept;

	BOOLEAN StartWatching(SOLDIERTYPE* pSoldier, BOOLEAN fDeductAP, BOOLEAN fShowFeedback);
	void StopWatching(SOLDIERTYPE* pSoldier);

	void TryReconSight(SOLDIERTYPE* pSoldier, SOLDIERTYPE* pOpponent);
	void HandleTurnEndAutoWatch(UINT8 ubEndingTeam);

	UINT8 HandleCursor(SOLDIERTYPE* pSoldier, INT32 sGridNo, UINT32 uiCursorFlags);
	BOOLEAN HandleActionModeClick(SOLDIERTYPE* pSoldier, UINT32* puiNewEvent);
}

#endif
