#include "Feature/RoofClimbPoints/RoofClimbPoints.h"
#include "Feature/RoofClimbPoints/RoofClimbPointsCore.h"

#include "Types.h"
#include "GameSettings.h"
#include "Isometric Utils.h"
#include "Overhead.h"
#include "PathAI.h"
#include "Soldier Control.h"
#include "StrategicMap.h"
#include "Structure.h"
#include "WorldDef.h"
#include "WorldMan.h"
#include "AIInternals.h"
#include "ai.h"

#include <algorithm>
#include <vector>

namespace
{
	const int kMaxReachabilityProbes = 5;
	const int kMinFallbackSeparationTiles = 4;
	const int kMaxNearbyClimbUpProbes = 12;

	UINT32 guiCachedMoveGen = 0;
	INT16 gsCachedSectorX = -1;
	INT16 gsCachedSectorY = -1;
	INT8 gbCachedSectorZ = -1;
	INT32 giCachedWorldMax = 0;

	std::vector<UINT16> gvTileComponent;
	std::vector<RoofClimbPointsCore::RoofComponentData> gvComponents;

	void ResetCacheInternal()
	{
		giCachedWorldMax = WORLD_MAX;
		guiCachedMoveGen = GetWorldMovementCostGeneration();
		gsCachedSectorX = gWorldSectorX;
		gsCachedSectorY = gWorldSectorY;
		gbCachedSectorZ = gbWorldSectorZ;

		gvComponents.clear();
		if (giCachedWorldMax > 0)
		{
			gvTileComponent.assign(static_cast<size_t>(giCachedWorldMax), RoofClimbPointsCore::kUnvisitedComponent);
		}
		else
		{
			gvTileComponent.clear();
		}
	}

	void EnsureCacheFresh()
	{
		if (giCachedWorldMax != WORLD_MAX ||
			guiCachedMoveGen != GetWorldMovementCostGeneration() ||
			gsCachedSectorX != gWorldSectorX ||
			gsCachedSectorY != gWorldSectorY ||
			gbCachedSectorZ != gbWorldSectorZ ||
			static_cast<INT32>(gvTileComponent.size()) != WORLD_MAX)
		{
			ResetCacheInternal();
		}
	}

	bool IsWalkableFlatRoofTile(INT32 sGridNo)
	{
		if (TileIsOutOfBounds(sGridNo) || !GridNoOnVisibleWorldTile(sGridNo))
		{
			return false;
		}
		if (gubWorldMovementCosts[sGridNo][0][1] >= TRAVELCOST_BLOCKED)
		{
			return false;
		}
		return IsHeigherLevel(sGridNo) != FALSE;
	}

	bool IsGeometricallyClimbableGround(INT32 sGridNo)
	{
		if (TileIsOutOfBounds(sGridNo) || !GridNoOnVisibleWorldTile(sGridNo))
		{
			return false;
		}
		if (FindStructure(sGridNo, STRUCTURE_ROOF) != NULL)
		{
			return false;
		}
		return IsLocationSittableExcludingPeople(sGridNo, FALSE) != FALSE;
	}

	UINT16 GetOrBuildRoofComponentId(INT32 sRoofGridNo)
	{
		if (TileIsOutOfBounds(sRoofGridNo) || sRoofGridNo < 0 || sRoofGridNo >= WORLD_MAX)
		{
			return RoofClimbPointsCore::kNotRoofComponent;
		}

		EnsureCacheFresh();

		UINT16 usComp = gvTileComponent[static_cast<size_t>(sRoofGridNo)];
		if (usComp != RoofClimbPointsCore::kUnvisitedComponent)
		{
			return usComp;
		}

		if (!IsWalkableFlatRoofTile(sRoofGridNo))
		{
			gvTileComponent[static_cast<size_t>(sRoofGridNo)] = RoofClimbPointsCore::kNotRoofComponent;
			return RoofClimbPointsCore::kNotRoofComponent;
		}

		// Guard against UINT16 overflow (kNotRoofComponent == 0xFFFF).
		if (gvComponents.size() >= static_cast<size_t>(RoofClimbPointsCore::kNotRoofComponent - 1))
		{
			return RoofClimbPointsCore::kNotRoofComponent;
		}

		const UINT16 usNewId = static_cast<UINT16>(gvComponents.size() + 1);
		RoofClimbPointsCore::RoofComponentData compData = RoofClimbPointsCore::BuildRoofComponentBFS(
			sRoofGridNo,
			WORLD_COLS,
			WORLD_ROWS,
			usNewId,
			gvTileComponent,
			[](int tile) { return IsWalkableFlatRoofTile(tile); },
			[](int tile) { return IsGeometricallyClimbableGround(tile); });

		if (compData.roofTiles.empty())
		{
			gvTileComponent[static_cast<size_t>(sRoofGridNo)] = RoofClimbPointsCore::kNotRoofComponent;
			return RoofClimbPointsCore::kNotRoofComponent;
		}

		gvComponents.push_back(std::move(compData));
		return usNewId;
	}

	const RoofClimbPointsCore::RoofComponentData* GetOrBuildRoofComponent(INT32 sRoofGridNo)
	{
		const UINT16 usComp = GetOrBuildRoofComponentId(sRoofGridNo);
		if (usComp == RoofClimbPointsCore::kUnvisitedComponent || usComp == RoofClimbPointsCore::kNotRoofComponent)
		{
			return NULL;
		}
		return &gvComponents[static_cast<size_t>(usComp - 1)];
	}

	bool IsClimbPairUsableBySoldier(SOLDIERTYPE* pSoldier, const RoofClimbPointsCore::ClimbPair& pair, BOOLEAN fClimbUp)
	{
		const INT32 sGround = pair.groundGridNo;
		const INT32 sRoof = pair.roofGridNo;
		const INT32 sTargetSpot = fClimbUp ? sGround : sRoof;

		if (sTargetSpot == pSoldier->pathing.sBlackList)
		{
			return false;
		}

		const UINT8 ubGroundMerc = WhoIsThere2(sGround, 0);
		if (ubGroundMerc != NOBODY && ubGroundMerc != pSoldier->ubID)
		{
			return false;
		}

		const UINT8 ubRoofMerc = WhoIsThere2(sRoof, 1);
		if (ubRoofMerc != NOBODY && ubRoofMerc != pSoldier->ubID)
		{
			return false;
		}

		if (InGasSpot(pSoldier, sGround, 0) || InGasSpot(pSoldier, sRoof, 1))
		{
			return false;
		}

		if (Water(sGround, 0) || Water(sRoof, 1))
		{
			return false;
		}

		// Live check catches parked vehicles and soldier-specific destination rules.
		if (!NewOKDestination(pSoldier, sGround, FALSE, 0) || !NewOKDestination(pSoldier, sRoof, FALSE, 1))
		{
			return false;
		}

		return true;
	}

	void CollectLiveCandidates(
		SOLDIERTYPE* pSoldier,
		INT32 sStartGridNo,
		const RoofClimbPointsCore::RoofComponentData& comp,
		BOOLEAN fClimbUp,
		std::vector<RoofClimbPointsCore::ClimbCandidate>& outCandidates)
	{
		outCandidates.clear();
		outCandidates.reserve(comp.climbPairs.size());

		const int startX = sStartGridNo % WORLD_COLS;
		const int startY = sStartGridNo / WORLD_COLS;

		for (size_t i = 0; i < comp.climbPairs.size(); ++i)
		{
			const RoofClimbPointsCore::ClimbPair& pair = comp.climbPairs[i];
			if (!IsClimbPairUsableBySoldier(pSoldier, pair, fClimbUp))
			{
				continue;
			}

			const int spot = fClimbUp ? pair.groundGridNo : pair.roofGridNo;
			const int partner = fClimbUp ? pair.roofGridNo : pair.groundGridNo;
			const int spotX = spot % WORLD_COLS;
			const int spotY = spot / WORLD_COLS;
			const int dx = spotX - startX;
			const int dy = spotY - startY;

			RoofClimbPointsCore::ClimbCandidate cand;
			cand.spotGridNo = spot;
			cand.partnerGridNo = partner;
			cand.distSq = dx * dx + dy * dy;
			cand.spotX = spotX;
			cand.spotY = spotY;
			outCandidates.push_back(cand);
		}
	}
}

namespace RoofClimbPoints
{
	void ClearCache(void)
	{
		giCachedWorldMax = 0;
		guiCachedMoveGen = 0;
		gsCachedSectorX = -1;
		gsCachedSectorY = -1;
		gbCachedSectorZ = -1;
		gvComponents.clear();
		gvTileComponent.clear();
	}

	BOOLEAN AreOnSameConnectedRoof(INT32 sGridNo1, INT32 sGridNo2)
	{
		if (TileIsOutOfBounds(sGridNo1) || TileIsOutOfBounds(sGridNo2))
		{
			return FALSE;
		}
		if (sGridNo1 == sGridNo2)
		{
			return IsWalkableFlatRoofTile(sGridNo1) ? TRUE : FALSE;
		}

		const UINT16 usComp1 = GetOrBuildRoofComponentId(sGridNo1);
		if (usComp1 == RoofClimbPointsCore::kUnvisitedComponent || usComp1 == RoofClimbPointsCore::kNotRoofComponent)
		{
			return FALSE;
		}

		const UINT16 usComp2 = GetOrBuildRoofComponentId(sGridNo2);
		return (usComp1 == usComp2) ? TRUE : FALSE;
	}

	INT32 FindClosestClimbSpot(SOLDIERTYPE* pSoldier, INT32 sStartGridNo, INT32 sRoofGridNo, BOOLEAN fClimbUp)
	{
		if (pSoldier == NULL || TileIsOutOfBounds(sStartGridNo) || TileIsOutOfBounds(sRoofGridNo))
		{
			return NOWHERE;
		}

		const RoofClimbPointsCore::RoofComponentData* pComp = GetOrBuildRoofComponent(sRoofGridNo);
		if (pComp == NULL || pComp->climbPairs.empty())
		{
			return NOWHERE;
		}

		std::vector<RoofClimbPointsCore::ClimbCandidate> candidates;
		CollectLiveCandidates(pSoldier, sStartGridNo, *pComp, fClimbUp, candidates);

		const int bestSpot = RoofClimbPointsCore::SelectClosestSpot(candidates);
		return (bestSpot >= 0) ? bestSpot : NOWHERE;
	}

	INT32 FindReachableClimbSpot(SOLDIERTYPE* pSoldier, INT32 sStartGridNo, INT32 sRoofGridNo, BOOLEAN fClimbUp, INT16* psOutPathCost)
	{
		if (psOutPathCost != NULL)
		{
			*psOutPathCost = 0;
		}

		if (pSoldier == NULL || TileIsOutOfBounds(sStartGridNo) || TileIsOutOfBounds(sRoofGridNo))
		{
			return NOWHERE;
		}

		const RoofClimbPointsCore::RoofComponentData* pComp = GetOrBuildRoofComponent(sRoofGridNo);
		if (pComp == NULL || pComp->climbPairs.empty())
		{
			return NOWHERE;
		}

		std::vector<RoofClimbPointsCore::ClimbCandidate> candidates;
		CollectLiveCandidates(pSoldier, sStartGridNo, *pComp, fClimbUp, candidates);
		if (candidates.empty())
		{
			return NOWHERE;
		}

		const std::vector<int> probes = RoofClimbPointsCore::SelectDiverseFallbackCandidates(
			candidates,
			pComp->centerX,
			pComp->centerY,
			kMaxReachabilityProbes,
			kMinFallbackSeparationTiles);

		const INT16 sSavedAPBudget = gubNPCAPBudget;
		const UINT8 ubSavedDistLimit = gubNPCDistLimit;

		INT32 sFoundSpot = NOWHERE;
		INT16 sFoundCost = 0;

		for (size_t i = 0; i < probes.size(); ++i)
		{
			const INT32 sCand = probes[i];
			if (pSoldier->sGridNo == sCand)
			{
				sFoundSpot = sCand;
				sFoundCost = 0;
				break;
			}

			gubNPCAPBudget = 0;
			gubNPCDistLimit = 0;
			const INT32 iCost = PlotPath(pSoldier, sCand, FALSE, FALSE, FALSE, WALKING, FALSE, FALSE, 0);
			if (iCost > 0)
			{
				sFoundSpot = sCand;
				sFoundCost = static_cast<INT16>(iCost);
				break;
			}
		}

		gubNPCAPBudget = sSavedAPBudget;
		gubNPCDistLimit = ubSavedDistLimit;

		if (psOutPathCost != NULL)
		{
			*psOutPathCost = sFoundCost;
		}
		return sFoundSpot;
	}

	INT32 FindClosestNearbyClimbUpSpot(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == NULL || TileIsOutOfBounds(pSoldier->sGridNo))
		{
			return NOWHERE;
		}

		INT32 iSearchRange = TACTICAL_RANGE;
		if (!AllowComplexAI(pSoldier))
		{
			iSearchRange /= 2;
		}

		const INT32 sOriginX = pSoldier->sGridNo % WORLD_COLS;
		const INT32 sOriginY = pSoldier->sGridNo / WORLD_COLS;

		const INT32 sMinX = std::max<INT32>(0, sOriginX - iSearchRange);
		const INT32 sMaxX = std::min<INT32>(WORLD_COLS - 1, sOriginX + iSearchRange);
		const INT32 sMinY = std::max<INT32>(0, sOriginY - iSearchRange);
		const INT32 sMaxY = std::min<INT32>(WORLD_ROWS - 1, sOriginY + iSearchRange);

		std::vector<RoofClimbPointsCore::ClimbCandidate> candidates;
		candidates.reserve(64);

		for (INT32 y = sMinY; y <= sMaxY; ++y)
		{
			for (INT32 x = sMinX; x <= sMaxX; ++x)
			{
				const INT32 sGridNo = y * WORLD_COLS + x;
				if (sGridNo < 0 || sGridNo >= WORLD_MAX || sGridNo == pSoldier->pathing.sBlackList)
				{
					continue;
				}
				if (InGas(pSoldier, sGridNo) || Water(sGridNo, pSoldier->pathing.bLevel))
				{
					continue;
				}

				const UINT8 ubGroundMerc = WhoIsThere2(sGridNo, 0);
				if (ubGroundMerc != NOBODY && ubGroundMerc != pSoldier->ubID)
				{
					continue;
				}

				INT8 bClimbDir = 0;
				if (!FindHeigherLevel(pSoldier, sGridNo, static_cast<INT8>(pSoldier->ubDirection), &bClimbDir))
				{
					continue;
				}

				const INT32 sClimbSpot = NewGridNo(sGridNo, DirectionInc(static_cast<UINT8>(bClimbDir)));
				if (sClimbSpot == sGridNo ||
					WhoIsThere2(sClimbSpot, 1) != NOBODY ||
					Water(sClimbSpot, 1) ||
					InGasSpot(pSoldier, sClimbSpot, 1))
				{
					continue;
				}

				const int dx = static_cast<int>(x - sOriginX);
				const int dy = static_cast<int>(y - sOriginY);

				RoofClimbPointsCore::ClimbCandidate cand;
				cand.spotGridNo = sGridNo;
				cand.partnerGridNo = sClimbSpot;
				cand.distSq = dx * dx + dy * dy;
				cand.spotX = static_cast<int>(x);
				cand.spotY = static_cast<int>(y);
				candidates.push_back(cand);
			}
		}

		if (candidates.empty())
		{
			return NOWHERE;
		}

		std::sort(candidates.begin(), candidates.end(), [](const RoofClimbPointsCore::ClimbCandidate& a, const RoofClimbPointsCore::ClimbCandidate& b)
		{
			if (a.distSq != b.distSq)
			{
				return a.distSq < b.distSq;
			}
			return a.spotGridNo < b.spotGridNo;
		});

		// Probe closest candidates first, skipping tiles immediately adjacent to already-failed tiles
		// so blocked roof sides do not waste path checks while keeping exact nearest-first behavior.
		std::vector<RoofClimbPointsCore::ClimbCandidate> failedProbes;
		failedProbes.reserve(static_cast<size_t>(kMaxNearbyClimbUpProbes));
		int probesUsed = 0;

		for (size_t i = 0; i < candidates.size() && probesUsed < kMaxNearbyClimbUpProbes; ++i)
		{
			const RoofClimbPointsCore::ClimbCandidate& cand = candidates[i];

			bool nearFailed = false;
			for (size_t f = 0; f < failedProbes.size(); ++f)
			{
				const int dx = cand.spotX - failedProbes[f].spotX;
				const int dy = cand.spotY - failedProbes[f].spotY;
				if ((dx * dx + dy * dy) < (kMinFallbackSeparationTiles * kMinFallbackSeparationTiles))
				{
					nearFailed = true;
					break;
				}
			}
			if (nearFailed)
			{
				continue;
			}

			probesUsed++;
			if (LegalNPCDestination(pSoldier, cand.spotGridNo, pSoldier->pathing.bLevel, ENSURE_PATH, WATEROK, 0))
			{
				return cand.spotGridNo;
			}
			failedProbes.push_back(cand);
		}

		return NOWHERE;
	}

	BOOLEAN HasAutobandageClimbPoint(INT32 sRoofGridNo, AutoBandageOccupantAllowedFn fnOccupantAllowed)
	{
		if (TileIsOutOfBounds(sRoofGridNo))
		{
			return FALSE;
		}

		const RoofClimbPointsCore::RoofComponentData* pComp = GetOrBuildRoofComponent(sRoofGridNo);
		if (pComp == NULL || pComp->climbPairs.empty())
		{
			return FALSE;
		}

		for (size_t i = 0; i < pComp->climbPairs.size(); ++i)
		{
			const RoofClimbPointsCore::ClimbPair& pair = pComp->climbPairs[i];

			if (!IsLocationSittableExcludingPeople(pair.groundGridNo, FALSE) ||
				!IsWalkableFlatRoofTile(pair.roofGridNo))
			{
				continue;
			}

			const UINT8 ubGroundMerc = WhoIsThere2(pair.groundGridNo, 0);
			if (ubGroundMerc != NOBODY && (fnOccupantAllowed == NULL || !fnOccupantAllowed(MercPtrs[ubGroundMerc])))
			{
				continue;
			}

			const UINT8 ubRoofMerc = WhoIsThere2(pair.roofGridNo, 1);
			if (ubRoofMerc != NOBODY && (fnOccupantAllowed == NULL || !fnOccupantAllowed(MercPtrs[ubRoofMerc])))
			{
				continue;
			}

			return TRUE;
		}

		return FALSE;
	}
}
