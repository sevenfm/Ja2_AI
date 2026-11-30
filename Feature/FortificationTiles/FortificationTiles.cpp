#include "Feature/FortificationTiles/FortificationTiles.h"

#include <stdio.h>
#include <string.h>

#include "GameSettings.h"
#include "TileDat.h"
#include "WorldDat.h"
#include "tiledef.h"
#include "worlddef.h"
#include "Tile Surface.h"
#include "Shade Table Util.h"
#include "Item Types.h"
#include "FileMan.h"

// travnik: у AddTileSurface нет объявления в заголовке, поэтому объявляем здесь
extern BOOLEAN AddTileSurface( STR8 cFilename, UINT32 ubType, UINT8 ubTilesetID, BOOLEAN fGetFromRoot );

// travnik: имена файлов и лимиты вынесены в константы
static const char SANDBAG_FILE_NAME[] = "sandbag.sti";
static const char CONCERTINA_FILE_NAME[] = "spot_1.sti";
static const UINT32 FORTIFICATION_EXTRA_TYPE_COUNT = 2;
static const UINT32 FORTIFICATION_MAX_TILES = 10;
static const UINT32 FORTIFICATION_TILE_RESERVE = FORTIFICATION_MAX_TILES * FORTIFICATION_EXTRA_TYPE_COUNT;

BOOLEAN FortificationTiles::gbSurfacesReady = FALSE;

void FortificationTiles::OnInit()
{
	if ( !IsEnabled() )
	{
		return;
	}

	// travnik: задаём ёмкость и имена новых типов до создания базы тайлов
	gNumTilesPerType[ FORTIFICATION_SANDBAG ] = (UINT16)FORTIFICATION_MAX_TILES;
	gNumTilesPerType[ FORTIFICATION_CONCERTINA ] = (UINT16)FORTIFICATION_MAX_TILES;
	gTileSurfaceName[ FORTIFICATION_SANDBAG ] = const_cast<STR>( "FORTIFICATION_SANDBAG" );
	gTileSurfaceName[ FORTIFICATION_CONCERTINA ] = const_cast<STR>( "FORTIFICATION_CONCERTINA" );

	ReserveTileDatabaseCapacity();
}

BOOLEAN FortificationTiles::IsEnabled()
{
	return gGameExternalOptions.fFortificationAnywhere;
}

UINT32 FortificationTiles::GetExtraTypeCount()
{
	return FORTIFICATION_EXTRA_TYPE_COUNT;
}

UINT32 FortificationTiles::GetExtraType(UINT32 uiIndex)
{
	if ( uiIndex == 0 )
	{
		return FORTIFICATION_SANDBAG;
	}

	if ( uiIndex == 1 )
	{
		return FORTIFICATION_CONCERTINA;
	}

	return FORTIFICATION_SANDBAG;
}

BOOLEAN FortificationTiles::IsExtraType(UINT32 uiType)
{
	return (BOOLEAN)( uiType == FORTIFICATION_SANDBAG || uiType == FORTIFICATION_CONCERTINA );
}

BOOLEAN FortificationTiles::IsValidType(UINT32 uiType)
{
	if ( uiType < (UINT32)giNumberOfTileTypes )
	{
		return TRUE;
	}

	if ( IsExtraType( uiType ) )
	{
		return (BOOLEAN)( gTileSurfaceArray[ uiType ] != NULL );
	}

	return FALSE;
}

BOOLEAN FortificationTiles::LoadSurfaces()
{
	BOOLEAN fSandbag = FALSE;
	BOOLEAN fConcertina = FALSE;

	if ( !IsEnabled() )
	{
		gbSurfacesReady = FALSE;
		return FALSE;
	}

	fSandbag = LoadSingleSurface( FORTIFICATION_SANDBAG, SANDBAG_FILE_NAME );
	fConcertina = LoadSingleSurface( FORTIFICATION_CONCERTINA, CONCERTINA_FILE_NAME );

	gbSurfacesReady = (BOOLEAN)( fSandbag && fConcertina );
	return gbSurfacesReady;
}

BOOLEAN FortificationTiles::LoadSingleSurface(UINT32 uiType, const char* szFileName)
{
	CHAR8 szPath[ 64 ];

	// travnik: AddTileSurface ищет файл относительно TILESETS\<id>\, поэтому проверяем
	// travnik: наличие именно там, чтобы не сорвать загрузку карты
	sprintf( szPath, "TILESETS\\%d\\%s", TLS_GENERIC_1, szFileName );
	if ( !FileExists( szPath ) )
	{
		return FALSE;
	}

	if ( !AddTileSurface( (STR8)szFileName, uiType, (UINT8)TLS_GENERIC_1, FALSE ) )
	{
		return FALSE;
	}

	RegisterGenericSurface( uiType, szFileName );
	return TRUE;
}

void FortificationTiles::RegisterGenericSurface(UINT32 uiType, const char* szFileName)
{
	strncpy( TileSurfaceFilenames[ uiType ], szFileName, sizeof( TileSurfaceFilenames[ uiType ] ) - 1 );
	TileSurfaceFilenames[ uiType ][ sizeof( TileSurfaceFilenames[ uiType ] ) - 1 ] = '\0';

	strncpy( gTilesets[ TLS_GENERIC_1 ].TileSurfaceFilenames[ uiType ], szFileName, sizeof( gTilesets[ TLS_GENERIC_1 ].TileSurfaceFilenames[ uiType ] ) - 1 );
	gTilesets[ TLS_GENERIC_1 ].TileSurfaceFilenames[ uiType ][ sizeof( gTilesets[ TLS_GENERIC_1 ].TileSurfaceFilenames[ uiType ] ) - 1 ] = '\0';
}

BOOLEAN FortificationTiles::FindTileType(UINT32 uiFlag, UINT32& uiType)
{
	UINT32 uiCandidate = FORTIFICATION_SANDBAG;

	if ( !IsEnabled() )
	{
		return FALSE;
	}

	if ( ( uiFlag & CONCERTINA ) != 0 )
	{
		uiCandidate = FORTIFICATION_CONCERTINA;
	}

	if ( gTileSurfaceArray[ uiCandidate ] == NULL )
	{
		return FALSE;
	}

	if ( gTilesets[ TLS_GENERIC_1 ].TileSurfaceFilenames[ uiCandidate ][ 0 ] == 0 )
	{
		return FALSE;
	}

	uiType = uiCandidate;
	return TRUE;
}

void FortificationTiles::ReserveTileDatabaseCapacity()
{
	// travnik: новые типы добавляются после основного диапазона giNumberOfTileTypes,
	// travnik: поэтому расширяем границу валидных индексов gTileDatabase
	if ( giNumberOfTiles + (INT32)FORTIFICATION_TILE_RESERVE < (INT32)NUMBEROFTILES )
	{
		giNumberOfTiles += (INT32)FORTIFICATION_TILE_RESERVE;
	}
}
