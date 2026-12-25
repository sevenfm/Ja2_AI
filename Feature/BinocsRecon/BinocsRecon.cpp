#include "Feature/BinocsRecon/BinocsRecon.h"
#include "Feature/BinocsRecon/BinocsReconCore.h"

#include "Animation Control.h"
#include "FileMan.h"
#include "GameSettings.h"
#include "Handle UI.h"
#include "Interface Cursors.h"
#include "Interface.h"
#include "Isometric Utils.h"
#include "Item Types.h"
#include "Items.h"
#include "LOS.h"
#include "Overhead.h"
#include "Points.h"
#include "Soldier Control.h"
#include "UI Cursors.h"
#include "Weapons.h"
#include "opplist.h"
#include "worldman.h"

namespace
{
	bool g_isWatchingCheck = false;
	bool g_checkedCursorAssets = false;
	bool g_hasBinocsCursorAssets = false;

	bool HasBinocsCursorAssets()
	{
		if (!g_checkedCursorAssets)
		{
			g_checkedCursorAssets = true;
			g_hasBinocsCursorAssets =
				(FileExists(const_cast<STR>("CURSORS\\binocs.sti")) != FALSE) &&
				(FileExists(const_cast<STR>("CURSORS\\binocs_r.sti")) != FALSE);
		}
		return g_hasBinocsCursorAssets;
	}

	class ScopedWatchingVisionCheck
	{
	public:
		ScopedWatchingVisionCheck() noexcept
			: m_prevForceBinocsReady(gbForceBinocsReady)
			, m_prevWatchingCheck(g_isWatchingCheck)
		{
			gbForceBinocsReady = true;
			g_isWatchingCheck = true;
		}

		~ScopedWatchingVisionCheck() noexcept
		{
			gbForceBinocsReady = m_prevForceBinocsReady;
			g_isWatchingCheck = m_prevWatchingCheck;
		}

		ScopedWatchingVisionCheck(const ScopedWatchingVisionCheck&) = delete;
		ScopedWatchingVisionCheck& operator=(const ScopedWatchingVisionCheck&) = delete;

	private:
		bool m_prevForceBinocsReady;
		bool m_prevWatchingCheck;
	};
}

namespace BinocsRecon
{
	bool IsWatchingCheck() noexcept
	{
		return g_isWatchingCheck;
	}

	BOOLEAN IsWatching(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return FALSE;
		}

		return (pSoldier->usSkillCounter[SOLDIER_COUNTER_BINOCS_WATCH] > 0) ? TRUE : FALSE;
	}

	BOOLEAN CanWatch(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr ||
			!pSoldier->bActive ||
			!pSoldier->bInSector ||
			!pSoldier->IsMercBodyType())
		{
			return FALSE;
		}

		if (pSoldier->stats.bLife < OKLIFE ||
			pSoldier->IsUnconscious() ||
			pSoldier->flags.fMercAsleep ||
			pSoldier->bCollapsed ||
			pSoldier->bBreathCollapsed ||
			pSoldier->IsCowering() ||
			pSoldier->bBlindedCounter > 0 ||
			(pSoldier->usSoldierFlagMask & SOLDIER_POW) != 0)
		{
			return FALSE;
		}

		if (TileIsOutOfBounds(pSoldier->sGridNo) ||
			WaterTooDeepForAttacks(pSoldier->sGridNo, pSoldier->pathing.bLevel != 0))
		{
			return FALSE;
		}

		if (!pSoldier->inv[HANDPOS].exists())
		{
			return FALSE;
		}

		const UINT16 usItem = pSoldier->inv[HANDPOS].usItem;
		if (IsWeapon(usItem))
		{
			return FALSE;
		}

		const INVTYPE& item = Item[usItem];
		if ((item.usItemClass & IC_MISC) == 0 ||
			(item.usItemClass & (IC_ARMOUR | IC_FACE)) != 0)
		{
			return FALSE;
		}

		if (pSoldier->inv[HANDPOS][0]->data.objectStatus < USABLE)
		{
			return FALSE;
		}

		if (item.needsbatteries && FindAttachedBatteries(&(pSoldier->inv[HANDPOS])) == nullptr)
		{
			return FALSE;
		}

		if (item.ubCursor != BINOCCURS &&
			GetObjectModifier(pSoldier, &(pSoldier->inv[HANDPOS]), gAnimControl[pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_SPOTTER) <= 0)
		{
			return FALSE;
		}

		return TRUE;
	}

	INT16 GetWatchAPCost() noexcept
	{
		return APBPConstants[AP_SPOTTER];
	}

	BOOLEAN StartWatching(SOLDIERTYPE* pSoldier, BOOLEAN fDeductAP, BOOLEAN fShowFeedback)
	{
		if (!CanWatch(pSoldier) || IsWatching(pSoldier))
		{
			return FALSE;
		}

		const INT16 sAPCost = GetWatchAPCost();
		if (fDeductAP)
		{
			if (!EnoughPoints(pSoldier, sAPCost, 0, fShowFeedback))
			{
				return FALSE;
			}

			// Deduct AP before activating watching so DeductPoints clears prior spotting/focusing without cancelling our new state.
			DeductPoints(pSoldier, sAPCost, 0, 0);
		}

		pSoldier->usSkillCounter[SOLDIER_COUNTER_BINOCS_WATCH] = 1;

		// Run an immediate silent sight check without triggering sighting interrupts.
		HandleSight(pSoldier, SIGHT_LOOK);

		if (pSoldier->bTeam == OUR_TEAM)
		{
			DirtyMercPanelInterface(pSoldier, DIRTYLEVEL1);
		}

		return TRUE;
	}

	void StopWatching(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || pSoldier->usSkillCounter[SOLDIER_COUNTER_BINOCS_WATCH] == 0)
		{
			return;
		}

		pSoldier->usSkillCounter[SOLDIER_COUNTER_BINOCS_WATCH] = 0;

		if (pSoldier->bTeam == OUR_TEAM)
		{
			DirtyMercPanelInterface(pSoldier, DIRTYLEVEL1);
		}
	}

	void TryReconSight(SOLDIERTYPE* pSoldier, SOLDIERTYPE* pOpponent)
	{
		if (pSoldier == nullptr || pOpponent == nullptr)
		{
			return;
		}

		if (pSoldier->bTeam != OUR_TEAM || !IsWatching(pSoldier))
		{
			return;
		}

		if (!CanWatch(pSoldier))
		{
			StopWatching(pSoldier);
			return;
		}

		if (!pOpponent->bActive ||
			!pOpponent->bInSector ||
			pOpponent->stats.bLife <= 0 ||
			TileIsOutOfBounds(pOpponent->sGridNo) ||
			pOpponent->UsesScubaGear())
		{
			return;
		}

		if (CONSIDERED_NEUTRAL(pOpponent, pSoldier) ||
			CONSIDERED_NEUTRAL(pSoldier, pOpponent) ||
			pSoldier->bSide == pOpponent->bSide ||
			!pSoldier->RecognizeAsCombatant(pOpponent->ubID))
		{
			return;
		}

		INT8* const pPersOL = &(pSoldier->aiData.bOppList[pOpponent->ubID]);
		INT8* const pbPublOL = &(gbPublicOpplist[pSoldier->bTeam][pOpponent->ubID]);
		if (*pPersOL == SEEN_CURRENTLY)
		{
			return;
		}

		const INT8 bFacingDir = pSoldier->pathing.bDesiredDirection;
		const INT8 bDir = static_cast<INT8>(atan8(pSoldier->sX, pSoldier->sY, pOpponent->sX, pOpponent->sY));
		if (!BinocsReconCore::IsWithinFrontThreeDirections(bFacingDir, bDir))
		{
			return;
		}

		const INT8 bAware = (*pPersOL != NOT_HEARD_OR_SEEN || *pbPublOL != NOT_HEARD_OR_SEEN) ? TRUE : FALSE;

		ScopedWatchingVisionCheck visionGuard;

		const INT16 sDistVisible = DistanceVisible(pSoldier, bFacingDir, bDir, pOpponent->sGridNo, pOpponent->pathing.bLevel, FALSE);
		const INT16 sDistAway = static_cast<INT16>(PythSpacesAway(pSoldier->sGridNo, pOpponent->sGridNo));
		if (sDistAway > sDistVisible)
		{
			return;
		}

		if (!SoldierToSoldierLineOfSightTest(pSoldier, pOpponent, bAware, sDistVisible))
		{
			return;
		}

		// Record contact in personal opplist as SEEN_THIS_TURN (never downgrading SEEN_CURRENTLY).
		UpdatePersonal(pSoldier, pOpponent->ubID, SEEN_THIS_TURN, pOpponent->sGridNo, pOpponent->pathing.bLevel);

		// Directly share contact to team public opplist without triggering UpdatePublic()'s 360-degree teammate re-sight loop.
		if (*pbPublOL != SEEN_CURRENTLY)
		{
			const int upgradeDelta = gubKnowledgeValue[*pbPublOL - OLDEST_HEARD_VALUE][SEEN_THIS_TURN - OLDEST_HEARD_VALUE];
			if (BinocsReconCore::ShouldUpgradeOpplistToSeenThisTurn(*pbPublOL, SEEN_CURRENTLY, upgradeDelta))
			{
				*pbPublOL = SEEN_THIS_TURN;
			}

			gsPublicLastKnownOppLoc[pSoldier->bTeam][pOpponent->ubID] = pOpponent->sGridNo;
			gbPublicLastKnownOppLevel[pSoldier->bTeam][pOpponent->ubID] = pOpponent->pathing.bLevel;
		}
	}

	void HandleTurnEndAutoWatch(UINT8 ubEndingTeam)
	{
		if (ubEndingTeam != OUR_TEAM)
		{
			return;
		}

		if ((gTacticalStatus.uiFlags & TURNBASED) == 0 || (gTacticalStatus.uiFlags & INCOMBAT) == 0)
		{
			return;
		}

		const INT16 sWatchAP = GetWatchAPCost();
		const INT16 sMaxCarry = APBPConstants[MAX_AP_CARRIED];

		const INT32 iFirst = gTacticalStatus.Team[OUR_TEAM].bFirstID;
		const INT32 iLast = gTacticalStatus.Team[OUR_TEAM].bLastID;
		for (INT32 cnt = iFirst; cnt <= iLast; ++cnt)
		{
			SOLDIERTYPE* const pSoldier = MercPtrs[cnt];
			if (pSoldier == nullptr || !pSoldier->bActive || !pSoldier->bInSector)
			{
				continue;
			}

			if (IsWatching(pSoldier) || pSoldier->IsSpotting())
			{
				continue;
			}

			if (!CanWatch(pSoldier))
			{
				continue;
			}

			if (!BinocsReconCore::HasExtraAPForAutoWatch(pSoldier->bActionPoints, sMaxCarry, sWatchAP))
			{
				continue;
			}

			StartWatching(pSoldier, TRUE, FALSE);
		}
	}

	UINT8 HandleCursor(SOLDIERTYPE* pSoldier, INT32 /*sGridNo*/, UINT32 /*uiCursorFlags*/)
	{
		if (pSoldier == nullptr)
		{
			return INVALID_ACTION_UICURSOR;
		}

		const BOOLEAN fWatching = IsWatching(pSoldier);
		const INT16 sCost = fWatching ? static_cast<INT16>(0) : GetWatchAPCost();

		const bool fHasCustomCursor = HasBinocsCursorAssets();
		const UINT8 ubGreyCursor = fHasCustomCursor ? BINOCS_GREY_UICURSOR : PLACE_REMOTE_GREY_UICURSOR;
		const UINT8 ubRedCursor = fHasCustomCursor ? BINOCS_RED_UICURSOR : PLACE_REMOTE_RED_UICURSOR;

		if ((gTacticalStatus.uiFlags & TURNBASED) != 0 && (gTacticalStatus.uiFlags & INCOMBAT) != 0)
		{
			gsCurrentActionPoints = sCost;
			gfUIDisplayActionPoints = TRUE;
			gfUIDisplayActionPointsCenter = TRUE;

			if (!fWatching && !EnoughPoints(pSoldier, gsCurrentActionPoints, 0, FALSE))
			{
				gfUIDisplayActionPointsInvalid = TRUE;
				return ubRedCursor;
			}
		}

		return ubGreyCursor;
	}

	BOOLEAN HandleActionModeClick(SOLDIERTYPE* pSoldier, UINT32* puiNewEvent)
	{
		if (pSoldier == nullptr || puiNewEvent == nullptr)
		{
			return FALSE;
		}

		if (GetActionModeCursor(pSoldier) != BINOCCURS)
		{
			return FALSE;
		}

		if (IsWatching(pSoldier))
		{
			StopWatching(pSoldier);
			*puiNewEvent = A_CHANGE_TO_MOVE;
			return TRUE;
		}

		if (StartWatching(pSoldier, TRUE, TRUE))
		{
			*puiNewEvent = A_CHANGE_TO_MOVE;
		}

		return TRUE;
	}
}
