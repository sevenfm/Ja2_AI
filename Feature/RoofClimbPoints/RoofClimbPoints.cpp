#include "Feature/RoofClimbPoints/RoofClimbPoints.h"
#include "Feature/RoofClimbPoints/RoofClimbPointsCore.h"

#include "Types.h"
#include "Animation Control.h"
#include "GameSettings.h"
#include "Isometric Utils.h"
#include "Overhead.h"
#include "PathAI.h"
#include "Points.h"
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
	const int kMaxRoofBBridgeProbes = 3;
	const int kMaxRoofBottleneckRetries = 3;
	const int kMinFallbackSeparationTiles = 4;
	const int kMaxNearbyClimbUpProbes = 12;

	UINT32 guiCachedMoveGen = 0;
	INT16 gsCachedSectorX = -1;
	INT16 gsCachedSectorY = -1;
	INT8 gbCachedSectorZ = -1;
	INT32 giCachedWorldMax = 0;

	std::vector<UINT16> gvTileComponent;
	std::vector<RoofClimbPointsCore::RoofComponentData> gvComponents;

	std::vector<UINT8> gvGoalStamp;
	std::vector<INT32> gvGoalPartnerRoof;
	UINT8 gubGoalStampCounter = 0;
	INT32 giGoalMaskWorldMax = 0;

	class ScopedSoldierOriginGuard
	{
	public:
		ScopedSoldierOriginGuard(SOLDIERTYPE* pSoldier, INT32 sNewGridNo, INT8 bNewLevel, UINT16 usNewAnimState)
			: m_pSoldier(pSoldier)
			, m_sOrigGridNo(pSoldier->sGridNo)
			, m_bOrigLevel(pSoldier->pathing.bLevel)
			, m_sOrigPlotSrcGrid(pSoldier->sPlotSrcGrid)
			, m_usOrigAnimState(pSoldier->usAnimState)
		{
			m_pSoldier->sGridNo = sNewGridNo;
			m_pSoldier->pathing.bLevel = bNewLevel;
			m_pSoldier->usAnimState = usNewAnimState;
		}

		~ScopedSoldierOriginGuard()
		{
			m_pSoldier->sGridNo = m_sOrigGridNo;
			m_pSoldier->pathing.bLevel = m_bOrigLevel;
			m_pSoldier->sPlotSrcGrid = m_sOrigPlotSrcGrid;
			m_pSoldier->usAnimState = m_usOrigAnimState;
		}

	private:
		ScopedSoldierOriginGuard(const ScopedSoldierOriginGuard&);
		ScopedSoldierOriginGuard& operator=(const ScopedSoldierOriginGuard&);

		SOLDIERTYPE* m_pSoldier;
		INT32 m_sOrigGridNo;
		INT8 m_bOrigLevel;
		INT32 m_sOrigPlotSrcGrid;
		UINT16 m_usOrigAnimState;
	};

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

	UINT8 AllocateGoalStamp()
	{
		if (giGoalMaskWorldMax != WORLD_MAX ||
			static_cast<INT32>(gvGoalStamp.size()) != WORLD_MAX ||
			static_cast<INT32>(gvGoalPartnerRoof.size()) != WORLD_MAX)
		{
			giGoalMaskWorldMax = WORLD_MAX;
			gvGoalStamp.assign(static_cast<size_t>(WORLD_MAX), 0);
			gvGoalPartnerRoof.assign(static_cast<size_t>(WORLD_MAX), NOWHERE);
			gubGoalStampCounter = 1;
			return gubGoalStampCounter;
		}

		if (gubGoalStampCounter == 255)
		{
			std::fill(gvGoalStamp.begin(), gvGoalStamp.end(), static_cast<UINT8>(0));
			gubGoalStampCounter = 1;
		}
		else
		{
			gubGoalStampCounter++;
		}
		return gubGoalStampCounter;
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

	bool PopulateGroundGoalMask(
		SOLDIERTYPE* pSoldier,
		const RoofClimbPointsCore::RoofComponentData& comp,
		BOOLEAN fClimbUp,
		INT32 sRoofRefGridNo,
		BOOLEAN fOverrideOriginHazards,
		BOOLEAN fAvoidDeepWater,
		BOOLEAN fAvoidGas,
		PathMultiGoal& outGoal)
	{
		std::vector<RoofClimbPointsCore::ClimbCandidate> groundCands;
		groundCands.reserve(comp.climbPairs.size());

		const UINT8 ubStamp = AllocateGoalStamp();
		const int refX = sRoofRefGridNo % WORLD_COLS;
		const int refY = sRoofRefGridNo / WORLD_COLS;

		for (size_t i = 0; i < comp.climbPairs.size(); ++i)
		{
			const RoofClimbPointsCore::ClimbPair& pair = comp.climbPairs[i];
			if (!IsClimbPairUsableBySoldier(pSoldier, pair, fClimbUp))
			{
				continue;
			}

			const INT32 sGround = pair.groundGridNo;
			const INT32 sRoof = pair.roofGridNo;
			const size_t uGround = static_cast<size_t>(sGround);

			if (gvGoalStamp[uGround] != ubStamp)
			{
				gvGoalStamp[uGround] = ubStamp;
				gvGoalPartnerRoof[uGround] = sRoof;

				RoofClimbPointsCore::ClimbCandidate cand;
				cand.spotGridNo = sGround;
				cand.partnerGridNo = sRoof;
				cand.distSq = 0;
				cand.spotX = sGround % WORLD_COLS;
				cand.spotY = sGround / WORLD_COLS;
				groundCands.push_back(cand);
			}
			else
			{
				// Inner-corner ground tile adjacent to two roof tiles: keep the roof tile closer to sRoofRefGridNo.
				const INT32 sPrevRoof = gvGoalPartnerRoof[uGround];
				const int dxPrev = (sPrevRoof % WORLD_COLS) - refX;
				const int dyPrev = (sPrevRoof / WORLD_COLS) - refY;
				const int dxNew = (sRoof % WORLD_COLS) - refX;
				const int dyNew = (sRoof / WORLD_COLS) - refY;
				if ((dxNew * dxNew + dyNew * dyNew) < (dxPrev * dxPrev + dyPrev * dyPrev))
				{
					gvGoalPartnerRoof[uGround] = sRoof;
				}
			}
		}

		const RoofClimbPointsCore::GroundGoalBox box = RoofClimbPointsCore::ComputeCandidateBoundingBox(groundCands);
		if (!box.valid)
		{
			return false;
		}

		outGoal.pGoalMask = gvGoalStamp.data();
		outGoal.ubGoalStamp = ubStamp;
		outGoal.iMinX = box.minX;
		outGoal.iMaxX = box.maxX;
		outGoal.iMinY = box.minY;
		outGoal.iMaxY = box.maxY;
		outGoal.sMatchedGoalGridNo = NOWHERE;
		outGoal.fOverrideOriginHazards = fOverrideOriginHazards;
		outGoal.fAvoidDeepWater = fAvoidDeepWater;
		outGoal.fAvoidGas = fAvoidGas;
		return true;
	}

	INT16 ClampAPToInt16(INT32 iTotalAP)
	{
		if (iTotalAP <= 0)
		{
			return 0;
		}
		if (iTotalAP > 32767)
		{
			return 32767;
		}
		return static_cast<INT16>(iTotalAP);
	}

	bool ComputeRoofLegCost(SOLDIERTYPE* pSoldier, INT32 sRoofSpot, INT16 sSavedAPBudget, UINT8 ubSavedDistLimit, INT32& outRoofAP)
	{
		if (pSoldier->sGridNo == sRoofSpot)
		{
			outRoofAP = 0;
			return true;
		}

		gubNPCAPBudget = sSavedAPBudget;
		gubNPCDistLimit = ubSavedDistLimit;
		const INT32 iCost = EstimatePlotPath(pSoldier, sRoofSpot, FALSE, FALSE, FALSE, WALKING, FALSE, FALSE, 0);
		if (iCost > 0)
		{
			outRoofAP = iCost;
			return true;
		}
		return false;
	}

	bool RunReverseGroundToCurrentRoof(
		SOLDIERTYPE* pSoldier,
		INT32 sGroundStartGridNo,
		PathMultiGoal& roofAMask,
		INT16 sSavedAPBudget,
		UINT8 ubSavedDistLimit,
		INT32& outRoofSpot,
		INT32& outRoofAP,
		INT32& outGroundAP)
	{
		for (int attempt = 0; attempt < kMaxRoofBottleneckRetries; ++attempt)
		{
			INT32 iGroundCost = 0;
			{
				ScopedSoldierOriginGuard originGuard(pSoldier, sGroundStartGridNo, 0, STANDING);
				gubNPCAPBudget = sSavedAPBudget;
				gubNPCDistLimit = ubSavedDistLimit;
				iGroundCost = EstimateMultiGoalPlotPath(pSoldier, &roofAMask, WALKING);
			}

			if (TileIsOutOfBounds(roofAMask.sMatchedGoalGridNo))
			{
				return false;
			}

			const INT32 sMatchedGround = roofAMask.sMatchedGoalGridNo;
			const INT32 sRoofSpot = gvGoalPartnerRoof[static_cast<size_t>(sMatchedGround)];
			if (TileIsOutOfBounds(sRoofSpot))
			{
				gvGoalStamp[static_cast<size_t>(sMatchedGround)] = 0;
				continue;
			}

			INT32 iRoofCost = 0;
			if (ComputeRoofLegCost(pSoldier, sRoofSpot, sSavedAPBudget, ubSavedDistLimit, iRoofCost))
			{
				outRoofSpot = sRoofSpot;
				outRoofAP = iRoofCost;
				outGroundAP = iGroundCost;
				return true;
			}

			// A teammate may be blocking a narrow rooftop bottleneck leading to sRoofSpot:
			// exclude this ground goal and try another side of the roof.
			gvGoalStamp[static_cast<size_t>(sMatchedGround)] = 0;
		}

		return false;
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

		giGoalMaskWorldMax = 0;
		gubGoalStampCounter = 0;
		gvGoalStamp.clear();
		gvGoalPartnerRoof.clear();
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

		const INT16 sSavedAPBudget = gubNPCAPBudget;
		const UINT8 ubSavedDistLimit = gubNPCDistLimit;

		INT32 sFoundSpot = NOWHERE;
		INT16 sFoundCost = 0;

		if (fClimbUp && pSoldier->pathing.bLevel == 0)
		{
			// Single forward multi-goal A* (gfEstimatePath = TRUE, respecting caller's dist/AP limits).
			PathMultiGoal goal;
			if (PopulateGroundGoalMask(pSoldier, *pComp, TRUE, sRoofGridNo, FALSE, FALSE, FALSE, goal))
			{
				gubNPCAPBudget = sSavedAPBudget;
				gubNPCDistLimit = ubSavedDistLimit;
				const INT32 iCost = EstimateMultiGoalPlotPath(pSoldier, &goal, WALKING);
				if (!TileIsOutOfBounds(goal.sMatchedGoalGridNo))
				{
					sFoundSpot = goal.sMatchedGoalGridNo;
					sFoundCost = ClampAPToInt16(iCost);
				}
			}
		}
		else
		{
			std::vector<RoofClimbPointsCore::ClimbCandidate> candidates;
			CollectLiveCandidates(pSoldier, sStartGridNo, *pComp, fClimbUp, candidates);
			if (!candidates.empty())
			{
				const std::vector<int> probes = RoofClimbPointsCore::SelectDiverseFallbackCandidates(
					candidates,
					pComp->centerX,
					pComp->centerY,
					kMaxReachabilityProbes,
					kMinFallbackSeparationTiles);

				for (size_t i = 0; i < probes.size(); ++i)
				{
					const INT32 sCand = probes[i];
					if (pSoldier->sGridNo == sCand)
					{
						sFoundSpot = sCand;
						sFoundCost = 0;
						break;
					}

					gubNPCAPBudget = sSavedAPBudget;
					gubNPCDistLimit = ubSavedDistLimit;
					const INT32 iCost = EstimatePlotPath(pSoldier, sCand, FALSE, FALSE, FALSE, WALKING, FALSE, FALSE, 0);
					if (iCost > 0)
					{
						sFoundSpot = sCand;
						sFoundCost = ClampAPToInt16(iCost);
						break;
					}
				}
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

	INT16 EstimateCrossLevelPath(
		SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDestLevel,
		BOOLEAN fAddCostAfterClimbingUp,
		INT32* psOutClimbGridNo)
	{
		if (psOutClimbGridNo != NULL)
		{
			*psOutClimbGridNo = NOWHERE;
		}

		if (pSoldier == NULL || TileIsOutOfBounds(pSoldier->sGridNo) || TileIsOutOfBounds(sDestGridNo))
		{
			return 0;
		}

		const INT16 sSavedAPBudget = gubNPCAPBudget;
		const UINT8 ubSavedDistLimit = gubNPCDistLimit;
		const INT32 iWalkTileAP = static_cast<INT32>(APBPConstants[AP_MOVEMENT_FLAT]) + static_cast<INT32>(APBPConstants[AP_MODIFIER_WALK]);

		// Soldier's real origin hazard flags (used to protect reverse level-0 searches from enemy standing in gas/water).
		const BOOLEAN fAvoidDeepWater = DeepWater(pSoldier->sGridNo, pSoldier->pathing.bLevel) ? FALSE : TRUE;
		const BOOLEAN fAvoidGas = InGasSpot(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) ? FALSE : TRUE;

		INT32 iTotalAP = 0;
		INT32 sChosenClimb = NOWHERE;

		if (pSoldier->pathing.bLevel == 0 && bDestLevel > 0)
		{
			// Case 1: Ground -> Roof (1 forward multi-goal A* from soldier to target roof's live ground climb mask).
			const RoofClimbPointsCore::RoofComponentData* pDestRoof = GetOrBuildRoofComponent(sDestGridNo);
			if (pDestRoof != NULL && !pDestRoof->climbPairs.empty())
			{
				PathMultiGoal goal;
				if (PopulateGroundGoalMask(pSoldier, *pDestRoof, TRUE, sDestGridNo, FALSE, FALSE, FALSE, goal))
				{
					gubNPCAPBudget = sSavedAPBudget;
					gubNPCDistLimit = ubSavedDistLimit;
					const INT32 iGroundAP = EstimateMultiGoalPlotPath(pSoldier, &goal, WALKING);
					if (!TileIsOutOfBounds(goal.sMatchedGoalGridNo))
					{
						sChosenClimb = goal.sMatchedGoalGridNo;
						const INT32 sPartnerRoof = gvGoalPartnerRoof[static_cast<size_t>(sChosenClimb)];
						const INT32 sRoofRef = !TileIsOutOfBounds(sPartnerRoof) ? sPartnerRoof : sChosenClimb;

						iTotalAP = iGroundAP + static_cast<INT32>(GetAPsToClimbRoof(pSoldier, FALSE));
						if (fAddCostAfterClimbingUp)
						{
							iTotalAP += iWalkTileAP * static_cast<INT32>(PythSpacesAway(sRoofRef, sDestGridNo));
						}
					}
				}
			}
		}
		else if (pSoldier->pathing.bLevel > 0 && bDestLevel == 0)
		{
			// Case 2: Roof -> Ground (1 reverse multi-goal A* from sDestGridNo to current roof's live ground mask + roof leg).
			const RoofClimbPointsCore::RoofComponentData* pCurRoof = GetOrBuildRoofComponent(pSoldier->sGridNo);
			if (pCurRoof != NULL && !pCurRoof->climbPairs.empty())
			{
				PathMultiGoal goal;
				if (PopulateGroundGoalMask(pSoldier, *pCurRoof, FALSE, pSoldier->sGridNo, TRUE, fAvoidDeepWater, fAvoidGas, goal))
				{
					INT32 sRoofSpot = NOWHERE;
					INT32 iRoofAP = 0;
					INT32 iGroundAP = 0;
					if (RunReverseGroundToCurrentRoof(pSoldier, sDestGridNo, goal, sSavedAPBudget, ubSavedDistLimit, sRoofSpot, iRoofAP, iGroundAP))
					{
						sChosenClimb = sRoofSpot;
						iTotalAP = iRoofAP + static_cast<INT32>(GetAPsToClimbRoof(pSoldier, TRUE)) + iGroundAP;
					}
				}
			}
		}
		else if (pSoldier->pathing.bLevel > 0 && bDestLevel > 0)
		{
			// Case 3: Roof A -> Roof B (disconnected roofs).
			const RoofClimbPointsCore::RoofComponentData* pRoofA = GetOrBuildRoofComponent(pSoldier->sGridNo);
			const RoofClimbPointsCore::RoofComponentData* pRoofB = GetOrBuildRoofComponent(sDestGridNo);

			if (pRoofA != NULL && !pRoofA->climbPairs.empty())
			{
				std::vector<RoofClimbPointsCore::ClimbCandidate> roofBCands;
				if (pRoofB != NULL && !pRoofB->climbPairs.empty())
				{
					const INT32 sRoofACenter = pRoofA->centerY * WORLD_COLS + pRoofA->centerX;
					CollectLiveCandidates(pSoldier, sRoofACenter, *pRoofB, TRUE, roofBCands);
				}

				if (pRoofB != NULL && !roofBCands.empty())
				{
					const std::vector<int> roofBProbes = RoofClimbPointsCore::SelectDiverseFallbackCandidates(
						roofBCands,
						pRoofB->centerX,
						pRoofB->centerY,
						kMaxRoofBBridgeProbes,
						kMinFallbackSeparationTiles);

					for (size_t i = 0; i < roofBProbes.size(); ++i)
					{
						const INT32 sRoofBGround = roofBProbes[i];
						INT32 sRoofBPartner = sRoofBGround;
						for (size_t c = 0; c < roofBCands.size(); ++c)
						{
							if (roofBCands[c].spotGridNo == sRoofBGround)
							{
								sRoofBPartner = roofBCands[c].partnerGridNo;
								break;
							}
						}

						PathMultiGoal roofAMask;
						if (!PopulateGroundGoalMask(pSoldier, *pRoofA, FALSE, pSoldier->sGridNo, TRUE, fAvoidDeepWater, fAvoidGas, roofAMask))
						{
							break;
						}

						INT32 sRoofASpot = NOWHERE;
						INT32 iRoofAAP = 0;
						INT32 iGroundBetweenAP = 0;
						if (RunReverseGroundToCurrentRoof(pSoldier, sRoofBGround, roofAMask, sSavedAPBudget, ubSavedDistLimit, sRoofASpot, iRoofAAP, iGroundBetweenAP))
						{
							sChosenClimb = sRoofASpot;
							if (fAddCostAfterClimbingUp)
							{
								iTotalAP = iRoofAAP +
									static_cast<INT32>(GetAPsToClimbRoof(pSoldier, TRUE)) +
									iGroundBetweenAP +
									static_cast<INT32>(GetAPsToClimbRoof(pSoldier, FALSE)) +
									iWalkTileAP * static_cast<INT32>(PythSpacesAway(sRoofBPartner, sDestGridNo));
							}
							else
							{
								iTotalAP = iRoofAAP +
									static_cast<INT32>(GetAPsToClimbRoof(pSoldier, TRUE)) +
									(iGroundBetweenAP / 2);
							}
							break;
						}
					}
				}
				else if (!fAddCostAfterClimbingUp)
				{
					// Roof B has no climb-up edges, but caller only wants to climb down off Roof A toward Roof B's vicinity.
					gubNPCAPBudget = sSavedAPBudget;
					gubNPCDistLimit = ubSavedDistLimit;
					INT16 sRoofAAP = 0;
					const INT32 sRoofASpot = FindReachableClimbSpot(pSoldier, sDestGridNo, pSoldier->sGridNo, FALSE, &sRoofAAP);
					if (!TileIsOutOfBounds(sRoofASpot))
					{
						sChosenClimb = sRoofASpot;
						iTotalAP = static_cast<INT32>(sRoofAAP) +
							static_cast<INT32>(GetAPsToClimbRoof(pSoldier, TRUE)) +
							(iWalkTileAP * static_cast<INT32>(PythSpacesAway(sRoofASpot, sDestGridNo)) / 2);
					}
				}
			}
		}

		gubNPCAPBudget = sSavedAPBudget;
		gubNPCDistLimit = ubSavedDistLimit;

		if (psOutClimbGridNo != NULL)
		{
			*psOutClimbGridNo = sChosenClimb;
		}
		return ClampAPToInt16(iTotalAP);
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
