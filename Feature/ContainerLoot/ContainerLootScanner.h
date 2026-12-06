#ifndef __CONTAINER_LOOT_SCANNER_H
#define __CONTAINER_LOOT_SCANNER_H

#include "Feature/ContainerLoot/ContainerLootTypes.h"

// travnik: сканер карты. На этапе 0-1 он только собирает debug-аудит структур,
// чтобы определить, какие usIndex/tileset соответствуют контейнерам, пропсам,
// машинам и природным объектам. Полный сбор Site'ов появится на этапе 2.
class ContainerLootScanner
{
public:
	static void DumpSectorAudit(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ);

	// travnik: этап 2 — собрать кандидатов на лут в ctx.sites.
	// Шансы и выбор предметов здесь не считаются — это делает Lua.
	static void CollectSites(ContainerLootData::Context& ctx);

	// travnik: true when the tile contains a stash prop from the object layer.
	static BOOLEAN HasStashObjectAtGrid(INT32 gridNo, UINT8 ubLevel);

	// travnik: anchor (minimum gridNo) of the connected stash-prop component that
	// travnik: contains gridNo. Returns gridNo itself when it is not a stash tile.
	static INT32 FindStashAnchor(INT32 gridNo, UINT8 ubLevel);

	// travnik: debug-проход по всем картам для каталога tileset + usIndex.
	static void ScanAllMaps();
};

#endif
