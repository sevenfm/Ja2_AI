#include <algorithm>
#include <map>
#include <set>
#include <stdio.h>

#include "Feature/ContainerLoot/ContainerLootSpawner.h"
#include "Feature/ContainerLoot/ContainerLoot.h"
#include "Feature/ContainerLoot/ContainerLootRandomItems.h"
#include "Feature/ContainerLoot/ContainerLootSecurity.h"
#include "Items.h"
#include "Item Types.h"
#include "Handle Items.h"
#include "World Items.h"
#include "Tactical Save.h"
#include "Campaign Types.h"
#include "GameSettings.h"

// travnik: этап 4. Спавнер только применяет уже готовый план Lua.
// Все шансы, выбор предметов и деньги приходят из containerloot.lua.

namespace
{
	BOOLEAN IsValidLootItem(UINT16 usItem)
	{
		if (usItem == 0 || usItem >= gMAXITEMS_READ)
			return FALSE;

		if (usItem == SWITCH || usItem == ACTION_ITEM || usItem == OWNERSHIP)
			return FALSE;

		if (Item[usItem].usItemClass == 0)
			return FALSE;

		if (!ItemIsLegal(usItem, TRUE))
			return FALSE;

		if (Item[usItem].defaultundroppable)
			return FALSE;

		if (Item[usItem].usItemClass & IC_KEY)
			return FALSE;

		return TRUE;
	}


	BOOLEAN IsPlacementAllowed(const ContainerLootData::Site& site, UINT8 placement)
	{
		switch (placement)
		{
		case ContainerLootData::PLACEMENT_OPEN:
			return site.canOpen && !site.isOpen;
		case ContainerLootData::PLACEMENT_HIDDEN:
			// travnik: openable containers must never receive hidden-placement loot.
			return site.canHide && !site.canOpen;
		case ContainerLootData::PLACEMENT_SURFACE:
			return site.canSurface;
		case ContainerLootData::PLACEMENT_CORPSE:
			return site.canCorpse;
		default:
			return FALSE;
		}
	}

	void AddObjectToWorld(const ContainerLootData::Site& site, OBJECTTYPE& object, UINT8 placement,
		std::set<INT32>& knownWorldItems)
	{
		INT8 visible = VISIBLE;
		INT8 renderHeight = 0;

		if (placement == ContainerLootData::PLACEMENT_HIDDEN)
		{
#if CONTAINER_LOOT_DEBUG_VISIBLE_HIDDEN
			// travnik: debug — показать предмет на месте, чтобы проверить спавн.
			visible = VISIBLE;
			renderHeight = (INT8)site.height;
#else
			visible = HIDDEN_ITEM;
#endif
		}
		else if (placement == ContainerLootData::PLACEMENT_SURFACE)
		{
			visible = VISIBLE;
			renderHeight = (INT8)site.height;
		}

		// travnik: AddItemToPool сам скроет предмет в закрытом контейнере
		// через HIDDEN_IN_OBJECT и WORLD_ITEM_DONTRENDER. Для бочек/касс это
		// не подходит: они должны искаться «красной рукой», поэтому после
		// добавления принудительно возвращаем HIDDEN_ITEM.
		INT32 itemIndex = -1;
		AddItemToPoolAndGetIndex(site.lootGridNo, &object, visible, 0, 0, renderHeight, -1, &itemIndex);

		if (itemIndex < 0)
			return;

		// travnik: InternalAddItemToPool can redirect the object to the base tile
		// of a blocking structure. Use the actual WORLDITEM placement for the pool lookup.
		const WORLDITEM& addedItem = gWorldItems[itemIndex];
		const INT32 actualGridNo = addedItem.sGridNo;
		const UINT8 actualLevel = addedItem.ubLevel;

		ITEM_POOL* pItemPool = NULL;
		if (!GetItemPool(actualGridNo, &pItemPool, actualLevel))
			return;

		const BOOLEAN forceVisibility = (placement == ContainerLootData::PLACEMENT_HIDDEN ||
			placement == ContainerLootData::PLACEMENT_SURFACE);

		// travnik: AddItemToPool can split a stack into several WORLDITEM entries;
		// mark every newly created entry so OnContainerOpening only reveals generated loot.
		for (ITEM_POOL* p = pItemPool; p; p = p->pNext)
		{
			if (knownWorldItems.find(p->iItemIndex) != knownWorldItems.end())
				continue;

			if (p->iItemIndex < 0 || p->iItemIndex >= (INT32)gWorldItems.size())
				continue;

			knownWorldItems.insert(p->iItemIndex);

			WORLDITEM& worldItem = gWorldItems[p->iItemIndex];
			worldItem.usFlags |= WORLD_ITEM_CONTAINER_LOOT;
			p->usFlags |= WORLD_ITEM_CONTAINER_LOOT;

			if (forceVisibility)
			{
				worldItem.bVisible = visible;
				worldItem.usFlags &= ~WORLD_ITEM_DONTRENDER;
				p->bVisible = visible;
				p->usFlags &= ~WORLD_ITEM_DONTRENDER;
			}

			CHAR8 trace[192];
			CONTAINER_LOOT_TRACE_FORMAT(trace, "ContainerLootSpawner: add item=%d grid=%d visible=%d flags=0x%X",
				(INT32)worldItem.object.usItem, worldItem.sGridNo,
				(INT32)worldItem.bVisible, (UINT32)worldItem.usFlags);
			ContainerLoot::Trace(trace);
		}
	}

	BOOLEAN SpawnItem(const ContainerLootData::Site& site, const ContainerLootData::PlanItem& planItem,
		UINT8 placement, std::set<INT32>& knownWorldItems)
	{
		UINT16 usItem = planItem.item;

		if (planItem.randomItemClass > 0)
		{
			if (!ContainerLootRandomItems::Pick(planItem.randomItemClass, planItem.maxCoolness, &usItem))
			{
				CHAR8 message[192];
				CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSpawner: random item class %d produced no item",
					(INT32)planItem.randomItemClass);
				ContainerLoot::Trace(message);
				return FALSE;
			}
		}

		if (!IsValidLootItem(usItem))
		{
			CHAR8 message[256];
			CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSpawner: rejected item %d", usItem);
			ContainerLoot::Trace(message);
			return FALSE;
		}

		if (planItem.count < 1 || planItem.count > ContainerLootData::MAX_COUNT)
			return FALSE;

		if (planItem.condition < 1 || planItem.condition > 100)
			return FALSE;


		OBJECTTYPE object;
		if (!CreateItems(usItem, planItem.condition, planItem.count, &object))
			return FALSE;


		AddObjectToWorld(site, object, placement, knownWorldItems);
		return TRUE;
	}
}

void ContainerLootSpawner::Reset()
{
	// travnik: no process-wide spawn state yet; keep the lifecycle hook wired for future state.
}

BOOLEAN ContainerLootSpawner::SiteSortLess(const ContainerLootData::Site& left,
	const ContainerLootData::Site& right)
{
	if (left.priority != right.priority)
		return left.priority < right.priority;
	if (left.randomKey != right.randomKey)
		return left.randomKey < right.randomKey;
	return left.site < right.site;
}

BOOLEAN ContainerLootSpawner::Apply(const ContainerLootData::Context& ctx,
	const std::vector<ContainerLootData::PlanEntry>& plan)
{
	std::set<INT32> usedSites;
	std::map<std::string, INT32> spawnedByProfile;
	INT32 totalSpawns = 0;
	const INT32 maxSpawns = (gGameExternalOptions.iContainerLootMaxSpawns > 0) ?
		gGameExternalOptions.iContainerLootMaxSpawns : ContainerLootData::DEFAULT_MAX_SPAWNS_PER_SECTOR;

	// travnik: snapshot existing world items once per sector. InternalAddItemToPool
	// may reuse free slots, so a pool-only snapshot is not enough.
	std::set<INT32> knownWorldItems;
	for (INT32 i = 0; i < (INT32)gWorldItems.size(); ++i)
	{
		if (gWorldItems[i].fExists)
			knownWorldItems.insert(i);
	}

	// travnik: сортируем план по randomKey, чтобы порядок не зависел от XML/C++.
	// travnik: при равных ключах порядок остаётся стабильным.
	std::vector<ContainerLootData::PlanEntry> ordered(plan);
	std::stable_sort(ordered.begin(), ordered.end(), [&ctx](const ContainerLootData::PlanEntry& left, const ContainerLootData::PlanEntry& right)
	{
		const ContainerLootData::Site* leftSite =
			(left.site >= 1 && left.site <= (INT32)ctx.sites.size()) ? &ctx.sites[left.site - 1] : NULL;
		const ContainerLootData::Site* rightSite =
			(right.site >= 1 && right.site <= (INT32)ctx.sites.size()) ? &ctx.sites[right.site - 1] : NULL;

		if (!leftSite)
			return false;
		if (!rightSite)
			return true;
		return ContainerLootSpawner::SiteSortLess(*leftSite, *rightSite) != FALSE;
	});

	for (std::vector<ContainerLootData::PlanEntry>::const_iterator it = ordered.begin(); it != ordered.end(); ++it)
	{
		const ContainerLootData::PlanEntry& entry = *it;

		if (entry.site < 1 || entry.site > (INT32)ctx.sites.size())
		{
			CHAR8 message[128];
			CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSpawner: invalid site %d", entry.site);
			ContainerLoot::Trace(message);
			continue;
		}

		if (totalSpawns >= maxSpawns)
			break;

		const ContainerLootData::Site& site = ctx.sites[entry.site - 1];
		if (site.site != entry.site || usedSites.find(entry.site) != usedSites.end())
			continue;

		if (!IsPlacementAllowed(site, entry.placement))
		{
			CHAR8 message[128];
			CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSpawner: placement rejected for site %d", entry.site);
			ContainerLoot::Trace(message);
			continue;
		}

		const std::string profileId = entry.profile.empty() ? site.profile : entry.profile;
		const INT32 profileMaxSites = (entry.maxSites >= 0) ? entry.maxSites : site.maxSites;
		const INT32 profileSpawned = spawnedByProfile[profileId];
		if (profileMaxSites > 0 && profileSpawned >= profileMaxSites)
		{
			CHAR8 message[192];
			CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSpawner: profile cap reached site=%d profile=%s maxSites=%d",
				entry.site, profileId.c_str(), profileMaxSites);
			ContainerLoot::Trace(message);
			continue;
		}

		if (entry.placement == ContainerLootData::PLACEMENT_CORPSE)
		{
			// travnik: трупы подключим отдельным этапом
			ContainerLoot::Trace("ContainerLootSpawner: corpse placement not implemented yet");
			continue;
		}

		// travnik: clamp oversized Lua plans instead of discarding the whole site.
		const size_t maxItems = (size_t)ContainerLootData::MAX_ITEMS_PER_SITE;
		if (entry.items.size() > maxItems)
		{
			CHAR8 message[256];
			CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSpawner: item cap site=%d items=%d max=%d, truncating",
				entry.site, (INT32)entry.items.size(), (INT32)maxItems);
			ContainerLoot::Trace(message);
		}

		// travnik: clamp oversized generated money instead of discarding the whole site.
		const UINT32 money = (entry.money > ContainerLootData::MAX_MONEY) ?
			ContainerLootData::MAX_MONEY : entry.money;

		{
			CHAR8 trace[288];
			CONTAINER_LOOT_TRACE_FORMAT(trace, "ContainerLootSpawner: plan site=%d subtype=%s profile=%s name=%s placement=%d grid=%d lootGrid=%d money=%u items=%d",
				entry.site, site.subtype.c_str(), profileId.c_str(), site.profileName.c_str(), (INT32)entry.placement,
				site.gridNo, site.lootGridNo, money, (INT32)entry.items.size());
			ContainerLoot::Trace(trace);
		}

		BOOLEAN spawnedAny = FALSE;

		if (money > 0)
		{
			OBJECTTYPE moneyObject;
			if (CreateMoney(money, &moneyObject))
			{
				AddObjectToWorld(site, moneyObject, entry.placement, knownWorldItems);
				spawnedAny = TRUE;
				++totalSpawns;
			}
		}

		for (size_t itemIndex = 0; itemIndex < entry.items.size() && itemIndex < maxItems; ++itemIndex)
		{
			if (totalSpawns >= maxSpawns)
				break;

			if (SpawnItem(site, entry.items[itemIndex], entry.placement, knownWorldItems))
			{
				spawnedAny = TRUE;
				++totalSpawns;
			}
		}

		// travnik: security ставим только если в сайте реально что-то заспавнилось.
		if (spawnedAny)
		{
			usedSites.insert(entry.site);
			++spawnedByProfile[profileId];
			ContainerLootSecurity::Apply(ctx, site, entry);
		}

		if (totalSpawns >= maxSpawns)
			break;
	}

	// travnik: даже пустой/частично отклонённый план считается обработанным,
	// чтобы не пытаться генерировать лут при каждом входе в сектор.
	SetSectorFlag(ctx.sectorX, ctx.sectorY, (UINT8)ctx.sectorZ, SF_CONTAINER_LOOT_GENERATED);

	CHAR8 message[200];
	CONTAINER_LOOT_TRACE_FORMAT(message, "ContainerLootSpawner: spawned=%d sites=%d maxSpawns=%d",
		totalSpawns, (INT32)usedSites.size(), maxSpawns);
	ContainerLoot::Trace(message);
	return TRUE;
}
