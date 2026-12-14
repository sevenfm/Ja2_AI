#ifdef PRECOMPILEDHEADERS
	#include "Tactical All.h"
#else
	#include "sgp.h"
	#include "OCTH.h"
	#include "Overhead.h"
	#include "Weapons.h"
	#include "Animation Control.h"
	#include "Isometric Utils.h"
	#include "WorldMan.h"
	#include "math.h"
	#include "AI.h"
	#include "LOS.h"
	#include "opplist.h"
	#include "Campaign.h"
	#include "Items.h"
	#include "Soldier Profile.h"
	#include "SkillCheck.h"
	#include "Morale.h"
	#include "GameSettings.h"
	#include "Debug Control.h"
	#include "Soldier macros.h"
	#include "Lighting.h"
	#include "Soldier Functions.h"
	#include "Campaign Types.h"
	#include "XML.h"
#endif

#define MIN_TANK_RANGE 120 // range at which tank starts really having trouble aiming

INT16 gsOCTHBaseCTH;
INT16 gsOCTHEffectiveMarksmanship;
INT16 gsOCTHMoraleBonus;
INT16 gsOCTHFatiguePenalty;
INT16 gsOCTHGunStatus;
INT16 gsOCTHGunCondition;
INT16 gsOCTHDirectionalPenalty;
INT16 gsOCTHAnimationPenalty;
INT16 gsOCTHTargetDodgePenalty;
INT16 gsOCTHTraitBonus;
INT16 gsOCTHBackgroundBonus;
INT16 gsOCTHStanceBonus;
INT16 gsOCTHOneHandBonus;
INT16 gsOCTHAutofirePenalty;
INT16 gsOCTHPercentMovementPenalty;
INT16 gsOCTHBeyondSightPenalty;
INT16 gsOCTHOverheatingPenalty;
INT16 gsOCTHMaxRangePenalty;
INT16 gsOCTHGassedPenalty;
INT16 gsOCTHGettingAidPenalty;
INT16 gsOCTHInjuryPenalty;
INT16 gsOCTHBreathPenalty;
INT16 gsOCTHAimTimeBonus;
INT16 gsOCTHAimBonus;
INT16 gsOCTHAimGearBonus;
INT16 gsOCTHMaxAimBonus;
INT16 gsOCTHMaxWeaponAim;
INT16 gsOCTHMaxShooterAim;
INT16 gsOCTHSpotterBonus;
INT16 gsOCTHLongRangePenalty;
INT16 gsOCTHWeaponRangePenalty;
INT16 gsOCTHSameSpotBonus;
INT16 gsOCTHFocusBonus;
INT16 gsOCTHBloodlustBonus;
INT16 gsOCTHWeaponLongRangePenalty;
INT16 gsOCTHVisualRangePenalty;
INT16 gsOCTHScopeTooClosePenalty;
INT16 gsOCTHBodyPartPenalty;
INT16 gsOCTHTargetStancePenalty;
INT16 gsOCTHHeightDiffPenalty;
INT16 gsOCTHScopeStabilityPenalty;
INT16 gsOCTHMinRangeForAimBonus;
INT16 gsOCTHEquipmentToHit;
INT16 gsOCTHWeaponToHit;
INT16 gsOCTHCoweringPenalty;
INT16 gSOCTHEffSightRange;
FLOAT gSOCTHEffRangeMod;
INT16 gsOCTHSightRange;
INT16 gsOCTHVisualDistance;
INT16 gsOCTHVisualBonus;
INT16 gsOCTHShootDistance;
INT16 gsOCTHWeaponRange;
INT16 gsOCTHWeightPenalty;
INT16 gsOCTHAutoStrengthPenalty;
INT16 gsOCTHBaseSkillPenalty;
INT16 gsOCTHAimSkillPenalty;

INT16 gsOCTHAccuracy;
INT16 gsOCTHAccuracyBonus;
INT16 gsOCTHEffRange;
INT16 gsOCTHMaxChance;
INT16 gsOCTHRawChance;
INT16 gsOCTHChance;

BOOLEAN gfOCTHCantSeeTarget;
BOOLEAN gfOCTHSightBlocked;
BOOLEAN gfOCTHAssistedShot;
UINT8 gubOCTHTarget;
FLOAT giOCTHScopeMagFactor;
FLOAT giOCTHScopeVisualFactor;

INT16 gsOCTHTotalAutoPenalty = 0;

OCTHCalculator::OCTHCalculator(SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sAimTime, UINT8 ubAimPos)
	: m_pSoldier(pSoldier)
	, m_sGridNo(sGridNo)
	, m_sAimTime(sAimTime)
	, m_ubAimPos(ubAimPos)
	, m_pTarget(NULL)
	, m_pWeapon(NULL)
	, m_usInHand(0)
	, m_usItemUsed(0)
	, m_ubTargetID(NOBODY)
	, m_ubLightLevel(0)
	, m_ubStance(ANIM_STAND)
	, m_bExpLevel(0)
	, m_sGunCondition(0)
	, m_sGunStatus(0)
	, m_sMinRangeForAimBonus(0)
	, m_iRange(0)
	, m_iCloseRange(CELL_X_SIZE * TACTICAL_RANGE / 2)
	, m_iLongRange(CELL_X_SIZE * TACTICAL_RANGE)
	, m_usNormalRange(gGameExternalOptions.usNormalRange)
	, m_dTilePenalty(gGameExternalOptions.dBaseTilePenalty)
	, m_fTracer(FALSE)
	, m_fFlame(FALSE)
	, m_ubTracerCount(7)
	, m_fLaserSight(FALSE)
	, m_fAltFireMode(FALSE)
	, m_fHipFiringMode(FALSE)
	, m_fFastShotPistolMode(FALSE)
	, m_iSightRange(0)
	, m_iEffSightRange(0)
	, m_sDistVis(0)
	, m_iMaxRange(0)
	, m_dScopeMagFactor(1.0f)
	, m_bAccuracy(0)
	, m_iAccuracyModifier(0)
	, m_dOverheating(0.0f)
	, m_ubGunDifficulty(0)
	, m_fSightBlocked(FALSE)
	, m_fCantSeeTarget(FALSE)
	, m_fAssistedShot(FALSE)
	, m_ubNumSkillTraits(0)
	, m_ubSoldierSkill(0)
	, m_fSpotter(FALSE)
	, m_iLastPenalty(0)
	, m_iChance(0)
{
}

UINT32 OCTHCalculator::Calculate()
{
	Assert(m_pSoldier);

	ResetDebugGlobals();

	m_bExpLevel = EffectiveExpLevel(m_pSoldier, TRUE);

	// sevenfm: blind soldiers always have minimum CTH
	if (m_pSoldier->stats.bMarksmanship == 0 || m_pSoldier->bBlindedCounter > 0)
	{
		return gGameExternalOptions.ubMinimumCTH;
	}

	InitContext();
	CalcSightAndScope();
	CalcBaseMarksmanshipAndCTH();
	CalcRangeAndFocusModifiers();
	CalcVisualRangeAndScopeClosePenalty();
	CalcBodyPartStanceAndHeightModifiers();
	CalcTargetMovementAndDodgeModifiers();
	CalcTraitsStanceAndOneHandModifiers();
	CalcBurstAndAutofirePenalty();
	CalcAimBonus();
	CalcAIDifficultyAndClassModifiers();
	CalcSituationalAndEquipmentModifiers();
	CalcSuppressionModifiers();
	CalcScopeStabilityWeightAndMovementScalers();
	CalcFinalCapsAndClamp();

	return m_iChance;
}

void OCTHCalculator::ResetDebugGlobals()
{
	gsOCTHBaseCTH = 0;
	gsOCTHEffectiveMarksmanship = 0;
	gsOCTHMoraleBonus = 0;
	gsOCTHFatiguePenalty = 0;
	gsOCTHGunStatus = 0;
	gsOCTHGunCondition = 0;
	gsOCTHDirectionalPenalty = 0;
	gsOCTHAnimationPenalty = 0;
	gsOCTHTargetDodgePenalty = 0;
	gsOCTHTraitBonus = 0;
	gsOCTHBackgroundBonus = 0;
	gsOCTHStanceBonus = 0;
	gsOCTHOneHandBonus = 0;
	gsOCTHAutofirePenalty = 0;
	gsOCTHPercentMovementPenalty = 0;
	gsOCTHBeyondSightPenalty = 0;
	gsOCTHOverheatingPenalty = 0;
	gsOCTHMaxRangePenalty = 0;
	gsOCTHGassedPenalty = 0;
	gsOCTHGettingAidPenalty = 0;
	gsOCTHInjuryPenalty = 0;
	gsOCTHBreathPenalty = 0;
	gsOCTHAimTimeBonus = 0;
	gsOCTHAimBonus = 0;
	gsOCTHAimGearBonus = 0;
	gsOCTHMaxAimBonus = 0;
	gsOCTHMaxWeaponAim = 0;
	gsOCTHMaxShooterAim = 0;
	gsOCTHSpotterBonus = 0;
	gsOCTHLongRangePenalty = 0;
	gsOCTHWeaponRangePenalty = 0;
	gsOCTHWeaponLongRangePenalty = 0;
	gsOCTHSameSpotBonus = 0;
	gsOCTHBloodlustBonus = 0;
	gsOCTHVisualRangePenalty = 0;
	gsOCTHScopeTooClosePenalty = 0;
	gsOCTHBodyPartPenalty = 0;
	gsOCTHTargetStancePenalty = 0;
	gsOCTHHeightDiffPenalty = 0;
	gsOCTHScopeStabilityPenalty = 0;
	gsOCTHMinRangeForAimBonus = 0;
	gsOCTHEquipmentToHit = 0;
	gsOCTHWeaponToHit = 0;
	gsOCTHCoweringPenalty = 0;
	gSOCTHEffSightRange = 0;
	gSOCTHEffRangeMod = 0;
	gsOCTHSightRange = 0;
	gsOCTHVisualDistance = 0;
	gsOCTHVisualBonus = 0;
	gsOCTHShootDistance = 0;
	gsOCTHWeaponRange = 0;
	gsOCTHWeightPenalty = 0;
	gsOCTHAutoStrengthPenalty = 0;
	gsOCTHBaseSkillPenalty = 0;
	gsOCTHAimSkillPenalty = 0;

	gsOCTHAccuracy = 0;
	gsOCTHAccuracyBonus = 0;
	gsOCTHEffRange = 0;
	gsOCTHMaxChance = 0;
	gsOCTHRawChance = 0;
	gsOCTHChance = 0;

	gfOCTHCantSeeTarget = FALSE;
	gfOCTHSightBlocked = FALSE;
	gfOCTHAssistedShot = FALSE;

	gubOCTHTarget = NOBODY;
	giOCTHScopeMagFactor = 1.0f;
	giOCTHScopeVisualFactor = 1.0f;

	gsOCTHTotalAutoPenalty = 0;
}

void OCTHCalculator::InitContext()
{
	// Flugente: check for underbarrel weapons and use that object if necessary
	m_pWeapon = m_pSoldier->GetUsedWeapon(&(m_pSoldier->inv[m_pSoldier->ubAttackingHand]));
	Assert(m_pWeapon);
	m_usItemUsed = m_pSoldier->GetUsedWeaponNumber(&(m_pSoldier->inv[m_pSoldier->ubAttackingHand]));
	m_sMinRangeForAimBonus = GetMinRangeForAimBonus(m_pSoldier, m_pWeapon);
	gsOCTHMinRangeForAimBonus = m_sMinRangeForAimBonus;

	m_pTarget = SimpleFindSoldier(m_sGridNo, m_pSoldier->bTargetLevel);
	m_sGunCondition = WEAPON_STATUS_MOD((*m_pWeapon)[0]->data.gun.bGunStatus);
	m_sGunStatus = (*m_pWeapon)[0]->data.gun.bGunStatus;
	m_usInHand = m_pSoldier->usAttackingWeapon;
	m_ubTargetID = WhoIsThere2(m_sGridNo, m_pSoldier->bTargetLevel);
	m_ubLightLevel = LightTrueLevel(m_sGridNo, m_pSoldier->bTargetLevel);

	m_ubStance = gAnimControl[m_pSoldier->usAnimState].ubEndHeight;

	if (AmmoTypes[(*m_pWeapon)[0]->data.gun.ubGunAmmoType].tracerEffect == 1)
		m_fTracer = TRUE;

	if (m_usItemUsed == FLAMETHROWER ||
		(AmmoTypes[(*m_pWeapon)[0]->data.gun.ubGunAmmoType].ammoflag & AMMOFLAG_FLAME))
		m_fFlame = TRUE;

	m_ubTracerCount = 7;
	if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AUTO_WEAPONS_NT))
	{
		m_ubTracerCount -= NUM_SKILL_TRAITS(m_pSoldier, AUTO_WEAPONS_NT);
	}

	// Flugente: new feature: if the next tile in our sight direction has a height so that we could rest our weapon on it, we do that, thereby gaining the prone boni instead. This includes bipods
	if (gGameExternalOptions.fWeaponResting && m_pSoldier->IsWeaponMounted())
		m_ubStance = ANIM_PRONE;

	gsOCTHGunStatus = m_sGunStatus;
	gsOCTHGunCondition = m_sGunCondition;

	// Assign range variables -- all range values are in units (10 units = 1 tile)
	m_iRange = GetRangeInCellCoordsFromGridNoDiff(m_pSoldier->sGridNo, m_sGridNo);
	gsOCTHShootDistance = m_iRange;

	UINT8 ubLaserType;
	INT16 sFullLaserBonus;
	INT16 sLaserBonus = LaserBonus(m_pSoldier, m_pWeapon, m_iRange, m_ubLightLevel, m_sAimTime, ubLaserType, sFullLaserBonus, m_fLaserSight);

	// sevenfm: force day light level at target when using white laser type and we can see laser dot at this distance and light
	if (ubLaserType == LASER_TYPE_WHITE && sLaserBonus > 0 && (m_fLaserSight || m_fAltFireMode))
	{
		gbForceWhiteSpot = true;
	}

	m_fAltFireMode = m_pSoldier->IsValidAlternativeFireMode(m_sAimTime, m_sGridNo);
	m_fHipFiringMode = m_pSoldier->IsValidShotFromHip(m_sAimTime, m_sGridNo);
	m_fFastShotPistolMode = m_pSoldier->IsValidPistolFastShot(m_sAimTime, m_sGridNo);
}

void OCTHCalculator::CalcSightAndScope()
{
	INT32 iRealSight = 0;

	if (!m_fAltFireMode) // ignore scopes when firing from hip
		gbForceWeaponReady = true;

	if (m_ubTargetID != NOBODY)
	{
		// shooting at soldier
		iRealSight = SoldierToSoldierLineOfSightTest(m_pSoldier, MercPtrs[m_ubTargetID], TRUE, CALC_FROM_ALL_DIRS, m_ubAimPos);
	}
	else
	{
		// shooting at tile
		iRealSight = SoldierTo3DLocationLineOfSightTest(m_pSoldier, m_sGridNo, m_pSoldier->bTargetLevel, m_pSoldier->bTargetCubeLevel, TRUE, CALC_FROM_ALL_DIRS);
	}

	m_sDistVis = m_pSoldier->GetMaxDistanceVisible(m_sGridNo, m_pSoldier->bTargetLevel, CALC_FROM_ALL_DIRS) * CELL_X_SIZE;
	INT16 iScopeVisionRangeBonus = GetTotalVisionRangeBonus(m_pSoldier, m_ubLightLevel, m_sGridNo, m_pSoldier->bTargetLevel);

	gsOCTHVisualDistance = m_sDistVis;
	gsOCTHVisualBonus = iScopeVisionRangeBonus;

	if (m_ubTargetID != NOBODY)
	{
		// shooting at soldier
		m_iSightRange = SoldierToSoldierLineOfSightTest(m_pSoldier, MercPtrs[m_ubTargetID], TRUE, NO_DISTANCE_LIMIT, m_ubAimPos, false);
	}
	if (m_iSightRange == 0)
	{
		// didn't do a bodypart-based test or can't see specific body part aimed at
		m_iSightRange = SoldierTo3DLocationLineOfSightTest(m_pSoldier, m_sGridNo, m_pSoldier->bTargetLevel, m_pSoldier->bTargetCubeLevel, TRUE, NO_DISTANCE_LIMIT, false);
	}

	gsOCTHSightRange = m_iSightRange;
	gbForceWeaponReady = false;

	gbForceWeaponNotReady = true;
	INT16 sDistVisNoScope = m_pSoldier->GetMaxDistanceVisible(m_sGridNo, m_pSoldier->bTargetLevel, CALC_FROM_ALL_DIRS) * CELL_X_SIZE;
	gbForceWeaponNotReady = false;

	gbForceWhiteSpot = false;

	// determine if sight is blocked
	if (m_iSightRange == 0)
	{
		m_fSightBlocked = TRUE;
		m_fCantSeeTarget = TRUE;
	}
	else if (iRealSight == 0)
	{
		m_fCantSeeTarget = TRUE;
	}

	// sevenfm: find ScopeMagFactor for selected scope mode
	if (gGameExternalOptions.fScopeModes &&
		(Item[m_usItemUsed].usItemClass == IC_GUN ||
		Item[m_usItemUsed].usItemClass == IC_LAUNCHER) &&
		!m_fAltFireMode)
	{
		std::map<INT8, OBJECTTYPE*> ObjList;
		GetScopeLists(m_pSoldier, m_pWeapon, ObjList);

		if (ObjList[m_pSoldier->bScopeMode] != NULL)
		{
			// sevenfm: iScopeMagFactor cannot be less than 1.0
			m_dScopeMagFactor = max(1.0f, (FLOAT)Item[ObjList[m_pSoldier->bScopeMode]->usItem].scopemagfactor);

			// sevenfm: bonus for holo sight from magnifier
			if (m_dScopeMagFactor <= 1.0f && IsAttachmentClass(ObjList[m_pSoldier->bScopeMode]->usItem, AC_SIGHT))
			{
				attachmentList::iterator iterend = (*m_pWeapon)[0]->attachments.end();
				for (attachmentList::iterator iter = (*m_pWeapon)[0]->attachments.begin(); iter != iterend; ++iter)
				{
					if (iter->exists() &&
						IsAttachmentClass(iter->usItem, AC_EXTERNAL) &&
						Item[iter->usItem].scopemagfactor > 1.0f)
					{
						m_dScopeMagFactor = Item[iter->usItem].scopemagfactor;
					}
				}
			}
		}
	}

	if (Item[m_usItemUsed].usItemClass == IC_GUN || Item[m_usItemUsed].usItemClass == IC_LAUNCHER)
		m_iMaxRange = GunRange(m_pWeapon, m_pSoldier);
	else
		m_iMaxRange = CELL_X_SIZE; // one tile

	gsOCTHWeaponRange = m_iMaxRange;
	giOCTHScopeMagFactor = m_dScopeMagFactor;

	FLOAT dScopeRangeMod = 1.0f;

	// Flugente: blind soldiers have sDistVisNoScope = 0...
	if (sDistVisNoScope > 0 && m_dScopeMagFactor > 1.0f)
	{
		if (gGameExternalOptions.fNewScopeEffMode)
			dScopeRangeMod = 1.0f + gGameExternalOptions.dNewScopeEffModeRatio * m_dScopeMagFactor / 10.0f + gGameExternalOptions.dNewScopeEffModeBonus;
		else if (m_sDistVis > sDistVisNoScope)
			dScopeRangeMod = (FLOAT)m_sDistVis / (FLOAT)sDistVisNoScope; // percentage DistVis has been enhanced due to an attached scope

		INT32 iScopeBestRange = 0;

		if (gGameExternalOptions.ubNewScopeRangeMode == 1)
			iScopeBestRange = m_sMinRangeForAimBonus;
		else if (gGameExternalOptions.ubNewScopeRangeMode == 2)
			iScopeBestRange = 10 * CELL_X_SIZE * sqrt(2 * m_dScopeMagFactor);

		if (m_iRange < iScopeBestRange)
			dScopeRangeMod = 1.0f + (dScopeRangeMod - 1.0f) * m_iRange / iScopeBestRange;
	}

	giOCTHScopeVisualFactor = dScopeRangeMod;

	// sevenfm: take into account overheating
	m_bAccuracy = GetGunAccuracy(m_pWeapon);
	m_iAccuracyModifier = GetAccuracyModifier(m_pWeapon);

	gsOCTHAccuracy = m_bAccuracy;
	gsOCTHAccuracyBonus = m_bAccuracy - Weapon[m_usItemUsed].bAccuracy;

	if (gGameExternalOptions.fWeaponOverheating)
	{
		m_dOverheating = GetGunOverheatDamagePercentage(m_pWeapon);
	}

	m_ubGunDifficulty = GetItemDifficulty(m_pWeapon, m_pSoldier);

	// check if our friend can see this opponent
	if (m_ubTargetID != NOBODY &&
		m_fCantSeeTarget &&
		gbPublicOpplist[m_pSoldier->bTeam][m_ubTargetID] == SEEN_CURRENTLY)
	{
		m_fAssistedShot = TRUE;
	}

	m_iEffSightRange = m_iSightRange;

	FLOAT dEffRangeMod = 1.0f;
	if (dScopeRangeMod > 1.0f)
	{
		dEffRangeMod = 1.0f / dScopeRangeMod;
		dEffRangeMod = pow(dEffRangeMod, (FLOAT)min(4, m_sAimTime) / 4.0f);

		if (gGameExternalOptions.ubNewScopeRangeMode)
		{
			// modify effective sight
			m_iEffSightRange = max(1, (INT32)(m_iEffSightRange * dEffRangeMod));
		}
		else if (m_iEffSightRange > m_sMinRangeForAimBonus)
		{
			// sevenfm: always apply base modifier
			m_iEffSightRange = max(1, m_sMinRangeForAimBonus + (INT32)((m_iEffSightRange - m_sMinRangeForAimBonus) / dScopeRangeMod));

			// sevenfm: additional modifier with aim
			if (m_iEffSightRange > m_sMinRangeForAimBonus)
			{
				m_iEffSightRange = max(1, m_sMinRangeForAimBonus + (INT32)((m_iEffSightRange - m_sMinRangeForAimBonus) * dEffRangeMod));
			}
		}
	}

	gSOCTHEffSightRange = m_iEffSightRange;
	gSOCTHEffRangeMod = dEffRangeMod;
	gfOCTHCantSeeTarget = m_fCantSeeTarget;
	gfOCTHSightBlocked = m_fSightBlocked;
	gfOCTHAssistedShot = m_fAssistedShot;
	gubOCTHTarget = m_ubTargetID;
}

UINT8 OCTHCalculator::CalcAltHoldingPenalty(UINT8 ubBasePenalty) const
{
	UINT8 ubAltHoldingPenalty = ubBasePenalty;

	// sevenfm: reduce penalty for hunter when using shotgun
	if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, RANGER_NT) &&
		Weapon[m_pWeapon->usItem].ubWeaponType == GUN_SHOTGUN)
	{
		ubAltHoldingPenalty = ubAltHoldingPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, RANGER_NT)) / 4;
	}

	// sevenfm: reduce penalty for gunslinger using pistol
	if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, GUNSLINGER_NT) &&
		(Weapon[m_pWeapon->usItem].ubWeaponType == GUN_PISTOL || Weapon[m_pWeapon->usItem].ubWeaponType == GUN_M_PISTOL))
	{
		ubAltHoldingPenalty = ubAltHoldingPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, GUNSLINGER_NT)) / 4;
	}
	// sevenfm: reduce penalty for bodybuilder when using pistol with one hand
	else if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, BODYBUILDING_NT) &&
		(Weapon[m_pWeapon->usItem].ubWeaponType == GUN_PISTOL || Weapon[m_pWeapon->usItem].ubWeaponType == GUN_M_PISTOL))
	{
		ubAltHoldingPenalty = ubAltHoldingPenalty * 3 / 4;
	}

	// sevenfm: reduce penalty for technician using flamethrower
	if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, TECHNICIAN_NT) &&
		m_fFlame)
	{
		ubAltHoldingPenalty = ubAltHoldingPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, TECHNICIAN_NT)) / 4;
	}

	return ubAltHoldingPenalty;
}

void OCTHCalculator::CalcBaseMarksmanshipAndCTH()
{
	m_ubNumSkillTraits = 0;
	if (gGameOptions.fNewTraitSystem)
	{
		if (Weapon[m_usInHand].ubWeaponType == GUN_PISTOL || Weapon[m_usInHand].ubWeaponType == GUN_M_PISTOL)
			m_ubNumSkillTraits = NUM_SKILL_TRAITS(m_pSoldier, GUNSLINGER_NT);
		else if (Weapon[m_usInHand].ubWeaponType == GUN_RIFLE || Weapon[m_usInHand].ubWeaponType == GUN_AS_RIFLE || Weapon[m_usInHand].ubWeaponType == GUN_SN_RIFLE)
			m_ubNumSkillTraits = NUM_SKILL_TRAITS(m_pSoldier, SNIPER_NT);
		else if (Weapon[m_usInHand].ubWeaponType == GUN_SHOTGUN)
			m_ubNumSkillTraits = NUM_SKILL_TRAITS(m_pSoldier, RANGER_NT);
		else if (Weapon[m_usInHand].ubWeaponType == GUN_SMG || Weapon[m_usInHand].ubWeaponType == GUN_LMG)
			m_ubNumSkillTraits = NUM_SKILL_TRAITS(m_pSoldier, AUTO_WEAPONS_NT);
	}

	INT32 iMarksmanship = 0;

	// robot controlled by another merc
	if (AM_A_ROBOT(m_pSoldier) && m_pSoldier->GetRobotController())
	{
		SOLDIERTYPE *pSoldier2 = m_pSoldier->GetRobotController();
		if (pSoldier2)
			iMarksmanship = (EffectiveDexterity(pSoldier2, FALSE) + EffectiveMarksmanship(pSoldier2)) / 2;
	}
	// flamethrower
	else if (m_fFlame)
	{
		iMarksmanship = (EffectiveDexterity(m_pSoldier, FALSE) + EffectiveMarksmanship(m_pSoldier)) / 2;

		// add bonus
		iMarksmanship = min(100, iMarksmanship + 20);
	}
	// rocket launcher
	else if (Item[m_usItemUsed].rocketlauncher)
	{
		// use the same calculation as for mechanical thrown weapons
		iMarksmanship = (EffectiveDexterity(m_pSoldier, FALSE) + EffectiveMarksmanship(m_pSoldier) + EffectiveWisdom(m_pSoldier) + (10 * m_bExpLevel)) / 4;
		// heavy weapons trait helps out
		if (HAS_SKILL_TRAIT(m_pSoldier, HEAVY_WEAPS_OT) && !(gGameOptions.fNewTraitSystem))
			iMarksmanship += gbSkillTraitBonus[HEAVY_WEAPS_OT] * NUM_SKILL_TRAITS(m_pSoldier, HEAVY_WEAPS_OT);
	}
	// using laser as separate sight
	else if (m_fLaserSight || m_fAltFireMode)
	{
		iMarksmanship = (3 * EffectiveDexterity(m_pSoldier, FALSE) + EffectiveMarksmanship(m_pSoldier)) / 4;
	}
	// default calculation
	else
	{
		iMarksmanship = (EffectiveDexterity(m_pSoldier, FALSE) + 3 * EffectiveMarksmanship(m_pSoldier)) / 4;
	}

	// modify chance to hit by morale
	INT32 iBonus = GetMoraleModifier(m_pSoldier);
	// sevenfm: reduce penalty at close range
	if (iBonus < 0 && m_iRange < m_iCloseRange)
		iBonus = iBonus * m_iRange / m_iCloseRange;
	gsOCTHMoraleBonus = iBonus;
	iMarksmanship += iBonus;

	// penalize marksmanship for fatigue
	iBonus = GetSkillCheckPenaltyForFatigue(m_pSoldier, iMarksmanship);
	// sevenfm: reduce penalty at close range
	if (m_iRange < m_iCloseRange)
		iBonus = iBonus * m_iRange / m_iCloseRange;
	gsOCTHFatiguePenalty = iBonus;
	iMarksmanship -= iBonus;

	if (m_sGunCondition >= iMarksmanship) // base chance is equal to the shooter's marksmanship skill
		m_iChance = iMarksmanship;
	else // base chance is equal to the average of marksmanship & gun's condition!
		m_iChance = (iMarksmanship + m_sGunCondition) / 2;

	// if shooting from alternative weapon holding, apply the preset penalty
	if (m_fAltFireMode)
	{
		m_iChance -= CalcAltHoldingPenalty(gGameExternalOptions.ubAltWeaponHoldingCtHPenalty);
	}

	// sevenfm: modify base chance if soldier gun skill is less than gun difficulty
	m_ubSoldierSkill = (6 * m_pSoldier->stats.bMarksmanship + 4 * 10 * min(10, m_pSoldier->stats.bExpLevel + m_ubNumSkillTraits)) / 10;
	// can partially compensate with high wisdom
	if (m_pSoldier->stats.bWisdom > m_ubSoldierSkill)
		m_ubSoldierSkill = (3 * m_ubSoldierSkill + m_pSoldier->stats.bWisdom) / 4;

	// apply penalty to base CTH
	INT32 iOldChance = m_iChance;
	if (m_ubSoldierSkill < m_ubGunDifficulty && m_pSoldier->IsSoldierPC())
		m_iChance = m_iChance * m_ubGunDifficulty / (2 * m_ubGunDifficulty - m_ubSoldierSkill);
	gsOCTHBaseSkillPenalty = m_iChance - iOldChance;

	gsOCTHBaseCTH = m_iChance;
	gsOCTHEffectiveMarksmanship = EffectiveMarksmanship(m_pSoldier);
}

void OCTHCalculator::CalcRangeAndFocusModifiers()
{
	INT32 iPenalty = 0;

	// sevenfm: base range penalty 1%/tile after 1/3 of max weapon range
	INT32 iMinRange = max(m_usNormalRange, m_iMaxRange / 3);
	if (m_iRange > iMinRange)
	{
		iPenalty = min(100, (m_iRange - iMinRange) / CELL_X_SIZE);
		m_iChance -= iPenalty;
		gsOCTHWeaponRangePenalty = iPenalty;
	}

	// additional penalty 4%/tile when shooting beyond weapon range
	if (m_iRange > m_iMaxRange)
	{
		iPenalty = min(40, 4 * (m_iMaxRange - m_iRange) / CELL_X_SIZE);
		m_iChance -= iPenalty;
		gsOCTHWeaponRangePenalty += iPenalty;
	}

	// sevenfm: penalty when shooting at long distance, which can be compensated by shooting at the same spot
	iPenalty = AIM_BONUS_SAME_TARGET * min(m_iRange, TACTICAL_RANGE * CELL_X_SIZE) / (TACTICAL_RANGE * CELL_X_SIZE);
	// halve penalty when shooting at adjacent tile
	if (!TileIsOutOfBounds(m_sGridNo) && !TileIsOutOfBounds(m_pSoldier->sLastTarget) && SpacesAway(m_sGridNo, m_pSoldier->sLastTarget) < 2)
	{
		iPenalty = iPenalty / 2;
	}
	m_iChance -= iPenalty;
	gsOCTHLongRangePenalty = iPenalty;

	// if shooting same target as the last shot
	if (!m_fSightBlocked && !m_fCantSeeTarget)
	{
		INT32 iBonus = 0;

		// sevenfm: bonus for focusing
		if (m_pSoldier->IsFocusing() &&
			m_pSoldier->bFocusLevel == m_pSoldier->bTargetLevel &&
			!TileIsOutOfBounds(m_pSoldier->sFocusGridNo) &&
			PythSpacesAway(m_pSoldier->sFocusGridNo, m_sGridNo) < 2)
		{
			iBonus = AIM_BONUS_SAME_TARGET;

			// reduce bonus at close range
			if (m_iRange < m_iCloseRange)
				iBonus = iBonus * m_iRange / m_iCloseRange;

			gsOCTHFocusBonus = iBonus;
		}
		else if (m_sGridNo == m_pSoldier->sLastTarget)
		{
			iBonus = AIM_BONUS_SAME_TARGET;

			// reduce bonus at close range
			if (m_iRange < m_iCloseRange)
				iBonus = iBonus * m_iRange / m_iCloseRange;

			gsOCTHSameSpotBonus = iBonus;
		}
		else if (!TileIsOutOfBounds(m_pSoldier->sLastTarget) && SpacesAway(m_sGridNo, m_pSoldier->sLastTarget) < 2)
		{
			iBonus = AIM_BONUS_SAME_TARGET / 2;

			// reduce bonus at close range
			if (m_iRange < m_iCloseRange)
				iBonus = iBonus * m_iRange / m_iCloseRange;

			gsOCTHSameSpotBonus = iBonus;
		}
		m_iChance += iBonus;

		iBonus = 0;

		if (m_pTarget && m_pTarget->ubID == m_pSoldier->ubLastTargetID)
		{
			if (m_pSoldier->Bloodlustlevel() > 0)
			{
				iBonus = AIM_BONUS_SAME_TARGET * (m_pSoldier->Bloodlustlevel() + 1);
			}

			gsOCTHBloodlustBonus = iBonus;
		}
		else if (m_pTarget && m_pTarget->ubID != m_pSoldier->ubLastTargetID)
		{
			iBonus = -AIM_BONUS_SAME_TARGET * m_pSoldier->Bloodlustlevel();

			// reduce penalty at close range
			if (m_iRange < m_iCloseRange)
				iBonus = iBonus * m_iRange / m_iCloseRange;

			gsOCTHBloodlustBonus = iBonus;
		}

		m_iChance += iBonus;
	}

	// Flugente: if we are a sniper and a spotter from our team spots the targeted location, we receive a powerful cth bonus
	if (gGameOptions.fNewTraitSystem &&
		Weapon[m_usInHand].ubWeaponType == GUN_SN_RIFLE &&
		HAS_SKILL_TRAIT(m_pSoldier, SNIPER_NT))
	{
		INT32 iBonus = (INT32)(GridNoSpotterCTHBonus(m_pSoldier, m_sGridNo, m_pSoldier->bTeam));
		m_iChance += iBonus;
		gsOCTHSpotterBonus = iBonus;

		if (iBonus > 0)
		{
			m_fSpotter = TRUE;
		}
	}

	// penalty up to 20% for shooting long range weapons at close range, only if target is active, only for two handed weapons
	if (gGameExternalOptions.fCloseRangePenalty &&
		m_iRange < m_usNormalRange &&
		Item[m_usInHand].twohanded &&
		m_pTarget &&
		m_pTarget->stats.bLife >= OKLIFE &&
		!m_pTarget->IsUnconscious())
	{
		iPenalty = 20 * (m_usNormalRange - m_iRange) * min(m_iMaxRange, (INT32)(2 * TACTICAL_RANGE)) / (m_usNormalRange * 2 * TACTICAL_RANGE);
		m_iChance -= iPenalty;
		gsOCTHWeaponLongRangePenalty = iPenalty;
	}

	// for tanks, penalty at close range
	if (TANK(m_pSoldier) && m_iRange / CELL_X_SIZE < MaxNormalDistanceVisible())
	{
		m_iChance -= 2 * (MaxNormalDistanceVisible() - m_iRange / CELL_X_SIZE);
	}
}

void OCTHCalculator::CalcVisualRangeAndScopeClosePenalty()
{
	// Effects of visual range
	// From JA2.5: 3% bonus/penalty for each tile different from range NORMAL_RANGE.
	INT32 iPenalty = 0;

	if (m_iEffSightRange > 0)
	{
		// bonus BASE_TILE_PENALTY for each tile closer than NORMAL_RANGE, penalty if farther than NORMAL_RANGE
		iPenalty = m_dTilePenalty * (m_usNormalRange - m_iEffSightRange) / CELL_X_SIZE;

		// sevenfm: penalty for shooting beyond visual range, up to SHOOT_UNSEEN_PENALTY at double visual range
		if (m_iEffSightRange > m_sDistVis && m_sDistVis > 0)
			iPenalty -= min(gGameExternalOptions.iPenaltyShootUnSeen, gGameExternalOptions.iPenaltyShootUnSeen * (m_iEffSightRange - m_sDistVis) / m_sDistVis);
	}
	else if (m_iEffSightRange == 0)
	{
		// sevenfm: use m_iRange instead of m_iEffSightRange
		iPenalty = m_dTilePenalty * (0 - m_iRange * 2) / CELL_X_SIZE;

		// sevenfm: we still need m_iEffSightRange for some calculations
		m_iEffSightRange = max((INT16)(m_sDistVis * 1.5), m_iRange * 2);
	}

	// sevenfm: add SHOOT_UNSEEN_PENALTY for targets we cannot see
	if (m_fSightBlocked)
	{
		iPenalty -= gGameExternalOptions.iPenaltyShootUnSeen;
	}
	else if (m_fCantSeeTarget)
	{
		if (m_fSpotter)
		{
			iPenalty -= gGameExternalOptions.iPenaltyShootUnSeen / 3;
		}
		else if (m_fAssistedShot)
		{
			iPenalty -= gGameExternalOptions.iPenaltyShootUnSeen / 2;
		}
		else
		{
			iPenalty -= gGameExternalOptions.iPenaltyShootUnSeen * 3 / 4;
		}
	}

	m_iChance += iPenalty;
	gsOCTHVisualRangePenalty = iPenalty;

	// sevenfm: penalty for shooting too close with scopes
	if (gGameExternalOptions.fTooCloseScopePenalty &&
		m_sMinRangeForAimBonus > 0 &&
		m_iRange < m_sMinRangeForAimBonus &&
		m_dScopeMagFactor > 1.0)
	{
		// max penalty at zero distance, no penalty at m_sMinRangeForAimBonus
		iPenalty = 40 * (m_sMinRangeForAimBonus - m_iRange) / m_sMinRangeForAimBonus;
		// full penalty for 8x scopes, 1/4 penalty for 2x scopes
		iPenalty = (INT32)(iPenalty * m_dScopeMagFactor / 8);

		m_iChance -= iPenalty;
		gsOCTHScopeTooClosePenalty = iPenalty;
	}

	m_iLastPenalty = iPenalty;
}

void OCTHCalculator::CalcBodyPartStanceAndHeightModifiers()
{
	INT32 iPenalty = m_iLastPenalty;

	// CHRISL: We should probably include these target size penalties even if we can't see the target so that shooting a "hidden" head is harder then a "hidden" body
	// if aiming at the head, reduce chance to hit
	if (m_ubAimPos == AIM_SHOT_HEAD)
	{
		// penalty of 3% per tile
		FLOAT head_penalty = gGameExternalOptions.uShotHeadPenalty;
		if (gGameOptions.fNewTraitSystem &&
			head_penalty > 0.0f &&
			HAS_SKILL_TRAIT(m_pSoldier, SNIPER_NT) &&
			(Weapon[m_usInHand].ubWeaponType == GUN_SN_RIFLE || Weapon[m_usInHand].ubWeaponType == GUN_RIFLE || Weapon[m_usInHand].ubWeaponType == GUN_AS_RIFLE))
		{
			if (Weapon[m_usInHand].ubWeaponType == GUN_SN_RIFLE && NUM_SKILL_TRAITS(m_pSoldier, SNIPER_NT) > 1)
			{
				head_penalty -= head_penalty / 2;
			}
			else
			{
				head_penalty -= head_penalty / 4;
			}
		}
		iPenalty = (INT32)(head_penalty * m_iEffSightRange / 10);

		// sevenfm: additional penalty for attractive opponent
		if (m_pSoldier->IsMaleBodyType() &&
			m_pTarget &&
			m_pTarget->HasStunningLooks() &&
			PersonalSeenKnowledge(m_pSoldier, m_pTarget->ubID) &&
			m_pSoldier->ubPreviousAttackerID != m_pTarget->ubID &&
			m_pSoldier->ubNextToPreviousAttackerID != m_pTarget->ubID)
		{
			iPenalty -= 20;
		}

		gsOCTHBodyPartPenalty = iPenalty;
		m_iChance -= iPenalty;
	}
	else if (m_ubAimPos == AIM_SHOT_LEGS)
	{
		// penalty of 1% per tile
		iPenalty = m_iEffSightRange / 10;
		gsOCTHBodyPartPenalty = iPenalty;
		m_iChance -= iPenalty;
	}

	if (m_pTarget != NULL)
	{
		// targeting a merc: adjust for crouched/prone target
		switch (gAnimControl[m_pTarget->usAnimState].ubHeight)
		{
			case ANIM_CROUCH:
				if (TANK(m_pSoldier) && m_iRange < MIN_TANK_RANGE)
				{
					// 13% penalty per tile closer than min range
					iPenalty = (INT32)(13 * ((MIN_TANK_RANGE - m_iRange) / CELL_X_SIZE));
					gsOCTHTargetStancePenalty = iPenalty;
					m_iChance -= iPenalty;
				}
				else
				{
					// at anything other than point-blank range
					if (m_iRange > POINT_BLANK_RANGE)
					{
						iPenalty = min(AIM_PENALTY_TARGET_CROUCHED, max(1.0f, m_dTilePenalty - 2.0f) * (m_iRange - POINT_BLANK_RANGE) / CELL_X_SIZE); // penalty -1%/tile

						// sevenfm: additional penalty for cover, 1%/tile
						if (AnyCoverFromSpot(m_pTarget->sGridNo, m_pTarget->pathing.bLevel, m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel))
						{
							INT32 iCoverPenalty = min(AIM_PENALTY_TARGET_CROUCHED, (m_iRange - POINT_BLANK_RANGE) / CELL_X_SIZE);

							if (m_pSoldier->pathing.bLevel > m_pTarget->pathing.bLevel)
								iCoverPenalty = iCoverPenalty - iCoverPenalty * m_iCloseRange / (m_iCloseRange + max(m_iCloseRange, m_iRange));

							iPenalty += iCoverPenalty;
						}
						gsOCTHTargetStancePenalty = iPenalty;
						m_iChance -= iPenalty;
					}
				}
				break;
			case ANIM_PRONE:
				if (TANK(m_pSoldier) && m_iRange < MIN_TANK_RANGE)
				{
					// 25% penalty per tile closer than min range
					iPenalty = (INT32)(25 * ((MIN_TANK_RANGE - m_iRange) / CELL_X_SIZE) * iPenalty);
					gsOCTHTargetStancePenalty = iPenalty;
					m_iChance -= iPenalty;
				}
				else
				{
					// at anything other than point-blank range
					if (m_iRange > POINT_BLANK_RANGE)
					{
						// reduce chance to hit with distance to the prone/immersed target
						iPenalty = min(gGameExternalOptions.ubMaxPronePenalty, max(1.0f, m_dTilePenalty - 1.0f) * (m_iRange - POINT_BLANK_RANGE) / CELL_X_SIZE); // penalty -2%/tile

						if (gGameExternalOptions.fDirectionalPronePenalty)
						{
							// sevenfm: reduce prone penalty when attacking enemy from side
							UINT8 ubShootingDir = AIDirection(m_pSoldier->sGridNo, m_pTarget->sGridNo);
							UINT8 ubTargetDir = m_pTarget->ubDirection;
							UINT8 ubTargetOppDir = gOppositeDirection[m_pTarget->ubDirection];

							if (ubShootingDir == gTwoCDirection[ubTargetDir] || ubShootingDir == gTwoCCDirection[ubTargetDir])
								iPenalty = iPenalty / 2;
							else if (m_pSoldier->pathing.bLevel > m_pTarget->pathing.bLevel)
								// 1/2 penalty at TACTICAL_RANGE/2, 3/4 penalty starting from TACTICAL_RANGE
								iPenalty = iPenalty * min((m_iCloseRange * 3), (m_iCloseRange + max(m_iCloseRange, m_iRange))) / (m_iCloseRange * 4);
							else if (ubShootingDir == gOneCDirection[ubTargetDir] || ubShootingDir == gOneCCDirection[ubTargetDir] ||
								ubShootingDir == gOneCDirection[ubTargetOppDir] || ubShootingDir == gOneCCDirection[ubTargetOppDir])
								iPenalty = iPenalty * 3 / 4;
						}

						// sevenfm: additional penalty for cover, 2%/tile
						if (AnyCoverFromSpot(m_pTarget->sGridNo, m_pTarget->pathing.bLevel, m_pSoldier->sGridNo, m_pSoldier->pathing.bLevel))
						{
							INT32 iCoverPenalty = min(AIM_PENALTY_TARGET_PRONE, 2 * (m_iRange - POINT_BLANK_RANGE) / CELL_X_SIZE);

							if (m_pSoldier->pathing.bLevel > m_pTarget->pathing.bLevel)
								iCoverPenalty = iCoverPenalty - iCoverPenalty * m_iCloseRange / (m_iCloseRange + max(m_iCloseRange, m_iRange));

							iPenalty += iCoverPenalty;
						}

						gsOCTHTargetStancePenalty = iPenalty;
						m_iChance -= iPenalty;
					}
				}
				break;
			case ANIM_STAND:
				break;
			default:
				break;
		}
	}

	// start of new functionality for shooting upwards (thanks to NCTH)
	INT32 iHeightDifference = m_pSoldier->bTargetLevel - m_pSoldier->pathing.bLevel;

	// Height difference is mitigated by range. A LONGER range reduces this penalty!
	if (m_iRange > 0 && iHeightDifference != 0)
	{
		FLOAT fTempPenalty = -20.0f * iHeightDifference;

		if (m_iRange < m_iLongRange)
			fTempPenalty = fTempPenalty * m_iLongRange / (2 * m_iLongRange - m_iRange);
		else
			fTempPenalty = fTempPenalty * m_iLongRange / (m_iLongRange + (FLOAT)(m_iRange - m_iLongRange) / CELL_X_SIZE);

		gsOCTHHeightDiffPenalty = (INT16)fTempPenalty;
		m_iChance += (INT32)fTempPenalty;
	}
}

void OCTHCalculator::CalcTargetMovementAndDodgeModifiers()
{
	if (m_pTarget != NULL)
	{
		INT32 iDirectionalMovementPenalty = 0;
		INT32 iAnimationMovementPenalty = 0;
		INT32 iPenalty = 0;

		// sevenfm: directional movement penalty
		if (m_pTarget->bTilesMoved > 0 && gGameExternalOptions.fDirectionalPenalty)
		{
			INT16 sDistanceMoved;
			FLOAT dPenaltyCoeff;
			UINT8 ubMoveDist;

			iPenalty = 0;
			MovementPenaltyDir(m_pSoldier, m_pTarget, sDistanceMoved, dPenaltyCoeff);

			ubMoveDist = min(sDistanceMoved, m_pTarget->bTilesMoved / 2);

			if (ubMoveDist > 0)
			{
				// calculate base penalty from distance moved
				for (UINT8 cnt = 1; cnt <= ubMoveDist; cnt++)
				{
					// added penalty value is reduced when the distance from the starting point increases
					iPenalty += max(1, 32 / (1 + cnt));
				}

				// increase penalty when using scope
				if (m_dScopeMagFactor > 1.0f)
				{
					iPenalty += (INT32)(iPenalty * m_dScopeMagFactor / 10.0f);
				}

				// SANDRO - fearless characters do not even take their head down no matter what
				if (gGameOptions.fNewTraitSystem &&
					m_pTarget->ubProfile != NO_PROFILE &&
					gMercProfiles[m_pTarget->ubProfile].bCharacterTrait == CHAR_TRAIT_DAUNTLESS)
				{
					iPenalty -= (iPenalty * 3 / 4);
				}

				// sevenfm: apply directional penalty
				iPenalty = (INT32)(iPenalty * dPenaltyCoeff);

				// experienced shooter can compensate to 3 * penalty / 4
				iPenalty -= iPenalty * m_pSoldier->stats.bExpLevel * EffectiveDexterity(m_pSoldier, FALSE) / (10 * 100 * 4);

				// sevenfm: reduce penalty at close range
				if (m_iRange < m_iLongRange)
				{
					iPenalty = iPenalty * m_iRange / m_iLongRange;
				}
				else if (m_iRange > m_iLongRange)
				{
					iPenalty = iPenalty * m_iLongRange / m_iRange;
				}

				// modify for autofire with tracers
				if (m_pSoldier->bDoBurst > 1 && m_fTracer && !m_fSightBlocked)
				{
					iPenalty = 2 * iPenalty / (1 + m_pSoldier->bDoBurst);
				}

				gsOCTHDirectionalPenalty = iPenalty;
				iDirectionalMovementPenalty = iPenalty;
			}
		}

		// sevenfm: movement penalty based on target's direction and animation
		if (!gGameExternalOptions.fNoStandingAnimAdjustInCombat || !(m_pTarget->flags.uiStatusFlags & SOLDIER_PC))
		{
			UINT8 ubStancePercent = 0;

			switch (m_pTarget->AnimMovementMode())
			{
				case WALKING:
					ubStancePercent = 0;
					break;
				case SWATTING:
					ubStancePercent = 25;
					break;
				case RUNNING:
					ubStancePercent = 100;
					break;
			}

			if (ubStancePercent > 0)
			{
				UINT8 ubAttackDirection = (UINT8)GetDirection(m_pSoldier->sGridNo, m_pTarget->sGridNo);
				UINT8 ubDirectionPercent = 0;

				if (ubAttackDirection == m_pTarget->ubDirection ||
					ubAttackDirection == gOppositeDirection[m_pTarget->ubDirection])
				{
					// opposite direction - minimum penalty
					ubDirectionPercent = 25;
				}
				else if (ubAttackDirection == gTwoCDirection[m_pTarget->ubDirection] ||
					ubAttackDirection == gTwoCCDirection[m_pTarget->ubDirection])
				{
					// perpendicular direction - maximum penalty
					ubDirectionPercent = 100;
				}
				else
				{
					// one CD or CCD direction
					ubDirectionPercent = 75;
				}

				// maximum penalty
				iPenalty = gGameExternalOptions.ubMaxAnimationPenalty;
				// penalty depends on target's agility and breath/life
				iPenalty = iPenalty * EffectiveAgility(m_pTarget, FALSE) * m_pTarget->stats.bLife / (100 * m_pTarget->stats.bLifeMax);
				// modify according to stance
				iPenalty = iPenalty * ubStancePercent / 100;
				// modify according to direction
				iPenalty = iPenalty * ubDirectionPercent / 100;

				// increase penalty when using scope
				if (m_dScopeMagFactor > 1.0f)
				{
					iPenalty += (INT32)(iPenalty * m_dScopeMagFactor / 10.0f);
				}

				// increase penalty when using laser sight
				if (m_fLaserSight)
				{
					iPenalty += iPenalty / 2;
				}

				// experienced shooter can compensate to 3 * penalty / 4
				iPenalty -= iPenalty * m_pSoldier->stats.bExpLevel * EffectiveDexterity(m_pSoldier, FALSE) / (10 * 100 * 4);

				// sevenfm: reduce penalty at close range
				if (m_iRange < m_iCloseRange)
				{
					iPenalty = iPenalty * m_iRange / m_iCloseRange;
				}
				else if (m_iRange > m_iLongRange)
				{
					iPenalty = iPenalty * m_iLongRange / m_iRange;
				}

				// modify for autofire with tracers
				if (m_pSoldier->bDoBurst > 1 && m_fTracer && !m_fSightBlocked)
				{
					iPenalty = 2 * iPenalty / (1 + m_pSoldier->bDoBurst);
				}

				gsOCTHAnimationPenalty = iPenalty;
				iAnimationMovementPenalty = iPenalty;
			}
		}

		iPenalty = max(iDirectionalMovementPenalty, iAnimationMovementPenalty);
		m_iChance -= iPenalty;

		// if target sees us, he may have a chance to dodge before the gun goes off
		// but ability to dodge is reduced if crouched or prone!
		if (m_pTarget->aiData.bOppList[m_pSoldier->ubID] == SEEN_CURRENTLY &&
			m_pTarget->bActionPoints > 0 &&
			!TANK(m_pTarget) &&
			!m_pTarget->IsRobot() &&
			m_pTarget->ubBodyType != QUEENMONSTER &&
			!m_pTarget->IsCowering() &&
			!m_pTarget->bCollapsed &&
			!m_pTarget->bBreathCollapsed)
		{
			iPenalty = (EffectiveAgility(m_pTarget, FALSE) / 5 + EffectiveExpLevel(m_pTarget, TRUE) * 2);

			switch (gAnimControl[m_pTarget->usAnimState].ubEndHeight)
			{
				case ANIM_CROUCH:
					iPenalty = iPenalty / 2;
					break;
				case ANIM_PRONE:
					iPenalty = iPenalty / 4;
					break;
			}

			// reduce dodge ability by the attacker's stats
			INT32 iBonus = (EffectiveDexterity(m_pSoldier, FALSE) / 5 + m_bExpLevel * 2);
			// sevenfm: tanks, robots and creatures are not good at reacting to target movement
			if (TANK(m_pSoldier) || m_pSoldier->IsRobot() || CREATURE_OR_BLOODCAT(m_pSoldier))
			{
				// reduce ability to track shots
				iBonus = iBonus / 2;
			}

			if (iPenalty > iBonus)
			{
				gsOCTHTargetDodgePenalty = -(iPenalty - iBonus);
				m_iChance -= (iPenalty - iBonus);
			}
		}
	}
	else if (TANK(m_pSoldier) && m_iRange < MIN_TANK_RANGE)
	{
		// 25% penalty per tile closer than min range
		m_iChance -= 25 * ((MIN_TANK_RANGE - m_iRange) / CELL_X_SIZE);
	}
}

void OCTHCalculator::CalcTraitsStanceAndOneHandModifiers()
{
	// Flugente: moved trait modifiers into a member function
	UINT8 targetprofile = NO_PROFILE;
	if (m_pTarget && m_pTarget->ubProfile != NO_PROFILE)
		targetprofile = m_pTarget->ubProfile;

	INT32 iBonus = m_pSoldier->GetTraitCTHModifier(m_usInHand, m_sAimTime, targetprofile);
	gsOCTHTraitBonus = iBonus;
	m_iChance += iBonus;

	// Flugente: backgrounds
	if (m_pTarget && m_pTarget->bTeam == CREATURE_TEAM)
	{
		iBonus = m_pSoldier->GetBackgroundValue(BG_PERC_CTH_CREATURE);
		gsOCTHBackgroundBonus = iBonus;
		m_iChance += iBonus;
	}

	// Modify for stance and weapon
	// if shooter is crouched, he aims slightly better (to max of AIM_BONUS_CROUCHING)
	if (gAnimControl[m_pSoldier->usAnimState].ubEndHeight == ANIM_CROUCH)
	{
		iBonus = m_iRange / 10;
		if (iBonus > AIM_BONUS_CROUCHING)
		{
			iBonus = AIM_BONUS_CROUCHING;
		}

		// if our weapon is rested, factor in the prone position
		if (gAnimControl[m_pSoldier->usAnimState].ubEndHeight != m_ubStance)
		{
			INT32 pronebonus = m_iRange / 10;
			if (pronebonus > AIM_BONUS_PRONE)
			{
				pronebonus = AIM_BONUS_PRONE;
			}

			iBonus = (INT32)((gGameExternalOptions.ubProneModifierPercentage * pronebonus + (100 - gGameExternalOptions.ubProneModifierPercentage) * iBonus) / 100);
		}

		gsOCTHStanceBonus = iBonus;
		m_iChance += iBonus;
	}
	else if (gAnimControl[m_pSoldier->usAnimState].ubEndHeight == ANIM_STAND)
	{
		// if our weapon is rested, factor in the prone position
		if (gAnimControl[m_pSoldier->usAnimState].ubEndHeight != m_ubStance)
		{
			iBonus = m_iRange / 10;
			if (iBonus > AIM_BONUS_PRONE)
			{
				iBonus = AIM_BONUS_PRONE;
			}

			gsOCTHStanceBonus = iBonus;
			m_iChance += (INT32)((gGameExternalOptions.ubProneModifierPercentage * iBonus) / 100);
		}
	}
	// if shooter is prone, he aims even better, except at really close range
	else if (gAnimControl[m_pSoldier->usAnimState].ubEndHeight == ANIM_PRONE)
	{
		if (m_iRange > MIN_PRONE_RANGE)
		{
			iBonus = m_iRange / 10;
			if (iBonus > AIM_BONUS_PRONE)
			{
				iBonus = AIM_BONUS_PRONE;
			}

			gsOCTHStanceBonus = iBonus;
			m_iChance += iBonus;
		}
	}

	// Shooting one handed weapon with second hand not empty
	if (!(Item[m_usInHand].twohanded) && m_pSoldier->inv[SECONDHANDPOS].exists())
	{
		INT32 iPenalty = 0;
		if (m_pSoldier->IsValidSecondHandShot())
		{
			// Dual shooting
			if (gGameOptions.fNewTraitSystem)
			{
				// penalty to shoot from dual weapons
				iPenalty = (INT32)(gSkillTraitValues.ubCtHPenaltyDualShot * (HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXTROUS_NT) ? ((100 - gSkillTraitValues.ubAMPenaltyDoubleReduction) / 100) : 1));
			}
			else
			{
				if (!HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXT_OT))
				{
					// penalty to aim when firing two pistols
					iPenalty = AIM_PENALTY_DUAL_PISTOLS;
				}
			}
		}
		else
		{
			// sevenfm: small penalty for pistol when shooting one handed, higher penalty for SMG
			if (HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXTROUS_NT)) // no penalty for ambidextrous for item in second hand
				iPenalty = 0;
			else if (Weapon[m_usInHand].ubWeaponClass == HANDGUNCLASS)
				iPenalty = AIM_BONUS_TWO_HANDED_PISTOL;
			else if (Weapon[m_usInHand].ubWeaponClass == SMGCLASS)
				iPenalty = AIM_PENALTY_SMG;
		}

		gsOCTHOneHandBonus = -iPenalty;
		m_iChance -= iPenalty;
	}
}

void OCTHCalculator::CalcBurstAndAutofirePenalty()
{
	if (m_pSoldier->bDoBurst <= 1)
	{
		return;
	}

	const BOOLEAN fAutofire = (m_pSoldier->bDoAutofire > 0) ? TRUE : FALSE;
	const INT16 sAmmoBonus = fAutofire
		? Item[(*m_pWeapon)[0]->data.gun.usGunAmmoItem].autofiretohitbonus
		: Item[(*m_pWeapon)[0]->data.gun.usGunAmmoItem].bursttohitbonus;
	const UINT8 ubWeaponPenaltyForObj = fAutofire
		? Weapon[m_pWeapon->usItem].AutoPenalty
		: Weapon[m_pWeapon->usItem].ubBurstPenalty;
	const UINT8 ubWeaponPenaltyInHand = fAutofire
		? Weapon[m_usInHand].AutoPenalty
		: Weapon[m_usInHand].ubBurstPenalty;

	INT32 iPenalty = 0;

	// CHRISL: At this point in the calculation, Bipods, Foregrips and other "recoil stabilizing" bonuses should reduce the weapons "recoil penalty"
	// (BurstPenalty / AutoPenalty) by a percentage. This reduction should apply to the recoil per shot and not as a "flat" initial reduction.
	// Later in the code, Bipods also grant their flat CTH bonus so we don't need to mess with that here.
	const BOOLEAN fEndProne = (gAnimControl[m_pSoldier->usAnimState].ubEndHeight == ANIM_PRONE) ? TRUE : FALSE;

	if (gGameExternalOptions.ubFlatAFTHBtoPrecentMultiplier)
	{
		const INT16 sToHitA = fAutofire
			? GetAutoToHitBonus(m_pSoldier, m_pWeapon, m_ubStance == ANIM_PRONE)
			: GetBurstToHitBonus(m_pSoldier, m_pWeapon, m_ubStance == ANIM_PRONE);
		const INT16 sToHitB = fAutofire
			? GetAutoToHitBonus(m_pSoldier, m_pWeapon, fEndProne)
			: GetBurstToHitBonus(m_pSoldier, m_pWeapon, fEndProne);

		INT16 moda = sToHitA * gGameExternalOptions.ubFlatAFTHBtoPrecentMultiplier;
		INT16 modb = sToHitB * gGameExternalOptions.ubFlatAFTHBtoPrecentMultiplier;
		INT32 iBonus = (INT32)((gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100);

		iPenalty = (INT32)(ubWeaponPenaltyForObj * (m_pSoldier->bDoBurst - 1) * (gGameExternalOptions.bAimedBurstEnabled ? gGameExternalOptions.dAimedBurstPenalty : 1.0f));
		iPenalty = max(0, (iPenalty * (100 - iBonus)) / 100);
	}
	else
	{
		// Snap: bipod may reduce burst/auto penalty
		const UINT8 ubPenA = fAutofire
			? GetAutoPenalty(m_pSoldier, m_pWeapon, m_ubStance == ANIM_PRONE)
			: GetBurstPenalty(m_pSoldier, m_pWeapon, m_ubStance == ANIM_PRONE);
		const UINT8 ubPenB = fAutofire
			? GetAutoPenalty(m_pSoldier, m_pWeapon, fEndProne)
			: GetBurstPenalty(m_pSoldier, m_pWeapon, fEndProne);

		INT16 moda = ubPenA * (m_pSoldier->bDoBurst - 1);
		INT16 modb = ubPenB * (m_pSoldier->bDoBurst - 1);
		iPenalty = (INT32)((gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100);

		if (gGameExternalOptions.bAimedBurstEnabled)
			iPenalty += (INT32)(ubWeaponPenaltyInHand * (m_pSoldier->bDoBurst - 1) * gGameExternalOptions.dAimedBurstPenalty);
	}

	// sevenfm: scale auto penalty if weapon too heavy
	if (gGameExternalOptions.fScaleAutoPenalty &&
		gGameExternalOptions.bAimedBurstEnabled &&
		m_pSoldier->IsSoldierPC() &&
		m_ubStance > ANIM_PRONE &&
		!(gGameExternalOptions.fWeaponResting && m_pSoldier->IsWeaponMounted()) &&
		!m_pSoldier->IsTank() &&
		!m_pSoldier->IsRobot())
	{
		INT16 sStrength = EffectiveStrength(m_pSoldier, FALSE);
		INT32 iEffPenalty = iPenalty / (max(1, m_pSoldier->bDoBurst - 1) * max(1.0f, gGameExternalOptions.dAimedBurstPenalty));

		if (Item[m_usInHand].twohanded)
		{
			// less strength needed when firing crouched or from hip
			if (m_ubStance == ANIM_CROUCH)
				iEffPenalty = iEffPenalty * 3 / 4;
			else if (m_fHipFiringMode)
				iEffPenalty = iEffPenalty / 2;
		}
		else
		{
			// more strength needed when firing with one hand
			if (m_fFastShotPistolMode || m_pSoldier->IsValidSecondHandShot())
				iEffPenalty = iEffPenalty * 2;
			else if (m_pSoldier->inv[SECONDHANDPOS].exists())
				iEffPenalty += iEffPenalty / 2;
		}

		INT16 sReqStrength = 50 + iEffPenalty * 10 / 4;

		if (sReqStrength > sStrength)
		{
			INT32 iAutoStrengthPenalty = iPenalty * min(100, sReqStrength - sStrength) / 100;

			gsOCTHAutoStrengthPenalty = iAutoStrengthPenalty;
			iPenalty += iAutoStrengthPenalty;
		}
	}

	// SANDRO - shooting dual bursts is somehow harder to control
	if (m_pSoldier->IsValidSecondHandBurst())
	{
		iPenalty = iPenalty * 6 / 5; // +20%
	}

	// halve the penalty for people with the autofire trait
	if (gGameOptions.fNewTraitSystem) // old/new traits - SANDRO
	{
		if (HAS_SKILL_TRAIT(m_pSoldier, AUTO_WEAPONS_NT))
		{
			iPenalty = max(0, (iPenalty * (100 - gSkillTraitValues.ubAWAutoFirePenaltyReduction * NUM_SKILL_TRAITS(m_pSoldier, AUTO_WEAPONS_NT))) / 100);
		}
		else if (HAS_SKILL_TRAIT(m_pSoldier, BODYBUILDING_NT) && m_fHipFiringMode)
		{
			iPenalty = max(0, (iPenalty * (100 - gSkillTraitValues.ubAWAutoFirePenaltyReduction)) / 100);
		}
	}
	else
	{
		if (HAS_SKILL_TRAIT(m_pSoldier, AUTO_WEAPS_OT))
		{
			iPenalty /= 2 * NUM_SKILL_TRAITS(m_pSoldier, AUTO_WEAPS_OT);
		}
	}

	// scale burst/auto penalty with distance
	if (gGameExternalOptions.fScaleAutoPenalty)
	{
		if (m_iRange < m_iCloseRange)
			iPenalty = iPenalty * (m_iCloseRange + m_iRange) / (2 * m_iCloseRange);
		else if (!m_fTracer || !gGameExternalOptions.fOCTHTracerCode || m_fSightBlocked)
			iPenalty += iPenalty * min(m_iLongRange, (m_iRange - m_iCloseRange)) / m_iLongRange;
	}

	// sevenfm: cannot reduce burst/auto penalty to 0
	if (ubWeaponPenaltyInHand > 0)
		iPenalty = max(1, iPenalty);

	// store for the purpose of bullet deviation scaling
	gsOCTHTotalAutoPenalty = iPenalty / max(1, m_pSoldier->bDoBurst - 1);

	// apply bonus from autofire
	if (gGameExternalOptions.fOCTHTracerCode && !m_fSightBlocked && sAmmoBonus > 0)
	{
		INT16 sTracerBonus = (m_pSoldier->bDoBurst - 1) * sAmmoBonus * min(m_ubTracerCount, m_pSoldier->bDoBurst) / m_ubTracerCount;

		if (sTracerBonus > iPenalty)
		{
			sTracerBonus = iPenalty + (sTracerBonus - iPenalty) * m_ubTracerCount / max(m_ubTracerCount, m_pSoldier->bDoBurst - 1);
		}

		iPenalty -= sTracerBonus;
	}

	// store total bonus/penalty from burst/auto
	gsOCTHAutofirePenalty = -iPenalty;
	// apply burst/auto bonus/penalty
	m_iChance -= iPenalty;
}

void OCTHCalculator::CalcAimBonus()
{
	if (!m_sAimTime || m_fSightBlocked)
	{
		return;
	}

	static const INT16 s_bonusProgression[8] = {500, 500, 600, 600, 750, 750, 750, 1000};
	const INT8 maxClickBonus = 10;

	// sevenfm: calc AimBonus from weapon
	INT16 sAimBonus = GetAimBonus(m_pSoldier, m_pWeapon, m_iRange, m_sAimTime);

	// sevenfm: calc AimBonus from gear (helmet/vest/pants/face slots)
	INT16 sGearAimBonus = 0;
	if (!m_fAltFireMode)
		sGearAimBonus = GetGearAimBonus(m_pSoldier, m_iRange, m_sAimTime);

	gsOCTHAimBonus = sAimBonus;
	gsOCTHAimGearBonus = sGearAimBonus;

	FLOAT dMaxBonus = 0.0f;
	if (gGameOptions.fNewTraitSystem)
	{
		INT16 sMaxWeaponAim = (20 + 20 * m_sGunStatus / 100 + sAimBonus + sGearAimBonus + m_bAccuracy);
		INT16 sMaxShooterAim = (40 + 40 * m_pSoldier->bBreath / 100) * (5 * EffectiveMarksmanship(m_pSoldier) + 20 * m_bExpLevel + EffectiveWisdom(m_pSoldier) + 100 * m_ubNumSkillTraits) / 1000;

		dMaxBonus = (sMaxWeaponAim + sMaxShooterAim) / 2.0f;

		gsOCTHMaxWeaponAim = sMaxWeaponAim;
		gsOCTHMaxShooterAim = sMaxShooterAim;
	}
	else
	{
		if (gGameExternalOptions.bAltAimEnabled)
			dMaxBonus = (20 * ((FLOAT)EffectiveMarksmanship(m_pSoldier) / 100)) + ((FLOAT)EffectiveMarksmanship(m_pSoldier) / 20 * m_pSoldier->stats.bExpLevel) + (m_bAccuracy * 2) + (NUM_SKILL_TRAITS(m_pSoldier, PROF_SNIPER_OT) * 10);
		else
			dMaxBonus = 20 + ((FLOAT)EffectiveMarksmanship(m_pSoldier) / 20 * m_pSoldier->stats.bExpLevel) + (m_bAccuracy * 2) + (NUM_SKILL_TRAITS(m_pSoldier, PROF_SNIPER_OT) * 10);
	}

	// sevenfm: penalty when aiming from alternative weapon holding
	if (m_fAltFireMode)
	{
		UINT8 ubAltHoldingPenalty = CalcAltHoldingPenalty(gGameExternalOptions.ubAltWeaponHoldingAimingPenalty);
		dMaxBonus = dMaxBonus * (100 - ubAltHoldingPenalty) / 100;
	}

	// sevenfm: penalty when having insufficient gun skill
	FLOAT dOldMaxBonus = dMaxBonus;
	if (m_ubSoldierSkill < m_ubGunDifficulty && m_pSoldier->IsSoldierPC())
		dMaxBonus = dMaxBonus * m_ubGunDifficulty / (2 * m_ubGunDifficulty - m_ubSoldierSkill);
	gsOCTHAimSkillPenalty = (INT16)(dMaxBonus - dOldMaxBonus);

	gsOCTHMaxAimBonus = (INT16)dMaxBonus;

	for (int i = 0; i < m_sAimTime; i++)
	{
		FLOAT dAimTimeBonus = __min((dMaxBonus * s_bonusProgression[i] / 1000), maxClickBonus);
		dMaxBonus -= dAimTimeBonus;
		gsOCTHAimTimeBonus += (INT32)floor(dAimTimeBonus + .5);
		m_iChance += (INT32)floor(dAimTimeBonus + .5);
	}
}

void OCTHCalculator::CalcAIDifficultyAndClassModifiers()
{
	if (!(m_pSoldier->flags.uiStatusFlags & SOLDIER_PC)) // if this is a computer AI controlled enemy
	{
		if (gGameOptions.ubDifficultyLevel == DIF_LEVEL_EASY)
		{
			// On easy, penalize all enemies by 5%
			m_iChance -= 5;
		}
		else
		{
			m_iChance += min(0, gbDiff[DIFF_ENEMY_TO_HIT_MOD][SoldierDifficultyLevel(m_pSoldier)]);
		}
	}

	// bonus CtH for militia
	if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_GREEN_MILITIA)
		m_iChance += ((m_iChance * gGameExternalOptions.sGreenMilitiaCtHBonusPercent) / 100);
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_REG_MILITIA)
		m_iChance += ((m_iChance * gGameExternalOptions.sRegularMilitiaCtHBonusPercent) / 100);
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE_MILITIA)
		m_iChance += ((m_iChance * gGameExternalOptions.sVeteranMilitiaCtHBonusPercent) / 100);

	// bonus for enemy
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR)
		m_iChance += ((m_iChance * gGameExternalOptions.sEnemyAdminCtHBonusPercent) / 100);
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ARMY)
		m_iChance += ((m_iChance * gGameExternalOptions.sEnemyRegularCtHBonusPercent) / 100);
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE)
		m_iChance += ((m_iChance * gGameExternalOptions.sEnemyEliteCtHBonusPercent) / 100);

	// SANDRO - option to make special NPCs stronger - chance to hit
	if (gGameExternalOptions.usSpecialNPCStronger > 0 && !m_pSoldier->IsSoldierPC()) // sevenfm: no bonus when in player team
	{
		switch (m_pSoldier->ubProfile)
		{
			case CARMEN:
			case QUEEN:
			case JOE:
			case ANNIE:
			case CHRIS:
			case KINGPIN:
			case TIFFANY:
			case T_REX:
			case DRUGGIST:
			case GENERAL:
			case JIM:
			case JACK:
			case OLAF:
			case RAY:
			case OLGA:
			case TYRONE:
			case MIKE:
				m_iChance += (m_iChance * gGameExternalOptions.usSpecialNPCStronger / 100);
				break;
		}
	}
}

void OCTHCalculator::CalcSituationalAndEquipmentModifiers()
{
	INT32 iPenalty = 0;

	if (m_pSoldier->IsGassed())
	{
		iPenalty = AIM_PENALTY_GASSED;
		gsOCTHGassedPenalty = -iPenalty;
		m_iChance -= iPenalty;
	}

	if (m_pSoldier->ubServiceCount > 0)
	{
		iPenalty = AIM_PENALTY_GETTINGAID;
		gsOCTHGettingAidPenalty = -iPenalty;
		m_iChance -= iPenalty;
	}

	if (m_pSoldier->aiData.bWoundShock)
	{
		INT16 sShockPenalty = m_pSoldier->aiData.bWoundShock * AIM_PENALTY_PER_SHOCK / 10;
		m_iChance -= sShockPenalty;
	}

	// IF CHANCE EXISTS, BUT SHOOTER IS INJURED
	if ((m_iChance > 0) && (m_pSoldier->stats.bLife < m_pSoldier->stats.bLifeMax))
	{
		// if bandaged, give 1/2 of the bandaged life points back into equation
		INT8 bBandaged = m_pSoldier->stats.bLifeMax - m_pSoldier->stats.bLife - m_pSoldier->bBleeding;

		// injury penalty is based on % damage taken (max 2/3rds chance)
		iPenalty = (m_iChance * 2 * (m_pSoldier->stats.bLifeMax - m_pSoldier->stats.bLife + (bBandaged / 2))) /
						(3 * m_pSoldier->stats.bLifeMax);

		// reduce injury penalty due to merc's experience level (he can take it!)
		iPenalty = (iPenalty * (100 - (10 * (m_bExpLevel - 1)))) / 100;
		gsOCTHInjuryPenalty = -iPenalty;
		m_iChance -= iPenalty;
	}

	// Equipment Modifiers
	iPenalty = GetGearToHitBonus(m_pSoldier);

	m_iChance += iPenalty;
	gsOCTHEquipmentToHit = iPenalty;

	INT16 moda = GetToHitBonus(m_pSoldier, m_pWeapon, m_iRange, m_ubLightLevel, m_ubStance == ANIM_PRONE && m_iRange > MIN_PRONE_RANGE, (UINT8)m_sAimTime);
	INT16 modb = GetToHitBonus(m_pSoldier, m_pWeapon, m_iRange, m_ubLightLevel, gAnimControl[m_pSoldier->usAnimState].ubEndHeight == ANIM_PRONE && m_iRange > MIN_PRONE_RANGE, (UINT8)m_sAimTime);

	iPenalty = (INT32)((gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100);

	// sevenfm: bonus 5% for mounted weapon (without bipod)
	if (m_pSoldier->DetermineHandlingMode(m_pWeapon) == WEAPON_HANDLING_NORMAL && m_pSoldier->IsWeaponMounted())
	{
		iPenalty += 5;
	}

	gsOCTHWeaponToHit = iPenalty;
	m_iChance += iPenalty;
}

void OCTHCalculator::CalcSuppressionModifiers()
{
	if (m_pTarget != NULL && m_pTarget->IsCowering() && gGameExternalOptions.ubAimPenaltyPerTargetShock > 0)
	{
		INT16 sCoweringPenalty = 0;
		INT8 ubAimPenaltyPerTargetShock = gGameExternalOptions.ubAimPenaltyPerTargetShock;

		if (gAnimControl[m_pTarget->usAnimState].ubHeight == ANIM_PRONE)
		{
			UINT8 ubCoweringDivisor = gGameExternalOptions.ubCoweringPenaltyDivisorProne;

			// sevenfm: always use max shock
			sCoweringPenalty = (gGameExternalOptions.ubMaxSuppressionShock * ubAimPenaltyPerTargetShock);
			sCoweringPenalty = sCoweringPenalty / ubCoweringDivisor;

			// scale with distance
			if (m_iRange < m_iLongRange)
				sCoweringPenalty = sCoweringPenalty * m_iRange / m_iLongRange;

			if (gGameExternalOptions.usMaxTargetCoweringPenalty > 0)
			{
				sCoweringPenalty = min(sCoweringPenalty, gGameExternalOptions.usMaxTargetCoweringPenalty);
			}
			sCoweringPenalty = max(1, sCoweringPenalty);

			m_iChance -= sCoweringPenalty;
		}
		else if (gAnimControl[m_pTarget->usAnimState].ubHeight == ANIM_CROUCH)
		{
			UINT8 ubCoweringDivisor = 1;
			switch (m_ubAimPos)
			{
				case AIM_SHOT_HEAD:
					ubCoweringDivisor = gGameExternalOptions.ubCoweringPenaltyDivisorCrouchedHead;
					break;
				case AIM_SHOT_TORSO:
				case AIM_SHOT_RANDOM:
				case AIM_SHOT_GLAND:
					ubCoweringDivisor = gGameExternalOptions.ubCoweringPenaltyDivisorCrouchedTorso;
					break;
				case AIM_SHOT_LEGS:
					ubCoweringDivisor = gGameExternalOptions.ubCoweringPenaltyDivisorCrouchedLegs;
					break;
			}

			// sevenfm: always use max shock
			sCoweringPenalty = (gGameExternalOptions.ubMaxSuppressionShock * ubAimPenaltyPerTargetShock);
			sCoweringPenalty = sCoweringPenalty / ubCoweringDivisor;

			// scale with distance
			if (m_iRange < m_iLongRange)
				sCoweringPenalty = sCoweringPenalty * m_iRange / m_iLongRange;

			if (gGameExternalOptions.usMaxTargetCoweringPenalty > 0)
			{
				sCoweringPenalty = min(sCoweringPenalty, gGameExternalOptions.usMaxTargetCoweringPenalty);
			}
			sCoweringPenalty = max(1, sCoweringPenalty);

			// HEADROCK HAM B2.8.1: Added formula to make sure that cowering target penalties
			// are not given when on the roof.
			if (m_pSoldier->pathing.bLevel == m_pTarget->pathing.bLevel && m_pSoldier->pathing.bLevel > 0)
				sCoweringPenalty = 0; // No cowering penalties when both are on the roof!
			else if (m_pSoldier->pathing.bLevel < m_pTarget->pathing.bLevel && gAnimControl[m_pTarget->usAnimState].ubHeight == ANIM_PRONE)
				sCoweringPenalty *= 2; // Much harder to shoot at anyone cowering above you.
			else if (m_pSoldier->pathing.bLevel > m_pTarget->pathing.bLevel)
				sCoweringPenalty /= 2; // Much easier to shoot at cowerers below you.

			m_iChance -= sCoweringPenalty;
		}

		gsOCTHCoweringPenalty = sCoweringPenalty;
	}
}

void OCTHCalculator::CalcScopeStabilityWeightAndMovementScalers()
{
	// stability penalty for scopes
	if (gGameExternalOptions.fScopeStabilityPenalty &&
		m_dScopeMagFactor > 1.0 &&
		!m_pSoldier->IsWeaponMounted())
	{
		INT32 iStabilityPenalty = (INT32)(m_dScopeMagFactor * m_dScopeMagFactor);

		// reduce at close range
		if (m_iRange < m_iLongRange)
		{
			iStabilityPenalty = iStabilityPenalty * m_iRange / m_iLongRange;
		}

		if (m_ubStance == ANIM_CROUCH)
		{
			iStabilityPenalty = iStabilityPenalty / 2;
		}
		else if (m_ubStance == ANIM_PRONE)
		{
			iStabilityPenalty = iStabilityPenalty / 4;
		}

		// experienced shooter can compensate, halve penalty with exp level 10 and effective dexterity 100
		iStabilityPenalty = iStabilityPenalty * 100 / (100 + 10 * m_bExpLevel * EffectiveDexterity(m_pSoldier, FALSE) / 100);

		INT32 iOldChance = m_iChance;
		m_iChance = m_iChance * 100 / (100 + iStabilityPenalty);
		gsOCTHScopeStabilityPenalty = iOldChance - m_iChance;
	}

	// sevenfm: weight OCTH penalty
	if (gGameExternalOptions.fOCTHWeightPenalty &&
		m_pSoldier->IsSoldierPC() &&
		m_ubStance > ANIM_PRONE &&
		!(gGameExternalOptions.fWeaponResting && m_pSoldier->IsWeaponMounted()) &&
		!m_pSoldier->IsTank() &&
		!m_pSoldier->IsRobot())
	{
		INT16 sStrength = EffectiveStrength(m_pSoldier, FALSE);
		INT16 sWeight = CalculateObjectWeight(m_pWeapon);

		if (Item[m_usInHand].twohanded)
		{
			// less strength needed when firing crouched or from hip
			if (m_ubStance == ANIM_CROUCH)
				sWeight = sWeight * 3 / 4;
			else if (m_fHipFiringMode)
				sWeight = sWeight / 2;
		}
		else
		{
			// more strength needed when firing with one hand
			if (m_fFastShotPistolMode || m_pSoldier->IsValidSecondHandShot())
				sWeight = sWeight * 2;
			else if (m_pSoldier->inv[SECONDHANDPOS].exists())
				sWeight += sWeight / 2;
		}

		INT16 sReqStrength = 50 + sWeight / 2;

		INT32 iPenalty = 0;
		if (sReqStrength > sStrength)
		{
			iPenalty = min(m_iRange / CELL_X_SIZE, sReqStrength - sStrength);
		}

		gsOCTHWeightPenalty = -iPenalty;
		m_iChance -= iPenalty;
	}

	// sevenfm: movement penalty as total %
	if (m_pTarget != NULL)
	{
		// sevenfm: 2% for each tile, 4% if running
		if (m_pTarget->bTilesMoved)
		{
			INT32 iPenaltyPercent = (INT32)(gGameExternalOptions.dMovementTilePenalty * m_pTarget->bTilesMoved);

			// increase penalty when using scope
			if (m_dScopeMagFactor > 1.0f)
			{
				iPenaltyPercent += (INT32)(iPenaltyPercent * m_dScopeMagFactor / 10.0f);
			}

			// experienced shooter can compensate to 3/4 penalty
			iPenaltyPercent -= iPenaltyPercent * m_pSoldier->stats.bExpLevel * EffectiveDexterity(m_pSoldier, FALSE) / (10 * 100 * 4);

			// modify for autofire with tracers
			if (m_pSoldier->bDoBurst > 1 && m_fTracer && !m_fSightBlocked)
			{
				iPenaltyPercent = m_ubTracerCount * iPenaltyPercent / (m_ubTracerCount + m_pSoldier->bDoBurst - 1);
			}

			// max penalty
			iPenaltyPercent = min(gGameExternalOptions.ubMaxMovementPenalty, iPenaltyPercent);

			// reduce penalty at close range
			if (m_iRange < m_iLongRange)
			{
				iPenaltyPercent = iPenaltyPercent * m_iRange / m_iLongRange;
			}

			gsOCTHPercentMovementPenalty = iPenaltyPercent;
			m_iChance -= m_iChance * iPenaltyPercent / 100;
		}
	}

	if (m_ubTargetID == NOBODY)
	{
		// penalty when shooting at tile
		INT32 iPenalty = 25;
		if (m_iRange < m_iLongRange)
		{
			iPenalty = iPenalty * m_iRange / m_iLongRange;
		}

		m_iChance -= m_iChance * iPenalty / 100;
	}

	// square penalty when shooting beyond sight range
	if (m_iEffSightRange > 0 &&
		m_iEffSightRange > m_sDistVis)
	{
		INT32 iOldChance = m_iChance;
		m_iChance = m_iChance * m_sDistVis * m_sDistVis / (m_iEffSightRange * m_iEffSightRange);
		gsOCTHBeyondSightPenalty = iOldChance - m_iChance;
	}
}

void OCTHCalculator::CalcFinalCapsAndClamp()
{
	// limit max chance from range and accuracy
	if (gGameExternalOptions.fLimitMaxCTH)
	{
		INT32 iNormalRange = m_iRange;

		// max chance at max normal range
		if (m_ubAimPos == AIM_SHOT_HEAD)
		{
			iNormalRange *= 2;
		}

		// apply gun condition
		iNormalRange += 10 * iNormalRange * (100 - m_sGunCondition) / 100;

		// apply accuracy modifier
		iNormalRange -= iNormalRange * m_iAccuracyModifier / 100;

		// find max chance for this gun's accuracy and condition
		INT32 iMaxChance = (INT32)(100 + 5 - 10 * iNormalRange / 100 + m_bAccuracy * iNormalRange / 200 + m_sAimTime - 4 + m_ubNumSkillTraits);

		iMaxChance = min(100, iMaxChance);
		iMaxChance = max(1, iMaxChance);

		gsOCTHEffRange = iNormalRange;
		gsOCTHMaxChance = iMaxChance;
		gsOCTHRawChance = m_iChance;

		// apply limit
		m_iChance = min(m_iChance, iMaxChance);
	}

	// Overheating modifier
	if (gGameExternalOptions.fWeaponOverheating && !m_fFlame)
	{
		INT32 iOldChance = m_iChance;
		m_iChance = (INT32)(m_iChance * 3.0f / (3.0f + min(1.0f, m_dOverheating * m_dOverheating)));
		gsOCTHOverheatingPenalty = iOldChance - m_iChance;
	}

	// Max range modifier. This needs to be here, near the end of the function to
	// guarantee that the max range penalty is properly calculated.
	if (m_iRange > m_iMaxRange)
	{
		// a bullet WILL travel that far if not blocked, but it's NOT accurate,
		// because beyond maximum range, the bullet drops rapidly
		// sevenfm: use square gradient
		INT32 iOldChance = m_iChance;
		m_iChance = m_iChance * (m_iMaxRange * m_iMaxRange) / (m_iRange * m_iRange);
		gsOCTHMaxRangePenalty = iOldChance - m_iChance;
	}

	// Adjust for Max and Min values
	m_iChance = max(m_iChance, gGameExternalOptions.ubMinimumCTH);
	m_iChance = min(m_iChance, gGameExternalOptions.ubMaximumCTH);

	// sevenfm: allow min cth 1% when not aiming at head and not shooting beyond weapon range
	if (m_iChance == 0 &&
		m_iRange <= m_iMaxRange &&
		m_ubAimPos != AIM_SHOT_HEAD)
	{
		m_iChance = 1;
	}

	gsOCTHChance = m_iChance;
}
