#ifdef PRECOMPILEDHEADERS
	#include "Strategic All.h"
#else
	#include "Types.h"
	#include "Feature/EnemyReinforcementPolicy/EnemyReinforcementPolicy.h"
	#include "strategicmap.h"			// GetTownIdForSector(), gWorldSectorX/Y
	#include "mapscreen.h"				// BLANK_SECTOR
	#include "PreBattle Interface.h"	// gubEnemyEncounterCode, ENEMY_AMBUSH_CODE
	#include "GameSettings.h"			// gGameExternalOptions, gGameOptions
	#include "Overhead Types.h"			// ENEMY_TEAM
	#include "ai.h"						// TeamHasActiveRadioOperator()
#endif

#include "Feature/EnemyReinforcementPolicy/EnemyReinforcementPolicy.h"

// travnik: сектор является городом, если у него есть имя города на стратегической карте
BOOLEAN EnemyReinforcementPolicy::IsCitySector( INT16 sSectorX, INT16 sSectorY )
{
	return ( GetTownIdForSector( sSectorX, sSectorY ) != BLANK_SECTOR ) ? TRUE : FALSE;
}

// travnik: у вражеской команды есть активный радист, способный вызвать подкрепление.
// Условие совпадает с проверкой в Queen Command.cpp (AddPossiblePendingEnemiesToBattle).
BOOLEAN EnemyReinforcementPolicy::EnemyHasRadioOperator()
{
	return ( gGameExternalOptions.fRadioOperatorReinforcements
		&& gGameOptions.fNewTraitSystem
		&& gGameExternalOptions.fAssignTraitsToEnemy
		&& TeamHasActiveRadioOperator( ENEMY_TEAM ) ) ? TRUE : FALSE;
}

// travnik: единая точка принятия решения о допустимости автоподкрепления противника.
// fImmediateBattleStart == TRUE для "мгновенного" подтягивания отрядов из соседних секторов
// в момент старта боя (стратегическая телепортация / авто-резолв) — вызов радиста в этот
// момент невозможен, поэтому учитывается только признак города.
BOOLEAN EnemyReinforcementPolicy::IsSectorReinforcementAllowed( INT16 sSectorX, INT16 sSectorY, BOOLEAN fImmediateBattleStart )
{
	// travnik: настройка выключена — сохраняем исходное поведение движка
	if ( !gGameExternalOptions.fRestrictEnemyReinforcementToCities )
		return TRUE;

	// travnik: при ночной/лесной засаде автоподкрепление противника не приходит вообще
	if ( gubEnemyEncounterCode == ENEMY_AMBUSH_CODE )
		return FALSE;

	// travnik: в городах автоподкрепление разрешено всегда
	if ( IsCitySector( sSectorX, sSectorY ) )
		return TRUE;

	// travnik: в обычных (диких) секторах подкрепление приходит только по вызову радиста,
	// а при старте боя вызов радиста невозможен — значит запрещено
	if ( fImmediateBattleStart )
		return FALSE;

	return EnemyHasRadioOperator();
}
