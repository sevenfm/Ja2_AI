	#include "Soldier Control.h"
	#include "Overhead.h"
	#include "Boxing.h"
	#include "Render Fun.h"
	#include "Random.h"
	#include "Worldman.h"
	#include "Soldier Profile.h"
	#include "NPC.h"
	#include "Opplist.h"
	#include "ai.h"
	#include "Dialogue Control.h"
	#include "Handle UI.h"
	#include "Points.h"
	#include "interface.h"
	#include "interface dialogue.h"
	#include "TeamTurns.h"
	#include "Music Control.h"
	#include "history.h"
	#include "strategicmap.h"
	#include "Game Clock.h"
	#include "Animation Data.h"
	#include "Font Control.h"
	#include "message.h"
	#include "GameSettings.h"	// added by SANDRO
	#include "Sound Control.h"	// sevenfm
	#include "Feature/CampaignLog/CampaignLog.h"

INT32	gsBoxerGridNo[ NUM_BOXERS ] = { 11393, 11233, 11073 };
UINT8 gubBoxerID[ NUM_BOXERS ] = { NOBODY, NOBODY, NOBODY };
BOOLEAN gfBoxerFought[ NUM_BOXERS ] = { FALSE, FALSE, FALSE };
BOOLEAN	gfLastBoxingMatchWonByPlayer = FALSE;
UINT8	gubBoxingMatchesWon = 0;
UINT8	gubBoxersRests = 0;
BOOLEAN gfBoxersResting = FALSE;

extern void RecalculateOppCntsDueToBecomingNeutral( SOLDIERTYPE * pSoldier );

// sevenfm_AI: shared boxing sector, boxer ID, and legal knuckles helpers
BOOLEAN IsBoxingSector( void )
{
	return ( gWorldSectorX == BOXING_SECTOR_X && gWorldSectorY == BOXING_SECTOR_Y && gbWorldSectorZ == BOXING_SECTOR_Z );
}

void ResetBoxerIDs( void )
{
	for ( UINT8 ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop )
	{
		gubBoxerID[ ubLoop ] = NOBODY;
	}
}

BOOLEAN IsLegalBoxingKnuckles( UINT16 usItem )
{
	return ( usItem != NOTHING &&
		Item[ usItem ].brassknuckles &&
		!Item[ usItem ].electronic &&
		!Item[ usItem ].needsbatteries );
}

void ExitBoxing( void )
{
	//DBrot: More Rooms
	//UINT8						ubRoom;
	UINT16				usRoom;
	SOLDIERTYPE*		pSoldier;
	UINT32				uiLoop;
	UINT8				ubPass;

	// find boxers and turn them neutral again

	// first time through loop, look for AI guy, then for PC guy.... for stupid
	// oppcnt/alert status reasons
	for( ubPass = 0; ubPass < 2; ++ubPass )
	{
		// because boxer could die, loop through all soldier ptrs
		for ( uiLoop = 0; uiLoop <= gTacticalStatus.Team[ CIV_TEAM ].bLastID; ++uiLoop )
		{
			pSoldier = MercPtrs[ uiLoop ];

			if ( pSoldier != NULL )
			{
				// sevenfm_AI: handle boxers even if outside ring (e.g. PRE_BOXING abort or step-out) so AI boxers always return to neutral
				BOOLEAN fInRing = ( InARoom( pSoldier->sGridNo, &usRoom ) && usRoom == BOXING_RING );
				if ( ( pSoldier->flags.uiStatusFlags & SOLDIER_BOXER ) && ( fInRing || !( pSoldier->flags.uiStatusFlags & SOLDIER_PC ) ) )
				{
					if ( pSoldier->flags.uiStatusFlags & SOLDIER_PC )
					{
						if ( ubPass == 0 ) // pass 0, only handle AI
						{
							continue;
						}
						// put guy under AI control temporarily
						pSoldier->flags.uiStatusFlags |= SOLDIER_PCUNDERAICONTROL;
						//SB: this flag don't allow merc leave the ring
						pSoldier->flags.uiStatusFlags &= ~SOLDIER_ENGAGEDINACTION;
					}
					else
					{
						if ( ubPass == 1 ) // pass 1, only handle PCs
						{
							continue;
						}
						// reset AI boxer to neutral
						SetSoldierNeutral( pSoldier );
						RecalculateOppCntsDueToBecomingNeutral( pSoldier );

						// sevenfm_AI: remove temporary undroppable brass knuckles granted to match player's dusters
						if ( pSoldier->inv[ HANDPOS ].exists() &&
							pSoldier->inv[ HANDPOS ].usItem == BRASS_KNUCKLES &&
							( pSoldier->inv[ HANDPOS ].fFlags & OBJECT_UNDROPPABLE ) )
						{
							DeleteObj( &(pSoldier->inv[ HANDPOS ]) );
						}
					}
					DebugAI(AI_MSG_INFO, pSoldier, String("CancelAIAction: exit boxing"));
					CancelAIAction( pSoldier, TRUE );
					pSoldier->aiData.bAlertStatus = STATUS_GREEN;
					pSoldier->aiData.bUnderFire = 0;

					// HEADROCK HAM 3.6: Make sure all boxers' APs have been reset to a reasonable number. Otherwise,
                    // the AI combatant may fail several conditions in subsequent functions, and fail to leave the ring
                    // as a result.
                    if (pSoldier->bActionPoints < (APBPConstants[AP_MAXIMUM]*6)/10)
                    {
                        pSoldier->bActionPoints = (APBPConstants[AP_MAXIMUM]*6)/10;
                    }

					// if necessary, revive boxer so he can leave ring
					if (pSoldier->stats.bLife > 0 && (pSoldier->stats.bLife < OKLIFE || pSoldier->bBreath < OKBREATH ) )
					{
						pSoldier->stats.bLife = __max( OKLIFE * 2, pSoldier->stats.bLife );
						if (pSoldier->bBreath < 100)
						{
							// deduct -ve BPs to grant some BPs back (properly)
							DeductPoints( pSoldier, 0, (INT16) - ( (100 - pSoldier->bBreath) * 100 ) );
						}
						pSoldier->BeginSoldierGetup( );
					}
				}
			}
		}
	}

	DeleteTalkingMenu();

	EndAllAITurns();

	if ( CheckForEndOfCombatMode( FALSE ) )
	{
		EndTopMessage();
		
		#ifdef NEWMUSIC
		GlobalSoundID  = MusicSoundValues[ SECTOR( gWorldSectorX, gWorldSectorY ) ].SoundTacticalNothing[gbWorldSectorZ];
		if ( MusicSoundValues[ SECTOR( gWorldSectorX, gWorldSectorY ) ].SoundTacticalNothing[gbWorldSectorZ] != -1 )
			SetMusicModeID( MUSIC_TACTICAL_NOTHING, MusicSoundValues[ SECTOR( gWorldSectorX, gWorldSectorY ) ].SoundTacticalNothing[gbWorldSectorZ] );	
		else
		#endif
		SetMusicMode( MUSIC_TACTICAL_NOTHING );

		// Lock UI until we get out of the ring
		guiPendingOverrideEvent = LU_BEGINUILOCK;
	}
}

// in both these cases we're going to want the AI to take over and move the boxers
// out of the ring!
void EndBoxingMatch( SOLDIERTYPE * pLoser )
{
	if (pLoser->bTeam == OUR_TEAM )
	{
		SetBoxingState( LOST_ROUND );

		PlayMiscSound("BoxingLose", HIGHVOLUME, NOWHERE);
	}
	else
	{
		SetBoxingState( WON_ROUND );
		gfLastBoxingMatchWonByPlayer = TRUE;
		gubBoxingMatchesWon++;
		DebugQuestInfo(String("EndBoxingMatch: gubBoxingMatchesWon %d gfLastBoxingMatchWonByPlayer %d", gubBoxingMatchesWon, gfLastBoxingMatchWonByPlayer));

		PlayMiscSound("BoxingVictory", HIGHVOLUME, NOWHERE);
	}
	TriggerNPCRecord( DARREN, 22 );
}

void BoxingPlayerDisqualified( SOLDIERTYPE * pOffender, INT8 bReason )
{
	if (bReason == BOXER_OUT_OF_RING || bReason == NON_BOXER_IN_RING)
	{
		pOffender->EVENT_StopMerc( pOffender->sGridNo, pOffender->ubDirection );
	}
	SetBoxingState( DISQUALIFIED );
	TriggerNPCRecord( DARREN, 21 );
	//ExitBoxing();

	PlayMiscSound("BoxingDisqualified", HIGHVOLUME, NOWHERE);
}

void TriggerEndOfBoxingRecord( SOLDIERTYPE * pSoldier )
{
	// unlock UI
	guiPendingOverrideEvent = LU_ENDUILOCK;

	// sevenfm_AI: always resolve the player boxer's profile so history never logs NO_PROFILE (200) when the AI boxer exits last
	SOLDIERTYPE * pHistorySoldier = NULL;
	if ( pSoldier && pSoldier->bTeam == OUR_TEAM && pSoldier->ubProfile != NO_PROFILE )
	{
		pHistorySoldier = pSoldier;
	}
	else
	{
		for ( UINT8 ubLoop = gTacticalStatus.Team[ OUR_TEAM ].bFirstID; ubLoop <= gTacticalStatus.Team[ OUR_TEAM ].bLastID; ++ubLoop )
		{
			if ( MercPtrs[ ubLoop ] && MercPtrs[ ubLoop ]->bActive && MercPtrs[ ubLoop ]->bInSector &&
				( MercPtrs[ ubLoop ]->flags.uiStatusFlags & SOLDIER_BOXER ) &&
				MercPtrs[ ubLoop ]->ubProfile != NO_PROFILE )
			{
				pHistorySoldier = MercPtrs[ ubLoop ];
				break;
			}
		}
	}

	if ( pSoldier )
	{
		switch( gTacticalStatus.bBoxingState )
		{
			case WON_ROUND:
				if ( pHistorySoldier )
				{
					AddHistoryToPlayersLog( HISTORY_WON_BOXING, pHistorySoldier->ubProfile, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY );
				}
				TriggerNPCRecord( DARREN, 23 );
				break;
			case LOST_ROUND:
				// log as lost
				if ( pHistorySoldier )
				{
					AddHistoryToPlayersLog( HISTORY_LOST_BOXING, pHistorySoldier->ubProfile, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY );
				}
				TriggerNPCRecord( DARREN, 24 );
				break;
			case DISQUALIFIED:
				if ( pHistorySoldier )
				{
					AddHistoryToPlayersLog( HISTORY_DISQUALIFIED_BOXING, pHistorySoldier->ubProfile, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY );
				}
				break;
		}
	}

	SetBoxingState( NOT_BOXING );
	// sevenfm: r7738 fix
	ClearAllBoxerFlags();
}

UINT8 CountPeopleInBoxingRing( void )
{
	SOLDIERTYPE * pSoldier;
	UINT32 uiLoop;
	//DBrot: More Rooms
	//UINT8 ubRoom;
	UINT16	usRoom;
	UINT8 ubTotalInRing = 0;

	for ( uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop )
	{
		pSoldier = MercSlots[ uiLoop ];

		if ( pSoldier != NULL )
		{
			if ( InARoom( pSoldier->sGridNo, &usRoom ) && usRoom == BOXING_RING)
			{
				++ubTotalInRing;
			}
		}
	}

	return( ubTotalInRing );
}

void CountPeopleInBoxingRingAndDoActions( void )
{
	UINT32				uiLoop;
	UINT8				ubTotalInRing = 0;
	//DBrot: More Rooms
	UINT16				usRoom;
	UINT16				ubPlayersInRing = 0;
	SOLDIERTYPE *		pSoldier;
	SOLDIERTYPE *		pInRing[2] = { NULL, NULL };
	SOLDIERTYPE *		pNonBoxingPlayer = NULL;

	for ( uiLoop = 0; uiLoop < guiNumMercSlots; ++uiLoop )
	{
		pSoldier = MercSlots[ uiLoop ];

		if ( pSoldier != NULL )
		{
			if ( InARoom( pSoldier->sGridNo, &usRoom ) && usRoom == BOXING_RING)
			{
				if ( ubTotalInRing < 2 )
				{
					pInRing[ ubTotalInRing ] = pSoldier;
				}
				++ubTotalInRing;

				if ( pSoldier->flags.uiStatusFlags & SOLDIER_PC )
				{
					++ubPlayersInRing;

					if ( !pNonBoxingPlayer && !(pSoldier->flags.uiStatusFlags & SOLDIER_BOXER) )
					{
						pNonBoxingPlayer = pSoldier;
					}
				}
			}
		}
	}

	if ( ubPlayersInRing > 1 )
	{
		// sevenfm_AI: ensure non-null offender and clean up any already-picked AI boxer during PRE_BOXING
		SOLDIERTYPE * pOffender = pNonBoxingPlayer ? pNonBoxingPlayer : pInRing[ 0 ];
		if ( pOffender == NULL )
		{
			return;
		}

		// boxing match just became invalid!
		INT8 bPrevBoxingState = gTacticalStatus.bBoxingState;
		if ( bPrevBoxingState <= PRE_BOXING )
		{
			BoxingPlayerDisqualified( pOffender, NON_BOXER_IN_RING );
			if ( bPrevBoxingState == PRE_BOXING )
			{
				ExitBoxing();
				ClearAllBoxerFlags();
				guiPendingOverrideEvent = LU_ENDUILOCK;
			}
			// set to not in boxing or it won't be handled otherwise
			SetBoxingState( NOT_BOXING );
		}
		else
		{
			BoxingPlayerDisqualified( pOffender, NON_BOXER_IN_RING );
		}

		return;
	}

	if ( gTacticalStatus.bBoxingState == BOXING_WAITING_FOR_PLAYER )
	{
		if ( ubTotalInRing == 1 && ubPlayersInRing == 1 )
		{			
			// time to go to pre-boxing
			SetBoxingState(PRE_BOXING);

			// r8482
			// Flugente: in order for boxing to work while covert, we require the boxer to recognize our covert merc as a boxer, but that flag is not yet set
			// so temporarily set the flag, recognize our merc, and then remove the flag again. it will be properly set later
			pInRing[0]->flags.uiStatusFlags |= SOLDIER_BOXER;

			PickABoxer();

			pInRing[0]->DeleteBoxingFlag();
		}
	}
	else
	{
		// if pre-boxing, check for two people (from different teams!) in the ring
		if (gTacticalStatus.bBoxingState == PRE_BOXING)
		{
			if (ubTotalInRing == 2 && ubPlayersInRing == 1)
			{
				// ladieees and gennleman, we have a fight!
				for (uiLoop = 0; uiLoop < 2; ++uiLoop)
				{
					if (!(pInRing[uiLoop]->flags.uiStatusFlags & SOLDIER_BOXER))
					{
						// set as boxer!
						pInRing[uiLoop]->flags.uiStatusFlags |= SOLDIER_BOXER;
					}
				}
				// start match!
				SetBoxingState(BOXING);
				gfLastBoxingMatchWonByPlayer = FALSE;
				DebugQuestInfo(String("Start Match: gfLastBoxingMatchWonByPlayer %d", gfLastBoxingMatchWonByPlayer));

#ifdef JA2TESTVERSION
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"Boxer APs %d %d", pInRing[0]->bActionPoints, pInRing[1]->bActionPoints );
#endif
				// give the first turn to a randomly chosen boxer
				EnterCombatMode(pInRing[Random(2)]->bTeam);
			}
		}
		/*
		else
		{
		// check to see if the player has more than one person in the ring
		if ( ubPlayersInRing > 1 )
		{
		// boxing match just became invalid!
		BoxingPlayerDisqualified( pNonBoxingPlayer, NON_BOXER_IN_RING );
		return;
		}
		}
		*/
	}
}

BOOLEAN CheckOnBoxers( void )
{
	UINT32	uiLoop;
	UINT8	ubID;

	// sevenfm_AI: only look up boxers while in the San Mona boxing sector (D5)
	if ( !IsBoxingSector() )
	{
		return( FALSE );
	}

	// get boxer soldier IDs!
	for (uiLoop = 0; uiLoop < NUM_BOXERS; uiLoop++)
	{
		if (gubBoxerID[uiLoop] == NOBODY)
		{
			ubID = WhoIsThere2(gsBoxerGridNo[uiLoop], 0);

			if (ubID != NOBODY && MercPtrs[ubID])
			{
				// sevenfm_AI: verify CIV_TEAM unnamed civilian so unarmed player mercs standing on boxer tiles are never registered as AI boxers
				if (MercPtrs[ubID]->bTeam == CIV_TEAM &&
					MercPtrs[ubID]->ubProfile == NO_PROFILE &&
					FindObjClass(MercPtrs[ubID], IC_WEAPON) == NO_SLOT &&
					IS_MERC_BODY_TYPE(MercPtrs[ubID]))
				{
					// no weapon and not a civilian so this guy is a boxer
					gubBoxerID[uiLoop] = ubID;
					DebugQuestInfo(String("CheckOnBoxers: set gubBoxerID[%d] %d", uiLoop, gubBoxerID[uiLoop]));
				}
			}
		}
	}

	if ( gubBoxerID[ 0 ] == NOBODY && gubBoxerID[ 1 ] == NOBODY && gubBoxerID[ 2 ] == NOBODY )
	{
		return( FALSE );
	}

	return( TRUE );
}

BOOLEAN BoxerExists( void )
{
	UINT32	uiLoop;

	// sevenfm_AI: validate sector and check for a live unnamed CIV_TEAM boxer rather than any arbitrary soldier on the tile
	if ( !IsBoxingSector() )
	{
		return( FALSE );
	}

	for( uiLoop = 0; uiLoop < NUM_BOXERS; ++uiLoop )
	{
		UINT8 ubID = ( gubBoxerID[ uiLoop ] != NOBODY ) ? gubBoxerID[ uiLoop ] : WhoIsThere2( gsBoxerGridNo[ uiLoop ], 0 );
		if ( ubID != NOBODY && MercPtrs[ ubID ] &&
			MercPtrs[ ubID ]->bActive &&
			MercPtrs[ ubID ]->bInSector &&
			MercPtrs[ ubID ]->bTeam == CIV_TEAM &&
			MercPtrs[ ubID ]->ubProfile == NO_PROFILE &&
			MercPtrs[ ubID ]->stats.bLife > 0 )
		{
			return( TRUE );
		}
	}
	return( FALSE );
}

BOOLEAN PickABoxer( void )
{
	UINT32			uiLoop;
	SOLDIERTYPE*	pBoxer;

	for( uiLoop = 0; uiLoop < NUM_BOXERS; ++uiLoop )
	{
		if ( gubBoxerID[ uiLoop ] != NOBODY )
		{
			if ( gfBoxerFought[ uiLoop ] )
			{
				// pathetic attempt to prevent multiple AI boxers
				MercPtrs[ gubBoxerID[ uiLoop ] ]->DeleteBoxingFlag();
			}
			else
			{
				pBoxer = MercPtrs[ gubBoxerID[ uiLoop ] ];
				// pick this boxer!
				//if ( pBoxer->bActive && pBoxer->bInSector && pBoxer->stats.bLife >= OKLIFE )
				if (pBoxer->bActive && pBoxer->bInSector && pBoxer->stats.bLife == pBoxer->stats.bLifeMax)
				{
					pBoxer->flags.uiStatusFlags |= SOLDIER_BOXER;
					SetSoldierNonNeutral( pBoxer );
					RecalculateOppCntsDueToNoLongerNeutral( pBoxer );
					DebugAI(AI_MSG_INFO, pBoxer, String("CancelAIAction: pick a boxer"));
					CancelAIAction( pBoxer, TRUE );
					RESETTIMECOUNTER( pBoxer->timeCounters.AICounter, 0 );
					gfBoxerFought[ uiLoop ] = TRUE;
					DebugQuestInfo(String("PickABoxer: set gfBoxerFought[%d] %d", uiLoop, gfBoxerFought[uiLoop]));
					// sevenfm_AI: apply linear +5 per rest cycle (instead of quadratic gubBoxersRests*5 on top of prior boosts) and keep bLife synced with bLifeMax
					if ( gubBoxersRests > 0 )
					{
						INT8 bOldLifeMax = pBoxer->stats.bLifeMax;
						pBoxer->stats.bStrength = min( 100, pBoxer->stats.bStrength + 5 );
						pBoxer->stats.bDexterity = min( 100, pBoxer->stats.bDexterity + 5 );
						pBoxer->stats.bAgility = min( 100, pBoxer->stats.bAgility + 5 );
						pBoxer->stats.bLifeMax = min( 100, pBoxer->stats.bLifeMax + 5 );
						pBoxer->stats.bLife = min( pBoxer->stats.bLifeMax, pBoxer->stats.bLife + ( pBoxer->stats.bLifeMax - bOldLifeMax ) );
					}
					// sevenfm: give first boxer bodybuilding trait
					if ( uiLoop == NUM_BOXERS - 3 )
					{
						pBoxer->stats.ubSkillTraits[0] = BODYBUILDING_NT;
					}
					// give the 2nd boxer Hand to hand - SANDRO
					if ( uiLoop == NUM_BOXERS - 2 )
					{
						pBoxer->stats.ubSkillTraits[0] = MARTIAL_ARTS_NT;
						pBoxer->stats.ubSkillTraits[1] = ATHLETICS_NT;
					}
					// give the 3rd boxer martial arts
					if ( uiLoop == NUM_BOXERS - 1 && pBoxer->ubBodyType == REGMALE )
					{
						pBoxer->stats.ubSkillTraits[0] = MARTIAL_ARTS_NT;
						pBoxer->stats.ubSkillTraits[1] = MARTIAL_ARTS_NT;
					}
					return( TRUE );
				}
			}
		}
	}

	return( FALSE );
}

BOOLEAN BoxerAvailable( void )
{
	SOLDIERTYPE *pBoxer;

	// No way around this, BoxerAvailable will have to go find boxer IDs if they aren't set.
	if ( CheckOnBoxers() == FALSE )
	{
		return( FALSE );
	}

	for (UINT8 ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop)
	{
		if ( gubBoxerID[ ubLoop ] != NOBODY && !gfBoxerFought[ ubLoop ] )
		{
			pBoxer = MercPtrs[gubBoxerID[ubLoop]];
			//if( MercPtrs[ gubBoxerID[ ubLoop ] ]->bActive && MercPtrs[ gubBoxerID[ ubLoop ] ]->bInSector && MercPtrs[ gubBoxerID[ ubLoop ] ]->stats.bLife >= OKLIFE )
			if (pBoxer && pBoxer->bActive && pBoxer->bInSector && pBoxer->stats.bLife == pBoxer->stats.bLifeMax)
				return( TRUE );
		}
	}

	return( FALSE );
}

// NOTE THIS IS NOW BROKEN BECAUSE NPC.C ASSUMES THAT BOXERSAVAILABLE < 3 IS A
// SEQUEL FIGHT.   Maybe we could check Kingpin's location instead!
UINT8 BoxersAvailable( void )
{
	UINT8	ubCount = 0;
	SOLDIERTYPE *pBoxer;

	if (CheckOnBoxers() == FALSE)
	{
		return 0;
	}

	for (UINT8 ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop)
	{
		if ( gubBoxerID[ ubLoop ] != NOBODY && !gfBoxerFought[ ubLoop ] )
		{
			pBoxer = MercPtrs[gubBoxerID[ubLoop]];

			//if (pBoxer->bActive && pBoxer->bInSector && pBoxer->stats.bLife >= OKLIFE)
			if (pBoxer && pBoxer->bActive && pBoxer->bInSector && pBoxer->stats.bLife == pBoxer->stats.bLifeMax)
				++ubCount;
		}
	}

	return( ubCount );
}

// sevenfm: count all fights today
UINT8 BoxersFoughtToday(void)
{
	UINT8			ubCount = 0;

	for (UINT8 ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop)
	{
		if (gubBoxerID[ubLoop] != NOBODY && gfBoxerFought[ubLoop])
		{
			ubCount++;
		}
	}

	return(ubCount);
}

BOOLEAN AnotherFightPossible( void )
{
	// Check that and a boxer is still available and
	// a player has at least OKLIFE + 5 life

	// and at least one fight HAS occurred
	UINT8						ubLoop;
	SOLDIERTYPE *		pSoldier;

	//UINT8						ubAvailable;
	//ubAvailable = BoxersAvailable();
	//if ( ubAvailable == NUM_BOXERS || ubAvailable == 0 )

	if (BoxersAvailable() == 0 || BoxersFoughtToday() == 0 || gTacticalStatus.bBoxingState != NOT_BOXING)
	{
		return( FALSE );
	}

	// Loop through all mercs on player team	
	for (ubLoop = gTacticalStatus.Team[OUR_TEAM].bFirstID; ubLoop <= gTacticalStatus.Team[OUR_TEAM].bLastID; ++ubLoop)
	{
		pSoldier = MercPtrs[ubLoop];

		if ( pSoldier->bActive && pSoldier->bInSector && pSoldier->stats.bLife > (OKLIFE + 5) && !pSoldier->bCollapsed )
		{
			return( TRUE );
		}
	}

	return( FALSE );
}


void BoxingMovementCheck( SOLDIERTYPE * pSoldier )
{
	//DBrot: More Rooms
	//UINT8 ubRoom;
	UINT16	usRoom;

	if ( InARoom( pSoldier->sGridNo, &usRoom ) && usRoom == BOXING_RING)
	{
		// someone moving in/into the ring
		CountPeopleInBoxingRingAndDoActions();
	}
	else if ( ( gTacticalStatus.bBoxingState == BOXING ) && ( pSoldier->flags.uiStatusFlags & SOLDIER_BOXER ) )
	{
		// sevenfm_AI: only disqualify the player if the player's own boxer stepped out of the ring
		if ( pSoldier->bTeam == OUR_TEAM )
		{
			// boxer stepped out of the ring!
			BoxingPlayerDisqualified( pSoldier, BOXER_OUT_OF_RING );
			// add the history record here.
			if ( pSoldier->ubProfile != NO_PROFILE )
			{
				AddHistoryToPlayersLog( HISTORY_DISQUALIFIED_BOXING, pSoldier->ubProfile, GetWorldTotalMin(), gWorldSectorX, gWorldSectorY );
			}
			// make not a boxer any more
			pSoldier->DeleteBoxingFlag( );
			pSoldier->flags.uiStatusFlags &= (~SOLDIER_PCUNDERAICONTROL);
		}
	}
}

STR szBoxingState[] = {
	"NOT_BOXING",
	"BOXING_WAITING_FOR_PLAYER",
	"PRE_BOXING",
	"BOXING",
	"DISQUALIFIED",
	"WON_ROUND",
	"LOST_ROUND"
};

void SetBoxingState( INT8 bNewState )
{
	DebugQuestInfo(String("SetBoxingState: %d %s", bNewState, szBoxingState[bNewState]));

	// sevenfm_AI: log boxing state transitions in the in-save campaign log
	if ( gTacticalStatus.bBoxingState != bNewState )
	{
		CampaignLog::LogBoxingState( bNewState, gubBoxingMatchesWon, gfLastBoxingMatchWonByPlayer );
	}

	if ( gTacticalStatus.bBoxingState == NOT_BOXING )
	{
		if ( bNewState != NOT_BOXING )
		{
			// pause time
			PauseGame();
		}
	}
	else
	{
		if ( bNewState == NOT_BOXING )
		{
			// unpause time
			UnPauseGame();
		}
	}
	gTacticalStatus.bBoxingState = bNewState;
	#ifdef JA2TESTVERSION
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_UI_FEEDBACK, L"Boxing state now %d", bNewState );
	#endif
}

void ClearAllBoxerFlags( void )
{
	for (UINT32 uiSlot = 0; uiSlot < guiNumMercSlots; ++uiSlot)
	{
		if ( MercSlots[ uiSlot ] && MercSlots[ uiSlot ]->flags.uiStatusFlags & SOLDIER_BOXER )
		{
			// r8482
			// Flugente: nuke the entire opponent count, remove boxing flag, reevaluate opponent list
			DecayIndividualOpplist(MercSlots[uiSlot]);

			MercSlots[ uiSlot ]->DeleteBoxingFlag();

			ManLooksForOtherTeams(MercSlots[uiSlot]);

			if ( MercSlots[uiSlot]->bTeam == OUR_TEAM )
				MercSlots[uiSlot]->flags.uiStatusFlags &= (~SOLDIER_PCUNDERAICONTROL);
		}
	}
}

void HealBoxers(void)
{
	// sevenfm_AI: only heal living active boxers while in D5, and ensure boxer IDs are initialized even before talking to Darren
	if ( !IsBoxingSector() || !CheckOnBoxers() )
	{
		return;
	}

	SOLDIERTYPE *pBoxer;
	for (UINT8 ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop)
	{
		if (gubBoxerID[ubLoop] != NOBODY)
		{
			pBoxer = MercPtrs[gubBoxerID[ubLoop]];

			if (pBoxer && pBoxer->bActive && pBoxer->bInSector && pBoxer->stats.bLife > 0 &&
				(pBoxer->bBreath < pBoxer->bBreathMax || pBoxer->sBreathRed > 0 || pBoxer->stats.bLife < pBoxer->stats.bLifeMax || pBoxer->bBleeding > 0 || pBoxer->iHealableInjury > 0))
			{
				// restore breath
				pBoxer->bBreath = pBoxer->bBreathMax;
				pBoxer->sBreathRed = 0;

				// sevenfm_AI: lower hourly boxer healing rate to Random(2) (0-1 HP/hour, ~12 HP/day) so recovery scales with injury
				pBoxer->stats.bLife = min(pBoxer->stats.bLifeMax, pBoxer->stats.bLife + Random(2));
				pBoxer->bBleeding = 0;

				// erase insta-healable injury 
				pBoxer->iHealableInjury = 0;

				DebugQuestInfo(String("healed boxer %d [%d], life %d maxlife %d", ubLoop, gubBoxerID[ubLoop], pBoxer->stats.bLife, pBoxer->stats.bLifeMax));
			}
		}
	}
}

// sevenfm_AI: check whether a tile is one of the 3 San Mona boxer starting tiles
BOOLEAN IsBoxerGridNo( INT32 sGridNo )
{
	for ( UINT8 ubLoop = 0; ubLoop < NUM_BOXERS; ++ubLoop )
	{
		if ( gsBoxerGridNo[ ubLoop ] == sGridNo )
		{
			return( TRUE );
		}
	}
	return( FALSE );
}

// sevenfm_AI: match offline boxer healing in unloaded D5 to HealBoxers() (Random(2) HP per elapsed hour)
INT32 CalcOfflineBoxerHealing( UINT32 uiMinutesElapsed )
{
	UINT32 uiHours = uiMinutesElapsed / 60;
	// Cap iterations on extreme time skips (300 hours averages ~150 HP, always exceeding max life 100)
	if ( uiHours > 300 )
	{
		uiHours = 300;
	}

	INT32 iHeal = 0;
	for ( UINT32 uiHour = 0; uiHour < uiHours; ++uiHour )
	{
		iHeal += Random( 2 );
	}
	return( iHeal );
}
