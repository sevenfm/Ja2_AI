#ifndef NCTH_H
#define NCTH_H

#include "types.h"

class OBJECTTYPE;
class SOLDIERTYPE;

// NCTH debug/tooltip telemetry globals (populated on each NCTH calculation)
extern BOOLEAN gfNCTHCantSeeTarget;
extern BOOLEAN gfNCTHSightBlocked;
extern BOOLEAN gfNCTHAssistedShot;
extern INT32 giNCTHSightRange;
extern INT32 giNCTHEffSightRange;
extern INT16 gsNCTHDistVis;
extern INT16 gsNCTHDistVisNoScope;

extern BOOLEAN gfLogCTH;

// Scoped per-shot calculator for the New Chance-To-Hit (NCTH) gun system.
class NCTHCalculator
{
public:
	NCTHCalculator(SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sAimTime, UINT8 ubAimPos);

	UINT32 Calculate();

private:
	void ResetDebugGlobals();
	void InitContext();
	void CalcSightAndScope();
	BOOLEAN CalcBaseCTH();
	void CalcAimCTH();
	UINT32 CalcFinalClamp();

	// Base CTH phase helpers
	FLOAT CalcBaseAttributeBonus() const;
	FLOAT CalcBaseEffectBonus() const;
	FLOAT CalcBaseWeaponBonus() const;
	FLOAT CalcBaseSpecialBonus() const;
	FLOAT CalcBaseTargetBonus() const;

	// Aim CTH phase helpers
	FLOAT CalcAimAttributeBonus() const;
	FLOAT CalcAimTraitBonus(FLOAT fAimCap, FLOAT fDifference, UINT32 uiBestScopeRange) const;
	FLOAT CalcAimEffectBonus() const;
	FLOAT CalcAimWeaponBonus() const;
	FLOAT CalcAimSpecialBonus() const;
	FLOAT CalcAimTargetBonus() const;
	FLOAT CalcAimTargetMovementModifier() const;
	FLOAT CalcAimEmptyTileObstacleAndScopeModifier(UINT32 uiBestScopeRange) const;

	// Shot inputs
	SOLDIERTYPE *m_pSoldier;
	INT32 m_sGridNo;
	INT16 m_sAimTime;
	UINT8 m_ubAimPos;

	// Shot context (populated in InitContext)
	OBJECTTYPE *m_pInHand;
	OBJECTTYPE *m_pWeapon;
	UINT16 m_usInHand;
	UINT16 m_usEffRange;
	SOLDIERTYPE *m_pTarget;
	UINT8 m_ubTargetID;
	UINT8 m_ubStance;
	INT8 m_bLightLevel;
	INT32 m_iRange;
	FLOAT m_d2DDistance;
	INT32 m_iCloseRange;
	BOOLEAN m_fAltFireMode;
	BOOLEAN m_fFlame;
	UINT8 m_ubLaserType;
	BOOLEAN m_fLaserSight;
	INT16 m_sLaserBonus;

	// Sight and scope state (populated in CalcSightAndScope)
	INT32 m_iSightRange;
	INT32 m_iEffSightRange;
	INT16 m_sDistVis;
	BOOLEAN m_fSightBlocked;
	BOOLEAN m_fCantSeeTarget;
	BOOLEAN m_fAssistedShot;
	FLOAT m_fScopeMagFactor;
	FLOAT m_fRangeModifier;

	// Cross-phase derived state
	BOOLEAN m_fSpotter;
	INT16 m_sSpotterBonus;
	FLOAT m_fGunDifficulty;
	FLOAT m_fBaseChance;
	FLOAT m_fFinalChance;
};

#endif
