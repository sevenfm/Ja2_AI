/**
 * @file
 * @author travnik
 *
 * @brief	Артиллерийский налёт через захваченную базу ПВО (см. ArtillerySAM.h)
 */

#include "builddefines.h"
#include <stdio.h>
#include <string.h>
#include "wcheck.h"
#include "types.h"
#include "ArtillerySAM.h"
#include "Soldier Control.h"
#include "Overhead.h"
#include "strategicmap.h"
#include "Campaign Types.h"
#include "GameSettings.h"
#include "Game Clock.h"
#include "Map Screen Interface Map.h"
#include "Queen Command.h"
#include "Explosion Control.h"
#include "Items.h"
#include "Item Types.h"
#include "World Items.h"
#include "Handle Items.h"
#include "Text.h"
#include "Message.h"
#include "Sound Control.h"
#include "finances.h"
#include "LaptopSave.h"
#include "CampaignStats.h"	// travnik: INCIDENT_ARTILLERY_* flags
#include "Campaign.h"
#include "Map Information.h"	// travnik: gMapInformation for launch gridno
#include "physics.h"
#include "Weapons.h"
#include "Random.h"
#include "Debug.h"
#include "Map Screen Helicopter.h"
#include "isometric utils.h"
#include "strategic.h"
#include "Strategic Movement.h"

// travnik: таблица зон поражения ПВО (extern отсутствует в заголовках, определена в strategicmap.cpp)
extern UINT8 ubSAMControlledSectors[ MAP_WORLD_Y ][ MAP_WORLD_X ];

// travnik: SAM-сайты нумеруются с 1 в ubSAMControlledSectors и таблицах gpSamSectorX/Y
#define SAM_ARTILLERY_MIN_ID		1

BOOLEAN SAMArtillery::IsEnabled()
{
	// travnik: мастер-выключатель - общий флаг артиллерии и отдельный флаг для SAM-налётов
	return gSkillTraitValues.fROAllowArtillery && gSkillTraitValues.fROSAMArtillery;
}

BOOLEAN SAMArtillery::IsSAMSiteControlledByTeam( INT8 ubSamId, UINT8 bTeam )
{
	// travnik: корректность индекса
	if ( ubSamId < SAM_ARTILLERY_MIN_ID || ubSamId > NUMBER_OF_SAMS )
		return FALSE;

	INT16 sSamX = gpSamSectorX[ubSamId - 1];
	INT16 sSamY = gpSamSectorY[ubSamId - 1];
	// sevenfm_AI: guard against sparse SamSites.xml entries with (0,0) coordinates
	if ( sSamX < 1 || sSamX > 16 || sSamY < 1 || sSamY > 16 )
		return FALSE;

	StrategicMapElement* pSAMStrategicMap = &(StrategicMap[CALCULATE_STRATEGIC_INDEX(sSamX, sSamY)]);

	// travnik: база должна быть под контролем заказчика налёта
	// (игрок или противник; ополчение налёты ПВО не заказывает)
	if ( bTeam == ENEMY_TEAM )
		return pSAMStrategicMap->fEnemyControlled;

	if ( bTeam == OUR_TEAM )
		return !pSAMStrategicMap->fEnemyControlled;

	return FALSE;
}

BOOLEAN SAMArtillery::IsSAMSiteOperationalForTeam( INT8 ubSamId, UINT8 bTeam )
{
	// travnik: корректность индекса
	if ( ubSamId < SAM_ARTILLERY_MIN_ID || ubSamId > NUMBER_OF_SAMS )
		return FALSE;

	// travnik: база должна быть под контролем заказчика налёта
	if ( !IsSAMSiteControlledByTeam( ubSamId, bTeam ) )
		return FALSE;

	INT16 sSamX = gpSamSectorX[ubSamId - 1];
	INT16 sSamY = gpSamSectorY[ubSamId - 1];
	// sevenfm_AI: guard against sparse SamSites.xml entries with (0,0) coordinates
	if ( sSamX < 1 || sSamX > 16 || sSamY < 1 || sSamY > 16 )
		return FALSE;

	StrategicMapElement* pSAMStrategicMap = &(StrategicMap[CALCULATE_STRATEGIC_INDEX(sSamX, sSamY)]);

	// travnik: компьютер (центр управления) не должен быть взорван/повреждён
	if ( pSAMStrategicMap->bSAMCondition < MIN_CONDITION_FOR_SAM_SITE_TO_WORK )
		return FALSE;

	// sevenfm_AI: SAM site cannot fire artillery while opposing forces are present in its sector
	if ( bTeam == OUR_TEAM )
	{
		if ( NumEnemiesInAnySector( sSamX, sSamY, 0 ) > 0 )
			return FALSE;
	}
	else if ( bTeam == ENEMY_TEAM )
	{
		if ( PlayerMercsInSector( (UINT8)sSamX, (UINT8)sSamY, 0 ) > 0 || GetNumberOfMilitiaInSector( sSamX, sSamY, 0 ) > 0 )
			return FALSE;
	}

	return TRUE;
}

BOOLEAN SAMArtillery::IsSectorInSAMRange( INT8 ubSamId, INT16 sX, INT16 sY )
{
	// travnik: корректность индекса и координат
	if ( ubSamId < SAM_ARTILLERY_MIN_ID || ubSamId > NUMBER_OF_SAMS )
		return FALSE;

	if ( sX < 1 || sX > 16 || sY < 1 || sY > 16 )
		return FALSE;

	// travnik: именно эта база ПВО должна контролировать сектор
	return ubSAMControlledSectors[sY][sX] == ubSamId;
}

INT8 SAMArtillery::FindOperationalSAMIdForTeamAtSector( UINT8 bTeam, INT16 sX, INT16 sY )
{
	// sevenfm_AI: use UINT8 loop counter matching NUMBER_OF_SAMS
	for ( UINT8 ubSamId = SAM_ARTILLERY_MIN_ID; ubSamId <= NUMBER_OF_SAMS; ++ubSamId )
	{
		if ( IsSAMSiteOperationalForTeam((INT8)ubSamId, bTeam) && IsSectorInSAMRange((INT8)ubSamId, sX, sY) )
			return (INT8)ubSamId;
	}

	return 0;
}

// sevenfm_AI: check artillery cooldown on the firing SAM site sector
BOOLEAN SAMArtillery::IsSAMSiteOnCooldown( INT8 ubSamId )
{
	if ( ubSamId < SAM_ARTILLERY_MIN_ID || ubSamId > NUMBER_OF_SAMS )
		return TRUE;

	INT16 sSamX = gpSamSectorX[ubSamId - 1];
	INT16 sSamY = gpSamSectorY[ubSamId - 1];
	if ( sSamX < 1 || sSamX > 16 || sSamY < 1 || sSamY > 16 )
		return TRUE;

	const SECTORINFO* pSamSector = &SectorInfo[ SECTOR( sSamX, sSamY ) ];
	return GetWorldTotalMin() < pSamSector->uiTimeAIArtillerywasOrdered + gSkillTraitValues.bVOArtillerySectorFrequency;
}

BOOLEAN SAMArtillery::CanTeamOrderSAMArtilleryStrike( INT16 sRadioX, INT16 sRadioY, UINT8 bTeam, const SOLDIERTYPE* pSoldier )
{
	if ( !IsEnabled() )
		return FALSE;

	// travnik: налёты только на поверхности
	if ( gbWorldSectorZ > 0 )
		return FALSE;

	// travnik: ополчение не заказывает налёты ПВО - только игрок и ИИ противника
	if ( bTeam == MILITIA_TEAM )
		return FALSE;

	// sevenfm_AI: validate configured shell exists for all teams (including ENEMY_TEAM) to prevent AI turn-waste loops
	if ( gSkillTraitValues.ubVOSAMArtilleryAmmoType >= ARTILLERY_AMMO_MAX )
		return FALSE;

	UINT16 usShellItem = GetShellItem();
	if ( usShellItem == 0 || !ItemIsMortarShell( usShellItem ) )
		return FALSE;

	// travnik: игрок не может заказать налёт, если прогресс не достигнут или на счету не хватает денег
	if ( bTeam == OUR_TEAM )
	{
		if ( !IsSAMArtilleryProgressReached() )
			return FALSE;

		UINT32 uiCost = GetSAMArtilleryCost();
		if ( uiCost > 0 && LaptopSaveInfo.iCurrentBalance < (INT32)uiCost )
			return FALSE;
	}

	// travnik: без сигнального снаряда налёт не состоится
	if ( !IsSignalShellAvailable() )
		return FALSE;

	INT8 ubSamId = FindOperationalSAMIdForTeamAtSector( bTeam, sRadioX, sRadioY );
	if ( ubSamId <= 0 )
		return FALSE;

	// sevenfm_AI: track artillery cooldown on the firing SAM site sector rather than the target combat sector
	if ( IsSAMSiteOnCooldown( ubSamId ) )
		return FALSE;

	// travnik: индивидуальный кулдаун радиста (только для AI) - как в CanAnyArtilleryStrikeBeOrdered
	if ( pSoldier != NULL && bTeam != OUR_TEAM && pSoldier->usSkillCounter[SOLDIER_COUNTER_RADIO_ARTILLERY] )
		return FALSE;

	return TRUE;
}

UINT32 SAMArtillery::GetSAMArtilleryCost()
{
	// travnik: базовая цена, масштабируемая прогрессом игры, как у ополченческого артналёта
	INT64 llPercent = 100 + (INT64)gSkillTraitValues.sVOSAMArtilleryCostProgress * HighestPlayerProgressPercentage() / 100;
	if ( llPercent < 0 )
		llPercent = 0;

	return (UINT32)( (INT64)gSkillTraitValues.usVOSAMArtilleryCost * llPercent / 100 );
}

BOOLEAN SAMArtillery::IsSAMArtilleryProgressReached()
{
	return HighestPlayerProgressPercentage() >= gSkillTraitValues.ubVOSAMArtilleryMinProgress;
}

BOOLEAN SAMArtillery::IsSAMArtilleryAmmoAvailable()
{
	// travnik: тип боеприпаса должен быть разрешён настройкой, прогресс достигнут и снаряд должен существовать
	if ( gSkillTraitValues.ubVOSAMArtilleryAmmoType >= ARTILLERY_AMMO_MAX )
		return FALSE;
	if ( !IsSAMArtilleryProgressReached() )
		return FALSE;

	UINT16 usItem = GetShellItem();

	return usItem != 0 && ItemIsMortarShell( usItem );
}

// sevenfm_AI: single cached lookup for signal shell item used by both availability checks and strike execution
UINT16 SAMArtillery::GetSignalShellItem()
{
	static INT8 sSignalShellChecked = 0;
	static UINT16 usCachedSignalShell = 0;
	if ( !sSignalShellChecked )
	{
		UINT16 usSignalShellIndex = 1700;
		if ( HasItemFlag( usSignalShellIndex, SIGNAL_SHELL ) || GetFirstItemWithFlag( &usSignalShellIndex, SIGNAL_SHELL ) )
			usCachedSignalShell = usSignalShellIndex;
		sSignalShellChecked = 1;
	}

	return usCachedSignalShell;
}

BOOLEAN SAMArtillery::IsSignalShellAvailable()
{
	return GetSignalShellItem() != 0;
}

UINT16 SAMArtillery::GetShellItem()
{
	UINT16 usItem = GetMortarShellOfType( GetArtilleryAmmoExplosiveType( gSkillTraitValues.ubVOSAMArtilleryAmmoType ) );

	// travnik: HE может откатиться на стандартный миномётный снаряд
	if ( usItem == 0 && gSkillTraitValues.ubVOSAMArtilleryAmmoType == ARTILLERY_AMMO_HE )
		usItem = MORTAR_SHELL;

	return usItem;
}

void SAMArtillery::GetStrikeParams( INT16* psNumMortars, INT16* psNumWaves )
{
	if ( psNumMortars )
		*psNumMortars = (INT16)max( 1, min( 4, (INT32)gSkillTraitValues.ubVOSAMArtilleryMortars ) );

	if ( psNumWaves )
		*psNumWaves = (INT16)max( 1, (INT32)gSkillTraitValues.usVOSAMArtilleryWaves );
}

void SAMArtillery::SetShellCountFlags( OBJECTTYPE* pShellObj, INT16 sNumMortars )
{
	if ( !pShellObj )
		return;

	// travnik: число миномётов кодируется флагами ARTILLERY_STRIKE_COUNT_* (1, 2, 4)
	switch ( max(1, min(4, sNumMortars)) )
	{
	case 1:
		(*pShellObj)[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_1;
		break;

	case 2:
		(*pShellObj)[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_2;
		break;

	case 3:
		(*pShellObj)[0]->data.ubWireNetworkFlag = (ARTILLERY_STRIKE_COUNT_1 | ARTILLERY_STRIKE_COUNT_2);
		break;

	case 4:
	default:
		(*pShellObj)[0]->data.ubWireNetworkFlag = ARTILLERY_STRIKE_COUNT_4;
		break;
	}
}

BOOLEAN SAMArtillery::VerifyCost( UINT8 bTeam )
{
	// travnik: деньги платит только игрок; ИИ противника налёты бесплатны
	if ( bTeam != OUR_TEAM )
		return TRUE;

	// travnik: тип боеприпаса/прогресс/наличие снаряда
	if ( !IsSAMArtilleryAmmoAvailable() )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ARTILLERY_AMMO_UNAVAILABLE ] );
		return FALSE;
	}

	UINT32 uiCost = GetSAMArtilleryCost();

	if ( uiCost > 0 && LaptopSaveInfo.iCurrentBalance < (INT32)uiCost )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, New113Message[ MSG113_ARTILLERY_NOT_ENOUGH_MONEY ] );
		return FALSE;
	}

	return TRUE;
}

void SAMArtillery::ChargeCost( UINT8 bTeam )
{
	// travnik: деньги платит только игрок; ИИ противника налёты бесплатны
	if ( bTeam != OUR_TEAM )
		return;

	UINT32 uiCost = GetSAMArtilleryCost();

	// travnik: списание непосредственно перед исполнением
	if ( uiCost > 0 )
		AddTransactionToPlayersBook( FACILITY_OPERATIONS, 0, GetWorldTotalMin(), -(INT32)uiCost );
}

INT32 SAMArtillery::GetLaunchGridNoTowardsSAM( const SOLDIERTYPE* pSoldier, INT8 ubSamId )
{
	if ( !pSoldier || ubSamId < SAM_ARTILLERY_MIN_ID || ubSamId > NUMBER_OF_SAMS )
		return NOWHERE;

	// travnik: снаряды прилетают от края карты со стороны базы ПВО
	INT16 sSamX = gpSamSectorX[ubSamId - 1];
	INT16 sSamY = gpSamSectorY[ubSamId - 1];
	// sevenfm_AI: guard against sparse SamSites.xml entries with invalid coordinates
	if ( sSamX < 1 || sSamX > 16 || sSamY < 1 || sSamY > 16 )
		return NOWHERE;

	INT32 sStartingGridNo = gMapInformation.sNorthGridNo;

	if ( sSamY < pSoldier->sSectorY )
		sStartingGridNo = gMapInformation.sNorthGridNo;
	else if ( sSamY > pSoldier->sSectorY )
		sStartingGridNo = gMapInformation.sSouthGridNo;
	else if ( sSamX < pSoldier->sSectorX )
		sStartingGridNo = gMapInformation.sWestGridNo;
	else if ( sSamX > pSoldier->sSectorX )
		sStartingGridNo = gMapInformation.sEastGridNo;

	if ( sStartingGridNo == -1 )
		sStartingGridNo = gMapInformation.sCenterGridNo;

	return sStartingGridNo;
}
