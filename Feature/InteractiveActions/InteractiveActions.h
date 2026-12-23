#ifndef __INTERACTIVE_ACTIONS_H
#define __INTERACTIVE_ACTIONS_H

#include "types.h"
#include "FileMan.h"
#include "Feature/InteractiveActions/InteractiveActionsTypes.h"

class SOLDIERTYPE;

// travnik: interactive actions - Flugente port (r8278, core commit 99f5be0e).
// A structure (computer, file cabinet, water tap, soda machine, ...) can be
// interacted with. Which structure maps to which action is defined in
// TableData\Map\InteractiveActions.xml; the result is either handled here or
// delegated to scripts\interactiveactions.lua.
namespace InteractiveActions
{
	// travnik: load TableData\Map\InteractiveActions.xml into the module table.
	BOOLEAN ReadStats( STR fileName );

	// travnik: determine which interactive action (if any) is possible at this gridno.
	// Multiple actions can fit; the best match (precise location > sector-specific >
	// defined anywhere) is picked and its table index is returned via arusStructIndex.
	// When psBaseGridNo is not NULL it receives the base gridno of the structure that
	// actually matched, so callers key per-object state (e.g. the <usUses> counter) by the
	// same instance this function inspected.
	UINT16 PossibleAtGridNo( INT32 sGridNo, UINT8 usLevel, UINT16& arusStructIndex, INT32* psBaseGridNo = NULL );

	// travnik: the skill a soldier brings to a given action type (0 = cannot do it).
	UINT16 GetSkill( SOLDIERTYPE* pSoldier, INT32 sGridNo, UINT8 usLevel, UINT16 usType );

	// travnik: the AP cost of an action type.
	INT16 GetAPs( SOLDIERTYPE* pSoldier, UINT16 usActionType );

	// travnik: perform the action at this gridno (plays sounds, resolves the result).
	void DoAction( INT32 sGridNo, SOLDIERTYPE* pSoldier );

	// travnik: thin hook for the legacy HandleItem() call point. Encapsulates the whole
	// interactive-action handling (eligibility guards, walk-to-target, AP cost, pending
	// action) so Tactical/Handle Items.cpp only keeps a 1-line call. Returns an
	// ITEM_HANDLE_* code (from Handle Items.h), exactly like the surrounding handlers.
	INT32 TryHandleItem( SOLDIERTYPE* pSoldier, INT32 sGridNo, UINT16 usHandItem, BOOLEAN fFromUI );

	// travnik: resolve the default result of an action (called directly or from lua).
	// Returns TRUE only if the action really succeeded (e.g. a soda was actually bought);
	// the caller uses this to decide whether to consume a finite <usUses> use.
	BOOLEAN DefaultResult( INT32 sGridNo, UINT8 ubID, BOOLEAN aSuccess );

	// travnik: single execution point for an action result. This is the seam that would be
	// replaced by UpdateMultiTurnAction() if the feature is migrated to the MTA system.
	// Returns TRUE only if the action really succeeded (see DefaultResult).
	BOOLEAN ExecuteResult( SOLDIERTYPE* pSoldier, INT32 sGridNo, UINT16 possibleaction, INT32 difficulty, INT32 luaactionid, UINT16 skill );

	// travnik: UI cursor for the interactive structure under the mouse (returns a UICursor id).
	UINT8 GetCursor( SOLDIERTYPE* pSoldier, INT32 sGridNo, UINT32 uiCursorFlags );

	// travnik: persistent per-object use counters, stored in the SaveSections tail
	// (no SAVE_GAME_VERSION bump). Called from the SaveSections registry in SaveSections.cpp.
	BOOLEAN SaveSection( HWFILE hFile );
	BOOLEAN LoadSection( HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize );
	void    ResetSection();
}

#endif
