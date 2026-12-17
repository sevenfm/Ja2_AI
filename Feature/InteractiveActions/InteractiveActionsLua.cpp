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

void InteractiveActions::HandleLuaResult( const ResultContext& ctx )
{
	LuaScopeState _LS( true );

	// IniFunction(TRUE) already registers CheckFact, so no extra registration is needed.
	IniFunction( _LS.L(), TRUE );
	IniGlobalGameSetting( _LS.L() );

	SGP_THROW_IFFALSE( _LS.L.EvalFile( kLuaScript ), _BS("Cannot open file: ") << kLuaScript << _BS::cget );

	// travnik: pass the context as a single table with named fields.
	LuaFunction( _LS.L, kLuaFunction )
		.TableOpen()
		.TParam( "sSectorX", int(ctx.sSectorX) )
		.TParam( "sSectorY", int(ctx.sSectorY) )
		.TParam( "bSectorZ", int(ctx.bSectorZ) )
		.TParam( "sGridNo", int(ctx.sGridNo) )
		.TParam( "bLevel", int(ctx.bLevel) )
		.TParam( "ubId", int(ctx.ubId) )
		.TParam( "usActionType", int(ctx.usActionType) )
		.TParam( "sLuaactionid", int(ctx.sLuaactionid) )
		.TParam( "difficulty", int(ctx.difficulty) )
		.TParam( "skill", int(ctx.skill) )
		.TableClose()
		.Call(0);
}
