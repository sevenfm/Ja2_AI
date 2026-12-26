#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "BulletRicochet.h"
#include "BulletRicochetCore.h"

#include "GameSettings.h"
#include "Interface.h"
#include "Isometric Utils.h"
#include "Item Types.h"
#include "LOS.h"
#include "Points.h"
#include "Random.h"
#include "Soldier Control.h"
#include "Soldier macros.h"
#include "Sound Control.h"
#include "Structure Internals.h"
#include "Tile Animation.h"
#include "Weapons.h"
#include "WorldDef.h"
#include "structure.h"
#include "tiledef.h"

namespace BulletRicochet
{
	namespace
	{
		// Keep Core constants locked to legacy JA2 enums.
		static_assert(Core::kMaterialWoodWall == MATERIAL_WOOD_WALL, "MATERIAL_WOOD_WALL mismatch");
		static_assert(Core::kMaterialPlywoodWall == MATERIAL_PLYWOOD_WALL, "MATERIAL_PLYWOOD_WALL mismatch");
		static_assert(Core::kMaterialLiveWood == MATERIAL_LIVE_WOOD, "MATERIAL_LIVE_WOOD mismatch");
		static_assert(Core::kMaterialFurniture == MATERIAL_FURNITURE, "MATERIAL_FURNITURE mismatch");
		static_assert(Core::kMaterialPorcelain == MATERIAL_PORCELAIN, "MATERIAL_PORCELAIN mismatch");
		static_assert(Core::kMaterialCactus == MATERIAL_CACTUS, "MATERIAL_CACTUS mismatch");
		static_assert(Core::kMaterialStone == MATERIAL_STONE, "MATERIAL_STONE mismatch");
		static_assert(Core::kMaterialConcrete1 == MATERIAL_CONCRETE1, "MATERIAL_CONCRETE1 mismatch");
		static_assert(Core::kMaterialConcrete2 == MATERIAL_CONCRETE2, "MATERIAL_CONCRETE2 mismatch");
		static_assert(Core::kMaterialRock == MATERIAL_ROCK, "MATERIAL_ROCK mismatch");
		static_assert(Core::kMaterialRubber == MATERIAL_RUBBER, "MATERIAL_RUBBER mismatch");
		static_assert(Core::kMaterialSand == MATERIAL_SAND, "MATERIAL_SAND mismatch");
		static_assert(Core::kMaterialSandbag == MATERIAL_SANDBAG, "MATERIAL_SANDBAG mismatch");
		static_assert(Core::kMaterialLightMetal == MATERIAL_LIGHT_METAL, "MATERIAL_LIGHT_METAL mismatch");
		static_assert(Core::kMaterialThickerMetal == MATERIAL_THICKER_METAL, "MATERIAL_THICKER_METAL mismatch");
		static_assert(Core::kMaterialHeavyMetal == MATERIAL_HEAVY_METAL, "MATERIAL_HEAVY_METAL mismatch");
		static_assert(Core::kMaterialIndestructableStone == MATERIAL_INDESTRUCTABLE_STONE, "MATERIAL_INDESTRUCTABLE_STONE mismatch");
		static_assert(Core::kMaterialIndestructableMetal == MATERIAL_INDESTRUCTABLE_METAL, "MATERIAL_INDESTRUCTABLE_METAL mismatch");
		static_assert(Core::kMaterialThickerMetalScreen == MATERIAL_THICKER_METAL_WITH_SCREEN_WINDOWS, "MATERIAL_THICKER_METAL_WITH_SCREEN_WINDOWS mismatch");
		static_assert(Core::kTerrainFlatFloor == FLAT_FLOOR, "FLAT_FLOOR mismatch");
		static_assert(Core::kTerrainPavedRoad == PAVED_ROAD, "PAVED_ROAD mismatch");
		static_assert(Core::kTerrainTrainTracks == TRAIN_TRACKS, "TRAIN_TRACKS mismatch");
		static_assert(Core::kTerrainLowWater == LOW_WATER, "LOW_WATER mismatch");
		static_assert(Core::kTerrainMedWater == MED_WATER, "MED_WATER mismatch");
		static_assert(Core::kTerrainDeepWater == DEEP_WATER, "DEEP_WATER mismatch");

		constexpr UINT16 kExcludedBulletFlags =
			BULLET_FLAG_CREATURE_SPIT |
			BULLET_FLAG_KNIFE |
			BULLET_FLAG_MISSILE |
			BULLET_FLAG_SMALL_MISSILE |
			BULLET_FLAG_TANK_CANNON |
			BULLET_FLAG_FLAME |
			BULLET_FLAG_AIRBURST;

		FIXEDPT DoubleToFixed(double dVal) noexcept
		{
			return static_cast<FIXEDPT>(dVal * static_cast<double>(FIXEDPT_FRACTIONAL_RESOLUTION));
		}

		double FixedToDouble(FIXEDPT qVal) noexcept
		{
			return static_cast<double>(qVal) / static_cast<double>(FIXEDPT_FRACTIONAL_RESOLUTION);
		}

		Core::Config ReadConfig() noexcept
		{
			Core::Config cfg = {};
			cfg.fEnabled = (gGameExternalOptions.fBulletRicochet != FALSE);
			cfg.usChanceModPct = gGameExternalOptions.usBulletRicochetChanceMod;
			cfg.ubMaxBounces = gGameExternalOptions.ubBulletRicochetMaxBounces;
			cfg.ubDamageRetentionPct = gGameExternalOptions.ubBulletRicochetDamageMod;
			cfg.ubMaxGrazingAngleDeg = gGameExternalOptions.ubBulletRicochetMaxAngle;
			cfg.ubSteepBackChancePct = gGameExternalOptions.ubBulletRicochetBackChance;
			cfg.ubHelmetChancePct = gGameExternalOptions.ubBulletRicochetHelmetChance;
			cfg.ubTankChancePct = gGameExternalOptions.ubBulletRicochetTankChance;
			cfg.ubFragmentChanceScalePct = gGameExternalOptions.ubBulletRicochetFragmentScale;
			return cfg;
		}

		Core::PenetrationDeflectionConfig ReadPenetrationDeflectionConfig() noexcept
		{
			Core::PenetrationDeflectionConfig cfg = {};
			cfg.fEnabled = (gGameExternalOptions.fBulletPenetrationDeflection != FALSE);
			cfg.usChanceModPct = gGameExternalOptions.usBulletPenetrationDeflectionChanceMod;
			cfg.ubMaxAngleDeg = gGameExternalOptions.ubBulletPenetrationDeflectionMaxAngle;
			return cfg;
		}

		bool IsEligiblePenetrationDeflectionBullet(const BULLET* pBullet) noexcept
		{
			if (pBullet == nullptr || !pBullet->fReal || pBullet->fFragment)
			{
				return false;
			}
			if ((pBullet->usFlags & kExcludedBulletFlags) != 0)
			{
				return false;
			}
			return true;
		}

		bool IsEligibleBullet(const BULLET* pBullet, const Core::Config& cfg) noexcept
		{
			if (pBullet == nullptr || !pBullet->fReal)
			{
				return false;
			}
			if (pBullet->fFragment && cfg.ubFragmentChanceScalePct == 0)
			{
				return false;
			}
			if ((pBullet->usFlags & kExcludedBulletFlags) != 0)
			{
				return false;
			}
			return true;
		}

		bool ResolveBulletAmmoType(const BULLET* pBullet, UINT8& outAmmoType)
		{
			if (pBullet == nullptr)
			{
				return false;
			}

			if (pBullet->fFragment)
			{
				if (pBullet->fromItem < MAXITEMS && (Item[pBullet->fromItem].usItemClass & IC_EXPLOSV) != 0)
				{
					outAmmoType = Explosive[Item[pBullet->fromItem].ubClassIndex].ubFragType;
					return true;
				}
				return false;
			}

			if (pBullet->ubFirerID == NOBODY || pBullet->pFirer == nullptr)
			{
				return false;
			}

			SOLDIERTYPE* pFirer = pBullet->pFirer;
			OBJECTTYPE* pWeaponObj = pFirer->GetUsedWeapon(&pFirer->inv[pFirer->ubAttackingHand]);
			if (pWeaponObj == nullptr || !pWeaponObj->exists())
			{
				return false;
			}

			outAmmoType = (*pWeaponObj)[0]->data.gun.ubGunAmmoType;
			return true;
		}

		Core::AmmoProfile BuildAmmoProfile(UINT8 ubAmmoType) noexcept
		{
			const AMMOTYPE& ammo = AmmoTypes[ubAmmoType];
			Core::AmmoProfile profile = {};
			profile.iStructMult = ammo.structureImpactReductionMultiplier;
			profile.iStructDiv = ammo.structureImpactReductionDivisor;
			profile.fCanGoThrough = (ammo.canGoThrough != FALSE);
			profile.ubNumBullets = ammo.numberOfBullets;
			profile.fHighExplosive = (ammo.highExplosive != 0);
			profile.ubExplosionSize = ammo.explosionSize;
			profile.fAntiTank = (ammo.antiTank != FALSE);
			profile.fDart = (ammo.dart != FALSE);
			profile.fKnife = (ammo.knife != FALSE);
			profile.fMonsterSpit = (ammo.monsterSpit != 0);
			profile.fFlame = ((ammo.ammoflag & AMMOFLAG_FLAME) != 0);
			profile.fBlind = ((ammo.ammoflag & AMMOFLAG_BLIND) != 0);
			profile.fAirburst = ((ammo.ammoflag & AMMOFLAG_AIRBURST) != 0);
			profile.sLockBustingPower = ammo.lockBustingPower;
			profile.sRicochetChanceModifier = ammo.sRicochetChanceModifier;
			return profile;
		}

		// Returns a uniform random offset in [-maxDeg, +maxDeg] converted to radians.
		double RandomScatterRad(double maxDeg)
		{
			if (maxDeg <= 0.0)
			{
				return 0.0;
			}
			const int span = static_cast<int>(maxDeg * 20.0);
			if (span <= 0)
			{
				return 0.0;
			}
			const int roll = static_cast<int>(PreRandom(static_cast<UINT32>(span + 1))) - (span / 2);
			return (static_cast<double>(roll) / 10.0) * Core::kDegToRad;
		}

		// Rolls a signed deflection in [0.35 * maxDeg, maxDeg] (random sign) in degrees.
		double RandomSignedDeflectionDeg(double maxDeg)
		{
			if (maxDeg <= 0.0)
			{
				return 0.0;
			}
			const double minDeg = maxDeg * 0.35;
			const int span = static_cast<int>((maxDeg - minDeg) * 10.0);
			const double mag = (span > 0)
				? (minDeg + static_cast<double>(PreRandom(static_cast<UINT32>(span + 1))) / 10.0)
				: maxDeg;
			return (PreRandom(2) == 0) ? mag : -mag;
		}

		// Applies a penetration deflection roll; returns TRUE if total deviation >= kSignificantDeflectionDeg.
		BOOLEAN ApplyPenetrationDeflection(BULLET* pBullet, const Core::PenetrationDeflectionEval& eval)
		{
			if (eval.chancePct <= 0 || static_cast<int>(PreRandom(100)) >= eval.chancePct)
			{
				return FALSE;
			}

			const double deltaHorizDeg = RandomSignedDeflectionDeg(eval.maxHorizDeg);
			const double deltaVertRad = RandomScatterRad(eval.maxVertDeg);
			const double deltaVertDeg = deltaVertRad * Core::kRadToDeg;

			const Core::Vec3 dirWorld = {
				FixedToDouble(pBullet->qIncrX),
				FixedToDouble(pBullet->qIncrY),
				FixedToDouble(pBullet->qIncrZ)
			};

			Core::Vec3 newIncr = {};
			double newHorizAngle = 0.0;
			if (!Core::ComputeDeflectedDirection(
				dirWorld,
				deltaHorizDeg * Core::kDegToRad,
				deltaVertRad,
				newIncr,
				newHorizAngle))
			{
				return FALSE;
			}

			pBullet->qIncrX = DoubleToFixed(newIncr.x);
			pBullet->qIncrY = DoubleToFixed(newIncr.y);
			pBullet->qIncrZ = DoubleToFixed(newIncr.z);
			pBullet->ddHorizAngle = newHorizAngle;

			const double totalDeflectionDeg = std::sqrt(deltaHorizDeg * deltaHorizDeg + deltaVertDeg * deltaVertDeg);
			if (totalDeflectionDeg >= Core::kSignificantDeflectionDeg)
			{
				pBullet->fAimed = FALSE;
				pBullet->sTargetGridNo = NOWHERE;
				pBullet->ubTargetID = NOBODY;
				pBullet->sHitBy = 0;
				pBullet->sOrigGridNo = pBullet->sGridNo;
				return TRUE;
			}
			return FALSE;
		}

		void EmitStructureHitNonStopping(
			BULLET* pBullet,
			UINT16 usStructureID,
			INT32 iImpact,
			FIXEDPT qX,
			FIXEDPT qY,
			FIXEDPT qZ)
		{
			const FIXEDPT qHalf = DoubleToFixed(0.5);
			const INT16 sXPos = static_cast<INT16>(FIXEDPT_TO_INT32(qX + qHalf));
			const INT16 sYPos = static_cast<INT16>(FIXEDPT_TO_INT32(qY + qHalf));
			const INT16 sZPos = static_cast<INT16>(CONVERT_HEIGHTUNITS_TO_PIXELS(FIXEDPT_TO_INT32(qZ + qHalf)));

			StructureHit(
				pBullet->iBullet,
				pBullet->fromItem,
				static_cast<INT16>(pBullet->ubItemStatus),
				pBullet->ubFirerID,
				static_cast<UINT16>(sXPos),
				sYPos,
				sZPos,
				usStructureID,
				iImpact,
				FALSE);
		}

		void SpawnMetalRicochetSpark(INT32 sGridNo, INT16 sXPos, INT16 sYPos, INT16 sZPos, bool fPlaySound)
		{
			if (fPlaySound)
			{
				const UINT32 uiSound = static_cast<UINT32>(S_METAL_IMPACT1 + Random(3));
				PlayJA2Sample(uiSound, RATE_11025, SoundVolume(MIDVOLUME, sGridNo), 1, SoundDir(sGridNo));
			}

			ANITILE_PARAMS aniParams;
			std::memset(&aniParams, 0, sizeof(aniParams));
			aniParams.sGridNo = sGridNo;
			aniParams.ubLevelID = ANI_STRUCT_LEVEL;
			aniParams.usTileType = FIRSTMISS;
			aniParams.usTileIndex = FIRSTMISS1;
			aniParams.sDelay = 80;
			aniParams.sStartFrame = 0;
			aniParams.uiFlags = ANITILE_FORWARD;

			ANITILE* pNode = CreateAnimationTile(&aniParams);
			if (pNode != nullptr && pNode->pLevelNode != nullptr)
			{
				pNode->pLevelNode->uiFlags |= LEVELNODE_USEABSOLUTEPOS;
				pNode->pLevelNode->sRelativeX = sXPos;
				pNode->pLevelNode->sRelativeY = sYPos;
				pNode->pLevelNode->sRelativeZ = sZPos;
			}
		}

		void RefreshBulletGridCoords(BULLET* pBullet)
		{
			pBullet->iCurrTileX = FIXEDPT_TO_TILE_NUM(pBullet->qCurrX);
			pBullet->iCurrTileY = FIXEDPT_TO_TILE_NUM(pBullet->qCurrY);
			pBullet->bLOSIndexX = FIXEDPT_TO_LOS_INDEX(pBullet->qCurrX);
			pBullet->bLOSIndexY = FIXEDPT_TO_LOS_INDEX(pBullet->qCurrY);
			pBullet->iCurrCubesZ = CONVERT_HEIGHTUNITS_TO_INDEX(FIXEDPT_TO_INT32(pBullet->qCurrZ));

			if (pBullet->iCurrTileX >= 0 && pBullet->iCurrTileX < WORLD_COLS &&
				pBullet->iCurrTileY >= 0 && pBullet->iCurrTileY < WORLD_ROWS)
			{
				pBullet->sGridNo = MAPROWCOLTOPOS(pBullet->iCurrTileY, pBullet->iCurrTileX);
			}
		}

		void ApplyRicochetState(
			BULLET* pBullet,
			const Core::Vec3& newIncrWorld,
			double newHorizAngle,
			INT32 iNewImpact,
			UINT16 usIgnoreStructureID,
			uint8_t ubSkipTiles)
		{
			pBullet->qIncrX = DoubleToFixed(newIncrWorld.x);
			pBullet->qIncrY = DoubleToFixed(newIncrWorld.y);
			pBullet->qIncrZ = DoubleToFixed(newIncrWorld.z);
			pBullet->ddHorizAngle = newHorizAngle;

			RefreshBulletGridCoords(pBullet);

			const uint8_t ubNextBounces = static_cast<uint8_t>(
				(std::min)(255, static_cast<int>(Core::UnpackRicochetCount(pBullet->sUnused)) + 1));
			pBullet->sUnused = Core::PackRicochetMeta(ubNextBounces, ubSkipTiles);
			pBullet->usFlags |= BULLET_FLAG_RICOCHET;
			pBullet->usLastStructureHit = usIgnoreStructureID;

			// Re-anchor origin at the bounce point so subsequent hit direction and
			// directional armor plates evaluate from the ricochet surface.
			pBullet->sOrigGridNo = pBullet->sGridNo;
			pBullet->sTargetGridNo = NOWHERE;
			pBullet->ubTargetID = NOBODY;
			pBullet->fAimed = FALSE;
			pBullet->sHitBy = 0;

			pBullet->iImpact = iNewImpact;
			pBullet->iImpactReduction = 0;

			// Shorten remaining effective range so ricocheted rounds drop quickly under gravity
			// instead of flying across the whole map and dragging out turns.
			const INT32 iRemainingRange = (std::max)(30, (pBullet->iRange * 3) / 5);
			pBullet->iRange = (std::min)(pBullet->iRange, pBullet->iLoop + iRemainingRange);
		}

		Core::Vec3 ExtractStructureNormal(
			const STRUCTURE* pStructure,
			const BULLET* pBullet,
			INT8 bOldLOSIndexX,
			INT8 bOldLOSIndexY,
			INT32 iOldCubesZ,
			INT32 iCurrCubesAboveLevelZ,
			const Core::Vec3& dirWorld) noexcept
		{
			if ((pStructure->fFlags & STRUCTURE_WALLSTUFF) != 0)
			{
				if (pStructure->ubWallOrientation == INSIDE_TOP_RIGHT ||
					pStructure->ubWallOrientation == OUTSIDE_TOP_RIGHT)
				{
					return { (dirWorld.x > 0.0) ? -1.0 : 1.0, 0.0, 0.0 };
				}
				if (pStructure->ubWallOrientation == INSIDE_TOP_LEFT ||
					pStructure->ubWallOrientation == OUTSIDE_TOP_LEFT)
				{
					return { 0.0, (dirWorld.y > 0.0) ? -1.0 : 1.0, 0.0 };
				}
			}

			bool solidAtOldXCurrY = false;
			bool solidAtCurrXOldY = false;

			if (pStructure->pShape != nullptr &&
				iCurrCubesAboveLevelZ >= 0 && iCurrCubesAboveLevelZ < PROFILE_Z_SIZE)
			{
				const UINT8 ubHeightMask = AtHeight[iCurrCubesAboveLevelZ];
				if (bOldLOSIndexX >= 0 && bOldLOSIndexX < PROFILE_X_SIZE &&
					pBullet->bLOSIndexY >= 0 && pBullet->bLOSIndexY < PROFILE_Y_SIZE)
				{
					solidAtOldXCurrY = (((*(pStructure->pShape))[bOldLOSIndexX][pBullet->bLOSIndexY] & ubHeightMask) != 0);
				}
				if (pBullet->bLOSIndexX >= 0 && pBullet->bLOSIndexX < PROFILE_X_SIZE &&
					bOldLOSIndexY >= 0 && bOldLOSIndexY < PROFILE_Y_SIZE)
				{
					solidAtCurrXOldY = (((*(pStructure->pShape))[pBullet->bLOSIndexX][bOldLOSIndexY] & ubHeightMask) != 0);
				}
			}

			return Core::ComputeVoxelEntryNormal(
				bOldLOSIndexX,
				bOldLOSIndexY,
				iOldCubesZ,
				pBullet->bLOSIndexX,
				pBullet->bLOSIndexY,
				pBullet->iCurrCubesZ,
				dirWorld,
				solidAtOldXCurrY,
				solidAtCurrXOldY);
		}
	}

	BOOLEAN IsRicochetBullet(const BULLET* pBullet)
	{
		if (pBullet == nullptr)
		{
			return FALSE;
		}
		return ((pBullet->usFlags & BULLET_FLAG_RICOCHET) != 0) ? TRUE : FALSE;
	}

	UINT8 GetRicochetCount(const BULLET* pBullet)
	{
		if (pBullet == nullptr)
		{
			return 0;
		}
		return Core::UnpackRicochetCount(pBullet->sUnused);
	}

	BOOLEAN ShouldIgnoreStructureAfterRicochet(const BULLET* pBullet, UINT16 usStructureID)
	{
		if (pBullet == nullptr || (pBullet->usFlags & BULLET_FLAG_RICOCHET) == 0)
		{
			return FALSE;
		}
		if (usStructureID == INVALID_STRUCTURE_ID || usStructureID == 0)
		{
			return FALSE;
		}

		const uint8_t ubSkipTiles = Core::UnpackRicochetSkipTiles(pBullet->sUnused);
		if (ubSkipTiles > 0 && pBullet->usLastStructureHit == usStructureID)
		{
			return TRUE;
		}
		return FALSE;
	}

	void OnBulletEnteredNewTile(BULLET* pBullet)
	{
		if (pBullet == nullptr || (pBullet->usFlags & BULLET_FLAG_RICOCHET) == 0)
		{
			return;
		}
		const uint8_t ubSkipTiles = Core::UnpackRicochetSkipTiles(pBullet->sUnused);
		if (ubSkipTiles > 0)
		{
			const uint8_t ubBounces = Core::UnpackRicochetCount(pBullet->sUnused);
			pBullet->sUnused = Core::PackRicochetMeta(ubBounces, static_cast<uint8_t>(ubSkipTiles - 1));
		}
	}

	BOOLEAN TryStructureRicochet(
		BULLET* pBullet,
		const STRUCTURE* pStructure,
		INT32 /*iGridNo*/,
		INT8 bOldLOSIndexX,
		INT8 bOldLOSIndexY,
		INT32 iOldCubesZ,
		INT32 iCurrCubesAboveLevelZ,
		INT32 iPreHitImpactReduction,
		BOOLEAN fPrePenetration)
	{
		const Core::Config cfg = ReadConfig();
		if (!cfg.fEnabled || !IsEligibleBullet(pBullet, cfg) || pStructure == nullptr ||
			pStructure->pDBStructureRef == nullptr || pStructure->pDBStructureRef->pDBStructure == nullptr)
		{
			return FALSE;
		}

		// Exclude corpses, people, regular vehicle structures, trees, fences, and open windows.
		if ((pStructure->fFlags & (STRUCTURE_PERSON | STRUCTURE_CORPSE | STRUCTURE_VEHICLE | STRUCTURE_TREE | STRUCTURE_ANYFENCE)) != 0)
		{
			return FALSE;
		}

		const bool fFragment = (pBullet->fFragment != FALSE);
		const uint8_t ubBounces = Core::UnpackRicochetCount(pBullet->sUnused);
		if (ubBounces >= Core::EffectiveMaxBounces(fFragment, cfg))
		{
			return FALSE;
		}

		const UINT8 ubArmour = pStructure->pDBStructureRef->pDBStructure->ubArmour;
		const Core::SurfaceKind surface = Core::ClassifyStructureMaterial(ubArmour);
		if (surface == Core::SurfaceKind::None)
		{
			return FALSE;
		}

		if (fPrePenetration && !Core::IsHardStructureSurface(surface))
		{
			return FALSE;
		}

		UINT8 ubAmmoType = 0;
		if (!ResolveBulletAmmoType(pBullet, ubAmmoType))
		{
			return FALSE;
		}

		const Core::AmmoProfile ammo = BuildAmmoProfile(ubAmmoType);
		const int ammoModPct = Core::ScaleAmmoModifierForFragment(Core::ComputeAmmoModifierPct(ammo), fFragment, cfg);
		if (ammoModPct <= 0)
		{
			return FALSE;
		}

		const Core::Vec3 dirWorld = {
			FixedToDouble(pBullet->qIncrX),
			FixedToDouble(pBullet->qIncrY),
			FixedToDouble(pBullet->qIncrZ)
		};

		const Core::Vec3 normalIso = ExtractStructureNormal(
			pStructure,
			pBullet,
			bOldLOSIndexX,
			bOldLOSIndexY,
			iOldCubesZ,
			iCurrCubesAboveLevelZ,
			dirWorld);

		const double grazingDeg = Core::ComputeGrazingAngleDeg(dirWorld, normalIso);
		if (fPrePenetration && grazingDeg > Core::kPrePenetrationMaxGrazingDeg)
		{
			return FALSE;
		}

		const int chancePct = Core::ComputeSurfaceRicochetChancePct(surface, grazingDeg, ammoModPct, ubBounces, cfg);
		if (chancePct <= 0 || static_cast<int>(PreRandom(100)) >= chancePct)
		{
			return FALSE;
		}

		const INT32 iImpactBeforeHit = (std::max)(0, pBullet->iImpact - iPreHitImpactReduction);
		const bool fSteepBounce = (grazingDeg > static_cast<double>(cfg.ubMaxGrazingAngleDeg));
		const INT32 iNewImpact = Core::ComputePostBounceImpact(iImpactBeforeHit, ammo, fSteepBounce, cfg);
		if (iNewImpact < 2)
		{
			return FALSE;
		}

		// Scatter is wider on rough stone or steep splashback, tighter on smooth grazing metal.
		double horizScatterDeg = (surface == Core::SurfaceKind::StoneConcrete) ? 8.0 : 4.5;
		double vertScatterDeg = (surface == Core::SurfaceKind::StoneConcrete) ? 4.0 : 2.5;
		if (fSteepBounce)
		{
			horizScatterDeg = 22.0;
			vertScatterDeg = 10.0;
		}

		Core::Vec3 newIncr = {};
		double newHorizAngle = 0.0;
		if (!Core::ComputeReflectedDirection(
			dirWorld,
			normalIso,
			RandomScatterRad(horizScatterDeg),
			RandomScatterRad(vertScatterDeg),
			newIncr,
			newHorizAngle))
		{
			return FALSE;
		}

		// Step back to pre-collision point before reflecting so the bullet leaves the solid voxel cleanly.
		const FIXEDPT qImpactX = pBullet->qCurrX - pBullet->qIncrX;
		const FIXEDPT qImpactY = pBullet->qCurrY - pBullet->qIncrY;
		const FIXEDPT qImpactZ = pBullet->qCurrZ - pBullet->qIncrZ;

		// Emit surface chip/spark/sound without stopping the bullet (restore pre-hit reduction
		// briefly so DamageStructure sees realistic impact).
		pBullet->iImpactReduction = iPreHitImpactReduction;
		EmitStructureHitNonStopping(pBullet, pStructure->usStructureID, 1, qImpactX, qImpactY, qImpactZ);

		pBullet->qCurrX = qImpactX;
		pBullet->qCurrY = qImpactY;
		pBullet->qCurrZ = qImpactZ;

		ApplyRicochetState(pBullet, newIncr, newHorizAngle, iNewImpact, pStructure->usStructureID, 1u);
		return TRUE;
	}

	BOOLEAN TryHorizontalRicochet(
		BULLET* pBullet,
		INT32 iGridNo,
		BOOLEAN fRoof,
		FIXEDPT qImpactX,
		FIXEDPT qImpactY,
		FIXEDPT qImpactZ,
		FIXEDPT qPlaneZ)
	{
		const Core::Config cfg = ReadConfig();
		if (!cfg.fEnabled || !IsEligibleBullet(pBullet, cfg) || !GridNoOnVisibleWorldTile(iGridNo))
		{
			return FALSE;
		}

		const bool fFragment = (pBullet->fFragment != FALSE);
		const uint8_t ubBounces = Core::UnpackRicochetCount(pBullet->sUnused);
		if (ubBounces >= Core::EffectiveMaxBounces(fFragment, cfg))
		{
			return FALSE;
		}

		const Core::SurfaceKind surface = fRoof
			? Core::SurfaceKind::Roof
			: Core::ClassifyTerrain(gpWorldLevelData[iGridNo].ubTerrainID);
		if (surface == Core::SurfaceKind::None)
		{
			return FALSE;
		}

		UINT8 ubAmmoType = 0;
		if (!ResolveBulletAmmoType(pBullet, ubAmmoType))
		{
			return FALSE;
		}

		const Core::AmmoProfile ammo = BuildAmmoProfile(ubAmmoType);
		const int ammoModPct = Core::ScaleAmmoModifierForFragment(Core::ComputeAmmoModifierPct(ammo), fFragment, cfg);
		if (ammoModPct <= 0)
		{
			return FALSE;
		}

		const Core::Vec3 dirWorld = {
			FixedToDouble(pBullet->qIncrX),
			FixedToDouble(pBullet->qIncrY),
			FixedToDouble(pBullet->qIncrZ)
		};

		// Horizontal plane normal points opposite vertical travel direction.
		const Core::Vec3 normalIso = { 0.0, 0.0, (dirWorld.z <= 0.0) ? 1.0 : -1.0 };
		const double grazingDeg = Core::ComputeGrazingAngleDeg(dirWorld, normalIso);

		const int chancePct = Core::ComputeSurfaceRicochetChancePct(surface, grazingDeg, ammoModPct, ubBounces, cfg);
		if (chancePct <= 0 || static_cast<int>(PreRandom(100)) >= chancePct)
		{
			return FALSE;
		}

		const INT32 iImpactBeforeHit = (std::max)(0, pBullet->iImpact - pBullet->iImpactReduction);
		const INT32 iNewImpact = Core::ComputePostBounceImpact(iImpactBeforeHit, ammo, false, cfg);
		if (iNewImpact < 2)
		{
			return FALSE;
		}

		const double horizScatterDeg = (surface == Core::SurfaceKind::Water) ? 3.5 : 6.0;
		const double vertScatterDeg = (surface == Core::SurfaceKind::Water) ? 2.0 : 3.5;

		Core::Vec3 newIncr = {};
		double newHorizAngle = 0.0;
		if (!Core::ComputeReflectedDirection(
			dirWorld,
			normalIso,
			RandomScatterRad(horizScatterDeg),
			RandomScatterRad(vertScatterDeg),
			newIncr,
			newHorizAngle))
		{
			return FALSE;
		}

		// Emit impact effect (dirt/road spark or water splash + ripple) without stopping bullet.
		const UINT16 usStructId = fRoof ? 0 : INVALID_STRUCTURE_ID;
		EmitStructureHitNonStopping(pBullet, usStructId, 0, qImpactX, qImpactY, qImpactZ);

		// Place bullet safely on the incoming side of the horizontal plane so the next
		// frame does not immediately re-trigger the plane crossing.
		const FIXEDPT qMargin = DoubleToFixed(2.0);
		pBullet->qCurrX = qImpactX;
		pBullet->qCurrY = qImpactY;
		if (normalIso.z > 0.0)
		{
			pBullet->qCurrZ = qPlaneZ + qMargin;
		}
		else
		{
			pBullet->qCurrZ = qPlaneZ - qMargin;
		}

		ApplyRicochetState(pBullet, newIncr, newHorizAngle, iNewImpact, INVALID_STRUCTURE_ID, 0u);
		return TRUE;
	}

	BOOLEAN TryHelmetRicochet(
		BULLET* pBullet,
		SOLDIERTYPE* pTarget,
		UINT8 ubAmmoType,
		INT32 iOrigImpact,
		INT16 sHitBy,
		INT16 sXPos,
		INT16 sYPos,
		INT16 sZPos,
		HelmetRicochetOutcome* pOut)
	{
		if (pOut != nullptr)
		{
			pOut->fRicocheted = FALSE;
			pOut->iReducedDamage = 0;
			pOut->iReducedBreathLoss = 0;
		}

		const Core::Config cfg = ReadConfig();
		if (!cfg.fEnabled || !IsEligibleBullet(pBullet, cfg) || pTarget == nullptr || pOut == nullptr)
		{
			return FALSE;
		}

		if ((pTarget->flags.uiStatusFlags & SOLDIER_VEHICLE) != 0 ||
			TANK(pTarget) || AM_A_ROBOT(pTarget) || CREATURE_OR_BLOODCAT(pTarget))
		{
			return FALSE;
		}

		OBJECTTYPE* pHelmet = &pTarget->inv[HELMETPOS];
		if (!pHelmet->exists())
		{
			return FALSE;
		}

		const UINT16 usHelmetItem = pHelmet->usItem;
		if (Item[usHelmetItem].usItemClass != IC_ARMOUR || !Item[usHelmetItem].metal)
		{
			return FALSE;
		}

		const INT16 sStatus = (*pHelmet)[0]->data.objectStatus;
		if (sStatus < USABLE)
		{
			return FALSE;
		}

		const UINT16 ubArmourIdx = Item[usHelmetItem].ubClassIndex;
		const INT32 iCoverage = Armour[ubArmourIdx].ubCoverage;
		const INT32 iProtection = Armour[ubArmourIdx].ubProtection;
		if (iProtection <= 0)
		{
			return FALSE;
		}

		const bool fFragment = (pBullet->fFragment != FALSE);
		const uint8_t ubBounces = Core::UnpackRicochetCount(pBullet->sUnused);
		if (ubBounces >= Core::EffectiveMaxBounces(fFragment, cfg))
		{
			return FALSE;
		}

		const Core::AmmoProfile ammo = BuildAmmoProfile(ubAmmoType);
		const int ammoModPct = Core::ScaleAmmoModifierForFragment(Core::ComputeAmmoModifierPct(ammo), fFragment, cfg);
		if (ammoModPct <= 0)
		{
			return FALSE;
		}

		// Helmet coverage & condition check: bullet must actually strike intact helmet surface.
		if (static_cast<INT32>(PreRandom(100)) + 1 > iCoverage ||
			static_cast<INT32>(PreRandom(100)) + 1 > sStatus)
		{
			return FALSE;
		}

		int chancePct = Core::ComputeHelmetRicochetChancePct(
			iOrigImpact,
			iProtection,
			sHitBy,
			ammoModPct,
			ubBounces,
			cfg);
		if (fFragment)
		{
			chancePct = (chancePct * static_cast<int>(cfg.ubFragmentChanceScalePct) + 50) / 100;
		}
		if (chancePct <= 0 || static_cast<int>(PreRandom(100)) >= chancePct)
		{
			return FALSE;
		}

		// Apply reduced helmet wear (~40% of normal degrade, minimum 1).
		const INT32 iNormalDegrade = (iProtection * Armour[ubArmourIdx].ubDegradePercent) / 100;
		const INT32 iRicochetWear = (std::max)(1, (iNormalDegrade * 2) / 5);
		(*pHelmet)[0]->data.objectStatus = static_cast<INT16>((std::max)(0, static_cast<int>(sStatus) - iRicochetWear));
		if ((*pHelmet)[0]->data.objectStatus < USABLE)
		{
			DeleteObj(pHelmet);
			DirtyMercPanelInterface(pTarget, DIRTYLEVEL2);
		}

		// Greatly reduced HP damage (graze/blunt impact) + partial concussion breath shock.
		const INT32 iReducedDamage = (std::max)(1, (std::min)(4, iOrigImpact / 10));
		const INT32 iBreathBase = (iOrigImpact * APBPConstants[BP_GET_WOUNDED] *
			(pTarget->bBreathMax * 100 - pTarget->sBreathRed)) / 10000;
		const INT32 iReducedBreath = (iBreathBase * 45) / 100;

		pOut->fRicocheted = TRUE;
		pOut->iReducedDamage = iReducedDamage;
		pOut->iReducedBreathLoss = iReducedBreath;

		SpawnMetalRicochetSpark(pTarget->sGridNo, sXPos, sYPos, sZPos, true);

		// Physically deflect bullet sideways and upward off the curved steel helmet dome.
		const Core::Vec3 dirWorld = {
			FixedToDouble(pBullet->qIncrX),
			FixedToDouble(pBullet->qIncrY),
			FixedToDouble(pBullet->qIncrZ)
		};
		const double baseHoriz = std::atan2(dirWorld.y, dirWorld.x);
		const double sideSign = (PreRandom(2) == 0) ? 1.0 : -1.0;
		const double deflectHoriz = baseHoriz + sideSign * (25.0 + static_cast<double>(PreRandom(41))) * Core::kDegToRad;
		const double deflectPitch = (15.0 + static_cast<double>(PreRandom(26))) * Core::kDegToRad;

		Core::Vec3 newIncr = {};
		newIncr.x = std::cos(deflectHoriz);
		newIncr.y = std::sin(deflectHoriz);
		newIncr.z = std::tan(deflectPitch) * Core::kHeightUnitsPerCell;

		const INT32 iNewImpact = (std::max)(2, Core::ComputePostBounceImpact(iOrigImpact, ammo, false, cfg));
		ApplyRicochetState(pBullet, newIncr, deflectHoriz, iNewImpact, pTarget->ubID, 1u);
		return TRUE;
	}

	BOOLEAN TryTankRicochet(
		BULLET* pBullet,
		SOLDIERTYPE* pTarget,
		UINT8 ubAmmoType,
		INT16 sXPos,
		INT16 sYPos,
		INT16 sZPos)
	{
		const Core::Config cfg = ReadConfig();
		if (!cfg.fEnabled || !IsEligibleBullet(pBullet, cfg) || pTarget == nullptr || !TANK(pTarget))
		{
			return FALSE;
		}

		const bool fFragment = (pBullet->fFragment != FALSE);
		const uint8_t ubBounces = Core::UnpackRicochetCount(pBullet->sUnused);
		if (ubBounces >= Core::EffectiveMaxBounces(fFragment, cfg))
		{
			return FALSE;
		}

		const Core::AmmoProfile ammo = BuildAmmoProfile(ubAmmoType);
		const int ammoModPct = Core::ScaleAmmoModifierForFragment(Core::ComputeAmmoModifierPct(ammo), fFragment, cfg);
		if (ammoModPct <= 0)
		{
			return FALSE;
		}

		const Core::Vec3 dirWorld = {
			FixedToDouble(pBullet->qIncrX),
			FixedToDouble(pBullet->qIncrY),
			FixedToDouble(pBullet->qIncrZ)
		};

		// Compute outward normal from tank center to bullet impact point, with slight upward
		// slope component to model sloped tank armor.
		const double relX = FixedToDouble(pBullet->qCurrX) - static_cast<double>(pTarget->dXPos);
		const double relY = FixedToDouble(pBullet->qCurrY) - static_cast<double>(pTarget->dYPos);
		Core::Vec3 normalIso = Core::NormalizeVec({ relX, relY, 0.25 });
		if (normalIso.x == 0.0 && normalIso.y == 0.0 && normalIso.z == 0.0)
		{
			normalIso = Core::NormalizeVec({ -dirWorld.x, -dirWorld.y, 0.25 });
		}

		const double grazingDeg = Core::ComputeGrazingAngleDeg(dirWorld, normalIso);
		const int chancePct = Core::ComputeTankRicochetChancePct(grazingDeg, ammoModPct, ubBounces, cfg);
		if (chancePct <= 0 || static_cast<int>(PreRandom(100)) >= chancePct)
		{
			return FALSE;
		}

		const INT32 iImpactBeforeHit = (std::max)(0, pBullet->iImpact - pBullet->iImpactReduction);
		const bool fSteepBounce = (grazingDeg > static_cast<double>(cfg.ubMaxGrazingAngleDeg));
		const INT32 iNewImpact = Core::ComputePostBounceImpact(iImpactBeforeHit, ammo, fSteepBounce, cfg);
		if (iNewImpact < 2)
		{
			return FALSE;
		}

		Core::Vec3 newIncr = {};
		double newHorizAngle = 0.0;
		if (!Core::ComputeReflectedDirection(
			dirWorld,
			normalIso,
			RandomScatterRad(fSteepBounce ? 18.0 : 8.0),
			RandomScatterRad(6.0),
			newIncr,
			newHorizAngle))
		{
			return FALSE;
		}

		// Tank WeaponHit already plays S_METAL_IMPACT; emit the visual spark at impact point.
		SpawnMetalRicochetSpark(pBullet->sGridNo, sXPos, sYPos, sZPos, false);

		// Step back slightly before reflecting and skip this multi-tile tank's ID for 2 tile crossings.
		pBullet->qCurrX -= pBullet->qIncrX;
		pBullet->qCurrY -= pBullet->qIncrY;
		pBullet->qCurrZ -= pBullet->qIncrZ;

		ApplyRicochetState(pBullet, newIncr, newHorizAngle, iNewImpact, pTarget->ubID, 2u);
		return TRUE;
	}

	BOOLEAN TryStructurePenetrationDeflection(
		BULLET* pBullet,
		const STRUCTURE* pStructure,
		INT8 bOldLOSIndexX,
		INT8 bOldLOSIndexY,
		INT32 iOldCubesZ,
		INT32 iCurrCubesAboveLevelZ,
		INT32 iPreHitImpactReduction,
		INT32 iRemainingImpact)
	{
		const Core::PenetrationDeflectionConfig cfg = ReadPenetrationDeflectionConfig();
		if (!cfg.fEnabled || !IsEligiblePenetrationDeflectionBullet(pBullet) || pStructure == nullptr ||
			pStructure->pDBStructureRef == nullptr || pStructure->pDBStructureRef->pDBStructure == nullptr)
		{
			return FALSE;
		}

		if ((pStructure->fFlags & (STRUCTURE_PERSON | STRUCTURE_CORPSE | STRUCTURE_ANYFENCE)) != 0)
		{
			return FALSE;
		}

		const UINT8 ubArmour = pStructure->pDBStructureRef->pDBStructure->ubArmour;
		if (!Core::IsDeflectablePenetrationMaterial(ubArmour))
		{
			return FALSE;
		}

		const INT32 iImpactLost = pBullet->iImpactReduction - iPreHitImpactReduction;
		const INT32 iImpactBefore = iRemainingImpact + iImpactLost;
		if (iImpactLost <= 0 || iImpactBefore <= 0)
		{
			return FALSE;
		}

		UINT8 ubAmmoType = 0;
		if (!ResolveBulletAmmoType(pBullet, ubAmmoType))
		{
			return FALSE;
		}

		const Core::Vec3 dirWorld = {
			FixedToDouble(pBullet->qIncrX),
			FixedToDouble(pBullet->qIncrY),
			FixedToDouble(pBullet->qIncrZ)
		};
		const Core::Vec3 normalIso = ExtractStructureNormal(
			pStructure,
			pBullet,
			bOldLOSIndexX,
			bOldLOSIndexY,
			iOldCubesZ,
			iCurrCubesAboveLevelZ,
			dirWorld);
		const double grazingDeg = Core::ComputeGrazingAngleDeg(dirWorld, normalIso);

		const Core::AmmoProfile ammo = BuildAmmoProfile(ubAmmoType);
		const Core::PenetrationDeflectionEval eval = Core::EvaluateStructurePenetrationDeflection(
			iImpactBefore,
			iImpactLost,
			pBullet->iImpact,
			grazingDeg,
			ammo,
			cfg);

		return ApplyPenetrationDeflection(pBullet, eval);
	}

	void TryWindowPenetrationDeflection(
		BULLET* pBullet,
		UINT8 ubWallOrientation)
	{
		const Core::PenetrationDeflectionConfig cfg = ReadPenetrationDeflectionConfig();
		if (!cfg.fEnabled || !IsEligiblePenetrationDeflectionBullet(pBullet))
		{
			return;
		}

		UINT8 ubAmmoType = 0;
		if (!ResolveBulletAmmoType(pBullet, ubAmmoType))
		{
			return;
		}

		const Core::Vec3 dirWorld = {
			FixedToDouble(pBullet->qIncrX),
			FixedToDouble(pBullet->qIncrY),
			FixedToDouble(pBullet->qIncrZ)
		};

		Core::Vec3 normalIso = { 0.0, 0.0, 0.0 };
		if (ubWallOrientation == INSIDE_TOP_RIGHT || ubWallOrientation == OUTSIDE_TOP_RIGHT)
		{
			normalIso.x = (dirWorld.x > 0.0) ? -1.0 : 1.0;
		}
		else if (ubWallOrientation == INSIDE_TOP_LEFT || ubWallOrientation == OUTSIDE_TOP_LEFT)
		{
			normalIso.y = (dirWorld.y > 0.0) ? -1.0 : 1.0;
		}
		else
		{
			return;
		}

		const double grazingDeg = Core::ComputeGrazingAngleDeg(dirWorld, normalIso);
		const Core::AmmoProfile ammo = BuildAmmoProfile(ubAmmoType);
		const Core::PenetrationDeflectionEval eval = Core::EvaluateWindowPenetrationDeflection(
			pBullet->iImpact,
			grazingDeg,
			ammo,
			cfg);

		ApplyPenetrationDeflection(pBullet, eval);
	}

	void TryBodyPenetrationDeflection(
		BULLET* pBullet,
		UINT8 ubAmmoType,
		INT32 iImpactBefore,
		INT32 iImpactRemaining)
	{
		const Core::PenetrationDeflectionConfig cfg = ReadPenetrationDeflectionConfig();
		if (!cfg.fEnabled || !IsEligiblePenetrationDeflectionBullet(pBullet))
		{
			return;
		}

		const Core::AmmoProfile ammo = BuildAmmoProfile(ubAmmoType);
		const Core::PenetrationDeflectionEval eval = Core::EvaluateBodyPenetrationDeflection(
			iImpactBefore,
			iImpactRemaining,
			pBullet->iImpact,
			ammo,
			cfg);

		ApplyPenetrationDeflection(pBullet, eval);
	}
}
