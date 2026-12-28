#ifndef __LEGION2_TYPES_H
#define __LEGION2_TYPES_H

#include "Types.h"

namespace Legion2
{
	// Fixed savegame / table capacities (kept independent of volatile legacy enum sizes).
	const UINT32 NUM_SECTORS           = 256u;
	const UINT32 MAX_CIV_GROUPS        = 256u;
	const UINT32 MAX_PROFILES          = 255u;
	const UINT32 MAX_ITEMS_TABLE       = 16001u;
	const UINT32 MAX_HISTORY_TEXTS     = 512u;
	const UINT32 MAX_DOOR_GRIDNOS      = 30u;
	const UINT32 MAX_NPC_RECORDS       = 50u;
	const UINT32 MAX_NAME_CHARS        = 30u;
	const UINT32 MAX_NICKNAME_CHARS    = 10u;
	const UINT32 MAX_ITEM_NAME_CHARS   = 80u;
	const UINT32 MAX_ITEM_DESC_CHARS   = 400u;
	const UINT32 MAX_HISTORY_CHARS     = 128u;
	const UINT32 MAX_MSG_CHARS         = 400u;

	const UINT8 GAME_END_DAY_UNLIMITED = 4u;

	// Legion 2 campaign quest IDs (scoped inside namespace Legion2; never pollute global Quests.h).
	enum QuestId
	{
		QUEST_KILL_DEIDRANNA_L2 = 25,
		QUEST_WARTOWNIA         = 26,
		QUEST_SIERZANT          = 27,
	};

	// Remapped 1.13 fact IDs so 1.13 mobile-militia / Waldo heli repair do not collide with Legion 2 facts 369-485
	// while remaining strictly inside gubFact[NUM_FACTS] (NUM_FACTS == 500; Legion 2 uses 369..485, 486..499 are unused).
	enum RemappedFactId
	{
		FACT_L2_MOBILE_RESTRICTIONS_VIEWED              = 430,
		FACT_L2_HELI_DAMAGED_CAN_START_REPAIR           = 490,
		FACT_L2_HELI_SERIOUSLY_DAMAGED_CAN_START_REPAIR = 491,
		FACT_L2_GIVEN_ENOUGH_TO_REPAIR_HELI             = 492,
		FACT_L2_GIVEN_ENOUGH_TO_SERIOUSLY_REPAIR_HELI   = 493,
		FACT_L2_HELI_GIVEN_MONEY_CAN_START_REPAIR       = 494,
		FACT_L2_HELI_CANT_START_REPAIR                  = 495,
		FACT_L2_WALDO_MET                               = 496,
	};

	// Legion 2 campaign fact IDs (369..429, 431..460).
	enum FactId
	{
		FACT_BILLY_DEAD               = 369,
		FACT_WARTOWNIA                = 370,
		FACT_OFICER_AVAILABLE_TO_ARMY = 371,
		FACT_ATAK_I8                  = 372,
		FACT_PACOS_W_SEKTORZ_H13      = 373,
		FACT_SKLEP_W_G12              = 374,
		FACT_ANULUJ_30_DNI            = 375,
		FACT_MARIA_WOLNA              = 376,
		FACT_KARLOS_ZABITY            = 377,
		FACT_CHRIS_ZABITY             = 378,
		FACT_KASA_NA_KONTO            = 379,
		FACT_MARIA_SECTOR             = 380,
		FACT_KONTROLA_SEC_F9          = 381,
		FACT_DARREL_SEC_F8            = 382,
		FACT_DARREL_DEAD_LEGION2      = 383,
		FACT_SPIKE_MONEY_LEGION2      = 384,
		FACT_ILOSC_DNI_DO_KONCA_15    = 385,
		FACT_ILOSC_DNI_DO_KONCA_25    = 386,
		FACT_ILOSC_DNI_DO_KONCA_30    = 387,
		FACT_ILOSC_DNI_DO_KONCA_40    = 388,
		FACT_ILOSC_DNI_STOP           = 389,
		FACT_ROOM_4_L2                = 390,
		FACT_KONTROLA_SEC_D7          = 391,
		FACT_JOEY_KASA                = 392,
		FACT_SPIKE_DEAD_LEGION2       = 393,
		FACT_JOEY_SECTOR_G12          = 394,
		FACT_KONTROLA_SEC_C2          = 395,
		FACT_ILOSC_DNI_DO_KONCA_200   = 396,
		FACT_KONTROLA_SEC_N5          = 397,
		FACT_MARYNARZ_M5_O5           = 398,
		FACT_MARIA_W_G12              = 399,
		FACT_ATAK_W_J15               = 400,
		FACT_GRUPA_29                 = 401,
		FACT_TINA_SECTOR_A15          = 402,
		FACT_ATAK_W_J15_N             = 403,
		FACT_ZLECENIE_JAX             = 404,
		FACT_GRIZZLY_A15              = 405,
		FACT_SPIKE_SECTOR_G12         = 406,
		FACT_TINA_SECTOR_A15_B        = 407,
		FACT_ALEX_WIDZI_GORDON        = 408,
		FACT_MERC_WIDZI_OFICERA       = 409,
		FACT_FLINT_GRIDO              = 410,
		FACT_JAX_DEAD                 = 411,
		FACT_ZLECENIE_FLINT           = 412,
		FACT_FLINT_DEAD               = 413,
		FACT_KLERYK                   = 414,
		FACT_JORDAN_WIDZI_CHRIS       = 415,
		FACT_MAX_AIM                  = 416,
		FACT_ROZMOWA_ALEX             = 417,
		FACT_PROT_WIDZI_CHRIS         = 418,
		FACT_KONTROLA_SEC_O15         = 419,
		FACT_KONTROLA_SEC_P15         = 420,
		FACT_421                      = 421,
		FACT_SIERZANT                 = 422,
		FACT_RAIN_MAN_DEAD            = 423,
		FACT_ASH_DEAD                 = 424,
		FACT_PRAD_B4                  = 425,
		FACT_B4_DONE                  = 426,
		FACT_THOMAS_NOWY              = 427,
		FACT_THOMAS_ZAPLATA           = 428,
		FACT_MARIA_SECTOR_L1          = 433,
		FACT_SPRZEDAJ_MARIE           = 434,
		FACT_MARIA_SPRZEDANA          = 438,
		FACT_PACOS_SPRZEDANY          = 448,
		FACT_PHOTO                    = 472,
		FACT_BEAR                     = 473,
	};

	// Legion 2 history code base (78..169 map to Legion2_History.xml indices 0..91).
	enum HistoryCode
	{
		HISTORY_OFFICER_KILL      = 78,
		HISTORY_SKLEP_AKTYWNY     = 79,
		HISTORY_WARTOWNIA         = 80,
		HISTORY_WARTOWNIA_ZDOBYTA = 81,
		HISTORY_LEGION2_6         = 84,
		HISTORY_LEGION2_45        = 123,
		HISTORY_LEGION2_50        = 128,
		HISTORY_LEGION2_59        = 137,
		HISTORY_LEGION2_LAST      = 169,
	};

	// Key Legion 2 NPC / Quest item IDs.
	enum SpecialId
	{
		PROFILE_CHRIS_DEALER  = 83,
		PROFILE_BILLY         = 143,
		PROFILE_CHRIS         = 144,
		PROFILE_SERGEANT      = 147,
		PROFILE_FACE_SWAP_NPC = 60,

		ITEM_MARIA_PHOTO      = 4503,
		ITEM_MARIA_BEAR       = 4524,
		ITEM_SERGEANT_HEAD    = 4525,
		ITEM_AIM_LAPTOP       = 4526,
		ITEM_FIRST_LUA        = 4501,
		ITEM_LAST_LUA         = 4529,

		EVENT_DAY_LIMIT_END   = 91,
		EVENT_FIRST_LUA       = 86,
		EVENT_LAST_LUA        = 255,
	};

	// Parsed Legion2_Options.ini (both 2014 and r2275 keys; campaign-essential subset enforced).
	struct Legion2Options
	{
		BOOLEAN fLoadItemsLua;
		BOOLEAN fLoadNpcDataLua;
		BOOLEAN fAutoResolve;
		BOOLEAN fCreatureG5B1;
		BOOLEAN fRandomArrivalSector;

		UINT32 uiDefEndDay[5]; // [0..3] = DefEndDay0..3 (15,25,30,40), [4] = 200 (unlimited)
		UINT8 ubDefaultGameEndDay; // 0..3 = timed, 4 = unlimited (default)

		// [Sectors Settings]
		BOOLEAN fTravelRestrictL3;
		BOOLEAN fTravelRestrictM3;
		BOOLEAN fTravelRestrictK3;
		BOOLEAN fTravelRestrictL1;
		BOOLEAN fTravelRestrictJ3;

		// [Laptop Settings] (campaign-essential + physical laptop toggle + UI visibility)
		BOOLEAN fLinkInsurance;
		BOOLEAN fLinkFuneral;
		BOOLEAN fLinkBobby;
		BOOLEAN fBobbySiteAccessed;
		BOOLEAN fAddLaptopItemToHireMerc;
		UINT16 usLaptopItemId;
		BOOLEAN fLaptopItemEnabled;
		BOOLEAN fLaptopButton[6]; // 0=Mail, 1=WWW, 2=Files, 3=Personnel, 4=History, 5=Finances

		// [Other Settings] (campaign-essential subset only)
		UINT8 ubNumPItems;
		UINT8 ubQuestItemGraphicType; // 0 = auto (use ubNumPItems when > 4, else 4); 1..10 = explicit P*ITEMS sheet
		BOOLEAN fRecruitableJohnKulba;
		UINT8 ubDefaultArrivalSectorX;
		UINT8 ubDefaultArrivalSectorY;
		BOOLEAN fAllowReinforcements;
		BOOLEAN fCampaignHistory;
		BOOLEAN fBriefingRoom;

		// [Handle Doors] trigger gridnos (0..24 used)
		INT32 iDoorGridno[MAX_DOOR_GRIDNOS];
	};

	// Refused equipment slot rules from TableData\Profile\aim\prof%03d.ini.
	struct SlotRule
	{
		INT32 iItemA;
		UINT16 usEdtQuoteA;
		INT32 iSlotA;

		INT32 iItemB;
		UINT16 usEdtQuoteB;
		INT32 iSlotB;
	};

	struct MercNameEntry
	{
		INT16 sProfileId;
		CHAR16 szName[MAX_NAME_CHARS];
		CHAR16 szNickName[MAX_NICKNAME_CHARS];
		CHAR16 szAltName[MAX_NAME_CHARS];
		CHAR16 szAltNickName[MAX_NICKNAME_CHARS];
	};

	struct ItemNameEntry
	{
		INT32 iItemIndex;
		CHAR16 szItemName[MAX_ITEM_NAME_CHARS];
		CHAR16 szLongItemName[MAX_ITEM_NAME_CHARS];
		CHAR16 szItemDesc[MAX_ITEM_DESC_CHARS];
		CHAR16 szBRName[MAX_ITEM_NAME_CHARS];
		CHAR16 szBRDesc[MAX_ITEM_DESC_CHARS];
	};

	struct HistoryTextEntry
	{
		CHAR16 szHistory[MAX_HISTORY_CHARS];
		CHAR16 szKomunikat[MAX_MSG_CHARS];
		CHAR16 szInneTeksty[MAX_MSG_CHARS];
	};

	// Persistent Legion 2 state serialized inside SAVE_SECTION_CAMPAIGN_MOD (zero legacy ABI impact).
	struct Legion2SaveState
	{
		UINT8 ubAtakSektor[NUM_SECTORS][MAX_CIV_GROUPS];
		UINT8 ubAltNewSectors[NUM_SECTORS];
		UINT8 ubGameEndDay;
		UINT8 ubLaptopEnabled;
		UINT8 ubLaptopRandomBroken;
		UINT8 ubAltMercNames;
		UINT8 ubHiddenMercNames;
		UINT32 uiEndDayCount; // Independent DNI_KONIEC day count (packed into first 4 bytes of wire ubReserved)
		UINT8 ubReserved[16];
	};

	// Dynamic NPC quote override record populated via Legion2_SetNPCRecordData / Legion2_NPCData/%03d.lua.
	struct NpcQuoteOverride
	{
		BOOLEAN fActive;
		UINT16 fFlags;
		INT16 sRequiredItem;
		INT32 sRequiredGridNo;
		UINT16 usFactMustBeTrue;
		UINT16 usFactMustBeFalse;
		UINT8 ubQuest;
		UINT8 ubFirstDay;
		UINT8 ubLastDay;
		UINT8 ubApproachRequired;
		UINT8 ubOpinionRequired;
		UINT8 ubQuoteNum;
		UINT8 ubNumQuotes;
		UINT8 ubStartQuest;
		UINT8 ubEndQuest;
		UINT8 ubTriggerNPC;
		UINT8 ubTriggerNPCRec;
		UINT16 usSetFactTrue;
		UINT16 usGiftItem;
		INT32 sGoToGridNo;
		INT16 sActionData;
		UINT8 ubApproachData;
	};
}

#endif
