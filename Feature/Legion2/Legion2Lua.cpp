#include <cstdio>
#include <cstring>

#include "Feature/Legion2/Legion2Lua.h"
#include "Feature/Legion2/Legion2Config.h"
#include "Feature/Legion2/Legion2Runtime.h"
#include "Feature/Legion2/Legion2Xml.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
extern "C"
{
#include "lua.h"
#include "lauxlib.h"
}

#include "ai.h"
#include "Animation Data.h"
#include "Campaign Types.h"
#include "Cursor Control.h"
#include "Cursors.h"
#include "Debug Control.h"
#include "Dialogue Control.h"
#include "faces.h"
#include "FileMan.h"
#include "Game Event Hook.h"
#include "GameSettings.h"
#include "history.h"
#include "Interface.h"
#include "Interface Dialogue.h"
#include "Isometric Utils.h"
#include "Item Types.h"
#include "Items.h"
#include "LaptopSave.h"
#include "LightEffects.h"
#include "lua_function.h"
#include "lua_state.h"
#include "Luaglobal.h"
#include "LuaInitNPCs.h"
#include "Map Screen Interface Map.h"
#include "NPC.h"
#include "opplist.h"
#include "Overhead.h"
#include "Quests.h"
#include "SaveLoadGame.h"
#include "Soldier Add.h"
#include "Soldier Control.h"
#include "Soldier Create.h"
#include "Soldier Profile.h"
#include "Store Inventory.h"
#include "strategic.h"
#include "Strategic Event Handler.h"
#include "Strategic Movement.h"
#include "strategicmap.h"
#include "Tactical Save.h"
#include "Weapons.h"
#include "World Items.h"

extern void IniFunction(lua_State* L, BOOLEAN bQuests);
extern BOOLEAN EnsureQuoteFileLoaded(UINT8 ubNPC);
extern BOOLEAN RefreshNPCScriptRecord(UINT8 ubNPC, UINT8 ubRecord);
extern UINT32 gMAXITEMS_READ;
extern SOLDIERTYPE* gpSrcSoldier;
#endif

namespace Legion2
{
	UINT16 ResolveCustomItemSize(
		bool fHasExplicitSize,
		UINT16 usRawSize,
		UINT32 usItemClass,
		UINT16 usWeight,
		UINT8 ubPerPocket,
		const BaseModItemSizes& refSizes) noexcept
	{
		constexpr UINT16 kStockMedkitSize = 26u;
		constexpr UINT32 kItemClassGun = 0x00000002u;
		constexpr UINT32 kItemClassMedkit = 0x00001000u;

		const auto pickFirstNonZero = [](UINT16 a, UINT16 b, UINT16 c, UINT16 fallback) noexcept -> UINT16 {
			if (a > 0u) return a;
			if (b > 0u) return b;
			if (c > 0u) return c;
			return fallback;
		};

		// Handguns without an explicit ItemSize (e.g. 4520 Golden pistol) follow the base mod's pistol size.
		if (!fHasExplicitSize && usItemClass == kItemClassGun)
		{
			return pickFirstNonZero(refSizes.usPistolSize, refSizes.usLetterSize, refSizes.usFirstAidSize, usRawSize);
		}

		// Items that omit ItemSize in Lua (e.g. Maria's Photo 4503, notes, CDs, Suitcase, Gold bullion, Med. inst.):
		// never leave them at 0 (which fails in Small/Tiny vest pockets in SDO and all wearable pockets in BRAINMOD)
		// or at stale base-mod placeholder values (e.g. SDO 'Nada' ItemSize = 135).
		if (!fHasExplicitSize)
		{
			const bool fBulky = (usWeight > 10u) || (ubPerPocket == 0u) || (usItemClass == kItemClassMedkit);
			if (fBulky)
			{
				return pickFirstNonZero(refSizes.usFirstAidSize, refSizes.usLocksmithSize, refSizes.usLetterSize, 0u);
			}
			return pickFirstNonZero(refSizes.usLetterSize, refSizes.usLocksmithSize, refSizes.usFirstAidSize, 0u);
		}

		// Explicit stock-1.13 ItemSize (4524..4528): preserve verbatim on stock 1.13; map onto vest-compatible tiers on scaled mods.
		if (refSizes.usMedkitSize == 0u || refSizes.usMedkitSize == kStockMedkitSize)
		{
			return usRawSize;
		}
		if (usRawSize >= 23u)
		{
			// Fit vest big/utility pockets (e.g. SDO Lrg General, IoV Large General, AFS Large Utility) as well as packs.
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

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	namespace
	{
		// Safe Lua table field readers (never leave stale values on stack).
		int TableGetInt(lua_State* L, const char* szField, int iDefault = 0)
		{
			if (!lua_istable(L, -1))
			{
				return iDefault;
			}
			lua_getfield(L, -1, szField);
			const int val = lua_isnil(L, -1) ? iDefault : static_cast<int>(lua_tointeger(L, -1));
			lua_pop(L, 1);
			return val;
		}

		double TableGetNum(lua_State* L, const char* szField, double dDefault = 0.0)
		{
			if (!lua_istable(L, -1))
			{
				return dDefault;
			}
			lua_getfield(L, -1, szField);
			const double val = lua_isnil(L, -1) ? dDefault : static_cast<double>(lua_tonumber(L, -1));
			lua_pop(L, 1);
			return val;
		}

		bool TableGetBool(lua_State* L, const char* szField, bool bDefault = false)
		{
			if (!lua_istable(L, -1))
			{
				return bDefault;
			}
			lua_getfield(L, -1, szField);
			const bool val = lua_isnil(L, -1) ? bDefault : (lua_toboolean(L, -1) != 0);
			lua_pop(L, 1);
			return val;
		}

		BOOLEAN TableHasField(lua_State* L, const char* szField)
		{
			if (!lua_istable(L, -1))
			{
				return FALSE;
			}
			lua_getfield(L, -1, szField);
			const BOOLEAN has = !lua_isnil(L, -1) ? TRUE : FALSE;
			lua_pop(L, 1);
			return has;
		}

		void ApplyItemNameFromXml(UINT32 uiIndex)
		{
			const ItemNameEntry* pName = FindItemNameByItemIndex(GetRuntime().xmlTables, static_cast<INT32>(uiIndex));
			if (pName == nullptr || uiIndex >= MAXITEMS)
			{
				return;
			}
			if (pName->szItemName[0] != 0)
			{
				std::wcsncpy(Item[uiIndex].szItemName, pName->szItemName, MAX_ITEM_NAME_CHARS - 1u);
				Item[uiIndex].szItemName[MAX_ITEM_NAME_CHARS - 1u] = 0;
			}
			if (pName->szLongItemName[0] != 0)
			{
				std::wcsncpy(Item[uiIndex].szLongItemName, pName->szLongItemName, MAX_ITEM_NAME_CHARS - 1u);
				Item[uiIndex].szLongItemName[MAX_ITEM_NAME_CHARS - 1u] = 0;
			}
			if (pName->szItemDesc[0] != 0)
			{
				std::wcsncpy(Item[uiIndex].szItemDesc, pName->szItemDesc, MAX_ITEM_DESC_CHARS - 1u);
				Item[uiIndex].szItemDesc[MAX_ITEM_DESC_CHARS - 1u] = 0;
			}
			if (pName->szBRName[0] != 0)
			{
				std::wcsncpy(Item[uiIndex].szBRName, pName->szBRName, MAX_ITEM_NAME_CHARS - 1u);
				Item[uiIndex].szBRName[MAX_ITEM_NAME_CHARS - 1u] = 0;
			}
			if (pName->szBRDesc[0] != 0)
			{
				std::wcsncpy(Item[uiIndex].szBRDesc, pName->szBRDesc, MAX_ITEM_DESC_CHARS - 1u);
				Item[uiIndex].szBRDesc[MAX_ITEM_DESC_CHARS - 1u] = 0;
			}
		}

		// ---- Item & Weapon Lua Registration ----
		int LuaSetNewItem(lua_State* L)
		{
			if (!lua_istable(L, -1))
			{
				return 0;
			}

			const int iIdx = TableGetInt(L, "Index", 0);
			if (iIdx <= 0 || iIdx >= MAXITEMS)
			{
				return 0;
			}
			const UINT32 uiIndex = static_cast<UINT32>(iIdx);
			INVTYPE& dst = Item[uiIndex];

			// Clear any base-mod placeholder/item data at this slot (e.g. SDO 'Nada' ItemSize = 135) before populating.
			std::memset(&dst, 0, sizeof(dst));
			StoreInventory[uiIndex][0] = 0;
			StoreInventory[uiIndex][1] = 0;
			WeaponROF[uiIndex] = 0;

			dst.uiIndex = uiIndex;
			if (TableHasField(L, "usItemClass")) dst.usItemClass = static_cast<UINT32>(TableGetInt(L, "usItemClass"));
			if (TableHasField(L, "nasAttachmentClass")) dst.nasAttachmentClass = static_cast<UINT64>(TableGetNum(L, "nasAttachmentClass"));
			if (TableHasField(L, "nasLayoutClass")) dst.nasLayoutClass = static_cast<UINT16>(TableGetInt(L, "nasLayoutClass"));
			if (TableHasField(L, "ulAvailableAttachmentPoint")) dst.ulAvailableAttachmentPoint = static_cast<UINT64>(TableGetNum(L, "ulAvailableAttachmentPoint"));
			if (TableHasField(L, "ulAttachmentPoint")) dst.ulAttachmentPoint = static_cast<UINT64>(TableGetNum(L, "ulAttachmentPoint"));
			if (TableHasField(L, "ubAttachToPointAPCost")) dst.ubAttachToPointAPCost = static_cast<UINT8>(TableGetInt(L, "ubAttachToPointAPCost"));
			if (TableHasField(L, "ubClassIndex")) dst.ubClassIndex = static_cast<UINT16>(TableGetInt(L, "ubClassIndex"));
			if (TableHasField(L, "ubCursor")) dst.ubCursor = static_cast<UINT8>(TableGetInt(L, "ubCursor"));
			if (TableHasField(L, "ubGraphicType"))
			{
				UINT8 ubGraphicType = static_cast<UINT8>(TableGetInt(L, "ubGraphicType"));
				// Route Legion 2's P4 quest-item icons to the claimed dedicated sheet (mdl2items/sml2items/l2item%02u)
				// when present, or fall back to legacy QUEST_ITEM_GRAPHIC_TYPE / final P*ITEMS sheet.
				if (ubGraphicType == 4u)
				{
					const UINT8 ubDedicated = GetRuntime().ubQuestGraphicType;
					if (ubDedicated >= 4u && ubDedicated <= gGameExternalOptions.ubNumPItems)
					{
						ubGraphicType = ubDedicated;
					}
					else
					{
						const UINT8 ubConfigured = GetRuntime().options.ubQuestItemGraphicType;
						const UINT8 ubTarget = (ubConfigured > 0u)
							? ubConfigured
							: gGameExternalOptions.ubNumPItems;
						if (ubTarget > 4u && ubTarget <= gGameExternalOptions.ubNumPItems)
						{
							char szSheetPath[64];
							std::snprintf(szSheetPath, sizeof(szSheetPath), "Interface\\MDP%uITEMS.STI",
								static_cast<unsigned>(ubTarget));
							if (FileExists(szSheetPath))
							{
								ubGraphicType = ubTarget;
							}
						}
					}
				}
				dst.ubGraphicType = ubGraphicType;
			}
			if (TableHasField(L, "ubGraphicNum")) dst.ubGraphicNum = static_cast<UINT16>(TableGetInt(L, "ubGraphicNum"));
			if (TableHasField(L, "ubWeight")) dst.ubWeight = static_cast<UINT16>(TableGetInt(L, "ubWeight"));
			if (TableHasField(L, "ubPerPocket")) dst.ubPerPocket = static_cast<UINT8>(TableGetInt(L, "ubPerPocket"));
			{
				const bool fHasExplicitSize = (TableHasField(L, "ItemSize") != FALSE);
				const UINT16 usRawSize = fHasExplicitSize ? static_cast<UINT16>(TableGetInt(L, "ItemSize")) : 0u;
				const BaseModItemSizes refSizes = {
					Item[LETTER].ItemSize,
					Item[LOCKSMITHKIT].ItemSize,
					Item[FIRSTAIDKIT].ItemSize,
					Item[MEDICKIT].ItemSize,
					Item[GLOCK_17].ItemSize
				};
				dst.ItemSize = ResolveCustomItemSize(fHasExplicitSize, usRawSize, dst.usItemClass, dst.ubWeight, dst.ubPerPocket, refSizes);
			}
			if (TableHasField(L, "usPrice")) dst.usPrice = static_cast<UINT16>(TableGetInt(L, "usPrice"));
			if (TableHasField(L, "ubCoolness")) dst.ubCoolness = static_cast<UINT8>(TableGetInt(L, "ubCoolness"));
			if (TableHasField(L, "bReliability")) dst.bReliability = static_cast<INT8>(TableGetInt(L, "bReliability"));
			if (TableHasField(L, "bRepairEase")) dst.bRepairEase = static_cast<INT8>(TableGetInt(L, "bRepairEase"));
			if (TableHasField(L, "BR_NewInventory")) StoreInventory[uiIndex][0] = static_cast<UINT8>(TableGetInt(L, "BR_NewInventory"));
			if (TableHasField(L, "BR_UsedInventory")) StoreInventory[uiIndex][1] = static_cast<UINT8>(TableGetInt(L, "BR_UsedInventory"));
			if (TableHasField(L, "BR_ROF")) WeaponROF[uiIndex] = static_cast<INT16>(TableGetInt(L, "BR_ROF"));
			if (TableHasField(L, "usOverheatingCooldownFactor")) dst.usOverheatingCooldownFactor = static_cast<FLOAT>(TableGetNum(L, "usOverheatingCooldownFactor", 100.0));

			if (TableHasField(L, "damageable")) dst.damageable = TableGetBool(L, "damageable") ? TRUE : FALSE;
			if (TableHasField(L, "repairable")) dst.repairable = TableGetBool(L, "repairable") ? TRUE : FALSE;
			if (TableHasField(L, "waterdamages")) dst.waterdamages = TableGetBool(L, "waterdamages") ? TRUE : FALSE;
			if (TableHasField(L, "metal")) dst.metal = TableGetBool(L, "metal") ? TRUE : FALSE;
			if (TableHasField(L, "sinks")) dst.sinks = TableGetBool(L, "sinks") ? TRUE : FALSE;
			if (TableHasField(L, "showstatus")) dst.showstatus = TableGetBool(L, "showstatus") ? TRUE : FALSE;
			if (TableHasField(L, "hiddenaddon")) dst.hiddenaddon = TableGetBool(L, "hiddenaddon") ? TRUE : FALSE;
			if (TableHasField(L, "twohanded")) dst.twohanded = TableGetBool(L, "twohanded") ? TRUE : FALSE;
			if (TableHasField(L, "notbuyable")) dst.notbuyable = TableGetBool(L, "notbuyable") ? TRUE : FALSE;
			if (TableHasField(L, "attachment")) dst.attachment = TableGetBool(L, "attachment") ? TRUE : FALSE;
			if (TableHasField(L, "biggunlist")) dst.biggunlist = TableGetBool(L, "biggunlist") ? TRUE : FALSE;
			if (TableHasField(L, "notineditor")) dst.notineditor = TableGetBool(L, "notineditor") ? TRUE : FALSE;
			if (TableHasField(L, "defaultundroppable")) dst.defaultundroppable = TableGetBool(L, "defaultundroppable") ? TRUE : FALSE;
			if (TableHasField(L, "unaerodynamic")) dst.unaerodynamic = TableGetBool(L, "unaerodynamic") ? TRUE : FALSE;
			if (TableHasField(L, "electronic")) dst.electronic = TableGetBool(L, "electronic") ? TRUE : FALSE;
			if (TableHasField(L, "inseparable")) dst.inseparable = static_cast<UINT8>(TableGetInt(L, "inseparable", 0));
			if (TableHasField(L, "medical")) dst.medical = TableGetBool(L, "medical") ? TRUE : FALSE;
			if (TableHasField(L, "medicalkit")) dst.medicalkit = TableGetBool(L, "medicalkit") ? TRUE : FALSE;
			if (TableHasField(L, "walkman")) dst.walkman = TableGetBool(L, "walkman") ? TRUE : FALSE;

			ApplyItemNameFromXml(uiIndex);

			if (dst.usItemClass == 0u)
			{
				dst.usItemClass = IC_NONE;
			}

			// Critical 7609 fix: bump gMAXITEMS_READ so Items.cpp / SaveLoadGame.cpp recognize items 4501..4529,
			// and fill sparse gap slots (e.g. 1710..4500) with IC_NONE (1) so GetArmsDealerItemTypeFromItemNumber()
			// and other [0..gMAXITEMS_READ) scans never see invalid usItemClass == 0.
			if (uiIndex >= gMAXITEMS_READ)
			{
				for (UINT32 uiGap = gMAXITEMS_READ; uiGap < uiIndex; ++uiGap)
				{
					if (Item[uiGap].usItemClass == 0u)
					{
						Item[uiGap].uiIndex = uiGap;
						Item[uiGap].usItemClass = IC_NONE;
					}
				}
				gMAXITEMS_READ = uiIndex + 1u;
			}
			return 0;
		}

		int LuaSetNewWeapon(lua_State* L)
		{
			if (!lua_istable(L, -1))
			{
				return 0;
			}

			const int iIdx = TableGetInt(L, "Index", 0);
			if (iIdx <= 0 || iIdx >= MAXITEMS)
			{
				return 0;
			}
			const UINT32 uiIndex = static_cast<UINT32>(iIdx);
			WEAPONTYPE& dst = Weapon[uiIndex];

			std::memset(&dst, 0, sizeof(dst));
			dst.uiIndex = uiIndex;
			if (TableHasField(L, "ubWeaponClass")) dst.ubWeaponClass = static_cast<UINT8>(TableGetInt(L, "ubWeaponClass"));
			if (TableHasField(L, "ubWeaponType")) dst.ubWeaponType = static_cast<UINT8>(TableGetInt(L, "ubWeaponType"));
			if (TableHasField(L, "ubCalibre")) dst.ubCalibre = static_cast<UINT8>(TableGetInt(L, "ubCalibre"));
			if (TableHasField(L, "ubReadyTime")) dst.ubReadyTime = static_cast<UINT8>(TableGetInt(L, "ubReadyTime"));
			if (TableHasField(L, "ubShotsPer4Turns")) dst.ubShotsPer4Turns = static_cast<FLOAT>(TableGetNum(L, "ubShotsPer4Turns"));
			if (TableHasField(L, "ubShotsPerBurst")) dst.ubShotsPerBurst = static_cast<UINT8>(TableGetInt(L, "ubShotsPerBurst"));
			if (TableHasField(L, "ubBurstPenalty")) dst.ubBurstPenalty = static_cast<UINT8>(TableGetInt(L, "ubBurstPenalty"));
			if (TableHasField(L, "ubBulletSpeed")) dst.ubBulletSpeed = static_cast<UINT8>(TableGetInt(L, "ubBulletSpeed"));
			if (TableHasField(L, "ubImpact")) dst.ubImpact = static_cast<UINT8>(TableGetInt(L, "ubImpact"));
			if (TableHasField(L, "ubDeadliness")) dst.ubDeadliness = static_cast<UINT8>(TableGetInt(L, "ubDeadliness"));
			if (TableHasField(L, "bAccuracy")) dst.bAccuracy = static_cast<INT8>(TableGetInt(L, "bAccuracy"));
			if (TableHasField(L, "nAccuracy")) dst.nAccuracy = static_cast<INT8>(TableGetInt(L, "nAccuracy"));
			if (TableHasField(L, "ubMagSize")) dst.ubMagSize = static_cast<UINT16>(TableGetInt(L, "ubMagSize"));
			if (TableHasField(L, "usRange")) dst.usRange = static_cast<UINT16>(TableGetInt(L, "usRange"));
			if (TableHasField(L, "usReloadDelay")) dst.usReloadDelay = static_cast<UINT16>(TableGetInt(L, "usReloadDelay"));
			if (TableHasField(L, "BurstAniDelay")) dst.sAniDelay = static_cast<INT16>(TableGetInt(L, "BurstAniDelay"));
			if (TableHasField(L, "ubAttackVolume")) dst.ubAttackVolume = static_cast<UINT8>(TableGetInt(L, "ubAttackVolume"));
			if (TableHasField(L, "ubHitVolume")) dst.ubHitVolume = static_cast<UINT8>(TableGetInt(L, "ubHitVolume"));
			if (TableHasField(L, "sSound")) dst.sSound = static_cast<UINT16>(TableGetInt(L, "sSound"));
			if (TableHasField(L, "sBurstSound")) dst.sBurstSound = static_cast<UINT16>(TableGetInt(L, "sBurstSound"));
			if (TableHasField(L, "sSilencedBurstSound")) dst.sSilencedBurstSound = static_cast<UINT16>(TableGetInt(L, "sSilencedBurstSound"));
			if (TableHasField(L, "sReloadSound")) dst.sReloadSound = static_cast<UINT16>(TableGetInt(L, "sReloadSound"));
			if (TableHasField(L, "sLocknLoadSound")) dst.sLocknLoadSound = static_cast<UINT16>(TableGetInt(L, "sLocknLoadSound"));
			if (TableHasField(L, "ManualReloadSound")) dst.ManualReloadSound = static_cast<UINT16>(TableGetInt(L, "ManualReloadSound"));
			if (TableHasField(L, "bBurstAP")) dst.bBurstAP = static_cast<UINT8>(TableGetInt(L, "bBurstAP"));
			if (TableHasField(L, "APsToReload")) dst.APsToReload = static_cast<UINT8>(TableGetInt(L, "APsToReload"));
			if (TableHasField(L, "swapClips")) dst.swapClips = TableGetBool(L, "swapClips") ? TRUE : FALSE;
			if (TableHasField(L, "maxdistformessydeath")) dst.maxdistformessydeath = static_cast<UINT8>(TableGetInt(L, "maxdistformessydeath"));
			if (TableHasField(L, "usOverheatingJamThreshold")) dst.usOverheatingJamThreshold = static_cast<FLOAT>(TableGetNum(L, "usOverheatingJamThreshold"));
			if (TableHasField(L, "usOverheatingDamageThreshold")) dst.usOverheatingDamageThreshold = static_cast<FLOAT>(TableGetNum(L, "usOverheatingDamageThreshold"));
			if (TableHasField(L, "usOverheatingSingleShotTemperature")) dst.usOverheatingSingleShotTemperature = static_cast<FLOAT>(TableGetNum(L, "usOverheatingSingleShotTemperature"));
			return 0;
		}

		// ---- Profile INI Loaders ----
		int LoadCategoryIniHelper(lua_State* L, const char* szCategory)
		{
			if (lua_gettop(L) < 2)
			{
				return 0;
			}
			const int iProfId = static_cast<int>(lua_tointeger(L, 1));
			const int iAlt = static_cast<int>(lua_tointeger(L, 2));
			if (iProfId < 0 || iProfId >= NUM_PROFILES)
			{
				return 0;
			}

			char szFile[MAX_PATH];
			if (iAlt >= 1 && iAlt <= 6)
			{
				static const char kSuffix[6] = { 'a', 'b', 'c', 'd', 'e', 'f' };
				std::snprintf(szFile, sizeof(szFile), "TABLEDATA\\Profile\\%s\\prof%03d_%c.ini", szCategory, iProfId, kSuffix[iAlt - 1]);
			}
			else
			{
				std::snprintf(szFile, sizeof(szFile), "TABLEDATA\\Profile\\%s\\prof%03d.ini", szCategory, iProfId);
			}

			LoadProfileIni(szFile, static_cast<UINT32>(iProfId), "PROF");
			return 0;
		}

		int LuaLoadAimIni(lua_State* L) { return LoadCategoryIniHelper(L, "aim"); }
		int LuaLoadMercIni(lua_State* L) { return LoadCategoryIniHelper(L, "merc"); }
		int LuaLoadNpcIni(lua_State* L) { return LoadCategoryIniHelper(L, "npc"); }

		// ---- Inventory & Money Helpers ----
		int LuaAddMercInventory(lua_State* L)
		{
			if (lua_gettop(L) < 5) return 0;
			const int id = static_cast<int>(lua_tointeger(L, 1));
			const int slot = static_cast<int>(lua_tointeger(L, 2));
			const int item = static_cast<int>(lua_tointeger(L, 3));
			const int status = static_cast<int>(lua_tointeger(L, 4));
			const int num = static_cast<int>(lua_tointeger(L, 5));
			if (id >= 0 && id < NUM_PROFILES && slot >= 0 && slot < NUM_INV_SLOTS && item >= 0 && item < MAXITEMS)
			{
				gMercProfiles[id].inv[slot] = static_cast<UINT16>(item);
				gMercProfiles[id].bInvStatus[slot] = static_cast<UINT8>(status);
				gMercProfiles[id].bInvNumber[slot] = static_cast<UINT8>(num);
			}
			return 0;
		}

		int LuaCheckMercInventory(lua_State* L)
		{
			BOOLEAN fHas = FALSE;
			if (lua_gettop(L) >= 2)
			{
				const int id = static_cast<int>(lua_tointeger(L, 1));
				const int slot = static_cast<int>(lua_tointeger(L, 2));
				if (id >= 0 && id < NUM_PROFILES && slot >= 0 && slot < NUM_INV_SLOTS)
				{
					fHas = (gMercProfiles[id].inv[slot] != NOTHING) ? TRUE : FALSE;
				}
			}
			lua_pushboolean(L, fHas);
			return 1;
		}

		int LuaCheckProfileInventory(lua_State* L)
		{
			BOOLEAN fHas = FALSE;
			if (lua_gettop(L) >= 3)
			{
				const UINT8 ubProfile = static_cast<UINT8>(lua_tointeger(L, 1));
				const int slot = static_cast<int>(lua_tointeger(L, 2));
				const BOOLEAN fPlayerOnly = lua_toboolean(L, 3) ? TRUE : FALSE;
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProfile, fPlayerOnly);
				if (pSoldier != nullptr && slot >= 0 && slot < static_cast<int>(pSoldier->inv.size()))
				{
					fHas = pSoldier->inv[slot].exists() ? TRUE : FALSE;
				}
			}
			lua_pushboolean(L, fHas);
			return 1;
		}

		int LuaCheckProfilSlotInventory(lua_State* L)
		{
			INT32 iSlotFound = NO_SLOT;
			if (lua_gettop(L) >= 3)
			{
				const UINT8 ubProfile = static_cast<UINT8>(lua_tointeger(L, 1));
				const UINT16 usItem = static_cast<UINT16>(lua_tointeger(L, 2));
				const BOOLEAN fPlayerOnly = lua_toboolean(L, 3) ? TRUE : FALSE;
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProfile, fPlayerOnly);
				if (pSoldier != nullptr)
				{
					iSlotFound = static_cast<INT32>(FindObj(pSoldier, usItem));
				}
			}
			lua_pushinteger(L, iSlotFound);
			return 1;
		}

		int LuaDelAllMercInventory(lua_State* L)
		{
			if (lua_gettop(L) < 3) return 0;
			const UINT8 ubProfile = static_cast<UINT8>(lua_tointeger(L, 1));
			const int iSlot = static_cast<int>(lua_tointeger(L, 2));
			const BOOLEAN fPlayerOnly = lua_toboolean(L, 3) ? TRUE : FALSE;
			SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProfile, fPlayerOnly);
			if (pSoldier != nullptr && iSlot >= 0 && iSlot < static_cast<int>(pSoldier->inv.size()))
			{
				DeleteObj(&pSoldier->inv[iSlot]);
			}
			return 0;
		}

		int LuaFindItemMercID(lua_State* L)
		{
			BOOLEAN fFound = FALSE;
			if (lua_gettop(L) >= 2)
			{
				const int id = static_cast<int>(lua_tointeger(L, 1));
				const UINT16 usItem = static_cast<UINT16>(lua_tointeger(L, 2));
				if (id >= 0 && id < TOTAL_SOLDIERS && MercPtrs[id] != nullptr && MercPtrs[id]->bActive)
				{
					fFound = (FindObj(MercPtrs[id], usItem) != NO_SLOT) ? TRUE : FALSE;
				}
			}
			lua_pushboolean(L, fFound);
			return 1;
		}

		int LuaCheckHandPos(lua_State* L)
		{
			BOOLEAN fMatch = FALSE;
			if (lua_gettop(L) >= 2)
			{
				const int id = static_cast<int>(lua_tointeger(L, 1));
				const UINT16 usItem = static_cast<UINT16>(lua_tointeger(L, 2));
				if (id >= 0 && id < TOTAL_SOLDIERS && MercPtrs[id] != nullptr && MercPtrs[id]->bActive)
				{
					if (MercPtrs[id]->inv[HANDPOS].exists() && MercPtrs[id]->inv[HANDPOS].usItem == usItem)
					{
						fMatch = TRUE;
					}
				}
			}
			lua_pushboolean(L, fMatch);
			return 1;
		}

		int LuaGetItemClassInHand(lua_State* L)
		{
			BOOLEAN fMatch = FALSE;
			if (lua_gettop(L) >= 3)
			{
				const int id = static_cast<int>(lua_tointeger(L, 1));
				const int slot = static_cast<int>(lua_tointeger(L, 2));
				const UINT32 uiClass = static_cast<UINT32>(lua_tointeger(L, 3));
				if (id >= 0 && id < TOTAL_SOLDIERS && MercPtrs[id] != nullptr && MercPtrs[id]->bActive &&
					slot >= 0 && slot < static_cast<int>(MercPtrs[id]->inv.size()) && MercPtrs[id]->inv[slot].exists())
				{
					const UINT16 usItem = MercPtrs[id]->inv[slot].usItem;
					if (usItem < MAXITEMS && (Item[usItem].usItemClass & uiClass) != 0u)
					{
						fMatch = TRUE;
					}
				}
			}
			lua_pushboolean(L, fMatch);
			return 1;
		}

		int LuaCreateMoney(lua_State* L)
		{
			if (lua_gettop(L) < 4) return 0;
			const UINT16 uiItem = static_cast<UINT16>(lua_tointeger(L, 1));
			const UINT32 uiMoney = static_cast<UINT32>(lua_tointeger(L, 2));
			const INT32 sGridNo = static_cast<INT32>(lua_tointeger(L, 3));
			const UINT8 bLevel = static_cast<UINT8>(lua_tointeger(L, 4));

			OBJECTTYPE obj;
			if (CreateItem(uiItem, 100, &obj))
			{
				obj[0]->data.money.uiMoneyAmount = uiMoney;
				INT32 iWorldItem = 0;
				AddItemToPoolAndGetIndex(sGridNo, &obj, -1, bLevel, 0, 0, -1, &iWorldItem);
			}
			return 0;
		}

		// ---- Soldier, Profile, NPC & Face Helpers ----
		int LuaCheckMercID(lua_State* L)
		{
			INT32 iProfile = NO_PROFILE;
			if (lua_gettop(L) >= 1)
			{
				const int ubId = static_cast<int>(lua_tointeger(L, 1));
				if (ubId >= 0 && ubId < TOTAL_SOLDIERS && MercPtrs[ubId] != nullptr && MercPtrs[ubId]->bActive)
				{
					iProfile = MercPtrs[ubId]->ubProfile;
				}
			}
			lua_pushinteger(L, iProfile);
			return 1;
		}

		int LuaGetPlayerMercIDFromSlotID(lua_State* L)
		{
			INT32 iProfile = NO_PROFILE;
			if (lua_gettop(L) >= 1)
			{
				const int slot = static_cast<int>(lua_tointeger(L, 1));
				if (slot >= 0 && slot < TOTAL_SOLDIERS && MercPtrs[slot] != nullptr &&
					MercPtrs[slot]->bActive && MercPtrs[slot]->bTeam == OUR_TEAM)
				{
					iProfile = MercPtrs[slot]->ubProfile;
				}
			}
			lua_pushinteger(L, iProfile);
			return 1;
		}

		int LuaCheckSoldierLife(lua_State* L)
		{
			INT32 iLife = 0;
			if (lua_gettop(L) >= 1)
			{
				const UINT8 ubProf = static_cast<UINT8>(lua_tointeger(L, 1));
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProf, FALSE);
				if (pSoldier != nullptr)
				{
					iLife = static_cast<INT32>(pSoldier->stats.bLife);
				}
			}
			lua_pushinteger(L, iLife);
			return 1;
		}

		int LuaGetSoldierMaxLife(lua_State* L)
		{
			INT32 iMaxLife = 0;
			if (lua_gettop(L) >= 1)
			{
				const UINT8 ubProf = static_cast<UINT8>(lua_tointeger(L, 1));
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProf, FALSE);
				if (pSoldier != nullptr)
				{
					iMaxLife = static_cast<INT32>(pSoldier->stats.bLifeMax);
				}
			}
			lua_pushinteger(L, iMaxLife);
			return 1;
		}

		int LuaSetSoldierLife(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const UINT8 ubProf = static_cast<UINT8>(lua_tointeger(L, 1));
				const INT8 bLife = static_cast<INT8>(lua_tointeger(L, 2));
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProf, FALSE);
				if (pSoldier != nullptr)
				{
					pSoldier->stats.bLife = bLife;
					pSoldier->bBleeding = 0;
				}
			}
			return 0;
		}

		int LuaSetAltMercName(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const UINT8 ubProfile = static_cast<UINT8>(lua_tointeger(L, 1));
				const int iNameIdx = static_cast<int>(lua_tointeger(L, 2));
				const Legion2XmlTables& tables = GetRuntime().xmlTables;
				if (ubProfile < NUM_PROFILES && iNameIdx >= 0 && static_cast<size_t>(iNameIdx) < tables.mercNames.size())
				{
					const MercNameEntry& entry = tables.mercNames[static_cast<size_t>(iNameIdx)];
					if (entry.szAltName[0] != 0)
					{
						std::wcsncpy(gMercProfiles[ubProfile].zName, entry.szAltName, NAME_LENGTH - 1);
						gMercProfiles[ubProfile].zName[NAME_LENGTH - 1] = 0;
					}
					if (entry.szAltNickName[0] != 0)
					{
						std::wcsncpy(gMercProfiles[ubProfile].zNickname, entry.szAltNickName, NICKNAME_LENGTH - 1);
						gMercProfiles[ubProfile].zNickname[NICKNAME_LENGTH - 1] = 0;
					}
					SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProfile, FALSE);
					if (pSoldier != nullptr)
					{
						std::wcsncpy(pSoldier->name, gMercProfiles[ubProfile].zNickname, 9);
						pSoldier->name[9] = 0;
					}
				}
			}
			return 0;
		}

		int LuaSetHiddenNames(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const int idx = static_cast<int>(lua_tointeger(L, 1));
				const BOOLEAN fHidden = lua_toboolean(L, 2) ? TRUE : FALSE;
				if (idx >= 0 && idx < 500)
				{
					zHiddenNames[idx].Hidden = fHidden;
				}
			}
			return 0;
		}

		int LuaSetSoundProfile(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const int idx = static_cast<int>(lua_tointeger(L, 1));
				const BOOLEAN fEnabled = lua_toboolean(L, 2) ? TRUE : FALSE;
				if (idx >= 0 && idx < NUM_PROFILES)
				{
					gSoundProfileValue[idx].EnabledSound = fEnabled;
				}
			}
			return 0;
		}

		int LuaSetMercCivilianGroup(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const UINT8 ubProfile = static_cast<UINT8>(lua_tointeger(L, 1));
				const UINT8 ubGroup = static_cast<UINT8>(lua_tointeger(L, 2));
				if (ubProfile < NUM_PROFILES && ubGroup < NUM_CIV_GROUPS)
				{
					gMercProfiles[ubProfile].ubCivilianGroup = ubGroup;
					SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProfile, FALSE);
					if (pSoldier != nullptr)
					{
						pSoldier->ubCivilianGroup = ubGroup;
					}
				}
			}
			return 0;
		}

		int LuaTacticalMapRemoveProfil(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				const UINT8 ubProfile = static_cast<UINT8>(lua_tointeger(L, 1));
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProfile, FALSE);
				if (pSoldier != nullptr)
				{
					if (ubProfile < NUM_PROFILES)
					{
						gMercProfiles[ubProfile].sSectorX = 0;
						gMercProfiles[ubProfile].sSectorY = 0;
					}
					EndAIGuysTurn(pSoldier);
					RemoveManAsTarget(pSoldier);
					TacticalRemoveSoldier(pSoldier->ubID);
					CheckForEndOfBattle(TRUE);
				}
			}
			return 0;
		}

		int LuaCreateTacticalCivType(lua_State* L)
		{
			if (!lua_istable(L, -1))
			{
				return 0;
			}

			const int iProfile = TableGetInt(L, "ubProfile", NO_PROFILE);
			if (iProfile < 0)
			{
				return 0;
			}

			SOLDIERCREATE_STRUCT createStruct;
			createStruct.initialize();
			createStruct.ubProfile = (iProfile < NUM_PROFILES) ? static_cast<UINT8>(iProfile) : NO_PROFILE;
			createStruct.sSectorX = gWorldSectorX;
			createStruct.sSectorY = gWorldSectorY;
			createStruct.bSectorZ = gbWorldSectorZ;
			createStruct.bBodyType = static_cast<INT8>(TableGetInt(L, "bBodyType", REGMALE));
			createStruct.bTeam = static_cast<INT8>(TableGetInt(L, "bTeam", CIV_TEAM));
			createStruct.sInsertionGridNo = static_cast<INT32>(TableGetInt(L, "sInsertionGridNo", 0));
			createStruct.fPlayerMerc = TableGetBool(L, "fPlayerMerc", false) ? TRUE : FALSE;
			createStruct.ubDirection = static_cast<UINT8>(TableGetInt(L, "ubDirection", 0));

			const bool fRandomStats = TableGetBool(L, "RandomizeNewSoldierStats", false);
			if (fRandomStats)
			{
				RandomizeNewSoldierStats(&createStruct);
			}

			UINT8 ubNewId = NOBODY;
			SOLDIERTYPE* pNew = TacticalCreateSoldier(&createStruct, &ubNewId);
			if (pNew != nullptr)
			{
				if (!fRandomStats)
				{
					pNew->stats.bLife = static_cast<INT8>(TableGetInt(L, "bLife", pNew->stats.bLife));
					pNew->stats.bLifeMax = static_cast<INT8>(TableGetInt(L, "bLifeMax", pNew->stats.bLifeMax));
					pNew->stats.bAgility = static_cast<INT8>(TableGetInt(L, "bAgility", pNew->stats.bAgility));
					pNew->stats.bLeadership = static_cast<INT8>(TableGetInt(L, "bLeadership", pNew->stats.bLeadership));
					pNew->stats.bDexterity = static_cast<INT8>(TableGetInt(L, "bDexterity", pNew->stats.bDexterity));
					pNew->stats.bStrength = static_cast<INT8>(TableGetInt(L, "bStrength", pNew->stats.bStrength));
					pNew->stats.bWisdom = static_cast<INT8>(TableGetInt(L, "bWisdom", pNew->stats.bWisdom));
					pNew->stats.bExpLevel = static_cast<INT8>(TableGetInt(L, "bExpLevel", pNew->stats.bExpLevel));
					pNew->stats.bMarksmanship = static_cast<INT8>(TableGetInt(L, "bMarksmanship", pNew->stats.bMarksmanship));
					pNew->stats.bMedical = static_cast<INT8>(TableGetInt(L, "bMedical", pNew->stats.bMedical));
					pNew->stats.bMechanical = static_cast<INT8>(TableGetInt(L, "bMechanical", pNew->stats.bMechanical));
					pNew->stats.bExplosive = static_cast<INT8>(TableGetInt(L, "bExplosive", pNew->stats.bExplosive));
					pNew->stats.bScientific = static_cast<INT8>(TableGetInt(L, "bScientific", pNew->stats.bScientific));
				}

				pNew->bLastRenderVisibleValue = static_cast<INT8>(TableGetInt(L, "bLastRenderVisibleValue", pNew->bLastRenderVisibleValue));
				pNew->bVisible = static_cast<INT8>(TableGetInt(L, "bVisible", pNew->bVisible));
				pNew->flags.bHasKeys = TableGetBool(L, "Keys", false) ? TRUE : FALSE;

				struct SlotMap { const char* szKey; INT32 iSlot; };
				static const SlotMap kSlots[11] = {
					{ "HELMETPOS", HELMETPOS }, { "VESTPOS", VESTPOS }, { "LEGPOS", LEGPOS },
					{ "HEAD1POS", HEAD1POS }, { "HEAD2POS", HEAD2POS }, { "HANDPOS", HANDPOS },
					{ "SECONDHANDPOS", SECONDHANDPOS }, { "BIGPOCK1POS", BIGPOCK1POS },
					{ "BIGPOCK2POS", BIGPOCK2POS }, { "BIGPOCK3POS", BIGPOCK3POS },
					{ "BIGPOCK4POS", BIGPOCK4POS }
				};
				for (UINT32 i = 0u; i < 11u; ++i)
				{
					const int iItem = TableGetInt(L, kSlots[i].szKey, 0);
					if (iItem > 0 && iItem < MAXITEMS)
					{
						CreateItem(static_cast<UINT16>(iItem), 100, &(pNew->inv[kSlots[i].iSlot]));
					}
				}

				const int iCivGroup = TableGetInt(L, "ubCivilianGroup", NON_CIV_GROUP);
				if (iCivGroup >= 0 && iCivGroup < NUM_CIV_GROUPS)
				{
					pNew->ubCivilianGroup = static_cast<UINT8>(iCivGroup);
				}

				pNew->bCamo = static_cast<INT8>(TableGetInt(L, "bCamo", 0));
				if (pNew->bCamo != 0)
				{
					pNew->CreateSoldierPalettes();
				}
				if (pNew->bTeam == OUR_TEAM)
				{
					pNew->bVisible = 1;
				}

				AddSoldierToSector(ubNewId);
				AllTeamsLookForAll(NO_INTERRUPTS);
			}
			return 0;
		}

		int LuaSetSmallFace(lua_State* L)
		{
			if (lua_gettop(L) < 5) return 0;
			const INT8 eyesX = static_cast<INT8>(lua_tointeger(L, 1));
			const INT8 eyesY = static_cast<INT8>(lua_tointeger(L, 2));
			const INT8 mouthX = static_cast<INT8>(lua_tointeger(L, 3));
			const INT8 mouthY = static_cast<INT8>(lua_tointeger(L, 4));
			const UINT8 faceId = static_cast<UINT8>(lua_tointeger(L, 5));

			for (UINT32 i = 0u; i < 200u; ++i)
			{
				if (gRPCSmallFaceValues[i].FaceIndex == faceId)
				{
					gRPCSmallFaceValues[i].bEyesX = eyesX;
					gRPCSmallFaceValues[i].bEyesY = eyesY;
					gRPCSmallFaceValues[i].bMouthX = mouthX;
					gRPCSmallFaceValues[i].bMouthY = mouthY;
					break;
				}
			}
			return 0;
		}

		int LuaAddNewSmallFace(lua_State* L)
		{
			if (lua_gettop(L) < 5) return 0;
			const INT8 eyesX = static_cast<INT8>(lua_tointeger(L, 1));
			const INT8 eyesY = static_cast<INT8>(lua_tointeger(L, 2));
			const INT8 mouthX = static_cast<INT8>(lua_tointeger(L, 3));
			const INT8 mouthY = static_cast<INT8>(lua_tointeger(L, 4));
			const UINT8 faceId = static_cast<UINT8>(lua_tointeger(L, 5));

			for (UINT32 i = 0u; i < 200u; ++i)
			{
				if (gRPCSmallFaceValues[i].FaceIndex == 0 || gRPCSmallFaceValues[i].FaceIndex == faceId)
				{
					gRPCSmallFaceValues[i].uiIndex = static_cast<UINT8>(i);
					gRPCSmallFaceValues[i].bEyesX = eyesX;
					gRPCSmallFaceValues[i].bEyesY = eyesY;
					gRPCSmallFaceValues[i].bMouthX = mouthX;
					gRPCSmallFaceValues[i].bMouthY = mouthY;
					gRPCSmallFaceValues[i].FaceIndex = faceId;
					break;
				}
			}
			return 0;
		}

		int LuaSetDialogue(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const UINT16 usQuoteNum = static_cast<UINT16>(lua_tointeger(L, 1));
				const UINT8 ubTargetNPC = static_cast<UINT8>(lua_tointeger(L, 2));
				// Consume legacy Legion 2 Lua flags immediately at enqueue time; per-event metadata eliminates queue races.
				const BOOLEAN fSuppressAudio = gLuaGlobal[665].fGlobalLuaBool;
				gLuaGlobal[665].fGlobalLuaBool = FALSE;
				gLuaGlobal[666].fGlobalLuaBool = FALSE;

				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubTargetNPC, FALSE);
				if (pSoldier != nullptr)
				{
					char szCustomEdt[MAX_PATH];
					std::snprintf(szCustomEdt, sizeof(szCustomEdt), "MERCEDT\\Legion2_%03u.EDT", static_cast<unsigned>(ubTargetNPC));
					if (FileExists(szCustomEdt))
					{
						char szCustomSound[MAX_PATH] = "";
						if (!fSuppressAudio && gSoundProfileValue[ubTargetNPC].EnabledSound == TRUE)
						{
							// Only attach audio if a matching Legion2-bank voice clip exists; never play unrelated combat speech.
							const char* const exts[2] = { "ogg", "wav" };
#if defined(RUSSIAN) && !defined(JA2UB)
							const char* const prefixes[2] = { "r_", "" };
							const size_t prefixCount = 2u;
#else
							const char* const prefixes[1] = { "" };
							const size_t prefixCount = 1u;
#endif
							bool foundSound = false;
							for (size_t p = 0u; p < prefixCount && !foundSound; ++p)
							{
								for (size_t i = 0u; i < 2u && !foundSound; ++i)
								{
									char szCand[MAX_PATH];
									std::snprintf(szCand, sizeof(szCand), "SPEECH\\%sLegion2_%03u_%03u.%s",
										prefixes[p], static_cast<unsigned>(ubTargetNPC), static_cast<unsigned>(usQuoteNum), exts[i]);
									if (FileExists(szCand))
									{
										std::strncpy(szCustomSound, szCand, sizeof(szCustomSound) - 1u);
										szCustomSound[sizeof(szCustomSound) - 1u] = '\0';
										foundSound = true;
									}
								}
							}
						}
						TacticalCharacterCustomDialogue(pSoldier, usQuoteNum, szCustomEdt, szCustomSound);
					}
					else
					{
						TacticalCharacterDialogue(pSoldier, usQuoteNum);
					}
				}
			}
			return 0;
		}

		int LuaSetNpcRecordData(lua_State* L)
		{
			if (!lua_istable(L, -1)) return 0;
			const int iRec = TableGetInt(L, "Record", -1);
			const int iNpc = TableGetInt(L, "ubNPC", -1);
			if (iRec < 0 || iRec >= static_cast<int>(MAX_NPC_RECORDS) || iNpc < 0 || iNpc >= static_cast<int>(MAX_PROFILES))
			{
				return 0;
			}

			NpcQuoteOverride& dst = GetRuntime().npcOverrides[iNpc][iRec];
			std::memset(&dst, 0, sizeof(dst));
			dst.fActive = TableGetBool(L, "UpdateRecord", true) ? TRUE : FALSE;

			const int iFlag = TableGetInt(L, "fFlags", 0);
			if (iFlag == 1) dst.fFlags = QUOTE_FLAG_SAID;
			else if (iFlag == 2) dst.fFlags = QUOTE_FLAG_ERASE_ONCE_SAID;
			else dst.fFlags = QUOTE_FLAG_SAY_ONCE_PER_CONVO;

			constexpr INT32 kNoMove = NOWHERE;
			constexpr UINT16 kNoFact = static_cast<UINT16>(MAX_FACTS - 1);

			dst.sRequiredItem = static_cast<INT16>(TableGetInt(L, "sRequiredItem", 0));
			dst.sRequiredGridNo = static_cast<INT32>(TableGetInt(L, "sRequiredGridNo", kNoMove));
			dst.usFactMustBeTrue = static_cast<UINT16>(TableGetInt(L, "usFactMustBeTrue", kNoFact));
			dst.usFactMustBeFalse = static_cast<UINT16>(TableGetInt(L, "usFactMustBeFalse", kNoFact));
			dst.ubQuest = static_cast<UINT8>(TableGetInt(L, "ubQuest", 255));
			dst.ubFirstDay = static_cast<UINT8>(TableGetInt(L, "ubFirstDay", 0));
			dst.ubLastDay = static_cast<UINT8>(TableGetInt(L, "ubLastDay", 0));
			dst.ubApproachRequired = static_cast<UINT8>(TableGetInt(L, "ubApproachRequired", 0));
			dst.ubOpinionRequired = static_cast<UINT8>(TableGetInt(L, "ubOpinionRequired", 0));
			dst.ubQuoteNum = static_cast<UINT8>(TableGetInt(L, "ubQuoteNum", 255));
			dst.ubNumQuotes = static_cast<UINT8>(TableGetInt(L, "ubNumQuotes", 0));
			dst.ubStartQuest = static_cast<UINT8>(TableGetInt(L, "ubStartQuest", 255));
			dst.ubEndQuest = static_cast<UINT8>(TableGetInt(L, "ubEndQuest", 255));
			dst.ubTriggerNPC = static_cast<UINT8>(TableGetInt(L, "ubTriggerNPC", NO_PROFILE));
			dst.ubTriggerNPCRec = static_cast<UINT8>(TableGetInt(L, "ubTriggerNPCRec", 0));
			dst.usSetFactTrue = static_cast<UINT16>(TableGetInt(L, "usSetFactTrue", kNoFact));
			dst.usGiftItem = static_cast<UINT16>(TableGetInt(L, "usGiftItem", 0));
			if (TableHasField(L, "usGoToGridNo"))
			{
				dst.sGoToGridNo = static_cast<INT32>(TableGetInt(L, "usGoToGridNo", kNoMove));
			}
			else
			{
				dst.sGoToGridNo = static_cast<INT32>(TableGetInt(L, "usGoToGridno", kNoMove));
			}
			dst.sActionData = static_cast<INT16>(TableGetInt(L, "sActionData", 0));
			dst.ubApproachData = static_cast<UINT8>(TableGetInt(L, "ubApproachData", 0));
			return 0;
		}

		int LuaRestoreNpcRecord(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const UINT8 ubNPC = static_cast<UINT8>(lua_tointeger(L, 1));
				const UINT8 ubRecord = static_cast<UINT8>(lua_tointeger(L, 2));
				if (ubNPC < MAX_PROFILES && ubRecord < MAX_NPC_RECORDS)
				{
					RefreshNPCScriptRecord(ubNPC, ubRecord);
				}
			}
			return 0;
		}

		int LuaRefreshNpcScriptRecord(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				RefreshNPCScriptRecord(static_cast<UINT8>(lua_tointeger(L, 1)), static_cast<UINT8>(lua_tointeger(L, 2)));
			}
			return 0;
		}

		int LuaReloadQuoteFile(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				ReloadQuoteFile(static_cast<UINT8>(lua_tointeger(L, 1)));
			}
			return 0;
		}

		int LuaReloadNpcFile(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				ReloadQuoteFile(static_cast<UINT8>(lua_tointeger(L, 1)));
			}
			return 0;
		}

		int LuaEnsureQuoteFileLoaded(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				EnsureQuoteFileLoaded(static_cast<UINT8>(lua_tointeger(L, 1)));
			}
			return 0;
		}

		int LuaCheckNpcWithinAim(lua_State* L)
		{
			BOOLEAN fWithin = FALSE;
			if (lua_gettop(L) >= 3)
			{
				const UINT8 ubFirst = static_cast<UINT8>(lua_tointeger(L, 1));
				const UINT8 ubSecond = static_cast<UINT8>(lua_tointeger(L, 2));
				const UINT8 ubMaxDist = static_cast<UINT8>(lua_tointeger(L, 3));
				SOLDIERTYPE* p1 = FindSoldierByProfileID(ubFirst, FALSE);
				SOLDIERTYPE* p2 = FindSoldierByProfileID(ubSecond, TRUE);
				if (p1 != nullptr && p2 != nullptr && p1->bInSector && p2->bInSector)
				{
					if (PythSpacesAway(p1->sGridNo, p2->sGridNo) <= ubMaxDist)
					{
						fWithin = TRUE;
					}
				}
			}
			lua_pushboolean(L, fWithin);
			return 1;
		}

		int LuaCheckTalkerMercID(lua_State* L)
		{
			INT32 iProfile = NO_PROFILE;
			if (gpSrcSoldier != nullptr && gpSrcSoldier->ubProfile != NO_PROFILE)
			{
				iProfile = gpSrcSoldier->ubProfile;
			}
			lua_pushinteger(L, iProfile);
			return 1;
		}

		int LuaSetMercStatusFlags(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const UINT8 ubProf = static_cast<UINT8>(lua_tointeger(L, 1));
				const int iFlagIdx = static_cast<int>(lua_tointeger(L, 2));
				SOLDIERTYPE* pSoldier = FindSoldierByProfileID(ubProf, FALSE);
				if (pSoldier != nullptr)
				{
					if (iFlagIdx == 0) pSoldier->flags.uiStatusFlags |= SOLDIER_MONSTER;
					else if (iFlagIdx == 1) pSoldier->flags.uiStatusFlags |= SOLDIER_ANIMAL;
					else if (iFlagIdx == 2) pSoldier->flags.uiStatusFlags |= SOLDIER_VEHICLE;
				}
			}
			return 0;
		}

		// ---- Sectors, Enemies, Facts, Events & Lights ----
		int LuaAddEnemyToSector(lua_State* L)
		{
			if (lua_gettop(L) < 5) return 0;
			const INT16 x = static_cast<INT16>(lua_tointeger(L, 1));
			const INT16 y = static_cast<INT16>(lua_tointeger(L, 2));
			const UINT8 ubTroops = static_cast<UINT8>(lua_tointeger(L, 3));
			const UINT8 ubElites = static_cast<UINT8>(lua_tointeger(L, 4));
			const UINT8 ubCreatures = static_cast<UINT8>(lua_tointeger(L, 5));
			if (x >= 1 && x <= 16 && y >= 1 && y <= 16)
			{
				SECTORINFO& sec = SectorInfo[SECTOR(x, y)];
				sec.ubNumTroops = ubTroops;
				sec.ubNumElites = ubElites;
				sec.ubNumCreatures = ubCreatures;
			}
			return 0;
		}

		int LuaSectorEnemyControlled(lua_State* L)
		{
			BOOLEAN fEnemy = FALSE;
			if (lua_gettop(L) >= 1)
			{
				// Legion 2 scripts pass CALCULATE_STRATEGIC_INDEX(x, y) directly (0..MAP_WORLD_X*MAP_WORLD_Y-1).
				const int iStratIdx = static_cast<int>(lua_tointeger(L, 1));
				if (iStratIdx >= 0 && iStratIdx < (MAP_WORLD_X * MAP_WORLD_Y))
				{
					fEnemy = StrategicMap[iStratIdx].fEnemyControlled;
				}
			}
			lua_pushboolean(L, fEnemy);
			return 1;
		}

		int LuaAltNewMap(lua_State* L)
		{
			if (lua_gettop(L) >= 3)
			{
				const INT16 x = static_cast<INT16>(lua_tointeger(L, 1));
				const INT16 y = static_cast<INT16>(lua_tointeger(L, 2));
				const BOOLEAN fAlt = lua_toboolean(L, 3) ? TRUE : FALSE;
				if (x >= 1 && x <= 16 && y >= 1 && y <= 16)
				{
					GetRuntime().saveState.ubAltNewSectors[SECTOR(x, y)] = fAlt ? 1u : 0u;
				}
			}
			return 0;
		}

		int LuaSetNumberOfBloodCatsInSector(lua_State* L)
		{
			if (lua_gettop(L) >= 4)
			{
				const INT16 x = static_cast<INT16>(lua_tointeger(L, 1));
				const INT16 y = static_cast<INT16>(lua_tointeger(L, 2));
				if (x >= 1 && x <= 16 && y >= 1 && y <= 16)
				{
					SECTORINFO& sec = SectorInfo[SECTOR(x, y)];
					sec.bBloodCats = static_cast<INT8>(lua_tointeger(L, 3));
					sec.bBloodCatPlacements = static_cast<INT8>(lua_tointeger(L, 4));
				}
			}
			return 0;
		}

		int LuaSetTacticalStatusGroupAttack(lua_State* L)
		{
			if (lua_gettop(L) >= 3)
			{
				// All 18 Legion 2 Lua calls pass (sector, group, statusVal).
				const int iSec = static_cast<int>(lua_tointeger(L, 1));
				const int iGroup = static_cast<int>(lua_tointeger(L, 2));
				const UINT8 ubVal = static_cast<UINT8>(lua_tointeger(L, 3));
				if (iSec >= 0 && iSec < static_cast<int>(NUM_SECTORS) &&
					iGroup >= 0 && iGroup < static_cast<int>(MAX_CIV_GROUPS))
				{
					GetRuntime().saveState.ubAtakSektor[iSec][iGroup] = ubVal;
				}
			}
			return 0;
		}

		int LuaAddModfHistoryToPlayersLog(lua_State* L)
		{
			if (lua_gettop(L) >= 5)
			{
				const UINT8 ubCode = static_cast<UINT8>(lua_tointeger(L, 1));
				const UINT8 ubSecondCode = static_cast<UINT8>(lua_tointeger(L, 2));
				const UINT32 uiDate = static_cast<UINT32>(lua_tointeger(L, 3));
				const INT16 sX = static_cast<INT16>(lua_tointeger(L, 4));
				const INT16 sY = static_cast<INT16>(lua_tointeger(L, 5));
				if (lua_gettop(L) >= 6)
				{
					GetRuntime().iPendingHistoryLogId = static_cast<INT32>(lua_tointeger(L, 6));
				}
				AddHistoryToPlayersLog(ubCode, ubSecondCode, uiDate, sX, sY);
			}
			return 0;
		}

		int LuaCheckFact(lua_State* L)
		{
			BOOLEAN fResult = FALSE;
			if (lua_gettop(L) >= 2)
			{
				const UINT16 usFact = static_cast<UINT16>(lua_tointeger(L, 1));
				const UINT8 ubProfile = static_cast<UINT8>(lua_tointeger(L, 2));
				fResult = CheckFact(usFact, ubProfile);
			}
			lua_pushboolean(L, fResult);
			return 1;
		}

		int LuaGetEndDay(lua_State* L)
		{
			lua_pushinteger(L, static_cast<int>(GetRuntime().saveState.uiEndDayCount));
			return 1;
		}

		int LuaSetEndDay(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				GetRuntime().saveState.uiEndDayCount = static_cast<UINT32>(lua_tointeger(L, 1));
			}
			return 0;
		}

		int LuaSetTimeCursor(lua_State*)
		{
			gTacticalStatus.uiFlags |= ENGAGED_IN_CONV;
			giNPCReferenceCount = 1;
			return 0;
		}

		int LuaSetLegionGridno(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				const UINT32 idx = static_cast<UINT32>(lua_tointeger(L, 1));
				const INT32 gridno = static_cast<INT32>(lua_tointeger(L, 2));
				if (idx < MAX_DOOR_GRIDNOS)
				{
					GetRuntime().options.iDoorGridno[idx] = gridno;
				}
			}
			return 0;
		}

		int LuaRemoveAllLightEffectFromTile(lua_State*)
		{
			ResetLightEffects();
			return 0;
		}

		int LuaNewLightEffect(lua_State* L)
		{
			if (lua_gettop(L) >= 3)
			{
				NewLightEffect(
					static_cast<INT32>(lua_tointeger(L, 1)),
					static_cast<UINT8>(lua_tointeger(L, 2)),
					static_cast<UINT8>(lua_tointeger(L, 3)));
			}
			return 0;
		}

		int LuaRemoveLightEffectFromTile(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				RemoveLightEffectFromTile(static_cast<INT32>(lua_tointeger(L, 1)));
			}
			return 0;
		}

		int LuaInitStrategicMovementCosts(lua_State*)
		{
			InitStrategicMovementCosts();
			return 0;
		}

		int LuaDeleteStrategicEvent(lua_State* L)
		{
			if (lua_gettop(L) >= 2)
			{
				DeleteStrategicEvent(
					static_cast<UINT8>(lua_tointeger(L, 1)),
					static_cast<UINT32>(lua_tointeger(L, 2)));
			}
			return 0;
		}

		int LuaDeleteAllStrategicEventsOfType(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				DeleteAllStrategicEventsOfType(static_cast<UINT8>(lua_tointeger(L, 1)));
			}
			return 0;
		}

		int LuaDeleteAllStrategicEvents(lua_State*)
		{
			DeleteAllStrategicEvents();
			return 0;
		}

		int LuaSetLaptopBroken(lua_State* L)
		{
			if (lua_gettop(L) >= 1)
			{
				GetRuntime().saveState.ubLaptopRandomBroken = lua_toboolean(L, 1) ? 1u : 0u;
			}
			return 0;
		}

		int LuaSetBadSectorsList(lua_State*)
		{
			// Placeholder for optional r2275 custom map movement hook (commented out in default scripts).
			return 0;
		}

		int LuaSetTravelRatingSector(lua_State*)
		{
			return 0;
		}

		int LuaSetTraversabilitySector(lua_State*)
		{
			return 0;
		}

		// ---- Script execution helper ----
		BOOLEAN RunScriptFunction(const char* szFilePath, const char* szFuncName)
		{
			if (szFilePath == nullptr || !FileExists(const_cast<STR>(szFilePath)))
			{
				return FALSE;
			}
			LuaScopeState ls(true);
			IniFunction(ls.L(), TRUE);
			IniGlobalGameSetting(ls.L());
			if (!ls.L.EvalFile(szFilePath))
			{
				DebugMsg(TOPIC_JA2, DBG_LEVEL_1, String("Legion2 Lua EvalFile failed: %s", szFilePath));
				return FALSE;
			}
			if (szFuncName != nullptr && szFuncName[0] != '\0')
			{
				LuaFunction(ls.L, szFuncName).Call(0);
			}
			return TRUE;
		}
	}

	void RegisterLuaBindings(lua_State* L)
	{
		if (L == nullptr)
		{
			return;
		}

		// Item & Weapon bindings
		lua_register(L, "Legion2_SetNewItem", LuaSetNewItem);
		lua_register(L, "Legion2_SetNewWeapon", LuaSetNewWeapon);
		lua_register(L, "Legion2_AddMercInventory", LuaAddMercInventory);
		lua_register(L, "Legion2_CheckMercInventory", LuaCheckMercInventory);
		lua_register(L, "Legion2_CheckProfileInventory", LuaCheckProfileInventory);
		lua_register(L, "Legion2_CheckProfilSlotInventory", LuaCheckProfilSlotInventory);
		lua_register(L, "CheckProfilSlotInventory", LuaCheckProfilSlotInventory);
		lua_register(L, "Legion2_DelAllMercInventory", LuaDelAllMercInventory);
		lua_register(L, "DelAllMercInventory", LuaDelAllMercInventory);
		lua_register(L, "Legion2_FindItemMercID", LuaFindItemMercID);
		lua_register(L, "FindItemMercID", LuaFindItemMercID);
		lua_register(L, "Legion2_CheckHandPos", LuaCheckHandPos);
		lua_register(L, "Legion2_GetItemClassInHand", LuaGetItemClassInHand);
		lua_register(L, "Legion2_CreateMoney", LuaCreateMoney);

		// Profile, Soldier, NPC & Face bindings
		lua_register(L, "Legion2_LoadAimIni", LuaLoadAimIni);
		lua_register(L, "Legion2_LoadMercIni", LuaLoadMercIni);
		lua_register(L, "Legion2_LoadNpcIni", LuaLoadNpcIni);
		// Original Legion 2 LuaInitNPCs.cpp:1072-1074:
		// Legion2_CheckMercID() takes 0 args (active talker profile); Legion2_CheckTalkerMercID(ubID) takes 1 arg.
		lua_register(L, "Legion2_CheckMercID", LuaCheckTalkerMercID);
		lua_register(L, "Legion2_GetPlayerMercIDFromSlotID", LuaGetPlayerMercIDFromSlotID);
		lua_register(L, "Legion2_CheckSoldierLife", LuaCheckSoldierLife);
		lua_register(L, "Legion2_GetSoldierMaxLife", LuaGetSoldierMaxLife);
		lua_register(L, "GetSoldierMaxLife", LuaGetSoldierMaxLife);
		lua_register(L, "Legion2_SetSoldierLife", LuaSetSoldierLife);
		lua_register(L, "Legion2_SetAltMercName", LuaSetAltMercName);
		lua_register(L, "Legion2_SetHiddenNames", LuaSetHiddenNames);
		lua_register(L, "Legion2_SetSoundProfile", LuaSetSoundProfile);
		lua_register(L, "Legion2_SetMercCivilianGroup", LuaSetMercCivilianGroup);
		lua_register(L, "SetMercCivilianGroup", LuaSetMercCivilianGroup);
		lua_register(L, "TacticalMapRemoveProfil", LuaTacticalMapRemoveProfil);
		lua_register(L, "Legion2_CreateTacticalCivType", LuaCreateTacticalCivType);
		lua_register(L, "Legion2_AddNewSmallFace", LuaAddNewSmallFace);
		lua_register(L, "Legion2_SetSmallFace", LuaSetSmallFace);
		lua_register(L, "Legion2_SetDialogue", LuaSetDialogue);
		lua_register(L, "Legion2_SetNPCRecordData", LuaSetNpcRecordData);
		lua_register(L, "Legion2_RestoreNPCRecord", LuaRestoreNpcRecord);
		lua_register(L, "Legion2_RefreshNPCScriptRecord", LuaRefreshNpcScriptRecord);
		lua_register(L, "RefreshNPCScriptRecord", LuaRefreshNpcScriptRecord);
		lua_register(L, "Legion2_ReloadQuoteFile", LuaReloadQuoteFile);
		lua_register(L, "ReloadQuoteFile", LuaReloadQuoteFile);
		lua_register(L, "Legion2_ReloadNPCFile", LuaReloadNpcFile);
		lua_register(L, "ReloadNPCFile", LuaReloadNpcFile);
		lua_register(L, "Legion2_EnsureQuoteFileLoaded", LuaEnsureQuoteFileLoaded);
		lua_register(L, "EnsureQuoteFileLoaded", LuaEnsureQuoteFileLoaded);
		lua_register(L, "Legion2_CheckNPCWithinAIM", LuaCheckNpcWithinAim);
		lua_register(L, "Legion2_CheckTalkerMercID", LuaCheckMercID);
		lua_register(L, "Legion2_CheckTalkerID", LuaCheckTalkerMercID);
		lua_register(L, "Legion2_SetMercuiStatusFlags", LuaSetMercStatusFlags);

		// Sector, Event, Fact & Misc bindings
		lua_register(L, "Legion2_AddEnemyToSector", LuaAddEnemyToSector);
		lua_register(L, "Legion2_SectorEnemyControlled", LuaSectorEnemyControlled);
		lua_register(L, "Legion2_AltNewMap", LuaAltNewMap);
		lua_register(L, "Legion2_SetNumberOfBloodCatsInSector", LuaSetNumberOfBloodCatsInSector);
		lua_register(L, "Legion2_SetTacticalStatusGroupAttack", LuaSetTacticalStatusGroupAttack);
		lua_register(L, "Legion2_AddModfHistoryToPlayersLog", LuaAddModfHistoryToPlayersLog);
		lua_register(L, "Legion2_CheckFact", LuaCheckFact);
		lua_register(L, "CheckFact", LuaCheckFact);
		lua_register(L, "Legion2_GetEndDay", LuaGetEndDay);
		lua_register(L, "Legion2_SetEndDay", LuaSetEndDay);
		lua_register(L, "Legion2_SetTimeCursor", LuaSetTimeCursor);
		lua_register(L, "SetTimeCursor", LuaSetTimeCursor);
		lua_register(L, "Legion2_SetLegionGridno", LuaSetLegionGridno);
		lua_register(L, "Legion2_RemoveAllLightEffectFromTile", LuaRemoveAllLightEffectFromTile);
		lua_register(L, "Legion2_NewLightEffect", LuaNewLightEffect);
		lua_register(L, "NewLightEffect", LuaNewLightEffect);
		lua_register(L, "Legion2_RemoveLightEffectFromTile", LuaRemoveLightEffectFromTile);
		lua_register(L, "RemoveLightEffectFromTile", LuaRemoveLightEffectFromTile);
		lua_register(L, "InitStrategicMovementCosts", LuaInitStrategicMovementCosts);
		lua_register(L, "Legion2_DeleteStrategicEvent", LuaDeleteStrategicEvent);
		lua_register(L, "DeleteStrategicEvent", LuaDeleteStrategicEvent);
		lua_register(L, "Legion2_DeleteAllStrategicEventsOfType", LuaDeleteAllStrategicEventsOfType);
		lua_register(L, "DeleteAllStrategicEventsOfType", LuaDeleteAllStrategicEventsOfType);
		lua_register(L, "Legion2_DeleteAllStrategicEvents", LuaDeleteAllStrategicEvents);
		lua_register(L, "DeleteAllStrategicEvents", LuaDeleteAllStrategicEvents);
		lua_register(L, "SetLaptopBroken", LuaSetLaptopBroken);
		lua_register(L, "Legion2_SetBadSectorsList", LuaSetBadSectorsList);
		lua_register(L, "Legion2_SetTravelRatingSector", LuaSetTravelRatingSector);
		lua_register(L, "Legion2_SetTraversabilitySector", LuaSetTraversabilitySector);
	}

	void PushLuaGlobals(lua_State* L)
	{
		if (L == nullptr)
		{
			return;
		}
		const Legion2Runtime& rt = GetRuntime();

		lua_pushboolean(L, rt.saveState.ubLaptopRandomBroken ? 1 : 0);
		lua_setglobal(L, "Legion2_bLaptopRandomBroken");

		lua_pushinteger(L, gGameOptions.ubInventorySystem);
		lua_setglobal(L, "Legion2_InventorySystem");

		lua_pushboolean(L, LaptopSaveInfo.fBobbyRSiteCanBeAccessed ? 1 : 0);
		lua_setglobal(L, "Legion2_BobbyRSiteCanBeAccessed");

		lua_pushboolean(L, gGameExternalOptions.gBriefingRoom ? 1 : 0);
		lua_setglobal(L, "Legion2_BriefingRoom");

		lua_pushinteger(L, rt.saveState.ubGameEndDay);
		lua_setglobal(L, "Legion2_GameEndDay");

		lua_pushinteger(L, static_cast<lua_Integer>(guiCurrentSaveGameVersion));
		lua_setglobal(L, "Legion2_guiCurrentSaveGameVersion");

		lua_pushinteger(L, static_cast<lua_Integer>(rt.options.uiDefEndDay[0]));
		lua_setglobal(L, "Legion2_iniEndDay0");
		lua_pushinteger(L, static_cast<lua_Integer>(rt.options.uiDefEndDay[1]));
		lua_setglobal(L, "Legion2_iniEndDay1");
		lua_pushinteger(L, static_cast<lua_Integer>(rt.options.uiDefEndDay[2]));
		lua_setglobal(L, "Legion2_iniEndDay2");
		lua_pushinteger(L, static_cast<lua_Integer>(rt.options.uiDefEndDay[3]));
		lua_setglobal(L, "Legion2_iniEndDay3");

		lua_pushboolean(L, rt.options.fRandomArrivalSector ? 1 : 0);
		lua_setglobal(L, "Legion2_RandomArrivalSector");
	}

	void RunCampaignInitScripts()
	{
		RunScriptFunction("scripts\\Legion2_Campaign Init.lua", "InitWorld");
		RunScriptFunction("scripts\\Legion2_Campaign Init_Custom.lua", "InitWorld");
	}

	void RunStrategicLayerInitScript()
	{
		LetLuaGameInit(2);
	}

	void RunLoadItemsScripts()
	{
		if (!GetRuntime().options.fLoadItemsLua)
		{
			return;
		}
		for (UINT32 id = ITEM_FIRST_LUA; id <= ITEM_LAST_LUA; ++id)
		{
			char szFile[MAX_PATH];
			std::snprintf(szFile, sizeof(szFile), "scripts\\Legion2_Items\\%03u.lua", id);
			if (!FileExists(szFile))
			{
				continue;
			}
			LuaScopeState ls(true);
			IniFunction(ls.L(), TRUE);
			IniGlobalGameSetting(ls.L());
			if (ls.L.EvalFile(szFile))
			{
				LuaFunction(ls.L, "Items").Param(static_cast<int>(id)).Call(0);
			}
		}
	}

	void RunRpcSmallFacesScripts()
	{
		RunScriptFunction("scripts\\Legion2_RPCFacesSmall.lua", "SmallFaces");
		RunScriptFunction("scripts\\Legion2_RPCFacesSmall_Custom.lua", "SmallFaces");
	}

	void RunLoadSavePatchScripts()
	{
		RunScriptFunction("scripts\\Legion2_LoadSavePatch.lua", "NpcDataRestore");
		RunScriptFunction("scripts\\Legion2_LoadSavePatch.lua", "InitPatche");
		RunScriptFunction("scripts\\Legion2_LoadSavePatch_Custom.lua", "InitPatche");
	}

	void RunUpdateCustomMapMovementCostsScript()
	{
		RunScriptFunction("scripts\\Legion2_UpdateCustomMapMovementCosts.lua", "UpdateCustomMapMovementCosts");
	}

	BOOLEAN RunNpcActionScript(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum)
	{
		char szFile[MAX_PATH];
		std::snprintf(szFile, sizeof(szFile), "scripts\\Legion2_HandleNPCDoAction\\%03u.lua", static_cast<unsigned>(usActionCode));
		if (!FileExists(szFile))
		{
			return FALSE;
		}

		LuaScopeState ls(true);
		IniFunction(ls.L(), TRUE);
		IniGlobalGameSetting(ls.L());
		if (!ls.L.EvalFile(szFile))
		{
			DebugMsg(TOPIC_JA2, DBG_LEVEL_1, String("Legion2 NPC action script failed: %s", szFile));
			return FALSE;
		}

		LuaFunction(ls.L, "LoadScr")
			.Param(static_cast<int>(ubTargetNPC))
			.Param(static_cast<int>(usActionCode))
			.Param(static_cast<int>(ubQuoteNum))
			.Call(0);
		return TRUE;
	}

	BOOLEAN RunStrategicEventScript(UINT8 ubCallbackId, UINT32 uiTimeStamp, UINT32 uiTimeOffset, UINT8 ubEventType, UINT8 ubFlags, UINT32 uiParam)
	{
		BOOLEAN fAnyRan = FALSE;
		static const char* const kScripts[2] = {
			"scripts\\Legion2_GameEventHook.lua",
			"scripts\\Legion2_GameEventHook_Custom.lua"
		};

		for (int i = 0; i < 2; ++i)
		{
			if (!FileExists(const_cast<STR>(kScripts[i])))
			{
				continue;
			}
			LuaScopeState ls(true);
			IniFunction(ls.L(), TRUE);
			IniGlobalGameSetting(ls.L());
			if (ls.L.EvalFile(kScripts[i]))
			{
				LuaFunction(ls.L, "ExecuteStrategicEvent")
					.Param(static_cast<int>(ubCallbackId))
					.Param(static_cast<int>(uiTimeStamp))
					.Param(static_cast<int>(uiTimeOffset))
					.Param(static_cast<int>(ubEventType))
					.Param(static_cast<int>(ubFlags))
					.Param(static_cast<int>(uiParam))
					.Call(0);
				fAnyRan = TRUE;
			}
		}
		return fAnyRan;
	}

	BOOLEAN RunNpcDataScript(UINT8 ubNPC)
	{
		if (!GetRuntime().options.fLoadNpcDataLua || ubNPC >= MAX_PROFILES)
		{
			return FALSE;
		}
		char szFile[MAX_PATH];
		std::snprintf(szFile, sizeof(szFile), "scripts\\Legion2_NPCData\\%03u.lua", static_cast<unsigned>(ubNPC));
		if (!FileExists(szFile))
		{
			return FALSE;
		}

		LuaScopeState ls(true);
		IniFunction(ls.L(), TRUE);
		IniGlobalGameSetting(ls.L());
		if (!ls.L.EvalFile(szFile))
		{
			return FALSE;
		}

		LuaFunction(ls.L, "NpcData").Param(static_cast<int>(ubNPC)).Call(0);
		return TRUE;
	}

	BOOLEAN RunCheckFactScript(UINT16 usFact, UINT8 ubProfileID)
	{
		static bool sInCheckFact = false;
		if (sInCheckFact)
		{
			return FALSE;
		}
		sInCheckFact = true;

		BOOLEAN fAnyRan = FALSE;
		static const char* const kScripts[2] = {
			"scripts\\Quests.lua",
			"scripts\\Quests_Custom.lua"
		};

		for (int i = 0; i < 2; ++i)
		{
			if (!FileExists(const_cast<STR>(kScripts[i])))
			{
				continue;
			}
			LuaScopeState ls(true);
			IniFunction(ls.L(), TRUE);
			IniGlobalGameSetting(ls.L());
			if (ls.L.EvalFile(kScripts[i]))
			{
				lua_getglobal(ls.L(), "Legion2_CheckFact");
				const bool hasFunc = lua_isfunction(ls.L(), -1) != 0;
				lua_pop(ls.L(), 1);
				if (hasFunc)
				{
					LuaFunction(ls.L, "Legion2_CheckFact")
						.Param(static_cast<int>(usFact))
						.Param(static_cast<int>(ubProfileID))
						.Call(0);
					fAnyRan = TRUE;
				}
			}
		}

		sInCheckFact = false;
		return fAnyRan;
	}
#else
	void RegisterLuaBindings(lua_State*) {}
	void PushLuaGlobals(lua_State*) {}
	void RunCampaignInitScripts() {}
	void RunStrategicLayerInitScript() {}
	void RunLoadItemsScripts() {}
	void RunRpcSmallFacesScripts() {}
	void RunLoadSavePatchScripts() {}
	void RunUpdateCustomMapMovementCostsScript() {}
	BOOLEAN RunNpcActionScript(UINT8, UINT16, UINT8) { return FALSE; }
	BOOLEAN RunStrategicEventScript(UINT8, UINT32, UINT32, UINT8, UINT8, UINT32) { return FALSE; }
	BOOLEAN RunNpcDataScript(UINT8) { return FALSE; }
	BOOLEAN RunCheckFactScript(UINT16, UINT8) { return FALSE; }
#endif
}
