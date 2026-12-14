#ifndef __SAVE_SECTION_TYPES_H
#define __SAVE_SECTION_TYPES_H

#include "Types.h"

// travnik: общие типы фичи SaveSections. Здесь нет игровой логики — только
// описание раскладки секционного хвоста сейва. Секции пишутся после
// замороженного legacy-префикса и позволяют добавлять новые данные, не ломая
// совместимость со старыми сейвами и со старым исполняемым файлом.

namespace SaveSectionsData
{
	// travnik: идентификаторы секций. 0 зарезервирован как невалидный,
	// travnik: SAVE_SECTION_END — терминатор области секций.
	// travnik: используем const вместо enum, чтобы заголовок безопасно
	// travnik: включался и из legacy-файлов в стиле ISO C++03.
	const UINT32 SAVE_SECTION_INVALID = 0x00000000;
	const UINT32 SAVE_SECTION_END     = 0xFFFFFFF0;

	// travnik: заголовок одной секции. Пишется до payload.
	struct SaveSectionHeader
	{
		UINT32 uiId;		// travnik: идентификатор секции
		UINT32 uiVersion;	// travnik: версия конкретной секции (не сейва)
		UINT32 uiSize;		// travnik: размер payload в байтах
	};
}

#endif
