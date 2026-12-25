#ifndef AI_SOLDIER_QUERY_H
#define AI_SOLDIER_QUERY_H

#include "Types.h"
#include "AISoldierQueryCore.h"

class SOLDIERTYPE;

namespace AIQuery
{
	struct Query;

	typedef BOOLEAN (*PredicateFn)(SOLDIERTYPE *pTarget, const Query *pQuery);

	// Immutable, stack-allocated fluent query builder (C++03-compatible at call sites).
	// Each modifier returns a modified copy by value so base queries can be safely reused
	// and chained inline inside short-circuiting if-statements.
	struct Query
	{
		Core::Scope          eScope;
		Core::LocationSource eLocSource;
		SOLDIERTYPE         *pViewer;
		INT8                 bTeam;
		UINT32               uiFlags;
		UINT32               uiConstraints;

		INT32                sNearSpot;
		INT16                sMaxDistance;

		INT32                sMatchSpot;
		INT8                 bMatchLevel;

		INT8                 bRequiredLevel;
		UINT16               usRequiredRoom;

		INT32                sDirOrigin;
		UINT8                ubRequiredDir;
		BOOLEAN              fAllowAdjacentDirs;

		INT8                 bAlertThreshold;

		INT8                 bPersonalMin;
		INT8                 bPersonalMax;
		INT8                 bPublicMin;
		INT8                 bPublicMax;

		PredicateFn          pPredicate;
		const void          *pContext;

		Query()
			: eScope(Core::SCOPE_NONE)
			, eLocSource(Core::LOC_ACTUAL)
			, pViewer(NULL)
			, bTeam(-1)
			, uiFlags(Core::FLAG_NONE)
			, uiConstraints(Core::CONSTR_NONE)
			, sNearSpot(-1)
			, sMaxDistance(0)
			, sMatchSpot(-1)
			, bMatchLevel(0)
			, bRequiredLevel(0)
			, usRequiredRoom(0)
			, sDirOrigin(-1)
			, ubRequiredDir(255)
			, fAllowAdjacentDirs(FALSE)
			, bAlertThreshold(0)
			, bPersonalMin(0)
			, bPersonalMax(0)
			, bPublicMin(0)
			, bPublicMax(0)
			, pPredicate(NULL)
			, pContext(NULL)
		{
		}

		// --- Soldier baseline flags ---
		Query OkLife() const         { Query q = *this; q.uiFlags |= Core::FLAG_OK_LIFE; return q; }
		Query Conscious() const      { Query q = *this; q.uiFlags |= Core::FLAG_CONSCIOUS; return q; }
		Query Collapsed() const      { Query q = *this; q.uiFlags |= Core::FLAG_COLLAPSED; return q; }
		Query NotUnconscious() const { Query q = *this; q.uiFlags |= Core::FLAG_NOT_UNCONSCIOUS; return q; }
		Query NotCowering() const    { Query q = *this; q.uiFlags |= Core::FLAG_NOT_COWERING; return q; }
		Query NotPOW() const         { Query q = *this; q.uiFlags |= Core::FLAG_NOT_POW; return q; }
		Query MobileOrders() const   { Query q = *this; q.uiFlags |= Core::FLAG_MOBILE_ORDERS; return q; }
		Query MinHalfLife() const    { Query q = *this; q.uiFlags |= Core::FLAG_MIN_HALF_LIFE; return q; }
		Query OverHalfLife() const   { Query q = *this; q.uiFlags |= Core::FLAG_OVER_HALF_LIFE; return q; }
		Query NotNeutral() const     { Query q = *this; q.uiFlags |= Core::FLAG_NOT_NEUTRAL; return q; }
		Query OnRoof() const         { Query q = *this; q.uiFlags |= Core::FLAG_ON_ROOF; return q; }

		// --- Location source (anti-cheat boundary for opponent queries) ---
		Query UseKnownLocation() const
		{
			Query q = *this;
			q.eLocSource = Core::LOC_KNOWN;
			return q;
		}

		Query UsePublicKnownLocation() const
		{
			Query q = *this;
			q.eLocSource = Core::LOC_PUBLIC_KNOWN;
			return q;
		}

		// --- Spatial filters ---
		Query Near(INT32 sSpot, INT16 sDistance) const
		{
			Query q = *this;
			q.uiConstraints = (q.uiConstraints & ~Core::CONSTR_NEAR_STRICT) | Core::CONSTR_NEAR;
			q.sNearSpot = sSpot;
			q.sMaxDistance = sDistance;
			return q;
		}

		Query NearStrict(INT32 sSpot, INT16 sDistance) const
		{
			Query q = *this;
			q.uiConstraints = (q.uiConstraints & ~Core::CONSTR_NEAR) | Core::CONSTR_NEAR_STRICT;
			q.sNearSpot = sSpot;
			q.sMaxDistance = sDistance;
			return q;
		}

		Query AtSpot(INT32 sSpot, INT8 bLevel) const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_AT_SPOT;
			q.sMatchSpot = sSpot;
			q.bMatchLevel = bLevel;
			return q;
		}

		Query OnLevel(INT8 bLevel) const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_LEVEL;
			q.bRequiredLevel = bLevel;
			return q;
		}

		Query InRoom(UINT16 usRoom) const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_ROOM;
			q.usRequiredRoom = usRoom;
			return q;
		}

		Query InDirection(INT32 sOriginSpot, UINT8 ubDir, BOOLEAN fAdjacent = FALSE) const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_DIRECTION;
			q.sDirOrigin = sOriginSpot;
			q.ubRequiredDir = ubDir;
			q.fAllowAdjacentDirs = fAdjacent;
			return q;
		}

		// --- Alert & knowledge filters ---
		Query AlertStatus(INT8 bAlert) const
		{
			Query q = *this;
			q.uiConstraints = (q.uiConstraints & ~Core::CONSTR_ALERT_MIN) | Core::CONSTR_ALERT_EXACT;
			q.bAlertThreshold = bAlert;
			return q;
		}

		Query MinAlertStatus(INT8 bMinAlert) const
		{
			Query q = *this;
			q.uiConstraints = (q.uiConstraints & ~Core::CONSTR_ALERT_EXACT) | Core::CONSTR_ALERT_MIN;
			q.bAlertThreshold = bMinAlert;
			return q;
		}

		Query PersonalKnowledgeRange(INT8 bMin, INT8 bMax) const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_PERSONAL_KNOW_RANGE;
			q.bPersonalMin = bMin;
			q.bPersonalMax = bMax;
			return q;
		}

		Query PublicKnowledgeRange(INT8 bMin, INT8 bMax) const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_PUBLIC_KNOW_RANGE;
			q.bPublicMin = bMin;
			q.bPublicMax = bMax;
			return q;
		}

		Query Known() const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_KNOWN;
			return q;
		}

		Query PublicKnown() const
		{
			Query q = *this;
			q.uiConstraints |= Core::CONSTR_PUBLIC_KNOWN;
			return q;
		}

		// --- Custom predicate hook ---
		Query Filter(PredicateFn fn, const void *pCtx = NULL) const
		{
			Query q = *this;
			q.pPredicate = fn;
			q.pContext = pCtx;
			return q;
		}

		// --- Execution ---
		UINT8 Count(UINT8 ubLimit = 255) const;
		BOOLEAN Any() const;
	};

	// --- Scope factories ---
	Query Friends(SOLDIERTYPE *pSoldier);
	Query Team(INT8 bTeam);
	Query Allies(SOLDIERTYPE *pSoldier);
	Query AlliedTeams(INT8 bTeam);
	Query Opponents(SOLDIERTYPE *pSoldier);
	Query TeamOpponents(INT8 bTeam);
	Query OtherSides(SOLDIERTYPE *pSoldier);
	Query Neutrals(SOLDIERTYPE *pSoldier);
	Query AllSoldiers();
}

#endif // AI_SOLDIER_QUERY_H
