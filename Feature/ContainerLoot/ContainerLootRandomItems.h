#ifndef __CONTAINER_LOOT_RANDOM_ITEMS_H
#define __CONTAINER_LOOT_RANDOM_ITEMS_H

#include "Types.h"

// travnik: выбор предмета из класса RandomItem.xml с фильтром по coolness.
class ContainerLootRandomItems
{
public:
	static BOOLEAN Pick(UINT16 usClass, UINT8 ubMaxCoolness, UINT16* pusItem);

	// travnik: проверка класса без выбора предмета и без расхода RNG.
	static BOOLEAN HasCandidates(UINT16 usClass, UINT8 ubMaxCoolness);

	// travnik: минимальный coolness валидного кандидата; 0xFF — кандидатов нет.
	static UINT8 MinCandidateCoolness(UINT16 usClass);
};

#endif
