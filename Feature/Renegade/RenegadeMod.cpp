#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "Feature/Renegade/RenegadeMod.h"
#include "Feature/Renegade/RenegadeTypes.h"
#include "Feature/CampaignMod/ICampaignMod.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include "ArmsDealerInvInit.h"
#include "Debug Control.h"
#include "expat.h"
#include "FileMan.h"
#include "GameSettings.h"
#include "InterfaceItemImages.h"
#include "Item Types.h"
#include "Items.h"
#include "Language Defines.h"
#include "sgp.h"
#include "SkillCheck.h"
#include "Store Inventory.h"
#include "TileDat.h"
#include "Weapons.h"
#include "worlddat.h"
#include "XML.h"
#endif

namespace Renegade
{
	namespace
	{
		struct QuestItemSpec
		{
			UINT16 uiIndex;
			const char* szItemName;
			const char* szLongItemName;
			const char* szItemDesc;
			UINT16 usGraphicNum;    // subimage index in mdrritems.sti / smrritems.sti / rritem%02d.sti
			UINT16 usFallbackGfx;   // fallback subimage index in P1ITEMS if RR sheet is missing
			UINT8 ubWeight;
			UINT8 ubPerPocket;
			UINT8 ubSizeTier;       // 0=tiny/doc, 1=medium, 2=bulky
			UINT16 usPrice;
			UINT8 ubCoolness;
			BOOLEAN fNotBuyable;
			BOOLEAN fAlcohol;
			BOOLEAN fElectronic;
			BOOLEAN fShowStatus;
			BOOLEAN fDamageable;
			BOOLEAN fThermalScope;
		};

		const QuestItemSpec kQuestItemSpecs[] =
		{
			{ ITEM_WOODEN_CHEST,        "Chest",           "Wooden Chest",           "What's inside this mysterious wooden chest? You'll need a knife or crowbar to pry it open.",                                     0u,  84u, 10u, 1u, 2u,  200u, 0u, TRUE,  FALSE, FALSE, TRUE,  TRUE,  FALSE },
			{ ITEM_COOLING_BOX,         "Box",             "Cooling Box",            "This insulated cooling box contains biological samples from Dr. Laidmont's experiments.",                                         1u,  82u,  3u, 1u, 2u,   20u, 0u, TRUE,  FALSE, FALSE, TRUE,  TRUE,  FALSE },
			{ ITEM_RAW_DIAMOND,         "Diamond",         "Raw Diamond",            "An uncut raw diamond. A local electronics and valuables trader might pay handsomely for it.",                                     2u,  72u,  1u, 8u, 1u, 5000u, 0u, TRUE,  FALSE, FALSE, FALSE, TRUE,  FALSE },
			{ ITEM_RAW_OIL,             "Raw Oil",         "Raw Oil",                "A container of crude oil extracted in the Caucasus fields. Valuable to the right trader.",                                        3u,  73u,  1u, 8u, 1u, 1500u, 0u, TRUE,  FALSE, FALSE, FALSE, TRUE,  FALSE },
			{ ITEM_WARLORD_PASSPORT,    "Passport",        "Warlord Passport",       "This passport identifies the assassin responsible for the murder of Kamal's father.",                                             4u,  93u,  1u, 2u, 0u,   20u, 0u, TRUE,  FALSE, FALSE, TRUE,  FALSE, FALSE },
			{ ITEM_NEWS_ARTICLE,        "Article",         "News Article",           "A newspaper clipping detailing evidence in a Sicilian mob murder case.",                                                          5u,  93u,  1u, 4u, 0u,  100u, 0u, TRUE,  FALSE, FALSE, TRUE,  FALSE, FALSE },
			{ ITEM_SECRET_DOCUMENTS,    "Documents",       "Secret Documents",       "Encrypted military documents regarding operations in the Renegade Republic. Inspect with a knife or decrypt with the code.",      6u,  56u,  2u, 4u, 0u,  500u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_STAGE_LIGHT,         "Stage Light",     "Stage Light",            "A heavy high-intensity stage spotlight salvaged from a local media studio.",                                                      7u,  82u, 50u, 1u, 2u,  850u, 0u, TRUE,  FALSE, TRUE,  TRUE,  TRUE,  FALSE },
			{ ITEM_INFO_1,              "Info 1",          "Information 1",          "A data diskette containing local intel. Combine with a Laptop to read its files.",                                                8u,  59u,  1u, 1u, 0u, 1000u, 2u, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_INFO_2,              "Info 2",          "Information 2",          "A data diskette containing local intel. Combine with a Laptop to read its files.",                                                9u,  59u,  1u, 1u, 0u, 2000u, 3u, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_INFO_3,              "Info 3",          "Information 3",          "A data diskette containing local intel. Combine with a Laptop to read its files.",                                               10u,  59u,  1u, 1u, 0u, 3000u, 4u, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_INFO_4,              "Info 4",          "Information 4",          "A data diskette containing high-level intel. Combine with a Laptop to read its files.",                                          11u,  59u,  1u, 1u, 0u, 4000u, 5u, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_DOCUMENT_1,          "Document 1",      "Document 1",             "Decrypted intelligence report (File 1).",                                                                                        12u,  93u,  1u, 1u, 0u,   10u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_DOCUMENT_2,          "Document 2",      "Document 2",             "Decrypted intelligence report (File 2).",                                                                                        13u,  93u,  1u, 1u, 0u,   10u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_DOCUMENT_3,          "Document 3",      "Document 3",             "Decrypted intelligence report (File 3).",                                                                                        14u,  93u,  1u, 1u, 0u,   10u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_DOCUMENT_4,          "Document 4",      "Document 4",             "Decrypted intelligence report (File 4).",                                                                                        15u,  93u,  1u, 1u, 0u,   10u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_DOCUMENT_5,          "Document 5",      "Document 5 (Top Secret)","A classified memo from a high-ranking officer outlining plans to trigger foreign intervention.",                                  16u,  93u,  1u, 1u, 0u,   10u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_CLAIM_DEED,          "Claim Deed",      "Claim Deed",             "This deed confirms Dante Esposito Senior as the owner of a drilling claim in the eastern oilfields. Bears a valid seal.",        17u,  94u,  1u, 1u, 0u,   10u, 0u, TRUE,  FALSE, FALSE, TRUE,  FALSE, FALSE },
			{ ITEM_DECRYPTION_CODE,     "Code",            "Decryption Code",        "A cryptographic key for the Secret Documents. Combine with Secret Documents, then load into a Laptop to decrypt.",               18u,  59u,  1u, 4u, 0u, 2350u, 0u, TRUE,  FALSE, TRUE,  FALSE, FALSE, FALSE },
			{ ITEM_UNCRYPTED_DOCUMENTS, "Uncr. Documents", "Uncrypted Documents",    "Operation 'Securing Income' battle plans signed by Consultant Williams and corporate attorneys.",                                19u,  93u,  2u, 4u, 0u, 3000u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
			{ ITEM_VODKA,               "Vodka",           "Vodka",                  "Strong local vodka. Keeps morale up, disinfects wounds, and can be combined with a Rag to craft a Molotov cocktail.",            20u,  80u,  4u, 4u, 1u,   30u, 2u, FALSE, TRUE,  FALSE, FALSE, TRUE,  FALSE },
			{ ITEM_THERMAL_VISION,      "Thermal Vision",  "Thermal Vision Scope",   "A bulky high-grade thermal imaging rifle scope that highlights warm targets through darkness and concealment.",                  21u,  28u, 10u, 4u, 2u, 3000u, 8u, FALSE, FALSE, TRUE,  TRUE,  TRUE,  TRUE  },
			{ ITEM_PREPARED_DOCUMENTS,  "Keyed Documents", "Keyed Secret Documents", "Secret Documents paired with Ornald's Decryption Code. Combine with a Laptop to produce Uncrypted Documents.",                   22u,  56u,  2u, 1u, 0u,  500u, 0u, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE },
		};

		struct RenegadeRuntime
		{
			BOOLEAN fOptionsApplied;
			BOOLEAN fDataInitialized;
			UINT8 ubQuestGraphicType; // 0 = fallback to vanilla P1ITEMS
			NativeItemResolution native;
		};

		RenegadeRuntime gRuntime = {};

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
		void AsciiToWideBounded(const char* szAscii, CHAR16* pDest, size_t destChars) noexcept
		{
			if (pDest == nullptr || destChars == 0u)
			{
				return;
			}
			pDest[0] = 0;
			if (szAscii == nullptr)
			{
				return;
			}
			size_t i = 0u;
			while (szAscii[i] != '\0' && i + 1u < destChars)
			{
				pDest[i] = static_cast<CHAR16>(static_cast<unsigned char>(szAscii[i]));
				++i;
			}
			pDest[i] = 0;
		}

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

		void AddUniqueId(UINT16* arr, size_t& count, size_t cap, UINT16 id) noexcept
		{
			if (id == 0u || count >= cap)
			{
				return;
			}
			for (size_t i = 0u; i < count; ++i)
			{
				if (arr[i] == id)
				{
					return;
				}
			}
			arr[count++] = id;
		}

		// Scan loaded base-mod Item[] and Merge[] tables once to resolve native Utility Knives,
		// Laptop, Rag, Batteries, and Molotov IDs in a language-independent manner.
		void ResolveNativeModItems(NativeItemResolution& out)
		{
			std::memset(&out, 0, sizeof(out));

			const UINT32 uiLimit = (gMAXITEMS_READ < MAXITEMS) ? gMAXITEMS_READ : MAXITEMS;

			// 1. Always accept universal stock Combat Knife (37) and Crowbar (64) if valid.
			if (COMBAT_KNIFE < uiLimit && (Item[COMBAT_KNIFE].usItemClass & IC_BLADE) != 0u)
			{
				AddUniqueId(out.ausKnives, out.uiNumKnives, MAX_NATIVE_KNIVES, COMBAT_KNIFE);
			}
			if (CROWBAR < uiLimit && Item[CROWBAR].usItemClass != 0u && Item[CROWBAR].usItemClass != IC_NONE)
			{
				AddUniqueId(out.ausKnives, out.uiNumKnives, MAX_NATIVE_KNIVES, CROWBAR);
			}

			// Known native Utility Knife slots across 1.13/IoV/SDO (299), AFS (1308), BRAINMOD (5879/5880).
			const UINT16 kKnownUtilityKnives[] = { 299u, 1308u, 5879u, 5880u };
			for (size_t i = 0u; i < sizeof(kKnownUtilityKnives) / sizeof(kKnownUtilityKnives[0]); ++i)
			{
				const UINT16 id = kKnownUtilityKnives[i];
				if (id < uiLimit && (Item[id].usItemClass & IC_BLADE) != 0u)
				{
					AddUniqueId(out.ausKnives, out.uiNumKnives, MAX_NATIVE_KNIVES, id);
				}
			}

			// 2. Language-independent Molotov + Rag resolution from existing Alcohol (245) merges.
			for (UINT32 m = 0u; m < MAXITEMS; ++m)
			{
				const UINT16 a = Merge[m][0];
				const UINT16 b = Merge[m][1];
				const UINT16 r1 = Merge[m][2];
				if (a == 0u)
				{
					break;
				}
				if ((a == ALCOHOL || b == ALCOHOL) && a != b && r1 > 0u && r1 < uiLimit)
				{
					const UINT16 other = (a == ALCOHOL) ? b : a;
					const UINT32 resCls = Item[r1].usItemClass;
					if ((resCls & (IC_GRENADE | IC_THROWN | IC_BOMB)) != 0u)
					{
						if (out.usMolotov == 0u)
						{
							out.usMolotov = r1;
						}
						if (out.usRag == 0u && other > 0u && other < uiLimit && (Item[other].usItemClass & (IC_MISC | IC_MEDKIT)) != 0u)
						{
							out.usRag = other;
						}
					}
				}
			}

			// 3. Single pass over Item[1..uiLimit) for Batteries, Laptop, Rag, Molotov, and Utility Knives.
			for (UINT32 i = 1u; i < uiLimit; ++i)
			{
				const INVTYPE& it = Item[i];
				if (it.usItemClass == 0u || it.usItemClass == IC_NONE || it.szItemName[0] == 0)
				{
					continue;
				}
				const UINT16 id = static_cast<UINT16>(i);

				// Batteries: language-independent `it.batteries` flag first, plus EN/RU name fallback.
				if ((it.usItemClass & IC_MISC) != 0u && (it.batteries || IsBatteryName(it.szItemName)))
				{
					AddUniqueId(out.ausBatteries, out.uiNumBatteries, MAX_NATIVE_BATTERIES, id);
				}

				// Utility knives by EN/RU name.
				if ((it.usItemClass & IC_BLADE) != 0u && IsUtilityKnifeName(it.szItemName))
				{
					AddUniqueId(out.ausKnives, out.uiNumKnives, MAX_NATIVE_KNIVES, id);
				}

				// Laptop by EN/RU name (must be IC_MISC electronic item).
				if (out.usLaptop == 0u && (it.usItemClass & IC_MISC) != 0u && it.electronic && IsLaptopName(it.szItemName))
				{
					out.usLaptop = id;
				}

				// Rag fallback by EN/RU name if Alcohol merge didn't find it (e.g. BRAINMOD).
				if (out.usRag == 0u && (it.usItemClass & (IC_MISC | IC_MEDKIT)) != 0u && IsRagName(it.szItemName))
				{
					out.usRag = id;
				}

				// Molotov fallback by EN/RU name.
				if (out.usMolotov == 0u && (it.usItemClass & (IC_GRENADE | IC_THROWN | IC_BOMB)) != 0u && IsMolotovName(it.szItemName))
				{
					out.usMolotov = id;
				}
			}

			// 4. Language-independent Laptop fallback for known mod slots (1021=1.13/IoV/SDO, 364=AFS, 338=BRAINMOD).
			if (out.usLaptop == 0u)
			{
				const UINT16 kKnownLaptops[] = { 1021u, 364u, 338u };
				for (size_t i = 0u; i < sizeof(kKnownLaptops) / sizeof(kKnownLaptops[0]); ++i)
				{
					const UINT16 id = kKnownLaptops[i];
					if (id < uiLimit && (Item[id].usItemClass & IC_MISC) != 0u && Item[id].electronic
						&& !Item[id].batteries && !Item[id].metaldetector && !Item[id].xray
						&& !Item[id].walkman && !Item[id].remotetrigger && !Item[id].robotremotecontrol
						&& !Item[id].detonator && !Item[id].remotedetonator)
					{
						out.usLaptop = id;
						break;
					}
				}
			}

			// 5. Fallback to stock BATTERIES (322) if nothing flagged was found.
			if (out.uiNumBatteries == 0u && BATTERIES < uiLimit && (Item[BATTERIES].usItemClass & IC_MISC) != 0u)
			{
				AddUniqueId(out.ausBatteries, out.uiNumBatteries, MAX_NATIVE_BATTERIES, BATTERIES);
			}
		}

		// ---- Optional RenegadeItems.xml localized string overlay parser ----
		struct ItemTextParseCtx
		{
			PARSE_STAGE curElement;
			UINT32 currentDepth;
			UINT32 maxReadDepth;
			CHAR8 szCharData[MAX_CHAR_DATA_LENGTH + 1];
			UINT32 uiCurIndex;
			CHAR16 szItemName[80];
			CHAR16 szLongItemName[80];
			CHAR16 szItemDesc[400];
			BOOLEAN fHasName;
			BOOLEAN fHasLongName;
			BOOLEAN fHasDesc;
		};

		void XMLCALL ItemTextStart(void* userData, const XML_Char* name, const XML_Char**)
		{
			ItemTextParseCtx* p = static_cast<ItemTextParseCtx*>(userData);
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "ITEMLIST") == 0 && p->curElement == ELEMENT_NONE)
				{
					p->curElement = ELEMENT_LIST;
					++p->maxReadDepth;
				}
				else if (std::strcmp(name, "ITEM") == 0 && p->curElement == ELEMENT_LIST)
				{
					p->curElement = ELEMENT;
					p->uiCurIndex = 0u;
					p->szItemName[0] = 0;
					p->szLongItemName[0] = 0;
					p->szItemDesc[0] = 0;
					p->fHasName = FALSE;
					p->fHasLongName = FALSE;
					p->fHasDesc = FALSE;
					++p->maxReadDepth;
				}
				else if (p->curElement == ELEMENT && (
					std::strcmp(name, "uiIndex") == 0 ||
					std::strcmp(name, "szItemName") == 0 ||
					std::strcmp(name, "szLongItemName") == 0 ||
					std::strcmp(name, "szItemDesc") == 0))
				{
					p->curElement = ELEMENT_PROPERTY;
					++p->maxReadDepth;
				}
				p->szCharData[0] = '\0';
			}
			++p->currentDepth;
		}

		void XMLCALL ItemTextCharData(void* userData, const XML_Char* str, int len)
		{
			ItemTextParseCtx* p = static_cast<ItemTextParseCtx*>(userData);
			if (len <= 0)
			{
				return;
			}
			const size_t curLen = std::strlen(p->szCharData);
			if (curLen >= MAX_CHAR_DATA_LENGTH)
			{
				return;
			}
			const size_t copyLen = (std::min)(static_cast<size_t>(len), static_cast<size_t>(MAX_CHAR_DATA_LENGTH) - curLen);
			std::memcpy(p->szCharData + curLen, str, copyLen);
			p->szCharData[curLen + copyLen] = '\0';
		}

		void XMLCALL ItemTextEnd(void* userData, const XML_Char* name)
		{
			ItemTextParseCtx* p = static_cast<ItemTextParseCtx*>(userData);
			if (p->currentDepth > 0u)
			{
				--p->currentDepth;
			}
			if (p->currentDepth <= p->maxReadDepth)
			{
				if (std::strcmp(name, "ITEMLIST") == 0 && p->curElement == ELEMENT_LIST)
				{
					p->curElement = ELEMENT_NONE;
					--p->maxReadDepth;
				}
				else if (std::strcmp(name, "ITEM") == 0 && p->curElement == ELEMENT)
				{
					p->curElement = ELEMENT_LIST;
					--p->maxReadDepth;
					if (p->uiCurIndex >= ITEM_FIRST_QUEST && p->uiCurIndex <= ITEM_LAST_RESERVED && p->uiCurIndex < MAXITEMS)
					{
						INVTYPE& dst = Item[p->uiCurIndex];
						if (p->fHasName)
						{
							std::memcpy(dst.szItemName, p->szItemName, sizeof(dst.szItemName));
							std::memcpy(dst.szBRName, p->szItemName, sizeof(dst.szBRName));
						}
						if (p->fHasLongName)
						{
							std::memcpy(dst.szLongItemName, p->szLongItemName, sizeof(dst.szLongItemName));
							std::memcpy(dst.szBRName, p->szLongItemName, sizeof(dst.szBRName));
						}
						if (p->fHasDesc)
						{
							std::memcpy(dst.szItemDesc, p->szItemDesc, sizeof(dst.szItemDesc));
							std::memcpy(dst.szBRDesc, p->szItemDesc, sizeof(dst.szBRDesc));
						}
					}
				}
				else if (p->curElement == ELEMENT_PROPERTY)
				{
					if (std::strcmp(name, "uiIndex") == 0)
					{
						p->uiCurIndex = static_cast<UINT32>(std::strtoul(p->szCharData, nullptr, 10));
					}
					else if (std::strcmp(name, "szItemName") == 0)
					{
						Utf8ToWideBounded(p->szCharData, p->szItemName, 80u);
						p->fHasName = TRUE;
					}
					else if (std::strcmp(name, "szLongItemName") == 0)
					{
						Utf8ToWideBounded(p->szCharData, p->szLongItemName, 80u);
						p->fHasLongName = TRUE;
					}
					else if (std::strcmp(name, "szItemDesc") == 0)
					{
						Utf8ToWideBounded(p->szCharData, p->szItemDesc, 400u);
						p->fHasDesc = TRUE;
					}
					p->curElement = ELEMENT;
					--p->maxReadDepth;
				}
			}
		}

		void LoadQuestItemStringsFromXml(const CHAR8* szPath)
		{
			if (szPath == nullptr || !FileExists(const_cast<STR>(szPath)))
			{
				return;
			}
			HWFILE hFile = FileOpen(const_cast<STR>(szPath), FILE_ACCESS_READ, FALSE);
			if (!hFile)
			{
				return;
			}
			const UINT32 uiSize = FileGetSize(hFile);
			if (uiSize == 0u)
			{
				FileClose(hFile);
				return;
			}
			std::vector<char> buf(uiSize + 1u, '\0');
			UINT32 uiBytesRead = 0u;
			const BOOLEAN fRead = FileRead(hFile, buf.data(), uiSize, &uiBytesRead);
			FileClose(hFile);
			if (!fRead)
			{
				return;
			}

			XML_Parser parser = XML_ParserCreate(nullptr);
			if (parser == nullptr)
			{
				return;
			}
			ItemTextParseCtx ctx = {};
			XML_SetElementHandler(parser, ItemTextStart, ItemTextEnd);
			XML_SetCharacterDataHandler(parser, ItemTextCharData);
			XML_SetUserData(parser, &ctx);
			XML_Parse(parser, buf.data(), static_cast<int>(uiBytesRead), 1);
			XML_ParserFree(parser);
		}

		void AppendMergeRule(UINT16 usFirst, UINT16 usSecond, UINT16 usRes1, UINT16 usRes2, UINT16 usMergeType, UINT16 usAPCost)
		{
			if (usFirst == 0u || usSecond == 0u)
			{
				return;
			}
			UINT32 uiSlot = 0u;
			while (uiSlot < MAXITEMS && Merge[uiSlot][0] != 0u)
			{
				if (Merge[uiSlot][0] == usFirst && Merge[uiSlot][1] == usSecond)
				{
					// Already registered; update in place.
					break;
				}
				++uiSlot;
			}
			if (uiSlot >= MAXITEMS)
			{
				return;
			}
			std::memset(Merge[uiSlot], 0, sizeof(Merge[uiSlot]));
			Merge[uiSlot][0] = usFirst;
			Merge[uiSlot][1] = usSecond;
			Merge[uiSlot][2] = usRes1;
			Merge[uiSlot][3] = usRes2;
			Merge[uiSlot][4] = usMergeType;
			Merge[uiSlot][5] = usAPCost;
			if (uiSlot + 1u <= MAXITEMS && Merge[uiSlot + 1u][0] != 0u)
			{
				// Updating an existing slot: keep following entries intact.
				return;
			}
			if (uiSlot + 1u <= MAXITEMS)
			{
				Merge[uiSlot + 1u][0] = 0u;
			}
		}

		void AppendDealerInventoryEntry(DEALER_POSSIBLE_INV* pInv, UINT16 usItemId, UINT8 ubOptimalNum)
		{
			if (pInv == nullptr || usItemId == 0u || usItemId >= MAXITEMS)
			{
				return;
			}
			UINT32 uiSlot = 0u;
			while (uiSlot < MAXITEMS && pInv[uiSlot].sItemIndex != LAST_DEALER_ITEM)
			{
				if (static_cast<UINT16>(pInv[uiSlot].sItemIndex) == usItemId)
				{
					if (ubOptimalNum > pInv[uiSlot].ubOptimalNumber)
					{
						pInv[uiSlot].ubOptimalNumber = ubOptimalNum;
					}
					return;
				}
				++uiSlot;
			}
			if (uiSlot >= MAXITEMS)
			{
				return;
			}
			pInv[uiSlot].sItemIndex = static_cast<INT16>(usItemId);
			pInv[uiSlot].ubOptimalNumber = ubOptimalNum;
			pInv[uiSlot].uiIndex = uiSlot;
			pInv[uiSlot + 1u].sItemIndex = LAST_DEALER_ITEM;
			pInv[uiSlot + 1u].ubOptimalNumber = NO_DEALER_ITEM;
		}

		void ConfigureThermalScopeAttachments()
		{
			INVTYPE& scope = Item[ITEM_THERMAL_VISION];
			scope.attachment = TRUE;
			scope.ubAttachmentSystem = 0u; // Works in both OAC & NAS
			scope.metal = TRUE;
			scope.sinks = TRUE;
			scope.repairable = TRUE;
			scope.bReliability = -3;
			scope.bRepairEase = -4;
			scope.aimbonus = 8;
			scope.minrangeforaimbonus = 50;
			scope.percentreadytimeapreduction = -10;
			scope.percentapreduction = -9;
			scope.nightvisionrangebonus = 40;
			scope.dayvisionrangebonus = 20;
			scope.percenttunnelvision = 70;
			scope.thermaloptics = TRUE;

			// Copy NAS/OAC optic slot compatibility & pocket scale directly from the active mod's SNIPERSCOPE (208).
			if (SNIPERSCOPE < gMAXITEMS_READ && Item[SNIPERSCOPE].attachment)
			{
				const INVTYPE& ref = Item[SNIPERSCOPE];
				scope.nasAttachmentClass = ref.nasAttachmentClass;
				scope.nasLayoutClass = ref.nasLayoutClass;
				scope.ulAttachmentPoint = ref.ulAttachmentPoint;
				scope.attachmentclass = ref.attachmentclass;
				scope.ubAttachToPointAPCost = (ref.ubAttachToPointAPCost > 0u) ? ref.ubAttachToPointAPCost : 10u;
				if (ref.ItemSize > 0u)
				{
					scope.ItemSize = ref.ItemSize;
				}
			}

			// Clone OAC Attachment[] entries from SNIPERSCOPE (208) so OAC mode also allows mounting on mod rifles.
			std::vector<UINT16> compatWeapons;
			for (UINT32 i = 0u; i < gMAXATTACHMENTS_READ && i < MAXATTACHMENTS; ++i)
			{
				if (Attachment[i].attachmentIndex == SNIPERSCOPE && Attachment[i].itemIndex > 0u)
				{
					compatWeapons.push_back(Attachment[i].itemIndex);
				}
			}
			if (!compatWeapons.empty())
			{
				for (size_t i = 0u; i < compatWeapons.size() && gMAXATTACHMENTS_READ < MAXATTACHMENTS; ++i)
				{
					AttachmentStruct entry = {};
					entry.attachmentIndex = ITEM_THERMAL_VISION;
					entry.itemIndex = compatWeapons[i];
					entry.APCost = 10u;
					Attachment[gMAXATTACHMENTS_READ] = entry;
					AttachmentBackmap.insert(std::make_pair(entry.itemIndex, entry));
					++gMAXATTACHMENTS_READ;
				}
				// Re-sort Attachment[0..gMAXATTACHMENTS_READ) so FindAttachmentRange binary search stays valid.
				std::sort(Attachment, Attachment + gMAXATTACHMENTS_READ);
			}

			// Register AttachmentInfo[] entry so repair/attach skill checks recognize Thermal Vision Scope.
			UINT32 uiInfoSlot = 0u;
			while (uiInfoSlot < MAXITEMS && AttachmentInfo[uiInfoSlot].usItem != 0u)
			{
				if (AttachmentInfo[uiInfoSlot].usItem == ITEM_THERMAL_VISION)
				{
					return;
				}
				++uiInfoSlot;
			}
			if (uiInfoSlot < MAXITEMS)
			{
				AttachmentInfo[uiInfoSlot].usItem = ITEM_THERMAL_VISION;
				AttachmentInfo[uiInfoSlot].uiItemClass = IC_GUN;
				AttachmentInfo[uiInfoSlot].bAttachmentSkillCheck = NO_CHECK;
				AttachmentInfo[uiInfoSlot].bAttachmentSkillCheckMod = 0;
				AttachmentInfo[uiInfoSlot].uiIndex = uiInfoSlot;
				AttachmentInfo[uiInfoSlot + 1u].usItem = 0u;
			}
		}

		void RegisterQuestItems()
		{
			const UINT16 usMedkitSize = (MEDICKIT < gMAXITEMS_READ) ? Item[MEDICKIT].ItemSize : 18u;
			const UINT16 usLocksmithSize = (LOCKSMITHKIT < gMAXITEMS_READ) ? Item[LOCKSMITHKIT].ItemSize : 12u;

			// Determine highest slot we will populate (include fallback Laptop/Rag only if base mod lacked them).
			UINT32 uiHighestSlot = ITEM_LAST_GENERATED;
			const BOOLEAN fNeedFallbackLaptop = (gRuntime.native.usLaptop == 0u) ? TRUE : FALSE;
			const BOOLEAN fNeedFallbackRag = (gRuntime.native.usRag == 0u) ? TRUE : FALSE;
			if (fNeedFallbackLaptop)
			{
				uiHighestSlot = (std::max)(uiHighestSlot, static_cast<UINT32>(ITEM_PLACEHOLDER_LAPTOP));
			}
			if (fNeedFallbackRag)
			{
				uiHighestSlot = (std::max)(uiHighestSlot, static_cast<UINT32>(ITEM_PLACEHOLDER_RAG));
			}

			// Fill sparse gap [gMAXITEMS_READ..uiHighestSlot] with IC_NONE so GetArmsDealerItemTypeFromItemNumber never asserts.
			for (UINT32 i = gMAXITEMS_READ; i <= uiHighestSlot && i < MAXITEMS; ++i)
			{
				Item[i] = INVTYPE();
				Item[i].uiIndex = i;
				Item[i].usItemClass = IC_NONE;
				StoreInventory[i][0] = 0u;
				StoreInventory[i][1] = 0u;
				WeaponROF[i] = 0;
			}

			const BOOLEAN fUseCustomSheet = (gRuntime.ubQuestGraphicType >= 4u) ? TRUE : FALSE;
			const UINT8 ubGfxType = fUseCustomSheet ? gRuntime.ubQuestGraphicType : 1u;

			for (size_t i = 0u; i < sizeof(kQuestItemSpecs) / sizeof(kQuestItemSpecs[0]); ++i)
			{
				const QuestItemSpec& spec = kQuestItemSpecs[i];
				INVTYPE& dst = Item[spec.uiIndex];
				dst = INVTYPE();
				StoreInventory[spec.uiIndex][0] = 0u;
				StoreInventory[spec.uiIndex][1] = 0u;
				WeaponROF[spec.uiIndex] = 0;

				dst.uiIndex = spec.uiIndex;
				dst.usItemClass = IC_MISC;
				dst.ubGraphicType = ubGfxType;
				dst.ubGraphicNum = fUseCustomSheet ? spec.usGraphicNum : spec.usFallbackGfx;
				dst.ubWeight = spec.ubWeight;
				dst.ubPerPocket = spec.ubPerPocket;
				dst.ItemSize = ComputeScaledItemSize(usMedkitSize, usLocksmithSize, spec.ubSizeTier);
				dst.usPrice = spec.usPrice;
				dst.ubCoolness = spec.ubCoolness;
				dst.notbuyable = spec.fNotBuyable;
				dst.alcohol = spec.fAlcohol;
				dst.electronic = spec.fElectronic;
				dst.showstatus = spec.fShowStatus;
				dst.damageable = spec.fDamageable;
				dst.unaerodynamic = TRUE;

				AsciiToWideBounded(spec.szItemName, dst.szItemName, 80u);
				AsciiToWideBounded(spec.szLongItemName, dst.szLongItemName, 80u);
				AsciiToWideBounded(spec.szItemDesc, dst.szItemDesc, 400u);
				AsciiToWideBounded(spec.szLongItemName, dst.szBRName, 80u);
				AsciiToWideBounded(spec.szItemDesc, dst.szBRDesc, 400u);
			}

			// Fallback Laptop / Rag generation only if an unusual item mod provides neither.
			if (fNeedFallbackLaptop)
			{
				INVTYPE& dst = Item[ITEM_PLACEHOLDER_LAPTOP];
				dst = INVTYPE();
				dst.uiIndex = ITEM_PLACEHOLDER_LAPTOP;
				dst.usItemClass = IC_MISC;
				dst.ubGraphicType = ubGfxType;
				dst.ubGraphicNum = fUseCustomSheet ? 22u : 203u;
				dst.ubWeight = 30u;
				dst.ubPerPocket = 1u;
				dst.ItemSize = ComputeScaledItemSize(usMedkitSize, usLocksmithSize, 2u);
				dst.usPrice = 1000u;
				dst.ubCoolness = 6u;
				dst.electronic = TRUE;
				dst.metal = TRUE;
				dst.waterdamages = TRUE;
				AsciiToWideBounded("Laptop", dst.szItemName, 80u);
				AsciiToWideBounded("Laptop", dst.szLongItemName, 80u);
				AsciiToWideBounded("A rugged field laptop used to read and decrypt data diskettes.", dst.szItemDesc, 400u);
				AsciiToWideBounded("Laptop", dst.szBRName, 80u);
				AsciiToWideBounded("A rugged field laptop.", dst.szBRDesc, 400u);
				gRuntime.native.usLaptop = ITEM_PLACEHOLDER_LAPTOP;
			}
			if (fNeedFallbackRag)
			{
				INVTYPE& dst = Item[ITEM_PLACEHOLDER_RAG];
				dst = INVTYPE();
				dst.uiIndex = ITEM_PLACEHOLDER_RAG;
				dst.usItemClass = IC_MISC;
				dst.ubGraphicType = ubGfxType;
				dst.ubGraphicNum = fUseCustomSheet ? 23u : 204u;
				dst.ubWeight = 1u;
				dst.ubPerPocket = 6u;
				dst.ItemSize = ComputeScaledItemSize(usMedkitSize, usLocksmithSize, 1u);
				dst.usPrice = 1u;
				dst.ubCoolness = 1u;
				AsciiToWideBounded("Rag", dst.szItemName, 80u);
				AsciiToWideBounded("Rag", dst.szLongItemName, 80u);
				AsciiToWideBounded("A torn scrap of cloth.", dst.szItemDesc, 400u);
				AsciiToWideBounded("Rag", dst.szBRName, 80u);
				AsciiToWideBounded("A torn scrap of cloth.", dst.szBRDesc, 400u);
				gRuntime.native.usRag = ITEM_PLACEHOLDER_RAG;
			}

			if (uiHighestSlot + 1u > gMAXITEMS_READ)
			{
				gMAXITEMS_READ = uiHighestSlot + 1u;
			}

			// Overlay external EN and localized (e.g. Russian) RenegadeItems.xml strings if present.
			LoadQuestItemStringsFromXml("TableData\\Renegade\\RenegadeItems.xml");
			const char* szLangPrefix = GetLanguagePrefixStr();
			if (szLangPrefix[0] != '\0')
			{
				CHAR8 szLocPath[MAX_PATH];
				const int n = std::snprintf(szLocPath, sizeof(szLocPath), "TableData\\Renegade\\%sRenegadeItems.xml", szLangPrefix);
				if (n > 0 && static_cast<size_t>(n) < sizeof(szLocPath))
				{
					LoadQuestItemStringsFromXml(szLocPath);
				}
			}

			// Configure Thermal Vision Scope optics & NAS/OAC rifle attachment compatibility.
			ConfigureThermalScopeAttachments();

			// Make Thermal Vision Scope available in Bobby Ray's (high progress, matching RR coolness 8-9).
			StoreInventory[ITEM_THERMAL_VISION][0] = 1u;
			StoreInventory[ITEM_THERMAL_VISION][1] = 1u;
		}

		void RegisterQuestMerges()
		{
			// 1. Opening Wooden Chest -> Claim Deed, and inspecting Secret Documents -> Document 5 (Top Secret),
			//    using any resolved native Utility Knife, Multitool Knife, Combat Knife, or Crowbar.
			for (size_t i = 0u; i < gRuntime.native.uiNumKnives; ++i)
			{
				const UINT16 usTool = gRuntime.native.ausKnives[i];
				AppendMergeRule(usTool, ITEM_WOODEN_CHEST, ITEM_CLAIM_DEED, usTool, USE_ITEM, 0u);
				AppendMergeRule(ITEM_WOODEN_CHEST, usTool, ITEM_CLAIM_DEED, usTool, USE_ITEM, 0u);
				AppendMergeRule(usTool, ITEM_SECRET_DOCUMENTS, usTool, ITEM_DOCUMENT_5, USE_ITEM, 5u);
				AppendMergeRule(ITEM_SECRET_DOCUMENTS, usTool, ITEM_DOCUMENT_5, usTool, USE_ITEM, 5u);
			}

			// 2. Decrypting Info1..4 diskettes on the active mod's native Laptop.
			const UINT16 usLaptop = gRuntime.native.usLaptop;
			if (usLaptop != 0u)
			{
				AppendMergeRule(ITEM_INFO_1, usLaptop, ITEM_DOCUMENT_1, usLaptop, USE_ITEM, 8u);
				AppendMergeRule(ITEM_INFO_2, usLaptop, ITEM_DOCUMENT_2, usLaptop, USE_ITEM, 8u);
				AppendMergeRule(ITEM_INFO_3, usLaptop, ITEM_DOCUMENT_3, usLaptop, USE_ITEM, 8u);
				AppendMergeRule(ITEM_INFO_4, usLaptop, ITEM_DOCUMENT_4, usLaptop, USE_ITEM, 8u);
				AppendMergeRule(usLaptop, ITEM_INFO_1, usLaptop, ITEM_DOCUMENT_1, USE_ITEM, 8u);
				AppendMergeRule(usLaptop, ITEM_INFO_2, usLaptop, ITEM_DOCUMENT_2, USE_ITEM, 8u);
				AppendMergeRule(usLaptop, ITEM_INFO_3, usLaptop, ITEM_DOCUMENT_3, USE_ITEM, 8u);
				AppendMergeRule(usLaptop, ITEM_INFO_4, usLaptop, ITEM_DOCUMENT_4, USE_ITEM, 8u);

				// 3. Ornald's 2-step NAS-safe decryption (preserves the player's Laptop):
				//    Step A: Secret Documents + Decryption Code -> Keyed Secret Documents
				//    Step B: Keyed Secret Documents + Laptop    -> Uncrypted Documents + Laptop
				AppendMergeRule(ITEM_DECRYPTION_CODE, ITEM_SECRET_DOCUMENTS, ITEM_PREPARED_DOCUMENTS, 0u, EASY_MERGE, 4u);
				AppendMergeRule(ITEM_SECRET_DOCUMENTS, ITEM_DECRYPTION_CODE, ITEM_PREPARED_DOCUMENTS, 0u, EASY_MERGE, 4u);
				AppendMergeRule(ITEM_PREPARED_DOCUMENTS, usLaptop, ITEM_UNCRYPTED_DOCUMENTS, usLaptop, USE_ITEM, 8u);
				AppendMergeRule(usLaptop, ITEM_PREPARED_DOCUMENTS, usLaptop, ITEM_UNCRYPTED_DOCUMENTS, USE_ITEM, 8u);
			}

			// 4. Vodka + native Rag -> native Molotov Cocktail.
			if (gRuntime.native.usRag != 0u && gRuntime.native.usMolotov != 0u)
			{
				AppendMergeRule(ITEM_VODKA, gRuntime.native.usRag, gRuntime.native.usMolotov, 0u, DESTRUCTION, 5u);
				AppendMergeRule(gRuntime.native.usRag, ITEM_VODKA, gRuntime.native.usMolotov, 0u, DESTRUCTION, 5u);
			}
		}

		void RegisterQuestDealerStock()
		{
			// Bartenders sell RR Intel diskettes and Vodka (matching RR_EN NPCInventory XMLs + Info4 on Herve/Carlo).
			AppendDealerInventoryEntry(gAlbertoInventory, ITEM_INFO_1, 1u);
			AppendDealerInventoryEntry(gAlbertoInventory, ITEM_INFO_2, 1u);
			AppendDealerInventoryEntry(gAlbertoInventory, ITEM_VODKA, 2u);

			AppendDealerInventoryEntry(gCarloInventory, ITEM_INFO_1, 1u);
			AppendDealerInventoryEntry(gCarloInventory, ITEM_INFO_2, 1u);
			AppendDealerInventoryEntry(gCarloInventory, ITEM_INFO_3, 1u);
			AppendDealerInventoryEntry(gCarloInventory, ITEM_INFO_4, 1u);
			AppendDealerInventoryEntry(gCarloInventory, ITEM_VODKA, 2u);

			AppendDealerInventoryEntry(gHerveInventory, ITEM_INFO_1, 1u);
			AppendDealerInventoryEntry(gHerveInventory, ITEM_INFO_2, 1u);
			AppendDealerInventoryEntry(gHerveInventory, ITEM_INFO_3, 1u);
			AppendDealerInventoryEntry(gHerveInventory, ITEM_INFO_4, 1u);
			AppendDealerInventoryEntry(gHerveInventory, ITEM_VODKA, 2u);

			AppendDealerInventoryEntry(gElginInventory, ITEM_VODKA, 4u);
			AppendDealerInventoryEntry(gFrankInventory, ITEM_VODKA, 6u);
			AppendDealerInventoryEntry(gMannyInventory, ITEM_VODKA, 2u);
			AppendDealerInventoryEntry(gPeterInventory, ITEM_VODKA, 4u);

			// Franz buys Raw Diamonds & Raw Oil (optimal=0 -> buys from player) and sells native Laptop.
			AppendDealerInventoryEntry(gFranzInventory, ITEM_RAW_DIAMOND, 0u);
			AppendDealerInventoryEntry(gFranzInventory, ITEM_RAW_OIL, 0u);
			if (gRuntime.native.usLaptop != 0u)
			{
				AppendDealerInventoryEntry(gFranzInventory, gRuntime.native.usLaptop, 1u);
				AppendDealerInventoryEntry(gKeithInventory, gRuntime.native.usLaptop, 1u);
			}
			if (gRuntime.native.usRag != 0u)
			{
				AppendDealerInventoryEntry(gKeithInventory, gRuntime.native.usRag, 2u);
			}

			// Jake can buy/stock Wooden Chest; Tony stocks Thermal Vision Scope (1) for Agent 47's quest.
			AppendDealerInventoryEntry(gJakeInventory, ITEM_WOODEN_CHEST, 1u);
			AppendDealerInventoryEntry(gTonyInventory, ITEM_THERMAL_VISION, 1u);
		}
#endif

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

			void OnApplyExternalOptions() override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				if (gRuntime.fOptionsApplied)
				{
					return;
				}
				gRuntime.fOptionsApplied = TRUE;
				gRuntime.ubQuestGraphicType = 0u;

				// Claim one dedicated P*ITEMS sheet index above the active item mod (e.g. 4 on 1.13/IoV,
				// 7 on AFS, 8 on SDO, 10 on BRAINMOD) so RR icons never collide with any base mod.
				if (FileExists(const_cast<STR>("INTERFACE\\mdrritems.sti"))
					&& FileExists(const_cast<STR>("TILESETS\\0\\smrritems.sti"))
					&& gGameExternalOptions.ubNumPItems < MAX_PITEMS)
				{
					const UINT8 ubSheet = static_cast<UINT8>(gGameExternalOptions.ubNumPItems + 1u);
					if (ubSheet >= 4u && ubSheet <= MAX_PITEMS)
					{
						gRuntime.ubQuestGraphicType = ubSheet;
						gGameExternalOptions.ubNumPItems = ubSheet;
					}
				}
#endif
			}

			void OnTilesetsLoaded() override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				// Ensure base item mod P4..P<N> small item sheets stay registered in Tileset 0 even when
				// Data-Renegade's Ja2Set.dat.xml overrides a base mod's Ja2Set.dat.xml (e.g. SDO/AFS/BRAINMOD).
				const UINT8 ubBaseSheets = (gRuntime.ubQuestGraphicType >= 4u && gGameExternalOptions.ubNumPItems >= gRuntime.ubQuestGraphicType)
					? static_cast<UINT8>(gRuntime.ubQuestGraphicType - 1u)
					: gGameExternalOptions.ubNumPItems;
				for (UINT8 ubSheet = 4u; ubSheet <= ubBaseSheets; ++ubSheet)
				{
					const UINT32 uiTileType = static_cast<UINT32>(P4ITEMS) + static_cast<UINT32>(ubSheet - 4u);
					if (uiTileType < static_cast<UINT32>(NUMBEROFTILETYPES)
						&& gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiTileType][0] == '\0')
					{
						std::snprintf(gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiTileType], 32u, "smp%uitems.sti",
							static_cast<unsigned>(ubSheet));
					}
				}
				if (gRuntime.ubQuestGraphicType >= 4u)
				{
					const UINT32 uiTileType = static_cast<UINT32>(P4ITEMS) + static_cast<UINT32>(gRuntime.ubQuestGraphicType - 4u);
					if (uiTileType < static_cast<UINT32>(NUMBEROFTILETYPES))
					{
						std::strncpy(gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiTileType], "smrritems.sti", 31u);
						gTilesets[TLS_GENERIC_1].TileSurfaceFilenames[uiTileType][31] = '\0';
					}
				}
#endif
			}

			void OnInitGameplayData() override
			{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
				if (gRuntime.fDataInitialized)
				{
					return;
				}
				gRuntime.fDataInitialized = TRUE;
				ResolveNativeModItems(gRuntime.native);
				RegisterQuestItems();
				RegisterQuestMerges();
				RegisterQuestDealerStock();
#endif
			}

			BOOLEAN IsProtectedArrivalItem(UINT16 usItem) const noexcept override
			{
				return IsRenegadeQuestItem(usItem);
			}

			BOOLEAN ResolveCustomItemImagePath(UINT8 ubGraphicType, CampaignMod::ItemImageKind eKind, UINT16 usGraphicNum, CHAR8* szOutPath, UINT32 uiBufSize) const override
			{
				if (szOutPath == nullptr || uiBufSize == 0u || gRuntime.ubQuestGraphicType < 4u || ubGraphicType != gRuntime.ubQuestGraphicType)
				{
					return FALSE;
				}

				int n = -1;
				if (eKind == CampaignMod::ITEM_IMAGE_MD)
				{
					n = std::snprintf(szOutPath, uiBufSize, "INTERFACE\\mdrritems.sti");
				}
				else if (eKind == CampaignMod::ITEM_IMAGE_SM)
				{
					n = std::snprintf(szOutPath, uiBufSize, "TILESETS\\0\\smrritems.sti");
				}
				else if (eKind == CampaignMod::ITEM_IMAGE_BIG)
				{
					n = std::snprintf(szOutPath, uiBufSize, "BIGITEMS\\rritem%02u.sti", static_cast<unsigned>(usGraphicNum));
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
					if (n > 0 && static_cast<UINT32>(n) < uiBufSize && !FileExists(szOutPath))
					{
						// Graceful degradation if a specific BigItems sprite is missing.
						n = std::snprintf(szOutPath, uiBufSize, "BIGITEMS\\p1item56.sti");
					}
#endif
				}
				return (n > 0 && static_cast<UINT32>(n) < uiBufSize) ? TRUE : FALSE;
			}

			UINT16 ResolveMapItemId(UINT16 usItem) const noexcept override
			{
				return ResolvePlaceholderMapItem(usItem, gRuntime.native);
			}

			BOOLEAN MatchesNpcRequiredItem(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem) const noexcept override
			{
				return MatchesRequiredItemWithResolution(ubNPC, sRequiredItem, usGivenItem, gRuntime.native);
			}
		};

		RenegadeMod gRenegadeMod;
	}

	CampaignMod::ICampaignMod* GetCampaignModInstance() noexcept
	{
		return &gRenegadeMod;
	}
}
