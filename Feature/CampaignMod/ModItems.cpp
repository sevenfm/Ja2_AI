#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Feature/CampaignMod/ModItems.h"
#include "Feature/CampaignMod/ModItemsCore.h"
#include "Feature/CampaignMod/ModItemSheet.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
extern "C"
{
#include "lua.h"
#include "lauxlib.h"
}

#include "Arms Dealer Init.h"
#include "ArmsDealerInvInit.h"
#include "Debug Control.h"
#include "expat.h"
#include "FileMan.h"
#include "GameSettings.h"
#include "Item Types.h"
#include "Items.h"
#include "Language Defines.h"
#include "lua_function.h"
#include "lua_state.h"
#include "sgp.h"
#include "SkillCheck.h"
#include "Store Inventory.h"
#include "Weapons.h"
#include "XML.h"
#endif

namespace CampaignMod
{
	namespace ModItems
	{
		namespace
		{
			ModItemsRegistry gRegistry;
			bool gfInitialized = false;

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
			const UINT8 kGraphicTypeModSentinel = 255u;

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

			std::string WideToUtf8(const CHAR16* szWide)
			{
				if (szWide == nullptr || szWide[0] == 0)
				{
					return std::string();
				}
				const int req = WideCharToMultiByte(CP_UTF8, 0, szWide, -1, nullptr, 0, nullptr, nullptr);
				if (req <= 1)
				{
					return std::string();
				}
				std::string out(static_cast<size_t>(req - 1), '\0');
				WideCharToMultiByte(CP_UTF8, 0, szWide, -1, &out[0], req, nullptr, nullptr);
				return out;
			}

			bool EqualsAsciiIgnoreCase(const char* a, const char* b) noexcept
			{
				if (a == nullptr || b == nullptr)
				{
					return false;
				}
				while (*a != '\0' && *b != '\0')
				{
					const unsigned char ca = static_cast<unsigned char>(*a);
					const unsigned char cb = static_cast<unsigned char>(*b);
					const unsigned char la = (ca >= 'A' && ca <= 'Z') ? static_cast<unsigned char>(ca + ('a' - 'A')) : ca;
					const unsigned char lb = (cb >= 'A' && cb <= 'Z') ? static_cast<unsigned char>(cb + ('a' - 'A')) : cb;
					if (la != lb)
					{
						return false;
					}
					++a;
					++b;
				}
				return (*a == '\0' && *b == '\0');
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

			BaseModItemSizes CaptureBaseModItemSizes() noexcept
			{
				BaseModItemSizes sizes = {};
				const UINT32 uiLim = (gMAXITEMS_READ < MAXITEMS) ? gMAXITEMS_READ : MAXITEMS;
				if (LETTER < uiLim) sizes.usLetterSize = Item[LETTER].ItemSize;
				if (LOCKSMITHKIT < uiLim) sizes.usLocksmithSize = Item[LOCKSMITHKIT].ItemSize;
				if (FIRSTAIDKIT < uiLim) sizes.usFirstAidSize = Item[FIRSTAIDKIT].ItemSize;
				if (MEDICKIT < uiLim) sizes.usMedkitSize = Item[MEDICKIT].ItemSize;
				if (GLOCK_17 < uiLim) sizes.usPistolSize = Item[GLOCK_17].ItemSize;
				return sizes;
			}

			void EnsureSparseItemRangeInitialized(UINT32 uiIndex)
			{
				if (uiIndex >= gMAXITEMS_READ && uiIndex < MAXITEMS)
				{
					for (UINT32 uiGap = gMAXITEMS_READ; uiGap < uiIndex; ++uiGap)
					{
						if (Item[uiGap].usItemClass == 0u)
						{
							Item[uiGap] = INVTYPE();
							Item[uiGap].uiIndex = uiGap;
							Item[uiGap].usItemClass = IC_NONE;
							StoreInventory[uiGap][0] = 0u;
							StoreInventory[uiGap][1] = 0u;
							WeaponROF[uiGap] = 0;
						}
					}
					gMAXITEMS_READ = uiIndex + 1u;
				}
			}

			UINT32 ParseItemClassString(const char* szVal) noexcept
			{
				if (szVal == nullptr || szVal[0] == '\0')
				{
					return IC_NONE;
				}
				if (EqualsAsciiIgnoreCase(szVal, "IC_NONE")) return IC_NONE;
				if (EqualsAsciiIgnoreCase(szVal, "IC_GUN")) return IC_GUN;
				if (EqualsAsciiIgnoreCase(szVal, "IC_BLADE")) return IC_BLADE;
				if (EqualsAsciiIgnoreCase(szVal, "IC_THROWING_KNIFE")) return IC_THROWING_KNIFE;
				if (EqualsAsciiIgnoreCase(szVal, "IC_LAUNCHER")) return IC_LAUNCHER;
				if (EqualsAsciiIgnoreCase(szVal, "IC_TENTACLES")) return IC_TENTACLES;
				if (EqualsAsciiIgnoreCase(szVal, "IC_THROWN")) return IC_THROWN;
				if (EqualsAsciiIgnoreCase(szVal, "IC_PUNCH")) return IC_PUNCH;
				if (EqualsAsciiIgnoreCase(szVal, "IC_GRENADE")) return IC_GRENADE;
				if (EqualsAsciiIgnoreCase(szVal, "IC_BOMB")) return IC_BOMB;
				if (EqualsAsciiIgnoreCase(szVal, "IC_AMMO")) return IC_AMMO;
				if (EqualsAsciiIgnoreCase(szVal, "IC_ARMOUR")) return IC_ARMOUR;
				if (EqualsAsciiIgnoreCase(szVal, "IC_MEDKIT")) return IC_MEDKIT;
				if (EqualsAsciiIgnoreCase(szVal, "IC_KIT")) return IC_KIT;
				if (EqualsAsciiIgnoreCase(szVal, "IC_APPLIABLE")) return IC_APPLIABLE;
				if (EqualsAsciiIgnoreCase(szVal, "IC_FACE")) return IC_FACE;
				if (EqualsAsciiIgnoreCase(szVal, "IC_KEY")) return IC_KEY;
				if (EqualsAsciiIgnoreCase(szVal, "IC_LBEGEAR")) return IC_LBEGEAR;
				if (EqualsAsciiIgnoreCase(szVal, "IC_BELTCLIP")) return IC_BELTCLIP;
				if (EqualsAsciiIgnoreCase(szVal, "IC_MISC")) return IC_MISC;
				if (EqualsAsciiIgnoreCase(szVal, "IC_MONEY")) return IC_MONEY;
				if (EqualsAsciiIgnoreCase(szVal, "IC_RANDOMITEM")) return IC_RANDOMITEM;
				return static_cast<UINT32>(std::strtoul(szVal, nullptr, 0));
			}

			bool ParseBoolString(const char* szVal) noexcept
			{
				if (szVal == nullptr || szVal[0] == '\0')
				{
					return false;
				}
				if (EqualsAsciiIgnoreCase(szVal, "true") || EqualsAsciiIgnoreCase(szVal, "yes"))
				{
					return true;
				}
				if (EqualsAsciiIgnoreCase(szVal, "false") || EqualsAsciiIgnoreCase(szVal, "no"))
				{
					return false;
				}
				return (std::strtol(szVal, nullptr, 10) != 0);
			}

			void ResolveGraphicSlot(
				UINT8 ubRequestedType,
				UINT16 usRequestedNum,
				bool fHasFallback,
				UINT16 usFallbackNum,
				UINT8& outType,
				UINT16& outNum)
			{
				if (ubRequestedType == kGraphicTypeModSentinel)
				{
					if (ModItemSheet::IsActive() && (!fHasFallback || ModItemSheet::HasBigItemSprite(usRequestedNum)))
					{
						outType = ModItemSheet::GetGraphicType();
						outNum = usRequestedNum;
					}
					else
					{
						outType = 1u;
						outNum = fHasFallback ? usFallbackNum : 93u;
					}
					return;
				}
				outType = ubRequestedType;
				outNum = usRequestedNum;
			}

			// ---- ModItems.xml parser ----
			struct ModItemXmlEntry
			{
				UINT32 uiIndex;
				INVTYPE item;
				UINT8 ubRequestedGraphicType;
				UINT16 usRequestedGraphicNum;
				UINT16 usFallbackGraphicNum;
				bool fHasFallbackGraphic;
				bool fHasExplicitSize;
				UINT16 usRawItemSize;
				INT8 bSizeTier;
				UINT8 ubBRNew;
				UINT8 ubBRUsed;
				INT16 sBRROF;
				bool fHasBRNew;
				bool fHasBRUsed;
				bool fHasBRROF;
				bool fHasName;
				bool fHasLongName;
				bool fHasDesc;
				bool fHasBRName;
				bool fHasBRDesc;
				bool fProtectedArrival;
			};

			void ResetModItemXmlEntry(ModItemXmlEntry& e)
			{
				e.uiIndex = 0u;
				e.item = INVTYPE();
				e.ubRequestedGraphicType = 1u;
				e.usRequestedGraphicNum = 0u;
				e.usFallbackGraphicNum = 93u;
				e.fHasFallbackGraphic = false;
				e.fHasExplicitSize = false;
				e.usRawItemSize = 0u;
				e.bSizeTier = -1;
				e.ubBRNew = 0u;
				e.ubBRUsed = 0u;
				e.sBRROF = 0;
				e.fHasBRNew = false;
				e.fHasBRUsed = false;
				e.fHasBRROF = false;
				e.fHasName = false;
				e.fHasLongName = false;
				e.fHasDesc = false;
				e.fHasBRName = false;
				e.fHasBRDesc = false;
				e.fProtectedArrival = false;
			}

			struct ModItemsParseCtx
			{
				PARSE_STAGE curElement;
				UINT32 currentDepth;
				UINT32 maxReadDepth;
				CHAR8 szCharData[MAX_CHAR_DATA_LENGTH + 1];
				ModItemXmlEntry cur;
				bool fLocalizedOnly;
				BaseModItemSizes refSizes;
			};

			void CommitModItemXmlEntry(const ModItemXmlEntry& e, bool fLocalizedOnly, const BaseModItemSizes& refSizes)
			{
				if (e.uiIndex == 0u || e.uiIndex >= MAXITEMS)
				{
					return;
				}
				INVTYPE& dst = Item[e.uiIndex];
				if (fLocalizedOnly)
				{
					if (dst.usItemClass == 0u || dst.usItemClass == IC_NONE)
					{
						return;
					}
					if (e.fHasName)
					{
						std::memcpy(dst.szItemName, e.item.szItemName, sizeof(dst.szItemName));
						if (!e.fHasLongName && !e.fHasBRName)
						{
							std::memcpy(dst.szBRName, e.item.szItemName, sizeof(dst.szBRName));
						}
					}
					if (e.fHasLongName)
					{
						std::memcpy(dst.szLongItemName, e.item.szLongItemName, sizeof(dst.szLongItemName));
						if (!e.fHasBRName)
						{
							std::memcpy(dst.szBRName, e.item.szLongItemName, sizeof(dst.szBRName));
						}
					}
					if (e.fHasDesc)
					{
						std::memcpy(dst.szItemDesc, e.item.szItemDesc, sizeof(dst.szItemDesc));
						if (!e.fHasBRDesc)
						{
							std::memcpy(dst.szBRDesc, e.item.szItemDesc, sizeof(dst.szBRDesc));
						}
					}
					if (e.fHasBRName)
					{
						std::memcpy(dst.szBRName, e.item.szBRName, sizeof(dst.szBRName));
					}
					if (e.fHasBRDesc)
					{
						std::memcpy(dst.szBRDesc, e.item.szBRDesc, sizeof(dst.szBRDesc));
					}
					return;
				}

				dst = e.item;
				dst.uiIndex = e.uiIndex;
				if (dst.usItemClass == 0u)
				{
					dst.usItemClass = IC_NONE;
				}

				ResolveGraphicSlot(
					e.ubRequestedGraphicType,
					e.usRequestedGraphicNum,
					e.fHasFallbackGraphic,
					e.usFallbackGraphicNum,
					dst.ubGraphicType,
					dst.ubGraphicNum);

				dst.ItemSize = ResolveModItemSize(
					e.fHasExplicitSize,
					e.usRawItemSize,
					e.bSizeTier,
					dst.usItemClass,
					dst.ubWeight,
					dst.ubPerPocket,
					refSizes);

				if (!e.fHasBRName)
				{
					if (e.fHasLongName)
					{
						std::memcpy(dst.szBRName, dst.szLongItemName, sizeof(dst.szBRName));
					}
					else if (e.fHasName)
					{
						std::memcpy(dst.szBRName, dst.szItemName, sizeof(dst.szBRName));
					}
				}
				if (!e.fHasBRDesc && e.fHasDesc)
				{
					std::memcpy(dst.szBRDesc, dst.szItemDesc, sizeof(dst.szBRDesc));
				}

				StoreInventory[e.uiIndex][0] = e.fHasBRNew ? e.ubBRNew : static_cast<UINT8>(0u);
				StoreInventory[e.uiIndex][1] = e.fHasBRUsed ? e.ubBRUsed : static_cast<UINT8>(0u);
				WeaponROF[e.uiIndex] = e.fHasBRROF ? e.sBRROF : static_cast<INT16>(0);

				if (e.fProtectedArrival)
				{
					gRegistry.ProtectArrivalItem(static_cast<UINT16>(e.uiIndex));
				}

				EnsureSparseItemRangeInitialized(e.uiIndex);
			}

			void XMLCALL ModItemsStart(void* userData, const XML_Char* name, const XML_Char**)
			{
				ModItemsParseCtx* p = static_cast<ModItemsParseCtx*>(userData);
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
						ResetModItemXmlEntry(p->cur);
						++p->maxReadDepth;
					}
					else if (p->curElement == ELEMENT)
					{
						p->curElement = ELEMENT_PROPERTY;
						++p->maxReadDepth;
					}
					p->szCharData[0] = '\0';
				}
				++p->currentDepth;
			}

			void XMLCALL ModItemsCharData(void* userData, const XML_Char* str, int len)
			{
				ModItemsParseCtx* p = static_cast<ModItemsParseCtx*>(userData);
				if (len <= 0 || p->currentDepth > p->maxReadDepth)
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

			void XMLCALL ModItemsEnd(void* userData, const XML_Char* name)
			{
				ModItemsParseCtx* p = static_cast<ModItemsParseCtx*>(userData);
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
						CommitModItemXmlEntry(p->cur, p->fLocalizedOnly, p->refSizes);
					}
					else if (p->curElement == ELEMENT_PROPERTY)
					{
						const char* val = p->szCharData;
						ModItemXmlEntry& cur = p->cur;
						INVTYPE& it = cur.item;

						if (std::strcmp(name, "uiIndex") == 0)
						{
							cur.uiIndex = static_cast<UINT32>(std::strtoul(val, nullptr, 10));
						}
						else if (std::strcmp(name, "szItemName") == 0)
						{
							Utf8ToWideBounded(val, it.szItemName, 80u);
							cur.fHasName = true;
						}
						else if (std::strcmp(name, "szLongItemName") == 0)
						{
							Utf8ToWideBounded(val, it.szLongItemName, 80u);
							cur.fHasLongName = true;
						}
						else if (std::strcmp(name, "szItemDesc") == 0)
						{
							Utf8ToWideBounded(val, it.szItemDesc, 400u);
							cur.fHasDesc = true;
						}
						else if (std::strcmp(name, "szBRName") == 0)
						{
							Utf8ToWideBounded(val, it.szBRName, 80u);
							cur.fHasBRName = true;
						}
						else if (std::strcmp(name, "szBRDesc") == 0)
						{
							Utf8ToWideBounded(val, it.szBRDesc, 400u);
							cur.fHasBRDesc = true;
						}
						else if (!p->fLocalizedOnly)
						{
							if (std::strcmp(name, "usItemClass") == 0) it.usItemClass = ParseItemClassString(val);
							else if (std::strcmp(name, "ubClassIndex") == 0) it.ubClassIndex = static_cast<UINT16>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "ubCursor") == 0) it.ubCursor = static_cast<UINT8>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "ubGraphicType") == 0)
							{
								if (EqualsAsciiIgnoreCase(val, "MOD"))
								{
									cur.ubRequestedGraphicType = kGraphicTypeModSentinel;
								}
								else
								{
									cur.ubRequestedGraphicType = static_cast<UINT8>(std::strtoul(val, nullptr, 10));
								}
							}
							else if (std::strcmp(name, "ubGraphicNum") == 0) cur.usRequestedGraphicNum = static_cast<UINT16>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "usFallbackGraphicNum") == 0)
							{
								cur.usFallbackGraphicNum = static_cast<UINT16>(std::strtoul(val, nullptr, 10));
								cur.fHasFallbackGraphic = true;
							}
							else if (std::strcmp(name, "ubWeight") == 0) it.ubWeight = static_cast<UINT16>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "ubPerPocket") == 0) it.ubPerPocket = static_cast<UINT8>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "ItemSize") == 0)
							{
								cur.usRawItemSize = static_cast<UINT16>(std::strtoul(val, nullptr, 10));
								cur.fHasExplicitSize = true;
							}
							else if (std::strcmp(name, "ubSizeTier") == 0) cur.bSizeTier = static_cast<INT8>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "usPrice") == 0) it.usPrice = static_cast<UINT16>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "ubCoolness") == 0) it.ubCoolness = static_cast<UINT8>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "bReliability") == 0) it.bReliability = static_cast<INT8>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "bRepairEase") == 0) it.bRepairEase = static_cast<INT8>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "usOverheatingCooldownFactor") == 0) it.usOverheatingCooldownFactor = static_cast<FLOAT>(std::strtod(val, nullptr));
							else if (std::strcmp(name, "BR_NewInventory") == 0) { cur.ubBRNew = static_cast<UINT8>(std::strtoul(val, nullptr, 10)); cur.fHasBRNew = true; }
							else if (std::strcmp(name, "BR_UsedInventory") == 0) { cur.ubBRUsed = static_cast<UINT8>(std::strtoul(val, nullptr, 10)); cur.fHasBRUsed = true; }
							else if (std::strcmp(name, "BR_ROF") == 0) { cur.sBRROF = static_cast<INT16>(std::strtol(val, nullptr, 10)); cur.fHasBRROF = true; }
							else if (std::strcmp(name, "nasAttachmentClass") == 0) it.nasAttachmentClass = static_cast<UINT64>(_strtoui64(val, nullptr, 10));
							else if (std::strcmp(name, "nasLayoutClass") == 0) it.nasLayoutClass = static_cast<UINT16>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "ulAvailableAttachmentPoint") == 0) it.ulAvailableAttachmentPoint = static_cast<UINT64>(_strtoui64(val, nullptr, 10));
							else if (std::strcmp(name, "ulAttachmentPoint") == 0) it.ulAttachmentPoint = static_cast<UINT64>(_strtoui64(val, nullptr, 10));
							else if (std::strcmp(name, "ubAttachToPointAPCost") == 0) it.ubAttachToPointAPCost = static_cast<UINT8>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "ubAttachmentSystem") == 0) it.ubAttachmentSystem = static_cast<UINT8>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "aimbonus") == 0) it.aimbonus = static_cast<INT16>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "minrangeforaimbonus") == 0) it.minrangeforaimbonus = static_cast<INT16>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "percentreadytimeapreduction") == 0) it.percentreadytimeapreduction = static_cast<INT16>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "percentapreduction") == 0) it.percentapreduction = static_cast<INT16>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "nightvisionrangebonus") == 0) it.nightvisionrangebonus = static_cast<INT16>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "dayvisionrangebonus") == 0) it.dayvisionrangebonus = static_cast<INT16>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "percenttunnelvision") == 0) it.percenttunnelvision = static_cast<INT16>(std::strtol(val, nullptr, 10));
							else if (std::strcmp(name, "thermaloptics") == 0) it.thermaloptics = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "damageable") == 0) it.damageable = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "repairable") == 0) it.repairable = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "waterdamages") == 0) it.waterdamages = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "metal") == 0) it.metal = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "sinks") == 0) it.sinks = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "showstatus") == 0) it.showstatus = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "hiddenaddon") == 0) it.hiddenaddon = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "twohanded") == 0) it.twohanded = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "notbuyable") == 0) it.notbuyable = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "attachment") == 0) it.attachment = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "biggunlist") == 0) it.biggunlist = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "notineditor") == 0) it.notineditor = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "defaultundroppable") == 0) it.defaultundroppable = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "unaerodynamic") == 0) it.unaerodynamic = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "electronic") == 0) it.electronic = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "alcohol") == 0) it.alcohol = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "inseparable") == 0) it.inseparable = static_cast<UINT8>(std::strtoul(val, nullptr, 10));
							else if (std::strcmp(name, "medical") == 0) it.medical = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "medicalkit") == 0) it.medicalkit = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "walkman") == 0) it.walkman = ParseBoolString(val) ? TRUE : FALSE;
							else if (std::strcmp(name, "protectedArrival") == 0) cur.fProtectedArrival = ParseBoolString(val);
						}

						p->curElement = ELEMENT;
						--p->maxReadDepth;
					}
				}
			}

			void LoadModItemsXmlFile(const CHAR8* szPath, bool fLocalizedOnly)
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
				ModItemsParseCtx ctx = {};
				ctx.fLocalizedOnly = fLocalizedOnly;
				ctx.refSizes = CaptureBaseModItemSizes();
				ResetModItemXmlEntry(ctx.cur);
				XML_SetElementHandler(parser, ModItemsStart, ModItemsEnd);
				XML_SetCharacterDataHandler(parser, ModItemsCharData);
				XML_SetUserData(parser, &ctx);
				XML_Parse(parser, buf.data(), static_cast<int>(uiBytesRead), 1);
				XML_ParserFree(parser);
			}

			// ---- Safe Lua table helpers ----
			bool TableHasField(lua_State* L, int idx, const char* szField)
			{
				if (!lua_istable(L, idx))
				{
					return false;
				}
				lua_getfield(L, idx, szField);
				const bool has = !lua_isnil(L, -1);
				lua_pop(L, 1);
				return has;
			}

			int TableGetInt(lua_State* L, int idx, const char* szField, int iDefault = 0)
			{
				if (!lua_istable(L, idx))
				{
					return iDefault;
				}
				lua_getfield(L, idx, szField);
				const int val = lua_isnil(L, -1) ? iDefault : static_cast<int>(lua_tointeger(L, -1));
				lua_pop(L, 1);
				return val;
			}

			double TableGetNum(lua_State* L, int idx, const char* szField, double dDefault = 0.0)
			{
				if (!lua_istable(L, idx))
				{
					return dDefault;
				}
				lua_getfield(L, idx, szField);
				const double val = lua_isnil(L, -1) ? dDefault : static_cast<double>(lua_tonumber(L, -1));
				lua_pop(L, 1);
				return val;
			}

			bool TableGetBool(lua_State* L, int idx, const char* szField, bool bDefault = false)
			{
				if (!lua_istable(L, idx))
				{
					return bDefault;
				}
				lua_getfield(L, idx, szField);
				bool val = bDefault;
				if (!lua_isnil(L, -1))
				{
					if (lua_isboolean(L, -1))
					{
						val = (lua_toboolean(L, -1) != 0);
					}
					else if (lua_isnumber(L, -1))
					{
						val = (lua_tointeger(L, -1) != 0);
					}
				}
				lua_pop(L, 1);
				return val;
			}

			std::string TableGetString(lua_State* L, int idx, const char* szField)
			{
				if (!lua_istable(L, idx))
				{
					return std::string();
				}
				lua_getfield(L, idx, szField);
				std::string out;
				if (lua_isstring(L, -1))
				{
					const char* s = lua_tostring(L, -1);
					if (s != nullptr)
					{
						out = s;
					}
				}
				lua_pop(L, 1);
				return out;
			}

			std::vector<std::wstring> ReadUtf8StringArrayField(lua_State* L, int tableIdx, const char* szField)
			{
				std::vector<std::wstring> out;
				if (!lua_istable(L, tableIdx))
				{
					return out;
				}
				lua_getfield(L, tableIdx, szField);
				if (lua_istable(L, -1))
				{
					const int arrIdx = lua_gettop(L);
					const size_t n = lua_objlen(L, arrIdx);
					for (size_t i = 1u; i <= n; ++i)
					{
						lua_rawgeti(L, arrIdx, static_cast<int>(i));
						if (lua_isstring(L, -1))
						{
							const char* s = lua_tostring(L, -1);
							if (s != nullptr && s[0] != '\0')
							{
								CHAR16 wbuf[128];
								Utf8ToWideBounded(s, wbuf, 128u);
								out.push_back(std::wstring(wbuf));
							}
						}
						lua_pop(L, 1);
					}
				}
				lua_pop(L, 1);
				return out;
			}

			bool HasNamedItemFlag(const INVTYPE& it, const char* szFlag) noexcept
			{
				if (EqualsAsciiIgnoreCase(szFlag, "batteries")) return it.batteries != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "electronic")) return it.electronic != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "alcohol")) return it.alcohol != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "metal")) return it.metal != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "attachment")) return it.attachment != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "metaldetector")) return it.metaldetector != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "xray")) return it.xray != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "walkman")) return it.walkman != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "remotetrigger")) return it.remotetrigger != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "robotremotecontrol")) return it.robotremotecontrol != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "detonator")) return it.detonator != FALSE;
				if (EqualsAsciiIgnoreCase(szFlag, "remotedetonator")) return it.remotedetonator != FALSE;
				return false;
			}

			DEALER_POSSIBLE_INV* ResolveDealerInventoryArg(lua_State* L, int argIdx)
			{
				if (lua_isnumber(L, argIdx))
				{
					const int iDealer = static_cast<int>(lua_tointeger(L, argIdx));
					if (iDealer >= 0 && iDealer < NUM_ARMS_DEALERS)
					{
						return GetPointerToDealersPossibleInventory(static_cast<UINT8>(iDealer));
					}
					return nullptr;
				}
				if (!lua_isstring(L, argIdx))
				{
					return nullptr;
				}
				const char* szName = lua_tostring(L, argIdx);
				if (szName == nullptr || szName[0] == '\0')
				{
					return nullptr;
				}
				if (EqualsAsciiIgnoreCase(szName, "Tony")) return gTonyInventory;
#ifdef JA2UB
				if (EqualsAsciiIgnoreCase(szName, "Betty")) return gBettyInventory;
				if (EqualsAsciiIgnoreCase(szName, "Raul")) return gRaulInventory;
#else
				if (EqualsAsciiIgnoreCase(szName, "Devin")) return gDevinInventory;
				if (EqualsAsciiIgnoreCase(szName, "Perko")) return gPerkoInventory;
#endif
				if (EqualsAsciiIgnoreCase(szName, "Franz")) return gFranzInventory;
				if (EqualsAsciiIgnoreCase(szName, "Keith")) return gKeithInventory;
				if (EqualsAsciiIgnoreCase(szName, "Sam")) return gSamInventory;
				if (EqualsAsciiIgnoreCase(szName, "Jake")) return gJakeInventory;
				if (EqualsAsciiIgnoreCase(szName, "Howard")) return gHowardInventory;
				if (EqualsAsciiIgnoreCase(szName, "Gabby")) return gGabbyInventory;
				if (EqualsAsciiIgnoreCase(szName, "Frank")) return gFrankInventory;
				if (EqualsAsciiIgnoreCase(szName, "Elgin")) return gElginInventory;
				if (EqualsAsciiIgnoreCase(szName, "Manny")) return gMannyInventory;
				if (EqualsAsciiIgnoreCase(szName, "Herve") || EqualsAsciiIgnoreCase(szName, "BarBro1")) return gHerveInventory;
				if (EqualsAsciiIgnoreCase(szName, "Peter") || EqualsAsciiIgnoreCase(szName, "BarBro2")) return gPeterInventory;
				if (EqualsAsciiIgnoreCase(szName, "Alberto") || EqualsAsciiIgnoreCase(szName, "BarBro3")) return gAlbertoInventory;
				if (EqualsAsciiIgnoreCase(szName, "Carlo") || EqualsAsciiIgnoreCase(szName, "BarBro4")) return gCarloInventory;
				if (EqualsAsciiIgnoreCase(szName, "Micky")) return gMickyInventory;
				if (EqualsAsciiIgnoreCase(szName, "Arnie")) return gArnieInventory;
				if (EqualsAsciiIgnoreCase(szName, "Fredo")) return gFredoInventory;
				if (EqualsAsciiIgnoreCase(szName, "Tina")) return gTinaInventory;
				if ((szName[0] == 'A' || szName[0] == 'a') && std::strncmp(szName + 1, "dditional_", 10) == 0)
				{
					const int idx = std::atoi(szName + 11);
					if (idx >= 1 && idx <= ADDITIONAL_ARMS_DEALERS)
					{
						return gArmsDealerAdditional[idx - 1];
					}
				}
				return nullptr;
			}

			// ---- Lua C Bindings ----
			int LuaModGetGraphicType(lua_State* L)
			{
				lua_pushinteger(L, static_cast<lua_Integer>(ModItemSheet::GetGraphicType()));
				return 1;
			}

			int LuaModHasBigItemSprite(lua_State* L)
			{
				const int iNum = static_cast<int>(luaL_optinteger(L, 1, -1));
				const BOOLEAN fHas = (iNum >= 0 && iNum <= 65535)
					? ModItemSheet::HasBigItemSprite(static_cast<UINT16>(iNum))
					: FALSE;
				lua_pushboolean(L, fHas ? 1 : 0);
				return 1;
			}

			int LuaModSetItem(lua_State* L)
			{
				if (!lua_istable(L, 1))
				{
					return 0;
				}
				int iIdx = TableGetInt(L, 1, "uiIndex", 0);
				if (iIdx <= 0)
				{
					iIdx = TableGetInt(L, 1, "Index", 0);
				}
				if (iIdx <= 0 || iIdx >= MAXITEMS)
				{
					return 0;
				}

				ModItemXmlEntry e;
				ResetModItemXmlEntry(e);
				e.uiIndex = static_cast<UINT32>(iIdx);
				INVTYPE& it = e.item;

				if (TableHasField(L, 1, "usItemClass"))
				{
					lua_getfield(L, 1, "usItemClass");
					if (lua_isstring(L, -1) && !lua_isnumber(L, -1))
					{
						it.usItemClass = ParseItemClassString(lua_tostring(L, -1));
					}
					else
					{
						it.usItemClass = static_cast<UINT32>(lua_tonumber(L, -1));
					}
					lua_pop(L, 1);
				}
				if (TableHasField(L, 1, "ubClassIndex")) it.ubClassIndex = static_cast<UINT16>(TableGetInt(L, 1, "ubClassIndex"));
				if (TableHasField(L, 1, "ubCursor")) it.ubCursor = static_cast<UINT8>(TableGetInt(L, 1, "ubCursor"));
				if (TableHasField(L, 1, "ubGraphicType"))
				{
					lua_getfield(L, 1, "ubGraphicType");
					if (lua_isstring(L, -1) && EqualsAsciiIgnoreCase(lua_tostring(L, -1), "MOD"))
					{
						e.ubRequestedGraphicType = kGraphicTypeModSentinel;
					}
					else
					{
						e.ubRequestedGraphicType = static_cast<UINT8>(lua_tointeger(L, -1));
					}
					lua_pop(L, 1);
				}
				if (TableHasField(L, 1, "ubGraphicNum")) e.usRequestedGraphicNum = static_cast<UINT16>(TableGetInt(L, 1, "ubGraphicNum"));
				if (TableHasField(L, 1, "usFallbackGraphicNum"))
				{
					e.usFallbackGraphicNum = static_cast<UINT16>(TableGetInt(L, 1, "usFallbackGraphicNum"));
					e.fHasFallbackGraphic = true;
				}
				if (TableHasField(L, 1, "ubWeight")) it.ubWeight = static_cast<UINT16>(TableGetInt(L, 1, "ubWeight"));
				if (TableHasField(L, 1, "ubPerPocket")) it.ubPerPocket = static_cast<UINT8>(TableGetInt(L, 1, "ubPerPocket"));
				if (TableHasField(L, 1, "ItemSize"))
				{
					e.usRawItemSize = static_cast<UINT16>(TableGetInt(L, 1, "ItemSize"));
					e.fHasExplicitSize = true;
				}
				if (TableHasField(L, 1, "ubSizeTier")) e.bSizeTier = static_cast<INT8>(TableGetInt(L, 1, "ubSizeTier", -1));
				if (TableHasField(L, 1, "usPrice")) it.usPrice = static_cast<UINT16>(TableGetInt(L, 1, "usPrice"));
				if (TableHasField(L, 1, "ubCoolness")) it.ubCoolness = static_cast<UINT8>(TableGetInt(L, 1, "ubCoolness"));
				if (TableHasField(L, 1, "bReliability")) it.bReliability = static_cast<INT8>(TableGetInt(L, 1, "bReliability"));
				if (TableHasField(L, 1, "bRepairEase")) it.bRepairEase = static_cast<INT8>(TableGetInt(L, 1, "bRepairEase"));
				if (TableHasField(L, 1, "usOverheatingCooldownFactor")) it.usOverheatingCooldownFactor = static_cast<FLOAT>(TableGetNum(L, 1, "usOverheatingCooldownFactor", 100.0));
				if (TableHasField(L, 1, "BR_NewInventory")) { e.ubBRNew = static_cast<UINT8>(TableGetInt(L, 1, "BR_NewInventory")); e.fHasBRNew = true; }
				if (TableHasField(L, 1, "BR_UsedInventory")) { e.ubBRUsed = static_cast<UINT8>(TableGetInt(L, 1, "BR_UsedInventory")); e.fHasBRUsed = true; }
				if (TableHasField(L, 1, "BR_ROF")) { e.sBRROF = static_cast<INT16>(TableGetInt(L, 1, "BR_ROF")); e.fHasBRROF = true; }

				if (TableHasField(L, 1, "nasAttachmentClass")) it.nasAttachmentClass = static_cast<UINT64>(TableGetNum(L, 1, "nasAttachmentClass"));
				if (TableHasField(L, 1, "nasLayoutClass")) it.nasLayoutClass = static_cast<UINT16>(TableGetInt(L, 1, "nasLayoutClass"));
				if (TableHasField(L, 1, "ulAvailableAttachmentPoint")) it.ulAvailableAttachmentPoint = static_cast<UINT64>(TableGetNum(L, 1, "ulAvailableAttachmentPoint"));
				if (TableHasField(L, 1, "ulAttachmentPoint")) it.ulAttachmentPoint = static_cast<UINT64>(TableGetNum(L, 1, "ulAttachmentPoint"));
				if (TableHasField(L, 1, "ubAttachToPointAPCost")) it.ubAttachToPointAPCost = static_cast<UINT8>(TableGetInt(L, 1, "ubAttachToPointAPCost"));
				if (TableHasField(L, 1, "ubAttachmentSystem")) it.ubAttachmentSystem = static_cast<UINT8>(TableGetInt(L, 1, "ubAttachmentSystem"));
				if (TableHasField(L, 1, "aimbonus")) it.aimbonus = static_cast<INT16>(TableGetInt(L, 1, "aimbonus"));
				if (TableHasField(L, 1, "minrangeforaimbonus")) it.minrangeforaimbonus = static_cast<INT16>(TableGetInt(L, 1, "minrangeforaimbonus"));
				if (TableHasField(L, 1, "percentreadytimeapreduction")) it.percentreadytimeapreduction = static_cast<INT16>(TableGetInt(L, 1, "percentreadytimeapreduction"));
				if (TableHasField(L, 1, "percentapreduction")) it.percentapreduction = static_cast<INT16>(TableGetInt(L, 1, "percentapreduction"));
				if (TableHasField(L, 1, "nightvisionrangebonus")) it.nightvisionrangebonus = static_cast<INT16>(TableGetInt(L, 1, "nightvisionrangebonus"));
				if (TableHasField(L, 1, "dayvisionrangebonus")) it.dayvisionrangebonus = static_cast<INT16>(TableGetInt(L, 1, "dayvisionrangebonus"));
				if (TableHasField(L, 1, "percenttunnelvision")) it.percenttunnelvision = static_cast<INT16>(TableGetInt(L, 1, "percenttunnelvision"));
				if (TableHasField(L, 1, "thermaloptics")) it.thermaloptics = TableGetBool(L, 1, "thermaloptics") ? TRUE : FALSE;

				if (TableHasField(L, 1, "damageable")) it.damageable = TableGetBool(L, 1, "damageable") ? TRUE : FALSE;
				if (TableHasField(L, 1, "repairable")) it.repairable = TableGetBool(L, 1, "repairable") ? TRUE : FALSE;
				if (TableHasField(L, 1, "waterdamages")) it.waterdamages = TableGetBool(L, 1, "waterdamages") ? TRUE : FALSE;
				if (TableHasField(L, 1, "metal")) it.metal = TableGetBool(L, 1, "metal") ? TRUE : FALSE;
				if (TableHasField(L, 1, "sinks")) it.sinks = TableGetBool(L, 1, "sinks") ? TRUE : FALSE;
				if (TableHasField(L, 1, "showstatus")) it.showstatus = TableGetBool(L, 1, "showstatus") ? TRUE : FALSE;
				if (TableHasField(L, 1, "hiddenaddon")) it.hiddenaddon = TableGetBool(L, 1, "hiddenaddon") ? TRUE : FALSE;
				if (TableHasField(L, 1, "twohanded")) it.twohanded = TableGetBool(L, 1, "twohanded") ? TRUE : FALSE;
				if (TableHasField(L, 1, "notbuyable")) it.notbuyable = TableGetBool(L, 1, "notbuyable") ? TRUE : FALSE;
				if (TableHasField(L, 1, "attachment")) it.attachment = TableGetBool(L, 1, "attachment") ? TRUE : FALSE;
				if (TableHasField(L, 1, "biggunlist")) it.biggunlist = TableGetBool(L, 1, "biggunlist") ? TRUE : FALSE;
				if (TableHasField(L, 1, "notineditor")) it.notineditor = TableGetBool(L, 1, "notineditor") ? TRUE : FALSE;
				if (TableHasField(L, 1, "defaultundroppable")) it.defaultundroppable = TableGetBool(L, 1, "defaultundroppable") ? TRUE : FALSE;
				if (TableHasField(L, 1, "unaerodynamic")) it.unaerodynamic = TableGetBool(L, 1, "unaerodynamic") ? TRUE : FALSE;
				if (TableHasField(L, 1, "electronic")) it.electronic = TableGetBool(L, 1, "electronic") ? TRUE : FALSE;
				if (TableHasField(L, 1, "alcohol")) it.alcohol = TableGetBool(L, 1, "alcohol") ? TRUE : FALSE;
				if (TableHasField(L, 1, "inseparable")) it.inseparable = static_cast<UINT8>(TableGetInt(L, 1, "inseparable", 0));
				if (TableHasField(L, 1, "medical")) it.medical = TableGetBool(L, 1, "medical") ? TRUE : FALSE;
				if (TableHasField(L, 1, "medicalkit")) it.medicalkit = TableGetBool(L, 1, "medicalkit") ? TRUE : FALSE;
				if (TableHasField(L, 1, "walkman")) it.walkman = TableGetBool(L, 1, "walkman") ? TRUE : FALSE;
				if (TableHasField(L, 1, "protectedArrival")) e.fProtectedArrival = TableGetBool(L, 1, "protectedArrival");

				if (TableHasField(L, 1, "szItemName")) { Utf8ToWideBounded(TableGetString(L, 1, "szItemName").c_str(), it.szItemName, 80u); e.fHasName = true; }
				if (TableHasField(L, 1, "szLongItemName")) { Utf8ToWideBounded(TableGetString(L, 1, "szLongItemName").c_str(), it.szLongItemName, 80u); e.fHasLongName = true; }
				if (TableHasField(L, 1, "szItemDesc")) { Utf8ToWideBounded(TableGetString(L, 1, "szItemDesc").c_str(), it.szItemDesc, 400u); e.fHasDesc = true; }
				if (TableHasField(L, 1, "szBRName")) { Utf8ToWideBounded(TableGetString(L, 1, "szBRName").c_str(), it.szBRName, 80u); e.fHasBRName = true; }
				if (TableHasField(L, 1, "szBRDesc")) { Utf8ToWideBounded(TableGetString(L, 1, "szBRDesc").c_str(), it.szBRDesc, 400u); e.fHasBRDesc = true; }

				CommitModItemXmlEntry(e, false, CaptureBaseModItemSizes());
				return 0;
			}

			int LuaModSetWeapon(lua_State* L)
			{
				if (!lua_istable(L, 1))
				{
					return 0;
				}
				int iIdx = TableGetInt(L, 1, "uiIndex", 0);
				if (iIdx <= 0)
				{
					iIdx = TableGetInt(L, 1, "Index", 0);
				}
				if (iIdx <= 0 || iIdx >= MAXITEMS)
				{
					return 0;
				}

				const UINT32 uiIndex = static_cast<UINT32>(iIdx);
				WEAPONTYPE& dst = Weapon[uiIndex];
				dst = WEAPONTYPE();
				dst.uiIndex = uiIndex;

				if (TableHasField(L, 1, "ubWeaponClass")) dst.ubWeaponClass = static_cast<UINT8>(TableGetInt(L, 1, "ubWeaponClass"));
				if (TableHasField(L, 1, "ubWeaponType")) dst.ubWeaponType = static_cast<UINT8>(TableGetInt(L, 1, "ubWeaponType"));
				if (TableHasField(L, 1, "ubCalibre")) dst.ubCalibre = static_cast<UINT8>(TableGetInt(L, 1, "ubCalibre"));
				if (TableHasField(L, 1, "ubReadyTime")) dst.ubReadyTime = static_cast<UINT8>(TableGetInt(L, 1, "ubReadyTime"));
				if (TableHasField(L, 1, "ubShotsPer4Turns")) dst.ubShotsPer4Turns = static_cast<FLOAT>(TableGetNum(L, 1, "ubShotsPer4Turns"));
				if (TableHasField(L, 1, "ubShotsPerBurst")) dst.ubShotsPerBurst = static_cast<UINT8>(TableGetInt(L, 1, "ubShotsPerBurst"));
				if (TableHasField(L, 1, "ubBurstPenalty")) dst.ubBurstPenalty = static_cast<UINT8>(TableGetInt(L, 1, "ubBurstPenalty"));
				if (TableHasField(L, 1, "ubBulletSpeed")) dst.ubBulletSpeed = static_cast<UINT8>(TableGetInt(L, 1, "ubBulletSpeed"));
				if (TableHasField(L, 1, "ubImpact")) dst.ubImpact = static_cast<UINT8>(TableGetInt(L, 1, "ubImpact"));
				if (TableHasField(L, 1, "ubDeadliness")) dst.ubDeadliness = static_cast<UINT8>(TableGetInt(L, 1, "ubDeadliness"));
				if (TableHasField(L, 1, "bAccuracy")) dst.bAccuracy = static_cast<INT8>(TableGetInt(L, 1, "bAccuracy"));
				if (TableHasField(L, 1, "nAccuracy")) dst.nAccuracy = static_cast<INT8>(TableGetInt(L, 1, "nAccuracy"));
				if (TableHasField(L, 1, "ubMagSize")) dst.ubMagSize = static_cast<UINT16>(TableGetInt(L, 1, "ubMagSize"));
				if (TableHasField(L, 1, "usRange")) dst.usRange = static_cast<UINT16>(TableGetInt(L, 1, "usRange"));
				if (TableHasField(L, 1, "usReloadDelay")) dst.usReloadDelay = static_cast<UINT16>(TableGetInt(L, 1, "usReloadDelay"));
				if (TableHasField(L, 1, "BurstAniDelay")) dst.sAniDelay = static_cast<INT16>(TableGetInt(L, 1, "BurstAniDelay"));
				if (TableHasField(L, 1, "ubAttackVolume")) dst.ubAttackVolume = static_cast<UINT8>(TableGetInt(L, 1, "ubAttackVolume"));
				if (TableHasField(L, 1, "ubHitVolume")) dst.ubHitVolume = static_cast<UINT8>(TableGetInt(L, 1, "ubHitVolume"));
				if (TableHasField(L, 1, "sSound")) dst.sSound = static_cast<UINT16>(TableGetInt(L, 1, "sSound"));
				if (TableHasField(L, 1, "sBurstSound")) dst.sBurstSound = static_cast<UINT16>(TableGetInt(L, 1, "sBurstSound"));
				if (TableHasField(L, 1, "sSilencedBurstSound")) dst.sSilencedBurstSound = static_cast<UINT16>(TableGetInt(L, 1, "sSilencedBurstSound"));
				if (TableHasField(L, 1, "sReloadSound")) dst.sReloadSound = static_cast<UINT16>(TableGetInt(L, 1, "sReloadSound"));
				if (TableHasField(L, 1, "sLocknLoadSound")) dst.sLocknLoadSound = static_cast<UINT16>(TableGetInt(L, 1, "sLocknLoadSound"));
				if (TableHasField(L, 1, "ManualReloadSound")) dst.ManualReloadSound = static_cast<UINT16>(TableGetInt(L, 1, "ManualReloadSound"));
				if (TableHasField(L, 1, "bBurstAP")) dst.bBurstAP = static_cast<UINT8>(TableGetInt(L, 1, "bBurstAP"));
				if (TableHasField(L, 1, "APsToReload")) dst.APsToReload = static_cast<UINT8>(TableGetInt(L, 1, "APsToReload"));
				if (TableHasField(L, 1, "swapClips")) dst.swapClips = TableGetBool(L, 1, "swapClips") ? TRUE : FALSE;
				if (TableHasField(L, 1, "maxdistformessydeath")) dst.maxdistformessydeath = static_cast<UINT8>(TableGetInt(L, 1, "maxdistformessydeath"));
				if (TableHasField(L, 1, "usOverheatingJamThreshold")) dst.usOverheatingJamThreshold = static_cast<FLOAT>(TableGetNum(L, 1, "usOverheatingJamThreshold"));
				if (TableHasField(L, 1, "usOverheatingDamageThreshold")) dst.usOverheatingDamageThreshold = static_cast<FLOAT>(TableGetNum(L, 1, "usOverheatingDamageThreshold"));
				if (TableHasField(L, 1, "usOverheatingSingleShotTemperature")) dst.usOverheatingSingleShotTemperature = static_cast<FLOAT>(TableGetNum(L, 1, "usOverheatingSingleShotTemperature"));
				return 0;
			}

			int LuaModGetItem(lua_State* L)
			{
				const int iIdx = static_cast<int>(luaL_optinteger(L, 1, 0));
				const UINT32 uiLimit = (gMAXITEMS_READ < MAXITEMS) ? gMAXITEMS_READ : MAXITEMS;
				if (iIdx <= 0 || static_cast<UINT32>(iIdx) >= uiLimit)
				{
					lua_pushnil(L);
					return 1;
				}
				const INVTYPE& it = Item[iIdx];
				if (it.usItemClass == 0u || it.usItemClass == IC_NONE)
				{
					lua_pushnil(L);
					return 1;
				}

				lua_newtable(L);
				lua_pushinteger(L, iIdx); lua_setfield(L, -2, "index");
				lua_pushnumber(L, static_cast<lua_Number>(it.usItemClass)); lua_setfield(L, -2, "itemClass");
				const std::string nameUtf8 = WideToUtf8(it.szItemName);
				const std::string longUtf8 = WideToUtf8(it.szLongItemName);
				lua_pushstring(L, nameUtf8.c_str()); lua_setfield(L, -2, "name");
				lua_pushstring(L, longUtf8.c_str()); lua_setfield(L, -2, "longName");
				lua_pushinteger(L, it.ubWeight); lua_setfield(L, -2, "weight");
				lua_pushinteger(L, it.ubPerPocket); lua_setfield(L, -2, "perPocket");
				lua_pushinteger(L, it.ItemSize); lua_setfield(L, -2, "size");
				lua_pushinteger(L, it.usPrice); lua_setfield(L, -2, "price");
				lua_pushinteger(L, it.ubCoolness); lua_setfield(L, -2, "coolness");
				lua_pushboolean(L, it.electronic ? 1 : 0); lua_setfield(L, -2, "electronic");
				lua_pushboolean(L, it.batteries ? 1 : 0); lua_setfield(L, -2, "batteries");
				lua_pushboolean(L, it.alcohol ? 1 : 0); lua_setfield(L, -2, "alcohol");
				lua_pushboolean(L, it.metal ? 1 : 0); lua_setfield(L, -2, "metal");
				lua_pushboolean(L, it.attachment ? 1 : 0); lua_setfield(L, -2, "attachment");
				lua_pushboolean(L, it.metaldetector ? 1 : 0); lua_setfield(L, -2, "metaldetector");
				lua_pushboolean(L, it.xray ? 1 : 0); lua_setfield(L, -2, "xray");
				lua_pushboolean(L, it.walkman ? 1 : 0); lua_setfield(L, -2, "walkman");
				lua_pushboolean(L, it.remotetrigger ? 1 : 0); lua_setfield(L, -2, "remotetrigger");
				lua_pushboolean(L, it.robotremotecontrol ? 1 : 0); lua_setfield(L, -2, "robotremotecontrol");
				lua_pushboolean(L, it.detonator ? 1 : 0); lua_setfield(L, -2, "detonator");
				lua_pushboolean(L, it.remotedetonator ? 1 : 0); lua_setfield(L, -2, "remotedetonator");
				return 1;
			}

			int LuaModFindItems(lua_State* L)
			{
				lua_newtable(L);
				if (!lua_istable(L, 1))
				{
					return 1;
				}

				const bool fHasClassMask = TableHasField(L, 1, "classMask");
				const UINT32 uiClassMask = fHasClassMask ? static_cast<UINT32>(TableGetNum(L, 1, "classMask", 0.0)) : 0u;
				const bool fHasElectronic = TableHasField(L, 1, "electronic");
				const bool fWantElectronic = fHasElectronic ? TableGetBool(L, 1, "electronic") : false;
				const bool fHasBatteries = TableHasField(L, 1, "batteries");
				const bool fWantBatteries = fHasBatteries ? TableGetBool(L, 1, "batteries") : false;
				const int iMaxId = TableGetInt(L, 1, "maxId", 0);

				const std::vector<std::wstring> nameEquals = ReadUtf8StringArrayField(L, 1, "nameEquals");
				const std::vector<std::wstring> nameContains = ReadUtf8StringArrayField(L, 1, "nameContains");
				const std::vector<std::wstring> nameExcludes = ReadUtf8StringArrayField(L, 1, "nameExcludes");

				std::vector<std::string> excludeFlags;
				lua_getfield(L, 1, "excludeFlags");
				if (lua_istable(L, -1))
				{
					const int arrIdx = lua_gettop(L);
					const size_t n = lua_objlen(L, arrIdx);
					for (size_t i = 1u; i <= n; ++i)
					{
						lua_rawgeti(L, arrIdx, static_cast<int>(i));
						if (lua_isstring(L, -1))
						{
							const char* s = lua_tostring(L, -1);
							if (s != nullptr && s[0] != '\0')
							{
								excludeFlags.push_back(s);
							}
						}
						lua_pop(L, 1);
					}
				}
				lua_pop(L, 1);

				UINT32 uiLimit = (gMAXITEMS_READ < MAXITEMS) ? gMAXITEMS_READ : MAXITEMS;
				if (iMaxId > 0 && static_cast<UINT32>(iMaxId) < uiLimit)
				{
					uiLimit = static_cast<UINT32>(iMaxId);
				}

				int outIndex = 1;
				for (UINT32 i = 1u; i < uiLimit; ++i)
				{
					const INVTYPE& it = Item[i];
					if (it.usItemClass == 0u || it.usItemClass == IC_NONE || it.szItemName[0] == 0)
					{
						continue;
					}
					if (fHasClassMask && (it.usItemClass & uiClassMask) == 0u)
					{
						continue;
					}
					if (fHasElectronic && ((it.electronic != FALSE) != fWantElectronic))
					{
						continue;
					}
					if (fHasBatteries && ((it.batteries != FALSE) != fWantBatteries))
					{
						continue;
					}

					bool fExcludedFlag = false;
					for (size_t f = 0u; f < excludeFlags.size(); ++f)
					{
						if (HasNamedItemFlag(it, excludeFlags[f].c_str()))
						{
							fExcludedFlag = true;
							break;
						}
					}
					if (fExcludedFlag)
					{
						continue;
					}

					if (!nameEquals.empty() || !nameContains.empty())
					{
						bool fNameMatched = false;
						for (size_t j = 0u; j < nameEquals.size(); ++j)
						{
							if (WideEqualsIgnoreCase(it.szItemName, nameEquals[j].c_str()))
							{
								fNameMatched = true;
								break;
							}
						}
						if (!fNameMatched)
						{
							for (size_t j = 0u; j < nameContains.size(); ++j)
							{
								if (WideContainsIgnoreCase(it.szItemName, nameContains[j].c_str()))
								{
									fNameMatched = true;
									break;
								}
							}
						}
						if (!fNameMatched)
						{
							continue;
						}
					}

					bool fNameExcluded = false;
					for (size_t j = 0u; j < nameExcludes.size(); ++j)
					{
						if (WideContainsIgnoreCase(it.szItemName, nameExcludes[j].c_str()))
						{
							fNameExcluded = true;
							break;
						}
					}
					if (fNameExcluded)
					{
						continue;
					}

					lua_pushinteger(L, static_cast<lua_Integer>(i));
					lua_rawseti(L, -2, outIndex++);
				}

				return 1;
			}

			int LuaModFindMergePartner(lua_State* L)
			{
				const int iItem = static_cast<int>(luaL_optinteger(L, 1, 0));
				const UINT32 uiResultClassMask = static_cast<UINT32>(luaL_optnumber(L, 2, 0.0));
				const UINT32 uiPartnerClassMask = static_cast<UINT32>(luaL_optnumber(L, 3, 0.0));
				const UINT32 uiLimit = (gMAXITEMS_READ < MAXITEMS) ? gMAXITEMS_READ : MAXITEMS;

				if (iItem <= 0 || static_cast<UINT32>(iItem) >= uiLimit)
				{
					lua_pushnil(L);
					return 1;
				}
				const UINT16 usItem = static_cast<UINT16>(iItem);
				for (UINT32 m = 0u; m < MAXITEMS; ++m)
				{
					const UINT16 a = Merge[m][0];
					const UINT16 b = Merge[m][1];
					const UINT16 r1 = Merge[m][2];
					if (a == 0u)
					{
						break;
					}
					if ((a == usItem || b == usItem) && a != b && r1 > 0u && r1 < uiLimit)
					{
						const UINT16 other = (a == usItem) ? b : a;
						if (uiResultClassMask != 0u && (Item[r1].usItemClass & uiResultClassMask) == 0u)
						{
							continue;
						}
						if (uiPartnerClassMask != 0u && (other >= uiLimit || (Item[other].usItemClass & uiPartnerClassMask) == 0u))
						{
							continue;
						}
						lua_pushinteger(L, static_cast<lua_Integer>(other));
						lua_pushinteger(L, static_cast<lua_Integer>(r1));
						return 2;
					}
				}
				lua_pushnil(L);
				return 1;
			}

			int LuaModAddMerge(lua_State* L)
			{
				const int iFirst = static_cast<int>(luaL_optinteger(L, 1, 0));
				const int iSecond = static_cast<int>(luaL_optinteger(L, 2, 0));
				const int iRes1 = static_cast<int>(luaL_optinteger(L, 3, 0));
				const int iRes2 = static_cast<int>(luaL_optinteger(L, 4, 0));
				const int iType = static_cast<int>(luaL_optinteger(L, 5, 0));
				const int iAP = static_cast<int>(luaL_optinteger(L, 6, 0));

				if (iFirst <= 0 || iSecond <= 0)
				{
					return 0;
				}
				const UINT16 usFirst = static_cast<UINT16>(iFirst);
				const UINT16 usSecond = static_cast<UINT16>(iSecond);

				UINT32 uiSlot = 0u;
				while (uiSlot < MAXITEMS && Merge[uiSlot][0] != 0u)
				{
					if (Merge[uiSlot][0] == usFirst && Merge[uiSlot][1] == usSecond)
					{
						break;
					}
					++uiSlot;
				}
				if (uiSlot >= MAXITEMS)
				{
					return 0;
				}
				const bool fUpdatingExisting = (Merge[uiSlot][0] != 0u);
				std::memset(Merge[uiSlot], 0, sizeof(Merge[uiSlot]));
				Merge[uiSlot][0] = usFirst;
				Merge[uiSlot][1] = usSecond;
				Merge[uiSlot][2] = static_cast<UINT16>(iRes1);
				Merge[uiSlot][3] = static_cast<UINT16>(iRes2);
				Merge[uiSlot][4] = static_cast<UINT16>(iType);
				Merge[uiSlot][5] = static_cast<UINT16>(iAP);
				if (!fUpdatingExisting && uiSlot + 1u <= MAXITEMS)
				{
					Merge[uiSlot + 1u][0] = 0u;
				}
				return 0;
			}

			int LuaModAddDealerItem(lua_State* L)
			{
				DEALER_POSSIBLE_INV* pInv = ResolveDealerInventoryArg(L, 1);
				const int iItemId = static_cast<int>(luaL_optinteger(L, 2, 0));
				const int iOptimal = static_cast<int>(luaL_optinteger(L, 3, 0));
				if (pInv == nullptr || iItemId <= 0 || iItemId >= MAXITEMS || iOptimal < 0 || iOptimal > 255)
				{
					return 0;
				}
				const UINT16 usItemId = static_cast<UINT16>(iItemId);
				const UINT8 ubOptimal = static_cast<UINT8>(iOptimal);

				UINT32 uiSlot = 0u;
				while (uiSlot < MAXITEMS && pInv[uiSlot].sItemIndex != LAST_DEALER_ITEM)
				{
					if (static_cast<UINT16>(pInv[uiSlot].sItemIndex) == usItemId)
					{
						if (ubOptimal > pInv[uiSlot].ubOptimalNumber)
						{
							pInv[uiSlot].ubOptimalNumber = ubOptimal;
						}
						return 0;
					}
					++uiSlot;
				}
				if (uiSlot >= MAXITEMS)
				{
					return 0;
				}
				pInv[uiSlot].sItemIndex = static_cast<INT16>(usItemId);
				pInv[uiSlot].ubOptimalNumber = ubOptimal;
				pInv[uiSlot].uiIndex = uiSlot;
				pInv[uiSlot + 1u].sItemIndex = LAST_DEALER_ITEM;
				pInv[uiSlot + 1u].ubOptimalNumber = NO_DEALER_ITEM;
				return 0;
			}

			int LuaModSetDealerBuyOnly(lua_State* L)
			{
				DEALER_POSSIBLE_INV* pInv = ResolveDealerInventoryArg(L, 1);
				if (pInv == nullptr)
				{
					return 0;
				}
				const char* szDealerName = lua_isstring(L, 1) ? lua_tostring(L, 1) : nullptr;
				std::vector<DealerStockEntry> snapshot;
				for (UINT32 uiSlot = 0u; uiSlot < MAXITEMS && pInv[uiSlot].sItemIndex != LAST_DEALER_ITEM; ++uiSlot)
				{
					if (pInv[uiSlot].sItemIndex > 0 && pInv[uiSlot].sItemIndex < MAXITEMS && pInv[uiSlot].ubOptimalNumber > 0u)
					{
						DealerStockEntry entry;
						entry.usItemId = static_cast<UINT16>(pInv[uiSlot].sItemIndex);
						entry.ubOptimalNumber = pInv[uiSlot].ubOptimalNumber;
						snapshot.push_back(entry);
					}
					pInv[uiSlot].ubOptimalNumber = 0u;
				}
				if (szDealerName != nullptr && !snapshot.empty())
				{
					gRegistry.SaveDealerSnapshot(szDealerName, snapshot);
				}
				return 0;
			}

			int LuaModCloneAttachments(lua_State* L)
			{
				const int iTarget = static_cast<int>(luaL_optinteger(L, 1, 0));
				const int iSource = static_cast<int>(luaL_optinteger(L, 2, 0));
				const UINT32 uiLimit = (gMAXITEMS_READ < MAXITEMS) ? gMAXITEMS_READ : MAXITEMS;
				if (iTarget <= 0 || static_cast<UINT32>(iTarget) >= uiLimit ||
					iSource <= 0 || static_cast<UINT32>(iSource) >= uiLimit)
				{
					return 0;
				}

				const UINT16 usTarget = static_cast<UINT16>(iTarget);
				const UINT16 usSource = static_cast<UINT16>(iSource);
				INVTYPE& dst = Item[usTarget];
				const INVTYPE& ref = Item[usSource];

				if (ref.attachment)
				{
					dst.attachment = TRUE;
					dst.nasAttachmentClass = ref.nasAttachmentClass;
					dst.nasLayoutClass = ref.nasLayoutClass;
					dst.ulAttachmentPoint = ref.ulAttachmentPoint;
					dst.attachmentclass = ref.attachmentclass;
					dst.ubAttachToPointAPCost = (ref.ubAttachToPointAPCost > 0u) ? ref.ubAttachToPointAPCost : 10u;
					if (ref.ItemSize > 0u)
					{
						dst.ItemSize = ref.ItemSize;
					}
				}

				std::vector<UINT16> compatWeapons;
				for (UINT32 i = 0u; i < gMAXATTACHMENTS_READ && i < MAXATTACHMENTS; ++i)
				{
					if (Attachment[i].attachmentIndex == usSource && Attachment[i].itemIndex > 0u)
					{
						compatWeapons.push_back(Attachment[i].itemIndex);
					}
				}
				if (!compatWeapons.empty())
				{
					for (size_t i = 0u; i < compatWeapons.size() && gMAXATTACHMENTS_READ < MAXATTACHMENTS; ++i)
					{
						AttachmentStruct entry = {};
						entry.attachmentIndex = usTarget;
						entry.itemIndex = compatWeapons[i];
						entry.APCost = (dst.ubAttachToPointAPCost > 0u) ? dst.ubAttachToPointAPCost : 10u;
						Attachment[gMAXATTACHMENTS_READ] = entry;
						AttachmentBackmap.insert(std::make_pair(entry.itemIndex, entry));
						++gMAXATTACHMENTS_READ;
					}
					std::sort(Attachment, Attachment + gMAXATTACHMENTS_READ);
				}

				UINT32 uiInfoSlot = 0u;
				while (uiInfoSlot < MAXITEMS && AttachmentInfo[uiInfoSlot].usItem != 0u)
				{
					if (AttachmentInfo[uiInfoSlot].usItem == usTarget)
					{
						return 0;
					}
					++uiInfoSlot;
				}
				if (uiInfoSlot < MAXITEMS)
				{
					AttachmentInfo[uiInfoSlot].usItem = usTarget;
					AttachmentInfo[uiInfoSlot].uiItemClass = IC_GUN;
					AttachmentInfo[uiInfoSlot].bAttachmentSkillCheck = NO_CHECK;
					AttachmentInfo[uiInfoSlot].bAttachmentSkillCheckMod = 0;
					AttachmentInfo[uiInfoSlot].uiIndex = uiInfoSlot;
					AttachmentInfo[uiInfoSlot + 1u].usItem = 0u;
				}
				return 0;
			}

			int LuaModRegisterMapItemAlias(lua_State* L)
			{
				const int iPlaceholder = static_cast<int>(luaL_optinteger(L, 1, 0));
				const int iResolved = static_cast<int>(luaL_optinteger(L, 2, 0));
				if (iPlaceholder > 0 && iPlaceholder < MAXITEMS && iResolved > 0 && iResolved < MAXITEMS)
				{
					gRegistry.RegisterMapAlias(static_cast<UINT16>(iPlaceholder), static_cast<UINT16>(iResolved));
				}
				return 0;
			}

			int LuaModRegisterNpcItemMatchGroup(lua_State* L)
			{
				const int iRequired = static_cast<int>(luaL_optinteger(L, 1, 0));
				if (iRequired <= 0 || iRequired >= MAXITEMS || !lua_istable(L, 2))
				{
					return 0;
				}
				const INT16 sNpcFilter = static_cast<INT16>(luaL_optinteger(L, 3, -1));
				std::vector<UINT16> accepted;
				const size_t n = lua_objlen(L, 2);
				for (size_t i = 1u; i <= n; ++i)
				{
					lua_rawgeti(L, 2, static_cast<int>(i));
					const int id = static_cast<int>(lua_tointeger(L, -1));
					if (id > 0 && id < MAXITEMS)
					{
						accepted.push_back(static_cast<UINT16>(id));
					}
					lua_pop(L, 1);
				}
				gRegistry.RegisterNpcMatchGroup(static_cast<UINT16>(iRequired), accepted, sNpcFilter);
				return 0;
			}

			int LuaModProtectArrivalItem(lua_State* L)
			{
				const int iItem = static_cast<int>(luaL_optinteger(L, 1, 0));
				if (iItem > 0 && iItem < MAXITEMS)
				{
					gRegistry.ProtectArrivalItem(static_cast<UINT16>(iItem));
				}
				return 0;
			}

			void RegisterModItemsLuaApi(lua_State* L)
			{
				lua_register(L, "Mod_GetGraphicType", LuaModGetGraphicType);
				lua_register(L, "Mod_HasBigItemSprite", LuaModHasBigItemSprite);
				lua_register(L, "Mod_SetItem", LuaModSetItem);
				lua_register(L, "Mod_SetWeapon", LuaModSetWeapon);
				lua_register(L, "Mod_GetItem", LuaModGetItem);
				lua_register(L, "Mod_FindItems", LuaModFindItems);
				lua_register(L, "Mod_FindMergePartner", LuaModFindMergePartner);
				lua_register(L, "Mod_AddMerge", LuaModAddMerge);
				lua_register(L, "Mod_AddDealerItem", LuaModAddDealerItem);
				lua_register(L, "Mod_SetDealerBuyOnly", LuaModSetDealerBuyOnly);
				lua_register(L, "Mod_CloneAttachments", LuaModCloneAttachments);
				lua_register(L, "Mod_RegisterMapItemAlias", LuaModRegisterMapItemAlias);
				lua_register(L, "Mod_RegisterNpcItemMatchGroup", LuaModRegisterNpcItemMatchGroup);
				lua_register(L, "Mod_ProtectArrivalItem", LuaModProtectArrivalItem);

				// Useful item-class, merge-type, and stock-item constants
				const auto pushNum = [L](const char* name, lua_Number val)
				{
					lua_pushnumber(L, val);
					lua_setglobal(L, name);
				};
				pushNum("IC_NONE", IC_NONE);
				pushNum("IC_GUN", IC_GUN);
				pushNum("IC_BLADE", IC_BLADE);
				pushNum("IC_THROWING_KNIFE", IC_THROWING_KNIFE);
				pushNum("IC_LAUNCHER", IC_LAUNCHER);
				pushNum("IC_THROWN", IC_THROWN);
				pushNum("IC_PUNCH", IC_PUNCH);
				pushNum("IC_GRENADE", IC_GRENADE);
				pushNum("IC_BOMB", IC_BOMB);
				pushNum("IC_AMMO", IC_AMMO);
				pushNum("IC_ARMOUR", IC_ARMOUR);
				pushNum("IC_MEDKIT", IC_MEDKIT);
				pushNum("IC_KIT", IC_KIT);
				pushNum("IC_FACE", IC_FACE);
				pushNum("IC_KEY", IC_KEY);
				pushNum("IC_LBEGEAR", IC_LBEGEAR);
				pushNum("IC_BELTCLIP", IC_BELTCLIP);
				pushNum("IC_MISC", IC_MISC);
				pushNum("IC_MONEY", IC_MONEY);

				pushNum("DESTRUCTION", DESTRUCTION);
				pushNum("COMBINE_POINTS", COMBINE_POINTS);
				pushNum("TREAT_ARMOUR", TREAT_ARMOUR);
				pushNum("EXPLOSIVE_MERGE_HARD", EXPLOSIVE_MERGE_HARD);
				pushNum("EASY_MERGE", EASY_MERGE);
				pushNum("ELECTRONIC_MERGE", ELECTRONIC_MERGE);
				pushNum("USE_ITEM", USE_ITEM);
				pushNum("USE_ITEM_HARD", USE_ITEM_HARD);
				pushNum("TEMPERATURE", TEMPERATURE);
				pushNum("EXPLOSIVE_MERGE_EASY", EXPLOSIVE_MERGE_EASY);
				pushNum("MECHANICAL_MERGE_EASY", MECHANICAL_MERGE_EASY);
				pushNum("MECHANICAL_MERGE_HARD", MECHANICAL_MERGE_HARD);
				pushNum("USE_ITEM_NEW", USE_ITEM_NEW);
				pushNum("USE_ITEM_CLEAN", USE_ITEM_CLEAN);

				pushNum("ALCOHOL", ALCOHOL);
				pushNum("COMBAT_KNIFE", COMBAT_KNIFE);
				pushNum("CROWBAR", CROWBAR);
				pushNum("BATTERIES", BATTERIES);
				pushNum("SNIPERSCOPE", SNIPERSCOPE);
			}

			void RunModInitItemsLua(const CHAR8* szPath)
			{
				if (szPath == nullptr || !FileExists(const_cast<STR>(szPath)))
				{
					return;
				}
				LuaScopeState ls(true);
				RegisterModItemsLuaApi(ls.L());
				if (ls.L.EvalFile(szPath))
				{
					lua_getglobal(ls.L(), "ModInitItems");
					const bool fHasFn = lua_isfunction(ls.L(), -1);
					lua_pop(ls.L(), 1);
					if (fHasFn)
					{
						LuaFunction(ls.L, "ModInitItems").Call(0);
					}
				}
			}
#endif
		}

		void Reset()
		{
			gRegistry.Clear();
			ModItemSheet::Reset();
			gfInitialized = false;
		}

		void Init()
		{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
			if (gfInitialized)
			{
				return;
			}
			gfInitialized = true;
			gRegistry.Clear();

			// 1. Detect and reserve dynamic N_base+1 mod item graphic sheet if present in VFS.
			ModItemSheet::DetectAndReserveSlot();

			// 2. Load base declarative mod items XML (stats + EN text).
			LoadModItemsXmlFile("TableData\\ModItems.xml", false);

			// 3. Execute dynamic cross-mod Lua setup script (merges, dealer stock, attachments, aliases, fallback items).
			RunModInitItemsLua("scripts\\ModInitItems.lua");

			// 4. Overlay localized mod item strings (applies to both XML-defined and Lua-defined items).
			const char* szLangPrefix = GetLanguagePrefixStr();
			if (szLangPrefix[0] != '\0')
			{
				CHAR8 szLocPath[MAX_PATH];
				const int n = std::snprintf(szLocPath, sizeof(szLocPath), "TableData\\%sModItems.xml", szLangPrefix);
				if (n > 0 && static_cast<size_t>(n) < sizeof(szLocPath))
				{
					LoadModItemsXmlFile(szLocPath, true);
				}
			}
#endif
		}

		BOOLEAN IsProtectedArrivalItem(UINT16 usItem) noexcept
		{
			return gRegistry.IsProtectedArrivalItem(usItem);
		}

		UINT16 ResolveMapItemId(UINT16 usItem) noexcept
		{
			return gRegistry.ResolveMapItemId(usItem);
		}

		BOOLEAN MatchesNpcRequiredItem(UINT8 ubNPC, INT16 sRequiredItem, UINT16 usGivenItem) noexcept
		{
			return gRegistry.MatchesNpcRequiredItem(ubNPC, sRequiredItem, usGivenItem);
		}

		BOOLEAN RestockDealerFromSnapshot(UINT8 ubArmsDealer, const char* szDealerName)
		{
#ifndef CAMPAIGN_MOD_STANDALONE_TEST
			if (ubArmsDealer >= NUM_ARMS_DEALERS || szDealerName == nullptr || szDealerName[0] == '\0')
			{
				return FALSE;
			}
			const std::vector<DealerStockEntry>* pSnap = gRegistry.FindDealerSnapshot(szDealerName);
			if (pSnap == nullptr || pSnap->empty())
			{
				return FALSE;
			}
			bool fAddedAny = false;
			for (size_t i = 0u; i < pSnap->size(); ++i)
			{
				const UINT16 usItemId = (*pSnap)[i].usItemId;
				const UINT8 ubOptimal = (*pSnap)[i].ubOptimalNumber;
				if (usItemId > 0u && usItemId < MAXITEMS && ubOptimal > 0u && Item[usItemId].usItemClass != IC_NONE)
				{
					GuaranteeAtLeastXItemsOfIndex(ubArmsDealer, usItemId, ubOptimal);
					fAddedAny = true;
				}
			}
			return fAddedAny ? TRUE : FALSE;
#else
			(void)ubArmsDealer;
			(void)szDealerName;
			return FALSE;
#endif
		}
	}
}
