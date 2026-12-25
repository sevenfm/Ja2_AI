#include "ai.h"
#include "Weapons.h"
#include "opplist.h"
#include "Points.h"
#include "PathAI.h"
#include "WorldMan.h"
#include "AIInternals.h"
#include "Items.h"
#include "message.h"
#include "los.h"
#include "assignments.h"
#include "Soldier Functions.h"
#include "GameSettings.h"
#include "Buildings.h"
#include "Soldier macros.h"
#include "Render Fun.h"
#include "strategicmap.h"
#include "environment.h"
#include "lighting.h"
#include "Soldier Create.h"
#include "SkillCheck.h"
#include "Vehicles.h"
#include "Game Clock.h"
#include "Rotting Corpses.h"
#include "wcheck.h"
#include "Drugs And Alcohol.h"
#include "Sound Control.h"
#include "SmokeEffects.h"
#include "interface.h"
#include "Structure Wrap.h"
#include "Keys.h"
#include "Rain.h"
#include "Morale.h"
#include "Feature/AIComplexity/AIComplexity.h"

// sevenfm_AI: begin - generation-stamped flat arrays replacing per-tile std::map caches
template <typename T, UINT8 LEVELS>
struct FlatTileCache
{
	struct TileEntry
	{
		UINT16 usGen;
		T val;
	};

	std::vector<TileEntry> aEntries;
	UINT16 usGen;
	INT32 iWorldMax;

	FlatTileCache() : usGen(1), iWorldMax(0) {}

	void EnsureSize(INT32 iCurWorldMax)
	{
		if (iCurWorldMax <= 0)
		{
			return;
		}
		if (iWorldMax != iCurWorldMax)
		{
			iWorldMax = iCurWorldMax;
			TileEntry emptyEntry;
			emptyEntry.usGen = 0;
			emptyEntry.val = T();
			aEntries.assign((size_t)iWorldMax * (size_t)LEVELS, emptyEntry);
			usGen = 1;
		}
	}

	void Clear()
	{
		if (aEntries.empty())
		{
			return;
		}
		usGen++;
		if (usGen == 0)
		{
			for (size_t i = 0; i < aEntries.size(); i++)
			{
				aEntries[i].usGen = 0;
			}
			usGen = 1;
		}
	}

	BOOLEAN TryGet(INT32 sSpot, INT8 bLevel, T *pOut) const
	{
		if (iWorldMax != WORLD_MAX || sSpot < 0 || sSpot >= iWorldMax || bLevel < 0 || (UINT8)bLevel >= LEVELS)
		{
			return FALSE;
		}
		size_t uiIdx = (LEVELS == 1) ? (size_t)sSpot : ((size_t)sSpot * (size_t)LEVELS + (size_t)bLevel);
		const TileEntry &e = aEntries[uiIdx];
		if (e.usGen == usGen)
		{
			*pOut = e.val;
			return TRUE;
		}
		return FALSE;
	}

	void Set(INT32 sSpot, INT8 bLevel, T val)
	{
		EnsureSize(WORLD_MAX);
		if (sSpot < 0 || sSpot >= iWorldMax || bLevel < 0 || (UINT8)bLevel >= LEVELS)
		{
			return;
		}
		size_t uiIdx = (LEVELS == 1) ? (size_t)sSpot : ((size_t)sSpot * (size_t)LEVELS + (size_t)bLevel);
		TileEntry &e = aEntries[uiIdx];
		e.usGen = usGen;
		e.val = val;
	}
};

struct FlatCoverBitCache
{
	struct CoverEntry
	{
		UINT16 usGen;
		UINT16 usValidMask;
		UINT16 usValueMask;
	};

	std::vector<CoverEntry> aEntries;
	UINT16 usGen;
	INT32 iWorldMax;

	FlatCoverBitCache() : usGen(1), iWorldMax(0) {}

	static UINT16 Bit(UINT8 ubType, BOOLEAN fUnlimited, BOOLEAN fAdjacent)
	{
		UINT32 uiShift = ((UINT32)(ubType & 3u) << 2) | (fUnlimited ? 2u : 0u) | (fAdjacent ? 1u : 0u);
		return (UINT16)(1u << uiShift);
	}

	void EnsureSize(INT32 iCurWorldMax)
	{
		if (iCurWorldMax <= 0)
		{
			return;
		}
		if (iWorldMax != iCurWorldMax)
		{
			iWorldMax = iCurWorldMax;
			CoverEntry emptyEntry = { 0, 0, 0 };
			aEntries.assign((size_t)iWorldMax * 2u, emptyEntry);
			usGen = 1;
		}
	}

	void Clear()
	{
		if (aEntries.empty())
		{
			return;
		}
		usGen++;
		if (usGen == 0)
		{
			for (size_t i = 0; i < aEntries.size(); i++)
			{
				aEntries[i].usGen = 0;
			}
			usGen = 1;
		}
	}

	BOOLEAN TryGetWithAlt(INT32 sSpot, INT8 bLevel, UINT16 usBit, UINT16 usAltBit, BOOLEAN fAdjacent, BOOLEAN *pfOut)
	{
		if (iWorldMax != WORLD_MAX || sSpot < 0 || sSpot >= iWorldMax || bLevel < 0 || bLevel >= 2)
		{
			return FALSE;
		}
		CoverEntry &e = aEntries[(size_t)sSpot * 2u + (size_t)bLevel];
		if (e.usGen != usGen)
		{
			return FALSE;
		}
		if (e.usValidMask & usBit)
		{
			*pfOut = (e.usValueMask & usBit) ? TRUE : FALSE;
			return TRUE;
		}
		if (e.usValidMask & usAltBit)
		{
			BOOLEAN fAltVal = (e.usValueMask & usAltBit) ? TRUE : FALSE;
			if (fAdjacent && !fAltVal)
			{
				e.usValidMask |= usBit;
				e.usValueMask &= (UINT16)(~usBit);
				*pfOut = FALSE;
				return TRUE;
			}
			if (!fAdjacent && fAltVal)
			{
				e.usValidMask |= usBit;
				e.usValueMask |= usBit;
				*pfOut = TRUE;
				return TRUE;
			}
		}
		return FALSE;
	}

	void SetMask(INT32 sSpot, INT8 bLevel, UINT16 usMask, BOOLEAN fVal)
	{
		EnsureSize(WORLD_MAX);
		if (sSpot < 0 || sSpot >= iWorldMax || bLevel < 0 || bLevel >= 2)
		{
			return;
		}
		CoverEntry &e = aEntries[(size_t)sSpot * 2u + (size_t)bLevel];
		if (e.usGen != usGen)
		{
			e.usGen = usGen;
			e.usValidMask = 0;
			e.usValueMask = 0;
		}
		e.usValidMask |= usMask;
		if (fVal)
		{
			e.usValueMask |= usMask;
		}
		else
		{
			e.usValueMask &= (UINT16)(~usMask);
		}
	}
};

static FlatTileCache<UINT8, 2> sSpotDangerCache;
static FlatTileCache<UINT8, 1> sPathCoverCache;
static FlatCoverBitCache sCoverCache;
static FlatTileCache<UINT16, 2> sSpotValueCache;
static FlatTileCache<UINT8, 2> sEnemyCanAttackCache;
// sevenfm_AI: end

// sevenfm_AI: cached known-opponent list for SightCoverAtSpot/AnyCoverAtSpot/PathCoverAtSpot/CalcSpotDanger/CalcSpotValue
// Avoids rescanning guiNumMercSlots, inventory role scans, adjacent walkability checks, and heap sorting on every tile
struct CoverOpponentEntry
{
	UINT8	ubOpponentID;
	INT32	sThreatLoc;
	INT8	bThreatLevel;
	BOOLEAN	fActiveForAnyCover;
	BOOLEAN	fSniperOrMarksman;
	UINT8	ubAdjCount;
	INT32	sAdjGridNo[NUM_WORLD_DIRECTIONS];
	UINT8	ubAdjDir[NUM_WORLD_DIRECTIONS];
};

static UINT8 sCoverOpponentSoldierID = NOBODY;
static INT32 sCoverOpponentSoldierGridNo = NOWHERE;
static INT8 sCoverOpponentSoldierLevel = -1;
static UINT32 suiCoverOpponentCount = 0;
static CoverOpponentEntry sCoverOpponents[MAXMERCS];
static INT32 sCachedClosestActiveOppSpot = NOWHERE;
static INT8 sbCachedClosestActiveOppLevel = 0;

// sevenfm_AI: lazy per-decision Seek evaluation cache (cleared alongside opponent cache)
static BOOLEAN sfSeekContextReady = FALSE;
static void ResetSeekEvalContext(void);

static void EnsureCoverOpponentsCache(SOLDIERTYPE *pSoldier)
{
	if (sCoverOpponentSoldierID == pSoldier->ubID &&
		sCoverOpponentSoldierGridNo == pSoldier->sGridNo &&
		sCoverOpponentSoldierLevel == pSoldier->pathing.bLevel)
	{
		return;
	}

	sCoverOpponentSoldierID = pSoldier->ubID;
	sCoverOpponentSoldierGridNo = pSoldier->sGridNo;
	sCoverOpponentSoldierLevel = pSoldier->pathing.bLevel;
	suiCoverOpponentCount = 0;
	sCachedClosestActiveOppSpot = NOWHERE;
	sbCachedClosestActiveOppLevel = 0;
	ResetSeekEvalContext();

	INT32 sClosestSpot = NOWHERE;
	INT8 bClosestLevel = 0;
	if (!TileIsOutOfBounds(ClosestActiveOpponent(pSoldier, &sClosestSpot, &bClosestLevel)))
	{
		sCachedClosestActiveOppSpot = sClosestSpot;
		sbCachedClosestActiveOppLevel = bClosestLevel;
	}

	// sevenfm_AI: apply dynamic complexity opponent cap (closest + priority seen/sniper/scoped) in RT and low TB tiers,
	// and skip unused adjacent-tile precompute when adjacent cover checks are disabled
	UINT32 uiClosestQuota = 0;
	UINT32 uiMaxCoverOpponents = AIComplexity::GetCoverOpponentLimit(pSoldier, &uiClosestQuota);
	BOOLEAN fAllowAdjacent = AIComplexity::AllowAdjacentCoverCheck(pSoldier);

	if (uiMaxCoverOpponents > 0)
	{
		struct RTCoverCandidate
		{
			CoverOpponentEntry	entry;
			INT16				sDist;
			BOOLEAN				fPriority;
			BOOLEAN				fPicked;
		};
		RTCoverCandidate aCands[MAXMERCS];
		UINT32 uiCandCount = 0;

		for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots && uiCandCount < MAXMERCS; uiLoop++)
		{
			SOLDIERTYPE *pOpponent = MercSlots[uiLoop];

			if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
			{
				continue;
			}

			if (!ValidOpponent(pSoldier, pOpponent))
			{
				continue;
			}

			INT8 bKnowledge = Knowledge(pSoldier, pOpponent->ubID);
			if (bKnowledge == NOT_HEARD_OR_SEEN)
			{
				continue;
			}

			INT32 sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
			INT8 bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

			if (TileIsOutOfBounds(sThreatLoc))
			{
				continue;
			}

			INT16 sDistToMe = PythSpacesAway(pSoldier->sGridNo, sThreatLoc);
			BOOLEAN fActive = (!pOpponent->IsCowering() && !pOpponent->IsUnconscious() && !pOpponent->IsEmptyVehicle());
			BOOLEAN fSniperOrMarksman = (fActive && (AIRoleSniper(pOpponent) || AIRoleMarksman(pOpponent)));
			BOOLEAN fPriority = FALSE;
			if (bKnowledge == SEEN_CURRENTLY)
			{
				fPriority = TRUE;
			}
			else if (fActive && (fSniperOrMarksman || AIGunScoped(pOpponent)))
			{
				INT32 iMaxThreatReach = (INT32)AIGunRange(pOpponent) * 3 / 2 + TACTICAL_RANGE;
				if ((INT32)sDistToMe <= iMaxThreatReach)
				{
					fPriority = TRUE;
				}
			}

			RTCoverCandidate &cand = aCands[uiCandCount];
			cand.entry.ubOpponentID = pOpponent->ubID;
			cand.entry.sThreatLoc = sThreatLoc;
			cand.entry.bThreatLevel = bThreatLevel;
			cand.entry.fActiveForAnyCover = fActive;
			cand.entry.fSniperOrMarksman = fSniperOrMarksman;
			cand.entry.ubAdjCount = 0;
			cand.sDist = sDistToMe;
			cand.fPriority = fPriority;
			cand.fPicked = FALSE;
			uiCandCount++;
		}

		// Pass 1: pick up to uiClosestQuota closest threats overall
		for (UINT32 uiPick = 0; uiPick < uiClosestQuota && suiCoverOpponentCount < uiMaxCoverOpponents; uiPick++)
		{
			UINT32 uiBest = uiCandCount;
			for (UINT32 uiCheck = 0; uiCheck < uiCandCount; uiCheck++)
			{
				if (!aCands[uiCheck].fPicked && (uiBest == uiCandCount || aCands[uiCheck].sDist < aCands[uiBest].sDist))
				{
					uiBest = uiCheck;
				}
			}
			if (uiBest == uiCandCount)
			{
				break;
			}
			aCands[uiBest].fPicked = TRUE;
			sCoverOpponents[suiCoverOpponentCount++] = aCands[uiBest].entry;
		}

		// Pass 2: always include remaining in-range snipers/scoped and currently-seen threats up to uiMaxCoverOpponents
		while (suiCoverOpponentCount < uiMaxCoverOpponents)
		{
			UINT32 uiBest = uiCandCount;
			for (UINT32 uiCheck = 0; uiCheck < uiCandCount; uiCheck++)
			{
				if (!aCands[uiCheck].fPicked && aCands[uiCheck].fPriority &&
					(uiBest == uiCandCount || aCands[uiCheck].sDist < aCands[uiBest].sDist))
				{
					uiBest = uiCheck;
				}
			}
			if (uiBest == uiCandCount)
			{
				break;
			}
			aCands[uiBest].fPicked = TRUE;
			sCoverOpponents[suiCoverOpponentCount++] = aCands[uiBest].entry;
		}
		return;
	}

	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots && suiCoverOpponentCount < MAXMERCS; uiLoop++)
	{
		SOLDIERTYPE *pOpponent = MercSlots[uiLoop];

		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		if (Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		INT32 sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		INT8 bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		CoverOpponentEntry &entry = sCoverOpponents[suiCoverOpponentCount];
		entry.ubOpponentID = pOpponent->ubID;
		entry.sThreatLoc = sThreatLoc;
		entry.bThreatLevel = bThreatLevel;
		entry.fActiveForAnyCover = (!pOpponent->IsCowering() && !pOpponent->IsUnconscious() && !pOpponent->IsEmptyVehicle());
		entry.fSniperOrMarksman = (entry.fActiveForAnyCover && (AIRoleSniper(pOpponent) || AIRoleMarksman(pOpponent)));
		entry.ubAdjCount = 0;

		if (fAllowAdjacent)
		{
			for (UINT8 ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
			{
				INT32 sTempGridNo = NewGridNo(sThreatLoc, DirectionInc(ubDirection));

				if (sTempGridNo != sThreatLoc)
				{
					UINT8 ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bThreatLevel];

					if (ubMovementCost < TRAVELCOST_BLOCKED &&
						NewOKDestination(pOpponent, sTempGridNo, FALSE, bThreatLevel))
					{
						entry.sAdjGridNo[entry.ubAdjCount] = sTempGridNo;
						entry.ubAdjDir[entry.ubAdjCount] = ubDirection;
						entry.ubAdjCount++;
					}
				}
			}
		}

		suiCoverOpponentCount++;
	}
}

namespace AICoverCache
{
	void ClearAll()
	{
		sCoverCache.Clear();
		sSpotDangerCache.Clear();
		sPathCoverCache.Clear();
		sSpotValueCache.Clear();
		sEnemyCanAttackCache.Clear();
		sCoverOpponentSoldierID = NOBODY;
		sCoverOpponentSoldierGridNo = NOWHERE;
		sCoverOpponentSoldierLevel = -1;
		suiCoverOpponentCount = 0;
		sCachedClosestActiveOppSpot = NOWHERE;
		sbCachedClosestActiveOppLevel = 0;
		ResetSeekEvalContext();
		// sevenfm_AI: clear people-sensitive unreachable path cache when soldier positions/states change
		ClearAIPathUnreachableCache(TRUE);
	}
}

// sevenfm_AI: begin - fast 2.5D tile-step LOS heuristic for real-time AI cover/seek evaluation
static INT32 GetStanceHeightUnits(UINT8 ubStance)
{
	if (ubStance == ANIM_PRONE)
		return (INT32)PRONE_LOS_POS;
	if (ubStance == ANIM_CROUCH)
		return (INT32)CROUCHED_LOS_POS;
	return (INT32)STANDING_LOS_POS;
}

static BOOLEAN HasTransparentDoorAtTiles(INT32 sTileA, INT32 sTileB)
{
	STRUCTURE *pDoor = FindStructure(sTileA, STRUCTURE_ANYDOOR);
	if (pDoor && (pDoor->fFlags & STRUCTURE_TRANSPARENT))
		return TRUE;
	pDoor = FindStructure(sTileB, STRUCTURE_ANYDOOR);
	if (pDoor && (pDoor->fFlags & STRUCTURE_TRANSPARENT))
		return TRUE;
	return FALSE;
}

static BOOLEAN HasWindowAtTiles(INT32 sTileA, INT32 sTileB)
{
	if (FindStructure(sTileA, STRUCTURE_WALLNWINDOW) != NULL)
		return TRUE;
	if (FindStructure(sTileB, STRUCTURE_WALLNWINDOW) != NULL)
		return TRUE;
	return FALSE;
}

static BOOLEAN FastLOS25D(
	INT32 sStartGridNo, INT8 bStartLevel, UINT8 ubStartStance,
	INT32 sEndGridNo, INT8 bEndLevel, UINT8 ubEndStance,
	INT32 iMaxDistTiles, BOOLEAN fThermal)
{
	if (gTacticalStatus.uiFlags & DISALLOW_SIGHT)
		return FALSE;

	if (TileIsOutOfBounds(sStartGridNo) || TileIsOutOfBounds(sEndGridNo))
		return FALSE;

	if (sStartGridNo == sEndGridNo)
		return (bStartLevel == bEndLevel) ? TRUE : FALSE;

	if (iMaxDistTiles == 0)
		return FALSE;

	INT32 iPythDist = PythSpacesAway(sStartGridNo, sEndGridNo);
	BOOLEAN fHasDistLimit = (iMaxDistTiles != NO_DISTANCE_LIMIT && iMaxDistTiles > 0);
	INT32 iRemainingSight = fHasDistLimit ? iMaxDistTiles : 9999;

	if (fHasDistLimit && iPythDist > iRemainingSight)
		return FALSE;

	INT32 iStartX = sStartGridNo % MAXCOL;
	INT32 iStartY = sStartGridNo / MAXCOL;
	INT32 iEndX = sEndGridNo % MAXCOL;
	INT32 iEndY = sEndGridNo / MAXCOL;
	INT32 iDX = iEndX - iStartX;
	INT32 iDY = iEndY - iStartY;
	INT32 iAbsDX = (iDX >= 0) ? iDX : -iDX;
	INT32 iAbsDY = (iDY >= 0) ? iDY : -iDY;
	INT32 iSteps = (iAbsDX >= iAbsDY) ? iAbsDX : iAbsDY;

	if (iSteps <= 0)
		return (bStartLevel == bEndLevel) ? TRUE : FALSE;

	INT32 iStartZ = GetStanceHeightUnits(ubStartStance) +
		(INT32)bStartLevel * HEIGHT_UNITS +
		CONVERT_PIXELS_TO_HEIGHTUNITS(gpWorldLevelData[sStartGridNo].ubHeight);
	INT32 iEndZ = GetStanceHeightUnits(ubEndStance) +
		(INT32)bEndLevel * HEIGHT_UNITS +
		CONVERT_PIXELS_TO_HEIGHTUNITS(gpWorldLevelData[sEndGridNo].ubHeight);

	// Lookup table indexed by [ddy + 1][ddx + 1] -> JA2 direction 0..7
	static const UINT8 subStepDirTable[3][3] = {
		{ NORTHWEST, NORTH, NORTHEAST },
		{ WEST,      NORTH, EAST      },
		{ SOUTHWEST, SOUTH, SOUTHEAST }
	};

	INT32 iPrevX = iStartX;
	INT32 iPrevY = iStartY;
	INT32 sPrevGridNo = sStartGridNo;
	INT8 bPrevLevel = bStartLevel;
	INT32 iSmokeTiles = 0;
	INT32 iHalfSteps = iSteps / 2;

	for (INT32 iStep = 1; iStep <= iSteps; iStep++)
	{
		INT32 iNumX = iDX * iStep;
		INT32 iNumY = iDY * iStep;
		INT32 iCurrX = iStartX + ((iNumX >= 0) ? (iNumX + iHalfSteps) / iSteps : (iNumX - iHalfSteps) / iSteps);
		INT32 iCurrY = iStartY + ((iNumY >= 0) ? (iNumY + iHalfSteps) / iSteps : (iNumY - iHalfSteps) / iSteps);

		INT32 sCurrGridNo = iCurrY * MAXCOL + iCurrX;
		if (TileIsOutOfBounds(sCurrGridNo))
			return FALSE;

		INT32 iStepDX = iCurrX - iPrevX;
		INT32 iStepDY = iCurrY - iPrevY;
		if (iStepDX < -1) iStepDX = -1;
		else if (iStepDX > 1) iStepDX = 1;
		if (iStepDY < -1) iStepDY = -1;
		else if (iStepDY > 1) iStepDY = 1;
		UINT8 ubStepDir = subStepDirTable[iStepDY + 1][iStepDX + 1];

		INT32 iRayZ = iStartZ + (iEndZ - iStartZ) * iStep / iSteps;
		INT32 iGroundZ = CONVERT_PIXELS_TO_HEIGHTUNITS(gpWorldLevelData[sCurrGridNo].ubHeight);
		INT8 bTileLevel = (iRayZ >= iGroundZ + HEIGHT_UNITS) ? 1 : 0;
		INT32 iLocalZ = iRayZ - iGroundZ - (INT32)bTileLevel * HEIGHT_UNITS;

		if (iRayZ < iGroundZ)
			return FALSE;

		// Roof occlusion when ray transitions between ground and roof level
		if (bTileLevel != bPrevLevel)
		{
			if (FindStructure(sCurrGridNo, STRUCTURE_ROOF) != NULL ||
				FindStructure(sPrevGridNo, STRUCTURE_ROOF) != NULL)
			{
				return FALSE;
			}
		}

		// Wall / closed door crossing check on current level
		UINT8 ubMoveCost = gubWorldMovementCosts[sCurrGridNo][ubStepDir][bTileLevel];
		if (IS_TRAVELCOST_CLOSED_DOOR(ubMoveCost))
		{
			if (!HasTransparentDoorAtTiles(sCurrGridNo, sPrevGridNo))
				return FALSE;
		}
		else if (ubMoveCost == TRAVELCOST_WALL)
		{
			if (!HasWindowAtTiles(sCurrGridNo, sPrevGridNo) ||
				iLocalZ < WINDOW_BOTTOM_HEIGHT_UNITS ||
				iLocalZ > WINDOW_TOP_HEIGHT_UNITS)
			{
				return FALSE;
			}
		}

		// Smoke occlusion (2 smoke tiles block non-thermal vision)
		if (!fThermal && (gpWorldLevelData[sCurrGridNo].usExtFlags[bTileLevel] & MAPELEMENT_EXT_SMOKE))
		{
			iSmokeTiles++;
			if (iSmokeTiles >= 2)
				return FALSE;
		}

		// Intermediate tile structure height / tree occlusion
		if (iStep < iSteps)
		{
			INT16 sDesiredOffset = (bTileLevel > 0) ? STRUCTURE_ON_ROOF : STRUCTURE_ON_GROUND;
			STRUCTURE *pStruct = gpWorldLevelData[sCurrGridNo].pStructureHead;
			BOOLEAN fHitTree = FALSE;

			while (pStruct != NULL)
			{
				if (pStruct->sCubeOffset == sDesiredOffset)
				{
					UINT32 uiFlags = pStruct->fFlags;
					if (uiFlags & STRUCTURE_TREE)
					{
						fHitTree = TRUE;
					}
					else if (!(uiFlags & (STRUCTURE_PERSON | STRUCTURE_CORPSE | STRUCTURE_TRANSPARENT | STRUCTURE_WIREFENCE | STRUCTURE_OPEN | STRUCTURE_ROOF | STRUCTURE_WALLSTUFF)))
					{
						if (pStruct->pDBStructureRef && pStruct->pDBStructureRef->pDBStructure &&
							pStruct->pDBStructureRef->pDBStructure->ubDensity >= 25)
						{
							INT32 iStructTopZ = (INT32)StructureHeight(pStruct) * HEIGHT_UNITS_PER_INDEX;
							if (iStructTopZ > iLocalZ)
								return FALSE;
						}
					}
				}
				pStruct = pStruct->pNext;
			}

			if (fHitTree && fHasDistLimit)
			{
				iRemainingSight -= TREE_SIGHT_REDUCTION;
				if (iPythDist > iRemainingSight)
					return FALSE;
			}
		}

		iPrevX = iCurrX;
		iPrevY = iCurrY;
		sPrevGridNo = sCurrGridNo;
		bPrevLevel = bTileLevel;
	}

	return TRUE;
}
// sevenfm_AI: end

BOOLEAN InGasOrSmoke( SOLDIERTYPE *pSoldier, INT32 sGridNo )
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sGridNo) )
		return FALSE;

	// smoke
	if (gpWorldLevelData[sGridNo].usExtFlags[ pSoldier->pathing.bLevel ] & (MAPELEMENT_EXT_SMOKE|MAPELEMENT_EXT_SIGNAL_SMOKE) )
		return TRUE;

	return InGas(pSoldier,sGridNo);
}

INT16 InWaterOrGas(SOLDIERTYPE *pSoldier, INT32 sGridNo)
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sGridNo) )
		return FALSE;

	if (WaterTooDeepForAttacks( sGridNo, pSoldier->pathing.bLevel ))
	{
		return(TRUE);
	}

	return (INT16)InGas( pSoldier, sGridNo );
}

BOOLEAN InGasSpot( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT8 bLevel, BOOLEAN fCheckMask )
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sGridNo) )
		return FALSE;

	// tear gas
	if ((gpWorldLevelData[sGridNo].usExtFlags[bLevel] & MAPELEMENT_EXT_TEARGAS) && 
		(!fCheckMask || !pSoldier->WearsGasMask() && !pSoldier->HasGasMask()))
	{
		return TRUE;
	}
	// fire/creature/mustard gas
	// sevenfm: avoid mustard gas even when wearing gas mask
	if( gpWorldLevelData[sGridNo].usExtFlags[bLevel] & (MAPELEMENT_EXT_BURNABLEGAS|MAPELEMENT_EXT_CREATUREGAS|MAPELEMENT_EXT_MUSTARDGAS))
	{
		return TRUE;
	}

	return FALSE;
}

// sevenfm_AI: level-aware gas check so SpotDangerLevel(bLevel) checks gas on the evaluated elevation
static BOOLEAN InGasAtLevel( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT8 bLevel )
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sGridNo) )
		return FALSE;

	if( InGasSpot(pSoldier, sGridNo, bLevel) )
	{
		return TRUE;
	}

	//WarmSteel - One square away from gas is still considered in gas, because it could expand any moment.
	//Note: this only works for gas that expands with one tile, but hey it's better than nothing!
	int iNeighbourGridNo;
	for(int iDir = 0; iDir < NUM_WORLD_DIRECTIONS; ++iDir)
	{
		iNeighbourGridNo = sGridNo + DirectionInc(iDir);

		if( !TileIsOutOfBounds(iNeighbourGridNo) && InGasSpot(pSoldier, iNeighbourGridNo, bLevel) )
		{
			return TRUE;
		}
	}

	// sevenfm: check if soldier is in spot withing smoke effect's radius
	if( CheckSmokeEffectWithRadiusAndRoomCheck(sGridNo, bLevel, MUSTARDGAS_SMOKE_EFFECT) || 
		CheckSmokeEffectWithRadiusAndRoomCheck(sGridNo, bLevel, CREATURE_SMOKE_EFFECT) ||
		CheckSmokeEffectWithRadiusAndRoomCheck(sGridNo, bLevel, BURNABLEGAS_SMOKE_EFFECT) )
	{
		return TRUE;
	}

	return(FALSE);
}

BOOLEAN InGas( SOLDIERTYPE *pSoldier, INT32 sGridNo )
{
	CHECKF(pSoldier);

	return InGasAtLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel);
}

BOOLEAN WearGasMaskIfAvailable( SOLDIERTYPE * pSoldier )
{
	INT8		bSlot, bNewSlot;

	bSlot = FindGasMask( pSoldier );
	if ( bSlot == NO_SLOT )
	{
		return( FALSE );
	}
	if ( bSlot == HEAD1POS || bSlot == HEAD2POS || bSlot == HELMETPOS )
	{
		return( FALSE );
	}
	if ( pSoldier->inv[ HEAD1POS ].exists() == false )
	{
		bNewSlot = HEAD1POS;
	}
	else if ( pSoldier->inv[ HEAD2POS ].exists() == false )
	{
		bNewSlot = HEAD2POS;
	}
	else
	{
		// screw it, going in position 1 anyhow
		bNewSlot = HEAD1POS;
	}

	RearrangePocket( pSoldier, bSlot, bNewSlot, TRUE );

	// sevenfm: r8315
	if ( pSoldier->bTeam == OUR_TEAM )
	{
		pSoldier->DeleteSoldierLight( );
		pSoldier->PositionSoldierLight( );
	}

	return( TRUE );
}

BOOLEAN RemoveGasMask(SOLDIERTYPE * pSoldier)
{
	INT8		bSlot;

	bSlot = FindGasMask(pSoldier);
	if (bSlot == NO_SLOT)
	{
		return(FALSE);
	}

	if (bSlot == HEAD1POS || bSlot == HEAD2POS)
	{
		// put gas mask back into inventory
		// Make a copy of item
		gTempObject = pSoldier->inv[bSlot];
		if (!AutoPlaceObject(pSoldier, &gTempObject, TRUE))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("failed to put gas mask into inventory, try dropping it"));
			AddItemToPool(pSoldier->sGridNo, &gTempObject, pSoldier->bVisible, pSoldier->pathing.bLevel, 0, -1);
		}
		else
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("successfully put gas mask into inventory"));
		}
		DeleteObj(&pSoldier->inv[bSlot]);
		
		/*if (AutoPlaceObject(pSoldier, &(pSoldier->inv[bSlot]), TRUE, HANDPOS))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("successfully put gas mask into inventory"));
		}
		else
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("failed to put gas mask into inventory"));
			AddItemToPool(pSoldier->sGridNo, &(pSoldier->inv[bSlot]), pSoldier->bVisible, pSoldier->pathing.bLevel, 0, -1);
			return FALSE;
		}*/
	}

	// sevenfm: r8315
	if (pSoldier->bTeam == OUR_TEAM)
	{
		pSoldier->DeleteSoldierLight();
		pSoldier->PositionSoldierLight();
	}

	return TRUE;
}

INT32 CalcManThreatValue( SOLDIERTYPE *pEnemy, INT32 sMyGrid, UINT8 ubReduceForCover, SOLDIERTYPE *pMe )
{
	INT32	iThreatValue = 0;
	INT32	sDist;

	// If man is inactive, at base, on assignment, dead, unconscious
	if (!pEnemy->bActive || !pEnemy->bInSector || !pEnemy->stats.bLife)
	{
		// he's no threat at all, return a negative number
		iThreatValue = -999;
		return(iThreatValue);
	}

	// in boxing mode, let only a boxer be considered a threat.
	if ( (gTacticalStatus.bBoxingState == BOXING) && !(pEnemy->IsBoxer()) )
	{
		iThreatValue = -999;
		return( iThreatValue );
	}

	if (CREATURE_OR_BLOODCAT(pEnemy))
	{
		// health (1-100)
		iThreatValue += pEnemy->stats.bLife;
		// bleeding (more attractive!) (1-100)
		iThreatValue += pEnemy->bBleeding;
		// decrease according to distance
		if(!TileIsOutOfBounds(sMyGrid))
		{
			iThreatValue = (iThreatValue * 10) / (10 + PythSpacesAway(sMyGrid, pEnemy->sGridNo));
		}
	}
	else if (pEnemy->IsZombie())
	{
		iThreatValue += pEnemy->stats.bLife;
		iThreatValue += EffectiveStrength(pEnemy, FALSE);
		iThreatValue += iThreatValue * NUM_SKILL_TRAITS(pEnemy, MARTIAL_ARTS_NT) * 25 / 100;
		iThreatValue += iThreatValue * NUM_SKILL_TRAITS(pEnemy, ATHLETICS_NT) * 25 / 100;
	}
	else
	{
		// ADD twice the man's level (2-20)
		//iThreatValue += EffectiveExpLevel(pEnemy, TRUE); // SANDRO - find precise effective exp level
		iThreatValue += 2 * pEnemy->stats.bExpLevel;

		// ADD man's total action points (10-35)
		// sevenfm: r7810 fix
		//iThreatValue += pEnemy->CalcActionPoints();
		//iThreatValue += 25 * pEnemy->CalcActionPoints() / APBPConstants[AP_MAXIMUM];		
		//iThreatValue += 25 * AICalcActionPoints(pEnemy) / APBPConstants[AP_MAXIMUM];
		iThreatValue += 25 * pEnemy->bInitialActionPoints / APBPConstants[AP_MAXIMUM];

		// ADD 1/2 of man's current action points (4-17)
		// sevenfm: r7810 fix
		//iThreatValue += (pEnemy->bActionPoints / 2);
		iThreatValue += 25 * pEnemy->bActionPoints / (APBPConstants[AP_MAXIMUM] * 2);

		// ADD 1/10 of man's current health (0-10)
		iThreatValue += (pEnemy->stats.bLife / 10);

		if (pEnemy->bAssignment < ON_DUTY )
		{
			// ADD 1/4 of man's protection percentage (0-25)
			iThreatValue += ArmourPercent( pEnemy ) / 4;

			// ADD 1/5 of man's marksmanship skill (0-20)
			iThreatValue += (pEnemy->stats.bMarksmanship / 5);

			// ADD the deadliness of the item(weapon) he's holding (0-50)
			// sevenfm: search for weapon if not in hand, take into account status, increase threat if scope used
			iThreatValue += (INT32)(10 + AIGunScopeMagFactor(pEnemy)) * AIGunDeadliness(pEnemy) * (100 + AIGunStatus(pEnemy)) / (20 * 200);
		}

		// SUBTRACT 1/5 of man's bleeding (0-20)
		iThreatValue -= (pEnemy->bBleeding / 5);

		// SUBTRACT 1/10 of man's breath deficiency (0-10)
		iThreatValue -= ((100 - pEnemy->bBreath) / 10);

		// SUBTRACT man's current shock value
		iThreatValue -= pEnemy->aiData.bWoundShock / 2;
		// SUBTRACT suppression shock
		iThreatValue -= pEnemy->ShockLevelPercent() / 4;
	}

	// if I have a specifically defined spot where I'm at (sometime I don't!)	
	if (!TileIsOutOfBounds(sMyGrid))
	{
		// ADD 10% if man's already been shooting at me
		if (pEnemy->sLastTarget == sMyGrid)
		{
			iThreatValue += iThreatValue / 10;
		}
		else
		{
			// ADD 5% if man's already facing me
			//if (pEnemy->ubDirection == atan8(CenterX(pEnemy->sGridNo),CenterY(pEnemy->sGridNo),CenterX(sMyGrid),CenterY(sMyGrid)))
			if (pEnemy->ubDirection == AIDirection(pEnemy->sGridNo, sMyGrid))
			{
				iThreatValue += iThreatValue / 20;
			}
		}

		// 10% penalty if I have cover from enemy
		if (!pEnemy->IsZombie() &&
			AnyCoverFromSpot(sMyGrid, pMe->pathing.bLevel, pEnemy->sGridNo, pEnemy->pathing.bLevel))
		{
			iThreatValue -= iThreatValue * min(TACTICAL_RANGE, PythSpacesAway(sMyGrid, pEnemy->sGridNo)) / (TACTICAL_RANGE * 10);
		}

		// sevenfm: reduce threat value for cowering enemy
		if (pEnemy->IsCowering())
		{
			iThreatValue /= 2;
		}

		// add more threat to tanks
		if(pEnemy->IsTank())
		{
			iThreatValue += 100;
		}
	}

	// if this man is conscious
	if (pEnemy->stats.bLife >= OKLIFE)
	{
		// and we were told to reduce threat for my cover		
		if (ubReduceForCover && (!TileIsOutOfBounds(sMyGrid) && !TileIsOutOfBounds(pEnemy->sGridNo) ))
		{
			if (pEnemy->IsZombie())
			{
				sDist = PythSpacesAway(sMyGrid, pEnemy->sGridNo);
				if( sDist < DAY_VISION_RANGE / 2 )
					iThreatValue = iThreatValue * sDist / (2 * DAY_VISION_RANGE);
				else
					iThreatValue = iThreatValue * sDist * sDist / (DAY_VISION_RANGE * DAY_VISION_RANGE);
			}
			else
			{
				// Reduce iThreatValue to same % as the chance HE has shoot through at ME
				//iThreatValue = (iThreatValue * ChanceToGetThrough( pEnemy, myGrid, FAKE, ACTUAL, TESTWALLS, 9999, M9PISTOL, NOT_FOR_LOS)) / 100;
				//iThreatValue = (iThreatValue * SoldierTo3DLocationChanceToGetThrough( pEnemy, myGrid, FAKE, ACTUAL, TESTWALLS, 9999, M9PISTOL, NOT_FOR_LOS)) / 100;
				iThreatValue = (iThreatValue * SoldierToLocationChanceToGetThrough( pEnemy, sMyGrid, pMe->pathing.bLevel, 1, pMe->ubID ) ) / 100;
			}			
		}
	}
	else
	{
		// if he's still something of a threat
		if (iThreatValue > 0)
		{
			// drastically reduce his threat value (divide by 5 to 18)
			iThreatValue /= (4 + (OKLIFE - pEnemy->stats.bLife));
		}
	}	

	// threat value of any opponent can never drop below 1
	if (iThreatValue < 1)
	{
		iThreatValue = 1;
	}

	//sprintf(tempstr,"%s's iThreatValue = ",pEnemy->name);
	//NumMessage(tempstr,iThreatValue);

#ifdef BETAVERSION	// unnecessary for real release
	// NOTE: maximum is about 200 for a healthy Mike type with a mortar!
	if (iThreatValue > 250)
	{
		sprintf(tempstr,"CalcManThreatValue: WARNING - %d has a very high threat value of %d",pEnemy->ubID,iThreatValue);

#ifdef TESTVERSION
		PopMessage(tempstr);
#endif

	}
#endif

	return iThreatValue;
}

BOOLEAN TerrainCamoAtSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	CHECKF(pSoldier);

	if(TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	if (pSoldier->wornCamo >= 65 && TerrainJungle(sSpot, bLevel) ||
		pSoldier->wornDesertCamo >= 65 && TerrainDesert(sSpot, bLevel) ||
		pSoldier->wornUrbanCamo >= 65 && TerrainUrban(sSpot, bLevel) ||
		//pSoldier->wornSnowCamo >= 65 && TerrainSnow(sSpot, bLevel) ||
		GetWornStealth(pSoldier) >= 65 && TerrainDark(sSpot, bLevel))
	{
		return TRUE;
	}

	return FALSE;
}

// check if we have a sight cover from known enemies at spot
// sevenfm_AI: support explicit bLevel for cross-level position evaluation
BOOLEAN SightCoverAtSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, UINT8 ubStance, BOOLEAN fUnlimited, BOOLEAN fAdjacent, INT8 bLevel)
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sSpot) )
	{
		return FALSE;
	}

	if (bLevel < 0)
	{
		bLevel = pSoldier->pathing.bLevel;
	}

	// sevenfm_AI: gate 8-direction adjacent enemy peek cover checks by dynamic complexity tier
	if (!AIComplexity::AllowAdjacentCoverCheck(pSoldier))
	{
		fAdjacent = FALSE;
	}

	UINT8 ubCoverType;
	if (ubStance == ANIM_PRONE)
		ubCoverType = COVER_TYPE_PRONE;
	else if (ubStance == ANIM_CROUCH)
		ubCoverType = COVER_TYPE_CROUCHED;
	else
		ubCoverType = COVER_TYPE_STANDING;

	// sevenfm_AI: O(1) generation-stamped bitmask cover lookup (includes fAdjacent cross-implication)
	UINT16 usCoverBit = FlatCoverBitCache::Bit(ubCoverType, fUnlimited, fAdjacent);
	UINT16 usAltBit = FlatCoverBitCache::Bit(ubCoverType, fUnlimited, !fAdjacent);
	UINT16 usStoreMask = fAdjacent ? (UINT16)(usCoverBit | usAltBit) : usCoverBit;
	BOOLEAN fCachedCover = FALSE;
	if (sCoverCache.TryGetWithAlt(sSpot, bLevel, usCoverBit, usAltBit, fAdjacent, &fCachedCover))
	{
		return fCachedCover;
	}

	EnsureCoverOpponentsCache(pSoldier);

	if (suiCoverOpponentCount > 0)
	{
		struct SortedOpp { INT16 sDist; UINT8 ubIdx; };
		SortedOpp aSorted[MAXMERCS];
		UINT32 uiCount = suiCoverOpponentCount;

		for (UINT32 uiLoop = 0; uiLoop < uiCount; uiLoop++)
		{
			INT16 sDist = PythSpacesAway(sCoverOpponents[uiLoop].sThreatLoc, sSpot);
			UINT32 uiPos = uiLoop;
			while (uiPos > 0 && aSorted[uiPos - 1].sDist > sDist)
			{
				aSorted[uiPos] = aSorted[uiPos - 1];
				uiPos--;
			}
			aSorted[uiPos].sDist = sDist;
			aSorted[uiPos].ubIdx = (UINT8)uiLoop;
		}

		for (UINT32 uiLoop = 0; uiLoop < uiCount; uiLoop++)
		{
			const CoverOpponentEntry &opp = sCoverOpponents[aSorted[uiLoop].ubIdx];
			SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
			INT32 sThreatLoc = opp.sThreatLoc;
			INT8 bThreatLevel = opp.bThreatLevel;
			INT16 sDistance = aSorted[uiLoop].sDist;
			INT16 sMaxDistanceVisible = MAX_VISION_RANGE;
			INT32 iDistanceVisible;

			if (fUnlimited)
			{
				iDistanceVisible = NO_DISTANCE_LIMIT;
			}
			else
			{
				sMaxDistanceVisible = AIMaxDistanceVisible(pOpponent, sSpot, bLevel);
				iDistanceVisible = AIDistanceVisible(pOpponent, sSpot, bLevel);
			}

			// sevenfm_AI: use fast 2.5D tile-step LOS in real-time AI cover heuristics
			BOOLEAN fOppSeesSpot;
			if (!gfTurnBasedAI)
			{
				fOppSeesSpot = (fUnlimited || sDistance <= sMaxDistanceVisible) &&
					FastLOS25D(sThreatLoc, bThreatLevel, ANIM_STAND, sSpot, bLevel, ubStance, iDistanceVisible, FALSE);
			}
			else
			{
				fOppSeesSpot = (fUnlimited && LOS_LocationStance(sThreatLoc, bThreatLevel, ANIM_STAND, sSpot, bLevel, ubStance, NO_DISTANCE_LIMIT) ||
					!fUnlimited && sDistance <= sMaxDistanceVisible && LOS_SoldierPos(pOpponent, sThreatLoc, bThreatLevel, ANIM_STAND, pSoldier, sSpot, bLevel, ubStance, LOS_NORMAL, iDistanceVisible)) ? TRUE : FALSE;
			}

			if (fOppSeesSpot)
			{
				sCoverCache.SetMask(sSpot, bLevel, usStoreMask, FALSE);
				return FALSE;
			}

			// check precomputed adjacent reachable tiles
			if (fAdjacent)
			{
				for (UINT8 ubAdj = 0; ubAdj < opp.ubAdjCount; ubAdj++)
				{
					INT32 sTempGridNo = opp.sAdjGridNo[ubAdj];
					INT16 sAdjDist = PythSpacesAway(sTempGridNo, sSpot);

					if (fUnlimited && LOS_LocationStance(sTempGridNo, bThreatLevel, ANIM_STAND, sSpot, bLevel, ubStance, NO_DISTANCE_LIMIT) ||
						!fUnlimited && sAdjDist <= sMaxDistanceVisible && LOS_SoldierPos(pOpponent, sTempGridNo, bThreatLevel, ANIM_STAND, pSoldier, sSpot, bLevel, ubStance, LOS_NORMAL, iDistanceVisible))
					{
						sCoverCache.SetMask(sSpot, bLevel, usCoverBit, FALSE);
						return FALSE;
					}
				}
			}
		}
	}

	sCoverCache.SetMask(sSpot, bLevel, usStoreMask, TRUE);
	return TRUE;
}

// check if we have any sight cover from known enemies at spot
// sevenfm_AI: support explicit bLevel for cross-level position evaluation
BOOLEAN AnyCoverAtSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, BOOLEAN fAdjacent, INT8 bLevel)
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sSpot) )
	{
		return FALSE;
	}

	if (bLevel < 0)
	{
		bLevel = pSoldier->pathing.bLevel;
	}

	// sevenfm_AI: gate 8-direction adjacent enemy peek cover checks by dynamic complexity tier
	if (!AIComplexity::AllowAdjacentCoverCheck(pSoldier))
	{
		fAdjacent = FALSE;
	}

	// sevenfm_AI: O(1) generation-stamped bitmask cover lookup (includes fAdjacent cross-implication)
	UINT16 usCoverBit = FlatCoverBitCache::Bit(COVER_TYPE_ANY, FALSE, fAdjacent);
	UINT16 usAltBit = FlatCoverBitCache::Bit(COVER_TYPE_ANY, FALSE, !fAdjacent);
	UINT16 usStoreMask = fAdjacent ? (UINT16)(usCoverBit | usAltBit) : usCoverBit;
	BOOLEAN fCachedCover = FALSE;
	if (sCoverCache.TryGetWithAlt(sSpot, bLevel, usCoverBit, usAltBit, fAdjacent, &fCachedCover))
	{
		return fCachedCover;
	}

	EnsureCoverOpponentsCache(pSoldier);

	if (TileIsOutOfBounds(sCachedClosestActiveOppSpot))
	{
		return FALSE;
	}

	// always check cover from closest known opponent
	if (!AnyCoverFromSpot(sSpot, bLevel, sCachedClosestActiveOppSpot, sbCachedClosestActiveOppLevel))
	{
		sCoverCache.SetMask(sSpot, bLevel, usStoreMask, FALSE);
		return FALSE;
	}

	struct SortedOpp { INT16 sDist; UINT8 ubIdx; };
	SortedOpp aSorted[MAXMERCS];
	UINT32 uiCount = 0;

	for (UINT32 uiLoop = 0; uiLoop < suiCoverOpponentCount; uiLoop++)
	{
		if (!sCoverOpponents[uiLoop].fActiveForAnyCover)
		{
			continue;
		}

		INT16 sDistance = PythSpacesAway(sCoverOpponents[uiLoop].sThreatLoc, sSpot);

		// skip if opponent too far
		if (sDistance > DAY_VISION_RANGE * 2)
		{
			continue;
		}

		UINT32 uiPos = uiCount;
		while (uiPos > 0 && aSorted[uiPos - 1].sDist > sDistance)
		{
			aSorted[uiPos] = aSorted[uiPos - 1];
			uiPos--;
		}
		aSorted[uiPos].sDist = sDistance;
		aSorted[uiPos].ubIdx = (UINT8)uiLoop;
		uiCount++;
	}

	for (UINT32 uiLoop = 0; uiLoop < uiCount; uiLoop++)
	{
		const CoverOpponentEntry &opp = sCoverOpponents[aSorted[uiLoop].ubIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		INT32 sThreatLoc = opp.sThreatLoc;
		INT8 bThreatLevel = opp.bThreatLevel;
		INT16 sDistance = aSorted[uiLoop].sDist;
		INT16 sDistanceVisible = AIMaxDistanceVisible(pOpponent, sSpot, bLevel);

		if (sDistance <= MAX_VISION_RANGE &&
			sDistance <= sDistanceVisible + 1 &&
			!AnyCoverFromSpot(sSpot, bLevel, sThreatLoc, bThreatLevel) &&
			!AnyCoverFromSpot2(sSpot, bLevel, sThreatLoc, bThreatLevel))
		{
			UINT8 ubThreatDir = AIDirection(sSpot, sThreatLoc);
			BOOLEAN fSideExposed = (sDistance < TACTICAL_RANGE ||
				opp.fSniperOrMarksman ||
				(!AnyCoverFromDirection(sSpot, bLevel, gOneCDirection[ubThreatDir]) &&
				!AnyCoverFromDirection(sSpot, bLevel, gOneCCDirection[ubThreatDir])));
			BOOLEAN fDaySight = FALSE;

			if (!fSideExposed)
			{
				// sevenfm_AI: use fast 2.5D tile-step LOS in real-time AI cover heuristics
				fDaySight = (!gfTurnBasedAI)
					? FastLOS25D(sThreatLoc, bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, DAY_VISION_RANGE, FALSE)
					: (LOS_LocationStance(sThreatLoc, bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, DAY_VISION_RANGE) != 0);
				fSideExposed = fDaySight;
			}

			if (fSideExposed &&
				((fDaySight && sDistanceVisible >= DAY_VISION_RANGE) ||
				(!gfTurnBasedAI
					? FastLOS25D(sThreatLoc, bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, sDistanceVisible, FALSE)
					: (LOS_LocationStance(sThreatLoc, bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, sDistanceVisible) != 0))))
			{
				sCoverCache.SetMask(sSpot, bLevel, usStoreMask, FALSE);
				return FALSE;
			}
		}

		// check precomputed adjacent reachable tiles
		if (fAdjacent)
		{
			for (UINT8 ubAdj = 0; ubAdj < opp.ubAdjCount; ubAdj++)
			{
				INT32 sTempGridNo = opp.sAdjGridNo[ubAdj];
				if (sTempGridNo == sSpot)
				{
					continue;
				}

				INT16 sAdjDist = PythSpacesAway(sSpot, sTempGridNo);

				if (sAdjDist <= MAX_VISION_RANGE &&
					sAdjDist <= sDistanceVisible + 1 &&
					!AnyCoverFromSpot(sSpot, bLevel, sTempGridNo, bThreatLevel) &&
					!AnyCoverFromSpot2(sSpot, bLevel, sTempGridNo, bThreatLevel))
				{
					UINT8 ubThreatDir = AIDirection(sSpot, sTempGridNo);
					BOOLEAN fSideExposed = (sAdjDist < TACTICAL_RANGE ||
						opp.fSniperOrMarksman ||
						(!AnyCoverFromDirection(sSpot, bLevel, gOneCDirection[ubThreatDir]) &&
						!AnyCoverFromDirection(sSpot, bLevel, gOneCCDirection[ubThreatDir])));
					BOOLEAN fDaySight = FALSE;

					if (!fSideExposed)
					{
						fDaySight = (LOS_LocationStance(sTempGridNo, bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, DAY_VISION_RANGE) != 0);
						fSideExposed = fDaySight;
					}

					if (fSideExposed &&
						((fDaySight && sDistanceVisible >= DAY_VISION_RANGE) ||
						LOS_LocationStance(sTempGridNo, bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, sDistanceVisible)))
					{
						sCoverCache.SetMask(sSpot, bLevel, usCoverBit, FALSE);
						return FALSE;
					}
				}
			}
		}
	}

	sCoverCache.SetMask(sSpot, bLevel, usStoreMask, TRUE);
	return TRUE;
}

// quick check if has cover from closest active opponent
BOOLEAN PathCoverAtSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	CHECKF(pSoldier);

	if (TileIsOutOfBounds(sSpot))
		return FALSE;

	if (bLevel > 0)
		return FALSE;

	// sevenfm_AI: O(1) generation-stamped flat lookup for PathCoverAtSpot
	UINT8 ubCachedPathCover = FALSE;
	if (sPathCoverCache.TryGet(sSpot, bLevel, &ubCachedPathCover))
	{
		return ubCachedPathCover;
	}

	EnsureCoverOpponentsCache(pSoldier);

	if (TileIsOutOfBounds(sCachedClosestActiveOppSpot))
		return FALSE;

	// always check cover from closest known opponent
	// sevenfm_AI: pass bLevel instead of pSoldier->pathing.bLevel
	if (!AnyCoverFromSpot(sSpot, bLevel, sCachedClosestActiveOppSpot, sbCachedClosestActiveOppLevel, TRUE, TRUE))
	{
		sPathCoverCache.Set(sSpot, bLevel, FALSE);
		return FALSE;
	}

	sPathCoverCache.Set(sSpot, bLevel, TRUE);
	return TRUE;
}

BOOLEAN AnyCoverFromSpot(INT32 sSpot, INT8 bLevel, INT32 sThreatLoc, INT8 bThreatLevel, BOOLEAN fAllowGrass, BOOLEAN fAllowSmoke)
{
	UINT8	ubDirection;

	if( TileIsOutOfBounds( sSpot ) || TileIsOutOfBounds(sThreatLoc) )
	{
		return FALSE;
	}

	ubDirection = AIDirection(sSpot, sThreatLoc);

	return AnyCoverFromDirection(sSpot, bLevel, ubDirection, fAllowGrass, fAllowSmoke);
}

BOOLEAN AnyCoverFromDirection(INT32 sSpot, INT8 bLevel, UINT8 ubDirection, BOOLEAN fAllowGrass, BOOLEAN fAllowSmoke)
{
	INT32	sCoverSpot;
	INT8	bCoverHeight;
	UINT8	ubMovementCost;
	BOOLEAN fWallFound = FALSE;

	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	sCoverSpot = NewGridNo(sSpot, DirectionInc(ubDirection));

	// out of bounds check
	if (sCoverSpot == sSpot)
	{
		return FALSE;
	}

	// don't consider people as cover
	/*if (WhoIsThere2(sCoverSpot, bLevel) != NOBODY)
	{
		return FALSE;
	}*/

	// no cover if can move there
	/*if (IsLocationSittableExcludingPeople(sCoverSpot, bLevel))
	{
		return FALSE;
	}*/

	// explosive structure cannot provide cover!
	if (FindStructFlag(sCoverSpot, bLevel, STRUCTURE_EXPLOSIVE))
	{
		return FALSE;
	}

	// avoid places next to water or gas/fire
	if (Water(sCoverSpot, bLevel) ||
		gpWorldLevelData[sCoverSpot].usExtFlags[bLevel] & (MAPELEMENT_EXT_BURNABLEGAS | MAPELEMENT_EXT_CREATUREGAS | MAPELEMENT_EXT_MUSTARDGAS))
	{
		return FALSE;
	}

	// cover on the edge of smoke
	if (fAllowSmoke &&
		gpWorldLevelData[sCoverSpot].usExtFlags[bLevel] & (MAPELEMENT_EXT_SMOKE) && 
		!(gpWorldLevelData[sSpot].usExtFlags[bLevel] & (MAPELEMENT_EXT_SMOKE)))
	{
		return TRUE;
	}

	// check wall/door
	ubMovementCost = gubWorldMovementCosts[sCoverSpot][ubDirection][bLevel];
	if ((ubMovementCost >= TRAVELCOST_BLOCKED || IS_TRAVELCOST_CLOSED_DOOR(ubMovementCost)))
		//&& !LOS_LocationStance(sSpot, bLevel, ANIM_PRONE, sCoverSpot, bLevel, ANIM_PRONE, NO_DISTANCE_LIMIT))
	{
		return(TRUE);
	}
	
	// check structure at spot
	bCoverHeight = GetTallestStructureHeight(sCoverSpot, bLevel);
	if (bCoverHeight > 0 && 
		StructureDensity(sCoverSpot, bLevel) > 15 &&	// >= 25
		WhoIsThere2(sCoverSpot, bLevel) == NOBODY) 
	{
		return TRUE;
	}

	// check corpse at spot
	if (gGameSettings.fOptions[TOPTION_BULLET_HIT_CORPSE])
	{
		ROTTING_CORPSE *pCorpse = GetCorpseAtGridNo(sCoverSpot, bLevel);
		if (pCorpse &&
			WhoIsThere2(sCoverSpot, bLevel) == NOBODY &&
			!Water(sCoverSpot, bLevel))
		{
			return TRUE;
		}
	}

	// allow grass as cover
	if (fAllowGrass &&
		StructureArmour(sCoverSpot, bLevel) == MATERIAL_LIGHT_VEGETATION)	// light vegetation
	{
		return TRUE;
	}

	// check if there is wall there
	/*INT32 sWindowGridNo = sSpot;
	if (ubDirection == NORTH || ubDirection == WEST)
		sWindowGridNo = sCoverSpot;

	STRUCTURE * pStructure = FindStructure(sWindowGridNo, STRUCTURE_WALLNWINDOW | STRUCTURE_WALL | STRUCTURE_FENCE);
	if (pStructure && !(pStructure->fFlags & STRUCTURE_OPEN))
	{
		fWallFound = TRUE;
	}*/

	return FALSE;
}

BOOLEAN AnyCoverFromSpot2( INT32 sSpot, INT8 bLevel, INT32 sThreatLoc, INT8 bThreatLevel, BOOLEAN fAllowGrass, BOOLEAN fAllowSmoke )
{
	UINT8	ubDirection;
	INT32	sFirstCoverSpot;
	INT32	sCoverSpot;
	INT8	bCoverHeight;
	UINT8	ubMovementCost;

	if( TileIsOutOfBounds( sSpot ) || TileIsOutOfBounds(sThreatLoc) )
	{
		return FALSE;
	}

	ubDirection = atan8(CenterX(sSpot), CenterY(sSpot), CenterX(sThreatLoc), CenterY(sThreatLoc));
	sFirstCoverSpot = NewGridNo( sSpot, DirectionInc( ubDirection ) );

	// out of bounds check
	if ( sFirstCoverSpot == sSpot)
	{
		return FALSE;
	}

	sCoverSpot = NewGridNo( sFirstCoverSpot, DirectionInc( ubDirection ) );

	// out of bounds check
	if ( sCoverSpot == sFirstCoverSpot )
	{
		return FALSE;
	}

	// explosive structure cannot provide cover!
	if (FindStructFlag(sCoverSpot, bLevel, STRUCTURE_EXPLOSIVE))
	{
		return FALSE;
	}

	// avoid places next to water or gas/fire
	if (Water(sCoverSpot, bLevel) ||
		gpWorldLevelData[sCoverSpot].usExtFlags[bLevel] & (MAPELEMENT_EXT_BURNABLEGAS | MAPELEMENT_EXT_CREATUREGAS | MAPELEMENT_EXT_MUSTARDGAS))
	{
		return FALSE;
	}

	// cover on the edge of smoke
	if (fAllowSmoke &&
		gpWorldLevelData[sCoverSpot].usExtFlags[bLevel] & (MAPELEMENT_EXT_SMOKE) &&
		!(gpWorldLevelData[sSpot].usExtFlags[bLevel] & (MAPELEMENT_EXT_SMOKE)))
	{
		return TRUE;
	}

	// check wall/door
	ubMovementCost = gubWorldMovementCosts[sCoverSpot][ubDirection][bLevel];
	if (ubMovementCost >= TRAVELCOST_BLOCKED && !LOS_LocationStance(sSpot, bLevel, ANIM_PRONE, sCoverSpot, bLevel, ANIM_PRONE, NO_DISTANCE_LIMIT))
	{
		return(TRUE);
	}	

	// no cover if can move there
	/*if (IsLocationSittableExcludingPeople(sCoverSpot, bLevel))
	{
		return FALSE;
	}*/
	
	// check structure at spot
	bCoverHeight = GetTallestStructureHeight(sCoverSpot, bLevel);
	if (bCoverHeight > 0 &&
		StructureDensity(sCoverSpot, bLevel) > 15 &&	// >= 25
		//!FindCorpseAtGridNo(sCoverSpot, bLevel) &&
		//!GetCorpseAtGridNo(sCoverSpot, bLevel) &&
		WhoIsThere2(sCoverSpot, bLevel) == NOBODY)
	{
		return TRUE;
	}

	// check corpse at spot
	if (gGameSettings.fOptions[TOPTION_BULLET_HIT_CORPSE])
	{
		ROTTING_CORPSE *pCorpse = GetCorpseAtGridNo(sCoverSpot, bLevel);
		if (pCorpse &&
			WhoIsThere2(sCoverSpot, bLevel) == NOBODY &&
			!Water(sCoverSpot, bLevel))
		{
			return TRUE;
		}
	}

	// allow grass as cover
	if (fAllowGrass &&
		StructureArmour(sCoverSpot, bLevel) == MATERIAL_LIGHT_VEGETATION)	// light vegetation
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN FindObstacleNearSpot(INT32 sSpot, INT8 bLevel)
{
	if( TileIsOutOfBounds(sSpot) )
	{
		return FALSE;
	}
	/*if( !IsLocationSittableExcludingPeople(sSpot, bLevel) )
	{
		return FALSE;
	}*/

	UINT8	ubMovementCost;
	INT32	sTempGridNo;
	UINT8	ubDirection;

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo( sSpot, DirectionInc( ubDirection ) );

		if( sTempGridNo != sSpot )
		{
			ubMovementCost = gubWorldMovementCosts[ sTempGridNo ][ ubDirection ][ bLevel ];

			if( ubMovementCost >= TRAVELCOST_BLOCKED || !IsLocationSittableExcludingPeople(sTempGridNo, bLevel) )
			{
				return( TRUE );
			}
		}
	}

	return FALSE;
}

UINT8 CountObstaclesNearSpot(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}
	/*if (!IsLocationSittableExcludingPeople(sSpot, bLevel))
	{
		return FALSE;
	}*/

	UINT8	ubMovementCost;
	INT32	sTempGridNo;
	UINT8	ubDirection;
	UINT8	ubCount = 0;

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo(sSpot, DirectionInc(ubDirection));

		if (sTempGridNo != sSpot)
		{
			ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bLevel];

			if (ubMovementCost >= TRAVELCOST_BLOCKED || !IsLocationSittableExcludingPeople(sTempGridNo, bLevel))
			{
				ubCount++;
			}
		}
	}

	return ubCount;
}

BOOLEAN FindShadowAtSpot(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	INT32 sNewGridNo = NewGridNo(sSpot, (UINT16)DirectionInc(NORTH));
	if (sNewGridNo != sSpot)
	{
		STRUCTURE* pStructure = gpWorldLevelData[sNewGridNo].pStructureHead;

		if (pStructure != NULL && StructureHeight(pStructure) > 1)
		{
			LEVELNODE* pShadowNode = NULL;

			if (!(pStructure->fFlags & STRUCTURE_BASE_TILE))
			{
				STRUCTURE* pBaseStructure = FindBaseStructure(pStructure);
				if (pBaseStructure != NULL)
				{
					pShadowNode = gpWorldLevelData[pBaseStructure->sGridNo].pShadowHead;
				}
			}
			else
			{
				pShadowNode = gpWorldLevelData[sNewGridNo].pShadowHead;
			}

			if (pShadowNode != NULL)
				return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN NorthSpot(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
		return FALSE;

	if (bLevel > 0)
		return FALSE;

	//INT32 sNextSpot = NewGridNo(sSpot, DirectionInc(NORTHWEST));

	if (gubWorldMovementCosts[sSpot + DirectionInc(NORTHWEST)][NORTHWEST][0] == TRAVELCOST_OFF_MAP)
		//gubWorldMovementCosts[sNextSpot + DirectionInc(NORTHWEST)][NORTHWEST][0] == TRAVELCOST_OFF_MAP)
	{
		return TRUE;
	}

	return FALSE;
}

INT32 AICalcTotalEnemyThreatAtSpot( SOLDIERTYPE *pSoldier, INT32 sSpot )
{
	CHECKF(pSoldier);

	// sevenfm_AI: reuse cached known-opponent list instead of rescanning guiNumMercSlots
	EnsureCoverOpponentsCache(pSoldier);

	INT32		iTotalThreat = 0;

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];

		if (!pOpponent || pOpponent->bCollapsed || pOpponent->bBreathCollapsed)
		{
			continue;
		}

		INT32 sThreatLoc = opp.sThreatLoc;
		INT32 iThreatCertainty = ThreatPercent[Knowledge(pSoldier, pOpponent->ubID) - OLDEST_HEARD_VALUE];

		INT32 iThreat = iThreatCertainty * CalcManThreatValue(pOpponent, sSpot, TRUE, pSoldier) / 100;

		// estimate CTH
		iThreat = iThreat * AIEstimateCTH(pOpponent, pSoldier, sThreatLoc, sSpot, FALSE) / 100;

		// sevenfm: reduce for number of enemies this opponent seen this/last turn
		// so total threat value is divided between potential targets
		UINT8 ubSeenEnemiesLastTurn = CountSeenEnemiesLastTurn(pOpponent);
		if (ubSeenEnemiesLastTurn > 0)
		{
			iThreat = iThreat / ubSeenEnemiesLastTurn;
		}

		iTotalThreat += iThreat;
	}

	return iTotalThreat;
}

// check that enemy can see and attack at spot
BOOLEAN EnemyCanAttackSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	CHECKF(pSoldier);

	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	// sevenfm_AI: reuse cached opponent list and per-decision flat spot cache; hoist AICheckSpotUnderAttack
	EnsureCoverOpponentsCache(pSoldier);

	UINT8 ubCachedCanAttack = FALSE;
	if (sEnemyCanAttackCache.TryGet(sSpot, bLevel, &ubCachedCanAttack))
	{
		return ubCachedCanAttack ? TRUE : FALSE;
	}

	INT8 bSpotUnderAttack = -1;

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];

		if (!pOpponent || pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		INT32 sThreatLoc = opp.sThreatLoc;
		INT8 iThreatLevel = opp.bThreatLevel;

		INT8 bKnowledge = Knowledge(pSoldier, pOpponent->ubID);
		INT8 bPersonalKnowledge = PersonalKnowledge(pSoldier, pOpponent->ubID);
		INT8 bPublicKnowledge = PublicKnowledge(pSoldier->bTeam, pOpponent->ubID);

		// standard interrupt conditions
		if ((bPersonalKnowledge == SEEN_CURRENTLY || bPersonalKnowledge == SEEN_THIS_TURN || bPersonalKnowledge == HEARD_THIS_TURN ||
			bPublicKnowledge == SEEN_CURRENTLY || bPublicKnowledge == SEEN_THIS_TURN || bPublicKnowledge == HEARD_THIS_TURN))
		{
			if (!pOpponent->CanInterrupt())
			{
				continue;
			}
		}

		INT32 sDist = PythSpacesAway(sThreatLoc, sSpot);

		// ignore opponents without weapons
		if (!AICheckHasGun(pOpponent) && sDist > TACTICAL_RANGE / 2)
		{
			continue;
		}

		UINT8 ubSight = LOS_UNREADY;

		if (bKnowledge == SEEN_CURRENTLY)
		{
			ubSight = LOS_NORMAL;
		}

		if (pSoldier->aiData.bAIMorale < MORALE_CONFIDENT)
		{
			ubSight = LOS_READY;
		}

		// if enemy recently attacked this spot (evaluate at most once per spot)
		if (bSpotUnderAttack < 0)
		{
			bSpotUnderAttack = AICheckSpotUnderAttack(pSoldier, sSpot, FALSE) ? 1 : 0;
		}
		if (bSpotUnderAttack > 0)
		{
			sEnemyCanAttackCache.Set(sSpot, bLevel, TRUE);
			return TRUE;
		}

		// check if enemy is focusing at spot
		if ((bKnowledge == SEEN_CURRENTLY || bKnowledge == SEEN_THIS_TURN || bKnowledge == HEARD_THIS_TURN) &&
			pOpponent->IsFocusing() &&
			!TileIsOutOfBounds(pOpponent->sFocusGridNo) &&
			SpacesAway(sSpot, pOpponent->sFocusGridNo) < 2 &&
			bLevel == pOpponent->bFocusLevel)
		{
			sEnemyCanAttackCache.Set(sSpot, bLevel, TRUE);
			return TRUE;
		}

		// sevenfm: check only sight from enemy location to checked location
		// sevenfm_AI: use fast 2.5D tile-step LOS in real-time AI heuristics
		if (AIGunRange(pOpponent) * 3 / 2 >= sDist)
		{
			BOOLEAN fOppCanSee;
			if (!gfTurnBasedAI)
			{
				INT32 iMaxSight = AIMaxDistanceVisible(pOpponent, sSpot, bLevel);
				fOppCanSee = FastLOS25D(sThreatLoc, iThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_STAND, iMaxSight, FALSE);
			}
			else
			{
				fOppCanSee = (LOS_SoldierPos(pOpponent, sThreatLoc, iThreatLevel, ANIM_STAND, pSoldier, sSpot, bLevel, ANIM_STAND, ubSight, CALC_FROM_ALL_DIRS) != 0);
			}

			if (fOppCanSee)
			{
				sEnemyCanAttackCache.Set(sSpot, bLevel, TRUE);
				return TRUE;
			}
		}
	}

	sEnemyCanAttackCache.Set(sSpot, bLevel, FALSE);
	return FALSE;
}

// sevenfm_AI: begin - enhanced Seek position evaluation (opponent cache reuse, 1-step corner peek, flat direct-attack cache)
enum
{
	SEEK_ENHANCED_MAX_COMBATANTS = AI_SEEK_POSITION_MAX_COMBATANTS,
	SEEK_PEEK_SKIP_DIRECT_THRESHOLD = 85,
	SEEK_PEEK_EARLY_EXIT_THRESHOLD = 90,
	SEEK_DANGER_SUPPORT_FLOOR_PCT = 40,
	SEEK_VALUE_SUPPORT_MAX_BONUS_PCT = 25,
	SEEK_FRIEND_SUPPORT_CAP = 400,
	SEEK_FLANK_MIN_SCORE = 10,
};

static BOOLEAN sfSeekEnhanced = FALSE;
static BOOLEAN sfSeekMyMelee = FALSE;
static BOOLEAN sfSeekMyMobile = FALSE;
static INT32 siSeekMyMaxRange = 0;
static BOOLEAN sfSeekOppValid[MAXMERCS];
static BOOLEAN sfSeekOppMelee[MAXMERCS];
static BOOLEAN sfSeekOppMobile[MAXMERCS];
static INT32 siSeekOppMaxRange[MAXMERCS];
static UINT8 subSeekOppSafeAdjMask[MAXMERCS];
static UINT32 suiSeekFriendSupport[MAXMERCS];
static UINT8 subSeekFriendDirMask[MAXMERCS];
static UINT8 subSeekOppThreatPct[MAXMERCS];
static BOOLEAN sfSeekHasImpairedOpponent = FALSE;

// Flat search-box direct-attack cache for soldier tiles: stores (fCanEngage << 8) | (fHadSight << 7) | ubScore per opponent
static INT32 siSeekBoxCenterX = 0;
static INT32 siSeekBoxCenterY = 0;
static INT32 siSeekBoxRadius = 0;
static INT32 siSeekBoxWidth = 0;
static std::vector<INT32> sSeekDirectFlatIndex;
static std::map<std::pair<INT32, INT8>, INT32> sSeekDirectOverflowIndex;
static std::vector<UINT16> sSeekDirectScorePool;

// sevenfm_AI: separate fast 2.5D Pass 1 caches (precomputed CTH/vision constants, shared tile danger+attack pool, and walkable peek masks; never pollutes exact 3D Pass 2 caches)
struct SeekFastTileScore
{
	UINT16 usMyPacked;
	UINT8 ubOppPacked;
};

static AIFastActorStats sSeekFastMyStats;
static AIFastActorStats sSeekFastOppStats[MAXMERCS];
static INT16 sSeekFastMyVisToOpp[MAXMERCS];
static INT16 sSeekFastMyMaxVisToOpp[MAXMERCS];
static std::vector<INT32> sSeekFastDirectFlatIndex;
static std::map<std::pair<INT32, INT8>, INT32> sSeekFastDirectOverflowIndex;
static std::vector<SeekFastTileScore> sSeekFastTilePool;
static std::vector<INT16> sSeekFastWalkMask;

void InitAIFastActorStats(SOLDIERTYPE *pActor, AIFastActorStats *pOut)
{
	if (!pActor || !pOut)
	{
		return;
	}
	pOut->usGunRangeCells = max((UINT16)100, (UINT16)(AIGunRange(pActor) * CELL_X_SIZE));
	FLOAT fScope = AIGunScopeMagFactor(pActor);
	pOut->fScopeMagFactor = (fScope > 0.01f) ? fScope : 1.0f;
	INT16 sBase = EffectiveMarksmanship(pActor);
	sBase += GetMoraleModifier(pActor);
	sBase -= GetSkillCheckPenaltyForFatigue(pActor, sBase);
	sBase += NUM_SKILL_TRAITS(pActor, SNIPER_NT) * 10;
	pOut->sBaseCTH = sBase;
	pOut->sLastTarget = pActor->sLastTarget;
	pOut->bActorLevel = pActor->pathing.bLevel;
	for (INT32 iLight = 0; iLight < 16; iLight++)
	{
		pOut->sVisByLight[iLight] = -1;
		pOut->sMaxVisByLight[iLight] = -1;
	}
}

INT16 GetAIFastVisDist(SOLDIERTYPE *pActor, AIFastActorStats *pStats, INT32 sTile, INT8 bLevel, BOOLEAN fMax)
{
	if (!pActor || !pStats)
	{
		return 0;
	}
	INT8 bLight = LightTrueLevel(sTile, bLevel);
	if (bLight < 0) bLight = 0;
	else if (bLight > 15) bLight = 15;

	INT16 *pSlot = fMax ? &pStats->sMaxVisByLight[bLight] : &pStats->sVisByLight[bLight];
	if (*pSlot < 0)
	{
		*pSlot = fMax ? AIMaxDistanceVisible(pActor, sTile, bLevel) : AIDistanceVisible(pActor, sTile, bLevel);
	}
	return *pSlot;
}

UINT8 EstimateAIFastCTH(
	const AIFastActorStats *pAttacker, INT32 sFrom, INT32 sTo, INT8 bTargetLevel,
	INT16 sDistance, INT16 sDistanceVisible)
{
	if (!pAttacker)
	{
		return 1;
	}
	INT32 iRange = GetRangeInCellCoordsFromGridNoDiff(sFrom, sTo);
	UINT16 usSightDistance = (UINT16)((FLOAT)sDistance / pAttacker->fScopeMagFactor);
	INT16 sCTH = pAttacker->sBaseCTH;

	if (sTo == pAttacker->sLastTarget)
	{
		sCTH += AIM_BONUS_SAME_TARGET;
	}
	if (pAttacker->bActorLevel > bTargetLevel)
	{
		sCTH += 10;
	}
	else if (bTargetLevel > pAttacker->bActorLevel)
	{
		sCTH -= 10;
	}

	sCTH -= (INT16)(gGameExternalOptions.dBaseTilePenalty * ((INT32)usSightDistance - NORMAL_RANGE));

	if (iRange > (INT32)gGameExternalOptions.usNormalRange)
	{
		sCTH -= (INT16)min(100, (iRange - (INT32)gGameExternalOptions.usNormalRange) / CELL_X_SIZE);
	}
	if (iRange > (INT32)pAttacker->usGunRangeCells)
	{
		sCTH -= (INT16)min(50, 2 * (iRange - (INT32)pAttacker->usGunRangeCells) / CELL_X_SIZE);
		sCTH = (INT16)((INT32)sCTH * (INT32)pAttacker->usGunRangeCells * (INT32)pAttacker->usGunRangeCells / max(1, iRange * iRange));
	}
	if (sDistance > sDistanceVisible && sDistanceVisible > 0)
	{
		sCTH -= (INT16)min(gGameExternalOptions.iPenaltyShootUnSeen, gGameExternalOptions.iPenaltyShootUnSeen * (sDistance - sDistanceVisible) / sDistanceVisible);
	}

	if (sCTH < 1) sCTH = 1;
	else if (sCTH > 100) sCTH = 100;
	return (UINT8)sCTH;
}

BOOLEAN FastLOS25DCheck(
	INT32 sStartGridNo, INT8 bStartLevel, UINT8 ubStartStance,
	INT32 sEndGridNo, INT8 bEndLevel, UINT8 ubEndStance,
	INT32 iMaxDistTiles, BOOLEAN fThermal)
{
	return FastLOS25D(sStartGridNo, bStartLevel, ubStartStance, sEndGridNo, bEndLevel, ubEndStance, iMaxDistTiles, fThermal);
}

static UINT8 CalcSeekFastPairScoreFromLOS(
	const AIFastActorStats &attacker, INT32 sFrom, INT8 bFromLevel, BOOLEAN fAttackerMelee, INT32 iAttackerMaxRange,
	INT32 sTo, INT8 bToLevel, INT16 sDist, INT16 sVisLimit, INT16 sMaxVisLimit,
	BOOLEAN fHasSight, BOOLEAN fPeekCheck, BOOLEAN *pfCanEngage)
{
	if (pfCanEngage != NULL)
	{
		*pfCanEngage = FALSE;
	}

	UINT8 ubCTGT = 0;
	UINT8 ubCTH = 0;

	if (fAttackerMelee)
	{
		if (sDist < TACTICAL_RANGE / 2)
		{
			ubCTGT = (UINT8)(100 - 150 * sDist / TACTICAL_RANGE);
		}
		else
		{
			INT32 iDenom = 16 * max(1, (INT32)sDist * (INT32)sDist);
			ubCTGT = (UINT8)(100 * TACTICAL_RANGE * TACTICAL_RANGE / iDenom);
		}
		ubCTH = 100;

		if (pfCanEngage != NULL && sDist <= TACTICAL_RANGE / 2 && fHasSight)
		{
			*pfCanEngage = TRUE;
		}
	}
	else
	{
		if (sDist > iAttackerMaxRange)
		{
			return 0;
		}
		if (fPeekCheck && !fHasSight)
		{
			return 0;
		}

		if (fHasSight)
		{
			ubCTGT = AnyCoverFromSpot(sTo, bToLevel, sFrom, bFromLevel) ? 55 : 95;
		}
		if (pfCanEngage != NULL && ubCTGT > 0)
		{
			*pfCanEngage = TRUE;
		}

		ubCTH = EstimateAIFastCTH(&attacker, sFrom, sTo, bToLevel, sDist, sMaxVisLimit);

		if (!fPeekCheck && sDist < TACTICAL_RANGE)
		{
			INT32 iCloseFloor = 50 - 50 * (INT32)sDist * (INT32)sDist / (TACTICAL_RANGE * TACTICAL_RANGE);
			if (iCloseFloor > (INT32)ubCTGT)
			{
				ubCTGT = (UINT8)iCloseFloor;
			}
		}
	}

	if (!fHasSight)
	{
		ubCTH = ubCTH / 4;
	}

	return (UINT8)((UINT32)ubCTGT * (UINT32)ubCTH / 100);
}

static void ResetSeekEvalContext(void)
{
	sfSeekContextReady = FALSE;
	sfSeekEnhanced = FALSE;
	sfSeekMyMelee = FALSE;
	sfSeekMyMobile = FALSE;
	siSeekMyMaxRange = 0;
	sfSeekHasImpairedOpponent = FALSE;
	siSeekBoxWidth = 0;
	sSpotDangerCache.Clear();
	sSpotValueCache.Clear();
	sEnemyCanAttackCache.Clear();
	sSeekDirectFlatIndex.clear();
	sSeekDirectOverflowIndex.clear();
	sSeekDirectScorePool.clear();
	sSeekFastDirectFlatIndex.clear();
	sSeekFastDirectOverflowIndex.clear();
	sSeekFastTilePool.clear();
	sSeekFastWalkMask.clear();
}

static BOOLEAN IsSafeSeekPeekStep(SOLDIERTYPE *pActor, INT32 sFrom, UINT8 ubDir, INT32 sTo, INT8 bLevel)
{
	if (sTo == sFrom || TileIsOutOfBounds(sTo))
	{
		return FALSE;
	}

	UINT8 ubMovementCost = gubWorldMovementCosts[sTo][ubDir][bLevel];
	if (ubMovementCost >= TRAVELCOST_BLOCKED || IS_TRAVELCOST_CLOSED_DOOR(ubMovementCost))
	{
		return FALSE;
	}

	if (bLevel > 0 && !FlatRoofAboveGridNo(sTo))
	{
		return FALSE;
	}

	if (DeepWater(sTo, bLevel) || InGasAtLevel(pActor, sTo, bLevel) || InFire(sTo, bLevel))
	{
		return FALSE;
	}

	if (!NewOKDestination(pActor, sTo, FALSE, bLevel))
	{
		return FALSE;
	}

	return TRUE;
}

static UINT8 GetWalkableSeekPeekMask(SOLDIERTYPE *pActor, INT32 sSpot, INT8 bLevel)
{
	UINT8 ubMask = 0;

	for (UINT8 ubDir = 0; ubDir < NUM_WORLD_DIRECTIONS; ubDir++)
	{
		INT32 sAdj = NewGridNo(sSpot, DirectionInc(ubDir));
		if (IsSafeSeekPeekStep(pActor, sSpot, ubDir, sAdj, bLevel))
		{
			ubMask |= (UINT8)(1u << ubDir);
		}
	}

	return ubMask;
}

static BOOLEAN IsSeekPeekDirection(UINT8 ubDir, UINT8 ubBaseDir)
{
	return (ubDir == gOneCDirection[ubBaseDir] ||
		ubDir == gTwoCDirection[ubBaseDir] ||
		ubDir == gOneCCDirection[ubBaseDir] ||
		ubDir == gTwoCCDirection[ubBaseDir]) ? TRUE : FALSE;
}

static UINT8 BlendSeekPeek(UINT8 ubDirect, UINT8 ubBestPeek)
{
	if (ubBestPeek <= ubDirect)
	{
		return ubDirect;
	}

	return (UINT8)(((UINT32)2 * (UINT32)ubBestPeek + (UINT32)ubDirect) / 3);
}

static UINT8 BlendSeekAmbush(UINT8 ubDirect, UINT8 ubBestEnemyPeek)
{
	if (ubBestEnemyPeek <= ubDirect)
	{
		return ubDirect;
	}

	return (UINT8)(((UINT32)ubBestEnemyPeek + (UINT32)ubDirect) / 2);
}

static UINT8 ApplySeekFriendDanger(UINT8 ubDanger, UINT32 uiFriendSupport)
{
	if (ubDanger == 0 || uiFriendSupport == 0)
	{
		return ubDanger;
	}

	UINT32 uiScale = 10000 / (100 + uiFriendSupport);
	if (uiScale < SEEK_DANGER_SUPPORT_FLOOR_PCT)
	{
		uiScale = SEEK_DANGER_SUPPORT_FLOOR_PCT;
	}

	return (UINT8)(((UINT32)ubDanger * uiScale + 50) / 100);
}

static UINT8 ApplySeekFriendValue(UINT8 ubValue, UINT32 uiFriendSupport)
{
	if (ubValue == 0 || uiFriendSupport == 0)
	{
		return ubValue;
	}

	UINT32 uiBonusPct = min((UINT32)SEEK_VALUE_SUPPORT_MAX_BONUS_PCT, uiFriendSupport / 6);
	UINT32 uiScaled = ((UINT32)ubValue * (100 + uiBonusPct) + 50) / 100;
	return (UINT8)min((UINT32)100, uiScaled);
}

static UINT32 CalcSeekFlankMultiplierPct(UINT8 ubFriendDirMask, UINT8 ubMyDir)
{
	if (ubFriendDirMask == 0 || ubMyDir >= NUM_WORLD_DIRECTIONS)
	{
		return 100;
	}

	UINT8 ubMinDist = 4;
	for (UINT8 ubDir = 0; ubDir < NUM_WORLD_DIRECTIONS; ubDir++)
	{
		if (!(ubFriendDirMask & (UINT8)(1u << ubDir)))
		{
			continue;
		}

		INT32 iDiff = abs((INT32)ubMyDir - (INT32)ubDir);
		if (iDiff > 4)
		{
			iDiff = 8 - iDiff;
		}
		if ((UINT8)iDiff < ubMinDist)
		{
			ubMinDist = (UINT8)iDiff;
		}
	}

	// d=0 same dir (-10%), d=1 45 deg (+25%), d=2 90 deg (+50%), d=3 135 deg (+65%), d=4 180 deg (+75%)
	static const UINT32 suiFlankPctTable[5] = { 90, 125, 150, 165, 175 };
	return suiFlankPctTable[ubMinDist];
}

static UINT8 CalcSeekPairScore(
	SOLDIERTYPE *pAttacker, INT32 sFrom, INT8 bFromLevel, BOOLEAN fAttackerMelee, INT32 iAttackerMaxRange,
	SOLDIERTYPE *pTarget, INT32 sTo, INT8 bToLevel, BOOLEAN fPeekCheck, BOOLEAN *pfHadSight, BOOLEAN *pfCanEngage = NULL, BOOLEAN fForceFast25D = FALSE)
{
	if (pfHadSight != NULL)
	{
		*pfHadSight = FALSE;
	}
	if (pfCanEngage != NULL)
	{
		*pfCanEngage = FALSE;
	}

	INT32 sNewDistance = PythSpacesAway(sFrom, sTo);
	UINT8 ubCTGT = 0;
	UINT8 ubCTH = 0;
	INT32 iSight = 0;

	if (fAttackerMelee)
	{
		if (sNewDistance < TACTICAL_RANGE / 2)
		{
			ubCTGT = (UINT8)(100 - 150 * sNewDistance / TACTICAL_RANGE);
		}
		else
		{
			INT32 iDenom = 16 * max(1, sNewDistance * sNewDistance);
			ubCTGT = (UINT8)(100 * TACTICAL_RANGE * TACTICAL_RANGE / iDenom);
		}
		ubCTH = 100;

		INT32 iVisibleLimit = AIDistanceVisible(pAttacker, sTo, bToLevel);
		if (sNewDistance <= iVisibleLimit)
		{
			// sevenfm_AI: use fast 2.5D tile-step LOS in real-time or Pass 1 seek screening
			if (!gfTurnBasedAI || fForceFast25D)
				iSight = FastLOS25D(sFrom, bFromLevel, ANIM_STAND, sTo, bToLevel, ANIM_STAND, iVisibleLimit, FALSE) ? 1 : 0;
			else
				iSight = LOS_SoldierPos(pAttacker, sFrom, bFromLevel, ANIM_STAND, pTarget, sTo, bToLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS);
		}

		if (pfCanEngage != NULL && sNewDistance <= TACTICAL_RANGE / 2 && iSight > 0)
		{
			*pfCanEngage = TRUE;
		}
	}
	else
	{
		if (sNewDistance > iAttackerMaxRange)
		{
			return 0;
		}

		INT32 iVisibleLimit = AIDistanceVisible(pAttacker, sTo, bToLevel);
		if (sNewDistance <= iVisibleLimit)
		{
			// sevenfm_AI: use fast 2.5D tile-step LOS in real-time or Pass 1 seek screening
			if (!gfTurnBasedAI || fForceFast25D)
				iSight = FastLOS25D(sFrom, bFromLevel, ANIM_STAND, sTo, bToLevel, ANIM_STAND, iVisibleLimit, FALSE) ? 1 : 0;
			else
				iSight = LOS_SoldierPos(pAttacker, sFrom, bFromLevel, ANIM_STAND, pTarget, sTo, bToLevel, ANIM_STAND, LOS_NORMAL, CALC_FROM_ALL_DIRS);
		}

		// On peek checks, require LOS to skip blocked-wall CTGT raycasts
		if (fPeekCheck && iSight == 0)
		{
			return 0;
		}

		// sevenfm_AI: in real-time or Pass 1 seek screening replace 3D CTGT raycast with 2.5D LOS + local cover heuristic
		if (!gfTurnBasedAI || fForceFast25D)
		{
			if (iSight > 0)
			{
				ubCTGT = AnyCoverFromSpot(sTo, bToLevel, sFrom, bFromLevel) ? 55 : 95;
			}
			else
			{
				ubCTGT = 0;
			}
		}
		else
		{
			ubCTGT = CTGT(pAttacker, sFrom, bFromLevel, ANIM_STAND, sTo, bToLevel, 1, pTarget->ubID);
		}
		if (pfCanEngage != NULL && ubCTGT > 0)
		{
			*pfCanEngage = TRUE;
		}

		ubCTH = AIEstimateCTH(pAttacker, pTarget, sFrom, sTo, FALSE);

		// Take into account close distance attack (skip blind close-range floor on peek checks)
		if (!fPeekCheck && sNewDistance < TACTICAL_RANGE)
		{
			INT32 iCloseFloor = 50 - 50 * sNewDistance * sNewDistance / (TACTICAL_RANGE * TACTICAL_RANGE);
			if (iCloseFloor > (INT32)ubCTGT)
			{
				ubCTGT = (UINT8)iCloseFloor;
			}
		}
	}

	if (pfHadSight != NULL && iSight > 0)
	{
		*pfHadSight = TRUE;
	}

	if (iSight == 0)
	{
		ubCTH = ubCTH / 4;
	}

	return (UINT8)((UINT32)ubCTGT * (UINT32)ubCTH / 100);
}

static void EnsureSeekEvalContext(SOLDIERTYPE *pSoldier)
{
	EnsureCoverOpponentsCache(pSoldier);

	if (sfSeekContextReady)
	{
		return;
	}

	sfSeekContextReady = TRUE;

	UINT8 ubCombatants = gfTurnBasedAI ? CountNotNeutral() : 255;
	sfSeekEnhanced = (gfTurnBasedAI && ubCombatants <= SEEK_ENHANCED_MAX_COMBATANTS) ? TRUE : FALSE;

	BOOLEAN fMyHasGun = AICheckHasGun(pSoldier);
	sfSeekMyMelee = (!fMyHasGun) ? TRUE : FALSE;
	sfSeekMyMobile = (pSoldier->aiData.bOrders != STATIONARY && !pSoldier->IsZombie()) ? TRUE : FALSE;
	siSeekMyMaxRange = fMyHasGun ? max((INT32)AIGunRange(pSoldier) + TACTICAL_RANGE / 4, (INT32)TACTICAL_RANGE) : (TACTICAL_RANGE / 2);
	sfSeekHasImpairedOpponent = FALSE;
	// sevenfm_AI: precompute soldier's Pass 1 CTH/vision constants once per decision
	InitAIFastActorStats(pSoldier, &sSeekFastMyStats);

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];

		sfSeekOppValid[uiIdx] = (pOpponent != NULL && !pOpponent->IsEmptyVehicle()) ? TRUE : FALSE;
		sfSeekOppMelee[uiIdx] = TRUE;
		sfSeekOppMobile[uiIdx] = FALSE;
		siSeekOppMaxRange[uiIdx] = TACTICAL_RANGE / 2;
		subSeekOppSafeAdjMask[uiIdx] = 0;
		suiSeekFriendSupport[uiIdx] = 0;
		subSeekFriendDirMask[uiIdx] = 0;
		subSeekOppThreatPct[uiIdx] = 0;

		if (!sfSeekOppValid[uiIdx])
		{
			continue;
		}

		// sevenfm_AI: scale opponent threat by unconscious/cowering/suppression shock/wounds
		UINT32 uiThreatPct = 100;
		if (pOpponent->IsUnconscious())
		{
			uiThreatPct = 0;
		}
		else
		{
			if (pOpponent->IsCowering())
			{
				uiThreatPct = uiThreatPct * 25 / 100;
			}

			INT32 iShock = (INT32)pOpponent->ShockLevelPercent() + (INT32)pOpponent->aiData.bWoundShock;
			if (iShock > 0)
			{
				uiThreatPct = uiThreatPct * 100 / (100 + (UINT32)iShock);
			}

			if (pOpponent->stats.bLifeMax > 0 && pOpponent->stats.bLife * 4 < pOpponent->stats.bLifeMax * 3)
			{
				INT32 iThreeQuarterLife = max(1, (INT32)pOpponent->stats.bLifeMax * 3 / 4);
				uiThreatPct = uiThreatPct * (UINT32)max(0, (INT32)pOpponent->stats.bLife) / (UINT32)iThreeQuarterLife;
			}
		}
		subSeekOppThreatPct[uiIdx] = (UINT8)min((UINT32)100, uiThreatPct);
		if (subSeekOppThreatPct[uiIdx] <= 50)
		{
			sfSeekHasImpairedOpponent = TRUE;
		}

		BOOLEAN fHisHasGun = AICheckHasGun(pOpponent);
		sfSeekOppMelee[uiIdx] = (pOpponent->IsZombie() || !fHisHasGun) ? TRUE : FALSE;
		siSeekOppMaxRange[uiIdx] = fHisHasGun ? max((INT32)AIGunRange(pOpponent) + TACTICAL_RANGE / 4, (INT32)TACTICAL_RANGE) : (TACTICAL_RANGE / 2);
		// sevenfm_AI: precompute opponent's Pass 1 CTH/vision constants and soldier's vision limit toward fixed opponent tile
		InitAIFastActorStats(pOpponent, &sSeekFastOppStats[uiIdx]);
		sSeekFastMyVisToOpp[uiIdx] = GetAIFastVisDist(pSoldier, &sSeekFastMyStats, opp.sThreatLoc, opp.bThreatLevel, FALSE);
		sSeekFastMyMaxVisToOpp[uiIdx] = GetAIFastVisDist(pSoldier, &sSeekFastMyStats, opp.sThreatLoc, opp.bThreatLevel, TRUE);

		if (sfSeekEnhanced && !sfSeekOppMelee[uiIdx])
		{
			BOOLEAN fHisInHazard = (DeepWater(opp.sThreatLoc, opp.bThreatLevel) ||
				InGasAtLevel(pOpponent, opp.sThreatLoc, opp.bThreatLevel) ||
				InFire(opp.sThreatLoc, opp.bThreatLevel)) ? TRUE : FALSE;

			sfSeekOppMobile[uiIdx] = (!pOpponent->IsCowering() && !pOpponent->IsUnconscious() && !fHisInHazard) ? TRUE : FALSE;

			if (sfSeekOppMobile[uiIdx])
			{
				for (UINT8 ubAdj = 0; ubAdj < opp.ubAdjCount; ubAdj++)
				{
					if (IsSafeSeekPeekStep(pOpponent, opp.sThreatLoc, opp.ubAdjDir[ubAdj], opp.sAdjGridNo[ubAdj], opp.bThreatLevel))
					{
						subSeekOppSafeAdjMask[uiIdx] |= (UINT8)(1u << ubAdj);
					}
				}
			}
		}
	}

	UINT32 uiMaxFriendSupport = 0;
	if (sfSeekEnhanced && suiCoverOpponentCount > 0)
	{
		for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
		{
			SOLDIERTYPE *pFriend = MercSlots[uiLoop];
			if (!pFriend ||
				pFriend == pSoldier ||
				!pFriend->bActive ||
				!pFriend->bInSector ||
				pFriend->stats.bLife < OKLIFE ||
				pFriend->bSide != pSoldier->bSide ||
				pFriend->IsCowering() ||
				pFriend->IsUnconscious() ||
				pFriend->IsEmptyVehicle() ||
				pFriend->IsZombie() ||
				TileIsOutOfBounds(pFriend->sGridNo))
			{
				continue;
			}

			BOOLEAN fFriendHasGun = AICheckHasGun(pFriend);
			INT32 iFriendMaxRange = fFriendHasGun ? max((INT32)AIGunRange(pFriend) + TACTICAL_RANGE / 4, (INT32)TACTICAL_RANGE) : (TACTICAL_RANGE / 2);
			BOOLEAN fFriendInHazard = (DeepWater(pFriend->sGridNo, pFriend->pathing.bLevel) ||
				InGasAtLevel(pFriend, pFriend->sGridNo, pFriend->pathing.bLevel) ||
				InFire(pFriend->sGridNo, pFriend->pathing.bLevel)) ? TRUE : FALSE;
			BOOLEAN fFriendCanPeek = (fFriendHasGun && pFriend->aiData.bOrders != STATIONARY && !fFriendInHazard) ? TRUE : FALSE;

			BOOLEAN fFriendMaskReady = FALSE;
			UINT8 ubFriendWalkMask = 0;

			for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
			{
				if (!sfSeekOppValid[uiIdx])
				{
					continue;
				}

				const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
				UINT8 ubFriendDir = AIDirection(opp.sThreatLoc, pFriend->sGridNo);
				BOOLEAN fNeedFriendDir = (ubFriendDir < NUM_WORLD_DIRECTIONS &&
					(subSeekFriendDirMask[uiIdx] & (UINT8)(1u << ubFriendDir)) == 0) ? TRUE : FALSE;
				if (suiSeekFriendSupport[uiIdx] >= SEEK_FRIEND_SUPPORT_CAP && !fNeedFriendDir)
				{
					continue;
				}

				if (Knowledge(pFriend, opp.ubOpponentID) == NOT_HEARD_OR_SEEN)
				{
					continue;
				}

				INT32 sDist = PythSpacesAway(pFriend->sGridNo, opp.sThreatLoc);
				if (sDist > iFriendMaxRange + (fFriendCanPeek ? 1 : 0))
				{
					continue;
				}

				SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
				BOOLEAN fFriendDirectEngage = FALSE;
				UINT8 ubDirect = (sDist <= iFriendMaxRange) ? CalcSeekPairScore(
					pFriend, pFriend->sGridNo, pFriend->pathing.bLevel, !fFriendHasGun, iFriendMaxRange,
					pOpponent, opp.sThreatLoc, opp.bThreatLevel, FALSE, NULL, &fFriendDirectEngage) : 0;
				UINT8 ubEff = ubDirect;
				BOOLEAN fFriendPeekEngage = FALSE;

				if (fFriendCanPeek && ubDirect < SEEK_PEEK_SKIP_DIRECT_THRESHOLD)
				{
					if (!fFriendMaskReady)
					{
						ubFriendWalkMask = GetWalkableSeekPeekMask(pFriend, pFriend->sGridNo, pFriend->pathing.bLevel);
						fFriendMaskReady = TRUE;
					}

					if (ubFriendWalkMask != 0)
					{
						UINT8 ubDirToOpp = AIDirection(pFriend->sGridNo, opp.sThreatLoc);
						UINT8 ubPeekDirs[4] = {
							gOneCDirection[ubDirToOpp],
							gTwoCDirection[ubDirToOpp],
							gOneCCDirection[ubDirToOpp],
							gTwoCCDirection[ubDirToOpp]
						};
						UINT8 ubBestPeek = ubDirect;

						for (UINT8 ubLoopDir = 0; ubLoopDir < 4; ubLoopDir++)
						{
							UINT8 ubDir = ubPeekDirs[ubLoopDir];
							if (!(ubFriendWalkMask & (UINT8)(1u << ubDir)))
							{
								continue;
							}

							INT32 sFriendPeek = NewGridNo(pFriend->sGridNo, DirectionInc(ubDir));
							if (sFriendPeek == opp.sThreatLoc && pFriend->pathing.bLevel == opp.bThreatLevel)
							{
								continue;
							}

							BOOLEAN fPeekCanEngage = FALSE;
							UINT8 ubPeek = CalcSeekPairScore(
								pFriend, sFriendPeek, pFriend->pathing.bLevel, FALSE, iFriendMaxRange,
								pOpponent, opp.sThreatLoc, opp.bThreatLevel, TRUE, NULL, &fPeekCanEngage);
							if (ubPeek > ubBestPeek)
							{
								ubBestPeek = ubPeek;
								if (fPeekCanEngage)
								{
									fFriendPeekEngage = TRUE;
								}
								if (ubBestPeek >= SEEK_PEEK_EARLY_EXIT_THRESHOLD)
								{
									break;
								}
							}
						}

						ubEff = BlendSeekPeek(ubDirect, ubBestPeek);
					}
				}

				if (ubEff > 0)
				{
					suiSeekFriendSupport[uiIdx] = min((UINT32)SEEK_FRIEND_SUPPORT_CAP, suiSeekFriendSupport[uiIdx] + (UINT32)ubEff);
					if (suiSeekFriendSupport[uiIdx] > uiMaxFriendSupport)
					{
						uiMaxFriendSupport = suiSeekFriendSupport[uiIdx];
					}

					if ((fFriendDirectEngage || fFriendPeekEngage) &&
						ubEff >= SEEK_FLANK_MIN_SCORE &&
						ubFriendDir < NUM_WORLD_DIRECTIONS)
					{
						subSeekFriendDirMask[uiIdx] |= (UINT8)(1u << ubFriendDir);
					}
				}
			}
		}
	}

	sSeekDirectOverflowIndex.clear();
	sSeekDirectScorePool.clear();
	sSeekFastDirectOverflowIndex.clear();
	sSeekFastTilePool.clear();
	if (suiCoverOpponentCount > 0 && !TileIsOutOfBounds(pSoldier->sGridNo))
	{
		siSeekBoxCenterX = pSoldier->sGridNo % MAXCOL;
		siSeekBoxCenterY = pSoldier->sGridNo / MAXCOL;
		siSeekBoxRadius = TACTICAL_RANGE + 2;
		siSeekBoxWidth = 2 * siSeekBoxRadius + 1;
		size_t uiBoxCells = (size_t)(siSeekBoxWidth * siSeekBoxWidth * 2);
		sSeekDirectFlatIndex.assign(uiBoxCells, -1);
		sSeekDirectScorePool.reserve((size_t)256 * (size_t)suiCoverOpponentCount);
		sSeekFastDirectFlatIndex.assign(uiBoxCells, -1);
		sSeekFastTilePool.reserve((size_t)1024 * (size_t)suiCoverOpponentCount);
		sSeekFastWalkMask.assign(uiBoxCells, -1);
	}
	else
	{
		siSeekBoxWidth = 0;
		sSeekDirectFlatIndex.clear();
		sSeekFastDirectFlatIndex.clear();
		sSeekFastWalkMask.clear();
	}

	DebugAI(AI_MSG_INFO, pSoldier, String("SeekEvalContext: enhanced %d combatants %d opponents %u maxFriendSupport %u",
		(INT32)sfSeekEnhanced, (INT32)ubCombatants, suiCoverOpponentCount, uiMaxFriendSupport));
}

static UINT32 GetMyDirectAttackScoresOffset(SOLDIERTYPE *pSoldier, INT32 sTile, INT8 bLevel)
{
	INT32 iFlatIdx = -1;
	if (siSeekBoxWidth > 0 && !TileIsOutOfBounds(sTile) && (bLevel == 0 || bLevel == 1))
	{
		INT32 iDX = (sTile % MAXCOL) - siSeekBoxCenterX + siSeekBoxRadius;
		INT32 iDY = (sTile / MAXCOL) - siSeekBoxCenterY + siSeekBoxRadius;
		if (iDX >= 0 && iDX < siSeekBoxWidth && iDY >= 0 && iDY < siSeekBoxWidth)
		{
			iFlatIdx = ((INT32)bLevel * siSeekBoxWidth + iDY) * siSeekBoxWidth + iDX;
			if (sSeekDirectFlatIndex[(size_t)iFlatIdx] >= 0)
			{
				return (UINT32)sSeekDirectFlatIndex[(size_t)iFlatIdx];
			}
		}
	}

	std::pair<INT32, INT8> tileKey(sTile, bLevel);
	if (iFlatIdx < 0)
	{
		std::map<std::pair<INT32, INT8>, INT32>::iterator iter = sSeekDirectOverflowIndex.find(tileKey);
		if (iter != sSeekDirectOverflowIndex.end())
		{
			return (UINT32)iter->second;
		}
	}

	UINT32 uiBaseOffset = (UINT32)sSeekDirectScorePool.size();
	sSeekDirectScorePool.resize((size_t)uiBaseOffset + (size_t)suiCoverOpponentCount, 0);

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		if (!sfSeekOppValid[uiIdx] || subSeekOppThreatPct[uiIdx] == 0)
		{
			continue;
		}

		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		BOOLEAN fHadSight = FALSE;
		BOOLEAN fCanEngage = FALSE;
		UINT8 ubScore = CalcSeekPairScore(
			pSoldier, sTile, bLevel, sfSeekMyMelee, siSeekMyMaxRange,
			pOpponent, opp.sThreatLoc, opp.bThreatLevel, FALSE, &fHadSight, &fCanEngage);

		sSeekDirectScorePool[(size_t)(uiBaseOffset + uiIdx)] = (UINT16)((UINT16)ubScore | (fHadSight ? 0x80u : 0u) | (fCanEngage ? 0x100u : 0u));
	}

	if (iFlatIdx >= 0)
	{
		sSeekDirectFlatIndex[(size_t)iFlatIdx] = (INT32)uiBaseOffset;
	}
	else
	{
		sSeekDirectOverflowIndex[tileKey] = (INT32)uiBaseOffset;
	}

	return uiBaseOffset;
}

// sevenfm_AI: begin - side-effect-free fast 2.5D Pass 1 seek scorer using cached CTH/vision constants and single shared symmetric FastLOS25D ray per (tile, opponent)
static UINT8 GetCachedWalkableSeekPeekMaskFast(SOLDIERTYPE *pSoldier, INT32 sTile, INT8 bLevel)
{
	if (siSeekBoxWidth > 0 && !TileIsOutOfBounds(sTile) && (bLevel == 0 || bLevel == 1))
	{
		INT32 iDX = (sTile % MAXCOL) - siSeekBoxCenterX + siSeekBoxRadius;
		INT32 iDY = (sTile / MAXCOL) - siSeekBoxCenterY + siSeekBoxRadius;
		if (iDX >= 0 && iDX < siSeekBoxWidth && iDY >= 0 && iDY < siSeekBoxWidth)
		{
			size_t uiFlatIdx = (size_t)(((INT32)bLevel * siSeekBoxWidth + iDY) * siSeekBoxWidth + iDX);
			if (sSeekFastWalkMask[uiFlatIdx] >= 0)
			{
				return (UINT8)sSeekFastWalkMask[uiFlatIdx];
			}
			UINT8 ubMask = GetWalkableSeekPeekMask(pSoldier, sTile, bLevel);
			sSeekFastWalkMask[uiFlatIdx] = (INT16)ubMask;
			return ubMask;
		}
	}
	return GetWalkableSeekPeekMask(pSoldier, sTile, bLevel);
}

static UINT32 GetFastSeekTileScoresOffset(SOLDIERTYPE *pSoldier, INT32 sTile, INT8 bLevel)
{
	INT32 iFlatIdx = -1;
	if (siSeekBoxWidth > 0 && !TileIsOutOfBounds(sTile) && (bLevel == 0 || bLevel == 1))
	{
		INT32 iDX = (sTile % MAXCOL) - siSeekBoxCenterX + siSeekBoxRadius;
		INT32 iDY = (sTile / MAXCOL) - siSeekBoxCenterY + siSeekBoxRadius;
		if (iDX >= 0 && iDX < siSeekBoxWidth && iDY >= 0 && iDY < siSeekBoxWidth)
		{
			iFlatIdx = ((INT32)bLevel * siSeekBoxWidth + iDY) * siSeekBoxWidth + iDX;
			if (sSeekFastDirectFlatIndex[(size_t)iFlatIdx] >= 0)
			{
				return (UINT32)sSeekFastDirectFlatIndex[(size_t)iFlatIdx];
			}
		}
	}

	std::pair<INT32, INT8> tileKey(sTile, bLevel);
	if (iFlatIdx < 0)
	{
		std::map<std::pair<INT32, INT8>, INT32>::iterator iter = sSeekFastDirectOverflowIndex.find(tileKey);
		if (iter != sSeekFastDirectOverflowIndex.end())
		{
			return (UINT32)iter->second;
		}
	}

	UINT32 uiBaseOffset = (UINT32)sSeekFastTilePool.size();
	SeekFastTileScore emptyScore;
	emptyScore.usMyPacked = 0;
	emptyScore.ubOppPacked = 0;
	sSeekFastTilePool.resize((size_t)uiBaseOffset + (size_t)suiCoverOpponentCount, emptyScore);

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		if (!sfSeekOppValid[uiIdx] || subSeekOppThreatPct[uiIdx] == 0)
		{
			continue;
		}

		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		INT16 sDist = (INT16)PythSpacesAway(sTile, opp.sThreatLoc);

		BOOLEAN fNeedMy = (sfSeekMyMelee || sDist <= siSeekMyMaxRange) ? TRUE : FALSE;
		BOOLEAN fNeedOpp = (sfSeekOppMelee[uiIdx] || sDist <= siSeekOppMaxRange[uiIdx]) ? TRUE : FALSE;
		if (!fNeedMy && !fNeedOpp)
		{
			continue;
		}

		INT16 sMyVis = sSeekFastMyVisToOpp[uiIdx];
		INT16 sOppVis = GetAIFastVisDist(pOpponent, &sSeekFastOppStats[uiIdx], sTile, bLevel, FALSE);

		BOOLEAN fMySight = FALSE;
		BOOLEAN fOppSight = FALSE;
		INT16 sRayLimit = 0;
		if (fNeedMy && sDist <= sMyVis && sMyVis > sRayLimit)
		{
			sRayLimit = sMyVis;
		}
		if (fNeedOpp && sDist <= sOppVis && sOppVis > sRayLimit)
		{
			sRayLimit = sOppVis;
		}
		if (sRayLimit > 0)
		{
			if (FastLOS25D(sTile, bLevel, ANIM_STAND, opp.sThreatLoc, opp.bThreatLevel, ANIM_STAND, sRayLimit, FALSE))
			{
				if (fNeedMy && sDist <= sMyVis)
				{
					fMySight = TRUE;
				}
				if (fNeedOpp && sDist <= sOppVis)
				{
					fOppSight = TRUE;
				}
			}
		}

		SeekFastTileScore entry;
		entry.usMyPacked = 0;
		entry.ubOppPacked = 0;

		if (fNeedMy)
		{
			BOOLEAN fMyCanEngage = FALSE;
			UINT8 ubMyScore = CalcSeekFastPairScoreFromLOS(
				sSeekFastMyStats, sTile, bLevel, sfSeekMyMelee, siSeekMyMaxRange,
				opp.sThreatLoc, opp.bThreatLevel, sDist, sMyVis, sSeekFastMyMaxVisToOpp[uiIdx],
				fMySight, FALSE, &fMyCanEngage);
			entry.usMyPacked = (UINT16)((UINT16)ubMyScore | (fMySight ? 0x80u : 0u) | (fMyCanEngage ? 0x100u : 0u));
		}

		if (fNeedOpp)
		{
			INT16 sOppMaxVis = GetAIFastVisDist(pOpponent, &sSeekFastOppStats[uiIdx], sTile, bLevel, TRUE);
			UINT8 ubOppDanger = CalcSeekFastPairScoreFromLOS(
				sSeekFastOppStats[uiIdx], opp.sThreatLoc, opp.bThreatLevel, sfSeekOppMelee[uiIdx], siSeekOppMaxRange[uiIdx],
				sTile, bLevel, sDist, sOppVis, sOppMaxVis,
				fOppSight, FALSE, NULL);
			entry.ubOppPacked = (UINT8)((ubOppDanger & 0x7Fu) | (fOppSight ? 0x80u : 0u));
		}

		sSeekFastTilePool[(size_t)(uiBaseOffset + uiIdx)] = entry;
	}

	if (iFlatIdx >= 0)
	{
		sSeekFastDirectFlatIndex[(size_t)iFlatIdx] = (INT32)uiBaseOffset;
	}
	else
	{
		sSeekFastDirectOverflowIndex[tileKey] = (INT32)uiBaseOffset;
	}

	return uiBaseOffset;
}

BOOLEAN AnyCoverAtSpotFast25D(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	if (!pSoldier || TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	EnsureSeekEvalContext(pSoldier);

	if (TileIsOutOfBounds(sCachedClosestActiveOppSpot))
	{
		return FALSE;
	}

	if (!AnyCoverFromSpot(sSpot, bLevel, sCachedClosestActiveOppSpot, sbCachedClosestActiveOppLevel))
	{
		return FALSE;
	}

	for (UINT32 uiLoop = 0; uiLoop < suiCoverOpponentCount; uiLoop++)
	{
		if (!sCoverOpponents[uiLoop].fActiveForAnyCover)
		{
			continue;
		}

		const CoverOpponentEntry &opp = sCoverOpponents[uiLoop];
		INT16 sDistance = PythSpacesAway(opp.sThreatLoc, sSpot);
		if (sDistance > MAX_VISION_RANGE)
		{
			continue;
		}

		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		INT16 sDistanceVisible = sfSeekOppValid[uiLoop]
			? GetAIFastVisDist(pOpponent, &sSeekFastOppStats[uiLoop], sSpot, bLevel, TRUE)
			: AIMaxDistanceVisible(pOpponent, sSpot, bLevel);

		if (sDistance <= sDistanceVisible + 1 &&
			!AnyCoverFromSpot(sSpot, bLevel, opp.sThreatLoc, opp.bThreatLevel) &&
			!AnyCoverFromSpot2(sSpot, bLevel, opp.sThreatLoc, opp.bThreatLevel))
		{
			UINT8 ubThreatDir = AIDirection(sSpot, opp.sThreatLoc);
			BOOLEAN fSideExposed = (sDistance < TACTICAL_RANGE ||
				opp.fSniperOrMarksman ||
				(!AnyCoverFromDirection(sSpot, bLevel, gOneCDirection[ubThreatDir]) &&
				!AnyCoverFromDirection(sSpot, bLevel, gOneCCDirection[ubThreatDir])));
			BOOLEAN fDaySight = FALSE;

			if (!fSideExposed)
			{
				fDaySight = FastLOS25D(opp.sThreatLoc, opp.bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, DAY_VISION_RANGE, FALSE);
				fSideExposed = fDaySight;
			}

			if (fSideExposed &&
				((fDaySight && sDistanceVisible >= DAY_VISION_RANGE) ||
				FastLOS25D(opp.sThreatLoc, opp.bThreatLevel, ANIM_STAND, sSpot, bLevel, ANIM_PRONE, sDistanceVisible, FALSE)))
			{
				return FALSE;
			}
		}
	}

	return TRUE;
}

BOOLEAN SightCoverAtSpotFast25D(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel, UINT8 ubStance, BOOLEAN fUnlimited)
{
	if (!pSoldier || TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	EnsureSeekEvalContext(pSoldier);

	for (UINT32 uiLoop = 0; uiLoop < suiCoverOpponentCount; uiLoop++)
	{
		const CoverOpponentEntry &opp = sCoverOpponents[uiLoop];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		INT16 sDistance = PythSpacesAway(opp.sThreatLoc, sSpot);

		if (fUnlimited)
		{
			if (FastLOS25D(opp.sThreatLoc, opp.bThreatLevel, ANIM_STAND, sSpot, bLevel, ubStance, NO_DISTANCE_LIMIT, FALSE))
			{
				return FALSE;
			}
		}
		else
		{
			INT16 sMaxVis = sfSeekOppValid[uiLoop]
				? GetAIFastVisDist(pOpponent, &sSeekFastOppStats[uiLoop], sSpot, bLevel, TRUE)
				: AIMaxDistanceVisible(pOpponent, sSpot, bLevel);
			if (sDistance <= sMaxVis)
			{
				INT16 sVis = sfSeekOppValid[uiLoop]
					? GetAIFastVisDist(pOpponent, &sSeekFastOppStats[uiLoop], sSpot, bLevel, FALSE)
					: AIDistanceVisible(pOpponent, sSpot, bLevel);
				if (FastLOS25D(opp.sThreatLoc, opp.bThreatLevel, ANIM_STAND, sSpot, bLevel, ubStance, sVis, FALSE))
				{
					return FALSE;
				}
			}
		}
	}

	return TRUE;
}

void CalcSeekSpotFast25D(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel, UINT8 *pubOutDanger, UINT16 *pusOutValue, BOOLEAN *pfOutSightCover)
{
	if (pubOutDanger) *pubOutDanger = 0;
	if (pusOutValue) *pusOutValue = 0;
	if (pfOutSightCover) *pfOutSightCover = TRUE;

	if (!pSoldier || TileIsOutOfBounds(sSpot))
	{
		return;
	}

	EnsureSeekEvalContext(pSoldier);

	if (suiCoverOpponentCount == 0)
	{
		return;
	}

	// Single shared 2.5D tile evaluation computes both opponent danger and soldier direct attack value per opponent
	UINT32 uiSpotOffset = GetFastSeekTileScoresOffset(pSoldier, sSpot, bLevel);

	// 1) Combine precomputed fast 2.5D direct danger + sight-cover status
	UINT8 ubTotalDanger = 0;
	BOOLEAN fAnyOppStandSight = FALSE;
	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		if (!sfSeekOppValid[uiIdx] || subSeekOppThreatPct[uiIdx] == 0)
		{
			continue;
		}

		UINT8 ubOppPacked = sSeekFastTilePool[(size_t)(uiSpotOffset + uiIdx)].ubOppPacked;
		if ((ubOppPacked & 0x80u) != 0)
		{
			fAnyOppStandSight = TRUE;
		}

		UINT8 ubDanger = (UINT8)(ubOppPacked & 0x7Fu);
		if (ubDanger == 0)
		{
			continue;
		}

		if (subSeekOppThreatPct[uiIdx] < 100)
		{
			ubDanger = (UINT8)(((UINT32)ubDanger * (UINT32)subSeekOppThreatPct[uiIdx] + 50) / 100);
		}
		if (sfSeekEnhanced)
		{
			ubDanger = ApplySeekFriendDanger(ubDanger, suiSeekFriendSupport[uiIdx]);
		}

		ubTotalDanger += (UINT8)((100 - ubTotalDanger) * ubDanger / 100);
		if (ubTotalDanger >= 100)
		{
			ubTotalDanger = 100;
			if (fAnyOppStandSight)
			{
				break;
			}
		}
	}

	if (pubOutDanger) *pubOutDanger = min((UINT8)100, ubTotalDanger);
	if (pfOutSightCover) *pfOutSightCover = fAnyOppStandSight ? FALSE : TRUE;

	// 2) Combine fast 2.5D attack value + O(1) memoized soldier 1-step corner peeks + fast blind-corner ambush + flanking/friend multipliers
	BOOLEAN fMyWalkMaskReady = FALSE;
	UINT8 ubMyWalkMask = 0;
	UINT8 ubTotalValue = 0;
	UINT32 uiFlankWeightSum = 0;
	UINT32 uiFlankWeightedPctSum = 0;

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		if (!sfSeekOppValid[uiIdx] || subSeekOppThreatPct[uiIdx] == 0)
		{
			continue;
		}

		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		INT32 sThreatLoc = opp.sThreatLoc;
		INT8 bThreatLevel = opp.bThreatLevel;

		UINT16 usRawDirect = sSeekFastTilePool[(size_t)(uiSpotOffset + uiIdx)].usMyPacked;
		UINT8 ubDirect = (UINT8)(usRawDirect & 0x7Fu);
		BOOLEAN fMyCanEngage = ((usRawDirect & 0x100u) != 0) ? TRUE : FALSE;
		UINT8 ubValue = ubDirect;

		if (sfSeekEnhanced && !sfSeekMyMelee && ubDirect < SEEK_PEEK_SKIP_DIRECT_THRESHOLD)
		{
			INT32 sDist = PythSpacesAway(sSpot, sThreatLoc);
			if (sDist <= siSeekMyMaxRange + 1)
			{
				if (sfSeekMyMobile)
				{
					if (!fMyWalkMaskReady)
					{
						ubMyWalkMask = GetCachedWalkableSeekPeekMaskFast(pSoldier, sSpot, bLevel);
						fMyWalkMaskReady = TRUE;
					}

					if (ubMyWalkMask != 0)
					{
						UINT8 ubDirToOpp = AIDirection(sSpot, sThreatLoc);
						UINT8 ubPeekDirs[4] = {
							gOneCDirection[ubDirToOpp],
							gTwoCDirection[ubDirToOpp],
							gOneCCDirection[ubDirToOpp],
							gTwoCCDirection[ubDirToOpp]
						};
						UINT8 ubBestMyPeek = ubDirect;
						BOOLEAN fBestMyPeekEngage = FALSE;

						for (UINT8 ubLoopDir = 0; ubLoopDir < 4; ubLoopDir++)
						{
							UINT8 ubDir = ubPeekDirs[ubLoopDir];
							if (!(ubMyWalkMask & (UINT8)(1u << ubDir)))
							{
								continue;
							}

							INT32 sMyPeek = NewGridNo(sSpot, DirectionInc(ubDir));
							if (sMyPeek == sThreatLoc && bLevel == bThreatLevel)
							{
								continue;
							}

							UINT32 uiPeekOffset = GetFastSeekTileScoresOffset(pSoldier, sMyPeek, bLevel);
							UINT16 usRawPeek = sSeekFastTilePool[(size_t)(uiPeekOffset + uiIdx)].usMyPacked;
							if (usRawPeek & 0x80u)
							{
								UINT8 ubPeekScore = (UINT8)(usRawPeek & 0x7Fu);
								if (ubPeekScore > ubBestMyPeek)
								{
									ubBestMyPeek = ubPeekScore;
									if (usRawPeek & 0x100u)
									{
										fBestMyPeekEngage = TRUE;
									}
									if (ubBestMyPeek >= SEEK_PEEK_EARLY_EXIT_THRESHOLD)
									{
										break;
									}
								}
							}
						}

						UINT8 ubMyPeekBlend = BlendSeekPeek(ubDirect, ubBestMyPeek);
						if (ubMyPeekBlend > ubValue)
						{
							ubValue = ubMyPeekBlend;
							if (fBestMyPeekEngage)
							{
								fMyCanEngage = TRUE;
							}
						}
					}
				}

				// Fast 2.5D ambush check only for blind-corner spots within vision reach that had zero direct/soldier-peek value
				INT16 sMyOppVis = sSeekFastMyVisToOpp[uiIdx];
				if (ubValue == 0 &&
					!sfSeekOppMelee[uiIdx] &&
					sfSeekOppMobile[uiIdx] &&
					subSeekOppSafeAdjMask[uiIdx] != 0 &&
					sDist <= sMyOppVis + 1)
				{
					UINT8 ubDirFromOpp = AIDirection(sThreatLoc, sSpot);
					UINT8 ubBestEnemyPeek = 0;
					BOOLEAN fBestAmbushEngage = FALSE;

					for (UINT8 ubAdj = 0; ubAdj < opp.ubAdjCount; ubAdj++)
					{
						if (!(subSeekOppSafeAdjMask[uiIdx] & (UINT8)(1u << ubAdj)))
						{
							continue;
						}
						if (!IsSeekPeekDirection(opp.ubAdjDir[ubAdj], ubDirFromOpp))
						{
							continue;
						}

						INT32 sOppPeek = opp.sAdjGridNo[ubAdj];
						if (sOppPeek == sSpot && bThreatLevel == bLevel)
						{
							continue;
						}

						INT16 sPeekDist = (INT16)PythSpacesAway(sSpot, sOppPeek);
						if (sPeekDist > siSeekMyMaxRange)
						{
							continue;
						}
						INT16 sPeekVis = GetAIFastVisDist(pSoldier, &sSeekFastMyStats, sOppPeek, bThreatLevel, FALSE);
						if (sPeekDist > sPeekVis)
						{
							continue;
						}
						if (!FastLOS25D(sSpot, bLevel, ANIM_STAND, sOppPeek, bThreatLevel, ANIM_STAND, sPeekVis, FALSE))
						{
							continue;
						}

						INT16 sPeekMaxVis = GetAIFastVisDist(pSoldier, &sSeekFastMyStats, sOppPeek, bThreatLevel, TRUE);
						BOOLEAN fAmbushEngage = FALSE;
						UINT8 ubAmbush = CalcSeekFastPairScoreFromLOS(
							sSeekFastMyStats, sSpot, bLevel, FALSE, siSeekMyMaxRange,
							sOppPeek, bThreatLevel, sPeekDist, sPeekVis, sPeekMaxVis,
							TRUE, TRUE, &fAmbushEngage);
						if (ubAmbush > ubBestEnemyPeek)
						{
							ubBestEnemyPeek = ubAmbush;
							if (fAmbushEngage)
							{
								fBestAmbushEngage = TRUE;
							}
							if (ubBestEnemyPeek >= SEEK_PEEK_EARLY_EXIT_THRESHOLD)
							{
								break;
							}
						}
					}

					UINT8 ubAmbushBlend = BlendSeekAmbush(0, ubBestEnemyPeek);
					if (ubAmbushBlend > ubValue)
					{
						ubValue = ubAmbushBlend;
						if (fBestAmbushEngage)
						{
							fMyCanEngage = TRUE;
						}
					}
				}
			}
		}

		if (sfSeekEnhanced)
		{
			ubValue = ApplySeekFriendValue(ubValue, suiSeekFriendSupport[uiIdx]);

			if (ubValue > 0)
			{
				UINT32 uiOppFlankPct = 100;
				if (fMyCanEngage &&
					ubValue >= SEEK_FLANK_MIN_SCORE &&
					subSeekFriendDirMask[uiIdx] != 0)
				{
					uiOppFlankPct = CalcSeekFlankMultiplierPct(subSeekFriendDirMask[uiIdx], AIDirection(sThreatLoc, sSpot));
				}
				uiFlankWeightSum += (UINT32)ubValue;
				uiFlankWeightedPctSum += (UINT32)ubValue * uiOppFlankPct;
			}
		}

		if (ubTotalValue < 100)
		{
			ubTotalValue += (UINT8)((100 - ubTotalValue) * ubValue / 100);
		}

		if (!sfSeekEnhanced && ubTotalValue >= 100)
		{
			break;
		}
	}

	ubTotalValue = min((UINT8)100, ubTotalValue);
	UINT16 usResult = (UINT16)ubTotalValue;
	if (sfSeekEnhanced && uiFlankWeightSum > 0)
	{
		UINT32 uiAvgFlankPct = (uiFlankWeightedPctSum + uiFlankWeightSum / 2) / uiFlankWeightSum;
		usResult = (UINT16)(((UINT32)ubTotalValue * uiAvgFlankPct + 50) / 100);
	}

	if (pusOutValue) *pusOutValue = usResult;
}
// sevenfm_AI: end

UINT8 CalcSpotDanger(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	CHECKF(pSoldier);

	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	// sevenfm_AI: O(1) generation-stamped flat lookup for CalcSpotDanger
	UINT8 ubCachedDanger = 0;
	if (sSpotDangerCache.TryGet(sSpot, bLevel, &ubCachedDanger))
	{
		return ubCachedDanger;
	}

	// sevenfm_AI: reuse cached opponent list and evaluate 1-step enemy peek when enhanced seek is enabled
	EnsureSeekEvalContext(pSoldier);

	UINT8 ubTotalDanger = 0;

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		if (!sfSeekOppValid[uiIdx] || subSeekOppThreatPct[uiIdx] == 0)
		{
			continue;
		}

		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		INT32 sThreatLoc = opp.sThreatLoc;
		INT8 bThreatLevel = opp.bThreatLevel;

		UINT8 ubDirect = CalcSeekPairScore(
			pOpponent, sThreatLoc, bThreatLevel, sfSeekOppMelee[uiIdx], siSeekOppMaxRange[uiIdx],
			pSoldier, sSpot, bLevel, FALSE, NULL);
		UINT8 ubDanger = ubDirect;

		if (sfSeekEnhanced &&
			!sfSeekOppMelee[uiIdx] &&
			sfSeekOppMobile[uiIdx] &&
			subSeekOppSafeAdjMask[uiIdx] != 0 &&
			ubDirect < SEEK_PEEK_SKIP_DIRECT_THRESHOLD &&
			PythSpacesAway(sThreatLoc, sSpot) <= siSeekOppMaxRange[uiIdx] + 1)
		{
			UINT8 ubDirToSpot = AIDirection(sThreatLoc, sSpot);
			UINT8 ubBestPeek = ubDirect;

			for (UINT8 ubAdj = 0; ubAdj < opp.ubAdjCount; ubAdj++)
			{
				if (!(subSeekOppSafeAdjMask[uiIdx] & (UINT8)(1u << ubAdj)))
				{
					continue;
				}
				if (!IsSeekPeekDirection(opp.ubAdjDir[ubAdj], ubDirToSpot))
				{
					continue;
				}

				INT32 sOppPeek = opp.sAdjGridNo[ubAdj];
				if (sOppPeek == sSpot && bThreatLevel == bLevel)
				{
					continue;
				}

				UINT8 ubPeek = CalcSeekPairScore(
					pOpponent, sOppPeek, bThreatLevel, FALSE, siSeekOppMaxRange[uiIdx],
					pSoldier, sSpot, bLevel, TRUE, NULL);
				if (ubPeek > ubBestPeek)
				{
					ubBestPeek = ubPeek;
					if (ubBestPeek >= SEEK_PEEK_EARLY_EXIT_THRESHOLD)
					{
						break;
					}
				}
			}

			ubDanger = BlendSeekPeek(ubDirect, ubBestPeek);
		}

		// sevenfm_AI: scale danger down for cowering/suppressed/wounded opponents before friendly support
		if (subSeekOppThreatPct[uiIdx] < 100)
		{
			ubDanger = (UINT8)(((UINT32)ubDanger * (UINT32)subSeekOppThreatPct[uiIdx] + 50) / 100);
		}

		if (sfSeekEnhanced)
		{
			ubDanger = ApplySeekFriendDanger(ubDanger, suiSeekFriendSupport[uiIdx]);
		}

		ubTotalDanger += (UINT8)((100 - ubTotalDanger) * ubDanger / 100);

		if (ubTotalDanger >= 100)
		{
			break;
		}
	}

	// sevenfm: limit total danger to 100%
	ubTotalDanger = min(100, ubTotalDanger);

	sSpotDangerCache.Set(sSpot, bLevel, ubTotalDanger);

	return ubTotalDanger;
}

UINT16 CalcSpotValue(SOLDIERTYPE* pSoldier, INT32 sSpot, INT8 bLevel)
{
	CHECKF(pSoldier);

	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	// sevenfm_AI: cache CalcSpotValue per decision alongside CalcSpotDanger using flat array
	UINT16 usCachedValue = 0;
	if (sSpotValueCache.TryGet(sSpot, bLevel, &usCachedValue))
	{
		return usCachedValue;
	}

	// sevenfm_AI: reuse cached opponent list, flat direct-attack memoization, asymmetric 1-step corner peek, and flanking multiplier
	EnsureSeekEvalContext(pSoldier);

	if (suiCoverOpponentCount == 0)
	{
		sSpotValueCache.Set(sSpot, bLevel, 0);
		return 0;
	}

	UINT32 uiSpotDirectOffset = GetMyDirectAttackScoresOffset(pSoldier, sSpot, bLevel);
	BOOLEAN fMyWalkMaskReady = FALSE;
	UINT8 ubMyWalkMask = 0;
	UINT8 ubTotalValue = 0;
	UINT32 uiFlankWeightSum = 0;
	UINT32 uiFlankWeightedPctSum = 0;

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		if (!sfSeekOppValid[uiIdx] || subSeekOppThreatPct[uiIdx] == 0)
		{
			continue;
		}

		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		INT32 sThreatLoc = opp.sThreatLoc;
		INT8 bThreatLevel = opp.bThreatLevel;

		UINT16 usRawDirect = sSeekDirectScorePool[(size_t)(uiSpotDirectOffset + uiIdx)];
		UINT8 ubDirect = (UINT8)(usRawDirect & 0x7Fu);
		BOOLEAN fMyCanEngage = ((usRawDirect & 0x100u) != 0) ? TRUE : FALSE;
		UINT8 ubValue = ubDirect;

		if (sfSeekEnhanced && !sfSeekMyMelee && ubDirect < SEEK_PEEK_SKIP_DIRECT_THRESHOLD)
		{
			INT32 sDist = PythSpacesAway(sSpot, sThreatLoc);

			if (sDist <= siSeekMyMaxRange + 1)
			{
				// 1) Soldier 1-step peek around a corner (sSpot_adj -> enemy), using cached direct tile scores
				if (sfSeekMyMobile)
				{
					if (!fMyWalkMaskReady)
					{
						ubMyWalkMask = GetWalkableSeekPeekMask(pSoldier, sSpot, bLevel);
						fMyWalkMaskReady = TRUE;
					}

					if (ubMyWalkMask != 0)
					{
						UINT8 ubDirToOpp = AIDirection(sSpot, sThreatLoc);
						UINT8 ubPeekDirs[4] = {
							gOneCDirection[ubDirToOpp],
							gTwoCDirection[ubDirToOpp],
							gOneCCDirection[ubDirToOpp],
							gTwoCCDirection[ubDirToOpp]
						};
						UINT8 ubBestMyPeek = ubDirect;
						BOOLEAN fBestMyPeekEngage = FALSE;

						for (UINT8 ubLoopDir = 0; ubLoopDir < 4; ubLoopDir++)
						{
							UINT8 ubDir = ubPeekDirs[ubLoopDir];
							if (!(ubMyWalkMask & (UINT8)(1u << ubDir)))
							{
								continue;
							}

							INT32 sMyPeek = NewGridNo(sSpot, DirectionInc(ubDir));
							if (sMyPeek == sThreatLoc && bLevel == bThreatLevel)
							{
								continue;
							}

							UINT32 uiPeekOffset = GetMyDirectAttackScoresOffset(pSoldier, sMyPeek, bLevel);
							UINT16 usRawPeek = sSeekDirectScorePool[(size_t)(uiPeekOffset + uiIdx)];
							if (usRawPeek & 0x80u)
							{
								UINT8 ubPeekScore = (UINT8)(usRawPeek & 0x7Fu);
								if (ubPeekScore > ubBestMyPeek)
								{
									ubBestMyPeek = ubPeekScore;
									if (usRawPeek & 0x100u)
									{
										fBestMyPeekEngage = TRUE;
									}
									if (ubBestMyPeek >= SEEK_PEEK_EARLY_EXIT_THRESHOLD)
									{
										break;
									}
								}
							}
						}

						UINT8 ubMyPeekBlend = BlendSeekPeek(ubDirect, ubBestMyPeek);
						if (ubMyPeekBlend > ubValue)
						{
							ubValue = ubMyPeekBlend;
							if (fBestMyPeekEngage)
							{
								fMyCanEngage = TRUE;
							}
						}
					}
				}

				// 2) Overwatch / ambush on enemy's peek lane (sSpot -> enemy_adj)
				if (!sfSeekOppMelee[uiIdx] &&
					sfSeekOppMobile[uiIdx] &&
					subSeekOppSafeAdjMask[uiIdx] != 0 &&
					ubValue < SEEK_PEEK_SKIP_DIRECT_THRESHOLD)
				{
					UINT8 ubDirFromOpp = AIDirection(sThreatLoc, sSpot);
					UINT8 ubBestEnemyPeek = ubDirect;
					BOOLEAN fBestAmbushEngage = FALSE;

					for (UINT8 ubAdj = 0; ubAdj < opp.ubAdjCount; ubAdj++)
					{
						if (!(subSeekOppSafeAdjMask[uiIdx] & (UINT8)(1u << ubAdj)))
						{
							continue;
						}
						if (!IsSeekPeekDirection(opp.ubAdjDir[ubAdj], ubDirFromOpp))
						{
							continue;
						}

						INT32 sOppPeek = opp.sAdjGridNo[ubAdj];
						if (sOppPeek == sSpot && bThreatLevel == bLevel)
						{
							continue;
						}

						BOOLEAN fAmbushEngage = FALSE;
						UINT8 ubAmbush = CalcSeekPairScore(
							pSoldier, sSpot, bLevel, FALSE, siSeekMyMaxRange,
							pOpponent, sOppPeek, bThreatLevel, TRUE, NULL, &fAmbushEngage);
						if (ubAmbush > ubBestEnemyPeek)
						{
							ubBestEnemyPeek = ubAmbush;
							if (fAmbushEngage)
							{
								fBestAmbushEngage = TRUE;
							}
							if (ubBestEnemyPeek >= SEEK_PEEK_EARLY_EXIT_THRESHOLD)
							{
								break;
							}
						}
					}

					UINT8 ubAmbushBlend = BlendSeekAmbush(ubDirect, ubBestEnemyPeek);
					if (ubAmbushBlend > ubValue)
					{
						ubValue = ubAmbushBlend;
						if (fBestAmbushEngage)
						{
							fMyCanEngage = TRUE;
						}
					}
				}
			}
		}

		if (sfSeekEnhanced)
		{
			ubValue = ApplySeekFriendValue(ubValue, suiSeekFriendSupport[uiIdx]);

			if (ubValue > 0)
			{
				UINT32 uiOppFlankPct = 100;
				if (fMyCanEngage &&
					ubValue >= SEEK_FLANK_MIN_SCORE &&
					subSeekFriendDirMask[uiIdx] != 0)
				{
					uiOppFlankPct = CalcSeekFlankMultiplierPct(subSeekFriendDirMask[uiIdx], AIDirection(sThreatLoc, sSpot));
				}
				uiFlankWeightSum += (UINT32)ubValue;
				uiFlankWeightedPctSum += (UINT32)ubValue * uiOppFlankPct;
			}
		}

		if (ubTotalValue < 100)
		{
			ubTotalValue += (UINT8)((100 - ubTotalValue) * ubValue / 100);
		}

		if (!sfSeekEnhanced && ubTotalValue >= 100)
		{
			break;
		}
	}

	// sevenfm: limit base combined value to 100%, then apply weighted flanking multiplier (90%..175%)
	ubTotalValue = min(100, ubTotalValue);
	UINT16 usResult = (UINT16)ubTotalValue;
	if (sfSeekEnhanced && uiFlankWeightSum > 0)
	{
		UINT32 uiAvgFlankPct = (uiFlankWeightedPctSum + uiFlankWeightSum / 2) / uiFlankWeightSum;
		usResult = (UINT16)(((UINT32)ubTotalValue * uiAvgFlankPct + 50) / 100);
	}

	sSpotValueCache.Set(sSpot, bLevel, usResult);

	return usResult;
}

// sevenfm_AI: relaxed directional cover check (object/corpse/smoke/grass toward closest known opponent) for low-threat seek advance
BOOLEAN HasRelaxedSeekCover(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	CHECKF(pSoldier);

	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	if (bLevel < 0)
	{
		bLevel = pSoldier->pathing.bLevel;
	}

	if (bLevel == 0 && StructureArmour(sSpot, 0) == MATERIAL_LIGHT_VEGETATION)
	{
		return TRUE;
	}

	EnsureCoverOpponentsCache(pSoldier);

	INT32 sClosestOpp = NOWHERE;
	INT8 bClosestOppLevel = 0;
	INT32 iClosestDist = 9999;

	for (UINT32 uiIdx = 0; uiIdx < suiCoverOpponentCount; uiIdx++)
	{
		const CoverOpponentEntry &opp = sCoverOpponents[uiIdx];
		SOLDIERTYPE *pOpponent = MercPtrs[opp.ubOpponentID];
		if (!pOpponent || pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		INT32 iDist = PythSpacesAway(sSpot, opp.sThreatLoc);
		if (iDist < iClosestDist)
		{
			iClosestDist = iDist;
			sClosestOpp = opp.sThreatLoc;
			bClosestOppLevel = opp.bThreatLevel;
		}
	}

	if (TileIsOutOfBounds(sClosestOpp))
	{
		return FALSE;
	}

	return AnyCoverFromSpot(sSpot, bLevel, sClosestOpp, bClosestOppLevel, TRUE, TRUE);
}

BOOLEAN SeekHasImpairedOpponent(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	EnsureSeekEvalContext(pSoldier);
	return sfSeekHasImpairedOpponent;
}

INT32 AICalcThreatTolerance(SOLDIERTYPE *pSoldier)
{
	CHECKF(pSoldier);

	return (60 + 10 * pSoldier->aiData.bAIMorale) / (1 + SoldierDifficultyLevel(pSoldier));
}

BOOLEAN InFire(INT32 sGridNo, INT8 bLevel)
{
	if (TileIsOutOfBounds(sGridNo))
	{
		return FALSE;
	}

	if (gpWorldLevelData[sGridNo].usExtFlags[bLevel] & (MAPELEMENT_EXT_BURNABLEGAS))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN InSmoke( INT32 sGridNo, INT8 bLevel, BOOLEAN fCheckNearbySource )
{
	if (TileIsOutOfBounds(sGridNo))
	{
		return FALSE;
	}

	if ( gpWorldLevelData[sGridNo].usExtFlags[ bLevel ] & (MAPELEMENT_EXT_SMOKE) )
	{
		return TRUE;
	}

	if( fCheckNearbySource && CheckSmokeEffectWithRadiusAndRoomCheck( sGridNo, bLevel, NORMAL_SMOKE_EFFECT) )
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN InSmokeNearby(INT32 sGridNo, INT8 bLevel)
{
	if (TileIsOutOfBounds(sGridNo))
	{
		return FALSE;
	}

	if (gpWorldLevelData[sGridNo].usExtFlags[bLevel] & (MAPELEMENT_EXT_SMOKE))
	{
		return TRUE;
	}

	UINT8 ubDirection;
	INT32 sTempGridNo;
	UINT8 ubMovementCost;

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo(sGridNo, DirectionInc(ubDirection));

		if (sTempGridNo != sGridNo)
		{
			ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bLevel];

			if (ubMovementCost < TRAVELCOST_BLOCKED &&
				gpWorldLevelData[sTempGridNo].usExtFlags[bLevel] & (MAPELEMENT_EXT_SMOKE))
			{
				return(TRUE);
			}
		}
	}
	return FALSE;
}

BOOLEAN CheckDoorAtGridno( UINT32 usGridNo )
{
	STRUCTURE *pStructure;

	pStructure = FindStructure( usGridNo, STRUCTURE_ANYDOOR );
	if ( pStructure != NULL)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckDoorNearGridno( UINT32 usGridNo )
{
	UINT8	ubMovementCost;
	INT32	sTempGridNo;
	UINT8	ubDirection;

	if( CheckDoorAtGridno(usGridNo) )
	{
		return TRUE;
	}

	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo( usGridNo, DirectionInc( ubDirection ) );

		if( sTempGridNo != usGridNo )
		{
			ubMovementCost = gubWorldMovementCosts[ sTempGridNo ][ ubDirection ][ 0 ];
			if ( IS_TRAVELCOST_DOOR( ubMovementCost ) )
			{
				return TRUE;
			}
		}
	}

	return FALSE;
}

BOOLEAN FindBombNearby( SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sDistance )
{
	UINT32	uiBombIndex;
	INT32 sBombSpot;
	INT8 bBombLevel;

	// search all bombs that we can see
	for (uiBombIndex = 0; uiBombIndex < guiNumWorldBombs; uiBombIndex++)
	{
		if (gWorldBombs[uiBombIndex].fExists)
		{
			sBombSpot = gWorldItems[gWorldBombs[uiBombIndex].iItemIndex].sGridNo;
			bBombLevel = gWorldItems[gWorldBombs[uiBombIndex].iItemIndex].ubLevel;

			if (!TileIsOutOfBounds(sBombSpot) &&
				PythSpacesAway(sGridNo, sBombSpot) <= sDistance &&
				//bBombLevel == pSoldier->pathing.bLevel &&
				(gWorldItems[gWorldBombs[uiBombIndex].iItemIndex].bVisible == VISIBLE || !pSoldier->IsSoldierPC() && gWorldItems[gWorldBombs[uiBombIndex].iItemIndex].bVisible == INVISIBLE) &&
				gWorldItems[gWorldBombs[uiBombIndex].iItemIndex].usFlags & WORLD_ITEM_ARMED_BOMB)
			{
				// only enemy team needs to check LOS
				if (!(pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral) ||
					gWorldItems[gWorldBombs[uiBombIndex].iItemIndex].usFlags & WORLD_ITEM_SEEN_BOMB ||
					sBombSpot == pSoldier->sGridNo ||
					PythSpacesAway(pSoldier->sGridNo, sBombSpot) <= (INT16)MAX_VISION_RANGE &&
					LOS_Virtual(pSoldier, sBombSpot, bBombLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_WANTED_DIR))
				{
					// set bomb as seen for enemy team and not neutral soldiers from civ team
					if (pSoldier->bTeam == ENEMY_TEAM || pSoldier->bTeam == CIV_TEAM && !pSoldier->aiData.bNeutral)
					{
						gWorldItems[gWorldBombs[uiBombIndex].iItemIndex].usFlags |= WORLD_ITEM_SEEN_BOMB;
					}
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

BOOLEAN SightCoverNearSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, UINT8 ubStance, BOOLEAN fUnlimited)
{
	CHECKF(pSoldier);

	UINT8	ubMovementCost;
	INT32	sTempGridNo;
	UINT8	ubDirection;

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo( sSpot, DirectionInc( ubDirection ) );

		if( sTempGridNo != sSpot )
		{
			ubMovementCost = gubWorldMovementCosts[ sTempGridNo ][ ubDirection ][ pSoldier->pathing.bLevel ];

			if ( ubMovementCost < TRAVELCOST_BLOCKED &&
				NewOKDestination(pSoldier, sTempGridNo, FALSE, pSoldier->pathing.bLevel) &&
				SightCoverAtSpot(pSoldier, sTempGridNo, ubStance, fUnlimited))
			{
				return( TRUE );
			}
		}
	}

	return( FALSE );
}

BOOLEAN AnyCoverNearSpot(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	CHECKF(pSoldier);

	UINT8	ubMovementCost;
	INT32	sTempGridNo;
	UINT8	ubDirection;

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo(sSpot, DirectionInc(ubDirection));

		if (sTempGridNo != sSpot)
		{
			ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][pSoldier->pathing.bLevel];

			if (ubMovementCost < TRAVELCOST_BLOCKED &&
				NewOKDestination(pSoldier, sTempGridNo, FALSE, pSoldier->pathing.bLevel) &&
				AnyCoverAtSpot(pSoldier, sTempGridNo))
			{
				return(TRUE);
			}
		}
	}

	return(FALSE);
}

// check if soldier should advance using sight cover 
BOOLEAN UseSightCoverAdvance( SOLDIERTYPE *pSoldier )
{
	CHECKF(pSoldier);

	if( !SoldierAI(pSoldier) )
	{
		return FALSE;
	}

	if( pSoldier->bTeam != ENEMY_TEAM )
	{
		return FALSE;
	}

	if (pSoldier->aiData.bOrders == STATIONARY)
	{
		return FALSE;
	}

	if ((pSoldier->aiData.bOrders == SEEKENEMY || pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR) &&
		!pSoldier->aiData.bUnderFire &&
		!GuySawEnemy(pSoldier) && 
		!TeamHighPercentKilled(pSoldier->bTeam) &&
		!AISpecialRole(pSoldier) &&
		pSoldier->ubSoldierClass != SOLDIER_CLASS_ELITE &&
		(SectorAttack(pSoldier->bTeam) || pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR))
	{
		return FALSE;
	}

	switch( pSoldier->ubSoldierClass )
	{
	case SOLDIER_CLASS_ELITE:
			return TRUE;
		break;
	case SOLDIER_CLASS_ARMY:
		if( pSoldier->aiData.bUnderFire || 
			pSoldier->aiData.bShock > 0 ||
			AICheckDefense(pSoldier) ||
			CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) || 			
			// sevenfm_AI: early-exit query
			AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE) ||
			CountCorpses(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE, TRUE) > 0)
		{
			return TRUE;
		}
		break;
	case SOLDIER_CLASS_ADMINISTRATOR:
		if( pSoldier->aiData.bUnderFire || 
			pSoldier->aiData.bShock > 0 ||
			CorpseWarning(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel) ||
			// sevenfm_AI: early-exit query
			AIQuery::HasTeamUnderAttack(pSoldier->bTeam, pSoldier->sGridNo, TACTICAL_RANGE) ||
			CountCorpses(pSoldier, pSoldier->sGridNo, TACTICAL_RANGE, TRUE) > 0)
		{
			return TRUE;
		}
		break;
	}

	if( pSoldier->aiData.bAttitude == DEFENSIVE || 
		pSoldier->aiData.bAttitude == CUNNINGSOLO ||
		pSoldier->aiData.bAttitude == CUNNINGAID )
	{
		return TRUE;
	}

	if( TeamHighPercentKilled(pSoldier->bTeam) )
	{
		return TRUE;
	}

	return FALSE;
}

// sevenfm: check if suppression is possible (count friends in the fire direction)
BOOLEAN CheckSuppressionDirection( SOLDIERTYPE *pSoldier, INT32 sTargetGridNo, INT8 bTargetLevel )
{
	SOLDIERTYPE * pFriend;
	UINT8 ubShootingDir;
	UINT32 uiLoop;

	CHECKF(pSoldier);
	CHECKF(!TileIsOutOfBounds(sTargetGridNo));

	ubShootingDir = AIDirection(pSoldier->sGridNo, sTargetGridNo);	

	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pFriend = MercSlots[ uiLoop ];

		if( pFriend &&
			pFriend != pSoldier &&
			pFriend->bActive &&
			pFriend->stats.bLife >= OKLIFE &&
			(pFriend->bSide == pSoldier->bSide || CONSIDERED_NEUTRAL(pSoldier, pFriend)) &&
			(pFriend->bVisible == TRUE || !pFriend->aiData.bNeutral) &&
			(pFriend->pathing.bLevel == pSoldier->pathing.bLevel || pFriend->pathing.bLevel == bTargetLevel) &&
			ubShootingDir == AIDirection(pSoldier->sGridNo, pFriend->sGridNo) &&
			PythSpacesAway(pSoldier->sGridNo, pFriend->sGridNo) > 1 &&
			PythSpacesAway( pSoldier->sGridNo, pFriend->sGridNo) < 2 * DAY_VISION_RANGE &&
			gAnimControl[ pFriend->usAnimState ].ubHeight >= gAnimControl[ pSoldier->usAnimState ].ubHeight &&
			gAnimControl[ pFriend->usAnimState ].ubHeight != ANIM_PRONE &&
			!pFriend->IsCowering() &&
			AISoldierToSoldierChanceToGetThrough(pSoldier, pFriend) > 25)
			//LOS(pSoldier->sGridNo, pSoldier->pathing.bLevel, pFriend->sGridNo, pFriend->pathing.bLevel, NO_DISTANCE_LIMIT))
		{
			return FALSE;
		}
	}

	return TRUE;
}

BOOLEAN AICheckUnderAttack(SOLDIERTYPE *pSoldier, INT32 sSpot, BOOLEAN fCheckSuccessfull)
{
	CHECKF(pSoldier);

	if( TileIsOutOfBounds(sSpot) )
	{
		sSpot = pSoldier->sGridNo;
	}

	if( pSoldier->aiData.bUnderFire &&
		pSoldier->ubPreviousAttackerID != NOBODY &&
		MercPtrs[pSoldier->ubPreviousAttackerID]->exists() &&
		MercPtrs[pSoldier->ubPreviousAttackerID]->stats.bLife >= OKLIFE &&
		MercPtrs[pSoldier->ubPreviousAttackerID]->sLastTarget == sSpot &&
		(!fCheckSuccessfull || MercPtrs[pSoldier->ubPreviousAttackerID]->LastAttackHit()))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN AICheckSpotUnderAttack(SOLDIERTYPE *pSoldier, INT32 sSpot, BOOLEAN fCheckSuccessfull, BOOLEAN fAdjacent)
{
	CHECKF(pSoldier);

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;

	INT32		sThreatLoc;
	INT8		iThreatLevel;

	if (TileIsOutOfBounds(sSpot))
	{
		sSpot = pSoldier->sGridNo;
	}

	// loop through all publicly known enemies
	for (uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		// check public knowledge
		if (PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == NOT_HEARD_OR_SEEN && PersonalKnowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		iThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		if (!TileIsOutOfBounds(pOpponent->sLastTarget) &&
			SpacesAway(sSpot, pOpponent->sLastTarget) < 2 &&
			//pOpponent->sLastTarget == sSpot && 
			(!fCheckSuccessfull || pOpponent->aiData.bLastAttackHit))
		{
			return TRUE;
		}
	}

	// possibly check adjacent spots
	if (fAdjacent)
	{
		INT32 sNewSpot;

		// check tiles around merc
		for (UINT8 ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
		{
			sNewSpot = NewGridNo(sSpot, DirectionInc(ubDirection));

			if (sNewSpot != sSpot && gubWorldMovementCosts[sNewSpot][ubDirection][pSoldier->pathing.bLevel] < TRAVELCOST_BLOCKED)
			{
				// sevenfm_AI: check adjacent tile sNewSpot and continue checking remaining directions if FALSE
				if (AICheckSpotUnderAttack(pSoldier, sNewSpot, fCheckSuccessfull, FALSE))
				{
					return TRUE;
				}
			}
		}
	}

	return FALSE;
}

// danger percent based on distance to closest smoke effect
UINT8 RedSmokeDanger( INT32 sGridNo, INT8 bLevel )
{
	UINT32	uiCnt;
	INT32	sDist;
	INT32	sClosestDist;
	INT32	sMaxDist = min(gSkillTraitValues.usVOMortarRadius, DAY_VISION_RANGE);
	INT32	sClosestSmoke = NOWHERE;
	UINT8	ubDangerPercent = 0;

	if( TileIsOutOfBounds(sGridNo) )
	{
		return 0;
	}

	if ( !gSkillTraitValues.fROAllowArtillery )
	{
		return 0;
	}

	// no artillery strike danger underground
	if ( gbWorldSectorZ > 0 )
	{
		return 0;
	}

	// check if artillery strike was ordered by any team
	if( !CheckArtilleryStrike() )
	{
		return 0;
	}

	// no danger when in a building
	if (bLevel == 0 && CheckRoof(sGridNo))
	{
		return 0;
	}

	// deep water should be safe
	if (DeepWater(sGridNo, bLevel))
	{
		return 0;
	}

	// try to hide in water from artillery strike
	if (Water(sGridNo, bLevel) && !FindNotWaterNearby(sGridNo, bLevel))
	{
		return 0;
	}

	// no danger when in dense terrain
	if(bLevel == 0 && TerrainDensity(sGridNo, bLevel, 2, FALSE) >= 75)
	{
		return 0;
	}

	//loop through all red smoke effects and find closest
	for( uiCnt=0; uiCnt < guiNumSmokeEffects; uiCnt++)
	{
		if( gSmokeEffectData[ uiCnt ].fAllocated &&
			gSmokeEffectData[ uiCnt ].bType == SIGNAL_SMOKE_EFFECT &&
			!TileIsOutOfBounds(gSmokeEffectData[ uiCnt ].sGridNo) )
		{
			sDist = PythSpacesAway(gSmokeEffectData[ uiCnt ].sGridNo, sGridNo);

			if( sClosestSmoke == NOWHERE || sDist < sClosestDist )
			{
				sClosestDist = sDist;
				sClosestSmoke = gSmokeEffectData[ uiCnt ].sGridNo;
			}
		}
	}

	// if we found red smoke, calculate danger percent based on distance
	// 0% at DAY_VISION_RANGE/2, 100% at zero range
	if( sClosestSmoke != NOWHERE )
	{
		ubDangerPercent = 100 * (sMaxDist - min(sMaxDist, sClosestDist)) / sMaxDist;		
	}

	return ubDangerPercent;
}

BOOLEAN	RedSmokeOnMap(void)
{
	UINT32	uiCnt;

	//loop through all red smoke effects
	for (uiCnt = 0; uiCnt < guiNumSmokeEffects; uiCnt++)
	{
		if (gSmokeEffectData[uiCnt].fAllocated &&
			gSmokeEffectData[uiCnt].bType == SIGNAL_SMOKE_EFFECT &&
			!TileIsOutOfBounds(gSmokeEffectData[uiCnt].sGridNo))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN FindClosestVisibleSmoke(SOLDIERTYPE *pSoldier, INT32 &sSpot, INT8 &bLevel, BOOLEAN fOnlyGas, INT32 sMaxDistance)
{
	CHECKF(pSoldier);

	UINT32	uiCnt;
	INT32	sDist, sClosestDist;
	INT32	sCheckSpot;
	INT8	bCheckLevel;

	sSpot = NOWHERE;
	bLevel = 0;

	//loop through all smoke effects and find closest visible
	for( uiCnt=0; uiCnt < guiNumSmokeEffects; uiCnt++)
	{
		if (gSmokeEffectData[uiCnt].fAllocated &&
			!TileIsOutOfBounds(gSmokeEffectData[uiCnt].sGridNo) &&
			(sMaxDistance == -1 || PythSpacesAway(gSmokeEffectData[uiCnt].sGridNo, pSoldier->sGridNo) < sMaxDistance))
		{
			// ignore smoke if not dangerous
			if (fOnlyGas && 
				gSmokeEffectData[ uiCnt ].bType != TEARGAS_SMOKE_EFFECT &&
				gSmokeEffectData[ uiCnt ].bType != MUSTARDGAS_SMOKE_EFFECT &&
				gSmokeEffectData[uiCnt].bType != CREATURE_SMOKE_EFFECT &&
				gSmokeEffectData[uiCnt].bType != SIGNAL_SMOKE_EFFECT)
			{
				continue;
			}

			sCheckSpot = gSmokeEffectData[ uiCnt ].sGridNo;

			if( gSmokeEffectData[ uiCnt ].bFlags & SMOKE_EFFECT_ON_ROOF )
				bCheckLevel = 1;
			else
				bCheckLevel = 0;

			sDist = PythSpacesAway(sCheckSpot, pSoldier->sGridNo);

			if( sDist < DAY_VISION_RANGE &&
				LOS_Virtual(pSoldier, sCheckSpot, bCheckLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS ) &&
				(sSpot == NOWHERE || sDist < sClosestDist) )
			{
				sClosestDist = sDist;
				sSpot = sCheckSpot;
				bLevel = bCheckLevel;
			}
		}
	}

	if( !TileIsOutOfBounds(sSpot) )
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN FindClosestGas(SOLDIERTYPE *pSoldier, INT32 &sSpot, INT8 &bLevel, INT32 sMaxDistance)
{
	CHECKF(pSoldier);

	UINT32	uiCnt;
	INT32	sDist, sClosestDist;
	INT32	sCheckSpot;
	INT8	bCheckLevel;

	sSpot = NOWHERE;
	bLevel = 0;

	//loop through all smoke effects and find closest visible
	for (uiCnt = 0; uiCnt < guiNumSmokeEffects; uiCnt++)
	{
		if (gSmokeEffectData[uiCnt].fAllocated &&
			!TileIsOutOfBounds(gSmokeEffectData[uiCnt].sGridNo) &&
			(sMaxDistance == -1 || PythSpacesAway(gSmokeEffectData[uiCnt].sGridNo, pSoldier->sGridNo) < sMaxDistance))
		{
			// ignore smoke if not dangerous
			if (gSmokeEffectData[uiCnt].bType != TEARGAS_SMOKE_EFFECT &&
				gSmokeEffectData[uiCnt].bType != MUSTARDGAS_SMOKE_EFFECT &&
				gSmokeEffectData[uiCnt].bType != CREATURE_SMOKE_EFFECT &&
				gSmokeEffectData[uiCnt].bType != SIGNAL_SMOKE_EFFECT)
			{
				continue;
			}

			sCheckSpot = gSmokeEffectData[uiCnt].sGridNo;

			if (gSmokeEffectData[uiCnt].bFlags & SMOKE_EFFECT_ON_ROOF)
				bCheckLevel = 1;
			else
				bCheckLevel = 0;

			sDist = PythSpacesAway(sCheckSpot, pSoldier->sGridNo);

			if (sDist < DAY_VISION_RANGE &&
				//LOS_Virtual(pSoldier, sCheckSpot, bCheckLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS) &&
				(sSpot == NOWHERE || sDist < sClosestDist))
			{
				sClosestDist = sDist;
				sSpot = sCheckSpot;
				bLevel = bCheckLevel;
			}
		}
	}

	if (!TileIsOutOfBounds(sSpot))
	{
		return TRUE;
	}

	return FALSE;
}

UINT16 CountVisibleSmokeEffects(SOLDIERTYPE *pSoldier, INT16 sDistance, INT8 bType)
{
	CHECKF(pSoldier);

	UINT32	uiCnt;
	INT32	sDist;
	INT32	sCheckSpot;
	INT8	bCheckLevel;
	UINT16	usNum = 0;

	//loop through all smoke effects and find closest visible
	for (uiCnt = 0; uiCnt < guiNumSmokeEffects; uiCnt++)
	{
		if (gSmokeEffectData[uiCnt].fAllocated &&
			!TileIsOutOfBounds(gSmokeEffectData[uiCnt].sGridNo))
		{
			// check smoke type
			if (gSmokeEffectData[uiCnt].bType != bType)
			{
				continue;
			}

			sCheckSpot = gSmokeEffectData[uiCnt].sGridNo;

			if (gSmokeEffectData[uiCnt].bFlags & SMOKE_EFFECT_ON_ROOF)
				bCheckLevel = 1;
			else
				bCheckLevel = 0;

			sDist = PythSpacesAway(sCheckSpot, pSoldier->sGridNo);

			if (sDist <= sDistance &&
				LOS_Virtual(pSoldier, sCheckSpot, bCheckLevel, ANIM_PRONE, LOS_NORMAL, CALC_FROM_ALL_DIRS))
			{
				usNum++;
			}
		}
	}

	return usNum;
}

BOOLEAN CheckRoof( INT32 sGridNo )
{
	if ( FindStructure( sGridNo, STRUCTURE_ROOF ) != NULL )
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckWindow(INT32 sSpot, UINT8 ubDirection, BOOLEAN fAllowClosed)
{
	CHECKF(!TileIsOutOfBounds(sSpot));

	// find window spot
	INT32 sWindowSpot = sSpot;
	if (ubDirection == NORTH || ubDirection == WEST)
		sWindowSpot = NewGridNo(sSpot, (UINT16)DirectionInc(ubDirection));

	//if (IsJumpableWindowPresentAtGridNo(sWindowSpot, ubDirection, gGameExternalOptions.fCanJumpThroughClosedWindows))
	if (IsJumpableWindowPresentAtGridNo(sWindowSpot, ubDirection, fAllowClosed))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN CheckClosedWindow(INT32 sSpot, UINT8 ubDirection)
{
	CHECKF(!TileIsOutOfBounds(sSpot));

	// find window spot
	INT32 sWindowSpot = sSpot;
	if (ubDirection == NORTH || ubDirection == WEST)
		sWindowSpot = NewGridNo(sSpot, (UINT16)DirectionInc(ubDirection));

	// check closed window
	if (IsJumpableWindowPresentAtGridNo(sWindowSpot, ubDirection, TRUE) && !IsJumpableWindowPresentAtGridNo(sWindowSpot, ubDirection, FALSE))
	{
		STRUCTURE * pStructure = FindStructure(sWindowSpot, STRUCTURE_WALLNWINDOW);
		if (pStructure && !(pStructure->fFlags & STRUCTURE_OPEN))
		{
			return TRUE;
		}
	}

	return FALSE;
}

// sevenfm_AI: begin - window, hard-cover, and corner positioning helpers for GARRISON_AI_DEFEND_BUILDINGS
static BOOLEAN IsSpotAtWindow(INT32 sSpot)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	for (UINT8 ubDir = NORTH; ubDir < NUM_WORLD_DIRECTIONS; ubDir += 2)
	{
		if (CheckWindow(sSpot, ubDir, TRUE))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN IsSpotNearWindow(INT32 sSpot)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	if (IsSpotAtWindow(sSpot))
	{
		return TRUE;
	}

	UINT16 usRoomNo = RoomNo(sSpot);
	for (UINT8 ubDir = NORTH; ubDir < NUM_WORLD_DIRECTIONS; ubDir += 2)
	{
		INT32 sAdj = NewGridNo(sSpot, (UINT16)DirectionInc(ubDir));
		if (sAdj != sSpot && !TileIsOutOfBounds(sAdj) &&
			gubWorldMovementCosts[sAdj][ubDir][0] < TRAVELCOST_BLOCKED &&
			RoomNo(sAdj) == usRoomNo &&
			IsSpotAtWindow(sAdj))
		{
			return TRUE;
		}
	}

	return FALSE;
}

static BOOLEAN HasHardCoverInDirection(INT32 sSpot, INT8 bLevel, UINT8 ubDir)
{
	INT32 sAdj = NewGridNo(sSpot, (UINT16)DirectionInc(ubDir));
	if (sAdj == sSpot || TileIsOutOfBounds(sAdj))
	{
		return FALSE;
	}

	INT16 sDesiredLevel = (bLevel > 0) ? STRUCTURE_ON_ROOF : STRUCTURE_ON_GROUND;

	// Wall/window edge between sSpot and sAdj (ground level)
	if (bLevel == 0 && gubWorldMovementCosts[sAdj][ubDir][0] >= TRAVELCOST_BLOCKED)
	{
		INT32 sEdgeSpot = (ubDir == NORTH || ubDir == WEST) ? sAdj : sSpot;
		STRUCTURE *pWall = FindStructure(sEdgeSpot, STRUCTURE_WALL | STRUCTURE_WALLNWINDOW | STRUCTURE_CAVEWALL);
		if (pWall != NULL)
		{
			return TRUE;
		}
	}

	// Solid non-fence, non-transparent obstacle on adjacent tile (rock, wall, vehicle, crate, pillar)
	for (STRUCTURE *pCur = gpWorldLevelData[sAdj].pStructureHead; pCur != NULL; pCur = pCur->pNext)
	{
		if (pCur->sCubeOffset != sDesiredLevel)
		{
			continue;
		}
		if (pCur->fFlags & (STRUCTURE_TRANSPARENT | STRUCTURE_ANYFENCE))
		{
			continue;
		}
		if (pCur->fFlags & (STRUCTURE_GENERIC | STRUCTURE_VEHICLE | STRUCTURE_CAVEWALL | STRUCTURE_WALL | STRUCTURE_WALLNWINDOW))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN HasHardCoverNearSpot(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	for (UINT8 ubDir = NORTH; ubDir < NUM_WORLD_DIRECTIONS; ubDir += 2)
	{
		if (HasHardCoverInDirection(sSpot, bLevel, ubDir))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN IsSpotNearCorner(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	for (UINT8 ubDir = NORTH; ubDir < NUM_WORLD_DIRECTIONS; ubDir += 2)
	{
		if (!HasHardCoverInDirection(sSpot, bLevel, ubDir))
		{
			continue;
		}

		// Check both perpendicular directions for a passable 1-tile peek lane around the cover edge
		UINT8 ubPerpDirs[2];
		ubPerpDirs[0] = (UINT8)((ubDir + 2) % NUM_WORLD_DIRECTIONS);
		ubPerpDirs[1] = (UINT8)((ubDir + 6) % NUM_WORLD_DIRECTIONS);

		for (UINT8 i = 0; i < 2; i++)
		{
			INT32 sSide = NewGridNo(sSpot, (UINT16)DirectionInc(ubPerpDirs[i]));
			if (sSide == sSpot || TileIsOutOfBounds(sSide))
			{
				continue;
			}
			if (gubWorldMovementCosts[sSide][ubPerpDirs[i]][bLevel] >= TRAVELCOST_BLOCKED ||
				!IsLocationSittableExcludingPeople(sSide, bLevel))
			{
				continue;
			}

			INT32 sPeek = NewGridNo(sSide, (UINT16)DirectionInc(ubDir));
			if (sPeek != sSide && !TileIsOutOfBounds(sPeek) &&
				gubWorldMovementCosts[sPeek][ubDir][bLevel] < TRAVELCOST_BLOCKED &&
				!HasHardCoverInDirection(sSide, bLevel, ubDir))
			{
				return TRUE;
			}
		}
	}

	return FALSE;
}
// sevenfm_AI: end

// check if artillery strike was ordered by any team
BOOLEAN CheckArtilleryStrike( void )
{
	UINT32	uiBombIndex;
	OBJECTTYPE *pObj;

	// search all bombs
	for (uiBombIndex = 0; uiBombIndex < guiNumWorldBombs; uiBombIndex++)
	{
		if (gWorldBombs[ uiBombIndex ].fExists &&
			gWorldItems[ gWorldBombs[ uiBombIndex ].iItemIndex ].usFlags & WORLD_ITEM_ARMED_BOMB )
		{
			pObj = &( gWorldItems[ gWorldBombs[uiBombIndex].iItemIndex ].object );

			if( pObj && pObj->exists() && (*pObj)[0]->data.ubWireNetworkFlag & ANY_ARTILLERY_FLAG )
			{
				return TRUE;
			}
		}
	}

	return FALSE;
}

UINT8	CountNearbyFences(INT32 sSpot, INT8 bLevel)
{
	INT32	sTempGridNo;
	UINT8	ubDirection;
	UINT8	ubMovementCost;
	UINT8	ubFences = 0;

	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo(sSpot, DirectionInc(ubDirection));

		if (sTempGridNo != sSpot)
		{
			ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bLevel];

			if (ubMovementCost == TRAVELCOST_FENCE)
			{
				ubFences++;
			}
		}
	}

	return ubFences;
}

BOOLEAN	FindNearbyExplosiveStructure(INT32 sSpot, INT8 bLevel)
{
	INT32	sTempGridNo;
	UINT8	ubDirection;

	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo(sSpot, DirectionInc(ubDirection));

		if (sTempGridNo != sSpot)
		{
			if (FindStructFlag(sTempGridNo, bLevel, STRUCTURE_EXPLOSIVE))
			{
				return TRUE;
			}
		}
	}

	return FALSE;
}

UINT8 TerrainDensity( INT32 sSpot, INT8 bLevel, UINT8 ubDistance, BOOLEAN fGrass )
{
	if( TileIsOutOfBounds(sSpot) )
		return 0;

	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sCheckSpot = NOWHERE;
	INT32	sCountSpots = 0;
	INT32	sCountObstacles = 0;
	UINT16	usRoom1, usRoom2;

	STRUCTURE	*pCurrent;
	INT16	sDesiredLevel;

	// determine maximum horizontal limits
	sMaxLeft  = min( ubDistance, (sSpot % MAXCOL));
	sMaxRight = min( ubDistance, MAXCOL - ((sSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp   = min( ubDistance, (sSpot / MAXROW));
	sMaxDown = min( ubDistance, MAXROW - ((sSpot / MAXROW) + 1));

	// count obstacles
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sCheckSpot = sSpot + sXOffset + (MAXCOL * sYOffset);

			if ( TileIsOutOfBounds(sCheckSpot) )
			{
				continue;
			}

			if (InARoom(sSpot, &usRoom1) != InARoom(sCheckSpot, &usRoom2) || usRoom1 != usRoom2)
			{
				continue;
			}

			/*if( sSpot != sCheckSpot && 
				!LOS(sSpot, bLevel, sCheckSpot, bLevel, NO_DISTANCE_LIMIT) )
			{
				//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"LOS skip %d", sCheckSpot);
				continue;
			}*/

			sCountSpots++;

			if( !IsLocationSittableExcludingPeople( sCheckSpot, bLevel ) )
			{
				//ScreenMsg(FONT_LTGREEN, MSG_INTERFACE, L"add obstacle %d", sCheckSpot);
				sCountObstacles++;
			}

			if( fGrass && IsLocationSittableExcludingPeople( sCheckSpot, bLevel ) )
			{
				pCurrent = gpWorldLevelData[ sCheckSpot ].pStructureHead;

				if( bLevel > 0 )
					sDesiredLevel = STRUCTURE_ON_ROOF;
				else
					sDesiredLevel = STRUCTURE_ON_GROUND;

				if( pCurrent != NULL &&
					pCurrent->sCubeOffset == sDesiredLevel &&
					pCurrent->pDBStructureRef->pDBStructure->ubArmour == 4 )	// light vegetation
				{
					sCountObstacles++;
				}				
			}
		}
	}

	//ScreenMsg(FONT_LTGREEN, MSG_INTERFACE, L"total obstacles/spots %d/%d", sCountObstacles, sCountSpots);

	if( sCountSpots > 0 )
		return 100 * sCountObstacles / sCountSpots;
	else
		return 0;
}

UINT8	TerrainJungleDensity(INT32 sSpot, INT8 bLevel, UINT8 ubDistance)
{
	if (TileIsOutOfBounds(sSpot))
		return 0;

	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sCheckSpot = NOWHERE;
	INT32	sCountSpots = 0;
	INT32	sCamoSpots = 0;
	UINT16	usRoom1, usRoom2;

	// determine maximum horizontal limits
	sMaxLeft = min(ubDistance, (sSpot % MAXCOL));
	sMaxRight = min(ubDistance, MAXCOL - ((sSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp = min(ubDistance, (sSpot / MAXROW));
	sMaxDown = min(ubDistance, MAXROW - ((sSpot / MAXROW) + 1));

	// count camo spots
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sCheckSpot = sSpot + sXOffset + (MAXCOL * sYOffset);

			if (TileIsOutOfBounds(sCheckSpot))
			{
				continue;
			}

			if (InARoom(sSpot, &usRoom1) != InARoom(sCheckSpot, &usRoom2) || usRoom1 != usRoom2)
			{
				continue;
			}

			/*if (sSpot != sCheckSpot &&
				!LOS(sSpot, bLevel, sCheckSpot, bLevel, NO_DISTANCE_LIMIT))
			{
				continue;
			}*/

			if (!IsLocationSittableExcludingPeople(sCheckSpot, bLevel))
			{
				continue;
			}

			sCountSpots++;

			if (TerrainJungle(sCheckSpot, bLevel))
			{
				sCamoSpots++;
			}
		}
	}

	if (sCountSpots > 0)
		return 100 * sCamoSpots / sCountSpots;
	else
		return 0;
}

UINT8	TerrainDesertDensity(INT32 sSpot, INT8 bLevel, UINT8 ubDistance)
{
	if (TileIsOutOfBounds(sSpot))
		return 0;

	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sCheckSpot = NOWHERE;
	INT32	sCountSpots = 0;
	INT32	sCamoSpots = 0;
	UINT16	usRoom1, usRoom2;

	// determine maximum horizontal limits
	sMaxLeft = min(ubDistance, (sSpot % MAXCOL));
	sMaxRight = min(ubDistance, MAXCOL - ((sSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp = min(ubDistance, (sSpot / MAXROW));
	sMaxDown = min(ubDistance, MAXROW - ((sSpot / MAXROW) + 1));

	// count camo spots
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sCheckSpot = sSpot + sXOffset + (MAXCOL * sYOffset);

			if (TileIsOutOfBounds(sCheckSpot))
			{
				continue;
			}

			if (InARoom(sSpot, &usRoom1) != InARoom(sCheckSpot, &usRoom2) || usRoom1 != usRoom2)
			{
				continue;
			}

			/*if (sSpot != sCheckSpot &&
				!LOS(sSpot, bLevel, sCheckSpot, bLevel, NO_DISTANCE_LIMIT))
			{
				continue;
			}*/

			if (!IsLocationSittableExcludingPeople(sCheckSpot, bLevel))
			{
				continue;
			}

			sCountSpots++;

			if (TerrainDesert(sCheckSpot, bLevel))
			{
				sCamoSpots++;
			}
		}
	}

	if (sCountSpots > 0)
		return 100 * sCamoSpots / sCountSpots;
	else
		return 0;
}

UINT8	TerrainUrbanDensity(INT32 sSpot, INT8 bLevel, UINT8 ubDistance)
{
	if (TileIsOutOfBounds(sSpot))
		return 0;

	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sCheckSpot = NOWHERE;
	INT32	sCountSpots = 0;
	INT32	sCamoSpots = 0;
	UINT16	usRoom1, usRoom2;

	// determine maximum horizontal limits
	sMaxLeft = min(ubDistance, (sSpot % MAXCOL));
	sMaxRight = min(ubDistance, MAXCOL - ((sSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp = min(ubDistance, (sSpot / MAXROW));
	sMaxDown = min(ubDistance, MAXROW - ((sSpot / MAXROW) + 1));

	// count camo spots
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sCheckSpot = sSpot + sXOffset + (MAXCOL * sYOffset);

			if (TileIsOutOfBounds(sCheckSpot))
			{
				continue;
			}

			if (InARoom(sSpot, &usRoom1) != InARoom(sCheckSpot, &usRoom2) || usRoom1 != usRoom2)
			{
				continue;
			}

			/*if (sSpot != sCheckSpot &&
				!LOS(sSpot, bLevel, sCheckSpot, bLevel, NO_DISTANCE_LIMIT))
			{
				continue;
			}*/

			if (!IsLocationSittableExcludingPeople(sCheckSpot, bLevel))
			{
				continue;
			}

			sCountSpots++;

			if (TerrainUrban(sCheckSpot, bLevel))
			{
				sCamoSpots++;
			}
		}
	}

	if (sCountSpots > 0)
		return 100 * sCamoSpots / sCountSpots;
	else
		return 0;
}

UINT8	TerrainSnowDensity(INT32 sSpot, INT8 bLevel, UINT8 ubDistance)
{
	if (TileIsOutOfBounds(sSpot))
		return 0;

	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sCheckSpot = NOWHERE;
	INT32	sCountSpots = 0;
	INT32	sCamoSpots = 0;
	UINT16	usRoom1, usRoom2;

	// determine maximum horizontal limits
	sMaxLeft = min(ubDistance, (sSpot % MAXCOL));
	sMaxRight = min(ubDistance, MAXCOL - ((sSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp = min(ubDistance, (sSpot / MAXROW));
	sMaxDown = min(ubDistance, MAXROW - ((sSpot / MAXROW) + 1));

	// count camo spots
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sCheckSpot = sSpot + sXOffset + (MAXCOL * sYOffset);

			if (TileIsOutOfBounds(sCheckSpot))
			{
				continue;
			}

			if (InARoom(sSpot, &usRoom1) != InARoom(sCheckSpot, &usRoom2) || usRoom1 != usRoom2)
			{
				continue;
			}

			/*if (sSpot != sCheckSpot &&
				!LOS(sSpot, bLevel, sCheckSpot, bLevel, NO_DISTANCE_LIMIT))
			{
				continue;
			}*/

			if (!IsLocationSittableExcludingPeople(sCheckSpot, bLevel))
			{
				continue;
			}

			sCountSpots++;

			// no snow terrain type
			if (TerrainSnow(sCheckSpot, bLevel))
			{
				sCamoSpots++;
			}
		}
	}

	if (sCountSpots > 0)
		return 100 * sCamoSpots / sCountSpots;
	else
		return 0;
}

UINT8	TerrainDarknessDensity(INT32 sSpot, INT8 bLevel, UINT8 ubDistance)
{
	if (TileIsOutOfBounds(sSpot))
		return 0;

	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sCheckSpot = NOWHERE;
	INT32	sCountSpots = 0;
	INT32	sDarkSpots = 0;
	UINT16	usRoom1, usRoom2;

	// determine maximum horizontal limits
	sMaxLeft = min(ubDistance, (sSpot % MAXCOL));
	sMaxRight = min(ubDistance, MAXCOL - ((sSpot % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp = min(ubDistance, (sSpot / MAXROW));
	sMaxDown = min(ubDistance, MAXROW - ((sSpot / MAXROW) + 1));

	// count dark spots
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sCheckSpot = sSpot + sXOffset + (MAXCOL * sYOffset);

			if (TileIsOutOfBounds(sCheckSpot))
			{
				continue;
			}

			if (InARoom(sSpot, &usRoom1) != InARoom(sCheckSpot, &usRoom2) || usRoom1 != usRoom2)
			{
				continue;
			}

			/*if (sSpot != sCheckSpot &&
				!LOS(sSpot, bLevel, sCheckSpot, bLevel, NO_DISTANCE_LIMIT))
			{
				continue;
			}*/

			if (!IsLocationSittableExcludingPeople(sCheckSpot, bLevel))
			{
				continue;
			}

			sCountSpots++;

			// check night light level
			if(TerrainDark(sCheckSpot, bLevel))
			{
				sDarkSpots++;
			}
		}
	}

	if (sCountSpots > 0)
		return 100 * sDarkSpots / sCountSpots;
	else
		return 0;
}

BOOLEAN	TerrainJungle(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
		return FALSE;

	UINT8 ubTerrainType = GetTerrainTypeForGrid(sSpot, bLevel);
	if (ubTerrainType == LOW_GRASS || ubTerrainType == HIGH_GRASS || ubTerrainType == FLAT_GROUND)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN	TerrainDesert(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
		return FALSE;

	UINT8 ubTerrainType = GetTerrainTypeForGrid(sSpot, bLevel);
	if (ubTerrainType == DIRT_ROAD || ubTerrainType == TRAIN_TRACKS || ubTerrainType == FLAT_GROUND)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN TerrainUrban(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
		return FALSE;

	UINT8 ubTerrainType = GetTerrainTypeForGrid(sSpot, bLevel);
	if (ubTerrainType == FLAT_FLOOR || ubTerrainType == PAVED_ROAD)
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN TerrainSnow(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
		return FALSE;

	UINT8 ubTerrainType = GetTerrainTypeForGrid(sSpot, bLevel);
	return FALSE;
}

BOOLEAN TerrainDark(INT32 sSpot, INT8 bLevel)
{
	if (TileIsOutOfBounds(sSpot))
		return FALSE;

	UINT8 ubLightLevel = LightTrueLevel(sSpot, bLevel);

	if (ubLightLevel >= NORMAL_LIGHTLEVEL_NIGHT - 3)
	{
		return TRUE;
	}

	return FALSE;
}

// check that current loaded sector is town
BOOLEAN AICheckTown( void )
{
	// determine sector name
	UINT8 ubTownID = GetTownIdForSector( gWorldSectorX, gWorldSectorY );

	// not underground
	if(gbWorldSectorZ > 0)
	{
		return FALSE;
	}
	// check town sector
	if( ubTownID == BLANK_SECTOR )
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN AICheckSAM(void)
{
	return IsThisSectorASAMSector(gWorldSectorX, gWorldSectorY, gbWorldSectorZ);
}

UINT8 AISectorType(void)
{
	UINT8	ubSectorID = SECTOR(gWorldSectorX, gWorldSectorY);
	SECTORINFO *pSector = &SectorInfo[ubSectorID];
	UINT8	ubSectorType = PLAINS;
	if (pSector)
	{
		ubSectorType = pSector->ubTraversability[THROUGH_STRATEGIC_MOVE];
	}
	return ubSectorType;
}

// check that current loaded sector is underground
BOOLEAN AICheckUnderground( void )
{
	// not underground
	if(gbWorldSectorZ > 0)
	{
		return TRUE;
	}

	return FALSE;
}

UINT8 AIDirection(INT32 sSpot1, INT32 sSpot2)
{
	if(TileIsOutOfBounds(sSpot1) || TileIsOutOfBounds(sSpot2))
	{
		return DIRECTION_IRRELEVANT;
	}

	return atan8(CenterX(sSpot1),CenterY(sSpot1),CenterX(sSpot2),CenterY(sSpot2));
}

UINT8 SectorCurfew( BOOLEAN fNight )
{
	UINT8	ubSectorId = SECTOR(gWorldSectorX, gWorldSectorY);
	UINT8	ubSectorData = 0;

	ubSectorData = SectorExternalData[ubSectorId][gbWorldSectorZ].usCurfewValue;

	if ( fNight && NightLight() )			// suspicious at night
		ubSectorData = max( ubSectorData, 1 );

	if ( gbWorldSectorZ > 0 )	// underground we are always suspicious				
		ubSectorData = max( ubSectorData, 2 );

	return ubSectorData;
}

BOOLEAN DangerousSpot(SOLDIERTYPE *pSoldier)
{
	if(!pSoldier)
	{
		return FALSE;
	}

	BOOLEAN fDangerousSpot = FALSE;
	BOOLEAN fProneSightCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE);
	BOOLEAN fProneSightCoverUnlimited = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, TRUE);
	BOOLEAN fAnyCover = AnyCoverAtSpot(pSoldier, pSoldier->sGridNo);

	if (!fProneSightCover && !fAnyCover ||
		NightLight() && !AICheckNVG(pSoldier) && !fProneSightCoverUnlimited && !fAnyCover ||
		InLightAtNight(pSoldier->sGridNo, pSoldier->pathing.bLevel) && !fProneSightCoverUnlimited && pSoldier->aiData.bOrders != STATIONARY ||
		AICheckUnderAttack(pSoldier, pSoldier->sGridNo, TRUE))
	{
		fDangerousSpot = TRUE;
	}

	return fDangerousSpot;
}

BOOLEAN SafeSpot(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	if (!pSoldier)
	{
		return FALSE;
	}

	if(sSpot == NOWHERE)
	{
		sSpot = pSoldier->sGridNo;
	}

	INT8 bLevel = pSoldier->pathing.bLevel;
	BOOLEAN fSightCover = SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, FALSE);
	//BOOLEAN fUnlimitedSightCover = SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, TRUE);
	BOOLEAN fProneSightCover = SightCoverAtSpot(pSoldier, sSpot, ANIM_PRONE, FALSE);
	BOOLEAN fAnyCover = AnyCoverAtSpot(pSoldier, sSpot);

	if ((fSightCover || fProneSightCover && (fAnyCover || InARoom(sSpot, NULL) && bLevel == 0)) &&
		!AICheckSpotUnderAttack(pSoldier, sSpot, TRUE, TRUE) &&
		!InLightAtNight(sSpot, pSoldier->pathing.bLevel) &&
		!AICheckUnderAttack(pSoldier, sSpot, FALSE) &&
		!CorpseWarning(pSoldier, sSpot, pSoldier->pathing.bLevel))
	{
		return TRUE;
	}

	return FALSE;
}

BOOLEAN SafeMedicSpot(SOLDIERTYPE *pSoldier, INT32 sSpot)
{
	if (!pSoldier)
	{
		return FALSE;
	}

	INT8 bLevel = pSoldier->pathing.bLevel;

	/*if (CorpseWarning(pSoldier, sSpot, bLevel))
	{
		return FALSE;
	}*/
	
	// check sight cover at spot
	if (!SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, FALSE) ||
		AICheckSpotUnderAttack(pSoldier, sSpot, FALSE, TRUE) ||
		InLightAtNight(sSpot, pSoldier->pathing.bLevel))
	{
		return FALSE;
	}

	UINT8 ubDirection;
	INT32 sTempGridNo;
	UINT8 ubMovementCost;

	// check sight cover around spot
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempGridNo = NewGridNo(sSpot, DirectionInc(ubDirection));

		if (sTempGridNo != sSpot)
		{
			ubMovementCost = gubWorldMovementCosts[sTempGridNo][ubDirection][bLevel];

			if (ubMovementCost < TRAVELCOST_BLOCKED &&
				NewOKDestination(pSoldier, sTempGridNo, FALSE, bLevel) &&
				!SightCoverAtSpot(pSoldier, sTempGridNo, ANIM_STAND, FALSE))
			{
				return FALSE;
			}
		}
	}

	return TRUE;
}

UINT8 SectorBuildingPercent(void)
{
	INT32 iRoomTiles = 0;
	UINT8 ubPercent;

	//Loop though all the map elements
	for (INT32 cnt = 0; cnt < WORLD_MAX; cnt++)
	{
		if(!TileIsOutOfBounds(cnt) && GridNoOnVisibleWorldTile(cnt) && InARoom(cnt, NULL))
		{
			iRoomTiles++;
		}
	}

	ubPercent = 100 * iRoomTiles / WORLD_MAX;

	return ubPercent;
}

INT32 RoomSize(INT32 sSpot)
{
	UINT16 usSpotRoomNo, usRoomNo;
	INT32 iRoomSize = 0;
	
	if(TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	if (!InARoom(sSpot, &usSpotRoomNo))
	{
		return 0;
	}

	//Loop though all the map elements
	for (INT32 cnt = 0; cnt < WORLD_MAX; cnt++)
	{
		if (!TileIsOutOfBounds(cnt) && GridNoOnVisibleWorldTile(cnt) && InARoom(cnt, &usRoomNo) && usRoomNo == usSpotRoomNo)
		{
			iRoomSize++;
		}
	}

	return iRoomSize;
}

INT32 BuildingSize(INT32 sSpot)
{
	INT32 iBuildingSize = 0;

	if (TileIsOutOfBounds(sSpot))
	{
		return 0;
	}

	if (gubBuildingInfo[sSpot] == NO_BUILDING)
	{
		return 0;
	}

	//Loop though all the map elements
	for (INT32 cnt = 0; cnt < WORLD_MAX; cnt++)
	{
		if (!TileIsOutOfBounds(cnt) && 
			GridNoOnVisibleWorldTile(cnt) && 
			gubBuildingInfo[cnt] != NO_BUILDING &&
			gubBuildingInfo[cnt] == gubBuildingInfo[sSpot])
		{
			iBuildingSize++;
		}
	}

	return iBuildingSize;
}

BOOLEAN SameRoom(INT32 sSpot1, INT32 sSpot2)
{
	if (RoomNo(sSpot1) == RoomNo(sSpot2))
		return TRUE;

	return FALSE;
}

UINT16 RoomNo(INT32 sSpot)
{
	if (TileIsOutOfBounds(sSpot))
		return NO_ROOM;

	return gusWorldRoomInfo[sSpot];
}

UINT8 SpotDangerLevel(SOLDIERTYPE *pSoldier, INT32 sGridNo, INT8 bLevel)
{
	if (!pSoldier)
		return 0;

	if (TileIsOutOfBounds(sGridNo))
		return 0;

	BOOLEAN fAlerted = FALSE;
	BOOLEAN fGreen = FALSE;
	BOOLEAN fProfile = FALSE;
	BOOLEAN fNeutral = FALSE;
	UINT8 ubDangerLevel = 0;	

	if (pSoldier->aiData.bAlertStatus < STATUS_YELLOW)
		fGreen = TRUE;

	if (pSoldier->ubProfile != NO_PROFILE)
		fProfile = TRUE;

	if (pSoldier->aiData.bNeutral)
		fNeutral = TRUE;

	if ((pSoldier->aiData.bAlertStatus >= STATUS_RED || pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE))
		fAlerted = TRUE;	

	if (!fProfile && !fNeutral && NorthSpot(sGridNo, bLevel) ||
		!fProfile && fGreen && bLevel == 0 && CheckDoorNearGridno(sGridNo) ||
		Water(sGridNo, bLevel) && !pSoldier->IsFlanking() ||
		CorpseWarning(pSoldier, sGridNo, bLevel) > 1)		// sevenfm: count only fresh corpses
		ubDangerLevel = 1;

	if (fAlerted && !fNeutral && 
		(InLightAtNight(sGridNo, bLevel) || FindNearbyExplosiveStructure(sGridNo, bLevel)))
		ubDangerLevel = 2;

	// sevenfm: zombies avoid light, bloodcats avoid light when alerted
	if ((pSoldier->IsZombie() || pSoldier->IsBloodcat() && pSoldier->aiData.bAlertStatus >= STATUS_RED) && InLightAtNight(sGridNo, bLevel))
		ubDangerLevel = 2;

	if (DeepWater(sGridNo, bLevel) && !pSoldier->IsFlanking() ||
		RedSmokeDanger(sGridNo, bLevel))
		ubDangerLevel = 3;

	// sevenfm_AI: check gas on evaluated bLevel instead of pSoldier->pathing.bLevel
	if (InGasAtLevel(pSoldier, sGridNo, bLevel) ||
		FindBombNearby(pSoldier, sGridNo, BOMB_DETECTION_RANGE))
		ubDangerLevel = 4;

	return ubDangerLevel;
}

BOOLEAN CheckDangerousDirection(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	CHECKF(pSoldier);
	CHECKF(!TileIsOutOfBounds(sSpot));

	UINT32		uiLoop;
	SOLDIERTYPE *pOpponent;
	INT32		sThreatLoc;
	INT8		bThreatLevel;
	UINT16		usSightLimit;
	UINT16		usAdjustedSight;
	INT8		bKnowledge;
	INT16		sSightAdjustment;
	UINT8		ubDirection;

	// look through all opponents for those we know of
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[uiLoop];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || pOpponent->stats.bLife < OKLIFE)
		{
			continue;			// next merc
		}

		if (!ValidOpponent(pSoldier, pOpponent))
		{
			continue;
		}

		if (pOpponent->IsUnconscious() || pOpponent->IsEmptyVehicle())
		{
			continue;
		}

		bKnowledge = Knowledge(pSoldier, pOpponent->ubID);

		// if this opponent is unknown personally and publicly
		if (bKnowledge == NOT_HEARD_OR_SEEN)
		{
			continue;
		}

		// obtain opponent's location and level
		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);
		bThreatLevel = KnownLevel(pSoldier, pOpponent->ubID);

		// check that our knowledge is correct
		if (TileIsOutOfBounds(sThreatLoc))
		{
			continue;
		}

		//sSightAdjustment = GetSightAdjustment(pOpponent, pSoldier, sSpot, pSoldier->pathing.bLevel, ANIM_STAND);
		sSightAdjustment = GetSightAdjustment(pOpponent, sSpot, pSoldier->pathing.bLevel);

		gbForceWeaponNotReady = true;
		usSightLimit = pOpponent->GetMaxDistanceVisible(sSpot, pSoldier->pathing.bLevel, CALC_FROM_ALL_DIRS);
		gbForceWeaponNotReady = false;

		usAdjustedSight = max(min(1, usSightLimit), usSightLimit + usSightLimit * sSightAdjustment / 100);
		ubDirection = AIDirection(sThreatLoc, sSpot);

		if (PythSpacesAway(sSpot, sThreatLoc) <= usAdjustedSight &&
			(CountCorpsesInDirection(pSoldier, sThreatLoc, ubDirection, max(usAdjustedSight, DAY_VISION_RANGE), FALSE, TRUE) ||
			CountCorpsesInDirection(pSoldier, sThreatLoc, gOneCDirection[ubDirection], max(usAdjustedSight, DAY_VISION_RANGE), FALSE, TRUE) ||
			CountCorpsesInDirection(pSoldier, sThreatLoc, gOneCCDirection[ubDirection], max(usAdjustedSight, DAY_VISION_RANGE), FALSE, TRUE)) &&
			!AnyCoverFromSpot(sSpot, bLevel, sThreatLoc, bThreatLevel))
			//LocationToLocationLineOfSightTest(sThreatLoc, bThreatLevel, sSpot, bLevel, TRUE, usAdjustedSight, STANDING_LOS_POS, STANDING_LOS_POS))
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN FindFenceAroundSpot(INT32 sSpot)
{
	if (TileIsOutOfBounds(sSpot))
	{
		return FALSE;
	}

	UINT8 ubDirection;
	INT32 sTempSpot;

	// check adjacent locations
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempSpot = NewGridNo(sSpot, DirectionInc(ubDirection));

		if (sTempSpot != sSpot && (IsCuttableWireFenceAtGridNo(sTempSpot) || FindConcertina(sTempSpot)))
		{
			return TRUE;
		}
	}

	return FALSE;
}
