#ifndef __INTERACTIVE_ACTIONS_TYPES_H
#define __INTERACTIVE_ACTIONS_TYPES_H

#include <vector>
#include <string.h>

#include "types.h"

// travnik: interactive actions - Flugente port (r8278). We can define what structures we can interact with
// (example: we can hack computers or retrieve information from a file cabinet).
namespace InteractiveActions
{
	// travnik: length of the tileset filename stored in Structure::szTileSetName.
	enum { TILESET_NAME_LENGTH = 20 };

	// travnik: the action type stored in the xml (sActionType).
	enum
	{
		STRUCTURE_NO_ACTION = 0,

		STRUCTURE_HACKABLE,
		STRUCTURE_READFILE,
		STRUCTURE_WATERTAP,
		STRUCTURE_SODAMACHINE,

		STRUCTURE_TYPE_MAX,
	};

	// travnik: a single entry of TableData\Map\InteractiveActions.xml - maps a structure
	// (by tileset + tile index, optionally by sector/gridno) to an action.
	struct Structure
	{
		Structure()
			: sector( -1 ), sectorlevel( -1 ), sLevel( -1 ), sActionType( STRUCTURE_NO_ACTION ), difficulty( 0 ), luaactionid( -1 ), usItemIndex( 0 ), usUses( 0 )
		{
			memset( szTileSetName, 0, sizeof( szTileSetName ) );
		}

		INT16	sector;
		INT8	sectorlevel;						// whether this is on the surface (0) or below (1-3)
		char	szTileSetName[TILESET_NAME_LENGTH];	// name of the tileset
		std::vector<UINT16>	tileindexvector;		// possible indices in the tileset

		// We can either specify a specific location, or simply leave this empty.
		// In that case the action applies to all locations fitting the above criteria,
		// but a specific location definition always takes preference.
		std::vector<INT32> gridnovector;			// possible gridnos
		INT8	sLevel;

		UINT16	sActionType;						// one of the STRUCTURE_* constants
		INT32	difficulty;
		INT32	luaactionid;						// call lua with this ID after performing the usual action

		// travnik: generic "item linked to this action" (0 = none).
		// For SODAMACHINE it is the item sold (its price is charged), for READFILE/HACKABLE
		// it is the item granted for free on success. Replaces the old SODA item flag.
		UINT16	usItemIndex;

		// travnik: maximum number of successful uses of this object (0 = unlimited).
		// The actual use count is persisted per object instance (sector + gridno) in a
		// SaveSections tail; once used == usUses the action is no longer offered.
		UINT16	usUses;
	};

	// travnik: everything the lua bridge needs to describe one resolved action. Passed to
	// scripts\interactiveactions.lua as a single table with named fields (see InteractiveActionsLua.cpp).
	struct ResultContext
	{
		ResultContext()
			: sSectorX( 0 ), sSectorY( 0 ), bSectorZ( 0 ), sGridNo( 0 ), bLevel( 0 ), ubId( 0 ),
			  usActionType( STRUCTURE_NO_ACTION ), sLuaactionid( -1 ), difficulty( 0 ), skill( 0 )
		{
		}

		INT16	sSectorX;
		INT16	sSectorY;
		INT8	bSectorZ;
		INT32	sGridNo;
		UINT8	bLevel;
		UINT8	ubId;
		UINT16	usActionType;						// one of the STRUCTURE_* constants
		INT32	sLuaactionid;						// the id set in InteractiveActions.xml
		INT32	difficulty;							// required skill from the xml
		UINT16	skill;								// the soldier's skill for this action type
	};
}

#endif
