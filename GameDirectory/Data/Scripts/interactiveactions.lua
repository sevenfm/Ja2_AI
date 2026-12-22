-- travnik: Interactive Actions dynamic stage.
-- Structures (computers, file cabinets, water taps, soda machines) are mapped to
-- actions in TableData\Map\InteractiveActions.xml. This file only handles the
-- result of an action that has a <luaactionid> set in that xml.
--
-- If an action has no <luaactionid>, this file is never loaded and the built-in
-- C++ result (DoInteractiveActionDefaultResult) is used instead.
--
-- The tables below are the same enums the reference feature (Flugente r8278) used,
-- so existing xml data and documentation remain valid.

-- message colours accepted by SetScreenMsg (same values as the reference Overhead.lua)
FontColour =
{
	FONT_MCOLOR_DKWHITE = 134,
	FONT_MCOLOR_LTYELLOW = 144,
	FONT_MCOLOR_RED = 163,
	FONT_MCOLOR_DKRED = 164,
	FONT_MCOLOR_LTGREEN = 184,
}

-- what kind of action happened (mirrors INTERACTIVE_STRUCTURE_* in Handle Items.h)
ActionTypes =
{
	ACTIONTYPE_INVALID = 0,
	ACTIONTYPE_HACKING = 1,
	ACTIONTYPE_READFILE = 2,
	ACTIONTYPE_WATERTAP = 3,
	ACTIONTYPE_SODAMACHINE = 4,
}

-- state of a hackable computer, stored per luaactionid via Get/SetModderLUAFact
ActionState =
{
	STATE_OK = 0,				-- starting state, we can hack this
	STATE_END = 1,				-- computer is shut down and cannot be used
	STATE_GAVEREWARD_OK = 2,	-- computer is still useable, we already got whatever reward there was
	STATE_GAVEREWARD_END = 3,	-- computer is shut down and cannot be used, we already got whatever reward there was
}

-- stat ids accepted by GiveExp (mirrors Campaign.h)
Stat =
{
	HEALTHAMT = 1,
	AGILAMT = 2,
	DEXTAMT = 3,
	WISDOMAMT = 4,
	MEDICALAMT = 5,
	EXPLODEAMT = 6,
	MECHANAMT = 7,
	MARKAMT = 8,
	EXPERAMT = 9,
	STRAMT = 10,
	LDRAMT = 11,
}

-- travnik: reserved luaactionid slots for this mod. Add your own entries here and
-- reference their number from <luaactionid> in InteractiveActions.xml.
-- The id is also used as an index into the C++ ModderLUAFact store, whose valid
-- range is 0..MODDER_LUA_DATA_MAX-1 (=0..999). Ids >= 1000 are silently rejected by
-- Get/SetModderLUAFact, so keep custom ids well below 1000.
ModSpecificActions =
{
	-- |||||||||||||||||||||||||||||||||| computers |||||||||||||||||||||||||||||||||||||
	COMPUTER_SAM_CONSOLE = 5,			-- SAM control console (control.sti), see InteractiveActions.xml

	-- |||||||||||||||||||||||||||||||||| reading ||||||||||||||||||||||||||||||||||||||||
	READING_OLD_BOOKS = 6,				-- bookshelf (furn_7.sti), see InteractiveActions.xml
}

-- travnik: message strings for the custom outcomes below. The base Data/Scripts folder
-- is shared by every language, so these stay in English; localise by overriding this
-- table from a language-specific script if needed.
Messages =
{
	SAM_SUCCESS		= "We downloaded the data of the air defence system.",
	SAM_FAIL		= "The air defence console is protected. We need a skilled hacker.",
	SAM_DONE		= "There is nothing left to take from this console.",
	BOOKS_SUCCESS	= "We find some useful information among the books.",
	BOOKS_FAIL		= "We cannot make sense of this text.",
	BOOKS_DONE		= "We have already searched this shelf.",
}

-- Handle the result of an interactive action that has a special id set in the xml.
-- Called from C++ (InteractiveActions::HandleLuaResult) with a single context table:
--   ctx.sSectorX, ctx.sSectorY, ctx.bSectorZ : sector of the action
--   ctx.sGridNo, ctx.bLevel                  : tile of the structure
--   ctx.ubId                                 : soldier performing the action
--   ctx.usActionType                         : one of ActionTypes
--   ctx.sLuaactionid                         : the id set in InteractiveActions.xml
--   ctx.difficulty                           : required skill from the xml
--   ctx.skill                                : the soldier's skill for this action type
--
-- Add your custom cases below, keyed on ctx.sLuaactionid. If a case does nothing,
-- fall through to the built-in result so the action still has a visible outcome.
function HandleInteractiveActionResult(ctx)

	local success = ( ctx.skill >= ctx.difficulty )

	-- |||||||||||||||||||||||||||||||||| HACKING ||||||||||||||||||||||||||||||||||||||||
	if ( ctx.usActionType == ActionTypes.ACTIONTYPE_HACKING ) then

		-- SAM control console. Note: with no <hackerskill> background the soldier's
		-- skill is 0, so this branch currently always fails; the success path is ready
		-- for when the hacking skill is enabled.
		if ( ctx.sLuaactionid == ModSpecificActions.COMPUTER_SAM_CONSOLE ) then

			if ( GetModderLUAFact(ctx.sLuaactionid) == ActionState.STATE_OK ) then

				if ( success ) then
					SetScreenMsg(FontColour.FONT_MCOLOR_LTGREEN, Messages.SAM_SUCCESS)
					GiveExp(ctx.ubId, Stat.WISDOMAMT, 25)
					SetModderLUAFact(ctx.sLuaactionid, ActionState.STATE_GAVEREWARD_OK)
				else
					SetScreenMsg(FontColour.FONT_MCOLOR_RED, Messages.SAM_FAIL)
				end

			else
				SetScreenMsg(FontColour.FONT_MCOLOR_DKWHITE, Messages.SAM_DONE)
			end

			return
		end

	-- |||||||||||||||||||||||||||||||||| READING ||||||||||||||||||||||||||||||||||||||||
	elseif ( ctx.usActionType == ActionTypes.ACTIONTYPE_READFILE ) then

		-- Bookshelf. Reading is governed by wisdom, so this succeeds for most mercs.
		-- The reward is granted only once per bookshelf id (stored in ModderLUAFact),
		-- so the shelf cannot be used to farm wisdom endlessly.
		if ( ctx.sLuaactionid == ModSpecificActions.READING_OLD_BOOKS ) then

			if ( GetModderLUAFact(ctx.sLuaactionid) == ActionState.STATE_OK ) then

				if ( success ) then
					SetScreenMsg(FontColour.FONT_MCOLOR_DKWHITE, Messages.BOOKS_SUCCESS)
					GiveExp(ctx.ubId, Stat.WISDOMAMT, 10)
					SetModderLUAFact(ctx.sLuaactionid, ActionState.STATE_GAVEREWARD_OK)
				else
					SetScreenMsg(FontColour.FONT_MCOLOR_RED, Messages.BOOKS_FAIL)
				end

			else
				SetScreenMsg(FontColour.FONT_MCOLOR_DKWHITE, Messages.BOOKS_DONE)
			end

			return
		end

	end

	-- travnik: no custom case matched - fall back to the built-in C++ result so the
	-- action always produces a visible outcome (message/item/drink).
	DoInteractiveActionDefaultResult(ctx.sGridNo, ctx.ubId, success and 1 or 0)

end
