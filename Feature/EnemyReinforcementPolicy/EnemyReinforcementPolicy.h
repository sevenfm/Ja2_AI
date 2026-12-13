#ifndef _ENEMY_REINFORCEMENT_POLICY_H_
#define _ENEMY_REINFORCEMENT_POLICY_H_

#include "Types.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
//
//	Enemy Reinforcement Policy (travnik)
//
//	Единая точка принятия решения о том, разрешено ли автоподкрепление ПРОТИВНИКА
//	из соседних секторов в текущий сектор боя.
//
//	Правило (настраивается Ja2_Options.ini, RESTRICT_ENEMY_REINFORCEMENT_TO_CITIES):
//	 - в момент старта боя отряды из соседних секторов НЕ подтягиваются в обычные
//	   (дикие) секторы — только в города;
//	 - во время боя подкрепление в обычный сектор может прийти ТОЛЬКО по вызову
//	   вражеского радиста (RADIO_OPERATOR_REINFORCEMENTS + навыки + активный радист);
//	 - во время ночной/лесной засады автоподкрепление противника не приходит вообще.
//
//	Интеграция: только компактные точки вызова в legacy-файлах
//	(Queen Command.cpp, Reinforcement.cpp, Auto Resolve.cpp).
//
////////////////////////////////////////////////////////////////////////////////////////////////////
class EnemyReinforcementPolicy
{
public:
	// travnik: разрешено ли автоподкрепление противника в сектор (sSectorX, sSectorY).
	// fImmediateBattleStart == TRUE для "мгновенного" подтягивания отрядов из соседних
	// секторов в момент старта боя (в этом случае вызов радиста не учитывается, т.к.
	// это не тактическое действие).
	static BOOLEAN IsSectorReinforcementAllowed( INT16 sSectorX, INT16 sSectorY, BOOLEAN fImmediateBattleStart );

private:
	// travnik: сектор является городом (есть имя города на стратегической карте).
	static BOOLEAN IsCitySector( INT16 sSectorX, INT16 sSectorY );

	// travnik: у вражеской команды есть активный радист (условие "подкрепление по вызову радиста").
	static BOOLEAN EnemyHasRadioOperator();
};

#endif // _ENEMY_REINFORCEMENT_POLICY_H_
