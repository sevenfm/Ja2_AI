#include <algorithm>
#include <cstdint>
#include <vector>

#include "Feature/JumpOverPathing/JumpOverPathing.h"
#include "Feature/JumpOverPathing/JumpOverPathingCore.h"

#include "Animation Control.h"
#include "Exit Grids.h"
#include "GameSettings.h"
#include "Isometric Utils.h"
#include "Overhead.h"
#include "PATHAI.H"
#include "Soldier Control.h"
#include "structure.h"
#include "worlddef.h"
#include "worldman.h"

extern BOOLEAN gfPlotPathToExitGrid;

namespace
{
	std::vector<uint8_t> gJumpOverFlags;

	bool IsCombatHumanAI(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return false;
		}

		if (!pSoldier->IsMercBodyType() ||
			pSoldier->IsZombie() ||
			pSoldier->aiData.bNeutral ||
			pSoldier->IsBoxer() ||
			pSoldier->IsTank() ||
			pSoldier->IsVehicle() ||
			pSoldier->IsRobot() ||
			(pSoldier->flags.uiStatusFlags & (SOLDIER_MONSTER | SOLDIER_ANIMAL)) != 0)
		{
			return false;
		}

		if (pSoldier->IsCivilian())
		{
			return pSoldier->inv[HANDPOS].exists() != false;
		}

		return true;
	}

	bool IsPlayerPathingSoldier(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return true;
		}

		return (pSoldier->bTeam == OUR_TEAM) &&
			(!gTacticalStatus.fAutoBandageMode) &&
			((pSoldier->flags.uiStatusFlags & SOLDIER_PCUNDERAICONTROL) == 0);
	}

	bool IsTileKnownMineForAI(SOLDIERTYPE* pSoldier, INT32 sGridNo)
	{
		if (pSoldier == nullptr || TileIsOutOfBounds(sGridNo))
		{
			return false;
		}

		const UINT16 usFlags = gpWorldLevelData[sGridNo].usFlags;
		if (pSoldier->bSide != 0)
		{
			return (usFlags & MAPELEMENT_ENEMY_MINE_PRESENT) != 0;
		}

		if (pSoldier->bTeam != OUR_TEAM ||
			gTacticalStatus.fAutoBandageMode ||
			(pSoldier->flags.uiStatusFlags & SOLDIER_PCUNDERAICONTROL) != 0)
		{
			return (usFlags & MAPELEMENT_PLAYER_MINE_PRESENT) != 0;
		}

		return false;
	}

	bool IsLandingMoveCostPassable(INT32 sLandGridNo, INT8 bDir, INT8 bLevel)
	{
		const UINT8 ubCost = gubWorldMovementCosts[sLandGridNo][bDir][bLevel];
		if (ubCost == TRAVELCOST_FENCE)
		{
			return false;
		}
		if (ubCost < TRAVELCOST_BLOCKED || ubCost == TRAVELCOST_NOT_STANDING)
		{
			return true;
		}
		if (ubCost == TRAVELCOST_EXITGRID && gfPlotPathToExitGrid)
		{
			return true;
		}
		return false;
	}
}

namespace JumpOverPathing
{
	void ResizeWorld(INT32 iWorldMax)
	{
		if (iWorldMax <= 0)
		{
			gJumpOverFlags.clear();
			return;
		}

		gJumpOverFlags.assign(static_cast<size_t>(iWorldMax), 0u);
	}

	void ClearAll()
	{
		if (gJumpOverFlags.size() != static_cast<size_t>(WORLD_MAX) && WORLD_MAX > 0)
		{
			gJumpOverFlags.assign(static_cast<size_t>(WORLD_MAX), 0u);
			return;
		}

		std::fill(gJumpOverFlags.begin(), gJumpOverFlags.end(), static_cast<uint8_t>(0u));
	}

	void Shutdown()
	{
		std::vector<uint8_t>().swap(gJumpOverFlags);
	}

	void ClearTile(INT32 sGridNo)
	{
		if (sGridNo >= 0 && static_cast<size_t>(sGridNo) < gJumpOverFlags.size())
		{
			gJumpOverFlags[static_cast<size_t>(sGridNo)] = 0u;
		}
	}

	void CompileTile(INT32 sGridNo)
	{
		if (WORLD_MAX <= 0 || sGridNo < 0 || sGridNo >= WORLD_MAX)
		{
			return;
		}

		if (gJumpOverFlags.size() != static_cast<size_t>(WORLD_MAX))
		{
			gJumpOverFlags.assign(static_cast<size_t>(WORLD_MAX), 0u);
		}

		if (!GridNoOnVisibleWorldTile(sGridNo))
		{
			gJumpOverFlags[static_cast<size_t>(sGridNo)] = 0u;
			return;
		}

		const bool fExitGrid = (ExitGridAtGridNo(sGridNo) != FALSE);
		const bool fHasFlatRoof = (FlatRoofAboveGridNo(sGridNo) != FALSE);
		const bool fHasAnyRoofTile = (gpWorldLevelData[sGridNo].pRoofHead != nullptr);
		const INT8 bMaxGroundHeight = fHasFlatRoof ? 1 : 2;

		bool fGroundMidOk = !fExitGrid;
		bool fGroundHasLowObs = false;
		bool fGroundLandingOk = !fExitGrid;
		bool fGroundWallTL = false;
		bool fGroundWallTR = false;

		bool fGroundTreeBlockingRoof = false;
		bool fRoofMidOk = (!fHasAnyRoofTile || fHasFlatRoof);
		bool fRoofLandingOk = fHasFlatRoof;

		for (STRUCTURE* pStructure = gpWorldLevelData[sGridNo].pStructureHead;
			pStructure != nullptr;
			pStructure = pStructure->pNext)
		{
			if (pStructure->sCubeOffset == STRUCTURE_ON_GROUND)
			{
				if ((pStructure->fFlags & STRUCTURE_TREE) != 0 &&
					(pStructure->fFlags & STRUCTURE_PASSABLE) == 0)
				{
					fGroundTreeBlockingRoof = true;
				}

				if ((pStructure->fFlags & STRUCTURE_PASSABLE) != 0)
				{
					continue;
				}

				if ((pStructure->fFlags & STRUCTURE_WALLSTUFF) != 0)
				{
					const bool fOpenDoor = ((pStructure->fFlags & STRUCTURE_ANYDOOR) != 0) &&
						((pStructure->fFlags & STRUCTURE_OPEN) != 0);
					if (!fOpenDoor)
					{
						if (pStructure->ubWallOrientation == OUTSIDE_TOP_LEFT ||
							pStructure->ubWallOrientation == INSIDE_TOP_LEFT)
						{
							fGroundWallTL = true;
						}
						else if (pStructure->ubWallOrientation == OUTSIDE_TOP_RIGHT ||
							pStructure->ubWallOrientation == INSIDE_TOP_RIGHT)
						{
							fGroundWallTR = true;
						}
					}
					continue;
				}

				if ((pStructure->fFlags & STRUCTURE_BLOCKSMOVES) != 0)
				{
					fGroundLandingOk = false;

					const bool fDisallowedType =
						((pStructure->fFlags & STRUCTURE_GENERIC) == 0) ||
						((pStructure->fFlags & (STRUCTURE_TREE | STRUCTURE_FENCE | STRUCTURE_WIREFENCE |
							STRUCTURE_VEHICLE | STRUCTURE_CAVEWALL | STRUCTURE_SPECIAL | STRUCTURE_HIDDEN)) != 0);

					if (fDisallowedType || StructureHeight(pStructure) > bMaxGroundHeight)
					{
						fGroundMidOk = false;
					}
					else
					{
						fGroundHasLowObs = true;
					}
				}
			}
			else
			{
				if ((pStructure->fFlags & (STRUCTURE_PASSABLE | STRUCTURE_NORMAL_ROOF | STRUCTURE_PERSON)) != 0)
				{
					continue;
				}

				fRoofLandingOk = false;

				const bool fDisallowedRoofType =
					(!fHasFlatRoof) ||
					((pStructure->fFlags & (STRUCTURE_TREE | STRUCTURE_FENCE | STRUCTURE_WIREFENCE |
						STRUCTURE_VEHICLE | STRUCTURE_CAVEWALL | STRUCTURE_WALLSTUFF |
						STRUCTURE_SLANTED_ROOF | STRUCTURE_TALL_ROOF | STRUCTURE_SPECIAL | STRUCTURE_HIDDEN)) != 0);

				if (fDisallowedRoofType || StructureHeight(pStructure) > 2)
				{
					fRoofMidOk = false;
				}
			}
		}

		if (fGroundTreeBlockingRoof)
		{
			fRoofMidOk = false;
		}

		uint8_t ubFlags = 0u;
		if (fGroundMidOk)
		{
			ubFlags |= Core::kFlagGroundMidJumpable;
			if (fGroundHasLowObs)
			{
				ubFlags |= Core::kFlagGroundHasLowObstacle;
			}
		}
		if (fGroundWallTL)
		{
			ubFlags |= Core::kFlagGroundWallTopLeft;
		}
		if (fGroundWallTR)
		{
			ubFlags |= Core::kFlagGroundWallTopRight;
		}
		if (fGroundLandingOk)
		{
			ubFlags |= Core::kFlagGroundLandingValid;
		}
		if (fRoofMidOk)
		{
			ubFlags |= Core::kFlagRoofMidJumpable;
		}
		if (fRoofLandingOk)
		{
			ubFlags |= Core::kFlagRoofLandingValid;
		}

		gJumpOverFlags[static_cast<size_t>(sGridNo)] = ubFlags;
	}

	BOOLEAN CanSoldierJumpOver(SOLDIERTYPE* pSoldier,
		BOOLEAN fPathingForPlayer,
		UINT16 usMovementMode)
	{
		if (pSoldier == nullptr || !gGameExternalOptions.fAIJumpOverPathfinding)
		{
			return FALSE;
		}

		Core::EligibilityInput input = {};
		input.fFeatureEnabled = (gGameExternalOptions.fAIJumpOverPathfinding != FALSE);
		input.fPathingForPlayer = (fPathingForPlayer != FALSE);
		input.fIsCombatHumanAI = IsCombatHumanAI(pSoldier);
		input.fHasHopFenceAnim = (IsAnimationValidForBodyType(pSoldier, HOPFENCE) != FALSE);
		input.bAlertStatus = pSoldier->aiData.bAlertStatus;
		input.fBlinded = (pSoldier->bBlindedCounter > 0);
		input.fDragging = (pSoldier->IsDragging() != FALSE);
		input.fInWater = (pSoldier->MercInWater() != FALSE);
		input.fCrawlingOrProne = (usMovementMode == CRAWLING || pSoldier->AnimEndHeight() == ANIM_PRONE);

		return Core::CanUseJumpOverPathing(input) ? TRUE : FALSE;
	}

	UINT8 GetJumpOverStepTravelCost(SOLDIERTYPE* pSoldier,
		INT32 sFromGridNo,
		INT32 sMidGridNo,
		INT8 bDir,
		INT8 bLevel,
		BOOLEAN fPathAroundPeople)
	{
		if (pSoldier == nullptr || !Core::IsCardinalDir(bDir) || (bLevel != 0 && bLevel != 1))
		{
			return 0;
		}

		if (sFromGridNo < 0 || sMidGridNo < 0 ||
			static_cast<size_t>(sFromGridNo) >= gJumpOverFlags.size() ||
			static_cast<size_t>(sMidGridNo) >= gJumpOverFlags.size())
		{
			return 0;
		}

		const INT32 sLandGridNo = NewGridNo(sMidGridNo, DirectionInc(static_cast<UINT8>(bDir)));
		if (sLandGridNo == sMidGridNo || sLandGridNo < 0 ||
			static_cast<size_t>(sLandGridNo) >= gJumpOverFlags.size())
		{
			return 0;
		}

		const UINT8 ubMidMoveCost = gubWorldMovementCosts[sMidGridNo][bDir][bLevel];

		bool fMidHasProneSoldier = false;
		bool fMidHasBlockingNonProneSoldier = false;
		const UINT8 ubMidMerc = WhoIsThere2(sMidGridNo, bLevel);
		if (ubMidMerc < TOTAL_SOLDIERS && ubMidMerc != pSoldier->ubID)
		{
			const SOLDIERTYPE* pMidSoldier = MercPtrs[ubMidMerc];
			if (pMidSoldier != nullptr)
			{
				if (gAnimControl[pMidSoldier->usAnimState].ubHeight == ANIM_PRONE)
				{
					fMidHasProneSoldier = true;
				}
				else
				{
					fMidHasBlockingNonProneSoldier = true;
				}
			}
		}

		Core::JumpStepInput input = {};
		input.bDir = bDir;
		input.bLevel = bLevel;
		input.ubFromFlags = gJumpOverFlags[static_cast<size_t>(sFromGridNo)];
		input.ubMidFlags = gJumpOverFlags[static_cast<size_t>(sMidGridNo)];
		input.ubLandFlags = gJumpOverFlags[static_cast<size_t>(sLandGridNo)];
		input.ubFromHeight = gpWorldLevelData[sFromGridNo].ubHeight;
		input.ubMidHeight = gpWorldLevelData[sMidGridNo].ubHeight;
		input.ubLandHeight = gpWorldLevelData[sLandGridNo].ubHeight;
		input.fFromIsWater = (bLevel == 0) && (TERRAIN_IS_WATER(gpWorldLevelData[sFromGridNo].ubTerrainID) != FALSE);
		input.fLandIsWater = (bLevel == 0) && (TERRAIN_IS_WATER(gpWorldLevelData[sLandGridNo].ubTerrainID) != FALSE);
		input.fLandMoveCostPassable = IsLandingMoveCostPassable(sLandGridNo, bDir, bLevel);
		input.fMidIsObstacle = (ubMidMoveCost == TRAVELCOST_OBSTACLE);
		input.fMidIsDeepOrKneeWater = (bLevel == 0) &&
			(ubMidMoveCost == TRAVELCOST_KNEEDEEP || ubMidMoveCost == TRAVELCOST_DEEPWATER);
		input.fMidIsKnownMine = IsTileKnownMineForAI(pSoldier, sMidGridNo);
		input.fPathAroundPeople = (fPathAroundPeople != FALSE);
		input.fMidHasProneSoldier = fMidHasProneSoldier;
		input.fMidHasBlockingNonProneSoldier = fMidHasBlockingNonProneSoldier;

		return Core::EvaluateJumpOverStep(input);
	}

	BOOLEAN IsSoldierJumpOverStep(SOLDIERTYPE* pSoldier,
		INT32 sFromGridNo,
		INT32 sMidGridNo,
		INT8 bDir,
		INT8 bLevel,
		UINT16 usMovementMode,
		BOOLEAN fPathAroundPeople)
	{
		if (pSoldier == nullptr || !Core::IsCardinalDir(bDir))
		{
			return FALSE;
		}

		const BOOLEAN fPathingForPlayer = IsPlayerPathingSoldier(pSoldier) ? TRUE : FALSE;
		if (!CanSoldierJumpOver(pSoldier, fPathingForPlayer, usMovementMode))
		{
			return FALSE;
		}

		return (GetJumpOverStepTravelCost(pSoldier, sFromGridNo, sMidGridNo, bDir, bLevel, fPathAroundPeople) > 0) ? TRUE : FALSE;
	}

	BOOLEAN CanJumpOverMidTile(INT32 sMidGridNo, INT8 bLevel)
	{
		if (sMidGridNo < 0 || static_cast<size_t>(sMidGridNo) >= gJumpOverFlags.size())
		{
			return FALSE;
		}

		const uint8_t ubFlags = gJumpOverFlags[static_cast<size_t>(sMidGridNo)];
		if (bLevel == 0)
		{
			return ((ubFlags & Core::kFlagGroundMidJumpable) != 0u) ? TRUE : FALSE;
		}
		if (bLevel == 1)
		{
			return ((ubFlags & Core::kFlagRoofMidJumpable) != 0u) ? TRUE : FALSE;
		}

		return FALSE;
	}
}
