// travnik: adapter implementation - the ONLY translation unit in the Squad
// Loadout feature that touches the sector-inventory panel's globals. See
// SquadLoadoutPool.h for the rationale.

#include "Feature/SquadLoadout/SquadLoadoutPool.h"

#include "Item Types.h"		// LBEArray, IC_MAPFILTER_ALL, VISIBLE
#include "Map Screen Interface.h"
#include "Map Screen Interface Map.h"
#include "Map Screen Interface Map Inventory.h"

// travnik: panel internals we must not spread across the feature. These are
// declared exactly as the panel defines them; several have no header
// declaration at all.
extern std::vector<WORLDITEM> pInventoryPoolList;
extern std::vector<WORLDITEM> pUnSeenItems;
extern UINT32 uiNumberOfUnSeenItems;
extern UINT32 guiMapInventoryFilter;
extern BOOLEAN fShowMapInventoryPool;

// travnik: engine helpers from the sector inventory implementation.
extern void BuildStashForSelectedSector(INT16 sMapX, INT16 sMapY, INT16 sMapZ);
extern void SaveSeenAndUnseenItems(void);
extern void RefreshSeenAndUnseenPools();
extern BOOLEAN CanPlayerUseSectorInventory(class SOLDIERTYPE* pSelectedSoldier);

namespace SquadLoadoutPool
{
	// --- currently selected map sector ------------------------------------

	void SetSector(INT16 x, INT16 y, INT8 z)
	{
		sSelMapX = (UINT16)x;
		sSelMapY = (UINT16)y;
		// travnik: explicit widening cast (INT8 -> INT32); z is a valid 0..3 level.
		iCurrentMapSectorZ = (INT32)z;
	}

	INT16 SectorX() { return (INT16)sSelMapX; }
	INT16 SectorY() { return (INT16)sSelMapY; }
	INT8  SectorZ() { return (INT8)iCurrentMapSectorZ; }

	// --- seen pool (pInventoryPoolList) -----------------------------------

	UINT32 PoolCount() { return (UINT32)pInventoryPoolList.size(); }

	WORLDITEM& PoolItem(UINT32 index) { return pInventoryPoolList[index]; }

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

	// --- filtered-out panel items (pUnSeenItems) --------------------------

	UINT32 UnseenCount() { return uiNumberOfUnSeenItems; }

	WORLDITEM& UnseenItem(UINT32 index) { return pUnSeenItems[index]; }

	BOOLEAN UnseenItemIsUsable(UINT32 index)
	{
		if (index >= uiNumberOfUnSeenItems || index >= pUnSeenItems.size())
			return FALSE;

		WORLDITEM& item = pUnSeenItems[index];
		if (!item.fExists || !item.object.exists())
			return FALSE;
		// travnik: only items the player could actually pick up in the sector
		// inventory are valid sources (mirrors PoolItemIsUsable).
		if (!(item.usFlags & WORLD_ITEM_REACHABLE))
			return FALSE;
		if (item.usFlags & WORLD_ITEM_ARMED_BOMB)
			return FALSE;
		if (item.bVisible != VISIBLE)
			return FALSE;

		return TRUE;
	}

	// --- page / LBE bookkeeping ------------------------------------------

	INT32 SlotCount() { return MAP_INVENTORY_POOL_SLOT_COUNT; }
	INT32 LastPage() { return iLastInventoryPoolPage; }
	void  SetLastPage(INT32 page) { iLastInventoryPoolPage = page; }
	size_t LbeCount() { return LBEArray.size(); }

	void TrimLbe(size_t keep)
	{
		// travnik: release the LBENODE entries a temporary build appended so the
		// global LBEArray neither leaks nor accumulates stale duplicates.
		while (LBEArray.size() > keep)
			LBEArray.pop_back();
	}

	// --- class filter (guiMapInventoryFilter) -----------------------------

	UINT32 Filter() { return guiMapInventoryFilter; }
	void   SetFilter(UINT32 filter) { guiMapInventoryFilter = filter; }

	// --- panel visibility -------------------------------------------------

	BOOLEAN IsPanelOpen() { return fShowMapInventoryPool; }

	// --- engine calls -----------------------------------------------------

	void BuildStash(INT16 x, INT16 y, INT8 z) { BuildStashForSelectedSector(x, y, z); }
	void SaveSeenAndUnseen() { SaveSeenAndUnseenItems(); }
	void RefreshPools() { RefreshSeenAndUnseenPools(); }

	void ClearEmptyPoolSlots()
	{
		// travnik: a mutating action may have emptied a stack in the live pool
		// (ubNumberOfObjects == 0) while leaving fExists == TRUE. The transfer loop
		// in RefreshSeenAndUnseenPools() (non-INVFIX_Moa branch) tests only fExists
		// when looking for free slots, so such a slot would count as occupied and
		// could leave filtered-out items stuck in pUnSeenItems. Mark them gone here.
		for (UINT32 i = 0; i < pInventoryPoolList.size(); ++i)
		{
			if (pInventoryPoolList[i].fExists && !pInventoryPoolList[i].object.exists())
				pInventoryPoolList[i].fExists = FALSE;
		}
	}

	BOOLEAN CanPlayerUseSectorInventory(class SOLDIERTYPE* pSoldier)
	{
		return ::CanPlayerUseSectorInventory(pSoldier);
	}

	// --- snapshot ---------------------------------------------------------

	void Snapshot::Capture()
	{
		m_pool = pInventoryPoolList;
		m_unseen = pUnSeenItems;
		m_unseenCount = uiNumberOfUnSeenItems;
		m_lastPage = iLastInventoryPoolPage;
		m_lbeCount = LBEArray.size();
	}

	void Snapshot::Restore() const
	{
		pInventoryPoolList = m_pool;
		pUnSeenItems = m_unseen;
		uiNumberOfUnSeenItems = m_unseenCount;
		iLastInventoryPoolPage = m_lastPage;
		TrimLbe(m_lbeCount);
	}
}
