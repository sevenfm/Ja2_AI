#include <stdio.h>
#include <string.h>

#include "Feature/ContainerLoot/ContainerLootSecurity.h"
#include "Feature/ContainerLoot/ContainerLoot.h"
#include "Campaign Types.h"
#include "Keys.h"
#include "structure.h"

// travnik: Generated container locks are stored in the normal DoorTable.
// travnik: The reserved lock id range is persisted with the map/save, so generated
// travnik: locks can be recognized without an extra in-memory registry.
namespace
{
	const UINT8 GENERATED_LOCK_TEMPLATE_HIGH = 17;
	const UINT8 FALLBACK_BASE_PICK = 10;
	const UINT8 FALLBACK_BASE_SMASH = 25;
	const UINT8 FALLBACK_HIGH_PICK = 36;
	const UINT8 FALLBACK_HIGH_SMASH = 74;
	const UINT8 DOOR_TABLE_CAPACITY = 255;

	void ApplyFallbackTemplate(LOCK& lock, UINT8 sourceLockId)
	{
		if (sourceLockId == 1)
		{
			lock.ubPickDifficulty = FALLBACK_HIGH_PICK;
			lock.ubSmashDifficulty = FALLBACK_HIGH_SMASH;
		}
		else
		{
			lock.ubPickDifficulty = FALLBACK_BASE_PICK;
			lock.ubSmashDifficulty = FALLBACK_BASE_SMASH;
		}
	}

	UINT8 MapGeneratedLockId(UINT8 sourceLockId)
	{
		if (sourceLockId > ContainerLootData::MAX_LOCK_ID)
			return INVALID_KEY_NUMBER;

		return RESERVED_LOCK_ID_FIRST + sourceLockId;
	}

	BOOLEAN IsGeneratedLock(const DOOR* pDoor)
	{
		return (pDoor != NULL && ContainerLootSecurity::IsGeneratedLockId(pDoor->ubLockID)) ? TRUE : FALSE;
	}

	BOOLEAN IsContainerSite(const ContainerLootData::Site& site)
	{
		return (site.kind == ContainerLootData::KIND_CONTAINER &&
			site.canOpen && !site.isOpen) ? TRUE : FALSE;
	}
}

void ContainerLootSecurity::InitializeLockTemplates()
{
	for (UINT8 sourceLockId = 0; sourceLockId <= ContainerLootData::MAX_LOCK_ID; ++sourceLockId)
	{
		const UINT8 templateLockId = (sourceLockId == 1) ? GENERATED_LOCK_TEMPLATE_HIGH : sourceLockId;
		LOCK& target = LockTable[RESERVED_LOCK_ID_FIRST + sourceLockId];

		target = LockTable[templateLockId];
		target.usKeyItem = 0;

		if (target.ubLockType == 0)
			target.ubLockType = LOCK_REGULAR;

		if (target.ubPickDifficulty == 0 && target.ubSmashDifficulty == 0)
			ApplyFallbackTemplate(target, sourceLockId);
	}
}

BOOLEAN ContainerLootSecurity::IsGeneratedLockId(UINT8 ubLockID)
{
	return (ubLockID >= RESERVED_LOCK_ID_FIRST &&
		ubLockID <= RESERVED_LOCK_ID_LAST) ? TRUE : FALSE;
}

BOOLEAN ContainerLootSecurity::LockRequiresNoKey(UINT8 ubLockID)
{
	if (ubLockID >= NUM_LOCKS)
		return FALSE;

	if (IsGeneratedLockId(ubLockID))
		return TRUE;

	return (LockTable[ubLockID].usKeyItem == 0) ? TRUE : FALSE;
}

BOOLEAN ContainerLootSecurity::Apply(const ContainerLootData::Context& ctx,
	const ContainerLootData::Site& site,
	const ContainerLootData::PlanEntry& entry)
{
	BOOLEAN hasTrap = entry.hasTrap;
	BOOLEAN hasLock = entry.hasLock;

	// travnik: traps are only allowed on locked containers; force the invariant
	// even if an older or malformed plan returns hasTrap without hasLock.
	if (hasTrap && !hasLock)
	{
		hasLock = TRUE;

		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: trap without lock site=%d profile=%s grid=%d, forcing lock",
			entry.site, entry.profile.c_str(), site.gridNo);
		ContainerLoot::Trace(message);
	}

	if (!hasLock)
	{
		// travnik: no lock and no trap means no DoorTable entry; pDoor == NULL
		// travnik: is the only valid representation of an absent lock.
		if (IsContainerSite(site))
		{
			CHAR8 message[192];
			CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: no lock site=%d profile=%s grid=%d",
				entry.site, entry.profile.c_str(), site.gridNo);
			ContainerLoot::Trace(message);
		}
		return TRUE;
	}

	if (!IsContainerSite(site))
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: skip non-container site=%d grid=%d kind=%d",
			entry.site, site.gridNo, (INT32)site.kind);
		ContainerLoot::Trace(message);
		return FALSE;
	}

	// travnik: source lockId selects one of the reserved generated templates.
	if (entry.lockId > ContainerLootData::MAX_LOCK_ID)
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: invalid lock id=%d site=%d grid=%d",
			(INT32)entry.lockId, entry.site, site.gridNo);
		ContainerLoot::Trace(message);
		return FALSE;
	}

	const UINT8 generatedLockId = MapGeneratedLockId(entry.lockId);
	if (generatedLockId == INVALID_KEY_NUMBER)
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: unsupported generated lock template=%d site=%d grid=%d",
			(INT32)entry.lockId, entry.site, site.gridNo);
		ContainerLoot::Trace(message);
		return FALSE;
	}

	UINT8 trapId = entry.trapId;
	UINT8 trapLevel = entry.trapLevel;

	if (hasTrap)
	{
		if (trapId == NO_TRAP || trapId >= NUM_DOOR_TRAPS ||
			trapLevel < 1 || trapLevel > ContainerLootData::MAX_TRAP_LEVEL)
		{
			CHAR8 message[192];
			CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: invalid trap id=%d level=%d site=%d grid=%d, trap disabled",
				(INT32)trapId, (INT32)trapLevel, entry.site, site.gridNo);
			ContainerLoot::Trace(message);
			hasTrap = FALSE;
			trapId = NO_TRAP;
			trapLevel = 0;
		}
	}

	DOOR* existing = FindDoorInfoAtGridNo(site.gridNo);

	// travnik: Never overwrite a map-authored door or container lock.
	if (existing && !IsGeneratedLock(existing))
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: existing non-generated lock at grid=%d, skip",
			site.gridNo);
		ContainerLoot::Trace(message);
		return FALSE;
	}

	if (!existing && gubNumDoors >= DOOR_TABLE_CAPACITY)
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: DoorTable is full at grid=%d, skip",
			site.gridNo);
		ContainerLoot::Trace(message);
		return FALSE;
	}

	DOOR door;
	if (existing)
	{
		door = *existing;
	}
	else
	{
		memset(&door, 0, sizeof(door));
	}

	door.sGridNo = site.gridNo;
	door.fLocked = TRUE;
	door.ubLockID = generatedLockId;
	door.ubTrapID = hasTrap ? trapId : NO_TRAP;
	door.ubTrapLevel = hasTrap ? trapLevel : 0;
	door.bPerceivedLocked = DOOR_PERCEIVED_UNKNOWN;
	door.bPerceivedTrapped = DOOR_PERCEIVED_UNKNOWN;
	door.bLockDamage = 0;

	AddDoorInfoToTable(&door);

	if (!FindDoorInfoAtGridNo(site.gridNo))
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: failed to add lock at grid=%d", site.gridNo);
		ContainerLoot::Trace(message);
		return FALSE;
	}

	CHAR8 message[256];
	CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: applied sector=%d,%d,%d grid=%d profile=%s lock=%d trap=%d level=%d",
		(INT32)ctx.sectorX, (INT32)ctx.sectorY, (INT32)ctx.sectorZ, site.gridNo,
		entry.profile.c_str(), (INT32)door.ubLockID,
		(INT32)door.ubTrapID, (INT32)door.ubTrapLevel);
	ContainerLoot::Trace(message);

	return TRUE;
}

void ContainerLootSecurity::ClearGeneratedForSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ)
{
	UINT32 removed = 0;

	for (INT32 i = (INT32)gubNumDoors - 1; i >= 0; --i)
	{
		if (IsGeneratedLockId(DoorTable[i].ubLockID))
		{
			RemoveDoorInfoFromTable(DoorTable[i].sGridNo);
			++removed;
		}
	}

	CHAR8 message[192];
	CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: cleared generated locks sector=%d,%d,%d count=%d",
		(INT32)sSectorX, (INT32)sSectorY, (INT32)bSectorZ, (INT32)removed);
	ContainerLoot::Trace(message);
}
