#include <cassert>
#include <cstdio>
#include <cstring>

#include "Feature/FortificationTiles/FortificationTiles.h"

#include "GameSettings.h"
#include "TileDat.h"
#include "WorldDat.h"
#include "tiledef.h"
#include "worlddef.h"
#include "Tile Surface.h"
#include "lighting.h"
#include "vobject.h"
#include "Item Types.h"
#include "FileMan.h"

// travnik: флаг перезагрузки поверхности объявлен в worlddef.cpp
extern INT8 gbNewTileSurfaceLoaded[NUMBEROFTILETYPES];
extern CHAR8 TileSurfaceFilenames[NUMBEROFTILETYPES][32];
#ifdef JA2EDITOR
#include "EditorMapInfo.h"
#endif

namespace
{
	// travnik: v120 (VS2013) не поддерживает constexpr, поэтому обычный const
	const UINT32 kExtraTypeCount = 2;
	const UINT32 kMaxTiles = 10;
	const UINT32 kTileReserve = kMaxTiles * kExtraTypeCount;

	const UINT32 kExtraTypes[kExtraTypeCount] =
	{
		FORTIFICATION_SANDBAG,
		FORTIFICATION_CONCERTINA
	};

	const char* const kSurfaceFiles[kExtraTypeCount] =
	{
		"fort_sandbag.sti",
		"fort_spot_1.sti"
	};

	// travnik: legacy-имена нужны для FindConcertina/RemoveFortification/FortificationExists
	const char* const kLegacyFiles[kExtraTypeCount] =
	{
		"sandbag.sti",
		"spot_1.sti"
	};

	const char* const kShadeNames[kExtraTypeCount] =
	{
		"FORTIFICATION_SANDBAG",
		"FORTIFICATION_CONCERTINA"
	};
}

BOOLEAN FortificationTiles::gbInitialized = FALSE;

void FortificationTiles::OnInit()
{
	// travnik: InitializeWorld() вызывается заново для каждого мира
	gbInitialized = FALSE;
	EnsureInitialized();
}

BOOLEAN FortificationTiles::IsEnabled()
{
	return gGameExternalOptions.fFortificationAnywhere;
}

BOOLEAN FortificationTiles::AreSurfacesLoaded()
{
	return static_cast<BOOLEAN>(gTileSurfaceArray[FORTIFICATION_SANDBAG] != NULL
		&& gTileSurfaceArray[FORTIFICATION_CONCERTINA] != NULL);
}

UINT32 FortificationTiles::GetExtraTypeCount()
{
	return kExtraTypeCount;
}

UINT32 FortificationTiles::GetExtraType(UINT32 uiIndex)
{
	assert(uiIndex < kExtraTypeCount);
	return kExtraTypes[uiIndex < kExtraTypeCount ? uiIndex : 0];
}

BOOLEAN FortificationTiles::IsExtraType(UINT32 uiType)
{
	for (UINT32 i = 0; i < kExtraTypeCount; ++i)
	{
		if (uiType == kExtraTypes[i])
		{
			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN FortificationTiles::IsValidType(UINT32 uiType)
{
	if (uiType < static_cast<UINT32>(giNumberOfTileTypes))
	{
		return TRUE;
	}

	if (IsExtraType(uiType))
	{
		// travnik: дополнительный тип валиден только когда фича включена и обе поверхности загружены
		return static_cast<BOOLEAN>(IsEnabled() && AreSurfacesLoaded());
	}

	return FALSE;
}

UINT32 FortificationTiles::GetProcessingTypeCount()
{
	if (!IsEnabled() || !AreSurfacesLoaded())
	{
		return static_cast<UINT32>(giNumberOfTileTypes);
	}

	return static_cast<UINT32>(giNumberOfTileTypes) + kExtraTypeCount;
}

UINT32 FortificationTiles::GetProcessingType(UINT32 uiIndex)
{
	if (uiIndex < static_cast<UINT32>(giNumberOfTileTypes))
	{
		return uiIndex;
	}

	const UINT32 uiExtraIndex = uiIndex - static_cast<UINT32>(giNumberOfTileTypes);
	assert(uiExtraIndex < kExtraTypeCount);
	return kExtraTypes[uiExtraIndex < kExtraTypeCount ? uiExtraIndex : 0];
}

BOOLEAN FortificationTiles::EnsureInitialized()
{
	if (!IsEnabled())
	{
		return FALSE;
	}

	if (gbInitialized)
	{
		return TRUE;
	}

	for (UINT32 i = 0; i < kExtraTypeCount; ++i)
	{
		const UINT32 uiType = kExtraTypes[i];

		gNumTilesPerType[uiType] = static_cast<UINT16>(kMaxTiles);
		gTileSurfaceName[uiType] = const_cast<STR>(kShadeNames[i]);
		RegisterSurfaceNames(uiType, kSurfaceFiles[i], kLegacyFiles[i]);
	}

	ReserveTileDatabaseCapacity();
	gbInitialized = TRUE;
	return TRUE;
}

BOOLEAN FortificationTiles::LoadSurfaces()
{
	if (!EnsureInitialized())
	{
		// travnik: фича выключена — освобождаем ранее загруженные поверхности
		DestroySurfaces();
		return FALSE;
	}

	const BOOLEAN fSandbag = LoadSingleSurface(FORTIFICATION_SANDBAG, kSurfaceFiles[0], kLegacyFiles[0]);
	const BOOLEAN fConcertina = LoadSingleSurface(FORTIFICATION_CONCERTINA, kSurfaceFiles[1], kLegacyFiles[1]);

	// travnik: фича атомарна — если хотя бы одной поверхности нет, откатываем обе,
	// travnik: чтобы gTileDatabase и overhead DB не разъезжались по индексам
	if (!fSandbag || !fConcertina)
	{
		DestroySurfaces();
		return FALSE;
	}

	return TRUE;
}

BOOLEAN FortificationTiles::LoadSingleSurface(UINT32 uiType, const char* szSurfaceFile, const char* szLegacyFile)
{
	if (gTileSurfaceArray[uiType] != NULL && gbDefaultSurfaceUsed[uiType])
	{
		// travnik: поверхность уже загружена из Generic 1 — не перезагружаем её
		gbSameAsDefaultSurfaceUsed[uiType] = TRUE;
		RegisterSurfaceNames(uiType, szSurfaceFile, szLegacyFile);
		return TRUE;
	}

	CHAR8 szPath[64];
	// travnik: v120 не имеет std::snprintf — используем _snprintf_s
	_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "TILESETS\\%d\\%s", TLS_GENERIC_1, szSurfaceFile);

	if (!FileExists(szPath))
	{
		return FALSE;
	}

	if (!AddTileSurface(const_cast<STR8>(szSurfaceFile), uiType, static_cast<UINT8>(TLS_GENERIC_1), FALSE))
	{
		return FALSE;
	}

	RegisterSurfaceNames(uiType, szSurfaceFile, szLegacyFile);
	return TRUE;
}

void FortificationTiles::RegisterSurfaceNames(UINT32 uiType, const char* szSurfaceFile, const char* szLegacyFile)
{
	std::strncpy(TileSurfaceFilenames[uiType], szSurfaceFile, sizeof(TileSurfaceFilenames[uiType]) - 1);
	TileSurfaceFilenames[uiType][sizeof(TileSurfaceFilenames[uiType]) - 1] = '\0';

	std::strncpy(gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiType], szLegacyFile, sizeof(gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiType]) - 1);
	gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiType][sizeof(gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiType]) - 1] = '\0';
}

UINT32 FortificationTiles::GetFortificationType(UINT32 uiFlag)
{
	if (!IsEnabled())
	{
		return 0;
	}

	const UINT32 uiCandidate = ((uiFlag & CONCERTINA) != 0) ? FORTIFICATION_CONCERTINA : FORTIFICATION_SANDBAG;

	if (gTileSurfaceArray[uiCandidate] == NULL)
	{
		return 0;
	}

	if (gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiCandidate][0] == 0)
	{
		return 0;
	}

	return uiCandidate;
}

void FortificationTiles::BuildShadeTables()
{
	for (UINT32 i = 0; i < kExtraTypeCount; ++i)
	{
		const UINT32 uiType = kExtraTypes[i];

		if (gTileSurfaceArray[uiType] == NULL)
		{
			continue;
		}

#ifdef JA2EDITOR
		const BOOLEAN fBuild = static_cast<BOOLEAN>(gbNewTileSurfaceLoaded[uiType] || gfEditorForceShadeTableRebuild);
#else
		const BOOLEAN fBuild = static_cast<BOOLEAN>(gbNewTileSurfaceLoaded[uiType]);
#endif
		if (fBuild)
		{
			// sevenfm_AI: generate shade table from active palette and clear dirty flag (1dot13 3205cc0ea)
			CreateTilePaletteTables(gTileSurfaceArray[uiType]->vo);
			gbNewTileSurfaceLoaded[uiType] = FALSE;
		}
	}
}

void FortificationTiles::DestroyShadeTables()
{
	for (UINT32 i = 0; i < kExtraTypeCount; ++i)
	{
		const UINT32 uiType = kExtraTypes[i];

		if (gTileSurfaceArray[uiType] == NULL)
		{
			continue;
		}

#ifdef JA2EDITOR
		const BOOLEAN fDestroy = static_cast<BOOLEAN>(gbNewTileSurfaceLoaded[uiType] || gfEditorForceShadeTableRebuild);
#else
		const BOOLEAN fDestroy = static_cast<BOOLEAN>(gbNewTileSurfaceLoaded[uiType]);
#endif
		if (fDestroy)
		{
			DestroyObjectPaletteTables(gTileSurfaceArray[uiType]->vo);
		}
	}
}

void FortificationTiles::DestroySurfaces()
{
	for (UINT32 i = 0; i < kExtraTypeCount; ++i)
	{
		const UINT32 uiType = kExtraTypes[i];

		if (gTileSurfaceArray[uiType] != NULL)
		{
			DeleteTileSurface(gTileSurfaceArray[uiType]);
			gTileSurfaceArray[uiType] = NULL;
		}
	}
}

void FortificationTiles::ReserveTileDatabaseCapacity()
{
	// travnik: новые типы добавляются после основного диапазона giNumberOfTileTypes,
	// travnik: поэтому расширяем границу валидных индексов gTileDatabase
	if (giNumberOfTiles + static_cast<INT32>(kTileReserve) <= static_cast<INT32>(NUMBEROFTILES))
	{
		giNumberOfTiles += static_cast<INT32>(kTileReserve);
	}
}
