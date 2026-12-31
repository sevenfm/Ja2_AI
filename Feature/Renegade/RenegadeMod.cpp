#include "Feature/Renegade/RenegadeMod.h"
#include "Feature/CampaignMod/ICampaignMod.h"

namespace Renegade
{
	namespace
	{
		// Renegade Republic campaign identity.
		// All custom quest items, merges, dealer stock, Thermal Vision Scope attachments,
		// native-item discovery, map placeholders, and NPC item match groups are data-driven
		// via TableData\ModItems.xml (+ localized overlays) and scripts\ModInitItems.lua.
		class RenegadeMod final : public CampaignMod::ICampaignMod
		{
		public:
			CampaignMod::ModId GetModId() const noexcept override
			{
				return CampaignMod::MOD_ID_RENEGADE_REPUBLIC;
			}

			const char* GetModName() const noexcept override
			{
				return "Renegade Republic";
			}
		};

		RenegadeMod gRenegadeMod;
	}

	CampaignMod::ICampaignMod* GetCampaignModInstance() noexcept
	{
		return &gRenegadeMod;
	}
}
