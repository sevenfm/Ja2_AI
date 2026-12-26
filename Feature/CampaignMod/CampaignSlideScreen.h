#ifndef __CAMPAIGN_SLIDE_SCREEN_H
#define __CAMPAIGN_SLIDE_SCREEN_H

#include "Types.h"

namespace CampaignMod
{
	typedef void (*SlideFinishCallback)(UINT8 ubExitValue);

	struct SlideConfig
	{
		const char* szStiPath;
		UINT32 uiFrameDelayMs;
		UINT32 uiReturnScreen;
		SlideFinishCallback pfnOnFinish;
		UINT8 ubCallbackExitValue;
		BOOLEAN fLoopFrames;
	};

	// Configure and transition to CAMPAIGN_SLIDE_SCREEN.
	// If szStiPath is missing/invalid, invokes pfnOnFinish (or returns to uiReturnScreen) without crashing.
	BOOLEAN StartSlideScreen(const SlideConfig& cfg);
}

// Legacy C-linkage screen callbacks registered in Screens.cpp (GameScreens[CAMPAIGN_SLIDE_SCREEN]).
UINT32 CampaignSlideScreenInit(void);
UINT32 CampaignSlideScreenHandle(void);
UINT32 CampaignSlideScreenShutdown(void);

#endif
