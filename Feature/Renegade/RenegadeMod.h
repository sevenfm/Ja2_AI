#ifndef __RENEGADE_MOD_H
#define __RENEGADE_MOD_H

namespace CampaignMod
{
	class ICampaignMod;
}

namespace Renegade
{
	CampaignMod::ICampaignMod* GetCampaignModInstance() noexcept;
}

#endif
