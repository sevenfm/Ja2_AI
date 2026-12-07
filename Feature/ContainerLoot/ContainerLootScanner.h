#ifndef __CONTAINER_LOOT_SCANNER_H
#define __CONTAINER_LOOT_SCANNER_H

#include "Feature/ContainerLoot/ContainerLootTypes.h"

#include <vector>

// travnik: сканер карты. Собирает кандидатов на лут (ctx.sites) из структур и
// object-слоя. Шансы и выбор предметов здесь не считаются — это делает Lua.
class ContainerLootScanner
{
public:
	// travnik: собрать кандидатов на лут в ctx.sites.
	static void CollectSites(ContainerLootData::Context& ctx);

	// travnik: all gridNos of the connected same-image stash-prop component that
	// travnik: contains gridNo, in ascending order. Empty when gridNo is not a
	// travnik: stash tile. The UI uses it to find the component tile that holds
	// travnik: the loot pool, so clicking any tile of a multi-tile prop works.
	static void CollectStashComponentGrids(INT32 gridNo, UINT8 ubLevel, std::vector<INT32>& out);

	// travnik: debug-проход по всем картам для каталога tileset + usIndex.
	static void ScanAllMaps();
};

#endif
