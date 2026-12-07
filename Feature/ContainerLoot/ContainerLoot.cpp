#include <fstream>
#include <stdio.h>
#include <set>
#include <vector>

#include "Feature/ContainerLoot/ContainerLoot.h"
#include "Feature/ContainerLoot/ContainerLootTypes.h"
#include "Feature/ContainerLoot/ContainerLootScanner.h"
#include "Feature/ContainerLoot/ContainerLootLua.h"
#include "Feature/ContainerLoot/ContainerLootSpawner.h"
#include "Feature/ContainerLoot/ContainerLootSectorContext.h"
#include "Feature/ContainerLoot/ContainerLootXml.h"
#include "Feature/ContainerLoot/ContainerLootSecurity.h"
#include "Campaign Types.h"
#include "Tactical Save.h"
#include "Overhead.h"
#include "Map Information.h"
#include "Sys Globals.h"
#include "Meanwhile.h"
#include "connect.h"
#include "GameSettings.h"
#include "strategic.h"
#include "strategicmap.h"
#include "mapscreen.h"
#include "Handle Items.h"
#include "World Items.h"
#include "Soldier Control.h"
#include "structure.h"
#include "Random.h"

namespace
{
	// travnik: name of the diagnostic log written by Trace()/FlushTrace().
	const char* const CONTAINER_LOOT_LOG_FILE = "ContainerLoot_debug.log";

	// travnik: keep the debug log open so Trace() does not reopen it per line.
	// travnik: opened lazily by OpenTraceLog() only while AUDIT_LOG is on, so the
	// travnik: file is never created on disk when the audit log is disabled.
	std::ofstream sTraceLog;

	// travnik: open the log on first write; never called from CloseTraceLog().
	void OpenTraceLog()
	{
		if (!sTraceLog.is_open())
			sTraceLog.open(CONTAINER_LOOT_LOG_FILE, std::ios::out | std::ios::app);
	}

	// travnik: flush and release the log handle (used when AUDIT_LOG turns off).
	// travnik: must not open the stream, otherwise an empty file is created even
	// travnik: when AUDIT_LOG is FALSE.
	void CloseTraceLog()
	{
		if (sTraceLog.is_open())
		{
			sTraceLog.flush();
			sTraceLog.close();
		}
	}

	// travnik: stable per-campaign seed; persisted through GENERAL_SAVE_INFO::uiSeedNumber.
	UINT32 sCampaignSeed = 0;

#if CONTAINER_LOOT_SCAN_ALL_MAPS
	BOOLEAN sScanAllMapsDone = FALSE;
#endif

#if CONTAINER_LOOT_FORCE_REGENERATE
	std::set<INT32> sForcedRegeneratedSectors;
#endif
}

// travnik: временный диагностический лог. Пишется в рабочую директорию игры
// только при включённом [Tactical container loot] AUDIT_LOG в Ja2_Options.ini.
void ContainerLoot::Trace(const char* message)
{
	if (!gGameExternalOptions.fContainerLootAuditLog)
		return;

	OpenTraceLog();
	if (sTraceLog)
	{
		sTraceLog << message << '\n';
	}
}

void ContainerLoot::FlushTrace()
{
	if (!gGameExternalOptions.fContainerLootAuditLog)
	{
		// travnik: AUDIT_LOG may have been turned off; release the handle.
		CloseTraceLog();
		return;
	}

	// travnik: only flush an already-open log; do not create the file here.
	if (sTraceLog.is_open())
	{
		sTraceLog.flush();
	}
}

void ContainerLoot::SetCampaignSeed(UINT32 seed)
{
	sCampaignSeed = seed;
}

UINT32 ContainerLoot::GetCampaignSeed()
{
	return sCampaignSeed;
}

UINT32 ContainerLoot::CreateCampaignSeed()
{
	// travnik: NewRandom() uses an int uniform distribution; splitting the seed
	// into 16-bit chunks avoids the invalid UINT32_MAX range.
	const UINT32 chunkSize = 0x10000;
	UINT32 seed = ((UINT32)Random(chunkSize) << 16) | (UINT32)Random(chunkSize);
	if (seed == 0)
		seed = 1;

	return seed;
}

void ContainerLoot::Reset()
{
	sCampaignSeed = 0;

#if CONTAINER_LOOT_SCAN_ALL_MAPS
	sScanAllMapsDone = FALSE;
#endif

#if CONTAINER_LOOT_FORCE_REGENERATE
	sForcedRegeneratedSectors.clear();
#endif

	// travnik: reset every module that may gain process-wide state.
	ContainerLootLua::Reset();
	ContainerLootSpawner::Reset();
	FlushTrace();
}

void ContainerLoot::ScanAllMapsOnce()
{
#if CONTAINER_LOOT_SCAN_ALL_MAPS
	if (sScanAllMapsDone)
		return;

	if (gTacticalStatus.uiFlags & LOADING_SAVED_GAME)
		return;

	if (gfWorldLoaded)
		return;

	sScanAllMapsDone = TRUE;
	Trace("ScanAllMapsOnce: begin");
	ContainerLootScanner::ScanAllMaps();
	Trace("ScanAllMapsOnce: end");
#endif
}

void ContainerLoot::ProcessSector(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ)
{
	CHAR8 trace[256];
	CONTAINER_LOOT_TRACE_FORMAT(trace, "ProcessSector: enter %c%d z=%d enabled=%d iniEnabled=%d audit=%d allowVisited=%d forceRegen=%d seed=%u",
		(CHAR8)(sSectorY + 'A' - 1), sSectorX, bSectorZ,
		(int)CONTAINER_LOOT_ENABLED, gGameExternalOptions.fEnableContainerLoot ? 1 : 0,
		gGameExternalOptions.fContainerLootAuditLog ? 1 : 0,
		gGameExternalOptions.fContainerLootAllowVisitedSectors ? 1 : 0, (int)CONTAINER_LOOT_FORCE_REGENERATE,
		GetCampaignSeed());
	Trace(trace);

#if !CONTAINER_LOOT_ENABLED
	// travnik: контрольная сборка — фича полностью выключена
	(void)sSectorX;
	(void)sSectorY;
	(void)bSectorZ;
	Trace("ProcessSector: skipped — CONTAINER_LOOT_ENABLED is FALSE");
	return;
#else
	// container_loot: runtime master switch from Ja2_Options.ini [Tactical container loot] ENABLE_CONTAINER_LOOT.
	if (!gGameExternalOptions.fEnableContainerLoot)
	{
		Trace("ProcessSector: skipped — ENABLE_CONTAINER_LOOT is FALSE");
		return;
	}
	// travnik: защита от невалидных координат. GetSectorFlagStatus использует
	// макрос SECTOR() с AssertGE/AssertLE, поэтому сюда нельзя передавать 0,
	// -1 или координаты за пределами карты.
	if (sSectorX < MINIMUM_VALID_X_COORDINATE || sSectorX > MAXIMUM_VALID_X_COORDINATE ||
		sSectorY < MINIMUM_VALID_Y_COORDINATE || sSectorY > MAXIMUM_VALID_Y_COORDINATE ||
		bSectorZ < MINIMUM_VALID_Z_COORDINATE || bSectorZ > MAXIMUM_VALID_Z_COORDINATE)
	{
		Trace("ProcessSector: skipped — invalid sector coordinates");
		return;
	}

	if (gTacticalStatus.uiFlags & LOADING_SAVED_GAME)
	{
		Trace("ProcessSector: skipped — LOADING_SAVED_GAME");
		return;
	}

	if (!gfWorldLoaded)
	{
		Trace("ProcessSector: skipped — world is not loaded");
		return;
	}

	if (gfEditMode)
	{
		Trace("ProcessSector: skipped — editor mode");
		return;
	}

	if (is_networked)
	{
		Trace("ProcessSector: skipped — multiplayer");
		return;
	}

	if (AreInMeanwhile())
	{
		Trace("ProcessSector: skipped — meanwhile");
		return;
	}

	// travnik: уже посещённые сектора не трогаем — это защита старых сейвов
	// и повторного захода. [Tactical container loot] ALLOW_VISITED_SECTORS
	// в Ja2_Options.ini разрешает тестовую генерацию в посещённых секторах.
	if (!gGameExternalOptions.fContainerLootAllowVisitedSectors)
	{
		if (GetSectorFlagStatus(sSectorX, sSectorY, bSectorZ, SF_ALREADY_LOADED))
		{
			Trace("ProcessSector: skipped — SF_ALREADY_LOADED");
			return;
		}
	}

#if CONTAINER_LOOT_FORCE_REGENERATE
	// travnik: один раз за запуск игры сбрасываем флаг для каждого сектора,
	// чтобы можно было проверить лут в уже сгенерированном секторе.
	const INT32 sectorId = (INT32)SECTOR(sSectorX, sSectorY) + ((INT32)bSectorZ * 256);
	if (sForcedRegeneratedSectors.find(sectorId) == sForcedRegeneratedSectors.end())
	{
		ContainerLootSecurity::ClearGeneratedForSector(sSectorX, sSectorY, bSectorZ);
		ReSetSectorFlag(sSectorX, sSectorY, (UINT8)bSectorZ, SF_CONTAINER_LOOT_GENERATED);
		sForcedRegeneratedSectors.insert(sectorId);
		Trace("ProcessSector: debug force reset SF_CONTAINER_LOOT_GENERATED");
	}
#endif

	if (GetSectorFlagStatus(sSectorX, sSectorY, bSectorZ, SF_CONTAINER_LOOT_GENERATED))
	{
		Trace("ProcessSector: skipped — SF_CONTAINER_LOOT_GENERATED");
		return;
	}

	ContainerLootData::Context ctx;
	ContainerLootSectorContext::Resolve(sSectorX, sSectorY, bSectorZ, ctx);

	CONTAINER_LOOT_TRACE_FORMAT(trace, "ProcessSector: context type=%s tags=%d progress=%d/%d coolness=%d difficulty=%d threat=%d wealth=%d traffic=%d enemy=%d day=%d",
		ctx.sectorType.c_str(), (INT32)ctx.sectorTags.size(), (INT32)ctx.progress, (INT32)ctx.currentProgress,
		(INT32)ctx.sectorCoolness, (INT32)ctx.difficulty, (INT32)ctx.threat, (INT32)ctx.wealth,
		(INT32)ctx.traffic, ctx.enemyControlled ? 1 : 0, (INT32)ctx.worldDay);
	Trace(trace);

	if (!ContainerLootXml::EnsureLoaded(ctx.profiles, ctx.lootTypes, ctx.securityProfiles, ctx.sectorSecurity))
	{
		Trace("ProcessSector: EnvironmentLoot.xml is not loaded — loot generation disabled");
		FlushTrace();
		return;
	}

	ContainerLootScanner::CollectSites(ctx);

	INT32 openSites = 0;
	INT32 hiddenSites = 0;
	for (std::vector<ContainerLootData::Site>::const_iterator it = ctx.sites.begin(); it != ctx.sites.end(); ++it)
	{
		if (it->canOpen) ++openSites;
		if (it->canHide) ++hiddenSites;
	}

	std::vector<ContainerLootData::PlanEntry> plan;
	const BOOLEAN luaOk = ContainerLootLua::Generate(ctx, plan);
	BOOLEAN spawnOk = FALSE;
	if (luaOk)
	{
		spawnOk = ContainerLootSpawner::Apply(ctx, plan);
	}

	CONTAINER_LOOT_TRACE_FORMAT(trace, "ProcessSector: sites=%d open=%d hidden=%d plan=%d lua=%d spawn=%d",
		(INT32)ctx.sites.size(), openSites, hiddenSites,
		(INT32)plan.size(), luaOk ? 1 : 0, spawnOk ? 1 : 0);
	Trace(trace);
	FlushTrace();
#endif
}

// travnik: при открытии не-дверного openable-контейнера принудительно
// возвращаем пул в VISIBLE. В r7609 для таких структур нет полной поддержки
// замков, поэтому штатная смена структуры не всегда вызывает
// SetItemPoolVisibilityOn. Пул ищем и на сетке клика, и на базовой сетке.
BOOLEAN ContainerLoot::OnContainerOpening(SOLDIERTYPE* pSoldier, INT32 sGridNo, TAG_STRUCTURE* pStructure)
{
#if !CONTAINER_LOOT_ENABLED
	(void)pSoldier;
	(void)sGridNo;
	(void)pStructure;
	return TRUE;
#else
	// container_loot: runtime master switch from Ja2_Options.ini [Tactical container loot] ENABLE_CONTAINER_LOOT.
	if (!gGameExternalOptions.fEnableContainerLoot)
		return TRUE;

	if (pStructure == NULL)
		return TRUE;

	if (!(pStructure->fFlags & STRUCTURE_OPENABLE))
		return TRUE;

	// travnik: only the player opens loot containers; switches are not loot sites.
	if (pSoldier == NULL || pSoldier->bTeam != gbPlayerNum)
		return TRUE;

	if (pStructure->fFlags & STRUCTURE_SWITCH)
		return TRUE;

	// travnik: структура уже открыта — это закрытие, видимость не трогаем.
	if (pStructure->fFlags & STRUCTURE_OPEN)
		return TRUE;

	INT32 grids[3] = { sGridNo, pStructure->sGridNo, -1 };
	STRUCTURE* pBase = FindBaseStructure(pStructure);
	if (pBase != NULL)
		grids[2] = pBase->sGridNo;

	// travnik: the structure's cube offset is authoritative for its item pool level.
	const UINT8 ubLevel = (pStructure->sCubeOffset >= STRUCTURE_ON_ROOF) ? 1 : 0;
	UINT8 levels[1] = { ubLevel };

	std::set<INT32> visited;
	for (int gridIndex = 0; gridIndex < 3; ++gridIndex)
	{
		if (grids[gridIndex] < 0 || grids[gridIndex] >= WORLD_MAX)
			continue;

		// travnik: only the structure's own level is valid; levels has exactly one entry.
		for (int levelIndex = 0; levelIndex < 1; ++levelIndex)
		{
			const INT32 key = grids[gridIndex] * 4 + levels[levelIndex];
			if (!visited.insert(key).second)
				continue;

			ITEM_POOL* pItemPool = NULL;
			if (!GetItemPool(grids[gridIndex], &pItemPool, levels[levelIndex]) || pItemPool == NULL)
				continue;

			// travnik: reveal only items hidden inside the opened object; never
			// HIDDEN_ITEM/BURIED_ITEM that may exist in a map-authored pool.
			const BOOLEAN changed = SetItemPoolVisibilityOn(pItemPool, HIDDEN_IN_OBJECT, TRUE);

			INT32 revealed = 0;
			for (ITEM_POOL* p = pItemPool; p != NULL; p = p->pNext)
			{
				if (p->iItemIndex < 0 || p->iItemIndex >= (INT32)gWorldItems.size())
					continue;

				WORLDITEM& worldItem = gWorldItems[p->iItemIndex];

				// travnik: reveal only items spawned by ContainerLoot. Map-authored
				// container items keep their original WORLD_ITEM_DONTRENDER state.
				if (!(worldItem.usFlags & WORLD_ITEM_CONTAINER_LOOT) &&
					!(p->usFlags & WORLD_ITEM_CONTAINER_LOOT))
					continue;

				if (worldItem.bVisible != VISIBLE)
					continue;

				worldItem.usFlags &= ~WORLD_ITEM_DONTRENDER;
				p->usFlags &= ~WORLD_ITEM_DONTRENDER;
				++revealed;
			}

			CHAR8 trace[192];
			CONTAINER_LOOT_TRACE_FORMAT(trace, "OnContainerOpening: grid=%d level=%d changed=%d revealed=%d",
				grids[gridIndex], (INT32)levels[levelIndex], changed ? 1 : 0, revealed);
			Trace(trace);
		}
	}

	return TRUE;
#endif
}

BOOLEAN ContainerLoot::FindObjectStashLootGrid(INT32 sGridNo, UINT8 ubLevel, INT32* pLootGridNo)
{
#if !CONTAINER_LOOT_ENABLED
	(void)sGridNo;
	(void)ubLevel;
	(void)pLootGridNo;
	return FALSE;
#else
	if (pLootGridNo == NULL || !gGameExternalOptions.fEnableContainerLoot)
		return FALSE;

	if (sGridNo < 0 || sGridNo >= WORLD_MAX)
		return FALSE;

	// travnik: a searchable pool is either a normal visible pool or one that
	// travnik: contains HIDDEN_ITEM (object-layer stash loot). Loot sealed inside a
	// travnik: closed container is HIDDEN_IN_OBJECT and must stay concealed here.
	ITEM_POOL* pItemPool = NULL;
	const BOOLEAN hasPool = GetItemPool(sGridNo, &pItemPool, ubLevel) &&
		(ITEMPOOL_VISIBLE(pItemPool) || DoesItemPoolContainAnyHiddenItems(pItemPool));
	if (hasPool)
	{
		*pLootGridNo = sGridNo;
		return TRUE;
	}

	// travnik: otherwise the loot may live on another tile of the same multi-tile
	// travnik: stash component, so search the whole component for a searchable pool
	// travnik: instead of only the min-gridNo anchor.
	std::vector<INT32> component;
	ContainerLootScanner::CollectStashComponentGrids(sGridNo, ubLevel, component);
	for (std::vector<INT32>::const_iterator it = component.begin(); it != component.end(); ++it)
	{
		if (*it == sGridNo)
			continue;

		ITEM_POOL* pComponentPool = NULL;
		if (!GetItemPool(*it, &pComponentPool, ubLevel))
			continue;

		if (!ITEMPOOL_VISIBLE(pComponentPool) &&
			!DoesItemPoolContainAnyHiddenItems(pComponentPool))
			continue;

		*pLootGridNo = *it;
		return TRUE;
	}

	return FALSE;
#endif
}
