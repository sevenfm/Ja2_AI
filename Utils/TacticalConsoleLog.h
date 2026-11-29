#ifndef __TACTICAL_CONSOLE_LOG_H
#define __TACTICAL_CONSOLE_LOG_H

#include "types.h"

// travnik: Optional TacticalConsole.txt mirror for in-game console messages.
class TacticalConsoleLog
{
public:
	static void Write(const CHAR16* pStr, const wchar_t* pTag);
};

#endif
