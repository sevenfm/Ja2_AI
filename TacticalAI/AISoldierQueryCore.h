#ifndef AI_SOLDIER_QUERY_CORE_H
#define AI_SOLDIER_QUERY_CORE_H

#include <stdint.h>

// Pure, header-only query enums and matching predicates for AISoldierQuery.
// Kept free of legacy JA2 engine headers so core logic can be verified directly
// by standalone doctest suites while remaining C++03-compatible for legacy callers.

namespace AIQuery
{
namespace Core
{
	enum Scope
	{
		SCOPE_NONE = 0,
		SCOPE_FRIENDS,          // viewer's bTeam, excluding viewer
		SCOPE_TEAM,             // explicit bTeam, including self
		SCOPE_ALLIES,           // all active teams on viewer's bSide, excluding viewer
		SCOPE_ALLIED_TEAMS,     // all active teams on bTeam's bSide, including self
		SCOPE_OPPONENTS,        // MercSlots passing ValidOpponent(viewer, target)
		SCOPE_TEAM_OPPONENTS,   // MercSlots passing ValidTeamOpponent(bTeam, target)
		SCOPE_OTHER_SIDES,      // active teams with bSide != viewer->bSide (includes covert units)
		SCOPE_NEUTRALS,         // MercSlots excluding viewer passing CONSIDERED_NEUTRAL
		SCOPE_ALL_SOLDIERS      // all active in-sector MercSlots
	};

	enum LocationSource
	{
		LOC_ACTUAL = 0,         // target->sGridNo / target->pathing.bLevel
		LOC_KNOWN,              // KnownLocation(viewer, target) / KnownLevel
		LOC_PUBLIC_KNOWN        // KnownPublicLocation(team, target) / KnownPublicLevel
	};

	enum SoldierFlag
	{
		FLAG_NONE            = 0,
		FLAG_OK_LIFE         = 1u << 0,  // bLife >= OKLIFE
		FLAG_CONSCIOUS       = 1u << 1,  // !bCollapsed && !bBreathCollapsed
		FLAG_COLLAPSED       = 1u << 2,  // bCollapsed || bBreathCollapsed
		FLAG_NOT_UNCONSCIOUS = 1u << 3,  // !IsUnconscious()
		FLAG_NOT_COWERING    = 1u << 4,  // !IsCowering()
		FLAG_NOT_POW         = 1u << 5,  // !IsPOW()
		FLAG_MOBILE_ORDERS   = 1u << 6,  // bOrders > ONGUARD
		FLAG_MIN_HALF_LIFE   = 1u << 7,  // bLife >= bLifeMax / 2
		FLAG_OVER_HALF_LIFE  = 1u << 8,  // bLife > bLifeMax / 2
		FLAG_NOT_NEUTRAL     = 1u << 9,  // !bNeutral
		FLAG_ON_ROOF         = 1u << 10  // bLevel > 0
	};

	enum QueryConstraint
	{
		CONSTR_NONE                = 0,
		CONSTR_NEAR                = 1u << 0,  // distance <= sMaxDistance
		CONSTR_NEAR_STRICT         = 1u << 1,  // distance <  sMaxDistance
		CONSTR_AT_SPOT             = 1u << 2,  // targetSpot == sMatchSpot && targetLevel == bMatchLevel
		CONSTR_LEVEL               = 1u << 3,  // targetLevel == bRequiredLevel
		CONSTR_ROOM                = 1u << 4,  // InARoom(targetSpot, &r) && r == usRequiredRoom
		CONSTR_DIRECTION           = 1u << 5,  // direction from sDirOrigin matches ubRequiredDir
		CONSTR_ALERT_EXACT         = 1u << 6,  // bAlertStatus == bAlertThreshold
		CONSTR_ALERT_MIN           = 1u << 7,  // bAlertStatus >= bAlertThreshold
		CONSTR_PERSONAL_KNOW_RANGE = 1u << 8,  // PersonalKnowledge in [bPersonalMin..bPersonalMax]
		CONSTR_PUBLIC_KNOW_RANGE   = 1u << 9,  // PublicKnowledge in [bPublicMin..bPublicMax]
		CONSTR_KNOWN               = 1u << 10, // Knowledge != 0
		CONSTR_PUBLIC_KNOWN        = 1u << 11  // PublicKnowledge != 0
	};

	struct SoldierSnapshot
	{
		int8_t  bLife;
		int8_t  bLifeMax;
		int8_t  bLevel;
		int8_t  bOrders;
		bool    fCollapsed;
		bool    fBreathCollapsed;
		bool    fUnconscious;
		bool    fCowering;
		bool    fPOW;
		bool    fNeutral;
	};

	inline bool TeamIndexValid(int32_t iTeam, int32_t iMaxTeams)
	{
		return iTeam >= 0 && iTeam < iMaxTeams;
	}

	inline bool MatchesKnowledgeRange(int8_t bValue, int8_t bMin, int8_t bMax)
	{
		if (bValue == 0)
		{
			return false;
		}
		return bValue >= bMin && bValue <= bMax;
	}

	inline bool MatchesAlert(int8_t bActualAlert, uint32_t uiConstraints, int8_t bThreshold)
	{
		if ((uiConstraints & CONSTR_ALERT_EXACT) != 0 && bActualAlert != bThreshold)
		{
			return false;
		}
		if ((uiConstraints & CONSTR_ALERT_MIN) != 0 && bActualAlert < bThreshold)
		{
			return false;
		}
		return true;
	}

	inline bool MatchesDistance(int32_t iDistance, uint32_t uiConstraints, int32_t iMaxDistance)
	{
		if ((uiConstraints & CONSTR_NEAR) != 0 && iDistance > iMaxDistance)
		{
			return false;
		}
		if ((uiConstraints & CONSTR_NEAR_STRICT) != 0 && iDistance >= iMaxDistance)
		{
			return false;
		}
		return true;
	}

	inline bool MatchesDirection(uint8_t ubActualDir, uint8_t ubRequiredDir, bool fAllowAdjacent)
	{
		if (ubRequiredDir >= 8u || ubActualDir >= 8u)
		{
			return false;
		}
		if (ubActualDir == ubRequiredDir)
		{
			return true;
		}
		if (!fAllowAdjacent)
		{
			return false;
		}
		const uint8_t ubCW  = static_cast<uint8_t>((ubRequiredDir + 1u) & 7u);
		const uint8_t ubCCW = static_cast<uint8_t>((ubRequiredDir + 7u) & 7u);
		return ubActualDir == ubCW || ubActualDir == ubCCW;
	}

	inline bool MatchesSoldierFlags(const SoldierSnapshot &s, uint32_t uiFlags, int8_t bOkLife, int8_t bOnGuardOrder)
	{
		if ((uiFlags & FLAG_OK_LIFE) != 0 && s.bLife < bOkLife)
		{
			return false;
		}
		if ((uiFlags & FLAG_CONSCIOUS) != 0 && (s.fCollapsed || s.fBreathCollapsed))
		{
			return false;
		}
		if ((uiFlags & FLAG_COLLAPSED) != 0 && !(s.fCollapsed || s.fBreathCollapsed))
		{
			return false;
		}
		if ((uiFlags & FLAG_NOT_UNCONSCIOUS) != 0 && s.fUnconscious)
		{
			return false;
		}
		if ((uiFlags & FLAG_NOT_COWERING) != 0 && s.fCowering)
		{
			return false;
		}
		if ((uiFlags & FLAG_NOT_POW) != 0 && s.fPOW)
		{
			return false;
		}
		if ((uiFlags & FLAG_MOBILE_ORDERS) != 0 && s.bOrders <= bOnGuardOrder)
		{
			return false;
		}
		if ((uiFlags & FLAG_MIN_HALF_LIFE) != 0 && s.bLife < (s.bLifeMax / 2))
		{
			return false;
		}
		if ((uiFlags & FLAG_OVER_HALF_LIFE) != 0 && s.bLife <= (s.bLifeMax / 2))
		{
			return false;
		}
		if ((uiFlags & FLAG_NOT_NEUTRAL) != 0 && s.fNeutral)
		{
			return false;
		}
		if ((uiFlags & FLAG_ON_ROOF) != 0 && s.bLevel <= 0)
		{
			return false;
		}
		return true;
	}

	template <typename TPtrIter, typename TPred>
	inline uint8_t CountMatching(TPtrIter first, TPtrIter last, uint8_t ubLimit, TPred pred)
	{
		if (ubLimit == 0u)
		{
			return 0u;
		}

		uint8_t ubCount = 0u;
		for (; first != last; ++first)
		{
			if (*first != 0 && pred(*first))
			{
				if (ubCount < 255u)
				{
					++ubCount;
				}
				if (ubCount >= ubLimit)
				{
					break;
				}
			}
		}
		return ubCount;
	}
}
}

#endif // AI_SOLDIER_QUERY_CORE_H
