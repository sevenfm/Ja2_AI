#ifndef __FORTIFICATION_TILES_H
#define __FORTIFICATION_TILES_H

#include "types.h"

// travnik: Отдельная фича загрузки фортификаций (мешков с песком и колючей проволоки)
// travnik: в любом секторе. Новые типы тайлов добавляются в конец TileTypeDefines,
// travnik: поэтому существующие индексы карт, сейвов и тайлсетов не сдвигаются.
class FortificationTiles
{
public:
	// travnik: Вызывается после InitEngineTilesets() при инициализации мира.
	static void OnInit();

	// travnik: Признак того, что фича включена в настройках.
	static BOOLEAN IsEnabled();

	// travnik: Количество и индекс дополнительных типов тайлов (для CreateTileDatabase).
	static UINT32 GetExtraTypeCount();
	static UINT32 GetExtraType(UINT32 uiIndex);

	// travnik: Проверка, что тип относится к нашим дополнительным типам.
	static BOOLEAN IsExtraType(UINT32 uiType);

	// travnik: Проверка допустимости типа для функций tiledef.cpp.
	static BOOLEAN IsValidType(UINT32 uiType);

	// travnik: Список типов для циклов, которые должны обходить и дополнительные типы.
	static UINT32 GetProcessingTypeCount();
	static UINT32 GetProcessingType(UINT32 uiIndex);

	// travnik: Догрузка поверхностей в конце LoadTileSurfaces().
	static BOOLEAN LoadSurfaces();

	// travnik: Возвращает тип фортификации для BuildFortification() или 0.
	static UINT32 GetFortificationType(UINT32 uiFlag);

	// travnik: Короткие хелперы для legacy-хуков в worlddef.cpp.
	static void BuildShadeTables();
	static void DestroyShadeTables();
	static void DestroySurfaces();

private:
	// travnik: Идемпотентная инициализация типов, имён и резерва gTileDatabase.
	static BOOLEAN EnsureInitialized();

	// travnik: Загрузка одной поверхности из Tilesets\0 с проверкой наличия файла.
	static BOOLEAN LoadSingleSurface(UINT32 uiType, const char* szSurfaceFile, const char* szLegacyFile);

	// travnik: Имя для кэша shade-таблиц (уникальное) и legacy-имя для распознавания.
	static void RegisterSurfaceNames(UINT32 uiType, const char* szSurfaceFile, const char* szLegacyFile);

	// travnik: Резерв индексов gTileDatabase под новые типы.
	static void ReserveTileDatabaseCapacity();

	// travnik: Признак выполнения инициализации в текущем мире.
	static BOOLEAN gbInitialized;
};

#endif
