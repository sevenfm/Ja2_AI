#ifndef __CAMPAIGN_MOD_TYPES_H
#define __CAMPAIGN_MOD_TYPES_H

#include "Types.h"

namespace CampaignMod
{
	// Persistent numeric mod IDs written into SAVE_SECTION_CAMPAIGN_MOD.
	// Values are permanent and must never be renumbered.
	enum ModId
	{
		MOD_ID_VANILLA            = 0,
		MOD_ID_LEGION2            = 1,
		MOD_ID_VENGEANCE_RELOADED = 2,
		MOD_ID_RENEGADE_REPUBLIC  = 3,
	};

	// Requested mode from Mod_Settings.ini (CAMPAIGN_MOD = AUTO | VANILLA | LEGION2 | VR | RR).
	enum SelectionMode
	{
		SELECT_AUTO = 0,
		SELECT_VANILLA,
		SELECT_LEGION2,
		SELECT_VENGEANCE_RELOADED,
		SELECT_RENEGADE_REPUBLIC,
	};

	// Item graphic asset category queried via ResolveCustomItemImagePath.
	enum ItemImageKind
	{
		ITEM_IMAGE_MD = 0,
		ITEM_IMAGE_SM,
		ITEM_IMAGE_BIG,
	};

	// Remappable fact slots where total-conversion mods may collide with 1.13 IDs 369-376.
	enum FactSlot
	{
		FACT_SLOT_MOBILE_RESTRICTIONS = 0,
		FACT_SLOT_HELI_DAMAGED_CAN_START_REPAIR,
		FACT_SLOT_HELI_SERIOUSLY_DAMAGED_CAN_START_REPAIR,
		FACT_SLOT_GIVEN_ENOUGH_TO_REPAIR_HELI,
		FACT_SLOT_GIVEN_ENOUGH_TO_SERIOUSLY_REPAIR_HELI,
		FACT_SLOT_HELI_GIVEN_MONEY_CAN_START_REPAIR,
		FACT_SLOT_HELI_CANT_START_REPAIR,
		FACT_SLOT_WALDO_MET,
	};

	// Callback signature matching legacy MSGBOX_CALLBACK (void (*)(UINT8)) without pulling UI headers.
	typedef void (*DialogueMsgBoxCallback)(UINT8);

	// Active asset variant for a character profile (e.g. "_a", "_b", "_new").
	// Drives unified fallback resolution across NPCDATA (.npc/.edt), MERCEDT (.edt),
	// NPC_SPEECH / SPEECH (.ogg/.wav), and FACES (.sti).
	struct ProfileVariant
	{
		const CHAR8* szSuffix;            // nullptr or "" means default (no variant)
		BOOLEAN fAllowBaseSpeechFallback; // TRUE: fall back to base speech when variant clip is missing; FALSE: silence
	};

	// Parse a Mod_Settings.ini CAMPAIGN_MOD string (case-insensitive, trims ASCII whitespace).
	// Unrecognized or null/empty values return SELECT_AUTO.
	SelectionMode ParseSelectionMode(const char* szValue) noexcept;
}

#endif
