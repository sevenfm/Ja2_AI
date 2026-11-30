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

	// travnik: Догрузка поверхностей в конце LoadTileSurfaces().
	static BOOLEAN LoadSurfaces();

	// travnik: Поиск типа фортификации для BuildFortification(), если штатный
	// travnik: поиск по текущему тайлсету и Generic 1 ничего не нашёл.
	static BOOLEAN FindTileType(UINT32 uiFlag, UINT32& uiType);

private:
	// travnik: Загрузка одной поверхности из Tilesets\0 с проверкой наличия файла.
	static BOOLEAN LoadSingleSurface(UINT32 uiType, const char* szFileName);

	// travnik: Резерв индексов gTileDatabase под новые типы.
	static void ReserveTileDatabaseCapacity();

	// travnik: Регистрация имени файла в Generic 1 для GetNameToTileSet() и
	// travnik: RemoveFortification()/FortificationExists().
	static void RegisterGenericSurface(UINT32 uiType, const char* szFileName);

	// travnik: Признак успешной загрузки обеих поверхностей.
	static BOOLEAN gbSurfacesReady;
};

#endif
