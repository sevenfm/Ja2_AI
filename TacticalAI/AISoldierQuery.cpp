#include <cstdint>

#include "AISoldierQuery.h"
#include "ai.h"
#include "AIInternals.h"
#include "Overhead.h"
#include "Soldier Control.h"
#include "Render Fun.h"
#include "Isometric Utils.h"

namespace AIQuery
{
namespace
{
	constexpr UINT32 kSpatialConstraintMask =
		Core::CONSTR_NEAR |
		Core::CONSTR_NEAR_STRICT |
		Core::CONSTR_AT_SPOT |
		Core::CONSTR_LEVEL |
		Core::CONSTR_ROOM |
		Core::CONSTR_DIRECTION;

	bool ResolveTargetLocation(SOLDIERTYPE *pTarget, const Query &q, INT32 &sOutSpot, INT8 &bOutLevel)
	{
		switch (q.eLocSource)
		{
		case Core::LOC_ACTUAL:
			sOutSpot = pTarget->sGridNo;
			bOutLevel = pTarget->pathing.bLevel;
			return !TileIsOutOfBounds(sOutSpot);

		case Core::LOC_KNOWN:
			if (q.pViewer == nullptr)
			{
				return false;
			}
			if (Knowledge(q.pViewer, pTarget->ubID) == NOT_HEARD_OR_SEEN)
			{
				return false;
			}
			sOutSpot = KnownLocation(q.pViewer, pTarget->ubID);
			bOutLevel = KnownLevel(q.pViewer, pTarget->ubID);
			return !TileIsOutOfBounds(sOutSpot);

		case Core::LOC_PUBLIC_KNOWN:
			if (!Core::TeamIndexValid(q.bTeam, MAXTEAMS))
			{
				return false;
			}
			if (PublicKnowledge(static_cast<UINT8>(q.bTeam), pTarget->ubID) == NOT_HEARD_OR_SEEN)
			{
				return false;
			}
			sOutSpot = KnownPublicLocation(static_cast<UINT8>(q.bTeam), pTarget->ubID);
			bOutLevel = KnownPublicLevel(static_cast<UINT8>(q.bTeam), pTarget->ubID);
			return !TileIsOutOfBounds(sOutSpot);
		}
		return false;
	}

	bool EvaluateCandidate(SOLDIERTYPE *pTarget, const Query &q)
	{
		if (pTarget == nullptr || !pTarget->bActive || !pTarget->bInSector)
		{
			return false;
		}

		// Scope-specific eligibility
		switch (q.eScope)
		{
		case Core::SCOPE_FRIENDS:
		case Core::SCOPE_ALLIES:
			if (pTarget == q.pViewer)
			{
				return false;
			}
			break;

		case Core::SCOPE_OPPONENTS:
			if (!ValidOpponent(q.pViewer, pTarget))
			{
				return false;
			}
			break;

		case Core::SCOPE_TEAM_OPPONENTS:
			if (!ValidTeamOpponent(q.bTeam, pTarget))
			{
				return false;
			}
			break;

		case Core::SCOPE_NEUTRALS:
			if (pTarget == q.pViewer || !CONSIDERED_NEUTRAL(q.pViewer, pTarget))
			{
				return false;
			}
			break;

		case Core::SCOPE_TEAM:
		case Core::SCOPE_ALLIED_TEAMS:
		case Core::SCOPE_OTHER_SIDES:
		case Core::SCOPE_ALL_SOLDIERS:
			break;

		case Core::SCOPE_NONE:
		default:
			return false;
		}

		// Fast soldier flag checks
		if (q.uiFlags != Core::FLAG_NONE)
		{
			Core::SoldierSnapshot snap;
			snap.bLife = pTarget->stats.bLife;
			snap.bLifeMax = pTarget->stats.bLifeMax;
			snap.bLevel = pTarget->pathing.bLevel;
			snap.bOrders = pTarget->aiData.bOrders;
			snap.fCollapsed = (pTarget->bCollapsed != FALSE);
			snap.fBreathCollapsed = (pTarget->bBreathCollapsed != FALSE);
			snap.fUnconscious = (q.uiFlags & Core::FLAG_NOT_UNCONSCIOUS) ? (pTarget->IsUnconscious() != FALSE) : false;
			snap.fCowering = (q.uiFlags & Core::FLAG_NOT_COWERING) ? (pTarget->IsCowering() != FALSE) : false;
			snap.fPOW = (q.uiFlags & Core::FLAG_NOT_POW) ? (pTarget->IsPOW() != FALSE) : false;
			snap.fNeutral = (pTarget->aiData.bNeutral != FALSE);

			if (!Core::MatchesSoldierFlags(snap, q.uiFlags, OKLIFE, ONGUARD))
			{
				return false;
			}
		}

		// Alert status checks
		if ((q.uiConstraints & (Core::CONSTR_ALERT_EXACT | Core::CONSTR_ALERT_MIN)) != 0)
		{
			if (!Core::MatchesAlert(pTarget->aiData.bAlertStatus, q.uiConstraints, q.bAlertThreshold))
			{
				return false;
			}
		}

		// Knowledge range & presence checks
		if ((q.uiConstraints & Core::CONSTR_PERSONAL_KNOW_RANGE) != 0)
		{
			if (q.pViewer == nullptr)
			{
				return false;
			}
			const INT8 bKnow = PersonalKnowledge(q.pViewer, pTarget->ubID);
			if (!Core::MatchesKnowledgeRange(bKnow, q.bPersonalMin, q.bPersonalMax))
			{
				return false;
			}
		}

		if ((q.uiConstraints & Core::CONSTR_PUBLIC_KNOW_RANGE) != 0)
		{
			if (!Core::TeamIndexValid(q.bTeam, MAXTEAMS))
			{
				return false;
			}
			const INT8 bKnow = PublicKnowledge(static_cast<UINT8>(q.bTeam), pTarget->ubID);
			if (!Core::MatchesKnowledgeRange(bKnow, q.bPublicMin, q.bPublicMax))
			{
				return false;
			}
		}

		if ((q.uiConstraints & Core::CONSTR_KNOWN) != 0)
		{
			if (q.pViewer == nullptr || Knowledge(q.pViewer, pTarget->ubID) == NOT_HEARD_OR_SEEN)
			{
				return false;
			}
		}

		if ((q.uiConstraints & Core::CONSTR_PUBLIC_KNOWN) != 0)
		{
			if (!Core::TeamIndexValid(q.bTeam, MAXTEAMS) ||
				PublicKnowledge(static_cast<UINT8>(q.bTeam), pTarget->ubID) == NOT_HEARD_OR_SEEN)
			{
				return false;
			}
		}

		// Location resolution (required when using known/public-known location or any spatial constraint)
		const bool fNeedLocation =
			(q.eLocSource != Core::LOC_ACTUAL) ||
			((q.uiConstraints & kSpatialConstraintMask) != 0);

		if (fNeedLocation)
		{
			INT32 sTargetSpot = NOWHERE;
			INT8 bTargetLevel = 0;
			if (!ResolveTargetLocation(pTarget, q, sTargetSpot, bTargetLevel))
			{
				return false;
			}

			if ((q.uiConstraints & Core::CONSTR_AT_SPOT) != 0)
			{
				if (sTargetSpot != q.sMatchSpot || bTargetLevel != q.bMatchLevel)
				{
					return false;
				}
			}

			if ((q.uiConstraints & Core::CONSTR_LEVEL) != 0)
			{
				if (bTargetLevel != q.bRequiredLevel)
				{
					return false;
				}
			}

			if ((q.uiConstraints & (Core::CONSTR_NEAR | Core::CONSTR_NEAR_STRICT)) != 0)
			{
				const INT32 iDist = PythSpacesAway(q.sNearSpot, sTargetSpot);
				if (!Core::MatchesDistance(iDist, q.uiConstraints, q.sMaxDistance))
				{
					return false;
				}
			}

			if ((q.uiConstraints & Core::CONSTR_ROOM) != 0)
			{
				UINT16 usRoomNo = 0;
				if (!InARoom(sTargetSpot, &usRoomNo) || usRoomNo != q.usRequiredRoom)
				{
					return false;
				}
			}

			if ((q.uiConstraints & Core::CONSTR_DIRECTION) != 0)
			{
				const UINT8 ubActualDir = AIDirection(q.sDirOrigin, sTargetSpot);
				if (!Core::MatchesDirection(ubActualDir, q.ubRequiredDir, q.fAllowAdjacentDirs != FALSE))
				{
					return false;
				}
			}
		}

		// Custom predicate (evaluated last after cheap built-in filters)
		if (q.pPredicate != nullptr && !q.pPredicate(pTarget, &q))
		{
			return false;
		}

		return true;
	}

	bool ValidateQueryPreconditions(const Query &q)
	{
		if (q.eScope == Core::SCOPE_NONE)
		{
			return false;
		}

		switch (q.eScope)
		{
		case Core::SCOPE_FRIENDS:
		case Core::SCOPE_ALLIES:
		case Core::SCOPE_OPPONENTS:
		case Core::SCOPE_OTHER_SIDES:
		case Core::SCOPE_NEUTRALS:
			if (q.pViewer == nullptr)
			{
				return false;
			}
			break;

		case Core::SCOPE_TEAM:
		case Core::SCOPE_ALLIED_TEAMS:
		case Core::SCOPE_TEAM_OPPONENTS:
			if (!Core::TeamIndexValid(q.bTeam, MAXTEAMS))
			{
				return false;
			}
			break;

		case Core::SCOPE_ALL_SOLDIERS:
			break;

		case Core::SCOPE_NONE:
		default:
			return false;
		}

		if (q.eScope == Core::SCOPE_FRIENDS && !Core::TeamIndexValid(q.bTeam, MAXTEAMS))
		{
			return false;
		}

		if ((q.uiConstraints & (Core::CONSTR_NEAR | Core::CONSTR_NEAR_STRICT)) != 0)
		{
			if (TileIsOutOfBounds(q.sNearSpot))
			{
				return false;
			}
		}

		if ((q.uiConstraints & Core::CONSTR_AT_SPOT) != 0)
		{
			if (TileIsOutOfBounds(q.sMatchSpot))
			{
				return false;
			}
		}

		if ((q.uiConstraints & Core::CONSTR_DIRECTION) != 0)
		{
			if (TileIsOutOfBounds(q.sDirOrigin) || q.ubRequiredDir >= NUM_WORLD_DIRECTIONS)
			{
				return false;
			}
		}

		return true;
	}

	void AccumulateTeam(INT8 bTeam, const Query &q, UINT8 ubLimit, UINT8 &ubCount)
	{
		if (!Core::TeamIndexValid(bTeam, MAXTEAMS) || ubCount >= ubLimit)
		{
			return;
		}

		const INT32 iFirst = gTacticalStatus.Team[bTeam].bFirstID;
		const INT32 iLast = gTacticalStatus.Team[bTeam].bLastID;
		if (iFirst < 0 || iLast < iFirst)
		{
			return;
		}

		const INT32 iClampedLast = (iLast < TOTAL_SOLDIERS) ? iLast : (TOTAL_SOLDIERS - 1);
		for (INT32 iID = iFirst; iID <= iClampedLast; ++iID)
		{
			SOLDIERTYPE *pCandidate = MercPtrs[iID];
			if (EvaluateCandidate(pCandidate, q))
			{
				if (ubCount < 255)
				{
					++ubCount;
				}
				if (ubCount >= ubLimit)
				{
					return;
				}
			}
		}
	}
} // anonymous namespace

	UINT8 Query::Count(UINT8 ubLimit) const
	{
		if (ubLimit == 0 || !ValidateQueryPreconditions(*this))
		{
			return 0;
		}

		UINT8 ubCount = 0;

		switch (eScope)
		{
		case Core::SCOPE_FRIENDS:
		case Core::SCOPE_TEAM:
			AccumulateTeam(bTeam, *this, ubLimit, ubCount);
			break;

		case Core::SCOPE_ALLIES:
		case Core::SCOPE_ALLIED_TEAMS:
		{
			const INT32 iTargetSide = (eScope == Core::SCOPE_ALLIES)
				? static_cast<INT32>(pViewer->bSide)
				: static_cast<INT32>(gTacticalStatus.Team[bTeam].bSide);
			for (INT32 iTeam = 0; iTeam < MAXTEAMS; ++iTeam)
			{
				if (!gTacticalStatus.Team[iTeam].bTeamActive)
				{
					continue;
				}
				if (static_cast<INT32>(gTacticalStatus.Team[iTeam].bSide) == iTargetSide)
				{
					AccumulateTeam(static_cast<INT8>(iTeam), *this, ubLimit, ubCount);
					if (ubCount >= ubLimit)
					{
						break;
					}
				}
			}
			break;
		}

		case Core::SCOPE_OTHER_SIDES:
		{
			const INT32 iMySide = static_cast<INT32>(pViewer->bSide);
			for (INT32 iTeam = 0; iTeam < MAXTEAMS; ++iTeam)
			{
				if (!gTacticalStatus.Team[iTeam].bTeamActive)
				{
					continue;
				}
				if (static_cast<INT32>(gTacticalStatus.Team[iTeam].bSide) != iMySide)
				{
					AccumulateTeam(static_cast<INT8>(iTeam), *this, ubLimit, ubCount);
					if (ubCount >= ubLimit)
					{
						break;
					}
				}
			}
			break;
		}

		case Core::SCOPE_OPPONENTS:
		case Core::SCOPE_TEAM_OPPONENTS:
		case Core::SCOPE_NEUTRALS:
		case Core::SCOPE_ALL_SOLDIERS:
			for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
			{
				SOLDIERTYPE *pCandidate = MercSlots[uiLoop];
				if (EvaluateCandidate(pCandidate, *this))
				{
					if (ubCount < 255)
					{
						++ubCount;
					}
					if (ubCount >= ubLimit)
					{
						break;
					}
				}
			}
			break;

		case Core::SCOPE_NONE:
		default:
			break;
		}

		return ubCount;
	}

	BOOLEAN Query::Any() const
	{
		return Count(1) > 0 ? TRUE : FALSE;
	}

	Query Friends(SOLDIERTYPE *pSoldier)
	{
		Query q;
		q.eScope = Core::SCOPE_FRIENDS;
		q.pViewer = pSoldier;
		if (pSoldier != nullptr)
		{
			q.bTeam = pSoldier->bTeam;
		}
		return q;
	}

	Query Team(INT8 bTeam)
	{
		Query q;
		q.eScope = Core::SCOPE_TEAM;
		q.bTeam = bTeam;
		return q;
	}

	Query Allies(SOLDIERTYPE *pSoldier)
	{
		Query q;
		q.eScope = Core::SCOPE_ALLIES;
		q.pViewer = pSoldier;
		if (pSoldier != nullptr)
		{
			q.bTeam = pSoldier->bTeam;
		}
		return q;
	}

	Query AlliedTeams(INT8 bTeam)
	{
		Query q;
		q.eScope = Core::SCOPE_ALLIED_TEAMS;
		q.bTeam = bTeam;
		return q;
	}

	Query Opponents(SOLDIERTYPE *pSoldier)
	{
		Query q;
		q.eScope = Core::SCOPE_OPPONENTS;
		q.pViewer = pSoldier;
		if (pSoldier != nullptr)
		{
			q.bTeam = pSoldier->bTeam;
		}
		return q;
	}

	Query TeamOpponents(INT8 bTeam)
	{
		Query q;
		q.eScope = Core::SCOPE_TEAM_OPPONENTS;
		q.bTeam = bTeam;
		return q;
	}

	Query OtherSides(SOLDIERTYPE *pSoldier)
	{
		Query q;
		q.eScope = Core::SCOPE_OTHER_SIDES;
		q.pViewer = pSoldier;
		if (pSoldier != nullptr)
		{
			q.bTeam = pSoldier->bTeam;
		}
		return q;
	}

	Query Neutrals(SOLDIERTYPE *pSoldier)
	{
		Query q;
		q.eScope = Core::SCOPE_NEUTRALS;
		q.pViewer = pSoldier;
		if (pSoldier != nullptr)
		{
			q.bTeam = pSoldier->bTeam;
		}
		return q;
	}

	Query AllSoldiers()
	{
		Query q;
		q.eScope = Core::SCOPE_ALL_SOLDIERS;
		return q;
	}
}
