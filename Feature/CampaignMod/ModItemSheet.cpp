#include <cstdio>

#include "Feature/CampaignMod/ModItemSheet.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "FileMan.h"
#include "GameSettings.h"
#include "InterfaceItemImages.h"
#include <vfs/Core/vfs.h>
#endif

namespace CampaignMod
{
	namespace ModItemSheet
	{
		namespace
		{
			const char* const kInterfaceSheetPath = "INTERFACE\\MDModItems.sti";
			const char* const kInterfacePngPattern = "INTERFACE/MDModItems/*.png";
			const char* const kTilesetSheetFilename = "SMModItems.sti";
			const char* const kTilesetSheetVfsPath = "TILESETS\\0\\SMModItems.sti";

			UINT8 gubReservedGraphicType = 0u;
			UINT8 gubBaseNumPItems = 3u;
		}

		bool FormatBigItemPath(UINT16 usGraphicNum, const char* szExt, CHAR8* szOut, size_t uiOutSize) noexcept
		{
			if (szOut == nullptr || uiOutSize == 0u)
			{
				return false;
			}
			szOut[0] = '\0';
			const char* const ext = (szExt != nullptr && szExt[0] != '\0') ? szExt : ".sti";
			const int written = std::snprintf(
				szOut,
				uiOutSize,
				"BIGITEMS\\ModItem%02u%s",
				static_cast<unsigned>(usGraphicNum),
				ext);
			return (written > 0 && static_cast<size_t>(written) < uiOutSize);
		}

		void Reset() noexcept
		{
			gubReservedGraphicType = 0u;
			gubBaseNumPItems = 3u;
		}

		bool DetectAndReserveSlot()
		{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
			gubBaseNumPItems = gGameExternalOptions.ubNumPItems;
			gubReservedGraphicType = 0u;

			const bool fHasTilesetSheet = (FileExists(const_cast<STR>(kTilesetSheetVfsPath)) != FALSE);
			if (!fHasTilesetSheet)
			{
				return false;
			}

			bool fHasInterfaceSheet = false;
			if (!g_bUsePngItemImages)
			{
				fHasInterfaceSheet = (FileExists(const_cast<STR>(kInterfaceSheetPath)) != FALSE);
			}
			else
			{
				vfs::CVirtualFileSystem::Iterator it = getVFS()->begin(vfs::Path(kInterfacePngPattern));
				fHasInterfaceSheet = !it.end();
			}

			gubReservedGraphicType = ComputeModGraphicType(gubBaseNumPItems, fHasInterfaceSheet);
			return (gubReservedGraphicType != 0u);
#else
			return false;
#endif
		}

		void Disable() noexcept
		{
			gubReservedGraphicType = 0u;
		}

		BOOLEAN IsActive() noexcept
		{
			return (gubReservedGraphicType != 0u) ? TRUE : FALSE;
		}

		UINT8 GetGraphicType() noexcept
		{
			return gubReservedGraphicType;
		}

		UINT8 GetEffectiveNumPItems() noexcept
		{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
			const UINT8 ubBase = gGameExternalOptions.ubNumPItems;
			return ComputeEffectiveNumPItems(ubBase, gubReservedGraphicType);
#else
			return ComputeEffectiveNumPItems(gubBaseNumPItems, gubReservedGraphicType);
#endif
		}

		const char* GetInterfaceSheetPath() noexcept
		{
			return kInterfaceSheetPath;
		}

		const char* GetInterfacePngPattern() noexcept
		{
			return kInterfacePngPattern;
		}

		const char* GetTilesetSheetFilename() noexcept
		{
			return kTilesetSheetFilename;
		}

		BOOLEAN HasBigItemSprite(UINT16 usGraphicNum)
		{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
			CHAR8 szPath[96];
			const char* const ext = g_bUsePngItemImages ? ".png" : ".sti";
			if (!FormatBigItemPath(usGraphicNum, ext, szPath, sizeof(szPath)))
			{
				return FALSE;
			}
			return FileExists(szPath);
#else
			(void)usGraphicNum;
			return FALSE;
#endif
		}
	}
}
