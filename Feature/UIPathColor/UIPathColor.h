#ifndef FEATURE_UI_PATH_COLOR_H
#define FEATURE_UI_PATH_COLOR_H

#include "Types.h"

class SOLDIERTYPE;

namespace UIPathColor
{
	enum
	{
		PATH_COLOR_MODE_STANCE = 0,
		PATH_COLOR_MODE_ATTACK_AP = 1,
		PATH_COLOR_MODE_COVER = 2
	};

	struct AttackEstimate
	{
		BOOLEAN fUseAttackMode;
		INT16 sHipAP;
		INT16 sRaisedAP;
		INT16 sFullAimAP;
	};

	UINT8 GetConfiguredMode();

	void PrepareAttackEstimate(SOLDIERTYPE* pSold, UINT16 usMovementMode, AttackEstimate* pOut);

	INT16 SelectAttackColorIndex(INT16 sMoveAP, INT16 sAPBudget, const AttackEstimate* pEstimate);

	INT16 SelectCoverColorIndex(SOLDIERTYPE* pSold, INT32 sGridNo, INT16 sMoveAP, INT16 sAPBudget, BOOLEAN fStandingOnly);
}

#endif
