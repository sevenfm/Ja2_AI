#ifndef __MOD_ITEMS_H
#define __MOD_ITEMS_H

#include "Types.h"

namespace CampaignMod
{
	namespace ModItems
	{
		// Detect dynamic N_base+1 mod item sheet, load TableData\ModItems.xml (+ localized overlay),
		// and execute scripts\ModInitItems.lua if present in the active VFS stack.
		void Init();
		void Reset();

		BOOLEAN IsProtectedArrivalItem(UINT16 usItem) noexcept;
		UINT16 ResolveMapItemId(UINT16 usItem) noexcept;
		BOOLEAN MatchesNpcRequiredItem(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem) noexcept;
		BOOLEAN RestockDealerFromSnapshot(UINT8 ubArmsDealer, const char* szDealerName);
	}
}

#endif
