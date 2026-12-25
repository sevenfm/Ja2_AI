#include <cstdint>
#include <vector>

#include "Feature/WindowPathing/WindowPathing.h"
#include "Feature/WindowPathing/WindowPathingCore.h"

#include "Animation Control.h"
#include "Exit Grids.h"
#include "GameSettings.h"
#include "Isometric Utils.h"
#include "Overhead.h"
#include "PATHAI.H"
#include "Soldier Control.h"
#include "structure.h"
#include "tiledef.h"
#include "worlddef.h"
#include "worldman.h"

namespace
{
	std::vector<uint8_t> gWindowFlags;

	bool IsBlockedByAdditionalTileFlag(INT32 sGridNo, STRUCTURE* pStructure)
	{
		if (!gGameExternalOptions.fAdditionalTileProperties || pStructure == nullptr)
		{
			return false;
		}

		LEVELNODE* pNode = FindLevelNodeBasedOnStructure(sGridNo, pStructure);
		if (pNode == nullptr)
		{
			return false;
		}

		return (gTileDatabase[pNode->usIndex].uiAdditionalFlags & ADDITIONAL_TILE_FLAG_BLOCKED_WINDOW) != 0;
	}

	bool IsCombatHumanAI(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return false;
		}

		if (!pSoldier->IsMercBodyType() ||
			pSoldier->aiData.bNeutral ||
			pSoldier->IsBoxer() ||
			pSoldier->IsTank() ||
			pSoldier->IsVehicle() ||
			pSoldier->IsRobot() ||
			(pSoldier->flags.uiStatusFlags & (SOLDIER_MONSTER | SOLDIER_ANIMAL)) != 0)
		{
			return false;
		}

		// Standard soldiers / militia / hostile civ groups have IsCivilian() == FALSE.
		// Non-neutral provoked civilians with a merc bodytype are also allowed if armed.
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
}

namespace WindowPathing
{
	void ResizeWorld(INT32 iWorldMax)
	{
		if (iWorldMax <= 0)
		{
			gWindowFlags.clear();
			return;
		}

		gWindowFlags.assign(static_cast<size_t>(iWorldMax), 0u);
	}

	void ClearAll()
	{
		if (gWindowFlags.size() != static_cast<size_t>(WORLD_MAX) && WORLD_MAX > 0)
		{
			gWindowFlags.assign(static_cast<size_t>(WORLD_MAX), 0u);
			return;
		}

		std::fill(gWindowFlags.begin(), gWindowFlags.end(), static_cast<uint8_t>(0u));
	}

	void Shutdown()
	{
		std::vector<uint8_t>().swap(gWindowFlags);
	}

	void ClearTile(INT32 sGridNo)
	{
		if (sGridNo >= 0 && static_cast<size_t>(sGridNo) < gWindowFlags.size())
		{
			gWindowFlags[static_cast<size_t>(sGridNo)] = 0u;
		}
	}

	void CompileTile(INT32 sGridNo)
	{
		if (WORLD_MAX <= 0 || sGridNo < 0 || sGridNo >= WORLD_MAX)
		{
			return;
		}

		if (gWindowFlags.size() != static_cast<size_t>(WORLD_MAX))
		{
			gWindowFlags.assign(static_cast<size_t>(WORLD_MAX), 0u);
		}

		if (!GridNoOnVisibleWorldTile(sGridNo))
		{
			gWindowFlags[static_cast<size_t>(sGridNo)] = Core::kFlagLandingBlocked;
			return;
		}

		uint8_t ubFlags = 0u;
		bool fTopLeftSolidWall = false;
		bool fTopRightSolidWall = false;

		if (ExitGridAtGridNo(sGridNo) || TERRAIN_IS_WATER(gpWorldLevelData[sGridNo].ubTerrainID))
		{
			ubFlags |= Core::kFlagLandingBlocked;
		}

		for (STRUCTURE* pStructure = gpWorldLevelData[sGridNo].pStructureHead;
			pStructure != nullptr;
			pStructure = pStructure->pNext)
		{
			if (pStructure->sCubeOffset != STRUCTURE_ON_GROUND)
			{
				continue;
			}

			if ((pStructure->fFlags & STRUCTURE_PASSABLE) != 0)
			{
				continue;
			}

			if ((pStructure->fFlags & STRUCTURE_BLOCKSMOVES) != 0)
			{
				ubFlags |= Core::kFlagLandingBlocked;
				continue;
			}

			if ((pStructure->fFlags & STRUCTURE_WALLNWINDOW) != 0 &&
				(pStructure->fFlags & STRUCTURE_SPECIAL) == 0 &&
				!IsBlockedByAdditionalTileFlag(sGridNo, pStructure))
			{
				const bool fOpen = (pStructure->fFlags & STRUCTURE_OPEN) != 0;
				if (pStructure->ubWallOrientation == OUTSIDE_TOP_LEFT ||
					pStructure->ubWallOrientation == INSIDE_TOP_LEFT)
				{
					ubFlags |= fOpen ? Core::kFlagTopLeftOpen : Core::kFlagTopLeftIntact;
				}
				else if (pStructure->ubWallOrientation == OUTSIDE_TOP_RIGHT ||
					pStructure->ubWallOrientation == INSIDE_TOP_RIGHT)
				{
					ubFlags |= fOpen ? Core::kFlagTopRightOpen : Core::kFlagTopRightIntact;
				}
			}
			else if ((pStructure->fFlags & STRUCTURE_WALL) != 0)
			{
				if (pStructure->ubWallOrientation == OUTSIDE_TOP_LEFT ||
					pStructure->ubWallOrientation == INSIDE_TOP_LEFT)
				{
					fTopLeftSolidWall = true;
				}
				else if (pStructure->ubWallOrientation == OUTSIDE_TOP_RIGHT ||
					pStructure->ubWallOrientation == INSIDE_TOP_RIGHT)
				{
					fTopRightSolidWall = true;
				}
			}
		}

		if (fTopLeftSolidWall)
		{
			ubFlags &= static_cast<uint8_t>(~(Core::kFlagTopLeftOpen | Core::kFlagTopLeftIntact));
		}
		if (fTopRightSolidWall)
		{
			ubFlags &= static_cast<uint8_t>(~(Core::kFlagTopRightOpen | Core::kFlagTopRightIntact));
		}

		gWindowFlags[static_cast<size_t>(sGridNo)] = ubFlags;
	}

	BOOLEAN CanSoldierJumpWindows(SOLDIERTYPE* pSoldier,
		BOOLEAN fPathingForPlayer,
		UINT16 usMovementMode,
		BOOLEAN* pfCanJumpOpen,
		BOOLEAN* pfCanJumpIntact)
	{
		if (pfCanJumpOpen != nullptr)
		{
			*pfCanJumpOpen = FALSE;
		}
		if (pfCanJumpIntact != nullptr)
		{
			*pfCanJumpIntact = FALSE;
		}

		if (pSoldier == nullptr || !gGameExternalOptions.fAIWindowPathfinding)
		{
			return FALSE;
		}

		Core::EligibilityInput input = {};
		input.fFeatureEnabled = (gGameExternalOptions.fAIWindowPathfinding != FALSE);
		input.fCanJumpThroughWindows = (gGameExternalOptions.fCanJumpThroughWindows != FALSE);
		input.fCanJumpThroughClosedWindows = (gGameExternalOptions.fCanJumpThroughClosedWindows != FALSE);
		input.fZombieCanJumpWindows = (gGameExternalOptions.fZombieCanJumpWindows != FALSE);
		input.fPathingForPlayer = (fPathingForPlayer != FALSE);
		input.fIsZombie = (pSoldier->IsZombie() != FALSE);
		input.fIsCombatHumanAI = (!input.fIsZombie) && IsCombatHumanAI(pSoldier);
		input.bAlertStatus = pSoldier->aiData.bAlertStatus;
		input.fStealthMode = (pSoldier->bStealthMode != FALSE);
		input.bLife = pSoldier->stats.bLife;
		input.bOkLife = OKLIFE;
		input.fBlinded = (pSoldier->bBlindedCounter > 0);
		input.fDragging = (pSoldier->IsDragging() != FALSE);
		input.fCrawlingOrProne = (usMovementMode == CRAWLING || pSoldier->AnimEndHeight() == ANIM_PRONE);

		const Core::Capabilities caps = Core::EvaluateCapabilities(input);
		if (pfCanJumpOpen != nullptr)
		{
			*pfCanJumpOpen = caps.fCanJumpOpen ? TRUE : FALSE;
		}
		if (pfCanJumpIntact != nullptr)
		{
			*pfCanJumpIntact = caps.fCanJumpIntact ? TRUE : FALSE;
		}

		return (caps.fCanJumpOpen || caps.fCanJumpIntact) ? TRUE : FALSE;
	}

	UINT8 GetWindowStepTravelCost(SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		BOOLEAN fCanJumpOpen,
		BOOLEAN fCanJumpIntact,
		BOOLEAN* pfIsIntact)
	{
		if (pfIsIntact != nullptr)
		{
			*pfIsIntact = FALSE;
		}

		if (pSoldier == nullptr ||
			bLevel != 0 ||
			(!fCanJumpOpen && !fCanJumpIntact) ||
			gWindowFlags.size() != static_cast<size_t>(WORLD_MAX) ||
			gubWorldMovementCosts == nullptr ||
			sDestGridNo < 0 || sDestGridNo >= WORLD_MAX ||
			(bDir & 1) != 0 || bDir < 0 || bDir >= NUM_WORLD_DIRECTIONS)
		{
			return 0;
		}

		if (gubWorldMovementCosts[sDestGridNo][bDir][0] != TRAVELCOST_WALL)
		{
			return 0;
		}

		INT32 sSrcGridNo = NOWHERE;
		if (!Core::ResolveWindowEdge(sDestGridNo, bDir, WORLD_COLS, WORLD_MAX, nullptr, &sSrcGridNo, nullptr))
		{
			return 0;
		}

		if (gpWorldLevelData[sSrcGridNo].ubHeight != gpWorldLevelData[sDestGridNo].ubHeight)
		{
			return 0;
		}

		const Core::WindowStepKind eKind = Core::QueryWindowStep(
			gWindowFlags.data(), WORLD_COLS, WORLD_MAX, sDestGridNo, bDir);
		const uint8_t ubCost = Core::ResolveAllowedTravelCost(
			eKind, fCanJumpOpen != FALSE, fCanJumpIntact != FALSE);

		if (ubCost != 0u && pfIsIntact != nullptr)
		{
			*pfIsIntact = (eKind == Core::WindowStepKind::Intact) ? TRUE : FALSE;
		}

		return ubCost;
	}

	BOOLEAN IsSoldierWindowStep(SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		UINT16 usMovementMode,
		BOOLEAN* pfIsIntact)
	{
		if (pfIsIntact != nullptr)
		{
			*pfIsIntact = FALSE;
		}

		if (pSoldier == nullptr || bLevel != 0 || !gGameExternalOptions.fAIWindowPathfinding)
		{
			return FALSE;
		}

		const BOOLEAN fPathingForPlayer = IsPlayerPathingSoldier(pSoldier) ? TRUE : FALSE;
		BOOLEAN fCanJumpOpen = FALSE;
		BOOLEAN fCanJumpIntact = FALSE;
		if (!CanSoldierJumpWindows(pSoldier, fPathingForPlayer, usMovementMode, &fCanJumpOpen, &fCanJumpIntact))
		{
			return FALSE;
		}

		return GetWindowStepTravelCost(
			pSoldier, sDestGridNo, bDir, bLevel, fCanJumpOpen, fCanJumpIntact, pfIsIntact) != 0 ? TRUE : FALSE;
	}

	BOOLEAN IsWindowJumpAllowedNow(SOLDIERTYPE* pSoldier,
		BOOLEAN fIsTurnBased,
		BOOLEAN fAtStartOfMove)
	{
		if (pSoldier == nullptr)
		{
			return FALSE;
		}

		const bool fHasFullAP = (pSoldier->bActionPoints >= pSoldier->bInitialActionPoints);
		return Core::CanCrossWindowInStep(
			fIsTurnBased != FALSE,
			pSoldier->IsZombie() != FALSE,
			fHasFullAP,
			fAtStartOfMove != FALSE) ? TRUE : FALSE;
	}

	BOOLEAN HasJumpableWindowFromTile(INT32 sFromGridNo, UINT8 ubDir, BOOLEAN fAllowClosed)
	{
		if (gWindowFlags.size() != static_cast<size_t>(WORLD_MAX) ||
			(ubDir & 1u) != 0u || ubDir >= NUM_WORLD_DIRECTIONS ||
			TileIsOutOfBounds(sFromGridNo))
		{
			return FALSE;
		}

		const INT32 sDestGridNo = NewGridNo(sFromGridNo, DirectionInc(ubDir));
		if (sDestGridNo == sFromGridNo || TileIsOutOfBounds(sDestGridNo))
		{
			return FALSE;
		}

		if (gpWorldLevelData[sFromGridNo].ubHeight != gpWorldLevelData[sDestGridNo].ubHeight)
		{
			return FALSE;
		}

		const Core::WindowStepKind eKind = Core::QueryWindowStep(
			gWindowFlags.data(), WORLD_COLS, WORLD_MAX, sDestGridNo, static_cast<int8_t>(ubDir));
		if (eKind == Core::WindowStepKind::Open)
		{
			return TRUE;
		}
		if (eKind == Core::WindowStepKind::Intact && fAllowClosed)
		{
			return TRUE;
		}

		return FALSE;
	}

	INT32 GetWindowStructureGridNo(INT32 sDestGridNo, INT8 bDir)
	{
		INT32 sWindowGridNo = NOWHERE;
		if (!Core::ResolveWindowEdge(sDestGridNo, bDir, WORLD_COLS, WORLD_MAX, &sWindowGridNo, nullptr, nullptr))
		{
			return NOWHERE;
		}
		return sWindowGridNo;
	}
}
