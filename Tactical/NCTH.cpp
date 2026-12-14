#ifdef PRECOMPILEDHEADERS
	#include "Tactical All.h"
#else
	#include "sgp.h"
	#include "NCTH.h"
	#include "Overhead.h"
	#include "Weapons.h"
	#include "Animation Control.h"
	#include "Handle UI.h"
	#include "Isometric Utils.h"
	#include "WorldMan.h"
	#include "math.h"
	#include "Points.h"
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
	#include "Drugs And Alcohol.h"
	#include "Campaign Types.h"
	#include "XML.h"
#endif

BOOLEAN gfNCTHCantSeeTarget;
BOOLEAN gfNCTHSightBlocked;
BOOLEAN gfNCTHAssistedShot;
INT32 giNCTHSightRange;
INT32 giNCTHEffSightRange;
INT16 gsNCTHDistVis;
INT16 gsNCTHDistVisNoScope;

BOOLEAN gfLogCTH = FALSE;

static const char *StanceStr(UINT8 ubStance)
{
	switch (ubStance)
	{
		case ANIM_STAND:
			return "standing";
		case ANIM_CROUCH:
			return "crouched";
		case ANIM_PRONE:
			return "prone";
		default:
			return "unknown";
	}
}

NCTHCalculator::NCTHCalculator(SOLDIERTYPE *pSoldier, INT32 sGridNo, INT16 sAimTime, UINT8 ubAimPos)
	: m_pSoldier(pSoldier)
	, m_sGridNo(sGridNo)
	, m_sAimTime(sAimTime)
	, m_ubAimPos(ubAimPos)
	, m_pInHand(NULL)
	, m_pWeapon(NULL)
	, m_usInHand(0)
	, m_usEffRange(0)
	, m_pTarget(NULL)
	, m_ubTargetID(NOBODY)
	, m_ubStance(ANIM_STAND)
	, m_bLightLevel(0)
	, m_iRange(0)
	, m_d2DDistance(0.0f)
	, m_iCloseRange(CELL_X_SIZE * DAY_VISION_RANGE)
	, m_fAltFireMode(FALSE)
	, m_fFlame(FALSE)
	, m_ubLaserType(0)
	, m_fLaserSight(FALSE)
	, m_sLaserBonus(0)
	, m_iSightRange(0)
	, m_iEffSightRange(0)
	, m_sDistVis(0)
	, m_fSightBlocked(FALSE)
	, m_fCantSeeTarget(FALSE)
	, m_fAssistedShot(FALSE)
	, m_fScopeMagFactor(1.0f)
	, m_fRangeModifier(1.0f)
	, m_fSpotter(FALSE)
	, m_sSpotterBonus(0)
	, m_fGunDifficulty(0.0f)
	, m_fBaseChance(0.0f)
	, m_fFinalChance(0.0f)
{
}

UINT32 NCTHCalculator::Calculate()
{
	Assert(m_pSoldier);

	ResetDebugGlobals();

	if (gfLogCTH) DebugCTHInfo(String("\nCalc NCTH for %s sGridNo %d AimTime %d AimPos %d", m_pSoldier->GetNameS().c_str(), m_sGridNo, m_sAimTime, m_ubAimPos));

	// sevenfm: blind soldier cannot aim
	if (m_pSoldier->stats.bMarksmanship == 0 || m_pSoldier->bBlindedCounter > 0)
	{
		return gGameExternalOptions.ubMinimumCTH;
	}

	InitContext();
	CalcSightAndScope();

	if (!CalcBaseCTH())
	{
		return gGameExternalOptions.ubMinimumCTH;
	}

	if (m_sAimTime > 0)
	{
		CalcAimCTH();
	}

	return CalcFinalClamp();
}

void NCTHCalculator::ResetDebugGlobals()
{
	gfNCTHCantSeeTarget = FALSE;
	gfNCTHSightBlocked = FALSE;
	gfNCTHAssistedShot = FALSE;

	giNCTHSightRange = 0;
	giNCTHEffSightRange = 0;
	gsNCTHDistVis = 0;
	gsNCTHDistVisNoScope = 0;
}

void NCTHCalculator::InitContext()
{
	// make sure the guy's actually got a weapon in his hand!
	m_pInHand = &(m_pSoldier->inv[m_pSoldier->ubAttackingHand]);
	Assert(m_pInHand);

	// Flugente: check for underbarrel weapons and use that object if necessary
	m_pWeapon = m_pSoldier->GetUsedWeapon(&(m_pSoldier->inv[m_pSoldier->ubAttackingHand]));
	Assert(m_pWeapon);

	// sevenfm: effective range
	m_usEffRange = Weapon[Item[m_pWeapon->usItem].ubClassIndex].usRange * GetPercentRangeBonus(m_pWeapon) / 10000 + GetRangeBonus(m_pWeapon);

	m_fAltFireMode = m_pSoldier->IsValidAlternativeFireMode(m_sAimTime, m_sGridNo);

	if (gfLogCTH) DebugCTHInfo(String("weapon in attacking hand %d, weapon used %d, effective range %d", m_pInHand->usItem, m_pWeapon->usItem, m_usEffRange));

	m_usInHand = m_pSoldier->usAttackingWeapon;
	gCTHDisplay.fMaxAimReached = FALSE;

	if (m_usInHand == FLAMETHROWER ||
		(AmmoTypes[(*m_pInHand)[0]->data.gun.ubGunAmmoType].ammoflag & AMMOFLAG_FLAME))
	{
		m_fFlame = TRUE;
		if (gfLogCTH) DebugCTHInfo(String("using flame ammo"));
	}

	// calculate actual range (in units, 10 units = 1 tile)
	m_iRange = GetRangeInCellCoordsFromGridNoDiff(m_pSoldier->sGridNo, m_sGridNo);
	FLOAT dDeltaX = (FLOAT)(CenterX(m_pSoldier->sGridNo) - CenterX(m_sGridNo));
	FLOAT dDeltaY = (FLOAT)(CenterY(m_pSoldier->sGridNo) - CenterY(m_sGridNo));
	m_d2DDistance = sqrt((dDeltaX * dDeltaX) + (dDeltaY * dDeltaY));

	// Find a target in the tile
	m_ubTargetID = WhoIsThere2(m_sGridNo, m_pSoldier->bTargetLevel);
	m_pTarget = SimpleFindSoldier(m_sGridNo, m_pSoldier->bTargetLevel);

	m_ubStance = gAnimControl[m_pSoldier->usAnimState].ubEndHeight;

	// Flugente: new feature: if the next tile in our sight direction has a height so that we could rest our weapon on it, we do that, thereby gaining the prone boni instead. This includes bipods
	if (gGameExternalOptions.fWeaponResting && m_pSoldier->IsWeaponMounted())
	{
		if (gfLogCTH) DebugCTHInfo(String("shooting mounted, use prone stance"));
		m_ubStance = ANIM_PRONE;
	}

	if (gfLogCTH) DebugCTHInfo(String("range to target %d, target ID %d, shooter stance %d %s", m_iRange, m_ubTargetID, m_ubStance, StanceStr(m_ubStance)));

	m_bLightLevel = LightTrueLevel(m_sGridNo, m_pSoldier->bTargetLevel);
	INT16 sFullLaserBonus;
	m_sLaserBonus = LaserBonus(m_pSoldier, m_pWeapon, m_iRange, m_bLightLevel, m_sAimTime, m_ubLaserType, sFullLaserBonus, m_fLaserSight);
}

void NCTHCalculator::CalcSightAndScope()
{
	INT32 iRealSight = 0;

	// CHRISL: We have a new way to do this using a global variable
	if (!m_fAltFireMode) // ignore scopes when firing from hip or on fast shot with pistol
		gbForceWeaponReady = true;

	// sevenfm: force day light level at target when using white laser type and we can see laser dot at this distance and light
	if (m_ubLaserType == LASER_TYPE_WHITE && m_sLaserBonus > 0 && (m_fLaserSight || m_fAltFireMode))
	{
		gbForceWhiteSpot = true;
	}

	if (m_ubTargetID != NOBODY)
	{
		// shooting at soldier
		iRealSight = SoldierToSoldierLineOfSightTest(m_pSoldier, MercPtrs[m_ubTargetID], TRUE, CALC_FROM_ALL_DIRS, m_ubAimPos);
		if (gfLogCTH) DebugCTHInfo(String("shooting at soldier [%d] %s, real sight %d", m_ubTargetID, MercPtrs[m_ubTargetID]->GetNameS().c_str(), iRealSight));
	}
	else
	{
		// shooting at tile
		iRealSight = SoldierTo3DLocationLineOfSightTest(m_pSoldier, m_sGridNo, m_pSoldier->bTargetLevel, m_pSoldier->bTargetCubeLevel, TRUE, CALC_FROM_ALL_DIRS);
		if (gfLogCTH) DebugCTHInfo(String("shooting at tile, real sight %d", iRealSight));
	}

	m_sDistVis = m_pSoldier->GetMaxDistanceVisible(m_sGridNo, m_pSoldier->bTargetLevel, CALC_FROM_ALL_DIRS) * CELL_X_SIZE;
	if (gfLogCTH) DebugCTHInfo(String("distance visible %d", m_sDistVis));

	if (m_ubTargetID != NOBODY)
	{
		// shooting at soldier
		m_iSightRange = SoldierToSoldierLineOfSightTest(m_pSoldier, MercPtrs[m_ubTargetID], TRUE, NO_DISTANCE_LIMIT, m_ubAimPos, false);
		if (gfLogCTH) DebugCTHInfo(String("shooting at soldier, sight range %d", m_iSightRange));
	}

	if (m_iSightRange == 0)
	{
		// didn't do a bodypart-based test or can't see specific body part aimed at
		m_iSightRange = SoldierTo3DLocationLineOfSightTest(m_pSoldier, m_sGridNo, m_pSoldier->bTargetLevel, m_pSoldier->bTargetCubeLevel, TRUE, NO_DISTANCE_LIMIT, false);
		if (gfLogCTH) DebugCTHInfo(String("shooting at tile or can't see bodypart, check sight to location %d", m_iSightRange));
	}
	gbForceWeaponReady = false;

	// CHRIS: This next value needs to be determined with no vision modifiers from our weapon
	gbForceWeaponNotReady = true;
	INT16 sDistVisNoScope = m_pSoldier->GetMaxDistanceVisible(m_sGridNo, m_pSoldier->bTargetLevel, CALC_FROM_ALL_DIRS) * CELL_X_SIZE;
	if (gfLogCTH) DebugCTHInfo(String("distance visible without scope %d", sDistVisNoScope));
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

	if (m_fSightBlocked)
	{
		if (gfLogCTH) DebugCTHInfo(String("sight blocked"));
	}
	if (m_fCantSeeTarget)
	{
		if (gfLogCTH) DebugCTHInfo(String("can't see target"));
	}

	FLOAT scopeRangeMod = 0.0f;
	// Flugente: blind soldiers have sDistVisNoScope = 0...
	if (sDistVisNoScope)
		scopeRangeMod = (float)m_sDistVis / (float)sDistVisNoScope; // percentage DistVis has been enhanced due to an attached scope

	if (scopeRangeMod > 0)
		m_iEffSightRange = (INT32)(m_iSightRange / scopeRangeMod);
	else
		m_iEffSightRange = m_iSightRange;

	if (gfLogCTH) DebugCTHInfo(String("scope range modifier %.2f, effective sight range %d", scopeRangeMod, m_iEffSightRange));

	if (m_iEffSightRange > 0)
	{
		// some traits can reduce effective sight range to target
		if (gGameOptions.fNewTraitSystem)
		{
			if (HAS_SKILL_TRAIT(m_pSoldier, SNIPER_NT))
			{
				m_iEffSightRange -= ((gSkillTraitValues.ubSNEffRangeToTargetReduction * NUM_SKILL_TRAITS(m_pSoldier, SNIPER_NT)) * m_iEffSightRange) / 100;
				if (gfLogCTH) DebugCTHInfo(String("sniper bonus, effective sight range %d", max(m_iEffSightRange, 1)));
			}
		}
		else if (HAS_SKILL_TRAIT(m_pSoldier, PROF_SNIPER_OT))
		{
			m_iEffSightRange -= ((gbSkillTraitBonus[PROF_SNIPER_OT] * NUM_SKILL_TRAITS(m_pSoldier, PROF_SNIPER_OT)) * m_iEffSightRange) / 100;
			if (gfLogCTH) DebugCTHInfo(String("sniper bonus, effective sight range %d", max(m_iEffSightRange, 1)));
		}
		m_iEffSightRange = max(m_iEffSightRange, 1);
	}

	// CHRISL: There are conditions where iEffSightRange can still return 0. If that happens, the result is that "impossible" shots are actually easier then
	// simply "really hard" shots. As a result, if we can't see the target and we have a 0 sight range, we need to create an iEffSightRange based on iRange.
	if (m_iEffSightRange == 0)
	{
		m_iEffSightRange = max((INT16)(m_sDistVis * 1.5), m_iRange * 2);
		if (gfLogCTH) DebugCTHInfo(String("zero effective sight range, use range based formula instead, effective sight range %d", m_iEffSightRange));
	}

	// check if our friend can see this opponent
	if (m_ubTargetID != NOBODY &&
		m_fCantSeeTarget &&
		gbPublicOpplist[m_pSoldier->bTeam][m_ubTargetID] == SEEN_CURRENTLY)
	{
		m_fAssistedShot = TRUE;
		if (gfLogCTH) DebugCTHInfo(String("assisted shot"));
	}

	gfNCTHCantSeeTarget = m_fCantSeeTarget;
	gfNCTHSightBlocked = m_fSightBlocked;
	gfNCTHAssistedShot = m_fAssistedShot;

	giNCTHSightRange = m_iSightRange;
	giNCTHEffSightRange = m_iEffSightRange;
	gsNCTHDistVis = m_sDistVis;
	gsNCTHDistVisNoScope = sDistVisNoScope;

	// Are we using a scope? If so, what's the range factor?
	if (!m_fAltFireMode) // ignore scopes when firing from hip/fast shot from pistol
	{
		m_fScopeMagFactor = GetBestScopeMagnificationFactor(m_pSoldier, &(m_pSoldier->inv[m_pSoldier->ubAttackingHand]), m_d2DDistance);
		m_fRangeModifier = GetScopeRangeMultiplier(m_pSoldier, &(m_pSoldier->inv[m_pSoldier->ubAttackingHand]), (FLOAT)m_iRange);
		if (gfLogCTH) DebugCTHInfo(String("regular shot, scope mag factor %.2f range modifier %.2f", m_fScopeMagFactor, m_fRangeModifier));
	}
	else
	{
		m_fScopeMagFactor = 1.0f;
		// we are shooting from hip so SCOPE_RANGE_MULTIPLIER cannot be applied
		m_fRangeModifier = 1.0f;
		if (gfLogCTH) DebugCTHInfo(String("shooting from hip, scope mag factor %.2f range modifier %.2f", m_fScopeMagFactor, m_fRangeModifier));
	}
}

BOOLEAN NCTHCalculator::CalcBaseCTH()
{
	FLOAT fBaseModifier = 0.0f;

	// First calculate the basic value for BASE CTH by factoring in all the character's skills.
	m_fBaseChance = CalcBaseAttributeBonus();
	if (gfLogCTH) DebugCTHInfo(String("base chance %.2f", m_fBaseChance));

	// this shooter will never hit anything
	if (m_fBaseChance <= gGameExternalOptions.ubMinimumCTH)
	{
		if (gfLogCTH) DebugCTHInfo(String("return MINIMUM_POSSIBLE_CTH, base chance %d", gGameExternalOptions.ubMinimumCTH));
		return FALSE;
	}

	// Flugente: if we are a sniper and a spotter from our team spots the targeted location, we receive a powerful cth bonus
	if (gGameOptions.fNewTraitSystem &&
		Weapon[m_usInHand].ubWeaponType == GUN_SN_RIFLE &&
		HAS_SKILL_TRAIT(m_pSoldier, SNIPER_NT))
	{
		m_sSpotterBonus = GridNoSpotterCTHBonus(m_pSoldier, m_sGridNo, m_pSoldier->bTeam);

		if (m_sSpotterBonus > 0)
		{
			m_fSpotter = TRUE;
			if (gfLogCTH) DebugCTHInfo(String("using spotter, bonus %d", m_sSpotterBonus));
		}
	}

	// Add a flat Base bonus from the item and its attachments.
	INT32 imoda = GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_FLATBASE);
	INT32 imodb = GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_FLATBASE);
	FLOAT base_flat_bonus = (FLOAT)((gGameExternalOptions.ubProneModifierPercentage * imoda + (100 - gGameExternalOptions.ubProneModifierPercentage) * imodb) / 100);
	if (gfLogCTH) DebugCTHInfo(String("flat base bonus from item and attachments, modA %d, modB %d, bonus %.2f, base chance %.2f", imoda, imodb, base_flat_bonus, m_fBaseChance));
	m_fBaseChance += base_flat_bonus;

	// get bonus from effects lasting on the shooter (morale, injury, shock etc.)
	FLOAT base_shooter_bonus = CalcBaseEffectBonus();
	fBaseModifier += base_shooter_bonus;
	if (gfLogCTH) DebugCTHInfo(String("base shooter bonus %.2f, base modifier %.2f", base_shooter_bonus, fBaseModifier));

	// Handling value modified by ini
	UINT8 ubModifiedHandling = Weapon[m_usInHand].ubHandling;
	if (Item[m_usInHand].usItemClass == IC_GUN)
		ubModifiedHandling = (UINT8)(ubModifiedHandling * gItemSettings.fHandlingModifierGun[Weapon[m_usInHand].ubWeaponType]);
	else if (Item[m_usInHand].usItemClass == IC_LAUNCHER)
		ubModifiedHandling = (UINT8)(ubModifiedHandling * gItemSettings.fHandlingModifierLauncher);

	if (gfLogCTH) DebugCTHInfo(String("modified handling %d", ubModifiedHandling));

	// Calculate how easy it is to handle the weapon
	m_fGunDifficulty = (FLOAT)ubModifiedHandling;
	m_fGunDifficulty *= (FLOAT)(100 / APBPConstants[AP_MAXIMUM]); // Adjust for 100AP/25AP

	if (gfLogCTH) DebugCTHInfo(String("gun base difficulty %.2f, gun aim difficulty %.2f", m_fGunDifficulty, m_fGunDifficulty));

	// get bonus from weapon handling
	FLOAT base_weapon_bonus = CalcBaseWeaponBonus();
	fBaseModifier += base_weapon_bonus;
	if (gfLogCTH) DebugCTHInfo(String("base weapon bonus %.2f, base modifier %.2f", base_weapon_bonus, fBaseModifier));

	// get special bonus (enemy/militia bonus, special characters, game difficulty bonus etc.)
	FLOAT base_special_bonus = CalcBaseSpecialBonus();
	fBaseModifier += base_special_bonus;
	if (gfLogCTH) DebugCTHInfo(String("base special bonus %.2f, base modifier %.2f", base_special_bonus, fBaseModifier));

	// get target specific bonus
	FLOAT base_target_bonus = CalcBaseTargetBonus();
	fBaseModifier += base_target_bonus;
	if (gfLogCTH) DebugCTHInfo(String("base target bonus %.2f, base modifier %.2f", base_target_bonus, fBaseModifier));

	// CHRISL: Applying the Gear AimBonus (penalty) here, and directly to fBaseModifier as a flat penalty, instead of altering iEffSightRange above.
	FLOAT base_gear_bonus = GetGearAimBonus(m_pSoldier, m_iSightRange, m_sAimTime);
	fBaseModifier += base_gear_bonus;
	if (gfLogCTH) DebugCTHInfo(String("base gear bonus %.2f, base modifier %.2f", base_gear_bonus, fBaseModifier));

	// sevenfm: apply laser bonus to base aiming
	FLOAT base_laser_bonus = m_sLaserBonus;
	fBaseModifier += base_laser_bonus;
	if (gfLogCTH) DebugCTHInfo(String("base laser bonus %.2f, base modifier %.2f", base_laser_bonus, fBaseModifier));

	// Finish BASE CTH calculation:
	if (fBaseModifier > 0)
		m_fBaseChance = m_fBaseChance * (100 + fBaseModifier) / 100;
	else
		m_fBaseChance = m_fBaseChance * 100 / (100 - fBaseModifier);

	m_fBaseChance = max(m_fBaseChance, 0);
	m_fBaseChance = min(m_fBaseChance, 100);

	m_fFinalChance = m_fBaseChance;
	if (gfLogCTH) DebugCTHInfo(String("final base chance %.2f", m_fBaseChance));

	return TRUE;
}

void NCTHCalculator::CalcAimCTH()
{
	if (gfLogCTH) DebugCTHInfo(String("calculate aiming bonus, aim time %d", m_sAimTime));

	UINT32 uiBestScopeRange = (UINT32)(m_fScopeMagFactor * gGameCTHConstants.NORMAL_SHOOTING_DISTANCE * m_fRangeModifier);
	if (gfLogCTH) DebugCTHInfo(String("best scope range %d", uiBestScopeRange));

	FLOAT fAimModifier = 0.0f;

	// get attribute based aiming value.
	// This is also the CTH cap, the absolute maximum CTH a shooter can get.
	FLOAT fAimChance = CalcAimAttributeBonus();
	if (gfLogCTH) DebugCTHInfo(String("aim chance %.2f", fAimChance));

	// sevenfm: improve aiming at close range
	if (gGameSettings.fOptions[TOPTION_EXTRA_CLOSE_AIM] &&
		!m_pSoldier->InShock() &&
		fAimChance < 100 &&
		m_iRange < (INT32)gGameCTHConstants.NORMAL_SHOOTING_DISTANCE * 2)
	{
		FLOAT iCloseAimBonus = 50;

		// linear scaling down to zero beyond NORMAL_SHOOTING_DISTANCE
		if (m_iRange > (INT32)gGameCTHConstants.NORMAL_SHOOTING_DISTANCE)
		{
			iCloseAimBonus = iCloseAimBonus * (gGameCTHConstants.NORMAL_SHOOTING_DISTANCE * 2 - m_iRange) / gGameCTHConstants.NORMAL_SHOOTING_DISTANCE;
		}

		// help aiming at close range
		fAimChance = iCloseAimBonus + fAimChance * (100 - iCloseAimBonus) / 100;
		if (gfLogCTH) DebugCTHInfo(String("close range aim %.2f, aim chance %.2f", iCloseAimBonus, fAimChance));
	}

	// get direct AimChance bonus for traits (throwing, sniper etc.)
	FLOAT fDifference = 99 - fAimChance;
	FLOAT aim_trait = CalcAimTraitBonus(fAimChance, fDifference, uiBestScopeRange);
	fAimChance += aim_trait;
	if (gfLogCTH) DebugCTHInfo(String("aim trait bonus %.2f, aim chance %.2f", aim_trait, fAimChance));

	// Add percent-based modifier from the gun and its attachments
	FLOAT moda = (FLOAT)(fAimChance * GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_PERCENTCAP) / 100);
	FLOAT modb = (FLOAT)(fAimChance * GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTCAP) / 100);
	FLOAT aim_gun = (FLOAT)((gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100);
	fAimChance += aim_gun;

	// sevenfm: take into account armour modifiers
	FLOAT aim_armour = 0.0f;
	for (UINT8 ubInvPos = HELMETPOS; ubInvPos <= LEGPOS; ubInvPos++)
	{
		OBJECTTYPE *pArmourObj = &(m_pSoldier->inv[ubInvPos]);
		if (pArmourObj->exists())
		{
			FLOAT armourModA = (FLOAT)(fAimChance * GetObjectModifier(m_pSoldier, pArmourObj, m_ubStance, ITEMMODIFIER_PERCENTCAP) / 100);
			FLOAT armourModB = (FLOAT)(fAimChance * GetObjectModifier(m_pSoldier, pArmourObj, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTCAP) / 100);
			aim_armour = (FLOAT)((gGameExternalOptions.ubProneModifierPercentage * armourModA + (100 - gGameExternalOptions.ubProneModifierPercentage) * armourModB) / 100);
			fAimChance += aim_armour;
		}
	}
	if (gfLogCTH) DebugCTHInfo(String("aim gun bonus %.2f, aim armour bonus %.2f aim chance %.2f", aim_gun, aim_armour, fAimChance));

	FLOAT base_laser_bonus = m_sLaserBonus;
	fAimModifier += base_laser_bonus;
	if (gfLogCTH) DebugCTHInfo(String("aim laser bonus %.2f, aim modifier %.2f", base_laser_bonus, fAimModifier));

	// get aimbonus from effects lasting on the shooter
	FLOAT aim_shooter = CalcAimEffectBonus();
	fAimModifier += aim_shooter;
	if (gfLogCTH) DebugCTHInfo(String("aim shooter bonus %.2f, aim modifier %.2f", aim_shooter, fAimModifier));

	// get aimbonus from weapon handling
	FLOAT aim_handling = CalcAimWeaponBonus();
	fAimModifier += aim_handling;
	if (gfLogCTH) DebugCTHInfo(String("aim weapon handling bonus %.2f, aim modifier %.2f", aim_handling, fAimModifier));

	// get special aimbonus (game difficulty etc.)
	FLOAT aim_special = CalcAimSpecialBonus();
	fAimModifier += aim_special;
	if (gfLogCTH) DebugCTHInfo(String("aim special bonus %.2f, aim modifier %.2f", aim_special, fAimModifier));

	// apply bonus from traits
	// Flugente: moved trait modifiers into a member function
	UINT8 targetprofile = NO_PROFILE;
	if (m_pTarget && m_pTarget->ubProfile != NO_PROFILE)
		targetprofile = m_pTarget->ubProfile;

	FLOAT aim_traits = m_pSoldier->GetTraitCTHModifier(m_usInHand, m_sAimTime, targetprofile);
	fAimModifier += aim_traits;
	if (gfLogCTH) DebugCTHInfo(String("aim traits bonus %.2f, aim modifier %.2f", aim_traits, fAimModifier));

	// Flugente: backgrounds
	if (m_pTarget && m_pTarget->bTeam == CREATURE_TEAM)
	{
		FLOAT aim_creature = m_pSoldier->GetBackgroundValue(BG_PERC_CTH_CREATURE);
		fAimModifier += aim_creature;
		if (gfLogCTH) DebugCTHInfo(String("aim background bonus %.2f, aim modifier %.2f", aim_creature, fAimModifier));
	}

	// Flugente: if we are a sniper and a spotter from our team spots the targeted location, we receive a powerful cth bonus
	if (m_sSpotterBonus > 0)
	{
		FLOAT aim_spotter = m_sSpotterBonus;
		fAimModifier += aim_spotter;
		if (gfLogCTH) DebugCTHInfo(String("aim spotter bonus %.2f, aim modifier %.2f", aim_spotter, fAimModifier));
	}

	// get aimbonus from target
	FLOAT aim_target = CalcAimTargetBonus();
	fAimModifier += aim_target;
	if (gfLogCTH) DebugCTHInfo(String("aim target bonus %.2f, aim modifier %.2f", aim_target, fAimModifier));

	// sevenfm: it's harder to aim at head
	if (m_ubAimPos == AIM_SHOT_HEAD)
	{
		FLOAT aim_head = -(FLOAT)gGameExternalOptions.ubNCTHHeadPenalty;
		fAimModifier += aim_head;
		if (gfLogCTH) DebugCTHInfo(String("aim head bonus %.2f, aim modifier %.2f", aim_head, fAimModifier));
	}

	// sevenfm: it's harder to aim beyond weapon range
	if (m_iRange > m_usEffRange)
	{
		FLOAT aim_out_range = max(-25.0f, (-100.0f) * (m_iRange - m_usEffRange) / m_usEffRange);
		fAimModifier += aim_out_range;
		if (gfLogCTH) DebugCTHInfo(String("aim out of range bonus %.2f, aim modifier %.2f", aim_out_range, fAimModifier));
	}

	// sevenfm: penalty from target movement
	fAimModifier += CalcAimTargetMovementModifier();

	// empty tile, obstacles, and close-range scope penalties
	fAimModifier += CalcAimEmptyTileObstacleAndScopeModifier(uiBestScopeRange);

	// Make sure cap is within limits
	fAimChance = max(fAimChance, max(0.0f, m_fBaseChance));
	fAimChance = min(fAimChance, gGameExternalOptions.ubMaximumCTH);

	if (gfLogCTH) DebugCTHInfo(String("aim cap between %.2f and %d, aim chance %.2f", max(0.0f, m_fBaseChance), gGameExternalOptions.ubMaximumCTH, fAimChance));

	// Now figure out the distance between the Base CTH and the CTH Cap. This is the distance we'll potentially
	// cover when applying the maximum number of aiming clicks for this gun.
	FLOAT fMaxAimBonus = fAimChance - m_fBaseChance;

	fMaxAimBonus = (FLOAT)((fMaxAimBonus * (100 + fAimModifier)) / 100);
	fMaxAimBonus = max(0, fMaxAimBonus); // can't get less than 0 points for aiming...

	if (gfLogCTH) DebugCTHInfo(String("max aim bonus %.2f", fMaxAimBonus));

	// Now let's find out how many CTH points we get per aiming level.
	UINT8 ubAllowedAimingLevels = AllowedAimingLevels(m_pSoldier, m_sGridNo);
	if (gfLogCTH) DebugCTHInfo(String("allowed aim levels %d", ubAllowedAimingLevels));

	if (m_sAimTime == ubAllowedAimingLevels)
		gCTHDisplay.fMaxAimReached = TRUE;

	FLOAT dAimFractionsDivisor = 0.0;
	for (UINT8 cnt = 0; cnt < ubAllowedAimingLevels; cnt++)
	{
		dAimFractionsDivisor += (cnt + 1);
	}
	if (gfLogCTH) DebugCTHInfo(String("aim fraction divisor %.2f", dAimFractionsDivisor));

	FLOAT fAimPoints = 0;
	// Gemini: guard against division by zero when AllowedAimingLevels returns 0
	FLOAT fAimPointFraction = (dAimFractionsDivisor > 0.0f) ? (FLOAT)((FLOAT)fMaxAimBonus / dAimFractionsDivisor) : 0.0f;
	for (UINT8 x = 0; x < m_sAimTime; x++)
	{
		if (x < ubAllowedAimingLevels)
		{
			fAimPoints += fAimPointFraction * (ubAllowedAimingLevels - x);
		}
		// Add Flat Modifier from the weapon and its attachments
		INT32 flatModA = GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_FLATAIM);
		INT32 flatModB = GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_FLATAIM);
		fAimPoints += (FLOAT)((gGameExternalOptions.ubProneModifierPercentage * flatModA + (100 - gGameExternalOptions.ubProneModifierPercentage) * flatModB) / 100);
		if (gfLogCTH) DebugCTHInfo(String("apply aim click %d, flat aim modA %d, modB %d, aim points %.2f", x + 1, flatModA, flatModB, fAimPoints));
	}
	if (gfLogCTH) DebugCTHInfo(String("final aim points %.2f", fAimPoints));

	// Finally, add the appropriate number of CTH points to our chance-to-hit, and limit it into good values.
	if (gfLogCTH) DebugCTHInfo(String("aim chance %.2f, base chance %.2f", fAimChance, m_fBaseChance));

	m_fFinalChance = max(m_fBaseChance + (INT32)fAimPoints, m_fBaseChance);
	if (gfLogCTH) DebugCTHInfo(String("apply max (BaseChance + AimPoints, BaseChance), FinalChance %.2f", m_fFinalChance));

	m_fFinalChance = min(m_fFinalChance, (INT32)fAimChance);
	if (gfLogCTH) DebugCTHInfo(String("apply min (FinalChance, AimChance), FinalChance %.2f", m_fFinalChance));

	if (gfLogCTH) DebugCTHInfo(String("final chance %.2f", m_fFinalChance));
}

UINT32 NCTHCalculator::CalcFinalClamp()
{
	// Impose global limits.
	// Flugente: backgrounds
	m_fFinalChance = min(m_fFinalChance, min(100, gGameExternalOptions.ubMaximumCTH + (UINT8)(m_pSoldier->GetBackgroundValue(BG_PERC_CTH_MAX))));
	m_fFinalChance = max(m_fFinalChance, gGameExternalOptions.ubMinimumCTH);
	if (gfLogCTH) DebugCTHInfo(String("apply background limits, final chance %.2f", m_fFinalChance));

	return (INT32)m_fFinalChance;
}

FLOAT NCTHCalculator::CalcBaseAttributeBonus() const
{
	INT8 bExperience = EffectiveExpLevel(m_pSoldier, TRUE);
	INT8 bMarksmanship = EffectiveMarksmanship(m_pSoldier);
	INT16 bDexterity = EffectiveDexterity(m_pSoldier, FALSE);
	INT16 bWisdom = EffectiveWisdom(m_pSoldier);

	BOOLEAN fRobot = FALSE;

	if (m_pSoldier->IsRobot() && m_pSoldier->GetRobotController())
	{
		SOLDIERTYPE *pSoldierController = m_pSoldier->GetRobotController();
		if (pSoldierController)
		{
			fRobot = TRUE;

			bExperience = EffectiveExpLevel(pSoldierController, TRUE);
			bMarksmanship = EffectiveMarksmanship(pSoldierController);
			bDexterity = EffectiveDexterity(pSoldierController, FALSE);
			bWisdom = EffectiveWisdom(pSoldierController);
		}
	}

	// this shooter will never hit anything
	if (bMarksmanship == 0 || bDexterity == 0)
	{
		if (gfLogCTH) DebugCTHInfo(String("shooter has zero skill, return min value %d", gGameExternalOptions.ubMinimumCTH));
		return gGameExternalOptions.ubMinimumCTH;
	}

	if (gfLogCTH) DebugCTHInfo(String("fLaserSight %d fAltFireMode %d ", m_fLaserSight, m_fAltFireMode));

	// sevenfm: use dexterity as main stat when aiming by laser or using robot controller
	if (m_fLaserSight || m_fAltFireMode || fRobot)
	{
		INT16 sOldValue = bDexterity;
		bDexterity = bMarksmanship;
		bMarksmanship = sOldValue;
	}

	FLOAT fTotalCoeff = gGameCTHConstants.BASE_EXP + gGameCTHConstants.BASE_MARKS + gGameCTHConstants.BASE_DEX + gGameCTHConstants.BASE_WIS;
	FLOAT fCombinedSkill = gGameCTHConstants.BASE_EXP * bExperience * 10 + gGameCTHConstants.BASE_MARKS * bMarksmanship + gGameCTHConstants.BASE_DEX * bDexterity + gGameCTHConstants.BASE_WIS * bWisdom;

	// Divide by the total coefficient value.
	fCombinedSkill = fCombinedSkill / fTotalCoeff;

	// At this point we have a value of 1 to 100.
	// sevenfm: increase base skill
	fCombinedSkill /= 2.0f;

	if (gfLogCTH) DebugCTHInfo(String("bExperience %d bMarksmanship %d bDexterity %d bWisdom %d fTotalCoeff %.2f fCombinedSkill %.2f", bExperience, bMarksmanship, bDexterity, bWisdom, fTotalCoeff, fCombinedSkill));

	return fCombinedSkill;
}

FLOAT NCTHCalculator::CalcBaseEffectBonus() const
{
	FLOAT fBaseModifier = 0;

	// MORALE
	INT8 iCurrentMorale = GetMoraleModifier(m_pSoldier);
	if (iCurrentMorale > 0)
	{
		fBaseModifier += (FLOAT)(iCurrentMorale * gGameCTHConstants.BASE_HIGH_MORALE);
	}
	else if (iCurrentMorale < 0)
	{
		fBaseModifier += (FLOAT)(iCurrentMorale * gGameCTHConstants.BASE_LOW_MORALE);
	}

	// INJURY
	if (m_pSoldier->stats.bLife < m_pSoldier->stats.bLifeMax)
	{
		FLOAT fTempPenalty = gGameCTHConstants.BASE_INJURY;

		// Bleeding damage is used as a percentage off the Max Life, giving a penalty of up to BASE_INJURY.
		fBaseModifier += (FLOAT)(m_pSoldier->bBleeding * fTempPenalty) / m_pSoldier->stats.bLifeMax;

		// Bandage damage is used similarly, but is only 1/3 as bad.
		INT8 bBandaged = m_pSoldier->stats.bLifeMax - m_pSoldier->stats.bLife - m_pSoldier->bBleeding;
		fBaseModifier += ((bBandaged * fTempPenalty) / m_pSoldier->stats.bLifeMax) / 3;
	}

	// FATIGUE
	fBaseModifier += (gGameCTHConstants.BASE_FATIGUE * (100 - m_pSoldier->bBreath)) / 100;

	// DRUNKNESS
	INT8 iDrunkness = GetDrunkLevel(m_pSoldier);
	if (iDrunkness > 0)
	{
		if (m_pSoldier->HasBackgroundFlag(BACKGROUND_RUSSIAN_VODKA))
		{
			if (iDrunkness != HUNGOVER)
				fBaseModifier -= gGameCTHConstants.BASE_DRUNK[iDrunkness - 1];
			else
				fBaseModifier += gGameCTHConstants.BASE_DRUNK[iDrunkness - 1] * 2;
		}
		else
		{
			fBaseModifier += gGameCTHConstants.BASE_DRUNK[iDrunkness - 1];
		}
	}

	// GASSED
	if (m_pSoldier->IsGassed())
	{
		fBaseModifier += gGameCTHConstants.BASE_GASSED;
	}

	// BEING BANDAGED
	if (m_pSoldier->ubServiceCount > 0)
	{
		fBaseModifier += gGameCTHConstants.BASE_BEING_BANDAGED;
	}

	// SHOCK (SHOOTER)
	if (m_pSoldier->aiData.bWoundShock)
	{
		FLOAT fTempPenalty = gGameCTHConstants.BASE_SHOCK;
		FLOAT fShockPercentage = (FLOAT)m_pSoldier->aiData.bWoundShock;
		fBaseModifier += (fTempPenalty * fShockPercentage) / 100;
	}

	return fBaseModifier;
}

FLOAT NCTHCalculator::CalcBaseWeaponBonus() const
{
	FLOAT fBaseModifier = 0;
	FLOAT fGunBaseDifficulty = m_fGunDifficulty;

	// FIRING FROM ALTERNATIVE WEAPON HOLDING (faster shot, less accuracy)
	if (m_fAltFireMode)
	{
		FLOAT fPenalty = gGameExternalOptions.ubAltWeaponHoldingCtHPenalty;
		// sevenfm: reduce penalty for hunter when using shotgun
		if (gGameOptions.fNewTraitSystem && m_pWeapon && HAS_SKILL_TRAIT(m_pSoldier, RANGER_NT) &&
			Weapon[m_pWeapon->usItem].ubWeaponType == GUN_SHOTGUN)
		{
			fPenalty = fPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, RANGER_NT)) / 4;
		}
		// sevenfm: reduce penalty for technician using flamethrower
		if (gGameOptions.fNewTraitSystem && m_pWeapon && HAS_SKILL_TRAIT(m_pSoldier, TECHNICIAN_NT) &&
			(m_pWeapon->usItem == FLAMETHROWER || AmmoTypes[(*m_pWeapon)[0]->data.gun.ubGunAmmoType].ammoflag & AMMOFLAG_FLAME))
		{
			fPenalty = fPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, TECHNICIAN_NT)) / 4;
		}
		fBaseModifier -= fPenalty;
		if (gfLogCTH) DebugCTHInfo(String("using alt holding, base modifier %.2f", fBaseModifier));
	}

	// FIRING 1-HANDED WEAPONS
	if (!(Item[m_usInHand].twohanded)) // JMich todo: underbarrel
	{
		if (m_pSoldier->inv[SECONDHANDPOS].exists() != false)
		{
			if (m_pSoldier->IsValidSecondHandShot())
			{
				// Penalty for shooting two pistols. Ambidextrous trait halves this.
				FLOAT fTempPenalty = (gGameCTHConstants.BASE_TWO_GUNS * fGunBaseDifficulty) - fGunBaseDifficulty;
				if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXTROUS_NT))
				{
					fTempPenalty = fTempPenalty * (100 - gSkillTraitValues.ubAMPenaltyDoubleReduction) / 100;
				}
				else if (!gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXT_OT))
				{
					fTempPenalty = 0;
				}

				fGunBaseDifficulty += fTempPenalty;
				if (gfLogCTH) DebugCTHInfo(String("firing two pistols, base modifier %.2f", fGunBaseDifficulty));
			}
			else
			{
				// Flugente: Ambidextrous trait lowers penalty
				FLOAT fTempPenalty = (gGameCTHConstants.BASE_ONE_HANDED * fGunBaseDifficulty) - fGunBaseDifficulty;
				if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXTROUS_NT))
					fTempPenalty = fTempPenalty * (100 - gSkillTraitValues.ubAMPenaltyDoubleReduction) / 100;
				else if (!gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXT_OT))
					fTempPenalty = 0;

				fGunBaseDifficulty += fTempPenalty;
				if (gfLogCTH) DebugCTHInfo(String("holding something in other hand, base modifier %.2f", fGunBaseDifficulty));
			}
		}
	}

	// HEAVY WEAPON in OLD trait system
	if (Item[m_usInHand].rocketlauncher && !(gGameOptions.fNewTraitSystem))
	{
		// Penalty for shooting heavy weapons (launchers). Heavy Weapons skill halves this, once per skill level.
		FLOAT fTempPenalty = (gGameCTHConstants.BASE_HEAVY_WEAPON * fGunBaseDifficulty) - fGunBaseDifficulty;

		for (INT32 x = 0; x < NUM_SKILL_TRAITS(m_pSoldier, HEAVY_WEAPS_OT); x++)
		{
			fTempPenalty /= 2;
		}

		fGunBaseDifficulty += fTempPenalty;
		if (gfLogCTH) DebugCTHInfo(String("firing rocket launcher, old system, base modifier %.2f", fGunBaseDifficulty));
	}

	// STANCE
	switch (m_ubStance)
	{
		// sevenfm: r8281 fix
		case ANIM_STAND:
			fGunBaseDifficulty *= gGameCTHConstants.BASE_STANDING_STANCE;
			break;
		case ANIM_CROUCH:
			fGunBaseDifficulty *= gGameCTHConstants.BASE_CROUCHING_STANCE;
			break;
		case ANIM_PRONE:
			fGunBaseDifficulty *= gGameCTHConstants.BASE_PRONE_STANCE;
			break;
	}
	if (gfLogCTH) DebugCTHInfo(String("applied stance modifier to gun difficulty, base gun difficulty %.2f", fGunBaseDifficulty));

	FLOAT fUnmodifiedGunBaseDifficulty = fGunBaseDifficulty;
	// Percentage based handling modifier from the gun and its attachments
	FLOAT moda = (fUnmodifiedGunBaseDifficulty * GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_PERCENTHANDLING)) / 100;
	FLOAT modb = (fUnmodifiedGunBaseDifficulty * GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTHANDLING)) / 100;
	fGunBaseDifficulty += ((gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100);
	if (gfLogCTH) DebugCTHInfo(String("base gun difficulty %.2f", fGunBaseDifficulty));

	// sevenfm: also take into account armour
	for (UINT8 ubInvPos = HELMETPOS; ubInvPos <= LEGPOS; ubInvPos++)
	{
		OBJECTTYPE *pArmourObj = &(m_pSoldier->inv[ubInvPos]);
		if (pArmourObj->exists())
		{
			FLOAT armourModA = (fUnmodifiedGunBaseDifficulty * GetObjectModifier(m_pSoldier, pArmourObj, m_ubStance, ITEMMODIFIER_PERCENTHANDLING)) / 100;
			FLOAT armourModB = (fUnmodifiedGunBaseDifficulty * GetObjectModifier(m_pSoldier, pArmourObj, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTHANDLING)) / 100;
			fGunBaseDifficulty += ((gGameExternalOptions.ubProneModifierPercentage * armourModA + (100 - gGameExternalOptions.ubProneModifierPercentage) * armourModB) / 100);
		}
	}
	if (gfLogCTH) DebugCTHInfo(String("base gun difficulty after armour modifiers %.2f", fGunBaseDifficulty));

	// Now apply Gun Difficulty to the Base Modifier.
	fBaseModifier -= fGunBaseDifficulty * gGameCTHConstants.BASE_DRAW_COST;
	if (gfLogCTH) DebugCTHInfo(String("applied BASE_DRAW_COST, base modifier %.2f", fBaseModifier));

	// Percentage based modifier from the weapon and its attachments
	moda = (fGunBaseDifficulty * GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_PERCENTBASE)) / 100;
	modb = (fGunBaseDifficulty * GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTBASE)) / 100;
	fBaseModifier += ((gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100);
	if (gfLogCTH) DebugCTHInfo(String("applied gun modifiers, base modifier %.2f", fBaseModifier));

	// sevenfm: also take into account armour
	for (UINT8 ubInvPos = HELMETPOS; ubInvPos <= LEGPOS; ubInvPos++)
	{
		OBJECTTYPE *pArmourObj = &(m_pSoldier->inv[ubInvPos]);
		if (pArmourObj->exists())
		{
			moda = (fGunBaseDifficulty * GetObjectModifier(m_pSoldier, pArmourObj, m_ubStance, ITEMMODIFIER_PERCENTBASE)) / 100;
			modb = (fGunBaseDifficulty * GetObjectModifier(m_pSoldier, pArmourObj, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTBASE)) / 100;
			fBaseModifier += ((gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100);
		}
	}
	if (gfLogCTH) DebugCTHInfo(String("base modifier after armour modifiers %.2f", fBaseModifier));

	return fBaseModifier;
}

FLOAT NCTHCalculator::CalcBaseSpecialBonus() const
{
	FLOAT fBaseModifier = 0;

	// SANDRO - Bonus CtH for Militia
	if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_GREEN_MILITIA)
		fBaseModifier += gGameExternalOptions.sGreenMilitiaCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_REG_MILITIA)
		fBaseModifier += gGameExternalOptions.sRegularMilitiaCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE_MILITIA)
		fBaseModifier += gGameExternalOptions.sVeteranMilitiaCtHBonusPercent;
	// bonus for enemy
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR)
		fBaseModifier += gGameExternalOptions.sEnemyAdminCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ARMY)
		fBaseModifier += gGameExternalOptions.sEnemyRegularCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE)
		fBaseModifier += gGameExternalOptions.sEnemyEliteCtHBonusPercent;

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
				fBaseModifier += (fBaseModifier * gGameExternalOptions.usSpecialNPCStronger / 100);
				break;
		}
	}

	// GAME DIFFICULTY
	if (!(m_pSoldier->flags.uiStatusFlags & SOLDIER_PC) && (m_pSoldier->bSide != gbPlayerNum))
	{
		fBaseModifier += gGameCTHConstants.BASE_DIFFICULTY[gGameOptions.ubDifficultyLevel];
	}

	return fBaseModifier;
}

FLOAT NCTHCalculator::CalcBaseTargetBonus() const
{
	FLOAT fBaseModifier = 0;
	INT32 iCloseRange = TACTICAL_RANGE * CELL_X_SIZE / 2;
	INT32 iLongRange = CELL_X_SIZE * TACTICAL_RANGE;

	// SHOOTING AT SAME TARGET AGAIN
	if (!m_fSightBlocked && !m_fCantSeeTarget)
	{
		// sevenfm: bonus for focusing
		if (m_pSoldier->IsFocusing() &&
			m_pSoldier->bFocusLevel == m_pSoldier->bTargetLevel &&
			!TileIsOutOfBounds(m_pSoldier->sFocusGridNo) &&
			PythSpacesAway(m_pSoldier->sFocusGridNo, m_sGridNo) < 2)
		{
			FLOAT fBonus = gGameCTHConstants.BASE_SAME_TARGET;

			// reduce bonus at close range
			if (m_iRange < iCloseRange)
				fBonus = fBonus * m_iRange / iCloseRange;

			fBaseModifier += fBonus;
		}
		else if (m_sGridNo == m_pSoldier->sLastTarget)
		{
			FLOAT fBonus = gGameCTHConstants.BASE_SAME_TARGET;

			// reduce bonus at close range
			if (m_iRange < iCloseRange)
				fBonus = fBonus * m_iRange / iCloseRange;

			fBaseModifier += fBonus;
		}
		else if (!TileIsOutOfBounds(m_pSoldier->sLastTarget))
		{
			FLOAT fBonus = gGameCTHConstants.BASE_SAME_TARGET / (1.0f + (FLOAT)PythSpacesAway(m_sGridNo, m_pSoldier->sLastTarget));
			// reduce bonus at close range
			if (m_iRange < iCloseRange)
				fBonus = fBonus * m_iRange / iCloseRange;

			fBaseModifier += fBonus;
		}

		if (m_pTarget && m_pTarget->ubID == m_pSoldier->ubLastTargetID)
		{
			fBaseModifier += gGameCTHConstants.BASE_SAME_TARGET * m_pSoldier->Bloodlustlevel();
		}
		else if (m_pTarget && m_pTarget->ubID != m_pSoldier->ubLastTargetID)
		{
			fBaseModifier -= gGameCTHConstants.BASE_SAME_TARGET * m_pSoldier->Bloodlustlevel();
		}
	}

	INT32 iHeightDifference = m_pSoldier->bTargetLevel - m_pSoldier->pathing.bLevel;

	// Height difference is mitigated by range. A LONGER range reduces this penalty!
	if (m_iRange > 0 && iHeightDifference != 0)
	{
		FLOAT fTempPenalty = gGameCTHConstants.BASE_SHOOTING_UPWARDS * iHeightDifference;

		if (m_iRange < iLongRange)
			fTempPenalty = fTempPenalty * iLongRange / (2 * iLongRange - m_iRange);
		else
			fTempPenalty = fTempPenalty * iLongRange / (iLongRange + (FLOAT)(m_iRange - iLongRange) / CELL_X_SIZE);

		fBaseModifier += fTempPenalty;
	}

	// Flugente: there needs to be a target...
	if (m_pTarget)
	{
		// Target has high Agility or Experience and is therefore harder to hit
		FLOAT fTempPenalty = (FLOAT)((m_pTarget->stats.bExpLevel * 10 + m_pTarget->stats.bAgility) / 2);
		fBaseModifier += (fTempPenalty * gGameCTHConstants.BASE_AGILE_TARGET) / 100;
	}

	// sevenfm: penalty when shooting at cowering target
	if (m_pTarget && m_pTarget->IsCowering())
	{
		FLOAT fTempPenalty = -25.0;
		INT16 sNormalRange = TACTICAL_RANGE * CELL_X_SIZE;
		// reduce penalty at close range
		if (m_iRange < sNormalRange)
			fTempPenalty = fTempPenalty * m_iRange / sNormalRange;

		// sevenfm: always use max penalty when cowering
		fBaseModifier += fTempPenalty;
	}

	// INVISIBLE TARGET
	if (m_fSightBlocked)
	{
		fBaseModifier += gGameCTHConstants.BASE_TARGET_INVISIBLE;
	}
	else if (m_fCantSeeTarget)
	{
		if (m_fSpotter)
		{
			fBaseModifier += gGameCTHConstants.BASE_TARGET_INVISIBLE / 3;
		}
		else if (m_fAssistedShot)
		{
			fBaseModifier += gGameCTHConstants.BASE_TARGET_INVISIBLE / 2;
		}
		else
		{
			fBaseModifier += gGameCTHConstants.BASE_TARGET_INVISIBLE * 3 / 4;
		}
	}

	return fBaseModifier;
}

FLOAT NCTHCalculator::CalcAimAttributeBonus() const
{
	INT8 bExperience = EffectiveExpLevel(m_pSoldier, TRUE);
	INT8 bMarksmanship = EffectiveMarksmanship(m_pSoldier);
	INT16 bDexterity = EffectiveDexterity(m_pSoldier, FALSE);
	INT16 bWisdom = EffectiveWisdom(m_pSoldier);

	BOOLEAN fRobot = FALSE;

	if (m_pSoldier->IsRobot() && m_pSoldier->GetRobotController())
	{
		SOLDIERTYPE *pSoldierController = m_pSoldier->GetRobotController();
		if (pSoldierController)
		{
			fRobot = TRUE;

			bExperience = EffectiveExpLevel(pSoldierController, TRUE);
			bMarksmanship = EffectiveMarksmanship(pSoldierController);
			bDexterity = EffectiveDexterity(pSoldierController, FALSE);
			bWisdom = EffectiveWisdom(pSoldierController);
		}
	}

	// sevenfm: use dexterity as main stat when aiming by laser or using robot controller
	if (m_fLaserSight || m_fAltFireMode || fRobot)
	{
		INT16 sOldValue = bDexterity;
		bDexterity = bMarksmanship;
		bMarksmanship = sOldValue;
	}

	// Start by calculating the CTH cap, the absolute maximum CTH a shooter can get.
	FLOAT fCombinedSkill = (FLOAT)(gGameCTHConstants.AIM_EXP * bExperience * 10);
	fCombinedSkill += (FLOAT)(gGameCTHConstants.AIM_MARKS * bMarksmanship);
	fCombinedSkill += (FLOAT)(gGameCTHConstants.AIM_DEX * bDexterity);
	fCombinedSkill += (FLOAT)(gGameCTHConstants.AIM_WIS * bWisdom);

	// Divide by the total coefficient value.
	fCombinedSkill /= (FLOAT)(gGameCTHConstants.AIM_EXP + gGameCTHConstants.AIM_MARKS + gGameCTHConstants.AIM_DEX + gGameCTHConstants.AIM_WIS);

	return fCombinedSkill;
}

FLOAT NCTHCalculator::CalcAimTraitBonus(FLOAT fAimCap, FLOAT fDifference, UINT32 uiBestScopeRange) const
{
	FLOAT fAimChance = 0;
	FLOAT fSniperSkillBonus = 0;

	// SANDRO - added support to Throwing trait
	if (fAimCap < gGameExternalOptions.ubMaximumCTH && Item[m_usInHand].usItemClass == IC_THROWING_KNIFE)
	{
		if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, THROWING_NT))
		{
			fAimChance += (FLOAT)((fDifference * gSkillTraitValues.ubTHBladesCtHBonusPerClick * 3) / gGameExternalOptions.ubMaximumCTH);
		}
	}
	// Add bonuses from Sniper Skill. Applies only when using a scope at or above its "best" range.
	else if (!m_fAltFireMode)
	{
		if (fAimCap < gGameExternalOptions.ubMaximumCTH && m_fScopeMagFactor > 1.0 && m_iRange >= (INT32)uiBestScopeRange)
		{
			INT8 loop;
			if (gGameOptions.fNewTraitSystem)
			{
				if (Weapon[m_usInHand].ubWeaponType == GUN_PISTOL || Weapon[m_usInHand].ubWeaponType == GUN_M_PISTOL)
					loop = NUM_SKILL_TRAITS(m_pSoldier, GUNSLINGER_NT);
				else
					loop = NUM_SKILL_TRAITS(m_pSoldier, SNIPER_NT);
			}
			else
				loop = NUM_SKILL_TRAITS(m_pSoldier, PROF_SNIPER_OT);

			for (INT8 cnt = 0; cnt < loop; cnt++)
			{
				// Gemini: subtract only the current iteration's bonus from fDifference, not the cumulative total
				FLOAT fStepBonus = 0.0f;
				if (gGameOptions.fNewTraitSystem)
				{
					if (Weapon[m_usInHand].ubWeaponType == GUN_PISTOL || Weapon[m_usInHand].ubWeaponType == GUN_M_PISTOL)
						fStepBonus = (FLOAT)((fDifference * gSkillTraitValues.ubGSAimingBonusPerClick * 2) / gGameExternalOptions.ubMaximumCTH);
					else
						fStepBonus = (FLOAT)((fDifference * gSkillTraitValues.ubSNAimingBonusPerClick * 2) / gGameExternalOptions.ubMaximumCTH);
				}
				else
					fStepBonus = (FLOAT)((fDifference * gGameCTHConstants.AIM_SNIPER_SKILL * 2) / gGameExternalOptions.ubMaximumCTH);
				fSniperSkillBonus += fStepBonus;
				fDifference -= fStepBonus;
			}

			fAimChance += fSniperSkillBonus;
		}
	}

	return fAimChance;
}

FLOAT NCTHCalculator::CalcAimEffectBonus() const
{
	FLOAT fAimModifier = 0;

	// MORALE
	INT32 iTempModifier = GetMoraleModifier(m_pSoldier);
	if (iTempModifier > 0)
	{
		fAimModifier += gGameCTHConstants.AIM_HIGH_MORALE * iTempModifier;
	}
	else if (iTempModifier < 0)
	{
		fAimModifier += gGameCTHConstants.AIM_LOW_MORALE * iTempModifier;
	}

	// Flugente: drugs can temporarily cause a merc to go psycho
	if (m_pSoldier->ubProfile != NO_PROFILE && (gMercProfiles[m_pSoldier->ubProfile].bDisability == PSYCHO || MercUnderTheInfluence(m_pSoldier, DRUG_TYPE_PSYCHO)))
	{
		fAimModifier += gGameCTHConstants.AIM_PSYCHO;
	}

	// INJURY
	if (m_pSoldier->stats.bLife < m_pSoldier->stats.bLifeMax)
	{
		FLOAT fTempPenalty = gGameCTHConstants.AIM_INJURY;

		// Bleeding damage is used as a percentage off the Max Life, giving a penalty of up to AIM_INJURY.
		fAimModifier += (m_pSoldier->bBleeding * fTempPenalty) / m_pSoldier->stats.bLifeMax;

		// Bandage damage is used similarly, but is only 1/3 as bad.
		INT8 bBandaged = m_pSoldier->stats.bLifeMax - m_pSoldier->stats.bLife - m_pSoldier->bBleeding;
		fAimModifier += ((bBandaged * fTempPenalty) / m_pSoldier->stats.bLifeMax) / 3;
	}

	// FATIGUE
	fAimModifier += (gGameCTHConstants.AIM_FATIGUE * (100 - m_pSoldier->bBreath)) / 100;

	// DRUNKNESS
	INT8 iDrunkness = GetDrunkLevel(m_pSoldier);
	if (iDrunkness > 0)
	{
		if (m_pSoldier->HasBackgroundFlag(BACKGROUND_RUSSIAN_VODKA))
		{
			if (iDrunkness != HUNGOVER)
				fAimModifier -= gGameCTHConstants.AIM_DRUNK[iDrunkness - 1]; // Gemini: turn negative AIM_DRUNK into bonus (matches CalcBaseEffectBonus)
			else
				fAimModifier += gGameCTHConstants.AIM_DRUNK[iDrunkness - 1] * 2;
		}
		else
		{
			fAimModifier += gGameCTHConstants.AIM_DRUNK[iDrunkness - 1];
		}
	}

	// GASSED
	if (m_pSoldier->IsGassed())
	{
		fAimModifier += gGameCTHConstants.AIM_GASSED;
	}

	// BEING BANDAGED
	if (m_pSoldier->ubServiceCount > 0)
	{
		fAimModifier += gGameCTHConstants.AIM_BEING_BANDAGED;
	}

	// SHOCK (SHOOTER)
	if (m_pSoldier->aiData.bWoundShock)
	{
		FLOAT fTempPenalty = gGameCTHConstants.AIM_SHOCK;
		FLOAT fShockPercentage = (FLOAT)m_pSoldier->aiData.bWoundShock;
		fAimModifier += (fTempPenalty * fShockPercentage) / 100;
	}

	return fAimModifier;
}

FLOAT NCTHCalculator::CalcAimWeaponBonus() const
{
	FLOAT fAimModifier = 0;
	FLOAT fGunAimDifficulty = m_fGunDifficulty;

	// "AIMING" FROM ALTERNATIVE WEAPON HOLDING (faster shots, no scopes, less accuracy)
	if (m_fAltFireMode)
	{
		// due to the way aiming levels are handled in NCTH, this penalty is increased here by 1/3 (it is harmonized by reduced aiming clicks)
		FLOAT fPenalty = (FLOAT)gGameExternalOptions.ubAltWeaponHoldingAimingPenalty * 4 / 3;

		// sevenfm: reduce penalty for hunter when using shotgun
		if (gGameOptions.fNewTraitSystem && m_pWeapon && HAS_SKILL_TRAIT(m_pSoldier, RANGER_NT) &&
			Weapon[m_pWeapon->usItem].ubWeaponType == GUN_SHOTGUN)
		{
			fPenalty = fPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, RANGER_NT)) / 4;
		}

		// sevenfm: reduce penalty for gunslinger using pistol
		if (gGameOptions.fNewTraitSystem && m_pWeapon && HAS_SKILL_TRAIT(m_pSoldier, GUNSLINGER_NT) &&
			(Weapon[m_pWeapon->usItem].ubWeaponType == GUN_PISTOL || Weapon[m_pWeapon->usItem].ubWeaponType == GUN_M_PISTOL))
		{
			fPenalty = fPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, GUNSLINGER_NT)) / 4;
		}
		// sevenfm: reduce penalty for bodybuilder when using pistol with one hand
		else if (gGameOptions.fNewTraitSystem && m_pWeapon && HAS_SKILL_TRAIT(m_pSoldier, BODYBUILDING_NT) &&
			(Weapon[m_pWeapon->usItem].ubWeaponType == GUN_PISTOL || Weapon[m_pWeapon->usItem].ubWeaponType == GUN_M_PISTOL))
		{
			fPenalty = fPenalty * 3 / 4;
		}

		// sevenfm: reduce penalty for technician using flamethrower
		if (gGameOptions.fNewTraitSystem && m_pWeapon && HAS_SKILL_TRAIT(m_pSoldier, TECHNICIAN_NT) &&
			(m_pWeapon->usItem == FLAMETHROWER || AmmoTypes[(*m_pWeapon)[0]->data.gun.ubGunAmmoType].ammoflag & AMMOFLAG_FLAME))
		{
			fPenalty = fPenalty * (4 - NUM_SKILL_TRAITS(m_pSoldier, TECHNICIAN_NT)) / 4;
		}

		fAimModifier -= fPenalty;
	}

	// WEAPON CONDITION
	if ((*m_pInHand)[0]->data.objectStatus < 50)
	{
		fAimModifier += gGameCTHConstants.AIM_GUN_CONDITION * (50 - (*m_pInHand)[0]->data.objectStatus);
	}

	// FIRING 1-HANDED WEAPONS
	if (!(Item[m_usInHand].twohanded)) // JMich Todo: fix for UnderBarrel firing
	{
		if (m_pSoldier->inv[SECONDHANDPOS].exists() != false)
		{
			if (m_pSoldier->IsValidSecondHandShot())
			{
				// Penalty for shooting two pistols. Ambidextrous trait halves this.
				FLOAT fTempPenalty = (gGameCTHConstants.AIM_TWO_GUNS * fGunAimDifficulty) - fGunAimDifficulty;
				if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXTROUS_NT))
				{
					fTempPenalty = fTempPenalty * (100 - gSkillTraitValues.ubAMPenaltyDoubleReduction) / 100;
				}
				else if (!gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXT_OT))
				{
					fTempPenalty = 0;
				}

				fGunAimDifficulty += fTempPenalty;
			}
			else
			{
				// Flugente: Ambidextrous trait lowers penalty
				FLOAT fTempPenalty = (gGameCTHConstants.AIM_ONE_HANDED * fGunAimDifficulty) - fGunAimDifficulty;
				if (gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXTROUS_NT))
					fTempPenalty = fTempPenalty * (100 - gSkillTraitValues.ubAMPenaltyDoubleReduction) / 100;
				else if (!gGameOptions.fNewTraitSystem && HAS_SKILL_TRAIT(m_pSoldier, AMBIDEXT_OT))
					fTempPenalty = 0;

				fGunAimDifficulty += fTempPenalty;
			}
		}
	}

	// HEAVY WEAPON in OLD trait system
	if (Item[m_usInHand].rocketlauncher && !(gGameOptions.fNewTraitSystem))
	{
		// Penalty for shooting heavy weapons (launchers). Heavy Weapons skill halves this, once per skill level.
		FLOAT fTempPenalty = (gGameCTHConstants.AIM_HEAVY_WEAPON * fGunAimDifficulty) - fGunAimDifficulty;
		for (INT32 x = 0; x < NUM_SKILL_TRAITS(m_pSoldier, HEAVY_WEAPS_OT); x++)
		{
			fTempPenalty /= 2;
		}
		fGunAimDifficulty += fTempPenalty;
	}

	// STANCE
	switch (m_ubStance)
	{
		case ANIM_STAND:
			fGunAimDifficulty *= gGameCTHConstants.AIM_STANDING_STANCE;
			break;
		case ANIM_CROUCH:
			fGunAimDifficulty *= gGameCTHConstants.AIM_CROUCHING_STANCE;
			break;
		case ANIM_PRONE:
			fGunAimDifficulty *= gGameCTHConstants.AIM_PRONE_STANCE;
			break;
	}

	// Percentage based handling modifier from the gun and its attachments
	FLOAT moda = (fGunAimDifficulty * GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_PERCENTHANDLING)) / 100;
	FLOAT modb = (fGunAimDifficulty * GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTHANDLING)) / 100;
	fGunAimDifficulty += (gGameExternalOptions.ubProneModifierPercentage * moda + (100 - gGameExternalOptions.ubProneModifierPercentage) * modb) / 100;

	// Now apply Gun Difficulty to the Aim Modifier
	fAimModifier -= gGameCTHConstants.AIM_DRAW_COST * fGunAimDifficulty;

	// Percent modifier from the weapon and its attachments
	INT32 imoda = GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_PERCENTAIM);
	INT32 imodb = GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_PERCENTAIM);
	fAimModifier += (FLOAT)(gGameExternalOptions.ubProneModifierPercentage * imoda + (100 - gGameExternalOptions.ubProneModifierPercentage) * imodb) / 100;

	return fAimModifier;
}

FLOAT NCTHCalculator::CalcAimSpecialBonus() const
{
	FLOAT fAimModifier = 0;

	// GAME DIFFICULTY
	if (!(m_pSoldier->flags.uiStatusFlags & SOLDIER_PC) && (m_pSoldier->bSide != gbPlayerNum))
	{
		fAimModifier += gGameCTHConstants.AIM_DIFFICULTY[gGameOptions.ubDifficultyLevel];
	}

	// SANDRO - Bonus CtH for Militia
	if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_GREEN_MILITIA)
		fAimModifier += gGameExternalOptions.sGreenMilitiaCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_REG_MILITIA)
		fAimModifier += gGameExternalOptions.sRegularMilitiaCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE_MILITIA)
		fAimModifier += gGameExternalOptions.sVeteranMilitiaCtHBonusPercent;
	// bonus for enemy
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR)
		fAimModifier += gGameExternalOptions.sEnemyAdminCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ARMY)
		fAimModifier += gGameExternalOptions.sEnemyRegularCtHBonusPercent;
	else if (m_pSoldier->ubSoldierClass == SOLDIER_CLASS_ELITE)
		fAimModifier += gGameExternalOptions.sEnemyEliteCtHBonusPercent;

	return fAimModifier;
}

FLOAT NCTHCalculator::CalcAimTargetBonus() const
{
	FLOAT fAimModifier = 0;
	FLOAT fPenalty;
	INT32 iLongRange = CELL_X_SIZE * TACTICAL_RANGE;

	// sevenfm: distance based aiming penalty
	if (m_sGridNo != m_pSoldier->sLastTarget)
	{
		// 1.0 at 2 * DAY_VISION_RANGE
		FLOAT dRatio = (FLOAT)min(m_iRange, 2 * TACTICAL_RANGE * CELL_X_SIZE) / (FLOAT)(2 * TACTICAL_RANGE * CELL_X_SIZE);

		// square law, so we have 0.25 at DAY_VISION_RANGE and 1.0 at 2 * DAY_VISION_RANGE
		dRatio = dRatio * dRatio;

		// max 25.0f penalty at 2 * DAY_VISION_RANGE when shooting at new target with iron sights
		fPenalty = 25.0f * dRatio;

		// halve penalty when shooting at adjacent tile
		if (!TileIsOutOfBounds(m_sGridNo) &&
			!TileIsOutOfBounds(m_pSoldier->sLastTarget) &&
			SpacesAway(m_sGridNo, m_pSoldier->sLastTarget) == 1)
			fPenalty = fPenalty / 2;

		// 2x penalty when using 10x scope
		fPenalty += fPenalty * m_fScopeMagFactor / 10;

		fAimModifier -= fPenalty;
	}

	// sevenfm: bloodlust bonus
	if (m_pTarget && m_pTarget->ubID == m_pSoldier->ubLastTargetID && m_pSoldier->Bloodlustlevel() > 0)
	{
		fPenalty = 10.0f * m_pSoldier->Bloodlustlevel();
		fAimModifier += fPenalty;
	}

	INT32 iHeightDifference = m_pSoldier->bTargetLevel - m_pSoldier->pathing.bLevel;

	// Height difference is mitigated by range. A LONGER range reduces this penalty!
	if (m_iRange > 0 && iHeightDifference != 0)
	{
		fPenalty = gGameCTHConstants.AIM_SHOOTING_UPWARDS * iHeightDifference;

		if (m_iRange < iLongRange)
			fPenalty = fPenalty * iLongRange / (2 * iLongRange - m_iRange);
		else
			fPenalty = fPenalty * iLongRange / (iLongRange + (FLOAT)(m_iRange - iLongRange) / CELL_X_SIZE);

		fAimModifier += fPenalty;
	}

	// sevenfm: penalty when shooting at prone enemy
	if (m_pTarget && m_pTarget->IsMercBodyType() && m_pTarget->AnimEndHeight() == ANIM_PRONE && m_iRange > 0)
	{
		UINT8 ubTerrainType = GetTerrainTypeForGrid(m_sGridNo, m_pSoldier->bTargetLevel);

		FLOAT fAimProneTarget = 0;
		switch (ubTerrainType)
		{
			case HIGH_GRASS:
				fAimProneTarget = 25.0f;
				break;
			case LOW_GRASS:
			case TRAIN_TRACKS:
				fAimProneTarget = 15.0f;
				break;
			case DIRT_ROAD:
				fAimProneTarget = 10.0f;
				break;
			default:
				break;
		}

		// max at day vision range, 0 at zero range
		fPenalty = fAimProneTarget * min(m_iRange, TACTICAL_RANGE * CELL_X_SIZE) / (TACTICAL_RANGE * CELL_X_SIZE);
		fAimModifier -= fPenalty;
	}

	// sevenfm: shooting at cowering target
	if (m_pTarget && m_pTarget->IsCowering())
	{
		FLOAT fTempPenalty = -50.0;

		INT16 sNormalRange = TACTICAL_RANGE * CELL_X_SIZE;
		// reduce penalty at close range
		if (m_iRange < sNormalRange)
			fTempPenalty = fTempPenalty * m_iRange / sNormalRange;

		// use max penalty when cowering
		fAimModifier += fTempPenalty;
	}

	// target is invisible to the shooter
	if (m_fSightBlocked)
	{
		fAimModifier += gGameCTHConstants.AIM_TARGET_INVISIBLE;
	}
	else if (m_fCantSeeTarget)
	{
		if (m_fSpotter)
		{
			fAimModifier += gGameCTHConstants.AIM_TARGET_INVISIBLE / 3;
		}
		else if (m_fAssistedShot)
		{
			fAimModifier += gGameCTHConstants.AIM_TARGET_INVISIBLE / 2;
		}
		else
		{
			fAimModifier += gGameCTHConstants.AIM_TARGET_INVISIBLE * 3 / 4;
		}
	}

	return fAimModifier;
}

FLOAT NCTHCalculator::CalcAimTargetMovementModifier() const
{
	if (!m_pTarget)
	{
		return 0.0f;
	}

	INT16 sDirTilesMoved = 0;
	UINT8 ubStancePercent = 0;
	UINT8 ubDirectionPercent = 0;

	// set minimum bTilesMoved depending on target animation
	// sevenfm: movement penalty based on target's direction and animation
	if (!gGameExternalOptions.fNoStandingAnimAdjustInCombat || !(m_pTarget->flags.uiStatusFlags & SOLDIER_PC))
	{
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
			UINT8 ubAttackDirection = (UINT8)GetDirection(m_pSoldier->sGridNo, m_sGridNo);

			if (ubAttackDirection == m_pTarget->ubDirection ||
				ubAttackDirection == gOppositeDirection[m_pTarget->ubDirection])
			{
				// same/opposite direction - minimum penalty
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

			sDirTilesMoved = 60 * ubStancePercent * ubDirectionPercent / (100 * 100);
			sDirTilesMoved = sDirTilesMoved * EffectiveAgility(m_pTarget, FALSE) * m_pTarget->stats.bLife / (100 * m_pTarget->stats.bLifeMax);

			if (m_fLaserSight)
			{
				sDirTilesMoved += sDirTilesMoved / 2;
			}
		}
	}

	// if target is running in perpendicular direction - use max penalty
	INT16 sTilesMoved = max(m_pTarget->bTilesMoved, sDirTilesMoved);

	// apply tracking difficulty modifier
	INT32 imoda = GetObjectModifier(m_pSoldier, m_pInHand, m_ubStance, ITEMMODIFIER_TRACKING);
	INT32 imodb = GetObjectModifier(m_pSoldier, m_pInHand, gAnimControl[m_pSoldier->usAnimState].ubEndHeight, ITEMMODIFIER_TRACKING);
	INT32 sTrackingSpeed = (gGameExternalOptions.ubProneModifierPercentage * imoda + (100 - gGameExternalOptions.ubProneModifierPercentage) * imodb) / 100;
	sTrackingSpeed = min(50, sTrackingSpeed);
	sTrackingSpeed = max(-50, sTrackingSpeed);

	FLOAT fPenalty = (FLOAT)(sTilesMoved * (100 - sTrackingSpeed) / 100);

	// experienced shooter can compensate to 3/4
	fPenalty -= fPenalty * m_pSoldier->stats.bExpLevel * EffectiveDexterity(m_pSoldier, FALSE) / (10 * 100 * 4);

	// sevenfm: reduce penalty at close range
	if (m_iRange < m_iCloseRange)
	{
		fPenalty = fPenalty * m_iRange / m_iCloseRange;
	}

	if (gfLogCTH) DebugCTHInfo(String("aim target movement: tiles moved %d bonus %.2f", sTilesMoved, -fPenalty));
	return -fPenalty;
}

FLOAT NCTHCalculator::CalcAimEmptyTileObstacleAndScopeModifier(UINT32 uiBestScopeRange) const
{
	FLOAT fModifier = 0.0f;

	// penalty when shooting at tile
	if (m_ubTargetID == NOBODY && !EXPLOSIVE_GUN(m_usInHand))
	{
		FLOAT fPenalty = -25.0f;
		// sevenfm: reduce penalty at close range
		if (m_iRange < m_iCloseRange)
		{
			fPenalty = fPenalty * m_iRange / m_iCloseRange;
		}

		fModifier += fPenalty;
		if (gfLogCTH) DebugCTHInfo(String("shooting at tile bonus %.2f", fPenalty));
	}

	// penalty for obstacles between shooter and target
	if (m_iRange > 0 && m_iSightRange > m_iRange)
	{
		FLOAT fSightPenalty = 100.0f - 100.0f * (FLOAT)m_iRange / (FLOAT)m_iSightRange;
		FLOAT target_obstacle = fSightPenalty * gGameCTHConstants.AIM_VISIBILITY / 100;

		// sevenfm: reduce at close range
		if (m_iRange < (INT32)gGameCTHConstants.NORMAL_SHOOTING_DISTANCE * 2)
			target_obstacle = target_obstacle * m_iRange / (gGameCTHConstants.NORMAL_SHOOTING_DISTANCE * 2);

		fModifier += target_obstacle;
		if (gfLogCTH) DebugCTHInfo(String("obstacle bonus %.2f, iEffSightRange %d iRange %d", target_obstacle, m_iEffSightRange, m_iRange));
	}

	// factor in scopes under their range
	if (!m_fAltFireMode)
	{
		// Gemini: guard against division by zero when m_iRange == 0
		if (m_fScopeMagFactor > 1.0 && m_iRange > 0 && m_iRange < (INT32)(uiBestScopeRange * gGameCTHConstants.AIM_TOO_CLOSE_THRESHOLD))
		{
			// Calculate how much penalty this scope should give at this range
			FLOAT dScopePenaltyRatio = ((FLOAT)uiBestScopeRange * gGameCTHConstants.AIM_TOO_CLOSE_THRESHOLD / (FLOAT)m_iRange);
			FLOAT iScopePenalty = (FLOAT)(dScopePenaltyRatio * gGameCTHConstants.AIM_TOO_CLOSE_SCOPE * (m_fScopeMagFactor / 2));
			fModifier += iScopePenalty;
			if (gfLogCTH) DebugCTHInfo(String("scope close range bonus %.2f", iScopePenalty));
		}
		else if (m_fScopeMagFactor == 1.0f && GetHighestScopeMagnificationFactor(&(m_pSoldier->inv[m_pSoldier->ubAttackingHand])) > 1.0f)
		{
			// Not using a scope, but it's still there. Give half the penalty based on the size of the scope.
			FLOAT iScopePenalty = (FLOAT)(((GetHighestScopeMagnificationFactor(&(m_pSoldier->inv[m_pSoldier->ubAttackingHand])) / 2) * gGameCTHConstants.AIM_TOO_CLOSE_SCOPE) / 2);
			fModifier += iScopePenalty;
			if (gfLogCTH) DebugCTHInfo(String("inactive scope close range bonus %.2f", iScopePenalty));
		}
	}

	return fModifier;
}
