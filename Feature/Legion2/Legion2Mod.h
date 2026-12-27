#ifndef __LEGION2_MOD_H
#define __LEGION2_MOD_H

#include "Feature/CampaignMod/ICampaignMod.h"

namespace Legion2
{
	// Returns the process-local concrete ICampaignMod instance for Legion 2 v38 (r2275).
	CampaignMod::ICampaignMod* GetCampaignModInstance() noexcept;
}

#endif
