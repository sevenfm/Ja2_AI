#ifndef __FORTIFICATION_TILES_H
#define __FORTIFICATION_TILES_H

#include "types.h"

// travnik: отдельная фича загрузки фортификаций (мешков с песком и колючей
// travnik: проволоки) в любом секторе. Новые типы тайлов добавляются в конец
// travnik: TileTypeDefines, поэтому существующие индексы карт и сейвов не сдвигаются.
class FortificationTiles
{
public:
	// travnik: вызывается после InitEngineTilesets() при инициализации мира.
	static void OnInit();

	// travnik: признак того, что фича включена в настройках.
	static BOOLEAN IsEnabled();

	// travnik: обе поверхности (мешок и проволока) загружены.
	static BOOLEAN AreSurfacesLoaded();

	// travnik: количество и индекс дополнительных типов тайлов.
	static UINT32 GetExtraTypeCount();
	static UINT32 GetExtraType(UINT32 uiIndex);

	// travnik: проверка, что тип относится к нашим дополнительным типам.
	static BOOLEAN IsExtraType(UINT32 uiType);

	// travnik: проверка допустимости типа для функций tiledef.cpp.
	static BOOLEAN IsValidType(UINT32 uiType);

	// travnik: список типов для циклов, которые должны обходить и дополнительные типы.
	static UINT32 GetProcessingTypeCount();
	static UINT32 GetProcessingType(UINT32 uiIndex);

	// travnik: догрузка поверхностей в конце LoadTileSurfaces().
	static BOOLEAN LoadSurfaces();

	// travnik: возвращает тип фортификации для BuildFortification() или 0.
	static UINT32 GetFortificationType(UINT32 uiFlag);

	// travnik: короткие хелперы для legacy-хуков в worlddef.cpp.
	static void BuildShadeTables();
	static void DestroyShadeTables();
	static void DestroySurfaces();

private:
	// travnik: идемпотентная инициализация типов, имён и резерва gTileDatabase.
	static BOOLEAN EnsureInitialized();

	// travnik: загрузка одной поверхности из Tilesets\0 с проверкой наличия файла.
	static BOOLEAN LoadSingleSurface(UINT32 uiType, const char* szSurfaceFile, const char* szLegacyFile);

	// travnik: имя для кэша shade-таблиц (уникальное) и legacy-имя для распознавания.
	static void RegisterSurfaceNames(UINT32 uiType, const char* szSurfaceFile, const char* szLegacyFile);

	// travnik: резерв индексов gTileDatabase под новые типы.
	static void ReserveTileDatabaseCapacity();

	// travnik: признак выполнения инициализации в текущем мире.
	static BOOLEAN gbInitialized;
};

#endif
