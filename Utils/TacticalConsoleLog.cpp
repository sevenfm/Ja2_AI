#include "TacticalConsoleLog.h"

#include "GameSettings.h"
#include "sgp_logger.h"

void TacticalConsoleLog::Write(const CHAR16* pStr, const wchar_t* pTag)
{
	if (!gGameExternalOptions.fTacticalConsoleLog || pStr == NULL || pStr[0] == L'\0')
		return;

	static sgp::Logger_ID logId = (sgp::Logger_ID)-1;
	if (logId == (sgp::Logger_ID)-1)
	{
		logId = sgp::Logger::instance().createLogger();
		sgp::Logger::instance().connectFile(logId, L"TacticalConsole.txt", false, sgp::Logger::FLUSH_ON_ENDL);
	}

	SGP_LOG(logId) << L"[" << pTag << L"] " << pStr << sgp::endl;
}
