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
#include "FileMan.h"	// travnik: FileExists for graceful degradation

// travnik: registers the whole vanilla Lua API set; defined in Strategic\LuaInitNPCs.cpp.
extern void IniFunction( lua_State *L, BOOLEAN bQuests );

namespace
{
	const char* const kLuaScript = "scripts\\interactiveactions.lua";
	const char* const kLuaFunction = "HandleInteractiveActionResult";
}

BOOLEAN InteractiveActions::HandleLuaResult( const ResultContext& ctx, BOOLEAN* pfRealSuccess )
{
	// travnik: graceful degradation - if the script is not deployed, do NOT crash the
	// game (the reference used SGP_THROW_IFFALSE); report and let the caller fall back
	// to the built-in result (CODING_GUIDELINES §8).
	if ( !FileExists( (STR)kLuaScript ) )
	{
		return FALSE;
	}

	LuaScopeState _LS( true );

	// IniFunction(TRUE) already registers CheckFact, so no extra registration is needed.
	IniFunction( _LS.L(), TRUE );
	IniGlobalGameSetting( _LS.L() );

	if ( !_LS.L.EvalFile( kLuaScript ) )
	{
		return FALSE;
	}

	// travnik: pass the context as a single table with named fields, and ask for one
	// return value - the script's real outcome (true/false), or nil when it delegates
	// to the built-in result without an opinion.
	// travnik: Call() returns FALSE without invoking Lua when the function is missing or
	// was renamed (e.g. a mod ships a script without HandleInteractiveActionResult). In
	// that case the context table stays on the stack and the read below would treat it as
	// a truthy return value, so degrade to the built-in result instead.
	if ( !LuaFunction( _LS.L, kLuaFunction )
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
			.Call(1) )
	{
		return FALSE;
	}

	// travnik: only report a real outcome when the script actually returned one. A nil
	// return (or no return) leaves pfRealSuccess untouched so the caller keeps its own
	// skill-based fallback.
	if ( pfRealSuccess && !lua_isnoneornil( _LS.L(), -1 ) )
	{
		*pfRealSuccess = (BOOLEAN)lua_toboolean( _LS.L(), -1 );
	}

	return TRUE;
}
