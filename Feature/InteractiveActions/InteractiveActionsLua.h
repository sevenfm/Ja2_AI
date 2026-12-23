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
	// Returns FALSE if the script is missing or could not be evaluated, so the caller
	// can degrade to the built-in C++ result (CODING_GUIDELINES §8).
	// When pfRealSuccess is not NULL it receives the action's real outcome: the boolean
	// the script returned, or (skill >= difficulty) when the script returned nothing
	// (nil). This lets a custom script refuse an action for a non-skill reason (no money,
	// missing key/quest flag) and keep the finite <usUses> charge.
	BOOLEAN HandleLuaResult( const ResultContext& ctx, BOOLEAN* pfRealSuccess = NULL );
}

#endif
