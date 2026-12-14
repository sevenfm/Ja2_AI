#ifndef __SQUAD_BIVOUAC_COMPAT_H
#define __SQUAD_BIVOUAC_COMPAT_H

#include "Types.h"

// travnik: шим совместимости для inline-блока биваков отрядов из соседней сборки.
// travnik: Соседняя сборка (версия сейва SQUAD_BIVOUAC_SAVEGAME) пишет
// travnik: самоописывающийся блок биваков сразу после squad info. В этой сборке
// travnik: фичи биваков нет, поэтому блок пропускается при загрузке (данные
// travnik: теряются), а при сохранении пишется пропускаемая заглушка, чтобы
// travnik: собственные сейвы оставались читаемыми в соседней сборке.

class SquadBivouacCompat
{
public:
	// travnik: пропустить блок при загрузке; FALSE при рассинхроне/повреждении потока.
	static BOOLEAN SkipBlock(HWFILE hFile);

	// travnik: записать заглушку, которую соседняя сборка пропускает через FileSeek.
	static BOOLEAN WritePlaceholder(HWFILE hFile);
};

#endif
