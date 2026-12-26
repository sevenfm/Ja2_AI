#include <stdlib.h>
#include "Isometric Utils.h"
#include "ai.h"
#include "AIInternals.h"
#include "los.h"
#include "Weapons.h"
#include "Opplist.h"
#include "pathai.h"
#include "items.h"
#include "World Items.h"
#include "Points.h"
#include "message.h"
#include "Map Edgepoints.h"
#include "renderworld.h"
#include "Render Fun.h"
#include "Boxing.h"
#include "Text.h"
#ifdef _DEBUG
#include "renderworld.h"
#include "video.h"
#endif
#include "worldman.h"
#include "strategicmap.h"
#include "environment.h"
#include "lighting.h"
#include "Buildings.h"
#include "GameSettings.h"
#include "Soldier Profile.h"
// sevenfm
#include "rotting corpses.h"
#include "vehicles.h"
#include "soldier macros.h"
#include "drugs and alcohol.h"
#include "WCheck.h"
#include "Feature/AIComplexity/AIComplexity.h"
#include "Feature/RoofClimbPoints/RoofClimbPoints.h"

////////////////////////////////////////////////////////////////////////////////////////////////////////
// SANDRO - all "APBPConstants[AP_CROUCH]" and "APBPConstants[AP_PRONE]" here    
//           were changed to GetAPsCrouch() and GetAPsProne()					 
//		  - also all "APBPConstants[AP_PICKUP_ITEM]" were replaced by GetBasicAPsToPickupItem()
////////////////////////////////////////////////////////////////////////////////////////////////////////

INT16 * gsCoverValue = NULL;
#ifdef _DEBUG

INT16	gsBestCover;
#ifndef PATHAI_VISIBLE_DEBUG
// NB Change this to true to get visible cover debug -- CJC
BOOLEAN gfDisplayCoverValues = FALSE;
#endif
#endif

INT16	gubAIPathCosts[AI_PATHCOST_DIM][AI_PATHCOST_DIM];

// sevenfm_AI: forward declaration for FindBestNearbyCover bounds helper
static void CalcGridSearchBounds(INT32 sCenterGridNo, INT32 iSearchRange, INT16 *psMaxLeft, INT16 *psMaxRight, INT16 *psMaxUp, INT16 *psMaxDown);

// sevenfm_AI: high-resolution timer for FindBestNearbyCover / FindSeekPositionSpot phase profiling (only queried when gfLogsEnabled; rebase QPC ticks to prevent INT64 multiplication overflow)
static INT64 GetLocPerfUs(void)
{
	static LARGE_INTEGER sFreq = { 0 };
	static LARGE_INTEGER sBase = { 0 };
	static BOOLEAN sfFreqInit = FALSE;
	if (!sfFreqInit)
	{
		QueryPerformanceFrequency(&sFreq);
		QueryPerformanceCounter(&sBase);
		sfFreqInit = TRUE;
	}
	if (sFreq.QuadPart > 0)
	{
		LARGE_INTEGER liNow;
		QueryPerformanceCounter(&liNow);
		return ((liNow.QuadPart - sBase.QuadPart) * 1000000LL) / sFreq.QuadPart + 1LL;
	}
	return (INT64)GetJA2Clock() * 1000LL;
}

// sevenfm_AI: symmetric night light cover penalty with signed diff to prevent UINT8 underflow
static INT32 ApplyNightLightCoverPenalty(INT32 iCoverValue, INT32 sGridNo, INT8 bLevel, BOOLEAN fNight, UINT8 ubBackgroundLightPercent)
{
	if (fNight && !InARoom(sGridNo, NULL))
	{
		INT32 iLightPercentDifference = (INT32)gGameExternalOptions.ubBrightnessVisionMod[LightTrueLevel(sGridNo, bLevel)] - (INT32)ubBackgroundLightPercent;

		if (iLightPercentDifference > 0)
		{
			if (iCoverValue >= 0)
			{
				iCoverValue -= (iCoverValue / 100) * iLightPercentDifference;
			}
			else
			{
				iCoverValue += (iCoverValue / 100) * iLightPercentDifference;
			}
		}
	}

	return iCoverValue;
}

INT32 CalcPercentBetter(INT32 iOldValue, INT32 iNewValue, INT32 iOldScale, INT32 iNewScale)
{
	INT32 iValueChange,iScaleSum,iPercentBetter;//,loopCnt,tempInt;

	// calculate how much better the new cover would be than the current cover
	iValueChange = iNewValue - iOldValue;


	// here, the change in cover HAS to be an improvement over current cover
	if (iValueChange <= 0)
	{
		return(NOWHERE);
	}

	iScaleSum = iOldScale + iNewScale;

	// here, the change in cover HAS to be an improvement over current cover
	if (iScaleSum <= 0)
	{
		return(NOWHERE);
	}

	iPercentBetter = (iValueChange * 100) / iScaleSum;

	return(iPercentBetter);
}

void AICenterXY( INT32 sGridNo, FLOAT * pdX, FLOAT * pdY )
{
	INT16		sXPos, sYPos;

	sXPos = sGridNo % WORLD_COLS;
	sYPos = sGridNo / WORLD_COLS;

	*pdX = (FLOAT) (sXPos * CELL_X_SIZE + CELL_X_SIZE / 2);
	*pdY = (FLOAT) (sYPos * CELL_Y_SIZE + CELL_Y_SIZE / 2);
}

INT8 CalcWorstCTGTForPosition( SOLDIERTYPE * pSoldier, UINT8 ubOppID, INT32 sOppGridNo, INT8 bLevel, INT32 iMyAPsLeft )
{
	// When considering a gridno for cover, we want to take into account cover if we
	// lie down, so we return the LOWEST chance to get through for that location.
	INT8		bCubeLevel, bThisCTGT,bWorstCTGT = 100;

	for (bCubeLevel = 1; bCubeLevel <= 3; bCubeLevel++)
	{
		switch (bCubeLevel)
		{
		case 1:
			if (iMyAPsLeft < GetAPsCrouch(MercPtrs[ubOppID],TRUE) + GetAPsProne(MercPtrs[ubOppID],TRUE))
			{
				continue;
			}
			break;
		case 2:
			if (iMyAPsLeft < GetAPsCrouch(MercPtrs[ubOppID],TRUE))
			{
				continue;
			}
			break;
		default:
			break;
		}

		bThisCTGT = SoldierToLocationChanceToGetThrough( pSoldier, sOppGridNo, bLevel, bCubeLevel, ubOppID );
		if (bThisCTGT < bWorstCTGT)
		{
			bWorstCTGT = bThisCTGT;
			// if there is perfect cover
			if (bWorstCTGT == 0)
				// then bail from the for loop, it can't possible get any better
				break;
		}
	}
	return( bWorstCTGT );
}

INT8 CalcCTGTForPosition(SOLDIERTYPE * pSoldier, UINT8 ubOppID, INT32 sOppGridNo, INT8 bLevel, INT32 iMyAPsLeft)
{
	// determine cover depending on APs left and movement mode
	/*INT8 bCTGT, bTotalCTGT;
	INT8 bMinCubeLevel;
	UINT8 ubCounter = 0;

	if (gusNPCMovementMode == CRAWLING ||
		gusNPCMovementMode == SWATTING && iMyAPsLeft >= GetAPsProne(MercPtrs[ubOppID], TRUE) + APBPConstants[AP_LOOK_CROUCHED] ||
		iMyAPsLeft >= GetAPsCrouch(MercPtrs[ubOppID], TRUE) + GetAPsProne(MercPtrs[ubOppID], TRUE) + APBPConstants[AP_LOOK_STANDING])
	{
		bMinCubeLevel = 1;
	}
	else if (gusNPCMovementMode == SWATTING ||
		iMyAPsLeft >= GetAPsCrouch(MercPtrs[ubOppID], TRUE) + APBPConstants[AP_LOOK_STANDING])
	{
		bMinCubeLevel = 2;
	}
	else
	{
		bMinCubeLevel = 3;
	}

	for (UINT8 cnt = bMinCubeLevel; cnt <= 3; cnt++)
	{
		bCTGT = AISoldierToLocationChanceToGetThrough(pSoldier, sOppGridNo, bLevel, cnt);
		bTotalCTGT += (4 - cnt) * bCTGT;
		ubCounter += (4 - cnt);

		if (bCTGT == 100)
		{
			break;
		}
	}
	
	return bTotalCTGT / ubCounter;*/

	// determine cover depending on APs left and movement mode
	INT8 bCTGT;
	INT8 bCubeLevel;

	if (gusNPCMovementMode == CRAWLING ||
		gusNPCMovementMode == SWATTING && iMyAPsLeft >= GetAPsProne(MercPtrs[ubOppID], TRUE) + APBPConstants[AP_LOOK_CROUCHED] ||
		iMyAPsLeft >= GetAPsCrouch(MercPtrs[ubOppID], TRUE) + GetAPsProne(MercPtrs[ubOppID], TRUE) + APBPConstants[AP_LOOK_STANDING])
	{
		bCubeLevel = 1;
	}
	else if (gusNPCMovementMode == SWATTING ||
		iMyAPsLeft >= GetAPsCrouch(MercPtrs[ubOppID], TRUE) + APBPConstants[AP_LOOK_STANDING])
	{
		bCubeLevel = 2;
	}
	else
	{
		bCubeLevel = 3;
	}

	bCTGT = AISoldierToLocationChanceToGetThrough(pSoldier, sOppGridNo, bLevel, bCubeLevel);

	return(bCTGT);
}

INT8 CalcAverageCTGTForPosition( SOLDIERTYPE * pSoldier, UINT8 ubOppID, INT32 sOppGridNo, INT8 bLevel, INT32 iMyAPsLeft )
{
	// When considering a gridno for cover, we want to take into account cover if we
	// lie down, so we return the LOWEST chance to get through for that location.
	INT8		bCubeLevel;
	INT32		iTotalCTGT = 0, bValidCubeLevels = 0;

	for (bCubeLevel = 1; bCubeLevel <= 3; bCubeLevel++)
	{
		switch (bCubeLevel)
		{
		case 1:
			if (iMyAPsLeft < GetAPsCrouch(MercPtrs[ubOppID],TRUE) + GetAPsProne(MercPtrs[ubOppID],TRUE))
			{
				continue;
			}
			break;
		case 2:
			if (iMyAPsLeft < GetAPsCrouch(MercPtrs[ubOppID],TRUE))
			{
				continue;
			}
			break;
		default:
			break;
		}
		iTotalCTGT += SoldierToLocationChanceToGetThrough( pSoldier, sOppGridNo, bLevel, bCubeLevel, ubOppID );
		bValidCubeLevels++;
	}
	iTotalCTGT /= bValidCubeLevels;
	return( (INT8) iTotalCTGT );
}

INT8 CalcCTGTForPositionNearby(SOLDIERTYPE *pSoldier, UINT8 ubOppID, INT32 sOppGridNo, INT8 bLevel, INT32 iMyAPsLeft)
{
	INT8	bCTGT, bBestCTGT = 0;
	UINT8	ubMovementCost;
	INT32	sTempSpot;
	UINT8	ubDirection;
	// sevenfm_AI: preserve shooter origin/coords across directions and check movement on shooter's elevation
	INT32	sOrigGridNo = pSoldier->sGridNo;
	FLOAT	dOrigX = pSoldier->dXPos;
	FLOAT	dOrigY = pSoldier->dYPos;
	INT8	bSoldierLevel = pSoldier->pathing.bLevel;

	// check adjacent reachable tiles
	for (ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
	{
		sTempSpot = NewGridNo(sOrigGridNo, DirectionInc(ubDirection));

		if (sTempSpot != sOrigGridNo && sTempSpot != sOppGridNo)
		{
			ubMovementCost = gubWorldMovementCosts[sTempSpot][ubDirection][bSoldierLevel];

			if (ubMovementCost < TRAVELCOST_BLOCKED && 
				!InWaterOrGas(pSoldier, sTempSpot) &&
				NewOKDestination(pSoldier, sTempSpot, FALSE, bSoldierLevel) )
			{
				// pretend he's standing at sTempSpot
				pSoldier->sGridNo = sTempSpot;
				AICenterXY(sTempSpot, &(pSoldier->dXPos), &(pSoldier->dYPos));

				bCTGT = CalcCTGTForPosition(pSoldier, ubOppID, sOppGridNo, bLevel, iMyAPsLeft);

				if (bCTGT > bBestCTGT)
				{
					bBestCTGT = bCTGT;
				}

				if (bCTGT == 100)
				{
					break;
				}
			}
		}
	}

	pSoldier->sGridNo = sOrigGridNo;
	pSoldier->dXPos = dOrigX;
	pSoldier->dYPos = dOrigY;

	return bBestCTGT;
}

INT8 CalcBestCTGT( SOLDIERTYPE *pSoldier, UINT8 ubOppID, INT32 sOppGridNo, INT8 bLevel, INT32 iMyAPsLeft )
{
	// NOTE: CTGT stands for "ChanceToGetThrough..."

	// using only ints for maximum execution speed here
	// CJC: Well, so much for THAT idea!
	INT32 sCentralGridNo, sAdjSpot, sNorthGridNo, sSouthGridNo, sCheckSpot;
	BOOLEAN sOKTest;

	INT8 bThisCTGT, bBestCTGT = 0;

	sCheckSpot = -1;

	sCentralGridNo = pSoldier->sGridNo;

	// precalculate these for speed
	// what was struct for?
	sOKTest = NewOKDestination( pSoldier, sCentralGridNo, IGNOREPEOPLE , bLevel );
	sNorthGridNo = NewGridNo( sCentralGridNo, DirectionInc(NORTH) );
	sSouthGridNo = NewGridNo( sCentralGridNo, DirectionInc(SOUTH) );

	// look into all 8 adjacent tiles & determine where the cover is the worst
	// Lalien: shouldn't this start at 0 than?
	for (UINT8 sDir = 0; sDir < NUM_WORLD_DIRECTIONS; sDir++)
	{
		// get the gridno of the adjacent spot lying in that direction
		sAdjSpot = NewGridNo( sCentralGridNo, DirectionInc( sDir ) );

		// if it wasn't out of bounds
		if (sAdjSpot != sCentralGridNo)
		{
			// if the adjacent spot can we walked on and isn't in water or gas
			if ( NewOKDestination( pSoldier, sAdjSpot, IGNOREPEOPLE, bLevel ) && !InWaterOrGas( pSoldier, sAdjSpot ))
			{
				switch (sDir)
				{
				case NORTH:
				case EAST:
				case SOUTH:
				case WEST:
					sCheckSpot = sAdjSpot;
					break;
				case NORTHEAST:
				case NORTHWEST:
					// spot to the NORTH is guaranteed to be in bounds since NE/NW was
					sCheckSpot = sNorthGridNo;
					break;
				case SOUTHEAST:
				case SOUTHWEST:
					// spot to the SOUTH is guaranteed to be in bounds since SE/SW was
					sCheckSpot = sSouthGridNo;
					break;
				}

				// ATE: OLD STUFF
				// if the adjacent gridno is reachable from the starting spot
				if ( NewOKDestination( pSoldier, sCheckSpot, FALSE, bLevel ) )
				{
					// the dude could move to this adjacent gridno, so put him there
					// "virtually" so we can calculate what our cover is from there

					// NOTE: GOTTA SET THESE 3 FIELDS *BACK* AFTER USING THIS FUNCTION!!!
					pSoldier->sGridNo = sAdjSpot;	 // pretend he's standing at 'sAdjSpot'
					AICenterXY( sAdjSpot, &(pSoldier->dXPos), &(pSoldier->dYPos) );
					bThisCTGT = CalcWorstCTGTForPosition( pSoldier, ubOppID, sOppGridNo, bLevel, iMyAPsLeft );
					if (bThisCTGT > bBestCTGT)
					{
						bBestCTGT = bThisCTGT;
						// if there is no cover
						if (bBestCTGT == 100)
							// then bail from the for loop, it can't possible get any better
							break;
					}
				}
			}
		}
	}

	return( bBestCTGT );
}


UINT8 NumberOfTeamMatesAdjacent( SOLDIERTYPE * pSoldier, INT32 sGridNo )
{
	UINT8	ubLoop, ubCount, ubWhoIsThere;
	INT32	sTempGridNo;

	ubCount = 0;

	for( ubLoop = 0; ubLoop < NUM_WORLD_DIRECTIONS; ubLoop++ )
	{
		sTempGridNo = NewGridNo( sGridNo, DirectionInc( ubLoop ) );

		if ( sTempGridNo != sGridNo )
		{
			ubWhoIsThere = WhoIsThere2( sTempGridNo, pSoldier->pathing.bLevel );

			if ( ubWhoIsThere != NOBODY && ubWhoIsThere != pSoldier->ubID && MercPtrs[ ubWhoIsThere ]->bTeam == pSoldier->bTeam )
			{
				ubCount++;
			}
		}
	}

	return( ubCount );
}

// sevenfm_AI: precomputed invariants and two-pass top-K helpers for FindBestNearbyCover/CalcCoverValue
#define COVER_TOPK_MAX 20

struct CoverThreatCache
{
	BOOLEAN	fHisGun;
	BOOLEAN	fHisInWaterOrGas;
	BOOLEAN	fMyCurrentCover;
	BOOLEAN	fCanCheckAttackLOS;
	BOOLEAN	fAllowNearbyCTGT;
	INT16	sHisMinAttackAP;
	INT8	bHisEndHeight;
	INT16	sMyKnownOppIndex;
	UINT32	uiHisOtherTargetsWeight;
	BOOLEAN	fHisKnowsMe;
	BOOLEAN	fHisPersonalRecentMe;
	UINT8	ubAdjCount;
	INT32	sAdjGridNo[NUM_WORLD_DIRECTIONS];
	UINT8	ubAdjDir[NUM_WORLD_DIRECTIONS];
	// sevenfm_AI: cached CTH/vision invariants for fast 2.5D Pass 1 pre-screening
	AIFastActorStats hisFastStats;
	INT16	sMyVis;
	INT16	sMyMaxVis;
};

struct CoverMyKnownOpp
{
	SOLDIERTYPE *pTarget;
	INT32	sTargetSpot;
	INT8	bTargetLevel;
	BOOLEAN	fPersonalRecent;
	BOOLEAN	fHelpless;
	INT16	sMyMaxVis;
};

struct CoverSearchContext
{
	SOLDIERTYPE *pMe;
	INT32	sOrigGridNo;
	INT8	bLevel;
	INT32	iMyThreatValue;
	BOOLEAN	fMyGun;
	UINT16	usMyGunRange;
	INT16	sMyMinAttackAPReady;
	INT16	sMyMinAttackAPRaise;
	UINT8	ubMinAPsForAttack;
	INT16	sAPsCrouch;
	INT16	sAPsProne;
	INT32	iRCD;
	UINT8	ubDiff;
	UINT8	ubCalcDiff;
	BOOLEAN	fAggressiveAI;
	BOOLEAN	fRushAttack;
	BOOLEAN	fDefendBuildings;
	BOOLEAN	fRetreat;
	BOOLEAN	fMortarOperator;
	BOOLEAN	fSpecialRole;
	BOOLEAN	fHasAdrenaline;
	BOOLEAN	fAttackedThisTurn;
	BOOLEAN	fCheckInitialAP;
	BOOLEAN	fMovementPenalty;
	BOOLEAN	fOrigInRoom;
	BOOLEAN	fOrigDeepWater;
	BOOLEAN	fOrigWater;
	BOOLEAN	fOrigExplosive;
	BOOLEAN	fOrigCorpseWarning;
	BOOLEAN	fOrigInLightAtNight;
	BOOLEAN	fOrigRedSmokeDanger;
	BOOLEAN	fHasClosestOpponent;
	BOOLEAN	fFriendsBlack;
	BOOLEAN	fSuccessfulAttack;
	BOOLEAN	fComplexAI;
	BOOLEAN	fAllowNearbyCTGTGlobal;
	BOOLEAN	fNight;
	UINT8	ubBackgroundLightPercent;
	BOOLEAN	fOriginalProneCover;
	BOOLEAN	fOriginalAnyCover;
	BOOLEAN	fUnderground;
	BOOLEAN	fHasWorldBombs;
	BOOLEAN	fHasArtilleryStrike;
	BOOLEAN	fIsZombie;
	// sevenfm_AI: active seek position preference for FindBestNearbyCover
	INT32	sSeekSpot;
	INT32	iOrigDistToSeekSpot;
	AIFastActorStats myFastStats;
	UINT32	uiEnemyLastTargetCount;
	INT32	sEnemyLastTarget[MAXMERCS];
	CoverThreatCache threats[MAXMERCS];
	UINT32	uiMyKnownOppCount;
	CoverMyKnownOpp myKnownOpps[MAXMERCS];
};

struct CoverCandidate
{
	INT32	sGridNo;
	INT32	iPathCost;
	INT32	iPass1Value;
	INT32	iPass1Scale;
	UINT8	ubPriority;
	BOOLEAN	fInSmoke;
	BOOLEAN	fCorpseWarning;
	UINT8	ubRedSmokeDanger;
	BOOLEAN	fExplosive;
	BOOLEAN	fWater;
};

static CoverSearchContext sCoverCtx;

// sevenfm_AI: forward declaration for active seek-position lookup in InitCoverSearchContext
static INT32 GetActiveSeekPositionForCover(SOLDIERTYPE *pSoldier, INT8 bLevel, BOOLEAN fDefendBuildings);

static BOOLEAN CheckSpotUnderAttackFast(const CoverSearchContext &ctx, INT32 sSpot)
{
	for (UINT32 uiLoop = 0; uiLoop < ctx.uiEnemyLastTargetCount; uiLoop++)
	{
		if (SpacesAway(sSpot, ctx.sEnemyLastTarget[uiLoop]) < 2)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static UINT32 CalcSingleAttackWeight(SOLDIERTYPE *pAttacker, INT32 sAttackerSpot, INT8 bAttackerLevel, BOOLEAN fAttackerHasGun,
	SOLDIERTYPE *pTarget, INT32 sTargetSpot, INT8 bTargetLevel, BOOLEAN fPersonalRecent, BOOLEAN fHelpless, BOOLEAN fKnownTargetCover, BOOLEAN fHasKnownTargetCover, INT16 sKnownCTH)
{
	INT32 sCloseDistance = max(1, (INT32)(TACTICAL_RANGE / 4));
	INT16 sRawDist = PythSpacesAway(sAttackerSpot, sTargetSpot);
	INT16 sDistance = max(sRawDist, (INT16)sCloseDistance);
	UINT32 uiWeight;

	if (fAttackerHasGun)
	{
		uiWeight = (sKnownCTH >= 0) ? (UINT32)sKnownCTH : (UINT32)AIEstimateCTH(pAttacker, pTarget, sAttackerSpot, sTargetSpot, FALSE);

		if (!fPersonalRecent)
		{
			uiWeight = uiWeight / 2;
		}

		BOOLEAN fTargetCover = fHasKnownTargetCover ? fKnownTargetCover : AnyCoverFromSpot(sTargetSpot, bTargetLevel, sAttackerSpot, bAttackerLevel);
		if (fTargetCover)
		{
			uiWeight -= uiWeight * 25 * min(TACTICAL_RANGE, sRawDist) / (TACTICAL_RANGE * 100);
		}

		if (fHelpless)
		{
			uiWeight = uiWeight / 2;
		}
	}
	else
	{
		uiWeight = (UINT32)(100 * sCloseDistance / max((INT16)1, sDistance));
	}

	return uiWeight;
}

static void ComputeMyAttackWeightsAtSpot(const CoverSearchContext &ctx, INT32 sMyGridNo, UINT32 *pWeights, UINT32 *pTotalWeight)
{
	UINT32 uiTotal = 0;

	for (UINT32 uiLoop = 0; uiLoop < ctx.uiMyKnownOppCount; uiLoop++)
	{
		const CoverMyKnownOpp &opp = ctx.myKnownOpps[uiLoop];
		UINT32 uiWeight = CalcSingleAttackWeight(ctx.pMe, sMyGridNo, ctx.bLevel, ctx.fMyGun,
			opp.pTarget, opp.sTargetSpot, opp.bTargetLevel, opp.fPersonalRecent, opp.fHelpless, FALSE, FALSE, -1);
		pWeights[uiLoop] = uiWeight;
		uiTotal += uiWeight;
	}

	*pTotalWeight = uiTotal;
}

static void InitCoverSearchContext(CoverSearchContext &ctx, SOLDIERTYPE *pSoldier, INT32 iMyThreatValue, BOOLEAN fNight, UINT8 ubBackgroundLightPercent)
{
	ctx.pMe = pSoldier;
	ctx.sOrigGridNo = pSoldier->sGridNo;
	ctx.bLevel = pSoldier->pathing.bLevel;
	ctx.iMyThreatValue = iMyThreatValue;
	ctx.fMyGun = AICheckHasGun(pSoldier);
	ctx.usMyGunRange = ctx.fMyGun ? AIGunRange(pSoldier) : 0;
	ctx.sMyMinAttackAPReady = AIGunMinAPsToShoot(pSoldier, FALSE) + APBPConstants[AP_CHANGE_FACING];
	ctx.sMyMinAttackAPRaise = AIGunMinAPsToShoot(pSoldier, TRUE) + APBPConstants[AP_CHANGE_FACING];

	INT32 sClosestOpponent = ClosestKnownOpponent(pSoldier, NULL, NULL);
	ctx.fHasClosestOpponent = !TileIsOutOfBounds(sClosestOpponent);
	ctx.ubMinAPsForAttack = ctx.fHasClosestOpponent ? (UINT8)min((INT16)255, ctx.sMyMinAttackAPRaise) : 0;

	ctx.sAPsCrouch = GetAPsCrouch(pSoldier, TRUE);
	ctx.sAPsProne = GetAPsProne(pSoldier, TRUE);
	ctx.iRCD = RangeChangeDesire(pSoldier);
	ctx.ubDiff = SoldierDifficultyLevel(pSoldier);
	ctx.fAggressiveAI = AggressiveAI(pSoldier);

	UINT16 usShortRange = TACTICAL_RANGE * 3 / 4;
	ctx.ubCalcDiff = ctx.ubDiff;
	if (ctx.usMyGunRange < usShortRange || ctx.fAggressiveAI)
	{
		ctx.ubCalcDiff = (UINT8)min((INT32)ctx.ubCalcDiff, max(1, 4 * (INT32)ctx.usMyGunRange / max(1, (INT32)usShortRange)));
	}

	ctx.fRushAttack = pSoldier->RushAttackAdvance();
	ctx.fDefendBuildings = (GarrisonDefendBuildings(pSoldier) && !pSoldier->RushAttackActive());
	ctx.fRetreat = pSoldier->RetreatActive();
	ctx.fMortarOperator = AIRoleMortarOperator(pSoldier);
	ctx.fSpecialRole = AISpecialRole(pSoldier);
	ctx.fHasAdrenaline = MercUnderTheInfluence(pSoldier, DRUG_TYPE_ADRENALINE);
	ctx.fAttackedThisTurn = pSoldier->FiredThisTurn();
	ctx.fCheckInitialAP = pSoldier->CheckInitialAP();
	ctx.fMovementPenalty = (pSoldier->aiData.bUnderFire || (pSoldier->usSoldierFlagMask2 & SOLDIER_ATTACKED_THIS_TURN));
	ctx.fOrigInRoom = InARoom(ctx.sOrigGridNo, NULL);
	ctx.fOrigDeepWater = DeepWater(ctx.sOrigGridNo, ctx.bLevel);
	ctx.fOrigWater = Water(ctx.sOrigGridNo, ctx.bLevel);
	ctx.fOrigExplosive = FindNearbyExplosiveStructure(ctx.sOrigGridNo, ctx.bLevel);
	ctx.fOrigCorpseWarning = (CorpseWarning(pSoldier, ctx.sOrigGridNo, ctx.bLevel) != 0);
	ctx.fOrigInLightAtNight = InLightAtNight(ctx.sOrigGridNo, ctx.bLevel);
	ctx.fUnderground = AICheckUnderground();
	ctx.fHasWorldBombs = (guiNumWorldBombs > 0);
	ctx.fHasArtilleryStrike = (gSkillTraitValues.fROAllowArtillery && gbWorldSectorZ == 0 && CheckArtilleryStrike());
	ctx.fOrigRedSmokeDanger = (ctx.fHasArtilleryStrike && RedSmokeDanger(ctx.sOrigGridNo, ctx.bLevel) != 0);
	// sevenfm_AI: early-exit query
	ctx.fFriendsBlack = AIQuery::HasFriendsBlack(pSoldier, sClosestOpponent);
	ctx.fSuccessfulAttack = AICheckSuccessfulAttack(pSoldier, TRUE);
	ctx.fComplexAI = AllowComplexAI(pSoldier);
	// sevenfm_AI: gate 4-direction nearby CTGT peek traces by dynamic complexity tier
	ctx.fAllowNearbyCTGTGlobal = AIComplexity::AllowNearbyCTGTCheck(pSoldier);
	ctx.fNight = fNight;
	ctx.ubBackgroundLightPercent = ubBackgroundLightPercent;
	ctx.fOriginalProneCover = FALSE;
	ctx.fOriginalAnyCover = FALSE;
	ctx.fIsZombie = pSoldier->IsZombie();
	// sevenfm_AI: prefer soldier's active seek position in FindBestNearbyCover
	ctx.sSeekSpot = GetActiveSeekPositionForCover(pSoldier, ctx.bLevel, ctx.fDefendBuildings);
	ctx.iOrigDistToSeekSpot = !TileIsOutOfBounds(ctx.sSeekSpot) ? PythSpacesAway(ctx.sOrigGridNo, ctx.sSeekSpot) : 0;
	InitAIFastActorStats(pSoldier, &ctx.myFastStats);

	// Precollect enemy sLastTarget spots for O(k) AICheckSpotUnderAttack(..., FALSE, FALSE)
	ctx.uiEnemyLastTargetCount = 0;
	for (UINT32 uiLoop = 0; uiLoop < guiNumMercSlots && ctx.uiEnemyLastTargetCount < MAXMERCS; uiLoop++)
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
		if (PublicKnowledge(pSoldier->bTeam, pOpponent->ubID) == NOT_HEARD_OR_SEEN &&
			PersonalKnowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN)
		{
			continue;
		}
		if (TileIsOutOfBounds(KnownLocation(pSoldier, pOpponent->ubID)))
		{
			continue;
		}
		if (!TileIsOutOfBounds(pOpponent->sLastTarget))
		{
			ctx.sEnemyLastTarget[ctx.uiEnemyLastTargetCount++] = pOpponent->sLastTarget;
		}
	}

	// Precollect all known opponents of pMe (for exact per-tile AIEstimateAttackWeight(pMe, ...))
	ctx.uiMyKnownOppCount = 0;
	for (UINT8 ubTeamLoop = 0; ubTeamLoop < MAXTEAMS; ubTeamLoop++)
	{
		if (!gTacticalStatus.Team[ubTeamLoop].bTeamActive || gTacticalStatus.Team[ubTeamLoop].bSide == pSoldier->bSide)
		{
			continue;
		}

		for (UINT8 ubIDLoop = gTacticalStatus.Team[ubTeamLoop].bFirstID; ubIDLoop <= gTacticalStatus.Team[ubTeamLoop].bLastID && ctx.uiMyKnownOppCount < MAXMERCS; ubIDLoop++)
		{
			SOLDIERTYPE *pTarget = MercPtrs[ubIDLoop];
			if (pTarget &&
				pTarget->bActive &&
				ValidOpponent(pSoldier, pTarget) &&
				Knowledge(pSoldier, pTarget->ubID) != NOT_HEARD_OR_SEEN)
			{
				CoverMyKnownOpp &opp = ctx.myKnownOpps[ctx.uiMyKnownOppCount++];
				opp.pTarget = pTarget;
				opp.sTargetSpot = KnownLocation(pSoldier, pTarget->ubID);
				if (TileIsOutOfBounds(opp.sTargetSpot))
				{
					opp.sTargetSpot = pTarget->sGridNo;
				}
				opp.bTargetLevel = KnownLevel(pSoldier, pTarget->ubID);
				INT8 bPersonal = PersonalKnowledge(pSoldier, pTarget->ubID);
				opp.fPersonalRecent = (bPersonal == SEEN_CURRENTLY || bPersonal == SEEN_THIS_TURN || bPersonal == SEEN_LAST_TURN);
				opp.fHelpless = (pTarget->IsCowering() || pTarget->IsUnconscious());
				opp.sMyMaxVis = GetAIFastVisDist(pSoldier, &ctx.myFastStats, opp.sTargetSpot, opp.bTargetLevel, TRUE);
			}
		}
	}

	// Precompute per-threat invariants, reachable adjacent peek spots, and opponent's base attack weights
	for (UINT32 uiLoop = 0; uiLoop < guiThreatCnt; uiLoop++)
	{
		CoverThreatCache &tc = ctx.threats[uiLoop];
		SOLDIERTYPE *pHim = Threat[uiLoop].pOpponent;
		INT32 sHisGridNo = Threat[uiLoop].sGridNo;
		INT8 bHisLevel = Threat[uiLoop].bLevel;

		tc.fHisGun = AICheckHasGun(pHim);
		tc.sHisMinAttackAP = AIGunMinAPsToShoot(pHim, FALSE) + APBPConstants[AP_CHANGE_FACING];
		tc.bHisEndHeight = pHim->AnimEndHeight();
		tc.fMyCurrentCover = AnyCoverFromSpot(ctx.sOrigGridNo, ctx.bLevel, sHisGridNo, bHisLevel);
		tc.fAllowNearbyCTGT = (Threat[uiLoop].iCertainty >= 60);
		InitAIFastActorStats(pHim, &tc.hisFastStats);
		tc.hisFastStats.bActorLevel = bHisLevel;
		tc.sMyVis = GetAIFastVisDist(pSoldier, &ctx.myFastStats, sHisGridNo, bHisLevel, FALSE);
		tc.sMyMaxVis = GetAIFastVisDist(pSoldier, &ctx.myFastStats, sHisGridNo, bHisLevel, TRUE);

		tc.fCanCheckAttackLOS = (Threat[uiLoop].bPersonalKnowledge == SEEN_CURRENTLY ||
			Threat[uiLoop].bPersonalKnowledge == SEEN_THIS_TURN ||
			Threat[uiLoop].bPersonalKnowledge == HEARD_THIS_TURN ||
			Threat[uiLoop].bPublicKnowledge == SEEN_CURRENTLY ||
			((Threat[uiLoop].bPersonalKnowledge == SEEN_LAST_TURN || Threat[uiLoop].bPersonalKnowledge == HEARD_LAST_TURN) &&
				Threat[uiLoop].sGridNo == pHim->sGridNo && Threat[uiLoop].bLevel == pHim->pathing.bLevel) ||
			pHim->ubID == pSoldier->ubPreviousAttackerID);

		tc.sMyKnownOppIndex = -1;
		for (UINT32 uiOpp = 0; uiOpp < ctx.uiMyKnownOppCount; uiOpp++)
		{
			if (ctx.myKnownOpps[uiOpp].pTarget->ubID == pHim->ubID)
			{
				tc.sMyKnownOppIndex = (INT16)uiOpp;
				break;
			}
		}

		// Temporarily set pHim elevation to known bHisLevel for accurate gas/adjacent/weight precomputation
		INT8 bHisRealLevel = pHim->pathing.bLevel;
		if (bHisRealLevel != bHisLevel)
		{
			pHim->pathing.bLevel = bHisLevel;
		}

		tc.fHisInWaterOrGas = (DeepWater(sHisGridNo, bHisLevel) || InGas(pHim, sHisGridNo));

		// Precompute reachable adjacent tiles around sHisGridNo (once per threat instead of per candidate tile)
		tc.ubAdjCount = 0;
		if (ctx.fAllowNearbyCTGTGlobal && tc.fAllowNearbyCTGT && !tc.fHisInWaterOrGas && !pHim->IsZombie() && tc.fHisGun)
		{
			for (UINT8 ubDirection = 0; ubDirection < NUM_WORLD_DIRECTIONS; ubDirection++)
			{
				INT32 sTempSpot = NewGridNo(sHisGridNo, DirectionInc(ubDirection));
				if (sTempSpot != sHisGridNo)
				{
					UINT8 ubMovementCost = gubWorldMovementCosts[sTempSpot][ubDirection][bHisLevel];
					if (ubMovementCost < TRAVELCOST_BLOCKED &&
						!InWaterOrGas(pHim, sTempSpot) &&
						NewOKDestination(pHim, sTempSpot, FALSE, bHisLevel))
					{
						tc.sAdjGridNo[tc.ubAdjCount] = sTempSpot;
						tc.ubAdjDir[tc.ubAdjCount] = ubDirection;
						tc.ubAdjCount++;
					}
				}
			}
		}

		// Precompute sum of AIEstimateAttackWeight(pHim, sHisGridNo, ...) for all targets EXCEPT pMe
		tc.uiHisOtherTargetsWeight = 0;
		tc.fHisKnowsMe = FALSE;
		tc.fHisPersonalRecentMe = FALSE;
		for (UINT8 ubTeamLoop = 0; ubTeamLoop < MAXTEAMS; ubTeamLoop++)
		{
			if (!gTacticalStatus.Team[ubTeamLoop].bTeamActive || gTacticalStatus.Team[ubTeamLoop].bSide == pHim->bSide)
			{
				continue;
			}

			for (UINT8 ubIDLoop = gTacticalStatus.Team[ubTeamLoop].bFirstID; ubIDLoop <= gTacticalStatus.Team[ubTeamLoop].bLastID; ubIDLoop++)
			{
				SOLDIERTYPE *pTarget = MercPtrs[ubIDLoop];
				if (pTarget &&
					pTarget->bActive &&
					ValidOpponent(pHim, pTarget) &&
					Knowledge(pHim, pTarget->ubID) != NOT_HEARD_OR_SEEN)
				{
					INT8 bPersonal = PersonalKnowledge(pHim, pTarget->ubID);
					BOOLEAN fPersonalRecent = (bPersonal == SEEN_CURRENTLY || bPersonal == SEEN_THIS_TURN || bPersonal == SEEN_LAST_TURN);

					if (pTarget->ubID == pSoldier->ubID)
					{
						tc.fHisKnowsMe = TRUE;
						tc.fHisPersonalRecentMe = fPersonalRecent;
					}
					else
					{
						INT32 sTargetSpot = KnownLocation(pHim, pTarget->ubID);
						if (TileIsOutOfBounds(sTargetSpot))
						{
							sTargetSpot = pTarget->sGridNo;
						}
						INT8 bTargetLevel = KnownLevel(pHim, pTarget->ubID);
						BOOLEAN fHelpless = (pTarget->IsCowering() || pTarget->IsUnconscious());
						tc.uiHisOtherTargetsWeight += CalcSingleAttackWeight(pHim, sHisGridNo, bHisLevel, tc.fHisGun,
							pTarget, sTargetSpot, bTargetLevel, fPersonalRecent, fHelpless, FALSE, FALSE, -1);
					}
				}
			}
		}

		if (bHisRealLevel != bHisLevel)
		{
			pHim->pathing.bLevel = bHisRealLevel;
		}
	}
}

static INT8 CalcCTGTForPositionNearbyFast(SOLDIERTYPE *pHim, const CoverThreatCache &tc, INT32 sHisGridNo, UINT8 ubOppID, INT32 sOppGridNo, INT8 bOppLevel, INT32 iMyAPsLeft)
{
	if (tc.ubAdjCount == 0)
	{
		return 0;
	}

	UINT8 ubDirToMe = AIDirection(sHisGridNo, sOppGridNo);
	UINT8 ubPeek1 = gOneCDirection[ubDirToMe];
	UINT8 ubPeek2 = gTwoCDirection[ubDirToMe];
	UINT8 ubPeek3 = gOneCCDirection[ubDirToMe];
	UINT8 ubPeek4 = gTwoCCDirection[ubDirToMe];

	FLOAT dOrigX = pHim->dXPos;
	FLOAT dOrigY = pHim->dYPos;
	INT8 bBestCTGT = 0;

	// Only evaluate the 4 flanking/peeking directions perpendicular/diagonal to the line of fire
	for (UINT8 ubIdx = 0; ubIdx < tc.ubAdjCount; ubIdx++)
	{
		UINT8 ubDir = tc.ubAdjDir[ubIdx];
		if (ubDir != ubPeek1 && ubDir != ubPeek2 && ubDir != ubPeek3 && ubDir != ubPeek4)
		{
			continue;
		}

		INT32 sTempSpot = tc.sAdjGridNo[ubIdx];
		if (sTempSpot == sOppGridNo)
		{
			continue;
		}

		pHim->sGridNo = sTempSpot;
		AICenterXY(sTempSpot, &(pHim->dXPos), &(pHim->dYPos));

		INT8 bCTGT = CalcCTGTForPosition(pHim, ubOppID, sOppGridNo, bOppLevel, iMyAPsLeft);
		if (bCTGT > bBestCTGT)
		{
			bBestCTGT = bCTGT;
			if (bBestCTGT == 100)
			{
				break;
			}
		}
	}

	pHim->sGridNo = sHisGridNo;
	pHim->dXPos = dOrigX;
	pHim->dYPos = dOrigY;

	return bBestCTGT;
}

// sevenfm_AI: begin - split direct 3D measurements from pure arithmetic scoring so Pass 2 skips CalcCTGTForPositionNearbyFast when direct score already fails to beat iBestCoverValue
struct CoverThreatDirectEval
{
	UINT32	uiThreatIndex;
	INT32	iRange;
	INT32	sNewDistance;
	INT8	bHisActualCTGT;
	INT8	bMyCTGT;
	UINT8	ubHisCTH;
	UINT8	ubMyCTH;
	UINT8	ubShootingChance;
	UINT8	ubMyAttackChance;
	UINT8	ubHisChance;
	BOOLEAN	fMySight;
	BOOLEAN	fHisSight;
	BOOLEAN	fMyCover;
	BOOLEAN	fEnemyCover;
	BOOLEAN	fCanCheckNearby;
};

static INT32 ScoreCoverThreatValues(const CoverSearchContext &ctx, INT32 sMyGridNo, INT32 iMyAPsLeft,
	const CoverThreatDirectEval &ev, INT8 bHisCTGT, BOOLEAN fSpotWater, INT32 *piOutThisScale, BOOLEAN *pfMayIncreaseWithHigherHisCTGT)
{
	SOLDIERTYPE *pMe = ctx.pMe;
	UINT32 uiThreatIndex = ev.uiThreatIndex;
	const CoverThreatCache &tc = ctx.threats[uiThreatIndex];
	SOLDIERTYPE *pHim = Threat[uiThreatIndex].pOpponent;
	INT32 sHisGridNo = Threat[uiThreatIndex].sGridNo;
	INT8 bMyLevel = ctx.bLevel;
	INT32 iRange = ev.iRange;
	INT32 sNewDistance = ev.sNewDistance;

	if (pfMayIncreaseWithHigherHisCTGT != NULL)
	{
		*pfMayIncreaseWithHigherHisCTGT = FALSE;
	}

	INT32 iHisPosValue = bHisCTGT * Threat[uiThreatIndex].iValue * Threat[uiThreatIndex].iAPs * ev.ubHisCTH / 100;
	INT32 iMyPosValue = ev.bMyCTGT * ctx.iMyThreatValue * iMyAPsLeft * ev.ubMyCTH / 100;

	if (iMyAPsLeft >= ctx.sAPsCrouch)
	{
		iHisPosValue -= (INT32)((INT64)5 * iHisPosValue * min(100, iRange) / (100 * 100));
		iMyPosValue += (INT32)((INT64)5 * iMyPosValue * min(100, iRange) / (100 * 100));
	}
	if (iMyAPsLeft >= ctx.sAPsProne + ctx.sAPsCrouch)
	{
		iHisPosValue -= (INT32)((INT64)10 * iHisPosValue * min(200, iRange) / (200 * 100));
		iMyPosValue += (INT32)((INT64)10 * iMyPosValue * min(200, iRange) / (200 * 100));
	}

	if (!pHim->IsZombie() && !ctx.fIsZombie)
	{
		UINT8 ubCoverBonus = 25;
		if (sNewDistance < (INT32)(DAY_VISION_RANGE / 2))
		{
			ubCoverBonus = (UINT8)(ubCoverBonus * 2 * sNewDistance / DAY_VISION_RANGE);
		}
		if (ev.fMyCover)
		{
			iHisPosValue -= iHisPosValue * ubCoverBonus / 100;
			iMyPosValue += iMyPosValue * ubCoverBonus / 100;
		}
		if (ev.fEnemyCover)
		{
			iHisPosValue += iHisPosValue * ubCoverBonus / 100;
			iMyPosValue -= iMyPosValue * ubCoverBonus / 100;
		}
	}

	INT16 sMinAttackAP = (WeaponReady(pMe) && sMyGridNo == ctx.sOrigGridNo) ? ctx.sMyMinAttackAPReady : ctx.sMyMinAttackAPRaise;
	BOOLEAN fMyAttack = (!ctx.fIsZombie && ctx.fMyGun && iMyAPsLeft >= sMinAttackAP);

	if (ev.fHisSight)
	{
		iHisPosValue += iHisPosValue / 4;
	}
	if (ev.fMySight)
	{
		iMyPosValue += iMyPosValue / 4;
	}

	if (!pHim->IsZombie() &&
		pHim->IsMercBodyType() &&
		tc.fHisGun &&
		AIDirection(sHisGridNo, sMyGridNo) != pHim->ubDirection &&
		(Threat[uiThreatIndex].bKnowledge == SEEN_CURRENTLY || Threat[uiThreatIndex].bKnowledge == SEEN_THIS_TURN || Threat[uiThreatIndex].bKnowledge == SEEN_LAST_TURN || Threat[uiThreatIndex].bKnowledge == HEARD_THIS_TURN || Threat[uiThreatIndex].bKnowledge == HEARD_LAST_TURN))
	{
		iHisPosValue -= iHisPosValue / 8;
	}

	iMyPosValue = iMyPosValue * ev.ubMyAttackChance / 100;
	iHisPosValue = iHisPosValue * ev.ubHisChance / 100;

	if (iMyPosValue > 0 && iMyAPsLeft < ctx.sAPsCrouch)
	{
		iMyPosValue -= (INT32)((INT64)iMyPosValue * (AIM_PENALTY_TARGET_CROUCHED + (iRange / CELL_X_SIZE)) / 100);
	}

	iMyPosValue = iMyPosValue * ev.ubShootingChance / 100;

	BOOLEAN fAdvance = FALSE;
	BOOLEAN fKeepDistance = TRUE;
	BOOLEAN fRetreatLocal = (ctx.fRetreat || pMe->HighShockLevel() || pMe->HighWoundShock());
	BOOLEAN fEnemyHelpless = (pHim->stats.bLife < OKLIFE || pHim->IsCowering() || pHim->IsUnconscious());
	BOOLEAN fHighMorale = (pMe->RushAttackActive() || ctx.fHasAdrenaline);

	if (pMe->aiData.bNeutral || ctx.fIsZombie || pMe->bBlindedCounter > 0)
	{
		fAdvance = FALSE;
		fKeepDistance = FALSE;
	}
	else if (pMe->IsMonster() || pMe->IsBloodcat())
	{
		fAdvance = TRUE;
		fKeepDistance = TRUE;
	}
	else
	{
		if ((!pHim->IsZombie() && !pHim->IsBloodcat() && tc.fHisGun || fEnemyHelpless) &&
			(ctx.usMyGunRange < sNewDistance || fEnemyHelpless || ev.fMyCover || fHighMorale) &&
			(sNewDistance > TACTICAL_RANGE / 2 || fMyAttack || fEnemyHelpless || sNewDistance > TACTICAL_RANGE / 4 && ev.fMyCover && !ev.fHisSight || sNewDistance > TACTICAL_RANGE / 4 && !ctx.fMyGun) &&
			!fSpotWater &&
			!(bMyLevel > 0 && RoofEdge(sMyGridNo)) &&
			(pMe->bTacticalOrder == TACTICAL_ORDER_NONE || pMe->bTacticalOrder == TACTICAL_ORDER_RUSH_ATTACK) &&
			!AICheckSpotTooFar(pMe, sHisGridNo))
		{
			fAdvance = TRUE;
		}

		// sevenfm_AI: disable forced closing-distance bonus (RangeChangeDesire advance) in GARRISON_AI_DEFEND_BUILDINGS
		if (ctx.fDefendBuildings)
		{
			fAdvance = FALSE;
		}

		if ((pMe->aiData.bAIMorale < MORALE_CONFIDENT || fRetreatLocal) &&
			!fHighMorale &&
			(ctx.fCheckInitialAP || ctx.fAttackedThisTurn) &&
			!fSpotWater &&
			ctx.fMyGun &&
			(ctx.usMyGunRange >= sNewDistance || fRetreatLocal) &&
			(ev.fMySight && (pHim->IsZombie() || pHim->IsBloodcat() || !tc.fHisGun) || (ev.fMyCover || !ev.fHisSight) && (ctx.fAttackedThisTurn || fRetreatLocal)))
		{
			fKeepDistance = FALSE;
		}
	}

	if (ctx.iRCD)
	{
		INT32 iRangeChange = Threat[uiThreatIndex].iOrigRange - iRange;
		if (iRangeChange)
		{
			INT32 iRangeFactor = (iRangeChange * ctx.iRCD) / 2;

			if (ctx.fAggressiveAI ||
				!ev.fMyCover &&
				(tc.fMyCurrentCover || ctx.fOrigInRoom) &&
				(pMe->aiData.bOrders != SEEKENEMY || pMe->aiData.bAIMorale < MORALE_FEARLESS || ctx.fSpecialRole) &&
				!ctx.fRushAttack &&
				!ctx.fHasAdrenaline &&
				ctx.usMyGunRange >= sNewDistance)
			{
				if (iRangeFactor < 0 && fKeepDistance && pfMayIncreaseWithHigherHisCTGT != NULL)
				{
					*pfMayIncreaseWithHigherHisCTGT = TRUE;
				}
				iRangeFactor = iRangeFactor * (100 - bHisCTGT * Threat[uiThreatIndex].iAPs / (2 * APBPConstants[AP_MAXIMUM])) / 100;
			}

			if (fAdvance && iRangeFactor > 0)
			{
				iMyPosValue += 100 * iRangeFactor * (4 - ctx.ubCalcDiff) / 4;
			}

			if (iRangeFactor > 0 && fAdvance)
			{
				iMyPosValue = (INT32)((INT64)iMyPosValue * (100 + iRangeFactor) / 100);
				iHisPosValue = (INT32)((INT64)100 * iHisPosValue / (100 + iRangeFactor));
			}
			else if (iRangeFactor < 0 && fKeepDistance)
			{
				iMyPosValue = (INT32)((INT64)100 * iMyPosValue / (100 - iRangeFactor));
				iHisPosValue = (INT32)((INT64)iHisPosValue * (100 - iRangeFactor) / 100);
			}
		}
	}

	if ((INT64)iMyPosValue + (INT64)iHisPosValue > 0 && fMyAttack)
	{
		iHisPosValue -= (INT32)(((INT64)iHisPosValue * (INT64)iMyPosValue) / ((INT64)iMyPosValue + (INT64)iHisPosValue));
	}

	INT32 iReductionFactor = ((MAX_THREAT_RANGE - iRange) * Threat[uiThreatIndex].iCertainty) / MAX_THREAT_RANGE;

	INT32 iThisScale = max(iMyPosValue, iHisPosValue) / 100;
	iThisScale = (iThisScale * iReductionFactor) / 100;
	*piOutThisScale = iThisScale;

	INT32 iCoverValue = (iMyPosValue - iHisPosValue) / 100;
	iCoverValue = (iCoverValue * iReductionFactor) / 100;

	return iCoverValue;
}

static void MeasureCoverThreatDirect(const CoverSearchContext &ctx, INT32 sMyGridNo, INT32 iMyAPsLeft,
	UINT32 uiThreatIndex, INT32 iRange, UINT8 ubMyAttackChance, CoverThreatDirectEval *pOut)
{
	SOLDIERTYPE *pMe = ctx.pMe;
	const CoverThreatCache &tc = ctx.threats[uiThreatIndex];
	SOLDIERTYPE *pHim = Threat[uiThreatIndex].pOpponent;
	INT32 sHisGridNo = Threat[uiThreatIndex].sGridNo;
	INT8 bHisLevel = Threat[uiThreatIndex].bLevel;
	INT8 bMyLevel = ctx.bLevel;
	INT32 sNewDistance = PythSpacesAway(sMyGridNo, sHisGridNo);

	INT32 sMyRealGridNo = pMe->sGridNo;
	FLOAT dMyX = pMe->dXPos;
	FLOAT dMyY = pMe->dYPos;

	INT32 sHisRealGridNo = pHim->sGridNo;
	FLOAT dHisX = pHim->dXPos;
	FLOAT dHisY = pHim->dYPos;
	INT8 bHisRealLevel = pHim->pathing.bLevel;

	INT16 sTempX, sTempY;
	if (pMe->sGridNo != sMyGridNo)
	{
		pMe->sGridNo = sMyGridNo;
		ConvertGridNoToCenterCellXY(sMyGridNo, &sTempX, &sTempY);
		pMe->dXPos = (FLOAT)sTempX;
		pMe->dYPos = (FLOAT)sTempY;
	}
	if (pHim->sGridNo != sHisGridNo)
	{
		pHim->sGridNo = sHisGridNo;
		ConvertGridNoToCenterCellXY(sHisGridNo, &sTempX, &sTempY);
		pHim->dXPos = (FLOAT)sTempX;
		pHim->dYPos = (FLOAT)sTempY;
	}
	if (pHim->pathing.bLevel != bHisLevel)
	{
		pHim->pathing.bLevel = bHisLevel;
	}

	INT8 bHisActualCTGT = 0;
	INT8 bMyCTGT = 0;
	UINT8 ubHisCTH = 100;
	UINT8 ubMyCTH = 100;
	UINT8 ubFriendlyFireChance = 0;
	BOOLEAN fHisMeleeOrZombie = (pHim->IsZombie() || !tc.fHisGun);
	BOOLEAN fMyMeleeOrZombie = (ctx.fIsZombie || !ctx.fMyGun);
	BOOLEAN fCanCheckNearby = FALSE;

	if (fHisMeleeOrZombie)
	{
		if (sNewDistance < TACTICAL_RANGE / 2)
		{
			bHisActualCTGT = (INT8)(100 - 150 * sNewDistance / TACTICAL_RANGE);
		}
		else
		{
			bHisActualCTGT = (INT8)(100 * TACTICAL_RANGE * TACTICAL_RANGE / (16 * max(1, sNewDistance * sNewDistance)));
		}
		ubHisCTH = 100;
	}
	else
	{
		if (tc.fHisInWaterOrGas)
		{
			bHisActualCTGT = 0;
		}
		else
		{
			bHisActualCTGT = CalcCTGTForPosition(pHim, pMe->ubID, sMyGridNo, bMyLevel, iMyAPsLeft);
		}

		if (bHisActualCTGT < 100 &&
			ctx.fAllowNearbyCTGTGlobal &&
			tc.fAllowNearbyCTGT &&
			tc.ubAdjCount > 0 &&
			iRange <= TACTICAL_RANGE * CELL_X_SIZE * 3 / 2)
		{
			fCanCheckNearby = TRUE;
		}

		ubHisCTH = AIEstimateCTH(pHim, pMe, sHisGridNo, sMyGridNo, ctx.fMovementPenalty);
	}

	if (fMyMeleeOrZombie)
	{
		if (sNewDistance < TACTICAL_RANGE / 2)
		{
			bMyCTGT = (INT8)(100 - 150 * sNewDistance / TACTICAL_RANGE);
		}
		else
		{
			bMyCTGT = (INT8)(100 * TACTICAL_RANGE * TACTICAL_RANGE / (16 * max(1, sNewDistance * sNewDistance)));
		}
		ubMyCTH = 100;
	}
	else
	{
		if (DeepWater(sMyGridNo, bMyLevel) || InGas(pMe, sMyGridNo))
		{
			bMyCTGT = 0;
		}
		else
		{
			gUnderFire.Clear();
			gUnderFire.Enable();
			INT8 bMyCTGT1 = AISoldierToLocationChanceToGetThrough(pMe, sHisGridNo, bHisLevel, 1);
			gUnderFire.Disable();
			ubFriendlyFireChance = gUnderFire.Chance(pMe->bTeam, pMe->bSide, TRUE);

			INT8 bMyCTGT2 = (bMyCTGT1 < 100) ? AISoldierToLocationChanceToGetThrough(pMe, sHisGridNo, bHisLevel, 2) : 100;
			INT8 bMyCTGT3 = (bMyCTGT2 < 100) ? AISoldierToLocationChanceToGetThrough(pMe, sHisGridNo, bHisLevel, 3) : 100;

			bMyCTGT = (3 * bMyCTGT1 + 2 * bMyCTGT2 + bMyCTGT3) / 6;

			if (ubFriendlyFireChance > MIN_CHANCE_TO_ACCIDENTALLY_HIT_SOMEONE)
			{
				bMyCTGT = 1;
			}
		}

		ubMyCTH = AIEstimateCTH(pMe, pHim, sMyGridNo, sHisGridNo, FALSE);
	}

	UINT8 ubShootingChance = (ubFriendlyFireChance > 0) ? 50 : 100;

	BOOLEAN fMySight = FALSE;
	BOOLEAN fHisSight = FALSE;
	UINT16 usTrueState = pMe->usAnimState;
	pMe->usAnimState = STANDING;
	if (LOS_Soldier(pMe, pHim, LOS_READY, CALC_FROM_ALL_DIRS))
	{
		fMySight = TRUE;
	}
	pMe->usAnimState = usTrueState;

	usTrueState = pHim->usAnimState;
	pHim->usAnimState = STANDING;
	if (LOS_Soldier(pHim, pMe, LOS_UNREADY, CALC_FROM_ALL_DIRS))
	{
		fHisSight = TRUE;
	}
	pHim->usAnimState = usTrueState;

	BOOLEAN fMyCover = AnyCoverFromSpot(sMyGridNo, bMyLevel, sHisGridNo, bHisLevel);
	BOOLEAN fEnemyCover = AnyCoverFromSpot(sHisGridNo, bHisLevel, sMyGridNo, bMyLevel);

	UINT8 ubHisChance = 100;
	if (tc.fHisKnowsMe)
	{
		INT16 sKnownHisCTH = (!fHisMeleeOrZombie && !ctx.fMovementPenalty) ? (INT16)ubHisCTH : -1;
		UINT32 uiMeWeight = CalcSingleAttackWeight(pHim, sHisGridNo, bHisLevel, tc.fHisGun,
			pMe, sMyGridNo, bMyLevel, tc.fHisPersonalRecentMe, (pMe->IsCowering() || pMe->IsUnconscious()), fMyCover, TRUE, sKnownHisCTH);
		UINT32 uiTotalWeight = tc.uiHisOtherTargetsWeight + uiMeWeight;
		if (uiTotalWeight > 0)
		{
			UINT32 uiAttackWeight = 100 * uiMeWeight / uiTotalWeight;
			ubHisChance = (UINT8)max((UINT32)1, min((UINT32)100, uiAttackWeight));
		}
	}
	else if (tc.uiHisOtherTargetsWeight > 0)
	{
		UINT32 uiAttackWeight = 100 * 100 / tc.uiHisOtherTargetsWeight;
		ubHisChance = (UINT8)max((UINT32)1, min((UINT32)100, uiAttackWeight));
	}

	if (!TileIsOutOfBounds(sMyRealGridNo))
	{
		pMe->sGridNo = sMyRealGridNo;
		pMe->dXPos = dMyX;
		pMe->dYPos = dMyY;
	}
	if (!TileIsOutOfBounds(sHisRealGridNo))
	{
		pHim->sGridNo = sHisRealGridNo;
		pHim->dXPos = dHisX;
		pHim->dYPos = dHisY;
	}
	pHim->pathing.bLevel = bHisRealLevel;

	pOut->uiThreatIndex = uiThreatIndex;
	pOut->iRange = iRange;
	pOut->sNewDistance = sNewDistance;
	pOut->bHisActualCTGT = bHisActualCTGT;
	pOut->bMyCTGT = bMyCTGT;
	pOut->ubHisCTH = ubHisCTH;
	pOut->ubMyCTH = ubMyCTH;
	pOut->ubShootingChance = ubShootingChance;
	pOut->ubMyAttackChance = ubMyAttackChance;
	pOut->ubHisChance = ubHisChance;
	pOut->fMySight = fMySight;
	pOut->fHisSight = fHisSight;
	pOut->fMyCover = fMyCover;
	pOut->fEnemyCover = fEnemyCover;
	pOut->fCanCheckNearby = fCanCheckNearby;
}
// sevenfm_AI: end

static INT32 ApplySpotCoverModifiers(const CoverSearchContext &ctx, INT32 iCoverValue, INT32 sGridNo,
	BOOLEAN fProneCover, BOOLEAN fAnyCover, BOOLEAN fInSmoke, BOOLEAN fCorpseWarning, UINT8 ubRedSmokeDanger, BOOLEAN fExplosive, BOOLEAN fWater)
{
	SOLDIERTYPE *pSoldier = ctx.pMe;
	BOOLEAN fInRoom = InARoom(sGridNo, NULL);

	if (!fAnyCover)
	{
		iCoverValue -= abs(iCoverValue) * NumberOfTeamMatesAdjacent(pSoldier, sGridNo) / 10;
	}

	if (fProneCover && !fInSmoke && !ctx.fRushAttack && !ctx.fAggressiveAI)
	{
		iCoverValue += abs(iCoverValue) / max(2, 2 * ctx.iRCD);
	}

	if (fInSmoke)
	{
		iCoverValue -= abs(iCoverValue) / 4;
	}

	if (!fAnyCover)
	{
		UINT8 ubNearbyFriends = min(5, CountNearbyFriends(pSoldier, sGridNo, DAY_VISION_RANGE / 8));
		iCoverValue -= ubNearbyFriends * abs(iCoverValue) / (10 - ctx.ubDiff);
	}

	if (fCorpseWarning)
	{
		iCoverValue -= abs(iCoverValue) / (8 - ctx.ubDiff);
	}

	if (pSoldier->aiData.bUnderFire &&
		fAnyCover &&
		!fCorpseWarning &&
		!CheckSpotUnderAttackFast(ctx, sGridNo))
	{
		iCoverValue += abs(iCoverValue) / 8;
	}

	if (!ctx.fUnderground &&
		ctx.bLevel == 0 &&
		ctx.fMortarOperator &&
		fInRoom)
	{
		iCoverValue -= abs(iCoverValue) / 2;
	}

	if (ubRedSmokeDanger > 0)
	{
		iCoverValue -= abs(iCoverValue) * ubRedSmokeDanger / 100;
	}

	if (pSoldier->aiData.bAttitude == DEFENSIVE &&
		fInRoom &&
		fProneCover)
	{
		iCoverValue += abs(iCoverValue) / 4;
	}

	if (fProneCover && TerrainCamoAtSpot(pSoldier, sGridNo, ctx.bLevel) && !ctx.fRushAttack && !ctx.fAggressiveAI)
	{
		iCoverValue += abs(iCoverValue) / 8;
	}

	if (fWater)
	{
		iCoverValue -= abs(iCoverValue) / 2;
	}

	if (fExplosive)
	{
		iCoverValue -= 4 * abs(iCoverValue) / (8 - ctx.ubDiff);
	}

	if (ctx.bLevel > 0 && RoofEdge(sGridNo))
	{
		iCoverValue -= abs(iCoverValue) / 2;
	}

	// sevenfm_AI: GARRISON_AI_DEFEND_BUILDINGS hide modifiers (penalize outdoor ground tiles, lightly favor indoor windows/corners)
	if (ctx.fDefendBuildings)
	{
		if (ctx.bLevel == 0 && !fInRoom && !ctx.fMortarOperator)
		{
			iCoverValue -= abs(iCoverValue) / 2;
		}
		else if (ctx.bLevel == 0 && fInRoom)
		{
			if (IsSpotNearWindow(sGridNo))
			{
				iCoverValue += abs(iCoverValue) / 8;
			}
			else if (IsSpotNearCorner(sGridNo, ctx.bLevel))
			{
				iCoverValue += abs(iCoverValue) / 10;
			}
		}
	}

	iCoverValue = ApplyNightLightCoverPenalty(iCoverValue, sGridNo, ctx.bLevel, ctx.fNight, ctx.ubBackgroundLightPercent);

	// sevenfm_AI: prefer active seek position (+25% exact tile, +10% safe cover tiles moving closer to it)
	if (!TileIsOutOfBounds(ctx.sSeekSpot))
	{
		if (sGridNo == ctx.sSeekSpot)
		{
			iCoverValue += abs(iCoverValue) / 4;
		}
		else if (sGridNo != ctx.sOrigGridNo &&
			ctx.sOrigGridNo != ctx.sSeekSpot &&
			(fAnyCover || fProneCover) &&
			PythSpacesAway(sGridNo, ctx.sSeekSpot) < ctx.iOrigDistToSeekSpot)
		{
			iCoverValue += abs(iCoverValue) / 10;
		}
	}

	return iCoverValue;
}

static BOOLEAN CheckCoverTileRejected(const CoverSearchContext &ctx, INT32 sGridNo, INT32 iPathCost,
	BOOLEAN fProneCover, BOOLEAN fSightCover, BOOLEAN fAnyCover, BOOLEAN fInSmoke, BOOLEAN fCorpseWarning)
{
	SOLDIERTYPE *pSoldier = ctx.pMe;

	if (ctx.fRetreat)
	{
		if (ctx.fOriginalAnyCover && !fAnyCover)
		{
			return TRUE;
		}
		if (ctx.fOriginalProneCover && !fProneCover)
		{
			return TRUE;
		}
	}

	if (pSoldier->aiData.bAlertStatus >= STATUS_RED &&
		!fAnyCover &&
		ctx.fOriginalAnyCover &&
		(pSoldier->bTilesMoved > 0 || pSoldier->bInitialActionPoints - pSoldier->bActionPoints > APBPConstants[MAX_AP_CARRIED]) &&
		!ctx.fRushAttack &&
		!ctx.fAggressiveAI)
	{
		return TRUE;
	}

	if (pSoldier->aiData.bAlertStatus >= STATUS_RED &&
		ctx.fMyGun &&
		!ctx.fRushAttack &&
		!ctx.fAggressiveAI &&
		!fProneCover &&
		!fAnyCover &&
		ctx.fOriginalProneCover &&
		pSoldier->bActionPoints >= ctx.ubMinAPsForAttack &&
		pSoldier->bActionPoints - iPathCost < ctx.ubMinAPsForAttack)
	{
		return TRUE;
	}

	if (pSoldier->aiData.bAlertStatus == STATUS_RED &&
		!ctx.fRushAttack &&
		!ctx.fAggressiveAI &&
		!fInSmoke &&
		fCorpseWarning &&
		!ctx.fOrigCorpseWarning &&
		(ctx.fOriginalProneCover || ctx.fOriginalAnyCover || ctx.fOrigInRoom && ctx.bLevel == 0) &&
		!pSoldier->aiData.bUnderFire &&
		ctx.fHasClosestOpponent &&
		!ctx.fFriendsBlack &&
		!ctx.fSuccessfulAttack)
	{
		return TRUE;
	}

	if (pSoldier->aiData.bAlertStatus == STATUS_RED &&
		!ctx.fRushAttack &&
		!fInSmoke &&
		InLightAtNight(sGridNo, ctx.bLevel) &&
		!ctx.fOrigInLightAtNight &&
		(ctx.fOriginalProneCover || ctx.fOriginalAnyCover || ctx.fOrigInRoom && ctx.bLevel == 0) &&
		!pSoldier->aiData.bUnderFire &&
		ctx.fHasClosestOpponent &&
		!ctx.fFriendsBlack)
	{
		return TRUE;
	}

	if (ctx.fIsZombie && !fSightCover)
	{
		return TRUE;
	}

	return FALSE;
}

static BOOLEAN CanAttackAnyThreatFromSpot(const CoverSearchContext &ctx, INT32 sGridNo)
{
	if (!ctx.fMyGun)
	{
		return FALSE;
	}

	INT32 sMaxGunDist = (INT32)ctx.usMyGunRange * 3 / 2;
	for (UINT32 uiLoop = 0; uiLoop < guiThreatCnt; uiLoop++)
	{
		const CoverThreatCache &tc = ctx.threats[uiLoop];
		if (!tc.fCanCheckAttackLOS)
		{
			continue;
		}
		if (PythSpacesAway(Threat[uiLoop].sGridNo, sGridNo) > sMaxGunDist)
		{
			continue;
		}
		if (LOS_SoldierPos(ctx.pMe, sGridNo, ctx.bLevel, ANIM_STAND, Threat[uiLoop].pOpponent, Threat[uiLoop].sGridNo, Threat[uiLoop].bLevel, tc.bHisEndHeight, LOS_NORMAL, CALC_FROM_ALL_DIRS))
		{
			return TRUE;
		}
	}

	return FALSE;
}

// sevenfm_AI: begin - side-effect-free fast 2.5D Pass 1 pre-screen helpers for FindBestNearbyCover (exact 3D verification remains in Pass 2)
static BOOLEAN CanAttackAnyThreatFromSpotFast25D(const CoverSearchContext &ctx, INT32 sGridNo)
{
	if (!ctx.fMyGun)
	{
		return FALSE;
	}

	INT32 sMaxGunDist = (INT32)ctx.usMyGunRange * 3 / 2;
	for (UINT32 uiLoop = 0; uiLoop < guiThreatCnt; uiLoop++)
	{
		const CoverThreatCache &tc = ctx.threats[uiLoop];
		if (!tc.fCanCheckAttackLOS)
		{
			continue;
		}
		if (PythSpacesAway(Threat[uiLoop].sGridNo, sGridNo) > sMaxGunDist)
		{
			continue;
		}
		if (FastLOS25DCheck(sGridNo, ctx.bLevel, ANIM_STAND, Threat[uiLoop].sGridNo, Threat[uiLoop].bLevel, tc.bHisEndHeight, sMaxGunDist, FALSE))
		{
			return TRUE;
		}
	}

	return FALSE;
}

static void ComputeMyAttackWeightsAtSpotFast25D(const CoverSearchContext &ctx, INT32 sMyGridNo, UINT32 *pWeights, UINT32 *pTotalWeight)
{
	UINT32 uiTotal = 0;
	INT32 sCloseDistance = max(1, (INT32)(TACTICAL_RANGE / 4));

	for (UINT32 uiLoop = 0; uiLoop < ctx.uiMyKnownOppCount; uiLoop++)
	{
		const CoverMyKnownOpp &opp = ctx.myKnownOpps[uiLoop];
		INT16 sRawDist = PythSpacesAway(sMyGridNo, opp.sTargetSpot);
		INT16 sDistance = max(sRawDist, (INT16)sCloseDistance);
		UINT32 uiWeight;

		if (ctx.fMyGun)
		{
			uiWeight = (UINT32)EstimateAIFastCTH(&ctx.myFastStats, sMyGridNo, opp.sTargetSpot, opp.bTargetLevel, sRawDist, opp.sMyMaxVis);
			if (!opp.fPersonalRecent)
			{
				uiWeight = uiWeight / 2;
			}
			if (AnyCoverFromSpot(opp.sTargetSpot, opp.bTargetLevel, sMyGridNo, ctx.bLevel))
			{
				uiWeight -= uiWeight * 25 * min(TACTICAL_RANGE, sRawDist) / (TACTICAL_RANGE * 100);
			}
			if (opp.fHelpless)
			{
				uiWeight = uiWeight / 2;
			}
		}
		else
		{
			uiWeight = (UINT32)(100 * sCloseDistance / max((INT16)1, sDistance));
		}

		pWeights[uiLoop] = uiWeight;
		uiTotal += uiWeight;
	}

	*pTotalWeight = uiTotal;
}

static INT32 CalcCoverValueFast25D(CoverSearchContext &ctx, INT32 sMyGridNo, INT32 iMyAPsLeft,
	UINT32 uiThreatIndex, INT32 iRange, INT32 *iTotalScale, UINT8 ubMyAttackChance, BOOLEAN fSpotWater, BOOLEAN fSpotDeepWater)
{
	SOLDIERTYPE *pMe = ctx.pMe;
	CoverThreatCache &tc = ctx.threats[uiThreatIndex];
	SOLDIERTYPE *pHim = Threat[uiThreatIndex].pOpponent;
	INT32 sHisGridNo = Threat[uiThreatIndex].sGridNo;
	INT8 bHisLevel = Threat[uiThreatIndex].bLevel;
	INT8 bMyLevel = ctx.bLevel;
	INT32 sNewDistance = PythSpacesAway(sMyGridNo, sHisGridNo);

	BOOLEAN fHisMeleeOrZombie = (pHim->IsZombie() || !tc.fHisGun);
	BOOLEAN fMyMeleeOrZombie = (ctx.fIsZombie || !ctx.fMyGun);

	BOOLEAN fMyCover = AnyCoverFromSpot(sMyGridNo, bMyLevel, sHisGridNo, bHisLevel);
	BOOLEAN fEnemyCover = AnyCoverFromSpot(sHisGridNo, bHisLevel, sMyGridNo, bMyLevel);

	// Single stand-to-stand 2.5D LOS ray, plus optional lower-stance ray only when stand LOS is clear
	BOOLEAN fStandLOS = FastLOS25DCheck(sHisGridNo, bHisLevel, ANIM_STAND, sMyGridNo, bMyLevel, ANIM_STAND, NO_DISTANCE_LIMIT, FALSE);

	UINT8 ubMyTargetStance = ANIM_STAND;
	if (gusNPCMovementMode == CRAWLING ||
		(gusNPCMovementMode == SWATTING && iMyAPsLeft >= ctx.sAPsProne + APBPConstants[AP_LOOK_CROUCHED]) ||
		iMyAPsLeft >= ctx.sAPsCrouch + ctx.sAPsProne + APBPConstants[AP_LOOK_STANDING])
	{
		ubMyTargetStance = ANIM_PRONE;
	}
	else if (gusNPCMovementMode == SWATTING ||
		iMyAPsLeft >= ctx.sAPsCrouch + APBPConstants[AP_LOOK_STANDING])
	{
		ubMyTargetStance = ANIM_CROUCH;
	}

	BOOLEAN fHisTargetLOS = fStandLOS;
	if (fStandLOS && ubMyTargetStance != ANIM_STAND && !fHisMeleeOrZombie && !tc.fHisInWaterOrGas)
	{
		fHisTargetLOS = FastLOS25DCheck(sHisGridNo, bHisLevel, ANIM_STAND, sMyGridNo, bMyLevel, ubMyTargetStance, NO_DISTANCE_LIMIT, FALSE);
	}

	INT16 sHisMaxVis = GetAIFastVisDist(pHim, &tc.hisFastStats, sMyGridNo, bMyLevel, TRUE);
	INT16 sHisVis = GetAIFastVisDist(pHim, &tc.hisFastStats, sMyGridNo, bMyLevel, FALSE);

	INT8 bHisCTGT = 0;
	INT8 bMyCTGT = 0;
	UINT8 ubHisCTH = 100;
	UINT8 ubMyCTH = 100;

	if (fHisMeleeOrZombie)
	{
		if (sNewDistance < TACTICAL_RANGE / 2)
		{
			bHisCTGT = (INT8)(100 - 150 * sNewDistance / TACTICAL_RANGE);
		}
		else
		{
			bHisCTGT = (INT8)(100 * TACTICAL_RANGE * TACTICAL_RANGE / (16 * max(1, sNewDistance * sNewDistance)));
		}
		ubHisCTH = 100;
	}
	else
	{
		if (tc.fHisInWaterOrGas || !fHisTargetLOS)
		{
			bHisCTGT = 0;
		}
		else
		{
			bHisCTGT = fMyCover ? 50 : 100;
		}
		ubHisCTH = EstimateAIFastCTH(&tc.hisFastStats, sHisGridNo, sMyGridNo, bMyLevel, (INT16)sNewDistance, sHisMaxVis);
	}

	if (fMyMeleeOrZombie)
	{
		if (sNewDistance < TACTICAL_RANGE / 2)
		{
			bMyCTGT = (INT8)(100 - 150 * sNewDistance / TACTICAL_RANGE);
		}
		else
		{
			bMyCTGT = (INT8)(100 * TACTICAL_RANGE * TACTICAL_RANGE / (16 * max(1, sNewDistance * sNewDistance)));
		}
		ubMyCTH = 100;
	}
	else
	{
		if (fSpotDeepWater || !fStandLOS)
		{
			bMyCTGT = 0;
		}
		else
		{
			bMyCTGT = fEnemyCover ? 50 : 100;
		}
		ubMyCTH = EstimateAIFastCTH(&ctx.myFastStats, sMyGridNo, sHisGridNo, bHisLevel, (INT16)sNewDistance, tc.sMyMaxVis);
	}

	BOOLEAN fMySight = (fStandLOS && sNewDistance <= tc.sMyVis) ? TRUE : FALSE;
	BOOLEAN fHisSight = (fStandLOS && sNewDistance <= sHisVis) ? TRUE : FALSE;

	UINT8 ubHisChance = 100;
	if (tc.fHisKnowsMe)
	{
		INT32 sCloseDistance = max(1, (INT32)(TACTICAL_RANGE / 4));
		UINT32 uiMeWeight;
		if (tc.fHisGun)
		{
			uiMeWeight = (UINT32)ubHisCTH;
			if (!tc.fHisPersonalRecentMe)
			{
				uiMeWeight = uiMeWeight / 2;
			}
			if (fMyCover)
			{
				uiMeWeight -= uiMeWeight * 25 * min(TACTICAL_RANGE, (INT32)sNewDistance) / (TACTICAL_RANGE * 100);
			}
			if (pMe->IsCowering() || pMe->IsUnconscious())
			{
				uiMeWeight = uiMeWeight / 2;
			}
		}
		else
		{
			uiMeWeight = (UINT32)(100 * sCloseDistance / max(1, max((INT32)sNewDistance, sCloseDistance)));
		}

		UINT32 uiTotalWeight = tc.uiHisOtherTargetsWeight + uiMeWeight;
		if (uiTotalWeight > 0)
		{
			UINT32 uiAttackWeight = 100 * uiMeWeight / uiTotalWeight;
			ubHisChance = (UINT8)max((UINT32)1, min((UINT32)100, uiAttackWeight));
		}
	}
	else if (tc.uiHisOtherTargetsWeight > 0)
	{
		UINT32 uiAttackWeight = 100 * 100 / tc.uiHisOtherTargetsWeight;
		ubHisChance = (UINT8)max((UINT32)1, min((UINT32)100, uiAttackWeight));
	}

	INT32 iHisPosValue = bHisCTGT * Threat[uiThreatIndex].iValue * Threat[uiThreatIndex].iAPs * ubHisCTH / 100;
	INT32 iMyPosValue = bMyCTGT * ctx.iMyThreatValue * iMyAPsLeft * ubMyCTH / 100;

	if (iMyAPsLeft >= ctx.sAPsCrouch)
	{
		iHisPosValue -= (INT32)((INT64)5 * iHisPosValue * min(100, iRange) / (100 * 100));
		iMyPosValue += (INT32)((INT64)5 * iMyPosValue * min(100, iRange) / (100 * 100));
	}
	if (iMyAPsLeft >= ctx.sAPsProne + ctx.sAPsCrouch)
	{
		iHisPosValue -= (INT32)((INT64)10 * iHisPosValue * min(200, iRange) / (200 * 100));
		iMyPosValue += (INT32)((INT64)10 * iMyPosValue * min(200, iRange) / (200 * 100));
	}

	if (!pHim->IsZombie() && !ctx.fIsZombie)
	{
		UINT8 ubCoverBonus = 25;
		if (sNewDistance < (INT32)(DAY_VISION_RANGE / 2))
		{
			ubCoverBonus = (UINT8)(ubCoverBonus * 2 * sNewDistance / DAY_VISION_RANGE);
		}
		if (fMyCover)
		{
			iHisPosValue -= iHisPosValue * ubCoverBonus / 100;
			iMyPosValue += iMyPosValue * ubCoverBonus / 100;
		}
		if (fEnemyCover)
		{
			iHisPosValue += iHisPosValue * ubCoverBonus / 100;
			iMyPosValue -= iMyPosValue * ubCoverBonus / 100;
		}
	}

	INT16 sMinAttackAP = (WeaponReady(pMe) && sMyGridNo == ctx.sOrigGridNo) ? ctx.sMyMinAttackAPReady : ctx.sMyMinAttackAPRaise;
	BOOLEAN fMyAttack = (!ctx.fIsZombie && ctx.fMyGun && iMyAPsLeft >= sMinAttackAP);

	if (fHisSight)
	{
		iHisPosValue += iHisPosValue / 4;
	}
	if (fMySight)
	{
		iMyPosValue += iMyPosValue / 4;
	}

	if (!pHim->IsZombie() &&
		pHim->IsMercBodyType() &&
		tc.fHisGun &&
		AIDirection(sHisGridNo, sMyGridNo) != pHim->ubDirection &&
		(Threat[uiThreatIndex].bKnowledge == SEEN_CURRENTLY || Threat[uiThreatIndex].bKnowledge == SEEN_THIS_TURN || Threat[uiThreatIndex].bKnowledge == SEEN_LAST_TURN || Threat[uiThreatIndex].bKnowledge == HEARD_THIS_TURN || Threat[uiThreatIndex].bKnowledge == HEARD_LAST_TURN))
	{
		iHisPosValue -= iHisPosValue / 8;
	}

	iMyPosValue = iMyPosValue * ubMyAttackChance / 100;
	iHisPosValue = iHisPosValue * ubHisChance / 100;

	if (iMyPosValue > 0 && iMyAPsLeft < ctx.sAPsCrouch)
	{
		iMyPosValue -= (INT32)((INT64)iMyPosValue * (AIM_PENALTY_TARGET_CROUCHED + (iRange / CELL_X_SIZE)) / 100);
	}

	BOOLEAN fAdvance = FALSE;
	BOOLEAN fKeepDistance = TRUE;
	BOOLEAN fRetreatLocal = (ctx.fRetreat || pMe->HighShockLevel() || pMe->HighWoundShock());
	BOOLEAN fEnemyHelpless = (pHim->stats.bLife < OKLIFE || pHim->IsCowering() || pHim->IsUnconscious());
	BOOLEAN fHighMorale = (pMe->RushAttackActive() || ctx.fHasAdrenaline);

	if (pMe->aiData.bNeutral || ctx.fIsZombie || pMe->bBlindedCounter > 0)
	{
		fAdvance = FALSE;
		fKeepDistance = FALSE;
	}
	else if (pMe->IsMonster() || pMe->IsBloodcat())
	{
		fAdvance = TRUE;
		fKeepDistance = TRUE;
	}
	else
	{
		if ((!pHim->IsZombie() && !pHim->IsBloodcat() && tc.fHisGun || fEnemyHelpless) &&
			(ctx.usMyGunRange < sNewDistance || fEnemyHelpless || fMyCover || fHighMorale) &&
			(sNewDistance > TACTICAL_RANGE / 2 || fMyAttack || fEnemyHelpless || sNewDistance > TACTICAL_RANGE / 4 && fMyCover && !fHisSight || sNewDistance > TACTICAL_RANGE / 4 && !ctx.fMyGun) &&
			!fSpotWater &&
			!(bMyLevel > 0 && RoofEdge(sMyGridNo)) &&
			(pMe->bTacticalOrder == TACTICAL_ORDER_NONE || pMe->bTacticalOrder == TACTICAL_ORDER_RUSH_ATTACK) &&
			!AICheckSpotTooFar(pMe, sHisGridNo))
		{
			fAdvance = TRUE;
		}

		if (ctx.fDefendBuildings)
		{
			fAdvance = FALSE;
		}

		if ((pMe->aiData.bAIMorale < MORALE_CONFIDENT || fRetreatLocal) &&
			!fHighMorale &&
			(ctx.fCheckInitialAP || ctx.fAttackedThisTurn) &&
			!fSpotWater &&
			ctx.fMyGun &&
			(ctx.usMyGunRange >= sNewDistance || fRetreatLocal) &&
			(fMySight && (pHim->IsZombie() || pHim->IsBloodcat() || !tc.fHisGun) || (fMyCover || !fHisSight) && (ctx.fAttackedThisTurn || fRetreatLocal)))
		{
			fKeepDistance = FALSE;
		}
	}

	if (ctx.iRCD)
	{
		INT32 iRangeChange = Threat[uiThreatIndex].iOrigRange - iRange;
		if (iRangeChange)
		{
			INT32 iRangeFactor = (iRangeChange * ctx.iRCD) / 2;

			if (ctx.fAggressiveAI ||
				!fMyCover &&
				(tc.fMyCurrentCover || ctx.fOrigInRoom) &&
				(pMe->aiData.bOrders != SEEKENEMY || pMe->aiData.bAIMorale < MORALE_FEARLESS || ctx.fSpecialRole) &&
				!ctx.fRushAttack &&
				!ctx.fHasAdrenaline &&
				ctx.usMyGunRange >= sNewDistance)
			{
				iRangeFactor = iRangeFactor * (100 - bHisCTGT * Threat[uiThreatIndex].iAPs / (2 * APBPConstants[AP_MAXIMUM])) / 100;
			}

			if (fAdvance && iRangeFactor > 0)
			{
				iMyPosValue += 100 * iRangeFactor * (4 - ctx.ubCalcDiff) / 4;
			}

			if (iRangeFactor > 0 && fAdvance)
			{
				iMyPosValue = (INT32)((INT64)iMyPosValue * (100 + iRangeFactor) / 100);
				iHisPosValue = (INT32)((INT64)100 * iHisPosValue / (100 + iRangeFactor));
			}
			else if (iRangeFactor < 0 && fKeepDistance)
			{
				iMyPosValue = (INT32)((INT64)100 * iMyPosValue / (100 - iRangeFactor));
				iHisPosValue = (INT32)((INT64)iHisPosValue * (100 - iRangeFactor) / 100);
			}
		}
	}

	if ((INT64)iMyPosValue + (INT64)iHisPosValue > 0 && fMyAttack)
	{
		iHisPosValue -= (INT32)(((INT64)iHisPosValue * (INT64)iMyPosValue) / ((INT64)iMyPosValue + (INT64)iHisPosValue));
	}

	INT32 iReductionFactor = ((MAX_THREAT_RANGE - iRange) * Threat[uiThreatIndex].iCertainty) / MAX_THREAT_RANGE;

	INT32 iThisScale = max(iMyPosValue, iHisPosValue) / 100;
	iThisScale = (iThisScale * iReductionFactor) / 100;
	*iTotalScale += iThisScale;

	INT32 iCoverValue = (iMyPosValue - iHisPosValue) / 100;
	iCoverValue = (iCoverValue * iReductionFactor) / 100;

	return iCoverValue;
}

static INT32 EvaluateCoverSpotFast25D(CoverSearchContext &ctx, INT32 sGridNo, INT32 iPathCost,
	BOOLEAN fProneCover, BOOLEAN fAnyCover, BOOLEAN fInSmoke, BOOLEAN fCorpseWarning, UINT8 ubRedSmokeDanger, BOOLEAN fExplosive, BOOLEAN fWater, BOOLEAN fDeepWater,
	INT32 *piOutScale)
{
	UINT32 aMyOppWeights[MAXMERCS];
	UINT32 uiMyTotalWeight = 0;
	ComputeMyAttackWeightsAtSpotFast25D(ctx, sGridNo, aMyOppWeights, &uiMyTotalWeight);

	INT32 iCoverValue = 0;
	INT32 iCoverScale = 0;
	INT32 iAPsLeft = ctx.pMe->bActionPoints - iPathCost;

	for (UINT32 uiLoop = 0; uiLoop < guiThreatCnt; uiLoop++)
	{
		INT32 iThreatRange = (sGridNo == ctx.sOrigGridNo) ? Threat[uiLoop].iOrigRange : GetRangeInCellCoordsFromGridNoDiff(sGridNo, Threat[uiLoop].sGridNo);
		if (iThreatRange <= MAX_THREAT_RANGE)
		{
			UINT8 ubMyChance = 100;
			if (uiMyTotalWeight > 0)
			{
				INT16 sOppIdx = ctx.threats[uiLoop].sMyKnownOppIndex;
				UINT32 uiMyWeight = (sOppIdx >= 0) ? aMyOppWeights[sOppIdx] : 100;
				UINT32 uiAttackWeight = 100 * uiMyWeight / uiMyTotalWeight;
				ubMyChance = (UINT8)max((UINT32)1, min((UINT32)100, uiAttackWeight));
			}

			iCoverValue += CalcCoverValueFast25D(ctx, sGridNo, iAPsLeft, uiLoop, iThreatRange, &iCoverScale, ubMyChance, fWater, fDeepWater);
		}
	}

	iCoverValue = ApplySpotCoverModifiers(ctx, iCoverValue, sGridNo, fProneCover, fAnyCover, fInSmoke, fCorpseWarning, ubRedSmokeDanger, fExplosive, fWater);
	*piOutScale = iCoverScale;
	return iCoverValue;
}
// sevenfm_AI: end

static INT32 EvaluateCoverSpotFull(const CoverSearchContext &ctx, INT32 sGridNo, INT32 iPathCost,
	BOOLEAN fProneCover, BOOLEAN fAnyCover, BOOLEAN fInSmoke, BOOLEAN fCorpseWarning, UINT8 ubRedSmokeDanger, BOOLEAN fExplosive, BOOLEAN fWater,
	BOOLEAN fCheckNearbyCTGT, BOOLEAN fHasCutoff, INT32 iMinScoreToBeat, INT32 *piOutScale)
{
	UINT32 aMyOppWeights[MAXMERCS];
	UINT32 uiMyTotalWeight = 0;
	ComputeMyAttackWeightsAtSpot(ctx, sGridNo, aMyOppWeights, &uiMyTotalWeight);

	CoverThreatDirectEval aEvals[MAXMERCS];
	INT32 aDirectValues[MAXMERCS];
	INT32 aDirectScales[MAXMERCS];
	UINT32 uiEvalCount = 0;

	INT32 iCoverValue = 0;
	INT32 iCoverScale = 0;
	INT32 iAPsLeft = ctx.pMe->bActionPoints - iPathCost;
	BOOLEAN fAnyCanCheckNearby = FALSE;
	BOOLEAN fAnyMayIncrease = FALSE;

	for (UINT32 uiLoop = 0; uiLoop < guiThreatCnt; uiLoop++)
	{
		INT32 iThreatRange = (sGridNo == ctx.sOrigGridNo) ? Threat[uiLoop].iOrigRange : GetRangeInCellCoordsFromGridNoDiff(sGridNo, Threat[uiLoop].sGridNo);
		if (iThreatRange <= MAX_THREAT_RANGE)
		{
			UINT8 ubMyChance = 100;
			if (uiMyTotalWeight > 0)
			{
				INT16 sOppIdx = ctx.threats[uiLoop].sMyKnownOppIndex;
				UINT32 uiMyWeight = (sOppIdx >= 0) ? aMyOppWeights[sOppIdx] : 100;
				UINT32 uiAttackWeight = 100 * uiMyWeight / uiMyTotalWeight;
				ubMyChance = (UINT8)max((UINT32)1, min((UINT32)100, uiAttackWeight));
			}

			CoverThreatDirectEval &ev = aEvals[uiEvalCount];
			MeasureCoverThreatDirect(ctx, sGridNo, iAPsLeft, uiLoop, iThreatRange, ubMyChance, &ev);

			INT32 iThisScale = 0;
			BOOLEAN fMayIncrease = FALSE;
			INT32 iThisValue = ScoreCoverThreatValues(ctx, sGridNo, iAPsLeft, ev, ev.bHisActualCTGT, fWater, &iThisScale, &fMayIncrease);

			aDirectValues[uiEvalCount] = iThisValue;
			aDirectScales[uiEvalCount] = iThisScale;
			iCoverValue += iThisValue;
			iCoverScale += iThisScale;
			if (ev.fCanCheckNearby)
			{
				fAnyCanCheckNearby = TRUE;
				if (fMayIncrease)
				{
					fAnyMayIncrease = TRUE;
				}
			}
			uiEvalCount++;
		}
	}

	INT32 iDirectModified = ApplySpotCoverModifiers(ctx, iCoverValue, sGridNo, fProneCover, fAnyCover, fInSmoke, fCorpseWarning, ubRedSmokeDanger, fExplosive, fWater);

	// sevenfm_AI: exact short-circuit - nearby enemy peeking can only raise bHisCTGT (lowering cover value unless fAnyMayIncrease); skip 4-dir enemy peek traces when direct score already fails to beat iMinScoreToBeat
	if (!fCheckNearbyCTGT || !fAnyCanCheckNearby || (fHasCutoff && !fAnyMayIncrease && iDirectModified <= iMinScoreToBeat))
	{
		*piOutScale = iCoverScale;
		return iDirectModified;
	}

	SOLDIERTYPE *pMe = ctx.pMe;
	INT32 sMyRealGridNo = pMe->sGridNo;
	FLOAT dMyX = pMe->dXPos;
	FLOAT dMyY = pMe->dYPos;
	if (pMe->sGridNo != sGridNo)
	{
		INT16 sTempX, sTempY;
		pMe->sGridNo = sGridNo;
		ConvertGridNoToCenterCellXY(sGridNo, &sTempX, &sTempY);
		pMe->dXPos = (FLOAT)sTempX;
		pMe->dYPos = (FLOAT)sTempY;
	}

	INT32 iFinalSum = iCoverValue;
	INT32 iFinalScale = iCoverScale;
	for (UINT32 uiIdx = 0; uiIdx < uiEvalCount; uiIdx++)
	{
		const CoverThreatDirectEval &ev = aEvals[uiIdx];
		if (!ev.fCanCheckNearby)
		{
			continue;
		}

		UINT32 uiThreatIndex = ev.uiThreatIndex;
		const CoverThreatCache &tc = ctx.threats[uiThreatIndex];
		SOLDIERTYPE *pHim = Threat[uiThreatIndex].pOpponent;
		INT32 sHisGridNo = Threat[uiThreatIndex].sGridNo;
		INT8 bHisLevel = Threat[uiThreatIndex].bLevel;

		INT32 sHisRealGridNo = pHim->sGridNo;
		FLOAT dHisX = pHim->dXPos;
		FLOAT dHisY = pHim->dYPos;
		INT8 bHisRealLevel = pHim->pathing.bLevel;
		if (pHim->sGridNo != sHisGridNo)
		{
			INT16 sTempX, sTempY;
			pHim->sGridNo = sHisGridNo;
			ConvertGridNoToCenterCellXY(sHisGridNo, &sTempX, &sTempY);
			pHim->dXPos = (FLOAT)sTempX;
			pHim->dYPos = (FLOAT)sTempY;
		}
		if (pHim->pathing.bLevel != bHisLevel)
		{
			pHim->pathing.bLevel = bHisLevel;
		}

		INT8 bHisBestCTGT = CalcCTGTForPositionNearbyFast(pHim, tc, sHisGridNo, pMe->ubID, sGridNo, ctx.bLevel, iAPsLeft);

		if (!TileIsOutOfBounds(sHisRealGridNo))
		{
			pHim->sGridNo = sHisRealGridNo;
			pHim->dXPos = dHisX;
			pHim->dYPos = dHisY;
		}
		pHim->pathing.bLevel = bHisRealLevel;

		if (bHisBestCTGT > ev.bHisActualCTGT)
		{
			INT8 bHisNewCTGT = (INT8)(((2 * bHisBestCTGT) + ev.bHisActualCTGT) / 3);
			INT32 iNewScale = 0;
			INT32 iNewValue = ScoreCoverThreatValues(ctx, sGridNo, iAPsLeft, ev, bHisNewCTGT, fWater, &iNewScale, NULL);
			iFinalSum += (iNewValue - aDirectValues[uiIdx]);
			iFinalScale += (iNewScale - aDirectScales[uiIdx]);
		}
	}

	if (!TileIsOutOfBounds(sMyRealGridNo))
	{
		pMe->sGridNo = sMyRealGridNo;
		pMe->dXPos = dMyX;
		pMe->dYPos = dMyY;
	}

	INT32 iFinalModified = ApplySpotCoverModifiers(ctx, iFinalSum, sGridNo, fProneCover, fAnyCover, fInSmoke, fCorpseWarning, ubRedSmokeDanger, fExplosive, fWater);
	*piOutScale = iFinalScale;
	return iFinalModified;
}

INT32 FindBestNearbyCover(SOLDIERTYPE *pSoldier, INT32 *piPercentBetter, INT8 bReserveAP, BOOLEAN fAttack)
{
	DebugMsg(TOPIC_JA2AI,DBG_LEVEL_3,String("FindBestNearbyCover"));
	DebugAI(AI_MSG_INFO, pSoldier, String("FindBestNearbyCover bReserveAP %d fAttack %d", bReserveAP, fAttack));

	// sevenfm: no cover for tanks
	if( TANK(pSoldier) )
	{
		return NOWHERE;
	}

	// There's no cover when boxing!
	if (gTacticalStatus.bBoxingState == BOXING)
	{
		return (NOWHERE);
	}

	guiAILastCoverCounter = GetJA2Clock();
	INT64 iCoverStartUs = gfLogsEnabled ? GetLocPerfUs() : 0;

	// sevenfm_AI: check movement mode, dynamic-complexity search range, and AP budget BEFORE threat/cover setup
	INT32 iSearchRange = AIComplexity::GetCoverSearchRange(pSoldier, AI_PATHCOST_RADIUS / 2, gfHiddenInterrupt);

	UINT16 usMovementMode = DetermineMovementMode( pSoldier, AI_ACTION_TAKE_COVER );
	INT16 sMinMoveAP = MinAPsToStartMovement( pSoldier, usMovementMode );

	if (pSoldier->aiData.bAlertStatus >= STATUS_RED)
	{
		INT32 iMaxMoveTilesLeft = max( 0, (pSoldier->bActionPoints - bReserveAP - sMinMoveAP) / (APBPConstants[AP_MAXIMUM] / 25) );
		if (iMaxMoveTilesLeft < iSearchRange)
		{
			iSearchRange = iMaxMoveTilesLeft;
		}
	}

	if (iSearchRange <= 0)
	{
		return(NOWHERE);
	}

	INT16 usAPBudget;
	if (pSoldier->aiData.bAlertStatus >= STATUS_RED)
	{
		usAPBudget = max(0, pSoldier->bActionPoints - bReserveAP);
	}
	else
	{
		usAPBudget = max(0, pSoldier->CalcActionPoints( ) - bReserveAP);
	}

	if (usAPBudget < sMinMoveAP)
	{
		return NOWHERE;
	}

	// sevenfm_AI: fAttack requires a gun; early out before expensive work if unarmed
	if (fAttack && !AICheckHasGun(pSoldier))
	{
		return NOWHERE;
	}

	// prepare threat list from known enemies
	PrepareThreatlist(pSoldier);
	if (!guiThreatCnt)
	{
		return NOWHERE;
	}

	BOOLEAN fNight = FALSE;
	UINT8 ubBackgroundLightPercent = 0;
	if (gbWorldSectorZ == 0)
	{
		UINT8 ubBackgroundLightLevel = GetTimeOfDayAmbientLightLevel();
		if (ubBackgroundLightLevel >= NORMAL_LIGHTLEVEL_DAY + 2)
		{
			fNight = TRUE;
			ubBackgroundLightPercent = gGameExternalOptions.ubBrightnessVisionMod[ ubBackgroundLightLevel ];
		}
	}

	// calculate OUR OWN general threat value (not from any specific location)
	INT32 iMyThreatValue = CalcManThreatValue(pSoldier, NOWHERE, FALSE, pSoldier);

	// sevenfm_AI: set gusNPCMovementMode BEFORE evaluating current spot so CalcCTGTForPosition uses current mode
	gusNPCMovementMode = usMovementMode;

	// Precompute all per-call and per-threat invariants once
	InitCoverSearchContext(sCoverCtx, pSoldier, iMyThreatValue, fNight, ubBackgroundLightPercent);

	// Check current spot cover (full accuracy with fAdjacent=TRUE)
	BOOLEAN fOriginalProneCover = SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE);
	BOOLEAN fOriginalAnyCover = AnyCoverAtSpot(pSoldier, pSoldier->sGridNo);
	sCoverCtx.fOriginalProneCover = fOriginalProneCover;
	sCoverCtx.fOriginalAnyCover = fOriginalAnyCover;

	BOOLEAN fOrigInSmoke = InSmoke(pSoldier->sGridNo, sCoverCtx.bLevel, FALSE);
	UINT8 ubOrigRedSmoke = sCoverCtx.fHasArtilleryStrike ? RedSmokeDanger(pSoldier->sGridNo, sCoverCtx.bLevel) : 0;

	INT32 iCurrentScale = 0;
	INT32 iCurrentCoverValue = EvaluateCoverSpotFull(sCoverCtx, pSoldier->sGridNo, 0,
		fOriginalProneCover, fOriginalAnyCover, fOrigInSmoke, sCoverCtx.fOrigCorpseWarning, ubOrigRedSmoke, sCoverCtx.fOrigExplosive, sCoverCtx.fOrigWater,
		TRUE, FALSE, 0, &iCurrentScale);

	INT16 sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);

	INT32 sOrigin;
	INT32 iRoamRange = RoamingRange(pSoldier, &sOrigin);
	INT32 iDistFromOrigin;
	if ((pSoldier->aiData.bAlertStatus != STATUS_BLACK) && (iRoamRange < MAX_ROAMING_RANGE) &&
		(!TileIsOutOfBounds(sOrigin)))
	{
		iDistFromOrigin = SpacesAway(sOrigin, pSoldier->sGridNo);
	}
	else
	{
		iDistFromOrigin = -1;
	}

	// clamp to UINT8 bounds
	gubNPCAPBudget = (UINT8)min((INT16)255, usAPBudget);
	gubNPCDistLimit = (UINT8)min(255, iSearchRange);

	// reset the "reachable" flags in the region we're looking at
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			INT32 sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if (!(sGridNo >= 0 && sGridNo < WORLD_MAX))
			{
				continue;
			}
			gpWorldLevelData[sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);
		}
	}

	INT64 iCoverReachStartUs = gfLogsEnabled ? GetLocPerfUs() : 0;
	FindBestPath( pSoldier, GRIDSIZE, pSoldier->pathing.bLevel, usMovementMode, COPYREACHABLE_AND_APS, 0 );
	INT64 iCoverReachUs = gfLogsEnabled ? (GetLocPerfUs() - iCoverReachStartUs) : 0;

	gubNPCAPBudget = 0;
	gubNPCDistLimit = 0;

	// Turn off the "reachable" flag for his current location so we don't consider it
	gpWorldLevelData[pSoldier->sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);

	// sevenfm_AI: Pass 1 (fast) - filter reachable tiles using fast 2.5D cover/CTH, keeping top K candidates scaled by dynamic complexity
	CoverCandidate aTopCandidates[COVER_TOPK_MAX];
	UINT32 uiCoverTopKLimit = min((UINT32)COVER_TOPK_MAX, AIComplexity::GetCoverTopKLimit(pSoldier));
	UINT32 uiTopCount = 0;
	UINT32 uiPass1Evaluated = 0;
	INT64 iCoverPass1StartUs = gfLogsEnabled ? GetLocPerfUs() : 0;
	INT8 bLevel = sCoverCtx.bLevel;

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			INT32 sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);

			if (!(sGridNo >= 0 && sGridNo < WORLD_MAX))
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			// ignore blacklisted spot
			if (sGridNo == pSoldier->pathing.sBlackList)
			{
				continue;
			}

			INT32 iPathCost = gubAIPathCosts[AI_PATHCOST_RADIUS + sXOffset][AI_PATHCOST_RADIUS + sYOffset];
			if (iPathCost > pSoldier->bActionPoints)
			{
				continue;
			}

			// if we are limited to staying/returning near our place of origin
			if (iDistFromOrigin != -1)
			{
				INT32 iDistCoverFromOrigin = SpacesAway(sOrigin, sGridNo);
				if ((iDistCoverFromOrigin > iRoamRange) && (iDistFromOrigin <= iDistCoverFromOrigin))
				{
					continue;
				}
			}

			// sevenfm: avoid staying at north edge (cheap arithmetic check first)
			if (NorthSpot(sGridNo, bLevel))
			{
				continue;
			}

			// sevenfm: avoid deep water / water if not in it already
			BOOLEAN fSpotDeepWater = DeepWater(sGridNo, bLevel);
			if (!sCoverCtx.fOrigDeepWater && fSpotDeepWater)
			{
				continue;
			}

			BOOLEAN fSpotWater = Water(sGridNo, bLevel);
			if (fSpotWater && !sCoverCtx.fOrigWater)
			{
				continue;
			}

			if (InGas(pSoldier, sGridNo))
			{
				continue;
			}

			// sevenfm: avoid tiles near bombs
			if (sCoverCtx.fHasWorldBombs && FindBombNearby(pSoldier, sGridNo, BOMB_DETECTION_RANGE))
			{
				continue;
			}

			// avoid taking cover near explosive structures
			BOOLEAN fSpotExplosive = FindNearbyExplosiveStructure(sGridNo, bLevel);
			if (fSpotExplosive && !sCoverCtx.fOrigExplosive)
			{
				continue;
			}

			// avoid moving into red smoke
			UINT8 ubSpotRedSmoke = sCoverCtx.fHasArtilleryStrike ? RedSmokeDanger(sGridNo, bLevel) : 0;
			if (ubSpotRedSmoke && !sCoverCtx.fOrigRedSmokeDanger)
			{
				continue;
			}

			// sevenfm_AI: Pass 1 uses side-effect-free fast 2.5D LOS/cover/CTH pre-screening with priority tiers so Pass 1 never falsely rejects a valid tile; Pass 2 runs exact 3D checks on Top-K
			BOOLEAN fFastAttackOK = (!fAttack || CanAttackAnyThreatFromSpotFast25D(sCoverCtx, sGridNo)) ? TRUE : FALSE;

			BOOLEAN fProneCover = SightCoverAtSpotFast25D(pSoldier, sGridNo, bLevel, ANIM_PRONE, FALSE);
			BOOLEAN fAnyCover = AnyCoverAtSpotFast25D(pSoldier, sGridNo, bLevel);
			BOOLEAN fSightCover = sCoverCtx.fIsZombie ? SightCoverAtSpotFast25D(pSoldier, sGridNo, bLevel, ANIM_STAND, TRUE) : TRUE;

			BOOLEAN fSpotInSmoke = InSmoke(sGridNo, bLevel, FALSE);
			BOOLEAN fSpotCorpse = (CorpseWarning(pSoldier, sGridNo, bLevel) != 0);

			BOOLEAN fSoftRejected = CheckCoverTileRejected(sCoverCtx, sGridNo, iPathCost, fProneCover, fSightCover, fAnyCover, fSpotInSmoke, fSpotCorpse);
			UINT8 ubPriority = fFastAttackOK ? (fSoftRejected ? 1 : 2) : 0;

			// If Top-K is already full of strictly higher-priority candidates, skip evaluating lower-tier tile
			if (uiTopCount >= uiCoverTopKLimit && ubPriority < aTopCandidates[uiTopCount - 1].ubPriority)
			{
				continue;
			}

			INT32 iCoverScale = 0;
			uiPass1Evaluated++;
			INT32 iCoverValue = EvaluateCoverSpotFast25D(sCoverCtx, sGridNo, iPathCost,
				fProneCover, fAnyCover, fSpotInSmoke, fSpotCorpse, ubSpotRedSmoke, fSpotExplosive, fSpotWater, fSpotDeepWater,
				&iCoverScale);

			// Insert into descending top-K list ordered by (ubPriority, iPass1Value)
			if (uiTopCount < uiCoverTopKLimit ||
				ubPriority > aTopCandidates[uiTopCount - 1].ubPriority ||
				(ubPriority == aTopCandidates[uiTopCount - 1].ubPriority && iCoverValue > aTopCandidates[uiTopCount - 1].iPass1Value))
			{
				UINT32 uiInsertPos = (uiTopCount < uiCoverTopKLimit) ? uiTopCount++ : (uiCoverTopKLimit - 1);
				while (uiInsertPos > 0 &&
					(ubPriority > aTopCandidates[uiInsertPos - 1].ubPriority ||
					(ubPriority == aTopCandidates[uiInsertPos - 1].ubPriority && iCoverValue > aTopCandidates[uiInsertPos - 1].iPass1Value)))
				{
					aTopCandidates[uiInsertPos] = aTopCandidates[uiInsertPos - 1];
					uiInsertPos--;
				}
				CoverCandidate &cand = aTopCandidates[uiInsertPos];
				cand.sGridNo = sGridNo;
				cand.iPathCost = iPathCost;
				cand.iPass1Value = iCoverValue;
				cand.iPass1Scale = iCoverScale;
				cand.ubPriority = ubPriority;
				cand.fInSmoke = fSpotInSmoke;
				cand.fCorpseWarning = fSpotCorpse;
				cand.ubRedSmokeDanger = ubSpotRedSmoke;
				cand.fExplosive = fSpotExplosive;
				cand.fWater = fSpotWater;
			}
		}
	}

	INT64 iCoverPass1Us = gfLogsEnabled ? (GetLocPerfUs() - iCoverPass1StartUs) : 0;

	// sevenfm_AI: Pass 2 (exact 3D) - verify attack LOS, cover rejection, and full 3D cover value on Top-K candidates
	INT32 sBestCover = NOWHERE;
	INT32 iBestCoverValue = iCurrentCoverValue;
	INT32 iBestCoverScale = -1;
	UINT32 uiPass2Evaluated = 0;
	INT64 iCoverPass2StartUs = gfLogsEnabled ? GetLocPerfUs() : 0;

	BOOLEAN fExactAdjacent = sCoverCtx.fComplexAI;
	for (UINT32 uiCand = 0; uiCand < uiTopCount; uiCand++)
	{
		const CoverCandidate &cand = aTopCandidates[uiCand];

		// sevenfm_AI: skip soft-rejected fallback tiers once Tier 2 already found a valid exact-3D cover spot
		if (cand.ubPriority < 2 && !TileIsOutOfBounds(sBestCover))
		{
			break;
		}

		if (fAttack && !CanAttackAnyThreatFromSpot(sCoverCtx, cand.sGridNo))
		{
			continue;
		}

		uiPass2Evaluated++;

		BOOLEAN fProneCover = SightCoverAtSpot(pSoldier, cand.sGridNo, ANIM_PRONE, FALSE, fExactAdjacent);
		BOOLEAN fAnyCover = AnyCoverAtSpot(pSoldier, cand.sGridNo, fExactAdjacent);
		BOOLEAN fSightCover = sCoverCtx.fIsZombie ? SightCoverAtSpot(pSoldier, cand.sGridNo, ANIM_STAND, TRUE, fExactAdjacent) : TRUE;

		if (CheckCoverTileRejected(sCoverCtx, cand.sGridNo, cand.iPathCost, fProneCover, fSightCover, fAnyCover, cand.fInSmoke, cand.fCorpseWarning))
		{
			continue;
		}

		INT32 iCoverScale = 0;
		INT32 iCoverValue = EvaluateCoverSpotFull(sCoverCtx, cand.sGridNo, cand.iPathCost,
			fProneCover, fAnyCover, cand.fInSmoke, cand.fCorpseWarning, cand.ubRedSmokeDanger, cand.fExplosive, cand.fWater,
			fExactAdjacent, TRUE, iBestCoverValue, &iCoverScale);

		if (iCoverValue > iBestCoverValue)
		{
			sBestCover = cand.sGridNo;
			iBestCoverValue = iCoverValue;
			iBestCoverScale = iCoverScale;
		}
	}

	INT64 iCoverPass2Us = gfLogsEnabled ? (GetLocPerfUs() - iCoverPass2StartUs) : 0;

#if defined( _DEBUG ) && !defined( PATHAI_VISIBLE_DEBUG )
	if (gfDisplayCoverValues)
	{
		// do a locate?
		LocateSoldier( pSoldier->ubID, SETLOCATORFAST );
		gsBestCover = sBestCover;
		SetRenderFlags( RENDER_FLAG_FULL );
		RenderWorld();
		RenderCoverDebug( );
		InvalidateScreen( );
		EndFrameBufferRender();
		RefreshScreen( NULL );
		/*
		iLoop = GetJA2Clock();
		do
		{

		} while( ( GetJA2Clock( ) - iLoop ) < 2000 );
		*/
	}
#endif

	INT32 iMinPercentbetter = MIN_PERCENT_BETTER;
	/*if (pSoldier->SkipCoverCheck())
	{
		iMinPercentbetter *= 2;
	}*/
	if (pSoldier->aiData.bAlertStatus < STATUS_BLACK)
	{
		iMinPercentbetter += iMinPercentbetter * pSoldier->usSkillCounter[SOLDIER_COUNTER_COVER];
	}	

	// if a better cover location was found	
	INT32 sChosenCover = NOWHERE;
	if (!TileIsOutOfBounds(sBestCover))
	{
#if defined( _DEBUG ) && !defined( PATHAI_VISIBLE_DEBUG )
		gsBestCover = sBestCover;
#endif
		// cover values already take the AP cost of getting there into account in
		// a BIG way, so no need to worry about that here, even small improvements
		// are actually very significant once we get our APs back (if we live!)
		*piPercentBetter = CalcPercentBetter(iCurrentCoverValue, iBestCoverValue, iCurrentScale, iBestCoverScale);

		// if best cover value found was at least iMinPercentbetter better than our current cover
		// sevenfm_AI: fix tautology (was iMinPercentbetter >= MIN_PERCENT_BETTER / 2); require real improvement scaled by cover counter
		if (*piPercentBetter >= iMinPercentbetter || 
			*piPercentBetter >= iMinPercentbetter / 2 &&
			(AnyCoverAtSpot(pSoldier, sBestCover, FALSE) && !AnyCoverAtSpot(pSoldier, pSoldier->sGridNo, FALSE) ||
			SightCoverAtSpot(pSoldier, sBestCover, ANIM_PRONE, FALSE) && !SightCoverAtSpot(pSoldier, pSoldier->sGridNo, ANIM_PRONE, FALSE)))
		{
			//DebugCover(pSoldier, String("Found BestCoverValue=%d Scale=%d PercentBetter=%d\n", iBestCoverScale, iBestCoverScale, *piPercentBetter));
			sChosenCover = sBestCover;
		}
	}

	if (gfLogsEnabled)
	{
		INT64 iCoverTotalUs = GetLocPerfUs() - iCoverStartUs;
		DebugAI(AI_MSG_INFO, pSoldier, String("FindBestNearbyCover stats: range %d threats %u reach %.1f ms pass1 %u (%.1f ms) pass2 %u (%.1f ms) total %.1f ms best %d (%d%%)",
			iSearchRange, guiThreatCnt,
			(double)iCoverReachUs / 1000.0,
			uiPass1Evaluated, (double)iCoverPass1Us / 1000.0,
			uiPass2Evaluated, (double)iCoverPass2Us / 1000.0,
			(double)iCoverTotalUs / 1000.0,
			sChosenCover, TileIsOutOfBounds(sChosenCover) ? 0 : *piPercentBetter));
	}

	return sChosenCover;
}

INT32 FindSpotMaxDistFromOpponents(SOLDIERTYPE *pSoldier)
{
	INT32	sGridNo;
	INT32	sBestSpot = NOWHERE;
	UINT32	uiLoop;
	INT32	iThreatRange;
	INT32	iClosestThreatRange = 4000;
	INT32	iSpotClosestThreatRange;
	INT32	sThreatLoc, sThreatGridNo[MAXMERCS];
	UINT32	uiThreatCnt = 0;
	INT32	iSearchRange;
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	//INT8	bEscapeDirection, bBestEscapeDirection = -1;
	SOLDIERTYPE *pOpponent;
	INT32	sOrigin;
	INT32	iRoamRange;

	// BUILD A LIST OF THREATENING GRID #s FROM PERSONAL & PUBLIC opplistS

	// look through all opponents for those we know of
	for (uiLoop = 0; uiLoop < guiNumMercSlots; uiLoop++)
	{
		pOpponent = MercSlots[ uiLoop ];

		// if this merc is inactive, at base, on assignment, dead, unconscious
		if (!pOpponent || (pOpponent->stats.bLife < OKLIFE))
		{
			continue;			// next merc
		}

		if( !ValidOpponent(pSoldier, pOpponent) )
		{
			continue;
		}

		if( Knowledge(pSoldier, pOpponent->ubID) == NOT_HEARD_OR_SEEN )
		{
			continue;			// check next opponent
		}

		// if the opponent is no threat at all for some reason
		if (CalcManThreatValue(pOpponent,pSoldier->sGridNo,FALSE,pSoldier) == -999)
		{
			continue;			// check next opponent
		}

		sThreatLoc = KnownLocation(pSoldier, pOpponent->ubID);

		if( TileIsOutOfBounds(sThreatLoc) )
		{
			continue;			// check next opponent
		}

		// calculate how far away this threat is (in adjusted pixels)
		iThreatRange = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo, sThreatLoc );

		if (iThreatRange < iClosestThreatRange)
		{
			iClosestThreatRange = iThreatRange;
		}

		// remember this threat's gridno
		sThreatGridNo[uiThreatCnt] = sThreatLoc;
		uiThreatCnt++;
	}

	// if no known opponents were found to threaten us, can't worry about them
	if (!uiThreatCnt)
	{
		return( sBestSpot );
	}

	// get roaming range here; for civilians, running away is limited by roam range
	if ( pSoldier->bTeam == CIV_TEAM )
	{
		iRoamRange = RoamingRange( pSoldier, &sOrigin );
		if ( iRoamRange == 0 )
		{
			return( sBestSpot );
		}
	}
	else
	{
		// dummy values
		iRoamRange = 100;
		sOrigin = pSoldier->sGridNo;
	}

	// DETERMINE CO-ORDINATE LIMITS OF SQUARE AREA TO BE CHECKED
	// THIS IS A LOT QUICKER THAN COVER, SO DO A LARGER AREA, NOT AFFECTED BY
	// DIFFICULTY SETTINGS...

	// sevenfm:
	iSearchRange = AI_PATHCOST_RADIUS / 2;
	INT16 sAPBudget = pSoldier->bActionPoints;

	if (!gfTurnBasedAI || gfHiddenInterrupt)
	{
		// don't search so far in realtime
		iSearchRange /= 2;
		sAPBudget /= 2;
	}

	// assume we have to stand up!
	// Lesh: avoid UINT8 wrap at low values of AP budget
	INT16 sStandAP = GetAPsToChangeStance( pSoldier, ANIM_STAND );
	if ( sAPBudget > sStandAP )
		sAPBudget -= sStandAP;

	// sevenfm_AI: reuse CalcGridSearchBounds + BuildPathReachableGrid (fixes MAXROW vertical bounds on non-square maps) and hoist loop invariants
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
	BuildPathReachableGrid(pSoldier, iSearchRange, DetermineMovementMode( pSoldier, AI_ACTION_RUN_AWAY ), sAPBudget);

	// sevenfm_AI: exclude both last two locations (fixed 'else if' skipping sLastTwoLocations[1])
	if (!TileIsOutOfBounds(pSoldier->sLastTwoLocations[0]))
		gpWorldLevelData[pSoldier->sLastTwoLocations[0]].usFlags &= ~(MAPELEMENT_REACHABLE);
	if (!TileIsOutOfBounds(pSoldier->sLastTwoLocations[1]))
		gpWorldLevelData[pSoldier->sLastTwoLocations[1]].usFlags &= ~(MAPELEMENT_REACHABLE);

	UINT8 ubCurrentDanger = SpotDangerLevel(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);

			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			if ( sGridNo == pSoldier->pathing.sBlackList )
			{
				continue;
			}

			if ( pSoldier->bTeam == CIV_TEAM )
			{
				if ( PythSpacesAway( sOrigin, sGridNo ) > iRoamRange )
				{
					continue;
				}
			}

			// check that spot is allowed
			if (!LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, NOWATER, 0))
			{
				continue;		// skip on to the next potential grid
			}

			if (SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel) > ubCurrentDanger)
			{
				continue;
			}

			// OK, this place shows potential.	How useful is it as cover?

			iSpotClosestThreatRange = 4000;

			/*if ( pSoldier->bTeam == ENEMY_TEAM && GridNoOnEdgeOfMap( sGridNo, &bEscapeDirection ) && EscapeDirectionIsValid( &bEscapeDirection ) )
			{
				// We can escape!	This is better than anything else except a closer spot which we can
				// cross over from.

				// Subtract the straight-line distance from our location to this one as an estimate of
				// path cost and for looks...

				// The edge spot closest to us which is on the edge will have the highest value, so
				// it will be picked over locations further away.
				// Only reachable gridnos will be picked so this should hopefully look okay
				iSpotClosestThreatRange -= CELL_X_SIZE * PythSpacesAway(pSoldier->sGridNo, sGridNo);
			}
			else
			{
				bEscapeDirection = -1;
				// for every opponent that threatens, consider this spot's cover vs. him
				for (uiLoop = 0; uiLoop < uiThreatCnt; uiLoop++)
				{
					//iThreatRange = AdjPixelsAway(CenterX(sGridNo),CenterY(sGridNo), CenterX(sThreatGridNo[iLoop]),CenterY(sThreatGridNo[iLoop]));
					iThreatRange = GetRangeInCellCoordsFromGridNoDiff( sGridNo, sThreatGridNo[uiLoop] );
					if (iThreatRange < iSpotClosestThreatRange)
					{
						iSpotClosestThreatRange = iThreatRange;
					}
				}
			}*/

			for (uiLoop = 0; uiLoop < uiThreatCnt; uiLoop++)
			{
				iThreatRange = GetRangeInCellCoordsFromGridNoDiff(sGridNo, sThreatGridNo[uiLoop]);
				if (iThreatRange < iSpotClosestThreatRange)
				{
					iSpotClosestThreatRange = iThreatRange;
				}
			}

			// if this is better than the best place found so far
			// (i.e. the closest guy would be farther away than previously)
			if (iSpotClosestThreatRange > iClosestThreatRange)
			{
				// remember it instead
				iClosestThreatRange = iSpotClosestThreatRange;

				sBestSpot = sGridNo;
				//bBestEscapeDirection = bEscapeDirection;
			}
		}

	}

	return( sBestSpot );
}

// sevenfm_AI: helper for lower-bound-sorted PlotPath pruning in FindNearestUngassedLand
struct UngassedCandidate
{
	INT32	sGridNo;
	INT32	iLowerBound;
	INT32	iAvoidPenalty;
};

static int CompareUngassedCandidates(const void *pA, const void *pB)
{
	const UngassedCandidate *a = (const UngassedCandidate *)pA;
	const UngassedCandidate *b = (const UngassedCandidate *)pB;
	if (a->iLowerBound < b->iLowerBound) return -1;
	if (a->iLowerBound > b->iLowerBound) return 1;
	return (a->sGridNo < b->sGridNo) ? -1 : ((a->sGridNo > b->sGridNo) ? 1 : 0);
}

INT32 FindNearestUngassedLand(SOLDIERTYPE *pSoldier)
{
	INT32 sGridNo, sClosestLand = NOWHERE, sPathCost, sShortestPath = 1000;
	INT16 sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32 iSearchRange, iIgnoreRange = 0;
	INT16 sDistance, sOriginalDistance;
	INT32 iMaxSearchRange = 35;
	UINT16 usMovementMode = DetermineMovementMode(pSoldier, AI_ACTION_LEAVE_WATER_GAS);
	BOOLEAN fFoundReachable = FALSE;
	BOOLEAN fAvoidEnemy = FALSE;
	UINT8 ubSpotDangerLevel = 0;
	UINT8 ubCurrentSpotDangerLevel = SpotDangerLevel(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);

	sOriginalDistance = DistanceToClosestActiveOpponent(pSoldier, pSoldier->sGridNo);

	if (pSoldier->aiData.bAlertStatus >= STATUS_RED &&	// only when alert is raised
		!pSoldier->aiData.bNeutral &&					// neutral folks don't care about enemies
		pSoldier->aiData.bOrders != SEEKENEMY &&		// SEEKENEMY should move to closest opponent
		sOriginalDistance >= 0 &&						// check that there is active known opponent
		!InGas(pSoldier, pSoldier->sGridNo) &&			// when in gas/fire, always choose closest spot
		!FindBombNearby(pSoldier, pSoldier->sGridNo, BOMB_DETECTION_RANGE))
	{
		fAvoidEnemy = TRUE;
	}

	if (!AllowComplexAI(pSoldier))
	{
		iMaxSearchRange = 25;
	}

	if (!gfTurnBasedAI)
	{
		// sevenfm_AI: scale RT gas-escape search range under dynamic complexity pressure
		iMaxSearchRange = AIComplexity::GetRealTimeSearchMaxRange(pSoldier, 15);
	}

	// sevenfm_AI: compute exact minimum per-tile AP and start-movement AP lower bound for branch-and-bound PlotPath pruning
	UINT16 usEffectiveMode = (usMovementMode && pSoldier->bReverse) ? WALKING : usMovementMode;
	INT32 iFlatAP = APBPConstants[AP_MOVEMENT_FLAT];
	if (usEffectiveMode == RUNNING || usEffectiveMode == ADULTMONSTER_WALKING)
	{
		iFlatAP += APBPConstants[AP_MODIFIER_RUN];
		if (pSoldier->IsVehicle() && iFlatAP > 2)
		{
			iFlatAP -= 2 * APBPConstants[AP_MAXIMUM] / 100;
		}
	}
	else if (usEffectiveMode == SWATTING)
	{
		iFlatAP += APBPConstants[AP_MODIFIER_SWAT];
	}
	else if (usEffectiveMode == CRAWLING)
	{
		iFlatAP += APBPConstants[AP_MODIFIER_CRAWL] - APBPConstants[AP_MAXIMUM] / 100;
	}
	else
	{
		iFlatAP += APBPConstants[AP_MODIFIER_WALK];
	}
	INT32 iRedPct = min((INT32)50, (INT32)gSkillTraitValues.ubATAPsMovementReduction);
	INT32 iMinTileAP = max(1, (iFlatAP * (100 - iRedPct)) / 100);
	INT32 iMinStartAP = max(0, (INT32)MinAPsToStartMovement(pSoldier, usEffectiveMode) - (INT32)GetAPsStartRun(pSoldier));

	static UngassedCandidate saCandidates[5184];

	// start with a small search area, and expand it if we're unsuccessful
	// this should almost never need to search farther than 5 or 10 squares...
	// sevenfm: stop searching if there is no reachable spots withing 5 tiles
	for (iSearchRange = 5; iSearchRange <= iMaxSearchRange && (fFoundReachable || iSearchRange <= 5); iIgnoreRange = iSearchRange, iSearchRange += 10)
	{
		// sevenfm_AI: reuse CalcGridSearchBounds + BuildPathReachableGrid (fixes MAXROW vertical bounds on non-square maps)
		CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
		BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, 0);

		UINT32 uiCandCount = 0;

		// SET UP DOUBLE-LOOP TO COLLECT LEGAL SAFE CANDIDATES WITH EXACT COST LOWER BOUNDS
		for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
		{
			for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
			{
				// sevenfm: optimization - skip spots checked in previous loop
				if (sXOffset <= iIgnoreRange && sXOffset >= -iIgnoreRange && sYOffset <= iIgnoreRange && sYOffset >= -iIgnoreRange)
				{
					continue;
				}

				// calculate the next potential gridno
				sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
				//NumMessage("Testing gridno #",gridno);
				if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
				{
					continue;
				}

				if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
				{
					continue;
				}

				// found reachable spot
				fFoundReachable = TRUE;

				// ignore blacklisted spot
				if ( sGridNo == pSoldier->pathing.sBlackList )
				{
					continue;
				}

				if (!LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, WATEROK, 0))
				{
					continue;		// skip on to the next potential grid
				}

				ubSpotDangerLevel = SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel);
				if (ubSpotDangerLevel > 0 && ubSpotDangerLevel >= ubCurrentSpotDangerLevel)
				{
					continue;
				}

				INT32 iAvoidPenalty = 0;
				if (fAvoidEnemy)
				{
					// sevenfm_AI: evaluate candidate sGridNo instead of pSoldier->sGridNo
					sDistance = DistanceToClosestActiveOpponent(pSoldier, sGridNo);

					// penalty if moving closer to enemy
					if (sDistance >= 0 && sOriginalDistance >= 0 && sDistance < sOriginalDistance)
					{
						iAvoidPenalty = (sOriginalDistance - sDistance) * (APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK]);
					}
				}

				INT32 iAbsX = (sXOffset >= 0) ? sXOffset : -sXOffset;
				INT32 iAbsY = (sYOffset >= 0) ? sYOffset : -sYOffset;
				INT32 iChebDist = (iAbsX >= iAbsY) ? iAbsX : iAbsY;
				INT32 iLowerBound = iMinStartAP + iChebDist * iMinTileAP + iAvoidPenalty;

				if (iLowerBound < sShortestPath && uiCandCount < 5184)
				{
					saCandidates[uiCandCount].sGridNo = sGridNo;
					saCandidates[uiCandCount].iLowerBound = iLowerBound;
					saCandidates[uiCandCount].iAvoidPenalty = iAvoidPenalty;
					uiCandCount++;
				}
			}
		}

		// sevenfm_AI: sort ring candidates by lower bound ascending so PlotPath stops immediately once iLowerBound >= sShortestPath
		if (uiCandCount > 1)
		{
			qsort(saCandidates, uiCandCount, sizeof(UngassedCandidate), CompareUngassedCandidates);
		}

		for (UINT32 uiCand = 0; uiCand < uiCandCount; uiCand++)
		{
			if (saCandidates[uiCand].iLowerBound >= sShortestPath)
			{
				break;
			}

			sGridNo = saCandidates[uiCand].sGridNo;
			sPathCost = PlotPath(pSoldier, sGridNo, FALSE, FALSE, FALSE, usMovementMode, pSoldier->bStealthMode, pSoldier->bReverse, 0);

			// check if spot is reachable
			if (sPathCost == 0)
			{
				continue;
			}

			sPathCost += saCandidates[uiCand].iAvoidPenalty;

			// if this path is shorter than the one to the closest land found so far
			if (sPathCost < sShortestPath)
			{
				// remember it instead
				sShortestPath = sPathCost;
				//NumMessage("New shortest route = ",shortestPath);

				sClosestLand = sGridNo;
				//NumMessage("New closest land at grid = ",closestLand);
			}
		}

		// if we found a piece of land in this search area		
		if (!TileIsOutOfBounds(sClosestLand))	// quit now, no need to look any farther
			break;
	}

	//NumMessage("closestLand = ",closestLand);
	return(sClosestLand);
}

INT32 FindNearbyDarkerSpot( SOLDIERTYPE *pSoldier )
{
	INT32 sGridNo, sClosestSpot = NOWHERE, sPathCost;
	INT32	iSpotValue, iBestSpotValue = 1000;
	INT16 sMaxLeft,sMaxRight,sMaxUp,sMaxDown,sXOffset,sYOffset;
	INT32 iSearchRange, iIgnoreRange = 0;
	INT32 iMaxSearchRange = 35;
	INT8 bLightLevel, bCurrLightLevel, bLightDiff;
	INT32 iRoamRange;
	INT32 sOrigin;
	UINT16 usMovementMode = DetermineMovementMode(pSoldier, AI_ACTION_LEAVE_WATER_GAS);
	BOOLEAN fFoundReachable = FALSE;
	BOOLEAN fAvoidEnemy = FALSE;
	INT32	sDistance, sOriginalDistance;

	bCurrLightLevel = LightTrueLevel( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	sOriginalDistance = DistanceToClosestActiveOpponent(pSoldier, pSoldier->sGridNo);

	if (!pSoldier->aiData.bNeutral &&				// neutral folks don't care about enemies
		pSoldier->aiData.bOrders != SEEKENEMY &&	// SEEKENEMY should move to closest opponent
		sOriginalDistance >= 0 )					// check that there is active known opponent
	{
		fAvoidEnemy = TRUE;
	}

	iRoamRange = RoamingRange( pSoldier, &sOrigin );

	if (!AllowComplexAI(pSoldier))
	{
		iMaxSearchRange = 25;
	}

	if (!gfTurnBasedAI)
	{
		// sevenfm_AI: scale RT dark-spot search range under dynamic complexity pressure
		iMaxSearchRange = AIComplexity::GetRealTimeSearchMaxRange(pSoldier, 15);
	}

	UINT8 ubCurrentDanger = SpotDangerLevel(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);

	// start with a small search area, and expand it if we're unsuccessful
	// this should almost never need to search farther than 5 or 10 squares...
	for (iSearchRange = 5; iSearchRange <= iMaxSearchRange && (fFoundReachable || iSearchRange <= 5); iIgnoreRange = iSearchRange, iSearchRange += 10)
	{
		// sevenfm_AI: reuse CalcGridSearchBounds + BuildPathReachableGrid (fixes MAXROW vertical bounds on non-square maps)
		CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
		BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, 0);

		// SET UP DOUBLE-LOOP TO STEP THROUGH POTENTIAL GRID #s
		for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
		{
			for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
			{
				// sevenfm: optimization - skip spots checked in previous loop
				if (sXOffset <= iIgnoreRange && sXOffset >= -iIgnoreRange && sYOffset <= iIgnoreRange && sYOffset >= -iIgnoreRange)
				{
					continue;
				}

				// calculate the next potential gridno
				sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
				//NumMessage("Testing gridno #",gridno);
				if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
				{
					continue;
				}

				if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
				{
					continue;
				}

				fFoundReachable = TRUE;

				// ignore blacklisted spot
				if ( sGridNo == pSoldier->pathing.sBlackList )
				{
					continue;
				}

				// require this character to stay within their roam range
				if (PythSpacesAway(sOrigin, sGridNo) > iRoamRange)
				{
					continue;
				}				

				if (InLightAtNight(sGridNo, pSoldier->pathing.bLevel))
				{
					continue;
				}

				// screen out anything brighter than our current best spot
				bLightLevel = LightTrueLevel( sGridNo, pSoldier->pathing.bLevel );

				//bLightDiff = gbLightSighting[0][ bCurrLightLevel ] - gbLightSighting[0][ bLightLevel ];
				bLightDiff = gGameExternalOptions.ubBrightnessVisionMod[ bCurrLightLevel ] - gGameExternalOptions.ubBrightnessVisionMod[ bLightLevel ];
				// if the spot is darker than our current location, then bLightDiff > 0
				// plus ignore differences of just 1 light level
				if ( bLightDiff <= 1 )
				{
					continue;
				}

				if (!LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, WATEROK, 0))
				{
					continue;		// skip on to the next potential grid
				}

				UINT8 ubSpotDanger = SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel);
				if (ubSpotDanger > 0 && ubSpotDanger >= ubCurrentDanger)
				{
					continue;
				}

				sPathCost = PlotPath(pSoldier, sGridNo, FALSE, FALSE, FALSE, usMovementMode, pSoldier->bStealthMode, pSoldier->bReverse, 0);

				// check if spot is reachable
				if(sPathCost == 0)
				{
					continue;		// skip on to the next potential grid
				}

				if (fAvoidEnemy)
				{
					// sevenfm_AI: evaluate candidate sGridNo instead of pSoldier->sGridNo
					sDistance = DistanceToClosestActiveOpponent(pSoldier, sGridNo);

					// penalty if moving closer to enemy
					if (sDistance >= 0 && sOriginalDistance >= 0 && sDistance < sOriginalDistance)
					{
						//sPathCost += APBPConstants[AP_MAXIMUM];
						sPathCost += (sOriginalDistance - sDistance) * (APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK]);
					}
				}

				// decrease the "cost" of the spot by the amount of light/darkness
				iSpotValue = sPathCost * 2 - bLightDiff;

				if ( iSpotValue < iBestSpotValue )
				{
					// remember it instead
					iBestSpotValue = iSpotValue;
					//NumMessage("New shortest route = ",shortestPath);

					sClosestSpot = sGridNo;
					//NumMessage("New closest land at grid = ",closestLand);
				}
			}
		}

		// if we found a piece of land in this search area		
		if (!TileIsOutOfBounds(sClosestSpot))	// quit now, no need to look any farther
		{
			break;
		}
	}

	return(sClosestSpot);
}

#define MINIMUM_REQUIRED_STATUS 70

INT8 SearchForItems( SOLDIERTYPE * pSoldier, INT8 bReason, UINT16 usItem )
{
	DebugAI( AI_MSG_INFO, pSoldier, String("---SearchForItems [%d] bReason %d usItem %d", pSoldier->ubID, bReason, usItem) );

	INT32		iSearchRange;
	INT16		sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32		sGridNo;
	INT32		sBestSpot = NOWHERE;
	INT32		iTempValue, iValue, iBestValue = 0;
	ITEM_POOL	*pItemPool;
	OBJECTTYPE	*pObj;
	INVTYPE		*pItem;
	INT32		iItemIndex, iBestItemIndex;
	BOOLEAN		fDumbEnoughtoPickup = FALSE;

	// sevenfm
	UINT8		ubMinGunStatus = MINIMUM_REQUIRED_STATUS;
	BOOLEAN		fHasGun = FALSE;
	UINT8		ubDeadliness = 0;
	INT8		bGunSlot = FindAIUsableObjClass(pSoldier, IC_GUN);

	if (bGunSlot != NO_SLOT)
	{
		fHasGun = TRUE;
		ubDeadliness = Weapon[pSoldier->inv[bGunSlot].usItem].ubDeadliness;
	}

	// if we don't have a gun, try to pick up weapon even in bad status
	// sevenfm: search for weapon in case gun is not in hand
	if (!fHasGun)
	{
		ubMinGunStatus = 35;
	}

	iTempValue = -1;
	iItemIndex = iBestItemIndex = -1;

	// No fair picking up weapons while boxing!
	if (gTacticalStatus.bBoxingState == BOXING)
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---no picking up items for boxers!") );
		return AI_ACTION_NONE;
	}

	if (pSoldier->bActionPoints < GetBasicAPsToPickupItem( pSoldier ))
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---not enough AP!") );
		return( AI_ACTION_NONE );
	}

	if ( !IS_MERC_BODY_TYPE( pSoldier ) )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---not merc bodytype!") );
		return( AI_ACTION_NONE );
	}

	// sevenfm: use maximum search range
	if (gfTurnBasedAI)
		iSearchRange = TACTICAL_RANGE / 2;
	else
		iSearchRange = TACTICAL_RANGE / 4;

	if (!AllowComplexAI(pSoldier))
		iSearchRange = iSearchRange / 2;

	// sevenfm: limit search range if blinded
	if (pSoldier->bBlindedCounter)
		iSearchRange = 1;

	DebugAI( AI_MSG_INFO, pSoldier, String("---use search range %d", iSearchRange) );

	// sevenfm_AI: reuse CalcGridSearchBounds (fixes MAXROW vertical bounds on non-square maps)
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);

	// Call FindBestPath to set flags in all locations that we can
	// walk into within range.	We have to set some things up first...

	// set the distance limit of the square region
	gubNPCDistLimit = (UINT8) iSearchRange;

	// set an AP limit too, to our APs less the cost of picking up an item
	// and less the cost of dropping an item since we might need to do that
	gubNPCAPBudget = pSoldier->bActionPoints - GetBasicAPsToPickupItem( pSoldier );

	// reset the "reachable" flags in the region we're looking at
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			gpWorldLevelData[sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);
		}
	}

	FindBestPath( pSoldier, GRIDSIZE, pSoldier->pathing.bLevel, DetermineMovementMode( pSoldier, AI_ACTION_PICKUP_ITEM ), COPYREACHABLE, 0 );//dnl ch50 071009

	// Flugente: if the soldier is 'dumb enough', he may pick up certain items... which can be used to lure the AI into traps
	if ( pSoldier->stats.bWisdom < 70 )
	{
		DebugAI( AI_MSG_INFO, pSoldier, String("---dumb enough to pick up items") );
		fDumbEnoughtoPickup = TRUE;
	}

	BOOLEAN fCurrentDangerReady = FALSE;
	UINT8 ubCurrentSpotDanger = 0;

	// SET UP DOUBLE-LOOP TO STEP THROUGH POTENTIAL GRID #s
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			// sevenfm_AI: check cheap item-pool, reachable, and blacklist flags before LegalNPCDestination/SpotDangerLevel
			if ( !(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_ITEMPOOL_PRESENT)
				|| !(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE) )
			{
				continue;
			}

			// ignore blacklisted spot
			if ( sGridNo == pSoldier->pathing.sBlackList )
			{
				continue;
			}

			if (sGridNo != pSoldier->sGridNo && !LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, NOWATER, 0))
			{
				continue;		// skip on to the next potential grid
			}

			if (sGridNo != pSoldier->sGridNo)
			{
				if (!fCurrentDangerReady)
				{
					ubCurrentSpotDanger = SpotDangerLevel(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);
					fCurrentDangerReady = TRUE;
				}
				if (SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel) > ubCurrentSpotDanger)
				{
					continue;
				}
			}

			{
				DebugAI( AI_MSG_INFO, pSoldier, String("check spot %d, found items", sGridNo) );

				iValue = 0;
				GetItemPool( sGridNo, &pItemPool, pSoldier->pathing.bLevel );
				switch( bReason )
				{
				case SEARCH_AMMO:
					// we are looking for ammo to match the gun in usItem
					DebugAI( AI_MSG_INFO, pSoldier, String("---SEARCH_AMMO") );
					while( pItemPool )
					{
						pObj = &(gWorldItems[ pItemPool->iItemIndex ].object);
						pItem = &(Item[pObj->usItem]);
						DebugAI( AI_MSG_INFO, pSoldier, String("---check item %d at %d status %d", pObj->usItem, sGridNo, (*pObj)[0]->data.objectStatus) );

						// sevenfm: don't search for guns if we should search for ammo
						/*if ( pItem->usItemClass == IC_GUN && (*pObj)[0]->data.objectStatus >= MINIMUM_REQUIRED_STATUS )
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---gun has good status") );

							// maybe this gun has ammo (adjust for whether it is better than ours!)
							if ( (*pObj)[0]->data.gun.bGunAmmoStatus < 0 || (*pObj)[0]->data.gun.ubGunShotsLeft == 0 || (Item[pObj->usItem].fingerprintid && (*pObj)[0]->data.ubImprintID != NOBODY && (*pObj)[0]->data.ubImprintID != pSoldier->ubID) )
							{
								DebugAI( AI_MSG_INFO, pSoldier, String("---gun has no ammo or bad fingerprint") );
								iTempValue = 0;
							}
							else
							{
								iTempValue = (*pObj)[0]->data.gun.ubGunShotsLeft * Weapon[pObj->usItem].ubDeadliness / Weapon[usItem].ubDeadliness;
							}
						}
						else */
						if ( ValidAmmoType( usItem, pObj->usItem ) && !(pObj->fFlags & OBJECT_AI_UNUSABLE) )
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---good ammo") );
							iTempValue = TotalPoints( pObj );
						}
						else
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---not gun, not ammo - skip") );
							iTempValue = 0;
						}
						DebugAI( AI_MSG_INFO, pSoldier, String("---iTempValue %d", iTempValue) );
						if (iTempValue > iValue )
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---select this ammo") );
							iValue = iTempValue;
							iItemIndex = pItemPool->iItemIndex;
						}
						pItemPool = pItemPool->pNext;
					}
					break;
				case SEARCH_WEAPONS:
					DebugAI( AI_MSG_INFO, pSoldier, String("---SEARCH_WEAPONS") );
					while( pItemPool )
					{
						pObj = &(gWorldItems[ pItemPool->iItemIndex ].object);
						pItem = &(Item[pObj->usItem]);
						DebugAI( AI_MSG_INFO, pSoldier, String("---check item %d at %d status %d", pObj->usItem, sGridNo, (*pObj)[0]->data.objectStatus) );

						// sevenfm: pick up gun even with bad status if we don't have any gun
						//if (pItem->usItemClass & IC_WEAPON && (*pObj)[0]->data.objectStatus >= MINIMUM_REQUIRED_STATUS )
						if (pItem->usItemClass & IC_WEAPON && (*pObj)[0]->data.objectStatus >= ubMinGunStatus && !(pObj->fFlags & OBJECT_AI_UNUSABLE) )
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---weapon has good status") );

							if( (pItem->usItemClass & IC_GUN) && 
								((*pObj)[0]->data.gun.bGunAmmoStatus < 0 || (*pObj)[0]->data.gun.ubGunShotsLeft == 0 || (( Item[pObj->usItem].fingerprintid ) && (*pObj)[0]->data.ubImprintID != NOBODY && (*pObj)[0]->data.ubImprintID != pSoldier->ubID) ) )
							{
								// jammed or out of ammo, skip it!
								DebugAI( AI_MSG_INFO, pSoldier, String("---jammed or out of ammo, skip it!") );
								iTempValue = 0;
							}
							// sevenfm: take into account trait skills
							// gemini: merge trait mismatch check with deadliness comparison so matching guns are evaluated
							else if (fHasGun)
							{
								if (NUM_SKILL_TRAITS(pSoldier, SNIPER_NT) > 1 && Weapon[pObj->usItem].ubWeaponType != GUN_SN_RIFLE ||
									HAS_SKILL_TRAIT(pSoldier, SNIPER_NT) && Weapon[pObj->usItem].ubWeaponType != GUN_SN_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_AS_RIFLE ||
									HAS_SKILL_TRAIT(pSoldier, AUTO_WEAPONS_NT) && Weapon[pObj->usItem].ubWeaponType != GUN_LMG && Weapon[pObj->usItem].ubWeaponType != GUN_AS_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_SMG ||
									HAS_SKILL_TRAIT(pSoldier, RANGER_NT) && Weapon[pObj->usItem].ubWeaponType != GUN_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_SHOTGUN)
								{
									DebugAI(AI_MSG_INFO, pSoldier, String("---weapon not matching soldier's skill trait, skip it!"));
									iTempValue = 0;
								}
								else
								{
									// sevenfm: compare deadliness only if weapon in hand is a gun (not a launcher, knife etc...)
									// for example, we should pick up a gun if we hold a launcher in our hands
									DebugAI( AI_MSG_INFO, pSoldier, String("---compare with gun in hand") );
									if (Weapon[pObj->usItem].ubDeadliness > ubDeadliness)
									{
										iTempValue = 100 + (Weapon[pObj->usItem].ubDeadliness - ubDeadliness);
									}
									else
									{
										iTempValue = 0;
									}
								}
							}
							else
							{
								iTempValue = 200 + Weapon[pObj->usItem].ubDeadliness;
							}
						}
						else
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---not weapon or bad status") );
							iTempValue = 0;
						}
						DebugAI( AI_MSG_INFO, pSoldier, String("---iTempValue %d", iTempValue) );
						if (iTempValue > iValue )
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---select this weapon") );
							iValue = iTempValue;
							iItemIndex = pItemPool->iItemIndex;
						}
						pItemPool = pItemPool->pNext;
					}
					break;
				default:
					DebugAI( AI_MSG_INFO, pSoldier, String("---search items") );
					while( pItemPool )
					{
						pObj = &(gWorldItems[ pItemPool->iItemIndex ].object);
						pItem = &(Item[pObj->usItem]);
						DebugAI( AI_MSG_INFO, pSoldier, String("---check item %d at %d status %d", pObj->usItem, sGridNo, (*pObj)[0]->data.objectStatus) );
						if ( pItem->usItemClass & IC_WEAPON && (*pObj)[0]->data.objectStatus >= MINIMUM_REQUIRED_STATUS && !(pObj->fFlags & OBJECT_AI_UNUSABLE))
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---gun has good status") );
							if( (pItem->usItemClass & IC_GUN) && 
								((*pObj)[0]->data.gun.bGunAmmoStatus < 0 || (*pObj)[0]->data.gun.ubGunShotsLeft == 0 || (( Item[pObj->usItem].fingerprintid ) && (*pObj)[0]->data.ubImprintID != NOBODY && (*pObj)[0]->data.ubImprintID != pSoldier->ubID) ) )
							{
								// jammed or out of ammo, skip it!
								DebugAI( AI_MSG_INFO, pSoldier, String("---jammed or out of ammo, skip it!") );
								iTempValue = 0;
							}
							// sevenfm: take into account trait skills
							// gemini: merge trait mismatch check with deadliness comparison so matching guns are evaluated
							else if (fHasGun)
							{
								if (NUM_SKILL_TRAITS(pSoldier, SNIPER_NT) > 1 && Weapon[pObj->usItem].ubWeaponType != GUN_SN_RIFLE ||
									HAS_SKILL_TRAIT(pSoldier, SNIPER_NT) && Weapon[pObj->usItem].ubWeaponType != GUN_SN_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_AS_RIFLE ||
									HAS_SKILL_TRAIT(pSoldier, AUTO_WEAPONS_NT) && Weapon[pObj->usItem].ubWeaponType != GUN_LMG && Weapon[pObj->usItem].ubWeaponType != GUN_AS_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_SMG ||
									HAS_SKILL_TRAIT(pSoldier, RANGER_NT) && Weapon[pObj->usItem].ubWeaponType != GUN_RIFLE && Weapon[pObj->usItem].ubWeaponType != GUN_SHOTGUN)
								{
									DebugAI(AI_MSG_INFO, pSoldier, String("---weapon not matching soldier's skill trait, skip it!"));
									iTempValue = 0;
								}
								else
								{
									DebugAI( AI_MSG_INFO, pSoldier, String("---compare with weapon in hand") );
									if (Weapon[pObj->usItem].ubDeadliness > ubDeadliness)
									{
										iTempValue = 100 + (Weapon[pObj->usItem].ubDeadliness - Weapon[pSoldier->inv[HANDPOS].usItem].ubDeadliness);
									}
									else
									{
										iTempValue = 0;
									}
								}
							}
							else
							{
								iTempValue = 200 + Weapon[pObj->usItem].ubDeadliness;
							}
							DebugAI( AI_MSG_INFO, pSoldier, String("---iTempValue %d", iTempValue) );
						}
						else if	(pItem->usItemClass == IC_ARMOUR && (*pObj)[0]->data.objectStatus >= MINIMUM_REQUIRED_STATUS && !(pObj->fFlags & OBJECT_AI_UNUSABLE))
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---armour has good status") );

							switch( Armour[pItem->ubClassIndex].ubArmourClass )
							{
							case ARMOURCLASS_HELMET:
								DebugAI(AI_MSG_INFO, pSoldier, String("---ARMOURCLASS_HELMET"));
								if (pSoldier->inv[HELMETPOS].exists() == false)
								{
									iTempValue = 200 + EffectiveArmour( pObj );
								}
								else if ( EffectiveArmour( &(pSoldier->inv[HELMETPOS]) ) < EffectiveArmour( pObj ) )
								{
									iTempValue = 100 + (EffectiveArmour( pObj ) - EffectiveArmour( &(pSoldier->inv[HELMETPOS])));
								}
								else
								{
									iTempValue = 0;
								}
								DebugAI(AI_MSG_INFO, pSoldier, String("---iTempValue %d", iTempValue));
								break;
							case ARMOURCLASS_VEST:
								DebugAI(AI_MSG_INFO, pSoldier, String("---ARMOURCLASS_VEST"));
								if (pSoldier->inv[VESTPOS].exists() == false)
								{
									iTempValue = 200 + EffectiveArmour( pObj );
								}
								else if (EffectiveArmour(&(pSoldier->inv[VESTPOS])) < EffectiveArmour(pObj))
								{
									iTempValue = 100 + (EffectiveArmour(pObj) - EffectiveArmour(&(pSoldier->inv[VESTPOS])));
								}
								else
								{
									iTempValue = 0;
								}
								DebugAI(AI_MSG_INFO, pSoldier, String("---iTempValue %d", iTempValue));
								break;
							case ARMOURCLASS_LEGGINGS:
								DebugAI(AI_MSG_INFO, pSoldier, String("---ARMOURCLASS_LEGGINGS"));
								if (pSoldier->inv[LEGPOS].exists() == false)
								{
									iTempValue = 200 + EffectiveArmour( pObj );
								}
								else if (EffectiveArmour(&(pSoldier->inv[LEGPOS])) < EffectiveArmour(pObj))
								{
									iTempValue = 100 + (EffectiveArmour(pObj) - EffectiveArmour(&(pSoldier->inv[LEGPOS])));
								}
								else
								{
									iTempValue = 0;
								}
								DebugAI(AI_MSG_INFO, pSoldier, String("---iTempValue %d", iTempValue));
								break;
							default:
								// WANNE: Fix a vanilla bug: When an enemy soldier is looking for items and finds a non-helmet/vest/leggings piece of armour it was incorrectly considered for pickup.
								// Fixed by Tron (Stracciatella): Revision: 5719
								// break;
								// continue; <- silversurfer: bad idea, this causes the game to hang
								// to make sure that the item isn't considered set iTempValue to zero and get out
								{
									iTempValue = 0;
									break;
								}
							}
						}
						// Flugente: if the soldier is 'dumb enough', he may pick up 'interesting items'. This can be used to lure him into traps (a certain scene in FMJ comes to mind)
						else if ( fDumbEnoughtoPickup && pItem->usItemClass == IC_MISC && HasItemFlag(pObj->usItem, ATTENTION_ITEM) && !(pObj->fFlags & OBJECT_AI_UNUSABLE))
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---dumb soldier picks up item!") );
							// oooh... shiny!
							iTempValue = 1000;
						}
						else
						{
							iTempValue = 0;
						}

						DebugAI( AI_MSG_INFO, pSoldier, String("---iTempValue %d", iTempValue) );

						if (iTempValue > iValue )
						{
							DebugAI( AI_MSG_INFO, pSoldier, String("---select item") );
							iValue = iTempValue;
							iItemIndex = pItemPool->iItemIndex;
						}
						pItemPool = pItemPool->pNext;
					}
					break;
				}
				iValue = (3 * iValue) / (3 + PythSpacesAway( sGridNo, pSoldier->sGridNo ));
				DebugAI( AI_MSG_INFO, pSoldier, String("---iBestValue %d", iBestValue) );
				DebugAI( AI_MSG_INFO, pSoldier, String("---value modified by distance %d", iValue) );
				if (iValue > iBestValue )
				{
					DebugAI( AI_MSG_INFO, pSoldier, String("---select item at %d", sGridNo) );
					sBestSpot = sGridNo;
					iBestValue = iValue;
					iBestItemIndex = iItemIndex;
				}
			}
		}
	}

	if (!TileIsOutOfBounds(sBestSpot))
	{
		DebugAI( AI_MSG_INFO, pSoldier, String( "%d decides to pick up %S", pSoldier->ubID, ItemNames[ gWorldItems[ iBestItemIndex ].object.usItem ] ) );
		if (Item[gWorldItems[ iBestItemIndex ].object.usItem].usItemClass == IC_GUN)
		{
			//CHRISL: This is the line from ADB's code but I removed it, for now, to match what 0verhaul has been working on
			//if (pSoldier->inv[HANDPOS].exists() == true && PlaceInAnyPocket(pSoldier, &pSoldier->inv[HANDPOS], false) == false)
			if (FindBetterSpotForItem( pSoldier, HANDPOS ) == FALSE)
			{
				if (pSoldier->bActionPoints < GetBasicAPsToPickupItem( pSoldier ) + GetBasicAPsToPickupItem( pSoldier ))
				{
					return( AI_ACTION_NONE );
				}

				if (pSoldier->inv[HANDPOS].fFlags & OBJECT_UNDROPPABLE)
				{
					// destroy this item!
					DebugAI( AI_MSG_INFO, pSoldier, String( "%d decides he must drop %S first so destroys it", pSoldier->ubID, ItemNames[ pSoldier->inv[HANDPOS].usItem ] ) );
					DeleteObj( &(pSoldier->inv[HANDPOS]) );
					DeductPoints( pSoldier, GetBasicAPsToPickupItem( pSoldier ), 0, AFTERACTION_INTERRUPT );
				}
				else
				{
					// we want to drop this item!
					DebugAI( AI_MSG_INFO, pSoldier, String( "%d decides he must drop %S first", pSoldier->ubID, ItemNames[ pSoldier->inv[HANDPOS].usItem ] ) );

					pSoldier->aiData.bNextAction = AI_ACTION_PICKUP_ITEM;
					pSoldier->aiData.usNextActionData = sBestSpot;
					pSoldier->iNextActionSpecialData = iBestItemIndex;

					// sevenfm: if we decide to drop item, we should mark it as unusable first
					pSoldier->inv[HANDPOS].fFlags |= OBJECT_AI_UNUSABLE;
					pSoldier->aiData.usActionData = HANDPOS;
					
					return( AI_ACTION_DROP_ITEM );
				}
			}
		}
		pSoldier->aiData.uiPendingActionData1 = iBestItemIndex;
		pSoldier->aiData.usActionData = sBestSpot;
		return( AI_ACTION_PICKUP_ITEM );
	}

	return( AI_ACTION_NONE );
}

INT32 FindClosestDoor( SOLDIERTYPE * pSoldier )
{
	INT32		sClosestDoor = NOWHERE;
	INT32		iSearchRange;
	INT16		sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32 sGridNo;
	INT32		iDist, iClosestDist = 10;

	iSearchRange = 5;

	// sevenfm_AI: reuse CalcGridSearchBounds (fixes MAXROW vertical bounds on non-square maps)
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
	// SET UP DOUBLE-LOOP TO STEP THROUGH POTENTIAL GRID #s
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if (FindStructure( sGridNo, STRUCTURE_ANYDOOR ) != NULL)
			{
				iDist = PythSpacesAway( pSoldier->sGridNo, sGridNo );
				if (iDist < iClosestDist)
				{
					iClosestDist = iDist;
					sClosestDoor = sGridNo;
				}
			}
		}
	}

	return( sClosestDoor );
}

INT32 FindNearestEdgepointOnSpecifiedEdge( INT32 sGridNo, INT8 bEdgeCode )
{
	INT32			iLoop;
	INT32			*psEdgepointArray;
	INT32			iEdgepointArraySize;
	INT32			sClosestSpot = NOWHERE, sClosestDist = 0x7FFF, sTempDist;

	switch( bEdgeCode )
	{
	case NORTH_EDGEPOINT_SEARCH:
		psEdgepointArray = gps1stNorthEdgepointArray;
		iEdgepointArraySize = gus1stNorthEdgepointArraySize;
		break;
	case EAST_EDGEPOINT_SEARCH:
		psEdgepointArray = gps1stEastEdgepointArray;
		iEdgepointArraySize = gus1stEastEdgepointArraySize;
		break;
	case SOUTH_EDGEPOINT_SEARCH:
		psEdgepointArray = gps1stSouthEdgepointArray;
		iEdgepointArraySize = gus1stSouthEdgepointArraySize;
		break;
	case WEST_EDGEPOINT_SEARCH:
		psEdgepointArray = gps1stWestEdgepointArray;
		iEdgepointArraySize = gus1stWestEdgepointArraySize;
		break;
	default:
		// WTF???
		return( NOWHERE );
	}

	// Do a 2D search to find the closest map edgepoint and
	// try to create a path there

	for ( iLoop = 0; iLoop < iEdgepointArraySize; iLoop++ )
	{
		sTempDist = PythSpacesAway( sGridNo, psEdgepointArray[ iLoop ] );
		if ( sTempDist < sClosestDist )
		{
			sClosestDist = sTempDist;
			sClosestSpot = psEdgepointArray[ iLoop ];
		}
	}

	return( sClosestSpot );
}

INT32 FindNearestEdgePoint( INT32 sGridNo )
{
	INT16			sGridX, sGridY;
	INT16			sScreenX, sScreenY, sMaxScreenX, sMaxScreenY;
	INT16			sDist[5], sMinDist;
	INT32			iLoop;
	INT8			bMinIndex;
	INT32 *		psEdgepointArray;
	INT32			iEdgepointArraySize;
	INT32			sClosestSpot = NOWHERE, sClosestDist = 0x7FFF, sTempDist;

	ConvertGridNoToXY( sGridNo, &sGridX, &sGridY );
	GetWorldXYAbsoluteScreenXY( sGridX, sGridY, &sScreenX, &sScreenY );

	sMaxScreenX = gsBRX - gsTLX;
	sMaxScreenY = gsBRY - gsTLY;

	sDist[0] = 0x7FFF;
	sDist[1] = sScreenX;									// west
	sDist[2] = sMaxScreenX - sScreenX;		// east
	sDist[3] = sScreenY;									// north
	sDist[4] = sMaxScreenY - sScreenY;		// south

	sMinDist = sDist[0];
	bMinIndex = 0;
	for( iLoop = 1; iLoop < 5; iLoop++)
	{
		if ( sDist[ iLoop ] < sMinDist )
		{
			sMinDist = sDist[ iLoop ];
			bMinIndex = (INT8) iLoop;
		}
	}

	switch( bMinIndex )
	{
	case 1:
		psEdgepointArray = gps1stWestEdgepointArray;
		iEdgepointArraySize = gus1stWestEdgepointArraySize;
		break;
	case 2:
		psEdgepointArray = gps1stEastEdgepointArray;
		iEdgepointArraySize = gus1stEastEdgepointArraySize;
		break;
	case 3:
		psEdgepointArray = gps1stNorthEdgepointArray;
		iEdgepointArraySize = gus1stNorthEdgepointArraySize;
		break;
	case 4:
		psEdgepointArray = gps1stSouthEdgepointArray;
		iEdgepointArraySize = gus1stSouthEdgepointArraySize;
		break;
	default:
		// WTF???
		return( NOWHERE );
	}

	// Do a 2D search to find the closest map edgepoint and
	// try to create a path there

	for ( iLoop = 0; iLoop < iEdgepointArraySize; iLoop++ )
	{
		sTempDist = PythSpacesAway( sGridNo, psEdgepointArray[ iLoop ] );
		if ( sTempDist < sClosestDist )
		{
			sClosestDist = sTempDist;
			sClosestSpot = psEdgepointArray[ iLoop ];
		}
	}

	return( sClosestSpot );
}

#define EDGE_OF_MAP_SEARCH 5

INT32 FindNearbyPointOnEdgeOfMap( SOLDIERTYPE * pSoldier, INT8 * pbDirection )
{
	INT32		iSearchRange;
	INT16		sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;

	INT32 sGridNo, sClosestSpot = NOWHERE;
	INT8	bDirection, bClosestDirection;
	INT32 iPathCost, iClosestPathCost = 1000;

	bClosestDirection = -1;

	// Call FindBestPath to set flags in all locations that we can
	// walk into within range.	We have to set some things up first...

	// set the distance limit of the square region
	gubNPCDistLimit = EDGE_OF_MAP_SEARCH;

	iSearchRange = EDGE_OF_MAP_SEARCH;

	// determine maximum horizontal limits
	sMaxLeft  = min( iSearchRange, (pSoldier->sGridNo % MAXCOL));
	//NumMessage("sMaxLeft = ",sMaxLeft);
	sMaxRight = min( iSearchRange, MAXCOL - ((pSoldier->sGridNo % MAXCOL) + 1));
	//NumMessage("sMaxRight = ",sMaxRight);

	// determine maximum vertical limits
	sMaxUp   = min( iSearchRange, (pSoldier->sGridNo / MAXROW));
	//NumMessage("sMaxUp = ",sMaxUp);
	sMaxDown = min( iSearchRange, MAXROW - ((pSoldier->sGridNo / MAXROW) + 1));

	// reset the "reachable" flags in the region we're looking at
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			gpWorldLevelData[sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);
		}
	}

	FindBestPath( pSoldier, GRIDSIZE, pSoldier->pathing.bLevel, WALKING, COPYREACHABLE, 0 );//dnl ch50 071009

	// Turn off the "reachable" flag for his current location
	// so we don't consider it
	gpWorldLevelData[pSoldier->sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);

	// SET UP DOUBLE-LOOP TO STEP THROUGH POTENTIAL GRID #s
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			if (GridNoOnEdgeOfMap( sGridNo, &bDirection ) )
			{
				iPathCost = PythSpacesAway( pSoldier->sGridNo, sGridNo );

				if (iPathCost < iClosestPathCost)
				{
					// this place is closer
					sClosestSpot = sGridNo;
					iClosestPathCost = iPathCost;
					bClosestDirection = bDirection;
				}
			}
		}
	}

	*pbDirection = bClosestDirection;
	return( sClosestSpot );
}

INT32 FindRouteBackOntoMap( SOLDIERTYPE * pSoldier, INT32 sDestGridNo )
{
	// the first thing to do is restore the soldier's gridno from the X and Y
	// values

	// well, let's TRY just taking a path to the place we're supposed to go...
	if ( FindBestPath( pSoldier, sDestGridNo, pSoldier->pathing.bLevel, WALKING, COPYROUTE, 0 ) )
	{
		pSoldier->pathing.bPathStored = TRUE;
		return( sDestGridNo );
	}
	else
	{
		return( NOWHERE );
	}

}

INT32 FindClosestBoxingRingSpot( SOLDIERTYPE * pSoldier, BOOLEAN fInRing )
{
	INT32		iSearchRange;
	INT16		sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;

	INT32 sGridNo, sClosestSpot = NOWHERE;
	INT32 iDistance, iClosestDistance = 9999;
	//DBrot: More Rooms
	//UINT8	ubRoom;
	UINT16 usRoom;
	// sevenfm
	SOLDIERTYPE *pDarren;
	//UINT8 ubLoop;
	//BOOLEAN fBoxerSpot;
	pDarren = FindSoldierByProfileID(DARREN, FALSE);

	// set the distance limit of the square region
	iSearchRange = 7;

	// determine maximum horizontal limits
	sMaxLeft  = min( iSearchRange, (pSoldier->sGridNo % MAXCOL));
	//NumMessage("sMaxLeft = ",sMaxLeft);
	sMaxRight = min( iSearchRange, MAXCOL - ((pSoldier->sGridNo % MAXCOL) + 1));
	//NumMessage("sMaxRight = ",sMaxRight);

	/*if ( (pSoldier->bTeam == OUR_TEAM) && (fInRing == FALSE) )
	{
		// have player not go to the left of the ring
		sMaxLeft = 0;
	}*/

	// determine maximum vertical limits
	sMaxUp   = min( iSearchRange, (pSoldier->sGridNo / MAXROW));
	//NumMessage("sMaxUp = ",sMaxUp);
	sMaxDown = min( iSearchRange, MAXROW - ((pSoldier->sGridNo / MAXROW) + 1));

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if (!TileIsOutOfBounds(sGridNo) && 
				InARoom(sGridNo, &usRoom))
			{
				// sevenfm: avoid taking place of AI boxers
				/*fBoxerSpot = FALSE;
				for (ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop)
				{
					if (sGridNo == gsBoxerGridNo[ubLoop])
					{
						fBoxerSpot = TRUE;
						break;
					}
				}*/
				// sevenfm_AI: parenthesize || before && so LegalNPCDestination() is checked for fInRing == TRUE as well
				if ( ( (fInRing && usRoom == BOXING_RING) || (!fInRing && usRoom != BOXING_RING) ) && 
					LegalNPCDestination(pSoldier,sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH,NOWATER,0) )
				{
					// sevenfm: for player merc, find spot closest to Darren
					if (pDarren && pSoldier->bTeam == OUR_TEAM)
						iDistance = PythSpacesAway(pDarren->sGridNo, sGridNo) + PythSpacesAway(pSoldier->sGridNo, sGridNo);
					else
						iDistance = abs(sXOffset) + abs(sYOffset);
					
					if ( iDistance < iClosestDistance && WhoIsThere2( sGridNo, 0 ) == NOBODY )
					{
						sClosestSpot = sGridNo;
						iClosestDistance = iDistance;
					}
				}
			}

		}
	}

	return( sClosestSpot );
}

INT32 FindNearestOpenableNonDoor( INT32 sStartGridNo )
{
	INT32		iSearchRange;
	INT16		sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;

	INT32 sGridNo, sClosestSpot = NOWHERE;
	INT32		iDistance, iClosestDistance = 9999;
	STRUCTURE * pStructure;

	// set the distance limit of the square region
	iSearchRange = 7;

	// determine maximum horizontal limits
	sMaxLeft  = min( iSearchRange, (sStartGridNo % MAXCOL));
	//NumMessage("sMaxLeft = ",sMaxLeft);
	sMaxRight = min( iSearchRange, MAXCOL - ((sStartGridNo % MAXCOL) + 1));
	//NumMessage("sMaxRight = ",sMaxRight);

	// determine maximum vertical limits
	sMaxUp   = min( iSearchRange, (sStartGridNo / MAXROW));
	//NumMessage("sMaxUp = ",sMaxUp);
	sMaxDown = min( iSearchRange, MAXROW - ((sStartGridNo / MAXROW) + 1));

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = sStartGridNo + sXOffset + (MAXCOL * sYOffset);
			pStructure = FindStructure( sGridNo, STRUCTURE_OPENABLE );
			if (pStructure)
			{
				// skip any doors
				while ( pStructure && ( pStructure->fFlags & STRUCTURE_ANYDOOR ) )
				{
					pStructure = FindNextStructure( pStructure, STRUCTURE_OPENABLE );
				}
				// if we still have a pointer, then we have found a valid non-door openable structure
				if ( pStructure )
				{
					iDistance = CardinalSpacesAway( sGridNo, sStartGridNo );
					if ( iDistance < iClosestDistance )
					{
						sClosestSpot = sGridNo;
						iClosestDistance = iDistance;
					}
				}
			}
		}
	}

	return( sClosestSpot );

}

INT32 FindFlankingSpot(SOLDIERTYPE *pSoldier, INT32 sPos, INT8 bAction )
{
	INT32 sGridNo;
	INT32 sBestSpot = NOWHERE;
	INT32 iSearchRange = TACTICAL_RANGE / 4;
	INT16 sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT16 usMovementMode;

	// INT16 sDistanceVisible = DistanceVisible( pSoldier, DIRECTION_IRRELEVANT, DIRECTION_IRRELEVANT, pSoldier->sGridNo, pSoldier->pathing.bLevel );
	INT16 sDistanceVisible = VISION_RANGE;

	DebugMsg ( TOPIC_JA2AI , DBG_LEVEL_3 , String("FindFlankingSpot: orig loc = %d, loc to flank = %d", pSoldier->sGridNo , sPos));

	// hit the edge of the map
	/*if ( FindNearestEdgePoint ( pSoldier->sGridNo ) == pSoldier->sGridNo	)
		return NOWHERE;*/

	// sevenfm_AI: reuse CalcGridSearchBounds + BuildPathReachableGrid (fixes MAXROW vertical bounds) and hoist loop invariants
	usMovementMode = DetermineMovementMode( pSoldier, bAction );
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
	BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, min(pSoldier->bInitialActionPoints, APBPConstants[AP_MAXIMUM]));

	// get direction of position to flank from soldier's position
	INT16 sDir = GetDirectionToSpot ( sPos, pSoldier) ;
	INT16 sDesiredDir;
	INT16 sTempDir;
	INT16 sTempDist, sBestDist=0;

	// determine desired direction
	switch ( bAction )
	{
	case AI_ACTION_FLANK_LEFT:
		sDesiredDir = gTwoCCDirection[ sDir ];
		break;
	case AI_ACTION_FLANK_RIGHT:
		sDesiredDir = gTwoCDirection[ sDir ];
		break;
	case AI_ACTION_WITHDRAW:
		sDesiredDir = gOppositeDirection[ sDir ];
		break;
	default:
		sDesiredDir = sDir;
	}

	DebugMsg ( TOPIC_JA2AI , DBG_LEVEL_3 , String("FindFlankingSpot: direction to loc = %d, dir to flank = %d", sDir , sDesiredDir ));

	BOOLEAN fOrigDeepWater = DeepWater(pSoldier->sGridNo, pSoldier->pathing.bLevel);
	BOOLEAN fOrigInRoom = InARoom(pSoldier->sGridNo, NULL);
	BOOLEAN fAllowDeepWaterFlank = AllowDeepWaterFlanking(pSoldier);
	UINT8 ubCurrentDanger = SpotDangerLevel(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);

			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			if ( sGridNo == pSoldier->pathing.sBlackList )
			{
				continue;
			}

			// sevenfm_AI: reject wrong-direction tiles before expensive terrain/danger/LOS checks
			sTempDir = GetDirectionToSpot ( sGridNo, pSoldier );
			if ( bAction == AI_ACTION_FLANK_LEFT || bAction == AI_ACTION_FLANK_RIGHT )
			{
				if ( sTempDir != sDesiredDir && sTempDir != gOneCDirection[sDesiredDir] && sTempDir != gOneCCDirection[sDesiredDir] )
				{
					continue;
				}
			}
			else if ( sTempDir != sDesiredDir )
			{
				continue;
			}

			INT16 sPosDist = PythSpacesAway(sGridNo, sPos);
			if (sPosDist > MAX_FLANK_DIST && pSoldier->aiData.bAttitude != CUNNINGSOLO)
			{
				continue;
			}

			sTempDist = GetRangeInCellCoordsFromGridNoDiff( pSoldier->sGridNo , sGridNo );

			// sevenfm: skip tiles too close to north edge
			if (NorthSpot(sGridNo, pSoldier->pathing.bLevel))
			{
				continue;
			}

			// sevenfm: don't go into deep water for flanking
			if (!fAllowDeepWaterFlank &&
				DeepWater(sGridNo, pSoldier->pathing.bLevel) &&
				!fOrigDeepWater)
			{
				continue;
			}

			// sevenfm: penalize locations near fresh corpses
			if( CorpseWarning(pSoldier, sGridNo, pSoldier->pathing.bLevel) )
			{
				continue;
			}			

			if (!LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, WATEROK, 0))
			{
				continue;		// skip on to the next potential grid
			}			

			// sevenfm: skip buildings if not in building already, because soldiers often run into buildings and stop flanking
			if( InARoom( sGridNo, NULL ) && !fOrigInRoom )
			{
				continue;
			}

			if (SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel) > ubCurrentDanger)
			{
				continue;
			}

			if (sPosDist > sDistanceVisible + MAX_TILES_MOVE_TURN / 2)
			{
				sTempDist = sTempDist / 2;
			}

			// avoid moving too close to enemy vision range
			if (sPosDist < sDistanceVisible + MAX_TILES_MOVE_TURN / 4)
			{
				sTempDist = sTempDist / 2;
			}

			// sevenfm_AI: check candidate tile lighting (sGridNo) instead of target/noise spot (sPos)
			if (InLightAtNight(sGridNo, pSoldier->pathing.bLevel) ||
				sPosDist <= (INT16)(MAX_VISION_RANGE) &&
				LOS_Location( sGridNo, pSoldier->pathing.bLevel, sPos, pSoldier->pathing.bLevel, CALC_FROM_ALL_DIRS) )
			{
				sTempDist = sTempDist / 2;
			}

			// prefer desired dir x1.5 when flanking left/right
			if ( (bAction == AI_ACTION_FLANK_LEFT || bAction == AI_ACTION_FLANK_RIGHT) && sTempDir == sDesiredDir )
			{
				sTempDist = 3*sTempDist/2;
			}

			// if this is better than the best place found so far
			if ( sTempDist > sBestDist )
			{
				// remember it instead
				sBestDist = sTempDist;
				sBestSpot = sGridNo;
			}
		}
	}

	DebugMsg ( TOPIC_JA2AI , DBG_LEVEL_3 , String("FindFlankingSpot: return grid no %d", sBestSpot ));

	return( sBestSpot );
}

INT32 FindClosestClimbPoint (SOLDIERTYPE *pSoldier, BOOLEAN fClimbUp )
{
	// sevenfm: safety check
	if(!pSoldier)
	{
		return NOWHERE;
	}

	// sevenfm_AI: dynamic roof climb lookup (sorts cheap local climb-up candidates before pathing, and supports room-less/damaged roofs on climb-down)
	if (fClimbUp)
	{
		return RoofClimbPoints::FindClosestNearbyClimbUpSpot( pSoldier );
	}
	else
	{
		return RoofClimbPoints::FindReachableClimbSpot( pSoldier, pSoldier->sGridNo, pSoldier->sGridNo, FALSE, NULL );
	}
}


BOOLEAN CanClimbFromHere (SOLDIERTYPE * pSoldier)
{
	// sevenfm: new calculation using FindHeigherLevel/FindLowerLevel
	return FindDirectionForClimbing( pSoldier, pSoldier->sGridNo ) != DIRECTION_IRRELEVANT;
}

// sevenfm: new calculation using FindHeigherLevel/FindLowerLevel
INT8 FindDirectionForClimbing( SOLDIERTYPE *pSoldier, INT32 sGridNo )
{
	INT8 ubClimbDir;
	INT32 sClimbSpot;

	if(!pSoldier)
	{
		return DIRECTION_IRRELEVANT;
	}

	if (pSoldier->pathing.bLevel == 0)
	{
		// check climb up
		if( FindHeigherLevel( pSoldier, sGridNo, pSoldier->ubDirection, &ubClimbDir ) )
		{
			// ubClimbDir is new direction
			// check that there's noone there
			sClimbSpot = NewGridNo( sGridNo, DirectionInc( ubClimbDir));
			if (sClimbSpot != sGridNo &&
				WhoIsThere2( sClimbSpot, 1 ) == NOBODY &&
				!Water(sClimbSpot, 1) &&
				!InGasSpot(pSoldier, sClimbSpot, 1))
			{
				return ubClimbDir;
			}
		}
	}
	else
	{
		// check climb down
		if (FindLowerLevel(pSoldier, pSoldier->sGridNo, pSoldier->ubDirection, &ubClimbDir))
		{
			// ubClimbDir is new direction
			sClimbSpot = NewGridNo(sGridNo, DirectionInc(ubClimbDir));
			if (sClimbSpot != sGridNo &&
				WhoIsThere2(sClimbSpot, 0) == NOBODY &&
				!Water(sClimbSpot, 0) &&
				!InGasSpot(pSoldier, sClimbSpot, 0))
			{
				return ubClimbDir;
			}
		}
	}

	return DIRECTION_IRRELEVANT;
}

INT32 FindNearestPassableSpot( INT32 sGridNo, UINT8 usSearchRadius )
{
	INT32	sNearestSpot = NOWHERE;
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sTestGridNo;
	INT32	iDist, iClosestDist = 10;

	// determine maximum horizontal limits
	sMaxLeft  = min( usSearchRadius, (sGridNo % MAXCOL));
	sMaxRight = min( usSearchRadius, MAXCOL - ((sGridNo % MAXCOL) + 1));

	// determine maximum vertical limits
	sMaxUp   = min( usSearchRadius, (sGridNo / MAXROW));
	sMaxDown = min( usSearchRadius, MAXROW - ((sGridNo / MAXROW) + 1));

	// SET UP DOUBLE-LOOP TO STEP THROUGH POTENTIAL GRID #s
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sTestGridNo = sGridNo + sXOffset + (MAXCOL * sYOffset);
			// is this an empty tile (no structure on it) or is the structure passable?
			if (gpWorldLevelData[sTestGridNo].pStructureHead == NULL || FindStructure( sTestGridNo, STRUCTURE_PASSABLE ) != NULL)
			{
				iDist = PythSpacesAway( sGridNo, sTestGridNo );
				if (iDist < iClosestDist)
				{
					iClosestDist = iDist;
					sNearestSpot = sTestGridNo;
				}
			}
		}
	}

	return( sNearestSpot );
}

// sevenfm_AI: shared clamped search box helper so BuildPathReachableGrid and callers iterate identical bounds
static void CalcGridSearchBounds(INT32 sCenterGridNo, INT32 iSearchRange, INT16 *psMaxLeft, INT16 *psMaxRight, INT16 *psMaxUp, INT16 *psMaxDown)
{
	INT32 iCol = sCenterGridNo % MAXCOL;
	INT32 iRow = sCenterGridNo / MAXCOL;
	INT32 iClampedRange = max(0, iSearchRange);

	*psMaxLeft = (INT16)min(iClampedRange, iCol);
	*psMaxRight = (INT16)min(iClampedRange, MAXCOL - (iCol + 1));
	*psMaxUp = (INT16)min(iClampedRange, iRow);
	*psMaxDown = (INT16)min(iClampedRange, MAXROW - (iRow + 1));
}

// sevenfm_AI: use INT16 sActionPoints clamped to UINT8 range to prevent negative/overflow wrap into gubNPCAPBudget
void BuildPathReachableGrid(SOLDIERTYPE *pSoldier, INT32 iSearchRange, UINT16 usMovementMode, INT16 sActionPoints)
{
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	sGridNo;
	INT32	iClampedRange = max(0, min(255, iSearchRange));
	UINT8	ubAPBudget = (UINT8)max(0, min(255, (INT32)sActionPoints));

	CHECKV(pSoldier);
	CHECKV(!TileIsOutOfBounds(pSoldier->sGridNo));
	
	DebugAI(AI_MSG_INFO, pSoldier, String("BuildPathReachableGrid, spot %d, search range %d, movement mode %d, AP %d", pSoldier->sGridNo, iClampedRange, usMovementMode, ubAPBudget));

	// set AP limit
	gubNPCAPBudget = ubAPBudget;
	// set the distance limit of the square region
	gubNPCDistLimit = (UINT8)iClampedRange;

	CalcGridSearchBounds(pSoldier->sGridNo, iClampedRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);

	// Call FindBestPath to set flags in all locations that we can
	// walk into within range.	We have to set some things up first...

	// reset the "reachable" flags in the region we're looking at
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if (!(sGridNo >= 0 && sGridNo < WORLD_MAX))
			{
				continue;
			}

			gpWorldLevelData[sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);
		}
	}

	FindBestPath(pSoldier, GRIDSIZE, pSoldier->pathing.bLevel, usMovementMode, COPYREACHABLE, 0);

	DebugAI(AI_MSG_INFO, pSoldier, String("Finished BuildPathReachableGrid"));

	// Turn off the "reachable" flag for his current location
	// so we don't consider it
	gpWorldLevelData[pSoldier->sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);

	gubNPCAPBudget = 0;
	gubNPCDistLimit = 0;
}

void BuildPathReachableGridAtSpot(SOLDIERTYPE* pSoldier, INT32 sGridNo, INT32 iSearchRange, UINT16 usMovementMode, INT16 sActionPoints)
{
	CHECKV(pSoldier);
	CHECKV(!TileIsOutOfBounds(sGridNo));

	// temporarily put soldier in wanted location
	INT32 sRealGridNo = pSoldier->sGridNo;
	pSoldier->sGridNo = sGridNo;
	BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, sActionPoints);
	pSoldier->sGridNo = sRealGridNo;
}

INT32 EstimatePathCost(SOLDIERTYPE* pSoldier, INT32 sDestGridNo, UINT16 usMovementMode)
{
	return EstimatePlotPath(pSoldier, sDestGridNo, FALSE, FALSE, FALSE, usMovementMode, pSoldier->bStealthMode, FALSE, 0);
}

INT32 EstimatePathCostFromSpot(SOLDIERTYPE* pSoldier, INT32 sDestGridNo, INT32 sSourceGridNo, UINT16 usMovementMode)
{
	// temporarily put soldier in wanted location
	INT32 sRealGridNo = pSoldier->sGridNo;
	pSoldier->sGridNo = sSourceGridNo;
	INT32 sPathCost = EstimatePlotPath(pSoldier, sDestGridNo, FALSE, FALSE, FALSE, usMovementMode, pSoldier->bStealthMode, FALSE, 0);
	pSoldier->sGridNo = sRealGridNo;

	return sPathCost;
}

INT32 FindAdvanceSpot(SOLDIERTYPE *pSoldier, INT32 sTargetSpot, INT8 bAction, UINT8 ubType, BOOLEAN fUnlimited, UINT8 ubSpotFlag)
{
	INT32	sGridNo;
	INT32	sBestSpot = NOWHERE;
	INT32	iSearchRange = min(AI_PATHCOST_RADIUS, MAX_TILES_MOVE_TURN);
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	iPathCost, iBestPathCost = 0;
	UINT16	usMovementMode;
	INT32	iRoamRange, iDistFromOrigin, sOrigin;
	BOOLEAN fHasMortar;

	if( !pSoldier )
	{
		return NOWHERE;
	}

	if (!AllowComplexAI(pSoldier))
	{
		iSearchRange /= 2;
	}

	// check target location
	if( !NewOKDestination(pSoldier, sTargetSpot, FALSE, pSoldier->pathing.bLevel) )
	{
		//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"bad destination %d", sTargetSpot);
		return NOWHERE;
	}

	fHasMortar = AIRoleMortarOperator(pSoldier);

	usMovementMode = DetermineMovementMode(pSoldier, bAction);

	UINT8 ubReserveAP = 0;
	
	if( ubType != ADVANCE_SPOT_SIGHT_COVER ) 
	{
		if (usMovementMode == RUNNING || usMovementMode == WALKING)
		{
			ubReserveAP = APBPConstants[AP_CHANGE_FACING] + GetAPsCrouch(pSoldier, TRUE) + GetAPsProne(pSoldier, TRUE);
		}
		else
		{
			ubReserveAP = APBPConstants[AP_LOOK_CROUCHED] + GetAPsProne(pSoldier, TRUE);
		}
	}
	
	if( pSoldier->bActionPoints <= ubReserveAP )
	{
		return NOWHERE;
	}	

	// check that location is reachable
	iBestPathCost = EstimatePathCost(pSoldier, sTargetSpot, usMovementMode);
	if (iBestPathCost == 0)
	{
		return NOWHERE;
	}

	iRoamRange = RoamingRange(pSoldier,&sOrigin);

	// sevenfm_AI: initialize search box bounds matching BuildPathReachableGrid and hoist loop invariants
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
	BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, pSoldier->bActionPoints - ubReserveAP);

	INT16 sOrigTargetDist = PythSpacesAway(pSoldier->sGridNo, sTargetSpot);
	UINT8 ubCurrentDanger = SpotDangerLevel(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);

			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			if ( sGridNo == pSoldier->pathing.sBlackList )
			{
				continue;
			}

			// check roaming range
			if( iRoamRange < MAX_ROAMING_RANGE && !TileIsOutOfBounds(sOrigin) )
			{
				iDistFromOrigin = SpacesAway(sOrigin, sGridNo);
				if( iDistFromOrigin > iRoamRange )
				{
					continue;
				}
			}			

			// check if we will be closer to target spot and not too close
			// sevenfm_AI: allow tiles within TACTICAL_RANGE / 4 when advancing toward a friendly seek position
			INT16 sTargetDist = PythSpacesAway(sGridNo, sTargetSpot);
			if (sTargetDist > sOrigTargetDist || (!(ubSpotFlag & SPOT_FLAG_ALLOW_CLOSE) && sTargetDist < (INT16)(TACTICAL_RANGE / 4)))
			{
				continue;
			}

			// exclude locations with tear/mustard gas (at this point, smoke is cool!)
			if (InGas(pSoldier, sGridNo))
			{
				continue;
			}

			// skip lighted spots
			if (InLightAtNight(sGridNo, pSoldier->pathing.bLevel) && !SightCoverAtSpot(pSoldier, sGridNo, ANIM_STAND, FALSE))
				//!InLightAtNight( pSoldier->sGridNo, pSoldier->pathing.bLevel) )
				continue;

			// skip deep water
			if (DeepWater(sGridNo, pSoldier->pathing.bLevel))
			{
				continue;
			}

			// skip water
			if (Water(sGridNo, pSoldier->pathing.bLevel))
			{
				continue;
			}

			// avoid smoke
			/*if (!(ubSpotFlag & SPOT_FLAG_SMOKE) && 
				InSmoke(sGridNo, pSoldier->pathing.bLevel, FALSE))
			{
				continue;
			}*/

			// check spot flags
			if ((ubSpotFlag & SPOT_FLAG_OBSTACLE) &&
				!FindObstacleNearSpot(sGridNo, pSoldier->pathing.bLevel))
			{
				continue;
			}

			if ((ubSpotFlag & SPOT_FLAG_SMOKE) &&
				!InSmoke(sGridNo, pSoldier->pathing.bLevel, FALSE))
			{
				continue;
			}

			// skip if this spot has no cover nearby
			if ((ubType == ADVANCE_SPOT_ANY_COVER || fUnlimited) &&
				!FindObstacleNearSpot(sGridNo, pSoldier->pathing.bLevel))
			{
				continue;
			}

			// avoid locations near fresh corpses
			//if( GetNearestRottingCorpseAIWarning( sGridNo ) > 0 )
			if (CorpseWarning(pSoldier, sGridNo, pSoldier->pathing.bLevel))
			{
				continue;
			}

			// avoid overcrowding
			if (NumberOfTeamMatesAdjacent(pSoldier, sGridNo) > 1)
			{
				continue;
			}

			if (!LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, NOWATER, 0))
			{
				continue;		// skip on to the next potential grid
			}

			// sevenfm: avoid rooms for mortar operators
			if (!AICheckUnderground() &&
				pSoldier->pathing.bLevel == 0 &&
				fHasMortar &&
				InARoom(sGridNo, NULL))
			{
				continue;
			}

			if (SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel) > ubCurrentDanger)
			{
				continue;
			}

			if (ubType == ADVANCE_SPOT_SIGHT_COVER)
			{
				// skip locations with no sight cover
				if (!SightCoverAtSpot(pSoldier, sGridNo, ANIM_STAND, fUnlimited))
				{
					continue;
				}
			}
			else if (ubType == ADVANCE_SPOT_PRONE_COVER)
			{
				// check prone sight cover at spot
				if (!SightCoverAtSpot(pSoldier, sGridNo, ANIM_PRONE, fUnlimited))
				{
					continue;
				}
			}
			else if( ubType == ADVANCE_SPOT_ANY_COVER )
			{
				// check any cover at spot
				if( !AnyCoverAtSpot(pSoldier, sGridNo) )
				{
					continue;
				}
			}			

			iPathCost = EstimatePathCostFromSpot(pSoldier, sTargetSpot, sGridNo, usMovementMode);
			
			// skip location if no path to target spot
			if( iPathCost == 0 )
			{
				//ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"cannot find path to destination %d at %d", sTargetSpot, sGridNo);
				continue;
			}

			//if( sBestSpot == NOWHERE || iPathCost < iBestPathCost )
			if( iPathCost < iBestPathCost )
			{
				sBestSpot = sGridNo;
				iBestPathCost = iPathCost;
			}
		}
	}

	return sBestSpot;
}

// sevenfm_AI: require at least MIN_PERCENT_BETTER (10%) improvement over a valid current seek spot
static INT32 CalcSeekRequiredValue(INT32 iCurrentValue)
{
	if (iCurrentValue <= 0)
	{
		return 0;
	}

	return iCurrentValue + max(1, iCurrentValue * MIN_PERCENT_BETTER / 100);
}

// sevenfm_AI: compute 0..100 position improvement over current tile (same scale as CalcPercentBetter / CTH)
static INT32 CalcSeekPercentBetter(INT32 iCurrentValue, INT32 iBestValue, INT32 sCurrentGridNo, INT8 bCurrentLevel, INT32 sBestSpot, INT8 bBestLevel)
{
	if (TileIsOutOfBounds(sBestSpot) || iBestValue <= 0 || (sBestSpot == sCurrentGridNo && bBestLevel == bCurrentLevel))
	{
		return 0;
	}

	if (iCurrentValue <= 0)
	{
		return min(100, 50 + iBestValue / 10);
	}

	if (iBestValue <= iCurrentValue)
	{
		return 0;
	}

	return max(1, min(100, (iBestValue - iCurrentValue) * 100 / (iCurrentValue + iBestValue)));
}

enum
{
	SEEK_RELAXED_COVER_MAX_DANGER = 15,
	SEEK_OPEN_GROUND_MAX_DANGER = 5,
};

// sevenfm_AI: shared role modifiers used identically by both Pass 1 (2.5D) and Pass 2 (exact 3D) seek scoring
static UINT16 ApplySeekRoleValueModifiers(SOLDIERTYPE* pSoldier, INT32 sSpot, INT8 bLevel, UINT16 usSpotValue)
{
	if (usSpotValue == 0)
	{
		return 0;
	}

	if ((AIRoleSniper(pSoldier) || AIRoleMarksman(pSoldier) || AIRoleCommander(pSoldier) || AIRoleMachinegunner(pSoldier)) && !InARoom(sSpot))
		usSpotValue = usSpotValue / 2;

	if (AIRoleMortarOperator(pSoldier) && FindObstacleNearSpot(sSpot, bLevel))
		usSpotValue = usSpotValue / 2;

	if (AIRoleMortarOperator(pSoldier) && bLevel == 0 && InARoom(sSpot))
		usSpotValue = usSpotValue / 4;

	if (AIRoleOfficer(pSoldier) && !AIRoleCommander(pSoldier))
		usSpotValue = (UINT16)(usSpotValue * (5 + min(5, CountNearbyFriends(pSoldier, sSpot, TACTICAL_RANGE))) / 10);

	if (AIRoleMedic(pSoldier))
		usSpotValue = (UINT16)(usSpotValue * (5 + min(5, CountNearbyFriends(pSoldier, sSpot, TACTICAL_RANGE))) / 10);

	return usSpotValue;
}

// sevenfm_AI: exact C2 danger/value upper-bound pruning - checks CalcSpotDanger first and skips SightCoverAtSpot/CalcSpotValue when mathematically unable to beat sMinRequiredFinal
static INT32 EvaluateSeekPositionBounded(SOLDIERTYPE* pSoldier, INT32 sSpot, INT8 bLevel, INT32 sMinRequiredFinal, INT32 iMinPathCost, BOOLEAN *pfPrunedByBound)
{
	INT32 iValue = 0;
	UINT8 ubSpotDanger;
	UINT16 usSpotValue;
	INT32 iCoverPct = 100;

	if (pfPrunedByBound)
	{
		*pfPrunedByBound = FALSE;
	}

	ubSpotDanger = CalcSpotDanger(pSoldier, sSpot, bLevel);

	// Exact mathematical upper bound: max CalcSpotValue() is 175 (100 base * 175% flanking), role modifiers <= 1.0
	if (sMinRequiredFinal > 0)
	{
		INT32 iMaxRaw = (175 * 100) / (10 + (INT32)ubSpotDanger);
		if (iMaxRaw * TACTICAL_RANGE / (TACTICAL_RANGE + iMinPathCost / 8) <= sMinRequiredFinal)
		{
			if (pfPrunedByBound)
			{
				*pfPrunedByBound = TRUE;
			}
			return 0;
		}
	}

	// sevenfm_AI: defer SightCoverAtSpot(fAdjacent=TRUE) until after danger upper-bound check; allow relaxed cover or open advance when spot danger is very low
	BOOLEAN fStrictCover = (bLevel > 0 ||
		InARoom(sSpot) ||
		AnyCoverAtSpot(pSoldier, sSpot, FALSE, bLevel) ||
		SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, TRUE, TRUE, bLevel)) ? TRUE : FALSE;

	if (!fStrictCover)
	{
		if (ubSpotDanger > SEEK_RELAXED_COVER_MAX_DANGER)
		{
			return 0;
		}

		if (HasRelaxedSeekCover(pSoldier, sSpot, bLevel))
		{
			iCoverPct = 75;
		}
		else if (ubSpotDanger <= SEEK_OPEN_GROUND_MAX_DANGER)
		{
			iCoverPct = 60;
		}
		else
		{
			return 0;
		}

		if (sMinRequiredFinal > 0)
		{
			INT32 iMaxRaw = ((175 * 100) / (10 + (INT32)ubSpotDanger)) * iCoverPct / 100;
			if (iMaxRaw * TACTICAL_RANGE / (TACTICAL_RANGE + iMinPathCost / 8) <= sMinRequiredFinal)
			{
				if (pfPrunedByBound)
				{
					*pfPrunedByBound = TRUE;
				}
				return 0;
			}
		}
	}

	usSpotValue = ApplySeekRoleValueModifiers(pSoldier, sSpot, bLevel, CalcSpotValue(pSoldier, sSpot, bLevel));

	// 100% danger reduces position value ~10 times
	// sevenfm_AI: scale by 100 (0..1750 with flanking) to preserve precision before path-cost scaling
	iValue = (INT32)usSpotValue * 100 / (10 + (INT32)ubSpotDanger);

	if (iCoverPct < 100)
	{
		iValue = iValue * iCoverPct / 100;
	}

	return iValue;
}

INT32 EvaluateSeekPosition(SOLDIERTYPE* pSoldier, INT32 sSpot, INT8 bLevel)
{
	return EvaluateSeekPositionBounded(pSoldier, sSpot, bLevel, 0, 0, NULL);
}

// sevenfm_AI: begin - GARRISON_AI_DEFEND_BUILDINGS role floor preference and building seek helpers
enum
{
	BUILDING_FLOOR_GROUND = 0,
	BUILDING_FLOOR_ROOF_ONLY = 1,
	BUILDING_FLOOR_ROOF_OR_GROUND = 2,
};

static UINT8 GetBuildingDefenseFloorPref(SOLDIERTYPE *pSoldier)
{
	// 2x Squadleader always defends on ground floor inside building
	if (AIRoleCommander(pSoldier))
	{
		return BUILDING_FLOOR_GROUND;
	}

	// Mortar operator always prefers roof (outside enemy LOS) and never ground room
	if (AIRoleMortarOperator(pSoldier))
	{
		return BUILDING_FLOOR_ROOF_ONLY;
	}

	// Snipers, marksmen, machinegunners, GL and RPG operators split 50/50 roof vs ground floor via ubID % 2
	if ((AIRoleSniper(pSoldier) ||
		AIRoleMarksman(pSoldier) ||
		AIRoleMachinegunner(pSoldier) ||
		AIRoleGLOperator(pSoldier) ||
		AIRoleRPGOperator(pSoldier)) &&
		((pSoldier->ubID % 2) == 1))
	{
		return BUILDING_FLOOR_ROOF_OR_GROUND;
	}

	return BUILDING_FLOOR_GROUND;
}

static BOOLEAN IsBuildingDefenseTile(INT32 sGridNo, INT8 bLevel)
{
	if (TileIsOutOfBounds(sGridNo))
	{
		return FALSE;
	}

	if (bLevel == 0)
	{
		return InARoom(sGridNo, NULL);
	}

	return (FlatRoofAboveGridNo(sGridNo) && gubBuildingInfo[sGridNo] != NO_BUILDING) ? TRUE : FALSE;
}

static BOOLEAN IsSameBuildingOrRoom(INT32 sSpot1, INT32 sSpot2)
{
	if (TileIsOutOfBounds(sSpot1) || TileIsOutOfBounds(sSpot2))
	{
		return FALSE;
	}

	if (gubBuildingInfo[sSpot1] != NO_BUILDING && gubBuildingInfo[sSpot2] != NO_BUILDING)
	{
		return (gubBuildingInfo[sSpot1] == gubBuildingInfo[sSpot2]) ? TRUE : FALSE;
	}

	if (InARoom(sSpot1, NULL) && InARoom(sSpot2, NULL))
	{
		return SameRoom(sSpot1, sSpot2);
	}

	return FALSE;
}

static BOOLEAN IsValidRoofDefenseTile(SOLDIERTYPE *pSoldier, INT32 sSpot, BOOLEAN fMortar)
{
	if (RoofEdge(sSpot))
	{
		return FALSE;
	}

	if (fMortar)
	{
		if (EnemyCanAttackSpot(pSoldier, sSpot, 1) ||
			!SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, TRUE, TRUE, 1))
		{
			return FALSE;
		}
	}
	else
	{
		if (!SightCoverAtSpot(pSoldier, sSpot, ANIM_PRONE, FALSE, TRUE, 1))
		{
			return FALSE;
		}
	}

	return TRUE;
}

static INT32 EvaluateBuildingDefenseSeekSpot(SOLDIERTYPE *pSoldier, INT32 sSpot, INT8 bLevel)
{
	UINT8 ubSpotDanger = CalcSpotDanger(pSoldier, sSpot, bLevel);
	UINT16 usSpotValue = CalcSpotValue(pSoldier, sSpot, bLevel);

	// Ensure valid building/cover spots still score positively when alert is just raised with no direct fire solution yet
	if (usSpotValue < 20)
	{
		usSpotValue = 20;
	}

	if (AIRoleMortarOperator(pSoldier) && FindObstacleNearSpot(sSpot, bLevel))
	{
		usSpotValue = usSpotValue / 2;
	}

	if (AIRoleOfficer(pSoldier) && !AIRoleCommander(pSoldier))
	{
		usSpotValue = (UINT16)(usSpotValue * (5 + min(5, CountNearbyFriends(pSoldier, sSpot, TACTICAL_RANGE))) / 10);
	}

	if (AIRoleMedic(pSoldier))
	{
		usSpotValue = (UINT16)(usSpotValue * (5 + min(5, CountNearbyFriends(pSoldier, sSpot, TACTICAL_RANGE))) / 10);
	}

	INT32 iValue = (INT32)usSpotValue * 100 / (10 + (INT32)ubSpotDanger);

	if (bLevel == 0 && InARoom(sSpot, NULL))
	{
		if (IsSpotNearWindow(sSpot))
		{
			iValue += iValue * 30 / 100;
		}
		else if (IsSpotNearCorner(sSpot, bLevel))
		{
			iValue += iValue * 20 / 100;
		}
	}
	else if (bLevel > 0)
	{
		if (SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, FALSE, TRUE, bLevel))
		{
			iValue += iValue * 25 / 100;
		}
	}
	else
	{
		if (HasHardCoverNearSpot(sSpot, bLevel))
		{
			iValue += iValue * 30 / 100;
		}
		if (IsSpotNearCorner(sSpot, bLevel))
		{
			iValue += iValue * 25 / 100;
		}
		if (SightCoverAtSpot(pSoldier, sSpot, ANIM_STAND, FALSE, TRUE, bLevel))
		{
			iValue += iValue * 15 / 100;
		}
	}

	return iValue;
}

// sevenfm_AI: evaluate all valid defense tiles of a specific target building/room within iSearchRange
static INT32 FindBestSpotInTargetBuilding(
	SOLDIERTYPE *pSoldier,
	UINT8 ubTargetBuildingID,
	UINT16 usTargetRoomNo,
	INT8 bTargetLevel,
	INT32 iSearchRange,
	BOOLEAN fMortar,
	INT8 &bOutLevel,
	INT32 &sOutClimbGridNo,
	INT32 *psOutBestValue)
{
	INT32 sCurrentGridNo = pSoldier->sGridNo;
	INT8 bCurrentLevel = pSoldier->pathing.bLevel;
	INT16 sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	CalcGridSearchBounds(sCurrentGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);

	INT32 sBestSpot = NOWHERE;
	INT32 sBestValue = 0;
	INT8 bBestLevel = bTargetLevel;
	INT32 sBestClimbGridno = NOWHERE;
	BOOLEAN fCheckedRoofClimb = (bTargetLevel == 0 || bCurrentLevel > 0) ? TRUE : FALSE;

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			INT32 cnt = sCurrentGridNo + sXOffset + (MAXCOL * sYOffset);
			if (TileIsOutOfBounds(cnt) || !GridNoOnVisibleWorldTile(cnt))
				continue;
			if (PythSpacesAway(sCurrentGridNo, cnt) > iSearchRange)
				continue;

			if (ubTargetBuildingID != NO_BUILDING)
			{
				if (gubBuildingInfo[cnt] != ubTargetBuildingID)
					continue;
			}
			else if (RoomNo(cnt) != usTargetRoomNo)
			{
				continue;
			}

			if (!IsBuildingDefenseTile(cnt, bTargetLevel))
				continue;
			if (!fCheckedRoofClimb)
			{
				fCheckedRoofClimb = TRUE;
				if (TileIsOutOfBounds(FindClosestClimbPointAvailableToAI(pSoldier, sCurrentGridNo, cnt, TRUE)))
				{
					bOutLevel = bBestLevel;
					sOutClimbGridNo = NOWHERE;
					if (psOutBestValue)
					{
						*psOutBestValue = 0;
					}
					return NOWHERE;
				}
			}
			if (bTargetLevel == bCurrentLevel && !(gpWorldLevelData[cnt].usFlags & MAPELEMENT_REACHABLE))
				continue;
			if (!LegalNPCDestination(pSoldier, cnt, bTargetLevel, IGNORE_PATH, NOWATER, 0))
				continue;
			if (SpotDangerLevel(pSoldier, cnt, bTargetLevel) > 0)
				continue;
			if (bTargetLevel > 0 && !IsValidRoofDefenseTile(pSoldier, cnt, fMortar))
				continue;

			INT32 sValue = EvaluateBuildingDefenseSeekSpot(pSoldier, cnt, bTargetLevel);
			if (sValue > 0 && sValue > sBestValue)
			{
				BOOLEAN fClimbingNecessary = FALSE;
				INT32 sClimbGridNo = NOWHERE;
				INT32 iPathCost = EstimatePathCostToLocation(pSoldier, cnt, bTargetLevel, TRUE, &fClimbingNecessary, &sClimbGridNo);
				if (iPathCost > 0)
				{
					sValue = sValue * TACTICAL_RANGE / (TACTICAL_RANGE + iPathCost / 8);
				}
				else
				{
					sValue = 0;
				}

				if (sValue > sBestValue)
				{
					sBestValue = sValue;
					sBestSpot = cnt;
					bBestLevel = bTargetLevel;
					sBestClimbGridno = fClimbingNecessary ? sClimbGridNo : NOWHERE;
				}
			}
		}
	}

	bOutLevel = bBestLevel;
	sOutClimbGridNo = sBestClimbGridno;
	if (psOutBestValue)
	{
		*psOutBestValue = sBestValue;
	}
	return sBestSpot;
}

static INT32 FindBuildingDefenseSeekSpot(SOLDIERTYPE *pSoldier, INT8 &bSeekLevel, INT32 &sSeekClimbGridNo, INT32 *piPercentBetter)
{
	if (piPercentBetter)
	{
		*piPercentBetter = 0;
	}
	INT32 sCurrentGridNo = pSoldier->sGridNo;
	INT8 bCurrentLevel = pSoldier->pathing.bLevel;
	UINT8 ubFloorPref = GetBuildingDefenseFloorPref(pSoldier);
	BOOLEAN fMortar = (ubFloorPref == BUILDING_FLOOR_ROOF_ONLY);
	BOOLEAN fInBuildingNow = IsBuildingDefenseTile(sCurrentGridNo, bCurrentLevel);
	UINT16 usMovementMode = DetermineMovementMode(pSoldier, AI_ACTION_SEEK_OPPONENT);

	INT32 sBestSpot = NOWHERE;
	INT8 bBestLevel = bCurrentLevel;
	INT32 sBestClimbGridno = NOWHERE;
	INT32 sBestValue = 0;
	INT32 sCurrentValue = 0;

	INT8 bRoofClimbReachable[256];
	memset(bRoofClimbReachable, -1, sizeof(bRoofClimbReachable));

	BOOLEAN fCanClimbDown = TRUE;
	if (bCurrentLevel > 0)
	{
		fCanClimbDown = !TileIsOutOfBounds(FindClosestClimbPointAvailableToAI(pSoldier, sCurrentGridNo, sCurrentGridNo, FALSE));
	}

	INT16 sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32 cnt;

	// sevenfm_AI: Adaptive last-stand group rally & Defend Buildings mode-1 reinforcement building rally
	UINT8 ubRallyBldg = NO_BUILDING;
	INT32 sRallyAnchor = NOWHERE;
	BOOLEAN fAdaptiveRally = GetGarrisonBuildingRallyTarget(pSoldier, &ubRallyBldg, &sRallyAnchor);

	if (fAdaptiveRally && ubRallyBldg != NO_BUILDING &&
		(!fInBuildingNow || gubBuildingInfo[sCurrentGridNo] != ubRallyBldg))
	{
		INT32 iRallyRange = TACTICAL_RANGE * 2;
		BuildPathReachableGrid(pSoldier, iRallyRange, usMovementMode, 0);

		INT8 abLevels[2];
		INT8 bNumLevels = 0;
		if (ubFloorPref == BUILDING_FLOOR_ROOF_ONLY)
		{
			abLevels[bNumLevels++] = 1;
		}
		else if (ubFloorPref == BUILDING_FLOOR_ROOF_OR_GROUND)
		{
			abLevels[bNumLevels++] = 1;
			if (bCurrentLevel == 0 || fCanClimbDown)
			{
				abLevels[bNumLevels++] = 0;
			}
		}
		else if (bCurrentLevel == 0 || fCanClimbDown)
		{
			abLevels[bNumLevels++] = 0;
		}

		for (INT8 bIdx = 0; bIdx < bNumLevels; bIdx++)
		{
			INT8 bTryLevel = abLevels[bIdx];
			INT32 sRallySpot = FindBestSpotInTargetBuilding(
				pSoldier, ubRallyBldg, NO_ROOM, bTryLevel, iRallyRange, fMortar, bBestLevel, sBestClimbGridno, &sBestValue);
			if (!TileIsOutOfBounds(sRallySpot))
			{
				DebugAI(AI_MSG_INFO, pSoldier, String("FindBuildingDefenseSeekSpot (rally building %d): best %d level %d climb %d value %d",
					ubRallyBldg, sRallySpot, bBestLevel, sBestClimbGridno, sBestValue));
				bSeekLevel = bBestLevel;
				sSeekClimbGridNo = sBestClimbGridno;
				if (piPercentBetter)
				{
					*piPercentBetter = CalcSeekPercentBetter(0, sBestValue, sCurrentGridNo, bCurrentLevel, sRallySpot, bBestLevel);
				}
				return sRallySpot;
			}
		}
	}

	// sevenfm_AI: if rally building or ally anchor is beyond TACTICAL_RANGE * 2, advance through cover toward it
	if (fAdaptiveRally &&
		!TileIsOutOfBounds(sRallyAnchor) &&
		(bCurrentLevel == 0 || fCanClimbDown) &&
		(ubRallyBldg != NO_BUILDING ? (!fInBuildingNow || gubBuildingInfo[sCurrentGridNo] != ubRallyBldg) : !fInBuildingNow) &&
		PythSpacesAway(sCurrentGridNo, sRallyAnchor) > TACTICAL_RANGE * 2)
	{
		INT32 iCurDistToRally = PythSpacesAway(sCurrentGridNo, sRallyAnchor);
		INT32 iStepRange = TACTICAL_RANGE;
		BuildPathReachableGrid(pSoldier, iStepRange, usMovementMode, 0);
		CalcGridSearchBounds(sCurrentGridNo, iStepRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);

		INT32 sStepBestSpot = NOWHERE;
		INT32 sStepBestValue = 0;
		INT32 sStepBestClimb = NOWHERE;

		for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
		{
			for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
			{
				cnt = sCurrentGridNo + sXOffset + (MAXCOL * sYOffset);
				if (TileIsOutOfBounds(cnt) || !GridNoOnVisibleWorldTile(cnt))
					continue;
				if (PythSpacesAway(sCurrentGridNo, cnt) > iStepRange)
					continue;
				if (bCurrentLevel == 0 && !(gpWorldLevelData[cnt].usFlags & MAPELEMENT_REACHABLE))
					continue;
				if (!LegalNPCDestination(pSoldier, cnt, 0, IGNORE_PATH, NOWATER, 0))
					continue;
				if (SpotDangerLevel(pSoldier, cnt, 0) > 0)
					continue;

				INT32 iNewDist = PythSpacesAway(cnt, sRallyAnchor);
				if (iNewDist >= iCurDistToRally - 4)
					continue;

				if (!InARoom(cnt, NULL) &&
					!HasHardCoverNearSpot(cnt, 0) &&
					!IsSpotNearCorner(cnt, 0) &&
					!AnyCoverAtSpot(pSoldier, cnt, FALSE, 0))
					continue;

				INT32 sVal = EvaluateBuildingDefenseSeekSpot(pSoldier, cnt, 0);
				sVal += (iCurDistToRally - iNewDist) * 15;
				if (sVal > sStepBestValue)
				{
					BOOLEAN fClimbingNecessary = FALSE;
					INT32 sClimbGridNo = NOWHERE;
					INT32 iPathCost = EstimatePathCostToLocation(pSoldier, cnt, 0, TRUE, &fClimbingNecessary, &sClimbGridNo);
					if (iPathCost > 0)
					{
						sStepBestValue = sVal;
						sStepBestSpot = cnt;
						sStepBestClimb = fClimbingNecessary ? sClimbGridNo : NOWHERE;
					}
				}
			}
		}

		if (!TileIsOutOfBounds(sStepBestSpot))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("FindBuildingDefenseSeekSpot (rally advance step to bldg %d): spot %d climb %d value %d",
				ubRallyBldg, sStepBestSpot, sStepBestClimb, sStepBestValue));
			bSeekLevel = 0;
			sSeekClimbGridNo = sStepBestClimb;
			if (piPercentBetter)
			{
				*piPercentBetter = CalcSeekPercentBetter(0, sStepBestValue, sCurrentGridNo, bCurrentLevel, sStepBestSpot, 0);
			}
			return sStepBestSpot;
		}
	}

	// Case 1: Already inside/on a building -> move only within this building (including between rooms or its roof/ground)
	if (fInBuildingNow)
	{
		INT32 iSearchRange = TACTICAL_RANGE;
		CalcGridSearchBounds(sCurrentGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
		BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, 0);

		BOOLEAN fCurrentBuildingHasClimbableRoof = FALSE;
		if (bCurrentLevel > 0)
		{
			fCurrentBuildingHasClimbableRoof = TRUE;
		}
		else if (ubFloorPref != BUILDING_FLOOR_GROUND && gubBuildingInfo[sCurrentGridNo] != NO_BUILDING)
		{
			UINT8 ubCurBldg = gubBuildingInfo[sCurrentGridNo];
			for (sYOffset = -sMaxUp; sYOffset <= sMaxDown && !fCurrentBuildingHasClimbableRoof; sYOffset++)
			{
				for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
				{
					cnt = sCurrentGridNo + sXOffset + (MAXCOL * sYOffset);
					if (TileIsOutOfBounds(cnt) || !GridNoOnVisibleWorldTile(cnt))
						continue;
					if (gubBuildingInfo[cnt] == ubCurBldg && FlatRoofAboveGridNo(cnt))
					{
						if (bRoofClimbReachable[ubCurBldg] == -1)
						{
							INT32 sTestClimb = FindClosestClimbPointAvailableToAI(pSoldier, sCurrentGridNo, cnt, TRUE);
							bRoofClimbReachable[ubCurBldg] = TileIsOutOfBounds(sTestClimb) ? 0 : 1;
						}
						if (bRoofClimbReachable[ubCurBldg] == 1)
						{
							fCurrentBuildingHasClimbableRoof = TRUE;
							break;
						}
					}
				}
			}
		}

		// Mortar stuck on ground floor inside a building with no climbable roof must look elsewhere (Case 2)
		if (!(fMortar && bCurrentLevel == 0 && !fCurrentBuildingHasClimbableRoof))
		{
			INT8 bTargetLevel = 0;
			if (ubFloorPref == BUILDING_FLOOR_ROOF_ONLY)
			{
				bTargetLevel = 1;
			}
			else if (ubFloorPref == BUILDING_FLOOR_ROOF_OR_GROUND)
			{
				bTargetLevel = fCurrentBuildingHasClimbableRoof ? 1 : 0;
			}
			else
			{
				bTargetLevel = (bCurrentLevel > 0 && !fCanClimbDown) ? 1 : 0;
			}

			// If a 50/50 roof-assigned role finds no safe roof tile on this building (e.g. tiny roof or exposed to enemy), fall back to ground floor of same building
			INT8 bMaxAttempts = (ubFloorPref == BUILDING_FLOOR_ROOF_OR_GROUND && bTargetLevel == 1) ? 2 : 1;
			for (INT8 bAttempt = 0; bAttempt < bMaxAttempts; bAttempt++)
			{
				INT8 bEvalLevel = (bAttempt == 0) ? bTargetLevel : 0;
				if (bEvalLevel == 0 && bCurrentLevel > 0 && !fCanClimbDown)
				{
					break;
				}

				BOOLEAN fCurrentSpotValid = (SpotDangerLevel(pSoldier, sCurrentGridNo, bCurrentLevel) == 0 &&
					bCurrentLevel == bEvalLevel);
				if (fCurrentSpotValid && bCurrentLevel > 0 && !IsValidRoofDefenseTile(pSoldier, sCurrentGridNo, fMortar))
				{
					fCurrentSpotValid = FALSE;
				}

				if (fCurrentSpotValid)
				{
					sCurrentValue = EvaluateBuildingDefenseSeekSpot(pSoldier, sCurrentGridNo, bCurrentLevel);
					// sevenfm_AI: require >= MIN_PERCENT_BETTER (10%) improvement over current spot before relocating
					if (sCurrentValue > 0)
					{
						sBestValue = CalcSeekRequiredValue(sCurrentValue) - 1;
						sBestSpot = sCurrentGridNo;
						bBestLevel = bCurrentLevel;
					}
					else
					{
						sBestValue = 0;
					}
				}

				for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
				{
					for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
					{
						cnt = sCurrentGridNo + sXOffset + (MAXCOL * sYOffset);
						if (TileIsOutOfBounds(cnt) || !GridNoOnVisibleWorldTile(cnt))
							continue;
						if (PythSpacesAway(sCurrentGridNo, cnt) > iSearchRange)
							continue;
						if (!IsSameBuildingOrRoom(sCurrentGridNo, cnt))
							continue;
						if (!IsBuildingDefenseTile(cnt, bEvalLevel))
							continue;
						if (bEvalLevel == bCurrentLevel && !(gpWorldLevelData[cnt].usFlags & MAPELEMENT_REACHABLE))
							continue;
						if (!LegalNPCDestination(pSoldier, cnt, bEvalLevel, IGNORE_PATH, NOWATER, 0))
							continue;
						if (SpotDangerLevel(pSoldier, cnt, bEvalLevel) > 0)
							continue;
						if (bEvalLevel > 0 && !IsValidRoofDefenseTile(pSoldier, cnt, fMortar))
							continue;

						INT32 sValue = EvaluateBuildingDefenseSeekSpot(pSoldier, cnt, bEvalLevel);
						if (sValue > 0 && sValue > sBestValue)
						{
							BOOLEAN fClimbingNecessary = FALSE;
							INT32 sClimbGridNo = NOWHERE;
							INT32 iPathCost = EstimatePathCostToLocation(pSoldier, cnt, bEvalLevel, TRUE, &fClimbingNecessary, &sClimbGridNo);
							if (iPathCost > 0)
							{
								sValue = sValue * TACTICAL_RANGE / (TACTICAL_RANGE + iPathCost / 8);
							}
							else
							{
								sValue = 0;
							}

							if (sValue > sBestValue)
							{
								sBestValue = sValue;
								sBestSpot = cnt;
								bBestLevel = bEvalLevel;
								sBestClimbGridno = fClimbingNecessary ? sClimbGridNo : NOWHERE;
							}
						}
					}
				}

				if (!TileIsOutOfBounds(sBestSpot))
				{
					break;
				}
			}

			INT32 sLoggedBestValue = (sBestSpot == sCurrentGridNo && bBestLevel == bCurrentLevel) ? sCurrentValue : sBestValue;
			DebugAI(AI_MSG_INFO, pSoldier, String("FindBuildingDefenseSeekSpot (in building): best %d level %d climb %d value %d (current %d)", sBestSpot, bBestLevel, sBestClimbGridno, sLoggedBestValue, sCurrentValue));
			bSeekLevel = bBestLevel;
			sSeekClimbGridNo = sBestClimbGridno;
			if (piPercentBetter)
			{
				*piPercentBetter = CalcSeekPercentBetter(sCurrentValue, sBestValue, sCurrentGridNo, bCurrentLevel, sBestSpot, bBestLevel);
			}
			return sBestSpot;
		}
	}

	// Case 2: Outside a building (or Mortar exiting roofless ground room) -> seek closest reachable building up to TACTICAL_RANGE * 2
	INT32 iFoundSearchRange = TACTICAL_RANGE;
	UINT8 ubTargetBuildingID = NO_BUILDING;
	UINT16 usTargetRoomNo = NO_ROOM;
	INT8 bTargetLevel = 0;
	BOOLEAN fFoundBuilding = FALSE;

	for (INT32 iPass = 0; iPass < 2 && !fFoundBuilding; iPass++)
	{
		INT32 iRange = (iPass == 0) ? TACTICAL_RANGE : (TACTICAL_RANGE * 2);
		iFoundSearchRange = iRange;
		CalcGridSearchBounds(sCurrentGridNo, iRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
		BuildPathReachableGrid(pSoldier, iRange, usMovementMode, 0);

		UINT8 ubBestRoofBldg = NO_BUILDING;
		INT32 iBestRoofDist = 9999;
		UINT8 ubBestGroundBldg = NO_BUILDING;
		UINT16 usBestGroundRoom = NO_ROOM;
		INT32 iBestGroundDist = 9999;

		for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
		{
			for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
			{
				cnt = sCurrentGridNo + sXOffset + (MAXCOL * sYOffset);
				if (TileIsOutOfBounds(cnt) || !GridNoOnVisibleWorldTile(cnt))
					continue;
				INT32 iDist = PythSpacesAway(sCurrentGridNo, cnt);
				if (iDist > iRange)
					continue;

				// Check climbable roof candidate for roof-preferring roles
				if (ubFloorPref != BUILDING_FLOOR_GROUND && iDist < iBestRoofDist &&
					FlatRoofAboveGridNo(cnt) && gubBuildingInfo[cnt] != NO_BUILDING)
				{
					UINT8 ubBldg = gubBuildingInfo[cnt];
					if (bCurrentLevel == 0)
					{
						if (bRoofClimbReachable[ubBldg] == -1)
						{
							INT32 sTestClimb = FindClosestClimbPointAvailableToAI(pSoldier, sCurrentGridNo, cnt, TRUE);
							bRoofClimbReachable[ubBldg] = TileIsOutOfBounds(sTestClimb) ? 0 : 1;
						}
					}
					else
					{
						bRoofClimbReachable[ubBldg] = (gpWorldLevelData[cnt].usFlags & MAPELEMENT_REACHABLE) ? 1 : 0;
					}

					if (bRoofClimbReachable[ubBldg] == 1 &&
						LegalNPCDestination(pSoldier, cnt, 1, IGNORE_PATH, NOWATER, 0) &&
						SpotDangerLevel(pSoldier, cnt, 1) == 0 &&
						IsValidRoofDefenseTile(pSoldier, cnt, fMortar))
					{
						iBestRoofDist = iDist;
						ubBestRoofBldg = ubBldg;
					}
				}

				// Check reachable ground-floor building candidate (never for Mortar)
				if (!fMortar && iDist < iBestGroundDist &&
					InARoom(cnt, NULL) &&
					(bCurrentLevel > 0 ? fCanClimbDown : ((gpWorldLevelData[cnt].usFlags & MAPELEMENT_REACHABLE) != 0)) &&
					LegalNPCDestination(pSoldier, cnt, 0, IGNORE_PATH, NOWATER, 0) &&
					SpotDangerLevel(pSoldier, cnt, 0) == 0)
				{
					iBestGroundDist = iDist;
					ubBestGroundBldg = gubBuildingInfo[cnt];
					usBestGroundRoom = RoomNo(cnt);
				}
			}
		}

		if (ubFloorPref == BUILDING_FLOOR_ROOF_ONLY)
		{
			if (ubBestRoofBldg != NO_BUILDING)
			{
				ubTargetBuildingID = ubBestRoofBldg;
				bTargetLevel = 1;
				fFoundBuilding = TRUE;
			}
		}
		else if (ubFloorPref == BUILDING_FLOOR_ROOF_OR_GROUND)
		{
			if (ubBestRoofBldg != NO_BUILDING &&
				(ubBestGroundBldg == NO_BUILDING && usBestGroundRoom == NO_ROOM || iBestRoofDist <= iBestGroundDist + 8))
			{
				ubTargetBuildingID = ubBestRoofBldg;
				bTargetLevel = 1;
				fFoundBuilding = TRUE;
			}
			else if (ubBestGroundBldg != NO_BUILDING || usBestGroundRoom != NO_ROOM)
			{
				ubTargetBuildingID = ubBestGroundBldg;
				usTargetRoomNo = usBestGroundRoom;
				bTargetLevel = 0;
				fFoundBuilding = TRUE;
			}
		}
		else
		{
			if (ubBestGroundBldg != NO_BUILDING || usBestGroundRoom != NO_ROOM)
			{
				ubTargetBuildingID = ubBestGroundBldg;
				usTargetRoomNo = usBestGroundRoom;
				bTargetLevel = 0;
				fFoundBuilding = TRUE;
			}
		}
	}

	if (fFoundBuilding)
	{
		sBestSpot = FindBestSpotInTargetBuilding(
			pSoldier, ubTargetBuildingID, usTargetRoomNo, bTargetLevel, iFoundSearchRange, fMortar, bBestLevel, sBestClimbGridno, &sBestValue);

		if (!TileIsOutOfBounds(sBestSpot))
		{
			DebugAI(AI_MSG_INFO, pSoldier, String("FindBuildingDefenseSeekSpot (enter building %d): best %d level %d climb %d value %d", ubTargetBuildingID, sBestSpot, bBestLevel, sBestClimbGridno, sBestValue));
			bSeekLevel = bBestLevel;
			sSeekClimbGridNo = sBestClimbGridno;
			if (piPercentBetter)
			{
				*piPercentBetter = CalcSeekPercentBetter(0, sBestValue, sCurrentGridNo, bCurrentLevel, sBestSpot, bBestLevel);
			}
			return sBestSpot;
		}
	}

	// Case 3: Fallback (no path to any building, or Mortar with no climbable roof) -> best nearby hard cover / wall corner
	// sevenfm_AI: in Adaptive last-stand with no usable building, gather around the squadleader / group rally anchor
	INT32 iFallbackRange = TACTICAL_RANGE;
	CalcGridSearchBounds(sCurrentGridNo, iFallbackRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);

	BOOLEAN fGatherNearAnchor = (fAdaptiveRally && !TileIsOutOfBounds(sRallyAnchor) && sCurrentGridNo != sRallyAnchor);
	INT32 iCurDistToAnchor = fGatherNearAnchor ? PythSpacesAway(sCurrentGridNo, sRallyAnchor) : 0;

	BOOLEAN fOrigCoverValid = (bCurrentLevel == 0 && SpotDangerLevel(pSoldier, sCurrentGridNo, 0) == 0);
	if (fOrigCoverValid && fGatherNearAnchor && iCurDistToAnchor > TACTICAL_RANGE / 2)
	{
		fOrigCoverValid = FALSE;
	}
	if (fOrigCoverValid)
	{
		if (fMortar)
		{
			if (InARoom(sCurrentGridNo, NULL) ||
				EnemyCanAttackSpot(pSoldier, sCurrentGridNo, 0) ||
				!SightCoverAtSpot(pSoldier, sCurrentGridNo, ANIM_STAND, TRUE, TRUE, 0))
			{
				fOrigCoverValid = FALSE;
			}
		}
		else if (!HasHardCoverNearSpot(sCurrentGridNo, 0) &&
			!IsSpotNearCorner(sCurrentGridNo, 0) &&
			!AnyCoverAtSpot(pSoldier, sCurrentGridNo, FALSE, 0))
		{
			fOrigCoverValid = FALSE;
		}
	}

	if (fOrigCoverValid)
	{
		sCurrentValue = EvaluateBuildingDefenseSeekSpot(pSoldier, sCurrentGridNo, 0);
		if (fGatherNearAnchor && iCurDistToAnchor <= TACTICAL_RANGE / 2)
		{
			sCurrentValue = sCurrentValue * 125 / 100;
		}
		// sevenfm_AI: require >= MIN_PERCENT_BETTER (10%) improvement over current spot before relocating
		if (sCurrentValue > 0)
		{
			sBestValue = CalcSeekRequiredValue(sCurrentValue) - 1;
			sBestSpot = sCurrentGridNo;
			bBestLevel = 0;
		}
		else
		{
			sBestValue = 0;
		}
	}

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			cnt = sCurrentGridNo + sXOffset + (MAXCOL * sYOffset);
			if (TileIsOutOfBounds(cnt) || !GridNoOnVisibleWorldTile(cnt))
				continue;
			if (PythSpacesAway(sCurrentGridNo, cnt) > iFallbackRange)
				continue;
			if (bCurrentLevel == 0 && !(gpWorldLevelData[cnt].usFlags & MAPELEMENT_REACHABLE))
				continue;
			if (bCurrentLevel > 0 && !fCanClimbDown)
				continue;
			if (!LegalNPCDestination(pSoldier, cnt, 0, IGNORE_PATH, NOWATER, 0))
				continue;
			if (SpotDangerLevel(pSoldier, cnt, 0) > 0)
				continue;

			if (fMortar)
			{
				if (InARoom(cnt, NULL) ||
					EnemyCanAttackSpot(pSoldier, cnt, 0) ||
					!SightCoverAtSpot(pSoldier, cnt, ANIM_STAND, TRUE, TRUE, 0))
				{
					continue;
				}
			}
			else
			{
				if (!HasHardCoverNearSpot(cnt, 0) &&
					!IsSpotNearCorner(cnt, 0) &&
					!AnyCoverAtSpot(pSoldier, cnt, FALSE, 0))
				{
					continue;
				}
			}

			INT32 sValue = EvaluateBuildingDefenseSeekSpot(pSoldier, cnt, 0);
			if (fGatherNearAnchor && sValue > 0)
			{
				INT32 iCandDistToAnchor = PythSpacesAway(cnt, sRallyAnchor);
				if (iCurDistToAnchor > TACTICAL_RANGE / 2)
				{
					if (iCandDistToAnchor <= TACTICAL_RANGE / 2)
					{
						sValue = sValue * 150 / 100;
					}
					else if (iCandDistToAnchor < iCurDistToAnchor)
					{
						sValue = sValue * (100 + min(40, (iCurDistToAnchor - iCandDistToAnchor) * 2)) / 100;
					}
					else
					{
						sValue = sValue * 40 / 100;
					}
				}
				else
				{
					sValue = (iCandDistToAnchor <= TACTICAL_RANGE / 2) ? (sValue * 125 / 100) : (sValue * 50 / 100);
				}
			}
			if (sValue > 0 && sValue > sBestValue)
			{
				BOOLEAN fClimbingNecessary = FALSE;
				INT32 sClimbGridNo = NOWHERE;
				INT32 iPathCost = EstimatePathCostToLocation(pSoldier, cnt, 0, TRUE, &fClimbingNecessary, &sClimbGridNo);
				if (iPathCost > 0)
				{
					sValue = sValue * TACTICAL_RANGE / (TACTICAL_RANGE + iPathCost / 8);
				}
				else
				{
					sValue = 0;
				}

				if (sValue > sBestValue)
				{
					sBestValue = sValue;
					sBestSpot = cnt;
					bBestLevel = 0;
					sBestClimbGridno = fClimbingNecessary ? sClimbGridNo : NOWHERE;
				}
			}
		}
	}

	INT32 sLoggedFallbackBestValue = (sBestSpot == sCurrentGridNo && bBestLevel == 0) ? sCurrentValue : sBestValue;
	DebugAI(AI_MSG_INFO, pSoldier, String("FindBuildingDefenseSeekSpot (fallback cover): best %d level %d climb %d value %d (current %d)", sBestSpot, bBestLevel, sBestClimbGridno, sLoggedFallbackBestValue, sCurrentValue));
	bSeekLevel = bBestLevel;
	sSeekClimbGridNo = sBestClimbGridno;
	if (piPercentBetter)
	{
		*piPercentBetter = CalcSeekPercentBetter(sCurrentValue, sBestValue, sCurrentGridNo, bCurrentLevel, sBestSpot, bBestLevel);
	}
	return sBestSpot;
}
// sevenfm_AI: end

// sevenfm_AI: begin - transient per-soldier seek-position cache (reused in TB within same turn while stationary, and in RT with Chance(10) refresh)
struct SeekPositionCacheEntry
{
	BOOLEAN fValid;
	BOOLEAN fTurnBased;
	BOOLEAN fBuildingDefense;
	BOOLEAN fCommitted;
	INT8	bTeam;
	INT32	sSoldierGridNo;
	INT8	bSoldierLevel;
	UINT8	ubCombatTurn;
	INT32	sSpot;
	INT8	bLevel;
	INT32	sClimbGridNo;
	INT32	iPercentBetter;
	INT32	sRefOpponentSpot;
	INT16	sSectorX;
	INT16	sSectorY;
	INT8	bSectorZ;
};

static SeekPositionCacheEntry sSeekPosCache[TOTAL_SOLDIERS];

void ClearSeekPositionCache(void)
{
	memset(sSeekPosCache, 0, sizeof(sSeekPosCache));
}

static void StoreSeekPositionCache(
	SOLDIERTYPE *pSoldier, INT32 sClosestOpponent, BOOLEAN fDefendBuildings,
	INT32 sSpot, INT8 bLevel, INT32 sClimbGridNo, INT32 iPercentBetter)
{
	if (!pSoldier || pSoldier->ubID >= TOTAL_SOLDIERS)
	{
		return;
	}

	SeekPositionCacheEntry &entry = sSeekPosCache[pSoldier->ubID];
	entry.fValid = TRUE;
	entry.fTurnBased = gfTurnBasedAI;
	entry.fBuildingDefense = fDefendBuildings;
	entry.fCommitted = FALSE;
	entry.bTeam = pSoldier->bTeam;
	entry.sSoldierGridNo = pSoldier->sGridNo;
	entry.bSoldierLevel = pSoldier->pathing.bLevel;
	entry.ubCombatTurn = gTacticalStatus.ubCombatTurn;
	entry.sSpot = sSpot;
	entry.bLevel = bLevel;
	entry.sClimbGridNo = sClimbGridNo;
	entry.iPercentBetter = iPercentBetter;
	entry.sRefOpponentSpot = sClosestOpponent;
	entry.sSectorX = gWorldSectorX;
	entry.sSectorY = gWorldSectorY;
	entry.bSectorZ = gbWorldSectorZ;
}

static BOOLEAN TryGetCachedSeekPosition(
	SOLDIERTYPE *pSoldier, INT32 sClosestOpponent, BOOLEAN fDefendBuildings,
	INT32 *psOutSpot, INT8 *pbOutLevel, INT32 *psOutClimbGridNo, INT32 *piOutPercentBetter)
{
	if (!pSoldier || pSoldier->ubID >= TOTAL_SOLDIERS)
	{
		return FALSE;
	}

	SeekPositionCacheEntry &entry = sSeekPosCache[pSoldier->ubID];
	if (!entry.fValid ||
		entry.bTeam != pSoldier->bTeam ||
		entry.fBuildingDefense != fDefendBuildings ||
		entry.sSectorX != gWorldSectorX ||
		entry.sSectorY != gWorldSectorY ||
		entry.bSectorZ != gbWorldSectorZ)
	{
		return FALSE;
	}

	if (gfTurnBasedAI)
	{
		// In turn-based mode, only reuse exact same-turn result when soldier has not moved and closest opponent is unchanged
		if (!entry.fTurnBased ||
			entry.ubCombatTurn != gTacticalStatus.ubCombatTurn ||
			entry.sSoldierGridNo != pSoldier->sGridNo ||
			entry.bSoldierLevel != pSoldier->pathing.bLevel ||
			entry.sRefOpponentSpot != sClosestOpponent)
		{
			return FALSE;
		}
	}
	else
	{
		// Periodic random refresh in real-time (10% chance per decision)
		if (Chance(10))
		{
			return FALSE;
		}

		// Invalidate if opponent intel appeared/disappeared or shifted significantly
		BOOLEAN fHadOpp = !TileIsOutOfBounds(entry.sRefOpponentSpot);
		BOOLEAN fHasOpp = !TileIsOutOfBounds(sClosestOpponent);
		if (fHadOpp != fHasOpp)
		{
			return FALSE;
		}
		if (fHasOpp && PythSpacesAway(entry.sRefOpponentSpot, sClosestOpponent) > 5)
		{
			return FALSE;
		}
	}

	// Cached negative result (no valid seek spot found)
	if (TileIsOutOfBounds(entry.sSpot))
	{
		*psOutSpot = NOWHERE;
		*pbOutLevel = pSoldier->pathing.bLevel;
		*psOutClimbGridNo = NOWHERE;
		if (piOutPercentBetter)
		{
			*piOutPercentBetter = 0;
		}
		return TRUE;
	}

	// Validate cached spot safety, occupancy, roof edge, roaming range, and level transition
	if (SpotDangerLevel(pSoldier, entry.sSpot, entry.bLevel) > 0)
	{
		return FALSE;
	}

	if (entry.bLevel > 0 && RoofEdge(entry.sSpot))
	{
		return FALSE;
	}

	UINT8 ubOccupant = WhoIsThere2(entry.sSpot, entry.bLevel);
	if (ubOccupant != NOBODY && ubOccupant != pSoldier->ubID)
	{
		return FALSE;
	}

	if (!fDefendBuildings)
	{
		INT32 sOrigin = NOWHERE;
		UINT16 usMaxDist = RoamingRange(pSoldier, &sOrigin);
		if (usMaxDist < MAX_ROAMING_RANGE && !TileIsOutOfBounds(sOrigin) && SpacesAway(sOrigin, entry.sSpot) > usMaxDist)
		{
			return FALSE;
		}
	}

	INT32 sOutClimb = entry.sClimbGridNo;
	if (pSoldier->pathing.bLevel == entry.bLevel)
	{
		sOutClimb = NOWHERE;
	}
	else if (TileIsOutOfBounds(sOutClimb))
	{
		return FALSE;
	}

	*psOutSpot = entry.sSpot;
	*pbOutLevel = entry.bLevel;
	*psOutClimbGridNo = sOutClimb;
	if (piOutPercentBetter)
	{
		*piOutPercentBetter = entry.iPercentBetter;
	}
	return TRUE;
}

static INT32 GetActiveSeekPositionForCover(SOLDIERTYPE *pSoldier, INT8 bLevel, BOOLEAN fDefendBuildings)
{
	if (!pSoldier || pSoldier->ubID >= TOTAL_SOLDIERS)
	{
		return NOWHERE;
	}

	const SeekPositionCacheEntry &entry = sSeekPosCache[pSoldier->ubID];
	if (!entry.fValid ||
		TileIsOutOfBounds(entry.sSpot) ||
		entry.bTeam != pSoldier->bTeam ||
		entry.bLevel != bLevel ||
		entry.fBuildingDefense != fDefendBuildings ||
		entry.sSectorX != gWorldSectorX ||
		entry.sSectorY != gWorldSectorY ||
		entry.bSectorZ != gbWorldSectorZ)
	{
		return NOWHERE;
	}

	if (gfTurnBasedAI)
	{
		BOOLEAN fSameTurn = (entry.ubCombatTurn == gTacticalStatus.ubCombatTurn);
		BOOLEAN fRecentCommitted = (entry.fCommitted && (UINT8)(gTacticalStatus.ubCombatTurn - entry.ubCombatTurn) <= 1);
		if (!fSameTurn && !fRecentCommitted)
		{
			return NOWHERE;
		}
	}

	if (SpotDangerLevel(pSoldier, entry.sSpot, bLevel) > 0)
	{
		return NOWHERE;
	}

	return entry.sSpot;
}

void CommitSeekPosition(SOLDIERTYPE *pSoldier)
{
	if (!pSoldier || pSoldier->ubID >= TOTAL_SOLDIERS)
	{
		return;
	}

	SeekPositionCacheEntry &entry = sSeekPosCache[pSoldier->ubID];
	if (entry.fValid &&
		entry.bTeam == pSoldier->bTeam &&
		entry.sSectorX == gWorldSectorX &&
		entry.sSectorY == gWorldSectorY &&
		entry.bSectorZ == gbWorldSectorZ &&
		!TileIsOutOfBounds(entry.sSpot) &&
		(entry.sSpot != pSoldier->sGridNo || entry.bLevel != pSoldier->pathing.bLevel))
	{
		entry.fCommitted = TRUE;
	}
}

BOOLEAN IsAtSameTurnSeekPosition(SOLDIERTYPE *pSoldier)
{
	if (!pSoldier || pSoldier->ubID >= TOTAL_SOLDIERS)
	{
		return FALSE;
	}

	SeekPositionCacheEntry &entry = sSeekPosCache[pSoldier->ubID];
	if (!entry.fValid ||
		!entry.fTurnBased ||
		entry.ubCombatTurn != gTacticalStatus.ubCombatTurn ||
		entry.bTeam != pSoldier->bTeam ||
		entry.sSectorX != gWorldSectorX ||
		entry.sSectorY != gWorldSectorY ||
		entry.bSectorZ != gbWorldSectorZ ||
		TileIsOutOfBounds(entry.sSpot))
	{
		return FALSE;
	}

	if (entry.sSpot == pSoldier->sGridNo &&
		entry.bLevel == pSoldier->pathing.bLevel &&
		(entry.sSoldierGridNo != pSoldier->sGridNo || entry.bSoldierLevel != pSoldier->pathing.bLevel))
	{
		entry.fCommitted = FALSE;
		return TRUE;
	}

	return FALSE;
}

INT32 ReevaluateCachedSeekPosition(SOLDIERTYPE *pSoldier, INT8 &bSeekLevel, INT32 &sSeekClimbGridNo, INT32 *piPercentBetter)
{
	bSeekLevel = 0;
	sSeekClimbGridNo = NOWHERE;
	if (piPercentBetter)
	{
		*piPercentBetter = 0;
	}

	if (!pSoldier || pSoldier->ubID >= TOTAL_SOLDIERS || TileIsOutOfBounds(pSoldier->sGridNo) || !gfTurnBasedAI)
	{
		return NOWHERE;
	}

	BOOLEAN fDefendBuildings = (GarrisonDefendBuildings(pSoldier) && !pSoldier->RushAttackActive() && !pSoldier->HasAdrenalineEffect()) ? TRUE : FALSE;

	SeekPositionCacheEntry &entry = sSeekPosCache[pSoldier->ubID];
	if (!entry.fValid ||
		!entry.fCommitted ||
		!entry.fTurnBased ||
		entry.ubCombatTurn != gTacticalStatus.ubCombatTurn ||
		entry.bTeam != pSoldier->bTeam ||
		entry.fBuildingDefense != fDefendBuildings ||
		entry.sSectorX != gWorldSectorX ||
		entry.sSectorY != gWorldSectorY ||
		entry.bSectorZ != gbWorldSectorZ ||
		TileIsOutOfBounds(entry.sSpot) ||
		(entry.sSpot == pSoldier->sGridNo && entry.bLevel == pSoldier->pathing.bLevel))
	{
		return NOWHERE;
	}

	INT32 sTargetSpot = entry.sSpot;
	INT8 bTargetLevel = entry.bLevel;
	INT32 sCurrentGridNo = pSoldier->sGridNo;
	INT8 bCurrentLevel = pSoldier->pathing.bLevel;

	// Validate destination tile safety, occupancy, legality, and roaming/exposure rules against updated intel
	if (!GridNoOnVisibleWorldTile(sTargetSpot) ||
		SpotDangerLevel(pSoldier, sTargetSpot, bTargetLevel) > 0 ||
		(bTargetLevel > 0 && (!FlatRoofAboveGridNo(sTargetSpot) || RoofEdge(sTargetSpot))) ||
		!LegalNPCDestination(pSoldier, sTargetSpot, bTargetLevel, IGNORE_PATH, NOWATER, 0))
	{
		entry.fCommitted = FALSE;
		return NOWHERE;
	}

	UINT8 ubOccupant = WhoIsThere2(sTargetSpot, bTargetLevel);
	if (ubOccupant != NOBODY && ubOccupant != pSoldier->ubID)
	{
		entry.fCommitted = FALSE;
		return NOWHERE;
	}

	if (fDefendBuildings)
	{
		BOOLEAN fMortar = (GetBuildingDefenseFloorPref(pSoldier) == BUILDING_FLOOR_ROOF_ONLY);
		if (bTargetLevel > 0 && !IsValidRoofDefenseTile(pSoldier, sTargetSpot, fMortar))
		{
			entry.fCommitted = FALSE;
			return NOWHERE;
		}
	}
	else
	{
		INT32 sOrigin = NOWHERE;
		UINT16 usMaxDist = RoamingRange(pSoldier, &sOrigin);
		if (usMaxDist < MAX_ROAMING_RANGE && !TileIsOutOfBounds(sOrigin) && SpacesAway(sOrigin, sTargetSpot) > usMaxDist)
		{
			entry.fCommitted = FALSE;
			return NOWHERE;
		}

		if (bTargetLevel == 0 &&
			!InARoom(sTargetSpot) &&
			!AnyCoverAtSpot(pSoldier, sTargetSpot, FALSE, 0) &&
			!SeekHasImpairedOpponent(pSoldier) &&
			!HasRelaxedSeekCover(pSoldier, sTargetSpot, 0) &&
			EnemyCanAttackSpot(pSoldier, sTargetSpot, 0))
		{
			entry.fCommitted = FALSE;
			return NOWHERE;
		}

		if (bTargetLevel > 0 &&
			EnemyCanAttackSpot(pSoldier, sTargetSpot, bTargetLevel) &&
			!SightCoverAtSpot(pSoldier, sTargetSpot, ANIM_PRONE, FALSE, TRUE, bTargetLevel))
		{
			entry.fCommitted = FALSE;
			return NOWHERE;
		}
	}

	// Recompute path cost and climb spot from soldier's current tile
	BOOLEAN fClimbingNecessary = FALSE;
	INT32 sClimbGridNo = NOWHERE;
	gubNPCDistLimit = (UINT8)min(255, TACTICAL_RANGE * 2 + 10);
	INT32 iPathCost = EstimatePathCostToLocation(pSoldier, sTargetSpot, bTargetLevel, TRUE, &fClimbingNecessary, &sClimbGridNo);
	gubNPCDistLimit = 0;

	if (iPathCost <= 0 || (bTargetLevel != bCurrentLevel && TileIsOutOfBounds(sClimbGridNo)))
	{
		entry.fCommitted = FALSE;
		return NOWHERE;
	}

	// Fast 2-tile re-evaluation (current spot vs committed target spot) with updated enemy intel
	INT32 sCurrentValue = 0;
	INT32 sSpotValue = 0;
	if (fDefendBuildings)
	{
		BOOLEAN fInSameBuilding = (IsBuildingDefenseTile(sCurrentGridNo, bCurrentLevel) &&
			IsSameBuildingOrRoom(sCurrentGridNo, sTargetSpot) &&
			bCurrentLevel == bTargetLevel);
		if (fInSameBuilding && SpotDangerLevel(pSoldier, sCurrentGridNo, bCurrentLevel) == 0)
		{
			sCurrentValue = EvaluateBuildingDefenseSeekSpot(pSoldier, sCurrentGridNo, bCurrentLevel);
		}
		sSpotValue = EvaluateBuildingDefenseSeekSpot(pSoldier, sTargetSpot, bTargetLevel);
	}
	else
	{
		BOOLEAN fCurrentValid = (SpotDangerLevel(pSoldier, sCurrentGridNo, bCurrentLevel) == 0 &&
			!(bCurrentLevel > 0 && RoofEdge(sCurrentGridNo)));
		if (fCurrentValid)
		{
			sCurrentValue = EvaluateSeekPosition(pSoldier, sCurrentGridNo, bCurrentLevel);
		}
		sSpotValue = EvaluateSeekPosition(pSoldier, sTargetSpot, bTargetLevel);
	}

	if (sSpotValue > 0)
	{
		sSpotValue = sSpotValue * TACTICAL_RANGE / (TACTICAL_RANGE + iPathCost / 8);
	}

	if (sSpotValue <= 0 || (sCurrentValue > 0 && sSpotValue < CalcSeekRequiredValue(sCurrentValue)))
	{
		entry.fCommitted = FALSE;
		return NOWHERE;
	}

	INT32 iPercentBetter = CalcSeekPercentBetter(sCurrentValue, sSpotValue, sCurrentGridNo, bCurrentLevel, sTargetSpot, bTargetLevel);
	if (iPercentBetter <= 0)
	{
		entry.fCommitted = FALSE;
		return NOWHERE;
	}

	entry.sClimbGridNo = fClimbingNecessary ? sClimbGridNo : NOWHERE;
	entry.iPercentBetter = iPercentBetter;

	bSeekLevel = bTargetLevel;
	sSeekClimbGridNo = entry.sClimbGridNo;
	if (piPercentBetter)
	{
		*piPercentBetter = iPercentBetter;
	}

	DebugAI(AI_MSG_INFO, pSoldier, String("ReevaluateCachedSeekPosition: resume spot %d level %d climb %d value %d (current %d, +%d%%)",
		sTargetSpot, bSeekLevel, sSeekClimbGridNo, sSpotValue, sCurrentValue, iPercentBetter));
	return sTargetSpot;
}
// sevenfm_AI: end

INT32 FindSeekPositionSpot(SOLDIERTYPE* pSoldier, INT32 sClosestOpponent, INT8& bSeekLevel, INT32& sSeekClimbGridNo, INT32 *piPercentBetter)
{
	// sevenfm_AI: initialize out-params and validate pointers before dereferencing pSoldier
	bSeekLevel = 0;
	sSeekClimbGridNo = NOWHERE;
	if (piPercentBetter)
	{
		*piPercentBetter = 0;
	}

	if (!pSoldier || TileIsOutOfBounds(pSoldier->sGridNo))
		return NOWHERE;

	BOOLEAN fDefendBuildings = (GarrisonDefendBuildings(pSoldier) && !pSoldier->RushAttackActive() && !pSoldier->HasAdrenalineEffect()) ? TRUE : FALSE;

	// sevenfm_AI: reuse valid cached seek spot (TB same-turn stationary or RT ~90% hit rate) to avoid repeated full searches
	INT32 sCachedSpot = NOWHERE;
	INT8 bCachedLevel = pSoldier->pathing.bLevel;
	INT32 sCachedClimb = NOWHERE;
	INT32 iCachedPercentBetter = 0;
	if (TryGetCachedSeekPosition(pSoldier, sClosestOpponent, fDefendBuildings, &sCachedSpot, &bCachedLevel, &sCachedClimb, &iCachedPercentBetter))
	{
		bSeekLevel = bCachedLevel;
		sSeekClimbGridNo = sCachedClimb;
		if (piPercentBetter)
		{
			*piPercentBetter = iCachedPercentBetter;
		}
		DebugAI(AI_MSG_INFO, pSoldier, String("FindSeekPositionSpot (%s cache hit): spot %d level %d climb %d (+%d%%)", gfTurnBasedAI ? "TB" : "RT", sCachedSpot, bSeekLevel, sCachedClimb, iCachedPercentBetter));
		return sCachedSpot;
	}

	// sevenfm_AI: delegate to building-defense seek logic when <GarrisonAI>3</GarrisonAI> is active and not rushing / on adrenaline
	if (fDefendBuildings)
	{
		INT32 iBldgPercentBetter = 0;
		INT32 sBldgSpot = FindBuildingDefenseSeekSpot(pSoldier, bSeekLevel, sSeekClimbGridNo, &iBldgPercentBetter);
		StoreSeekPositionCache(pSoldier, sClosestOpponent, TRUE, sBldgSpot, bSeekLevel, sSeekClimbGridNo, iBldgPercentBetter);
		if (piPercentBetter)
		{
			*piPercentBetter = iBldgPercentBetter;
		}
		return sBldgSpot;
	}

	if (TileIsOutOfBounds(sClosestOpponent))
	{
		StoreSeekPositionCache(pSoldier, sClosestOpponent, FALSE, NOWHERE, pSoldier->pathing.bLevel, NOWHERE, 0);
		return NOWHERE;
	}

	INT32	sBestSpot = NOWHERE;
	INT8	bBestLevel = pSoldier->pathing.bLevel;
	// sevenfm_AI: use slightly smaller search radius in real-time to keep cache-miss recomputes fast
	INT32	iSearchRange = gfTurnBasedAI ? TACTICAL_RANGE : (TACTICAL_RANGE * 2 / 3);
	INT32	sCurrentGridNo = pSoldier->sGridNo;
	INT8	bCurrentLevel = pSoldier->pathing.bLevel;

	// sevenfm_AI: skip grid scan when closest known opponent is beyond weapon + search + 1-tile peek reach
	INT32 iMaxAttackRange = AICheckHasGun(pSoldier)
		? max((INT32)AIGunRange(pSoldier) + TACTICAL_RANGE / 4, (INT32)TACTICAL_RANGE)
		: (TACTICAL_RANGE * 2);
	if (PythSpacesAway(sCurrentGridNo, sClosestOpponent) > iMaxAttackRange + iSearchRange + 1)
	{
		DebugAI(AI_MSG_INFO, pSoldier, String("FindSeekPositionSpot: closest opponent %d out of seek range", sClosestOpponent));
		StoreSeekPositionCache(pSoldier, sClosestOpponent, FALSE, NOWHERE, bCurrentLevel, NOWHERE, 0);
		return NOWHERE;
	}
	INT32	sCurrentValue, sValue, sBestValue;
	BOOLEAN	fClimbingNecessary = FALSE;
	INT32	iPathCost = 0;
	INT32	sClimbGridNo = NOWHERE;
	INT32	sBestClimbGridno = NOWHERE;
	INT32	usOrigin = NOWHERE;
	UINT16	usMaxDist = RoamingRange(pSoldier, &usOrigin);
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT32	cnt;
	INT8	bLevel;

	INT64 iSeekStartUs = gfLogsEnabled ? GetLocPerfUs() : 0;

	// sevenfm_AI: if current spot is safe and has positive value, return sCurrentGridNo when no other tile beats it
	BOOLEAN fCurrentSpotValid = (SpotDangerLevel(pSoldier, sCurrentGridNo, bCurrentLevel) == 0);
	if (bCurrentLevel > 0 && RoofEdge(sCurrentGridNo))
	{
		fCurrentSpotValid = FALSE;
	}

	sCurrentValue = fCurrentSpotValid ? EvaluateSeekPosition(pSoldier, sCurrentGridNo, bCurrentLevel) : 0;
	// sevenfm_AI: require >= MIN_PERCENT_BETTER (10%) improvement over valid current spot to prevent oscillation and skip marginal path queries
	if (sCurrentValue > 0)
	{
		sBestValue = CalcSeekRequiredValue(sCurrentValue) - 1;
		sBestSpot = sCurrentGridNo;
	}
	else
	{
		sBestValue = 0;
	}

	// prepare reachable flags over the exact bounding box we will iterate
	// sevenfm_AI: limit reachability by distance (iSearchRange) only, not single-turn AP_MAXIMUM, so multi-turn seek spots are considered
	UINT16 usMovementMode = DetermineMovementMode(pSoldier, AI_ACTION_SEEK_OPPONENT);
	CalcGridSearchBounds(sCurrentGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
	INT64 iSeekReachStartUs = gfLogsEnabled ? GetLocPerfUs() : 0;
	BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, 0);
	INT64 iSeekReachUs = gfLogsEnabled ? (GetLocPerfUs() - iSeekReachStartUs) : 0;

	UINT32 uiSeekPass1Count = 0;
	UINT32 uiSeekPass2Count = 0;
	UINT32 uiSeekPrunedCount = 0;
	UINT32 uiSeekPathCount = 0;
	INT64 iSeekPathUs = 0;

	// sevenfm_AI: preserve any previously cached multi-turn seek spot so it is always re-evaluated in Pass 2 (prevents Top-K oscillation)
	INT32 sPrevCachedSpot = NOWHERE;
	INT8 bPrevCachedLevel = bCurrentLevel;
	if (pSoldier->ubID < TOTAL_SOLDIERS)
	{
		const SeekPositionCacheEntry &prevEntry = sSeekPosCache[pSoldier->ubID];
		if (prevEntry.fValid &&
			!prevEntry.fBuildingDefense &&
			prevEntry.bTeam == pSoldier->bTeam &&
			prevEntry.sSectorX == gWorldSectorX &&
			prevEntry.sSectorY == gWorldSectorY &&
			prevEntry.bSectorZ == gbWorldSectorZ &&
			!TileIsOutOfBounds(prevEntry.sSpot) &&
			prevEntry.sSpot != sCurrentGridNo)
		{
			sPrevCachedSpot = prevEntry.sSpot;
			bPrevCachedLevel = prevEntry.bLevel;
		}
	}

	// sevenfm_AI: cache per-building roof climb availability so unclimbable roofs skip expensive evaluation
	INT8 bRoofClimbReachable[256];
	memset(bRoofClimbReachable, -1, sizeof(bRoofClimbReachable));
	BOOLEAN fCanClimbDown = TRUE;
	if (bCurrentLevel > 0)
	{
		fCanClimbDown = !TileIsOutOfBounds(FindClosestClimbPointAvailableToAI(pSoldier, sCurrentGridNo, sCurrentGridNo, FALSE));
	}

	// sevenfm_AI: hoist impaired-opponent flag so exposed ground pre-filter stays fast when all enemies are healthy
	BOOLEAN fHasImpairedOpp = SeekHasImpairedOpponent(pSoldier);

	// sevenfm_AI: strict O(1) lower bound on flat-ground walking AP per step (matches PlotPath WALKING)
	INT32 iMinWalkStepAP = APBPConstants[AP_MOVEMENT_FLAT] + APBPConstants[AP_MODIFIER_WALK];
	if (HAS_SKILL_TRAIT(pSoldier, ATHLETICS_NT))
	{
		iMinWalkStepAP = max(1, (iMinWalkStepAP * (100 - (INT32)gSkillTraitValues.ubATAPsMovementReduction)) / 100);
	}
	if (iMinWalkStepAP < 1)
	{
		iMinWalkStepAP = 1;
	}
	UINT8 ubSeekPathDistLimit = (UINT8)min(255, iSearchRange + 10);

	// sevenfm_AI: begin - Pass 1 (deterministic 2.5D fast screen over all reachable tiles, keeping top K scaled by dynamic complexity + previous cached spot)
	enum { SEEK_TOPK_MAX = 64 };
	UINT32 uiSeekTopKLimit = min((UINT32)SEEK_TOPK_MAX, AIComplexity::GetSeekTopKLimit(pSoldier));
	struct SeekCandidate
	{
		INT32 sGridNo;
		INT8 bLevel;
		INT32 iPass1Score;
		INT32 iMinPathCost;
	};
	SeekCandidate aTopCandidates[SEEK_TOPK_MAX + 1];
	UINT32 uiTopCount = 0;
	BOOLEAN fPrevCachedValid = FALSE;
	INT32 iPrevCachedMinPathCost = 0;
	INT64 iSeekPass1StartUs = gfLogsEnabled ? GetLocPerfUs() : 0;

	// go through tiles in the cleared search box, screen via fast 2.5D scoring into deterministic top-K list
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			cnt = sCurrentGridNo + sXOffset + (MAXCOL * sYOffset);

			if (TileIsOutOfBounds(cnt))
				continue;

			if (!GridNoOnVisibleWorldTile(cnt))
				continue;

			if (PythSpacesAway(sCurrentGridNo, cnt) > iSearchRange)
				continue;

			// sevenfm_AI: guard roaming range against MAX_ROAMING_RANGE and invalid origin
			if (usMaxDist < MAX_ROAMING_RANGE && !TileIsOutOfBounds(usOrigin) && SpacesAway(usOrigin, cnt) > usMaxDist)
			{
				continue;
			}

			for (bLevel = 0; bLevel < 2; bLevel++)
			{
				if (bLevel == bCurrentLevel && !(gpWorldLevelData[cnt].usFlags & MAPELEMENT_REACHABLE))
				{
					continue;
				}

				if (bLevel == 0 && bCurrentLevel > 0 && !fCanClimbDown)
				{
					continue;
				}

				if (bLevel > 0)
				{
					if (!FlatRoofAboveGridNo(cnt))
						continue;

					if (RoofEdge(cnt))
						continue;

					if (bCurrentLevel == 0)
					{
						UINT8 ubBuildingID = gubBuildingInfo[cnt];
						if (ubBuildingID == NO_BUILDING)
							continue;

						if (bRoofClimbReachable[ubBuildingID] == -1)
						{
							INT32 sTestClimb = FindClosestClimbPointAvailableToAI(pSoldier, sCurrentGridNo, cnt, TRUE);
							bRoofClimbReachable[ubBuildingID] = TileIsOutOfBounds(sTestClimb) ? 0 : 1;
						}
						if (bRoofClimbReachable[ubBuildingID] == 0)
							continue;
					}
				}

				// check that spot is allowed
				if (!LegalNPCDestination(pSoldier, cnt, bLevel, IGNORE_PATH, NOWATER, 0))
				{
					continue;		// skip on to the next potential grid
				}

				// standard checks for corpses, gas/fire, light at night, bomb nearby
				if (SpotDangerLevel(pSoldier, cnt, bLevel) > 0)
					continue;

				INT32 iClimbAP = (bLevel != bCurrentLevel)
					? ((bCurrentLevel == 0) ? APBPConstants[AP_CLIMBROOF] : APBPConstants[AP_CLIMBOFFROOF])
					: 0;
				INT32 iMinPathCost = SpacesAway(sCurrentGridNo, cnt) * iMinWalkStepAP + iClimbAP;

				if (cnt == sPrevCachedSpot && bLevel == bPrevCachedLevel)
				{
					fPrevCachedValid = TRUE;
					iPrevCachedMinPathCost = iMinPathCost;
				}

				uiSeekPass1Count++;
				UINT8 ubFastDanger = 0;
				UINT16 usFastValue = 0;
				BOOLEAN fFastSightCover = TRUE;
				CalcSeekSpotFast25D(pSoldier, cnt, bLevel, &ubFastDanger, &usFastValue, &fFastSightCover);

				if (usFastValue == 0)
				{
					continue;
				}

				INT32 iFastCoverPct = 100;
				// sevenfm_AI: use fast 2.5D cover check in Pass 1 (zero 3D LOS_LocationStance raycasts)
				BOOLEAN fFastStrictCover = (bLevel > 0 ||
					InARoom(cnt) ||
					fFastSightCover ||
					AnyCoverAtSpotFast25D(pSoldier, cnt, bLevel)) ? TRUE : FALSE;

				if (!fFastStrictCover)
				{
					if (ubFastDanger > SEEK_RELAXED_COVER_MAX_DANGER)
					{
						continue;
					}
					if (HasRelaxedSeekCover(pSoldier, cnt, bLevel))
					{
						iFastCoverPct = 75;
					}
					else if (ubFastDanger <= SEEK_OPEN_GROUND_MAX_DANGER)
					{
						iFastCoverPct = 60;
					}
					else
					{
						continue;
					}
				}

				usFastValue = ApplySeekRoleValueModifiers(pSoldier, cnt, bLevel, usFastValue);
				INT32 iPass1Raw = (INT32)usFastValue * 100 / (10 + (INT32)ubFastDanger);
				if (iFastCoverPct < 100)
				{
					iPass1Raw = iPass1Raw * iFastCoverPct / 100;
				}
				INT32 iPass1Final = iPass1Raw * TACTICAL_RANGE / (TACTICAL_RANGE + iMinPathCost / 8);
				if (iPass1Final <= 0)
				{
					continue;
				}

				// Deterministic insertion into descending top-K list (tie-break by smaller sGridNo, then bLevel)
				if (uiTopCount < uiSeekTopKLimit ||
					iPass1Final > aTopCandidates[uiTopCount - 1].iPass1Score ||
					(iPass1Final == aTopCandidates[uiTopCount - 1].iPass1Score && cnt < aTopCandidates[uiTopCount - 1].sGridNo))
				{
					UINT32 uiInsertPos = (uiTopCount < uiSeekTopKLimit) ? uiTopCount++ : (uiSeekTopKLimit - 1);
					while (uiInsertPos > 0 &&
						(iPass1Final > aTopCandidates[uiInsertPos - 1].iPass1Score ||
						(iPass1Final == aTopCandidates[uiInsertPos - 1].iPass1Score && cnt < aTopCandidates[uiInsertPos - 1].sGridNo)))
					{
						aTopCandidates[uiInsertPos] = aTopCandidates[uiInsertPos - 1];
						uiInsertPos--;
					}
					aTopCandidates[uiInsertPos].sGridNo = cnt;
					aTopCandidates[uiInsertPos].bLevel = bLevel;
					aTopCandidates[uiInsertPos].iPass1Score = iPass1Final;
					aTopCandidates[uiInsertPos].iMinPathCost = iMinPathCost;
				}
			}
		}
	}

	// Ensure previously chosen multi-turn seek spot is always evaluated in Pass 2 if still valid & reachable
	BOOLEAN fPrevInTop64 = FALSE;
	if (fPrevCachedValid)
	{
		for (UINT32 uiCheck = 0; uiCheck < uiTopCount; uiCheck++)
		{
			if (aTopCandidates[uiCheck].sGridNo == sPrevCachedSpot && aTopCandidates[uiCheck].bLevel == bPrevCachedLevel)
			{
				fPrevInTop64 = TRUE;
				break;
			}
		}
		if (!fPrevInTop64)
		{
			aTopCandidates[uiTopCount].sGridNo = sPrevCachedSpot;
			aTopCandidates[uiTopCount].bLevel = bPrevCachedLevel;
			aTopCandidates[uiTopCount].iPass1Score = 0;
			aTopCandidates[uiTopCount].iMinPathCost = iPrevCachedMinPathCost;
			uiTopCount++;
		}
	}

	INT64 iSeekPass1Us = gfLogsEnabled ? (GetLocPerfUs() - iSeekPass1StartUs) : 0;
	INT64 iSeekPass2StartUs = gfLogsEnabled ? GetLocPerfUs() : 0;

	// Pass 2: exact 3D pre-filters + exact C2 danger/value-bounded EvaluateSeekPosition + bounded path cost on top-K only
	for (UINT32 uiCand = 0; uiCand < uiTopCount; uiCand++)
	{
		cnt = aTopCandidates[uiCand].sGridNo;
		bLevel = aTopCandidates[uiCand].bLevel;
		INT32 iMinPathCost = aTopCandidates[uiCand].iMinPathCost;

		// skip ground position if not in a room and has no cover and enemy can attack it (cheap relaxed-cover check before 3D EnemyCanAttackSpot)
		if (bLevel == 0 &&
			!InARoom(cnt) &&
			!AnyCoverAtSpot(pSoldier, cnt, FALSE, bLevel) &&
			!fHasImpairedOpp &&
			!HasRelaxedSeekCover(pSoldier, cnt, bLevel) &&
			EnemyCanAttackSpot(pSoldier, cnt, bLevel))
		{
			continue;
		}

		if (bLevel > 0 &&
			(RoofEdge(cnt) || EnemyCanAttackSpot(pSoldier, cnt, bLevel) && !SightCoverAtSpot(pSoldier, cnt, ANIM_PRONE, FALSE, TRUE, bLevel)))
		{
			continue;
		}

		uiSeekPass2Count++;
		BOOLEAN fPrunedByBound = FALSE;
		sValue = EvaluateSeekPositionBounded(pSoldier, cnt, bLevel, sBestValue, iMinPathCost, &fPrunedByBound);
		if (fPrunedByBound)
		{
			uiSeekPrunedCount++;
			continue;
		}

		if (sValue > 0 && sValue > sBestValue)
		{
			// Exact O(1) minimum-walk-AP lower-bound prune before running A* path estimation
			if (sValue * TACTICAL_RANGE / (TACTICAL_RANGE + iMinPathCost / 8) <= sBestValue)
			{
				uiSeekPrunedCount++;
				continue;
			}

			// check if position reachable (include post-climb roof distance), bounded to local search radius
			fClimbingNecessary = FALSE;
			sClimbGridNo = NOWHERE;
			uiSeekPathCount++;
			INT64 iPathCallStartUs = gfLogsEnabled ? GetLocPerfUs() : 0;
			gubNPCDistLimit = ubSeekPathDistLimit;
			iPathCost = EstimatePathCostToLocation(pSoldier, cnt, bLevel, TRUE, &fClimbingNecessary, &sClimbGridNo);
			gubNPCDistLimit = 0;
			if (gfLogsEnabled)
			{
				iSeekPathUs += (GetLocPerfUs() - iPathCallStartUs);
			}

			if (iPathCost > 0)
				sValue = sValue * TACTICAL_RANGE / (TACTICAL_RANGE + iPathCost / 8);
			else
				sValue = 0;

			if (sValue > sBestValue)
			{
				sBestValue = sValue;
				sBestSpot = cnt;
				bBestLevel = bLevel;

				if (fClimbingNecessary)
					sBestClimbGridno = sClimbGridNo;
				else
					sBestClimbGridno = NOWHERE;
			}
		}
	}
	INT64 iSeekPass2Us = gfLogsEnabled ? (GetLocPerfUs() - iSeekPass2StartUs) : 0;
	// sevenfm_AI: end

	INT32 sLoggedBestValue = (sBestSpot == sCurrentGridNo && bBestLevel == bCurrentLevel) ? sCurrentValue : sBestValue;
	if (gfLogsEnabled)
	{
		INT64 iSeekTotalUs = GetLocPerfUs() - iSeekStartUs;
		CHAR8 szPrevTag[64];
		szPrevTag[0] = '\0';
		if (!TileIsOutOfBounds(sPrevCachedSpot))
		{
			const CHAR8* szPrevStatus = "invalid";
			if (fPrevCachedValid)
			{
				BOOLEAN fPrevKept = (sBestSpot == sPrevCachedSpot && bBestLevel == bPrevCachedLevel) ? TRUE : FALSE;
				if (fPrevKept)
				{
					szPrevStatus = fPrevInTop64 ? "kept/top" : "kept/carry";
				}
				else
				{
					szPrevStatus = fPrevInTop64 ? "lost/top" : "lost/carry";
				}
			}
			sprintf(szPrevTag, " prev %d(%s)", sPrevCachedSpot, szPrevStatus);
		}
		DebugAI(AI_MSG_INFO, pSoldier, String("FindSeekPositionSpot end: best spot %d best level %d climb gridno %d value %d (current %d)%s [pass1 %u (%.1f ms) pass2 %u (%.1f ms) pruned %u paths %u reach %.1f ms path %.1f ms total %.1f ms]",
			sBestSpot, bBestLevel, sBestClimbGridno, sLoggedBestValue, sCurrentValue, szPrevTag,
			uiSeekPass1Count, (double)iSeekPass1Us / 1000.0,
			uiSeekPass2Count, (double)iSeekPass2Us / 1000.0,
			uiSeekPrunedCount, uiSeekPathCount,
			(double)iSeekReachUs / 1000.0, (double)iSeekPathUs / 1000.0, (double)iSeekTotalUs / 1000.0));
	}

	bSeekLevel = bBestLevel;
	sSeekClimbGridNo = sBestClimbGridno;

	INT32 iSeekPercentBetter = CalcSeekPercentBetter(sCurrentValue, sBestValue, sCurrentGridNo, bCurrentLevel, sBestSpot, bBestLevel);
	if (piPercentBetter)
	{
		*piPercentBetter = iSeekPercentBetter;
	}

	// sevenfm_AI: store computed seek position for real-time reuse and same-turn Black AI resume/cover preference
	StoreSeekPositionCache(pSoldier, sClosestOpponent, FALSE, sBestSpot, bSeekLevel, sSeekClimbGridNo, iSeekPercentBetter);

	return sBestSpot;
}

// find spot with cover, max dist from opponents
INT32 FindRetreatSpot(SOLDIERTYPE *pSoldier)
{
	INT32	sGridNo;
	INT32	sBestSpot = NOWHERE;
	INT32	iSearchRange = MAX_TILES_MOVE_TURN;
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT16	usMovementMode;
	INT32	iRoamRange, iDistFromOrigin, sOrigin;
	//BOOLEAN	fClimbingNecessary;
	//INT32	sClimbGridNo;
	UINT8	ubReserveAP;
	INT8	bAction = AI_ACTION_TAKE_COVER;
	INT32	sClosestOpponent;
	INT16	sDistance, sClosestDistance;

	if( !pSoldier )
	{
		return NOWHERE;
	}

	if (!AllowComplexAI(pSoldier))
	{
		iSearchRange /= 2;
	}

	sClosestOpponent = ClosestKnownOpponent(pSoldier, NULL, NULL);
	if( TileIsOutOfBounds(sClosestOpponent) )
	{
		// no one to hide from
		return NOWHERE;
	}

	sClosestDistance = PythSpacesAway(pSoldier->sGridNo, sClosestOpponent);
	
	//ubReserveAP = GetAPsCrouch(pSoldier, TRUE) + GetAPsProne(pSoldier, TRUE) + APBPConstants[AP_CHANGE_FACING];
	ubReserveAP = GetAPsCrouch(pSoldier, TRUE) + APBPConstants[AP_CHANGE_FACING];
	
	if( pSoldier->bActionPoints <= ubReserveAP )
	{
		return NOWHERE;
	}

	iRoamRange = RoamingRange(pSoldier,&sOrigin);

	// sevenfm_AI: reuse CalcGridSearchBounds + BuildPathReachableGrid and honor ubReserveAP for crouch/facing
	usMovementMode = DetermineMovementMode( pSoldier, bAction );
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);
	BuildPathReachableGrid(pSoldier, iSearchRange, usMovementMode, pSoldier->bActionPoints - ubReserveAP);

	BOOLEAN fOrigInLight = InLightAtNight( pSoldier->sGridNo, pSoldier->pathing.bLevel );
	UINT8 ubCurrentDanger = SpotDangerLevel(pSoldier, pSoldier->sGridNo, pSoldier->pathing.bLevel);

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);

			if ( !(sGridNo >=0 && sGridNo < WORLD_MAX) )
			{
				continue;
			}

			if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}

			if ( sGridNo == pSoldier->pathing.sBlackList )
			{
				continue;
			}

			// check roaming range
			if( iRoamRange < MAX_ROAMING_RANGE && !TileIsOutOfBounds(sOrigin) )
			{
				iDistFromOrigin = SpacesAway(sOrigin, sGridNo);
				if( iDistFromOrigin > iRoamRange )
				{
					continue;
				}
			}

			// sevenfm_AI: reject tiles that cannot improve retreat distance before expensive danger/cover checks
			sDistance = PythSpacesAway(sGridNo, sClosestOpponent);
			if (sDistance < DAY_VISION_RANGE / 2 || sDistance <= sClosestDistance)
			{
				continue;
			}

			// exclude locations with tear/mustard gas (at this point, smoke is cool!)
			if ( InGas( pSoldier, sGridNo ) )
			{
				continue;
			}

			// skip lighted spots
			if ( InLightAtNight( sGridNo, pSoldier->pathing.bLevel) && !fOrigInLight )
				continue;

			// skip deep water
			if( DeepWater( sGridNo, pSoldier->pathing.bLevel ) )
			{
				continue;
			}

			// skip water
			if( Water( sGridNo, pSoldier->pathing.bLevel ) )
			{
				continue;
			}

			// avoid locations near fresh corpses
			if( CorpseWarning(pSoldier, sGridNo, pSoldier->pathing.bLevel) )
			{
				continue;
			}

			if (NumberOfTeamMatesAdjacent(pSoldier, sGridNo) > 1)
			{
				continue;
			}

			if (!LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, NOWATER, 0))
			{
				continue;		// skip on to the next potential grid
			}

			if (SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel) > ubCurrentDanger)
			{
				continue;
			}

			// skip if this spot has no cover nearby
			if (!FindObstacleNearSpot(sGridNo, pSoldier->pathing.bLevel))
			{
				continue;
			}

			if (!AnyCoverAtSpot(pSoldier, sGridNo))
			{
				continue;
			}

			// skip if spot under attack
			if (AICheckUnderAttack(pSoldier, sGridNo, FALSE))
			{
				continue;
			}

			sBestSpot = sGridNo;
			sClosestDistance = sDistance;
		}
	}

	return( sBestSpot );
}

// find safe spot with cover around, without fresh corpse nearby
INT32 FindSafeMedicSpot(SOLDIERTYPE *pSoldier)
{
	INT32	sGridNo;
	INT32	sBestSpot = NOWHERE;
	INT32	iSearchRange = TACTICAL_RANGE / 4;
	INT16	sMaxLeft, sMaxRight, sMaxUp, sMaxDown, sXOffset, sYOffset;
	INT16	usMovementMode;
	INT32	iRoamRange, iDistFromOrigin, sOrigin;
	INT8	bAction = AI_ACTION_TAKE_COVER;
	INT32	sClosestOpponent;
	//INT8	bTrueReverse;
	INT32	sPathCost;
	INT32	sBestPathCost = 0;
	INT16	sAPBudget;

	if (!pSoldier)
	{
		return NOWHERE;
	}

	sClosestOpponent = ClosestKnownOpponent(pSoldier, NULL, NULL);
	if (TileIsOutOfBounds(sClosestOpponent))
	{
		// no one to hide from
		return NOWHERE;
	}

	iRoamRange = RoamingRange(pSoldier, &sOrigin);
	usMovementMode = DetermineMovementMode(pSoldier, bAction);

	// sevenfm_AI: reuse CalcGridSearchBounds (fixes MAXROW vertical bounds on non-square maps)
	CalcGridSearchBounds(pSoldier->sGridNo, iSearchRange, &sMaxLeft, &sMaxRight, &sMaxUp, &sMaxDown);

	sAPBudget = APBPConstants[AP_MAXIMUM];
	if (pSoldier->IsDragging())
		sAPBudget = (INT16)(sAPBudget * gItemSettings.fDragAPCostModifier);

	// set AP limit
	/*gubNPCAPBudget = APBPConstants[AP_MAXIMUM];
	// set the distance limit of the square region
	gubNPCDistLimit = (UINT8)iSearchRange;	

	// reset the "reachable" flags in the region we're looking at
	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);
			if (!(sGridNo >= 0 && sGridNo < WORLD_MAX))
			{
				continue;
			}

			gpWorldLevelData[sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);
		}
	}*/
	
	/*bTrueReverse = pSoldier->bReverse;
	pSoldier->bReverse = TRUE;	
	FindBestPath(pSoldier, GRIDSIZE, pSoldier->pathing.bLevel, usMovementMode, COPYREACHABLE, 0);
	pSoldier->bReverse = bTrueReverse;*/

	// Turn off the "reachable" flag for his current location
	// so we don't consider it
	//gpWorldLevelData[pSoldier->sGridNo].usFlags &= ~(MAPELEMENT_REACHABLE);

	for (sYOffset = -sMaxUp; sYOffset <= sMaxDown; sYOffset++)
	{
		for (sXOffset = -sMaxLeft; sXOffset <= sMaxRight; sXOffset++)
		{
			// calculate the next potential gridno
			sGridNo = pSoldier->sGridNo + sXOffset + (MAXCOL * sYOffset);

			if (TileIsOutOfBounds(sGridNo))
			{
				continue;
			}

			/*if (!(gpWorldLevelData[sGridNo].usFlags & MAPELEMENT_REACHABLE))
			{
				continue;
			}*/

			if (sGridNo == pSoldier->pathing.sBlackList)
			{
				continue;
			}

			// check roaming range
			if (iRoamRange < MAX_ROAMING_RANGE && !TileIsOutOfBounds(sOrigin))
			{
				iDistFromOrigin = SpacesAway(sOrigin, sGridNo);
				if (iDistFromOrigin > iRoamRange)
				{
					continue;
				}
			}

			// skip if too close to enemy before expensive legality/enemy/cover checks
			if (PythSpacesAway(sGridNo, sClosestOpponent) < (INT16)(TACTICAL_RANGE / 2))
			{
				continue;
			}

			if (!LegalNPCDestination(pSoldier, sGridNo, pSoldier->pathing.bLevel, IGNORE_PATH, NOWATER, 0))
			{
				continue;		// skip on to the next potential grid
			}

			// skip if there are known enemies nearby
			// sevenfm_AI: early-exit query
			if (AIQuery::HasPublicKnownEnemies(pSoldier, sGridNo, TACTICAL_RANGE / 2))
			{
				continue;
			}

			if (SpotDangerLevel(pSoldier, sGridNo, pSoldier->pathing.bLevel) > 0)
			{
				continue;
			}

			// skip if this spot has no sight cover from enemy
			if(!SafeMedicSpot(pSoldier, sGridNo))
			{
				continue;
			}

			sPathCost = PlotPath(pSoldier, sGridNo, FALSE, FALSE, FALSE, usMovementMode, pSoldier->bStealthMode, TRUE, sAPBudget);

			// check if spot is reachable
			if (sPathCost == 0 || sPathCost > sAPBudget)
			{
				continue;
			}

			// remember closest reachable spot
			if (sBestSpot == NOWHERE || sPathCost < sBestPathCost)
			{
				sBestPathCost = sPathCost;
				sBestSpot = sGridNo;
			}
		}
	}

	//gubNPCAPBudget = 0;
	//gubNPCDistLimit = 0;

	return sBestSpot;
}