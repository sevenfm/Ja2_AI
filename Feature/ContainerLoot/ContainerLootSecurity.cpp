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
	const UINT8 MAX_SAFE_LOCK_DIFFICULTY = 100;
	const UINT8 DOOR_TABLE_CAPACITY = 255;

	struct GeneratedLockTemplate
	{
		UINT8 templateId;
		UINT8 fallbackPick;
		UINT8 fallbackSmash;
		UINT8 fallbackType;
	};

	// travnik: monotonic presets ordered by pick difficulty. source lockId is a
	// travnik: preset tier, not a raw Locks.xml id; 0 is the weakest preset.
	const GeneratedLockTemplate GENERATED_LOCK_TEMPLATES[] =
	{
		{ 0,  10,  25, LOCK_REGULAR },
		{ 1,  15,  56, LOCK_REGULAR },
		{ 3,  17,  45, LOCK_REGULAR },
		{ 4,  24,  58, LOCK_REGULAR },
		{ 6,  30,  75, LOCK_REGULAR },
		{ 14, 36,  75, LOCK_REGULAR },
		{ 7,  40,  70, LOCK_REGULAR },
		{ 5,  50,  80, LOCK_REGULAR },
		{ 13, 60, 100, LOCK_REGULAR },
		{ 12, 65,  65, LOCK_REGULAR },
		{ 10, 75,  80, LOCK_REGULAR },
		{ 8,  80,  80, LOCK_REGULAR },
	};

	const UINT8 GENERATED_LOCK_TEMPLATE_COUNT =
		(UINT8)(sizeof(GENERATED_LOCK_TEMPLATES) / sizeof(GENERATED_LOCK_TEMPLATES[0]));

	void NormalizeDifficulty(UINT8& difficulty, UINT8 fallback)
	{
		if (difficulty == 0)
			difficulty = fallback;
		else if (difficulty != OPENING_NOT_POSSIBLE && difficulty > MAX_SAFE_LOCK_DIFFICULTY)
			difficulty = MAX_SAFE_LOCK_DIFFICULTY;
	}

	UINT8 MapGeneratedLockId(UINT8 sourceLockId)
	{
		if (sourceLockId > ContainerLootData::MAX_LOCK_ID ||
			sourceLockId >= GENERATED_LOCK_TEMPLATE_COUNT)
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
	for (UINT8 sourceLockId = 0; sourceLockId < GENERATED_LOCK_TEMPLATE_COUNT; ++sourceLockId)
	{
		const GeneratedLockTemplate& preset = GENERATED_LOCK_TEMPLATES[sourceLockId];
		LOCK& target = LockTable[RESERVED_LOCK_ID_FIRST + sourceLockId];

		target = LockTable[preset.templateId];
		target.usKeyItem = 0;

		// travnik: procedural containers have no key cards; keep all presets mechanical.
		target.ubLockType = preset.fallbackType;

		NormalizeDifficulty(target.ubPickDifficulty, preset.fallbackPick);
		NormalizeDifficulty(target.ubSmashDifficulty, preset.fallbackSmash);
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
