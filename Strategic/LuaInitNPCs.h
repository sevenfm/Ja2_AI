#ifndef _LUAINITNPCS_H
#define _LUAINITNPCS_H

#include "Types.h"

const STR SCRIPTS_HOURLYUPDATE_FILENAME = "scripts\\HourlyUpdate.lua";
const STR SCRIPTS_MESSAGES_FILENAME = "Messages.lua";

// travnik: night raid ambush constants (used by HourlyUpdate.lua bindings and battle setup code)

// group flag values for SetGroupFlag/GetGroupFlag lua bindings (see GROUPFLAG_* in Strategic Movement.h)
#define LUAGROUPFLAG_HIGH_POTENTIAL_FOR_AMBUSH	(GROUPFLAG_HIGH_POTENTIAL_FOR_AMBUSH)	// 0x10: encounter with this group becomes an ambush (90%)
#define LUAGROUPFLAG_RAID_GROUP					(GROUPFLAG_RAID_GROUP)					// 0x40: lua raid group - attacking a player sector becomes an ambush

// facts used by the night raid script (must be < NUM_FACTS, not used by the engine - engine facts end at FACT_CONVO_MANUEL = 430)
#define FACT_NIGHT_AMBUSH_ENABLED	431	// 1 = night ambushes enabled (NightAmbushControl)
#define FACT_NIGHT_AMBUSH_COUNT		432	// number of raids performed
#define FACT_NIGHT_AMBUSH_TIME_LO	433	// last raid dispatch time, absolute hours (day*24+hour), low byte
#define FACT_NIGHT_AMBUSH_TIME_HI	434	// last raid dispatch time, high byte

// ambush placement radii (same values as the original garrison ambush code in Soldier Init List.cpp)
#define AMBUSH_RING_INNER_RADIUS	( VISION_RANGE * 3 / 4 )					// enemies do not spawn closer than this
#define AMBUSH_RING_OUTER_RADIUS	( VISION_RANGE + DAY_VISION_RANGE / 2 )		// enemies do not spawn farther than this

// player mercs are teleported within this radius around the map center on ambush
#define AMBUSH_MERC_CENTER_RADIUS	4

typedef struct
{
	BOOLEAN	fGlobalLuaBool;
	UINT32	iGlobalLuaVal; 
} LUA_GLOBAL;

extern LUA_GLOBAL	gLuaGlobal[1000]; 


#define MAX_ACTION_NAMES_CHARS		30	

typedef struct
{
	UINT16 uiIndex;
	UINT8 ActionID;
	UINT32 BombItem;
	CHAR16	szName[MAX_ACTION_NAMES_CHARS];
	UINT8 BlowUp;

} ACTION_ITEM_VALUES;

extern ACTION_ITEM_VALUES ActionItemsValues[500];

extern UINT32 uiHourLua;
extern UINT32 uiDayLua;
extern UINT32 uiMinLua;
extern UINT16 PROFILLUA_sSectorX;
extern UINT16 PROFILLUA_sSectorY;
extern UINT8 PROFILLUA_bSectorZ;
extern UINT8 PROFILLUA_Level;
extern UINT8 PROFILLUA_ubID;
extern UINT32 PROFILLUA_sGridNo;
extern UINT8 PROFILLUA_ubDirectiono;
extern UINT8 PROFILLUA_bTeam;

extern UINT8  PROFILLUA2_ubProfile;
extern UINT16 PROFILLUA2_sSectorX;
extern UINT16 PROFILLUA2_sSectorY;
extern UINT8  PROFILLUA2_bSectorZ;
extern UINT8  PROFILLUA2_ubID;
extern UINT32 PROFILLUA2_sGridNo;

extern BOOLEAN LetHandleLoyaltyChangeForNPCAction(UINT8 ubNPCProfileId , UINT8 Init);
extern BOOLEAN LuaHandleGlobalLoyaltyEvent( UINT8 ubEventType, INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ , UINT8 Init);
extern BOOLEAN LetLuaHandleEarlyMorningEvents(UINT8 Init);
extern BOOLEAN LetLuaHourlyQuestUpdate(UINT8 Init);
extern BOOLEAN LetLuaMyCustomHandleAtNewGridNo(UINT8 bNewSide, UINT8 ProfileId,  UINT8 Init);
extern BOOLEAN LetLuaPerformItemAction(UINT32 Action, INT32 sGridNo, UINT8 InitFunction);
extern BOOLEAN LetLuaGameInit(UINT8 Init);
extern BOOLEAN LetLuaInterfaceDialogue( UINT8 ubNPC, UINT8 InitFunction);
extern BOOLEAN LuaHandlePlayerTeamMemberDeath(UINT8 ProfileId, UINT8 Init);
extern BOOLEAN LuaHandleNPCTeamMemberDeath(UINT8 ProfileId, UINT8 Init);
extern BOOLEAN LuaCheckForKingpinsMoneyMissing( BOOLEAN fFirstCheck, UINT8 Init);
extern BOOLEAN LuaHandleQuestCodeOnSector( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, UINT8 Init);
//extern BOOLEAN LuaHandleQuestCodeOnSectorEntry( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, UINT8 Init);
extern BOOLEAN LuaHandleDelayedItemsArrival( UINT32 uiReason, UINT8 Init);
extern BOOLEAN LetLuaHandleNPCSystemEvent( UINT32 uiEvent, UINT8 Init);

extern BOOLEAN LuaCheckFact ( UINT16 usFact, UINT8 ubProfileID , UINT32 Init);
extern BOOLEAN LuaHandleNPCDoAction( UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum , UINT8 InitFunction);

extern BOOLEAN LuaInternalQuest( UINT8 ubQuest, INT16 sSectorX, INT16 sSectorY, BOOLEAN fUpdateHistory, UINT32 Init );
extern BOOLEAN LuaExecuteStrategicEvent( UINT8 EventCallbackID, UINT32 uiTimeStamp, UINT32 uiTimeOffset, UINT8	ubEventType, UINT8 ubFlags, UINT32 EventParam, UINT32 Init);

extern void IniLuaGlobal();

extern BOOLEAN LoadLuaGlobalFromLoadGameFile( HWFILE hFile );
extern BOOLEAN SaveLuaGlobalToSaveGameFile( HWFILE hFile );


#ifdef JA2UB
extern BOOLEAN LuaInitStrategicLayer(UINT8 Init);
extern BOOLEAN LetLuaMakeBadSectorListFromMapsOnHardDrive(UINT8 Init);
#endif

//Intro
extern BOOLEAN LuaIntro(UINT8 Init, UINT32 uiCurrentVideo, INT8 bIntroType, UINT32 iStringToUse);
extern BOOLEAN LuaIDScripts(UINT8 Init, UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum);

extern BOOLEAN LetLuaMusicControl(UINT8 Init);

//Lua 1.13 port: hooks
extern void LuaHandleSectorTacticalEntry( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fHasEverBeenPlayerControlled );
extern void LuaRecruitRPCAdditionalHandling( UINT8 usProfile );
extern void LuaHandleSectorLiberation( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fFirstTime );
// travnik: interactive actions - Flugente port (r8278)
extern void LuaHandleInteractiveActionResult( INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ,
											  INT32 sGridNo, UINT8 bLevel, UINT8 ubId,
											  UINT8 usActionType, INT32 sLuaactionid, INT32 difficulty, UINT16 skill );
#endif
