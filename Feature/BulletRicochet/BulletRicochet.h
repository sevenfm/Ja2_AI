#pragma once

#include "Types.h"
#include "Bullets.h"

namespace BulletRicochet
{
	struct HelmetRicochetOutcome
	{
		BOOLEAN fRicocheted;
		INT32 iReducedDamage;
		INT32 iReducedBreathLoss;
	};

	BOOLEAN IsRicochetBullet(const BULLET* pBullet);
	UINT8 GetRicochetCount(const BULLET* pBullet);
	BOOLEAN ShouldIgnoreStructureAfterRicochet(const BULLET* pBullet, UINT16 usStructureID);
	void OnBulletEnteredNewTile(BULLET* pBullet);

	// Attempts a ricochet off a wall or solid structure in MoveBullet().
	// When fPrePenetration is TRUE, only hard surfaces at shallow grazing angles (<= 20 deg)
	// are considered; when FALSE, called after the structure stops the bullet.
	// iPreHitImpactReduction is pBullet->iImpactReduction before the current structure hit.
	BOOLEAN TryStructureRicochet(
		BULLET* pBullet,
		const STRUCTURE* pStructure,
		INT32 iGridNo,
		INT8 bOldLOSIndexX,
		INT8 bOldLOSIndexY,
		INT32 iOldCubesZ,
		INT32 iCurrCubesAboveLevelZ,
		INT32 iPreHitImpactReduction,
		BOOLEAN fPrePenetration);

	// Attempts a shallow-angle horizontal ricochet off hard ground, water, or roof.
	BOOLEAN TryHorizontalRicochet(
		BULLET* pBullet,
		INT32 iGridNo,
		BOOLEAN fRoof,
		FIXEDPT qImpactX,
		FIXEDPT qImpactY,
		FIXEDPT qImpactZ,
		FIXEDPT qPlaneZ);

	// Attempts a metal helmet ricochet during a head hit in BulletHitMerc().
	// On success, fills pOut with greatly reduced damage / partial breath loss,
	// degrades helmet condition slightly, plays metal ping + spark, and deflects pBullet.
	BOOLEAN TryHelmetRicochet(
		BULLET* pBullet,
		SOLDIERTYPE* pTarget,
		UINT8 ubAmmoType,
		INT32 iOrigImpact,
		INT16 sHitBy,
		INT16 sXPos,
		INT16 sYPos,
		INT16 sZPos,
		HelmetRicochetOutcome* pOut);

	// Attempts a tank hull ricochet for non-AT bullets in BulletHitMerc().
	// On success, plays metal spark and deflects pBullet away from the tank.
	BOOLEAN TryTankRicochet(
		BULLET* pBullet,
		SOLDIERTYPE* pTarget,
		UINT8 ubAmmoType,
		INT16 sXPos,
		INT16 sYPos,
		INT16 sZPos);

	// Applies post-penetration trajectory deflection after a bullet punches through
	// a solid structure. Returns TRUE when deflection is significant (>= 4 deg) so
	// MoveBullet() can end the current tick cleanly for crisp tracer bends.
	BOOLEAN TryStructurePenetrationDeflection(
		BULLET* pBullet,
		const STRUCTURE* pStructure,
		INT8 bOldLOSIndexX,
		INT8 bOldLOSIndexY,
		INT32 iOldCubesZ,
		INT32 iCurrCubesAboveLevelZ,
		INT32 iPreHitImpactReduction,
		INT32 iRemainingImpact);

	// Applies a subtle oblique glass deflection after shattering an intact window.
	// ubWallOrientation must be captured before BulletHitWindow() deletes the structure.
	void TryWindowPenetrationDeflection(
		BULLET* pBullet,
		UINT8 ubWallOrientation);

	// Applies mild bone/armor exit deflection when a bullet punches through a soldier.
	void TryBodyPenetrationDeflection(
		BULLET* pBullet,
		UINT8 ubAmmoType,
		INT32 iImpactBefore,
		INT32 iImpactRemaining);
}
