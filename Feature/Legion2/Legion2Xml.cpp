#include <cstdlib>
#include <cstring>

#include "Feature/Legion2/Legion2Xml.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "Debug Control.h"
#include "expat.h"
#include "FileMan.h"
#include "sgp.h"
#include "XML.h"
#endif

namespace Legion2
{
	void InitXmlTables(Legion2XmlTables& tables)
	{
		tables.mercNames.assign(MAX_PROFILES, MercNameEntry());
		for (UINT32 i = 0u; i < MAX_PROFILES; ++i)
		{
			tables.mercNames[i].sProfileId = -1;
		}

		tables.itemNames.assign(MAX_ITEMS_TABLE, ItemNameEntry());
		for (UINT32 i = 0u; i < MAX_ITEMS_TABLE; ++i)
		{
			tables.itemNames[i].iItemIndex = -1;
		}

		tables.historyTexts.assign(MAX_HISTORY_TEXTS, HistoryTextEntry());
	}

	const MercNameEntry* FindMercNameByProfile(const Legion2XmlTables& tables, INT16 sProfileId) noexcept
	{
		if (sProfileId < 0)
		{
			return nullptr;
		}
		for (size_t i = 0u; i < tables.mercNames.size(); ++i)
		{
			if (tables.mercNames[i].sProfileId == sProfileId)
			{
				return &tables.mercNames[i];
			}
		}
		return nullptr;
	}

	const ItemNameEntry* FindItemNameByItemIndex(const Legion2XmlTables& tables, INT32 iItemIndex) noexcept
	{
		if (iItemIndex < 0)
		{
			return nullptr;
		}
		for (size_t i = 0u; i < tables.itemNames.size(); ++i)
		{
			if (tables.itemNames[i].iItemIndex == iItemIndex)
			{
				return &tables.itemNames[i];
			}
		}
		return nullptr;
	}

	const CHAR16* GetHistoryText(const Legion2XmlTables& tables, UINT32 uiIndex) noexcept
	{
		if (uiIndex < tables.historyTexts.size() && tables.historyTexts[uiIndex].szHistory[0] != 0)
		{
			return tables.historyTexts[uiIndex].szHistory;
		}
		return nullptr;
	}

	const CHAR16* GetKomunikatText(const Legion2XmlTables& tables, UINT32 uiIndex) noexcept
	{
		if (uiIndex < tables.historyTexts.size() && tables.historyTexts[uiIndex].szKomunikat[0] != 0)
		{
			return tables.historyTexts[uiIndex].szKomunikat;
		}
		return nullptr;
	}

	const CHAR16* GetInneText(const Legion2XmlTables& tables, UINT32 uiIndex) noexcept
	{
		if (uiIndex < tables.historyTexts.size() && tables.historyTexts[uiIndex].szInneTeksty[0] != 0)
		{
			return tables.historyTexts[uiIndex].szInneTeksty;
		}
		return nullptr;
	}

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	namespace
	{
		void Utf8ToWideBounded(const char* szUtf8, CHAR16* pDest, size_t destChars) noexcept
		{
			if (pDest == nullptr || destChars == 0u)
			{
				return;
			}
			pDest[0] = 0;
			if (szUtf8 == nullptr || szUtf8[0] == '\0')
			{
				return;
			}
			MultiByteToWideChar(CP_UTF8, 0, szUtf8, -1, pDest, static_cast<int>(destChars));
			pDest[destChars - 1u] = 0;
		}

		// ---- MercNames.xml parser ----
		struct MercNameParseCtx
		{
			PARSE_STAGE curElement;
			UINT32 currentDepth;
			UINT32 maxReadDepth;
			CHAR8 szCharData[MAX_CHAR_DATA_LENGTH + 1];
			UINT32 uiCurIndex;
			MercNameEntry curEntry;
			Legion2XmlTables* pTables;
			BOOLEAN fLocalizedOnly;
		};

		void XMLCALL MercNameStart(void* userData, const XML_Char* name, const XML_Char**)
		{
			MercNameParseCtx* p = static_cast<MercNameParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "MERC_NAMES") == 0 && p->curElement == ELEMENT_NONE)
				{
					p->curElement = ELEMENT_LIST;
					++p->maxReadDepth;
				}
				else if (std::strcmp(name, "NAME") == 0 && p->curElement == ELEMENT_LIST)
				{
					p->curElement = ELEMENT;
					std::memset(&p->curEntry, 0, sizeof(p->curEntry));
					p->curEntry.sProfileId = -1;
					p->uiCurIndex = 0u;
					++p->maxReadDepth;
				}
				else if (p->curElement == ELEMENT && (
					std::strcmp(name, "uiIndex") == 0 ||
					std::strcmp(name, "ProfileID") == 0 ||
					std::strcmp(name, "szName") == 0 ||
					std::strcmp(name, "szNickName") == 0 ||
					std::strcmp(name, "szAltName") == 0 ||
					std::strcmp(name, "szAltNickName") == 0))
				{
					p->curElement = ELEMENT_PROPERTY;
					++p->maxReadDepth;
				}
				p->szCharData[0] = '\0';
			}
			++p->currentDepth;
		}

		void XMLCALL MercNameCharData(void* userData, const XML_Char* str, int len)
		{
			MercNameParseCtx* p = static_cast<MercNameParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth && len > 0)
			{
				const size_t curLen = std::strlen(p->szCharData);
				if (curLen < MAX_CHAR_DATA_LENGTH)
				{
					const size_t avail = MAX_CHAR_DATA_LENGTH - curLen;
					const size_t toCopy = (static_cast<size_t>(len) < avail) ? static_cast<size_t>(len) : avail;
					std::memcpy(p->szCharData + curLen, str, toCopy);
					p->szCharData[curLen + toCopy] = '\0';
				}
			}
		}

		void XMLCALL MercNameEnd(void* userData, const XML_Char* name)
		{
			MercNameParseCtx* p = static_cast<MercNameParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "MERC_NAMES") == 0)
				{
					p->curElement = ELEMENT_NONE;
				}
				else if (std::strcmp(name, "NAME") == 0)
				{
					p->curElement = ELEMENT_LIST;
					if (p->uiCurIndex < p->pTables->mercNames.size())
					{
						MercNameEntry& dst = p->pTables->mercNames[p->uiCurIndex];
						if (!p->fLocalizedOnly || p->curEntry.sProfileId >= 0)
						{
							if (p->curEntry.sProfileId >= 0)
							{
								dst.sProfileId = p->curEntry.sProfileId;
							}
						}
						if (p->curEntry.szName[0] != 0) std::wcsncpy(dst.szName, p->curEntry.szName, MAX_NAME_CHARS - 1u);
						if (p->curEntry.szNickName[0] != 0) std::wcsncpy(dst.szNickName, p->curEntry.szNickName, MAX_NICKNAME_CHARS - 1u);
						if (p->curEntry.szAltName[0] != 0) std::wcsncpy(dst.szAltName, p->curEntry.szAltName, MAX_NAME_CHARS - 1u);
						if (p->curEntry.szAltNickName[0] != 0) std::wcsncpy(dst.szAltNickName, p->curEntry.szAltNickName, MAX_NICKNAME_CHARS - 1u);
					}
				}
				else if (std::strcmp(name, "uiIndex") == 0)
				{
					p->curElement = ELEMENT;
					p->uiCurIndex = static_cast<UINT32>(std::strtoul(p->szCharData, nullptr, 10));
				}
				else if (std::strcmp(name, "ProfileID") == 0)
				{
					p->curElement = ELEMENT;
					p->curEntry.sProfileId = static_cast<INT16>(std::strtol(p->szCharData, nullptr, 10));
				}
				else if (std::strcmp(name, "szName") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szName, MAX_NAME_CHARS);
				}
				else if (std::strcmp(name, "szNickName") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szNickName, MAX_NICKNAME_CHARS);
				}
				else if (std::strcmp(name, "szAltName") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szAltName, MAX_NAME_CHARS);
				}
				else if (std::strcmp(name, "szAltNickName") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szAltNickName, MAX_NICKNAME_CHARS);
				}
				--p->maxReadDepth;
			}
			--p->currentDepth;
		}

		// ---- ItemsNames.xml parser ----
		struct ItemNameParseCtx
		{
			PARSE_STAGE curElement;
			UINT32 currentDepth;
			UINT32 maxReadDepth;
			CHAR8 szCharData[MAX_CHAR_DATA_LENGTH + 1];
			UINT32 uiCurIndex;
			ItemNameEntry curEntry;
			Legion2XmlTables* pTables;
			BOOLEAN fLocalizedOnly;
		};

		void XMLCALL ItemNameStart(void* userData, const XML_Char* name, const XML_Char**)
		{
			ItemNameParseCtx* p = static_cast<ItemNameParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "ITEMS_NAMES") == 0 && p->curElement == ELEMENT_NONE)
				{
					p->curElement = ELEMENT_LIST;
					++p->maxReadDepth;
				}
				else if (std::strcmp(name, "ITEM") == 0 && p->curElement == ELEMENT_LIST)
				{
					p->curElement = ELEMENT;
					std::memset(&p->curEntry, 0, sizeof(p->curEntry));
					p->curEntry.iItemIndex = -1;
					p->uiCurIndex = 0u;
					++p->maxReadDepth;
				}
				else if (p->curElement == ELEMENT && (
					std::strcmp(name, "uiIndex") == 0 ||
					std::strcmp(name, "ItemIndex") == 0 ||
					std::strcmp(name, "szItemName") == 0 ||
					std::strcmp(name, "szLongItemName") == 0 ||
					std::strcmp(name, "szItemDesc") == 0 ||
					std::strcmp(name, "szBRName") == 0 ||
					std::strcmp(name, "szBRDesc") == 0))
				{
					p->curElement = ELEMENT_PROPERTY;
					++p->maxReadDepth;
				}
				p->szCharData[0] = '\0';
			}
			++p->currentDepth;
		}

		void XMLCALL ItemNameCharData(void* userData, const XML_Char* str, int len)
		{
			ItemNameParseCtx* p = static_cast<ItemNameParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth && len > 0)
			{
				const size_t curLen = std::strlen(p->szCharData);
				if (curLen < MAX_CHAR_DATA_LENGTH)
				{
					const size_t avail = MAX_CHAR_DATA_LENGTH - curLen;
					const size_t toCopy = (static_cast<size_t>(len) < avail) ? static_cast<size_t>(len) : avail;
					std::memcpy(p->szCharData + curLen, str, toCopy);
					p->szCharData[curLen + toCopy] = '\0';
				}
			}
		}

		void XMLCALL ItemNameEnd(void* userData, const XML_Char* name)
		{
			ItemNameParseCtx* p = static_cast<ItemNameParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "ITEMS_NAMES") == 0)
				{
					p->curElement = ELEMENT_NONE;
				}
				else if (std::strcmp(name, "ITEM") == 0)
				{
					p->curElement = ELEMENT_LIST;
					if (p->uiCurIndex < p->pTables->itemNames.size())
					{
						ItemNameEntry& dst = p->pTables->itemNames[p->uiCurIndex];
						if (!p->fLocalizedOnly || p->curEntry.iItemIndex >= 0)
						{
							if (p->curEntry.iItemIndex >= 0)
							{
								dst.iItemIndex = p->curEntry.iItemIndex;
							}
						}
						if (p->curEntry.szItemName[0] != 0) std::wcsncpy(dst.szItemName, p->curEntry.szItemName, MAX_ITEM_NAME_CHARS - 1u);
						if (p->curEntry.szLongItemName[0] != 0) std::wcsncpy(dst.szLongItemName, p->curEntry.szLongItemName, MAX_ITEM_NAME_CHARS - 1u);
						if (p->curEntry.szItemDesc[0] != 0) std::wcsncpy(dst.szItemDesc, p->curEntry.szItemDesc, MAX_ITEM_DESC_CHARS - 1u);
						if (p->curEntry.szBRName[0] != 0) std::wcsncpy(dst.szBRName, p->curEntry.szBRName, MAX_ITEM_NAME_CHARS - 1u);
						if (p->curEntry.szBRDesc[0] != 0) std::wcsncpy(dst.szBRDesc, p->curEntry.szBRDesc, MAX_ITEM_DESC_CHARS - 1u);
					}
				}
				else if (std::strcmp(name, "uiIndex") == 0)
				{
					p->curElement = ELEMENT;
					p->uiCurIndex = static_cast<UINT32>(std::strtoul(p->szCharData, nullptr, 10));
				}
				else if (std::strcmp(name, "ItemIndex") == 0)
				{
					p->curElement = ELEMENT;
					p->curEntry.iItemIndex = static_cast<INT32>(std::strtol(p->szCharData, nullptr, 10));
				}
				else if (std::strcmp(name, "szItemName") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szItemName, MAX_ITEM_NAME_CHARS);
				}
				else if (std::strcmp(name, "szLongItemName") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szLongItemName, MAX_ITEM_NAME_CHARS);
				}
				else if (std::strcmp(name, "szItemDesc") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szItemDesc, MAX_ITEM_DESC_CHARS);
				}
				else if (std::strcmp(name, "szBRName") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szBRName, MAX_ITEM_NAME_CHARS);
				}
				else if (std::strcmp(name, "szBRDesc") == 0)
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->curEntry.szBRDesc, MAX_ITEM_DESC_CHARS);
				}
				--p->maxReadDepth;
			}
			--p->currentDepth;
		}

		// ---- Legion2_History.xml / Komunikaty.xml / Teksty.xml parser ----
		enum TextXmlMode
		{
			TEXT_XML_HISTORY   = 0,
			TEXT_XML_KOMUNIKAT = 1,
			TEXT_XML_INNE      = 2,
		};

		struct TextXmlParseCtx
		{
			PARSE_STAGE curElement;
			UINT32 currentDepth;
			UINT32 maxReadDepth;
			CHAR8 szCharData[MAX_CHAR_DATA_LENGTH + 1];
			UINT32 uiCurIndex;
			CHAR16 szValue[MAX_MSG_CHARS];
			TextXmlMode eMode;
			Legion2XmlTables* pTables;
		};

		void XMLCALL TextXmlStart(void* userData, const XML_Char* name, const XML_Char**)
		{
			TextXmlParseCtx* p = static_cast<TextXmlParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "STRINGS") == 0 && p->curElement == ELEMENT_NONE)
				{
					p->curElement = ELEMENT_LIST;
					++p->maxReadDepth;
				}
				else if (std::strcmp(name, "TEXT") == 0 && p->curElement == ELEMENT_LIST)
				{
					p->curElement = ELEMENT;
					p->uiCurIndex = 0u;
					p->szValue[0] = 0;
					++p->maxReadDepth;
				}
				else if (p->curElement == ELEMENT && (
					std::strcmp(name, "uiIndex") == 0 ||
					std::strcmp(name, "sHistory_L2") == 0 ||
					std::strcmp(name, "sKomunikat") == 0 ||
					std::strcmp(name, "sInne") == 0))
				{
					p->curElement = ELEMENT_PROPERTY;
					++p->maxReadDepth;
				}
				p->szCharData[0] = '\0';
			}
			++p->currentDepth;
		}

		void XMLCALL TextXmlCharData(void* userData, const XML_Char* str, int len)
		{
			TextXmlParseCtx* p = static_cast<TextXmlParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth && len > 0)
			{
				const size_t curLen = std::strlen(p->szCharData);
				if (curLen < MAX_CHAR_DATA_LENGTH)
				{
					const size_t avail = MAX_CHAR_DATA_LENGTH - curLen;
					const size_t toCopy = (static_cast<size_t>(len) < avail) ? static_cast<size_t>(len) : avail;
					std::memcpy(p->szCharData + curLen, str, toCopy);
					p->szCharData[curLen + toCopy] = '\0';
				}
			}
		}

		void XMLCALL TextXmlEnd(void* userData, const XML_Char* name)
		{
			TextXmlParseCtx* p = static_cast<TextXmlParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "STRINGS") == 0)
				{
					p->curElement = ELEMENT_NONE;
				}
				else if (std::strcmp(name, "TEXT") == 0)
				{
					p->curElement = ELEMENT_LIST;
					if (p->uiCurIndex < p->pTables->historyTexts.size() && p->szValue[0] != 0)
					{
						HistoryTextEntry& dst = p->pTables->historyTexts[p->uiCurIndex];
						if (p->eMode == TEXT_XML_HISTORY)
						{
							std::wcsncpy(dst.szHistory, p->szValue, MAX_HISTORY_CHARS - 1u);
							dst.szHistory[MAX_HISTORY_CHARS - 1u] = 0;
						}
						else if (p->eMode == TEXT_XML_KOMUNIKAT)
						{
							std::wcsncpy(dst.szKomunikat, p->szValue, MAX_MSG_CHARS - 1u);
							dst.szKomunikat[MAX_MSG_CHARS - 1u] = 0;
						}
						else if (p->eMode == TEXT_XML_INNE)
						{
							std::wcsncpy(dst.szInneTeksty, p->szValue, MAX_MSG_CHARS - 1u);
							dst.szInneTeksty[MAX_MSG_CHARS - 1u] = 0;
						}
					}
				}
				else if (std::strcmp(name, "uiIndex") == 0)
				{
					p->curElement = ELEMENT;
					p->uiCurIndex = static_cast<UINT32>(std::strtoul(p->szCharData, nullptr, 10));
				}
				else if ((p->eMode == TEXT_XML_HISTORY && std::strcmp(name, "sHistory_L2") == 0) ||
				         (p->eMode == TEXT_XML_KOMUNIKAT && std::strcmp(name, "sKomunikat") == 0) ||
				         (p->eMode == TEXT_XML_INNE && std::strcmp(name, "sInne") == 0))
				{
					p->curElement = ELEMENT;
					Utf8ToWideBounded(p->szCharData, p->szValue, MAX_MSG_CHARS);
				}
				--p->maxReadDepth;
			}
			--p->currentDepth;
		}

		BOOLEAN ParseVfsXmlFile(const char* szFilePath, XML_StartElementHandler startFn, XML_EndElementHandler endFn, XML_CharacterDataHandler charFn, void* pCtx)
		{
			if (szFilePath == nullptr || !FileExists(const_cast<STR>(szFilePath)))
			{
				return FALSE;
			}

			HWFILE hFile = FileOpen(const_cast<STR>(szFilePath), FILE_ACCESS_READ, FALSE);
			if (!hFile)
			{
				return FALSE;
			}

			const UINT32 uiSize = FileGetSize(hFile);
			if (uiSize == 0u)
			{
				FileClose(hFile);
				return FALSE;
			}

			std::vector<CHAR8> buf(uiSize + 1u, '\0');
			UINT32 uiBytesRead = 0u;
			const BOOLEAN fRead = FileRead(hFile, &buf[0], uiSize, &uiBytesRead);
			FileClose(hFile);

			if (!fRead || uiBytesRead == 0u)
			{
				return FALSE;
			}

			XML_Parser parser = XML_ParserCreate(nullptr);
			if (parser == nullptr)
			{
				return FALSE;
			}

			XML_SetUserData(parser, pCtx);
			XML_SetElementHandler(parser, startFn, endFn);
			XML_SetCharacterDataHandler(parser, charFn);

			const int ok = XML_Parse(parser, &buf[0], static_cast<int>(uiBytesRead), XML_TRUE);
			if (!ok)
			{
				DebugMsg(TOPIC_JA2, DBG_LEVEL_1, String("Legion2 XML parse error in %s: %s (line %lu)",
					szFilePath, XML_ErrorString(XML_GetErrorCode(parser)), XML_GetCurrentLineNumber(parser)));
			}

			XML_ParserFree(parser);
			return ok ? TRUE : FALSE;
		}

		const char* GetLanguagePrefixStr() noexcept
		{
#if defined(GERMAN)
			return GERMAN_PREFIX;
#elif defined(RUSSIAN)
			return RUSSIAN_PREFIX;
#elif defined(DUTCH)
			return DUTCH_PREFIX;
#elif defined(POLISH)
			return POLISH_PREFIX;
#elif defined(FRENCH)
			return FRENCH_PREFIX;
#elif defined(ITALIAN)
			return ITALIAN_PREFIX;
#elif defined(CHINESE)
			return CHINESE_PREFIX;
#else
			return "";
#endif
		}

		bool InsertLanguagePrefix(CHAR8* szFull, size_t bufSize) noexcept
		{
			const char* szPrefix = GetLanguagePrefixStr();
			const size_t prefixLen = std::strlen(szPrefix);
			if (prefixLen == 0u)
			{
				return false;
			}
			const size_t fullLen = std::strlen(szFull);
			if (fullLen + prefixLen + 1u > bufSize)
			{
				return false;
			}
			CHAR8* pBase = std::strrchr(szFull, '\\');
			CHAR8* pSlash = std::strrchr(szFull, '/');
			if (pSlash != nullptr && (pBase == nullptr || pSlash > pBase))
			{
				pBase = pSlash;
			}
			CHAR8* pFile = (pBase != nullptr) ? (pBase + 1) : szFull;
			const size_t tailLen = std::strlen(pFile);
			std::memmove(pFile + prefixLen, pFile, tailLen + 1u);
			std::memcpy(pFile, szPrefix, prefixLen);
			return true;
		}

		void LoadMercNamesFile(Legion2XmlTables& tables, const char* szRelPath, BOOLEAN fLocalized)
		{
			CHAR8 szFull[MAX_PATH];
			std::snprintf(szFull, sizeof(szFull), "%s%s", TABLEDATA_DIRECTORY, szRelPath);
			if (fLocalized && !InsertLanguagePrefix(szFull, sizeof(szFull)))
			{
				return;
			}
			MercNameParseCtx ctx = {};
			ctx.pTables = &tables;
			ctx.fLocalizedOnly = fLocalized;
			ParseVfsXmlFile(szFull, MercNameStart, MercNameEnd, MercNameCharData, &ctx);
		}

		void LoadItemsNamesFile(Legion2XmlTables& tables, const char* szRelPath, BOOLEAN fLocalized)
		{
			CHAR8 szFull[MAX_PATH];
			std::snprintf(szFull, sizeof(szFull), "%s%s", TABLEDATA_DIRECTORY, szRelPath);
			if (fLocalized && !InsertLanguagePrefix(szFull, sizeof(szFull)))
			{
				return;
			}
			ItemNameParseCtx ctx = {};
			ctx.pTables = &tables;
			ctx.fLocalizedOnly = fLocalized;
			ParseVfsXmlFile(szFull, ItemNameStart, ItemNameEnd, ItemNameCharData, &ctx);
		}

		void LoadTextXmlFile(Legion2XmlTables& tables, const char* szRelPath, TextXmlMode eMode, BOOLEAN fLocalized)
		{
			CHAR8 szFull[MAX_PATH];
			std::snprintf(szFull, sizeof(szFull), "%s%s", TABLEDATA_DIRECTORY, szRelPath);
			if (fLocalized && !InsertLanguagePrefix(szFull, sizeof(szFull)))
			{
				return;
			}
			TextXmlParseCtx ctx = {};
			ctx.eMode = eMode;
			ctx.pTables = &tables;
			ParseVfsXmlFile(szFull, TextXmlStart, TextXmlEnd, TextXmlCharData, &ctx);
		}
	}

	void LoadAllXmlTables(Legion2XmlTables& tables)
	{
		InitXmlTables(tables);

		LoadMercNamesFile(tables, "Profile\\MercNames.xml", FALSE);
		LoadMercNamesFile(tables, "Profile\\MercNames.xml", TRUE);
		LoadMercNamesFile(tables, "Profile\\MercNames_Custom.xml", FALSE);
		LoadMercNamesFile(tables, "Profile\\MercNames_Custom.xml", TRUE);

		LoadItemsNamesFile(tables, "ItemsNames.xml", FALSE);
		LoadItemsNamesFile(tables, "ItemsNames.xml", TRUE);

		LoadTextXmlFile(tables, "Legion2_History.xml", TEXT_XML_HISTORY, FALSE);
		LoadTextXmlFile(tables, "Legion2_History.xml", TEXT_XML_HISTORY, TRUE);

		LoadTextXmlFile(tables, "Komunikaty.xml", TEXT_XML_KOMUNIKAT, FALSE);
		LoadTextXmlFile(tables, "Komunikaty.xml", TEXT_XML_KOMUNIKAT, TRUE);

		LoadTextXmlFile(tables, "Teksty.xml", TEXT_XML_INNE, FALSE);
		LoadTextXmlFile(tables, "Teksty.xml", TEXT_XML_INNE, TRUE);
	}
#endif
}
