#ifndef __FEATURE_REINFORCEMENT_HUD_H__
#define __FEATURE_REINFORCEMENT_HUD_H__

#include "Types.h"

namespace Reinforcements
{
	namespace Hud
	{
		// Loads arrow VObjects for tactical reinforcement indicators (gracefully degrades if missing).
		void Init();

		// Releases arrow VObjects and resets cached HUD state.
		void Shutdown();

		// Draws eligible Enemy (top-left) and Militia (top-right) reinforcement strips directly onto
		// gTopMessage.uiSurface when side margins fit; clears margins first to prevent ghosting.
		void RenderOnTopBarSurface(UINT32 uiSurface);

		// Compares current reinforcement HUD state against the last top-bar render; redraws margins
		// on uiSurface and returns TRUE if gfTopMessageDirty should be set.
		BOOLEAN SyncTopBarDirtyState(UINT32 uiSurface);

		// Renders any active reinforcement HUD side that is not currently shown inside the top bar
		// (Real-Time combat, narrow 800x600/1024x768 resolutions, SMALL_SIZE_PB = TRUE, or wide Mode 3).
		void RenderViewportOverlay();
	}
}

#endif
