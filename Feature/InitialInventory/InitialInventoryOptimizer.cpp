#include <algorithm>
#include <cstdint>
#include <vector>

#include "InitialInventoryOptimizer.h"
#include "InitialInventoryPolicy.h"
#include "Feature/CampaignMod/CampaignMod.h"

#include "builddefines.h"
#include "Animation Control.h"
#include "Debug.h"
#include "Game Clock.h"
#include "GameSettings.h"
#include "Handle Items.h"
#include "Interface.h"
#include "Isometric Utils.h"
#include "Item Types.h"
#include "Items.h"
#include "Map Information.h"
#include "mapscreen.h"
#include "merc entering.h"
#include "message.h"
#include "Overhead.h"
#include "Soldier Control.h"
#include "Soldier Create.h"
#include "strategic.h"
#include "StrategicMap.h"
#include "Tactical Save.h"
#include "Text.h"
#include "Weapons.h"
#include "World Items.h"
#include "WorldDef.h"

#ifdef JA2UB
#include "ub_config.h"
#endif

extern void DebugStartingGear(STR szOutput);
extern INT32 gsGridNoSweetSpot;

namespace InitialInventory
{
	namespace
	{
		bool HasAnyAttachments(const OBJECTTYPE& obj)
		{
			for (UINT8 i = 0; i < obj.ubNumberOfObjects; ++i)
			{
				const StackedObjectData* pData = obj[i];
				if (pData != nullptr && !pData->attachments.empty())
				{
					return true;
				}
			}
			return false;
		}

		bool IsUndroppableObj(const OBJECTTYPE& obj)
		{
			return ((obj.fFlags & OBJECT_UNDROPPABLE) != 0)
				|| (CampaignMod::IsProtectedArrivalItem(obj.usItem) != FALSE);
		}

		bool IsStackableForPacking(const OBJECTTYPE& obj)
		{
			if (!obj.exists() || obj.usItem == NOTHING)
			{
				return false;
			}
			const UINT32 itemClass = Item[obj.usItem].usItemClass;
			if (itemClass == IC_MONEY || itemClass == IC_KEY || itemClass == IC_LBEGEAR)
			{
				return false;
			}
			if (IsUndroppableObj(obj) || HasAnyAttachments(obj))
			{
				return false;
			}
			for (UINT8 i = 0; i < obj.ubNumberOfObjects; ++i)
			{
				const StackedObjectData* pData = obj[i];
				if (pData != nullptr && pData->data.bTrap > 0)
				{
					return false;
				}
			}
			// ItemSlotLimit takes a non-const OBJECTTYPE*
			OBJECTTYPE copy = obj;
			return ItemSlotLimit(&copy, STACK_SIZE_LIMIT) > 1;
		}

		bool PreferNonBackpackZone(UINT16 usItem)
		{
			const UINT32 itemClass = Item[usItem].usItemClass;
			if (itemClass & (IC_AMMO | IC_GRENADE | IC_MEDKIT | IC_GUN | IC_BLADE | IC_THROWING_KNIFE | IC_LAUNCHER))
			{
				return true;
			}
			return false;
		}

		bool IsLbeOfClass(UINT16 usItem, UINT8 lbeClass)
		{
			if (usItem == NOTHING || (Item[usItem].usItemClass & IC_LBEGEAR) == 0)
			{
				return false;
			}
			return LoadBearingEquipment[Item[usItem].ubClassIndex].lbeClass == lbeClass;
		}

		uint32_t CountOwnLbePockets(const OBJECTTYPE& lbeObj)
		{
			if (!lbeObj.exists() || (Item[lbeObj.usItem].usItemClass & IC_LBEGEAR) == 0)
			{
				return 0;
			}
			const LBETYPE& lbe = LoadBearingEquipment[Item[lbeObj.usItem].ubClassIndex];
			uint32_t count = 0;
			OBJECTTYPE copy = lbeObj;
			for (int i = 0; i < 12; ++i)
			{
				UINT8 pIndex = lbe.lbePocketIndex[i];
				if (pIndex == 0 && (lbe.lbePocketsAvailable & (1u << i)))
				{
					pIndex = GetPocketFromAttachment(&copy, static_cast<UINT8>(i));
				}
				if (pIndex != 0)
				{
					++count;
				}
			}
			return count;
		}

		FaceItemSpec BuildFaceItemSpec(const OBJECTTYPE& obj, int32_t itemIndex)
		{
			FaceItemSpec spec;
			spec.itemIndex = itemIndex;
			if (!obj.exists() || obj.usItem == NOTHING)
			{
				return spec;
			}
			const UINT16 usItem = obj.usItem;
			spec.nightVisionBonus = Item[usItem].nightvisionrangebonus;
			spec.dayVisionBonus = Item[usItem].dayvisionrangebonus;
			spec.brightLightVisionBonus = Item[usItem].brightlightvisionrangebonus;
			spec.caveVisionBonus = Item[usItem].cavevisionrangebonus;
			spec.visionBonus = Item[usItem].visionrangebonus;
			spec.hearingBonus = Item[usItem].hearingrangebonus;
			spec.isGasMask = (Item[usItem].gasmask != FALSE);
			spec.isScubaMask = (HasItemFlag(usItem, SCUBA_MASK) != FALSE);
			spec.isRobotRemote = (Item[usItem].robotremotecontrol != FALSE);
			spec.isWalkman = (Item[usItem].walkman != FALSE);
			spec.status = (obj[0] != nullptr) ? static_cast<uint8_t>(obj[0]->data.objectStatus) : 100;
			return spec;
		}

		void TransferHostBatteryToNvg(OBJECTTYPE& hostObj, OBJECTTYPE& nvgObj)
		{
			if (!nvgObj.exists() || !hostObj.exists())
			{
				return;
			}
			if (!Item[nvgObj.usItem].needsbatteries || FindAttachedBatteries(&nvgObj) != nullptr)
			{
				return;
			}
			OBJECTTYPE* pBattery = FindAttachedBatteries(&hostObj);
			if (pBattery == nullptr)
			{
				return;
			}
			OBJECTTYPE detachedBattery;
			if (hostObj.RemoveAttachment(pBattery, &detachedBattery, 0, nullptr, FALSE, FALSE) && detachedBattery.exists())
			{
				if (!nvgObj.AttachObject(nullptr, &detachedBattery, FALSE))
				{
					hostObj.AttachObject(nullptr, &detachedBattery, FALSE);
				}
			}
		}

		bool IsPocketLockedInCombat(const SOLDIERTYPE* pSoldier, int slot)
		{
			if (slot < BIGPOCKSTART || slot >= NUM_INV_SLOTS)
			{
				return false;
			}
			if ((gTacticalStatus.uiFlags & INCOMBAT) == 0)
			{
				return false;
			}
			if (icLBE[slot] != BPACKPOCKPOS)
			{
				return false;
			}
			return (!pSoldier->flags.ZipperFlag || gAnimControl[pSoldier->usAnimState].ubEndHeight == ANIM_STAND);
		}

		bool TryStashReplacedGoggle(SOLDIERTYPE* pSoldier, INT8 headSlot)
		{
			if (!pSoldier->inv[headSlot].exists())
			{
				return true;
			}
			if (pSoldier->inv[HELMETPOS].exists() &&
				pSoldier->inv[HELMETPOS].AttachObject(pSoldier, &pSoldier->inv[headSlot], FALSE))
			{
				return !pSoldier->inv[headSlot].exists();
			}
			if (PlaceInAnyPocket(pSoldier, &pSoldier->inv[headSlot], FALSE))
			{
				return !pSoldier->inv[headSlot].exists();
			}
			return false;
		}

		// Extracts helmet-attached face goggles (e.g., NVGs/sungoggles) back into the loose pool
		// so day/night selection can equip them when appropriate, or re-attach them if unneeded.
		void ExtractHelmetAttachedGoggles(OBJECTTYPE& helmetObj, std::vector<OBJECTTYPE>& pool)
		{
			if (!helmetObj.exists() || helmetObj.ubNumberOfObjects == 0)
			{
				return;
			}

			std::vector<OBJECTTYPE> toDetach;
			StackedObjectData* pHelmetData = helmetObj[0];
			if (pHelmetData == nullptr)
			{
				return;
			}

			for (attachmentList::iterator it = pHelmetData->attachments.begin();
				it != pHelmetData->attachments.end();
				++it)
			{
				if (it->exists() && Item[it->usItem].usItemClass == IC_FACE)
				{
					toDetach.push_back(*it);
				}
			}

			for (size_t i = 0; i < toDetach.size(); ++i)
			{
				OBJECTTYPE detached;
				if (helmetObj.RemoveAttachment(&toDetach[i], &detached, 0, nullptr, FALSE, FALSE) && detached.exists())
				{
					TransferHostBatteryToNvg(helmetObj, detached);
					pool.push_back(detached);
				}
			}
		}

		// Attempts to attach loose attachment items (weapon mods, radio batteries, MOLLE pouches, armor plates)
		// to compatible host items before LBE evaluation so attached MOLLE pouches unlock their pockets.
		void AttachLooseAttachments(std::vector<OBJECTTYPE>& items)
		{
			for (size_t i = 0; i < items.size(); ++i)
			{
				if (!items[i].exists())
				{
					continue;
				}
				const UINT16 usAtt = items[i].usItem;
				if (!Item[usAtt].attachment)
				{
					continue;
				}
				// Don't auto-attach face items yet (day/night selection runs first!)
				if (Item[usAtt].usItemClass == IC_FACE)
				{
					continue;
				}
				// Don't auto-attach primary armor pieces that might belong in body slots unless they are pure attachments
				if (Item[usAtt].usItemClass == IC_GUN || Item[usAtt].usItemClass == IC_LBEGEAR)
				{
					continue;
				}

				for (size_t host = 0; host < items.size() && items[i].exists(); ++host)
				{
					if (host == i || !items[host].exists())
					{
						continue;
					}
					if (ValidAttachment(usAtt, &items[host]))
					{
						items[host].AttachObject(nullptr, &items[i], FALSE);
					}
				}
			}
		}

		int32_t FindBestArmorIndex(const std::vector<OBJECTTYPE>& pool, const std::vector<bool>& used, UINT8 armorClass)
		{
			int32_t bestIdx = -1;
			INT32 bestProt = -1;
			UINT8 bestStatus = 0;

			for (size_t i = 0; i < pool.size(); ++i)
			{
				if (used[i] || !pool[i].exists())
				{
					continue;
				}
				const UINT16 usItem = pool[i].usItem;
				if (Item[usItem].usItemClass != IC_ARMOUR)
				{
					continue;
				}
				if (Item[usItem].attachment)
				{
					continue;
				}
				if (Armour[Item[usItem].ubClassIndex].ubArmourClass != armorClass)
				{
					continue;
				}

				const INT32 prot = Armour[Item[usItem].ubClassIndex].ubProtection;
				const UINT8 status = (pool[i][0] != nullptr) ? static_cast<UINT8>(pool[i][0]->data.objectStatus) : 0;
				if (bestIdx < 0 || prot > bestProt || (prot == bestProt && status > bestStatus))
				{
					bestIdx = static_cast<int32_t>(i);
					bestProt = prot;
					bestStatus = status;
				}
			}
			return bestIdx;
		}

		int32_t FindBestWeaponIndex(
			const std::vector<OBJECTTYPE>& pool,
			const std::vector<bool>& used,
			bool requireOneHanded,
			bool allowLaunchers,
			bool requireGunslingFit,
			SOLDIERTYPE* pSoldier)
		{
			int32_t bestIdx = -1;
			INT32 bestScore = -1;

			for (size_t i = 0; i < pool.size(); ++i)
			{
				if (used[i] || !pool[i].exists())
				{
					continue;
				}
				const UINT16 usItem = pool[i].usItem;
				const UINT32 itemClass = Item[usItem].usItemClass;
				const bool isGun = (itemClass == IC_GUN);
				const bool isLauncher = (allowLaunchers && itemClass == IC_LAUNCHER);
				if (!isGun && !isLauncher)
				{
					continue;
				}
				if (requireOneHanded && Item[usItem].twohanded)
				{
					continue;
				}
				if (requireGunslingFit)
				{
					OBJECTTYPE copy = pool[i];
					if (ItemSlotLimit(&copy, GUNSLINGPOCKPOS, pSoldier) == 0)
					{
						continue;
					}
				}

				INT32 score = 0;
				if (isGun)
				{
					score += 10000;
					score += static_cast<INT32>(Weapon[usItem].ubDeadliness) * 100;
					if (Item[usItem].twohanded)
					{
						score += 500;
					}
				}
				else
				{
					score += 5000;
				}
				score += static_cast<INT32>(Item[usItem].ItemSize);

				if (bestIdx < 0 || score > bestScore)
				{
					bestIdx = static_cast<int32_t>(i);
					bestScore = score;
				}
			}
			return bestIdx;
		}

		int32_t FindBestKnifeIndex(const std::vector<OBJECTTYPE>& pool, const std::vector<bool>& used, SOLDIERTYPE* pSoldier)
		{
			int32_t bestIdx = -1;
			INT32 bestScore = -1;

			for (size_t i = 0; i < pool.size(); ++i)
			{
				if (used[i] || !pool[i].exists())
				{
					continue;
				}
				const UINT16 usItem = pool[i].usItem;
				const UINT32 itemClass = Item[usItem].usItemClass;
				if (itemClass != IC_BLADE && itemClass != IC_THROWING_KNIFE)
				{
					continue;
				}
				OBJECTTYPE copy = pool[i];
				if (ItemSlotLimit(&copy, KNIFEPOCKPOS, pSoldier) == 0)
				{
					continue;
				}

				INT32 score = (itemClass == IC_BLADE) ? 1000 : 500;
				score += static_cast<INT32>(Item[usItem].ItemSize);
				if (bestIdx < 0 || score > bestScore)
				{
					bestIdx = static_cast<int32_t>(i);
					bestScore = score;
				}
			}
			return bestIdx;
		}

		int32_t FindBestSimpleLbeIndex(const std::vector<OBJECTTYPE>& pool, const std::vector<bool>& used, UINT8 lbeClass)
		{
			int32_t bestIdx = -1;
			uint32_t bestPockets = 0;
			UINT16 bestSize = 0;

			for (size_t i = 0; i < pool.size(); ++i)
			{
				if (used[i] || !pool[i].exists())
				{
					continue;
				}
				if (!IsLbeOfClass(pool[i].usItem, lbeClass))
				{
					continue;
				}
				const uint32_t pockets = CountOwnLbePockets(pool[i]);
				const UINT16 size = Item[pool[i].usItem].ItemSize;
				if (bestIdx < 0 || pockets > bestPockets || (pockets == bestPockets && size > bestSize))
				{
					bestIdx = static_cast<int32_t>(i);
					bestPockets = pockets;
					bestSize = size;
				}
			}
			return bestIdx;
		}

		std::vector<PocketSpec> CollectActivePockets(SOLDIERTYPE* pSoldier)
		{
			std::vector<PocketSpec> pockets;
			pockets.reserve(NUM_INV_SLOTS - BIGPOCKSTART);

			for (int slot = BIGPOCKSTART; slot < NUM_INV_SLOTS; ++slot)
			{
				const UINT8 pIndex = GetPocketIndex(pSoldier, static_cast<INT8>(slot));
				if (pIndex == 0)
				{
					continue;
				}
				PocketSpec spec;
				spec.invSlot = static_cast<int32_t>(slot);
				spec.isRestricted = (LBEPocketType[pIndex].pRestriction != 0);
				spec.isBackpackPocket = (icLBE[slot] == BPACKPOCKPOS);
				pockets.push_back(spec);
			}
			return pockets;
		}

		std::vector<PackItemSpec> BuildPackItemSpecs(
			SOLDIERTYPE* pSoldier,
			const std::vector<OBJECTTYPE>& pool,
			const std::vector<bool>& equipped,
			const std::vector<PocketSpec>& pockets)
		{
			std::vector<PackItemSpec> specs;
			specs.reserve(pool.size());

			for (size_t i = 0; i < pool.size(); ++i)
			{
				if (equipped[i] || !pool[i].exists())
				{
					continue;
				}

				PackItemSpec spec;
				spec.itemIndex = static_cast<int32_t>(i);
				spec.itemId = pool[i].usItem;
				OBJECTTYPE copy = pool[i];
				spec.itemSize = CalculateItemSize(&copy);
				spec.count = pool[i].ubNumberOfObjects;
				spec.stackable = IsStackableForPacking(pool[i]);
				spec.preferNonBackpack = PreferNonBackpackZone(pool[i].usItem);
				spec.isUndroppable = IsUndroppableObj(pool[i]);
				spec.slotCapacity.resize(pockets.size(), 0);

				for (size_t p = 0; p < pockets.size(); ++p)
				{
					const INT8 invSlot = static_cast<INT8>(pockets[p].invSlot);
					if (CanItemFitInPosition(pSoldier, &copy, invSlot, FALSE))
					{
						spec.slotCapacity[p] = ItemSlotLimit(&copy, invSlot, pSoldier);
					}
				}

				specs.push_back(spec);
			}

			return specs;
		}

		void MoveToSlot(SOLDIERTYPE* pSoldier, INT8 slot, OBJECTTYPE& src, UINT8 count)
		{
			if (!src.exists() || count == 0)
			{
				return;
			}
			if (!pSoldier->inv[slot].exists())
			{
				src.MoveThisObjectTo(pSoldier->inv[slot], count, nullptr, STACK_SIZE_LIMIT);
			}
			else
			{
				pSoldier->inv[slot].AddObjectsToStack(src, count, nullptr, STACK_SIZE_LIMIT, 0, false);
			}
		}

		void ResetWeaponModeForHand(SOLDIERTYPE* pSoldier)
		{
			if (pSoldier->inv[HANDPOS].exists() && Item[pSoldier->inv[HANDPOS].usItem].usItemClass == IC_GUN)
			{
				if (!Weapon[Item[pSoldier->inv[HANDPOS].usItem].ubClassIndex].NoSemiAuto)
				{
					pSoldier->bWeaponMode = WM_NORMAL;
					pSoldier->bDoBurst = FALSE;
					pSoldier->bDoAutofire = 0;
				}
			}
		}

		bool IsValidDropGridNo(INT32 sGridNo) noexcept
		{
			// Grid 0 is the top-left border tile (unreachable) and the zero-initialized value of gsGridNoSweetSpot / usStrategicInsertionData.
			return (sGridNo > 0 && !TileIsOutOfBounds(sGridNo));
		}

		void DropOverflowItemsToArrivalSector(SOLDIERTYPE* pSoldier, std::vector<OBJECTTYPE>& overflowItems)
		{
			if (overflowItems.empty())
			{
				return;
			}

			const bool sectorLoaded =
				(gWorldSectorX == pSoldier->sSectorX &&
				 gWorldSectorY == pSoldier->sSectorY &&
				 gbWorldSectorZ == pSoldier->bSectorZ);

			UINT32 droppedStacks = 0;

			if (sectorLoaded)
			{
				INT32 sDropGridNo = NOWHERE;
				INT8 bDropLevel = 0;

				if (pSoldier->ubStrategicInsertionCode != INSERTION_CODE_CHOPPER && IsValidDropGridNo(pSoldier->sGridNo))
				{
					sDropGridNo = pSoldier->sGridNo;
					bDropLevel = pSoldier->pathing.bLevel;
				}
				else if (IsValidDropGridNo(gsGridNoSweetSpot))
				{
					sDropGridNo = gsGridNoSweetSpot;
				}
				else if (IsValidDropGridNo(gMapInformation.sCenterGridNo))
				{
					sDropGridNo = gMapInformation.sCenterGridNo;
				}
				else if (IsValidDropGridNo(gGameExternalOptions.iInitialMercArrivalLocation))
				{
					sDropGridNo = gGameExternalOptions.iInitialMercArrivalLocation;
				}

				if (IsValidDropGridNo(sDropGridNo))
				{
					for (size_t i = 0; i < overflowItems.size(); ++i)
					{
						if (overflowItems[i].exists())
						{
							AddItemToPool(sDropGridNo, &overflowItems[i], VISIBLE, bDropLevel, WORLD_ITEM_REACHABLE, 0);
							overflowItems[i].initialize();
							++droppedStacks;
						}
					}
				}
			}
			else
			{
				const bool fIsDefaultArrivalSector =
					(pSoldier->sSectorX == gGameExternalOptions.ubDefaultArrivalSectorX &&
					 pSoldier->sSectorY == gGameExternalOptions.ubDefaultArrivalSectorY &&
					 pSoldier->bSectorZ == 0);
				INT32 sDropGridNo = pSoldier->usStrategicInsertionData;
				if (!IsValidDropGridNo(sDropGridNo) && fIsDefaultArrivalSector)
				{
#ifdef JA2UB
					sDropGridNo = gGameUBOptions.LOCATEGRIDNO;
#else
					sDropGridNo = gGameExternalOptions.iInitialMercArrivalLocation;
#endif
				}

				// Call AddItemsToUnLoadedSector one OBJECTTYPE at a time to avoid legacy multi-item indexing bug in Tactical Save.cpp.
				if (IsValidDropGridNo(sDropGridNo))
				{
					for (size_t i = 0; i < overflowItems.size(); ++i)
					{
						if (overflowItems[i].exists())
						{
							if (AddItemsToUnLoadedSector(
									pSoldier->sSectorX,
									pSoldier->sSectorY,
									pSoldier->bSectorZ,
									sDropGridNo,
									1,
									&overflowItems[i],
									0,
									WOLRD_ITEM_FIND_SWEETSPOT_FROM_GRIDNO | WORLD_ITEM_REACHABLE,
									0,
									VISIBLE,
									FALSE))
							{
								overflowItems[i].initialize();
								++droppedStacks;
							}
						}
					}
				}
			}

			if (droppedStacks > 0)
			{
				CHAR8 name8[128] = {};
				wcstombs(name8, pSoldier->GetName(), sizeof(name8) - 1);
				DebugStartingGear(String("InitialInventory: dropped %u overflow item stack(s) on arrival for %s", droppedStacks, name8));
				ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"%s: %u overflow item(s) placed at arrival drop point.", pSoldier->GetName(), droppedStacks);
			}
		}

		void StoreOverflowTemporarily(SOLDIERTYPE* pSoldier, std::vector<OBJECTTYPE>& overflowItems)
		{
			for (size_t i = 0; i < overflowItems.size(); ++i)
			{
				if (!overflowItems[i].exists())
				{
					continue;
				}
				if (IsUndroppableObj(overflowItems[i]) && !pSoldier->inv[SECONDHANDPOS].exists())
				{
					overflowItems[i].MoveThisObjectTo(pSoldier->inv[SECONDHANDPOS], ALL_OBJECTS, nullptr, STACK_SIZE_LIMIT);
					if (!overflowItems[i].exists())
					{
						continue;
					}
				}
				for (INT8 slot = BIGPOCKSTART; slot < NUM_INV_SLOTS; ++slot)
				{
					if (!pSoldier->inv[slot].exists())
					{
						overflowItems[i].MoveThisObjectTo(pSoldier->inv[slot], ALL_OBJECTS, nullptr, STACK_SIZE_LIMIT);
						break;
					}
				}
			}
		}
	}

	void OptimizeHiredMercInventory(SOLDIERTYPE* pSoldier, BOOLEAN fIsDayTime, BOOLEAN fDropOverflowToSector)
	{
		if (pSoldier == nullptr || pSoldier->bTeam != OUR_TEAM || (pSoldier->flags.uiStatusFlags & SOLDIER_VEHICLE))
		{
			return;
		}

		// 1. Extract all existing items from soldier inventory without triggering UI/LBE side effects
		std::vector<OBJECTTYPE> pool;
		pool.reserve(NUM_INV_SLOTS);
		for (INT8 slot = 0; slot < NUM_INV_SLOTS; ++slot)
		{
			if (pSoldier->inv[slot].exists())
			{
				OBJECTTYPE extracted;
				pSoldier->inv[slot].MoveThisObjectTo(extracted, ALL_OBJECTS, nullptr, STACK_SIZE_LIMIT);
				if (extracted.exists())
				{
					pool.push_back(extracted);
				}
			}
			pSoldier->inv[slot].initialize();
		}

		if (pool.empty())
		{
			return;
		}

		// Pull helmet-mounted face goggles into the pool so day/night selection can equip them when appropriate
		for (size_t i = 0; i < pool.size(); ++i)
		{
			if (pool[i].exists() &&
				Item[pool[i].usItem].usItemClass == IC_ARMOUR &&
				Armour[Item[pool[i].usItem].ubClassIndex].ubArmourClass == ARMOURCLASS_HELMET)
			{
				ExtractHelmetAttachedGoggles(pool[i], pool);
			}
		}

		// Attach loose non-face attachments (weapon mods, radio batteries, MOLLE pouches, armor plates)
		AttachLooseAttachments(pool);

		// Compact out items fully consumed by AttachObject
		std::vector<OBJECTTYPE> compactPool;
		compactPool.reserve(pool.size());
		for (size_t i = 0; i < pool.size(); ++i)
		{
			if (pool[i].exists())
			{
				compactPool.push_back(pool[i]);
			}
		}
		pool.swap(compactPool);

		std::vector<bool> equipped(pool.size(), false);

		// 2. Equip armor (best protection per armor class)
		const int32_t helmetIdx = FindBestArmorIndex(pool, equipped, ARMOURCLASS_HELMET);
		if (helmetIdx >= 0)
		{
			MoveToSlot(pSoldier, HELMETPOS, pool[helmetIdx], 1);
			equipped[helmetIdx] = !pool[helmetIdx].exists();
		}

		const int32_t vestArmorIdx = FindBestArmorIndex(pool, equipped, ARMOURCLASS_VEST);
		if (vestArmorIdx >= 0)
		{
			MoveToSlot(pSoldier, VESTPOS, pool[vestArmorIdx], 1);
			equipped[vestArmorIdx] = !pool[vestArmorIdx].exists();
		}

		const int32_t legArmorIdx = FindBestArmorIndex(pool, equipped, ARMOURCLASS_LEGGINGS);
		if (legArmorIdx >= 0)
		{
			MoveToSlot(pSoldier, LEGPOS, pool[legArmorIdx], 1);
			equipped[legArmorIdx] = !pool[legArmorIdx].exists();
		}

		// 3. Equip face items respecting time of day (day vs night / underground) and excluding gas/scuba masks
		std::vector<FaceItemSpec> faceSpecs;
		for (size_t i = 0; i < pool.size(); ++i)
		{
			if (equipped[i] || !pool[i].exists())
			{
				continue;
			}
			if (Item[pool[i].usItem].usItemClass != IC_FACE)
			{
				continue;
			}
			faceSpecs.push_back(BuildFaceItemSpec(pool[i], static_cast<int32_t>(i)));
		}

		if (!faceSpecs.empty())
		{
			const size_t fn = faceSpecs.size();
			std::vector<std::vector<uint8_t>> compatMatrix(fn, std::vector<uint8_t>(fn, 0));
			for (size_t a = 0; a < fn; ++a)
			{
				const UINT16 itemA = pool[faceSpecs[a].itemIndex].usItem;
				for (size_t b = a + 1; b < fn; ++b)
				{
					const UINT16 itemB = pool[faceSpecs[b].itemIndex].usItem;
					const uint8_t ok = CompatibleFaceItem(itemA, itemB) ? 1u : 0u;
					compatMatrix[a][b] = ok;
					compatMatrix[b][a] = ok;
				}
			}

			const bool isUnderground = (pSoldier->bSectorZ > 0);
			const FaceItemSelection faceSel = SelectBestFaceItems(faceSpecs, fIsDayTime != FALSE, isUnderground, compatMatrix);

			if (faceSel.head1ItemIndex >= 0)
			{
				MoveToSlot(pSoldier, HEAD1POS, pool[faceSel.head1ItemIndex], 1);
				equipped[faceSel.head1ItemIndex] = !pool[faceSel.head1ItemIndex].exists();
			}
			if (faceSel.head2ItemIndex >= 0)
			{
				MoveToSlot(pSoldier, HEAD2POS, pool[faceSel.head2ItemIndex], 1);
				equipped[faceSel.head2ItemIndex] = !pool[faceSel.head2ItemIndex].exists();
			}

			// Stash unequipped helmet-attachable goggles (e.g. NVG during daytime, sungoggles at night) onto HELMETPOS
			if (pSoldier->inv[HELMETPOS].exists())
			{
				for (size_t k = 0; k < faceSpecs.size(); ++k)
				{
					const int32_t idx = faceSpecs[k].itemIndex;
					if (equipped[idx] || !pool[idx].exists())
					{
						continue;
					}
					if (ValidAttachment(pool[idx].usItem, &pSoldier->inv[HELMETPOS]))
					{
						if (pSoldier->inv[HELMETPOS].AttachObject(nullptr, &pool[idx], FALSE))
						{
							equipped[idx] = !pool[idx].exists();
						}
					}
				}
			}
		}

		// 4. Equip weapons (HANDPOS, SECONDHANDPOS, GUNSLINGPOCKPOS) and blade (KNIFEPOCKPOS)
		const int32_t mainWeaponIdx = FindBestWeaponIndex(pool, equipped, false, true, false, pSoldier);
		if (mainWeaponIdx >= 0)
		{
			MoveToSlot(pSoldier, HANDPOS, pool[mainWeaponIdx], 1);
			equipped[mainWeaponIdx] = !pool[mainWeaponIdx].exists();
			ResetWeaponModeForHand(pSoldier);
		}

		if (pSoldier->inv[HANDPOS].exists() && !Item[pSoldier->inv[HANDPOS].usItem].twohanded)
		{
			const int32_t offhandWeaponIdx = FindBestWeaponIndex(pool, equipped, true, false, false, pSoldier);
			if (offhandWeaponIdx >= 0)
			{
				MoveToSlot(pSoldier, SECONDHANDPOS, pool[offhandWeaponIdx], 1);
				equipped[offhandWeaponIdx] = !pool[offhandWeaponIdx].exists();
			}
		}

		const int32_t slingWeaponIdx = FindBestWeaponIndex(pool, equipped, false, true, true, pSoldier);
		if (slingWeaponIdx >= 0)
		{
			MoveToSlot(pSoldier, GUNSLINGPOCKPOS, pool[slingWeaponIdx], 1);
			equipped[slingWeaponIdx] = !pool[slingWeaponIdx].exists();
		}

		const int32_t knifeIdx = FindBestKnifeIndex(pool, equipped, pSoldier);
		if (knifeIdx >= 0)
		{
			MoveToSlot(pSoldier, KNIFEPOCKPOS, pool[knifeIdx], 1);
			equipped[knifeIdx] = !pool[knifeIdx].exists();
		}

		// 5. Equip non-conflicting LBE (VEST_PACK, THIGH_PACK)
		const int32_t vestLbeIdx = FindBestSimpleLbeIndex(pool, equipped, VEST_PACK);
		if (vestLbeIdx >= 0)
		{
			MoveToSlot(pSoldier, VESTPOCKPOS, pool[vestLbeIdx], 1);
			equipped[vestLbeIdx] = !pool[vestLbeIdx].exists();
		}

		const int32_t leftThighIdx = FindBestSimpleLbeIndex(pool, equipped, THIGH_PACK);
		if (leftThighIdx >= 0)
		{
			MoveToSlot(pSoldier, LTHIGHPOCKPOS, pool[leftThighIdx], 1);
			equipped[leftThighIdx] = !pool[leftThighIdx].exists();
		}

		const int32_t rightThighIdx = FindBestSimpleLbeIndex(pool, equipped, THIGH_PACK);
		if (rightThighIdx >= 0)
		{
			MoveToSlot(pSoldier, RTHIGHPOCKPOS, pool[rightThighIdx], 1);
			equipped[rightThighIdx] = !pool[rightThighIdx].exists();
		}

		// 6. Enumerate all legal (CPACKPOCKPOS, BPACKPOCKPOS) combinations and select the best layout
		std::vector<int32_t> combatPackCandidates;
		combatPackCandidates.push_back(-1);
		std::vector<int32_t> backpackCandidates;
		backpackCandidates.push_back(-1);

		for (size_t i = 0; i < pool.size(); ++i)
		{
			if (equipped[i] || !pool[i].exists())
			{
				continue;
			}
			if (IsLbeOfClass(pool[i].usItem, COMBAT_PACK))
			{
				combatPackCandidates.push_back(static_cast<int32_t>(i));
			}
			else if (IsLbeOfClass(pool[i].usItem, BACKPACK))
			{
				backpackCandidates.push_back(static_cast<int32_t>(i));
			}
		}

		bool hasBestEval = false;
		LbeLoadoutEvaluation bestEval;

		for (size_t ci = 0; ci < combatPackCandidates.size(); ++ci)
		{
			const int32_t cpIdx = combatPackCandidates[ci];
			for (size_t bi = 0; bi < backpackCandidates.size(); ++bi)
			{
				const int32_t bpIdx = backpackCandidates[bi];
				if (cpIdx >= 0 && bpIdx >= 0)
				{
					const UINT32 cCombo = LoadBearingEquipment[Item[pool[cpIdx].usItem].ubClassIndex].lbeCombo;
					const UINT32 bCombo = LoadBearingEquipment[Item[pool[bpIdx].usItem].ubClassIndex].lbeCombo;
					if (!AreLbePacksCompatible(cCombo, bCombo))
					{
						continue;
					}
				}

				// Temporarily mount candidate packs on pSoldier to query exact active pockets & ItemSlotLimit
				pSoldier->inv[CPACKPOCKPOS].initialize();
				pSoldier->inv[BPACKPOCKPOS].initialize();
				if (cpIdx >= 0)
				{
					pSoldier->inv[CPACKPOCKPOS] = pool[cpIdx];
				}
				if (bpIdx >= 0)
				{
					pSoldier->inv[BPACKPOCKPOS] = pool[bpIdx];
				}

				std::vector<bool> candEquipped = equipped;
				if (cpIdx >= 0 && pool[cpIdx].ubNumberOfObjects == 1)
				{
					candEquipped[cpIdx] = true;
				}
				if (bpIdx >= 0 && pool[bpIdx].ubNumberOfObjects == 1)
				{
					candEquipped[bpIdx] = true;
				}

				const std::vector<PocketSpec> pockets = CollectActivePockets(pSoldier);
				std::vector<PackItemSpec> packItems = BuildPackItemSpecs(pSoldier, pool, candEquipped, pockets);

				// If a stacked LBE had >1 objects, the equipped 1 unit is on body and (count-1) remain to pack
				for (size_t k = 0; k < packItems.size(); ++k)
				{
					if ((packItems[k].itemIndex == cpIdx || packItems[k].itemIndex == bpIdx) && packItems[k].count > 1)
					{
						packItems[k].count = static_cast<uint8_t>(packItems[k].count - 1);
					}
				}

				LbeLoadoutEvaluation eval;
				eval.combatPackItemIndex = cpIdx;
				eval.backpackItemIndex = bpIdx;
				eval.plan = BuildPocketPlan(pockets, packItems);

				if (!hasBestEval || IsBetterLbeEvaluation(eval, bestEval))
				{
					hasBestEval = true;
					bestEval = eval;
				}
			}
		}

		// 7. Apply winning LBE loadout and active-pocket assignments
		pSoldier->inv[CPACKPOCKPOS].initialize();
		pSoldier->inv[BPACKPOCKPOS].initialize();

		if (hasBestEval)
		{
			if (bestEval.combatPackItemIndex >= 0)
			{
				MoveToSlot(pSoldier, CPACKPOCKPOS, pool[bestEval.combatPackItemIndex], 1);
				equipped[bestEval.combatPackItemIndex] = !pool[bestEval.combatPackItemIndex].exists();
			}
			if (bestEval.backpackItemIndex >= 0)
			{
				MoveToSlot(pSoldier, BPACKPOCKPOS, pool[bestEval.backpackItemIndex], 1);
				equipped[bestEval.backpackItemIndex] = !pool[bestEval.backpackItemIndex].exists();
				pSoldier->flags.DropPackFlag = FALSE;
				pSoldier->flags.ZipperFlag = FALSE;
			}

			for (size_t a = 0; a < bestEval.plan.assignments.size(); ++a)
			{
				const PocketAssignment& asgn = bestEval.plan.assignments[a];
				if (asgn.itemIndex < 0 || static_cast<size_t>(asgn.itemIndex) >= pool.size())
				{
					continue;
				}
				if (asgn.invSlot < BIGPOCKSTART || asgn.invSlot >= NUM_INV_SLOTS)
				{
					continue;
				}
				MoveToSlot(pSoldier, static_cast<INT8>(asgn.invSlot), pool[asgn.itemIndex], asgn.count);
			}
		}

		// 8. Collect any genuine overflow items that could not fit in any active pocket
		std::vector<OBJECTTYPE> overflowItems;
		std::vector<OBJECTTYPE> undroppableOverflow;
		for (size_t i = 0; i < pool.size(); ++i)
		{
			if (!pool[i].exists())
			{
				continue;
			}
			// Safety check: try active pockets only (never AutoPlaceObject, which could equip
			// off-time goggles, gas masks, or conflicting LBE/hand items).
			if (PlaceInAnyPocket(pSoldier, &pool[i], FALSE) && !pool[i].exists())
			{
				continue;
			}
			if (IsUndroppableObj(pool[i]))
			{
				undroppableOverflow.push_back(pool[i]);
			}
			else
			{
				overflowItems.push_back(pool[i]);
			}
			pool[i].initialize();
		}

		// Never drop undroppable items to ground
		if (!undroppableOverflow.empty())
		{
			StoreOverflowTemporarily(pSoldier, undroppableOverflow);
		}

		if (!overflowItems.empty())
		{
			if (fDropOverflowToSector)
			{
				DropOverflowItemsToArrivalSector(pSoldier, overflowItems);
				// If dropping somehow failed (e.g. invalid sector/grid), never lose items
				StoreOverflowTemporarily(pSoldier, overflowItems);
			}
			else
			{
				StoreOverflowTemporarily(pSoldier, overflowItems);
			}
		}

		if (pSoldier->bInSector)
		{
			pSoldier->DeleteSoldierLight();
			pSoldier->PositionSoldierLight();
		}
	}

	BOOLEAN HasBadVisionGoggles(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr || !gGameExternalOptions.smartGoggleSwitch)
		{
			return FALSE;
		}

		const bool isDayTime = (DayTime() != FALSE);
		const bool isUnderground = (pSoldier->bSectorZ > 0);

		for (int headSlot = HEAD1POS; headSlot <= HEAD2POS; ++headSlot)
		{
			const OBJECTTYPE& obj = pSoldier->inv[headSlot];
			if (!obj.exists() || Item[obj.usItem].usItemClass != IC_FACE)
			{
				continue;
			}
			const FaceItemSpec spec = BuildFaceItemSpec(obj, headSlot);
			if (IsVisionGoggleBadForLight(spec, isDayTime, isUnderground))
			{
				return TRUE;
			}
		}

		return FALSE;
	}

	void SwapVisionGoggles(SOLDIERTYPE* pSoldier)
	{
		if (pSoldier == nullptr)
		{
			return;
		}

		const bool isDayTime = (DayTime() != FALSE);
		const bool isUnderground = (pSoldier->bSectorZ > 0);

		// 1. Pick target head slot: prefer a slot holding bad vision goggles, else any vision goggle,
		//    else an empty head slot. Never overwrite non-goggle face items (gas mask, Extended Ear, etc.).
		INT8 slotToUse = NO_SLOT;
		for (int headSlot = HEAD1POS; headSlot <= HEAD2POS; ++headSlot)
		{
			const OBJECTTYPE& obj = pSoldier->inv[headSlot];
			if (obj.exists() && Item[obj.usItem].usItemClass == IC_FACE)
			{
				const FaceItemSpec spec = BuildFaceItemSpec(obj, headSlot);
				if (IsVisionGoggle(spec))
				{
					slotToUse = static_cast<INT8>(headSlot);
					if (IsVisionGoggleBadForLight(spec, isDayTime, isUnderground))
					{
						break;
					}
				}
			}
			else if (!obj.exists() && slotToUse == NO_SLOT)
			{
				slotToUse = static_cast<INT8>(headSlot);
			}
		}

		if (slotToUse == NO_SLOT)
		{
			return;
		}

		const INT8 otherHeadSlot = (slotToUse == HEAD1POS) ? HEAD2POS : HEAD1POS;
		const UINT16 otherHeadItem = pSoldier->inv[otherHeadSlot].exists() ? pSoldier->inv[otherHeadSlot].usItem : NONE;

		FaceItemSpec currentSpec;
		int32_t currentScore = -1;
		const bool hadGoggle = pSoldier->inv[slotToUse].exists();
		if (hadGoggle)
		{
			currentSpec = BuildFaceItemSpec(pSoldier->inv[slotToUse], slotToUse);
			currentScore = ScoreVisionGoggle(currentSpec, isDayTime, isUnderground);
		}

		// 2. Find the best strictly-better compatible vision goggle across pockets and attachments
		//    (excluding HEAD1POS/HEAD2POS to prevent self-swapping, and respecting locked backpacks in combat).
		OBJECTTYPE* pBestObj = nullptr;
		INT8 bestSlot = NO_SLOT;
		UINT8 bestSubObj = 0;
		bool bestIsAttach = false;
		int32_t bestScore = currentScore;

		for (int slot = HELMETPOS; slot < NUM_INV_SLOTS; ++slot)
		{
			if (slot == HEAD1POS || slot == HEAD2POS)
			{
				continue;
			}
			if (IsPocketLockedInCombat(pSoldier, slot))
			{
				continue;
			}
			if (!pSoldier->inv[slot].exists())
			{
				continue;
			}

			// Loose goggle in hand/pocket slot
			if (slot >= HANDPOS && Item[pSoldier->inv[slot].usItem].usItemClass == IC_FACE)
			{
				if (otherHeadItem == NONE || CompatibleFaceItem(pSoldier->inv[slot].usItem, otherHeadItem))
				{
					const FaceItemSpec spec = BuildFaceItemSpec(pSoldier->inv[slot], slot);
					const int32_t score = ScoreVisionGoggle(spec, isDayTime, isUnderground);
					if (score > 0 && score > bestScore)
					{
						bestScore = score;
						pBestObj = &pSoldier->inv[slot];
						bestSlot = static_cast<INT8>(slot);
						bestSubObj = 0;
						bestIsAttach = false;
					}
				}
			}

			// Goggles attached to helmet, vest, or carried gear
			for (UINT8 sub = 0; sub < pSoldier->inv[slot].ubNumberOfObjects; ++sub)
			{
				StackedObjectData* pData = pSoldier->inv[slot][sub];
				if (pData == nullptr)
				{
					continue;
				}
				for (attachmentList::iterator it = pData->attachments.begin();
					it != pData->attachments.end();
					++it)
				{
					if (!it->exists() || Item[it->usItem].usItemClass != IC_FACE)
					{
						continue;
					}
					if (otherHeadItem != NONE && !CompatibleFaceItem(it->usItem, otherHeadItem))
					{
						continue;
					}
					const FaceItemSpec spec = BuildFaceItemSpec(*it, slot);
					const int32_t score = ScoreVisionGoggle(spec, isDayTime, isUnderground);
					if (score > 0 && score > bestScore)
					{
						bestScore = score;
						pBestObj = &(*it);
						bestSlot = static_cast<INT8>(slot);
						bestSubObj = sub;
						bestIsAttach = true;
					}
				}
			}
		}

		// 3. Apply swap, equip, or unequip
		if (pBestObj != nullptr)
		{
			if (!hadGoggle)
			{
				if (!bestIsAttach)
				{
					pBestObj->MoveThisObjectTo(pSoldier->inv[slotToUse], 1, pSoldier, slotToUse);
				}
				else
				{
					OBJECTTYPE detached;
					if (pSoldier->inv[bestSlot].RemoveAttachment(pBestObj, &detached, bestSubObj, pSoldier, FALSE, FALSE) && detached.exists())
					{
						detached.MoveThisObjectTo(pSoldier->inv[slotToUse], 1, pSoldier, slotToUse);
						TransferHostBatteryToNvg(pSoldier->inv[bestSlot], pSoldier->inv[slotToUse]);
					}
				}
			}
			else if (!bestIsAttach && CanItemFitInPosition(pSoldier, &pSoldier->inv[slotToUse], bestSlot, TRUE))
			{
				SwapObjs(pSoldier, slotToUse, pBestObj, TRUE);
			}
			else if (bestIsAttach)
			{
				// Detach new goggle first so its helmet attachment slot is free for the old goggle
				OBJECTTYPE detached;
				if (pSoldier->inv[bestSlot].RemoveAttachment(pBestObj, &detached, bestSubObj, pSoldier, FALSE, FALSE) && detached.exists())
				{
					if (TryStashReplacedGoggle(pSoldier, slotToUse))
					{
						detached.MoveThisObjectTo(pSoldier->inv[slotToUse], 1, pSoldier, slotToUse);
						TransferHostBatteryToNvg(pSoldier->inv[bestSlot], pSoldier->inv[slotToUse]);
					}
					else
					{
						// Roll back cleanly if no helmet slot or active pocket can hold the old goggle
						pSoldier->inv[bestSlot].AttachObject(nullptr, &detached, FALSE, bestSubObj);
						CHAR16 zTemp[100];
						swprintf(zTemp, Message[STR_CANNOT_ATTACH_ANY_SLOT], ItemNames[pSoldier->inv[slotToUse].usItem]);
						ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_UI_FEEDBACK, zTemp);
					}
				}
			}
			else
			{
				// Non-attached goggle in a slot that cannot accept the old goggle directly
				if (TryStashReplacedGoggle(pSoldier, slotToUse))
				{
					pBestObj->MoveThisObjectTo(pSoldier->inv[slotToUse], 1, pSoldier, slotToUse);
				}
				else
				{
					CHAR16 zTemp[100];
					swprintf(zTemp, Message[STR_CANNOT_ATTACH_ANY_SLOT], ItemNames[pSoldier->inv[slotToUse].usItem]);
					ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_UI_FEEDBACK, zTemp);
				}
			}
		}
		else if (hadGoggle && IsVisionGoggleBadForLight(currentSpec, isDayTime, isUnderground))
		{
			TryStashReplacedGoggle(pSoldier, slotToUse);
		}

		fCharacterInfoPanelDirty = TRUE;
		fTeamPanelDirty = TRUE;
		fInterfacePanelDirty = DIRTYLEVEL2;
		pSoldier->DeleteSoldierLight();
		pSoldier->PositionSoldierLight();
	}
}
