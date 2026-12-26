#include "Feature/SquadLoadout/SquadLoadoutTypes.h"

// travnik: name <-> enum mapping for the SquadLoadout.xml parser. Names are
// matched case-insensitively (the caller lowercases them).
namespace SquadLoadoutData
{
	Config::Config()
	{
		// travnik: built-in defaults. Every slot except the backpack is scanned;
		// ammo/grenades/medkits/camo are refilled; weapon reload and both quality
		// upgrades are on.
		for (INT32 i = 0; i < SLOT_CATEGORY_COUNT; ++i)
			slotEnabled[i] = TRUE;

		slotEnabled[SLOT_CATEGORY_BPACK] = FALSE;

		for (INT32 i = 0; i < ITEM_CATEGORY_COUNT; ++i)
			itemEnabled[i] = TRUE;

		for (INT32 i = 0; i < WEAPON_OPTION_COUNT; ++i)
			weaponOptionEnabled[i] = TRUE;
	}

	INT32 SlotCategoryFromName(const std::string& name)
	{
		if (name == "handpos" || name == "hand")			return SLOT_CATEGORY_HAND;
		if (name == "secondhandpos" || name == "secondhand")return SLOT_CATEGORY_SECOND_HAND;
		if (name == "vestpock" || name == "vestpocket")		return SLOT_CATEGORY_VESTPOCK;
		if (name == "lthighpock" || name == "lthigh")		return SLOT_CATEGORY_LTHIGH;
		if (name == "rthighpock" || name == "rthigh")		return SLOT_CATEGORY_RTHIGH;
		if (name == "cpackpock" || name == "cpack")			return SLOT_CATEGORY_CPACK;
		if (name == "bpackpock" || name == "bpack" || name == "backpack") return SLOT_CATEGORY_BPACK;
		if (name == "bigpock" || name == "bigpocket")		return SLOT_CATEGORY_BIGPOCK;
		if (name == "medpock" || name == "medpocket")		return SLOT_CATEGORY_MEDPOCK;
		if (name == "smallpock" || name == "smallpocket")	return SLOT_CATEGORY_SMALLPOCK;

		return -1;
	}

	INT32 ItemCategoryFromName(const std::string& name)
	{
		if (name == "ammo")		return ITEM_CATEGORY_AMMO;
		if (name == "grenade")	return ITEM_CATEGORY_GRENADE;
		if (name == "medkit")	return ITEM_CATEGORY_MEDKIT;
		if (name == "camo")		return ITEM_CATEGORY_CAMO;

		return -1;
	}

	INT32 WeaponOptionFromName(const std::string& name)
	{
		if (name == "reload")				return WEAPON_OPTION_RELOAD;
		if (name == "upgrade_status")		return WEAPON_OPTION_UPGRADE_STATUS;
		if (name == "upgrade_attachments")	return WEAPON_OPTION_UPGRADE_ATTACHMENTS;

		return -1;
	}
}
