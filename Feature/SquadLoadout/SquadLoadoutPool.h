#ifndef __SQUAD_LOADOUT_POOL_H
#define __SQUAD_LOADOUT_POOL_H

#include "types.h"
#include "World Items.h"

#include <vector>

// travnik: adapter that isolates the Auto-Restock + Camouflage feature from the
// internals of the sector-inventory panel ("Strategic/Map Screen Interface Map
// Inventory.cpp").
//
// The panel exposes its state only as file-scope globals (pInventoryPoolList,
// pUnSeenItems, guiMapInventoryFilter, ...) and as functions that are not
// declared in any header. Keeping every reference to them inside this single
// translation unit means a future change to the panel (a new filter, a reworked
// RefreshSeenAndUnseenPools(), INVFIX_Moa, ...) touches this one adapter file
// instead of the feature's domain logic in SquadLoadout.cpp.
//
// These functions are thin accessors plus the three engine calls the feature
// needs; they do not change any behaviour by themselves.
namespace SquadLoadoutPool
{
	// --- currently selected map sector (the pool machinery reads these) ----
	void  SetSector(INT16 x, INT16 y, INT8 z);
	INT16 SectorX();
	INT16 SectorY();
	INT8  SectorZ();

	// --- seen pool (pInventoryPoolList) -----------------------------------
	UINT32 PoolCount();
	WORLDITEM& PoolItem(UINT32 index);
	BOOLEAN PoolItemIsUsable(UINT32 index);

	// --- filtered-out panel items (pUnSeenItems) --------------------------
	UINT32 UnseenCount();
	WORLDITEM& UnseenItem(UINT32 index);
	BOOLEAN UnseenItemIsUsable(UINT32 index);

	// --- page / LBE bookkeeping ------------------------------------------
	INT32  SlotCount();
	INT32  LastPage();
	void   SetLastPage(INT32 page);
	size_t LbeCount();
	void   TrimLbe(size_t keep);

	// --- class filter (guiMapInventoryFilter) -----------------------------
	UINT32 Filter();
	void   SetFilter(UINT32 filter);

	// --- is the sector-inventory panel currently displayed? ---------------
	BOOLEAN IsPanelOpen();

	// --- engine calls (build/persist/re-split the shared pool) ------------
	void   BuildStash(INT16 x, INT16 y, INT8 z);
	void   SaveSeenAndUnseen();
	void   RefreshPools();

	// travnik: clear the fExists flag on every seen-pool slot whose object is
	// empty (ubNumberOfObjects == 0 / usItem == NONE). A mutating action can drain
	// a live pool stack (ammo/kit/camo) down to zero objects while leaving
	// fExists == TRUE; RefreshSeenAndUnseenPools()'s transfer loop tests only
	// fExists, so such a slot would be treated as occupied and could hide items
	// that were filtered out into pUnSeenItems. Must be called right before
	// RefreshPools().
	void   ClearEmptyPoolSlots();

	// --- engine check whether a soldier may use a sector's inventory now ---
	BOOLEAN CanPlayerUseSectorInventory(class SOLDIERTYPE* pSoldier);

	// travnik: restorable snapshot of the whole shared pool state, so a
	// temporary stash build can be undone without disturbing an open panel.
	class Snapshot
	{
	public:
		// travnik: record the current pool state.
		void Capture();
		// travnik: put the recorded state back (pool, unseen list, page, LBE).
		void Restore() const;

	private:
		std::vector<WORLDITEM> m_pool;
		std::vector<WORLDITEM> m_unseen;
		UINT32 m_unseenCount = 0;
		INT32  m_lastPage = 0;
		size_t m_lbeCount = 0;
	};
}

#endif
