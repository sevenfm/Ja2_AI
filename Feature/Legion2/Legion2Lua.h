#ifndef __LEGION2_LUA_H
#define __LEGION2_LUA_H

#include "Types.h"

struct lua_State;

namespace Legion2
{
	// Register all Legion 2 Lua C-API bindings and push globals into an active lua_State.
	void RegisterLuaBindings(lua_State* L);
	void PushLuaGlobals(lua_State* L);

	// Script runners (gracefully no-op when script or optional _Custom.lua is absent).
	void RunCampaignInitScripts();
	void RunStrategicLayerInitScript();
	void RunRpcSmallFacesScripts();
	void RunLoadSavePatchScripts();
	void RunUpdateCustomMapMovementCostsScript();
	BOOLEAN RunNpcActionScript(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum);
	BOOLEAN RunStrategicEventScript(UINT8 ubCallbackId, UINT32 uiTimeStamp, UINT32 uiTimeOffset, UINT8 ubEventType, UINT8 ubFlags, UINT32 uiParam);
	BOOLEAN RunNpcDataScript(UINT8 ubNPC);
	BOOLEAN RunCheckFactScript(UINT16 usFact, UINT8 ubProfileID);
}

#endif
