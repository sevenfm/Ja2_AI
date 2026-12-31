#ifndef __MOD_ITEM_SHEET_H
#define __MOD_ITEM_SHEET_H

#include <cstddef>

#include "Types.h"

namespace CampaignMod
{
	namespace ModItemSheet
	{
		// Maximum P*ITEMS sheet index safely supported by TileDat (gNumTilesPerType covers P4..P10 and stays < NO_TILE).
		const UINT8 MAX_MOD_SHEET_INDEX = 10u;

		// Pure helpers (usable in standalone unit tests without legacy globals).
		inline UINT8 ComputeModGraphicType(UINT8 ubBaseNumPItems, bool fHasModAssets) noexcept
		{
			if (!fHasModAssets)
			{
				return 0u;
			}
			if (ubBaseNumPItems < 3u || ubBaseNumPItems >= MAX_MOD_SHEET_INDEX)
			{
				return 0u;
			}
			return static_cast<UINT8>(ubBaseNumPItems + 1u);
		}

		inline UINT8 ComputeEffectiveNumPItems(UINT8 ubBaseNumPItems, UINT8 ubModGraphicType) noexcept
		{
			if (ubModGraphicType > ubBaseNumPItems && ubModGraphicType <= MAX_MOD_SHEET_INDEX)
			{
				return ubModGraphicType;
			}
			return ubBaseNumPItems;
		}

		bool FormatBigItemPath(UINT16 usGraphicNum, const char* szExt, CHAR8* szOut, size_t uiOutSize) noexcept;

		// Runtime VFS detection & query API.
		void Reset() noexcept;
		bool DetectAndReserveSlot();
		void Disable() noexcept;

		BOOLEAN IsActive() noexcept;
		UINT8 GetGraphicType() noexcept;
		UINT8 GetEffectiveNumPItems() noexcept;

		const char* GetInterfaceSheetPath() noexcept;
		const char* GetInterfacePngPattern() noexcept;
		const char* GetTilesetSheetFilename() noexcept;
		BOOLEAN HasBigItemSprite(UINT16 usGraphicNum);
	}
}

#endif
