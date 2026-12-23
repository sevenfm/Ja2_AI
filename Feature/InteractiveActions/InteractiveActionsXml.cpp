// travnik: interactive actions - Flugente port (r8278, core commit 99f5be0e).
// Parses TableData\Map\InteractiveActions.xml which maps structures (computers,
// file cabinets, water taps, soda machines) to actions. The parsed table is kept in
// InteractiveActions.cpp and reached through InteractiveActionsInternal.h.

#include <cstring>
#include <stdio.h>

#include "Feature/InteractiveActions/InteractiveActions.h"
#include "Feature/InteractiveActions/InteractiveActionsInternal.h"

#include "sgp.h"
#include "overhead.h"
#include "Debug Control.h"
#include "expat.h"
#include "XML.h"

namespace
{
	struct ParseData
	{
		PARSE_STAGE	curElement;

		CHAR8		szCharData[MAX_CHAR_DATA_LENGTH + 1];

		// travnik: the entry currently being parsed; committed to the table in </ACTION>.
		// No fixed-size backing array anymore - a large xml can no longer overflow it.
		InteractiveActions::Structure	curStructure;

		UINT32			currentDepth;
		UINT32			maxReadDepth;

		// travnik: initialize every field. Without this, szCharData is indeterminate and
		// CharacterData() could call strlen() on garbage before the first tag opens (e.g.
		// whitespace between <?xml?> and <INTERACTIVEACTIONS> at depth 0) - undefined
		// behaviour (Cppcheck).
		ParseData()
			: curElement( ELEMENT_NONE ),
			  currentDepth( 0 ),
			  maxReadDepth( 0 )
		{
			szCharData[0] = '\0';
		}
	};

	void XMLCALL
	StartElement( void *userData, const XML_Char *name, const XML_Char **atts )
	{
		ParseData * pData = (ParseData *)userData;

		if ( pData->currentDepth <= pData->maxReadDepth ) //are we reading this element?
		{
			if ( strcmp( name, "INTERACTIVEACTIONS" ) == 0 && pData->curElement == ELEMENT_NONE )
			{
				pData->curElement = ELEMENT_LIST;

				pData->maxReadDepth++; //we are not skipping this element
			}
			else if ( strcmp( name, "ACTION" ) == 0 && pData->curElement == ELEMENT_LIST )
			{
				pData->curElement = ELEMENT;

				// travnik: start each entry from a clean default so fields of a previous
				// <ACTION> can never leak into the next one.
				pData->curStructure = InteractiveActions::Structure();

				pData->maxReadDepth++; //we are not skipping this element
			}
			else if ( pData->curElement == ELEMENT &&
					  ( strcmp( name, "SectorGrid" ) == 0 ||
						strcmp( name, "sectorlevel" ) == 0 ||
						strcmp( name, "szTileSetName" ) == 0 ||
						strcmp( name, "usTileIndex" ) == 0 ||
						strcmp( name, "sStructureGridno" ) == 0 ||
						strcmp( name, "sLevel" ) == 0 ||
						strcmp( name, "sActionType" ) == 0 ||
						strcmp( name, "difficulty" ) == 0 ||
						strcmp( name, "usUses" ) == 0 ||
						strcmp( name, "usItemIndex" ) == 0 ||
						strcmp( name, "luaactionid" ) == 0 ) )
			{
				pData->curElement = ELEMENT_PROPERTY;

				pData->maxReadDepth++; //we are not skipping this element
			}

			pData->szCharData[0] = '\0';
		}

		pData->currentDepth++;
	}

	void XMLCALL
	CharacterData( void *userData, const XML_Char *str, int len )
	{
		ParseData * pData = (ParseData *)userData;

		if ( ( pData->currentDepth <= pData->maxReadDepth ) &&
			 ( strlen( pData->szCharData ) < MAX_CHAR_DATA_LENGTH )
			 )
		{
			strncat( pData->szCharData, str, __min( (unsigned int)len, MAX_CHAR_DATA_LENGTH - strlen( pData->szCharData ) ) );
		}
	}

	void XMLCALL
	EndElement( void *userData, const XML_Char *name )
	{
		ParseData * pData = (ParseData *)userData;

		if ( pData->currentDepth <= pData->maxReadDepth ) //we're at the end of an element that we've been reading
		{
			if ( strcmp( name, "INTERACTIVEACTIONS" ) == 0 )
			{
				pData->curElement = ELEMENT_NONE;
			}
			else if ( strcmp( name, "ACTION" ) == 0 )
			{
				pData->curElement = ELEMENT_LIST;

				// travnik: append the finished entry; the table grows on demand.
				InteractiveActions::gStructures.push_back( pData->curStructure );
			}
			else if ( strcmp( name, "SectorGrid" ) == 0 )
			{
				pData->curElement = ELEMENT;

				// travnik: guard against an empty <SectorGrid/> before reading the y char.
				if ( pData->szCharData[0] != '\0' )
				{
					UINT8	x, y;

					y = (UINT8)pData->szCharData[0] & 0x1F;
					x = (UINT8)atol( &pData->szCharData[1] );
					if ( x > 0 && x <= 16 && y > 0 && y <= 16 )
					{
						pData->curStructure.sector = SECTOR( x, y );
					}
				}
			}
			else if ( strcmp( name, "sectorlevel" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.sectorlevel = min( 3, max( -1, (INT8)atol( pData->szCharData ) ) );
			}
			else if ( strcmp( name, "szTileSetName" ) == 0 )
			{
				pData->curElement = ELEMENT;

				// travnik: guarantee null-termination (strncpy does not, when the name is too long).
				strncpy( pData->curStructure.szTileSetName, pData->szCharData, InteractiveActions::TILESET_NAME_LENGTH - 1 );
				pData->curStructure.szTileSetName[InteractiveActions::TILESET_NAME_LENGTH - 1] = '\0';
			}
			else if ( strcmp( name, "usTileIndex" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.tileindexvector.push_back( (UINT16)atol( pData->szCharData ) );
			}
			else if ( strcmp( name, "sStructureGridno" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.gridnovector.push_back( (INT32)atol( pData->szCharData ) );
			}
			else if ( strcmp( name, "sLevel" ) == 0 )
			{
				pData->curElement = ELEMENT;

				// travnik: keep the documented range [-1, 1] (-1 = "any level"), do not clamp -1 to 0.
				pData->curStructure.sLevel = min( 1, max( -1, (INT8)atol( pData->szCharData ) ) );
			}
			else if ( strcmp( name, "sActionType" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.sActionType = (UINT16)atol( pData->szCharData );
			}
			else if ( strcmp( name, "difficulty" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.difficulty = (INT32)atol( pData->szCharData );
			}
			else if ( strcmp( name, "usUses" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.usUses = (UINT16)atol( pData->szCharData );
			}
			else if ( strcmp( name, "usItemIndex" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.usItemIndex = (UINT16)atol( pData->szCharData );
			}
			else if ( strcmp( name, "luaactionid" ) == 0 )
			{
				pData->curElement = ELEMENT;
				pData->curStructure.luaactionid = (INT32)atol( pData->szCharData );
			}

			pData->maxReadDepth--;
		}

		pData->currentDepth--;
	}
}

BOOLEAN InteractiveActions::ReadStats( STR fileName )
{
	HWFILE		hFile;
	UINT32		uiBytesRead;
	UINT32		uiFSize;
	CHAR8 *		lpcBuffer;
	XML_Parser	parser = XML_ParserCreate( NULL );

	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, "Loading InteractiveActions.xml" );

	// travnik: drop any previously parsed table so a reload cannot leave stale entries.
	InteractiveActions::gStructures.clear();

	if ( !parser )
		return( FALSE );

	// Open the file
	hFile = FileOpen( fileName, FILE_ACCESS_READ, FALSE );
	if ( !hFile )
	{
		XML_ParserFree( parser );
		return( FALSE );
	}

	uiFSize = FileGetSize( hFile );
	lpcBuffer = (CHAR8 *)MemAlloc( uiFSize + 1 );

	//Read in block
	if ( !FileRead( hFile, lpcBuffer, uiFSize, &uiBytesRead ) )
	{
		MemFree( lpcBuffer );
		FileClose( hFile );
		XML_ParserFree( parser );
		return( FALSE );
	}

	lpcBuffer[uiFSize] = 0; //add a null terminator

	FileClose( hFile );

	XML_SetElementHandler( parser, StartElement, EndElement );
	XML_SetCharacterDataHandler( parser, CharacterData );

	ParseData pData;	// travnik: fields are initialized by its default constructor

	XML_SetUserData( parser, &pData );

	if ( !XML_Parse( parser, lpcBuffer, uiFSize, TRUE ) )
	{
		CHAR8 errorBuf[511];

		sprintf( errorBuf, "XML Parser Error in InteractiveActions.xml: %s at line %d", XML_ErrorString( XML_GetErrorCode( parser ) ), XML_GetCurrentLineNumber( parser ) );
		LiveMessage( errorBuf );

		MemFree( lpcBuffer );
		XML_ParserFree( parser );
		return FALSE;
	}

	MemFree( lpcBuffer );

	XML_ParserFree( parser );

	return( TRUE );
}
