#ifndef __REINFORCEMENT_H__
#define __REINFORCEMENT_H__

#include "Feature/Reinforcements/ReinforcementLogic.h"

// Unified policy queries (single source of truth for Auto-Resolve, Battle-Start, Tactical, Radio, HUD, AI)
BOOLEAN CanSectorReinforce(
	INT16 sBattleX,
	INT16 sBattleY,
	INT16 sSrcX,
	INT16 sSrcY,
	Reinforcements::Faction eFaction,
	Reinforcements::Context eCtx,
	INT8 bBattleZ = 0 );

UINT8 GetReinforcingAdjacentSectors(
	INT16 sBattleX,
	INT16 sBattleY,
	Reinforcements::Faction eFaction,
	Reinforcements::Context eCtx,
	UINT8 outSectors[4],
	UINT8 outInsertCodes[4],
	INT8 bBattleZ = 0 );

BOOLEAN DoesEnemyNeedRadioOperatorInSector( INT16 sSectorX, INT16 sSectorY );

// Five-sector force queries (context-aware: default TacticalTurn; Auto-Resolve passes Context::AutoResolve)
void GetNumberOfEnemiesInFiveSectors(
	INT16 sSectorX,
	INT16 sSectorY,
	UINT8 *pubNumAdmins,
	UINT8 *pubNumTroops,
	UINT8 *pubNumElites,
	BOOLEAN fForPlayer = FALSE,
	Reinforcements::Context eCtx = Reinforcements::Context::TacticalTurn );

BOOLEAN IsGroupInARightSectorToReinforce(
	GROUP *pGroup,
	INT16 sSectorX,
	INT16 sSectorY,
	Reinforcements::Context eCtx = Reinforcements::Context::AutoResolve );

UINT8 GetAdjacentSectors( UINT8 pSectors[4], INT16 sSectorX, INT16 sSectorY );

UINT16 CountAllMilitiaInFiveSectors(
	INT16 sMapX,
	INT16 sMapY,
	Reinforcements::Context eCtx = Reinforcements::Context::TacticalTurn );

UINT8 NumEnemiesInFiveSectors(
	INT16 sMapX,
	INT16 sMapY,
	BOOLEAN fForPlayer = FALSE,
	Reinforcements::Context eCtx = Reinforcements::Context::TacticalTurn );

// For Tactical
UINT8 DoReinforcementAsPendingEnemy( INT16 sMapX, INT16 sMapY );
UINT8 PullEnemyReinforcementWave( INT16 sMapX, INT16 sMapY, UINT8 ubMaxSoldiers, BOOLEAN fApplyArrivalAp );
UINT8 NumFreeMilitiaSlots();
void AddPossiblePendingMilitiaToBattle();

namespace Reinforcements
{
	// Pulls eligible adjacent mobile enemy groups (stationary or heading into the battle sector)
	// into (sBattleX, sBattleY), cancelling any stale arrival event and preserving ubPrevX/ubPrevY.
	UINT8 PullAdjacentMobileEnemyGroups(
		INT16 sBattleX,
		INT16 sBattleY,
		Reinforcements::Context eCtx,
		BOOLEAN fMarkPending );
}

// Compatibility wrapper delegating to CanSectorReinforce(..., EnemyStationary, AutoResolve)
BOOLEAN AllowReinforceSector( INT16 sSectorX, INT16 sSectorY, INT16 sNextSectorX, INT16 sNextSectorY );

#endif
