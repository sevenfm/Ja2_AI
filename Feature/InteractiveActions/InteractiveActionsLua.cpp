// travnik: interactive actions - Flugente port (r8278). Lua bridge of the feature.
// Kept in the feature folder instead of the shared LuaInitNPCs.cpp; the script
// itself is scripts\interactiveactions.lua so the mod does not overwrite a system script.

#include <cstdio>

#include "Feature/InteractiveActions/InteractiveActionsLua.h"

#include "sgp.h"
#include "Lua Interpreter.h"
#include "lua_state.h"
#include "lua_function.h"
#include "Luaglobal.h"

// travnik: registers the whole vanilla Lua API set; defined in Strategic\LuaInitNPCs.cpp.
extern void IniFunction( lua_State *L, BOOLEAN bQuests );

namespace
{
	const char* const kLuaScript = "scripts\\interactiveactions.lua";
	const char* const kLuaFunction = "HandleInteractiveActionResult";
}

void InteractiveActions::HandleLuaResult( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ,
										  INT32 sGridNo, UINT8 bLevel, UINT8 ubId,
										  UINT16 usActionType, INT32 sLuaactionid, INT32 difficulty, UINT16 skill )
{
	LuaScopeState _LS( true );

	// IniFunction(TRUE) already registers CheckFact, so no extra registration is needed.
	IniFunction( _LS.L(), TRUE );
	IniGlobalGameSetting( _LS.L() );

	SGP_THROW_IFFALSE( _LS.L.EvalFile( kLuaScript ), _BS("Cannot open file: ") << kLuaScript << _BS::cget );

	LuaFunction( _LS.L, kLuaFunction )
		.Param<int>(sSectorX).Param<int>(sSectorY).Param<int>(bSectorZ)
		.Param<int>(sGridNo).Param<int>(bLevel).Param<int>(ubId)
		.Param<int>(usActionType).Param<int>(sLuaactionid).Param<int>(difficulty).Param<int>(skill)
		.Call(10);
}
