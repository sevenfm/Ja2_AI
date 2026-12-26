// travnik: Auto-Restock + Camouflage feature.
// Applies to the mercs currently selected on the strategic screen. The engine
// pieces are reused (ReloadGun / ApplyCammo / sector inventory pool); this file
// owns only the selection iteration, source priority and persistence glue.
//
// Sources are searched in this priority order:
//   sector inventory pool -> vehicle inventory -> merc backpack -> merc pockets.

#include <vector>
#include <string>

#include "Feature/SquadLoadout/SquadLoadout.h"
#include "Feature/SquadLoadout/SquadLoadoutXml.h"

#include "Overhead.h"
#include "Overhead Types.h"
#include "Items.h"
#include "Item Types.h"
#include "Weapons.h"
#include "Vehicles.h"
#include "Soldier macros.h"
#include "Map Screen Interface.h"
#include "Map Screen Interface Map.h"
#include "Map Screen Interface Map Inventory.h"
#include "Strategic Movement.h"
#include "strategicmap.h"
#include "strategic.h"
#include "GameSettings.h"
#include "message.h"
#include "Text.h"
#include "Debug.h"
#include "Soldier Control.h"
#include "Interface.h"

// travnik: engine helpers from the sector inventory implementation.
extern void BuildStashForSelectedSector(INT16 sMapX, INT16 sMapY, INT16 sMapZ);
extern void SaveSeenAndUnseenItems(void);
extern void RefreshSeenAndUnseenPools();
extern void ResizeInventoryList(void);

// travnik: pool globals we must preserve around a temporary stash build.
extern std::vector<WORLDITEM> pInventoryPoolList;
extern std::vector<WORLDITEM> pUnSeenItems;
extern UINT32 uiNumberOfUnSeenItems;
extern INT32 iLastInventoryPoolPage;

// travnik: map screen selection state.
extern BOOLEAN fSelectedListOfMercsForMapScreen[];
extern INT8 bSelectedInfoChar;

namespace
{
	// travnik: camo type indices (0 = jungle, 1 = urban, 2 = desert).
	const INT32 CAMO_TYPE_JUNGLE = 0;
	const INT32 CAMO_TYPE_URBAN = 1;
	const INT32 CAMO_TYPE_DESERT = 2;
	const INT32 CAMO_TYPE_COUNT = 3;

	// ---------------------------------------------------------------------
	// slot category expansion
	// ---------------------------------------------------------------------

	void AddSlot(std::vector<INT8>& slots, INT8 slot)
	{
		if (slot >= 0 && slot < NUM_INV_SLOTS)
			slots.push_back(slot);
	}

	void AddSlotRange(std::vector<INT8>& slots, INT8 first, INT8 lastExclusive)
	{
		for (INT8 s = first; s < lastExclusive; ++s)
			AddSlot(slots, s);
	}

	void ExpandSlotCategory(INT32 category, std::vector<INT8>& slots)
	{
		switch (category)
		{
			case SquadLoadoutData::SLOT_CATEGORY_HAND:			AddSlot(slots, HANDPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_SECOND_HAND:	AddSlot(slots, SECONDHANDPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_VESTPOCK:		AddSlot(slots, VESTPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_LTHIGH:		AddSlot(slots, LTHIGHPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_RTHIGH:		AddSlot(slots, RTHIGHPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_CPACK:			AddSlot(slots, CPACKPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_BPACK:			AddSlot(slots, BPACKPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_BIGPOCK:		AddSlotRange(slots, BIGPOCKSTART, BIGPOCKFINAL); break;
			case SquadLoadoutData::SLOT_CATEGORY_MEDPOCK:		AddSlotRange(slots, MEDPOCKSTART, MEDPOCKFINAL); break;
			case SquadLoadoutData::SLOT_CATEGORY_SMALLPOCK:		AddSlotRange(slots, SMALLPOCKSTART, SMALLPOCKFINAL); break;
			default: break;
		}
	}

	void BuildScanSlots(std::vector<INT8>& slots)
	{
		const SquadLoadoutData::Config& cfg = SquadLoadoutXml::GetConfig();
		for (INT32 c = 0; c < SquadLoadoutData::SLOT_CATEGORY_COUNT; ++c)
		{
			if (cfg.slotEnabled[c])
				ExpandSlotCategory(c, slots);
		}

		// travnik: the dedicated weapon slots (gun sling / holster and knife
		// pocket) are always scanned. A sidearm carried next to a two-handed
		// weapon lives in GUNSLINGPOCKPOS, so without this it would never be
		// reloaded or upgraded.
		AddSlot(slots, GUNSLINGPOCKPOS);
		AddSlot(slots, KNIFEPOCKPOS);

		// travnik: body-worn gear (helmet, vest, leggings, gas mask, headphones,
		// glasses, clothing) is always scanned so the restock can upgrade its
		// condition too, not only pocket items.
		AddSlot(slots, HELMETPOS);
		AddSlot(slots, VESTPOS);
		AddSlot(slots, LEGPOS);
		AddSlot(slots, HEAD1POS);
		AddSlot(slots, HEAD2POS);
	}

	// ---------------------------------------------------------------------
	// item category classification
	// ---------------------------------------------------------------------

	BOOLEAN ItemIsCamo(UINT16 usItem)
	{
		return (usItem != NOTHING && usItem < MAXITEMS && Item[usItem].camouflagekit) ? TRUE : FALSE;
	}

	BOOLEAN ItemMatchesCategory(UINT16 usItem, INT32 category)
	{
		if (usItem == NOTHING || usItem >= MAXITEMS)
			return FALSE;

		switch (category)
		{
			case SquadLoadoutData::ITEM_CATEGORY_AMMO:		return (Item[usItem].usItemClass & IC_AMMO) ? TRUE : FALSE;
			case SquadLoadoutData::ITEM_CATEGORY_GRENADE:	return (Item[usItem].usItemClass & IC_GRENADE) ? TRUE : FALSE;
			case SquadLoadoutData::ITEM_CATEGORY_MEDKIT:	return (Item[usItem].usItemClass & (IC_MEDKIT | IC_KIT)) ? TRUE : FALSE;
			case SquadLoadoutData::ITEM_CATEGORY_CAMO:		return ItemIsCamo(usItem);
			default: return FALSE;
		}
	}

	BOOLEAN WeaponOptionEnabled(INT32 option)
	{
		const SquadLoadoutData::Config& cfg = SquadLoadoutXml::GetConfig();
		return (option >= 0 && option < SquadLoadoutData::WEAPON_OPTION_COUNT) ? cfg.weaponOptionEnabled[option] : FALSE;
	}

	// ---------------------------------------------------------------------
	// selected merc iteration
	// ---------------------------------------------------------------------

	BOOLEAN SoldierIsEligible(SOLDIERTYPE* pSoldier)
	{
		// travnik: do NOT require bInSector - that flag is only TRUE for the
		// currently loaded tactical sector, which would exclude every other squad
		// on the strategic map. We instead use the merc's own sector as the source.
		if (!pSoldier || !pSoldier->bActive)
			return FALSE;

		if (pSoldier->stats.bLife <= 0)
			return FALSE;

		if (pSoldier->flags.fBetweenSectors)
			return FALSE;

		if (pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE)
			return FALSE;

		if (pSoldier->bAssignment == ASSIGNMENT_POW || pSoldier->bAssignment == ASSIGNMENT_DEAD)
			return FALSE;

		if (AM_A_ROBOT(pSoldier) || AM_AN_EPC(pSoldier))
			return FALSE;

		// travnik: a valid map sector is required.
		if (pSoldier->sSectorX < 1 || pSoldier->sSectorY < 1)
			return FALSE;

		return TRUE;
	}

	void CollectSelectedMercs(std::vector<SOLDIERTYPE*>& mercs)
	{
		for (INT32 i = 0; i < (INT32)giMAXIMUM_NUMBER_OF_PLAYER_SLOTS; ++i)
		{
			if (!fSelectedListOfMercsForMapScreen[i])
				continue;

			if (gCharactersList[i].fValid)
			{
				SOLDIERTYPE* pSoldier = MercPtrs[gCharactersList[i].usSolID];
				if (SoldierIsEligible(pSoldier))
					mercs.push_back(pSoldier);
			}
		}
	}

	// ---------------------------------------------------------------------
	// sector pool lifecycle (per mercenary sector)
	// ---------------------------------------------------------------------

	// travnik: save/restore the map's currently selected sector so we can point
	// the shared inventory-pool machinery at each merc's own sector in turn.
	struct MapSectorGlobals
	{
		UINT16 x;
		UINT16 y;
		INT32  z;
	};

	void SaveMapSectorGlobals(MapSectorGlobals& g)
	{
		g.x = sSelMapX;
		g.y = sSelMapY;
		g.z = iCurrentMapSectorZ;
	}

	void RestoreMapSectorGlobals(const MapSectorGlobals& g)
	{
		sSelMapX = g.x;
		sSelMapY = g.y;
		iCurrentMapSectorZ = g.z;
	}

	// travnik: is a given sector a valid source (ours, no enemy, not in combat)?
	BOOLEAN SectorIsUsable(INT16 x, INT16 y, INT8 z)
	{
		if (x < 1 || y < 1)
			return FALSE;

		if (StrategicMap[CALCULATE_STRATEGIC_INDEX(x, y)].fEnemyControlled)
			return FALSE;

		// travnik: only the loaded sector has live combat state.
		if (x == gWorldSectorX && y == gWorldSectorY && z == gbWorldSectorZ)
		{
			if (gTacticalStatus.fEnemyInSector)
				return FALSE;
			if (gTacticalStatus.uiFlags & INCOMBAT)
				return FALSE;
		}

		return TRUE;
	}

	BOOLEAN PoolItemIsUsable(UINT32 index)
	{
		if (index >= pInventoryPoolList.size())
			return FALSE;

		WORLDITEM& item = pInventoryPoolList[index];
		if (!item.object.exists())
			return FALSE;
		// travnik: only items the player could actually pick up in the sector
		// inventory are valid sources. The engine marks items the merc cannot
		// reach with WORLD_ITEM_REACHABLE (computed by
		// HandleAllReachAbleItemsInTheSector); the panel greys out and forbids
		// taking the ones without it, so restocking must ignore them too.
		if (!(item.usFlags & WORLD_ITEM_REACHABLE))
			return FALSE;
		if (item.usFlags & WORLD_ITEM_ARMED_BOMB)
			return FALSE;
		if (item.bVisible != VISIBLE)
			return FALSE;

		return TRUE;
	}

	// travnik: find the first usable pool slot holding ammo of the given
	// calibre/type. When fAnyType is TRUE any ammo of the same calibre is
	// accepted (a never-loaded gun may not know its exact ammo type). Empty
	// ammo stacks (no bullets left) are skipped.
	BOOLEAN FindPoolAmmoOfType(UINT8 calibre, UINT8 ammoType, UINT32& poolIndex, BOOLEAN fAnyType = FALSE)
	{
		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (!PoolItemIsUsable(i))
				continue;

			UINT16 usItem = pInventoryPoolList[i].object.usItem;
			if (!(Item[usItem].usItemClass & IC_AMMO))
				continue;

			UINT16 magIndex = Item[usItem].ubClassIndex;
			if (Magazine[magIndex].ubCalibre != calibre)
				continue;
			if (!fAnyType && Magazine[magIndex].ubAmmoType != ammoType)
				continue;

			// travnik: skip stacks that carry no bullets at all.
			OBJECTTYPE& poolObj = pInventoryPoolList[i].object;
			BOOLEAN fHasBullets = FALSE;
			for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
			{
				if (poolObj[k]->data.ubShotsLeft > 0)
				{
					fHasBullets = TRUE;
					break;
				}
			}
			if (!fHasBullets)
				continue;

			poolIndex = i;
			return TRUE;
		}

		return FALSE;
	}

	BOOLEAN FindPoolItemOfCategory(INT32 category, UINT32& poolIndex)
	{
		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (PoolItemIsUsable(i) && ItemMatchesCategory(pInventoryPoolList[i].object.usItem, category))
			{
				poolIndex = i;
				return TRUE;
			}
		}

		return FALSE;
	}

	// travnik: find the best (highest objectStatus) sub-object of the given item
	// in the pool, strictly better than minStatus. Mirrors GearTemplate's use of
	// GetBetterObject_InventoryPool but without the WORLD_ITEM_REACHABLE dependency.
	BOOLEAN FindBetterPoolObject(UINT16 usItem, INT16 minStatus, UINT32& poolIndex, UINT8& subIndex)
	{
		INT16 bestStatus = minStatus;
		BOOLEAN fFound = FALSE;

		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (!PoolItemIsUsable(i))
				continue;
			if (pInventoryPoolList[i].object.usItem != usItem)
				continue;

			OBJECTTYPE& poolObj = pInventoryPoolList[i].object;
			for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
			{
				if (poolObj[k]->data.objectStatus > bestStatus)
				{
					bestStatus = poolObj[k]->data.objectStatus;
					poolIndex = i;
					subIndex = (UINT8)k;
					fFound = TRUE;
				}
			}
		}

		return fFound;
	}

	// travnik: number of existing attachments on a sub-object.
	INT32 CountSubObjectAttachments(const StackedObjectData* pSub)
	{
		INT32 n = 0;

		for (attachmentList::const_iterator it = pSub->attachments.begin(); it != pSub->attachments.end(); ++it)
		{
			if (it->exists())
				++n;
		}

		return n;
	}

	// travnik: single "quality" score for an object instance - its condition
	// dominates, a richer attachment set breaks ties. Used to decide whether a
	// sector instance is worth swapping in for a carried one.
	INT32 InstanceScore(const StackedObjectData* pSub)
	{
		return (INT32)pSub->data.objectStatus * 1000 + CountSubObjectAttachments(pSub);
	}

	// travnik: find the best same-item instance in the pool that scores strictly
	// higher than the carried one. No WORLD_ITEM_REACHABLE dependency.
	BOOLEAN FindBestUpgradeInstance(UINT16 usItem, const StackedObjectData* pCurrent, UINT32& poolIndex, UINT8& subIndex)
	{
		const INT32 currentScore = InstanceScore(pCurrent);
		INT32 bestScore = currentScore;
		BOOLEAN fFound = FALSE;

		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (!PoolItemIsUsable(i))
				continue;

			OBJECTTYPE& poolObj = pInventoryPoolList[i].object;
			if (poolObj.usItem != usItem)
				continue;

			for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
			{
				const INT32 score = InstanceScore(poolObj[k]);
				if (score > bestScore)
				{
					bestScore = score;
					poolIndex = i;
					subIndex = (UINT8)k;
					fFound = TRUE;
				}
			}
		}

		return fFound;
	}

	// travnik: find the first usable pool slot holding the exact item, returning
	// its slot index and the sub-object index inside it.
	BOOLEAN FindPoolItemOfType(UINT16 usItem, UINT32& poolIndex, UINT8& subIndex)
	{
		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (!PoolItemIsUsable(i))
				continue;

			OBJECTTYPE& poolObj = pInventoryPoolList[i].object;
			if (poolObj.usItem != usItem || poolObj.ubNumberOfObjects < 1)
				continue;

			poolIndex = i;
			subIndex = 0;
			return TRUE;
		}

		return FALSE;
	}

	// ---------------------------------------------------------------------
	// ammo drawing
	// ---------------------------------------------------------------------

	// travnik: move up to 'needed' bullets of the given calibre/type from the pool
	// into the caller. When no ammo of the exact type is available, any ammo of
	// the same calibre is used (mirrors the engine's FindAmmo fallback). Returns
	// the number of bullets actually moved.
	UINT16 TakeAmmoFromPool(UINT8 calibre, UINT8 ammoType, UINT16 needed)
	{
		UINT16 moved = 0;

		// travnik: try the exact ammo type first, then any type of the calibre.
		for (INT32 pass = 0; pass < 2 && needed > 0; ++pass)
		{
			const BOOLEAN fAnyType = (pass == 1) ? TRUE : FALSE;

			while (needed > 0)
			{
				UINT32 poolIndex = 0;
				if (!FindPoolAmmoOfType(calibre, ammoType, poolIndex, fAnyType))
					break;

				OBJECTTYPE& poolObj = pInventoryPoolList[poolIndex].object;
				BOOLEAN fMovedAny = FALSE;

				for (INT32 j = poolObj.ubNumberOfObjects - 1; j >= 0 && needed > 0; --j)
				{
					UINT16 take = min(needed, (UINT16)poolObj[j]->data.ubShotsLeft);
					if (take == 0)
						continue;

					poolObj[j]->data.ubShotsLeft -= take;
					needed -= take;
					moved += take;
					fMovedAny = TRUE;

					if (poolObj[j]->data.ubShotsLeft == 0)
						poolObj.RemoveObjectAtIndex(j);
				}

				// travnik: guard against an infinite loop if the pool item is unusable.
				if (!fMovedAny)
					break;
			}
		}

		return moved;
	}

	// travnik: reload a gun in the given slot from the sector pool.
	void ReloadWeaponFromPool(SOLDIERTYPE* pSoldier, INT8 slot, UINT16& bulletsMoved)
	{
		if (!pSoldier->inv[slot].exists())
			return;

		UINT16 usItem = pSoldier->inv[slot].usItem;
		if (!(Item[usItem].usItemClass & (IC_GUN | IC_LAUNCHER)))
			return;

		// travnik: reload the gun actually held in this slot. Using the slot
		// object directly (instead of GetUsedWeapon) avoids the mode-dependent
		// underbarrel/GL substitution, which could leave the real gun in the
		// second hand unloaded.
		OBJECTTYPE* pGun = &pSoldier->inv[slot];
		if (!pGun->exists())
			return;

		UINT16 magSize = GetMagSize(pGun);
		UINT16 have = (*pGun)[0]->data.gun.ubGunShotsLeft;
		if (magSize == 0 || have >= magSize)
			return;

		UINT8 calibre = Weapon[pGun->usItem].ubCalibre;

		// travnik: determine which ammo item the gun should be loaded with. For an
		// empty gun (no ammo item yet) fall back to the default magazine so we know
		// the correct ammo type.
		UINT16 ammoItem = (*pGun)[0]->data.gun.usGunAmmoItem;
		if (ammoItem == NOTHING || !(Item[ammoItem].usItemClass & IC_AMMO))
			ammoItem = DefaultMagazine(pGun->usItem);

		UINT8 ammoType;
		if (ammoItem != NOTHING && (Item[ammoItem].usItemClass & IC_AMMO))
			ammoType = Magazine[Item[ammoItem].ubClassIndex].ubAmmoType;
		else
			ammoType = (*pGun)[0]->data.gun.ubGunAmmoType;

		UINT16 take = TakeAmmoFromPool(calibre, ammoType, magSize - have);
		if (take > 0)
		{
			(*pGun)[0]->data.gun.ubGunShotsLeft += take;
			(*pGun)[0]->data.gun.ubGunAmmoType = ammoType;
			// travnik: record the ammo item so the gun is internally consistent.
			if (ammoItem != NOTHING && (Item[ammoItem].usItemClass & IC_AMMO))
				(*pGun)[0]->data.gun.usGunAmmoItem = ammoItem;
			bulletsMoved += take;
		}
	}

	// travnik: reload every carried gun in the scanned slots (hands, pockets and
	// holsters), not just the two hands. Returns the number of guns topped up.
	UINT16 ReloadCarriedWeaponsFromPool(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots, UINT16& bulletsMoved)
	{
		UINT16 guns = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;
			if (!(Item[pSoldier->inv[slot].usItem].usItemClass & (IC_GUN | IC_LAUNCHER)))
				continue;

			UINT16 before = bulletsMoved;
			ReloadWeaponFromPool(pSoldier, slot, bulletsMoved);
			if (bulletsMoved > before)
				++guns;
		}

		return guns;
	}

	// travnik: top off loose magazines carried in the scanned slots.
	UINT16 RefillCarriedMagazinesFromPool(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 moved = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (!(Item[pObj->usItem].usItemClass & IC_AMMO))
				continue;

			UINT16 usMagIndex = Item[pObj->usItem].ubClassIndex;
			UINT16 magSize = Magazine[usMagIndex].ubMagSize;
			if (magSize == 0)
				continue;

			UINT8 calibre = Magazine[usMagIndex].ubCalibre;
			UINT8 ammoType = Magazine[usMagIndex].ubAmmoType;

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				UINT16 needed = magSize - (*pObj)[i]->data.ubShotsLeft;
				if (needed == 0)
					continue;

				UINT16 take = TakeAmmoFromPool(calibre, ammoType, needed);
				if (take > 0)
				{
					(*pObj)[i]->data.ubShotsLeft += take;
					moved += take;
				}
			}
		}

		return moved;
	}

	// travnik: top up carried kits (medkits / toolkits) from the best matching
	// item in the sector pool, mirroring the gear-template behaviour.
	UINT16 RefillCarriedKitsFromPool(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 moved = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (!(Item[pObj->usItem].usItemClass & (IC_KIT | IC_MEDKIT)))
				continue;

			// travnik: find the best matching reachable pool item directly.
			INT16 bestStatus = 0;
			UINT32 bestIndex = 0;
			BOOLEAN fFound = FALSE;

			for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
			{
				if (!PoolItemIsUsable(i))
					continue;
				if (pInventoryPoolList[i].object.usItem != pObj->usItem)
					continue;

				OBJECTTYPE& poolObj = pInventoryPoolList[i].object;
				for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
				{
					if (poolObj[k]->data.objectStatus > bestStatus)
					{
						bestStatus = poolObj[k]->data.objectStatus;
						bestIndex = i;
						fFound = TRUE;
					}
				}
			}

			if (fFound)
			{
				DistributeStatus(&(pInventoryPoolList[bestIndex].object), pObj, 100);
				++moved;
			}
		}

		return moved;
	}

	// travnik: is the item's class one of the enabled refill categories?
	BOOLEAN ItemIsRefillable(UINT16 usItem)
	{
		for (INT32 cat = 0; cat < SquadLoadoutData::ITEM_CATEGORY_COUNT; ++cat)
		{
			if (SquadLoadoutXml::GetConfig().itemEnabled[cat] && ItemMatchesCategory(usItem, cat))
				return TRUE;
		}

		return FALSE;
	}

	// travnik: take one instance of the exact item out of the pool into pOut.
	// Returns TRUE when an object was actually moved.
	BOOLEAN TakePoolObjectOfType(UINT16 usItem, OBJECTTYPE* pOut)
	{
		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (!PoolItemIsUsable(i))
				continue;

			OBJECTTYPE& poolObj = pInventoryPoolList[i].object;
			if (poolObj.usItem != usItem || poolObj.ubNumberOfObjects < 1)
				continue;

			poolObj.RemoveObjectAtIndex(0, pOut);
			return (pOut->exists() == true) ? TRUE : FALSE;
		}

		return FALSE;
	}

	// travnik: top up EXISTING carried stacks only. For every scanned pocket
	// holding an enabled-category item, take one more of the SAME item out of the
	// sector pool and stack it on until the slot limit is reached (so a merc
	// carrying one magazine gets a second matching one). Empty pockets are left
	// untouched. Anything that does not fit is returned to the stash.
	// Returns the number of objects added.
	UINT16 FillScannedPocketsFromPool(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 placed = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (slot == HANDPOS || slot == SECONDHANDPOS)
				continue;
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (!ItemIsRefillable(pObj->usItem))
				continue;

			const UINT8 slotLimit = ItemSlotLimit(pObj, slot, pSoldier);
			while (pObj->ubNumberOfObjects < slotLimit)
			{
				OBJECTTYPE taken;
				if (!TakePoolObjectOfType(pObj->usItem, &taken))
					break;

				pObj->AddObjectsToStack(taken, ALL_OBJECTS, pSoldier, slot);
				if (taken.exists())
				{
					// travnik: could not fully merge - return it to the stash.
					AutoPlaceObjectInInventoryStash(&taken, pSoldier->sGridNo, pSoldier->pathing.bLevel);
					DeleteObj(&taken);
					break;
				}

				++placed;
			}
		}

		return placed;
	}

	// travnik: consolidate carried ammunition. Partial magazines of the same ammo
	// item are merged across the scanned slots into full magazines, freeing pocket
	// space (e.g. three 10/30 mags become one full 30/30). Bullets are only moved
	// between carried stacks; the sector is not touched. Returns the number of
	// bullets relocated.
	UINT16 MergeCarriedAmmo(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 merged = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (!(Item[pObj->usItem].usItemClass & IC_AMMO))
				continue;

			const UINT16 magSize = Magazine[Item[pObj->usItem].ubClassIndex].ubMagSize;
			if (magSize == 0)
				continue;

			// travnik: fill each partial magazine from later magazines of the SAME
			// item, drawing only from sub-objects that come after the target so the
			// target index stays valid.
			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				UINT16 needed = magSize - (*pObj)[i]->data.ubShotsLeft;
				if (needed == 0)
					continue;

				for (size_t s2 = s; s2 < slots.size() && needed > 0; ++s2)
				{
					INT8 slot2 = slots[s2];
					if (!pSoldier->inv[slot2].exists())
						continue;

					OBJECTTYPE* pObj2 = &pSoldier->inv[slot2];
					if (pObj2->usItem != pObj->usItem)
						continue;

					for (INT32 j = pObj2->ubNumberOfObjects - 1; j >= 0 && needed > 0; --j)
					{
						// travnik: never draw from the target itself or from an
						// earlier sub-object in the same slot.
						if (pObj2 == pObj && j <= i)
							continue;

						UINT16 take = min(needed, (UINT16)(*pObj2)[j]->data.ubShotsLeft);
						if (take == 0)
							continue;

						(*pObj2)[j]->data.ubShotsLeft -= take;
						(*pObj)[i]->data.ubShotsLeft += take;
						needed -= take;
						merged += take;

						if ((*pObj2)[j]->data.ubShotsLeft == 0)
							pObj2->RemoveObjectAtIndex(j);
					}
				}
			}
		}

		return merged;
	}

	// ---------------------------------------------------------------------
	// camo handling
	// ---------------------------------------------------------------------

	INT32 CamoKitType(UINT16 usItem)
	{
		if (usItem == NOTHING || usItem >= MAXITEMS || !Item[usItem].camouflagekit)
			return -1;

		const INT16 jungle = Item[usItem].camobonus;
		const INT16 urban = Item[usItem].urbanCamobonus;
		const INT16 desert = Item[usItem].desertCamobonus;

		if (jungle <= 0 && urban <= 0 && desert <= 0)
			return -1;

		if (jungle >= urban && jungle >= desert)	return CAMO_TYPE_JUNGLE;
		if (urban >= jungle && urban >= desert)	return CAMO_TYPE_URBAN;
		return CAMO_TYPE_DESERT;
	}

	INT32 SoldierCamoType(SOLDIERTYPE* pSoldier)
	{
		const INT32 jungle = pSoldier->bCamo + pSoldier->wornCamo;
		const INT32 urban = pSoldier->urbanCamo + pSoldier->wornUrbanCamo;
		const INT32 desert = pSoldier->desertCamo + pSoldier->wornDesertCamo;

		if (jungle <= 0 && urban <= 0 && desert <= 0)
			return -1;

		if (jungle >= urban && jungle >= desert)	return CAMO_TYPE_JUNGLE;
		if (urban >= jungle && urban >= desert)	return CAMO_TYPE_URBAN;
		return CAMO_TYPE_DESERT;
	}

	// travnik: find a camo kit of the requested type, searching sector -> vehicle
	// -> merc inventory (backpack and pockets).
	OBJECTTYPE* FindCamoKitOfType(SOLDIERTYPE* pSoldier, INT32 camoType)
	{
		// 1) sector inventory pool
		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (PoolItemIsUsable(i) && CamoKitType(pInventoryPoolList[i].object.usItem) == camoType)
				return &pInventoryPoolList[i].object;
		}

		// 2) vehicle the merc is riding in
		if (pSoldier->bAssignment == VEHICLE)
		{
			SOLDIERTYPE* pVehicle = GetSoldierStructureForVehicle(pSoldier->iVehicleId);
			if (pVehicle)
			{
				for (INT32 s = 0; s < (INT32)pVehicle->inv.size(); ++s)
				{
					if (pVehicle->inv[s].exists() && CamoKitType(pVehicle->inv[s].usItem) == camoType)
						return &pVehicle->inv[s];
				}
			}
		}

		// 3) the merc's own inventory
		for (INT32 s = 0; s < (INT32)pSoldier->inv.size(); ++s)
		{
			if (pSoldier->inv[s].exists() && CamoKitType(pSoldier->inv[s].usItem) == camoType)
				return &pSoldier->inv[s];
		}

		return NULL;
	}

	// ---------------------------------------------------------------------
	// result reporting
	// ---------------------------------------------------------------------

	void ReportResult(UINT32 changed, INT32 okIndex, INT32 failIndex)
	{
		if (changed > 0)
			ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, szSquadLoadoutText[okIndex], changed);
		else
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szSquadLoadoutText[failIndex]);
	}

	void MarkInterfacesDirty()
	{
		fTeamPanelDirty = TRUE;
		fCharacterInfoPanelDirty = TRUE;
		fInterfacePanelDirty = DIRTYLEVEL2;
	}

	// ---------------------------------------------------------------------
	// drawing ammo from the merc's own carried inventory
	// ---------------------------------------------------------------------

	// travnik: move bullets of a matching calibre/type from the merc's carried
	// ammo (boxes/crates/magazines) into the caller. When no exact ammo type is
	// available, any ammo of the same calibre is used (mirrors the engine's
	// FindAmmo fallback). pExclude (the target object) is skipped so a magazine
	// never feeds itself.
	UINT16 TakeAmmoFromCarried(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots, UINT8 calibre, UINT8 ammoType, UINT16 needed, OBJECTTYPE* pExclude)
	{
		UINT16 moved = 0;

		// travnik: try the exact ammo type first, then any type of the calibre.
		for (INT32 pass = 0; pass < 2 && needed > 0; ++pass)
		{
			const BOOLEAN fAnyType = (pass == 1) ? TRUE : FALSE;

			for (size_t s = 0; s < slots.size() && needed > 0; ++s)
			{
				INT8 slot = slots[s];
				if (!pSoldier->inv[slot].exists())
					continue;

				OBJECTTYPE* pObj = &pSoldier->inv[slot];
				if (pObj == pExclude)
					continue;
				if (!(Item[pObj->usItem].usItemClass & IC_AMMO))
					continue;

				UINT16 magIndex = Item[pObj->usItem].ubClassIndex;
				if (Magazine[magIndex].ubCalibre != calibre)
					continue;
				if (!fAnyType && Magazine[magIndex].ubAmmoType != ammoType)
					continue;

				for (INT32 i = pObj->ubNumberOfObjects - 1; i >= 0 && needed > 0; --i)
				{
					UINT16 take = min(needed, (UINT16)(*pObj)[i]->data.ubShotsLeft);
					if (take == 0)
						continue;

					(*pObj)[i]->data.ubShotsLeft -= take;
					needed -= take;
					moved += take;

					if ((*pObj)[i]->data.ubShotsLeft == 0)
						pObj->RemoveObjectAtIndex(i);
				}
			}
		}

		return moved;
	}

	void ReloadWeaponFromCarriedAmmo(SOLDIERTYPE* pSoldier, INT8 slot, const std::vector<INT8>& slots, UINT16& bulletsMoved)
	{
		if (!pSoldier->inv[slot].exists())
			return;

		UINT16 usItem = pSoldier->inv[slot].usItem;
		if (!(Item[usItem].usItemClass & (IC_GUN | IC_LAUNCHER)))
			return;

		// travnik: reload the gun actually held in this slot (see ReloadWeaponFromPool).
		OBJECTTYPE* pGun = &pSoldier->inv[slot];
		if (!pGun->exists())
			return;

		UINT16 magSize = GetMagSize(pGun);
		UINT16 have = (*pGun)[0]->data.gun.ubGunShotsLeft;
		if (magSize == 0 || have >= magSize)
			return;

		UINT8 calibre = Weapon[pGun->usItem].ubCalibre;

		// travnik: determine which ammo item the gun should be loaded with. For an
		// empty gun (no ammo item yet) fall back to the default magazine so we know
		// the correct ammo type.
		UINT16 ammoItem = (*pGun)[0]->data.gun.usGunAmmoItem;
		if (ammoItem == NOTHING || !(Item[ammoItem].usItemClass & IC_AMMO))
			ammoItem = DefaultMagazine(pGun->usItem);

		UINT8 ammoType;
		if (ammoItem != NOTHING && (Item[ammoItem].usItemClass & IC_AMMO))
			ammoType = Magazine[Item[ammoItem].ubClassIndex].ubAmmoType;
		else
			ammoType = (*pGun)[0]->data.gun.ubGunAmmoType;

		UINT16 take = TakeAmmoFromCarried(pSoldier, slots, calibre, ammoType, magSize - have, pGun);
		if (take > 0)
		{
			(*pGun)[0]->data.gun.ubGunShotsLeft += take;
			(*pGun)[0]->data.gun.ubGunAmmoType = ammoType;
			if (ammoItem != NOTHING && (Item[ammoItem].usItemClass & IC_AMMO))
				(*pGun)[0]->data.gun.usGunAmmoItem = ammoItem;
			bulletsMoved += take;
		}
	}

	// travnik: reload every carried gun from the merc's own carried ammo
	// (hands, pockets and holsters), not just the two hands.
	UINT16 ReloadCarriedWeaponsFromCarriedAmmo(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots, UINT16& bulletsMoved)
	{
		UINT16 guns = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;
			if (!(Item[pSoldier->inv[slot].usItem].usItemClass & (IC_GUN | IC_LAUNCHER)))
				continue;

			UINT16 before = bulletsMoved;
			ReloadWeaponFromCarriedAmmo(pSoldier, slot, slots, bulletsMoved);
			if (bulletsMoved > before)
				++guns;
		}

		return guns;
	}

	UINT16 RefillCarriedMagazinesFromPacks(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 moved = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (!(Item[pObj->usItem].usItemClass & IC_AMMO))
				continue;

			UINT16 usMagIndex = Item[pObj->usItem].ubClassIndex;
			UINT16 magSize = Magazine[usMagIndex].ubMagSize;
			if (magSize == 0)
				continue;

			UINT8 calibre = Magazine[usMagIndex].ubCalibre;
			UINT8 ammoType = Magazine[usMagIndex].ubAmmoType;

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				UINT16 needed = magSize - (*pObj)[i]->data.ubShotsLeft;
				if (needed == 0)
					continue;

				UINT16 take = TakeAmmoFromCarried(pSoldier, slots, calibre, ammoType, needed, pObj);
				if (take > 0)
				{
					(*pObj)[i]->data.ubShotsLeft += take;
					moved += take;
				}
			}
		}

		return moved;
	}

	// ---------------------------------------------------------------------
	// per-merc action wrappers
	// ---------------------------------------------------------------------

	BOOLEAN MercRestockFromPacks(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 bullets = 0;

		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_RELOAD))
		{
			// travnik: reload every carried gun (hands, pockets, holsters).
			ReloadCarriedWeaponsFromCarriedAmmo(pSoldier, slots, bullets);
		}

		bullets += RefillCarriedMagazinesFromPacks(pSoldier, slots);
		// travnik: consolidate partial magazines into full ones.
		bullets += MergeCarriedAmmo(pSoldier, slots);

		return (bullets > 0) ? TRUE : FALSE;
	}

	BOOLEAN MercRestockMagazinesFromSector(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 bullets = 0;

		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_RELOAD))
		{
			// travnik: reload every carried gun (hands, pockets, holsters).
			ReloadCarriedWeaponsFromPool(pSoldier, slots, bullets);
		}

		bullets += RefillCarriedMagazinesFromPool(pSoldier, slots);
		// travnik: consolidate partial magazines into full ones.
		bullets += MergeCarriedAmmo(pSoldier, slots);

		return (bullets > 0) ? TRUE : FALSE;
	}

	// travnik: upgrade carried gear by swapping the WHOLE instance (condition,
	// ammo state and attachment list) with a better same-item found in the sector
	// pool. "Better" = higher condition, richer attachment set breaking ties.
	// This makes a carried weapon worse in both condition and attachments get
	// fully replaced by the sector one. Returns the number of instances upgraded.
	UINT16 UpgradeCarriedGearFromPool(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 upgraded = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (pObj->usItem == NOTHING)
				continue;

			// travnik: only upgrade gear that has a meaningful condition value.
			// IC_FACE covers gas masks, headphones and glasses; IC_KIT covers
			// clothing/uniforms; IC_ARMOUR covers vests/helmets/leggings.
			if (!(Item[pObj->usItem].usItemClass & (IC_GUN | IC_BLADE | IC_THROWING_KNIFE | IC_PUNCH |
				IC_ARMOUR | IC_FACE | IC_MEDKIT | IC_KIT | IC_LBEGEAR | IC_LAUNCHER)))
				continue;

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				StackedObjectData* pCarried = (*pObj)[i];

				UINT32 poolIndex = 0;
				UINT8 poolSubIndex = 0;
				if (!FindBestUpgradeInstance(pObj->usItem, pCarried, poolIndex, poolSubIndex))
					continue;

				StackedObjectData* pPool = (pInventoryPoolList[poolIndex].object)[poolSubIndex];

				// travnik: remember both guns' loaded-ammo fields. The whole-data
				// swap below would otherwise move the merc's fresh rounds into the
				// sector gun and load the merc's gun with the sector's (usually
				// empty) ammo, undoing the reload done just before. Note bGunStatus
				// aliases objectStatus, so only the ammo fields are restored - the
				// better condition must come from the sector instance.
				BOOLEAN fGun = (Item[pObj->usItem].usItemClass & (IC_GUN | IC_LAUNCHER)) ? TRUE : FALSE;
				ObjectDataStructs::OBJECT_GUN carriedGun;
				ObjectDataStructs::OBJECT_GUN poolGun;
				if (fGun)
				{
					carriedGun = pCarried->data.gun;
					poolGun = pPool->data.gun;
				}

				// travnik: swap the entire instance - condition, per-object data and
				// the full attachment list - so the merc ends up with the sector's
				// better weapon while the sector keeps the merc's old one.
				std::swap(pCarried->data, pPool->data);
				std::swap(pCarried->attachments, pPool->attachments);

				// travnik: each side keeps its own loaded ammo; only condition,
				// attachments and the other data are exchanged.
				if (fGun)
				{
					pCarried->data.gun.ubGunAmmoType = carriedGun.ubGunAmmoType;
					pCarried->data.gun.ubGunShotsLeft = carriedGun.ubGunShotsLeft;
					pCarried->data.gun.usGunAmmoItem = carriedGun.usGunAmmoItem;
					pCarried->data.gun.bGunAmmoStatus = carriedGun.bGunAmmoStatus;
					pCarried->data.gun.ubGunState = carriedGun.ubGunState;

					pPool->data.gun.ubGunAmmoType = poolGun.ubGunAmmoType;
					pPool->data.gun.ubGunShotsLeft = poolGun.ubGunShotsLeft;
					pPool->data.gun.usGunAmmoItem = poolGun.usGunAmmoItem;
					pPool->data.gun.bGunAmmoStatus = poolGun.bGunAmmoStatus;
					pPool->data.gun.ubGunState = poolGun.ubGunState;
				}

				++upgraded;
			}
		}

		return upgraded;
	}

	// travnik: upgrade the quality of attachments installed on carried gear by
	// swapping with a better same attachment found in the sector pool. Mirrors
	// GearTemplate::OptimizeAndMergeStacks. Returns the number of attachments
	// whose quality was improved.
	UINT16 UpgradeCarriedAttachmentsFromPool(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 upgraded = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				attachmentList& attList = (*pObj)[i]->attachments;
				for (attachmentList::iterator iter = attList.begin(); iter != attList.end(); ++iter)
				{
					OBJECTTYPE& att = *iter;
					if (!att.exists())
						continue;
					if (att[0]->data.objectStatus >= 100)
						continue;

					UINT32 poolIndex = 0;
					UINT8 poolSubIndex = 0;
					if (!FindBetterPoolObject(att.usItem, att[0]->data.objectStatus, poolIndex, poolSubIndex))
						continue;

					ObjectData* pPool = &(pInventoryPoolList[poolIndex].object)[poolSubIndex]->data;

					std::swap(att[0]->data.objectStatus, pPool->objectStatus);
					std::swap(att[0]->data.bTrap, pPool->bTrap);
					std::swap(att[0]->data.fUsed, pPool->fUsed);
					std::swap(att[0]->data.ubImprintID, pPool->ubImprintID);
					std::swap(att[0]->data.bTemperature, pPool->bTemperature);
					std::swap(att[0]->data.ubDirection, pPool->ubDirection);
					std::swap(att[0]->data.ubWireNetworkFlag, pPool->ubWireNetworkFlag);
					std::swap(att[0]->data.bDefuseFrequency, pPool->bDefuseFrequency);
					std::swap(att[0]->data.sRepairThreshold, pPool->sRepairThreshold);
					std::swap(att[0]->data.sObjectFlag, pPool->sObjectFlag);

					++upgraded;
				}
			}
		}

		return upgraded;
	}

	BOOLEAN MercRestockAmmoFromSector(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 bullets = 0;
		UINT16 kits = 0;
		UINT16 placed = 0;
		UINT16 upgraded = 0;

		// travnik: upgrade carried gear/attachments FIRST, so the reload and
		// magazine refill below top up the final (better) weapon rather than the
		// one being replaced. The upgrade preserves each side's loaded ammo.
		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_UPGRADE_STATUS))
			upgraded += UpgradeCarriedGearFromPool(pSoldier, slots);
		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_UPGRADE_ATTACHMENTS))
			upgraded += UpgradeCarriedAttachmentsFromPool(pSoldier, slots);

		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_RELOAD))
		{
			// travnik: reload every carried gun (hands, pockets, holsters).
			ReloadCarriedWeaponsFromPool(pSoldier, slots, bullets);
		}

		bullets += RefillCarriedMagazinesFromPool(pSoldier, slots);
		kits += RefillCarriedKitsFromPool(pSoldier, slots);

		// travnik: consolidate partial magazines into full ones.
		bullets += MergeCarriedAmmo(pSoldier, slots);

		// travnik: top up existing carried stacks (magazines, grenades,
		// medkits, camo) from the sector pool - the "combat load" refill.
		placed += FillScannedPocketsFromPool(pSoldier, slots);

		return (bullets > 0 || kits > 0 || placed > 0 || upgraded > 0) ? TRUE : FALSE;
	}

	BOOLEAN MercApplyCamo(SOLDIERTYPE* pSoldier, INT32 camoType, BOOLEAN bSameCamo)
	{
		INT32 type = camoType;
		if (bSameCamo)
		{
			type = SoldierCamoType(pSoldier);
			if (type < 0)
				return FALSE;
		}

		OBJECTTYPE* pKit = FindCamoKitOfType(pSoldier, type);
		if (!pKit)
			return FALSE;

		BOOLEAN fGoodAPs = FALSE;
		// travnik: strategic application - no AP cost (fUseAPs = FALSE).
		return ApplyCammo(pSoldier, pKit, &fGoodAPs, FALSE);
	}

	// ---------------------------------------------------------------------
	// grouping + per-sector execution
	// ---------------------------------------------------------------------

	struct SectorGroup
	{
		INT16 x;
		INT16 y;
		INT8  z;
		std::vector<SOLDIERTYPE*> mercs;
	};

	// travnik: group the selected mercs by the sector they currently stand in,
	// so each squad is restocked from its own sector's stash.
	void GroupSelectedMercsBySector(std::vector<SectorGroup>& groups)
	{
		std::vector<SOLDIERTYPE*> mercs;
		CollectSelectedMercs(mercs);

		for (size_t i = 0; i < mercs.size(); ++i)
		{
			SOLDIERTYPE* pSoldier = mercs[i];
			const INT16 x = pSoldier->sSectorX;
			const INT16 y = pSoldier->sSectorY;
			const INT8  z = pSoldier->bSectorZ;

			BOOLEAN fFound = FALSE;
			for (size_t g = 0; g < groups.size(); ++g)
			{
				if (groups[g].x == x && groups[g].y == y && groups[g].z == z)
				{
					groups[g].mercs.push_back(pSoldier);
					fFound = TRUE;
					break;
				}
			}

			if (!fFound)
			{
				SectorGroup grp;
				grp.x = x;
				grp.y = y;
				grp.z = z;
				grp.mercs.push_back(pSoldier);
				groups.push_back(grp);
			}
		}
	}

	// travnik: snapshot of the shared inventory-pool state so a temporary stash
	// build can be undone without disturbing an open sector-inventory panel.
	struct PoolSnapshot
	{
		std::vector<WORLDITEM> pool;
		std::vector<WORLDITEM> unseen;
		UINT32 unseenCount;
		INT32  lastPage;

		void Capture()
		{
			pool = pInventoryPoolList;
			unseen = pUnSeenItems;
			unseenCount = uiNumberOfUnSeenItems;
			lastPage = iLastInventoryPoolPage;
		}

		void Restore() const
		{
			pInventoryPoolList = pool;
			pUnSeenItems = unseen;
			uiNumberOfUnSeenItems = unseenCount;
			iLastInventoryPoolPage = lastPage;
		}
	};

	// travnik: point the shared inventory-pool machinery at a merc's own sector
	// for the duration of the scope. On exit it either persists the changes to the
	// world (fPersist) or restores the previous pool state (read-only query).
	//
	// fUseLivePool is set when the sector-inventory panel is already open on this
	// sector: in that case pInventoryPoolList already holds the LIVE pool (including
	// the player's unsaved manual edits), so we must NOT rebuild it from the world -
	// doing so would discard those edits and desync the panel.
	class SectorPoolScope
	{
	public:
		SectorPoolScope(INT16 x, INT16 y, INT8 z, BOOLEAN fNeedPool, BOOLEAN fPersist, BOOLEAN fUseLivePool)
			: m_built(FALSE), m_persist(fPersist), m_useLive(fUseLivePool)
		{
			SaveMapSectorGlobals(m_saved);
			sSelMapX = (UINT16)x;
			sSelMapY = (UINT16)y;
			iCurrentMapSectorZ = z;

			if (m_useLive)
				return;	// travnik: the panel already keeps the pool for this sector.

			if (fNeedPool)
			{
				// travnik: keep the previous pool contents so we can restore them
				// afterwards (a read-only query, or the panel's pool for another sector).
				m_snapshot.Capture();

				BuildStashForSelectedSector(x, y, z);
				m_built = TRUE;
			}
		}

		~SectorPoolScope()
		{
			if (m_built && m_persist)
			{
				// travnik: we built the pool ourselves for a sector the panel does
				// not own - persist it to the world, then restore the previous pool.
				SaveSeenAndUnseenItems();
				m_snapshot.Restore();
			}
			else if (m_built)
			{
				// travnik: read-only build - just roll it back.
				m_snapshot.Restore();
			}
			// travnik: when m_useLive is set the panel owns the pool and saves it on
			// its own close (same contract as the gear templates), so we do nothing.

			RestoreMapSectorGlobals(m_saved);
		}

	private:
		MapSectorGlobals m_saved;
		PoolSnapshot m_snapshot;
		BOOLEAN m_built;
		BOOLEAN m_persist;
		BOOLEAN m_useLive;
	};

	// travnik: run a per-merc functor for every selected merc, grouped by sector,
	// building/persisting each sector's stash exactly once. Returns the number of
	// mercs the functor reported as changed.
	template <typename PerMercFn>
	UINT32 RunForSelectedSectors(BOOLEAN fNeedPool, PerMercFn perMerc)
	{
		std::vector<SectorGroup> groups;
		GroupSelectedMercsBySector(groups);
		if (groups.empty())
			return 0;

		MapSectorGlobals orig;
		SaveMapSectorGlobals(orig);
		const BOOLEAN fPanelOpen = fShowMapInventoryPool;
		const MapSectorGlobals panelSector = orig;

		UINT32 changed = 0;
		for (size_t g = 0; g < groups.size(); ++g)
		{
			SectorGroup& grp = groups[g];
			if (!SectorIsUsable(grp.x, grp.y, grp.z))
				continue;

			// travnik: use the panel's live pool only for the sector it displays.
			const BOOLEAN fUseLivePool = fPanelOpen &&
				panelSector.x == (UINT16)grp.x && panelSector.y == (UINT16)grp.y && panelSector.z == grp.z;

			SectorPoolScope scope(grp.x, grp.y, grp.z, fNeedPool, TRUE, fUseLivePool);
			for (size_t m = 0; m < grp.mercs.size(); ++m)
			{
				if (perMerc(grp.mercs[m]))
					++changed;
			}
		}

		// travnik: if the sector inventory panel is open, re-split its live pool so
		// the display reflects the changes and keeps showing the right sector.
		if (fPanelOpen)
		{
			sSelMapX = panelSector.x;
			sSelMapY = panelSector.y;
			iCurrentMapSectorZ = panelSector.z;
			RefreshSeenAndUnseenPools();
		}

		RestoreMapSectorGlobals(orig);

		return changed;
	}

	// ---------------------------------------------------------------------
	// cached availability for the greying checks
	// ---------------------------------------------------------------------

	struct QueryCache
	{
		BOOLEAN valid;
		UINT32  signature;
		UINT32  generation;
		BOOLEAN restock;
		BOOLEAN camoType[CAMO_TYPE_COUNT];
		BOOLEAN hasCamoType[CAMO_TYPE_COUNT];
		BOOLEAN anyCamo;
	};

	QueryCache gQuery;
	UINT32 gQueryGeneration = 0;

	// travnik: cheap signature of the current selection (no pool access).
	UINT32 SelectionSignature()
	{
		UINT32 h = 2166136261u;
		for (INT32 i = 0; i < (INT32)giMAXIMUM_NUMBER_OF_PLAYER_SLOTS; ++i)
		{
			if (!fSelectedListOfMercsForMapScreen[i] || !gCharactersList[i].fValid)
				continue;

			SOLDIERTYPE* pSoldier = MercPtrs[gCharactersList[i].usSolID];
			if (!pSoldier)
				continue;

			h = (h ^ (UINT32)pSoldier->ubID) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->sSectorX) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->sSectorY) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->bSectorZ) * 16777619u;
		}

		return h;
	}

	void ComputeQueryCache(QueryCache& q)
	{
		q.restock = FALSE;
		q.anyCamo = FALSE;
		for (INT32 t = 0; t < CAMO_TYPE_COUNT; ++t)
		{
			q.camoType[t] = FALSE;
			q.hasCamoType[t] = FALSE;
		}

		std::vector<SectorGroup> groups;
		GroupSelectedMercsBySector(groups);
		if (groups.empty())
			return;

		MapSectorGlobals orig;
		SaveMapSectorGlobals(orig);
		const BOOLEAN fPanelOpen = fShowMapInventoryPool;

		for (size_t g = 0; g < groups.size(); ++g)
		{
			SectorGroup& grp = groups[g];
			if (!SectorIsUsable(grp.x, grp.y, grp.z))
				continue;

			// travnik: use the panel's live pool for the sector it displays, so the
			// greying reflects the player's unsaved manual edits.
			const BOOLEAN fUseLivePool = fPanelOpen &&
				orig.x == (UINT16)grp.x && orig.y == (UINT16)grp.y && orig.z == grp.z;

			// travnik: read-only stash build for this sector (never persisted).
			SectorPoolScope scope(grp.x, grp.y, grp.z, TRUE, FALSE, fUseLivePool);

			UINT32 dummy = 0;
			if (FindPoolItemOfCategory(SquadLoadoutData::ITEM_CATEGORY_AMMO, dummy))
				q.restock = TRUE;

			for (size_t m = 0; m < grp.mercs.size(); ++m)
			{
				SOLDIERTYPE* pSoldier = grp.mercs[m];

				const INT32 st = SoldierCamoType(pSoldier);
				if (st >= 0)
				{
					q.anyCamo = TRUE;
					q.hasCamoType[st] = TRUE;
				}

				for (INT32 t = 0; t < CAMO_TYPE_COUNT; ++t)
				{
					if (FindCamoKitOfType(pSoldier, t))
						q.camoType[t] = TRUE;
				}
			}
		}

		RestoreMapSectorGlobals(orig);
	}

	void RefreshQueryCacheIfNeeded()
	{
		const UINT32 sig = SelectionSignature();
		if (gQuery.valid && gQuery.signature == sig && gQuery.generation == gQueryGeneration)
			return;

		ComputeQueryCache(gQuery);
		gQuery.signature = sig;
		gQuery.generation = gQueryGeneration;
		gQuery.valid = TRUE;
	}
}

// =========================================================================
// public API
// =========================================================================

namespace SquadLoadout
{
	BOOLEAN IsEnabled()
	{
		return gGameExternalOptions.fEnableSquadLoadout;
	}

	BOOLEAN IsSectorUsable()
	{
		// travnik: kept for API compatibility - reports whether the currently
		// viewed map sector could be used as a source.
		return SectorIsUsable((INT16)sSelMapX, (INT16)sSelMapY, (INT8)iCurrentMapSectorZ);
	}

	BOOLEAN CanRestockSelectedMercs()
	{
		if (!IsEnabled())
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.restock;
	}

	BOOLEAN CanApplyCamoSelectedMercs()
	{
		if (!IsEnabled())
			return FALSE;

		RefreshQueryCacheIfNeeded();
		for (INT32 t = 0; t < CAMO_TYPE_COUNT; ++t)
		{
			if (gQuery.camoType[t])
				return TRUE;
		}

		return FALSE;
	}

	BOOLEAN HasCamoOfTypeSelectedMercs(INT32 camoType)
	{
		if (camoType < 0 || camoType >= CAMO_TYPE_COUNT)
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.hasCamoType[camoType];
	}

	BOOLEAN HasAnyCamoSelectedMercs()
	{
		RefreshQueryCacheIfNeeded();
		return gQuery.anyCamo;
	}

	BOOLEAN CanApplyCamoTypeSelectedMercs(INT32 camoType)
	{
		if (!IsEnabled())
			return FALSE;
		if (camoType < 0 || camoType >= CAMO_TYPE_COUNT)
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.camoType[camoType];
	}

	UINT32 RestockMagazinesFromPacks()
	{
		if (!IsEnabled())
			return 0;

		std::vector<INT8> slots;
		BuildScanSlots(slots);

		// travnik: this action restocks from the merc's OWN carried ammo, so the
		// backpack must be included as a source even though it is excluded from
		// the default scan list (the sector actions should not touch it).
		slots.push_back(BPACKPOCKPOS);

		UINT32 changed = RunForSelectedSectors(FALSE,
			[&slots](SOLDIERTYPE* pSoldier) { return MercRestockFromPacks(pSoldier, slots); });

		if (changed > 0)
		{
			++gQueryGeneration;
			MarkInterfacesDirty();
		}

		return changed;
	}

	UINT32 RestockMagazinesFromSector()
	{
		if (!IsEnabled())
			return 0;

		std::vector<INT8> slots;
		BuildScanSlots(slots);

		UINT32 changed = RunForSelectedSectors(TRUE,
			[&slots](SOLDIERTYPE* pSoldier) { return MercRestockMagazinesFromSector(pSoldier, slots); });

		if (changed > 0)
		{
			++gQueryGeneration;
			MarkInterfacesDirty();
		}

		return changed;
	}

	UINT32 RestockAmmoFromSector()
	{
		if (!IsEnabled())
			return 0;

		std::vector<INT8> slots;
		BuildScanSlots(slots);

		UINT32 changed = RunForSelectedSectors(TRUE,
			[&slots](SOLDIERTYPE* pSoldier) { return MercRestockAmmoFromSector(pSoldier, slots); });

		if (changed > 0)
		{
			++gQueryGeneration;
			MarkInterfacesDirty();
		}

		return changed;
	}

	static UINT32 ApplyCamoInternal(BOOLEAN bSameCamo, INT32 camoType)
	{
		if (!IsEnabled())
			return 0;

		UINT32 changed = RunForSelectedSectors(TRUE,
			[bSameCamo, camoType](SOLDIERTYPE* pSoldier) { return MercApplyCamo(pSoldier, camoType, bSameCamo); });

		if (changed > 0)
		{
			++gQueryGeneration;
			MarkInterfacesDirty();
		}

		return changed;
	}

	UINT32 ApplyCamo(INT32 camoType)
	{
		return ApplyCamoInternal(FALSE, camoType);
	}

	UINT32 ApplySameCamo()
	{
		return ApplyCamoInternal(TRUE, -1);
	}

	void HotkeyRestockSelectedMercs()
	{
		UINT32 changed = RestockAmmoFromSector();
		ReportResult(changed, SLD_RESTOCK_DONE, SLD_RESTOCK_NOTHING);
	}
}
