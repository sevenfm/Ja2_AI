#ifdef PRECOMPILEDHEADERS
	#include "Tactical All.h"
#else
	#include "sgp.h"
	#include "overhead types.h"
	#include "Sound Control.h"
	#include "overhead.h"
	#include "Event Pump.h"
	#include "weapons.h"
	#include "Animation Control.h"
	#include "Handle UI.h"
	#include "Isometric Utils.h"
	#include "worldman.h"
	#include "math.h"
	#include "points.h"
	#include "ai.h"
	#include "los.h"
	#include "opplist.h"
	#include "interface.h"
	#include "message.h"
	#include "campaign.h"
	#include "items.h"
	#include "text.h"
	#include "Soldier Profile.h"
	#include "Dialogue Control.h"
	#include "SkillCheck.h"
	#include "Random.h"
	#include "morale.h"
	#include "meanwhile.h"
	#include "gamesettings.h"
	#include "Debug Control.h"
	#include "Soldier macros.h"
	#include "Auto Resolve.h"
	#include "Soldier Functions.h"
	#include "Drugs And Alcohol.h"
	#include "Campaign Types.h"
	#include "CampaignStats.h"
	#include "Civ Quotes.h"
	#include "XML.h"
#endif

#define HTH_MODE_PUNCH 1
#define HTH_MODE_STAB 2
#define HTH_MODE_STEAL 3

BOOLEAN UseBlade( SOLDIERTYPE *pSoldier , INT32 sTargetGridNo )
{
	SOLDIERTYPE		*pTargetSoldier;
	INT32			iHitChance, iDiceRoll;
	INT16			sXMapPos, sYMapPos;
	INT16			sAPCost;
	EV_S_WEAPONHIT	SWeaponHit;
	INT32			iImpact, iImpactForCrits;
	BOOLEAN			fGonnaHit = FALSE;
	UINT16			usExpGain = 0;
	INT8			bMaxDrop;
	BOOLEAN			fSurpriseAttack;

	// Deduct points!
	sAPCost = CalcTotalAPsToAttack(pSoldier, sTargetGridNo, FALSE, (pSoldier->aiData.bAimTime / 2));

	DeductPoints( pSoldier, sAPCost, 0, AFTERACTION_INTERRUPT );

	// GET TARGET XY VALUES
	ConvertGridNoToCenterCellXY( sTargetGridNo, &sXMapPos, &sYMapPos );

	// See if a guy is here!
	pTargetSoldier = SimpleFindSoldier( sTargetGridNo, pSoldier->bTargetLevel );

	// sevenfm: suspicious action
	if (pSoldier->IsCovert() && (!pTargetSoldier || pTargetSoldier->bSide != pSoldier->bSide || pTargetSoldier->aiData.bNeutral))
	{
		pSoldier->usSoldierFlagMask2 |= SOLDIER_COVERT_ACTION;
	}

	if ( pTargetSoldier )
	{
		// set target as noticed attack
		pSoldier->flags.uiStatusFlags |= SOLDIER_ATTACK_NOTICED;
		pTargetSoldier->flags.fIntendedTarget = TRUE;

		// SAVE OPP ID
		pSoldier->ubOppNum = pTargetSoldier->ubID;

		// CHECK IF BUDDY KNOWS ABOUT US
		if ( pTargetSoldier->aiData.bOppList[ pSoldier->ubID ] == NOT_HEARD_OR_SEEN || pTargetSoldier->stats.bLife < OKLIFE || pTargetSoldier->bCollapsed )
		{
			iHitChance = 100;
			fSurpriseAttack = TRUE;
		}
		else
		{
			iHitChance = CalcChanceToStab( pSoldier, pTargetSoldier, pSoldier->aiData.bAimTime );
			fSurpriseAttack = FALSE;
		}

		// ROLL DICE
		iDiceRoll = PreRandom( 100 ) + 1;

		// SANDRO - new mercs' records 
		if ( pSoldier->bTeam == gbPlayerNum && pSoldier->ubProfile != NO_PROFILE )
		{
			gMercProfiles[ pSoldier->ubProfile ].records.usBladeAttacks++;
			if ( iDiceRoll <= iHitChance )
			{
				gMercProfiles[ pSoldier->ubProfile ].records.usShotsHit++;
			}
		}

		// anv: taunt on attack
		PossiblyStartEnemyTaunt( pSoldier, TAUNT_ATTACK_BLADE, pTargetSoldier->ubID ); 

		if ( iDiceRoll <= iHitChance )
		{
			fGonnaHit = TRUE;

			// anv: taunts on hit
			PossiblyStartEnemyTaunt( pSoldier, TAUNT_HIT_BLADE, pTargetSoldier->ubID ); 
			PossiblyStartEnemyTaunt( pTargetSoldier, TAUNT_GOT_HIT_BLADE, pSoldier->ubID ); 

			// CALCULATE DAMAGE!
			// attack HITS, calculate damage (base damage is 1-maximum knife sImpact)
			iImpact = HTHImpact( pSoldier, pTargetSoldier, (iHitChance - iDiceRoll), TRUE );

			// Flugente: check for underbarrel weapons and use that object if necessary (think of bayonets)
			OBJECTTYPE* pObj = pSoldier->GetUsedWeapon( &pSoldier->inv[pSoldier->ubAttackingHand] );

			// modify this by the knife's condition (if it's dull, not much good)
			iImpact = ( iImpact * WEAPON_STATUS_MOD( (*pObj)[0]->data.objectStatus) ) / 100;
			
			// modify by hit location
			AdjustImpactByHitLocation(iImpact, pSoldier->bAimMeleeLocation, &iImpact, &iImpactForCrits, FALSE);

			// bonus for surprise
			if ( fSurpriseAttack )
			{
				iImpact = (iImpact * 3) / 2;
			}

			// any successful hit does at LEAST 1 pt minimum damage
			if (iImpact < 1)
			{
				iImpact = 1;
			}
			
			if ( (*pObj)[0]->data.objectStatus > USABLE )
			{
				bMaxDrop = (iImpact / 20);

				// the duller they get, the slower they get any worse...
				bMaxDrop = __min( bMaxDrop, (*pObj)[0]->data.objectStatus / 10 );

				// as long as its still > USABLE, it drops another point 1/2 the time
				bMaxDrop = __max( bMaxDrop, 2 );

				(*pObj)[0]->data.objectStatus -= (INT8) Random( bMaxDrop );     // 0 to (maxDrop - 1)

				// Flugente: reduce repair threshold
				if ( bMaxDrop > 0 && Random(100) < Item[pObj->usItem].usDamageChance )
				{
					(*pObj)[0]->data.sRepairThreshold = max((*pObj)[0]->data.objectStatus, (*pObj)[0]->data.sRepairThreshold - 1);
				}
			}

			// SANDRO - new merc records - times wounded (stabbed)
			if ( pTargetSoldier->ubProfile != NO_PROFILE )
				gMercProfiles[ pTargetSoldier->ubProfile ].records.usTimesWoundedStabbed++;

			// Send event for getting hit
			memset( &(SWeaponHit), 0, sizeof( SWeaponHit ) );
			SWeaponHit.usSoldierID			= pTargetSoldier->ubID;
			SWeaponHit.uiUniqueId       = pTargetSoldier->uiUniqueSoldierIdValue;
			SWeaponHit.usWeaponIndex		= pSoldier->usAttackingWeapon;
			SWeaponHit.sDamage					= (INT16) iImpact;
			SWeaponHit.usDirection			= (UINT8)GetDirectionToSpot( pSoldier->sGridNo, pTargetSoldier );
			SWeaponHit.sXPos						= (INT16)pTargetSoldier->dXPos;
			SWeaponHit.sYPos						= (INT16)pTargetSoldier->dYPos;
			SWeaponHit.sZPos						= 20;
			SWeaponHit.sRange						= 1;
			SWeaponHit.ubAttackerID			= pSoldier->ubID;
			SWeaponHit.fHit							= TRUE;
			SWeaponHit.ubSpecial				= FIRE_WEAPON_NO_SPECIAL;
			AddGameEvent( S_WEAPONHIT, (UINT16) 20, &SWeaponHit );
		}
		else
		{
			// anv: taunts on miss
			PossiblyStartEnemyTaunt( pSoldier, TAUNT_MISS_BLADE, pTargetSoldier->ubID );
			if( pTargetSoldier->aiData.bOppList[ pSoldier->ubID ] == SEEN_CURRENTLY )
				PossiblyStartEnemyTaunt( pTargetSoldier, TAUNT_GOT_MISSED_BLADE, pSoldier->ubID ); 

			// if it was another team shooting at someone under our control
			if ( (pSoldier->bTeam != Menptr[ pTargetSoldier->ubID ].bTeam ) )
			{
				if (pTargetSoldier->bTeam == gbPlayerNum)
				{
				 // AGILITY GAIN (10):  Target avoids a knife attack
				 // Snap: stat gains should match stat requirements
				 StatChange( MercPtrs[ pTargetSoldier->ubID ], DEXTAMT, 15, FALSE);
				 StatChange( MercPtrs[ pTargetSoldier->ubID ], AGILAMT, 5, FALSE);
				 StatChange( MercPtrs[ pTargetSoldier->ubID ], STRAMT, 5, FALSE);
				}
			}
			// 0verhaul:  Another case that is handled by the animation transition system.
			// DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("@@@@@@@ Freeing up attacker - missed in knife attack") );
			// FreeUpAttacker( (UINT8) pSoldier->ubID );
		}

		if ( PTR_OURTEAM && pSoldier->ubTargetID != NOBODY)
		{
			if ( fGonnaHit )
			{
				// grant extra exp for hitting a difficult target
				usExpGain += (UINT8) (100 - iHitChance) / 10;

				if (pSoldier->aiData.bAimTime)
				{
					// gain extra exp for aiming, up to the amount from
					// the difficulty of the attack
					usExpGain += ( 2 * __min( pSoldier->aiData.bAimTime, usExpGain ) );
				}

				// base pts extra for hitting
				usExpGain	+= 10;
			}

			// add base pts for taking a shot, whether it hits or misses
			usExpGain += 10;

			if ( MercPtrs[ pSoldier->ubTargetID ]->ubBodyType == COW || MercPtrs[ pSoldier->ubTargetID ]->ubBodyType == CROW )
			{
				usExpGain /= 2;
			}
			else if ( MercPtrs[ pSoldier->ubTargetID ]->flags.uiStatusFlags & SOLDIER_VEHICLE || AM_A_ROBOT( MercPtrs[ pSoldier->ubTargetID ] ) || TANK( MercPtrs[ pSoldier->ubTargetID ] ) )
			{
				// no exp from shooting a vehicle that you can't damage and can't move!
				usExpGain = 0;
			}

			// DEXTERITY GAIN:  Made a knife attack, successful or not
			StatChange( pSoldier, DEXTAMT, usExpGain, ( UINT8 )( fGonnaHit ? FALSE : FROM_FAILURE ) );
			StatChange( pSoldier, AGILAMT, usExpGain/3, ( UINT8 )( fGonnaHit ? FALSE : FROM_FAILURE ) );
			StatChange( pSoldier, STRAMT, usExpGain/3, ( UINT8 )( fGonnaHit ? FALSE : FROM_FAILURE ) );
		}
	}
	// 0verhaul:  This case is also handled by the animation translations
	// else
	// {
	//	DebugMsg( TOPIC_JA2, DBG_LEVEL_3, String("@@@@@@@ Freeing up attacker - missed in knife attack") );
	//	FreeUpAttacker( (UINT8) pSoldier->ubID );
	// }

	// anv: melee attack noise
	UINT16 usUBItem = pSoldier->GetUsedWeaponNumber( &pSoldier->inv[ pSoldier->ubAttackingHand ] );
	UINT8 ubVolume = Weapon[ usUBItem ].ubAttackVolume;
	// sevenfm: better make it NOISE_BULLET_IMPACT so AI can associate it with enemy presence
	MakeNoise(pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, ubVolume, NOISE_BULLET_IMPACT);
	//MakeNoise( pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, ubVolume, NOISE_UNKNOWN );		

	pSoldier->StopInspire();

	// possibly reduce monster smell
	if ( pSoldier->aiData.bMonsterSmell > 0 && Random( 5 ) == 0 )
	{
		pSoldier->aiData.bMonsterSmell--;
	}

	return( TRUE );
}


BOOLEAN UseHandToHand( SOLDIERTYPE *pSoldier, INT32 sTargetGridNo, BOOLEAN fStealing )
{
	SOLDIERTYPE		*pTargetSoldier;
	INT32			iHitChance, iDiceRoll;
	INT16			sXMapPos, sYMapPos;
	INT16			sAPCost;
	EV_S_WEAPONHIT	SWeaponHit;
	INT32			iImpact;
	UINT16			usOldItem, usNewItem;
	UINT8			ubExpGain;
	UINT8			ubIndexRet;
	BOOLEAN			fFailure;					// no stealing occurred
	BOOLEAN			fNoMoreItems = FALSE;		// The enemy has no more items to steal!
	BOOLEAN			fNoMoreItemInHand = FALSE;
	BOOLEAN			fSoldierCollapsed = FALSE;
	BOOLEAN			fStealAttempt = FALSE;		// added - SANDRO
	// Deduct points!
	// August 13 2002: unless stealing - APs already deducted elsewhere

	// Punch the enemy
	if (!fStealing)
	{
		sAPCost = CalcTotalAPsToAttack(pSoldier, sTargetGridNo, FALSE, (pSoldier->aiData.bAimTime / 2));
		DeductPoints( pSoldier, sAPCost, 0, AFTERACTION_INTERRUPT );
	}
	// Steal from the enemy
	else
	{
		// APs were already reduced!
		//SANDRO - actually we will redure them here, but lower and based on number of items stolen.
	}

	// See if a guy is here!
	pTargetSoldier = SimpleFindSoldier( sTargetGridNo, pSoldier->bTargetLevel );

	// sevenfm: suspicious action
	if (pSoldier->IsCovert() && (!pTargetSoldier || pTargetSoldier->bSide != pSoldier->bSide || pTargetSoldier->aiData.bNeutral))
	{
		pSoldier->usSoldierFlagMask2 |= SOLDIER_COVERT_ACTION;
	}

	if ( pTargetSoldier )
	{
		// set target as noticed attack
		pSoldier->flags.uiStatusFlags |= SOLDIER_ATTACK_NOTICED;
		pTargetSoldier->flags.fIntendedTarget = TRUE;

		// SAVE OPP ID
		pSoldier->ubOppNum = pTargetSoldier->ubID;

		if (fStealing)
		{
			// Calculate the possible chance to steal!
			// Flugente: if we are on the same team, allow guaranteed full access
			if ( AllowedToStealFromTeamMate(pSoldier->ubID, pTargetSoldier->ubID) )
			{
				iHitChance = 100;
			}
			else if ( AM_A_ROBOT( pTargetSoldier ) || TANK( pTargetSoldier ) || CREATURE_OR_BLOODCAT( pTargetSoldier ) || (SOLDIER_CLASS_MILITIA(pTargetSoldier->ubSoldierClass) && (gGameExternalOptions.ubMilitiaDropEquipment != 2)) ) // added militia here - SANDRO
			{
				iHitChance = 0;
			}
			// sevenfm: use sneak attack code
			//else if ( pTargetSoldier->aiData.bOppList[ pSoldier->ubID ] == NOT_HEARD_OR_SEEN )
			else if (pTargetSoldier->usSoldierFlagMask2 & SOLDIER_SNEAK_ATTACK)
			{
				// give bonus for surprise, but not so much as struggle would still occur
				iHitChance = CalcChanceToSteal( pSoldier, pTargetSoldier, pSoldier->aiData.bAimTime ) + 20;
			}
			//else if ( pTargetSoldier->stats.bLife < OKLIFE || pTargetSoldier->IsUnconscious())	// pTargetSoldier->bCollapsed ||
			else if (pTargetSoldier->stats.bLife < OKLIFE || pTargetSoldier->IsUnconscious() || pTargetSoldier->IsPOW())
			{
				iHitChance = 100;
				fSoldierCollapsed = TRUE;
			}
			else
			{
				iHitChance = CalcChanceToSteal( pSoldier, pTargetSoldier, pSoldier->aiData.bAimTime );
			}
		}
		else
		{
			// sevenfm: use sneak attack code
			//if ( pTargetSoldier->aiData.bOppList[ pSoldier->ubID ] == NOT_HEARD_OR_SEEN || pTargetSoldier->stats.bLife < OKLIFE || pTargetSoldier->bCollapsed )
			if (pTargetSoldier->usSoldierFlagMask2 & SOLDIER_SNEAK_ATTACK || pTargetSoldier->stats.bLife < OKLIFE || pTargetSoldier->bCollapsed)
			{
				iHitChance = 100;
			}
			else
			{
				iHitChance = CalcChanceToPunch( pSoldier, pTargetSoldier, pSoldier->aiData.bAimTime );
				// sevenfm: bonus for boxers for attack from the back
				if (iHitChance < 100 && 
					pSoldier->IsBoxer() && 
					!pSoldier->bBlindedCounter && 
					pTargetSoldier->AnimEndHeight() > ANIM_PRONE &&
					pTargetSoldier->IsBoxer() && 
					pTargetSoldier->usSoldierFlagMask2 & SOLDIER_BACK_ATTACK)
				{
					iHitChance += (100 - iHitChance) / 2;
				}
			}
		}

		// ROLL DICE
		iDiceRoll = PreRandom(100) + 1;
		//sprintf( gDebugStr, "Hit Chance: %d %d", iHitChance, iDiceRoll );

		#ifdef JA2BETAVERSION
		if ( gfReportHitChances )
		{
			ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"Hit chance was %ld, roll %ld", iHitChance, iDiceRoll );
		}
		#endif

		// GET TARGET XY VALUES
		ConvertGridNoToCenterCellXY( sTargetGridNo, &sXMapPos, &sYMapPos );

		// -----------------------------------
		// Steal from the Enemy
		// -----------------------------------
		if (fStealing )
		{
			// SANDRO - unable to steal from militia if they are not allowed to drop equipment
			if (SOLDIER_CLASS_MILITIA(pTargetSoldier->ubSoldierClass) && (gGameExternalOptions.ubMilitiaDropEquipment != 2) )
			{
				DeductPoints( pSoldier, (APBPConstants[AP_STEAL_ITEM] / 5), 0, AFTERACTION_INTERRUPT );
				pSoldier->DoMercBattleSound( BATTLE_SOUND_CURSE1 );
				return ( TRUE );
			}

			fFailure = FALSE;

			// does the other guy notice us?
			BOOLEAN fNoticed = FALSE;

			if (fSoldierCollapsed)
				;
			// if he sees us, he'll notice
			else if (pTargetSoldier->aiData.bOppList[pSoldier->ubID] == SEEN_CURRENTLY)
				fNoticed = TRUE;
			else
			{
				UINT8 chance = 10;

				if (pTargetSoldier->aiData.bOppList[pSoldier->ubID] == SEEN_LAST_TURN)
					chance += 40;

				chance += pSoldier->aiData.bAlertStatus * 10;

				if (Chance(chance))
					fNoticed = TRUE;
			}

			// Flugente: if we are disguised and try to steal from a conscious enemy, there is a chance that he notices us and we lose our disguise. If he can see us this always happens
			if (fNoticed && pSoldier->usSoldierFlagMask & (SOLDIER_COVERT_CIV | SOLDIER_COVERT_SOLDIER))
			{
				pSoldier->LooseDisguise(TRUE);

				ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szCovertTextStr[STR_COVERT_STEAL_FAIL], pSoldier->GetName());
				ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, szCovertTextStr[STR_COVERT_UNCOVERED], pTargetSoldier->GetName(), pSoldier->GetName());
			}

			// WDS 07/19/2008 - Random number use fix
			// Do we have the chance to steal more than 1 item?
			// SANDRO - taking items from collapsed soldiers is treated differently
			// Flugente: if we are on the same team, allow guaranteed full access
			// otherwise, if we are the player, we can steal multiple items if the other guy is collapsed, or we are successful, and
			// if using fEnhancedCloseCombatSystem, only allow this if the other guy is not alerted
			if (AllowedToStealFromTeamMate(pSoldier->ubID, pTargetSoldier->ubID) ||
				pSoldier->bTeam == gbPlayerNum && (fSoldierCollapsed || iDiceRoll < (iHitChance * 2 / 3) && pTargetSoldier->aiData.bAlertStatus < STATUS_RED))
			{
				fStealAttempt = TRUE;

				// first, charge extra APs, because it's difficult to pickup from other soldier
				if (gGameExternalOptions.fEnhancedCloseCombatSystem)
					DeductPoints( pSoldier, (GetBasicAPsToPickupItem( pSoldier ) * 2), 0, AFTERACTION_INTERRUPT );

				// The item that the enemy holds in his hand before the stealing
				usOldItem = pTargetSoldier->inv[HANDPOS].usItem;

				INT16 sNumStolenItems = StealItems(pSoldier, pTargetSoldier,&ubIndexRet);

				// We have only stolen 1 item, because the enemy has not more than one item.
				if ( sNumStolenItems == 1)
				{
					// charge APs
					if (gGameExternalOptions.fEnhancedCloseCombatSystem)
						DeductPoints( pSoldier, GetBasicAPsToPickupItem( pSoldier ), 0, AFTERACTION_INTERRUPT );

					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, Message[ STR_STOLE_SOMETHING ], pSoldier->GetName(), ShortItemNames[ pTargetSoldier->inv[ubIndexRet].usItem ] );
					if (pTargetSoldier->inv[ubIndexRet].MoveThisObjectTo(gTempObject, 1) == 0) 
					{
						// Try to place the item in the merc inventory
						if (!AutoPlaceObject(pSoldier, &gTempObject, TRUE))
						{
							// Place the item on the ground
							AddItemToPool(pSoldier->sGridNo, &gTempObject, 1, pSoldier->pathing.bLevel, 0, -1);
						}
					}

					// The item that the enemy holds in his hand before the stealing
					usNewItem = pTargetSoldier->inv[HANDPOS].usItem;

					if (usOldItem != usNewItem)
					{
						pTargetSoldier->ReLoadSoldierAnimationDueToHandItemChange( usOldItem, usNewItem );
					}
				}
				// The enemy has no more items to steal
				else if (sNumStolenItems == 0)
				{
					fNoMoreItems = TRUE;
				}
			}
			// WDS 07/19/2008 - Random number use fix
			// Do we have luck on stealing?
			else if (iDiceRoll <= iHitChance)
			{
				if ( pTargetSoldier->inv[HANDPOS].exists() == true )
				{
					UINT16 usOldItemTarget = pTargetSoldier->inv[HANDPOS].usItem;

					fStealAttempt = TRUE; // added for check

					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, Message[ STR_STOLE_SOMETHING ], pSoldier->GetName(), ShortItemNames[ pTargetSoldier->inv[HANDPOS].usItem ] );

					// if successful - place the item to our hands
					if (iDiceRoll < (iHitChance * 2 / 3))
					{
						usOldItem = pSoldier->inv[HANDPOS].usItem;
						OBJECTTYPE oTempObjectSecondHand;
						INT8 bEmptySl;
						oTempObjectSecondHand.usItem = 0;

						// if we have something in main hand, place it into inventory or on the ground
						if (pSoldier->inv[HANDPOS].exists() == true )
						{
							if( pSoldier->bTeam != gbPlayerNum )  // for enemies, ignore rules and place it anywhere
							{
								bEmptySl = FindEmptySlotWithin( pSoldier, BIGPOCKSTART, NUM_INV_SLOTS );
								SwapObjs( pSoldier, HANDPOS, bEmptySl, TRUE );
							}
							else if (!PlaceInAnyPocket( pSoldier, &pSoldier->inv[HANDPOS], FALSE, 5))
							{
								if (!AutoPlaceObject( pSoldier, &pSoldier->inv[HANDPOS], FALSE, 5))
									AddItemToPool( pSoldier->sGridNo, &pSoldier->inv[HANDPOS], 1, pSoldier->pathing.bLevel, 0, -1 );
							}
						}
						// if twohanded item, place the secondhand item if any to temp space
						if (pSoldier->inv[SECONDHANDPOS].exists() == true && Item[pTargetSoldier->inv[HANDPOS].usItem].twohanded)
						{
							if( pSoldier->bTeam != gbPlayerNum )  // for enemies, ignore rules and place it anywhere
							{
								bEmptySl = FindEmptySlotWithin( pSoldier, BIGPOCKSTART, NUM_INV_SLOTS );
								SwapObjs( pSoldier, SECONDHANDPOS, bEmptySl, TRUE );
							}
							else
							{
								pSoldier->inv[SECONDHANDPOS].MoveThisObjectTo(oTempObjectSecondHand, 1);
							}
						}
						// now take the item
						if (pTargetSoldier->inv[HANDPOS].MoveThisObjectTo(gTempObject, 1) == 0)
						{
							// sevenfm: if stolen by AI from player, mark this object to drop later
							if (pSoldier->bTeam != gbPlayerNum && pTargetSoldier->bTeam == gbPlayerNum)
							{
								gTempObject[0]->data.sObjectFlag |= TAKEN_TACTICAL;
							}

							if (PlaceObject( pSoldier, HANDPOS, &gTempObject ))
							{
								pSoldier->ReLoadSoldierAnimationDueToHandItemChange( usOldItem, gTempObject.usItem );

								if( pSoldier->bTeam != gbPlayerNum )  // make sure item is droppable now, so we don't lose our gun if killed this enemy
								{
									pSoldier->inv[HANDPOS].fFlags &= ~OBJECT_UNDROPPABLE;
								}
							}
							else
							{
								AddItemToPool( pSoldier->sGridNo, &gTempObject, 1, pSoldier->pathing.bLevel, 0, -1 );
							}
						}
						// if second hand item was removed place it now somewhere
						if (oTempObjectSecondHand.usItem != 0 )
						{
							if (!PlaceInAnyPocket( pSoldier, &oTempObjectSecondHand, FALSE, 5))
							{
								if (!AutoPlaceObject( pSoldier, &oTempObjectSecondHand, FALSE ))
								{
									AddItemToPool( pSoldier->sGridNo, &oTempObjectSecondHand, 1, pSoldier->pathing.bLevel, 0, -1 );
								}
							}
						}
						// add to merc records
						if ( pSoldier->ubProfile != NO_PROFILE )
							gMercProfiles[ pSoldier->ubProfile ].records.usItemsStolen++;
					}
					// Item dropped somewhere... roll based on the same chance to determine where!
					else
					{
						if ( pSoldier->bTeam == gbPlayerNum )
						{
							pSoldier->DoMercBattleSound( BATTLE_SOUND_CURSE1 );
						}
						if (pTargetSoldier->inv[HANDPOS].MoveThisObjectTo(gTempObject, 1) == 0) 
						{
							iDiceRoll = PreRandom(100) + 1;
							if (iDiceRoll <= iHitChance)
							{
								// Drop item in the our tile
								AddItemToPool( pSoldier->sGridNo, &gTempObject, 1, pSoldier->pathing.bLevel, 0, -1 );
							}
							else
							{
								// Drop item in the target's tile
								AddItemToPool( pTargetSoldier->sGridNo, &gTempObject, 1, pSoldier->pathing.bLevel, 0, -1 );
							}
						}
						// add to merc records
						if ( pSoldier->ubProfile != NO_PROFILE )
							gMercProfiles[ pSoldier->ubProfile ].records.usItemsStolen++;
					}
					// Reload buddy's animation...
					pTargetSoldier->ReLoadSoldierAnimationDueToHandItemChange( usOldItemTarget, NOTHING );
				}
				// Enemy has no item in his hand.
				else
				{
					fNoMoreItemInHand = TRUE;
				}
				// Reload buddy's animation...
				//pTargetSoldier->ReLoadSoldierAnimationDueToHandItemChange( usOldItem, NOTHING );
			}
			// We could not steal from the enemy, we had no luck
			else
			{
				fFailure=TRUE;
			}

			// SANDRO - Enhanced Close Combat System 
			// Deduct APs for stealing now (moved from Soldier Control.cpp) - SANDRO
			// If stolen something or fail to steal, reduce APs by the full amount
			if (gGameExternalOptions.fEnhancedCloseCombatSystem)
			{
				if (fSoldierCollapsed)
				{
					// APs are reduced in Handle Items.cpp in "SoldierStealItemFromSoldier"
				}
				else if (fStealAttempt || fFailure)
				{
					if (HAS_SKILL_TRAIT(pSoldier, MARTIAL_ARTS_NT) && (gGameOptions.fNewTraitSystem))
						DeductPoints(pSoldier, max(1, (INT16)(((FLOAT)APBPConstants[AP_STEAL_ITEM] * (FLOAT)(100 - gSkillTraitValues.ubMAReducedAPsToSteal * NUM_SKILL_TRAITS(pSoldier, MARTIAL_ARTS_NT)) / 100.0f) + 0.5f)), 200, AFTERACTION_INTERRUPT);
					else
						DeductPoints(pSoldier, APBPConstants[AP_STEAL_ITEM], 200, AFTERACTION_INTERRUPT);
				}
				// Only 1/7 of original AP cost, if the enemy has nothing to steal
				// sevenfm: use 1/2
				else if ((fNoMoreItems == TRUE) || (fNoMoreItemInHand == TRUE))
				{
					DeductPoints(pSoldier, (APBPConstants[AP_STEAL_ITEM] / 2), 0, AFTERACTION_INTERRUPT);
				}
			}
			else
			{
				if (HAS_SKILL_TRAIT( pSoldier, MARTIAL_ARTS_NT ) && ( gGameOptions.fNewTraitSystem ))
					DeductPoints( pSoldier, max( 1, (INT16)(((FLOAT)APBPConstants[AP_STEAL_ITEM] * (FLOAT)(100 - gSkillTraitValues.ubMAReducedAPsToSteal * NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT ))/ 100.0f) + 0.5f)), 0, AFTERACTION_INTERRUPT );
				else
					DeductPoints( pSoldier, APBPConstants[AP_STEAL_ITEM], 0, AFTERACTION_INTERRUPT );
			}
						
			// We failed to steal something!
			if (fFailure)
			{
				// Only report if it was not the Nada item!
				if (pTargetSoldier->inv[HANDPOS].exists() == true)
				{
					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE,	Message[ STR_FAILED_TO_STEAL_SOMETHING ], pSoldier->GetName(), ShortItemNames[ pTargetSoldier->inv[HANDPOS].usItem ] );

					if ( pSoldier->bTeam == gbPlayerNum )
					{
						pSoldier->DoMercBattleSound( BATTLE_SOUND_CURSE1 );
					}
				}
				else
				{
					ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE,	Message[ STR_NO_MORE_ITEM_IN_HAND ]);
				}
			}
			// Enemy had no item in its hand
			else if (fNoMoreItemInHand == TRUE)
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE,	Message[ STR_NO_MORE_ITEM_IN_HAND ]);
			}
			// The enemy has no more items to steal
			else if (fNoMoreItems == TRUE)
			{
				ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE,	Message[ STR_NO_MORE_ITEMS_TO_STEAL ]);
			}

			// Give some experience
			if ( iHitChance > 0 && 
				pSoldier->bTeam == gbPlayerNum && 
				pTargetSoldier->bTeam != gbPlayerNum && 
				!fSoldierCollapsed &&					// sevenfm: no experience when stealing from collapsed
				!fNoMoreItems &&						// no experience when stealing nothing
				!fNoMoreItemInHand &&
				!(pTargetSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE) && 
				!AM_A_ROBOT( pTargetSoldier ) && 
				!TANK( pTargetSoldier ) )
			{
				if (fFailure == FALSE)
				{
					// SANDRO - Enhanced Close Combat System - experience for stealing changed
					if (gGameExternalOptions.fEnhancedCloseCombatSystem)
					{
						// stealing from unconscious opponents is not rewarded much
						if (fSoldierCollapsed)
						{
							StatChange( pSoldier, DEXTAMT, 1, FALSE );
						}
						else
						{
							// We were successful in stealing. Give some experience
							StatChange( pSoldier, STRAMT, 6, FALSE );
							StatChange( pSoldier, DEXTAMT, 10, FALSE );
							StatChange( pSoldier, AGILAMT, 10, FALSE );
						}
					}
					else
					{
						// We were successful in stealing. Give some experience
						StatChange( pSoldier, STRAMT, 8, FALSE );
						StatChange( pSoldier, DEXTAMT, 3, FALSE );
						StatChange( pSoldier, AGILAMT, 3, FALSE );
					}

					// r8526, r8527
					if (fNoticed)
					{
						// anv: enemy taunt on getting robbed
						PossiblyStartEnemyTaunt(pTargetSoldier, TAUNT_GOT_ROBBED, pSoldier->ubID);
					}
				}
				else
				{
					// SANDRO - Enhanced Close Combat System - experience for stealing changed
					if (gGameExternalOptions.fEnhancedCloseCombatSystem)
					{
						// failed a steal; give some experience - slightly changed by SANDRO
						StatChange( pSoldier, STRAMT, 2, FROM_FAILURE );
						StatChange( pSoldier, DEXTAMT, 4, FROM_FAILURE );
						StatChange( pSoldier, AGILAMT, 4, FROM_FAILURE );
					}
					else
					{
						// failed a steal; give some experience
						StatChange( pSoldier, STRAMT, 4, FROM_FAILURE );
						StatChange( pSoldier, DEXTAMT, 1, FROM_FAILURE );
						StatChange( pSoldier, AGILAMT, 1, FROM_FAILURE );
					}
				}
			}

			// Flugente: no turning if the other guy doesn't notice us...
			if (fNoticed)
			{
				// SANDRO - Enhanced Close Combat System - Notice merc after stealing
				// sevenfm: don't turn when lying prone
				UINT8 ubDesiredMercDir = GetDirectionToSpot(pSoldier->sGridNo, pTargetSoldier);
				if (gAnimControl[pTargetSoldier->usAnimState].ubEndHeight != ANIM_PRONE &&
					pTargetSoldier->InternalIsValidStance(ubDesiredMercDir, gAnimControl[pTargetSoldier->usAnimState].ubEndHeight))
				{
					pTargetSoldier->EVENT_SetSoldierDesiredDirection(ubDesiredMercDir);
				}

				// anv: enemy taunt on steal
				PossiblyStartEnemyTaunt(pSoldier, TAUNT_STEAL, pTargetSoldier->ubID);
			}
		}

		// -----------------------------------
		// Punch, Kick the Enemy
		// -----------------------------------
		else
		{
			// anv: enemy taunt on attack
			PossiblyStartEnemyTaunt( pSoldier, TAUNT_ATTACK_HTH, pTargetSoldier->ubID );

			// SANDRO - new mercs' records 
			if ( pSoldier->bTeam == gbPlayerNum && pSoldier->ubProfile != NO_PROFILE )
			{
				gMercProfiles[ pSoldier->ubProfile ].records.usHtHAttacks++;
				if (iDiceRoll <= iHitChance)
				{
					gMercProfiles[ pSoldier->ubProfile ].records.usShotsHit++;
				}
			}

			// SANDRO - Enhanced Close Combat System - spinning kick is not automatic but just more damaging
			if (!gGameExternalOptions.fEnhancedCloseCombatSystem)
			{
				// ATE/CC: if doing ninja spin kick (only), automatically make it a hit 
				if ( pSoldier->usAnimState == NINJA_SPINKICK)
				{
					// Let him to succeed by a random amount
					iDiceRoll = PreRandom(iHitChance) + 1;
				}
			}

			if ( pSoldier->bTeam == gbPlayerNum && pTargetSoldier->bTeam != gbPlayerNum )
			{
				// WDS 07/19/2008 - Random number use fix
				// made an HTH attack; give experience
				if (iDiceRoll <= iHitChance)
				{
					ubExpGain = 8;

					// SANDRO - Enhanced Close Combat System - EXP given based on type of attack
					if (gGameExternalOptions.fEnhancedCloseCombatSystem)
					{ 
						// Increased EXP for head strike
						if (pSoldier->bAimMeleeLocation == AIM_SHOT_HEAD)
						{
							ubExpGain += 2;
						}
						// Decreased EXP for leg strike
						else if (pSoldier->bAimMeleeLocation == AIM_SHOT_LEGS)
						{
							ubExpGain -= 4;
						}
						
						// Double EXP for focused attack
						if ( (pSoldier->usAnimState == NINJA_SPINKICK || pSoldier->aiData.bAimTime >= (gGameExternalOptions.fEnhancedCloseCombatSystem ? gSkillTraitValues.ubModifierForAPsAddedOnAimedPunches : 6)) &&
							((HAS_SKILL_TRAIT( pSoldier, MARTIAL_ARTS_NT)) && gGameOptions.fNewTraitSystem ))
						{
							ubExpGain *= 2;
						}
					}

					if ( pTargetSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE || AM_A_ROBOT( pTargetSoldier ) || TANK( pTargetSoldier ) )
					{
						ubExpGain = 0;
					}
					else if ( pTargetSoldier->ubBodyType == COW || pTargetSoldier->ubBodyType == CROW )
					{
						ubExpGain /= 2;
					}

					// SANDRO - Enhanced Close Combat System
					if ( gGameExternalOptions.fEnhancedCloseCombatSystem && pTargetSoldier->bCollapsed)
					{
						// beating unconscious enemy is a matter of brute strength, so give exp mostly to strength 
						StatChange( pSoldier, DEXTAMT, (ubExpGain+1) / 3, FALSE );
						// sevenfm: no bonus to strength when using taser
						if (!(pSoldier->inv[HANDPOS].exists() && HasItemFlag(pSoldier->inv[HANDPOS].usItem, TASER)))
							StatChange(pSoldier, STRAMT, ubExpGain + 1, FALSE);
						StatChange( pSoldier, AGILAMT, (ubExpGain+1)/3, FALSE );
					}
					else
					{
						StatChange( pSoldier, DEXTAMT, ubExpGain, FALSE );
						// sevenfm: no bonus to strength when using taser
						if (!(pSoldier->inv[HANDPOS].exists() && HasItemFlag(pSoldier->inv[HANDPOS].usItem, TASER)))
							StatChange(pSoldier, STRAMT, (ubExpGain + 1) / 3, FALSE);
						StatChange( pSoldier, AGILAMT, (ubExpGain+1)/3, FALSE );
					}
				}
				else
				{
					ubExpGain = 4;

					// SANDRO - Enhanced Close Combat System - EXP given based on type of attack
					if (gGameExternalOptions.fEnhancedCloseCombatSystem)
					{ 
						// Increased EXP for head strike
						if (pSoldier->bAimMeleeLocation == AIM_SHOT_HEAD)
						{
							ubExpGain += 1;
						}
						// Decreased EXP for leg strike
						else if (pSoldier->bAimMeleeLocation == AIM_SHOT_LEGS)
						{
							ubExpGain -= 2;
						}
						
						// Double EXP for focused attack
						if ( (pSoldier->usAnimState == NINJA_SPINKICK || pSoldier->aiData.bAimTime >= (gGameExternalOptions.fEnhancedCloseCombatSystem ? gSkillTraitValues.ubModifierForAPsAddedOnAimedPunches : 6)) &&
							((HAS_SKILL_TRAIT( pSoldier, MARTIAL_ARTS_NT)) && gGameOptions.fNewTraitSystem ) )
						{
							ubExpGain *= 2;
						}
					}

					if ( pTargetSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE || AM_A_ROBOT( pTargetSoldier ) || TANK( pTargetSoldier ) )
					{
						ubExpGain = 0;
					}
					else if ( pTargetSoldier->ubBodyType == COW || pTargetSoldier->ubBodyType == CROW )
					{
						ubExpGain /= 2;
					}

					StatChange( pSoldier, DEXTAMT, ubExpGain, FALSE );
					// sevenfm: no bonus to strength when using taser
					if (!(pSoldier->inv[HANDPOS].exists() && HasItemFlag(pSoldier->inv[HANDPOS].usItem, TASER)))
						StatChange( pSoldier, STRAMT, (ubExpGain + 1) / 3, FALSE );
					StatChange(pSoldier, AGILAMT, (ubExpGain + 1) / 3, FALSE);
				}
			}
			else if ( pSoldier->bTeam != gbPlayerNum && pTargetSoldier->bTeam == gbPlayerNum )
			{
				// being attacked... if successfully dodged, give experience
				if (iDiceRoll > iHitChance)
				{
					// SANDRO - Enhanced Close Combat System - More logical - give EXP for dodging to Agility most 
					if (gGameExternalOptions.fEnhancedCloseCombatSystem)
					{ 
						StatChange( pTargetSoldier, DEXTAMT, 5, FALSE ); // 4 instead of 8
						// sevenfm: no bonus to strength when using taser
						if (!(pSoldier->inv[HANDPOS].exists() && HasItemFlag(pSoldier->inv[HANDPOS].usItem, TASER)))
							StatChange( pTargetSoldier, STRAMT, 2, FALSE ); // 2 instead of 3
						StatChange( pTargetSoldier, AGILAMT, 8, FALSE ); // 8 instead of 3
					}
					else
					{
						StatChange( pTargetSoldier, DEXTAMT, 8, FALSE );
						// sevenfm: no bonus to strength when using taser
						if (!(pSoldier->inv[HANDPOS].exists() && HasItemFlag(pSoldier->inv[HANDPOS].usItem, TASER)))
							StatChange( pTargetSoldier, STRAMT, 3, FALSE );
						StatChange( pTargetSoldier, AGILAMT, 3, FALSE );
					}
				}
			}
			// WDS 07/19/2008 - Random number use fix
#ifdef JA2UB
//Ja25 no meanwhiles
	        if (iDiceRoll <= iHitChance)
#else
			if (iDiceRoll <= iHitChance || AreInMeanwhile( ))
#endif
			{
				// CALCULATE DAMAGE!
				iImpact = HTHImpact( pSoldier, pTargetSoldier, (iHitChance - iDiceRoll), FALSE );

				// SANDRO - new merc records - times wounded (punched)
				if ( pTargetSoldier->ubProfile != NO_PROFILE )
					gMercProfiles[ pTargetSoldier->ubProfile ].records.usTimesWoundedPunched++;

				// Send event for getting hit
				memset( &(SWeaponHit), 0, sizeof( SWeaponHit ) );
				SWeaponHit.usSoldierID			= pTargetSoldier->ubID;
				SWeaponHit.usWeaponIndex		= pSoldier->usAttackingWeapon;
				SWeaponHit.sDamage				= (INT16) iImpact;
				SWeaponHit.usDirection			= (UINT8)GetDirectionToSpot( pSoldier->sGridNo, pTargetSoldier );
				SWeaponHit.sXPos				= (INT16)pTargetSoldier->dXPos;
				SWeaponHit.sYPos				= (INT16)pTargetSoldier->dYPos;
				SWeaponHit.sZPos				= 20;
				SWeaponHit.sRange				= 1;
				SWeaponHit.ubAttackerID			= pSoldier->ubID;
				SWeaponHit.fHit					= TRUE;
				SWeaponHit.ubSpecial			= FIRE_WEAPON_NO_SPECIAL;
				AddGameEvent( S_WEAPONHIT, (UINT16) 20, &SWeaponHit );

				// anv: enemy taunts on hit
				PossiblyStartEnemyTaunt( pSoldier, TAUNT_HIT_HTH, pTargetSoldier->ubID );
				PossiblyStartEnemyTaunt( pTargetSoldier, TAUNT_GOT_HIT_HTH, pSoldier->ubID );
			}
			else
			{
				// anv: enemy taunts on miss
				PossiblyStartEnemyTaunt( pSoldier, TAUNT_MISS_HTH, pTargetSoldier->ubID );
				if( pTargetSoldier->aiData.bOppList[ pSoldier->ubID ] == SEEN_CURRENTLY )
					PossiblyStartEnemyTaunt( pTargetSoldier, TAUNT_GOT_MISSED_HTH, pSoldier->ubID );

				//INT16 sMinAPCost = MinAPsToAttack(pTargetSoldier, pSoldier->sGridNo, TRUE, 0, 0);
				UINT8 ubCounterattackChance = EffectiveDexterity(pTargetSoldier, FALSE) * (100 + pTargetSoldier->bBreath) / 200;
				// halve chance for counterattack if boxer was hit this turn
				if (pTargetSoldier->TakenHit())
					ubCounterattackChance /= 2;

				// sevenfm: possibly counterattack
				if (//pTargetSoldier->bTeam != OUR_TEAM &&
					!gGameOptions.fImprovedInterruptSystem &&
					//pTargetSoldier->bActionPoints >= sMinAPCost &&
					pTargetSoldier->bActionPoints > 0 &&
					gGameOptions.fNewTraitSystem &&
					(HAS_SKILL_TRAIT(pTargetSoldier, MARTIAL_ARTS_NT) || pTargetSoldier->IsBoxer()) &&
					Chance(ubCounterattackChance) &&
					pSoldier->IsMercBodyType() &&
					pTargetSoldier->IsMercBodyType() &&
					pTargetSoldier->AnimEndHeight() == ANIM_STAND &&
					!(pTargetSoldier->usSoldierFlagMask2 & SOLDIER_BACK_ATTACK) &&
					(!pTargetSoldier->inv[HANDPOS].exists() || Item[pTargetSoldier->inv[HANDPOS].usItem].usItemClass & (IC_BLADE | IC_THROWING_KNIFE | IC_PUNCH) || !pTargetSoldier->inv[SECONDHANDPOS].exists()))
				{
					if (!(Item[pTargetSoldier->inv[HANDPOS].usItem].usItemClass & (IC_BLADE | IC_THROWING_KNIFE | IC_PUNCH)) &&
						!pTargetSoldier->inv[SECONDHANDPOS].exists())
					{
						UINT16 usOldHandItem = pTargetSoldier->inv[HANDPOS].usItem;
						SwapHandItems( pTargetSoldier );
						pTargetSoldier->ReLoadSoldierAnimationDueToHandItemChange(usOldHandItem, pTargetSoldier->inv[HANDPOS].usItem);
						HandleSight(pTargetSoldier, SIGHT_LOOK);

						if (pTargetSoldier->bTeam == gbPlayerNum)
						{
							fCharacterInfoPanelDirty = TRUE;
							fInterfacePanelDirty = DIRTYLEVEL2;
						}
					}

					pTargetSoldier->aiData.bAimTime = 0;
					if (pTargetSoldier->bActionPoints >= MinAPsToAttack(pTargetSoldier, pSoldier->sGridNo, TRUE, 1, 0) && Chance(EffectiveStrength(pTargetSoldier, FALSE) / 4))
						pTargetSoldier->aiData.bAimTime = 1;

					pTargetSoldier->bAimMeleeLocation = AIM_SHOT_RANDOM;
					if (pSoldier->AnimEndHeight() > ANIM_PRONE)
					{
						if (Chance((6 + EffectiveDexterity(pTargetSoldier, FALSE) / 10 + 5 * NUM_SKILL_TRAITS(pTargetSoldier, MARTIAL_ARTS_NT)) * 100 / (100 + pSoldier->bBreath)))
							pTargetSoldier->bAimMeleeLocation = AIM_SHOT_HEAD;
						else if (Chance(pSoldier->bBreath * EffectiveWisdom(pTargetSoldier) / (100 + EffectiveDexterity(pTargetSoldier, FALSE))))
							pTargetSoldier->bAimMeleeLocation = AIM_SHOT_LEGS;
						else 
							pTargetSoldier->bAimMeleeLocation = AIM_SHOT_TORSO;
					}

					HandleItem(pTargetSoldier, pSoldier->sGridNo, pTargetSoldier->pathing.bLevel, pTargetSoldier->inv[HANDPOS].usItem, FALSE);
					//pTargetSoldier->EVENT_SoldierBeginPunchAttack(pSoldier->sGridNo, pTargetSoldier->ubDirection);
				}
			}
		}
	}
	/*else
	{
		ScreenMsg(FONT_ORANGE, MSG_INTERFACE, L"%s attacks %d window %d", pSoldier, sTargetGridNo, CheckWindow(pSoldier->sGridNo, AIDirection(pSoldier->sGridNo, sTargetGridNo), TRUE));
	}*/

	// anv: HTH (including blunt weapons) attack noise
	UINT16 usUBItem = pSoldier->GetUsedWeaponNumber( &pSoldier->inv[ pSoldier->ubAttackingHand ] );
	UINT8 ubVolume = Weapon[ usUBItem ].ubAttackVolume;
	// sevenfm: better make it NOISE_BULLET_IMPACT so AI can associate it with enemy presence
	//MakeNoise( pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, ubVolume, NOISE_UNKNOWN );
	MakeNoise(pSoldier->ubID, pSoldier->sGridNo, pSoldier->pathing.bLevel, pSoldier->bOverTerrainType, ubVolume, NOISE_BULLET_IMPACT);

	pSoldier->StopInspire();

	// possibly reduce monster smell (gunpowder smell)
	if ( pSoldier->aiData.bMonsterSmell > 0 && Random( 5 ) == 0 )
	{
		pSoldier->aiData.bMonsterSmell--;
	}

	return( TRUE );
}

INT32 HTHImpact( SOLDIERTYPE * pSoldier, SOLDIERTYPE * pTarget, INT32 iHitBy, BOOLEAN fBladeAttack )
{
	////////////////////////////////////////////
	// SANDRO - this all was somehow messed up
	////////////////////////////////////////////

	INT32 iImpact, iFluke, iBonus;
	BOOLEAN autoresolve = IsAutoResolveActive();

	// Flugente: check for underbarrel weapons and use that object if necessary (think of bayonets)
	OBJECTTYPE* pObj = pSoldier->GetUsedWeapon( &(pSoldier->inv[HANDPOS]) );

	if (fBladeAttack)
	{
		iImpact = ( EffectiveExpLevel( pSoldier, TRUE ) / 2); // 0 to 4 for level
				
		iImpact += GetDamage(pObj);
		
		iImpact += EffectiveStrength( pSoldier, FALSE ) / 20; // 0 to 5 for strength, adjusted by damage taken

		if ( AM_A_ROBOT( pTarget ) )
		{
			iImpact /= 4;
		}
	}
	else
	{
		iImpact = ( EffectiveExpLevel( pSoldier, TRUE ) / 2); // 0 to 4 for level
		iImpact += EffectiveStrength( pSoldier, FALSE ) / 5; // 0 to 20 for strength, adjusted by damage taken

		// NB martial artists don't get a bonus for using brass knuckles! - oh, they do in STOMP - SANDRO
		if (pSoldier->usAttackingWeapon )
		{
			if ( gGameOptions.fNewTraitSystem )
			{
				iImpact += GetDamage(&pSoldier->inv[HANDPOS]);

				if ( AM_A_ROBOT( pTarget ) )
				{
					iImpact /= 2;
				}
			}
			else
			{
				if (!HAS_SKILL_TRAIT( pSoldier, MARTIALARTS_OT ))
				{
					iImpact += GetDamage(&pSoldier->inv[HANDPOS]);
				}
				if ( AM_A_ROBOT( pTarget ) )
				{
					iImpact /= 2;
				}
			}
		}
		else
		{
			// base HTH damage
			// Enhanced Close Combat System - Slightly reduced for we can now attack to head for bigger damage
			if (gGameExternalOptions.fEnhancedCloseCombatSystem)
			{
				iImpact += 4;
			}
			else
			{
				iImpact += 5;
			}

			// Add melee damage multiplier to HtH attacks as well - SANDRO
			// actually I make the influence a little lesser, because to the blades and so,
			// only the item impact is multiplied, not the level and strength bonus, but here it does
			iImpact = (INT32)(iImpact * gGameExternalOptions.iMeleeDamageModifier / 100 ); 

			if ( AM_A_ROBOT( pTarget ) )
			{
				iImpact = 0;
			}
		}
	}

	iFluke = PreRandom( 51 ) - 25; // +/-25% bonus due to random factors
	iBonus = iHitBy / 2;				// up to 50% extra impact for accurate attacks

	iImpact = iImpact * (100 + iFluke + iBonus) / 100;

	iBonus = 0; 

	if (!fBladeAttack)
	{
		if ( gGameOptions.fNewTraitSystem )
		{
			if (!pSoldier->usAttackingWeapon || Item[pSoldier->inv[HANDPOS].usItem].brassknuckles)
			{
				if ( gGameExternalOptions.fEnhancedCloseCombatSystem )
				{
					// add bonus for martial arts
					if ( HAS_SKILL_TRAIT( pSoldier, MARTIAL_ARTS_NT ) )
					{
						iBonus += ( gSkillTraitValues.ubMABonusDamageHandToHand * NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT ) );
					}			
					// add bonus for focused punch
					//if (pSoldier->usAnimState == NINJA_SPINKICK || pSoldier->usAnimState == FOCUSED_PUNCH || pSoldier->usAnimState == FOCUSED_HTH_KICK )
					if (!autoresolve && (pSoldier->usAnimState == NINJA_SPINKICK || pSoldier->usAnimState == FOCUSED_PUNCH || pSoldier->usAnimState == FOCUSED_HTH_KICK))
					{
						iBonus += 50;

						// ...and martial arts
						if ( HAS_SKILL_TRAIT( pSoldier, MARTIAL_ARTS_NT ) )
						{
							//iImpact = (INT32)((iImpact * (100 + gSkillTraitValues.usMAAimedPunchDamageBonus * NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT ) ) / 100) + 0.5); // +75% damage per trait
							iBonus += ( gSkillTraitValues.usMAAimedPunchDamageBonus * NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT ) );
						}
					}
				}
				else
				{
					// add bonuses for martial arts
					if ( HAS_SKILL_TRAIT( pSoldier, MARTIAL_ARTS_NT ) )
					{
						iBonus += ( gSkillTraitValues.ubMABonusDamageHandToHand * NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT ) );

						// The Spinning kicks or aimed punch bonus - SANDRO
						//if (pSoldier->usAnimState == NINJA_SPINKICK || (pSoldier->aiData.bAimTime >= (gGameExternalOptions.fEnhancedCloseCombatSystem ? gSkillTraitValues.ubModifierForAPsAddedOnAimedPunches : 6)))
						if (!autoresolve &&	(pSoldier->usAnimState == NINJA_SPINKICK || (pSoldier->aiData.bAimTime >= (gGameExternalOptions.fEnhancedCloseCombatSystem ? gSkillTraitValues.ubModifierForAPsAddedOnAimedPunches : 6))))
						{
							//iImpact = (INT32)((iImpact * (100 + gSkillTraitValues.usMAAimedPunchDamageBonus * NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT ) ) / 100) + 0.5); // +75% damage per trait
							iBonus += ( (gSkillTraitValues.ubMABonusDamageHandToHand + 25 )* NUM_SKILL_TRAITS( pSoldier, MARTIAL_ARTS_NT ) );
						}
					}
				}
			}
			else
			{
				// bonus damage of blunt weapons for melee character
				if (HAS_SKILL_TRAIT( pSoldier, MELEE_NT ))
				{
					iBonus += gSkillTraitValues.ubMEDamageBonusBlunt;

					// bonus for aimed attack
					//if ( pSoldier->aiData.bAimTime >= (gGameExternalOptions.fEnhancedCloseCombatSystem ? gSkillTraitValues.ubModifierForAPsAddedOnAimedBladedAttackes : 6) )
					if (!autoresolve && pSoldier->aiData.bAimTime >= (gGameExternalOptions.fEnhancedCloseCombatSystem ? gSkillTraitValues.ubModifierForAPsAddedOnAimedBladedAttackes : 6))
					{
							iBonus += gSkillTraitValues.usMEAimedMeleeAttackDamageBonus;  // incresed damage if focused melee attack
					}
				}
			}
		}
		else // original code
		{
			//if ( gGameExternalOptions.fEnhancedCloseCombatSystem && (pSoldier->usAnimState == NINJA_SPINKICK || pSoldier->usAnimState == FOCUSED_PUNCH || pSoldier->usAnimState == FOCUSED_HTH_KICK ))
			if (!autoresolve && gGameExternalOptions.fEnhancedCloseCombatSystem && (pSoldier->usAnimState == NINJA_SPINKICK || pSoldier->usAnimState == FOCUSED_PUNCH || pSoldier->usAnimState == FOCUSED_HTH_KICK))
			{
				iBonus += 50;
			}
			// add bonuses for hand-to-hand and martial arts
			if ( HAS_SKILL_TRAIT( pSoldier, MARTIALARTS_OT ) )
			{
				iBonus += gbSkillTraitBonus[MARTIALARTS_OT] * NUM_SKILL_TRAITS( pSoldier, MARTIALARTS_OT );

				//if (pSoldier->usAnimState == NINJA_SPINKICK)
				if (!autoresolve && pSoldier->usAnimState == NINJA_SPINKICK)
				{
					iBonus += 100;
				}
			}
			if ( HAS_SKILL_TRAIT( pSoldier, HANDTOHAND_OT ) )
			{
				// SPECIAL  - give TRIPLE bonus for damage for hand-to-hand trait
				// because the HTH bonus is half that of martial arts, and gets only 1x for to-hit bonus
				iBonus += 3 * gbSkillTraitBonus[HANDTOHAND_OT] * NUM_SKILL_TRAITS( pSoldier, HANDTOHAND_OT );
			}
		}

		// Enhanced Close Combat System - aiming at body parts makes difference
		//if (gGameExternalOptions.fEnhancedCloseCombatSystem)
		if (!autoresolve && gGameExternalOptions.fEnhancedCloseCombatSystem)
		{
			if (pSoldier->bAimMeleeLocation == AIM_SHOT_HEAD)
			{
				iBonus += 25; // Punch or kick to head deal more damage (vs -20% accuracy)
			}
			else if (pSoldier->bAimMeleeLocation == AIM_SHOT_LEGS)
			{
				// Punch or kick to legs deal less damage but takes some AP per damage out of target adjusted by AP_MAXIMUM
				// NO, better to make hit to legs have a much better chance to hit, while only 50% damage is dealt
				iBonus -= 50; 
				//DeductPoints( pTarget, (APBPConstants[AP_MAXIMUM] / 10), 0 );
			}
			else if (gAnimControl[ pTarget->usAnimState ].ubEndHeight == ANIM_PRONE)
			{
				iBonus += 30; // 30% increased damage to lying characters
			}

			// Surprising attack deals more damage
			if (pTarget->aiData.bOppList[ pSoldier->ubID ] == NOT_HEARD_OR_SEEN && !CREATURE_OR_BLOODCAT( pTarget ) )
			{
				iBonus += 50; // 50% increased damage on surprising attacks
			}						
		}
	}
	// DAMAGE BONUS TO KNIFE ATTACK WITH MELEE SKILL
	else 
	{
		// sevenfm: always give MELEE bonus when using bayonet
		if( pSoldier->bWeaponMode == WM_ATTACHED_BAYONET )
		{
			iBonus += gSkillTraitValues.ubMEDamageBonusBlades; // +30% damage
		}
		else if ( HAS_SKILL_TRAIT( pSoldier, MELEE_NT ) && ( gGameOptions.fNewTraitSystem ))
		{
			iBonus += gSkillTraitValues.ubMEDamageBonusBlades; // +30% damage

			//if (pSoldier->usAnimState == FOCUSED_STAB)
			if (!autoresolve && pSoldier->usAnimState == FOCUSED_STAB)
			{
				iBonus += gSkillTraitValues.usMEAimedMeleeAttackDamageBonus;  // 50% incresed damage if focused melee attack
			}
		}
		// Enhanced Close Combat System
		//if (gGameExternalOptions.fEnhancedCloseCombatSystem)
		if (!autoresolve && gGameExternalOptions.fEnhancedCloseCombatSystem)
		{
			if (gAnimControl[ pTarget->usAnimState ].ubEndHeight == ANIM_PRONE)
			{
				iBonus += 30;  // increased damage to lying characters
			}
		}
	}

	// bonus damage for aggressive characters
	if (gGameOptions.fNewTraitSystem && pSoldier->ubProfile != NO_PROFILE && gMercProfiles[pSoldier->ubProfile].bCharacterTrait == CHAR_TRAIT_AGGRESSIVE)
	{
		iBonus += 10; // +10%
	}

	// Flugente: if we are using a garotte, there is a chance that we score an instakill
	// our level in covert ops and whether the target is aware of us has a huge impact
	// sevenfm: garotte should be used on head only
	if (!autoresolve && 
		pObj && 
		HasItemFlag(pObj->usItem, GAROTTE) && 
		pTarget->IsMercBodyType() && 
		!pTarget->IsZombie() &&
		(pSoldier->bAimShotLocation == AIM_SHOT_HEAD || pTarget->bCollapsed))
	{
		INT32 instakillchance = 0;
		INT32 resistchance = 20;
		UINT8 skilllevel = NUM_SKILL_TRAITS( pSoldier, COVERT_NT );		

		instakillchance += 30;
		instakillchance += skilllevel * gSkillTraitValues.sCoMeleeInstakillBonus;

		if( pTarget->aiData.bOppList[pSoldier->ubID] != SEEN_CURRENTLY )
		{
			instakillchance += 30;
			instakillchance += skilllevel * gSkillTraitValues.sCoMeleeInstakillBonus;
		}

		if ( pTarget->aiData.bAlertStatus == STATUS_YELLOW )
			resistchance += 20;
		else if ( pTarget->aiData.bAlertStatus >= STATUS_RED )
			resistchance += 50;

		// bonus to resist if attacker was seen recently
		if( pTarget->aiData.bOppList[pSoldier->ubID] == SEEN_THIS_TURN )
		//if (PersonalSeenKnowledge(pTarget, pSoldier->ubID))
		{
			resistchance += 50;
		}

		if ( pTarget->bCollapsed )
			resistchance = 0;

		// kill chance gets lowered if garotte is in bad shape
		instakillchance *= ( (*pObj)[0]->data.objectStatus / 100 );

		//ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"garotte item %d instakillchance %d resistchance %d", pObj->usItem, instakillchance, resistchance);

		if ( Random(instakillchance) >= Random(resistchance) )
			iImpact += 500;
	}

	// apply all bonuses
	iImpact = (iImpact * (100 + iBonus) + 50) / 100; // round it properly

	// Flugente: moved the damage calculation into a separate function
	iImpact = max( 1, (INT32)(iImpact * (100 - pTarget->GetDamageResistance(autoresolve, FALSE)) / 100 ) );

	// Flugente: if the target is a zombie, any melee attack, regardless of hit location, will set the headshot flag. Thus any zombie killed in melee will stay dead (if you play with that option)
	if ( pTarget->IsZombie() )
	{
		// set a flag if this was a headshot, unset if it wasn't. Thus we can determine if this was a headshot kill (only if life > 0, ignore if already dead)
		if ( gGameExternalOptions.fZombieOnlyHeadShotsPermanentlyKill && pTarget->stats.bLife > 0 )
		{
			pTarget->usSoldierFlagMask |= SOLDIER_HEADSHOT;
		}
	}

	return( iImpact );
}

UINT32 CalcChanceHTH( SOLDIERTYPE * pAttacker,SOLDIERTYPE *pDefender, INT16 ubAimTime, UINT8 ubMode )
{
	UINT16 usInHand;
	UINT8 ubBandaged;
	INT32 iAttRating, iDefRating;
	INT32 iChance;

	usInHand = pAttacker->usAttackingWeapon;

	// Flugente: we might be using a bayonet, we should check that
	if ( pAttacker->bWeaponMode == WM_ATTACHED_BAYONET )
		usInHand =  pAttacker->GetUsedWeaponNumber( &(pAttacker->inv[HANDPOS]) );

	//if ( (usInHand != CREATURE_QUEEN_TENTACLES ) && (pDefender->stats.bLife < OKLIFE || pDefender->bBreath < OKBREATH) )
	if ((usInHand != CREATURE_QUEEN_TENTACLES) && (pDefender->stats.bLife < OKLIFE || pDefender->bCollapsed || pDefender->bBreath == 0))
	{
		// there is NO way to miss
		return( 100 );
	}

	if (ubMode == HTH_MODE_STAB)
	{
		// safety check
		if (Weapon[usInHand].ubWeaponClass != KNIFECLASS)
		 {
			#ifdef BETAVERSION
			NumMessage("CalcChanceToStab: ERROR - Attacker isn't holding a knife, usInHand = ",usInHand);
			#endif
			return(0);
		 }
	}
	else
	{
		if ( Item[ usInHand ].usItemClass != IC_PUNCH )
		{
			return(0);
		}
	}

	// CALCULATE ATTACKER'S CLOSE COMBAT RATING (1-100)
	if (ubMode == HTH_MODE_STEAL)
	{
		///////////////////////////////////////////////////////////////////////////////////////
		// SANDRO - Enhanced Close Combat System - different calculation for stealing
		if (gGameExternalOptions.fEnhancedCloseCombatSystem)
		{
			// We need to be agile and dexterous
			iAttRating = ( 2 * EffectiveDexterity( pAttacker, FALSE ) + // coordination, accuracy  *
					 2 * EffectiveAgility( pAttacker, FALSE ) +    // speed & reflexes
					 EffectiveStrength(pAttacker, FALSE) +
				     //pAttacker->stats.bStrength +    // physical strength 
					 //pDefender->bExtraStrength +    // additional strength from power armour
					 (10 * EffectiveExpLevel( pAttacker, TRUE ) ) );  // experience, knowledge
		}
		else
		{
					// this is more of a brute force strength-vs-strength check
			iAttRating = ( EffectiveDexterity( pAttacker, FALSE ) + // coordination, accuracy
					 EffectiveAgility( pAttacker, FALSE ) +    // speed & reflexes
					 3 * EffectiveStrength(pAttacker, FALSE) +
					 //3 * pAttacker->stats.bStrength +    // physical strength (TRIPLED!)
					 //3 * pDefender->bExtraStrength +    // additional strength from power armour
					 (10 * EffectiveExpLevel( pAttacker, TRUE ) ) );  // experience, knowledge
		}
		///////////////////////////////////////////////////////////////////////////////////////
	}
	else
	{
		iAttRating = (3 * EffectiveDexterity( pAttacker, FALSE ) + // coordination, accuracy (TRIPLED!)
				 EffectiveAgility( pAttacker, FALSE ) +    // speed & reflexes
				 EffectiveStrength(pAttacker, FALSE) +
				 //pAttacker->stats.bStrength +    // physical strength
				 //pDefender->bExtraStrength +    // additional strength from power armour
				 (10 * EffectiveExpLevel( pAttacker, TRUE ) ) );  // experience, knowledge
	}

	iAttRating /= 6;  // convert from 6-600 to 1-100

	// psycho bonus - only with old traits - SANDRO
	// Flugente: drugs can temporarily cause a merc to go psycho
	if ( !( gGameOptions.fNewTraitSystem ) && pAttacker->ubProfile != NO_PROFILE && (gMercProfiles[ pAttacker->ubProfile ].bDisability == PSYCHO || MercUnderTheInfluence(pAttacker, DRUG_TYPE_PSYCHO) ) )
	{
		iAttRating += AIM_BONUS_PSYCHO;
	}

	// modify chance to hit by morale
	iAttRating += GetMoraleModifier( pAttacker );

	// modify for fatigue
	iAttRating -= GetSkillCheckPenaltyForFatigue( pAttacker, iAttRating );

	// if attacker spent some extra time aiming
	if (ubAimTime)
	{
		// use only HALF of the normal aiming bonus for knife aiming.
		// since there's no range penalty, the bonus is otherwise too generous
		// SANDRO - Enhanced Close Combat System - Because you can only aim once, I've rather put here a flat number
		// SANDRO again - changed this to behave different... on focused punches we go for DAMAGE, but the hit may be more predictable, so don't add any CtH
		// if we want more CtH, just use the APs to try to punch again, while the focused punch is good either on weakened or unaware enemies
		// on focused stabs however, we go for the opposite, we want to hit at all cost, since the knife deals good damage always
		if (gGameExternalOptions.fEnhancedCloseCombatSystem)
		{
			if (ubMode == HTH_MODE_STAB)
				iAttRating += 30;
			//else
				//iAttRating += 20;
		}
		else
		{
			iAttRating += ((AIM_BONUS_PER_AP * ubAimTime) / 2);    //bonus for aiming
		}
	}

	if (! (pAttacker->flags.uiStatusFlags & SOLDIER_PC) )   // if attacker is a computer AI controlled enemy
	{
		iAttRating += gbDiff[ DIFF_ENEMY_TO_HIT_MOD ][ SoldierDifficultyLevel( pAttacker ) ];
	}

	// if attacker is being affected by gas
	if ( pAttacker->IsGassed() )
		iAttRating -= AIM_PENALTY_GASSED;

	// if attacker is being bandaged at the same time, his concentration is off
	if (pAttacker->ubServiceCount > 0)
		iAttRating -= AIM_PENALTY_GETTINGAID;

	// if attacker is still in shock
	if (pAttacker->aiData.bWoundShock)
		iAttRating -= (pAttacker->aiData.bWoundShock * AIM_PENALTY_PER_SHOCK / 10);

	// if the attacker is an A.I.M. mercenary
	//if (pAttacker->characternum < MAX_AIM_MERCS)	// exclude Gus
	//	iAttRating += AdjustChanceForProfile(pAttacker,pDefender);

	// If attacker injured, reduce chance accordingly (by up to 2/3rds)
	if ((iAttRating > 0) && (pAttacker->stats.bLife < pAttacker->stats.bLifeMax))
	{
		// if bandaged, give 1/2 of the bandaged life points back into equation
		ubBandaged = max(0, pAttacker->stats.bLifeMax - pAttacker->stats.bLife - pAttacker->bBleeding);

		iAttRating -= (2 * iAttRating * (pAttacker->stats.bLifeMax - pAttacker->stats.bLife + (ubBandaged / 2))) / (3 * pAttacker->stats.bLifeMax);
	}

	// If attacker tired, reduce chance accordingly (by up to 1/2)
	if ((iAttRating > 0) && (pAttacker->bBreath < 100))
		iAttRating -= (iAttRating * (100 - pAttacker->bBreath)) / 200;

	////////////////////////////////////////////////////////////////////////////////////
	// SANDRO - old/new traits
	if (ubMode == HTH_MODE_STAB)
	{
		// add bonus for melee/knifing
		if ( gGameOptions.fNewTraitSystem )
		{
			// sevenfm: only apply CTH penalty if soldier can have skill
			if (pAttacker->CanHaveSkill())
			{
				iAttRating += gSkillTraitValues.bCtHModifierKnifeAttack; // Make melee attacks a little more problematic for untrained mercs
			}			

			if (HAS_SKILL_TRAIT( pAttacker, MELEE_NT ))
			{
				iAttRating += gSkillTraitValues.ubMECtHBladesBonus;
			}
		}
		else if (HAS_SKILL_TRAIT( pAttacker, KNIFING_OT ))
		{
			iAttRating += gbSkillTraitBonus[KNIFING_OT] * NUM_SKILL_TRAITS( pAttacker, KNIFING_OT );
		}
	}
	else
	{
		// add bonus for martial arts/melee
		if ( gGameOptions.fNewTraitSystem )
		{
			// sevenfm: only apply CTH penalty if soldier can have skill
			if (pAttacker->CanHaveSkill())
			{
				iAttRating += gSkillTraitValues.bCtHModifierHtHAttack; // Make HtH attacks a little more problematic for untrained mercs
			}			

			// Flugente: if we are using a garotte, alter the attack rating on whether we are used in to this weapon, and whether our target can see us
			if ( HasItemFlag(usInHand, GAROTTE) )
			{
				// using a garotte is pretty hard, we get a malus as default value
				//INT32 garottemodifier = -30;
				INT32 garottemodifier = 0;

				UINT8 skilllevel = NUM_SKILL_TRAITS( pAttacker, COVERT_NT );
				garottemodifier += skilllevel * gSkillTraitValues.sCOMeleeCTHBonus;

				if ( pDefender->bCollapsed )
				{
					garottemodifier += 80;
				}
				// if this guy can see us, get a big malus!
				//else if ( SoldierTo3DLocationLineOfSightTest( pAttacker, pDefender->sGridNo, pDefender->pathing.bLevel, 3, TRUE, CALC_FROM_WANTED_DIR ) )
				//else if ( SoldierToSoldierLineOfSightTest( pDefender, pAttacker, TRUE, CALC_FROM_WANTED_DIR ) )
				else if ( pDefender->aiData.bOppList[pAttacker->ubID] == SEEN_CURRENTLY )
				{
					garottemodifier -= 80;
				}
				else if ( pDefender->aiData.bOppList[pAttacker->ubID] == SEEN_THIS_TURN )
				{
					garottemodifier -= 40;
				}
				else if ( pDefender->aiData.bOppList[pAttacker->ubID] == HEARD_THIS_TURN )
				{
					garottemodifier -= 20;
				}

				// sevenfm: since attacker is always seen, use garotte only to quickly kill collapsed enemy
				/*INT32 garottemodifier = 0;
				if ( pDefender->bCollapsed || gbSeenOpponents[pDefender->ubID][pAttacker->ubID] < SEEN_BEFORE )
				{
					garottemodifier += NUM_SKILL_TRAITS( pAttacker, COVERT_NT ) * gSkillTraitValues.sCOMeleeCTHBonus;
				}*/

				iAttRating += garottemodifier;
			}

			// bare hands - bonus for Martial arts
			if (!pAttacker->usAttackingWeapon && HAS_SKILL_TRAIT( pAttacker, MARTIAL_ARTS_NT ))
			{
				iAttRating += gSkillTraitValues.ubMABonusCtHBareHands * NUM_SKILL_TRAITS( pAttacker, MARTIAL_ARTS_NT );
			}
			// brass knuckles - bonus for Martial Arts (but a little lesser)
			else if (Item[pAttacker->inv[HANDPOS].usItem].brassknuckles && HAS_SKILL_TRAIT( pAttacker, MARTIAL_ARTS_NT ))
			{
				iAttRating += gSkillTraitValues.ubMABonusCtHBrassKnuckles * NUM_SKILL_TRAITS( pAttacker, MARTIAL_ARTS_NT );
			}
			// blunt melee weapons - bonus for Melee
			else if (HAS_SKILL_TRAIT( pAttacker, MELEE_NT ))
			{
				iAttRating += gSkillTraitValues.ubMECtHBluntBonus;
			}
		}
		else // original code
		{
			if (HAS_SKILL_TRAIT( pAttacker, MARTIALARTS_OT ))
			{
				iAttRating += gbSkillTraitBonus[MARTIALARTS_OT] * NUM_SKILL_TRAITS( pAttacker, MARTIALARTS_OT );
			}
			if ( HAS_SKILL_TRAIT( pAttacker, HANDTOHAND_OT ) )
			{
				iAttRating += gbSkillTraitBonus[HANDTOHAND_OT] * NUM_SKILL_TRAITS( pAttacker, HANDTOHAND_OT );
			}
		}
	}
	
	// Added character traits influence
	if ( gGameOptions.fNewTraitSystem && pAttacker->ubProfile != NO_PROFILE )
	{
		// Sociable - better performance in groups
		if ( gMercProfiles[ pAttacker->ubProfile ].bCharacterTrait == CHAR_TRAIT_SOCIABLE )
		{	
			INT8 bNumMercs = CheckMercsNearForCharTraits( pAttacker->ubProfile, CHAR_TRAIT_SOCIABLE );
			if ( bNumMercs > 2 )
				iAttRating += 5;
			else if ( bNumMercs > 0 )
				iAttRating += 2;
		}
		// Loner - better performance when alone
		else if ( gMercProfiles[ pAttacker->ubProfile ].bCharacterTrait == CHAR_TRAIT_LONER )
		{	
			INT8 bNumMercs = CheckMercsNearForCharTraits( pAttacker->ubProfile, CHAR_TRAIT_LONER );
			if ( bNumMercs == 0 )
				iAttRating += 5;
			else if ( bNumMercs <= 1 )
				iAttRating += 2;
		}
		// Show-off - better performance if some babes around to impress
		else if ( gMercProfiles[ pAttacker->ubProfile ].bCharacterTrait == CHAR_TRAIT_SHOWOFF )
		{	
			INT8 bNumMercs = CheckMercsNearForCharTraits( pAttacker->ubProfile, CHAR_TRAIT_SHOWOFF );
			if ( bNumMercs > 1 )
				iAttRating += 5;
			else if ( bNumMercs > 0 )
				iAttRating += 2;
		}
	}		

	// Flugente: backgrounds
	if (ubMode == HTH_MODE_STAB)
	{
		iAttRating = iAttRating * (100 + pAttacker->GetBackgroundValue(BG_PERC_CTH_BLADE)) / 100;
	}
	////////////////////////////////////////////////////////////////////////////////////

	if (iAttRating < 1)
		iAttRating = 1;


	// CALCULATE DEFENDER'S CLOSE COMBAT RATING (0-100)
	if (ubMode == HTH_MODE_STEAL)
	{
		// SANDRO - Enhanced Close Combat System - stealing defence based on dexterity and strength
		if (gGameExternalOptions.fEnhancedCloseCombatSystem)
		{
			iDefRating = ( EffectiveAgility( pDefender, FALSE )) +   // speed & reflexes
			   2 * EffectiveDexterity( pDefender, FALSE ) +  // coordination, accuracy
			   2 * EffectiveStrength(pDefender, FALSE) +
			   //2 * pDefender->stats.bStrength +    // physical strength 
			   //2 * pDefender->bExtraStrength +    // additional strength from power armour
			   (10 * EffectiveExpLevel( pDefender, TRUE ) );  // experience, knowledge
		}
		else
		{
			iDefRating = (EffectiveAgility( pDefender, FALSE )) +   // speed & reflexes
			   EffectiveDexterity( pDefender, FALSE ) +  // coordination, accuracy
			   3 * EffectiveStrength(pDefender, FALSE) +
			   //3 * pDefender->stats.bStrength +    // physical strength (TRIPLED!)
			   //3 * pDefender->bExtraStrength +    // additional strength from power armour
			   (10 * EffectiveExpLevel( pDefender, TRUE ) );  // experience, knowledge
		}
	}
	else
	{
		iDefRating = (3 * EffectiveAgility( pDefender, FALSE ) ) +   // speed & reflexes (TRIPLED!)
		   EffectiveDexterity( pDefender, FALSE ) +  // coordination, accuracy
		   EffectiveStrength(pDefender, FALSE) +
		   //pDefender->stats.bStrength +    // physical strength
		   //pDefender->bExtraStrength +    // additional strength from power armour
	     (10 * EffectiveExpLevel( pDefender, TRUE ) );  // experience, knowledge
	}

	iDefRating /= 6;  // convert from 6-600 to 1-100

	// modify chance to dodge by morale
	iDefRating += GetMoraleModifier( pDefender );

	// modify for fatigue
	iDefRating -= GetSkillCheckPenaltyForFatigue( pDefender, iDefRating );

	// if attacker is being affected by gas
	if ( pDefender->IsGassed() )
		iDefRating -= AIM_PENALTY_GASSED;

	// if defender is being bandaged at the same time, his concentration is off
	if (pDefender->ubServiceCount > 0)
		iDefRating -= AIM_PENALTY_GETTINGAID;

	// if defender is still in shock
	// sevenfm: use effective dexterity
	if (pDefender->aiData.bWoundShock)
		iDefRating -= (pDefender->aiData.bWoundShock * AIM_PENALTY_PER_SHOCK / 10);

	// If defender injured, reduce chance accordingly (by up to 2/3rds)
	if ((iDefRating > 0) && (pDefender->stats.bLife < pDefender->stats.bLifeMax))
	{
		// if bandaged, give 1/2 of the bandaged life points back into equation
		ubBandaged = max(0, pDefender->stats.bLifeMax - pDefender->stats.bLife - pDefender->bBleeding);

		iDefRating -= (2 * iDefRating * (pDefender->stats.bLifeMax - pDefender->stats.bLife + (ubBandaged / 2))) / (3 * pDefender->stats.bLifeMax);
	}

	// If defender tired, reduce chance accordingly (by up to 1/2)
	if ((iDefRating > 0) && (pDefender->bBreath < 100))
		iDefRating -= (iDefRating * (100 - pDefender->bBreath)) / 200;

	if ( usInHand == CREATURE_QUEEN_TENTACLES && pDefender->ubBodyType == LARVAE_MONSTER || pDefender->ubBodyType == INFANT_MONSTER )
	{
		// try to prevent queen from killing the kids, ever!
		iDefRating += 10000;
	}

	if (gAnimControl[ pDefender->usAnimState ].ubEndHeight < ANIM_STAND)
	{
		if (usInHand == CREATURE_QUEEN_TENTACLES)
		{
			if ( gAnimControl[ pDefender->usAnimState ].ubEndHeight == ANIM_PRONE )
			{
				// make it well-nigh impossible to hit someone who is prone!
				iDefRating += 1000;
			}
			else
			{
				iDefRating += BAD_DODGE_POSITION_PENALTY * 2;
			}
		}
		else
		{
			// if defender crouched, reduce chance accordingly (harder to dodge)
			iDefRating -= BAD_DODGE_POSITION_PENALTY;
			// If our target is prone, double the penalty!
			if ( gAnimControl[ pDefender->usAnimState ].ubEndHeight == ANIM_PRONE )
			{
				iDefRating -= BAD_DODGE_POSITION_PENALTY;
			}
		}
	}

	//////////////////////////////////////////////////////////////////////////////////////////////////////
	// SANDRO - old/new traits
	if (ubMode == HTH_MODE_STAB)
	{
		if ( gGameOptions.fNewTraitSystem )
		{
			// sevenfm: only apply CTH penalty if soldier can have skill
			if (pDefender->CanHaveSkill())
			{
				iDefRating += gSkillTraitValues.bModifierDodgeKnifeChance; // Make HtH dodging a little more problematic for untrained mercs
			}			

			// Give bonus to dodge melee blade to MA and/or Melee trait - SANDRO
			// Note that it is no longer dependant on what you have in hands
			if (HAS_SKILL_TRAIT( pDefender, MARTIAL_ARTS_NT ))
			{
				iDefRating += ( gSkillTraitValues.ubMAChanceToDodgeMelee * NUM_SKILL_TRAITS( pDefender, MARTIAL_ARTS_NT ) );
			}
			if (HAS_SKILL_TRAIT( pDefender, MELEE_NT ))
			{
				iDefRating += gSkillTraitValues.ubMEDodgeBladesBonus;

				if (Item[pDefender->inv[HANDPOS].usItem].usItemClass == IC_BLADE)
				{
					// knife-to-knife combat, we are the best around at this
					iDefRating += gSkillTraitValues.ubMECtDBladesOnTopWithBladeInHands;
				}
			}
		}
		else
		{
			if ( HAS_SKILL_TRAIT( pDefender, KNIFING_OT ) )
			{
				if (Item[pDefender->inv[HANDPOS].usItem].usItemClass == IC_BLADE)
				{
					// good with knives, got one, so we're good at parrying
					iDefRating += gbSkillTraitBonus[KNIFING_OT] * NUM_SKILL_TRAITS( pDefender, KNIFING_OT );
				}
				else
				{
					// good with knives, don't have one, but we know a bit about dodging
					iDefRating += ( gbSkillTraitBonus[KNIFING_OT] * NUM_SKILL_TRAITS( pDefender, KNIFING_OT ) ) / 3;
				}
			}
			if (HAS_SKILL_TRAIT( pDefender, MARTIALARTS_OT ))
			{
				// bonus for dodging knives
				iDefRating += ( gbSkillTraitBonus[MARTIALARTS_OT] * NUM_SKILL_TRAITS( pDefender, MARTIALARTS_OT ) )/ 2;
			}
		}
	}
	else
	{	// punch/hand-to-hand/martial arts attack/steal
		if ( gGameOptions.fNewTraitSystem )
		{
			// sevenfm: only apply CTH penalty if soldier can have skill
			if (pDefender->CanHaveSkill())
			{
				iDefRating += gSkillTraitValues.bModifierDodgeHtHChance; // Make HtH dodging a little more problematic for untrained mercs
			}			

			if ( !pAttacker->usAttackingWeapon || Item[pAttacker->inv[HANDPOS].usItem].brassknuckles )
			{
				if (HAS_SKILL_TRAIT( pDefender, MARTIAL_ARTS_NT ))
				{
					// Bonus to dodge to MA trait - SANDRO
					// Note that it no longer depends on whatever having in hands, because before 
					// you would have unlogicaly lesser chance to dodge with a knife in hands than with a gun
					iDefRating += gSkillTraitValues.ubMAChanceToDodgeHtH * NUM_SKILL_TRAITS( pDefender, MARTIAL_ARTS_NT ); // +35% per trait

					if ( !pDefender->inv[HANDPOS].exists() )
					{
						iDefRating += ( gSkillTraitValues.ubMAOnTopCTDHtHBareHanded * NUM_SKILL_TRAITS( pDefender, MARTIAL_ARTS_NT ) );
					}
					else if ( Item[pDefender->inv[HANDPOS].usItem].brassknuckles )
					{
						iDefRating += ( gSkillTraitValues.ubMAOnTopCTDHtHBrassKnuckles * NUM_SKILL_TRAITS( pDefender, MARTIAL_ARTS_NT ) );
					}
				}
			}
			else
			{
				if (HAS_SKILL_TRAIT( pDefender, MARTIAL_ARTS_NT ))
				{
					iDefRating += gSkillTraitValues.ubMAChanceToDodgeMelee * NUM_SKILL_TRAITS( pDefender, MARTIAL_ARTS_NT ); // +35% per trait
				}
				if (HAS_SKILL_TRAIT( pDefender, MELEE_NT ))
				{
					iDefRating += gSkillTraitValues.ubMEDodgeBluntBonus;

					if (Item[pDefender->inv[HANDPOS].usItem].usItemClass == IC_BLADE)
					{
						// bonus, when we have our knife in hands
						iDefRating += gSkillTraitValues.ubMECtDBluntOnTopWithBladeInHands;
					}
				}
			}
		}
		else
		{
			// SANDRO - this is so idiotic, it actually means, that martial artists and HtH 
			// soldiers do not get their dodging bonus if they have a knife in hands, but do
			// have it if having anything else! I just had to change it, for it is a bug more
			// than an intended feature
			if (HAS_SKILL_TRAIT( pDefender, KNIFING_OT ) && Item[pDefender->inv[HANDPOS].usItem].usItemClass == IC_BLADE && ubMode != HTH_MODE_STEAL)
			{
				// with our knife, we get some bonus at defending from HTH attacks
				iDefRating += ( gbSkillTraitBonus[KNIFING_OT] * NUM_SKILL_TRAITS( pDefender, KNIFING_OT ) ) / 2;

			}
			if (HAS_SKILL_TRAIT( pDefender, MARTIALARTS_OT ))
			{
				// now the bonus depends on what we have in hands
				if ( pDefender->inv[HANDPOS].exists() )
				{
					// if we have something in hands, the chance is reduced
					iDefRating += gbSkillTraitBonus[MARTIALARTS_OT] * NUM_SKILL_TRAITS( pDefender, MARTIALARTS_OT )*2/3;
				}
				else
				{
					// else we are unbeatable
					iDefRating += gbSkillTraitBonus[MARTIALARTS_OT] * NUM_SKILL_TRAITS( pDefender, MARTIALARTS_OT );
				}
			}
			if (HAS_SKILL_TRAIT( pDefender, HANDTOHAND_OT ))
			{
				iDefRating += gbSkillTraitBonus[HANDTOHAND_OT] * NUM_SKILL_TRAITS( pDefender, HANDTOHAND_OT );
			}
		}
	}

	// Added character traits influence
	if ( gGameOptions.fNewTraitSystem && pDefender->ubProfile != NO_PROFILE )
	{
		// Sociable - better performance in groups
		if ( gMercProfiles[ pDefender->ubProfile ].bCharacterTrait == CHAR_TRAIT_SOCIABLE )
		{	
			INT8 bNumMercs = CheckMercsNearForCharTraits( pDefender->ubProfile, CHAR_TRAIT_SOCIABLE );
			if ( bNumMercs > 2 )
				iDefRating += 5;
			else if ( bNumMercs > 0 )
				iDefRating += 2;
		}
		// Loner - better performance when alone
		else if ( gMercProfiles[ pDefender->ubProfile ].bCharacterTrait == CHAR_TRAIT_LONER )
		{	
			INT8 bNumMercs = CheckMercsNearForCharTraits( pDefender->ubProfile, CHAR_TRAIT_LONER );
			if ( bNumMercs == 0 )
				iDefRating += 5;
			else if ( bNumMercs <= 1 )
				iDefRating += 2;
		}
		// Show-off - better performance if some babes around to impress
		else if ( gMercProfiles[ pDefender->ubProfile ].bCharacterTrait == CHAR_TRAIT_SHOWOFF )
		{	
			INT8 bNumMercs = CheckMercsNearForCharTraits( pDefender->ubProfile, CHAR_TRAIT_SHOWOFF );
			if ( bNumMercs > 1 )
				iDefRating += 5;
			else if ( bNumMercs > 0 )
				iDefRating += 2;
		}
		else if ( gMercProfiles[ pDefender->ubProfile ].bCharacterTrait == CHAR_TRAIT_DAUNTLESS )
		{
			iDefRating -= 5;
		}
	}
	//////////////////////////////////////////////////////////////////////////////////////////////////////

	// sevenfm: reduce chance if defender is blind
	if (pDefender->IsHumanBodyType() && (pDefender->bBlindedCounter || !SoldierToSoldierLineOfSightTest(pDefender, pAttacker, TRUE, CALC_FROM_ALL_DIRS)))
	{
		iDefRating = iDefRating / 4;
	}

	if (iDefRating < 1)
		iDefRating = 1;

	//NumMessage("CalcChanceToStab - Attacker's Rating = ",iAttRating);
	//NumMessage("CalcChanceToStab - Defender's Rating = ",iDefRating);

	// calculate chance to hit by comparing the 2 opponent's ratings
	// iChance = (100 * iAttRating) / (iAttRating + iDefRating);

	if (ubMode == HTH_MODE_STEAL)
	{
		// make this more extreme so that weak people have a harder time stealing from
		// the stronger
		iChance = 50 * iAttRating / iDefRating;
	}
	else
	{
		// Changed from DG by CJC to give higher chances of hitting with a stab or punch
		// sevenfm: lowered chance for boxers
		if (pAttacker->IsBoxer())
			iChance = 50 + (iAttRating - iDefRating) / 3;
		else
			iChance = 67 + (iAttRating - iDefRating) / 3;

		// SANDRO - Enhanced Close Combat System - chances to hit for punches aimed at body parts
		if (gGameExternalOptions.fEnhancedCloseCombatSystem)
		{
			if( gGameOptions.fNewTraitSystem  && HAS_SKILL_TRAIT( pAttacker, MARTIAL_ARTS_NT ) && 
				((pAttacker->usAnimState == NINJA_SPINKICK) || (pAttacker->aiData.bAimTime >= (gGameExternalOptions.fEnhancedCloseCombatSystem ? gSkillTraitValues.ubModifierForAPsAddedOnAimedPunches : 6))) )
			{
				// spinning kick or focused punch modifier
				iChance += gSkillTraitValues.bMAAimedPunchCtHModifier * NUM_SKILL_TRAITS( pAttacker, MARTIAL_ARTS_NT );
			}

			if (pAttacker->bAimMeleeLocation == AIM_SHOT_HEAD)
			{
				// Harder to hit head (but higher damage there)
				iChance -= 20;
			}
			else if (pAttacker->bAimMeleeLocation == AIM_SHOT_LEGS)
			{
				// easy to hit legs (but low damage there)
				iChance += 15;
			}
		}
		else
		{
			if (pAttacker->bAimMeleeLocation == AIM_SHOT_HEAD)
			{
				// make this harder!
				iChance -= 20;
			}
		}
	}

	////////////////////////////////////////////////////////////////////////////////////
	// SANDRO - Bonus CtH for Militia
	if (pAttacker->ubSoldierClass == SOLDIER_CLASS_GREEN_MILITIA)
		iChance += ((iChance * gGameExternalOptions.sGreenMilitiaCtHBonusPercent) /100);
	else if (pAttacker->ubSoldierClass == SOLDIER_CLASS_REG_MILITIA)
		iChance += ((iChance * gGameExternalOptions.sRegularMilitiaCtHBonusPercent) /100);
	else if (pAttacker->ubSoldierClass == SOLDIER_CLASS_ELITE_MILITIA)
		iChance += ((iChance * gGameExternalOptions.sVeteranMilitiaCtHBonusPercent) /100);
	// bonus for enemy
	else if (pAttacker->ubSoldierClass == SOLDIER_CLASS_ADMINISTRATOR)
		iChance += ((iChance * gGameExternalOptions.sEnemyAdminCtHBonusPercent) /100);
	else if (pAttacker->ubSoldierClass == SOLDIER_CLASS_ARMY)
		iChance += ((iChance * gGameExternalOptions.sEnemyRegularCtHBonusPercent) /100);
	else if (pAttacker->ubSoldierClass == SOLDIER_CLASS_ELITE)
		iChance += ((iChance * gGameExternalOptions.sEnemyEliteCtHBonusPercent) /100);
	//////////////////////////////////////////////////////////////////////////////////////

	// sevenfm: bonus for attacking from the back
	if (ubMode == HTH_MODE_PUNCH &&
		pAttacker->IsBoxer() &&
		pDefender->IsBoxer() &&
		iChance < 100 &&
		!pAttacker->bBlindedCounter &&
		pDefender->AnimEndHeight() > ANIM_PRONE &&
		(AIDirection(pAttacker->sGridNo, pDefender->sGridNo) == pDefender->ubDirection ||
		AIDirection(pAttacker->sGridNo, pDefender->sGridNo) == gOneCDirection[pDefender->ubDirection] ||
		AIDirection(pAttacker->sGridNo, pDefender->sGridNo) == gOneCCDirection[pDefender->ubDirection]))
	{
		iChance += (100 - iChance) / 2;
	}

	// sevenfm: reduce chance if attacker is blind
	if (pAttacker->IsMercBodyType() && (pAttacker->bBlindedCounter || !SoldierToSoldierLineOfSightTest(pAttacker, pDefender, TRUE, CALC_FROM_ALL_DIRS)))
	{
		iChance = iChance / 4;
	}

	// MAKE SURE CHANCE TO HIT IS WITHIN DEFINED LIMITS
	// HEADROCK: I urinate on your Defined Limits! Power Rangers, Externalize!
	// Disclaimer: No offense meant, all in good fun ;)
	iChance = max(iChance, gGameExternalOptions.ubMinimumCTH);
	iChance = min(iChance, gGameExternalOptions.ubMaximumCTH);

	return (iChance);
}

UINT32 CalcChanceToStab(SOLDIERTYPE * pAttacker,SOLDIERTYPE *pDefender, INT16 ubAimTime)
{
	return( CalcChanceHTH( pAttacker, pDefender, ubAimTime, HTH_MODE_STAB ) );
}

UINT32 CalcChanceToPunch(SOLDIERTYPE *pAttacker, SOLDIERTYPE * pDefender, INT16 ubAimTime)
{
	return( CalcChanceHTH( pAttacker, pDefender, ubAimTime, HTH_MODE_PUNCH ) );
}

UINT32 CalcChanceToSteal(SOLDIERTYPE *pAttacker, SOLDIERTYPE * pDefender, INT16 ubAimTime)
{
	return( CalcChanceHTH( pAttacker, pDefender, ubAimTime, HTH_MODE_STEAL ) );
}

void DishoutQueenSwipeDamage( SOLDIERTYPE *pQueenSoldier )
{
	INT8 bValidDishoutDirs[3][3] = { NORTH, NORTHEAST, -1,
																	EAST, SOUTHEAST, -1,
																	SOUTH, -1, -1 };

	UINT32                  cnt, cnt2;
	SOLDIERTYPE							*pSoldier;
	INT8										bDir;
	INT32										iChance;
	INT32										iImpact;
	INT32										iHitBy;

	// Loop through all mercs and make go
	for ( cnt = 0; cnt < guiNumMercSlots; cnt++ )
	{
		pSoldier = MercSlots[ cnt ];

		if (pSoldier != NULL )
		{
			if ( pSoldier->ubID != pQueenSoldier->ubID )
			{
				// ATE: Ok, lets check for some basic things here!				
				if ( pSoldier->stats.bLife >= OKLIFE && !TileIsOutOfBounds(pSoldier->sGridNo) && pSoldier->bActive && pSoldier->bInSector )
				{
					UINT16 usRange = GetModifiedGunRange(CREATURE_QUEEN_TENTACLES);

					// Get Pyth spaces away....
					if ( GetRangeInCellCoordsFromGridNoDiff( pQueenSoldier->sGridNo, pSoldier->sGridNo ) <= usRange )
					{
						// get direction
						bDir = (INT8)GetDirectionToSpot( pSoldier->sGridNo, pQueenSoldier );

						//
						for ( cnt2 = 0; cnt2 < 2; cnt2++ )
						{
							if ( bValidDishoutDirs[ pQueenSoldier->aiData.uiPendingActionData1 ][ cnt2 ] == bDir )
							{
								iChance = CalcChanceToStab( pQueenSoldier, pSoldier, 0 );

								// CC: Look here for chance to hit, damage, etc...
								// May want to not hit if target is prone, etc....
								iHitBy = iChance - (INT32) PreRandom( 100 );
								if ( iHitBy > 0 )
								{
									// Hit!
									iImpact = HTHImpact( pQueenSoldier, pSoldier, iHitBy, TRUE );
									// SANDRO - new merc records - well, crepitus queen's tentackles are brutal, count them as "stabbed"
									if ( pSoldier->ubProfile != NO_PROFILE )
										gMercProfiles[ pSoldier->ubProfile ].records.usTimesWoundedStabbed++;

			 						pSoldier->EVENT_SoldierGotHit( CREATURE_QUEEN_TENTACLES, (INT16) iImpact, (INT16) iImpact, gOppositeDirection[ bDir ], 50, pQueenSoldier->ubID, 0, ANIM_CROUCH, 0, 0 );
								}
							}
						}
					}
				}
			}
		}
	}

	pQueenSoldier->aiData.uiPendingActionData1++;
}
