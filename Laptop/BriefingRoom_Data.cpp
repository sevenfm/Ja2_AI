	//#include "Laptop All.h"
	#include "laptop.h"
	#include "aim.h"
	#include "Utilities.h"
	#include "WCheck.h"
	#include "WordWrap.h"
	#include "Text.h"
	#include "Encrypted File.h"
	#include "Soldier Profile.h"
	#include "Sound Control.h"
	#include "Campaign Types.h"
	#include "Quests.h"
	#include "Tactical Save.h"
	#include "BriefingRoom_Data.h"

#define MAX_FILTR_LOCATION_BUTTONS 11
#define FILTR_INVENTORY_BUTTONS 5
#define FILTR_BUTTONS_CHARACTER 8
#define NO_FILTR -1
#define NONE_FILTR 0

UINT32 	gFiltrBox = -1;
// sevenfm_AI: file-local handles for Briefing Room background, active mission image, and page/mission buttons
static INT32	s_guiBriefingLocationButtons[3] = { -1, -1, -1 };
static INT32	s_guiBriefingLocationButtonsImage = -1;
static INT32	s_guiBriefingPageButtons[3] = { -1, -1, -1 };
static INT32	s_guiBriefingPageButtonsImage = -1;
static UINT32	s_guiBriefingImage = 0;
static BOOLEAN	s_fBriefingImageLoaded = FALSE;
static BOOLEAN	s_fBriefingBgLoaded = FALSE;

static void DeleteBriefingRoomImage( void )
{
	if ( s_fBriefingImageLoaded )
	{
		DeleteVideoObjectFromIndex( s_guiBriefingImage );
		s_guiBriefingImage = 0;
		s_fBriefingImageLoaded = FALSE;
	}
}

INT32 	ID = 0;
INT32 	IDimage = 0;
INT32 	MaxImages = 1;
INT32 	IDNewLocation = 0;
UINT32 	LocationID = 0;
INT32 	MaxLocation = 0;
INT32 	ENCYCLOPEDIA_PAGE =	2;
BOOLEAN	fFirstTimeInEncyclopediaLocation = TRUE;
UINT32 FiltrID = 0;
BOOLEAN ResetVal = FALSE;

UINT32 IDPageEncyData;
void InitData ( BOOLEAN bInit );

#define		ENCYCLOPEDIA_LOCATION_PAGE1_X					(LAPTOP_SCREEN_UL_X + 100)
#define		ENCYCLOPEDIA_LOCATION_PAGE1_Y					(LAPTOP_SCREEN_WEB_UL_Y + 357)
#define		ENCYCLOPEDIA_LOCATION_FILTER_Y					(LAPTOP_SCREEN_WEB_UL_Y + 10)
#define		ENCYCLOPEDIA_LOCATION_PAGE_COLOR_UP				FONT_MCOLOR_DKWHITE
#define		ENCYCLOPEDIA_LOCATION_PAGE_COLOR_DOWN			138
#define		ENCYCLOPEDIA_LOCATION_PAGE_FONT					FONT10ARIAL
#define		ENCYCLOPEDIA_LOCATION_PAGE_GAP					ENCYCLOPEDIA_LOCATION_BOTTOM_BUTTON_START_WIDTH + 25
#define		ENCYCLOPEDIA_LOCATION_BOTTOM_BUTTON_START_WIDTH	75
#define		ENCYCLOPEDIA_LOCATION_BOX_X						LAPTOP_SCREEN_UL_X + (500-ENCYCLOPEDIA_LOCATION_BOX_WIDTH)/2
#define		ENCYCLOPEDIA_LOCATION_BOX_Y						iScreenHeightOffset + 260 + LAPTOP_SCREEN_WEB_DELTA_Y
#define		ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP			4
#define		ENCYCLOPEDIA_LOCATION_BOX_WIDTH					400//309
#define		ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH			400//296
#define		ENCYCLOPEDIA_LOCATION_BOX_SECTION_HEIGHT		9
#define		ENCYCLOPEDIA_LOCATION_BOX_FONT					FONT10ARIAL
#define		ENCYCLOPEDIA_LOCATION_BOX_COLOR					FONT_MCOLOR_WHITE
#define		ENCYCLOPEDIA_LOCATION_BOX_DESC_X				ENCYCLOPEDIA_LOCATION_BOX_X + 8
#define		ENCYCLOPEDIA_LOCATION_PANEL_HEIGHT				0//52
#define		ENCYCLOPEDIA_LOCATION_PANEL_Y					ENCYCLOPEDIA_LOCATION_BOX_Y + 6
#define		ENCYCLOPEDIA_LOCATION_BOX_DESC_Y				ENCYCLOPEDIA_LOCATION_PANEL_Y + ENCYCLOPEDIA_LOCATION_PANEL_HEIGHT + 5

#define ENCYCLOPEDIA_IMAGE_X LAPTOP_SCREEN_UL_X
#define ENCYCLOPEDIA_IMAGE_Y iScreenHeightOffset + LAPTOP_SCREEN_WEB_DELTA_Y
#define ENCYCLOPEDIA_FILTR_BUTTON_GAP	16

void SelectFiltrButtonsRegionCallBack(GUI_BUTTON * btn, INT32 reason );
// sevenfm_AI: forward declarations for restored Briefing Room page/mission navigation callbacks
void SelectEncyclopediaLocationPageRegionCallBack(GUI_BUTTON * btn, INT32 reason );
void SelectEncyclopediaLocationRegionCallBack(GUI_BUTTON * btn, INT32 reason );

//void BtnEncyclopediaTogglesCallback( GUI_BUTTON *btn, INT32 reason );
void RenderButtonDisabled();
void RenderButtonDisabled2();
void RenderButtonDisabled3();
void RenderButtonDisabled4();
void RenderBoxDisabledButton();
BOOLEAN  RenderMap();
void CopyToTemp ( BRIEFINGROOM_M_DATA *Ency, BOOLEAN bFiltr, INT32 sort, INT32 TypFiltr, BOOLEAN ShowBox );
void ResetTemp();
void UnLoadMenuButtons ();

#define MAX_NUMBER_OF_OPTION_TOGGLES 5

BOOLEAN bBriefingRoom  = FALSE;
BOOLEAN bBriefingRoomSpecialMission  = FALSE;

BOOLEAN bPage2 = FALSE;
BOOLEAN bPage3 = FALSE;

#define MAX_MISSION_BUTTONS 2

BOOLEAN bSoundButtons = FALSE;
UINT32 	guiSoundButtons[ MAX_MISSION_BUTTONS ];
// sevenfm_AI: initialize to NO_SAMPLE so SoundStop is not called on sound handle 0 before any audio plays
UINT32	uiSoundSampleBR = NO_SAMPLE;
INT32  	guiSoundButtonsImage = -1;
MOUSE_REGION	gSelectedSoundButtonTextRegion[ MAX_MISSION_BUTTONS ];
void SelectSoundButtonsRegionCallBack(GUI_BUTTON * btn, INT32 reason );

BOOLEAN LoadBriefingRoomFromLoadGameFile( HWFILE hFile );
BOOLEAN SaveBriefingRoomToSaveGameFile( HWFILE hFile );

void BackupBRandEncyclopedia ( BRIEFINGROOM_M_DATA *EncyBackup, BRIEFINGROOM_M_DATA *Ency, UINT32 NUM);

#ifdef ENABLE_BRIEFINGROOM
BRIEFINGROOM_M_DATA gbriefingRoomDataTemp[ NUM_MAX_TEMP ];
#endif

#ifdef ENABLE_BRIEFINGROOM
BRIEFINGROOM_M_DATA gBriefingRoomData[ NUM_MISSION ];
BRIEFINGROOM_M_DATA gBriefingRoomSpecialMissionData[ NUM_MISSION ];

BRIEFINGROOM_M_DATA gBriefingRoomDataBackup[ NUM_MISSION ];
BRIEFINGROOM_M_DATA gBriefingRoomSpecialMissionDataBackup[ NUM_MISSION ];

MISSION_SAVE saveBriefingRoomData[ NUM_MISSION ];
MISSION_SAVE saveBriefingRoomSpecialMissionData[ NUM_MISSION ];
MISSION_SAVE saveMissionData[ NUM_MISSION ];
#else
BRIEFINGROOM_M_DATA gBriefingRoomData[ 1 ];
#endif // ENABLE_BRIEFINGROOM

#ifdef ENABLE_BRIEFINGROOM
BRIEFINGROOM_M_DATA gLoadBriefingRoomReservedData1[ NUM_SECTOR ];
BRIEFINGROOM_M_DATA gLoadBriefingRoomReservedData2[ NUM_PROFILES ];
BRIEFINGROOM_M_DATA gLoadBriefingRoomReservedData3[ MAXITEMS ];
BRIEFINGROOM_M_DATA gLoadBriefingRoomReservedData4[ NUM_PROFILES ];
BRIEFINGROOM_M_DATA gLoadBriefingRoomReservedData5[ MAX_QUESTS ];

BOOLEAN saveBriefingRoomReservedData1[ NUM_SECTOR ];
ENCYCLOPEDIA_PROF_SAVE saveBriefingRoomReservedData2[ NUM_PROFILES ];
BOOLEAN saveBriefingRoomReservedData3[ MAXITEMS ];
BOOLEAN saveBriefingRoomReservedData4[ NUM_PROFILES ];
BOOLEAN saveBriefingRoomReservedData5[ MAX_QUESTS ];
#else
BRIEFINGROOM_M_DATA gLoadBriefingRoomReservedData1[];
#endif // ENABLE_BRIEFINGROOM

UINT32		guiRustEncyclopediaBackGround;

void ShowNPCEncyclopediaEntry(UINT8 ubNPC, BOOLEAN hidden)
{
#ifdef ENABLE_BRIEFINGROOM
	gLoadBriefingRoomReservedData2[ubNPC].Hidden = TRUE;
#endif
}

BOOLEAN DrawEncyclopediaDefaults()
{
#ifdef ENABLE_BRIEFINGROOM
	HVOBJECT hRustBackGroundHandle = NULL;

	// sevenfm_AI: guard background VObject handle so missing/unloaded background.sti never crashes BltVideoObject
	if ( s_fBriefingBgLoaded && GetVideoObject(&hRustBackGroundHandle, guiRustEncyclopediaBackGround) && hRustBackGroundHandle != NULL )
	{
		BltVideoObject(FRAME_BUFFER, hRustBackGroundHandle, 0,RUSTBACKGROUND_1_X, RUSTBACKGROUND_1_Y, VO_BLT_SRCTRANSPARENCY,NULL);
	}
#endif // ENABLE_BRIEFINGROOM
	return(TRUE);
}

BOOLEAN RemoveEncyclopediaDefaults()
{
#ifdef ENABLE_BRIEFINGROOM
	// sevenfm_AI: only delete background VObject if it was successfully loaded
	if ( s_fBriefingBgLoaded )
	{
		DeleteVideoObjectFromIndex(guiRustEncyclopediaBackGround);
		guiRustEncyclopediaBackGround = 0;
		s_fBriefingBgLoaded = FALSE;
	}
#endif // ENABLE_BRIEFINGROOM
	return(TRUE);
}

BOOLEAN InitEncyclopediaDefaults()
{
#ifdef ENABLE_BRIEFINGROOM
	VOBJECT_DESC    VObjectDesc;

	// sevenfm_AI: validate BriefingRoom\background.sti before loading and track load state
	if ( s_fBriefingBgLoaded )
	{
		return(TRUE);
	}
	if ( !FileExists("BriefingRoom\\background.sti") )
	{
		return(FALSE);
	}

	// load the Rust bacground graphic and add it
	VObjectDesc.fCreateFlags=VOBJECT_CREATE_FROMFILE;
	FilenameForBPP("BriefingRoom\\background.sti", VObjectDesc.ImageFile);
	if ( !AddVideoObject(&VObjectDesc, &guiRustEncyclopediaBackGround) )
	{
		return(FALSE);
	}
	s_fBriefingBgLoaded = TRUE;

#endif // ENABLE_BRIEFINGROOM
	return(TRUE);
}

BOOLEAN DisplayEncyclopediaLocationText()
{
	//DumpMemoryInfoIntoFile( "ExtremeMemoryDump.txt", FALSE );
	return(TRUE);
}

void ResetTemp()
{
#ifdef ENABLE_BRIEFINGROOM 

	UINT32 i,NUM_TEMP;
  
	NUM_TEMP = NUM_MISSION;
		
  	for(i=0; i<NUM_TEMP; i++)
	{
			gbriefingRoomDataTemp[i].uiIndex = i;
			// sevenfm: r8404
			//gbriefingRoomDataTemp[i].Name[ENCYCLOPEDIA_NAME_SIZE]  = '\0';	
			//gbriefingRoomDataTemp[i].sCode[ENCYCLOPEDIA_DECRIPTION_SIZE] = '\0';	
			gbriefingRoomDataTemp[i].Name[ENCYCLOPEDIA_NAME_SIZE-1]  = '\0';	
			gbriefingRoomDataTemp[i].sCode[ENCYCLOPEDIA_DECRIPTION_SIZE-1] = '\0';	

			gbriefingRoomDataTemp[i].sImagePositionX[0] = 0;
			gbriefingRoomDataTemp[i].sImagePositionY[0] = 0;	
			gbriefingRoomDataTemp[i].Hidden = FALSE;
			gbriefingRoomDataTemp[i].MaxPages = 0;
			gbriefingRoomDataTemp[i].MaxImages = -1;
						
			//Mission
			gbriefingRoomDataTemp[i].MissionID = i;
			gbriefingRoomDataTemp[i].NextMission = -1;
			gbriefingRoomDataTemp[i].CheckMission = 0;			
	}
#endif // ENABLE_BRIEFINGROOM
}

void BackupBRandEncyclopedia ( BRIEFINGROOM_M_DATA *EncyBackup, BRIEFINGROOM_M_DATA *Ency, UINT32 NUM)
{
#ifdef ENABLE_BRIEFINGROOM 

	UINT32 i,NUM_TEMP;

	NUM_TEMP = NUM_MISSION;
		
  	for(i=0; i<NUM_TEMP; i++)
	{
		Ency[i].uiIndex = EncyBackup[i].uiIndex;
		
		Ency[i].Hidden = EncyBackup[i].Hidden;

		Ency[i].bvisible = EncyBackup[i].bvisible;	

		Ency[i].MissionID = EncyBackup[i].MissionID;
		Ency[i].NextMission = EncyBackup[i].NextMission;
			
		Ency[i].CheckMission = EncyBackup[i].CheckMission;		
	}
	
#endif // ENABLE_BRIEFINGROOM
}

void CopyToTemp ( BRIEFINGROOM_M_DATA *Ency, BOOLEAN bFiltr, INT32 sort, INT32 TypFiltr, BOOLEAN ShowBox )
{
#ifdef ENABLE_BRIEFINGROOM
	UINT32 i, NUM_TEMP;
	
	BOOLEAN bBoxShow;
	ID = 0;
	IDimage = 0;
	MaxImages = 1;
	IDNewLocation = 0;
	LocationID = 0;
	MaxLocation = 0;
    bBoxShow = TRUE;
	ResetVal = FALSE;
	
	NUM_TEMP = NUM_MISSION;
		
  	for(i=0; i<NUM_TEMP; i++)
	{
	
		gbriefingRoomDataTemp[i].uiIndex = i;
		Ency[i].uiIndex = i;
			
			
		if ( bBriefingRoomSpecialMission  == TRUE )
		{
			
		}
		else if ( bBriefingRoom == TRUE )
		{
			
			//Mission ID
			gbriefingRoomDataTemp[MaxLocation].MissionID = Ency[i].MissionID;
			gbriefingRoomDataTemp[MaxLocation].NextMission = Ency[i].NextMission;
			gbriefingRoomDataTemp[MaxLocation].CheckMission = Ency[i].CheckMission;
		/*	
			if ( saveMissionData[i].CheckMission == MISSIONEND || saveMissionData[i].CheckMission == MISSIONNOSTARTED ) 
			{
				saveMissionData[i].CheckMission = MISSIONNOSTARTED;
				Ency[i].Hidden = TRUE;
			}
			else 
			{
				saveMissionData[i].CheckMission = MISSIONNOSTARTED;
				Ency[i].Hidden = FALSE; 
			}
		*/	
		
		}	
		
			
		if ( Ency[i].Hidden == TRUE && TypFiltr == NO_FILTR ) //&& Ency[i].Filtr != FALSE ) 
		{	

			bBoxShow = FALSE;	
					
			wcscpy(gbriefingRoomDataTemp[MaxLocation].Name, Ency[i].Name);
			
			gbriefingRoomDataTemp[MaxLocation].sImagePositionX[0] = Ency[i].sImagePositionX[0];
			gbriefingRoomDataTemp[MaxLocation].sImagePositionY[0] = Ency[i].sImagePositionY[0];
			
			
			gbriefingRoomDataTemp[MaxLocation].bvisible = Ency[i].bvisible;
			gbriefingRoomDataTemp[MaxLocation].Hidden = Ency[i].Hidden;	
				
			gbriefingRoomDataTemp[MaxLocation].MaxImages = Ency[i].MaxImages;
			
			gbriefingRoomDataTemp[MaxLocation].MaxPages = Ency[i].MaxPages;
			
			MaxLocation++;
			
		}
	}
	
	if ( bBoxShow == TRUE && ShowBox == TRUE ) 
	{
		ResetVal = TRUE;
		//DoLapTopMessageBox( MSG_BOX_LAPTOP_DEFAULT, pSectorPageText[ 4 ], LAPTOP_SCREEN, MSG_BOX_FLAG_OK, NULL);
	}
#endif // ENABLE_BRIEFINGROOM
}

void InitSoundButtons()
{
	UINT16	usPosY, i;
	guiSoundButtonsImage =	LoadButtonImage("BriefingRoom\\BUTTONF.sti", BUTTON_NO_IMAGE, 0, BUTTON_NO_IMAGE, 1, BUTTON_NO_IMAGE );

	usPosY = ENCYCLOPEDIA_LOCATION_FILTER_Y;
	for(i=0; i<MAX_MISSION_BUTTONS; i++)
	{
		guiSoundButtons[i] = CreateIconAndTextButton( guiSoundButtonsImage, pOtherButtonsText[i], ENCYCLOPEDIA_LOCATION_PAGE_FONT,
														ENCYCLOPEDIA_LOCATION_PAGE_COLOR_UP, DEFAULT_SHADOW,
														ENCYCLOPEDIA_LOCATION_PAGE_COLOR_DOWN, DEFAULT_SHADOW,
														TEXT_CJUSTIFIED,
														ENCYCLOPEDIA_LOCATION_PAGE1_X-92, usPosY, BUTTON_TOGGLE, MSYS_PRIORITY_HIGH,
														DEFAULT_MOVE_CALLBACK, SelectSoundButtonsRegionCallBack);
		SetButtonCursor(guiSoundButtons[i], CURSOR_WWW);
		MSYS_SetBtnUserData( guiSoundButtons[i], 0, i);
		usPosY += ENCYCLOPEDIA_FILTR_BUTTON_GAP;
		
		SetRegionFastHelpText( &gSelectedSoundButtonTextRegion[ i ], pOtherButtonsHelpText[i] );
		SetButtonFastHelpText( guiSoundButtons[ i ], pOtherButtonsHelpText[i]  );	
	}
}

void InitData ( BOOLEAN bInit)
{
#ifdef ENABLE_BRIEFINGROOM

  IDimage = 0;
  MaxImages = 1;
  LocationID = 0;
  ID = 0;
  IDNewLocation = 0;
  MaxLocation = 0;
  ENCYCLOPEDIA_PAGE = 0;
  
  
  ResetTemp();
  
  
  if ( bBriefingRoom == TRUE )
	{
		#ifdef ENABLE_BRIEFINGROOM
		CopyToTemp (gBriefingRoomData, TRUE, NONE_FILTR , NO_FILTR, FALSE );
		#endif
	}
  else if ( bBriefingRoomSpecialMission  == TRUE )
	{
		#ifdef ENABLE_BRIEFINGROOM
		CopyToTemp (gBriefingRoomSpecialMissionData, TRUE, NONE_FILTR , NO_FILTR, FALSE );
		#endif
	}
	
    if ( bBriefingRoomSpecialMission  == TRUE || bBriefingRoom == TRUE ) bSoundButtons = TRUE; else bSoundButtons = FALSE;
	
	if ( bSoundButtons == TRUE )
		InitSoundButtons();
		
	ResetVal = bInit;
#endif // ENABLE_BRIEFINGROOM
}

BOOLEAN EnterEncyclopediaLocation()
{
#ifdef ENABLE_BRIEFINGROOM
	UINT16	usPosX, usPosY, i;
	CHAR8 str[MAX_ENCYCLOPEDIA_CHARS];

	InitData (ResetVal);

	// sevenfm_AI: restore background VObject initialization and mission/page navigation buttons
	// (removed during legacy Encyclopedia cleanup, causing NULL BltVideoObject crash on Briefing Room entry)
	InitEncyclopediaDefaults();

	if ( FileExists("ENCYCLOPEDIA\\BottomButtons2.sti") )
	{
		s_guiBriefingLocationButtonsImage = LoadButtonImage("ENCYCLOPEDIA\\BottomButtons2.sti", -1, 0, -1, 1, -1 );
		if ( s_guiBriefingLocationButtonsImage != -1 )
		{
			usPosX = ENCYCLOPEDIA_LOCATION_PAGE1_X + 15;
			usPosY = ENCYCLOPEDIA_LOCATION_PAGE1_Y;
			for ( i = 0; i < 3; i++ )
			{
				s_guiBriefingLocationButtons[i] = CreateIconAndTextButton( s_guiBriefingLocationButtonsImage, pSectorPageText[i], ENCYCLOPEDIA_LOCATION_PAGE_FONT,
																ENCYCLOPEDIA_LOCATION_PAGE_COLOR_UP, DEFAULT_SHADOW,
																ENCYCLOPEDIA_LOCATION_PAGE_COLOR_DOWN, DEFAULT_SHADOW,
																TEXT_CJUSTIFIED,
																usPosX, usPosY, BUTTON_TOGGLE, MSYS_PRIORITY_HIGH,
																DEFAULT_MOVE_CALLBACK, SelectEncyclopediaLocationRegionCallBack);
				SetButtonCursor(s_guiBriefingLocationButtons[i], CURSOR_WWW);
				MSYS_SetBtnUserData( s_guiBriefingLocationButtons[i], 0, i);
				usPosX += ENCYCLOPEDIA_LOCATION_PAGE_GAP;
			}
		}

		s_guiBriefingPageButtonsImage = LoadButtonImage("ENCYCLOPEDIA\\BottomButtons2.sti", -1, 0, -1, 1, -1 );
		if ( s_guiBriefingPageButtonsImage != -1 )
		{
			usPosX = ENCYCLOPEDIA_LOCATION_PAGE1_X - 44;
			usPosY = ENCYCLOPEDIA_LOCATION_PAGE1_Y - 130;
			for ( i = 0; i < 3; i++ )
			{
				s_guiBriefingPageButtons[i] = CreateIconAndTextButton( s_guiBriefingPageButtonsImage, pLocationPageText[i], ENCYCLOPEDIA_LOCATION_PAGE_FONT,
																ENCYCLOPEDIA_LOCATION_PAGE_COLOR_UP, DEFAULT_SHADOW,
																ENCYCLOPEDIA_LOCATION_PAGE_COLOR_DOWN, DEFAULT_SHADOW,
																TEXT_CJUSTIFIED,
																usPosX, usPosY, BUTTON_TOGGLE, MSYS_PRIORITY_HIGH,
																DEFAULT_MOVE_CALLBACK, SelectEncyclopediaLocationPageRegionCallBack);
				SetButtonCursor(s_guiBriefingPageButtons[i], CURSOR_WWW);
				MSYS_SetBtnUserData( s_guiBriefingPageButtons[i], 0, i);
				usPosX += ENCYCLOPEDIA_LOCATION_PAGE_GAP + 60;
			}
		}
	}

	fFirstTimeInEncyclopediaLocation = FALSE;

	RenderEncyclopediaLocation(FALSE);

	RenderButtonDisabled();

	if ( gbriefingRoomDataTemp[LocationID].CheckMission == MISSIONSTART || gbriefingRoomDataTemp[LocationID].CheckMission == MISSIONEND )
		DisableButton ( guiSoundButtons[1] );
	else if ( gbriefingRoomDataTemp[LocationID].CheckMission == MISSIONNOSTARTED )
		EnableButton ( guiSoundButtons[1] );

	// sevenfm: r8404
	//sprintf(str, "BriefingRoom\\mission%d.wav", gbriefingRoomDataTemp[LocationID].MissionID,IDimage);
	sprintf(str, "BriefingRoom\\mission%d.wav", gbriefingRoomDataTemp[LocationID].MissionID);

	if( FileExists(str) )
		EnableButton ( guiSoundButtons[0] );
	else
		DisableButton( guiSoundButtons[0] );

	RenderMap();

#endif // ENABLE_BRIEFINGROOM

	return(TRUE);
}

void UnLoadMenuButtons ()
{

}

void ExitEncyclopediaLocation()
{
	UINT16	i;

	// sevenfm_AI: release Briefing Room background, mission image, navigation buttons, and active audio
	DeleteBriefingRoomImage();
	RemoveEncyclopediaDefaults();

	if ( uiSoundSampleBR != NO_SAMPLE )
	{
		SoundStop( uiSoundSampleBR );
		uiSoundSampleBR = NO_SAMPLE;
	}

	for ( i = 0; i < 3; i++ )
	{
		if ( s_guiBriefingPageButtons[i] != -1 )
		{
			RemoveButton( s_guiBriefingPageButtons[i] );
			s_guiBriefingPageButtons[i] = -1;
		}
		if ( s_guiBriefingLocationButtons[i] != -1 )
		{
			RemoveButton( s_guiBriefingLocationButtons[i] );
			s_guiBriefingLocationButtons[i] = -1;
		}
	}
	if ( s_guiBriefingPageButtonsImage != -1 )
	{
		UnloadButtonImage( s_guiBriefingPageButtonsImage );
		s_guiBriefingPageButtonsImage = -1;
	}
	if ( s_guiBriefingLocationButtonsImage != -1 )
	{
		UnloadButtonImage( s_guiBriefingLocationButtonsImage );
		s_guiBriefingLocationButtonsImage = -1;
	}

	if ( bSoundButtons == TRUE )
	{
		if ( guiSoundButtonsImage != -1 )
		{
			UnloadButtonImage( guiSoundButtonsImage );
			guiSoundButtonsImage = -1;

			for(i=0; i<MAX_MISSION_BUTTONS; i++)
			{
				RemoveButton( guiSoundButtons[i] );
				MSYS_RemoveRegion( &gSelectedSoundButtonTextRegion[i]);
			}
		}
	}

	bSoundButtons = FALSE;

	bBriefingRoom  = FALSE;
	bBriefingRoomSpecialMission = FALSE;
}

void HandleEncyclopediaLocation()
{

}

// sevenfm_AI: centralize Briefing Room navigation button enable/disable states
static void UpdateBriefingNavButtons( void )
{
#ifdef ENABLE_BRIEFINGROOM
	if ( s_guiBriefingLocationButtons[0] != -1 )
	{
		if ( IDNewLocation <= 0 )
			DisableButton( s_guiBriefingLocationButtons[0] );
		else
			EnableButton( s_guiBriefingLocationButtons[0] );
	}
	if ( s_guiBriefingLocationButtons[2] != -1 )
	{
		if ( MaxLocation <= 1 || IDNewLocation >= MaxLocation - 1 )
			DisableButton( s_guiBriefingLocationButtons[2] );
		else
			EnableButton( s_guiBriefingLocationButtons[2] );
	}
	if ( s_guiBriefingPageButtons[0] != -1 )
	{
		if ( ID <= 0 || ResetVal == TRUE )
			DisableButton( s_guiBriefingPageButtons[0] );
		else
			EnableButton( s_guiBriefingPageButtons[0] );
	}
	if ( s_guiBriefingPageButtons[1] != -1 )
	{
		if ( ResetVal == TRUE || MaxImages < 1 )
			DisableButton( s_guiBriefingPageButtons[1] );
		else
			EnableButton( s_guiBriefingPageButtons[1] );
	}
	if ( s_guiBriefingPageButtons[2] != -1 )
	{
		if ( ResetVal == TRUE || ENCYCLOPEDIA_PAGE <= 0 || ID >= ENCYCLOPEDIA_PAGE )
			DisableButton( s_guiBriefingPageButtons[2] );
		else
			EnableButton( s_guiBriefingPageButtons[2] );
	}
#endif // ENABLE_BRIEFINGROOM
}

void RenderButtonDisabled()
{
#ifdef ENABLE_BRIEFINGROOM
	UpdateBriefingNavButtons();
#endif // ENABLE_BRIEFINGROOM
}

void RenderButtonDisabled2()
{
#ifdef ENABLE_BRIEFINGROOM
	UpdateBriefingNavButtons();
#endif // ENABLE_BRIEFINGROOM
}

void RenderButtonDisabled3()
{
#ifdef ENABLE_BRIEFINGROOM
	UpdateBriefingNavButtons();
#endif // ENABLE_BRIEFINGROOM
}

void RenderButtonDisabled4()
{
#ifdef ENABLE_BRIEFINGROOM
	UpdateBriefingNavButtons();
#endif // ENABLE_BRIEFINGROOM
}

void RenderBoxDisabledButton()
{
#ifdef ENABLE_BRIEFINGROOM
	MaxImages = 1;
	MaxLocation = 0;
	IDimage = 0;
	UpdateBriefingNavButtons();
#endif // ENABLE_BRIEFINGROOM
}

BOOLEAN  RenderMap()
{
#ifdef ENABLE_BRIEFINGROOM
	VOBJECT_DESC	VObjectDesc;
	char fileName[500];
	CHAR8	zImage[MAX_ENCYCLOPEDIA_CHARS];

	// sevenfm_AI: initialize fileName and free previous mission image VObject to avoid stack garbage and VObject leaks
	fileName[0] = '\0';
	DeleteBriefingRoomImage();

	VObjectDesc.fCreateFlags = VOBJECT_CREATE_FROMFILE;

	if ( IDimage < 0 || IDimage > MaxImages )
	{
		IDimage = 0;
	}

	sprintf(zImage, "BriefingRoom\\mission%d_%d.STI", gbriefingRoomDataTemp[LocationID].MissionID, IDimage);
	if ( FileExists(zImage) )
	{
		strcpy(fileName, zImage);
	}
	else
	{
		IDimage = -1;
	}

	if ( IDimage > -1 && fileName[0] != '\0' && gbriefingRoomDataTemp[LocationID].MaxImages != -1 && (bBriefingRoom == TRUE || bBriefingRoomSpecialMission == TRUE) )
	{
		strcpy(VObjectDesc.ImageFile, fileName);
		if ( AddVideoObject(&VObjectDesc, &s_guiBriefingImage) )
		{
			s_fBriefingImageLoaded = TRUE;
			BltVideoObjectFromIndex( FRAME_BUFFER, s_guiBriefingImage, 0 , ENCYCLOPEDIA_IMAGE_X + gbriefingRoomDataTemp[LocationID].sImagePositionX[0] ,  ENCYCLOPEDIA_IMAGE_Y + gbriefingRoomDataTemp[LocationID].sImagePositionY[0], VO_BLT_SRCTRANSPARENCY, NULL );
		}
	}

#endif // ENABLE_BRIEFINGROOM
	return(TRUE);
}

void RenderEncyclopediaLocation( BOOLEAN bHidden )
{
#ifdef ENABLE_BRIEFINGROOM
  UINT16	i;
  UINT8		ubNumLines=11; 
  UINT16	usPosY;
  //UINT8			ubFontHeight;
  UINT16	usStringPixLength;
  CHAR16	zString[512]; 
  CHAR16	zString2[512];
  
 CHAR16 P1[1120],P2[1120];
 CHAR8 fileNameEdt[80];
			
  P1[0] = 0;
  P2[0] = 0;


	DrawEncyclopediaDefaults();
	
	DisplayEncyclopediaLocationText();
	
	//ubFontHeight = (UINT8)GetFontHeight(ENCYCLOPEDIA_LOCATION_BOX_FONT);
	
	// sevenfm_AI: verify mission EDT exists before reading and copy mission title safely without format-string UB
	sprintf(fileNameEdt, "BriefingRoom\\EDT\\mission%d.edt", gbriefingRoomDataTemp[LocationID].MissionID);
	if ( FileExists(fileNameEdt) )
	{
		LoadEncryptedDataFromFile(fileNameEdt, P1, 1120*2*ID, 1120);
	}

	bPage2 = TRUE;
	bPage3 = TRUE;

	ENCYCLOPEDIA_PAGE = gbriefingRoomDataTemp[LocationID].MaxPages-1;
	
	MaxImages = gbriefingRoomDataTemp[LocationID].MaxImages;//-1;
	

	zString[0] = 0;
	zString2[0] = 0;
	if ( (bBriefingRoom == TRUE || bBriefingRoomSpecialMission == TRUE) && ResetVal == FALSE )
	{
		wcsncpy( zString, gbriefingRoomDataTemp[LocationID].Name, 511 );
		zString[511] = 0;
		wcscpy( zString2, zString );
	}
	
	ShadowVideoSurfaceRect( FRAME_BUFFER, ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, ENCYCLOPEDIA_LOCATION_BOX_Y + 13 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 227 , ENCYCLOPEDIA_LOCATION_BOX_X + ENCYCLOPEDIA_LOCATION_BOX_WIDTH + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, ENCYCLOPEDIA_LOCATION_BOX_Y + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP-42);

	ShadowVideoSurfaceRect( FRAME_BUFFER, ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, ENCYCLOPEDIA_LOCATION_BOX_Y + 13 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50 , ENCYCLOPEDIA_LOCATION_BOX_X + ENCYCLOPEDIA_LOCATION_BOX_WIDTH + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, ENCYCLOPEDIA_LOCATION_BOX_Y + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP-20);
	
	//Reset
    //if ( ResetVal == TRUE )
	//DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X, ENCYCLOPEDIA_LOCATION_BOX_Y-225, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, FONT14ARIAL, ENCYCLOPEDIA_LOCATION_BOX_COLOR, pSectorPageText[ 4 ], FONT_MCOLOR_BLACK, FALSE, CENTER_JUSTIFIED);
	
	//Reset
	if ( ResetVal == TRUE )
	DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 65, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, L"", FONT_MCOLOR_BLACK, FALSE, RIGHT_JUSTIFIED);
	
	if ( /* gbriefingRoomDataTemp[LocationID].SpecialQuestImage == FALSE && */ ResetVal == FALSE)
	{
	
	if ( IDimage == -1 || MaxImages == -1 ) IDimage = 0;	
	
    sprintf(fileNameEdt, "BriefingRoom\\EDT\\description%d.edt", gbriefingRoomDataTemp[LocationID].MissionID);
	if ( FileExists(fileNameEdt)  )
		LoadEncryptedDataFromFile(fileNameEdt, P2, 1120*2*IDimage, 1120);
	
	if ( FileExists(fileNameEdt)  )
		DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, P2, FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
	else
		DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, L"", FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
	
/*	
	if ( IDimage == 1 )
		DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, gbriefingRoomDataTemp[LocationID].sImageDesc1, FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
	else if (IDimage == 2 && gbriefingRoomDataTemp[LocationID].sImageDesc2 != '\0' )
		DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, gbriefingRoomDataTemp[LocationID].sImageDesc2, FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
	else if (IDimage == 3 && gbriefingRoomDataTemp[LocationID].sImageDesc3 != '\0' )
		DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, gbriefingRoomDataTemp[LocationID].sImageDesc3, FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
	else if (IDimage == 4 && gbriefingRoomDataTemp[LocationID].sImageDesc4 != '\0' )
		DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, gbriefingRoomDataTemp[LocationID].sImageDesc4, FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
*/
	}
	
	//Reset
	if ( ResetVal == TRUE )
	DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP + 3, ENCYCLOPEDIA_LOCATION_BOX_Y + 18 + ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP - 50, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, L"", FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
	
	/*
	if ( ID == 0 )
		usStringPixLength = StringPixLength( P1, ENCYCLOPEDIA_LOCATION_BOX_FONT);
	else if (ID == 1 ) // && gbriefingRoomDataTemp[LocationID].sDesc2 != '\0' )
		usStringPixLength = StringPixLength( P2, ENCYCLOPEDIA_LOCATION_BOX_FONT);
	else if (ID == 2 ) // && gbriefingRoomDataTemp[LocationID].sDesc3 != '\0' )
		usStringPixLength = StringPixLength( P3, ENCYCLOPEDIA_LOCATION_BOX_FONT);
	else if (ID == 3 ) // && gbriefingRoomDataTemp[LocationID].sDesc4 != '\0' )
	*/
		usStringPixLength = StringPixLength( P2, ENCYCLOPEDIA_LOCATION_BOX_FONT);
		
	//Inventory name
	if (bBriefingRoom == TRUE || ResetVal == FALSE ) 
	DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_X, ENCYCLOPEDIA_LOCATION_BOX_Y-225, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, FONT14ARIAL, ENCYCLOPEDIA_LOCATION_BOX_COLOR, zString2, FONT_MCOLOR_BLACK, FALSE, CENTER_JUSTIFIED);

	//reset
	if ( ResetVal == TRUE )
	usStringPixLength = StringPixLength( L"", ENCYCLOPEDIA_LOCATION_BOX_FONT);
		
	usPosY = ENCYCLOPEDIA_LOCATION_BOX_Y + 13;
	
	//draw top line of the popup background
	ShadowVideoSurfaceRect( FRAME_BUFFER, ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, usPosY+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, ENCYCLOPEDIA_LOCATION_BOX_X + ENCYCLOPEDIA_LOCATION_BOX_WIDTH+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, usPosY + ENCYCLOPEDIA_LOCATION_BOX_SECTION_HEIGHT+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP-1);

	//draw mid section of the popup background
	usPosY += ENCYCLOPEDIA_LOCATION_BOX_SECTION_HEIGHT;
	for(i=0; i< 10; i++)
	{
		ShadowVideoSurfaceRect( FRAME_BUFFER, ENCYCLOPEDIA_LOCATION_BOX_X+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, usPosY+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, ENCYCLOPEDIA_LOCATION_BOX_X + ENCYCLOPEDIA_LOCATION_BOX_WIDTH+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP, usPosY + ENCYCLOPEDIA_LOCATION_BOX_SECTION_HEIGHT+ENCYCLOPEDIA_LOCATION_BOX_SHADOW_GAP-1);
		usPosY += ENCYCLOPEDIA_LOCATION_BOX_SECTION_HEIGHT;
	}
		
	if ( ResetVal == FALSE ) 
		DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_DESC_X, ENCYCLOPEDIA_LOCATION_BOX_DESC_Y + 13, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, P1, FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);

	//Reset
	if ( ResetVal == TRUE )
	   DisplayWrappedString(ENCYCLOPEDIA_LOCATION_BOX_DESC_X, ENCYCLOPEDIA_LOCATION_BOX_DESC_Y + 13, ENCYCLOPEDIA_LOCATION_BOX_TEXT_WIDTH, 6, ENCYCLOPEDIA_LOCATION_BOX_FONT, ENCYCLOPEDIA_LOCATION_BOX_COLOR, L"", FONT_MCOLOR_BLACK, FALSE, LEFT_JUSTIFIED);
		
	MarkButtonsDirty( );
	RenderWWWProgramTitleBar( );

	// sevenfm_AI: refresh all Briefing Room navigation button states
	UpdateBriefingNavButtons();
		
	if ( gbriefingRoomDataTemp[LocationID].CheckMission == MISSIONSTART || gbriefingRoomDataTemp[LocationID].CheckMission == MISSIONEND )				
		DisableButton ( guiSoundButtons[1] );
	else if ( gbriefingRoomDataTemp[LocationID].CheckMission == MISSIONNOSTARTED )	
		EnableButton ( guiSoundButtons[1] );
	
	//if ( ResetVal == TRUE ) 
	//DoLapTopMessageBox( MSG_BOX_LAPTOP_DEFAULT, pSectorPageText[ 4 ], LAPTOP_SCREEN, MSG_BOX_FLAG_OK, NULL);

  InvalidateRegion(LAPTOP_SCREEN_UL_X,LAPTOP_SCREEN_WEB_UL_Y,LAPTOP_SCREEN_LR_X,LAPTOP_SCREEN_WEB_LR_Y);
#endif // ENABLE_BRIEFINGROOM  
}

void SelectEncyclopediaLocationPageRegionCallBack(GUI_BUTTON * btn, INT32 reason )
{ 
#ifdef ENABLE_BRIEFINGROOM
	UINT8	ubRetValue = (UINT8)MSYS_GetBtnUserData( btn, 0 );
	
	if(reason & MSYS_CALLBACK_REASON_LBUTTON_DWN )
	{
		btn->uiFlags |= BUTTON_CLICKED_ON;
	}
	if(reason & MSYS_CALLBACK_REASON_LBUTTON_UP )
	{
		if (btn->uiFlags & BUTTON_CLICKED_ON)
		{
			btn->uiFlags &= (~BUTTON_CLICKED_ON );
			
			// sevenfm_AI: clamp page index to valid range [0..ENCYCLOPEDIA_PAGE]
			if ( ubRetValue == 2 )
			{
				if ( ID < ENCYCLOPEDIA_PAGE )
				{
					ID++;
				}

				RenderEncyclopediaLocation(FALSE);
				RenderMap();
			}
			else if ( ubRetValue == 0 )
			{
				if ( ID > 0 )
				{
					ID--;
				}

				RenderEncyclopediaLocation(FALSE);
				RenderMap();
			}
			else if ( ubRetValue == 1 )
			{
				IDimage++;
				
				if (  IDimage > MaxImages || IDimage == -1 ) IDimage = 0;
	
				RenderEncyclopediaLocation(FALSE);
				RenderMap();
			}
		}
	}
	if(reason & MSYS_CALLBACK_REASON_LOST_MOUSE)
	{
		btn->uiFlags &= (~BUTTON_CLICKED_ON );
	}
#endif // ENABLE_BRIEFINGROOM
}

void SelectEncyclopediaLocationRegionCallBack(GUI_BUTTON * btn, INT32 reason )
{
#ifdef ENABLE_BRIEFINGROOM
	UINT8	ubRetValue = (UINT8)MSYS_GetBtnUserData( btn, 0 );
	
	if(reason & MSYS_CALLBACK_REASON_LBUTTON_DWN )
	{
		btn->uiFlags |= BUTTON_CLICKED_ON;
	}
	if(reason & MSYS_CALLBACK_REASON_LBUTTON_UP )
	{
		if (btn->uiFlags & BUTTON_CLICKED_ON)
		{
			btn->uiFlags &= (~BUTTON_CLICKED_ON );
			// sevenfm_AI: clamp mission index to valid range [0..MaxLocation-1]
			if ( ubRetValue == 2 )
			{
				if ( MaxLocation > 0 && IDNewLocation < MaxLocation - 1 )
				{
					IDNewLocation++;
				}
				ID = 0;

				LocationID = (IDNewLocation >= 0) ? (UINT32)IDNewLocation : 0;

				IDimage = 0;

				RenderEncyclopediaLocation(FALSE);
				RenderButtonDisabled2();

				if( uiSoundSampleBR!=NO_SAMPLE )
				{
					SoundStop( uiSoundSampleBR );
					uiSoundSampleBR = NO_SAMPLE;
				}

				RenderMap();
			}
			else if ( ubRetValue == 0 )
			{
				ID = 0;

				if ( IDNewLocation > 0 )
				{
					IDNewLocation--;
				}

				LocationID = (IDNewLocation >= 0) ? (UINT32)IDNewLocation : 0;

				IDimage = 0;

				RenderEncyclopediaLocation(FALSE);
				RenderButtonDisabled2();

				if( uiSoundSampleBR!=NO_SAMPLE )
				{
					SoundStop( uiSoundSampleBR );
					uiSoundSampleBR = NO_SAMPLE;
				}

				RenderMap();
			}
			else if ( ubRetValue == 1 )
			{
				//ExitEncyclopediaLocation();
				
				if( uiSoundSampleBR!=NO_SAMPLE )
				{
					SoundStop( uiSoundSampleBR );
				}	
				
				if ( bBriefingRoom == TRUE || bBriefingRoomSpecialMission == TRUE )
				{
					if(!fFirstTimeInEncyclopediaLocation) guiCurrentLaptopMode = LAPTOP_MODE_BRIEFING_ROOM_ENTER;
				}
			}
		}
	}

	if(reason & MSYS_CALLBACK_REASON_LOST_MOUSE)
	{
		btn->uiFlags &= (~BUTTON_CLICKED_ON );
	}
#endif // ENABLE_BRIEFINGROOM
}

void SelectSoundButtonsRegionCallBack(GUI_BUTTON * btn, INT32 reason )
{
#ifdef ENABLE_BRIEFINGROOM
	UINT8	ubRetValue = (UINT8)MSYS_GetBtnUserData( btn, 0 );
	CHAR8 str[MAX_ENCYCLOPEDIA_CHARS];
	
	if(reason & MSYS_CALLBACK_REASON_LBUTTON_DWN )
	{
		btn->uiFlags |= BUTTON_CLICKED_ON;
	}
	if(reason & MSYS_CALLBACK_REASON_LBUTTON_UP )
	{
		if (btn->uiFlags & BUTTON_CLICKED_ON)
		{
			btn->uiFlags &= (~BUTTON_CLICKED_ON );
			
		
		   if ( bBriefingRoom == TRUE )
			{
			
				if ( ubRetValue == 0 )
				{
				
					if( uiSoundSampleBR!=NO_SAMPLE )
					{
						SoundStop( uiSoundSampleBR );
					}			
					
					sprintf(str, "BriefingRoom\\mission%d.wav", gbriefingRoomDataTemp[LocationID].MissionID);
					uiSoundSampleBR = PlayJA2SampleFromFile( str, RATE_11025, HIGHVOLUME, 1, MIDDLE );
					
				}
				
				if ( ubRetValue == 1 )
				{
					if ( gBriefingRoomData[gbriefingRoomDataTemp[LocationID].MissionID].CheckMission == MISSIONNOSTARTED )
					{
					
						gbriefingRoomDataTemp[LocationID].CheckMission = MISSIONSTART;
						gBriefingRoomData[gbriefingRoomDataTemp[LocationID].MissionID].CheckMission = MISSIONSTART;	
						
						DisableButton ( guiSoundButtons[1] );
					}
				}
				
			}
			else if ( bBriefingRoomSpecialMission == TRUE )
			{
			
				if ( ubRetValue == 0 )
				{
					if( uiSoundSampleBR!=NO_SAMPLE )
					{
						SoundStop( uiSoundSampleBR );
					}			
					
					//sprintf(str, gbriefingRoomDataTemp[LocationID].sSounds);
					sprintf(str, "BriefingRoom\\mission%d.wav", gbriefingRoomDataTemp[LocationID].MissionID);
					uiSoundSampleBR = PlayJA2SampleFromFile( str, RATE_11025, HIGHVOLUME, 1, MIDDLE );
			
				}
			
			}
				
		}
	}
	if(reason & MSYS_CALLBACK_REASON_LOST_MOUSE)
	{
		btn->uiFlags &= (~BUTTON_CLICKED_ON );

	}
#endif // ENABLE_BRIEFINGROOM
}

//--------------------------------------------------------------


BOOLEAN SaveBriefingRoomToSaveGameFile( HWFILE hFile )
{
#ifdef ENABLE_BRIEFINGROOM
	UINT32	uiNumBytesWritten;
	UINT32 i;
#endif
	

#ifdef ENABLE_BRIEFINGROOM 
	//Briefing room
	for(i=0; i<NUM_MISSION; i++)
	{
		saveBriefingRoomData[i].Hidden = gBriefingRoomData[ i ].Hidden;
		saveBriefingRoomData[i].CheckMission = gBriefingRoomData[ i ].CheckMission;
	}

	FileWrite( hFile, &saveBriefingRoomData, sizeof( saveBriefingRoomData), &uiNumBytesWritten );
	if( uiNumBytesWritten != sizeof( saveBriefingRoomData ) )
	{
		return( FALSE );
	}
	
	//Briefing room , special mission 
	for(i=0; i<NUM_MISSION; i++)
	{
		saveBriefingRoomSpecialMissionData[i].Hidden = gBriefingRoomSpecialMissionData[ i ].Hidden;
		saveBriefingRoomSpecialMissionData[i].CheckMission = gBriefingRoomSpecialMissionData[ i ].CheckMission;
	}

	FileWrite( hFile, &saveBriefingRoomSpecialMissionData, sizeof( saveBriefingRoomSpecialMissionData), &uiNumBytesWritten );
	if( uiNumBytesWritten != sizeof( saveBriefingRoomSpecialMissionData ) )
	{
		return( FALSE );
	}
#endif // ENABLE_BRIEFINGROOM
	
	return( TRUE );
}

BOOLEAN LoadBriefingRoomFromLoadGameFile( HWFILE hFile )
{
#ifdef ENABLE_BRIEFINGROOM
	UINT32	uiNumBytesRead;
	UINT32 i;

	// Flugente: compatibility fix
	BOOLEAN briefingroomreadingdone = FALSE;

	//Briefing room
	FileRead( hFile, &saveBriefingRoomData, sizeof( saveBriefingRoomData), &uiNumBytesRead );
	if( uiNumBytesRead != sizeof( saveBriefingRoomData ) )
	{
		// Flugente: one can start a game without this feature and later switch to an exe where it is enabled. At that point, loading the savgame would not be possible - 
		// the game expects saveBriefingRoomData but doesn't get any. Pretty odd, considering that the data has ALREADY BEEN READ into gBriefingRoomData at this point. Sigh.
		// For this reason, we don't return with an error here an simply use what the xml gave us here.
		// Of course, I'm not familiar with this feature. It would be good if someone who knows this fixes this.
		if ( uiNumBytesRead == 0 )
			briefingroomreadingdone = TRUE;
		else
			return( FALSE );
	}

	if ( !briefingroomreadingdone )
	{
		for(i=0; i<NUM_MISSION; ++i)
		{
			gBriefingRoomData[ i ].Hidden = saveBriefingRoomData[i].Hidden;
			gBriefingRoomData[ i ].CheckMission = saveBriefingRoomData[i].CheckMission;
		}
		
		//Briefing room , special mission
		FileRead( hFile, &saveBriefingRoomSpecialMissionData, sizeof( saveBriefingRoomSpecialMissionData), &uiNumBytesRead );
		if( uiNumBytesRead != sizeof( saveBriefingRoomSpecialMissionData ) )
		{
			return( FALSE );
		}

		for(i=0; i<NUM_MISSION; ++i)
		{
			gBriefingRoomSpecialMissionData[ i ].Hidden = saveBriefingRoomSpecialMissionData[i].Hidden;
			gBriefingRoomSpecialMissionData[ i ].CheckMission = saveBriefingRoomSpecialMissionData[i].CheckMission;
		}
	}
#endif // ENABLE_BRIEFINGROOM

	return( TRUE );
}
