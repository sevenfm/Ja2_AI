#include "GearTemplate.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <windows.h>

#include "vfs/Core/vfs.h"
#include "vfs/Core/vfs_file_raii.h"
#include "items.h"
#include "Action Items.h"
#include "handle Items.h"
#include "message.h"
#include "text.h"
#include "GameSettings.h"
#include "ShopKeeper Interface.h"
#include "Strategic Town Loyalty.h"
#include "Food.h"
#include "english.h"
#include "Interface Items.h"
#include "interface panels.h"
#include "Interface.h"
#include "Map Screen Interface Map Inventory.h"
#include "Map Screen Interface Map.h"
#include "Map Screen Interface.h"
#include "OverHead.h"
#include "SkillCheck.h"
#include "Sound Control.h"
#include "Queen Command.h"
#include "strategicmap.h"

extern std::vector<WORLDITEM> pInventoryPoolList;
extern UINT32 guiMapInventoryFilter;
extern void RefreshSeenAndUnseenPools();
extern void HandleSetFilterButtons();
extern INT32 GetAttachmentInfoIndex(UINT16 usItem);
extern INT32 giItemDescAmmoButton;
extern BOOL GetBetterObject_InventoryPool(UINT16 usItem, INT16 status, UINT32& arLoop, UINT8& arIndex);
extern BOOL GetFittingAmmo_InventoryPool(UINT8 usCalibre, UINT8 usAmmoType, UINT32& arLoop);
extern BOOLEAN HandleNailsVestFetish(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem);

extern std::vector<std::string> gTemplateVector;

// sevenfm_AI: file-local UTF-8/UTF-16 and filename sanitization helpers for VFS gear templates
static std::string WideToUtf8(const std::wstring& wstr)
{
    if (wstr.empty())
        return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), NULL, 0, NULL, NULL);
    if (len <= 0)
        return std::string();
    std::string out((size_t)len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), &out[0], len, NULL, NULL);
    return out;
}

static std::wstring Utf8ToWide(const std::string& str)
{
    if (str.empty())
        return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), NULL, 0);
    if (len <= 0)
        return std::wstring();
    std::wstring out((size_t)len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), &out[0], len);
    return out;
}

static std::wstring SanitizeTemplateName(const wchar_t* rawName)
{
    if (!rawName)
        return std::wstring();

    std::wstring clean;
    for (const wchar_t* p = rawName; *p != L'\0' && clean.size() < 120; ++p)
    {
        wchar_t ch = *p;
        if (ch < 32 || ch == L'\\' || ch == L'/' || ch == L':' || ch == L'*' ||
            ch == L'?' || ch == L'"' || ch == L'<' || ch == L'>' || ch == L'|')
        {
            continue;
        }
        clean.push_back(ch);
    }

    // Strip leading/trailing spaces and dots to prevent path traversal or invalid Windows filenames
    while (!clean.empty() && (clean.front() == L' ' || clean.front() == L'.'))
        clean.erase(clean.begin());
    while (!clean.empty() && (clean.back() == L' ' || clean.back() == L'.'))
        clean.pop_back();

    // Remove any remaining ".." segments
    size_t pos = 0;
    while ((pos = clean.find(L"..")) != std::wstring::npos)
        clean.erase(pos, 2);

    return clean;
}

static bool IsStatusSwappableItem(UINT16 usItem)
{
    if (usItem == NOTHING || usItem >= gMAXITEMS_READ)
        return false;
    // sevenfm_AI: never swap objectStatus on items where the ObjectData union aliases shots, money, keys, or owner
    if (Item[usItem].usItemClass & (IC_AMMO | IC_MONEY | IC_KEY))
        return false;
    if (usItem == OWNERSHIP)
        return false;
    return true;
}

static bool IsSelectedSectorHostileOrInCombat()
{
    // sevenfm_AI: check enemy presence in the selected map sector, and combat flag only if it is the loaded tactical sector
    if (sSelMapX == gWorldSectorX && sSelMapY == gWorldSectorY && iCurrentMapSectorZ == gbWorldSectorZ)
    {
        if ((gTacticalStatus.uiFlags & INCOMBAT) || gTacticalStatus.fEnemyInSector)
            return true;
    }

    if (NumEnemiesInAnySector(sSelMapX, sSelMapY, (INT8)iCurrentMapSectorZ) > 0)
        return true;

    return false;
}

std::ostream& operator<<(std::ostream& stream, GearNode const& data)
{
    stream << (int)(data.slot) << " " << (UINT16)(data.item) << " " << (UINT16)(data.ammoitem);
    for (UINT16 att : data.attachments)
    {
        stream << " " << att;
    }
    stream << std::endl;
    return stream;
}

GearTemplateManager::GearTemplateManager(const std::string& templateName)
    : m_templateName(templateName)
{
}

bool GearTemplateManager::IO_Load(const std::string& filename)
{
    m_nodes.clear();
    std::ifstream file(filename, std::ios::in);
    if (!file.is_open()) return false;

    std::string line;
    while (std::getline(file >> std::ws, line))
    {
        if (line.empty() || line[0] == '#' || line[0] == '/')
            continue;

        std::istringstream iss(line);
        GearNode node;
        int slotNum = -1;
        unsigned int itemId = 0;

        if (iss >> slotNum && iss >> itemId)
        {
            // sevenfm_AI: validate slot and item bounds against gMAXITEMS_READ
            if (slotNum < HELMETPOS || slotNum >= NUM_INV_SLOTS)
                continue;
            if (itemId >= gMAXITEMS_READ)
                continue;

            node.slot = static_cast<INT8>(slotNum);
            node.item = static_cast<UINT16>(itemId);

            unsigned int ammoId = 0;
            if (iss >> ammoId)
            {
                node.ammoitem = (ammoId < gMAXITEMS_READ) ? static_cast<UINT16>(ammoId) : NOTHING;
                int attNum = 0;
                while (iss >> attNum)
                {
                    if (attNum > NOTHING && attNum < (int)gMAXITEMS_READ)
                    {
                        node.attachments.push_back(static_cast<UINT16>(attNum));
                    }
                }
            }
            m_nodes.push_back(node);
        }
    }
    file.close();
    return true;
}

bool GearTemplateManager::IO_Save(const std::string& filename) const
{
    std::fstream binary_file(filename, std::ios::out);
    if (!binary_file.is_open()) return false;

    for (const auto& node : m_nodes)
    {
        binary_file << node;
    }
    binary_file.close();
    return true;
}

std::vector<std::string> GearTemplateManager::GetFilesInFolder(const std::string& folder) const
{
    std::vector<std::string> names;
    std::string search_path = folder + "/*.*";
    WIN32_FIND_DATA fd;
    HANDLE hFind = ::FindFirstFile(search_path.c_str(), &fd);

    if (hFind != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            {
                names.push_back(fd.cFileName);
            }
        } while (::FindNextFile(hFind, &fd));

        ::FindClose(hFind);
    }
    return names;
}

std::vector<std::string> GearTemplateManager::RefreshTemplateList() const
{
    // sevenfm_AI: enumerate templates read-only via VFS without creating junk Update Gear.txt
    gTemplateVector.clear();

    try
    {
        vfs::CVirtualFileSystem::Iterator it = getVFS()->begin(L"GearTemplate/*.txt");
        for (; !it.end(); it.next())
        {
            std::wstring wname = it.value()->getName().c_wcs();
            if (_wcsicmp(wname.c_str(), L"Update Gear.txt") == 0)
                continue;
            gTemplateVector.push_back(WideToUtf8(wname));
        }
    }
    catch (std::exception&)
    {
    }

    std::sort(gTemplateVector.begin(), gTemplateVector.end());
    gTemplateVector.erase(std::unique(gTemplateVector.begin(), gTemplateVector.end()), gTemplateVector.end());
    return gTemplateVector;
}

void GearTemplateManager::CreateFromSoldier(SOLDIERTYPE* pSoldier, STR16 name)
{
    if (!pSoldier || !name) return;

    // sevenfm_AI: sanitize user-entered filename and write directly through VFS without dual-handle fstream conflict
    std::wstring cleanName = SanitizeTemplateName(name);
    if (cleanName.empty())
        return;

    m_nodes.clear();
    INT8 invsize = static_cast<INT8>(pSoldier->inv.size());

    for (INT8 bLoop = 0; bLoop < invsize; ++bLoop)
    {
        if (pSoldier->inv[bLoop].exists())
        {
            UINT16 ammoitem = 0;
            if (Item[(pSoldier->inv[bLoop]).usItem].usItemClass & IC_GUN)
                ammoitem = (pSoldier->inv[bLoop])[0]->data.gun.usGunAmmoItem;

            GearNode node(bLoop, (pSoldier->inv[bLoop]).usItem, ammoitem);

            auto iterend = (pSoldier->inv[bLoop])[0]->attachments.end();
            for (auto iter = (pSoldier->inv[bLoop])[0]->attachments.begin(); iter != iterend; ++iter)
            {
                if (iter->exists())
                    node.attachments.push_back(iter->usItem);
            }
            m_nodes.push_back(node);
        }
    }

    std::ostringstream oss;
    for (const auto& node : m_nodes)
    {
        oss << node;
    }
    std::string payload = oss.str();

    std::wstring wpath = L"GearTemplate\\" + cleanName + L".txt";
    try
    {
        vfs::Path vfsWritePath(wpath);
        vfs::COpenWriteFile wfile(vfsWritePath, true, true);
        if (!payload.empty())
        {
            wfile->write(payload.c_str(), payload.size());
        }
    }
    catch (std::exception&)
    {
    }
}

void GearTemplateManager::ApplyToSoldier(SOLDIERTYPE* pSoldier, const std::string& name)
{
    if (!pSoldier) return;

    if (!LoadTemplateFile(pSoldier, name)) return;

    // sevenfm_AI: temporarily switch map inventory filter to ALL so template lookup sees every item in the sector
    UINT32 uiSavedFilter = guiMapInventoryFilter;
    if (uiSavedFilter != IC_MAPFILTER_ALL)
    {
        guiMapInventoryFilter = IC_MAPFILTER_ALL;
        RefreshSeenAndUnseenPools();
    }

    DropMismatchedItems(pSoldier);
    EquipBaseItems(pSoldier);
    OptimizeAndMergeStacks(pSoldier);
    InstallWeaponAttachments(pSoldier);
    ReloadGunsAndRefillCanteens(pSoldier);

    // sevenfm_AI: restore active UI filter and refresh sector inventory pool graphics
    guiMapInventoryFilter = uiSavedFilter;
    RefreshSeenAndUnseenPools();
    BlitInventoryPoolGraphic();
    HandleSetFilterButtons();

    RefreshUI();
}

bool GearTemplateManager::LoadTemplateFile(SOLDIERTYPE* pSoldier, const std::string& name)
{
    UINT16 color = FONT_MCOLOR_WHITE;

    if (pSoldier->sSectorX != sSelMapX || pSoldier->sSectorY != sSelMapY || pSoldier->bSectorZ != iCurrentMapSectorZ)
    {
        ScreenMsg(color, MSG_INTERFACE, szGearTemplateText[3], pSoldier->GetName());
        return false;
    }

    if (IsSelectedSectorHostileOrInCombat())
    {
        ScreenMsg(color, MSG_INTERFACE, szGearTemplateText[1]);
        return false;
    }

    // sevenfm_AI: read template via read-only VFS handle (never COpenWriteFile) and parse in memory
    m_nodes.clear();
    std::wstring wname = Utf8ToWide(name);
    if (wname.empty())
        return false;

    std::wstring wpath = L"GearTemplate\\" + wname;
    std::string content;
    try
    {
        vfs::Path vfsReadPath(wpath);
        vfs::COpenReadFile rfile(vfsReadPath);
        vfs::size_t fsize = rfile->getSize();
        if (fsize > 0)
        {
            content.resize((size_t)fsize);
            rfile->read(&content[0], fsize);
        }
    }
    catch (std::exception&)
    {
        ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"Gear Template '%s' NOT FOUND!", wname.c_str());
        return false;
    }

    std::istringstream file(content);
    std::string line;
    while (std::getline(file >> std::ws, line))
    {
        if (line.empty() || line[0] == '#' || line[0] == '/')
            continue;

        std::istringstream iss(line);
        GearNode node;
        int slotNum = -1;
        unsigned int itemId = 0;

        if (iss >> slotNum && iss >> itemId)
        {
            if (slotNum < HELMETPOS || slotNum >= NUM_INV_SLOTS)
                continue;
            if (itemId >= gMAXITEMS_READ)
                continue;

            node.slot = static_cast<INT8>(slotNum);
            node.item = static_cast<UINT16>(itemId);

            unsigned int ammoId = 0;
            if (iss >> ammoId)
            {
                node.ammoitem = (ammoId < gMAXITEMS_READ) ? static_cast<UINT16>(ammoId) : NOTHING;
                int attNum = 0;
                while (iss >> attNum)
                {
                    if (attNum > NOTHING && attNum < (int)gMAXITEMS_READ)
                    {
                        node.attachments.push_back(static_cast<UINT16>(attNum));
                    }
                }
            }
            m_nodes.push_back(node);
        }
    }

    ScreenMsg(FONT_MCOLOR_LTGREEN, MSG_INTERFACE, L"Template '%s' loaded successfully. Nodes: %d", wname.c_str(), (int)m_nodes.size());
    return true;
}

void GearTemplateManager::DropMismatchedItems(SOLDIERTYPE* pSoldier)
{
    if (!pSoldier) return;

    for (int slot = HELMETPOS; slot < NUM_INV_SLOTS; ++slot)
    {
        auto it = std::find_if(m_nodes.begin(), m_nodes.end(), [slot](const GearNode& node) {
            return node.slot == slot;
            });

        if (it == m_nodes.end())
        {
            continue;
        }

        const GearNode& templateNode = *it;

        if (pSoldier->inv[slot].exists())
        {
            if (templateNode.item == NOTHING || pSoldier->inv[slot].usItem != templateNode.item)
            {
                if (slot >= VESTPOCKPOS && slot <= BPACKPOCKPOS)
                {
                    std::vector<INT8> pocketKey;
                    GetLBESlots(slot, pocketKey);

                    for (INT8 slotId : pocketKey)
                    {
                        if (pSoldier->inv[slotId].exists())
                        {
                            AutoPlaceObjectInInventoryStash(&pSoldier->inv[slotId], pSoldier->sGridNo, pSoldier->pathing.bLevel);
                            DeleteObj(&pSoldier->inv[slotId]);
                        }
                    }
                }
                else if (slot == HANDPOS && ItemIsTwoHanded(pSoldier->inv[HANDPOS].usItem) && pSoldier->inv[SECONDHANDPOS].exists())
                {
                    AutoPlaceObjectInInventoryStash(&pSoldier->inv[SECONDHANDPOS], pSoldier->sGridNo, pSoldier->pathing.bLevel);
                    DeleteObj(&pSoldier->inv[SECONDHANDPOS]);
                }
                else if (slot == VESTPOS && HandleNailsVestFetish(pSoldier, slot, NOTHING))
                {
                    continue;
                }

                AutoPlaceObjectInInventoryStash(&pSoldier->inv[slot], pSoldier->sGridNo, pSoldier->pathing.bLevel);
                DeleteObj(&pSoldier->inv[slot]);
            }
        }
    }
}

void GearTemplateManager::EquipBaseItems(SOLDIERTYPE* pSoldier)
{
    UINT16 color = FONT_MCOLOR_WHITE;

    for (const auto& node : m_nodes)
    {
        if (node.slot >= 0 && node.slot < NUM_INV_SLOTS && node.item < gMAXITEMS_READ)
        {
            if (!pSoldier->inv[node.slot].exists() && node.item != NOTHING)
            {
                UINT32 poolslot = 0;
                UINT8 index = 0;
                if (GetBetterObject_InventoryPool(node.item, 0, poolslot, index))
                {
                    (pInventoryPoolList[poolslot].object).RemoveObjectAtIndex(index, &gItemPointer);

                    if (!PlaceObject(pSoldier, node.slot, &gItemPointer))
                    {
                        ScreenMsg(color, MSG_INTERFACE, szGearTemplateText[4], pSoldier->GetName(), Item[node.item].szItemName);
                        AutoPlaceObjectInInventoryStash(&gItemPointer, pSoldier->sGridNo, pSoldier->pathing.bLevel);
                        DeleteObj(&gItemPointer);
                    }
                }
                else
                {
                    if (Item[node.item].usItemClass & IC_AMMO)
                    {
                        UINT16 usMagIndex = Item[node.item].ubClassIndex;
                        UINT16 neededammo = Magazine[usMagIndex].ubMagSize;
                        if (neededammo > 0)
                        {
                            UINT32 poolslotAlt = 0;
                            if (GetFittingAmmo_InventoryPool(Magazine[usMagIndex].ubCalibre, Magazine[usMagIndex].ubAmmoType, poolslotAlt))
                            {
                                UINT32 takeammo = min(neededammo, pInventoryPoolList[poolslotAlt].object[pInventoryPoolList[poolslotAlt].object.ubNumberOfObjects - 1]->data.ubShotsLeft);
                                pInventoryPoolList[poolslotAlt].object[pInventoryPoolList[poolslotAlt].object.ubNumberOfObjects - 1]->data.ubShotsLeft -= (UINT16)takeammo;
                                if (!pInventoryPoolList[poolslotAlt].object[pInventoryPoolList[poolslotAlt].object.ubNumberOfObjects - 1]->data.ubShotsLeft)
                                {
                                    pInventoryPoolList[poolslotAlt].object.RemoveObjectAtIndex(pInventoryPoolList[poolslotAlt].object.ubNumberOfObjects - 1);
                                }
                                CreateAmmo(node.item, &gItemPointer, takeammo);
                                if (!PlaceObject(pSoldier, node.slot, &gItemPointer))
                                {
                                    ScreenMsg(color, MSG_INTERFACE, szGearTemplateText[4], pSoldier->GetName(), Item[node.item].szItemName);
                                    AutoPlaceObjectInInventoryStash(&gItemPointer, pSoldier->sGridNo, pSoldier->pathing.bLevel);
                                    DeleteObj(&gItemPointer);
                                }
                            }
                        }
                    }
                }
            }
            if (pSoldier->inv[node.slot].exists() && node.slot >= VESTPOCKPOS && node.slot <= BPACKPOCKPOS)
            {
                if (!node.attachments.empty() && ((pSoldier->inv[node.slot]).usItem == node.item || NOTHING == node.item))
                {
                    OBJECTTYPE* pObj = &(pSoldier->inv[node.slot]);
                    for (INT16 i = 0; i < pObj->ubNumberOfObjects; ++i)
                    {
                        for (UINT16 item_attachment : node.attachments)
                        {
                            if (item_attachment == NOTHING || item_attachment >= gMAXITEMS_READ)
                                continue;
                            INT32 bAttachInfoIndex = GetAttachmentInfoIndex(item_attachment);
                            if (bAttachInfoIndex < 0 || AttachmentInfo[bAttachInfoIndex].bAttachmentSkillCheck == NO_CHECK)
                            {
                                UINT32 poolslotAttach = 0;
                                UINT8 indexAttach = 0;
                                if (GetBetterObject_InventoryPool(item_attachment, 0, poolslotAttach, indexAttach))
                                {
                                    (pInventoryPoolList[poolslotAttach].object).RemoveObjectAtIndex(indexAttach, &gItemPointer);
                                    if (!pObj->AttachObject(pSoldier, &gItemPointer, FALSE, i))
                                    {
                                        AutoPlaceObjectInInventoryStash(&gItemPointer, pSoldier->sGridNo, pSoldier->pathing.bLevel);
                                        DeleteObj(&gItemPointer);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

void GearTemplateManager::OptimizeAndMergeStacks(SOLDIERTYPE* pSoldier)
{
    for (int slot = HELMETPOS; slot < NUM_INV_SLOTS; ++slot)
    {
        if (pSoldier->inv[slot].exists())
        {
            OBJECTTYPE* pObj = &(pSoldier->inv[slot]);
            if (Item[pObj->usItem].usItemClass & (IC_KIT | IC_MEDKIT) && pObj->ubNumberOfObjects > 1)
            {
                CleanUpStack(pObj, pObj);
            }
            if ((Item[pObj->usItem].usItemClass & IC_AMMO) && pObj->ubNumberOfObjects > 1)
            {
                UINT16 usMagIndex = Item[pObj->usItem].ubClassIndex;
                UINT16 magsize = Magazine[usMagIndex].ubMagSize;
                if (magsize)
                {
                    UINT32 ammocount = 0;
                    for (INT16 i = 0; i < pObj->ubNumberOfObjects; ++i)
                        ammocount += (*pObj)[i]->data.ubShotsLeft;
                    UINT8 fullmags = (UINT8)(ammocount / magsize);
                    UINT16 leftover = (UINT16)(ammocount - fullmags * magsize);
                    UINT8 totalmags = fullmags + (leftover > 0 ? 1 : 0);
                    if (totalmags < pObj->ubNumberOfObjects)
                        pObj->RemoveObjectsFromStack(pObj->ubNumberOfObjects - totalmags);
                    for (INT16 i = 0; i < totalmags; ++i)
                        (*pObj)[i]->data.ubShotsLeft = magsize;
                    if (leftover > 0)
                        (*pObj)[0]->data.ubShotsLeft = leftover;
                }
            }
            // sevenfm_AI: only swap condition fields on item classes that use objectStatus (never IC_AMMO/IC_MONEY/IC_KEY/OWNERSHIP), and also swap dDirtLevel
            if (IsStatusSwappableItem(pObj->usItem))
            {
                for (INT16 i = 0; i < pObj->ubNumberOfObjects; ++i)
                {
                    UINT32 poolslotUpgrade = 0;
                    UINT8 indexUpgrade = 0;
                    if ((*pObj)[i]->data.objectStatus < 100 && GetBetterObject_InventoryPool(pObj->usItem, (*pObj)[i]->data.objectStatus, poolslotUpgrade, indexUpgrade))
                    {
                        std::swap((*pObj)[i]->data.objectStatus, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.objectStatus);
                        std::swap((*pObj)[i]->data.bTrap, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.bTrap);
                        std::swap((*pObj)[i]->data.fUsed, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.fUsed);
                        std::swap((*pObj)[i]->data.ubImprintID, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.ubImprintID);
                        std::swap((*pObj)[i]->data.bTemperature, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.bTemperature);
                        std::swap((*pObj)[i]->data.ubDirection, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.ubDirection);
                        std::swap((*pObj)[i]->data.ubWireNetworkFlag, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.ubWireNetworkFlag);
                        std::swap((*pObj)[i]->data.bDefuseFrequency, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.bDefuseFrequency);
                        std::swap((*pObj)[i]->data.sRepairThreshold, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.sRepairThreshold);
                        std::swap((*pObj)[i]->data.dDirtLevel, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.dDirtLevel);
                        std::swap((*pObj)[i]->data.sObjectFlag, (pInventoryPoolList[poolslotUpgrade].object)[indexUpgrade]->data.sObjectFlag);
                    }
                }
            }
            UINT8 ubSlotLimit = ItemSlotLimit(pObj, slot, pSoldier, FALSE);
            while (pObj->ubNumberOfObjects < ubSlotLimit)
            {
                UINT32 poolslotFill = 0;
                UINT8 indexFill = 0;
                if (Item[pObj->usItem].usItemClass & IC_AMMO)
                {
                    UINT16 usMagIndex = Item[pObj->usItem].ubClassIndex;
                    UINT16 curShots = (*pObj)[pObj->ubNumberOfObjects - 1]->data.ubShotsLeft;
                    UINT16 neededammo = (Magazine[usMagIndex].ubMagSize > curShots) ? (Magazine[usMagIndex].ubMagSize - curShots) : 0;
                    if (neededammo > 0 && GetFittingAmmo_InventoryPool(Magazine[usMagIndex].ubCalibre, Magazine[usMagIndex].ubAmmoType, poolslotFill))
                    {
                        for (INT16 j = pInventoryPoolList[poolslotFill].object.ubNumberOfObjects - 1; j >= 0; --j)
                        {
                            UINT32 takeammo = min(neededammo, pInventoryPoolList[poolslotFill].object[j]->data.ubShotsLeft);
                            neededammo -= (UINT16)takeammo;
                            pInventoryPoolList[poolslotFill].object[j]->data.ubShotsLeft -= (UINT16)takeammo;
                            (*pObj)[pObj->ubNumberOfObjects - 1]->data.ubShotsLeft += (UINT16)takeammo;
                            if (!pInventoryPoolList[poolslotFill].object[j]->data.ubShotsLeft)
                                pInventoryPoolList[poolslotFill].object.RemoveObjectAtIndex(j);
                            if (!neededammo) break;
                        }
                        continue;
                    }
                    break;
                }
                else if (GetBetterObject_InventoryPool(pObj->usItem, 0, poolslotFill, indexFill))
                {
                    (pInventoryPoolList[poolslotFill].object).RemoveObjectAtIndex(indexFill, &gItemPointer);
                    if (!TryToStackInSlot(pSoldier, &gItemPointer, slot))
                    {
                        // sevenfm_AI: return unstackable item to sector stash instead of destroying it
                        AutoPlaceObjectInInventoryStash(&gItemPointer, pSoldier->sGridNo, pSoldier->pathing.bLevel);
                        DeleteObj(&gItemPointer);
                        break;
                    }
                }
                else
                {
                    break;
                }
            }
            for (INT16 i = 0; i < pObj->ubNumberOfObjects; ++i)
            {
                for (auto& att : (*pObj)[i]->attachments)
                {
                    if (att.exists() && IsStatusSwappableItem(att.usItem))
                    {
                        UINT32 poolslotAttUpgrade = 0;
                        UINT8 indexAttUpgrade = 0;

                        if (att[0]->data.objectStatus < 100 && GetBetterObject_InventoryPool(att.usItem, att[0]->data.objectStatus, poolslotAttUpgrade, indexAttUpgrade))
                        {
                            std::swap(att[0]->data.objectStatus, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.objectStatus);
                            std::swap(att[0]->data.bTrap, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.bTrap);
                            std::swap(att[0]->data.fUsed, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.fUsed);
                            std::swap(att[0]->data.ubImprintID, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.ubImprintID);
                            std::swap(att[0]->data.bTemperature, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.bTemperature);
                            std::swap(att[0]->data.ubDirection, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.ubDirection);
                            std::swap(att[0]->data.ubWireNetworkFlag, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.ubWireNetworkFlag);
                            std::swap(att[0]->data.bDefuseFrequency, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.bDefuseFrequency);
                            std::swap(att[0]->data.sRepairThreshold, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.sRepairThreshold);
                            std::swap(att[0]->data.dDirtLevel, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.dDirtLevel);
                            std::swap(att[0]->data.sObjectFlag, (pInventoryPoolList[poolslotAttUpgrade].object)[indexAttUpgrade]->data.sObjectFlag);
                        }
                    }
                }
            }
        }
    }
}

void GearTemplateManager::InstallWeaponAttachments(SOLDIERTYPE* pSoldier)
{
    for (const auto& node : m_nodes)
    {
        if (node.slot >= 0 && node.slot < NUM_INV_SLOTS && (node.slot < VESTPOCKPOS || node.slot > BPACKPOCKPOS))
        {
            if (!node.attachments.empty() && pSoldier->inv[node.slot].exists() && ((pSoldier->inv[node.slot]).usItem == node.item || NOTHING == node.item))
            {
                OBJECTTYPE* pObj = &(pSoldier->inv[node.slot]);
                for (INT16 i = 0; i < pObj->ubNumberOfObjects; ++i)
                {
                    for (UINT16 item_attachment : node.attachments)
                    {
                        if (item_attachment == NOTHING || item_attachment >= gMAXITEMS_READ)
                            continue;
                        INT32 bAttachInfoIndex = GetAttachmentInfoIndex(item_attachment);
                        if (bAttachInfoIndex < 0 || AttachmentInfo[bAttachInfoIndex].bAttachmentSkillCheck == NO_CHECK)
                        {
                            UINT32 poolslotFinalAtt = 0;
                            UINT8 indexFinalAtt = 0;
                            if (GetBetterObject_InventoryPool(item_attachment, 0, poolslotFinalAtt, indexFinalAtt))
                            {
                                (pInventoryPoolList[poolslotFinalAtt].object).RemoveObjectAtIndex(indexFinalAtt, &gItemPointer);
                                if (!pObj->AttachObject(pSoldier, &gItemPointer, FALSE, i))
                                {
                                    AutoPlaceObjectInInventoryStash(&gItemPointer, pSoldier->sGridNo, pSoldier->pathing.bLevel);
                                    DeleteObj(&gItemPointer);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

void GearTemplateManager::ReloadGunsAndRefillCanteens(SOLDIERTYPE* pSoldier)
{
    UINT16 usReloadSound = 0;
    UINT8 waterquality = GetWaterQuality(sSelMapX, sSelMapY, iCurrentMapSectorZ);
    BOOLEAN refillwaterfromsector = (waterquality == WATER_DRINKABLE);
    FLOAT wateraddtemperature = OVERHEATING_MAX_TEMPERATURE;
    for (int slot = HELMETPOS; slot < NUM_INV_SLOTS; ++slot)
    {
        if (pSoldier->inv[slot].exists())
        {
            if (Item[(pSoldier->inv[slot]).usItem].usItemClass & (IC_KIT | IC_MEDKIT))
            {
                UINT32 poolslotKit = 0;
                UINT8 indexKit = 0;
                if (GetBetterObject_InventoryPool((pSoldier->inv[slot]).usItem, 0, poolslotKit, indexKit))
                {
                    DistributeStatus(&(pInventoryPoolList[poolslotKit].object), &(pSoldier->inv[slot]), 100);
                }
            }
            if (refillwaterfromsector && ItemIsCanteen(pSoldier->inv[slot].usItem) && Food[Item[(pSoldier->inv[slot]).usItem].foodtype].bDrinkPoints > 0)
            {
                OBJECTTYPE* pObj = &(pSoldier->inv[slot]);
                for (INT16 i = 0; i < pObj->ubNumberOfObjects; ++i)
                {
                    UINT16 status = (*pObj)[i]->data.objectStatus;
                    UINT16 statusmmissing = (status < 100) ? (100 - status) : 0;
                    FLOAT temperature = (*pObj)[i]->data.bTemperature;
                    (*pObj)[i]->data.objectStatus = 100;
                    (*pObj)[i]->data.bTemperature = (status * temperature + statusmmissing * wateraddtemperature) / 100;
                }
            }
            if ((Item[(pSoldier->inv[slot]).usItem].usItemClass & (IC_GUN | IC_AMMO)))
            {
                OBJECTTYPE* pObj = &(pSoldier->inv[slot]);
                BOOLEAN fIsGun = (Item[pObj->usItem].usItemClass & IC_GUN) != 0;
                for (INT16 i = 0; i < pObj->ubNumberOfObjects; ++i)
                {
                    UINT16 ammoitem = pObj->usItem;
                    if (fIsGun)
                    {
                        UINT8 calibre = Weapon[pObj->usItem].ubCalibre;
                        UINT16 magsize = GetMagSize(pObj, i);
                        ammoitem = (*pObj)[i]->data.gun.usGunAmmoItem;
                        for (const auto& n : m_nodes)
                        {
                            if (n.slot == slot && n.ammoitem != NOTHING && n.ammoitem < gMAXITEMS_READ && (n.item == pObj->usItem || n.item == NOTHING))
                            {
                                ammoitem = n.ammoitem;
                                if (n.item == pObj->usItem) break;
                            }
                        }
                        if (!ammoitem) ammoitem = DefaultMagazine(pObj->usItem);
                        if (ammoitem == NOTHING || ammoitem >= gMAXITEMS_READ || !(Item[ammoitem].usItemClass & IC_AMMO))
                            continue;

                        UINT16 usMagIndex = Item[ammoitem].ubClassIndex;
                        if (calibre != Magazine[usMagIndex].ubCalibre || magsize != Magazine[usMagIndex].ubMagSize)
                        {
                            ammoitem = FindReplacementMagazine(calibre, magsize, Magazine[usMagIndex].ubAmmoType);
                            if (ammoitem == NOTHING || ammoitem >= gMAXITEMS_READ || !(Item[ammoitem].usItemClass & IC_AMMO))
                                continue;
                            usMagIndex = Item[ammoitem].ubClassIndex;
                        }
                        if ((*pObj)[i]->data.gun.usGunAmmoItem != ammoitem && (*pObj)[i]->data.gun.usGunAmmoItem != NOTHING)
                        {
                            // sevenfm_AI: verify replacement ammo exists in stash before unloading current magazine
                            UINT32 uiCheckPool = 0;
                            if (!GetFittingAmmo_InventoryPool(Magazine[usMagIndex].ubCalibre, Magazine[usMagIndex].ubAmmoType, uiCheckPool))
                                continue;

                            if ((*pObj)[i]->data.gun.ubGunShotsLeft > 0)
                            {
                                CreateAmmo((*pObj)[i]->data.gun.usGunAmmoItem, &gItemPointer, (*pObj)[i]->data.gun.ubGunShotsLeft);
                                AutoPlaceObjectInInventoryStash(&gItemPointer, pSoldier->sGridNo, pSoldier->pathing.bLevel);
                                DeleteObj(&gItemPointer);
                            }
                            (*pObj)[i]->data.gun.usGunAmmoItem = NOTHING;
                            (*pObj)[i]->data.gun.ubGunShotsLeft = 0;
                            (*pObj)[i]->data.gun.ubGunAmmoType = 0;
                        }
                    }

                    if (ammoitem == NOTHING || ammoitem >= gMAXITEMS_READ || !(Item[ammoitem].usItemClass & IC_AMMO))
                        continue;

                    UINT16 usMagIndex = Item[ammoitem].ubClassIndex;
                    UINT16 curShots = fIsGun ? (*pObj)[i]->data.gun.ubGunShotsLeft : (*pObj)[i]->data.ubShotsLeft;
                    // sevenfm_AI: guard against unsigned underflow when gun has extended mag or curShots >= ubMagSize
                    UINT16 neededammo = (Magazine[usMagIndex].ubMagSize > curShots) ? (Magazine[usMagIndex].ubMagSize - curShots) : 0;
                    while (neededammo > 0)
                    {
                        UINT32 poolslotAmmoFinal = 0;
                        if (GetFittingAmmo_InventoryPool(Magazine[usMagIndex].ubCalibre, Magazine[usMagIndex].ubAmmoType, poolslotAmmoFinal))
                        {
                            for (INT16 j = pInventoryPoolList[poolslotAmmoFinal].object.ubNumberOfObjects - 1; j >= 0; --j)
                            {
                                UINT32 takeammo = min(neededammo, pInventoryPoolList[poolslotAmmoFinal].object[j]->data.ubShotsLeft);
                                neededammo -= (UINT16)takeammo;
                                pInventoryPoolList[poolslotAmmoFinal].object[j]->data.ubShotsLeft -= (UINT16)takeammo;
                                if (fIsGun)
                                {
                                    (*pObj)[i]->data.gun.usGunAmmoItem = ammoitem;
                                    (*pObj)[i]->data.gun.ubGunAmmoType = Magazine[usMagIndex].ubAmmoType;
                                    (*pObj)[i]->data.gun.ubGunShotsLeft += (UINT16)takeammo;
                                    usReloadSound = Weapon[pObj->usItem].sReloadSound;
                                }
                                else
                                {
                                    (*pObj)[i]->data.ubShotsLeft += (UINT16)takeammo;
                                }
                                if (!pInventoryPoolList[poolslotAmmoFinal].object[j]->data.ubShotsLeft)
                                {
                                    pInventoryPoolList[poolslotAmmoFinal].object.RemoveObjectAtIndex(j);
                                }
                                if (!neededammo) break;
                            }
                        }
                        else break;
                        curShots = fIsGun ? (*pObj)[i]->data.gun.ubGunShotsLeft : (*pObj)[i]->data.ubShotsLeft;
                        neededammo = (Magazine[usMagIndex].ubMagSize > curShots) ? (Magazine[usMagIndex].ubMagSize - curShots) : 0;
                    }
                }
            }
        }
    }
    if (usReloadSound != 0)
        PlayJA2Sample(usReloadSound, RATE_11025, HIGHVOLUME, 1, MIDDLEPAN);
}

void GearTemplateManager::RefreshUI()
{
    fTeamPanelDirty = TRUE;
    fMapPanelDirty = TRUE;
    fInterfacePanelDirty = DIRTYLEVEL2;
    fCharacterInfoPanelDirty = TRUE;
    if (giItemDescAmmoButton > -1)
        MarkAButtonDirty(giItemDescAmmoButton);
}
