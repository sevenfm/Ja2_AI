// travnik: Auto-Restock + Camouflage feature.
// Applies to the mercs currently selected on the strategic screen. The engine
// pieces are reused where they fit: ApplyCammo() paints the camouflage, while the
// reload path mirrors ReloadGun()'s rules in FinalizeGunReload() rather than
// calling it (this file drives many guns/slots itself). This file owns only the
// selection iteration, source priority and persistence glue.
//
// Sources are searched in this priority order:
//   sector inventory pool -> vehicles parked in the merc's sector -> merc backpack -> merc pockets.

#include <vector>
#include <string>

#include "Feature/SquadLoadout/SquadLoadout.h"
#include "Feature/SquadLoadout/SquadLoadoutXml.h"
#include "Feature/SquadLoadout/SquadLoadoutPool.h"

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
#include "Campaign Types.h"
#include "Town Militia.h"
#include "GameSettings.h"
#include "message.h"
#include "Text.h"
#include "Debug.h"
#include "Soldier Control.h"
#include "Interface.h"
#include "faces.h"

// travnik: all access to the sector-inventory panel internals (pool globals,
// page/LBE bookkeeping, class filter and the build/persist/re-split engine
// calls) now goes through the SquadLoadoutPool adapter, so the domain logic
// below never names a panel global directly. See SquadLoadoutPool.h.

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

	// travnik: the worn load-bearing carriers (vest/thigh/backpack). These slots
	// hold the IC_LBEGEAR item itself; the LBE slot categories expand to the
	// carrier's POCKETS (see AddLBEPockets), so the carriers are scanned separately
	// for both condition and attachment upgrades.
	const INT8 lbeCarriers[] = { VESTPOCKPOS, LTHIGHPOCKPOS, RTHIGHPOCKPOS, CPACKPOCKPOS, BPACKPOCKPOS };
	const size_t lbeCarrierCount = sizeof(lbeCarriers) / sizeof(lbeCarriers[0]);

	// ---------------------------------------------------------------------
	// slot category expansion
	// ---------------------------------------------------------------------

	void AddSlot(std::vector<INT8>& slots, INT8 slot)
	{
		if (slot < 0 || slot >= NUM_INV_SLOTS)
			return;

		// travnik: avoid duplicates - LBE categories can overlap with the always-
		// scanned body/weapon slots, and the backpack action adds the backpack
		// pockets on top of the configured list.
		for (size_t i = 0; i < slots.size(); ++i)
		{
			if (slots[i] == slot)
				return;
		}

		slots.push_back(slot);
	}

	// travnik: append the actual pockets of a load-bearing carrier. VESTPOCKPOS..
	// BPACKPOCKPOS are the carrier slots themselves (they hold the IC_LBEGEAR
	// item), NOT pockets - the real pockets are the SMALLPOCK/MEDPOCK/BIGPOCK
	// slots returned by GetLBESlots(). Adding the carrier slot directly would
	// scan the LBE item (and, if enabled, feed it to the gear upgrade).
	void AddLBEPockets(std::vector<INT8>& slots, UINT32 carrierSlot)
	{
		std::vector<INT8> pockets;
		GetLBESlots(carrierSlot, pockets);
		for (size_t i = 0; i < pockets.size(); ++i)
			AddSlot(slots, pockets[i]);
	}

	void ExpandSlotCategory(INT32 category, std::vector<INT8>& slots)
	{
		switch (category)
		{
			case SquadLoadoutData::SLOT_CATEGORY_HAND:			AddSlot(slots, HANDPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_SECOND_HAND:	AddSlot(slots, SECONDHANDPOS); break;
			// travnik: LBE categories expand to the carrier's pockets, never to the
			// carrier slot itself.
			case SquadLoadoutData::SLOT_CATEGORY_VESTPOCK:		AddLBEPockets(slots, VESTPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_LTHIGH:		AddLBEPockets(slots, LTHIGHPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_RTHIGH:		AddLBEPockets(slots, RTHIGHPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_CPACK:			AddLBEPockets(slots, CPACKPOCKPOS); break;
			case SquadLoadoutData::SLOT_CATEGORY_BPACK:			AddLBEPockets(slots, BPACKPOCKPOS); break;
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

		// travnik: a merc riding inside a vehicle (a passenger or the driver) is
		// not standing in the sector and cannot be restocked in place; the doc
		// says such mercs are excluded. Their transport's inventory is still used
		// as a source for the OTHER selected mercs (see BuildSourceList).
		if (pSoldier->bAssignment == VEHICLE)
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
		g.x = SquadLoadoutPool::SectorX();
		g.y = SquadLoadoutPool::SectorY();
		g.z = SquadLoadoutPool::SectorZ();
	}

	void RestoreMapSectorGlobals(const MapSectorGlobals& g)
	{
		SquadLoadoutPool::SetSector(g.x, g.y, g.z);
	}

	// travnik: is a given sector a valid source (ours, no enemy, not in combat)?
	// Delegates to the engine so underground and unloaded sectors are handled the
	// same way the sector-inventory panel does:
	//   * SectorOursAndPeaceful() covers the loaded sector's combat state, the
	//     surface enemy control AND NumHostilesInSector() for every z (underground
	//     garrisons/creatures and mobile enemy groups on the surface).
	//   * CanPlayerUseSectorInventory() blocks the sector the given soldier is
	//     currently fighting in (including an open PreBattleInterface/AutoResolve).
	// Bounds are validated explicitly before the engine helpers (which assert).
	BOOLEAN SectorIsUsable(INT16 x, INT16 y, INT8 z, SOLDIERTYPE* pSoldier)
	{
		if (x < MINIMUM_VALID_X_COORDINATE || x > MAXIMUM_VALID_X_COORDINATE)
			return FALSE;
		if (y < MINIMUM_VALID_Y_COORDINATE || y > MAXIMUM_VALID_Y_COORDINATE)
			return FALSE;
		if (z < MINIMUM_VALID_Z_COORDINATE || z > MAXIMUM_VALID_Z_COORDINATE)
			return FALSE;

		if (!SectorOursAndPeaceful(x, y, z))
			return FALSE;

		// travnik: block the sector the soldier is fighting in (PBI/AutoResolve).
		if (pSoldier != NULL && !SquadLoadoutPool::CanPlayerUseSectorInventory(pSoldier))
			return FALSE;

		return TRUE;
	}

	// travnik: the pool accessors and usability rules now live in the
	// SquadLoadoutPool adapter; keep thin local aliases so the call sites below
	// read the same as before without naming a panel global.
	BOOLEAN PoolItemIsUsable(UINT32 index)
	{
		return SquadLoadoutPool::PoolItemIsUsable(index);
	}

	// travnik: when a read-only availability query uses the panel's live pool, the
	// items filtered out by the active class filter sit in pUnSeenItems. Instead of
	// re-merging the panel (which sorts it, marks it dirty and invalidates the query
	// cache via RefreshSeenAndUnseenPools), the query scans those items directly as
	// extra sources. This flag is set only for the duration of such a read-only query.
	BOOLEAN gScanUnseenAsSources = FALSE;

	// travnik: usability test for a filtered-out (unseen) panel item.
	BOOLEAN UnseenItemIsUsable(UINT32 index)
	{
		return SquadLoadoutPool::UnseenItemIsUsable(index);
	}

	// travnik: a single scan source - either a sector-pool stack (with its
	// WORLD_ITEM reachability flag) or a stack stored in a vehicle parked in the
	// merc's sector. Every restock/upgrade/camo scan iterates a list of these, so
	// a vehicle's inventory is an equal source to the sector's ground items.
	struct SourceItem
	{
		OBJECTTYPE* object;
		BOOLEAN     usable;
	};

	typedef std::vector<SourceItem> SourceList;

	// travnik: build the ordered scan sources for one merc: the sector inventory
	// pool first, then the inventory of every vehicle parked in the merc's
	// sector. Vehicles are matched with IsThisVehicleAccessibleToSoldier(), which
	// requires the vehicle to be in the same sector, not between sectors and
	// usable - so a vehicle the merc is merely riding in (passengers are excluded
	// from selection) is never used, but a vehicle parked next to the squad is.
	void BuildSourceList(SOLDIERTYPE* pSoldier, SourceList& sources)
	{
		for (UINT32 i = 0; i < SquadLoadoutPool::PoolCount(); ++i)
		{
			SourceItem item;
			item.object = &SquadLoadoutPool::PoolItem(i).object;
			item.usable = PoolItemIsUsable(i);
			sources.push_back(item);
		}

		// travnik: read-only live-pool query - also treat the panel's filtered-out
		// items (pUnSeenItems) as sources, so the whole sector is visible without
		// re-merging/re-sorting the panel.
		if (gScanUnseenAsSources)
		{
			for (UINT32 i = 0; i < SquadLoadoutPool::UnseenCount(); ++i)
			{
				SourceItem item;
				item.object = &SquadLoadoutPool::UnseenItem(i).object;
				item.usable = UnseenItemIsUsable(i);
				sources.push_back(item);
			}
		}

		if (pSoldier == NULL)
			return;

		for (INT32 v = 0; v < (INT32)ubNumberOfVehicles; ++v)
		{
			if (!IsThisVehicleAccessibleToSoldier(pSoldier, v))
				continue;

			SOLDIERTYPE* pVehicle = GetSoldierStructureForVehicle(v);
			if (pVehicle == NULL)
				continue;

			for (INT32 s = 0; s < (INT32)pVehicle->inv.size(); ++s)
			{
				if (!pVehicle->inv[s].exists())
					continue;

				SourceItem item;
				item.object = &pVehicle->inv[s];
				item.usable = TRUE;
				sources.push_back(item);
			}
		}
	}

	// travnik: find the first usable source stack holding ammo of the given
	// calibre/type. When fAnyType is TRUE any ammo of the same calibre is
	// accepted (a never-loaded gun may not know its exact ammo type). Empty
	// ammo stacks (no bullets left) are skipped.
	BOOLEAN FindPoolAmmoOfType(const SourceList& sources, UINT8 calibre, UINT8 ammoType, UINT32& sourceIndex, BOOLEAN fAnyType = FALSE)
	{
		for (UINT32 i = 0; i < sources.size(); ++i)
		{
			if (!sources[i].usable)
				continue;

			OBJECTTYPE& poolObj = *sources[i].object;
			UINT16 usItem = poolObj.usItem;
			if (!(Item[usItem].usItemClass & IC_AMMO))
				continue;

			UINT16 magIndex = Item[usItem].ubClassIndex;
			if (Magazine[magIndex].ubCalibre != calibre)
				continue;
			if (!fAnyType && Magazine[magIndex].ubAmmoType != ammoType)
				continue;

			// travnik: skip stacks that carry no bullets at all.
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

			sourceIndex = i;
			return TRUE;
		}

		return FALSE;
	}

	// travnik: find the best (highest objectStatus) sub-object of the given item
	// among the sources, strictly better than minStatus. Mirrors GearTemplate's use
	// of GetBetterObject_InventoryPool but without the WORLD_ITEM_REACHABLE dependency.
	BOOLEAN FindBetterPoolObject(const SourceList& sources, UINT16 usItem, INT16 minStatus, UINT32& sourceIndex, UINT8& subIndex)
	{
		INT16 bestStatus = minStatus;
		BOOLEAN fFound = FALSE;

		for (UINT32 i = 0; i < sources.size(); ++i)
		{
			if (!sources[i].usable)
				continue;
			OBJECTTYPE& poolObj = *sources[i].object;
			if (poolObj.usItem != usItem)
				continue;

			for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
			{
				if (poolObj[k]->data.objectStatus > bestStatus)
				{
					bestStatus = poolObj[k]->data.objectStatus;
					sourceIndex = i;
					subIndex = (UINT8)k;
					fFound = TRUE;
				}
			}
		}

		return fFound;
	}

	// travnik: single "quality" score for an object instance - its condition only.
	// Attachments are deliberately NOT counted here: they belong to the owner and
	// are never moved by the condition upgrade (a richer attachment set is handled
	// separately by UpgradeCarriedAttachmentsFromPool). Counting them made a bare
	// 100% sector weapon beat a 99% weapon the merc had loaded with expensive
	// attachments.
	INT32 InstanceScore(const StackedObjectData* pSub)
	{
		return (INT32)pSub->data.objectStatus;
	}

	// travnik: exchange only the safe scalar state fields between two object
	// instances, mirroring GearTemplate's condition upgrade. This deliberately
	// does NOT touch the attachment list, the per-instance data union (gun ammo,
	// LBE node, money, ...), ubImprintID or bTrap - so installed attachments stay
	// with their owner, loaded ammo is preserved, another merc's imprint is not
	// stolen and a booby-trap is not transferred.
	void SwapObjectConditionState(StackedObjectData* a, StackedObjectData* b)
	{
		std::swap(a->data.objectStatus, b->data.objectStatus);
		std::swap(a->data.fUsed, b->data.fUsed);
		std::swap(a->data.bTemperature, b->data.bTemperature);
		std::swap(a->data.ubDirection, b->data.ubDirection);
		std::swap(a->data.ubWireNetworkFlag, b->data.ubWireNetworkFlag);
		std::swap(a->data.bDefuseFrequency, b->data.bDefuseFrequency);
		std::swap(a->data.sRepairThreshold, b->data.sRepairThreshold);
		std::swap(a->data.sObjectFlag, b->data.sObjectFlag);
	}

	// travnik: find the best same-item instance among the sources that scores
	// strictly higher than the carried one. No WORLD_ITEM_REACHABLE dependency.
	BOOLEAN FindBestUpgradeInstance(const SourceList& sources, UINT16 usItem, const StackedObjectData* pCurrent, UINT32& sourceIndex, UINT8& subIndex)
	{
		const INT32 currentScore = InstanceScore(pCurrent);
		INT32 bestScore = currentScore;
		BOOLEAN fFound = FALSE;

		for (UINT32 i = 0; i < sources.size(); ++i)
		{
			if (!sources[i].usable)
				continue;

			OBJECTTYPE& poolObj = *sources[i].object;
			if (poolObj.usItem != usItem)
				continue;

			for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
			{
				const INT32 score = InstanceScore(poolObj[k]);
				if (score > bestScore)
				{
					bestScore = score;
					sourceIndex = i;
					subIndex = (UINT8)k;
					fFound = TRUE;
				}
			}
		}

		return fFound;
	}

	// travnik: find the first usable source stack holding the exact item, returning
	// its source index and the sub-object index inside it.
	BOOLEAN FindPoolItemOfType(const SourceList& sources, UINT16 usItem, UINT32& sourceIndex, UINT8& subIndex)
	{
		for (UINT32 i = 0; i < sources.size(); ++i)
		{
			if (!sources[i].usable)
				continue;

			OBJECTTYPE& poolObj = *sources[i].object;
			if (poolObj.usItem != usItem || poolObj.ubNumberOfObjects < 1)
				continue;

			sourceIndex = i;
			subIndex = 0;
			return TRUE;
		}

		return FALSE;
	}

	// ---------------------------------------------------------------------
	// ammo drawing
	// ---------------------------------------------------------------------

	// travnik: move up to 'needed' bullets of the given calibre/type from the pool
	// into the caller. When fAllowAnyType is TRUE and no ammo of the exact type is
	// available, any ammo of the same calibre is used (only safe for a completely
	// empty gun, whose true type is unknown). The type/item actually drawn is
	// reported through pOutAmmoType / pOutAmmoItem. Returns the number of bullets
	// actually moved.
	UINT16 TakeAmmoFromPool(const SourceList& sources, UINT8 calibre, UINT8 ammoType, UINT16 needed, BOOLEAN fAllowAnyType = FALSE, UINT8* pOutAmmoType = NULL, UINT16* pOutAmmoItem = NULL)
	{
		UINT16 moved = 0;

		// travnik: search the exact ammo type first; fall back to any ammo of the
		// same calibre ONLY if the exact pass drew nothing. Once the fallback has
		// committed to a concrete type (the first stack it draws from), it pins
		// that type and stops - so a single magazine is never filled with a mix of
		// FMJ/AP/HP (which silently transmuted the rounds already taken).
		for (INT32 pass = 0; pass < (fAllowAnyType ? 2 : 1) && needed > 0; ++pass)
		{
			// travnik: never enter the fallback pass once the exact pass already
			// drew rounds - mixing types into one magazine is not allowed.
			if (pass == 1 && moved > 0)
				break;

			BOOLEAN fAnyType = (pass == 1) ? TRUE : FALSE;
			UINT8 searchType = ammoType;

			while (needed > 0)
			{
				UINT32 sourceIndex = 0;
				if (!FindPoolAmmoOfType(sources, calibre, searchType, sourceIndex, fAnyType))
					break;

				OBJECTTYPE& poolObj = *sources[sourceIndex].object;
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

					const UINT8 drawnType = Magazine[Item[poolObj.usItem].ubClassIndex].ubAmmoType;

					// travnik: report the ammo type/item actually drawn (may differ
					// from the requested type on the fallback pass).
					if (pOutAmmoType != NULL)
						*pOutAmmoType = drawnType;
					if (pOutAmmoItem != NULL)
						*pOutAmmoItem = poolObj.usItem;

					// travnik: on the fallback pass, pin the first drawn type so the
					// remainder of the magazine is filled with the SAME type only.
					if (fAnyType)
					{
						searchType = drawnType;
						fAnyType = FALSE;
					}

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

	// travnik: pick a real magazine (ubMagType < AMMO_BOX) of the given calibre /
	// ammo type / capacity for a gun's usGunAmmoItem, mirroring the box-unpacking
	// search in Tactical/Items.cpp. Returns NOTHING when none is found. This keeps
	// a bulk ammo box/crate id out of usGunAmmoItem - otherwise emptying the gun
	// later would CreateAmmo() a whole box into the merc's hands.
	UINT16 FindGunMagazineItem(UINT8 calibre, UINT16 magSize, UINT8 ammoType)
	{
		UINT16 usNewAmmoItem = FindReplacementMagazine(calibre, magSize, ammoType);
		if (usNewAmmoItem != NOTHING)
			return usNewAmmoItem;

		// travnik: fallback - the closest non-box magazine of the same calibre and
		// ammo type (exact capacity preferred, then nearest bigger, then nearest).
		// usLoop is UINT32 to match gMAXITEMS_READ (avoids bugprone-too-small-loop-variable);
		// the id stored in best is still a UINT16 item index.
		UINT16 best = NOTHING;
		UINT16 bestDiff = 0xFFFF;
		for (UINT32 usLoop = 1; usLoop < gMAXITEMS_READ; ++usLoop)
		{
			if (!(Item[usLoop].usItemClass & IC_AMMO))
				continue;

			const MAGTYPE& mag = Magazine[Item[usLoop].ubClassIndex];
			if (mag.ubMagType >= AMMO_BOX || mag.ubMagSize == 0)
				continue;
			if (mag.ubCalibre != calibre || mag.ubAmmoType != ammoType)
				continue;

			const UINT16 diff = (mag.ubMagSize >= magSize) ? (mag.ubMagSize - magSize) : (magSize - mag.ubMagSize);
			if (diff < bestDiff)
			{
				bestDiff = diff;
				best = (UINT16)usLoop;
				if (diff == 0)
					break;
			}
		}

		return best;
	}

	// ---------------------------------------------------------------------
	// shared reload/magazine rules
	// ---------------------------------------------------------------------
	// travnik: the mutating reload paths and the read-only availability probes
	// (MercCanReloadCarriedGuns / MercCanRefillCarriedMagazines / ...) must agree
	// exactly - if they drift, a button is greyed out while the action would still
	// change something, or vice versa. The eligibility rules therefore live in
	// these small helpers, used by BOTH sides, so a new rule (ammo type, magazine
	// type, stack limit, ...) is written once.

	// travnik: TRUE for a real magazine-fed gun. Launchers, cannons and
	// single-shot rocket launchers load through AttachObject() (the round lives in
	// an attachment), so the ubGunShotsLeft path must never touch them. Mirrors
	// ReloadGun()'s gun/launcher split.
	BOOLEAN IsMagazineFedGun(UINT16 usItem)
	{
		if (usItem == NOTHING || usItem >= MAXITEMS)
			return FALSE;

		return (BOOLEAN)((Item[usItem].usItemClass & IC_GUN) &&
			!Item[usItem].cannon && !Item[usItem].singleshotrocketlauncher);
	}

	// travnik: TRUE for a real magazine (not a bulk ammo box/crate and not loose
	// bullets). Only magazines are reload targets and only they may be topped up
	// or built; bulk ammo is a SOURCE. A bulk box in a scanned pocket must never
	// be "filled" (doing so drained/removed magazines from the loadout).
	BOOLEAN IsRealMagazine(UINT16 usItem)
	{
		if (usItem == NOTHING || usItem >= MAXITEMS)
			return FALSE;
		if (!(Item[usItem].usItemClass & IC_AMMO))
			return FALSE;

		return (BOOLEAN)(Magazine[Item[usItem].ubClassIndex].ubMagType < AMMO_BOX);
	}

	// travnik: rounds still missing from one magazine sub-object (0 when full).
	// Guards against unsigned underflow for modded/extended mags that hold more
	// rounds than their nominal size.
	UINT16 MagazineRoundsShort(UINT16 magSize, UINT16 shotsLeft)
	{
		return (shotsLeft >= magSize) ? 0 : (UINT16)(magSize - shotsLeft);
	}

	// travnik: the per-gun data a reload needs once the gun is known to be
	// reloadable. Produced by GetGunReloadInfo() and consumed identically by the
	// mutating reload and the read-only probe.
	struct GunReloadInfo
	{
		UINT16	magSize;
		UINT16	have;
		UINT8	calibre;
		UINT8	ammoType;
		BOOLEAN	fGunEmpty;
	};

	// travnik: shared eligibility + ammo-type resolution for reloading one
	// magazine-fed gun. Returns FALSE when the gun is not reloadable (not a
	// magazine-fed gun, jammed, or already full). A gun that already has rounds or
	// a recorded ammo item keeps its exact type; a completely empty gun may take
	// any type of the same calibre (the type actually drawn is recorded by the
	// caller, no DefaultMagazine() substitution).
	BOOLEAN GetGunReloadInfo(OBJECTTYPE* pGun, GunReloadInfo& info)
	{
		if (!pGun->exists())
			return FALSE;
		if (!IsMagazineFedGun(pGun->usItem))
			return FALSE;

		// travnik: a jammed gun (bGunAmmoStatus < 0) must be unjammed first; the
		// engine's UI path refuses to reload one, so auto-restock skips it too.
		if ((*pGun)[0]->data.gun.bGunAmmoStatus < 0)
			return FALSE;

		const UINT16 magSize = GetMagSize(pGun);
		const UINT16 have = (*pGun)[0]->data.gun.ubGunShotsLeft;
		if (magSize == 0 || have >= magSize)
			return FALSE;

		info.magSize = magSize;
		info.have = have;
		info.calibre = Weapon[pGun->usItem].ubCalibre;
		info.fGunEmpty = (have == 0) ? TRUE : FALSE;

		const UINT16 ammoItem = (*pGun)[0]->data.gun.usGunAmmoItem;
		if (ammoItem != NOTHING && (Item[ammoItem].usItemClass & IC_AMMO))
			info.ammoType = Magazine[Item[ammoItem].ubClassIndex].ubAmmoType;
		else
			info.ammoType = (*pGun)[0]->data.gun.ubGunAmmoType;

		return TRUE;
	}

	// travnik: shared eligibility + calibre/type resolution for topping up one
	// loose magazine carried in the given slot. Returns FALSE when the object is
	// not a real magazine (never a bulk box/crate) or its nominal size is zero.
	// On success `info` carries the magazine's item, size, calibre, ammo type and
	// slot, so the mutating refill paths and the read-only probe
	// (MercCanRefillCarriedMagazines) resolve the same values in one place.
	struct MagazineRefillInfo
	{
		OBJECTTYPE*	pObj;
		UINT16		magSize;
		UINT8		calibre;
		UINT8		ammoType;
		INT8		slot;
		UINT8		slotLimit;	// travnik: only set by TryGetBulkBuildNeed()
	};

	BOOLEAN TryGetMagazineRefillNeed(SOLDIERTYPE* pSoldier, INT8 slot, MagazineRefillInfo& info)
	{
		if (!pSoldier->inv[slot].exists())
			return FALSE;

		OBJECTTYPE* pObj = &pSoldier->inv[slot];
		if (!IsRealMagazine(pObj->usItem))
			return FALSE;

		const UINT16 usMagIndex = Item[pObj->usItem].ubClassIndex;
		const UINT16 magSize = Magazine[usMagIndex].ubMagSize;
		if (magSize == 0)
			return FALSE;

		info.pObj = pObj;
		info.magSize = magSize;
		info.calibre = Magazine[usMagIndex].ubCalibre;
		info.ammoType = Magazine[usMagIndex].ubAmmoType;
		info.slot = slot;
		return TRUE;
	}

	// travnik: finalize a magazine-fed gun reload, mirroring ReloadGun()
	// (Tactical/Items.cpp): record the fitting magazine for the gun's actual
	// capacity, set the chamber/reload state and restore the ammo status so
	// jamming works again. fGunEmpty marks a gun that had no rounds before.
	void FinalizeGunReload(OBJECTTYPE* pGun, UINT8 calibre, UINT16 magSize, BOOLEAN fGunEmpty, UINT8 takenType, UINT16 take)
	{
		(*pGun)[0]->data.gun.ubGunShotsLeft += take;
		(*pGun)[0]->data.gun.ubGunAmmoType = takenType;

		// travnik: pick the magazine that matches the gun's actual capacity (an
		// extended magazine / drum must not be recorded as a standard magazine).
		UINT16 usNewAmmoItem = FindGunMagazineItem(calibre, magSize, takenType);
		if (usNewAmmoItem == NOTHING)
		{
			// travnik: never record a bulk ammo box/crate (or any non-magazine) id
			// in usGunAmmoItem - emptying such a gun would spawn a whole box. Fall
			// back to the previously recorded valid magazine, then to the weapon's
			// default magazine.
			UINT16 prev = (*pGun)[0]->data.gun.usGunAmmoItem;
			if (prev != NOTHING && (Item[prev].usItemClass & IC_AMMO) &&
				Magazine[Item[prev].ubClassIndex].ubMagType < AMMO_BOX)
			{
				usNewAmmoItem = prev;
			}
			else
			{
				usNewAmmoItem = DefaultMagazine(pGun->usItem);
			}
		}
		if (usNewAmmoItem != NOTHING && (Item[usNewAmmoItem].usItemClass & IC_AMMO))
			(*pGun)[0]->data.gun.usGunAmmoItem = usNewAmmoItem;

		// travnik: an empty manually-chambered gun needs re-chambering; otherwise
		// mark a round as chambered (same rule as ReloadGun).
		if (fGunEmpty && Weapon[pGun->usItem].APsToReloadManually > 0)
		{
			(*pGun)[0]->data.gun.ubGunState |= GS_WEAPON_BEING_RELOADED;
			(*pGun)[0]->data.gun.ubGunState &= ~GS_CARTRIDGE_IN_CHAMBER;
		}
		else
		{
			(*pGun)[0]->data.gun.ubGunState &= ~GS_WEAPON_BEING_RELOADED;
			(*pGun)[0]->data.gun.ubGunState |= GS_CARTRIDGE_IN_CHAMBER;
		}

		// travnik: a non-jammed gun is back to full ammo status. This re-enables
		// the jamming algorithm (Weapons.cpp: bGunAmmoStatus > 0). A jammed gun
		// (status < 0) stays jammed, exactly like ReloadGun().
		if ((*pGun)[0]->data.gun.bGunAmmoStatus >= 0)
			(*pGun)[0]->data.gun.bGunAmmoStatus = 100;
	}

	// travnik: reload a gun in the given slot from the sector/vehicle sources.
	void ReloadWeaponFromPool(SOLDIERTYPE* pSoldier, const SourceList& sources, INT8 slot, UINT16& bulletsMoved)
	{
		// travnik: reload the gun actually held in this slot. Using the slot object
		// directly (instead of GetUsedWeapon) avoids the mode-dependent
		// underbarrel/GL substitution, which could leave the real gun in the second
		// hand unloaded. GetGunReloadInfo() applies the shared reloadability rules
		// (magazine-fed gun, not jammed, not full).
		OBJECTTYPE* pGun = &pSoldier->inv[slot];
		GunReloadInfo info;
		if (!GetGunReloadInfo(pGun, info))
			return;

		UINT8 takenType = info.ammoType;
		UINT16 take = TakeAmmoFromPool(sources, info.calibre, info.ammoType,
			(UINT16)(info.magSize - info.have), info.fGunEmpty, &takenType, NULL);
		if (take > 0)
		{
			FinalizeGunReload(pGun, info.calibre, info.magSize, info.fGunEmpty, takenType, take);
			bulletsMoved += take;
		}
	}

	// travnik: reload every carried gun in the scanned slots (hands, pockets and
	// holsters), not just the two hands. Returns the number of guns topped up.
	UINT16 ReloadCarriedWeaponsFromPool(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots, UINT16& bulletsMoved)
	{
		UINT16 guns = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;
			// travnik: only real magazine-fed guns (see IsMagazineFedGun).
			if (!IsMagazineFedGun(pSoldier->inv[slot].usItem))
				continue;

			UINT16 before = bulletsMoved;
			ReloadWeaponFromPool(pSoldier, sources, slot, bulletsMoved);
			if (bulletsMoved > before)
				++guns;
		}

		return guns;
	}

	// travnik: top off loose magazines carried in the scanned slots.
	UINT16 RefillCarriedMagazinesFromPool(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		UINT16 moved = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];

			// travnik: shared "real magazine" rule + calibre/type resolution (never
			// a bulk box/crate; a box in a scanned pocket must not be "filled").
			MagazineRefillInfo info;
			if (!TryGetMagazineRefillNeed(pSoldier, slot, info))
				continue;

			OBJECTTYPE* pObj = info.pObj;

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				UINT16 needed = MagazineRoundsShort(info.magSize, (*pObj)[i]->data.ubShotsLeft);
				if (needed == 0)
					continue;

				UINT16 take = TakeAmmoFromPool(sources, info.calibre, info.ammoType, needed);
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
	// item among the sector/vehicle sources, mirroring the gear-template behaviour.
	UINT16 RefillCarriedKitsFromPool(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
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

			// travnik: find the best matching reachable source item directly.
			INT16 bestStatus = 0;
			UINT32 bestIndex = 0;
			BOOLEAN fFound = FALSE;

			for (UINT32 i = 0; i < sources.size(); ++i)
			{
				if (!sources[i].usable)
					continue;
				OBJECTTYPE& poolObj = *sources[i].object;
				if (poolObj.usItem != pObj->usItem)
					continue;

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
				// travnik: only count as refilled when the carried kit's total
				// condition actually increased. A matching kit merely EXISTING in the
				// sector must not report a false "refilled" when the merc's kit is
				// already at full condition.
				INT32 before = 0;
				for (INT32 k = 0; k < pObj->ubNumberOfObjects; ++k)
					before += (*pObj)[k]->data.objectStatus;

				DistributeStatus(sources[bestIndex].object, pObj, 100);

				INT32 after = 0;
				for (INT32 k = 0; k < pObj->ubNumberOfObjects; ++k)
					after += (*pObj)[k]->data.objectStatus;

				if (after > before)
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

	// travnik: shared eligibility + calibre/type resolution for BUILDING a new
	// magazine in one carried pocket from bulk sector ammo. Returns FALSE unless
	// the slot holds a real, refillable magazine that is not already at the pocket
	// slot limit. On success `info` carries the same fields as a refill need plus
	// the pocket slot limit.
	BOOLEAN TryGetBulkBuildNeed(SOLDIERTYPE* pSoldier, INT8 slot, MagazineRefillInfo& info)
	{
		if (slot == HANDPOS || slot == SECONDHANDPOS)
			return FALSE;
		if (!pSoldier->inv[slot].exists())
			return FALSE;

		OBJECTTYPE* pObj = &pSoldier->inv[slot];
		if (!ItemIsRefillable(pObj->usItem))
			return FALSE;
		if (!(Item[pObj->usItem].usItemClass & IC_AMMO))
			return FALSE;

		const UINT16 magIndex = Item[pObj->usItem].ubClassIndex;
		// travnik: the pocket must hold a real magazine - only then does creating
		// "another magazine" make sense (not a box or loose bullets).
		if (Magazine[magIndex].ubMagType != AMMO_MAGAZINE)
			return FALSE;

		const UINT16 magSize = Magazine[magIndex].ubMagSize;
		if (magSize == 0)
			return FALSE;

		info.pObj = pObj;
		info.magSize = magSize;
		info.calibre = Magazine[magIndex].ubCalibre;
		info.ammoType = Magazine[magIndex].ubAmmoType;
		info.slot = slot;
		info.slotLimit = ItemSlotLimit(pObj, slot, pSoldier);
		return TRUE;
	}

	// travnik: take one instance of the exact item out of the sources into pOut.
	// Reports the origin stack so a failed merge can put the object straight back
	// into the same slot it came from, instead of going through
	// AutoPlaceObjectInInventoryStash(), which would lose the WORLD_ITEM metadata
	// for mercs in an unloaded sector or a vehicle (sGridNo 0/NOWHERE) and could
	// even trigger ResizeInventoryList(). Returns TRUE when an object moved.
	BOOLEAN TakePoolObjectOfType(const SourceList& sources, UINT16 usItem, OBJECTTYPE* pOut, OBJECTTYPE*& originOut)
	{
		for (UINT32 i = 0; i < sources.size(); ++i)
		{
			if (!sources[i].usable)
				continue;

			OBJECTTYPE& poolObj = *sources[i].object;
			if (poolObj.usItem != usItem || poolObj.ubNumberOfObjects < 1)
				continue;

			poolObj.RemoveObjectAtIndex(0, pOut);
			if (pOut->exists() == true)
			{
				originOut = &poolObj;
				return TRUE;
			}
		}

		return FALSE;
	}

	// travnik: top up EXISTING carried stacks only. For every scanned pocket
	// holding an enabled-category item, take one more of the SAME item out of the
	// sector/vehicle sources and stack it on until the slot limit is reached (so a
	// merc carrying one magazine gets a second matching one). Empty pockets are
	// left untouched. Anything that does not fit is returned to its origin stack.
	// Returns the number of objects added.
	UINT16 FillScannedPocketsFromPool(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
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
				OBJECTTYPE* origin = NULL;
				if (!TakePoolObjectOfType(sources, pObj->usItem, &taken, origin))
					break;

				pObj->AddObjectsToStack(taken, ALL_OBJECTS, pSoldier, slot);
				if (taken.exists())
				{
					// travnik: could not fully merge - put it straight back into the
					// same source stack it came from, keeping its original sGridNo/
					// ubLevel/usFlags. Going through AutoPlaceObjectInInventoryStash()
					// would lose the metadata for a merc in an unloaded sector or a
					// vehicle (sGridNo 0/NOWHERE) and could resize the pool.
					origin->AddObjectsToStack(taken);
					break;
				}

				++placed;
			}
		}

		return placed;
	}

	// travnik: find the first source stack of BULK ammunition (a box or crate,
	// i.e. not a magazine and not loose bullets) of the given calibre/ammo type
	// that holds at least `needed` rounds in one sub-object. Used to build brand
	// new full magazines out of a sector ammo box (mirrors the engine's
	// box-unpacking in Tactical/Items.cpp).
	BOOLEAN FindPoolBulkAmmoOfType(const SourceList& sources, UINT8 calibre, UINT8 ammoType, UINT16 needed, UINT32& sourceIndex, UINT8& subIndex)
	{
		for (UINT32 i = 0; i < sources.size(); ++i)
		{
			if (!sources[i].usable)
				continue;

			OBJECTTYPE& poolObj = *sources[i].object;
			UINT16 usItem = poolObj.usItem;
			if (!(Item[usItem].usItemClass & IC_AMMO))
				continue;

			UINT16 magIndex = Item[usItem].ubClassIndex;
			if (Magazine[magIndex].ubMagType < AMMO_BOX)
				continue;	// travnik: only bulk ammo (box/crate), never a magazine
			if (Magazine[magIndex].ubCalibre != calibre)
				continue;
			if (Magazine[magIndex].ubAmmoType != ammoType)
				continue;

			for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
			{
				if (poolObj[k]->data.ubShotsLeft >= needed)
				{
					sourceIndex = i;
					subIndex = (UINT8)k;
					return TRUE;
				}
			}
		}

		return FALSE;
	}

	// travnik: build NEW full magazines in a pocket from BULK ammunition
	// (ammo boxes/crates) lying in the sector/vehicle. Unlike
	// FillScannedPocketsFromPool (which only copies an identical magazine), this
	// converts loose box rounds into a fresh magazine of the SAME item the merc
	// already carries - so a pocket that can hold more magazines is topped up
	// even when the sector only has a box. Empty pockets are left untouched and
	// the ammo type is never substituted. Returns the number of magazines added.
	UINT16 FillPocketsFromBulkAmmo(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		UINT16 placed = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];

			// travnik: shared "real magazine in a pocket with room" rule + calibre/
			// type resolution (a box/loose bullets are never build targets).
			MagazineRefillInfo info;
			if (!TryGetBulkBuildNeed(pSoldier, slot, info))
				continue;

			OBJECTTYPE* pObj = info.pObj;

			while (pObj->ubNumberOfObjects < info.slotLimit)
			{
				UINT32 sourceIndex = 0;
				UINT8 subIndex = 0;
				if (!FindPoolBulkAmmoOfType(sources, info.calibre, info.ammoType, info.magSize, sourceIndex, subIndex))
					break;

				OBJECTTYPE newMag;
				if (!CreateAmmo(pObj->usItem, &newMag, info.magSize))
					break;

				OBJECTTYPE* pBulk = sources[sourceIndex].object;
				(*pBulk)[subIndex]->data.ubShotsLeft -= info.magSize;

				pObj->AddObjectsToStack(newMag, ALL_OBJECTS, pSoldier, slot);
				if (newMag.exists())
				{
					// travnik: could not place the new magazine - return its
					// rounds to the bulk stack and stop.
					(*pBulk)[subIndex]->data.ubShotsLeft += info.magSize;
					break;
				}

				// travnik: drop the emptied bulk sub-object (a spent box).
				if ((*pBulk)[subIndex]->data.ubShotsLeft == 0)
					pBulk->RemoveObjectAtIndex(subIndex);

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
				UINT16 needed = MagazineRoundsShort(magSize, (*pObj)[i]->data.ubShotsLeft);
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
		const INT16 snow = Item[usItem].snowCamobonus;

		if (jungle <= 0 && urban <= 0 && desert <= 0 && snow <= 0)
			return -1;

		// travnik: mirror ApplyCammo()'s priority exactly (jungle -> urban -> desert
		// -> snow, each with ">=" comparisons). A predominantly SNOW kit returns -1:
		// the mod has no snow sub-menu entry, so such a kit must not be reported as
		// urban/desert (ApplyCammo would still apply the snow camo).
		if (jungle >= urban && jungle >= desert && jungle >= snow)	return CAMO_TYPE_JUNGLE;
		if (urban >= jungle && urban >= desert && urban >= snow)	return CAMO_TYPE_URBAN;
		if (desert >= jungle && desert >= urban && desert >= snow)	return CAMO_TYPE_DESERT;

		return -1;	// snow-predominant kit - no usable (non-snow) type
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

	// travnik: TRUE when the camo kit still holds usable points. A kit with
	// objectStatus == 0 (TotalPoints == 0) cannot be applied - ApplyCammo() returns
	// FALSE for it - so FindCamoKitOfType() must skip such a kit and keep looking
	// for a working one instead of reporting "available" while failing to apply.
	BOOLEAN CamoKitHasPoints(OBJECTTYPE* pObj)
	{
		return (TotalPoints(pObj) > 0) ? TRUE : FALSE;
	}

	// travnik: find a camo kit of the requested type, searching sector -> vehicles
	// parked in the merc's sector -> merc inventory (backpack and pockets).
	OBJECTTYPE* FindCamoKitOfType(SOLDIERTYPE* pSoldier, INT32 camoType)
	{
		// 1) sector inventory pool
		for (UINT32 i = 0; i < SquadLoadoutPool::PoolCount(); ++i)
		{
			OBJECTTYPE& poolObj = SquadLoadoutPool::PoolItem(i).object;
			if (PoolItemIsUsable(i) && CamoKitType(poolObj.usItem) == camoType &&
				CamoKitHasPoints(&poolObj))
				return &poolObj;
		}

		// 1b) filtered-out panel items (read-only live-pool query only)
		if (gScanUnseenAsSources)
		{
			for (UINT32 i = 0; i < SquadLoadoutPool::UnseenCount(); ++i)
			{
				OBJECTTYPE& unseenObj = SquadLoadoutPool::UnseenItem(i).object;
				if (UnseenItemIsUsable(i) && CamoKitType(unseenObj.usItem) == camoType &&
					CamoKitHasPoints(&unseenObj))
					return &unseenObj;
			}
		}

		// 2) vehicles parked in the merc's sector
		for (INT32 v = 0; v < (INT32)ubNumberOfVehicles; ++v)
		{
			if (!IsThisVehicleAccessibleToSoldier(pSoldier, v))
				continue;

			SOLDIERTYPE* pVehicle = GetSoldierStructureForVehicle(v);
			if (pVehicle == NULL)
				continue;

			for (INT32 s = 0; s < (INT32)pVehicle->inv.size(); ++s)
			{
				if (pVehicle->inv[s].exists() && CamoKitType(pVehicle->inv[s].usItem) == camoType &&
					CamoKitHasPoints(&pVehicle->inv[s]))
					return &pVehicle->inv[s];
			}
		}

		// 3) the merc's own inventory
		for (INT32 s = 0; s < (INT32)pSoldier->inv.size(); ++s)
		{
			if (pSoldier->inv[s].exists() && CamoKitType(pSoldier->inv[s].usItem) == camoType &&
				CamoKitHasPoints(&pSoldier->inv[s]))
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
	// ammo (boxes/crates/magazines) into the caller. When fAllowAnyType is TRUE and
	// no exact ammo type is available, any ammo of the same calibre is used (only
	// safe for a completely empty gun, whose true type is unknown). The type/item
	// actually drawn is reported through pOutAmmoType / pOutAmmoItem. pExclude (the
	// target object) is skipped so a magazine never feeds itself.
	UINT16 TakeAmmoFromCarried(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots, UINT8 calibre, UINT8 ammoType, UINT16 needed, OBJECTTYPE* pExclude, BOOLEAN fAllowAnyType = FALSE, UINT8* pOutAmmoType = NULL, UINT16* pOutAmmoItem = NULL, BOOLEAN fBulkOnly = FALSE)
	{
		UINT16 moved = 0;

		// travnik: search the exact ammo type first; fall back to any ammo of the
		// same calibre ONLY if the exact pass drew nothing. Once the fallback has
		// committed to a concrete type (the first stack it draws from), it pins
		// that type and stops - so a single magazine is never filled with a mix of
		// FMJ/AP/HP (which silently transmuted the rounds already taken).
		for (INT32 pass = 0; pass < (fAllowAnyType ? 2 : 1) && needed > 0; ++pass)
		{
			// travnik: never enter the fallback pass once the exact pass already
			// drew rounds - mixing types into one magazine is not allowed.
			if (pass == 1 && moved > 0)
				break;

			BOOLEAN fAnyType = (pass == 1) ? TRUE : FALSE;
			UINT8 searchType = ammoType;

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
				// travnik: when fBulkOnly is set, only draw from bulk ammunition
				// (ammo boxes/crates), never from magazines or loose bullets - a
				// magazine must not be cannibalised to fill another one (that
				// caused magazines to be drained/removed and bullets to ping-pong
				// between partial magazines). Consolidation of partial magazines
				// is done separately by MergeCarriedAmmo().
				if (fBulkOnly && Magazine[magIndex].ubMagType < AMMO_BOX)
					continue;
				if (Magazine[magIndex].ubCalibre != calibre)
					continue;
				if (!fAnyType && Magazine[magIndex].ubAmmoType != searchType)
					continue;

				for (INT32 i = pObj->ubNumberOfObjects - 1; i >= 0 && needed > 0; --i)
				{
					UINT16 take = min(needed, (UINT16)(*pObj)[i]->data.ubShotsLeft);
					if (take == 0)
						continue;

					(*pObj)[i]->data.ubShotsLeft -= take;
					needed -= take;
					moved += take;

					const UINT8 drawnType = Magazine[magIndex].ubAmmoType;

					// travnik: report the ammo type/item actually drawn (may differ
					// from the requested type on the fallback pass).
					if (pOutAmmoType != NULL)
						*pOutAmmoType = drawnType;
					if (pOutAmmoItem != NULL)
						*pOutAmmoItem = pObj->usItem;

					// travnik: on the fallback pass, pin the first drawn type so the
					// remainder of the magazine is filled with the SAME type only.
					if (fAnyType)
					{
						searchType = drawnType;
						fAnyType = FALSE;
					}

					if ((*pObj)[i]->data.ubShotsLeft == 0)
						pObj->RemoveObjectAtIndex(i);
				}
			}
		}

		return moved;
	}

	void ReloadWeaponFromCarriedAmmo(SOLDIERTYPE* pSoldier, INT8 slot, const std::vector<INT8>& slots, UINT16& bulletsMoved)
	{
		// travnik: reload the gun actually held in this slot (see ReloadWeaponFromPool).
		// GetGunReloadInfo() applies the shared reloadability rules (magazine-fed
		// gun, not jammed, not full) and resolves the ammo type to draw.
		OBJECTTYPE* pGun = &pSoldier->inv[slot];
		GunReloadInfo info;
		if (!GetGunReloadInfo(pGun, info))
			return;

		UINT8 takenType = info.ammoType;
		UINT16 take = TakeAmmoFromCarried(pSoldier, slots, info.calibre, info.ammoType,
			(UINT16)(info.magSize - info.have), pGun, info.fGunEmpty, &takenType, NULL);
		if (take > 0)
		{
			FinalizeGunReload(pGun, info.calibre, info.magSize, info.fGunEmpty, takenType, take);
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
			// travnik: only real magazine-fed guns (see IsMagazineFedGun).
			if (!IsMagazineFedGun(pSoldier->inv[slot].usItem))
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

			// travnik: shared "real magazine" rule + calibre/type resolution (never
			// a bulk box/crate; a box in a scanned pocket must not be "filled").
			MagazineRefillInfo info;
			if (!TryGetMagazineRefillNeed(pSoldier, slot, info))
				continue;

			OBJECTTYPE* pObj = info.pObj;

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				UINT16 needed = MagazineRoundsShort(info.magSize, (*pObj)[i]->data.ubShotsLeft);
				if (needed == 0)
					continue;

				// travnik: draw only from bulk ammo (boxes/crates), never from other
				// magazines - otherwise a magazine is cannibalised to fill another,
				// and bullets ping-pong between partial magazines while being
				// reported as progress.
				UINT16 take = TakeAmmoFromCarried(pSoldier, slots, info.calibre, info.ammoType, needed, pObj, FALSE, NULL, NULL, TRUE);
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

		SourceList sources;
		BuildSourceList(pSoldier, sources);

		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_RELOAD))
		{
			// travnik: reload every carried gun (hands, pockets, holsters).
			ReloadCarriedWeaponsFromPool(pSoldier, sources, slots, bullets);
		}

		bullets += RefillCarriedMagazinesFromPool(pSoldier, sources, slots);
		// travnik: consolidate partial magazines into full ones.
		bullets += MergeCarriedAmmo(pSoldier, slots);

		return (bullets > 0) ? TRUE : FALSE;
	}

	// travnik: upgrade the condition of a single carried/worn gear item in the
	// given slot by exchanging ONLY its safe scalar condition state with a strictly
	// better-conditioned same-item found among the sources. Returns the number of
	// instances whose condition was improved.
	UINT16 UpgradeGearInSlot(SOLDIERTYPE* pSoldier, const SourceList& sources, INT8 slot)
	{
		UINT16 upgraded = 0;

		if (!pSoldier->inv[slot].exists())
			return 0;

		OBJECTTYPE* pObj = &pSoldier->inv[slot];
		if (pObj->usItem == NOTHING)
			return 0;

		// travnik: only upgrade gear that has a meaningful condition value.
		// IC_FACE covers gas masks, headphones and glasses; IC_KIT covers
		// clothing/uniforms; IC_ARMOUR covers vests/helmets/leggings; IC_LBEGEAR
		// covers worn load-bearing equipment (vest/backpack/holsters).
		if (!(Item[pObj->usItem].usItemClass & (IC_GUN | IC_BLADE | IC_THROWING_KNIFE | IC_PUNCH |
			IC_ARMOUR | IC_FACE | IC_MEDKIT | IC_KIT | IC_LBEGEAR | IC_LAUNCHER)))
			return 0;

		for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
		{
			StackedObjectData* pCarried = (*pObj)[i];

			UINT32 sourceIndex = 0;
			UINT8 sourceSubIndex = 0;
			if (!FindBestUpgradeInstance(sources, pObj->usItem, pCarried, sourceIndex, sourceSubIndex))
				continue;

			StackedObjectData* pSource = (*sources[sourceIndex].object)[sourceSubIndex];

			// travnik: swap only the safe scalar state (condition, dirt/temperature,
			// repair/flag fields). This never touches the attachment list, the data
			// union (gun ammo, LBE node, money), ubImprintID or bTrap - so the
			// player's installed attachments and loaded ammo are preserved, another
			// merc's imprint is not stolen and a booby-trap is not transferred.
			SwapObjectConditionState(pCarried, pSource);

			++upgraded;
		}

		return upgraded;
	}

	// travnik: upgrade carried gear by exchanging ONLY its safe scalar condition
	// state with a strictly better-conditioned same-item found in the sector pool.
	// The instance's attachment list, per-object data (gun ammo, LBE node, money),
	// ubImprintID and bTrap stay with their owner. "Better" now means higher
	// objectStatus only; attachment quality is handled separately by
	// UpgradeCarriedAttachmentsFromPool. Returns the number of instances upgraded.
	UINT16 UpgradeCarriedGearFromPool(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		UINT16 upgraded = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			upgraded += UpgradeGearInSlot(pSoldier, sources, slots[s]);
		}

		// travnik: worn load-bearing carriers (vest/backpack/holsters) are NOT in
		// `slots` - the LBE categories expand to the carrier's POCKETS, not the
		// carrier slot itself (see AddLBEPockets). Upgrade them explicitly so the
		// documented IC_LBEGEAR support actually works; SwapObjectConditionState()
		// is safe for LBE (it never touches data.lbe or the attachment list).
		for (size_t c = 0; c < lbeCarrierCount; ++c)
		{
			upgraded += UpgradeGearInSlot(pSoldier, sources, lbeCarriers[c]);
		}

		return upgraded;
	}

	// travnik: upgrade the quality of attachments installed on the gear item in the
	// given slot by swapping with a better same attachment found among the
	// sources. Mirrors GearTemplate::OptimizeAndMergeStacks. Returns the number of
	// attachments whose quality was improved.
	UINT16 UpgradeAttachmentsInSlot(SOLDIERTYPE* pSoldier, const SourceList& sources, INT8 slot)
	{
		UINT16 upgraded = 0;

		if (!pSoldier->inv[slot].exists())
			return 0;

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

				UINT32 sourceIndex = 0;
				UINT8 sourceSubIndex = 0;
				if (!FindBetterPoolObject(sources, att.usItem, att[0]->data.objectStatus, sourceIndex, sourceSubIndex))
					continue;

				ObjectData* pSource = &(*sources[sourceIndex].object)[sourceSubIndex]->data;

				// travnik: swap only the safe quality/state scalars. ubImprintID
				// (another merc's imprint) and bTrap (a booby-trap) are deliberately
				// NOT transferred.
				std::swap(att[0]->data.objectStatus, pSource->objectStatus);
				std::swap(att[0]->data.fUsed, pSource->fUsed);
				std::swap(att[0]->data.bTemperature, pSource->bTemperature);
				std::swap(att[0]->data.ubDirection, pSource->ubDirection);
				std::swap(att[0]->data.ubWireNetworkFlag, pSource->ubWireNetworkFlag);
				std::swap(att[0]->data.bDefuseFrequency, pSource->bDefuseFrequency);
				std::swap(att[0]->data.sRepairThreshold, pSource->sRepairThreshold);
				std::swap(att[0]->data.sObjectFlag, pSource->sObjectFlag);

				++upgraded;
			}
		}

		return upgraded;
	}

	// travnik: upgrade the quality of attachments installed on carried gear by
	// swapping with a better same attachment found among the sector/vehicle
	// sources. Returns the number of attachments whose quality was improved.
	UINT16 UpgradeCarriedAttachmentsFromPool(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		UINT16 upgraded = 0;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			upgraded += UpgradeAttachmentsInSlot(pSoldier, sources, slots[s]);
		}

		// travnik: the worn load-bearing carriers are NOT in `slots` (the LBE slot
		// categories expand to the carrier's POCKETS), yet the player installs
		// attachment pouches/upgrades ON the carrier item itself. Upgrade those too,
		// otherwise worn LBE attachments are never refreshed.
		for (size_t c = 0; c < lbeCarrierCount; ++c)
		{
			upgraded += UpgradeAttachmentsInSlot(pSoldier, sources, lbeCarriers[c]);
		}

		return upgraded;
	}

	// ---------------------------------------------------------------------
	// read-only availability probes (greying) - never mutate the world
	// ---------------------------------------------------------------------

	// travnik: TRUE when the gear item in the given slot could be upgraded from the
	// sources (a strictly better-conditioned same-item exists). Read-only twin of
	// UpgradeGearInSlot().
	BOOLEAN SlotCanUpgradeGear(SOLDIERTYPE* pSoldier, const SourceList& sources, INT8 slot)
	{
		if (!pSoldier->inv[slot].exists())
			return FALSE;

		OBJECTTYPE* pObj = &pSoldier->inv[slot];
		if (pObj->usItem == NOTHING)
			return FALSE;

		if (!(Item[pObj->usItem].usItemClass & (IC_GUN | IC_BLADE | IC_THROWING_KNIFE | IC_PUNCH |
			IC_ARMOUR | IC_FACE | IC_MEDKIT | IC_KIT | IC_LBEGEAR | IC_LAUNCHER)))
			return FALSE;

		for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
		{
			UINT32 sourceIndex = 0;
			UINT8 sourceSubIndex = 0;
			if (FindBestUpgradeInstance(sources, pObj->usItem, (*pObj)[i], sourceIndex, sourceSubIndex))
				return TRUE;
		}

		return FALSE;
	}

	// travnik: TRUE when an attachment on the gear item in the given slot could be
	// upgraded from the sources. Read-only twin of UpgradeCarriedAttachmentsFromPool().
	BOOLEAN SlotCanUpgradeAttachments(SOLDIERTYPE* pSoldier, const SourceList& sources, INT8 slot)
	{
		if (!pSoldier->inv[slot].exists())
			return FALSE;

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

				UINT32 sourceIndex = 0;
				UINT8 sourceSubIndex = 0;
				if (FindBetterPoolObject(sources, att.usItem, att[0]->data.objectStatus, sourceIndex, sourceSubIndex))
					return TRUE;
			}
		}

		return FALSE;
	}

	// travnik: TRUE when the "top up combat load" action would upgrade this merc's
	// gear/attachments from the sources, respecting the upgrade weapon options.
	BOOLEAN MercCanUpgradeFromSources(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		const BOOLEAN fStatus = WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_UPGRADE_STATUS);
		const BOOLEAN fAttachments = WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_UPGRADE_ATTACHMENTS);
		if (!fStatus && !fAttachments)
			return FALSE;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (fStatus && SlotCanUpgradeGear(pSoldier, sources, slot))
				return TRUE;
			if (fAttachments && SlotCanUpgradeAttachments(pSoldier, sources, slot))
				return TRUE;
		}

		// travnik: worn LBE carriers are upgraded for condition AND attachments too
		// (see UpgradeCarriedGearFromPool / UpgradeCarriedAttachmentsFromPool), so
		// check them for availability as well.
		for (size_t c = 0; c < lbeCarrierCount; ++c)
		{
			if (fStatus && SlotCanUpgradeGear(pSoldier, sources, lbeCarriers[c]))
				return TRUE;
			if (fAttachments && SlotCanUpgradeAttachments(pSoldier, sources, lbeCarriers[c]))
				return TRUE;
		}

		return FALSE;
	}

	// ---------------------------------------------------------------------
	// read-only restock feasibility probes (accurate button greying)
	// ---------------------------------------------------------------------
	// travnik: the coarse sector predicates cannot tell whether a restock action
	// would actually change anything (e.g. every carried magazine is already
	// full). These read-only twins mirror the real actions slot by slot and mutate
	// nothing, so the panel buttons and the sub-menu can grey out exactly when
	// clicking would report "nothing to restock".

	// travnik: TRUE when the merc carries ammo of the given calibre (and, unless
	// fAnyType, the exact ammo type) holding at least one round. Mirrors the
	// source scan in TakeAmmoFromCarried(); fBulkOnly restricts it to boxes/crates.
	BOOLEAN CarriedHasAmmoOfType(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots, UINT8 calibre, UINT8 ammoType, BOOLEAN fAnyType, BOOLEAN fBulkOnly)
	{
		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (!(Item[pObj->usItem].usItemClass & IC_AMMO))
				continue;

			UINT16 magIndex = Item[pObj->usItem].ubClassIndex;
			if (fBulkOnly && Magazine[magIndex].ubMagType < AMMO_BOX)
				continue;
			if (Magazine[magIndex].ubCalibre != calibre)
				continue;
			if (!fAnyType && Magazine[magIndex].ubAmmoType != ammoType)
				continue;

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				if ((*pObj)[i]->data.ubShotsLeft > 0)
					return TRUE;
			}
		}

		return FALSE;
	}

	// travnik: TRUE when any carried gun is not full and the supplied ammo test
	// can supply the missing rounds. Read-only twin of
	// ReloadCarriedWeaponsFromPool() / ReloadCarriedWeaponsFromCarriedAmmo().
	template <typename AmmoTest>
	BOOLEAN MercCanReloadCarriedGuns(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots, AmmoTest ammoTest)
	{
		if (!WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_RELOAD))
			return FALSE;

		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			// travnik: shared reloadability rules (magazine-fed gun, not jammed,
			// not full) and ammo-type resolution - identical to the mutating
			// ReloadCarriedWeaponsFromPool()/ReloadCarriedWeaponsFromCarriedAmmo().
			OBJECTTYPE* pGun = &pSoldier->inv[slot];
			GunReloadInfo info;
			if (!GetGunReloadInfo(pGun, info))
				continue;

			if (ammoTest(info.calibre, info.ammoType, info.fGunEmpty))
				return TRUE;
		}

		return FALSE;
	}

	// travnik: TRUE when a carried partial magazine can be topped up by the
	// supplied ammo test. Read-only twin of RefillCarriedMagazinesFromPool() /
	// RefillCarriedMagazinesFromPacks().
	template <typename AmmoTest>
	BOOLEAN MercCanRefillCarriedMagazines(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots, AmmoTest ammoTest)
	{
		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];

			// travnik: shared "real magazine" rule + calibre/type resolution,
			// identical to RefillCarriedMagazinesFromPool()/FromPacks().
			MagazineRefillInfo info;
			if (!TryGetMagazineRefillNeed(pSoldier, slot, info))
				continue;

			OBJECTTYPE* pObj = info.pObj;

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				if (MagazineRoundsShort(info.magSize, (*pObj)[i]->data.ubShotsLeft) == 0)
					continue;
				if (ammoTest(info.calibre, info.ammoType, FALSE))
					return TRUE;
			}
		}

		return FALSE;
	}

	// travnik: TRUE when two carried magazines of the same item can be merged.
	// Read-only twin of MergeCarriedAmmo(), preserving its exact search order.
	BOOLEAN CarriedMagazinesCanMerge(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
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

			for (INT32 i = 0; i < pObj->ubNumberOfObjects; ++i)
			{
				if (MagazineRoundsShort(magSize, (*pObj)[i]->data.ubShotsLeft) == 0)
					continue;

				for (size_t s2 = s; s2 < slots.size(); ++s2)
				{
					INT8 slot2 = slots[s2];
					if (!pSoldier->inv[slot2].exists())
						continue;

					OBJECTTYPE* pObj2 = &pSoldier->inv[slot2];
					if (pObj2->usItem != pObj->usItem)
						continue;

					for (INT32 j = pObj2->ubNumberOfObjects - 1; j >= 0; --j)
					{
						if (pObj2 == pObj && j <= i)
							continue;
						if ((*pObj2)[j]->data.ubShotsLeft > 0)
							return TRUE;
					}
				}
			}
		}

		return FALSE;
	}

	// travnik: TRUE when a carried kit/medkit could be topped up from the sources
	// (target has room and a matching source has condition points). Read-only twin
	// of RefillCarriedKitsFromPool().
	BOOLEAN MercCanRefillCarriedKits(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];
			if (!pSoldier->inv[slot].exists())
				continue;

			OBJECTTYPE* pObj = &pSoldier->inv[slot];
			if (!(Item[pObj->usItem].usItemClass & (IC_KIT | IC_MEDKIT)))
				continue;

			BOOLEAN fTargetHasRoom = FALSE;
			for (INT32 k = 0; k < pObj->ubNumberOfObjects; ++k)
			{
				if ((*pObj)[k]->data.objectStatus < 100)
				{
					fTargetHasRoom = TRUE;
					break;
				}
			}
			if (!fTargetHasRoom)
				continue;

			for (UINT32 i = 0; i < sources.size(); ++i)
			{
				if (!sources[i].usable)
					continue;
				OBJECTTYPE& poolObj = *sources[i].object;
				if (poolObj.usItem != pObj->usItem)
					continue;
				for (INT32 k = 0; k < poolObj.ubNumberOfObjects; ++k)
				{
					if (poolObj[k]->data.objectStatus > 0)
						return TRUE;
				}
			}
		}

		return FALSE;
	}

	// travnik: TRUE when taking one object of usItem from the sources and merging
	// it onto the carried stack would actually succeed. Mirrors the
	// TakePoolObjectOfType() + AddObjectsToStack() pair used by
	// FillScannedPocketsFromPool(), but performed on COPIES so neither the real
	// pool nor the merc's inventory is touched. The coarse FindPoolItemOfType()
	// check alone reports TRUE even when the merge is rejected (e.g. a trapped
	// source instance - CanStack() refuses items with bTrap > 0), which would leave
	// the button enabled while the click reports "nothing to restock".
	BOOLEAN CanMergePoolItemOntoCarried(SOLDIERTYPE* pSoldier, const SourceList& sources, INT8 slot, OBJECTTYPE* pObj)
	{
		UINT32 sourceIndex = 0;
		UINT8 subIndex = 0;
		if (!FindPoolItemOfType(sources, pObj->usItem, sourceIndex, subIndex))
			return FALSE;

		// travnik: dry-run - take index 0 from a copy of the source stack (this is
		// what TakePoolObjectOfType() removes), then try to merge it onto a copy of
		// the carried stack.
		OBJECTTYPE sourceCopy = *sources[sourceIndex].object;
		OBJECTTYPE taken;
		if (!sourceCopy.RemoveObjectAtIndex(0, &taken))
			return FALSE;

		OBJECTTYPE carriedCopy = *pObj;
		carriedCopy.AddObjectsToStack(taken, ALL_OBJECTS, pSoldier, slot);
		return (taken.exists() == false) ? TRUE : FALSE;
	}

	// travnik: TRUE when a carried refillable stack has room for one more matching
	// item that exists among the sources. Read-only twin of
	// FillScannedPocketsFromPool().
	BOOLEAN MercCanFillScannedPockets(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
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
			if (pObj->ubNumberOfObjects >= slotLimit)
				continue;

			if (CanMergePoolItemOntoCarried(pSoldier, sources, slot, pObj))
				return TRUE;
		}

		return FALSE;
	}

	// travnik: TRUE when a new magazine could be built in a carried pocket from
	// bulk sector ammunition. Read-only twin of FillPocketsFromBulkAmmo().
	BOOLEAN MercCanBuildMagazinesFromBulkAmmo(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		for (size_t s = 0; s < slots.size(); ++s)
		{
			INT8 slot = slots[s];

			// travnik: shared "real magazine in a pocket with room" rule + calibre/
			// type resolution, identical to FillPocketsFromBulkAmmo().
			MagazineRefillInfo info;
			if (!TryGetBulkBuildNeed(pSoldier, slot, info))
				continue;

			if (info.pObj->ubNumberOfObjects >= info.slotLimit)
				continue;

			UINT32 sourceIndex = 0;
			UINT8 subIndex = 0;
			if (FindPoolBulkAmmoOfType(sources, info.calibre, info.ammoType, info.magSize, sourceIndex, subIndex))
				return TRUE;
		}

		return FALSE;
	}

	// travnik: aggregate read-only probes matching the three public actions.
	BOOLEAN MercCanRestockFromPacks(SOLDIERTYPE* pSoldier, const std::vector<INT8>& packSlots)
	{
		if (MercCanReloadCarriedGuns(pSoldier, packSlots,
			[pSoldier, &packSlots](UINT8 calibre, UINT8 ammoType, BOOLEAN fAnyType)
			{ return CarriedHasAmmoOfType(pSoldier, packSlots, calibre, ammoType, fAnyType, FALSE); }))
			return TRUE;

		if (MercCanRefillCarriedMagazines(pSoldier, packSlots,
			[pSoldier, &packSlots](UINT8 calibre, UINT8 ammoType, BOOLEAN fAnyType)
			{ return CarriedHasAmmoOfType(pSoldier, packSlots, calibre, ammoType, fAnyType, TRUE); }))
			return TRUE;

		return CarriedMagazinesCanMerge(pSoldier, packSlots);
	}

	BOOLEAN MercCanRestockMagazinesFromSector(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		if (MercCanReloadCarriedGuns(pSoldier, slots,
			[&sources](UINT8 calibre, UINT8 ammoType, BOOLEAN fAnyType)
			{ UINT32 idx = 0; return FindPoolAmmoOfType(sources, calibre, ammoType, idx, fAnyType); }))
			return TRUE;

		if (MercCanRefillCarriedMagazines(pSoldier, slots,
			[&sources](UINT8 calibre, UINT8 ammoType, BOOLEAN fAnyType)
			{ UINT32 idx = 0; return FindPoolAmmoOfType(sources, calibre, ammoType, idx, fAnyType); }))
			return TRUE;

		return CarriedMagazinesCanMerge(pSoldier, slots);
	}

	BOOLEAN MercCanRestockAmmoFromSector(SOLDIERTYPE* pSoldier, const SourceList& sources, const std::vector<INT8>& slots)
	{
		if (MercCanUpgradeFromSources(pSoldier, sources, slots))
			return TRUE;

		if (MercCanRestockMagazinesFromSector(pSoldier, sources, slots))
			return TRUE;

		if (MercCanRefillCarriedKits(pSoldier, sources, slots))
			return TRUE;

		if (MercCanFillScannedPockets(pSoldier, sources, slots))
			return TRUE;

		return MercCanBuildMagazinesFromBulkAmmo(pSoldier, sources, slots);
	}

	BOOLEAN MercRestockAmmoFromSector(SOLDIERTYPE* pSoldier, const std::vector<INT8>& slots)
	{
		UINT16 bullets = 0;
		UINT16 kits = 0;
		UINT16 placed = 0;
		UINT16 upgraded = 0;

		SourceList sources;
		BuildSourceList(pSoldier, sources);

		// travnik: upgrade carried gear/attachments FIRST, so the reload and
		// magazine refill below top up the final (better) weapon rather than the
		// one being replaced. The upgrade preserves each side's loaded ammo.
		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_UPGRADE_STATUS))
			upgraded += UpgradeCarriedGearFromPool(pSoldier, sources, slots);
		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_UPGRADE_ATTACHMENTS))
			upgraded += UpgradeCarriedAttachmentsFromPool(pSoldier, sources, slots);

		if (WeaponOptionEnabled(SquadLoadoutData::WEAPON_OPTION_RELOAD))
		{
			// travnik: reload every carried gun (hands, pockets, holsters).
			ReloadCarriedWeaponsFromPool(pSoldier, sources, slots, bullets);
		}

		bullets += RefillCarriedMagazinesFromPool(pSoldier, sources, slots);
		kits += RefillCarriedKitsFromPool(pSoldier, sources, slots);

		// travnik: consolidate partial magazines into full ones.
		bullets += MergeCarriedAmmo(pSoldier, slots);

		// travnik: top up existing carried stacks (magazines, grenades,
		// medkits, camo) from the sector/vehicle sources - the "combat load" refill.
		placed += FillScannedPocketsFromPool(pSoldier, sources, slots);

		// travnik: build NEW full magazines in pockets that still have room, using
		// bulk ammunition (ammo boxes/crates) lying in the sector/vehicle. The
		// previous step only copies an identical magazine; this one unpacks a box
		// into a magazine, so a pocket is topped up even when the sector holds no
		// loose magazine of that type.
		placed += FillPocketsFromBulkAmmo(pSoldier, sources, slots);

		// travnik: the gear/attachment upgrade changes worn equipment, so the
		// cached worn-camo values (wornCamo/wornUrbanCamo/wornDesertCamo/
		// wornSnowCamo), the soldier palettes and the vision-range cache must be
		// recomputed - the engine does this after every equipment change. Without
		// this, all selected mercs except the one shown in the info panel keep
		// stale values.
		if (upgraded > 0)
			ApplyEquipmentBonuses(pSoldier);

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
		BOOLEAN fApplied = ApplyCammo(pSoldier, pKit, &fGoodAPs, FALSE);

		// travnik: refresh the merc's portrait on the strategic screen so the
		// camouflage faces option also reflects camo applied from the sub-menu
		// (the drag-onto-body path in MAPInvClickCamoCallback uses the same helper).
		if (fApplied)
			SquadLoadout::RefreshCamoFace(pSoldier);

		return fApplied;
	}

	// ---------------------------------------------------------------------
	// grouping + per-sector execution
	// ---------------------------------------------------------------------

	struct SectorGroup
	{
		INT16 x = 0;
		INT16 y = 0;
		INT8  z = 0;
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
			: m_built(FALSE), m_persist(fPersist), m_useLive(fUseLivePool), m_mergedLive(FALSE), m_scannedUnseen(FALSE), m_savedScanUnseen(FALSE)
		{
			SaveMapSectorGlobals(m_saved);
			SquadLoadoutPool::SetSector(x, y, z);

			// travnik: the sector-inventory panel hides every item class the player's
			// active filter (guiMapInventoryFilter) does not select and pushes those
			// items into pUnSeenItems, where SquadLoadout would silently ignore them.
			// Force the "show all" filter for the duration so the pool we scan/build
			// contains the whole sector; it is restored in the destructor.
			m_savedFilter = SquadLoadoutPool::Filter();
			SquadLoadoutPool::SetFilter(IC_MAPFILTER_ALL);

			// travnik: the live-pool branch only matters when the caller actually
			// needs the sector pool (fNeedPool). For "from packs" (fNeedPool == FALSE)
			// the sector must not be touched at all, so we fall through and do nothing.
			if (fNeedPool && m_useLive)
			{
				if (m_persist)
				{
					// travnik: a mutating action. The panel's live pool was already
					// split under the player's filter, so its filtered-out items sit
					// in pUnSeenItems. Re-merge the pool (RefreshSeenAndUnseenPools
					// reads seen + unseen) so the action sees everything; the
					// destructor re-splits to restore the filtered view without losing
					// the panel's unsaved manual edits.
					if (m_savedFilter != IC_MAPFILTER_ALL)
					{
						// travnik: drop stale fExists on emptied stacks first, else the
						// merge loop would treat them as occupied slots.
						SquadLoadoutPool::ClearEmptyPoolSlots();
						SquadLoadoutPool::RefreshPools();
						m_mergedLive = TRUE;
					}
				}
				else
				{
					// travnik: a read-only availability query. Do NOT re-merge/re-sort
					// the panel (that would set fMapPanelDirty and invalidate the very
					// cache we are computing). Scan the filtered-out items directly as
					// extra sources instead (see gScanUnseenAsSources).
					m_savedScanUnseen = gScanUnseenAsSources;
					gScanUnseenAsSources = TRUE;
					m_scannedUnseen = TRUE;
				}
				return;	// travnik: the panel already keeps the pool for this sector.
			}

			if (fNeedPool)
			{
				// travnik: the sector inventory pool cannot be built before the map
				// inventory panel has initialized MAP_INVENTORY_POOL_SLOT_COUNT;
				// BuildStashForSelectedSector() would divide by zero. Degrade to a
				// no-op instead of crashing.
				if (SquadLoadoutPool::SlotCount() <= 0)
				{
					DebugMsg(TOPIC_JA2, DBG_LEVEL_3, "SquadLoadout: MAP_INVENTORY_POOL_SLOT_COUNT not initialized, skipping sector build");
					return;
				}

				// travnik: keep the previous pool contents so we can restore them
				// afterwards (a read-only query, or the panel's pool for another sector).
				m_snapshot.Capture();

				SquadLoadoutPool::BuildStash(x, y, z);
				m_built = TRUE;
			}
		}

		~SectorPoolScope()
		{
			if (m_built && m_persist)
			{
				// travnik: we built the pool ourselves for a sector the panel does
				// not own - persist it to the world, then restore the previous pool.
				//
				// BuildStashForSelectedSector() does NOT refresh iLastInventoryPoolPage
				// (only the panel's own build path does), while SaveSeenAndUnseenItems()
				// only persists the slots up to that page. If the sector-inventory panel
				// was never opened this session (iLastInventoryPoolPage == 0) or last
				// showed a one-page sector, every stack beyond the first page would be
				// silently and irreversibly dropped from gWorldItems / the temp file.
				// Recompute the page to span the whole pool before saving.
				if (SquadLoadoutPool::SlotCount() > 0)
				{
					const UINT32 poolSize = SquadLoadoutPool::PoolCount();
					SquadLoadoutPool::SetLastPage(poolSize == 0
						? 0
						: (INT32)((poolSize - 1) / (UINT32)SquadLoadoutPool::SlotCount()));

					SquadLoadoutPool::SaveSeenAndUnseen();
				}
				else
				{
					// travnik: without a page size we cannot persist safely - skip the
					// save rather than truncate the sector to zero items (no data loss).
					DebugMsg(TOPIC_JA2, DBG_LEVEL_3, "SquadLoadout: MAP_INVENTORY_POOL_SLOT_COUNT not initialized, skipping sector save");
				}

				m_snapshot.Restore();
			}
			else if (m_built)
			{
				// travnik: read-only build - just roll it back.
				m_snapshot.Restore();
			}
			// travnik: when m_useLive is set the panel owns the pool and saves it on
			// its own close (same contract as the gear templates), so we do nothing.

			// travnik: restore the read-only "scan filtered-out items" flag.
			if (m_scannedUnseen)
				gScanUnseenAsSources = m_savedScanUnseen;

			// travnik: restore the player's filter. Only re-split the live panel pool
			// if we actually merged it for a mutating action - a read-only query must
			// not touch the panel at all.
			if (m_mergedLive && m_savedFilter != IC_MAPFILTER_ALL)
			{
				SquadLoadoutPool::SetFilter(m_savedFilter);
				// travnik: same stale-fExists cleanup before the re-split.
				SquadLoadoutPool::ClearEmptyPoolSlots();
				SquadLoadoutPool::RefreshPools();
			}
			else
			{
				SquadLoadoutPool::SetFilter(m_savedFilter);
			}

			RestoreMapSectorGlobals(m_saved);
		}

		// travnik: TRUE when this scope took over the panel's LIVE pool for its
		// sector (the panel owns and persists it) - used to avoid a redundant
		// re-sort of a sector the panel displays but we never touched.
		BOOLEAN IsLivePool() const { return m_useLive; }

		// travnik: TRUE when the scope already merged the live pool in its
		// constructor; in that case its destructor also re-splits it under the
		// restored filter, so no extra re-sort is needed afterwards.
		BOOLEAN MergedLivePool() const { return m_mergedLive; }

	private:
		MapSectorGlobals m_saved;
		SquadLoadoutPool::Snapshot m_snapshot;
		BOOLEAN m_built;
		BOOLEAN m_persist;
		BOOLEAN m_useLive;
		BOOLEAN m_mergedLive;		// travnik: we merged the live panel pool (mutating action)
		BOOLEAN m_scannedUnseen;	// travnik: we set gScanUnseenAsSources (read-only query)
		BOOLEAN m_savedScanUnseen;	// travnik: previous value of gScanUnseenAsSources
		UINT32 m_savedFilter;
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
		const BOOLEAN fPanelOpen = SquadLoadoutPool::IsPanelOpen();
		const MapSectorGlobals panelSector = orig;

		UINT32 changed = 0;
		// travnik: did any scope actually work on the live pool of the sector the
		// panel is currently displaying? Only then must the panel be re-sorted. If
		// the selected mercs were in another sector, the panel's own pool was
		// restored untouched and a re-sort would be a pointless (and visible) churn.
		BOOLEAN fTouchedLivePool = FALSE;
		BOOLEAN fAlreadyRefreshed = FALSE;
		for (size_t g = 0; g < groups.size(); ++g)
		{
			SectorGroup& grp = groups[g];
			// travnik: pass a representative merc so CanPlayerUseSectorInventory()
			// can block a sector this squad is fighting in.
			SOLDIERTYPE* pGroupMerc = grp.mercs.empty() ? NULL : grp.mercs[0];
			if (!SectorIsUsable(grp.x, grp.y, grp.z, pGroupMerc))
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

			// travnik: remember whether the live pool was taken over, and whether the
			// scope already re-split it in its destructor (merged live pool).
			if (scope.IsLivePool())
			{
				fTouchedLivePool = TRUE;
				if (scope.MergedLivePool())
					fAlreadyRefreshed = TRUE;
			}
		}

		// travnik: re-split the panel's live pool ONLY when we actually worked on
		// the sector it displays (fTouchedLivePool) and it has not already been
		// re-split by a scope destructor (fAlreadyRefreshed). For "from packs"
		// (fNeedPool == FALSE) or when the mercs stood in another sector the panel
		// must not be re-sorted at all.
		if (fPanelOpen && fNeedPool && fTouchedLivePool && !fAlreadyRefreshed)
		{
			SquadLoadoutPool::SetSector(panelSector.x, panelSector.y, panelSector.z);
			// travnik: a mutating action can leave emptied stacks (ubNumberOfObjects
			// == 0) with fExists still TRUE; clear them so the transfer loop in
			// RefreshSeenAndUnseenPools() sees the slots as free.
			SquadLoadoutPool::ClearEmptyPoolSlots();
			SquadLoadoutPool::RefreshPools();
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
		BOOLEAN usable;			// travnik: at least one selected merc in a usable sector
		BOOLEAN restockPacks;	// travnik: "reload from packs" would actually change a merc
		BOOLEAN restockSector;	// travnik: "reload from sector" would actually change a merc
		BOOLEAN restockAmmo;	// travnik: "top up combat load" would actually change a merc
		BOOLEAN camoType[CAMO_TYPE_COUNT];
		BOOLEAN sameCamo;		// travnik: a camo-wearing merc has a kit of his own type
	};

	QueryCache gQuery;
	UINT32 gQueryGeneration = 0;

	// travnik: cheap signature of the current selection (no pool access). Besides
	// the identity/sector of the selected mercs it also folds in their carried
	// inventory and camo values, so any manual edit on ANY path (map inventory
	// click, item-description equip, camo application, ...) invalidates the cache
	// without a dedicated hook. The sector pool and parked-vehicle cargo are NOT
	// covered here (they are not part of the merc) and are invalidated explicitly
	// by the panel's edit paths (InvalidateQueryCache).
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

			// travnik: worn camo (drives the "same camouflage" probe).
			h = (h ^ (UINT32)(INT32)pSoldier->bCamo) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->urbanCamo) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->desertCamo) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->wornCamo) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->wornUrbanCamo) * 16777619u;
			h = (h ^ (UINT32)(INT32)pSoldier->wornDesertCamo) * 16777619u;

			// travnik: carried inventory (drives all three restock probes). Hash
			// EVERY sub-object in the stack (not just index 0), the gun ammo fields
			// (ubGunShotsLeft/ubGunAmmoType/usGunAmmoItem/bGunAmmoStatus live in the
			// ObjectData union next to objectStatus but do NOT alias it), and the
			// installed attachments (the gear-upgrade probe reads their condition).
			const INT32 invSize = (INT32)pSoldier->inv.size();
			for (INT32 s = 0; s < invSize; ++s)
			{
				OBJECTTYPE& obj = pSoldier->inv[s];
				if (!obj.exists())
					continue;

				const UINT16 usItem = obj.usItem;
				h = (h ^ (UINT32)usItem) * 16777619u;
				h = (h ^ (UINT32)obj.ubNumberOfObjects) * 16777619u;

				const BOOLEAN fGun = (Item[usItem].usItemClass & IC_GUN) ? TRUE : FALSE;

				for (INT32 k = 0; k < (INT32)obj.ubNumberOfObjects; ++k)
				{
					StackedObjectData* pSub = obj[k];
					if (!pSub)
						continue;

					// travnik: objectStatus aliases ubShotsLeft for ammo (magazine/box
					// round counts) and gun.bGunStatus for guns (condition).
					h = (h ^ (UINT32)(INT32)pSub->data.objectStatus) * 16777619u;

					if (fGun)
					{
						// travnik: the loaded-round / ammo-type / jam state of a gun is
						// NOT covered by objectStatus - hash it explicitly, else a manual
						// unload / reload / unjam leaves the signature unchanged.
						h = (h ^ (UINT32)pSub->data.gun.ubGunShotsLeft) * 16777619u;
						h = (h ^ (UINT32)pSub->data.gun.ubGunAmmoType) * 16777619u;
						h = (h ^ (UINT32)pSub->data.gun.usGunAmmoItem) * 16777619u;
						h = (h ^ (UINT32)(INT32)pSub->data.gun.bGunAmmoStatus) * 16777619u;
					}

					// travnik: installed attachments (item + condition) - the upgrade
					// probe swaps their quality, so their change must invalidate too.
					for (attachmentList::const_iterator it = pSub->attachments.begin(); it != pSub->attachments.end(); ++it)
					{
						const OBJECTTYPE& att = *it;
						if (!att.exists())
							continue;
						h = (h ^ (UINT32)att.usItem) * 16777619u;
						h = (h ^ (UINT32)(INT32)att[0]->data.objectStatus) * 16777619u;
					}
				}
			}
		}

		return h;
	}

	void ComputeQueryCache(QueryCache& q)
	{
		q.usable = FALSE;
		q.restockPacks = FALSE;
		q.restockSector = FALSE;
		q.restockAmmo = FALSE;
		q.sameCamo = FALSE;
		for (INT32 t = 0; t < CAMO_TYPE_COUNT; ++t)
		{
			q.camoType[t] = FALSE;
		}

		std::vector<SectorGroup> groups;
		GroupSelectedMercsBySector(groups);
		if (groups.empty())
			return;

		// travnik: the gear-upgrade probe needs the same scan slots the action uses.
		std::vector<INT8> slots;
		BuildScanSlots(slots);

		MapSectorGlobals orig;
		SaveMapSectorGlobals(orig);
		const BOOLEAN fPanelOpen = SquadLoadoutPool::IsPanelOpen();

		for (size_t g = 0; g < groups.size(); ++g)
		{
			SectorGroup& grp = groups[g];
			// travnik: pass a representative merc so CanPlayerUseSectorInventory()
			// can block a sector this squad is fighting in.
			SOLDIERTYPE* pGroupMerc = grp.mercs.empty() ? NULL : grp.mercs[0];
			if (!SectorIsUsable(grp.x, grp.y, grp.z, pGroupMerc))
				continue;

			// travnik: at least one selected merc stands in a usable sector - the
			// "from packs" action needs nothing more (it uses carried ammo only).
			q.usable = TRUE;

			// travnik: use the panel's live pool for the sector it displays, so the
			// greying reflects the player's unsaved manual edits.
			const BOOLEAN fUseLivePool = fPanelOpen &&
				orig.x == (UINT16)grp.x && orig.y == (UINT16)grp.y && orig.z == grp.z;

			// travnik: read-only stash build for this sector (never persisted).
			SectorPoolScope scope(grp.x, grp.y, grp.z, TRUE, FALSE, fUseLivePool);

			// travnik: include vehicles parked in the sector in the availability
			// scan too, so a sector with only a stocked vehicle still lights up.
			SourceList sources;
			BuildSourceList(pGroupMerc, sources);

			// travnik: the "reload from packs" probe needs the backpack pockets on
			// top of the normal scan slots (see RestockMagazinesFromPacks).
			std::vector<INT8> packSlots = slots;
			AddLBEPockets(packSlots, BPACKPOCKPOS);

			for (size_t m = 0; m < grp.mercs.size(); ++m)
			{
				SOLDIERTYPE* pSoldier = grp.mercs[m];

				// travnik: strict "would the action actually change something?"
				// probes, so the panel buttons and the sub-menu grey out exactly
				// when clicking would only report "nothing to restock".
				if (MercCanRestockFromPacks(pSoldier, packSlots))
					q.restockPacks = TRUE;
				if (MercCanRestockMagazinesFromSector(pSoldier, sources, slots))
					q.restockSector = TRUE;
				if (MercCanRestockAmmoFromSector(pSoldier, sources, slots))
					q.restockAmmo = TRUE;

				const INT32 st = SoldierCamoType(pSoldier);

				for (INT32 t = 0; t < CAMO_TYPE_COUNT; ++t)
				{
					if (FindCamoKitOfType(pSoldier, t))
						q.camoType[t] = TRUE;
				}

				// travnik: "same camouflage" needs BOTH a worn camo AND a kit of that
				// exact type for the same merc, otherwise the action would do nothing.
				if (st >= 0 && FindCamoKitOfType(pSoldier, st))
					q.sameCamo = TRUE;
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

	void InvalidateQueryCache()
	{
		// travnik: force the availability cache to be recomputed on the next query.
		// The selection signature only covers (ubID, sector x/y/z), so any change to
		// the sector pool contents or a merc's carried camo/kits (manual inventory
		// edits, load/init, combat start) must invalidate it explicitly.
		gQuery.valid = FALSE;
	}

	BOOLEAN HasUsableSelectedMercs()
	{
		if (!IsEnabled())
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.usable;
	}

	BOOLEAN CanApplySameCamoSelectedMercs()
	{
		if (!IsEnabled())
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.sameCamo;
	}

	BOOLEAN CanRestockMagazinesFromPacksSelectedMercs()
	{
		if (!IsEnabled())
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.restockPacks;
	}

	BOOLEAN CanRestockMagazinesFromSectorSelectedMercs()
	{
		if (!IsEnabled())
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.restockSector;
	}

	BOOLEAN CanRestockAmmoFromSectorSelectedMercs()
	{
		if (!IsEnabled())
			return FALSE;

		RefreshQueryCacheIfNeeded();
		return gQuery.restockAmmo;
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
		// backpack pockets must be included as a source even though the backpack is
		// excluded from the default scan list (the sector actions should not touch
		// it). BPACKPOCKPOS is the backpack carrier slot, so add its real pockets.
		AddLBEPockets(slots, BPACKPOCKPOS);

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
		ReportRestock(changed);
	}

	// travnik: shared "refresh the strategic portrait after camouflage changed"
	// helper. Only the sub-menu action and the map-screen drag-onto-body callback
	// paint camo on the strategic screen, and both must refresh the same way.
	void RefreshCamoFace(SOLDIERTYPE* pSoldier)
	{
		if (gGameExternalOptions.fShowCamouflageFaces != TRUE)
			return;

		// Flugente: refresh face regardless of the result of SetCamoFace(),
		// otherwise applying a rag will not clean the picture.
		SetCamoFace(pSoldier);
		DeleteSoldierFace(pSoldier);				// remove face
		pSoldier->iFaceIndex = InitSoldierFace(pSoldier);	// create new face
		fCharacterInfoPanelDirty = TRUE;
	}

	void ReportRestock(UINT32 changed)
	{
		// travnik: single source of truth for the restock result wording, shared by
		// the sub-menu, the panel buttons and the hotkey.
		ReportResult(changed, SLD_RESTOCK_DONE, SLD_RESTOCK_NOTHING);
	}

	void ReportCamo(UINT32 changed)
	{
		// travnik: single source of truth for the camouflage result wording, shared
		// by the sub-menu camo entries and the map-screen drag-onto-body callback.
		ReportResult(changed, SLD_CAMO_DONE, SLD_CAMO_NOTHING);
	}
}
