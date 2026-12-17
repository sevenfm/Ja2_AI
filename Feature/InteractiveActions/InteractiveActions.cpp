// travnik: interactive actions - Flugente port (r8278, core commit 99f5be0e).
// Feature module (Tier 3): runtime logic for interactive structures. The data table
// and its xml parser live in InteractiveActionsInternal.h / InteractiveActionsXml.cpp;
// legacy files only keep thin hook calls into this namespace.

#include <algorithm>
#include <cstring>
#include <stdio.h>

#include "Feature/InteractiveActions/InteractiveActions.h"
#include "Feature/InteractiveActions/InteractiveActionsInternal.h"
#include "Feature/InteractiveActions/InteractiveActionsLua.h"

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

namespace
{
	// travnik: shared sample playback parameters.
	const UINT32 kSampleRate = RATE_11025;
	const UINT32 kSampleLoops = 1;
}

// travnik: the action table is filled by InteractiveActionsXml.cpp (ReadStats) and read here.
namespace InteractiveActions
{
	Structure gStructures[MAX_STRUCTURES];
	UINT32 gStructureCount = 0;
}

UINT16 InteractiveActions::PossibleAtGridNo( INT32 sGridNo, UINT8 usLevel, UINT16& arusStructIndex )
{
	arusStructIndex = 0;

	STRUCTURE * pStruct = FindStructure( sGridNo, (STRUCTURE_GENERIC) );
	if ( pStruct )
	{
		// if this is a multi-tile structure, be sure to use the base gridno
		if ( !(pStruct->fFlags & STRUCTURE_BASE_TILE) )
		{
			pStruct = FindBaseStructure( pStruct );

			if ( !pStruct )
				return STRUCTURE_NO_ACTION;
		}

		LEVELNODE* pNode = FindLevelNodeBasedOnStructure( pStruct->sGridNo, pStruct );

		if ( pNode )
		{
			UINT16 usIndex = pNode->usIndex;
			UINT32 uiTileType = 0;
			if ( GetTileType( usIndex, &uiTileType ) )
			{
				BOOLEAN foundmatch_precise	= FALSE;
				BOOLEAN foundmatch_sector	= FALSE;
				BOOLEAN foundmatch_any		= FALSE;

				UINT8 sector = SECTOR( gWorldSectorX, gWorldSectorY );

				int foundindex = 0;
				if ( gTilesets[giCurrentTilesetID].TileSurfaceFilenames[uiTileType][0] )
				{
					for ( int i = 0; i < (int)gStructureCount; ++i )
					{
						if ( !_strnicmp( gTilesets[giCurrentTilesetID].TileSurfaceFilenames[uiTileType], gStructures[i].szTileSetName, 11 ) )
						{
							std::vector<UINT16> tmpvec = gStructures[i].tileindexvector;

							std::vector<UINT16>::iterator it = std::find( tmpvec.begin(), tmpvec.end(), pStruct->pDBStructureRef->pDBStructure->usStructureNumber );

							if ( it != tmpvec.end() )
							{
								if ( gStructures[i].sector == sector && gStructures[i].sectorlevel == gbWorldSectorZ )
								{
									foundmatch_sector = TRUE;
									foundindex = i;

									if ( gStructures[i].sLevel == usLevel || gStructures[i].sLevel == -1 )
									{
										std::vector<INT32> tmpgridnovec = gStructures[i].gridnovector;

										std::vector<INT32>::iterator it_gridno = std::find( tmpgridnovec.begin(), tmpgridnovec.end(), pStruct->sGridNo );

										if ( it_gridno != tmpgridnovec.end() )
										{
											foundmatch_precise = TRUE;
											break;
										}
									}
								}
								// some actions can be defined everywhere
								else if ( !foundmatch_sector && gStructures[i].sector == -1 && gStructures[i].sectorlevel == -1 )
								{
									foundmatch_any = TRUE;
									foundindex = i;
								}
							}
						}
					}
				}
				// otherwise, check first tileset (GENERIC 1)
				else if ( gTilesets[0].TileSurfaceFilenames[uiTileType][0] )
				{
					for ( int i = 0; i < (int)gStructureCount; ++i )
					{
						if ( !_strnicmp( gTilesets[0].TileSurfaceFilenames[uiTileType], gStructures[i].szTileSetName, 11 ) )
						{
							std::vector<UINT16> tmpvec = gStructures[i].tileindexvector;

							std::vector<UINT16>::iterator it = std::find( tmpvec.begin(), tmpvec.end(), pStruct->pDBStructureRef->pDBStructure->usStructureNumber );

							if ( it != tmpvec.end() )
							{
								if ( gStructures[i].sector == sector && gStructures[i].sectorlevel == gbWorldSectorZ )
								{
									foundmatch_sector = TRUE;
									foundindex = i;

									if ( gStructures[i].sLevel == usLevel || gStructures[i].sLevel == -1 )
									{
										std::vector<INT32> tmpgridnovec = gStructures[i].gridnovector;

										std::vector<INT32>::iterator it_gridno = std::find( tmpgridnovec.begin(), tmpgridnovec.end(), pStruct->sGridNo );

										if ( it_gridno != tmpgridnovec.end() )
										{
											foundmatch_precise = TRUE;
											break;
										}
									}
								}
								else if ( !foundmatch_sector && gStructures[i].sector == -1 && gStructures[i].sectorlevel == -1 )
								{
									foundmatch_any = TRUE;
									foundindex = i;
								}
							}
						}
					}
				}

				if ( foundmatch_any || foundmatch_sector || foundmatch_precise )
				{
					arusStructIndex = foundindex;

					return gStructures[foundindex].sActionType;
				}
			}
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

		INT8 invsize = (INT8)pSoldier->inv.size();							// remember inventorysize, so we don't call size() repeatedly

		for ( INT8 bLoop = 0; bLoop < invsize; ++bLoop )					// ... for all items in our inventory ...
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

void InteractiveActions::ExecuteResult( SOLDIERTYPE *pSoldier, INT32 sGridNo, UINT16 possibleaction, INT32 difficulty, INT32 luaactionid, UINT16 skill )
{
	if ( !pSoldier )
		return;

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

		HandleLuaResult( ctx );
	}
	else
	{
		DefaultResult( sGridNo, pSoldier->ubID, (skill >= difficulty) );
	}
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
	UINT16 possibleaction = PossibleAtGridNo( sGridNo, pSoldier->pathing.bLevel, structindex );

	UINT16 skill = GetSkill( pSoldier, sGridNo, pSoldier->pathing.bLevel, possibleaction );

	INT32 difficulty = gStructures[structindex].difficulty;
	INT32 luaactionid = gStructures[structindex].luaactionid;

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
	ExecuteResult( pSoldier, sGridNo, possibleaction, difficulty, luaactionid, skill );
}

void InteractiveActions::DefaultResult( INT32 sGridNo, UINT8 ubID, BOOLEAN aSuccess )
{
	SOLDIERTYPE* pSoldier = NULL;
	if ( ubID != NOBODY )
		pSoldier = MercPtrs[ubID];

	// we need a valid soldier and a valid object
	if ( !pSoldier )
		return;

	// needs to be a valid location
	if ( TileIsOutOfBounds( sGridNo ) )
		return;

	UINT16 structindex;
	UINT16 possibleaction = PossibleAtGridNo( sGridNo, pSoldier->pathing.bLevel, structindex );

	switch ( possibleaction )
	{
		case STRUCTURE_HACKABLE:
		{
			if ( aSuccess )
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szInteractiveActionText[1], pSoldier->GetName() );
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

			if ( aSuccess )
			{
				if ( CreateItem( usSodaIndex, 100, &gTempObject ) && AutoPlaceObjectAnywhere( pSoldier, &gTempObject, TRUE ) )
				{
					AddTransactionToPlayersBook( TRANSFER_FUNDS_TO_MERC, pSoldier->ubProfile, GetWorldTotalMin(), Item[usSodaIndex].usPrice );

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
}

UINT8 InteractiveActions::GetCursor( SOLDIERTYPE *pSoldier, INT32 sGridNo, UINT32 uiCursorFlags )
{
	// DRAW PATH TO GUY
	HandleUIMovementCursor( pSoldier, uiCursorFlags, sGridNo, MOVEUI_TARGET_INTERACTIVEACTION );

	UINT16 structindex;
	UINT16 possibleaction = PossibleAtGridNo( sGridNo, pSoldier->pathing.bLevel, structindex );
	UINT16 skill = GetSkill( pSoldier, sGridNo, pSoldier->pathing.bLevel, possibleaction );

	if ( possibleaction == STRUCTURE_HACKABLE )
		return skill ? HACK_GREY_UICURSOR : HACK_RED_UICURSOR;
	else if ( possibleaction == STRUCTURE_READFILE )
		return skill ? READFILE_GREY_UICURSOR : READFILE_RED_UICURSOR;
	else if ( possibleaction == STRUCTURE_WATERTAP )
		return skill ? WATERTAP_GREY_UICURSOR : WATERTAP_RED_UICURSOR;
	else if ( possibleaction == STRUCTURE_SODAMACHINE )
		return skill ? SODAMACHINE_GREY_UICURSOR : SODAMACHINE_RED_UICURSOR;

	return NO_UICURSOR;
}
