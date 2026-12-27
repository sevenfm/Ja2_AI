#ifndef __LEGION2_XML_H
#define __LEGION2_XML_H

#include <vector>

#include "Feature/Legion2/Legion2Types.h"

namespace Legion2
{
	struct Legion2XmlTables
	{
		std::vector<MercNameEntry> mercNames;
		std::vector<ItemNameEntry> itemNames;
		std::vector<HistoryTextEntry> historyTexts;
	};

	void InitXmlTables(Legion2XmlTables& tables);

	// Lookup helpers (return nullptr if out of bounds or unpopulated).
	const MercNameEntry* FindMercNameByProfile(const Legion2XmlTables& tables, INT16 sProfileId) noexcept;
	const ItemNameEntry* FindItemNameByItemIndex(const Legion2XmlTables& tables, INT32 iItemIndex) noexcept;
	const CHAR16* GetHistoryText(const Legion2XmlTables& tables, UINT32 uiIndex) noexcept;
	const CHAR16* GetKomunikatText(const Legion2XmlTables& tables, UINT32 uiIndex) noexcept;
	const CHAR16* GetInneText(const Legion2XmlTables& tables, UINT32 uiIndex) noexcept;

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	// Load all 5 Legion 2 XML tables (with automatic language prefix override on non-English builds).
	// Missing files are tolerated gracefully (CODING_GUIDELINES.md §8).
	void LoadAllXmlTables(Legion2XmlTables& tables);
#endif
}

#endif
