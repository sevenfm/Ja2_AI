#ifndef __LEGION2_LUA_H
#define __LEGION2_LUA_H

#include "Types.h"

struct lua_State;

namespace Legion2
{
	// Reference ItemSize values sampled at runtime from the loaded base mod's Item[] table.
	struct BaseModItemSizes
	{
		UINT16 usLetterSize;     // Small/flat items: fits tiny/small/medium/large general vest pockets (e.g. LETTER)
		UINT16 usLocksmithSize;  // Compact tools/documents: fits small/medium/large general vest pockets (e.g. LOCKSMITHKIT)
		UINT16 usFirstAidSize;   // Bulky quest/utility items: fits vest big/utility pockets + packs (e.g. FIRSTAIDKIT)
		UINT16 usMedkitSize;     // Pack-sized fallback & stock-1.13 scale detector (e.g. MEDICKIT)
		UINT16 usPistolSize;     // Handguns: fits pistol holsters + vest pockets (e.g. GLOCK_17)
	};

	// Resolve an appropriate ItemSize for a Lua-defined Legion 2 item against the loaded base mod's pocket scale.
	UINT16 ResolveCustomItemSize(
		bool fHasExplicitSize,
		UINT16 usRawSize,
		UINT32 usItemClass,
		UINT16 usWeight,
		UINT8 ubPerPocket,
		const BaseModItemSizes& refSizes) noexcept;

	// Register all Legion 2 Lua C-API bindings and push globals into an active lua_State.
	void RegisterLuaBindings(lua_State* L);
	void PushLuaGlobals(lua_State* L);

	// Script runners (gracefully no-op when script or optional _Custom.lua is absent).
	void RunCampaignInitScripts();
	void RunStrategicLayerInitScript();
	void RunLoadItemsScripts();
	void RunRpcSmallFacesScripts();
	void RunLoadSavePatchScripts();
	void RunUpdateCustomMapMovementCostsScript();
	BOOLEAN RunNpcActionScript(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum);
	BOOLEAN RunStrategicEventScript(UINT8 ubCallbackId, UINT32 uiTimeStamp, UINT32 uiTimeOffset, UINT8 ubEventType, UINT8 ubFlags, UINT32 uiParam);
	BOOLEAN RunNpcDataScript(UINT8 ubNPC);
	BOOLEAN RunCheckFactScript(UINT16 usFact, UINT8 ubProfileID);
}

#endif
