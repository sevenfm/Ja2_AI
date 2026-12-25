#include <algorithm>
#include <cstdint>
#include <vector>

#include "Feature/WireFencePathing/WireFencePathing.h"
#include "Feature/WireFencePathing/WireFencePathingCore.h"

#include "Animation Control.h"
#include "Campaign Types.h"
#include "GameSettings.h"
#include "Handle Items.h"
#include "Isometric Utils.h"
#include "Items.h"
#include "Overhead.h"
#include "PATHAI.H"
#include "PreBattle Interface.h"
#include "Soldier Control.h"
#include "strategic.h"
#include "StrategicMap.h"
#include "ai.h"
#include "structure.h"
#include "worlddef.h"
#include "worldman.h"

namespace
{
	std::vector<uint8_t> gWireFenceFlags;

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
			return false;
		}

		if ((pSoldier->flags.uiStatusFlags & SOLDIER_PC) != 0 &&
			!gTacticalStatus.fAutoBandageMode &&
			(pSoldier->flags.uiStatusFlags & SOLDIER_PCUNDERAICONTROL) == 0)
		{
			return false;
		}

		return true;
	}

	bool IsDefendingGarrisonSoldier(const SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || gbWorldSectorZ != 0)
		{
			return false;
		}

		const BOOLEAN fEnemyControlled = StrategicMap[CALCULATE_STRATEGIC_INDEX(gWorldSectorX, gWorldSectorY)].fEnemyControlled;

		if (pSoldier->bTeam == ENEMY_TEAM)
		{
			if (!fEnemyControlled)
			{
				return false;
			}

			if (gubEnemyEncounterCode == ENEMY_INVASION_CODE ||
				gubEnemyEncounterCode == ENEMY_ENCOUNTER_CODE ||
				gubEnemyEncounterCode == ENEMY_AMBUSH_CODE)
			{
				return false;
			}

			return true;
		}

		if (pSoldier->bTeam == MILITIA_TEAM)
		{
			return !fEnemyControlled;
		}

		return false;
	}

	uint8_t GetTileFlags(INT32 sGridNo)
	{
		if (sGridNo < 0 || static_cast<size_t>(sGridNo) >= gWireFenceFlags.size())
		{
			return 0u;
		}

		return gWireFenceFlags[static_cast<size_t>(sGridNo)];
	}
}

namespace WireFencePathing
{
	void ResizeWorld(INT32 iWorldMax)
	{
		if (iWorldMax <= 0)
		{
			gWireFenceFlags.clear();
			return;
		}

		gWireFenceFlags.assign(static_cast<size_t>(iWorldMax), 0u);
	}

	void ClearAll()
	{
		if (gWireFenceFlags.size() != static_cast<size_t>(WORLD_MAX) && WORLD_MAX > 0)
		{
			gWireFenceFlags.assign(static_cast<size_t>(WORLD_MAX), 0u);
			return;
		}

		std::fill(gWireFenceFlags.begin(), gWireFenceFlags.end(), static_cast<uint8_t>(0u));
	}

	void Shutdown()
	{
		std::vector<uint8_t>().swap(gWireFenceFlags);
	}

	void ClearTile(INT32 sGridNo)
	{
		if (sGridNo >= 0 && static_cast<size_t>(sGridNo) < gWireFenceFlags.size())
		{
			gWireFenceFlags[static_cast<size_t>(sGridNo)] = 0u;
		}
	}

	void CompileTile(INT32 sGridNo)
	{
		if (WORLD_MAX <= 0 || sGridNo < 0 || sGridNo >= WORLD_MAX)
		{
			return;
		}

		if (gWireFenceFlags.size() != static_cast<size_t>(WORLD_MAX))
		{
			gWireFenceFlags.assign(static_cast<size_t>(WORLD_MAX), 0u);
		}

		if (!GridNoOnVisibleWorldTile(sGridNo) || Water(sGridNo, 0))
		{
			gWireFenceFlags[static_cast<size_t>(sGridNo)] = 0u;
			return;
		}

		uint8_t ubFlags = 0u;
		bool fHasNonCuttableBlocker = false;
		int iGenericBlockerCount = 0;

		STRUCTURE* pStructure = gpWorldLevelData[sGridNo].pStructureHead;
		while (pStructure != nullptr)
		{
			if (pStructure->sCubeOffset == STRUCTURE_ON_GROUND &&
				(pStructure->fFlags & STRUCTURE_PASSABLE) == 0 &&
				(pStructure->fFlags & STRUCTURE_BLOCKSMOVES) != 0)
			{
				if ((pStructure->fFlags & STRUCTURE_WIREFENCE) != 0)
				{
					if ((pStructure->fFlags & STRUCTURE_OPEN) == 0)
					{
						switch (pStructure->ubWallOrientation)
						{
						case OUTSIDE_TOP_LEFT:
						case INSIDE_TOP_LEFT:
							ubFlags |= kFlagCuttableWireNS;
							break;
						case OUTSIDE_TOP_RIGHT:
						case INSIDE_TOP_RIGHT:
							ubFlags |= kFlagCuttableWireEW;
							break;
						default:
							fHasNonCuttableBlocker = true;
							break;
						}
					}
				}
				else if ((pStructure->fFlags & STRUCTURE_GENERIC) != 0 &&
					(pStructure->fFlags & STRUCTURE_BASE_TILE) != 0)
				{
					++iGenericBlockerCount;
				}
				else
				{
					fHasNonCuttableBlocker = true;
				}
			}

			pStructure = pStructure->pNext;
		}

		if (fHasNonCuttableBlocker)
		{
			gWireFenceFlags[static_cast<size_t>(sGridNo)] = 0u;
			return;
		}

		if (iGenericBlockerCount > 0)
		{
			// Only treat concertina as cuttable when it is the sole generic blocker so RemoveFortification leaves the tile walkable.
			if (iGenericBlockerCount == 1 && ubFlags == 0u && FindConcertina(sGridNo))
			{
				ubFlags |= kFlagCuttableConcertina;
			}
			else
			{
				ubFlags = 0u;
			}
		}

		gWireFenceFlags[static_cast<size_t>(sGridNo)] = ubFlags;
	}

	BOOLEAN CanSoldierCutFences(
		const SOLDIERTYPE* pSoldier,
		BOOLEAN fPathingForPlayer,
		INT8 bLevel,
		UINT16 usMovementMode)
	{
		if (pSoldier == nullptr)
		{
			return FALSE;
		}

		SOLDIERTYPE* pMutableSoldier = const_cast<SOLDIERTYPE*>(pSoldier);

		WirecutterEligibilityInput input = {};
		input.fEnabled = (gGameExternalOptions.fAIWirecutterPathfinding != FALSE);
		input.fPathingForPlayer = (fPathingForPlayer != FALSE);
		input.fIsCombatHumanAI = IsCombatHumanAI(pMutableSoldier);
		input.fSupportsCutAnim = (IsAnimationValidForBodyType(pMutableSoldier, CUTTING_FENCE) != FALSE);
		input.fHasWirecutters = (FindWirecutters(pMutableSoldier) != NO_SLOT);
		input.fBlinded = (pSoldier->bBlindedCounter > 0);
		input.fDragging = (pMutableSoldier->IsDragging() != FALSE);
		input.fInWater = (pMutableSoldier->MercInWater() != FALSE);
		input.fIsProne = (pMutableSoldier->AnimEndHeight() == ANIM_PRONE);
		input.fIsCrawlingMode = (usMovementMode == CRAWLING);
		input.bLevel = bLevel;
		input.fAlertRedOrBlack = (pSoldier->aiData.bAlertStatus >= STATUS_RED);
		input.fIsSeekEnemyOrder = (pSoldier->aiData.bOrders == SEEKENEMY);
		input.fIsStaticOrOnCallOrder = (pSoldier->aiData.bOrders == STATIONARY || pSoldier->aiData.bOrders == ONCALL);
		input.fRushAttack = (pMutableSoldier->RushAttackActive() != FALSE);
		input.fDefendingGarrison = IsDefendingGarrisonSoldier(pSoldier);
		input.fGarrisonAggressive = (GarrisonAggressive(pMutableSoldier) != FALSE);

		return CanUseWirecutterPathing(input) ? TRUE : FALSE;
	}

	UINT8 GetCutFenceStepTravelCost(
		const SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		BOOLEAN fCanCutFences)
	{
		if (!fCanCutFences || pSoldier == nullptr || bLevel != 0)
		{
			return 0;
		}

		if (sDestGridNo < 0 || sDestGridNo >= WORLD_MAX || !IsCardinalDirection(bDir))
		{
			return 0;
		}

		if (gubWorldMovementCosts[sDestGridNo][bDir][0] != TRAVELCOST_OBSTACLE)
		{
			return 0;
		}

		return GetCuttableStepTravelCost(GetTileFlags(sDestGridNo), bDir);
	}

	BOOLEAN CanExitCutFenceTile(
		INT32 sCurGridNo,
		INT8 bDir,
		INT8 bLevel)
	{
		if (bLevel != 0)
		{
			return TRUE;
		}

		return CanExitCuttableTile(GetTileFlags(sCurGridNo), bDir) ? TRUE : FALSE;
	}

	BOOLEAN IsSoldierCutFenceStep(
		const SOLDIERTYPE* pSoldier,
		INT32 sDestGridNo,
		INT8 bDir,
		INT8 bLevel,
		UINT16 usMovementMode,
		BOOLEAN* pfIsWireFenceOnly)
	{
		if (pfIsWireFenceOnly != nullptr)
		{
			*pfIsWireFenceOnly = FALSE;
		}

		const BOOLEAN fCanCut = CanSoldierCutFences(pSoldier, FALSE, bLevel, usMovementMode);
		if (GetCutFenceStepTravelCost(pSoldier, sDestGridNo, bDir, bLevel, fCanCut) == 0)
		{
			return FALSE;
		}

		if (pfIsWireFenceOnly != nullptr)
		{
			*pfIsWireFenceOnly = IsCuttableWireFenceOnly(GetTileFlags(sDestGridNo)) ? TRUE : FALSE;
		}

		return TRUE;
	}

	BOOLEAN IsCuttableWireFenceTile(
		INT32 sGridNo,
		INT8 bLevel)
	{
		if (bLevel != 0)
		{
			return FALSE;
		}

		return IsCuttableWireFenceOnly(GetTileFlags(sGridNo)) ? TRUE : FALSE;
	}
}
