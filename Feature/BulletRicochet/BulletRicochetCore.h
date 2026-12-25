#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace BulletRicochet
{
	namespace Core
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kDegToRad = kPi / 180.0;
		constexpr double kRadToDeg = 180.0 / kPi;

		// Matches JA2 HEIGHTUNITS_PER_CELL = 256.0 / 10.0 (Tactical/LOS.h).
		constexpr double kHeightUnitsPerCell = 25.6;

		// Max vertical pitch magnitude after ricochet so tan(pitch) stays bounded
		// and MoveBullet() never stalls horizontally.
		constexpr double kMaxReflectedPitchRad = 70.0 * kDegToRad;

		// Shallow grazing angle threshold (degrees) where hard stone/concrete/thick+heavy
		// metal rolls ricochet before structure penetration.
		constexpr double kPrePenetrationMaxGrazingDeg = 20.0;

		// Legacy MATERIAL_* indices (TileEngine/structure.h) — static_asserted in .cpp.
		constexpr uint8_t kMaterialWoodWall = 1;
		constexpr uint8_t kMaterialPlywoodWall = 2;
		constexpr uint8_t kMaterialLiveWood = 3;
		constexpr uint8_t kMaterialFurniture = 5;
		constexpr uint8_t kMaterialPorcelain = 6;
		constexpr uint8_t kMaterialCactus = 7;
		constexpr uint8_t kMaterialStone = 11;
		constexpr uint8_t kMaterialConcrete1 = 12;
		constexpr uint8_t kMaterialConcrete2 = 13;
		constexpr uint8_t kMaterialRock = 14;
		constexpr uint8_t kMaterialRubber = 15;
		constexpr uint8_t kMaterialSand = 16;
		constexpr uint8_t kMaterialSandbag = 18;
		constexpr uint8_t kMaterialLightMetal = 21;
		constexpr uint8_t kMaterialThickerMetal = 22;
		constexpr uint8_t kMaterialHeavyMetal = 23;
		constexpr uint8_t kMaterialIndestructableStone = 24;
		constexpr uint8_t kMaterialIndestructableMetal = 25;
		constexpr uint8_t kMaterialThickerMetalScreen = 26;

		// Deflection magnitude (degrees) above which aimed-shot bonuses are cleared
		// and MoveBullet() ends the current frame cleanly for crisp tracer bends.
		constexpr double kSignificantDeflectionDeg = 4.0;

		// Legacy TerrainTypeDefines indices (TileEngine/tiledef.h) — static_asserted in .cpp.
		constexpr uint8_t kTerrainFlatFloor = 2;
		constexpr uint8_t kTerrainPavedRoad = 3;
		constexpr uint8_t kTerrainTrainTracks = 7;
		constexpr uint8_t kTerrainLowWater = 8;
		constexpr uint8_t kTerrainMedWater = 9;
		constexpr uint8_t kTerrainDeepWater = 10;

		enum class SurfaceKind : uint8_t
		{
			None = 0,
			ThinMetal,
			ThickMetal,
			HeavyMetal,
			StoneConcrete,
			HardGround,
			Roof,
			Water,
			Tank,
			MetalHelmet
		};

		struct Vec3
		{
			double x;
			double y;
			double z;
		};

		struct Config
		{
			bool fEnabled;
			uint16_t usChanceModPct;       // 0..300, default 100
			uint8_t ubMaxBounces;          // 1..5, default 2
			uint8_t ubDamageRetentionPct;  // 10..100, default 50
			uint8_t ubMaxGrazingAngleDeg;  // 5..60, default 30
			uint8_t ubSteepBackChancePct;  // 0..25, default 1
			uint8_t ubHelmetChancePct;     // 0..100, default 25
			uint8_t ubTankChancePct;       // 0..100, default 50
			uint8_t ubFragmentChanceScalePct; // 0..100, default 10 (0 disables fragment ricochets)
		};

		struct AmmoProfile
		{
			int32_t iStructMult;
			int32_t iStructDiv;
			bool fCanGoThrough;
			uint8_t ubNumBullets;
			bool fHighExplosive;
			uint8_t ubExplosionSize;
			bool fAntiTank;
			bool fDart;
			bool fKnife;
			bool fMonsterSpit;
			bool fFlame;
			bool fBlind;
			bool fAirburst;
			int16_t sLockBustingPower;
			int16_t sRicochetChanceModifier; // 0 = auto, >0 = explicit % override, <0 = disabled
		};

		inline Config MakeDefaultConfig() noexcept
		{
			Config cfg = { true, 100u, 2u, 50u, 30u, 1u, 25u, 50u, 10u };
			return cfg;
		}

		inline uint8_t EffectiveMaxBounces(bool fFragment, const Config& cfg) noexcept
		{
			if (!fFragment)
			{
				return cfg.ubMaxBounces;
			}
			return (cfg.ubMaxBounces > 0 && cfg.ubFragmentChanceScalePct > 0) ? 1u : 0u;
		}

		inline int ScaleAmmoModifierForFragment(int ammoModPct, bool fFragment, const Config& cfg) noexcept
		{
			if (!fFragment)
			{
				return ammoModPct;
			}
			if (ammoModPct <= 0 || cfg.ubFragmentChanceScalePct == 0)
			{
				return 0;
			}
			const int scaled = (ammoModPct * static_cast<int>(cfg.ubFragmentChanceScalePct) + 50) / 100;
			return (std::max)(1, scaled);
		}

		// Packs bounce count (low byte) and anti-rehit tile cooldown (high byte)
		// into BULLET::sUnused without changing sizeof(BULLET).
		inline uint8_t UnpackRicochetCount(int16_t sPacked) noexcept
		{
			return static_cast<uint8_t>(static_cast<uint16_t>(sPacked) & 0x00FFu);
		}

		inline uint8_t UnpackRicochetSkipTiles(int16_t sPacked) noexcept
		{
			return static_cast<uint8_t>((static_cast<uint16_t>(sPacked) >> 8) & 0x00FFu);
		}

		inline int16_t PackRicochetMeta(uint8_t ubCount, uint8_t ubSkipTiles) noexcept
		{
			const uint16_t packed = static_cast<uint16_t>(
				(static_cast<uint16_t>(ubSkipTiles) << 8) | static_cast<uint16_t>(ubCount));
			return static_cast<int16_t>(packed);
		}

		inline SurfaceKind ClassifyStructureMaterial(uint8_t ubArmour) noexcept
		{
			switch (ubArmour)
			{
			case kMaterialLightMetal:
				return SurfaceKind::ThinMetal;
			case kMaterialThickerMetal:
			case kMaterialThickerMetalScreen:
				return SurfaceKind::ThickMetal;
			case kMaterialHeavyMetal:
			case kMaterialIndestructableMetal:
				return SurfaceKind::HeavyMetal;
			case kMaterialStone:
			case kMaterialConcrete1:
			case kMaterialConcrete2:
			case kMaterialRock:
			case kMaterialIndestructableStone:
				return SurfaceKind::StoneConcrete;
			default:
				return SurfaceKind::None;
			}
		}

		inline SurfaceKind ClassifyTerrain(uint8_t ubTerrainID) noexcept
		{
			switch (ubTerrainID)
			{
			case kTerrainFlatFloor:
			case kTerrainPavedRoad:
			case kTerrainTrainTracks:
				return SurfaceKind::HardGround;
			case kTerrainLowWater:
			case kTerrainMedWater:
			case kTerrainDeepWater:
				return SurfaceKind::Water;
			default:
				return SurfaceKind::None;
			}
		}

		inline bool IsHardStructureSurface(SurfaceKind surface) noexcept
		{
			return surface == SurfaceKind::StoneConcrete ||
				surface == SurfaceKind::ThickMetal ||
				surface == SurfaceKind::HeavyMetal;
		}

		inline double ComputeStructureHardnessRatio(const AmmoProfile& ammo) noexcept
		{
			const int32_t denom = (ammo.iStructDiv > 0) ? ammo.iStructDiv : 1;
			return static_cast<double>(ammo.iStructMult) / static_cast<double>(denom);
		}

		// Returns ammo ricochet modifier in percent (0 = cannot ricochet, 100 = Ball baseline,
		// ~145 = AP/FMJ, ~175 = SAP/DU). Auto-derives from existing AMMOTYPE fields unless
		// sRicochetChanceModifier is explicitly set in XML.
		inline int ComputeAmmoModifierPct(const AmmoProfile& ammo) noexcept
		{
			if (ammo.fHighExplosive || ammo.ubExplosionSize > 0 || ammo.fAntiTank ||
				ammo.fDart || ammo.fKnife || ammo.fMonsterSpit ||
				ammo.fFlame || ammo.fBlind || ammo.fAirburst)
			{
				return 0;
			}

			if (ammo.sRicochetChanceModifier < 0)
			{
				return 0;
			}

			if (ammo.sRicochetChanceModifier > 0)
			{
				return (std::min)(static_cast<int>(ammo.sRicochetChanceModifier), 300);
			}

			// Breaching/frangible slugs (Lock Buster) and zero-structure-impact sprays never ricochet.
			if (ammo.sLockBustingPower >= 50 || ammo.iStructMult <= 0)
			{
				return 0;
			}

			const double ratio = ComputeStructureHardnessRatio(ammo);

			// Glaser / frangible safety rounds (ratio >= 3.0) disintegrate on hard impact.
			if (ratio >= 3.0)
			{
				return 0;
			}

			int modPct = 100;
			if (ratio >= 1.5 || !ammo.fCanGoThrough)
			{
				// Hollow-point / soft expanding rounds rarely ricochet.
				modPct = 15;
			}
			else if (ratio <= 0.60)
			{
				// SAP / Depleted Uranium / tungsten hard-core penetrators.
				modPct = 175;
			}
			else if (ratio <= 0.85)
			{
				// AP / FMJ / AET / steel flechette.
				modPct = 145;
			}
			else
			{
				// Standard Ball / Match / Tracer / HP Solid / Buckshot.
				modPct = 100;
			}

			// Multi-pellet damping so a single shotgun blast does not flood turns with bounces.
			if (ammo.ubNumBullets > 1)
			{
				const int pelletScale = (ratio < 0.90) ? 50 : 35;
				modPct = (modPct * pelletScale) / 100;
			}

			return modPct;
		}

		inline Vec3 ToIsotropicDir(const Vec3& dirWorld) noexcept
		{
			Vec3 iso = { dirWorld.x, dirWorld.y, dirWorld.z / kHeightUnitsPerCell };
			const double lenSq = iso.x * iso.x + iso.y * iso.y + iso.z * iso.z;
			if (lenSq <= 1e-12)
			{
				return { 0.0, 0.0, 0.0 };
			}
			const double invLen = 1.0 / std::sqrt(lenSq);
			iso.x *= invLen;
			iso.y *= invLen;
			iso.z *= invLen;
			return iso;
		}

		inline Vec3 NormalizeVec(const Vec3& v) noexcept
		{
			const double lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
			if (lenSq <= 1e-12)
			{
				return { 0.0, 0.0, 0.0 };
			}
			const double invLen = 1.0 / std::sqrt(lenSq);
			return { v.x * invLen, v.y * invLen, v.z * invLen };
		}

		inline double Dot(const Vec3& a, const Vec3& b) noexcept
		{
			return a.x * b.x + a.y * b.y + a.z * b.z;
		}

		// Computes the grazing angle in degrees [0, 90] between the bullet flight vector
		// and the tangent plane of a surface with isotropic unit normal normalIso.
		// 0 deg = parallel grazing skim; 90 deg = dead-on perpendicular impact.
		inline double ComputeGrazingAngleDeg(const Vec3& dirWorld, const Vec3& normalIso) noexcept
		{
			const Vec3 d = ToIsotropicDir(dirWorld);
			const Vec3 n = NormalizeVec(normalIso);
			if ((d.x == 0.0 && d.y == 0.0 && d.z == 0.0) ||
				(n.x == 0.0 && n.y == 0.0 && n.z == 0.0))
			{
				return 90.0;
			}

			double sinTheta = std::fabs(Dot(d, n));
			if (sinTheta > 1.0)
			{
				sinTheta = 1.0;
			}
			return std::asin(sinTheta) * kRadToDeg;
		}

		inline int ComputeSurfaceRicochetChancePct(
			SurfaceKind surface,
			double grazingDeg,
			int ammoModPct,
			uint8_t ubBouncesSoFar,
			const Config& cfg) noexcept
		{
			if (!cfg.fEnabled || cfg.usChanceModPct == 0 || ammoModPct <= 0)
			{
				return 0;
			}
			if (ubBouncesSoFar >= cfg.ubMaxBounces || surface == SurfaceKind::None)
			{
				return 0;
			}

			double maxAngle = static_cast<double>(cfg.ubMaxGrazingAngleDeg);
			double materialMult = 1.0;
			double steepScale = 0.0;

			switch (surface)
			{
			case SurfaceKind::Water:
				maxAngle = (std::min)(12.0, maxAngle);
				materialMult = 0.70;
				steepScale = 0.0;
				break;
			case SurfaceKind::ThinMetal:
				maxAngle = (std::min)(18.0, maxAngle);
				materialMult = 0.25;
				steepScale = 0.0;
				break;
			case SurfaceKind::HardGround:
			case SurfaceKind::Roof:
				maxAngle = (std::min)(25.0, maxAngle);
				materialMult = 0.85;
				steepScale = 0.0;
				break;
			case SurfaceKind::StoneConcrete:
				materialMult = 0.90;
				steepScale = 1.0;
				break;
			case SurfaceKind::ThickMetal:
				materialMult = 0.95;
				steepScale = 1.0;
				break;
			case SurfaceKind::HeavyMetal:
				maxAngle = (std::min)(45.0, maxAngle + 10.0);
				materialMult = 1.25;
				steepScale = 2.0;
				break;
			default:
				return 0;
			}

			const double steepFloor = static_cast<double>(cfg.ubSteepBackChancePct) * steepScale;
			double baseChance = 0.0;

			if (grazingDeg <= maxAngle)
			{
				// Grazing window: ~75% at <= 5 deg, smoothly falling to ~15% at maxAngle.
				const double clamped = (std::max)(0.0, grazingDeg);
				const double t = (maxAngle > 0.0) ? (clamped / maxAngle) : 1.0;
				baseChance = 15.0 + 60.0 * (1.0 - t) * (1.0 - t);
			}
			else if (steepFloor > 0.0)
			{
				// Transition tail (maxAngle..maxAngle+15) tapering down to steepFloor,
				// then flat steepFloor up to 90 deg.
				const double tailWidth = 15.0;
				if (grazingDeg < maxAngle + tailWidth)
				{
					const double u = (grazingDeg - maxAngle) / tailWidth;
					baseChance = steepFloor + (15.0 - steepFloor) * (1.0 - u) * (1.0 - u);
					if (baseChance < steepFloor)
					{
						baseChance = steepFloor;
					}
				}
				else
				{
					baseChance = steepFloor;
				}
			}
			else
			{
				return 0;
			}

			double finalChance = baseChance * materialMult *
				(static_cast<double>(ammoModPct) / 100.0) *
				(static_cast<double>(cfg.usChanceModPct) / 100.0);

			// Each subsequent bounce is substantially less likely.
			for (uint8_t b = 0; b < ubBouncesSoFar; ++b)
			{
				finalChance *= 0.5;
			}

			// Preserve at least 1% for steep splashback on hard surfaces when steepFloor > 0
			// and chance mod + ammo are non-trivial, so ~1% back-bounce doesn't round to 0.
			if (steepFloor > 0.0 && finalChance > 0.45 && finalChance < 1.0)
			{
				finalChance = 1.0;
			}

			const int rounded = static_cast<int>(std::lround(finalChance));
			return (std::max)(0, (std::min)(rounded, 95));
		}

		inline int ComputeHelmetRicochetChancePct(
			int iOrigImpact,
			int iHelmetProtection,
			int iHitBy,
			int ammoModPct,
			uint8_t ubBouncesSoFar,
			const Config& cfg) noexcept
		{
			if (!cfg.fEnabled || cfg.usChanceModPct == 0 || cfg.ubHelmetChancePct == 0 || ammoModPct <= 0)
			{
				return 0;
			}
			if (ubBouncesSoFar >= cfg.ubMaxBounces || iHelmetProtection <= 0)
			{
				return 0;
			}

			// Shot centrality factor: dead-center aimed shots (sHitBy >= 80) hit squarely (0.4x);
			// hurried/off-center hits (sHitBy <= 0) clip the curved dome much more often (1.4x).
			const double clampedHitBy = static_cast<double>((std::max)(0, (std::min)(iHitBy, 100)));
			const double accuracyFactor = 1.4 - 0.01 * clampedHitBy;

			// Penetration pressure: low-power pistol/SMG rounds glance off steel helmets far
			// more easily than high-energy rifle/AP rounds.
			const double impactRatio = static_cast<double>((std::max)(1, iOrigImpact)) /
				static_cast<double>(iHelmetProtection);
			double powerFactor = 1.0;
			if (impactRatio <= 1.0)
			{
				powerFactor = 1.35;
			}
			else if (impactRatio <= 2.0)
			{
				powerFactor = 1.35 - 0.65 * (impactRatio - 1.0); // 1.35 -> 0.70
			}
			else if (impactRatio <= 4.0)
			{
				powerFactor = 0.70 - 0.25 * (impactRatio - 2.0); // 0.70 -> 0.20
			}
			else
			{
				powerFactor = 0.15;
			}

			// Mild ammo scaling for helmets (so HP still has a small deflection chance off a
			// steel dome, while AP doesn't get absurdly inflated against helmets).
			const double ammoFactor = 0.5 + 0.5 * (static_cast<double>(ammoModPct) / 100.0);

			double chance = static_cast<double>(cfg.ubHelmetChancePct) *
				accuracyFactor * powerFactor * ammoFactor *
				(static_cast<double>(cfg.usChanceModPct) / 100.0);

			if (ubBouncesSoFar > 0)
			{
				chance *= 0.5;
			}

			const int rounded = static_cast<int>(std::lround(chance));
			return (std::max)(0, (std::min)(rounded, 85));
		}

		inline int ComputeTankRicochetChancePct(
			double grazingDeg,
			int ammoModPct,
			uint8_t ubBouncesSoFar,
			const Config& cfg) noexcept
		{
			if (!cfg.fEnabled || cfg.usChanceModPct == 0 || cfg.ubTankChancePct == 0 || ammoModPct <= 0)
			{
				return 0;
			}
			if (ubBouncesSoFar >= cfg.ubMaxBounces)
			{
				return 0;
			}

			// Tank armor is sloped steel: shallow hits bounce very readily, steeper hits still
			// have a moderate deflection chance (~25% of base).
			const double angleNorm = (std::max)(0.0, (std::min)(grazingDeg, 90.0)) / 90.0;
			const double angleFactor = 0.25 + 1.15 * (1.0 - angleNorm);

			double chance = static_cast<double>(cfg.ubTankChancePct) *
				angleFactor *
				(static_cast<double>(ammoModPct) / 100.0) *
				(static_cast<double>(cfg.usChanceModPct) / 100.0);

			if (ubBouncesSoFar > 0)
			{
				chance *= 0.5;
			}

			const int rounded = static_cast<int>(std::lround(chance));
			return (std::max)(0, (std::min)(rounded, 90));
		}

		inline int ComputePostBounceImpact(
			int iCurrentImpact,
			const AmmoProfile& ammo,
			bool fSteepBounce,
			const Config& cfg) noexcept
		{
			if (iCurrentImpact <= 1)
			{
				return 0;
			}

			double retention = static_cast<double>(cfg.ubDamageRetentionPct) / 100.0;
			const double ratio = ComputeStructureHardnessRatio(ammo);

			// Harder cores keep slightly more mass/velocity; softer bullets deform heavily.
			if (ratio <= 0.60)
			{
				retention *= 1.25;
			}
			else if (ratio <= 0.85)
			{
				retention *= 1.12;
			}
			else if (ratio >= 1.5 || !ammo.fCanGoThrough)
			{
				retention *= 0.65;
			}

			if (fSteepBounce)
			{
				retention *= 0.55;
			}

			retention = (std::max)(0.10, (std::min)(retention, 0.90));
			return static_cast<int>(std::lround(static_cast<double>(iCurrentImpact) * retention));
		}

		// Determines outward isotropic normal when entering a solid voxel from an empty voxel.
		inline Vec3 ComputeVoxelEntryNormal(
			int oldLosX,
			int oldLosY,
			int oldCubeZ,
			int currLosX,
			int currLosY,
			int currCubeZ,
			const Vec3& dirWorld,
			bool solidAtOldXCurrY,
			bool solidAtCurrXOldY) noexcept
		{
			const int dx = currLosX - oldLosX;
			const int dy = currLosY - oldLosY;
			const int dz = currCubeZ - oldCubeZ;

			// Pure vertical entry (hitting top/bottom face of a rock/crate/barrier).
			if (dx == 0 && dy == 0 && dz != 0)
			{
				return { 0.0, 0.0, (dz < 0) ? 1.0 : -1.0 };
			}

			// Pure X-face entry.
			if (dx != 0 && dy == 0)
			{
				return { (dirWorld.x > 0.0) ? -1.0 : 1.0, 0.0, 0.0 };
			}

			// Pure Y-face entry.
			if (dy != 0 && dx == 0)
			{
				return { 0.0, (dirWorld.y > 0.0) ? -1.0 : 1.0, 0.0 };
			}

			// Diagonal XY corner entry: use adjacent solid voxels to identify the wall face.
			if (dx != 0 && dy != 0)
			{
				if (solidAtOldXCurrY && !solidAtCurrXOldY)
				{
					// Face runs along X -> normal along Y.
					return { 0.0, (dirWorld.y > 0.0) ? -1.0 : 1.0, 0.0 };
				}
				if (solidAtCurrXOldY && !solidAtOldXCurrY)
				{
					// Face runs along Y -> normal along X.
					return { (dirWorld.x > 0.0) ? -1.0 : 1.0, 0.0, 0.0 };
				}

				const double nx = (dirWorld.x > 0.0) ? -1.0 : 1.0;
				const double ny = (dirWorld.y > 0.0) ? -1.0 : 1.0;
				return NormalizeVec({ nx, ny, 0.0 });
			}

			// Fallback when old == curr (e.g. tile boundary entry): dominant horizontal axis.
			if (std::fabs(dirWorld.x) >= std::fabs(dirWorld.y))
			{
				return { (dirWorld.x >= 0.0) ? -1.0 : 1.0, 0.0, 0.0 };
			}
			return { 0.0, (dirWorld.y >= 0.0) ? -1.0 : 1.0, 0.0 };
		}

		// Reflects dirWorld across normalIso in isotropic 3D space, applies scatter, ensures the
		// outgoing ray points away from the surface, clamps vertical pitch, and converts back
		// to JA2 world-unit increments (cos(horiz), sin(horiz), tan(pitch) * kHeightUnitsPerCell).
		inline bool ComputeReflectedDirection(
			const Vec3& dirWorld,
			const Vec3& normalIso,
			double scatterHorizRad,
			double scatterVertRad,
			Vec3& outIncrWorld,
			double& outHorizAngle) noexcept
		{
			const Vec3 d = ToIsotropicDir(dirWorld);
			Vec3 n = NormalizeVec(normalIso);
			if ((d.x == 0.0 && d.y == 0.0 && d.z == 0.0) ||
				(n.x == 0.0 && n.y == 0.0 && n.z == 0.0))
			{
				return false;
			}

			// Ensure normal faces into the incoming ray (dot(d, n) <= 0).
			double dn = Dot(d, n);
			if (dn > 0.0)
			{
				n.x = -n.x;
				n.y = -n.y;
				n.z = -n.z;
				dn = -dn;
			}

			Vec3 r = {
				d.x - 2.0 * dn * n.x,
				d.y - 2.0 * dn * n.y,
				d.z - 2.0 * dn * n.z
			};
			r = NormalizeVec(r);

			// Apply scatter in spherical (horiz, pitch) coordinates.
			double horiz = std::atan2(r.y, r.x) + scatterHorizRad;
			const double horizLen = std::sqrt(r.x * r.x + r.y * r.y);
			double pitch = std::atan2(r.z, horizLen) + scatterVertRad;
			pitch = (std::max)(-kMaxReflectedPitchRad, (std::min)(pitch, kMaxReflectedPitchRad));

			const double cosPitch = std::cos(pitch);
			Vec3 scattered = {
				std::cos(horiz) * cosPitch,
				std::sin(horiz) * cosPitch,
				std::sin(pitch)
			};

			// If scatter pushed the ray back into the surface, fall back to clean specular reflection.
			if (Dot(scattered, n) <= 0.05)
			{
				horiz = std::atan2(r.y, r.x);
				pitch = (std::max)(-kMaxReflectedPitchRad,
					(std::min)(std::atan2(r.z, horizLen), kMaxReflectedPitchRad));
			}

			outHorizAngle = horiz;
			outIncrWorld.x = std::cos(horiz);
			outIncrWorld.y = std::sin(horiz);
			outIncrWorld.z = std::tan(pitch) * kHeightUnitsPerCell;
			return true;
		}

		struct PenetrationDeflectionConfig
		{
			bool fEnabled;
			uint16_t usChanceModPct;  // 0..300, default 100
			uint8_t ubMaxAngleDeg;    // 1..45, default 15
		};

		struct PenetrationDeflectionEval
		{
			int chancePct;
			double maxHorizDeg;
			double maxVertDeg;
		};

		inline PenetrationDeflectionConfig MakeDefaultPenetrationDeflectionConfig() noexcept
		{
			PenetrationDeflectionConfig cfg = { true, 100u, 15u };
			return cfg;
		}

		// Eligible solid structure materials for post-penetration deflection.
		// Explicitly excludes soft vegetation (grass/bushes) and cloth.
		inline bool IsDeflectablePenetrationMaterial(uint8_t ubArmour) noexcept
		{
			switch (ubArmour)
			{
			case kMaterialWoodWall:
			case kMaterialPlywoodWall:
			case kMaterialLiveWood:
			case kMaterialFurniture:
			case kMaterialPorcelain:
			case kMaterialCactus:
			case kMaterialStone:
			case kMaterialConcrete1:
			case kMaterialConcrete2:
			case kMaterialRock:
			case kMaterialRubber:
			case kMaterialSand:
			case kMaterialSandbag:
			case kMaterialLightMetal:
			case kMaterialThickerMetal:
			case kMaterialHeavyMetal:
			case kMaterialIndestructableStone:
			case kMaterialIndestructableMetal:
			case kMaterialThickerMetalScreen:
				return true;
			default:
				return false;
			}
		}

		// Caliber/momentum instability proxy derived from bullet base impact (mod-safe):
		// smaller/lighter rounds destabilize much more readily than heavy rifle / .50 BMG rounds.
		inline double ComputeCaliberInstabilityFactor(int iBulletImpact) noexcept
		{
			if (iBulletImpact <= 24)
			{
				return 1.35;
			}
			if (iBulletImpact <= 32)
			{
				// 25..32 (5.56 / 5.45 / intermediate small-bore): 1.30 -> 1.10
				const double t = static_cast<double>(iBulletImpact - 24) / 8.0;
				return 1.35 - 0.25 * t;
			}
			if (iBulletImpact <= 45)
			{
				// 33..45 (7.62 NATO / battle rifles): 1.10 -> 0.70
				const double t = static_cast<double>(iBulletImpact - 32) / 13.0;
				return 1.10 - 0.40 * t;
			}
			return 0.50;
		}

		inline double ComputeAmmoPenetrationDeflectionFactor(const AmmoProfile& ammo) noexcept
		{
			if (ammo.fHighExplosive || ammo.ubExplosionSize > 0 || ammo.fAntiTank ||
				ammo.fDart || ammo.fKnife || ammo.fMonsterSpit ||
				ammo.fFlame || ammo.fBlind || ammo.fAirburst)
			{
				return 0.0;
			}

			const double ratio = ComputeStructureHardnessRatio(ammo);
			if (ratio <= 0.85)
			{
				// Pointed hard-core AP / SAP / FMJ rounds yaw and glance off barriers readily.
				return 1.25;
			}
			if (ratio >= 1.5 || !ammo.fCanGoThrough)
			{
				// Soft expanding HP rounds deform/slow rather than glancing sideways like AP.
				return 0.60;
			}
			return 1.00;
		}

		inline PenetrationDeflectionEval EvaluateStructurePenetrationDeflection(
			int iImpactBefore,
			int iImpactLost,
			int iBulletBaseImpact,
			double grazingDeg,
			const AmmoProfile& ammo,
			const PenetrationDeflectionConfig& cfg) noexcept
		{
			const PenetrationDeflectionEval none = { 0, 0.0, 0.0 };
			if (!cfg.fEnabled || cfg.usChanceModPct == 0 || cfg.ubMaxAngleDeg == 0)
			{
				return none;
			}
			if (iImpactBefore <= 0 || iImpactLost <= 0)
			{
				return none;
			}

			const double ammoFactor = ComputeAmmoPenetrationDeflectionFactor(ammo);
			if (ammoFactor <= 0.0)
			{
				return none;
			}

			// Barrier resistance ratio rho = lost / before in (0, 1).
			// Light barriers (rho < 0.25) are overmatched and do not deflect the bullet.
			const double rho = (std::min)(0.99,
				static_cast<double>(iImpactLost) / static_cast<double>(iImpactBefore));
			if (rho < 0.25)
			{
				return none;
			}

			const double stress = (rho - 0.25) / 0.75; // 0..1
			const double caliberFactor = ComputeCaliberInstabilityFactor(iBulletBaseImpact);

			// Oblique penetrations (< 60 deg from surface plane) deflect more than straight 90 deg hits.
			double obliqueFrac = 0.0;
			if (grazingDeg < 60.0)
			{
				obliqueFrac = (std::min)(1.0, (60.0 - (std::max)(0.0, grazingDeg)) / 40.0);
			}
			const double obliqueFactor = 1.0 + 0.45 * obliqueFrac;

			// Base chance scales quadratically with barrier stress: ~10% at rho=0.25 -> ~85% near rho=1.0.
			const double baseChance = 10.0 + 75.0 * stress * (0.4 + 0.6 * stress);
			const double rawChance = baseChance * caliberFactor * ammoFactor * obliqueFactor *
				(static_cast<double>(cfg.usChanceModPct) / 100.0);

			const int chancePct = (std::max)(0, (std::min)(static_cast<int>(std::lround(rawChance)), 95));
			if (chancePct <= 0)
			{
				return none;
			}

			const double maxCfgAngle = static_cast<double>(cfg.ubMaxAngleDeg);
			const double caliberAngleScale = (std::max)(0.50, (std::min)(caliberFactor, 1.20));
			const double ammoAngleScale = (std::max)(0.70, (std::min)(ammoFactor, 1.15));
			const double maxHoriz = (std::max)(1.0, (std::min)(maxCfgAngle,
				maxCfgAngle * (0.20 + 0.80 * stress) * caliberAngleScale * ammoAngleScale * (0.85 + 0.30 * obliqueFrac)));
			const double maxVert = maxHoriz * 0.40;

			return { chancePct, maxHoriz, maxVert };
		}

		// Intact glass window: tiny 1-3 deg nudge only on oblique hits by non-heavy calibers.
		inline PenetrationDeflectionEval EvaluateWindowPenetrationDeflection(
			int iBulletBaseImpact,
			double grazingDeg,
			const AmmoProfile& ammo,
			const PenetrationDeflectionConfig& cfg) noexcept
		{
			const PenetrationDeflectionEval none = { 0, 0.0, 0.0 };
			if (!cfg.fEnabled || cfg.usChanceModPct == 0 || cfg.ubMaxAngleDeg == 0)
			{
				return none;
			}
			// Heavy rounds punch straight through glass; perpendicular hits stay straight.
			if (iBulletBaseImpact >= 42 || grazingDeg >= 60.0)
			{
				return none;
			}

			const double ammoFactor = ComputeAmmoPenetrationDeflectionFactor(ammo);
			if (ammoFactor <= 0.0)
			{
				return none;
			}

			const double obliqueFrac = (std::min)(1.0, (60.0 - (std::max)(0.0, grazingDeg)) / 45.0);
			const double caliberFactor = ComputeCaliberInstabilityFactor(iBulletBaseImpact);
			const double rawChance = (12.0 + 28.0 * obliqueFrac) * caliberFactor * ammoFactor *
				(static_cast<double>(cfg.usChanceModPct) / 100.0);

			const int chancePct = (std::max)(0, (std::min)(static_cast<int>(std::lround(rawChance)), 65));
			if (chancePct <= 0)
			{
				return none;
			}

			const double capAngle = (std::min)(3.0, static_cast<double>(cfg.ubMaxAngleDeg) * 0.25);
			const double maxHoriz = (std::max)(1.0, (std::min)(capAngle, 1.0 + 2.0 * obliqueFrac));
			return { chancePct, maxHoriz, maxHoriz * 0.40 };
		}

		// Through-body pass-through: mild bone/armor exit deflection when a bullet exits a soldier.
		inline PenetrationDeflectionEval EvaluateBodyPenetrationDeflection(
			int iImpactBefore,
			int iImpactRemaining,
			int iBulletBaseImpact,
			const AmmoProfile& ammo,
			const PenetrationDeflectionConfig& cfg) noexcept
		{
			const PenetrationDeflectionEval none = { 0, 0.0, 0.0 };
			if (!cfg.fEnabled || cfg.usChanceModPct == 0 || cfg.ubMaxAngleDeg == 0)
			{
				return none;
			}
			if (iImpactBefore <= 0 || iImpactRemaining <= 0 || iImpactRemaining >= iImpactBefore)
			{
				return none;
			}

			const double ammoFactor = ComputeAmmoPenetrationDeflectionFactor(ammo);
			if (ammoFactor <= 0.0)
			{
				return none;
			}

			const double rho = static_cast<double>(iImpactBefore - iImpactRemaining) /
				static_cast<double>(iImpactBefore);
			if (rho < 0.25)
			{
				return none;
			}

			const double stress = (rho - 0.25) / 0.75;
			const double caliberFactor = ComputeCaliberInstabilityFactor(iBulletBaseImpact);
			const double rawChance = (15.0 + 45.0 * stress) * caliberFactor * ammoFactor *
				(static_cast<double>(cfg.usChanceModPct) / 100.0);

			const int chancePct = (std::max)(0, (std::min)(static_cast<int>(std::lround(rawChance)), 75));
			if (chancePct <= 0)
			{
				return none;
			}

			const double bodyCap = (std::min)(8.0, static_cast<double>(cfg.ubMaxAngleDeg) * 0.60);
			const double maxHoriz = (std::max)(1.0, (std::min)(bodyCap,
				bodyCap * (0.25 + 0.75 * stress) * (std::min)(1.15, caliberFactor)));
			return { chancePct, maxHoriz, maxHoriz * 0.40 };
		}

		// Perturbs dirWorld by (deltaHorizRad, deltaVertRad) in isotropic 3D space,
		// clamping vertical pitch to +-kMaxReflectedPitchRad and returning JA2 world increments.
		inline bool ComputeDeflectedDirection(
			const Vec3& dirWorld,
			double deltaHorizRad,
			double deltaVertRad,
			Vec3& outIncrWorld,
			double& outHorizAngle) noexcept
		{
			const Vec3 d = ToIsotropicDir(dirWorld);
			if (d.x == 0.0 && d.y == 0.0 && d.z == 0.0)
			{
				return false;
			}

			const double horiz = std::atan2(d.y, d.x) + deltaHorizRad;
			const double horizLen = std::sqrt(d.x * d.x + d.y * d.y);
			double pitch = std::atan2(d.z, horizLen) + deltaVertRad;
			pitch = (std::max)(-kMaxReflectedPitchRad, (std::min)(pitch, kMaxReflectedPitchRad));

			outHorizAngle = horiz;
			outIncrWorld.x = std::cos(horiz);
			outIncrWorld.y = std::sin(horiz);
			outIncrWorld.z = std::tan(pitch) * kHeightUnitsPerCell;
			return true;
		}
	}
}
