#ifndef __MOD_ITEMS_CORE_H
#define __MOD_ITEMS_CORE_H

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "Types.h"

namespace CampaignMod
{
	struct BaseModItemSizes
	{
		UINT16 usLetterSize;
		UINT16 usLocksmithSize;
		UINT16 usFirstAidSize;
		UINT16 usMedkitSize;
		UINT16 usPistolSize;
	};

	// Pocket-scale-agnostic ItemSize resolver shared by all campaign mods.
	// - When bSizeTier >= 0: 0 = tiny/doc, 1 = medium, 2 = bulky (relative to LocksmithKit & Medkit).
	// - Otherwise, preserves raw stock-1.13 ItemSize on stock 1.13 (Medkit == 26) and scales to vest-compatible
	//   tiers on scaled item packs (SDO, IoV_Revised, AFS, BRAINMOD).
	inline UINT16 ResolveModItemSize(
		bool fHasExplicitSize,
		UINT16 usRawSize,
		INT8 bSizeTier,
		UINT32 usItemClass,
		UINT16 usWeight,
		UINT8 ubPerPocket,
		const BaseModItemSizes& refSizes) noexcept
	{
		const UINT16 kStockMedkitSize = 26u;
		const UINT32 kItemClassGun = 0x00000002u;
		const UINT32 kItemClassMedkit = 0x00001000u;

		if (bSizeTier >= 0)
		{
			const UINT16 usLarge = (refSizes.usMedkitSize > 0u) ? refSizes.usMedkitSize : 18u;
			const UINT16 usMedium = (refSizes.usLocksmithSize > 0u) ? refSizes.usLocksmithSize : 12u;
			if (bSizeTier == 0)
			{
				const UINT16 usSmall = static_cast<UINT16>(usMedium / 2u);
				return (usSmall > 0u) ? usSmall : 1u;
			}
			if (bSizeTier == 1)
			{
				return usMedium;
			}
			return usLarge;
		}

		const auto pickFirstNonZero = [](UINT16 a, UINT16 b, UINT16 c, UINT16 fallback) noexcept -> UINT16
		{
			if (a > 0u) return a;
			if (b > 0u) return b;
			if (c > 0u) return c;
			return fallback;
		};

		if (!fHasExplicitSize && usItemClass == kItemClassGun)
		{
			return pickFirstNonZero(refSizes.usPistolSize, refSizes.usLetterSize, refSizes.usFirstAidSize, usRawSize);
		}

		if (!fHasExplicitSize)
		{
			const bool fBulky = (usWeight > 10u) || (ubPerPocket == 0u) || (usItemClass == kItemClassMedkit);
			if (fBulky)
			{
				return pickFirstNonZero(refSizes.usFirstAidSize, refSizes.usLocksmithSize, refSizes.usLetterSize, 0u);
			}
			return pickFirstNonZero(refSizes.usLetterSize, refSizes.usLocksmithSize, refSizes.usFirstAidSize, 0u);
		}

		if (refSizes.usMedkitSize == 0u || refSizes.usMedkitSize == kStockMedkitSize)
		{
			return usRawSize;
		}
		if (usRawSize >= 23u)
		{
			return pickFirstNonZero(refSizes.usFirstAidSize, refSizes.usMedkitSize, refSizes.usLocksmithSize, usRawSize);
		}
		if (usRawSize >= 15u)
		{
			return pickFirstNonZero(refSizes.usLocksmithSize, refSizes.usLetterSize, refSizes.usFirstAidSize, usRawSize);
		}
		if (usRawSize > 0u)
		{
			return pickFirstNonZero(refSizes.usLetterSize, refSizes.usLocksmithSize, refSizes.usFirstAidSize, usRawSize);
		}
		return pickFirstNonZero(refSizes.usLetterSize, refSizes.usLocksmithSize, refSizes.usFirstAidSize, 0u);
	}

	// Locale-independent ASCII + Cyrillic case folding for item name matching.
	inline UINT32 FoldWideChar(UINT32 ch) noexcept
	{
		if (ch >= 'A' && ch <= 'Z')
		{
			return ch + ('a' - 'A');
		}
		if (ch >= 0x0410u && ch <= 0x042Fu)
		{
			return ch + 0x20u;
		}
		if (ch == 0x0401u)
		{
			return 0x0451u;
		}
		return ch;
	}

	inline bool WideEqualsIgnoreCase(const CHAR16* szA, const CHAR16* szB) noexcept
	{
		if (szA == nullptr || szB == nullptr)
		{
			return false;
		}
		while (*szA != 0 && *szB != 0)
		{
			if (FoldWideChar(static_cast<UINT32>(*szA)) != FoldWideChar(static_cast<UINT32>(*szB)))
			{
				return false;
			}
			++szA;
			++szB;
		}
		return (*szA == 0 && *szB == 0);
	}

	inline bool WideContainsIgnoreCase(const CHAR16* szHaystack, const CHAR16* szNeedle) noexcept
	{
		if (szHaystack == nullptr || szNeedle == nullptr || szNeedle[0] == 0)
		{
			return false;
		}
		for (const CHAR16* p = szHaystack; *p != 0; ++p)
		{
			const CHAR16* ph = p;
			const CHAR16* pn = szNeedle;
			while (*ph != 0 && *pn != 0)
			{
				if (FoldWideChar(static_cast<UINT32>(*ph)) != FoldWideChar(static_cast<UINT32>(*pn)))
				{
					break;
				}
				++ph;
				++pn;
			}
			if (*pn == 0)
			{
				return true;
			}
		}
		return false;
	}

	struct NpcItemMatchRule
	{
		INT16 sNpcFilter; // < 0 means match any NPC profile
		UINT16 usRequiredItem;
		std::vector<UINT16> acceptedItems;
	};

	struct DealerStockEntry
	{
		UINT16 usItemId;
		UINT8 ubOptimalNumber;
	};

	struct DealerInventorySnapshot
	{
		std::string dealerKey;
		std::vector<DealerStockEntry> entries;
	};

	inline bool AsciiEqualsIgnoreCaseCore(const char* szA, const char* szB) noexcept
	{
		if (szA == nullptr || szB == nullptr)
		{
			return false;
		}
		while (*szA != '\0' && *szB != '\0')
		{
			char ca = *szA;
			char cb = *szB;
			if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca + ('a' - 'A'));
			if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb + ('a' - 'A'));
			if (ca != cb)
			{
				return false;
			}
			++szA;
			++szB;
		}
		return (*szA == '\0' && *szB == '\0');
	}

	class ModItemsRegistry
	{
	public:
		void Clear()
		{
			m_mapAliases.clear();
			m_npcMatchRules.clear();
			m_protectedItems.clear();
			m_dealerSnapshots.clear();
		}

		void RegisterMapAlias(UINT16 usPlaceholder, UINT16 usResolved)
		{
			if (usPlaceholder == 0u || usResolved == 0u)
			{
				return;
			}
			for (size_t i = 0u; i < m_mapAliases.size(); ++i)
			{
				if (m_mapAliases[i].first == usPlaceholder)
				{
					m_mapAliases[i].second = usResolved;
					return;
				}
			}
			m_mapAliases.push_back(std::make_pair(usPlaceholder, usResolved));
		}

		UINT16 ResolveMapItemId(UINT16 usItem) const noexcept
		{
			for (size_t i = 0u; i < m_mapAliases.size(); ++i)
			{
				if (m_mapAliases[i].first == usItem)
				{
					return m_mapAliases[i].second;
				}
			}
			return usItem;
		}

		void RegisterNpcMatchGroup(UINT16 usRequiredItem, const std::vector<UINT16>& acceptedItems, INT16 sNpcFilter = -1)
		{
			if (usRequiredItem == 0u || acceptedItems.empty())
			{
				return;
			}
			for (size_t i = 0u; i < m_npcMatchRules.size(); ++i)
			{
				if (m_npcMatchRules[i].usRequiredItem == usRequiredItem && m_npcMatchRules[i].sNpcFilter == sNpcFilter)
				{
					for (size_t j = 0u; j < acceptedItems.size(); ++j)
					{
						if (acceptedItems[j] != 0u &&
							std::find(m_npcMatchRules[i].acceptedItems.begin(), m_npcMatchRules[i].acceptedItems.end(), acceptedItems[j]) == m_npcMatchRules[i].acceptedItems.end())
						{
							m_npcMatchRules[i].acceptedItems.push_back(acceptedItems[j]);
						}
					}
					return;
				}
			}
			NpcItemMatchRule rule;
			rule.sNpcFilter = sNpcFilter;
			rule.usRequiredItem = usRequiredItem;
			for (size_t j = 0u; j < acceptedItems.size(); ++j)
			{
				if (acceptedItems[j] != 0u &&
					std::find(rule.acceptedItems.begin(), rule.acceptedItems.end(), acceptedItems[j]) == rule.acceptedItems.end())
				{
					rule.acceptedItems.push_back(acceptedItems[j]);
				}
			}
			if (!rule.acceptedItems.empty())
			{
				m_npcMatchRules.push_back(rule);
			}
		}

		BOOLEAN MatchesNpcRequiredItem(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem) const noexcept
		{
			if (sRequiredItem <= 0 || usGivenItem == 0u)
			{
				return FALSE;
			}
			const UINT16 usReq = static_cast<UINT16>(sRequiredItem);
			if (usReq == usGivenItem)
			{
				return TRUE;
			}
			for (size_t i = 0u; i < m_npcMatchRules.size(); ++i)
			{
				const NpcItemMatchRule& rule = m_npcMatchRules[i];
				if (rule.usRequiredItem != usReq)
				{
					continue;
				}
				if (rule.sNpcFilter >= 0 && rule.sNpcFilter != static_cast<INT16>(ubNPC))
				{
					continue;
				}
				for (size_t j = 0u; j < rule.acceptedItems.size(); ++j)
				{
					if (rule.acceptedItems[j] == usGivenItem)
					{
						return TRUE;
					}
				}
			}
			return FALSE;
		}

		void ProtectArrivalItem(UINT16 usItem)
		{
			if (usItem == 0u)
			{
				return;
			}
			if (std::find(m_protectedItems.begin(), m_protectedItems.end(), usItem) == m_protectedItems.end())
			{
				m_protectedItems.push_back(usItem);
			}
		}

		BOOLEAN IsProtectedArrivalItem(UINT16 usItem) const noexcept
		{
			for (size_t i = 0u; i < m_protectedItems.size(); ++i)
			{
				if (m_protectedItems[i] == usItem)
				{
					return TRUE;
				}
			}
			return FALSE;
		}

		// Preserve the first non-empty stock snapshot per dealer (before Mod_SetDealerBuyOnly zeroes ubOptimalNumber).
		void SaveDealerSnapshot(const char* szDealerKey, const std::vector<DealerStockEntry>& entries)
		{
			if (szDealerKey == nullptr || szDealerKey[0] == '\0' || entries.empty())
			{
				return;
			}
			for (size_t i = 0u; i < m_dealerSnapshots.size(); ++i)
			{
				if (AsciiEqualsIgnoreCaseCore(m_dealerSnapshots[i].dealerKey.c_str(), szDealerKey))
				{
					return;
				}
			}
			DealerInventorySnapshot snap;
			snap.dealerKey = szDealerKey;
			snap.entries = entries;
			m_dealerSnapshots.push_back(std::move(snap));
		}

		const std::vector<DealerStockEntry>* FindDealerSnapshot(const char* szDealerKey) const noexcept
		{
			if (szDealerKey == nullptr || szDealerKey[0] == '\0')
			{
				return nullptr;
			}
			for (size_t i = 0u; i < m_dealerSnapshots.size(); ++i)
			{
				if (AsciiEqualsIgnoreCaseCore(m_dealerSnapshots[i].dealerKey.c_str(), szDealerKey))
				{
					return &m_dealerSnapshots[i].entries;
				}
			}
			return nullptr;
		}

	private:
		std::vector<std::pair<UINT16, UINT16>> m_mapAliases;
		std::vector<NpcItemMatchRule> m_npcMatchRules;
		std::vector<UINT16> m_protectedItems;
		std::vector<DealerInventorySnapshot> m_dealerSnapshots;
	};
}

#endif
