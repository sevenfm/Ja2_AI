#ifdef PRECOMPILEDHEADERS
	#include "Tactical All.h"
#else
	#include "sgp.h"
	#include "Overhead.h"
	#include "Weapons.h"
	#include "Animation Control.h"
	#include "Isometric Utils.h"
	#include "WorldMan.h"
	#include "math.h"
	#include "Points.h"
	#include "LOS.h"
	#include "opplist.h"
	#include "Meanwhile.h"
	#include "Message.h"
	#include "Campaign.h"
	#include "Items.h"
	#include "Text.h"
	#include "Tile Animation.h"
	#include "Explosion Control.h"
	#include "Random.h"
	#include "Sound Control.h"
	#include "GameSettings.h"
	#include "Debug Control.h"
	#include "Soldier macros.h"
	#include "Auto Resolve.h"
	#include "Campaign Types.h"
	#include "CampaignStats.h"
	#include "Interface Panels.h"
	#include "Handle Items.h"
#endif

#include "connect.h"

#define MANDATORY_WEAPON_DELAY 1200

static void CalcShotAPAndBPCost(SOLDIERTYPE *pSoldier, INT32 sTargetGridNo, INT16 &sAPCost, INT32 &iBPCost)
{
	// Calculate total APs required to complete the entire attack, including all relevant weapon AP costs
	// with possible turning and gun-raising costs as well.
	sAPCost = CalcTotalAPsToAttack(pSoldier, sTargetGridNo, FALSE, pSoldier->aiData.bAimTime);
	// SANDRO - get BP cost for weapon manipulating
	if (gGameExternalOptions.ubEnergyCostForWeaponWeight && !IsAutoResolveActive())
		iBPCost = sAPCost * GetBPCostPer10APsForGunHolding(pSoldier) / 10;
	else
		iBPCost = 0;
}

static void ApplyPreShotFocusShockAndCovert(SOLDIERTYPE *pSoldier, INT32 sTargetGridNo, OBJECTTYPE *pWeaponObj, UINT16 usUBItem)
{
	// sevenfm: stop focus if shooting outside focus spot
	if (pSoldier->IsFocusing() && (TileIsOutOfBounds(sTargetGridNo) || PythSpacesAway(pSoldier->sFocusGridNo, sTargetGridNo) > 1 || pSoldier->bFocusLevel != pSoldier->bTargetLevel))
	{
		pSoldier->StopFocusing();
	}

	// sevenfm: reduce shock when firing gun
	SOLDIERTYPE *pTarget = SimpleFindSoldier(sTargetGridNo, pSoldier->bTargetLevel);

	// for autofire shots - apply once
	if (Item[usUBItem].usItemClass == IC_GUN && pTarget && (pSoldier->bDoBurst == 1 || pSoldier->bDoBurst == 0))
	{
		UINT16 noisefactor = GetPercentNoiseVolume(pWeaponObj);

		INT8 bShotsToFire = 1;
		if (pSoldier->bDoBurst)
		{
			bShotsToFire = pSoldier->bDoAutofire ? pSoldier->bDoAutofire : GetShotsPerBurst(pWeaponObj);
		}
		// calculate shock reduction value 0-50%
		UINT8 ubShockReductPercent = (50 - 400 / (bShotsToFire + 8)) * noisefactor * Weapon[usUBItem].ubAttackVolume / (50 * 100);
		if (pSoldier->IsValidSecondHandShot())
			ubShockReductPercent = ubShockReductPercent * 3 / 2;
		ubShockReductPercent = __min(50, ubShockReductPercent);

		pSoldier->aiData.bShock -= pSoldier->aiData.bShock * ubShockReductPercent / 100;
	}

	// sevenfm: suspicious action
	if (pSoldier->IsCovert() && (!pTarget || pTarget->bSide != pSoldier->bSide || pTarget->aiData.bNeutral))
	{
		pSoldier->usSoldierFlagMask2 |= SOLDIER_COVERT_ACTION;
	}
}

static void PlayShotSoundAndDeductPoints(SOLDIERTYPE *pSoldier, OBJECTTYPE *pObjHand, OBJECTTYPE *pObjAttHand, UINT16 usUBItem, INT16 sAPCost, INT32 iBPCost)
{
	if (pSoldier->bDoBurst)
	{
		// auto fire
		PlayWeaponSound(pSoldier, pObjHand, pObjAttHand, usUBItem);

		// Only deduct points once for Burst and Autofire (on firing the first bullet).
		if (pSoldier->bDoBurst == 1)
		{
			DeductPoints(pSoldier, sAPCost, iBPCost, AFTERSHOT_INTERRUPT);
		}
	}
	else
	{
		// single shot
		PlayWeaponSound(pSoldier, pObjHand, pObjAttHand, usUBItem);

		// ONLY DEDUCT FOR THE FIRST HAND when doing two-pistol attacks
		// Gemini: check attacking hand object consistently in both OCTH and NCTH
		if (pSoldier->IsValidSecondHandShot() && (*pObjAttHand)[0]->data.gun.bGunStatus >= USABLE && (*pObjAttHand)[0]->data.gun.bGunAmmoStatus > 0)
		{
			// only deduct APs when the main gun fires
			if (pSoldier->ubAttackingHand == HANDPOS)
			{
				DeductPoints(pSoldier, sAPCost, iBPCost, AFTERSHOT_INTERRUPT);
			}
		}
		else
		{
			DeductPoints(pSoldier, sAPCost, iBPCost, AFTERSHOT_INTERRUPT);
		}
	}

	// SANDRO - pay BP cost for weapon recoil kick
	if (gGameExternalOptions.ubEnergyCostForWeaponRecoilKick && !IsAutoResolveActive())
	{
		INT32 iRecoilBPCost = GetBPCostForRecoilkick(pSoldier);
		DeductPoints(pSoldier, 0, iRecoilBPCost);
	}
}

static void ApplySuppressorWear(SOLDIERTYPE *pSoldier, OBJECTTYPE *pWeaponObj, UINT16 usUBItem)
{
	if ((Item[usUBItem].usItemClass == IC_GUN) && gGameExternalOptions.bAllowWearSuppressor)
	{
		if (IsFlashSuppressor(pWeaponObj, pSoldier))
		{
			for (attachmentList::iterator iter = (*pWeaponObj)[0]->attachments.begin(); iter != (*pWeaponObj)[0]->attachments.end(); ++iter)
			{
				if (Item[iter->usItem].hidemuzzleflash)
				{
					OBJECTTYPE *pA = &(*iter);
					if ((*pA)[0]->data.objectStatus >= USABLE)
					{
						INT16 ammoReliability = Item[(*pWeaponObj)[0]->data.gun.usGunAmmoItem].bReliability;
						INT32 depreciatetest = 0;
						// HEADROCK HAM 5: Variable base chance
						if (UsingNewCTHSystem() == true)
						{
							UINT16 usBaseChance = gGameCTHConstants.BASIC_RELIABILITY_ODDS;
							FLOAT dReliabilityRatio = 3.0f * ((FLOAT)usBaseChance / (FLOAT)BASIC_DEPRECIATE_CHANCE);
							depreciatetest = max(0, usBaseChance + (INT16)(dReliabilityRatio * (Item[iter->usItem].bReliability + ammoReliability)));
						}
						else
						{
							depreciatetest = max(0, BASIC_DEPRECIATE_CHANCE + 3 * (Item[iter->usItem].bReliability + ammoReliability));
						}

						UINT32 uiDepreciateTest = min(100, max(0, depreciatetest));

						if (!PreRandom(uiDepreciateTest) && ((*pWeaponObj)[0]->data.objectStatus > 1))
						{
							(*pA)[0]->data.objectStatus--;

							if (Random(100) < Item[pA->usItem].usDamageChance)
							{
								(*pA)[0]->data.sRepairThreshold--;
							}
						}
					}
				}
			}
		}
	}
}

// DIGICRAB: Barrel extender wear code. Returns TRUE if the extender fell off.
static BOOLEAN ApplyBarrelExtenderWear(SOLDIERTYPE *pSoldier, OBJECTTYPE *pWeaponObj, UINT16 usUBItem)
{
	if (Item[usUBItem].usItemClass != IC_GUN)
	{
		return FALSE;
	}

	OBJECTTYPE *pAttachment = FindAttachmentByAttachmentClass(pWeaponObj, AC_EXTENDER);
	// Gemini: null-check before calling exists() to avoid UB when no barrel extender is attached
	if (pAttachment == NULL || !pAttachment->exists())
	{
		return FALSE;
	}

	// reduce status and see if it falls off
	INT8 reduction = (INT8)Random(2);
	(*pAttachment)[0]->data.objectStatus -= reduction;

	// Flugente: reduce repair threshold
	if (reduction > 0 && Random(100) < Item[pAttachment->usItem].usDamageChance)
	{
		(*pAttachment)[0]->data.sRepairThreshold--;
	}

	if ((*pAttachment)[0]->data.objectStatus - Random(35) - Random(35) < USABLE)
	{
		for (std::list<OBJECTTYPE>::iterator iter = (*pWeaponObj)[0]->attachments.begin();
			iter != (*pWeaponObj)[0]->attachments.end(); ++iter)
		{
			if (*iter == *pAttachment)
			{
				AddItemToPool(pSoldier->sGridNo, pAttachment, 1, pSoldier->pathing.bLevel, 0, -1);
				iter = (*pWeaponObj)[0]->RemoveAttachmentAtIter(iter);
				break;
			}
		}

		// curse!
		if (pSoldier->bTeam == OUR_TEAM)
		{
			pSoldier->DoMercBattleSound(BATTLE_SOUND_CURSE1);
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, gzLateLocalizedString[46], pSoldier->GetName());
		}

		return TRUE;
	}

	return FALSE;
}

static void ApplyAmmoAndReloadDelay(SOLDIERTYPE *pSoldier, OBJECTTYPE *pWeaponObj, UINT16 usUBItem)
{
	// If realtime - set counter to freeup from attacking once done
	if (((gTacticalStatus.uiFlags & REALTIME) || !(gTacticalStatus.uiFlags & INCOMBAT)))
	{
		// Set delay based on stats, weapon type, etc
		pSoldier->sReloadDelay = (INT16)(Weapon[usUBItem].usReloadDelay + MANDATORY_WEAPON_DELAY);

		// If a bad guy, double the delay!
		if ((pSoldier->flags.uiStatusFlags & SOLDIER_ENEMY))
		{
			pSoldier->sReloadDelay = (pSoldier->sReloadDelay * 2);
		}

		// slow down demo mode!
		if (gTacticalStatus.uiFlags & DEMOMODE)
		{
			pSoldier->sReloadDelay *= 2;
		}
	}

	// Deduct AMMO!
	DeductAmmo(pSoldier, pSoldier->ubAttackingHand);

	// ATE: Check if we should say quote...
	if ((*pWeaponObj)[0]->data.gun.ubGunShotsLeft == 0 &&
		!Item[usUBItem].rocketlauncher &&
		pSoldier->bTeam == gbPlayerNum &&
		(Chance(gGameExternalOptions.iChanceSayAnnoyingPhrase) || GetMagSize(pWeaponObj) > 4)) // r8658
	{
		pSoldier->flags.fSayAmmoQuotePending = TRUE;
	}
}

// Returns TRUE if rocket launcher failed (caller should abort shot and return FALSE).
static BOOLEAN HandleRocketLauncherMisfire(SOLDIERTYPE *pSoldier, OBJECTTYPE *pWeaponObj, UINT16 usUBItem)
{
	if (!Item[usUBItem].rocketlauncher)
	{
		return FALSE;
	}

	if (!WillExplosiveWeaponFail(pSoldier, pWeaponObj))
	{
		return FALSE;
	}

	// sevenfm: play jam sound
	PlayJA2Sample(S_DRYFIRE1, RATE_11025, SoundVolume(MIDVOLUME, pSoldier->sGridNo), 1, SoundDir(pSoldier->sGridNo));

	if (Item[usUBItem].singleshotrocketlauncher)
	{
		CreateItem(Item[usUBItem].discardedlauncheritem, (*pWeaponObj)[0]->data.objectStatus, pWeaponObj);
		DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
		if (Item[usUBItem].usBuddyItem != 0 && Item[Item[usUBItem].usBuddyItem].usItemClass & IC_EXPLOSV)
		{
			// sevenfm: if explosive type is not normal, use mini grenade explosion
			UINT16 usExplosiveItem = GetHandGrenadeOfType(MINI_GRENADE, EXPLOSV_NORMAL);
			if (Explosive[Item[Item[usUBItem].usBuddyItem].ubClassIndex].ubType != EXPLOSV_NORMAL && usExplosiveItem > 0)
			{
				IgniteExplosion(pSoldier->ubID, CenterX(pSoldier->sGridNo), CenterY(pSoldier->sGridNo), 0, pSoldier->sGridNo, usExplosiveItem, pSoldier->pathing.bLevel);
			}
			else
			{
				IgniteExplosion(pSoldier->ubID, CenterX(pSoldier->sGridNo), CenterY(pSoldier->sGridNo), 0, pSoldier->sGridNo, Item[usUBItem].usBuddyItem, pSoldier->pathing.bLevel);
			}
		}
		else
		{
			IgniteExplosion(pSoldier->ubID, CenterX(pSoldier->sGridNo), CenterY(pSoldier->sGridNo), 0, pSoldier->sGridNo, C1, pSoldier->pathing.bLevel);
		}
	}
	else
	{
		DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("StructureHit: RPG7 item: %d, Ammo: %d", usUBItem, (*pWeaponObj)[0]->data.gun.usGunAmmoItem));
		// sevenfm: if gun ammo item is not normal type explosive, use mini grenade explosion
		UINT16 usExplosiveItem = GetHandGrenadeOfType(MINI_GRENADE, EXPLOSV_NORMAL);
		if (Explosive[Item[(*pWeaponObj)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubType != EXPLOSV_NORMAL && usExplosiveItem > 0)
		{
			IgniteExplosion(pSoldier->ubID, CenterX(pSoldier->sGridNo), CenterY(pSoldier->sGridNo), 0, pSoldier->sGridNo, usExplosiveItem, pSoldier->pathing.bLevel);
		}
		else
		{
			IgniteExplosion(pSoldier->ubID, CenterX(pSoldier->sGridNo), CenterY(pSoldier->sGridNo), 0, pSoldier->sGridNo, (*pWeaponObj)[0]->data.gun.usGunAmmoItem, pSoldier->pathing.bLevel);
		}

		// Gemini: check FindLaunchableAttachment in both OCTH and NCTH (fixes underbarrel/multi-launchable clear in NCTH)
		OBJECTTYPE *pLaunchable = FindLaunchableAttachment(pWeaponObj, usUBItem);
		if (pLaunchable)
		{
			(*pWeaponObj)[0]->data.gun.usGunAmmoItem = pLaunchable->usItem;
		}
		else
		{
			(*pWeaponObj)[0]->data.gun.usGunAmmoItem = NONE;
		}
	}

	DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("@@@@@@@ Freeing up attacker - ATTACK ANIMATION %s ENDED BY BAD EXPLOSIVE CHECK, Now %d", gAnimControl[pSoldier->usAnimState].zAnimStr, gTacticalStatus.ubAttackBusyCount));
	DebugAttackBusy(String("@@@@@@@ Freeing up attacker - ATTACK ANIMATION %s ENDED BY BAD EXPLOSIVE CHECK\n", gAnimControl[pSoldier->usAnimState].zAnimStr));

	return TRUE;
}

static void CreateShotSmokeAnimation(SOLDIERTYPE *pSoldier, OBJECTTYPE *pObjAttHand, UINT16 usUBItem)
{
	if (pSoldier->IsMercBodyType() &&
		pSoldier->bVisible == TRUE &&
		Item[usUBItem].usItemClass == IC_GUN &&
		!Item[usUBItem].rocketlauncher &&
		(AmmoTypes[Magazine[Item[(*pObjAttHand)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubAmmoType].ammoflag & AMMOFLAG_SMOKE || strlen(AmmoTypes[Magazine[Item[(*pObjAttHand)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubAmmoType].shotAnimation) > 0))
	{
		ANITILE_PARAMS AniParams;

		FLOAT dStartZ;
		CalculateSoldierZPos(pSoldier, FIRING_POS, &dStartZ);

		INT32 sTempGridNo = NewGridNo(pSoldier->sGridNo, DirectionInc(pSoldier->ubDirection));
		if (pSoldier->AnimEndHeight() == ANIM_PRONE && pSoldier->ubDirection % 2 == 0)
		{
			sTempGridNo = NewGridNo(sTempGridNo, DirectionInc(pSoldier->ubDirection));
		}
		INT16 sX = CenterX(sTempGridNo);
		INT16 sY = CenterY(sTempGridNo);

		AniParams.sGridNo = pSoldier->sGridNo;
		AniParams.ubLevelID = ANI_TOPMOST_LEVEL;
		AniParams.sDelay = (INT16)(100);
		AniParams.sStartFrame = 0;
		AniParams.uiFlags = ANITILE_CACHEDTILE | ANITILE_FORWARD | ANITILE_ALWAYS_TRANSLUCENT;
		AniParams.sX = sX + Random(3) - 1;
		AniParams.sY = sY + Random(3) - 1;
		AniParams.sZ = (INT16)CONVERT_HEIGHTUNITS_TO_PIXELS(dStartZ);

		if (AmmoTypes[Magazine[Item[(*pObjAttHand)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubAmmoType].ammoflag & AMMOFLAG_SMOKE)
			strcpy(AniParams.zCachedFile, "TILECACHE\\msle_sma.sti");
		else
			strncpy(AniParams.zCachedFile, AmmoTypes[Magazine[Item[(*pObjAttHand)[0]->data.gun.usGunAmmoItem].ubClassIndex].ubAmmoType].shotAnimation, MAX_ANIMATION_FILENAME_LEN);

		CreateAnimationTile(&AniParams);
	}
}

static void FireBulletForNetworkMode(SOLDIERTYPE *pSoldier, FLOAT dTargetX, FLOAT dTargetY, FLOAT dTargetZ, UINT16 usUBItem, INT16 sHitByOrAperture, BOOLEAN fBuckshot)
{
	// hayden
	if ((is_server && pSoldier->ubID < 120) || (!is_server && is_client && pSoldier->ubID < 20) || (!is_server && !is_client))
	{
		FireBulletGivenTarget(pSoldier, dTargetX, dTargetY, dTargetZ, usUBItem, sHitByOrAperture, fBuckshot, FALSE);
	}
	else
	{
		FireBulletGivenTarget(pSoldier, dTargetX, dTargetY, dTargetZ, usUBItem, sHitByOrAperture, fBuckshot, TRUE);
	}
	// bottom one is fake (ie not in my control)
}

static void ApplyPostShotEffects(SOLDIERTYPE *pSoldier, OBJECTTYPE *pObjAttHand, UINT16 usUBItem)
{
	UINT8 ubVolume = Weapon[usUBItem].ubAttackVolume;

	if (Item[usUBItem].usItemClass == IC_THROWING_KNIFE)
	{
		// Here, remove the knife... or (for now) rocket launcher
		pSoldier->inv[HANDPOS].RemoveObjectsFromStack(1);
		DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
	}
	else if (Item[usUBItem].rocketlauncher)
	{
		if (Item[usUBItem].singleshotrocketlauncher)
		{
			CreateItem(Item[usUBItem].discardedlauncheritem, (*pObjAttHand)[0]->data.objectStatus, pObjAttHand);
			DirtyMercPanelInterface(pSoldier, DIRTYLEVEL2);
		}

		// Direction to center of explosion
		UINT8 ubDirection = gOppositeDirection[pSoldier->ubDirection];
		INT32 sNewGridNo = NewGridNo(pSoldier->sGridNo, (UINT16)(1 * DirectionInc(ubDirection)));

		// Check if a person exists here and is not prone....
		UINT8 ubMerc = WhoIsThere2(sNewGridNo, pSoldier->pathing.bLevel);

		if (ubMerc != NOBODY)
		{
			if (gAnimControl[MercPtrs[ubMerc]->usAnimState].ubHeight != ANIM_PRONE)
			{
				DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("Incrementing Attack: Exaust from LAW", gTacticalStatus.ubAttackBusyCount));
				DebugAttackBusy("Incrementing Attack: Exaust from LAW\n");

				MercPtrs[ubMerc]->EVENT_SoldierGotHit(MINI_GRENADE, 10, 200, pSoldier->ubDirection, 0, pSoldier->ubID, 0, ANIM_CROUCH, 0, sNewGridNo);
			}
		}
	}
	else
	{
		// Snap: get cumulative noise reduction from the weapon and its attachments
		UINT16 noisefactor = GetPercentNoiseVolume(pObjAttHand);
		if (ubVolume * noisefactor > 25000)
		{
			ubVolume = 250;
		}
		else
		{
			ubVolume = __max(1, (ubVolume * noisefactor) / 100);
		}
	}

	MakeNoise(pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, ubVolume, NOISE_GUNFIRE);

	if (pSoldier->bDoBurst)
	{
		// done, if bursting, increment
		pSoldier->bDoBurst++;
	}

	INT16 iOverheatReliabilityMalus = 0;
	// Flugente: Increase Weapon Temperature
	if (gGameExternalOptions.fWeaponOverheating)
	{
		FLOAT overheatjampercentage = GetGunOverheatDamagePercentage(pObjAttHand);

		if (overheatjampercentage > 1.0)
			iOverheatReliabilityMalus = (INT16)floor(overheatjampercentage * overheatjampercentage);
	}

	GunIncreaseHeat(pObjAttHand, pSoldier);

	// Flugente: campaign stats
	gCurrentIncident.AddStat(pSoldier, CAMPAIGNHISTORY_TYPE_SHOT);

	if (Weapon[Item[(pObjAttHand)->usItem].ubClassIndex].ubWeaponType == GUN_SN_RIFLE)
	{
		if (pSoldier->bTeam == OUR_TEAM || pSoldier->bTeam == MILITIA_TEAM)
			gCurrentIncident.usIncidentFlags |= INCIDENT_SNIPERS_PLAYERSIDE;
		else
			gCurrentIncident.usIncidentFlags |= INCIDENT_SNIPERS_ENEMY;
	}

	// Flugente FTW 1: Added a malus to reliability for overheated guns
	// HEADROCK HAM 5: Variable NCTH base change
	INT32 depreciatetest = 0;
	if (UsingNewCTHSystem() == true)
	{
		UINT16 usBaseChance = gGameCTHConstants.BASIC_RELIABILITY_ODDS;
		FLOAT dReliabilityRatio = 3.0f * ((FLOAT)usBaseChance / (FLOAT)BASIC_DEPRECIATE_CHANCE);
		depreciatetest = max(0, usBaseChance + (INT16)(dReliabilityRatio * GetReliability(&(pSoldier->inv[pSoldier->ubAttackingHand])) - iOverheatReliabilityMalus));
	}
	else
	{
		depreciatetest = max(BASIC_DEPRECIATE_CHANCE + 3 * GetReliability(pObjAttHand) - iOverheatReliabilityMalus, 0);
	}

	UINT32 uiDepreciateTest = min(100, max(0, depreciatetest));

	if (!PreRandom(uiDepreciateTest) && ((*pObjAttHand)[0]->data.objectStatus > 1))
	{
		(*pObjAttHand)[0]->data.objectStatus--;

		// Flugente: reduce repair threshold
		if (Random(100) < Item[pObjAttHand->usItem].usDamageChance)
		{
			(*pObjAttHand)[0]->data.sRepairThreshold--;
		}
	}

	pSoldier->StopInspire();

	// reduce monster smell (gunpowder smell)
	if (pSoldier->aiData.bMonsterSmell > 0 && Random(2) == 0)
	{
		pSoldier->aiData.bMonsterSmell--;
	}

	// <SB> manual recharge
	if (Weapon[Item[usUBItem].ubClassIndex].APsToReloadManually > 0)
	{
		(*pObjAttHand)[0]->data.gun.ubGunState &= ~GS_CARTRIDGE_IN_CHAMBER;
	}
}

static void ApplyNCTHShotExperience(SOLDIERTYPE *pSoldier, OBJECTTYPE *pObjHand, UINT16 usUBItem, INT16 sApertureRatio)
{
	FLOAT dExpGain = 0;

	if (Item[usUBItem].usItemClass != IC_THROWING_KNIFE)
	{
		// HEADROCK HAM 4: Extra experience gain now given when the target is hit. This part only gives basic points
		// for the attack (FAILURE type).
		if (PTR_OURTEAM && pSoldier->ubTargetID != NOBODY && (!pSoldier->bDoBurst || pSoldier->bDoBurst == 2) && (gTacticalStatus.uiFlags & INCOMBAT) && (SoldierToSoldierBodyPartChanceToGetThrough(pSoldier, MercPtrs[pSoldier->ubTargetID], pSoldier->bAimShotLocation) > 0))
		{
			// add base pts for taking a shot, whether it hits or misses
			dExpGain = 2.0f;

			if (pSoldier->IsValidSecondHandShot() && (*pObjHand)[0]->data.gun.bGunStatus >= USABLE && (*pObjHand)[0]->data.gun.bGunAmmoStatus > 0)
			{
				// reduce exp gain for two pistol shooting since both shots give xp
				dExpGain = (dExpGain * 2) / 3;
			}

			if (MercPtrs[pSoldier->ubTargetID]->ubBodyType == COW || MercPtrs[pSoldier->ubTargetID]->ubBodyType == CROW)
			{
				dExpGain /= 2;
			}
			else if (MercPtrs[pSoldier->ubTargetID]->flags.uiStatusFlags & SOLDIER_VEHICLE || AM_A_ROBOT(MercPtrs[pSoldier->ubTargetID]) || TANK(MercPtrs[pSoldier->ubTargetID]))
			{
				// no exp from shooting a vehicle that you can't damage and can't move!
				dExpGain = 0;
			}

			UINT16 usDextGain = (UINT16)(dExpGain / 2);
			UINT16 usAgilGain = (UINT16)(dExpGain / 2);
			UINT16 usMrksGain = 0;

			// Extra marksmanship/dexterity bonus for aiming.
			if (pSoldier->aiData.bAimTime)
			{
				dExpGain += (3 * (FLOAT)sApertureRatio) / 100;
				usDextGain += (UINT16)(dExpGain / 3);
				usMrksGain += (UINT16)((dExpGain * 2) / 3);
			}

			// DEXTERITY/AGILITY/MARKSMANSHIP GAIN: gun attack
			StatChange(pSoldier, AGILAMT, usAgilGain, FROM_FAILURE);
			StatChange(pSoldier, DEXTAMT, usDextGain, FROM_FAILURE);
			StatChange(pSoldier, MARKAMT, usMrksGain, FROM_FAILURE);
		}
	}
	else
	{
		// Improve for using a throwing knife....
		if (PTR_OURTEAM && pSoldier->ubTargetID != NOBODY)
		{
			// add base pts for taking a shot, whether it hits or misses
			dExpGain = 5.0f;

			if (MercPtrs[pSoldier->ubTargetID]->ubBodyType == COW || MercPtrs[pSoldier->ubTargetID]->ubBodyType == CROW)
			{
				dExpGain /= 2;
			}
			else if (MercPtrs[pSoldier->ubTargetID]->flags.uiStatusFlags & SOLDIER_VEHICLE || AM_A_ROBOT(MercPtrs[pSoldier->ubTargetID]) || TANK(MercPtrs[pSoldier->ubTargetID]))
			{
				// no exp from shooting a vehicle that you can't damage and can't move!
				dExpGain = 0;
			}

			UINT16 usDextGain = (UINT16)(dExpGain / 2);
			UINT16 usAgilGain = (UINT16)(dExpGain / 2);
			UINT16 usMrksGain = 0;

			// Extra marksmanship/dexterity bonus for aiming.
			if (pSoldier->aiData.bAimTime)
			{
				dExpGain += (5 * (FLOAT)sApertureRatio) / 100;
				usDextGain += (UINT16)(dExpGain / 3);
				usMrksGain += (UINT16)((dExpGain * 2) / 3);
			}

			// DEXTERITY/AGILITY/MARKSMANSHIP GAIN: gun attack
			StatChange(pSoldier, AGILAMT, usAgilGain, FROM_FAILURE);
			StatChange(pSoldier, DEXTAMT, usDextGain, FROM_FAILURE);
			StatChange(pSoldier, MARKAMT, usMrksGain, FROM_FAILURE);
		}
	}
}

static void ApplyOCTHShotExperience(SOLDIERTYPE *pSoldier, OBJECTTYPE *pObjUsed, UINT16 usUBItem, INT32 iHitChance, BOOLEAN fGonnaHit)
{
	UINT16 usExpGain = 0;

	if (Item[usUBItem].usItemClass != IC_THROWING_KNIFE)
	{
		if (PTR_OURTEAM && pSoldier->ubTargetID != NOBODY && (!pSoldier->bDoBurst || pSoldier->bDoBurst == 2) && (gTacticalStatus.uiFlags & INCOMBAT) && (SoldierToSoldierBodyPartChanceToGetThrough(pSoldier, MercPtrs[pSoldier->ubTargetID], pSoldier->bAimShotLocation) > 0))
		{
			if (fGonnaHit)
			{
				// grant extra exp for hitting a difficult target
				usExpGain += (UINT8)(100 - iHitChance) / 25;

				if (pSoldier->aiData.bAimTime && !pSoldier->bDoBurst)
				{
					// gain extra exp for aiming, up to the amount from the difficulty of the shot
					usExpGain += __min(pSoldier->aiData.bAimTime, usExpGain);
				}

				// base pts extra for hitting
				usExpGain += 3;
			}

			// add base pts for taking a shot, whether it hits or misses
			usExpGain += 3;

			if (pSoldier->IsValidSecondHandShot() && pSoldier->inv[HANDPOS][0]->data.gun.bGunStatus >= USABLE && (*pObjUsed)[0]->data.gun.bGunAmmoStatus > 0)
			{
				// reduce exp gain for two pistol shooting since both shots give xp
				usExpGain = (usExpGain * 2) / 3;
			}

			if (MercPtrs[pSoldier->ubTargetID]->ubBodyType == COW || MercPtrs[pSoldier->ubTargetID]->ubBodyType == CROW)
			{
				usExpGain /= 2;
			}
			else if (MercPtrs[pSoldier->ubTargetID]->flags.uiStatusFlags & SOLDIER_VEHICLE || AM_A_ROBOT(MercPtrs[pSoldier->ubTargetID]) || TANK(MercPtrs[pSoldier->ubTargetID]))
			{
				// no exp from shooting a vehicle that you can't damage and can't move!
				usExpGain = 0;
			}

			// MARKSMANSHIP GAIN: gun attack
			StatChange(pSoldier, MARKAMT, usExpGain, (UINT8)(fGonnaHit ? FALSE : FROM_FAILURE));
		}
	}
	else
	{
		// Improve for using a throwing knife....
		if (PTR_OURTEAM && pSoldier->ubTargetID != NOBODY)
		{
			if (fGonnaHit)
			{
				// grant extra exp for hitting a difficult target
				usExpGain += (UINT8)(100 - iHitChance) / 10;

				if (pSoldier->aiData.bAimTime)
				{
					// gain extra exp for aiming, up to the amount from the difficulty of the throw
					usExpGain += (2 * __min(pSoldier->aiData.bAimTime, usExpGain));
				}

				// base pts extra for hitting
				usExpGain += 10;
			}

			// add base pts for taking a shot, whether it hits or misses
			usExpGain += 10;

			if (MercPtrs[pSoldier->ubTargetID]->ubBodyType == COW || MercPtrs[pSoldier->ubTargetID]->ubBodyType == CROW)
			{
				usExpGain /= 2;
			}
			else if (MercPtrs[pSoldier->ubTargetID]->flags.uiStatusFlags & SOLDIER_VEHICLE || AM_A_ROBOT(MercPtrs[pSoldier->ubTargetID]) || TANK(MercPtrs[pSoldier->ubTargetID]))
			{
				// no exp from shooting a vehicle that you can't damage and can't move!
				usExpGain = 0;
			}

			// MARKSMANSHIP/DEXTERITY GAIN: throwing knife attack
			StatChange(pSoldier, MARKAMT, (UINT16)(usExpGain / 2), (UINT8)(fGonnaHit ? FALSE : FROM_FAILURE));
			StatChange(pSoldier, DEXTAMT, (UINT16)(usExpGain / 2), (UINT8)(fGonnaHit ? FALSE : FROM_FAILURE));
		}
	}
}

static BOOLEAN SetMuzzleFlashAndBuckshot(SOLDIERTYPE *pSoldier, OBJECTTYPE *pWeaponObj)
{
	BOOLEAN fBuckshot = FALSE;
	if (!CREATURE_OR_BLOODCAT(pSoldier))
	{
		pSoldier->flags.fMuzzleFlash = FALSE;

		if (!IsFlashSuppressor(pWeaponObj, pSoldier))
			pSoldier->flags.fMuzzleFlash = TRUE;

		DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("UseGun: Muzzle flash = %d", pSoldier->flags.fMuzzleFlash));

		if (AmmoTypes[(*pWeaponObj)[0]->data.gun.ubGunAmmoType].numberOfBullets > 1)
			fBuckshot = TRUE;
	}
	return fBuckshot;
}

BOOLEAN UseGunNCTH(SOLDIERTYPE *pSoldier, INT32 sTargetGridNo)
{
	UINT32 uiMuzzleSway;
	INT16 sXMapPos, sYMapPos;
	INT16 sAPCost;
	INT32 iBPCost;
	FLOAT dTargetX, dTargetY, dTargetZ;
	BOOLEAN fBuckshot = FALSE;

	DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("UseGun"));

	CalcShotAPAndBPCost(pSoldier, sTargetGridNo, sAPCost, iBPCost);

	// Flugente: check for underbarrel weapons and use that object if necessary
	OBJECTTYPE *pObjHand = pSoldier->GetUsedWeapon(&(pSoldier->inv[HANDPOS]));
	OBJECTTYPE *pObjAttHand = pSoldier->GetUsedWeapon(&pSoldier->inv[pSoldier->ubAttackingHand]);
	UINT16 usUBItem = pSoldier->GetUsedWeaponNumber(&pSoldier->inv[pSoldier->ubAttackingHand]);

	// Gemini: use attacking hand weapon (pObjAttHand) consistently in NCTH for dual-wielding safety
	ApplyPreShotFocusShockAndCovert(pSoldier, sTargetGridNo, pObjAttHand, usUBItem);

	// CALC MUZZLE SWAY
	if (Item[usUBItem].usItemClass == IC_THROWING_KNIFE)
		uiMuzzleSway = 100 - CalcThrownChanceToHit(pSoldier, sTargetGridNo, pSoldier->aiData.bAimTime, pSoldier->bAimShotLocation);
	else
		uiMuzzleSway = 100 - CalcChanceToHitGun(pSoldier, sTargetGridNo, pSoldier->aiData.bAimTime, pSoldier->bAimShotLocation);

	// ATE: Added if we are in meanwhile, we always hit...
	if (AreInMeanwhile())
	{
		uiMuzzleSway = 0;
	}

	PlayShotSoundAndDeductPoints(pSoldier, pObjHand, pObjAttHand, usUBItem, sAPCost, iBPCost);

	ApplySuppressorWear(pSoldier, pObjAttHand, usUBItem);

	if (ApplyBarrelExtenderWear(pSoldier, pObjAttHand, usUBItem))
	{
		// HEADROCK HAM 4: Muzzle sway INCREASES when a barrel extender falls off.
		if (uiMuzzleSway > 70)
		{
			uiMuzzleSway = 100;
		}
		else
		{
			uiMuzzleSway += 30;
		}
	}

	// Some things we don't do for knives...
	if (Item[usUBItem].usItemClass != IC_THROWING_KNIFE)
	{
		ApplyAmmoAndReloadDelay(pSoldier, pObjAttHand, usUBItem);
		// Gemini: set fMuzzleFlash in NCTH too so MakeNoise reveals unseen night shooters (matches UseGun)
		fBuckshot = SetMuzzleFlashAndBuckshot(pSoldier, pObjAttHand);
	}
	else // throwing knife
	{
		fBuckshot = FALSE;
		pSoldier->flags.fMuzzleFlash = FALSE;
	}

	if (HandleRocketLauncherMisfire(pSoldier, pObjAttHand, usUBItem))
	{
		return FALSE;
	}

	// GET TARGET XY VALUES
	ConvertGridNoToCenterCellXY(sTargetGridNo, &sXMapPos, &sYMapPos);
	GetTargetWorldPositions(pSoldier, sTargetGridNo, &dTargetX, &dTargetY, &dTargetZ);

	INT16 sApertureRatio = 0;
	if (!AreInMeanwhile())
	{
		AdjustTargetCenterPoint(pSoldier, sTargetGridNo, &dTargetX, &dTargetY, &dTargetZ, pObjAttHand, uiMuzzleSway, &sApertureRatio);
	}

	ApplyNCTHShotExperience(pSoldier, pObjAttHand, usUBItem, sApertureRatio);

	CreateShotSmokeAnimation(pSoldier, pObjAttHand, usUBItem);

	FireBulletForNetworkMode(pSoldier, dTargetX, dTargetY, dTargetZ, usUBItem, sApertureRatio, fBuckshot);

	ApplyPostShotEffects(pSoldier, pObjAttHand, usUBItem);

	DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("UseGun: done"));
	return TRUE;
}

BOOLEAN UseGun(SOLDIERTYPE *pSoldier, INT32 sTargetGridNo)
{
	if (UsingNewCTHSystem())
		return UseGunNCTH(pSoldier, sTargetGridNo);

	INT32 iHitChance, iDiceRoll;
	INT16 sXMapPos, sYMapPos;
	INT16 sAPCost;
	INT32 iBPCost;
	FLOAT dTargetX, dTargetY, dTargetZ;
	BOOLEAN fBuckshot;

	DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("UseGun"));

	CalcShotAPAndBPCost(pSoldier, sTargetGridNo, sAPCost, iBPCost);

	// Flugente: check for underbarrel weapons and use that object if necessary
	OBJECTTYPE *pObjUsed = pSoldier->GetUsedWeapon(&pSoldier->inv[pSoldier->ubAttackingHand]);
	UINT16 usUBItem = pSoldier->GetUsedWeaponNumber(&pSoldier->inv[pSoldier->ubAttackingHand]);

	// sevenfm: for PlayWeaponSound
	OBJECTTYPE *pObjHand = pSoldier->GetUsedWeapon(&(pSoldier->inv[HANDPOS]));
	OBJECTTYPE *pObjAttHand = pSoldier->GetUsedWeapon(&pSoldier->inv[pSoldier->ubAttackingHand]);

	ApplyPreShotFocusShockAndCovert(pSoldier, sTargetGridNo, pObjUsed, usUBItem);

	PlayShotSoundAndDeductPoints(pSoldier, pObjHand, pObjAttHand, usUBItem, sAPCost, iBPCost);

	// CALC CHANCE TO HIT
	if (Item[usUBItem].usItemClass == IC_THROWING_KNIFE)
	{
		iHitChance = CalcThrownChanceToHit(pSoldier, sTargetGridNo, pSoldier->aiData.bAimTime, pSoldier->bAimShotLocation);
	}
	else
	{
		fCalculateCTHDuringGunfire = TRUE;
		iHitChance = CalcChanceToHitGun(pSoldier, sTargetGridNo, pSoldier->aiData.bAimTime, pSoldier->bAimShotLocation);
	}
	fCalculateCTHDuringGunfire = FALSE;

	ApplySuppressorWear(pSoldier, pObjUsed, usUBItem);

	if (ApplyBarrelExtenderWear(pSoldier, pObjUsed, usUBItem))
	{
		// big penalty to hit
		if (iHitChance <= (UINT16)(max(30, gGameExternalOptions.ubMinimumCTH + 30)))
		{
			iHitChance = gGameExternalOptions.ubMinimumCTH;
		}
		else
		{
			iHitChance -= 30;
		}
	}

	// ATE: Added if we are in meanwhile, we always hit...
	if (AreInMeanwhile())
	{
		iHitChance = 100;
	}

	// ROLL DICE
	iDiceRoll = PreRandom(100) + 1;

#ifdef JA2BETAVERSION
	if (gfReportHitChances)
	{
		ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"Hit chance was %ld, roll %ld (range %d)", iHitChance, iDiceRoll, PythSpacesAway(pSoldier->sGridNo, pSoldier->sTargetGridNo));
	}
#endif

	BOOLEAN fGonnaHit = (iDiceRoll <= iHitChance);

	// GET TARGET XY VALUES
	ConvertGridNoToCenterCellXY(sTargetGridNo, &sXMapPos, &sYMapPos);
	GetTargetWorldPositions(pSoldier, sTargetGridNo, &dTargetX, &dTargetY, &dTargetZ);

	// Some things we don't do for knives...
	if (Item[usUBItem].usItemClass != IC_THROWING_KNIFE)
	{
		ApplyAmmoAndReloadDelay(pSoldier, pObjUsed, usUBItem);
		ApplyOCTHShotExperience(pSoldier, pObjUsed, usUBItem, iHitChance, fGonnaHit);
		fBuckshot = SetMuzzleFlashAndBuckshot(pSoldier, pObjUsed);
	}
	else // throwing knife
	{
		fBuckshot = FALSE;
		pSoldier->flags.fMuzzleFlash = FALSE;
		ApplyOCTHShotExperience(pSoldier, pObjUsed, usUBItem, iHitChance, fGonnaHit);
	}

	if (HandleRocketLauncherMisfire(pSoldier, pObjUsed, usUBItem))
	{
		return FALSE;
	}

	CreateShotSmokeAnimation(pSoldier, pObjAttHand, usUBItem);

	FireBulletForNetworkMode(pSoldier, dTargetX, dTargetY, dTargetZ, usUBItem, (INT16)(iHitChance - iDiceRoll), fBuckshot);

	ApplyPostShotEffects(pSoldier, pObjUsed, usUBItem);

	DebugMsg(TOPIC_JA2, DBG_LEVEL_3, String("UseGun: done"));
	return TRUE;
}
