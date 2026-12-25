#ifndef DECIDE_ACTION_BASE_H
#define DECIDE_ACTION_BASE_H

#include "ai.h"
#include "AIInternals.h"

// sevenfm_AI: base classes providing shared per-decision assessment context and
// unified cross-state helpers for Green, Yellow, Red, and Black combat AI.

class LegacyDecideBase
{
protected:
	explicit LegacyDecideBase( SOLDIERTYPE *pSoldier );

	// Resets per-decision transient soldier flags and checks AP/unconscious guard.
	// Returns FALSE if the soldier cannot act (caller should return AI_ACTION_NONE).
	BOOLEAN InitCommonState();

	// Populates m_bInWater, m_bInDeepWater, m_bInGas for Green/Yellow states.
	void InitPeaceEnvironment();

	// Shared cross-state helpers (only read fields initialized by InitCommonState / InitPeaceEnvironment)
	void HandleGasMaskEquipAndRemove( BOOLEAN fCheckHasGasMask );
	INT8 TryTurnOffFlashlight( BOOLEAN fCheckCondition );
	INT8 TryDropScubaFins();
	INT8 TryStopDragging();
	INT8 TryStopFocusing();
	INT8 TryDrinkCanteen( BOOLEAN fRequireSafeOrLowBreath, BOOLEAN fSafeSpot );
	INT8 TryWaitIfBeingBandaged();
	INT8 TryFocusScanArea();
	INT8 TrySeekFriendInTrouble( BOOLEAN fUsePythDistance, BOOLEAN fCivilianOrMilitiaPause );
	INT8 TryNamedNPCScheduleOrAction( BOOLEAN fCheckScheduleAndCooldown, BOOLEAN *pfHandled );
	INT8 TryLeaveWaterGasOrBombPeace();
	INT8 TryEnemyPeaceSkillsCorpsesBombsMedics( BOOLEAN fIsYellow );

	SOLDIERTYPE *m_pSoldier;
	INT8 m_bInWater;
	INT8 m_bInDeepWater;
	INT8 m_bInGas;
	INT32 m_sSmokeSpot;
	INT8 m_bSmokeLevel;

#ifdef _DEBUG
	BOOLEAN m_fEnvInitialized;
#endif
};

class LegacyDecideCombatBase : protected LegacyDecideBase
{
protected:
	explicit LegacyDecideCombatBase( SOLDIERTYPE *pSoldier );

	// Populates water/deep-water/gas/gas-spot flags and handles Tixa/in-gas/smoke/remove gas mask logic.
	void InitCombatWaterGasAndMask();

	// Shared Red/Black combat helpers
	void PossiblyUpdateTeamKnowledge();
	INT8 TryStopCowering();
	INT8 TryStopGivingAid();
	void TryCreateScubaFins();
	INT8 TryTraitSkills();
	void CheckStopRetreating();
	INT8 TryExecuteRetreatMove( INT32 sThreatGridNo, INT8 bThreatLevel );
	INT8 TryExecutePreparedThrow( const ATTACKTYPE &bestThrow, BOOLEAN fCheckDelayedGrenade );
	INT8 TryExecuteSpecialGrenadeToss();
	INT8 TryExecuteRadioRedAlertChance( BOOLEAN fInCombatHalfChance );
	// sevenfm_AI: shared [Tactical AI] SEEK_BEST_POSITION eligibility check for Red and Black AI
	BOOLEAN AllowSeekBestPosition() const;

	UINT8 m_ubCanMove;
	INT8 m_bInGasSpot;
	BOOLEAN m_fSectorAttack;
	BOOLEAN m_fDangerousSpot;
	BOOLEAN m_fSafeSpot;
	BOOLEAN m_fProneSightCover;
	BOOLEAN m_fAnyCover;

	INT32 m_sClosestOpponent;
	INT32 m_sClosestPossiblySeenOpponent;
	INT32 m_sClosestSeekSpot;
	INT8 m_bClosestSeekLevel;

	UINT8 m_ubThreatID;
	INT32 m_sThreatSpot;
	INT8 m_bThreatLevel;

	UINT8 m_ubSeekType;
	BOOLEAN m_fSeekClimb;

	ATTACKTYPE m_BestShot;
	ATTACKTYPE m_BestThrow;

#ifdef _DEBUG
	BOOLEAN m_fCombatAssessed;
#endif
};

#endif
