#ifndef OCTH_H
#define OCTH_H

#include "types.h"

class OBJECTTYPE;
class SOLDIERTYPE;

// OCTH debug/tooltip telemetry globals (populated on each OCTH calculation)
extern INT16 gsOCTHBaseCTH;
extern INT16 gsOCTHEffectiveMarksmanship;
extern INT16 gsOCTHMoraleBonus;
extern INT16 gsOCTHFatiguePenalty;
extern INT16 gsOCTHGunStatus;
extern INT16 gsOCTHGunCondition;
extern INT16 gsOCTHDirectionalPenalty;
extern INT16 gsOCTHAnimationPenalty;
extern INT16 gsOCTHTargetDodgePenalty;
extern INT16 gsOCTHTraitBonus;
extern INT16 gsOCTHBackgroundBonus;
extern INT16 gsOCTHStanceBonus;
extern INT16 gsOCTHOneHandBonus;
extern INT16 gsOCTHAutofirePenalty;
extern INT16 gsOCTHPercentMovementPenalty;
extern INT16 gsOCTHBeyondSightPenalty;
extern INT16 gsOCTHOverheatingPenalty;
extern INT16 gsOCTHMaxRangePenalty;
extern INT16 gsOCTHGassedPenalty;
extern INT16 gsOCTHGettingAidPenalty;
extern INT16 gsOCTHInjuryPenalty;
extern INT16 gsOCTHBreathPenalty;
extern INT16 gsOCTHAimTimeBonus;
extern INT16 gsOCTHAimBonus;
extern INT16 gsOCTHAimGearBonus;
extern INT16 gsOCTHMaxAimBonus;
extern INT16 gsOCTHMaxWeaponAim;
extern INT16 gsOCTHMaxShooterAim;
extern INT16 gsOCTHSpotterBonus;
extern INT16 gsOCTHLongRangePenalty;
extern INT16 gsOCTHWeaponRangePenalty;
extern INT16 gsOCTHSameSpotBonus;
extern INT16 gsOCTHFocusBonus;
extern INT16 gsOCTHBloodlustBonus;
extern INT16 gsOCTHWeaponLongRangePenalty;
extern INT16 gsOCTHVisualRangePenalty;
extern INT16 gsOCTHScopeTooClosePenalty;
extern INT16 gsOCTHBodyPartPenalty;
extern INT16 gsOCTHTargetStancePenalty;
extern INT16 gsOCTHHeightDiffPenalty;
extern INT16 gsOCTHScopeStabilityPenalty;
extern INT16 gsOCTHMinRangeForAimBonus;
extern INT16 gsOCTHEquipmentToHit;
extern INT16 gsOCTHWeaponToHit;
extern INT16 gsOCTHCoweringPenalty;
extern INT16 gSOCTHEffSightRange;
extern FLOAT gSOCTHEffRangeMod;
extern INT16 gsOCTHSightRange;
extern INT16 gsOCTHVisualDistance;
extern INT16 gsOCTHVisualBonus;
extern INT16 gsOCTHShootDistance;
extern INT16 gsOCTHWeaponRange;
extern INT16 gsOCTHWeightPenalty;
extern INT16 gsOCTHAutoStrengthPenalty;
extern INT16 gsOCTHBaseSkillPenalty;
extern INT16 gsOCTHAimSkillPenalty;

extern INT16 gsOCTHAccuracy;
extern INT16 gsOCTHAccuracyBonus;
extern INT16 gsOCTHEffRange;
extern INT16 gsOCTHMaxChance;
extern INT16 gsOCTHRawChance;
extern INT16 gsOCTHChance;

extern BOOLEAN gfOCTHCantSeeTarget;
extern BOOLEAN gfOCTHSightBlocked;
extern BOOLEAN gfOCTHAssistedShot;
extern UINT8 gubOCTHTarget;
extern FLOAT giOCTHScopeMagFactor;
extern FLOAT giOCTHScopeVisualFactor;

extern INT16 gsOCTHTotalAutoPenalty;

// Scoped per-shot calculator for the Old Chance-To-Hit (OCTH) gun system.
class OCTHCalculator
{
public:
	OCTHCalculator(SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sAimTime, UINT8 ubAimPos);

	UINT32 Calculate();

private:
	void ResetDebugGlobals();
	void InitContext();
	void CalcSightAndScope();
	void CalcBaseMarksmanshipAndCTH();
	void CalcRangeAndFocusModifiers();
	void CalcVisualRangeAndScopeClosePenalty();
	void CalcBodyPartStanceAndHeightModifiers();
	void CalcTargetMovementAndDodgeModifiers();
	void CalcTraitsStanceAndOneHandModifiers();
	void CalcBurstAndAutofirePenalty();
	void CalcAimBonus();
	void CalcAIDifficultyAndClassModifiers();
	void CalcSituationalAndEquipmentModifiers();
	void CalcSuppressionModifiers();
	void CalcScopeStabilityWeightAndMovementScalers();
	void CalcFinalCapsAndClamp();

	UINT8 CalcAltHoldingPenalty(UINT8 ubBasePenalty) const;

	// Shot inputs
	SOLDIERTYPE *m_pSoldier;
	INT32 m_sGridNo;
	INT16 m_sAimTime;
	UINT8 m_ubAimPos;

	// Shot context (populated in InitContext)
	SOLDIERTYPE *m_pTarget;
	OBJECTTYPE *m_pWeapon;
	UINT16 m_usInHand;
	UINT16 m_usItemUsed;
	UINT8 m_ubTargetID;
	UINT8 m_ubLightLevel;
	UINT8 m_ubStance;
	INT8 m_bExpLevel;
	INT16 m_sGunCondition;
	INT16 m_sGunStatus;
	INT16 m_sMinRangeForAimBonus;
	INT32 m_iRange;
	INT32 m_iCloseRange;
	INT32 m_iLongRange;
	UINT16 m_usNormalRange;
	FLOAT m_dTilePenalty;
	BOOLEAN m_fTracer;
	BOOLEAN m_fFlame;
	UINT8 m_ubTracerCount;
	BOOLEAN m_fLaserSight;
	BOOLEAN m_fAltFireMode;
	BOOLEAN m_fHipFiringMode;
	BOOLEAN m_fFastShotPistolMode;

	// Sight, scope, and weapon properties (populated in CalcSightAndScope)
	INT32 m_iSightRange;
	INT32 m_iEffSightRange;
	INT16 m_sDistVis;
	INT32 m_iMaxRange;
	FLOAT m_dScopeMagFactor;
	INT8 m_bAccuracy;
	INT32 m_iAccuracyModifier;
	FLOAT m_dOverheating;
	UINT8 m_ubGunDifficulty;
	BOOLEAN m_fSightBlocked;
	BOOLEAN m_fCantSeeTarget;
	BOOLEAN m_fAssistedShot;

	// Cross-phase derived state
	UINT8 m_ubNumSkillTraits;
	UINT8 m_ubSoldierSkill;
	BOOLEAN m_fSpotter;
	INT32 m_iLastPenalty;
	INT32 m_iChance;
};

#endif
