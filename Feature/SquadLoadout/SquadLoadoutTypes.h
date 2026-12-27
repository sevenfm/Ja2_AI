#ifndef __SQUAD_LOADOUT_TYPES_H
#define __SQUAD_LOADOUT_TYPES_H

#include "types.h"

#include <string>

// travnik: Auto-Restock + Camouflage feature.
// Configuration is split in two parts:
//   * Ja2_Options.ini  -> runtime switches (enable flag, hotkey).
//   * TableData\SquadLoadout\SquadLoadout.xml -> scan slots, refilled item
//     categories and weapon maintenance options.
// If the XML is missing the module falls back to the built-in defaults below.
namespace SquadLoadoutData
{
	// travnik: inventory slot categories the XML may list in <SLOTS>.
	// A category expands to one or more concrete INVENTORY_SLOT indices.
	// The LBE categories (VESTPOCK..BPACK) select the actual pockets of the
	// load-bearing carrier via GetLBESlots() - VESTPOCKPOS..BPACKPOCKPOS are the
	// carrier slots themselves (they hold the IC_LBEGEAR item), not pockets.
	enum ESlotCategory
	{
		SLOT_CATEGORY_HAND = 0,
		SLOT_CATEGORY_SECOND_HAND,
		SLOT_CATEGORY_VESTPOCK,
		SLOT_CATEGORY_LTHIGH,
		SLOT_CATEGORY_RTHIGH,
		SLOT_CATEGORY_CPACK,
		SLOT_CATEGORY_BPACK,

		SLOT_CATEGORY_COUNT
	};

	// travnik: item categories the XML may list in <ITEMS>. These are the items
	// that get refilled into empty pockets of a scanned slot.
	enum EItemCategory
	{
		ITEM_CATEGORY_AMMO = 0,
		ITEM_CATEGORY_GRENADE,
		ITEM_CATEGORY_MEDKIT,
		ITEM_CATEGORY_CAMO,

		ITEM_CATEGORY_COUNT
	};

	// travnik: weapon maintenance options from <WEAPONS>.
	enum EWeaponOption
	{
		WEAPON_OPTION_RELOAD = 0,
		WEAPON_OPTION_UPGRADE_STATUS,
		WEAPON_OPTION_UPGRADE_ATTACHMENTS,

		WEAPON_OPTION_COUNT
	};

	// travnik: the parsed configuration. Every entry defaults to enabled; the
	// XML can disable individual entries via enabled="false".
	struct Config
	{
		Config();

		// travnik: slot category -> enabled.
		BOOLEAN slotEnabled[SLOT_CATEGORY_COUNT];
		// travnik: item category -> enabled.
		BOOLEAN itemEnabled[ITEM_CATEGORY_COUNT];
		// travnik: weapon option -> enabled.
		BOOLEAN weaponOptionEnabled[WEAPON_OPTION_COUNT];
	};

	// travnik: maps an XML slot category name to its enum value; returns -1 when unknown.
	INT32 SlotCategoryFromName(const std::string& name);

	// travnik: maps an XML item category name to its enum value; returns -1 when unknown.
	INT32 ItemCategoryFromName(const std::string& name);

	// travnik: maps an XML weapon option name to its enum value; returns -1 when unknown.
	INT32 WeaponOptionFromName(const std::string& name);
}

#endif
