#include <algorithm>
#include <cstdint>

#include "Feature/UIPathColor/UIPathColor.h"
#include "Feature/UIPathColor/UIPathColorCore.h"

#include "Animation Control.h"
#include "DisplayCover.h"
#include "GameSettings.h"
#include "Isometric Utils.h"
#include "Items.h"
#include "Points.h"
#include "Soldier Control.h"
#include "Soldier Functions.h"
#include "Weapons.h"
#include "worlddef.h"

namespace
{
	// Restores temporary simulation fields on SOLDIERTYPE on every exit path.
	class ScopedSoldierEvalState
	{
	public:
		explicit ScopedSoldierEvalState(SOLDIERTYPE* pSold)
			: m_pSold(pSold)
			, m_usOrigAnimState(pSold->usAnimState)
			, m_bOrigScopeMode(pSold->bScopeMode)
			, m_fOrigDontChargeReadyAPs(pSold->flags.fDontChargeReadyAPs)
		{
		}

		~ScopedSoldierEvalState()
		{
			m_pSold->usAnimState = m_usOrigAnimState;
			m_pSold->bScopeMode = m_bOrigScopeMode;
			m_pSold->flags.fDontChargeReadyAPs = m_fOrigDontChargeReadyAPs;
		}

		ScopedSoldierEvalState(const ScopedSoldierEvalState&) = delete;
		ScopedSoldierEvalState& operator=(const ScopedSoldierEvalState&) = delete;

	private:
		SOLDIERTYPE* m_pSold;
		UINT16 m_usOrigAnimState;
		INT8 m_bOrigScopeMode;
		BOOLEAN m_fOrigDontChargeReadyAPs;
	};

	UINT16 GetSimulatedArrivalAnimState(SOLDIERTYPE* pSold, UINT16 usMovementMode)
	{
		if (pSold->IsVehicle() || pSold->IsRobot())
		{
			return pSold->usAnimState;
		}

		switch (usMovementMode)
		{
		case CRAWLING:
			return PRONE;

		case SWATTING:
		case START_SWAT:
		case SWAT_BACKWARDS:
			return CROUCHING;

		case RUNNING:
		case RUNNING_W_PISTOL:
			return STANDING;

		case WALKING_WEAPON_RDY:
		case WALKING_DUAL_RDY:
		{
			const UINT16 usReady = PickSoldierReadyAnimation(pSold, TRUE, FALSE);
			return (usReady != INVALID_ANIMATION) ? usReady : STANDING;
		}

		case WALKING_ALTERNATIVE_RDY:
		{
			const UINT16 usAltReady = PickSoldierReadyAnimation(pSold, TRUE, TRUE);
			return (usAltReady != INVALID_ANIMATION) ? usAltReady : STANDING;
		}

		case WALKING:
		{
			const UINT32 uiFlags = gAnimControl[pSold->usAnimState].uiFlags;
			if (!pSold->MercInWater() &&
				gAnimControl[pSold->usAnimState].ubEndHeight == ANIM_STAND &&
				(uiFlags & (ANIM_FIREREADY | ANIM_FIRE)) != 0)
			{
				return pSold->usAnimState;
			}
			return STANDING;
		}

		default:
			return STANDING;
		}
	}

	// Pick an in-bounds dummy target tile 1 turn step (45 deg) away from current facing
	// and distinct from sLastTarget so CalcTotalAPsToAttack / MinAPsToThrow conservatively
	// include both 1 turning step and AP_CHANGE_TARGET without triggering 135 deg re-raise.
	INT32 PickDummyTargetGridNo(SOLDIERTYPE* pSold)
	{
		if (TileIsOutOfBounds(pSold->sGridNo))
		{
			return NOWHERE;
		}

		const INT32 sOrigX = pSold->sGridNo % WORLD_COLS;
		const INT32 sOrigY = pSold->sGridNo / WORLD_COLS;

		static const INT32 kDirDX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		static const INT32 kDirDY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		static const INT32 kDistances[4] = { 14, 8, 4, 1 };
		static const INT32 kDirOffsets[7] = { 1, 7, 2, 6, 3, 5, 4 };

		const INT32 iBaseDir = static_cast<INT32>(pSold->ubDirection) & 7;

		for (int dIdx = 0; dIdx < 4; ++dIdx)
		{
			const INT32 iDist = kDistances[dIdx];
			for (int oIdx = 0; oIdx < 7; ++oIdx)
			{
				const INT32 iDir = (iBaseDir + kDirOffsets[oIdx]) & 7;
				const INT32 sCandX = sOrigX + kDirDX[iDir] * iDist;
				const INT32 sCandY = sOrigY + kDirDY[iDir] * iDist;

				if (sCandX < 0 || sCandX >= WORLD_COLS || sCandY < 0 || sCandY >= WORLD_ROWS)
				{
					continue;
				}

				const INT32 sCandGrid = MAPROWCOLTOPOS(sCandY, sCandX);
				if (sCandGrid == pSold->sGridNo || sCandGrid == pSold->sLastTarget)
				{
					continue;
				}

				if (GetDirectionToSpot(sCandGrid, pSold) != pSold->ubDirection)
				{
					return sCandGrid;
				}
			}
		}

		return NOWHERE;
	}

	UINT32 GetActiveHandItemClass(SOLDIERTYPE* pSold, UINT16* pusActiveItem)
	{
		if (!pSold->inv[HANDPOS].exists())
		{
			if (pusActiveItem != nullptr)
			{
				*pusActiveItem = NONE;
			}
			return IC_PUNCH;
		}

		if (pSold->bWeaponMode == WM_ATTACHED_GL ||
			pSold->bWeaponMode == WM_ATTACHED_GL_BURST ||
			pSold->bWeaponMode == WM_ATTACHED_GL_AUTO)
		{
			const UINT16 usGLItem = GetAttachedGrenadeLauncher(&(pSold->inv[HANDPOS]));
			if (usGLItem != NONE)
			{
				if (pusActiveItem != nullptr)
				{
					*pusActiveItem = usGLItem;
				}
				return Item[usGLItem].usItemClass;
			}
		}

		const UINT16 usUsedItem = pSold->GetUsedWeaponNumber(&(pSold->inv[HANDPOS]));
		if (pusActiveItem != nullptr)
		{
			*pusActiveItem = usUsedItem;
		}
		return Item[usUsedItem].usItemClass;
	}
}

namespace UIPathColor
{
	UINT8 GetConfiguredMode()
	{
		return SanitizeMode(gGameExternalOptions.ubUIPathColor);
	}

	void PrepareAttackEstimate(SOLDIERTYPE* pSold, UINT16 usMovementMode, AttackEstimate* pOut)
	{
		if (pOut == nullptr)
		{
			return;
		}

		pOut->fUseAttackMode = FALSE;
		pOut->sHipAP = -1;
		pOut->sRaisedAP = -1;
		pOut->sFullAimAP = -1;

		if (pSold == nullptr)
		{
			return;
		}

		// Regular passenger vehicles cannot attack; fall back to stance/gear colors (Mode 0).
		if (pSold->IsVehicle() && !pSold->IsTank())
		{
			return;
		}

		UINT16 usActiveItem = NONE;
		const UINT32 uiItemClass = GetActiveHandItemClass(pSold, &usActiveItem);

		const INT32 sDummyGridNo = PickDummyTargetGridNo(pSold);
		if (TileIsOutOfBounds(sDummyGridNo))
		{
			return;
		}

		ScopedSoldierEvalState guard(pSold);
		pSold->usAnimState = GetSimulatedArrivalAnimState(pSold, usMovementMode);

		if ((uiItemClass & (IC_GUN | IC_LAUNCHER | IC_THROWING_KNIFE)) != 0)
		{
			// Unloaded guns/launchers fall back to Mode 0.
			if ((uiItemClass & (IC_GUN | IC_LAUNCHER)) != 0 && !EnoughAmmo(pSold, FALSE, HANDPOS))
			{
				return;
			}

			const UINT8 ubAltMode = gGameExternalOptions.ubAllowAlternativeWeaponHolding;

			if (ubAltMode == 3)
			{
				// Hip / alt-aim shot (if valid for this weapon & arrival stance)
				pSold->bScopeMode = USE_ALT_WEAPON_HOLD;
				if (pSold->IsValidAlternativeFireMode(0, sDummyGridNo))
				{
					pOut->sHipAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, 0);
				}

				// Regular raised weapon (0 aim clicks) and full-aimed shot
				pSold->bScopeMode = 0;
				const INT16 sMaxAim = static_cast<INT16>(AllowedAimingLevels(pSold, sDummyGridNo));
				pOut->sRaisedAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, 0);
				pOut->sFullAimAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, sMaxAim);
			}
			else if (ubAltMode == 1 || ubAltMode == 2)
			{
				const INT16 sMaxAim = static_cast<INT16>(AllowedAimingLevels(pSold, sDummyGridNo));
				if (pSold->IsValidAlternativeFireMode(0, sDummyGridNo))
				{
					pOut->sHipAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, 0);
					const INT16 sMinRaisedAim = (ubAltMode == 1)
						? (std::min)(static_cast<INT16>(1), sMaxAim)
						: (std::min)(static_cast<INT16>(GetNumberAltFireAimLevels(pSold, sDummyGridNo) + 1), sMaxAim);
					pOut->sRaisedAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, sMinRaisedAim);
				}
				else
				{
					pOut->sRaisedAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, 0);
				}
				pOut->sFullAimAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, sMaxAim);
			}
			else
			{
				const INT16 sMaxAim = static_cast<INT16>(AllowedAimingLevels(pSold, sDummyGridNo));
				pOut->sRaisedAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, 0);
				pOut->sFullAimAP = CalcTotalAPsToAttack(pSold, sDummyGridNo, TRUE, sMaxAim);
			}

			pOut->fUseAttackMode = TRUE;
			return;
		}

		if ((uiItemClass & (IC_GRENADE | IC_THROWN)) != 0)
		{
			pOut->sFullAimAP = MinAPsToThrow(pSold, sDummyGridNo, TRUE);
			pOut->fUseAttackMode = TRUE;
			return;
		}

		if ((uiItemClass & (IC_BLADE | IC_PUNCH | IC_TENTACLES)) != 0)
		{
			// Compute melee AP directly without CalcTotalAPsToAttack (which recurses into PlotPath).
			INT32 iBaseAP = MinAPsToPunch(pSold, NOWHERE);
			if (gAnimControl[pSold->usAnimState].ubEndHeight == ANIM_PRONE)
			{
				iBaseAP += GetAPsToChangeStance(pSold, ANIM_STAND);
				iBaseAP += static_cast<INT32>(CalculateTurningCost(pSold, usActiveItem, TRUE, ANIM_STAND));
			}
			else
			{
				iBaseAP += static_cast<INT32>(CalculateTurningCost(pSold, usActiveItem, TRUE));
			}

			const INT32 iMaxAim = static_cast<INT32>(AllowedAimingLevels(pSold, sDummyGridNo));
			pOut->sRaisedAP = static_cast<INT16>(iBaseAP);
			pOut->sFullAimAP = static_cast<INT16>(iBaseAP + iMaxAim * APBPConstants[AP_CLICK_AIM]);
			pOut->fUseAttackMode = TRUE;
			return;
		}

		// Non-attack tools (medkit, wirecutters, toolkit, binoculars, etc.) fall back to Mode 0.
	}

	INT16 SelectAttackColorIndex(INT16 sMoveAP, INT16 sAPBudget, const AttackEstimate* pEstimate)
	{
		if (pEstimate == nullptr || !pEstimate->fUseAttackMode)
		{
			return (sMoveAP > sAPBudget) ? kFootRed : kFootOrange;
		}

		AttackAPThresholds thresholds = {};
		thresholds.fValid = true;
		thresholds.sHipAP = pEstimate->sHipAP;
		thresholds.sRaisedAP = pEstimate->sRaisedAP;
		thresholds.sFullAimAP = pEstimate->sFullAimAP;
		return SelectAttackStepColorIndex(sMoveAP, sAPBudget, thresholds);
	}

	INT16 SelectCoverColorIndex(SOLDIERTYPE* pSold, INT32 sGridNo, INT16 sMoveAP, INT16 sAPBudget, BOOLEAN fStandingOnly)
	{
		if (sMoveAP > sAPBudget)
		{
			return kFootRed;
		}

		if (pSold == nullptr || TileIsOutOfBounds(sGridNo))
		{
			return kFootGreen;
		}

		INT8 bCover = MAX_COVER;
		CalculateCoverForSoldier(pSold, sGridNo, (pSold->pathing.bLevel > 0) ? TRUE : FALSE, bCover);
		return SelectCoverStepColorIndex(sMoveAP, sAPBudget, bCover, fStandingOnly != FALSE);
	}
}
