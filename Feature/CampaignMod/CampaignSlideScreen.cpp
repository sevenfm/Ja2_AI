#include <cstring>

#include "Feature/CampaignMod/CampaignSlideScreen.h"

#include "english.h"
#include "FileMan.h"
#include "gameloop.h"
#include "input.h"
#include "ScreenIds.h"
#include "Screens.h"
#include "sgp.h"
#include "Timer Control.h"
#include "Utilities.h"
#include "vobject.h"
#include "vsurface.h"
#include "video.h"

namespace
{
	struct ActiveSlideState
	{
		char szStiPath[260];
		UINT32 uiFrameDelayMs;
		UINT32 uiReturnScreen;
		CampaignMod::SlideFinishCallback pfnOnFinish;
		UINT8 ubCallbackExitValue;
		BOOLEAN fLoopFrames;

		BOOLEAN fLoaded;
		UINT32 uiVideoObject;
		UINT16 usFrameCount;
		UINT16 usCurrentFrame;
		UINT32 uiLastUpdateTime;
		BOOLEAN fExitRequested;
		BOOLEAN fWaitMouseRelease;
	};

	ActiveSlideState gSlideState = {};

	void CleanupSlideVideoObject() noexcept
	{
		if (gSlideState.fLoaded)
		{
			DeleteVideoObjectFromIndex(gSlideState.uiVideoObject);
			gSlideState.fLoaded = FALSE;
			gSlideState.uiVideoObject = 0u;
			gSlideState.usFrameCount = 0u;
			gSlideState.usCurrentFrame = 0u;
		}
	}

	UINT32 FinishSlideTransition()
	{
		CleanupSlideVideoObject();

		const CampaignMod::SlideFinishCallback pfn = gSlideState.pfnOnFinish;
		const UINT8 ubExitVal = gSlideState.ubCallbackExitValue;
		const UINT32 uiReturnScreen = (gSlideState.uiReturnScreen < MAX_SCREENS)
			? gSlideState.uiReturnScreen
			: GAME_SCREEN;

		gSlideState.pfnOnFinish = nullptr;
		gSlideState.fExitRequested = FALSE;

		if (pfn != nullptr)
		{
			pfn(ubExitVal);
		}
		return uiReturnScreen;
	}
}

namespace CampaignMod
{
	BOOLEAN StartSlideScreen(const SlideConfig& cfg)
	{
		CleanupSlideVideoObject();
		std::memset(&gSlideState, 0, sizeof(gSlideState));

		if (cfg.szStiPath != nullptr && cfg.szStiPath[0] != '\0')
		{
			std::strncpy(gSlideState.szStiPath, cfg.szStiPath, sizeof(gSlideState.szStiPath) - 1u);
			gSlideState.szStiPath[sizeof(gSlideState.szStiPath) - 1u] = '\0';
		}

		gSlideState.uiFrameDelayMs = (cfg.uiFrameDelayMs > 0u) ? cfg.uiFrameDelayMs : 250u;
		gSlideState.uiReturnScreen = (cfg.uiReturnScreen < MAX_SCREENS) ? cfg.uiReturnScreen : GAME_SCREEN;
		gSlideState.pfnOnFinish = cfg.pfnOnFinish;
		gSlideState.ubCallbackExitValue = cfg.ubCallbackExitValue;
		gSlideState.fLoopFrames = cfg.fLoopFrames;

		if (gSlideState.szStiPath[0] == '\0' || !FileExists(gSlideState.szStiPath))
		{
			// Graceful fallback: never crash if slide asset is missing.
			if (gSlideState.pfnOnFinish != nullptr)
			{
				const SlideFinishCallback pfn = gSlideState.pfnOnFinish;
				const UINT8 ubVal = gSlideState.ubCallbackExitValue;
				gSlideState.pfnOnFinish = nullptr;
				pfn(ubVal);
			}
			return FALSE;
		}

		SetPendingNewScreen(CAMPAIGN_SLIDE_SCREEN);
		return TRUE;
	}
}

UINT32 CampaignSlideScreenInit(void)
{
	return TRUE;
}

UINT32 CampaignSlideScreenHandle(void)
{
	if (!gSlideState.fLoaded)
	{
		if (gSlideState.szStiPath[0] == '\0' || !FileExists(gSlideState.szStiPath))
		{
			return FinishSlideTransition();
		}

		VOBJECT_DESC vDesc = {};
		vDesc.fCreateFlags = VOBJECT_CREATE_FROMFILE;
		FilenameForBPP(gSlideState.szStiPath, vDesc.ImageFile);

		if (!AddVideoObject(&vDesc, &gSlideState.uiVideoObject))
		{
			return FinishSlideTransition();
		}

		HVOBJECT hVObj = nullptr;
		if (!GetVideoObject(&hVObj, gSlideState.uiVideoObject) || hVObj == nullptr ||
			hVObj->usNumberOfObjects == 0u || hVObj->pETRLEObject == nullptr)
		{
			DeleteVideoObjectFromIndex(gSlideState.uiVideoObject);
			gSlideState.uiVideoObject = 0u;
			return FinishSlideTransition();
		}

		gSlideState.fLoaded = TRUE;
		gSlideState.usFrameCount = hVObj->usNumberOfObjects;
		gSlideState.usCurrentFrame = 0u;
		gSlideState.uiLastUpdateTime = GetJA2Clock();
		gSlideState.fExitRequested = FALSE;
		gSlideState.fWaitMouseRelease = (gfLeftButtonState || gfRightButtonState) ? TRUE : FALSE;

		ColorFillVideoSurfaceArea(FRAME_BUFFER, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Get16BPPColor(FROMRGB(0, 0, 0)));
		InvalidateScreen();
	}

	InputAtom inputEvent = {};
	while (DequeueSpecificEvent(&inputEvent, KEY_DOWN | KEY_UP | KEY_REPEAT))
	{
		if (inputEvent.usEvent == KEY_DOWN)
		{
			if (inputEvent.usParam == ESC || inputEvent.usParam == SPACE || inputEvent.usParam == ENTER)
			{
				gSlideState.fExitRequested = TRUE;
			}
		}
	}

	if (gSlideState.fWaitMouseRelease)
	{
		if (!gfLeftButtonState && !gfRightButtonState)
		{
			gSlideState.fWaitMouseRelease = FALSE;
		}
	}
	else if (gfLeftButtonState || gfRightButtonState)
	{
		gSlideState.fExitRequested = TRUE;
	}

	if (gSlideState.fExitRequested)
	{
		return FinishSlideTransition();
	}

	const UINT32 uiNow = GetJA2Clock();
	if (gSlideState.usFrameCount > 1u && (uiNow - gSlideState.uiLastUpdateTime) >= gSlideState.uiFrameDelayMs)
	{
		gSlideState.uiLastUpdateTime = uiNow;
		if (gSlideState.usCurrentFrame + 1u < gSlideState.usFrameCount)
		{
			++gSlideState.usCurrentFrame;
		}
		else if (gSlideState.fLoopFrames)
		{
			gSlideState.usCurrentFrame = 0u;
		}
	}

	HVOBJECT hVObj = nullptr;
	if (GetVideoObject(&hVObj, gSlideState.uiVideoObject) && hVObj != nullptr &&
		hVObj->pETRLEObject != nullptr && gSlideState.usCurrentFrame < hVObj->usNumberOfObjects)
	{
		const ETRLEObject* pFrame = &hVObj->pETRLEObject[gSlideState.usCurrentFrame];
		const INT16 sX = static_cast<INT16>((static_cast<INT32>(SCREEN_WIDTH) - static_cast<INT32>(pFrame->usWidth)) / 2);
		const INT16 sY = static_cast<INT16>((static_cast<INT32>(SCREEN_HEIGHT) - static_cast<INT32>(pFrame->usHeight)) / 2);

		ColorFillVideoSurfaceArea(FRAME_BUFFER, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Get16BPPColor(FROMRGB(0, 0, 0)));
		BltVideoObjectFromIndex(FRAME_BUFFER, gSlideState.uiVideoObject, gSlideState.usCurrentFrame, sX, sY, VO_BLT_SRCTRANSPARENCY, nullptr);
		InvalidateScreen();
	}

	return CAMPAIGN_SLIDE_SCREEN;
}

UINT32 CampaignSlideScreenShutdown(void)
{
	CleanupSlideVideoObject();
	return TRUE;
}
