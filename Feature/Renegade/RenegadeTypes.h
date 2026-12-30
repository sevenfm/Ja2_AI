#ifndef __RENEGADE_TYPES_H
#define __RENEGADE_TYPES_H

#include <cctype>
#include <cstddef>
#include <cwctype>

#include "Types.h"

namespace Renegade
{
	// Permanent Renegade Republic custom & repurposed quest item IDs.
	// Placed well above all modern item packs (1.13=1709, IoV=3109, SDO=6966, AFS=7340, BRAINMOD=8600)
	// and comfortably inside signed INT16 (<= 32767) and MAXITEMS (16001).
	enum QuestItemId : UINT16
	{
		ITEM_FIRST_QUEST         = 15000u,
		ITEM_WOODEN_CHEST        = 15000u, // RR 194 (Dante quest, merges w/ knife -> Claim Deed)
		ITEM_COOLING_BOX         = 15001u, // RR 195 (Doc / Mike / Agent 47 quest)
		ITEM_RAW_DIAMOND         = 15002u, // RR 236 (Loot, Svetja 085, Franz buys)
		ITEM_RAW_OIL             = 15003u, // RR 237 (Loot, Franz buys)
		ITEM_WARLORD_PASSPORT    = 15004u, // RR 285 (Kamal 108 quest)
		ITEM_NEWS_ARTICLE        = 15005u, // RR 286 (Don 129 quest)
		ITEM_SECRET_DOCUMENTS    = 15006u, // RR 287 (Mr. Wong 119, knife -> Doc5, code+laptop -> Uncr. Docs)
		ITEM_STAGE_LIGHT         = 15007u, // RR 292 (Mac 117 reward)
		ITEM_INFO_1              = 15008u, // RR 843 (Bartenders sell, + Laptop -> Document1)
		ITEM_INFO_2              = 15009u, // RR 844 (Bartenders sell, + Laptop -> Document2)
		ITEM_INFO_3              = 15010u, // RR 845 (Bartenders sell, + Laptop -> Document3)
		ITEM_INFO_4              = 15011u, // RR 846 (Bartenders/world, + Laptop -> Document4)
		ITEM_DOCUMENT_1          = 15012u, // RR 847 (Decrypted intel 1)
		ITEM_DOCUMENT_2          = 15013u, // RR 848 (Decrypted intel 2)
		ITEM_DOCUMENT_3          = 15014u, // RR 849 (Decrypted intel 3)
		ITEM_DOCUMENT_4          = 15015u, // RR 850 (Decrypted intel 4)
		ITEM_DOCUMENT_5          = 15016u, // RR 854 (Top Secret Memo: Knife + Secret Documents)
		ITEM_CLAIM_DEED          = 15017u, // RR 897 (Drilling Claim Deed: Knife + Wooden Chest)
		ITEM_DECRYPTION_CODE     = 15018u, // RR 1092 (Ornald quest: + Secret Documents -> Prepared Docs)
		ITEM_UNCRYPTED_DOCUMENTS = 15019u, // RR 1093 (Ornald 137 required item)
		ITEM_VODKA               = 15020u, // RR 1094 (Svetja 085, bartenders, + Rag -> Molotov)
		ITEM_THERMAL_VISION      = 15021u, // RR 1000 (Agent 47 116 quest, attachable Thermal Vision Scope)
		ITEM_PREPARED_DOCUMENTS  = 15022u, // Intermediate step: Secret Documents + Decryption Code (+ Laptop -> Uncr. Docs)
		ITEM_LAST_GENERATED      = 15022u,

		// Map / NPC placeholder IDs resolved dynamically to the active item mod's native IDs.
		ITEM_PLACEHOLDER_LAPTOP    = 15030u, // RR 1021 -> native Laptop (fallback: generated here)
		ITEM_PLACEHOLDER_RAG       = 15031u, // RR 1022 -> native Rag (fallback: generated here)
		ITEM_PLACEHOLDER_BATTERIES = 15032u, // RR 322  -> matches any native Batteries item on Don (129)
		ITEM_LAST_RESERVED         = 15032u,
	};

	// Maximum number of native item IDs cached per category (e.g. knives or batteries in BRAINMOD).
	const size_t MAX_NATIVE_KNIVES    = 8u;
	const size_t MAX_NATIVE_BATTERIES = 16u;

	struct NativeItemResolution
	{
		UINT16 usLaptop;
		UINT16 usRag;
		UINT16 usMolotov;
		UINT16 ausKnives[MAX_NATIVE_KNIVES];
		size_t uiNumKnives;
		UINT16 ausBatteries[MAX_NATIVE_BATTERIES];
		size_t uiNumBatteries;
	};

	// Case-insensitive wide substring / equality helpers (ASCII keywords, locale-independent).
	inline bool WideEqualsAsciiIgnoreCase(const CHAR16* szWide, const char* szAscii) noexcept
	{
		if (szWide == nullptr || szAscii == nullptr)
		{
			return false;
		}
		while (*szWide != 0 && *szAscii != '\0')
		{
			const unsigned int a = static_cast<unsigned int>(*szWide);
			const unsigned int b = static_cast<unsigned int>(static_cast<unsigned char>(*szAscii));
			const unsigned int la = (a >= 'A' && a <= 'Z') ? (a + ('a' - 'A')) : a;
			const unsigned int lb = (b >= 'A' && b <= 'Z') ? (b + ('a' - 'A')) : b;
			if (la != lb)
			{
				return false;
			}
			++szWide;
			++szAscii;
		}
		return (*szWide == 0 && *szAscii == '\0');
	}

	inline bool WideContainsAsciiIgnoreCase(const CHAR16* szWide, const char* szNeedle) noexcept
	{
		if (szWide == nullptr || szNeedle == nullptr || szNeedle[0] == '\0')
		{
			return false;
		}
		for (const CHAR16* p = szWide; *p != 0; ++p)
		{
			const CHAR16* pw = p;
			const char* pn = szNeedle;
			while (*pw != 0 && *pn != '\0')
			{
				const unsigned int a = static_cast<unsigned int>(*pw);
				const unsigned int b = static_cast<unsigned int>(static_cast<unsigned char>(*pn));
				const unsigned int la = (a >= 'A' && a <= 'Z') ? (a + ('a' - 'A')) : a;
				const unsigned int lb = (b >= 'A' && b <= 'Z') ? (b + ('a' - 'A')) : b;
				if (la != lb)
				{
					break;
				}
				++pw;
				++pn;
			}
			if (*pn == '\0')
			{
				return true;
			}
		}
		return false;
	}

	inline bool WideContainsCaseInsensitive(const CHAR16* szWide, const CHAR16* szNeedleLower) noexcept
	{
		if (szWide == nullptr || szNeedleLower == nullptr || szNeedleLower[0] == 0)
		{
			return false;
		}
		for (const CHAR16* p = szWide; *p != 0; ++p)
		{
			const CHAR16* pw = p;
			const CHAR16* pn = szNeedleLower;
			while (*pw != 0 && *pn != 0)
			{
				unsigned int a = static_cast<unsigned int>(*pw);
				if (a >= 'A' && a <= 'Z')
				{
					a += ('a' - 'A');
				}
				else if (a >= 0x0410u && a <= 0x042Fu)
				{
					// Cyrillic uppercase A..YA -> lowercase a..ya
					a += 0x20u;
				}
				else if (a == 0x0401u)
				{
					a = 0x0451u; // Yo
				}
				if (a != static_cast<unsigned int>(*pn))
				{
					break;
				}
				++pw;
				++pn;
			}
			if (*pn == 0)
			{
				return true;
			}
		}
		return false;
	}

	// Native item name classifiers (work across EN & RU in 1.13, IoV_Revised, SDO, AFS, BRAINMOD).
	inline bool IsUtilityKnifeName(const CHAR16* szName) noexcept
	{
		static const CHAR16 kRuPenknife[]  = { 0x043F, 0x0435, 0x0440, 0x043E, 0x0447, 0x0438, 0x043D, 0 }; // perochin
		static const CHAR16 kRuMultitool[] = { 0x043C, 0x0443, 0x043B, 0x044C, 0x0442, 0x0438, 0x0442, 0x0443, 0x043B, 0 }; // multitool
		static const CHAR16 kRuFolding[]   = { 0x0441, 0x043A, 0x043B, 0x0430, 0x0434, 0x043D, 0 }; // skladn
		return WideContainsAsciiIgnoreCase(szName, "utility knife")
			|| WideContainsAsciiIgnoreCase(szName, "multitool knife")
			|| WideContainsCaseInsensitive(szName, kRuPenknife)
			|| WideContainsCaseInsensitive(szName, kRuMultitool)
			|| WideContainsCaseInsensitive(szName, kRuFolding);
	}

	inline bool IsLaptopName(const CHAR16* szName) noexcept
	{
		static const CHAR16 kRuLaptop[] = { 0x043D, 0x043E, 0x0443, 0x0442, 0x0431, 0x0443, 0x043A, 0 }; // noutbuk
		return WideEqualsAsciiIgnoreCase(szName, "laptop")
			|| WideContainsCaseInsensitive(szName, kRuLaptop);
	}

	inline bool IsRagName(const CHAR16* szName) noexcept
	{
		static const CHAR16 kRuRag[] = { 0x0442, 0x0440, 0x044F, 0x043F, 0x043A, 0 }; // tryapk
		return WideEqualsAsciiIgnoreCase(szName, "rag")
			|| WideContainsCaseInsensitive(szName, kRuRag);
	}

	inline bool IsBatteryName(const CHAR16* szName) noexcept
	{
		static const CHAR16 kRuBatt[]  = { 0x0431, 0x0430, 0x0442, 0x0430, 0x0440, 0x0435, 0 }; // batare
		static const CHAR16 kRuRadio[] = { 0x0440, 0x0430, 0x0434, 0x0438, 0x043E, 0 }; // radio
		const bool fMatch = WideContainsAsciiIgnoreCase(szName, "batter")
			|| WideContainsCaseInsensitive(szName, kRuBatt);
		if (!fMatch)
		{
			return false;
		}
		if (WideContainsAsciiIgnoreCase(szName, "radio")
			|| WideContainsAsciiIgnoreCase(szName, "taser")
			|| WideContainsAsciiIgnoreCase(szName, "car")
			|| WideContainsCaseInsensitive(szName, kRuRadio))
		{
			return false;
		}
		return true;
	}

	inline bool IsMolotovName(const CHAR16* szName) noexcept
	{
		static const CHAR16 kRuMolotov[] = { 0x043C, 0x043E, 0x043B, 0x043E, 0x0442, 0x043E, 0x0432, 0 }; // molotov
		return WideContainsAsciiIgnoreCase(szName, "molotov")
			|| WideContainsCaseInsensitive(szName, kRuMolotov);
	}

	// Pocket-scale-agnostic ItemSize scaling from the active item mod's reference items
	// (Medkit = large quest prop, LocksmithKit = medium, or small flat document).
	inline UINT16 ComputeScaledItemSize(UINT16 usMedkitSize, UINT16 usLocksmithSize, UINT8 ubSizeTier) noexcept
	{
		const UINT16 usLarge = (usMedkitSize > 0u) ? usMedkitSize : 18u;
		const UINT16 usMedium = (usLocksmithSize > 0u) ? usLocksmithSize : 12u;
		// Tier 0 = tiny/flat (documents, diskettes, code, deed)
		// Tier 1 = small/medium (passport, diamond, oil, vodka, article)
		// Tier 2 = bulky (wooden chest, cooling box, stage light, laptop)
		if (ubSizeTier == 0u)
		{
			const UINT16 usSmall = static_cast<UINT16>(usMedium / 2u);
			return (usSmall > 0u) ? usSmall : 1u;
		}
		if (ubSizeTier == 1u)
		{
			return usMedium;
		}
		return usLarge;
	}

	// Resolve map placeholder IDs to the active mod's native IDs.
	inline UINT16 ResolvePlaceholderMapItem(UINT16 usItem, const NativeItemResolution& native) noexcept
	{
		if (usItem == ITEM_PLACEHOLDER_LAPTOP && native.usLaptop != 0u)
		{
			return native.usLaptop;
		}
		if (usItem == ITEM_PLACEHOLDER_RAG && native.usRag != 0u)
		{
			return native.usRag;
		}
		if (usItem == ITEM_PLACEHOLDER_BATTERIES && native.uiNumBatteries > 0u && native.ausBatteries[0] != 0u)
		{
			return native.ausBatteries[0];
		}
		return usItem;
	}

	// Check whether a given item satisfies an NPC script's sRequiredItem (supporting flexible native Batteries).
	inline BOOLEAN MatchesRequiredItemWithResolution(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem, const NativeItemResolution& native) noexcept
	{
		if (sRequiredItem <= 0)
		{
			return FALSE;
		}
		const UINT16 usReq = static_cast<UINT16>(sRequiredItem);
		if (usReq == usGivenItem)
		{
			return TRUE;
		}
		// Don (profile 129) asks for Batteries (RR placeholder 15032 or legacy 322).
		if (usReq == ITEM_PLACEHOLDER_BATTERIES || (ubNPC == 129u && usReq == 322u))
		{
			for (size_t i = 0u; i < native.uiNumBatteries; ++i)
			{
				if (native.ausBatteries[i] == usGivenItem)
				{
					return TRUE;
				}
			}
		}
		return FALSE;
	}

	inline BOOLEAN IsRenegadeQuestItem(UINT16 usItem) noexcept
	{
		return (usItem >= ITEM_FIRST_QUEST && usItem <= ITEM_LAST_RESERVED) ? TRUE : FALSE;
	}
}

#endif
