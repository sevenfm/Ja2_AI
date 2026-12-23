// travnik: interactive actions - Flugente port (r8278, core commit 99f5be0e).
// Feature module (Tier 3): runtime logic for interactive structures. The data table
// and its xml parser live in InteractiveActionsInternal.h / InteractiveActionsXml.cpp;
// legacy files only keep thin hook calls into this namespace.

#include <algorithm>
#include <cstring>
#include <stdio.h>
#include <map>

#include "Feature/InteractiveActions/InteractiveActions.h"
#include "Feature/InteractiveActions/InteractiveActionsInternal.h"
#include "Feature/InteractiveActions/InteractiveActionsLua.h"
#include "Feature/SaveSections/SaveSections.h"
#include "Feature/SaveSections/SaveSectionTypes.h"

#include "sgp.h"
#include "overhead.h"
#include "items.h"
#include "item types.h"
#include "Handle Items.h"
#include "structure wrap.h"
#include "worldman.h"
#include "worlddef.h"
#include "Isometric Utils.h"
#include "points.h"
#include "Sound Control.h"
#include "message.h"
#include "text.h"
#include "Soldier Control.h"
#include "Soldier Profile.h"
#include "interface.h"
#include "Font control.h"
#include "Food.h"
#include "LaptopSave.h"
#include "finances.h"
#include "Game Clock.h"
#include "WorldDat.h"	// travnik: interactive actions - gTilesets[].TileSurfaceFilenames
#include "Handle UI.h"
#include "Interface Cursors.h"
#include "FileMan.h"	// travnik: FileExists for cursor asset degradation
#include "pathai.h"	// travnik: PlotPath + TEMPORARY/NOT_STEALTH/FORWARD/NO_COPYROUTE

namespace
{
	// travnik: shared sample playback parameters.
	const UINT32 kSampleRate = RATE_11025;
	const UINT32 kSampleLoops = 1;
}

// travnik: the action table is filled by InteractiveActionsXml.cpp (ReadStats) and read here.
namespace InteractiveActions
{
	std::vector<Structure> gStructures;
}

// travnik: persistent per-object use counters. Keyed by the object instance
// (sector + base gridno + level), value = number of successful uses so far. Only objects
// with a finite <usUses> limit are stored; unlimited objects never create an entry.
namespace InteractiveActions
{
	namespace
	{
		struct ObjectKey
		{
			INT16	sectorX;
			INT16	sectorY;
			INT8	sectorZ;
			INT32	gridNo;
			INT8	bLevel;

			bool operator<( const ObjectKey& other ) const
			{
				if ( sectorX != other.sectorX ) return sectorX < other.sectorX;
				if ( sectorY != other.sectorY ) return sectorY < other.sectorY;
				if ( sectorZ != other.sectorZ ) return sectorZ < other.sectorZ;
				if ( gridNo != other.gridNo ) return gridNo < other.gridNo;
				return bLevel < other.bLevel;
			}
		};

		std::map<ObjectKey, UINT16> gObjectUses;

		// travnik: number of successful uses recorded for this object instance (0 if none).
		UINT16 GetObjectUses( INT32 sGridNo, INT8 bLevel )
		{
			ObjectKey key;
			key.sectorX = gWorldSectorX;
			key.sectorY = gWorldSectorY;
			key.sectorZ = gbWorldSectorZ;
			key.gridNo = sGridNo;
			key.bLevel = bLevel;

			std::map<ObjectKey, UINT16>::const_iterator it = gObjectUses.find( key );
			return ( it != gObjectUses.end() ) ? it->second : 0;
		}

		// travnik: record one more successful use for this object instance.
		void AddObjectUse( INT32 sGridNo, INT8 bLevel )
		{
			ObjectKey key;
			key.sectorX = gWorldSectorX;
			key.sectorY = gWorldSectorY;
			key.sectorZ = gbWorldSectorZ;
			key.gridNo = sGridNo;
			key.bLevel = bLevel;

			UINT16 usUses = gObjectUses[key];
			if ( usUses < 0xFFFF )
				gObjectUses[key] = (UINT16)( usUses + 1 );
		}

		// travnik: TRUE if pStruct sits on the requested floor. usLevel 0 = ground, otherwise
		// roof. FindStructure() returns the first STRUCTURE_GENERIC on a tile regardless of
		// floor, so without this filter a merc on the roof could interact with a computer/water
		// tap on the ground floor through the ceiling (review 2.3).
		BOOLEAN StructureOnRequestedLevel( const STRUCTURE* pStruct, UINT8 usLevel )
		{
			if ( usLevel == 0 )
				return ( pStruct->sCubeOffset == STRUCTURE_ON_GROUND );

			return ( pStruct->sCubeOffset != STRUCTURE_ON_GROUND );
		}
	}
}

UINT16 InteractiveActions::PossibleAtGridNo( INT32 sGridNo, UINT8 usLevel, UINT16& arusStructIndex, INT32* psBaseGridNo )
{
	arusStructIndex = 0;

	// travnik: default to the queried gridno so callers that do not care about the matched
	// instance still get a usable key.
	if ( psBaseGridNo )
		*psBaseGridNo = sGridNo;

	if ( TileIsOutOfBounds( sGridNo ) )
		return STRUCTURE_NO_ACTION;

	// travnik: a tile can hold several STRUCTURE_GENERIC structures (e.g. a table and an
	// object on top of it) on different floors. Walk the whole list via FindNextStructure and
	// only consider structures on the requested floor - otherwise a merc on the roof could
	// interact with a ground-floor computer through the ceiling and any second structure on
	// the tile was never inspected (review 2.3).
	for ( STRUCTURE* pStruct = FindStructure( sGridNo, (STRUCTURE_GENERIC) );
		  pStruct != NULL;
		  pStruct = FindNextStructure( pStruct, (STRUCTURE_GENERIC) ) )
	{
		if ( !StructureOnRequestedLevel( pStruct, usLevel ) )
			continue;

		// if this is a multi-tile structure, be sure to use the base gridno. Keep the loop
		// variable intact - FindNextStructure() needs the original structure to advance.
		STRUCTURE* pCandidate = pStruct;

		if ( !(pCandidate->fFlags & STRUCTURE_BASE_TILE) )
		{
			pCandidate = FindBaseStructure( pCandidate );

			if ( !pCandidate )
				continue;
		}

		LEVELNODE* pNode = FindLevelNodeBasedOnStructure( pCandidate->sGridNo, pCandidate );

		if ( !pNode )
			continue;

		// travnik: pDBStructureRef/pDBStructure may be NULL for structures without DB data
		// (they are dereferenced below to read usStructureNumber) - skip those candidates.
		if ( !pCandidate->pDBStructureRef || !pCandidate->pDBStructureRef->pDBStructure )
			continue;

		UINT16 usIndex = pNode->usIndex;
		UINT32 uiTileType = 0;
		if ( !GetTileType( usIndex, &uiTileType ) || uiTileType >= NUMBEROFTILETYPES )
			continue;

		BOOLEAN foundmatch_precise	= FALSE;
		BOOLEAN foundmatch_sector	= FALSE;
		BOOLEAN foundmatch_any		= FALSE;

		UINT8 sector = SECTOR( gWorldSectorX, gWorldSectorY );

		// travnik: the tileset filename of the tile we are standing on, compared against
		// the xml <szTileSetName>. Tileset 0 (GENERIC 1) is used as a fallback when the
		// current tileset has no entry for this tile type.
		// travnik: giCurrentTilesetID can be -1 (no world loaded) and gTilesets[] holds
		// MAX_TILESETS entries (NUM_TILESETS no longer caps the tileset count) - validate
		// the index before using it, otherwise a stale/-1 id reads out of bounds.
		const char* szTileSetName = NULL;
		if ( giCurrentTilesetID >= 0 && giCurrentTilesetID < MAX_TILESETS &&
			 gTilesets[giCurrentTilesetID].TileSurfaceFilenames[uiTileType][0] )
			szTileSetName = gTilesets[giCurrentTilesetID].TileSurfaceFilenames[uiTileType];
		else if ( gTilesets[0].TileSurfaceFilenames[uiTileType][0] )
			szTileSetName = gTilesets[0].TileSurfaceFilenames[uiTileType];

		int foundindex = 0;

		if ( szTileSetName )
		{
			for ( size_t i = 0; i < gStructures.size(); ++i )
			{
				const Structure& structure = gStructures[i];

				// travnik: no arbitrary 11-char limit - compare the whole name, so tilesets
				// with longer names (e.g. jailstuf.sti, basefrn1.sti) match correctly.
				if ( _stricmp( szTileSetName, structure.szTileSetName ) )
					continue;

				const std::vector<UINT16>& tileindexvec = structure.tileindexvector;
				if ( std::find( tileindexvec.begin(), tileindexvec.end(), pCandidate->pDBStructureRef->pDBStructure->usStructureNumber ) == tileindexvec.end() )
					continue;

				// travnik: the sector must match before this entry can win. The old code set
				// foundmatch_sector/foundindex *before* checking sLevel and gridno, which let a
				// sector-only entry shadow a precise entry that also matched.
				if ( structure.sector == sector && structure.sectorlevel == gbWorldSectorZ )
				{
					// an entry with a specific gridno only matches if that gridno is ours
					const std::vector<INT32>& gridnovec = structure.gridnovector;
					if ( !gridnovec.empty() &&
						 std::find( gridnovec.begin(), gridnovec.end(), pCandidate->sGridNo ) == gridnovec.end() )
						continue;

					if ( structure.sLevel == usLevel || structure.sLevel == -1 )
					{
						if ( !gridnovec.empty() )
						{
							foundmatch_precise = TRUE;
							foundindex = i;
							break;
						}

						if ( !foundmatch_sector )
						{
							foundmatch_sector = TRUE;
							foundindex = i;
						}
					}
				}
				// some actions can be defined everywhere
				else if ( !foundmatch_sector && !foundmatch_precise && structure.sector == -1 && structure.sectorlevel == -1 )
				{
					foundmatch_any = TRUE;
					foundindex = i;
				}
			}
		}

		if ( foundmatch_any || foundmatch_sector || foundmatch_precise )
		{
			// travnik: a finite-use object (<usUses>) that has been used up is no
			// longer interactive - the cursor and HandleItem both stop offering it.
			if ( gStructures[foundindex].usUses > 0 &&
				 GetObjectUses( pCandidate->sGridNo, (INT8)usLevel ) >= gStructures[foundindex].usUses )
				continue;

			arusStructIndex = (UINT16)foundindex;

			// travnik: report the base gridno of the structure that actually matched, so the
			// caller keys the use counter by the same instance this loop inspected. When a
			// tile holds several STRUCTURE_GENERIC (e.g. a table plus an interactive object),
			// resolving the base gridno elsewhere could pick a different structure and let a
			// finite <usUses> object be farmed forever.
			if ( psBaseGridNo )
				*psBaseGridNo = pCandidate->sGridNo;

			return gStructures[foundindex].sActionType;
		}
	}

	return STRUCTURE_NO_ACTION;
}

UINT16 InteractiveActions::GetSkill( SOLDIERTYPE* pSoldier, INT32 sGridNo, UINT8 usLevel, UINT16 usType )
{
	if ( !pSoldier )
		return 0;

	switch ( usType )
	{
	case STRUCTURE_HACKABLE:
	{
		if ( pSoldier->ubProfile == ROBOT || pSoldier->IsVehicle() )
			return 0;

		UINT16 skill = pSoldier->GetBackgroundValue( BG_HACKERSKILL );

		// without the background property, we cannot hack at all
		if ( !skill )
			return 0;

		FLOAT bestmodifier = 1.0f;

		OBJECTTYPE* pObj = NULL;

		size_t invsize = pSoldier->inv.size();								// travnik: size_t - LBE can exceed the INT8 range

		for ( size_t bLoop = 0; bLoop < invsize; ++bLoop )					// ... for all items in our inventory ...
		{
			// ... if Item exists and is a hacking tool ...
			if ( pSoldier->inv[bLoop].exists() == true && Item[pSoldier->inv[bLoop].usItem].usHackingModifier )
			{
				pObj = &(pSoldier->inv[bLoop]);								// ... get pointer for this item ...

				if ( pObj != NULL )											// ... if pointer is not obviously useless ...
				{
					for ( INT16 i = 0; i < pObj->ubNumberOfObjects; ++i )
					{
						FLOAT modifier = 1.0f + (Item[pSoldier->inv[bLoop].usItem].usHackingModifier * (*pObj)[i]->data.objectStatus) / 10000.0f;

						if ( modifier > bestmodifier )
							bestmodifier = modifier;
					}
				}
			}
		}

		return (UINT16)(skill * bestmodifier);
	}
	break;

	case STRUCTURE_READFILE:
	{
		if ( pSoldier->ubProfile == ROBOT || pSoldier->IsVehicle() )
			return 0;

		// reading is governed by wisdom
		return pSoldier->stats.bWisdom;
	}
	break;

	case STRUCTURE_WATERTAP:
	{
		if ( pSoldier->ubProfile == ROBOT || pSoldier->IsVehicle() )
			return 0;

		// we are pros at drinking water
		return 100;
	}
	break;

	case STRUCTURE_SODAMACHINE:
	{
		if ( pSoldier->ubProfile == ROBOT || pSoldier->IsVehicle() )
			return 0;

		// we are pros at buying from a vending machine
		return 100;
	}
	break;

	default:
		break;
	}

	return 0;
}

INT16 InteractiveActions::GetAPs( SOLDIERTYPE *pSoldier, UINT16 usActionType )
{
	INT16 sAPCost = 0;

	switch ( usActionType )
	{
	case STRUCTURE_HACKABLE:
		sAPCost = APBPConstants[AP_HACK];
		break;
	case STRUCTURE_READFILE:
		sAPCost += APBPConstants[AP_READFILE];
		break;
	case STRUCTURE_WATERTAP:
		sAPCost += APBPConstants[AP_WATERTAP];
		break;
	case STRUCTURE_SODAMACHINE:
		sAPCost += APBPConstants[AP_SODAMACHINE];
		break;

	default:
		break;
	}

	return sAPCost;
}

BOOLEAN InteractiveActions::ExecuteResult( SOLDIERTYPE *pSoldier, INT32 sGridNo, UINT16 possibleaction, INT32 difficulty, INT32 luaactionid, UINT16 skill )
{
	if ( !pSoldier )
		return FALSE;

	// call lua with the action id - perhaps we might do something special here
	if ( luaactionid >= 0 )
	{
		ResultContext ctx;
		ctx.sSectorX = gWorldSectorX;
		ctx.sSectorY = gWorldSectorY;
		ctx.bSectorZ = gbWorldSectorZ;
		ctx.sGridNo = sGridNo;
		ctx.bLevel = pSoldier->pathing.bLevel;
		ctx.ubId = pSoldier->ubID;
		ctx.usActionType = possibleaction;
		ctx.sLuaactionid = luaactionid;
		ctx.difficulty = difficulty;
		ctx.skill = skill;

		// travnik: the script's own outcome, if it returned one. Default to the skill
		// check (the reference behaviour) so a script that returns nothing keeps working.
		BOOLEAN fRealSuccess = ( skill >= difficulty );

		// travnik: if the lua script is unavailable, degrade to the built-in result
		// instead of leaving the action without any outcome.
		if ( HandleLuaResult( ctx, &fRealSuccess ) )
		{
			// travnik: a custom script may refuse the action for a non-skill reason
			// (no money, missing key/quest flag) by returning false - that must keep the
			// finite <usUses> charge (review: ExecuteResult lost the real outcome).
			return fRealSuccess;
		}

		return DefaultResult( sGridNo, pSoldier->ubID, (skill >= difficulty) );
	}

	return DefaultResult( sGridNo, pSoldier->ubID, (skill >= difficulty) );
}

void InteractiveActions::DoAction( INT32 sGridNo, SOLDIERTYPE *pSoldier )
{
	// we need a valid soldier and a valid object
	if ( !pSoldier )
		return;

	// needs to be a valid location
	if ( TileIsOutOfBounds( sGridNo ) )
		return;

	UINT16 structindex;
	INT32 sObjectGridNo = sGridNo;
	UINT16 possibleaction = PossibleAtGridNo( sGridNo, pSoldier->pathing.bLevel, structindex, &sObjectGridNo );

	// travnik: nothing to do here - do not fall through to gStructures[0].
	if ( possibleaction == STRUCTURE_NO_ACTION )
		return;

	UINT16 skill = GetSkill( pSoldier, sGridNo, pSoldier->pathing.bLevel, possibleaction );

	INT32 difficulty = gStructures[structindex].difficulty;
	INT32 luaactionid = gStructures[structindex].luaactionid;

	// travnik: charge the action's AP cost here (the reference relied on a multiturn action
	// to deduct points; the port is single-turn, so the cost must be applied explicitly).
	// travnik: unlike MERC_OPENDOOR/MERC_OPENSTRUCT (Overhead.cpp, which gate on EnoughPoints),
	// the port resolves the action synchronously from the arrival handler. If the soldier
	// reached the tile but has fewer AP left than the action costs (e.g. the real stealth
	// walk cost more than the previewed path), DeductPoints() would drive bActionPoints
	// negative and still run the action "on credit". Refuse the action instead.
	INT16 sActionAPCost = GetAPs( pSoldier, possibleaction );

	if ( !EnoughPoints( pSoldier, sActionAPCost, 0, TRUE ) )
	{
		return;
	}

	DeductPoints( pSoldier, sActionAPCost, 0 );

	// play sounds
	switch ( possibleaction )
	{
	case STRUCTURE_HACKABLE:
		PlayJA2SampleFromFile( "Sounds\\keyboard_typing.wav", kSampleRate, SoundVolume( MIDVOLUME, pSoldier->sGridNo ), kSampleLoops, SoundDir( pSoldier->sGridNo ) );
		break;

	case STRUCTURE_READFILE:
		PlayJA2SampleFromFile( "Sounds\\book_pageturn1.wav", kSampleRate, SoundVolume( MIDVOLUME, pSoldier->sGridNo ), kSampleLoops, SoundDir( pSoldier->sGridNo ) );
		break;

	default:
		break;
	}

	if ( possibleaction == STRUCTURE_HACKABLE )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[0], pSoldier->GetName() );
	}

	// travnik: single execution point for the action result. In the original this
	// either starts a multi-turn action (MTA_HACK) or resolves right away; keeping
	// this switch in one place makes a later MTA migration a local change.
	// travnik: the returned value is the action's REAL success. AutoPlaceObjectAnywhere()
	// returns TRUE even when the inventory was full: it then drops the item on the ground
	// (AutoPlaceObjectToWorld -> AddItemToPool), so the item is never lost and the use is
	// legitimately consumed. Only a genuine failure (e.g. a purchase with too little money)
	// must not consume a finite <usUses> use (review 2.5).
	BOOLEAN fRealSuccess = ExecuteResult( pSoldier, sGridNo, possibleaction, difficulty, luaactionid, skill );

	// travnik: on success, record one use of this object (only objects with a finite
	// <usUses> limit are stored). Once the limit is reached the action stops being offered.
	if ( gStructures[structindex].usUses > 0 && fRealSuccess )
	{
		// travnik: sObjectGridNo is the base gridno of the structure PossibleAtGridNo matched,
		// so the counter is keyed by the exact same instance that enforces the <usUses> limit.
		AddObjectUse( sObjectGridNo, pSoldier->pathing.bLevel );

		// travnik: variant C - tell the player once, the moment the object is used up,
		// so hiding the cursor afterwards is not confusing (CODING_GUIDELINES, no %s).
		if ( GetObjectUses( sObjectGridNo, pSoldier->pathing.bLevel ) >= gStructures[structindex].usUses )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[STR_INTERACTIVE_DEPLETED] );
		}
	}
}

// travnik: thin legacy hook body, moved out of Tactical/Handle Items.cpp (review 5.4).
// Mirrors the surrounding item handlers: it only acts for the player's own UI input
// with empty hands, never steals other handlers' actions, and returns an ITEM_HANDLE_*
// code. On no interactive action at this tile it returns ITEM_HANDLE_OK (do nothing).
INT32 InteractiveActions::TryHandleItem( SOLDIERTYPE* pSoldier, INT32 sGridNo, UINT16 usHandItem, BOOLEAN fFromUI )
{
	// travnik: only the player's own UI input, and only with empty hands (the reference
	// lacked these guards; they are required so AI calls and other item handlers are not
	// hijacked - see review 1.2).
	if ( !fFromUI || !pSoldier || pSoldier->bTeam != OUR_TEAM ||
		 ( Item[usHandItem].ubCursor != INVALIDCURS && usHandItem != NONE ) )
	{
		return ITEM_HANDLE_OK;
	}

	UINT16 structindex;
	UINT16 possibleaction = PossibleAtGridNo( sGridNo, pSoldier->pathing.bLevel, structindex );
	if ( possibleaction == STRUCTURE_NO_ACTION )
	{
		return ITEM_HANDLE_OK;
	}

	UINT8  ubDirection = 0;
	INT32  sAdjustedGridNo = NOWHERE;

	// See if we can get there. Use the same flags as the UI path preview
	// (DrawUIMovementPath) so the shown tile matches the tile we walk to.
	INT32 sActionGridNo = FindAdjacentGridEx( pSoldier, sGridNo, &ubDirection, &sAdjustedGridNo, FALSE, TRUE );
	if ( sActionGridNo == NOWHERE )
	{
		return ITEM_HANDLE_CANNOT_GETTO_LOCATION;
	}

	// sevenfm: check backpack status (as in the neighbouring handlers)
	if ( pSoldier->sGridNo != sActionGridNo && (gTacticalStatus.uiFlags & INCOMBAT) && pSoldier->flags.ZipperFlag )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, NewInvMessage[NIV_ZIPPER_NO_MOVE] );
		return ITEM_HANDLE_CANNOT_GETTO_LOCATION;
	}

	// Calculate AP costs... (movement plus the interactive action's own AP cost, which
	// the movement plot above does not include).
	INT16 sAPCost = 0;
	INT16 sMoveAPCost = 0;

	// travnik: when we are not standing on the action tile, the movement part must be a real
	// path. PlotPath() returns 0 (not -1) when no path exists, so a missing path would make
	// EnoughPoints() pass, SetUIBusy() would lock the UI and EVENT_InternalGetNewSoldierPath()
	// would then fail without ever releasing the lock - a turn-based deadlock. Treat a
	// non-positive movement plot as "cannot get there". (When already on the tile the plot is
	// trivially 0, so we simply skip it.)
	if ( pSoldier->sGridNo != sActionGridNo )
	{
		sMoveAPCost = (INT16)PlotPath( pSoldier, sActionGridNo, NO_COPYROUTE, FALSE, TEMPORARY, (UINT16)pSoldier->usMovementMode, NOT_STEALTH, FORWARD, pSoldier->bActionPoints );

		if ( sMoveAPCost <= 0 )
		{
			return ITEM_HANDLE_CANNOT_GETTO_LOCATION;
		}
	}

	sAPCost += sMoveAPCost;
	sAPCost += GetAPs( pSoldier, possibleaction );

	if ( !EnoughPoints( pSoldier, sAPCost, 0, fFromUI ) )
	{
		return ITEM_HANDLE_NOAPS;
	}

	// OK, set UI
	SetUIBusy( pSoldier->ubID );

	// CHECK IF WE ARE AT THIS GRIDNO NOW
	if ( pSoldier->sGridNo != sActionGridNo )
	{
		// SEND PENDING ACTION
		pSoldier->aiData.ubPendingAction = MERC_INTERACTIVEACTION;

		pSoldier->aiData.sPendingActionData2 = sGridNo;

		pSoldier->aiData.bPendingActionData3 = (INT8)(possibleaction);
		pSoldier->aiData.ubPendingActionAnimCount = 0;

		// WALK UP TO DEST FIRST. If the soldier cannot actually start moving (no path,
		// collapsed, ...), roll the pending action and the UI lock back so the turn does not
		// stay locked forever.
		if ( !pSoldier->EVENT_InternalGetNewSoldierPath( sActionGridNo, pSoldier->usMovementMode, FALSE, TRUE ) )
		{
			pSoldier->aiData.ubPendingAction = NO_PENDING_ACTION;
			UnSetUIBusy( pSoldier->ubID );

			return ITEM_HANDLE_CANNOT_GETTO_LOCATION;
		}
	}
	else
	{
		pSoldier->EVENT_SoldierInteractiveAction( sAdjustedGridNo, possibleaction );

		UnSetUIBusy( pSoldier->ubID );
	}

	guiPendingOverrideEvent = A_CHANGE_TO_MOVE;

	return ITEM_HANDLE_OK;
}

BOOLEAN InteractiveActions::DefaultResult( INT32 sGridNo, UINT8 ubID, BOOLEAN aSuccess )
{
	SOLDIERTYPE* pSoldier = NULL;
	if ( ubID != NOBODY )
		pSoldier = MercPtrs[ubID];

	// we need a valid soldier and a valid object
	if ( !pSoldier )
		return FALSE;

	// needs to be a valid location
	if ( TileIsOutOfBounds( sGridNo ) )
		return FALSE;

	UINT16 structindex;
	UINT16 possibleaction = PossibleAtGridNo( sGridNo, pSoldier->pathing.bLevel, structindex );

	// travnik: nothing to resolve (e.g. a lua action id on a grid that is no longer
	// interactive) - bail out instead of touching gStructures[0].
	if ( possibleaction == STRUCTURE_NO_ACTION )
		return FALSE;

	// travnik: TRUE only if the action really succeeded. For actions that grant an item this
	// means the item was actually placed (inventory or ground); a failed grant must not
	// consume a finite <usUses> use (review 2.5).
	BOOLEAN fRealSuccess = aSuccess;

	switch ( possibleaction )
	{
		case STRUCTURE_HACKABLE:
		{
			if ( aSuccess )
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[1], pSoldier->GetName() );

				// travnik: a successful hack may grant the item set in the xml (<usItemIndex>).
				UINT16 usGrantItem = gStructures[structindex].usItemIndex;
				if ( usGrantItem != 0 && usGrantItem < MAXITEMS )
				{
					fRealSuccess = ( CreateItem( usGrantItem, 100, &gTempObject ) && AutoPlaceObjectAnywhere( pSoldier, &gTempObject, TRUE ) );
				}
			}
			else
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[2], pSoldier->GetName() );
			}
		}
		break;

		case STRUCTURE_READFILE:
		{
			if ( aSuccess )
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[3], pSoldier->GetName() );

				// travnik: a successful read may grant the item set in the xml (<usItemIndex>).
				UINT16 usGrantItem = gStructures[structindex].usItemIndex;
				if ( usGrantItem != 0 && usGrantItem < MAXITEMS )
				{
					fRealSuccess = ( CreateItem( usGrantItem, 100, &gTempObject ) && AutoPlaceObjectAnywhere( pSoldier, &gTempObject, TRUE ) );
				}
			}
			else
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[4], pSoldier->GetName() );
			}
		}
		break;

		case STRUCTURE_WATERTAP:
		{
			if ( aSuccess )
			{
				DrinkFromWaterTap( pSoldier );
			}
			else
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[5], pSoldier->GetName() );
			}
		}
		break;

		case STRUCTURE_SODAMACHINE:
		{
			// travnik: the item sold by this machine comes from the xml (usItemIndex), no global flag lookup
			UINT16 usSodaIndex = gStructures[structindex].usItemIndex;

			// we still have to determine whether the item exists, and whether we can pay for it
			if ( aSuccess )
			{
				aSuccess = FALSE;

				// only if a valid item is defined can we proceed to sell one
				if ( usSodaIndex != 0 && usSodaIndex < MAXITEMS )
				{
					if ( LaptopSaveInfo.iCurrentBalance >= Item[usSodaIndex].usPrice )
					{
						aSuccess = TRUE;
					}
				}
			}

			// travnik: the purchase only counts as a use if the item was actually handed over.
			fRealSuccess = FALSE;

			if ( aSuccess )
			{
				if ( CreateItem( usSodaIndex, 100, &gTempObject ) && AutoPlaceObjectAnywhere( pSoldier, &gTempObject, TRUE ) )
				{
					fRealSuccess = TRUE;

					// travnik: charge the player - AddTransactionToPlayersBook does balance += amount,
					// so spending must be passed as a negative value (see Strategic/LuaInitNPCs.cpp).
					AddTransactionToPlayersBook( TRANSFER_FUNDS_TO_MERC, pSoldier->ubProfile, GetWorldTotalMin(), -(INT32)Item[usSodaIndex].usPrice );

					PlayJA2SampleFromFile( "Sounds\\soda_machine.wav", kSampleRate, SoundVolume( MIDVOLUME, pSoldier->sGridNo ), kSampleLoops, SoundDir( pSoldier->sGridNo ) );

					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[6], pSoldier->GetName(), Item[usSodaIndex].szItemName );
				}
			}
			else
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[7], pSoldier->GetName() );
			}
		}
		break;

	default:
		break;
	}

	return fRealSuccess;
}

UINT8 InteractiveActions::GetCursor( SOLDIERTYPE *pSoldier, INT32 sGridNo, UINT32 uiCursorFlags )
{
	// DRAW PATH TO GUY
	HandleUIMovementCursor( pSoldier, uiCursorFlags, sGridNo, MOVEUI_TARGET_INTERACTIVEACTION );

	UINT16 structindex;
	UINT16 possibleaction = PossibleAtGridNo( sGridNo, pSoldier->pathing.bLevel, structindex );

	// travnik: the merc and the camera must be on the same level. The reference returned
	// NO_UICURSOR here, which made the mouse cursor disappear entirely (Interface Cursors
	// maps NO_UICURSOR to VIDEO_NO_CURSOR). Mirror HandleHandcuffCursor/HandleApplyItemCursor
	// and return a visible red cursor instead; only a same-level action can turn grey.
	BOOLEAN fSameLevel = ( pSoldier->pathing.bLevel == gsInterfaceLevel );

	UINT16 skill = GetSkill( pSoldier, sGridNo, pSoldier->pathing.bLevel, possibleaction );

	// travnik: grey = the action will succeed, red = it will fail. Compare the actual skill
	// against the xml difficulty (the reference used a plain "skill != 0" test).
	BOOLEAN fWillSucceed = ( fSameLevel && possibleaction != STRUCTURE_NO_ACTION && skill >= gStructures[structindex].difficulty );

	switch ( possibleaction )
	{
	case STRUCTURE_HACKABLE:
		return fWillSucceed ? HACK_GREY_UICURSOR : HACK_RED_UICURSOR;

	case STRUCTURE_READFILE:
		return fWillSucceed ? READFILE_GREY_UICURSOR : READFILE_RED_UICURSOR;

	case STRUCTURE_WATERTAP:
		return fWillSucceed ? WATERTAP_GREY_UICURSOR : WATERTAP_RED_UICURSOR;

	case STRUCTURE_SODAMACHINE:
		return fWillSucceed ? SODAMACHINE_GREY_UICURSOR : SODAMACHINE_RED_UICURSOR;

	default:
		break;
	}

	// travnik: never hide the cursor - fall back to the generic invalid-action cursor.
	return INVALID_ACTION_UICURSOR;
}

// travnik: --- persistent per-object use counters (SaveSections tail) -------------------
// travnik: payload layout: UINT32 uiCount, then uiCount records of
// travnik: { INT16 sectorX, INT16 sectorY, INT8 sectorZ, INT32 gridNo, INT8 bLevel, UINT16 used }.
// travnik: The framing (id/version/size) is provided by SaveSections; SAVE_GAME_VERSION
// travnik: is not bumped. A section version lets the layout evolve independently.

namespace
{
	// travnik: version of this section's payload layout (grows on layout changes only).
	const UINT32 INTERACTIVE_ACTIONS_SECTION_VERSION = 1;

	// travnik: packed on-disk record; written field-by-field (no struct padding).
	// On-disk size of one record in bytes.
	const UINT32 kObjectUseRecordSize = sizeof( INT16 ) + sizeof( INT16 ) + sizeof( INT8 ) + sizeof( INT32 ) + sizeof( INT8 ) + sizeof( UINT16 );
}

BOOLEAN InteractiveActions::SaveSection( HWFILE hFile )
{
	// travnik: nothing to persist - skip the section entirely instead of writing an empty
	// one (header + zero count). WriteAll() only checks that a writer is registered, so
	// returning TRUE here is safe; on load an absent section leaves the feature at its
	// default (empty) state. This keeps the tail (and the savegame) smaller when the
	// feature was never used.
	if ( gObjectUses.empty() )
		return TRUE;

	SaveSections::SectionWriteContext ctx;
	if ( !SaveSections::BeginSection( hFile, SaveSectionsData::SAVE_SECTION_INTERACTIVE_ACTIONS, INTERACTIVE_ACTIONS_SECTION_VERSION, &ctx ) )
		return FALSE;

	const UINT32 uiCount = (UINT32)gObjectUses.size();
	if ( !SaveSections::WriteBlob( hFile, &uiCount, sizeof( uiCount ) ) )
		return FALSE;

	for ( std::map<ObjectKey, UINT16>::const_iterator it = gObjectUses.begin(); it != gObjectUses.end(); ++it )
	{
		const ObjectKey& key = it->first;

		if ( !SaveSections::WriteBlob( hFile, &key.sectorX, sizeof( key.sectorX ) ) ||
			 !SaveSections::WriteBlob( hFile, &key.sectorY, sizeof( key.sectorY ) ) ||
			 !SaveSections::WriteBlob( hFile, &key.sectorZ, sizeof( key.sectorZ ) ) ||
			 !SaveSections::WriteBlob( hFile, &key.gridNo, sizeof( key.gridNo ) ) ||
			 !SaveSections::WriteBlob( hFile, &key.bLevel, sizeof( key.bLevel ) ) ||
			 !SaveSections::WriteBlob( hFile, &it->second, sizeof( it->second ) ) )
		{
			return FALSE;
		}
	}

	return SaveSections::EndSection( hFile, &ctx );
}

BOOLEAN InteractiveActions::LoadSection( HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize )
{
	// travnik: clear whatever is there before reading (a section must fully replace state).
	gObjectUses.clear();

	// travnik: a newer section version is not understood by this build. ReadAll() requires
	// the reader to consume exactly uiSize bytes, so skip the payload and keep defaults.
	if ( uiSectionVersion > INTERACTIVE_ACTIONS_SECTION_VERSION )
		return SaveSections::SkipBytes( hFile, uiSize );

	if ( uiSize < sizeof( UINT32 ) )
		return FALSE;

	UINT32 uiCount = 0;
	UINT32 uiNumBytesRead = 0;
	if ( !FileRead( hFile, &uiCount, sizeof( uiCount ), &uiNumBytesRead ) || uiNumBytesRead != sizeof( uiCount ) )
		return FALSE;

	// travnik: the payload must hold exactly uiCount records after the count field.
	if ( (UINT64)uiSize != (UINT64)sizeof( uiCount ) + (UINT64)uiCount * kObjectUseRecordSize )
		return FALSE;

	// travnik: read into a local map and swap only on success, so a read error in the
	// middle of the loop leaves gObjectUses fully replaced (empty) rather than partially
	// filled with a truncated set of counters.
	std::map<ObjectKey, UINT16> loaded;

	for ( UINT32 i = 0; i < uiCount; ++i )
	{
		ObjectKey key;
		UINT16 usUsed = 0;

		if ( !FileRead( hFile, &key.sectorX, sizeof( key.sectorX ), &uiNumBytesRead ) || uiNumBytesRead != sizeof( key.sectorX ) ||
			 !FileRead( hFile, &key.sectorY, sizeof( key.sectorY ), &uiNumBytesRead ) || uiNumBytesRead != sizeof( key.sectorY ) ||
			 !FileRead( hFile, &key.sectorZ, sizeof( key.sectorZ ), &uiNumBytesRead ) || uiNumBytesRead != sizeof( key.sectorZ ) ||
			 !FileRead( hFile, &key.gridNo,  sizeof( key.gridNo ),  &uiNumBytesRead ) || uiNumBytesRead != sizeof( key.gridNo ) ||
			 !FileRead( hFile, &key.bLevel, sizeof( key.bLevel ), &uiNumBytesRead ) || uiNumBytesRead != sizeof( key.bLevel ) ||
			 !FileRead( hFile, &usUsed,     sizeof( usUsed ),      &uiNumBytesRead ) || uiNumBytesRead != sizeof( usUsed ) )
		{
			return FALSE;
		}

		loaded[key] = usUsed;
	}

	// travnik: commit the fully-read set; gObjectUses was cleared above, so on the early
	// returns the feature is left with empty (default) state, never a partial one.
	gObjectUses.swap( loaded );

	return TRUE;
}

void InteractiveActions::ResetSection()
{
	gObjectUses.clear();
}
