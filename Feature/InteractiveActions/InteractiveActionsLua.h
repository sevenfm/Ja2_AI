#ifndef __INTERACTIVE_ACTIONS_LUA_H
#define __INTERACTIVE_ACTIONS_LUA_H

#include "types.h"

// travnik: interactive actions - Flugente port (r8278). Lua bridge of the feature:
// loads scripts\interactiveactions.lua and hands it the action result. Kept in the
// feature folder instead of the shared LuaInitNPCs.cpp.
namespace InteractiveActions
{
	void HandleLuaResult( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ,
						  INT32 sGridNo, UINT8 bLevel, UINT8 ubId,
						  UINT16 usActionType, INT32 sLuaactionid, INT32 difficulty, UINT16 skill );
}

#endif
