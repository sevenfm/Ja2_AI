#ifndef __INTERACTIVE_ACTIONS_LUA_H
#define __INTERACTIVE_ACTIONS_LUA_H

#include "types.h"
#include "Feature/InteractiveActions/InteractiveActionsTypes.h"

// travnik: interactive actions - Flugente port (r8278). Lua bridge of the feature:
// loads scripts\interactiveactions.lua and hands it the action result. Kept in the
// feature folder instead of the shared LuaInitNPCs.cpp.
namespace InteractiveActions
{
	// travnik: hand the action result to scripts\interactiveactions.lua. The whole
	// context is passed as one table with named fields.
	void HandleLuaResult( const ResultContext& ctx );
}

#endif
