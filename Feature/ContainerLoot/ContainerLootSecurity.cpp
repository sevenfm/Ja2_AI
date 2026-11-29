#include "Feature/ContainerLoot/ContainerLootSecurity.h"
#include "Feature/ContainerLoot/ContainerLoot.h"

#include "Campaign Types.h"
#include "Keys.h"
#include "structure.h"

#include <map>
#include <set>
#include <stdio.h>
#include <string.h>

// travnik: Generated container locks are stored in the normal DoorTable.
// This class only decides whether a generated lock may be applied and
// remembers which grids belong to the feature for debug regeneration.
namespace
{
	const UINT8 GENERATED_LOCK_TEMPLATE_BASE = 0;
	const UINT8 GENERATED_LOCK_TEMPLATE_HIGH = 17;

	std::map<INT32, std::set<INT32> > sGeneratedLocks;
	BOOLEAN sGeneratedLockTemplatesReady = FALSE;

	void EnsureGeneratedLockTemplates()
	{
		if (sGeneratedLockTemplatesReady)
			return;

		LockTable[RESERVED_LOCK_ID_FIRST] = LockTable[GENERATED_LOCK_TEMPLATE_BASE];
		LockTable[RESERVED_LOCK_ID_FIRST + 1] = LockTable[GENERATED_LOCK_TEMPLATE_HIGH];
		sGeneratedLockTemplatesReady = TRUE;
	}

	UINT8 MapGeneratedLockId(UINT8 sourceLockId)
	{
		switch (sourceLockId)
		{
			case 0:
				return RESERVED_LOCK_ID_FIRST;
			case 1:
				return RESERVED_LOCK_ID_FIRST + 1;
			default:
				return INVALID_KEY_NUMBER;
		}
	}

	INT32 GetSectorId(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ)
	{
		return (INT32)SECTOR(sSectorX, sSectorY) + ((INT32)bSectorZ * 256);
	}

	BOOLEAN IsGeneratedLock(INT32 sectorId, INT32 gridNo)
	{
		std::map<INT32, std::set<INT32> >::const_iterator it = sGeneratedLocks.find(sectorId);
		if (it == sGeneratedLocks.end())
			return FALSE;

		return it->second.find(gridNo) != it->second.end() ? TRUE : FALSE;
	}

	BOOLEAN IsContainerSite(const ContainerLootData::Site& site)
	{
		return (site.kind == ContainerLootData::KIND_CONTAINER &&
			site.canOpen && !site.isOpen) ? TRUE : FALSE;
	}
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
		// is the only valid representation of an absent lock.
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

	// travnik: 0..MAX_LOCK_ID are valid engine lock templates.
	if (entry.lockId > ContainerLootData::MAX_LOCK_ID)
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: invalid lock id=%d site=%d grid=%d",
			(INT32)entry.lockId, entry.site, site.gridNo);
		ContainerLoot::Trace(message);
		return FALSE;
	}

	EnsureGeneratedLockTemplates();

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

	const INT32 sectorId = GetSectorId(ctx.sectorX, ctx.sectorY, ctx.sectorZ);
	DOOR* existing = FindDoorInfoAtGridNo(site.gridNo);

	// travnik: Never overwrite a map-authored door or container lock.
	if (existing && !IsGeneratedLock(sectorId, site.gridNo))
	{
		CHAR8 message[192];
		CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: existing non-generated lock at grid=%d, skip",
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

	sGeneratedLocks[sectorId].insert(site.gridNo);

	CHAR8 message[256];
	CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: applied grid=%d profile=%s lock=%d trap=%d level=%d",
		site.gridNo, entry.profile.c_str(), (INT32)door.ubLockID,
		(INT32)door.ubTrapID, (INT32)door.ubTrapLevel);
	ContainerLoot::Trace(message);

	return TRUE;
}

void ContainerLootSecurity::ClearGeneratedForSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ)
{
	const INT32 sectorId = GetSectorId(sSectorX, sSectorY, bSectorZ);
	std::map<INT32, std::set<INT32> >::iterator it = sGeneratedLocks.find(sectorId);
	if (it == sGeneratedLocks.end())
		return;

	for (std::set<INT32>::const_iterator grid = it->second.begin(); grid != it->second.end(); ++grid)
	{
		if (FindDoorInfoAtGridNo(*grid))
			RemoveDoorInfoFromTable(*grid);
	}

	CHAR8 message[192];
	CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSecurity: cleared generated locks sector=%d count=%d",
		sectorId, (INT32)it->second.size());
	ContainerLoot::Trace(message);

	sGeneratedLocks.erase(it);
}

void ContainerLootSecurity::Reset()
{
	sGeneratedLocks.clear();
	sGeneratedLockTemplatesReady = FALSE;
}
