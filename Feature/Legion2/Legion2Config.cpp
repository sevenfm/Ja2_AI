#include <cctype>
#include <cstdlib>
#include <cstring>
#include <stack>
#include <string>

#include "Feature/Legion2/Legion2Config.h"

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
#include <vfs/Core/vfs.h>
#include <vfs/Core/vfs_file_raii.h>
#include "aim.h"
#include "Animation Data.h"
#include "FileMan.h"
#include "GameSettings.h"
#include "INIReader.h"
#include "Item Types.h"
#include "Random.h"
#include "Soldier Control.h"
#include "Soldier Profile.h"
#include "Soldier Profile Type.h"
#include "strategic.h"
#include "XML.h"

extern INT16 CalcMedicalDeposit(MERCPROFILESTRUCT* pProfile);
#endif

namespace Legion2
{
	namespace
	{
		std::string TrimAscii(const std::string& s)
		{
			size_t start = 0u;
			while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
			{
				++start;
			}
			size_t end = s.size();
			while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1u])))
			{
				--end;
			}
			return s.substr(start, end - start);
		}

		bool EqualsICase(const std::string& a, const char* b) noexcept
		{
			const size_t blen = std::strlen(b);
			if (a.size() != blen)
			{
				return false;
			}
			for (size_t i = 0u; i < blen; ++i)
			{
				if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i])))
				{
					return false;
				}
			}
			return true;
		}

		BOOLEAN ParseBoolValue(const std::string& val, BOOLEAN fDefault) noexcept
		{
			if (EqualsICase(val, "TRUE") || EqualsICase(val, "1") || EqualsICase(val, "YES"))
			{
				return TRUE;
			}
			if (EqualsICase(val, "FALSE") || EqualsICase(val, "0") || EqualsICase(val, "NO"))
			{
				return FALSE;
			}
			return fDefault;
		}

		INT32 ParseIntValue(const std::string& val, INT32 iDefault) noexcept
		{
			if (val.empty())
			{
				return iDefault;
			}
			char* pEnd = nullptr;
			const long parsed = std::strtol(val.c_str(), &pEnd, 10);
			if (pEnd == val.c_str())
			{
				return iDefault;
			}
			return static_cast<INT32>(parsed);
		}

		void ApplyOptionKey(const std::string& sec, const std::string& key, const std::string& val, Legion2Options& out) noexcept
		{
			if (EqualsICase(sec, "Legion2 Settings"))
			{
				if (EqualsICase(key, "LOAD_ITEMS_LUA")) out.fLoadItemsLua = ParseBoolValue(val, out.fLoadItemsLua);
				else if (EqualsICase(key, "LOAD_NPCDATA_LUA")) out.fLoadNpcDataLua = ParseBoolValue(val, out.fLoadNpcDataLua);
				else if (EqualsICase(key, "AUTO_RESOLVE")) out.fAutoResolve = ParseBoolValue(val, out.fAutoResolve);
				else if (EqualsICase(key, "CREATURE_G5B1")) out.fCreatureG5B1 = ParseBoolValue(val, out.fCreatureG5B1);
				else if (EqualsICase(key, "RANDOM_ARRIVAL_SECTOR")) out.fRandomArrivalSector = ParseBoolValue(val, out.fRandomArrivalSector);
				else if (EqualsICase(key, "DefEndDay0")) out.uiDefEndDay[0] = static_cast<UINT32>(ParseIntValue(val, 15));
				else if (EqualsICase(key, "DefEndDay1")) out.uiDefEndDay[1] = static_cast<UINT32>(ParseIntValue(val, 25));
				else if (EqualsICase(key, "DefEndDay2")) out.uiDefEndDay[2] = static_cast<UINT32>(ParseIntValue(val, 30));
				else if (EqualsICase(key, "DefEndDay3")) out.uiDefEndDay[3] = static_cast<UINT32>(ParseIntValue(val, 40));
				else if (EqualsICase(key, "DEFAULT_GAME_END_DAY"))
				{
					const INT32 d = ParseIntValue(val, GAME_END_DAY_UNLIMITED);
					if (d >= 0 && d <= static_cast<INT32>(GAME_END_DAY_UNLIMITED))
					{
						out.ubDefaultGameEndDay = static_cast<UINT8>(d);
					}
				}
			}
			else if (EqualsICase(sec, "Sectors Settings"))
			{
				if (EqualsICase(key, "TravelSectorL3")) out.fTravelRestrictL3 = ParseBoolValue(val, out.fTravelRestrictL3);
				else if (EqualsICase(key, "TravelSectorM3")) out.fTravelRestrictM3 = ParseBoolValue(val, out.fTravelRestrictM3);
				else if (EqualsICase(key, "TravelSectorK3")) out.fTravelRestrictK3 = ParseBoolValue(val, out.fTravelRestrictK3);
				else if (EqualsICase(key, "TravelSectorL1")) out.fTravelRestrictL1 = ParseBoolValue(val, out.fTravelRestrictL1);
				else if (EqualsICase(key, "TravelSectorJ3")) out.fTravelRestrictJ3 = ParseBoolValue(val, out.fTravelRestrictJ3);
			}
			else if (EqualsICase(sec, "Laptop Settings"))
			{
				if (EqualsICase(key, "LINK_INSURANCE")) out.fLinkInsurance = ParseBoolValue(val, out.fLinkInsurance);
				else if (EqualsICase(key, "LINK_FUNERAL")) out.fLinkFuneral = ParseBoolValue(val, out.fLinkFuneral);
				else if (EqualsICase(key, "LINK_BOBBY")) out.fLinkBobby = ParseBoolValue(val, out.fLinkBobby);
				else if (EqualsICase(key, "BOBBY_SITE_ACCESSED")) out.fBobbySiteAccessed = ParseBoolValue(val, out.fBobbySiteAccessed);
				else if (EqualsICase(key, "AddLaptopItemToHireMerc")) out.fAddLaptopItemToHireMerc = ParseBoolValue(val, out.fAddLaptopItemToHireMerc);
				else if (EqualsICase(key, "LaptopItemID"))
				{
					const INT32 id = ParseIntValue(val, ITEM_AIM_LAPTOP);
					if (id > 0 && id < static_cast<INT32>(MAX_ITEMS_TABLE))
					{
						out.usLaptopItemId = static_cast<UINT16>(id);
					}
				}
				else if (EqualsICase(key, "LaptopItemEnabled")) out.fLaptopItemEnabled = ParseBoolValue(val, out.fLaptopItemEnabled);
				else if (EqualsICase(key, "BUTTON_MAIL")) out.fLaptopButton[0] = ParseBoolValue(val, out.fLaptopButton[0]);
				else if (EqualsICase(key, "BUTTON_WWW")) out.fLaptopButton[1] = ParseBoolValue(val, out.fLaptopButton[1]);
				else if (EqualsICase(key, "BUTTON_FILES")) out.fLaptopButton[2] = ParseBoolValue(val, out.fLaptopButton[2]);
				else if (EqualsICase(key, "BUTTON_PERSONAL")) out.fLaptopButton[3] = ParseBoolValue(val, out.fLaptopButton[3]);
				else if (EqualsICase(key, "BUTTON_HISTORY")) out.fLaptopButton[4] = ParseBoolValue(val, out.fLaptopButton[4]);
				else if (EqualsICase(key, "BUTTON_FINANSE")) out.fLaptopButton[5] = ParseBoolValue(val, out.fLaptopButton[5]);
			}
			else if (EqualsICase(sec, "Other Settings"))
			{
				if (EqualsICase(key, "NUM_P_ITEMS"))
				{
					const INT32 n = ParseIntValue(val, 4);
					if (n >= 1 && n <= 10) out.ubNumPItems = static_cast<UINT8>(n);
				}
				else if (EqualsICase(key, "QUEST_ITEM_GRAPHIC_TYPE"))
				{
					const INT32 n = ParseIntValue(val, 0);
					if (n >= 0 && n <= 10) out.ubQuestItemGraphicType = static_cast<UINT8>(n);
				}
				else if (EqualsICase(key, "RECRUITABLE_JOHN_KULBA")) out.fRecruitableJohnKulba = ParseBoolValue(val, out.fRecruitableJohnKulba);
				else if (EqualsICase(key, "DEFAULT_ARRIVAL_SECTOR_X"))
				{
					const INT32 x = ParseIntValue(val, 6);
					if (x >= 1 && x <= 16) out.ubDefaultArrivalSectorX = static_cast<UINT8>(x);
				}
				else if (EqualsICase(key, "DEFAULT_ARRIVAL_SECTOR_Y"))
				{
					const INT32 y = ParseIntValue(val, 11);
					if (y >= 1 && y <= 16) out.ubDefaultArrivalSectorY = static_cast<UINT8>(y);
				}
				else if (EqualsICase(key, "ALLOW_REINFORCEMENTS")) out.fAllowReinforcements = ParseBoolValue(val, out.fAllowReinforcements);
				else if (EqualsICase(key, "CAMPAIGN_HISTORY")) out.fCampaignHistory = ParseBoolValue(val, out.fCampaignHistory);
				else if (EqualsICase(key, "BRIEFING_ROOM")) out.fBriefingRoom = ParseBoolValue(val, out.fBriefingRoom);
			}
			else if (EqualsICase(sec, "Handle Doors"))
			{
				if (key.size() >= 8u && EqualsICase(key.substr(0u, 7u), "Gridno_"))
				{
					const INT32 idx1Based = ParseIntValue(key.substr(7u), 0);
					if (idx1Based >= 1 && idx1Based <= static_cast<INT32>(MAX_DOOR_GRIDNOS))
					{
						out.iDoorGridno[idx1Based - 1] = ParseIntValue(val, out.iDoorGridno[idx1Based - 1]);
					}
				}
			}
		}

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
		INT32 ReadIniInt(CIniReader& ini, const char* szSec, const char* szKey, INT32 iDefault)
		{
			return ini.ReadInteger(const_cast<STR8>(szSec), const_cast<STR8>(szKey), iDefault);
		}

		BOOLEAN ReadIniBool(CIniReader& ini, const char* szSec, const char* szKey, BOOLEAN fDefault)
		{
			return ini.ReadBoolean(const_cast<STR8>(szSec), const_cast<STR8>(szKey), fDefault != FALSE);
		}

		void ApplyProfileSlotItem(MERCPROFILESTRUCT* pProfile, INT32 iSlot, CIniReader& ini, const char* szSec, const char* szKey)
		{
			const INT32 iItem = ReadIniInt(ini, szSec, szKey, -1);
			if (iItem < 0 || iItem >= MAXITEMS)
			{
				return;
			}
			pProfile->inv[iSlot] = static_cast<UINT16>(iItem);

			char szStatusKey[64];
			char szNumKey[64];
			std::snprintf(szStatusKey, sizeof(szStatusKey), "%s_Status", szKey);
			std::snprintf(szNumKey, sizeof(szNumKey), "%s_Number", szKey);

			const INT32 iStatus = ReadIniInt(ini, szSec, szStatusKey, -1);
			if (iStatus >= 0 && iStatus <= 100)
			{
				pProfile->bInvStatus[iSlot] = static_cast<UINT8>(iStatus);
			}

			INT32 iNum = ReadIniInt(ini, szSec, szNumKey, -1);
			if (iNum < 0)
			{
				std::snprintf(szNumKey, sizeof(szNumKey), "%s_number", szKey);
				iNum = ReadIniInt(ini, szSec, szNumKey, -1);
			}
			if (iNum >= 0 && iNum <= 255)
			{
				pProfile->bInvNumber[iSlot] = static_cast<UINT8>(iNum);
			}
		}

		// Ported from original Legion 2 legion cfg.cpp:576-849 (GEN2 randomized stat generator).
		void ApplyGen2Stats(MERCPROFILESTRUCT* pProfile, INT32 iLevel)
		{
			const INT8 bExp = (iLevel >= 1 && iLevel <= 10) ? static_cast<INT8>(iLevel) : static_cast<INT8>(1);
			pProfile->bExpLevel = bExp;

			const INT8 bBase = static_cast<INT8>(((iLevel == 1) ? 53 : 51) + (4 * bExp));
			const INT8 bLowBase = static_cast<INT8>(10 + (4 * bExp));
			const INT8 bSniperBase = static_cast<INT8>(((iLevel == 1) ? 57 : 55) + (4 * bExp));
			const INT8 bPar1 = (pProfile->bSkillTraits[0] == SNIPER_NT) ? bSniperBase : bBase;
			const INT8 bPar2 = (pProfile->bSkillTraits[0] == AMBIDEXTROUS_NT) ? bSniperBase : bBase;

			const UINT32 uiLifeExtra = (iLevel == 1) ? 8u : 9u;
			const UINT32 uiAgiExtra = (iLevel >= 1 && iLevel <= 3) ? 6u : 8u;
			const UINT32 uiOtherExtra = (iLevel >= 1 && iLevel <= 7) ? 6u : 8u;

			pProfile->bLifeMax = static_cast<INT8>(bBase + Random(9) + Random(uiLifeExtra));
			pProfile->bLife = pProfile->bLifeMax;
			pProfile->bAgility = static_cast<INT8>(bBase + Random(9) + Random(uiAgiExtra));
			pProfile->bDexterity = static_cast<INT8>(bPar2 + Random(9) + Random(uiOtherExtra));
			pProfile->bMarksmanship = static_cast<INT8>(bPar1 + Random(9) + Random(uiOtherExtra));
			pProfile->bMedical = static_cast<INT8>(((iLevel == 2) ? bLowBase : bBase) + Random(9) + Random(uiOtherExtra));
			pProfile->bMechanical = static_cast<INT8>(((iLevel == 1 || iLevel == 2) ? bLowBase : bBase) + Random(9) + Random(uiOtherExtra));
			pProfile->bExplosive = static_cast<INT8>(((iLevel == 1 || iLevel == 2) ? bLowBase : bBase) + Random(9) + Random(uiOtherExtra));
			pProfile->bLeadership = static_cast<INT8>(((iLevel == 1) ? bLowBase : bBase) + Random(9) + Random(uiOtherExtra));
			pProfile->bStrength = static_cast<INT8>(bBase + Random(9) + Random(uiOtherExtra));
			pProfile->bWisdom = static_cast<INT8>(bBase + Random(9) + Random(uiOtherExtra));
		}

		// Original Legion 2 legion cfg.cpp:977-1007 non-contiguous BodyType INI code mapping.
		INT32 MapLegion2BodyType(INT32 iCode) noexcept
		{
			switch (iCode)
			{
				case 0:  return REGMALE;
				case 1:  return BIGMALE;
				case 2:  return STOCKYMALE;
				case 3:  return REGFEMALE;
				case 4:  return ADULTFEMALEMONSTER;
				case 5:  return AM_MONSTER;
				case 6:  return YAF_MONSTER;
				case 7:  return YAM_MONSTER;
				case 8:  return LARVAE_MONSTER;
				case 9:  return INFANT_MONSTER;
				case 10: return QUEENMONSTER;
				case 11: return FATCIV;
				case 12: return MANCIV;
				case 13: return DRESSCIV;
				case 14: return HATKIDCIV;
				case 15: return KIDCIV;
				case 16: return COW;
				case 17: return CROW;
				case 18: return ROBOTNOWEAPON;
				case 19: return BLOODCAT;
				case 20: return HUMVEE;
				case 21: return ELDORADO;
				case 22: return ICECREAMTRUCK;
				case 23: return JEEP;
				default: return -1;
			}
		}
#endif
	}

	void InitDefaultOptions(Legion2Options& out) noexcept
	{
		std::memset(&out, 0, sizeof(out));
		out.fLoadItemsLua = TRUE;
		out.fLoadNpcDataLua = TRUE;
		out.fAutoResolve = FALSE;
		out.fCreatureG5B1 = TRUE;
		out.fRandomArrivalSector = TRUE;

		out.uiDefEndDay[0] = 15u;
		out.uiDefEndDay[1] = 25u;
		out.uiDefEndDay[2] = 30u;
		out.uiDefEndDay[3] = 40u;
		out.uiDefEndDay[4] = 200u;
		out.ubDefaultGameEndDay = GAME_END_DAY_UNLIMITED;

		out.fTravelRestrictL3 = TRUE;
		out.fTravelRestrictM3 = TRUE;
		out.fTravelRestrictK3 = TRUE;
		out.fTravelRestrictL1 = TRUE;
		out.fTravelRestrictJ3 = TRUE;

		out.fLinkInsurance = TRUE;
		out.fLinkFuneral = FALSE;
		out.fLinkBobby = TRUE;
		out.fBobbySiteAccessed = FALSE;
		out.fAddLaptopItemToHireMerc = TRUE;
		out.usLaptopItemId = ITEM_AIM_LAPTOP;
		out.fLaptopItemEnabled = TRUE;
		out.fLaptopButton[0] = TRUE;  // Mail
		out.fLaptopButton[1] = TRUE;  // WWW
		out.fLaptopButton[2] = FALSE; // Files
		out.fLaptopButton[3] = TRUE;  // Personnel
		out.fLaptopButton[4] = TRUE;  // History
		out.fLaptopButton[5] = TRUE;  // Finances

		out.ubNumPItems = 4u;
		out.ubQuestItemGraphicType = 0u;
		out.fRecruitableJohnKulba = FALSE;
		out.ubDefaultArrivalSectorX = 6u;
		out.ubDefaultArrivalSectorY = 11u;
		out.fAllowReinforcements = FALSE;
		out.fCampaignHistory = FALSE;
		out.fBriefingRoom = TRUE;

		// Standard-map defaults from r2275 Data-Files\Legion2_Options.ini
		static const INT32 kDefaultDoorGridnos[25] = {
			12734, 12574, 17031, 17191, 12536,
			12535, 12049,  8869,  8868, 39207,
			12700, 16377, 13168, 13648, 12688,
			12208, 11728, 12702, 12829, 15729,
			18002, 18003, 10519, 10484, 10631
		};
		for (UINT32 i = 0u; i < 25u; ++i)
		{
			out.iDoorGridno[i] = kDefaultDoorGridnos[i];
		}
	}

	void InitDefaultSlotRules(SlotRule* pRules, UINT32 uiCount) noexcept
	{
		if (pRules == nullptr)
		{
			return;
		}
		for (UINT32 i = 0u; i < uiCount; ++i)
		{
			pRules[i].iItemA = -1;
			pRules[i].usEdtQuoteA = 0u;
			pRules[i].iSlotA = -1;
			pRules[i].iItemB = -1;
			pRules[i].usEdtQuoteB = 0u;
			pRules[i].iSlotB = -1;
		}
	}

	void MergeOptionsFromText(const char* szIniText, Legion2Options& out) noexcept
	{
		if (szIniText == nullptr || szIniText[0] == '\0')
		{
			return;
		}

		// Skip UTF-8 BOM if present.
		const char* p = szIniText;
		if (static_cast<unsigned char>(p[0]) == 0xEFu &&
			static_cast<unsigned char>(p[1]) == 0xBBu &&
			static_cast<unsigned char>(p[2]) == 0xBFu)
		{
			p += 3;
		}

		std::string currentSection;
		while (*p != '\0')
		{
			const char* pLineEnd = p;
			while (*pLineEnd != '\0' && *pLineEnd != '\r' && *pLineEnd != '\n')
			{
				++pLineEnd;
			}

			std::string line(p, static_cast<size_t>(pLineEnd - p));
			// Strip inline ';' comments.
			const size_t semi = line.find(';');
			if (semi != std::string::npos)
			{
				line.resize(semi);
			}
			line = TrimAscii(line);

			if (!line.empty())
			{
				if (line.front() == '[' && line.back() == ']' && line.size() >= 2u)
				{
					currentSection = TrimAscii(line.substr(1u, line.size() - 2u));
				}
				else
				{
					// Lines without '=' (such as malformed comments missing ';') are safely ignored.
					const size_t eq = line.find('=');
					if (eq != std::string::npos)
					{
						const std::string key = TrimAscii(line.substr(0u, eq));
						const std::string val = TrimAscii(line.substr(eq + 1u));
						if (!key.empty())
						{
							ApplyOptionKey(currentSection, key, val, out);
						}
					}
				}
			}

			p = pLineEnd;
			while (*p == '\r' || *p == '\n')
			{
				++p;
			}
		}
	}

	void ParseOptionsFromText(const char* szIniText, Legion2Options& out) noexcept
	{
		InitDefaultOptions(out);
		MergeOptionsFromText(szIniText, out);
	}

#ifndef CAMPAIGN_MOD_STANDALONE_TEST
	BOOLEAN LoadOptionsFromVfs(Legion2Options& out)
	{
		InitDefaultOptions(out);

		const char* const szFile = "Legion2_Options.ini";
		BOOLEAN fLoadedAny = FALSE;

		// Merge Legion2_Options.ini bottom-to-top across all mounted VFS layers (same order as CIniReader),
		// so overlay layers (e.g. Data-Legion2-BigMaps, Data-User) only need to specify keys they override.
		vfs::CProfileStack* pProfs = getVFS()->getProfileStack();
		if (pProfs != nullptr)
		{
			std::stack<vfs::CVirtualProfile*> revOrder;
			for (vfs::CProfileStack::Iterator it = pProfs->begin(); !it.end(); it.next())
			{
				revOrder.push(it.value());
			}
			while (!revOrder.empty())
			{
				vfs::CVirtualProfile* pProf = revOrder.top();
				revOrder.pop();
				if (pProf == nullptr)
				{
					continue;
				}
				vfs::IBaseFile* pBase = pProf->getFile(szFile);
				if (pBase == nullptr || !pBase->implementsReadable())
				{
					continue;
				}
				try
				{
					vfs::COpenReadFile rfile(vfs::tReadableFile::cast(pBase));
					const vfs::size_t uiSize = rfile->getSize();
					if (uiSize == 0u || uiSize > 1024u * 1024u)
					{
						continue;
					}
					std::string buf(uiSize, '\0');
					const vfs::size_t uiBytesRead = rfile->read(reinterpret_cast<vfs::Byte*>(&buf[0]), uiSize);
					if (uiBytesRead > 0u)
					{
						buf.resize(uiBytesRead);
						MergeOptionsFromText(buf.c_str(), out);
						fLoadedAny = TRUE;
					}
				}
				catch (...)
				{
					// Skip unreadable layer and continue merging remaining VFS profiles.
				}
			}
		}

		return fLoadedAny;
	}

	void ApplyEssentialExternalOptions(const Legion2Options& opt)
	{
		// Enforce only campaign-essential overrides; player gameplay/UI preferences remain in Ja2_Options.ini.
		// Never lower ubNumPItems so multi-sheet item mods (e.g. SDO using NUM_P_ITEMS=8) stay intact.
		if (opt.ubNumPItems > gGameExternalOptions.ubNumPItems)
		{
			gGameExternalOptions.ubNumPItems = opt.ubNumPItems;
		}
		gGameExternalOptions.ubDefaultArrivalSectorX = opt.ubDefaultArrivalSectorX;
		gGameExternalOptions.ubDefaultArrivalSectorY = opt.ubDefaultArrivalSectorY;
		gGameExternalOptions.fEnableRecruitableJohnKulba = opt.fRecruitableJohnKulba;
		gGameExternalOptions.gfAllowReinforcements = opt.fAllowReinforcements;
		gGameExternalOptions.fCampaignHistoryWebSite = opt.fCampaignHistory;
		gGameExternalOptions.fStealingDisabled = TRUE;
		gGameExternalOptions.gBriefingRoom = opt.fBriefingRoom;
	}

	void LoadProfileSlotRules(SlotRule* pRules, UINT32 uiCount)
	{
		InitDefaultSlotRules(pRules, uiCount);
		if (pRules == nullptr)
		{
			return;
		}

		const UINT32 uiLimit = (uiCount < NUM_PROFILES) ? uiCount : static_cast<UINT32>(NUM_PROFILES);
		for (UINT32 id = 0u; id < uiLimit; ++id)
		{
			char szFile[MAX_PATH];
			std::snprintf(szFile, sizeof(szFile), "%sProfile\\aim\\prof%03u.ini", TABLEDATA_DIRECTORY, id);
			if (!FileExists(szFile))
			{
				continue;
			}

			CIniReader iniReader(szFile);
			pRules[id].iItemA = ReadIniInt(iniReader, "PROF", "idITEM1", -1);
			pRules[id].usEdtQuoteA = static_cast<UINT16>(ReadIniInt(iniReader, "PROF", "idEDT1", 0));
			pRules[id].iSlotA = ReadIniInt(iniReader, "PROF", "idSLOT1", -1);

			pRules[id].iItemB = ReadIniInt(iniReader, "PROF", "idITEM2", -1);
			pRules[id].usEdtQuoteB = static_cast<UINT16>(ReadIniInt(iniReader, "PROF", "idEDT2", 0));
			pRules[id].iSlotB = ReadIniInt(iniReader, "PROF", "idSLOT2", -1);
		}
	}

	BOOLEAN LoadProfileIni(const char* szFilePath, UINT32 uiProfileId, const char* szSection)
	{
		if (szFilePath == nullptr || szSection == nullptr || uiProfileId >= NUM_PROFILES)
		{
			return FALSE;
		}
		if (!FileExists(const_cast<STR>(szFilePath)))
		{
			return FALSE;
		}

		CIniReader ini(const_cast<STR>(szFilePath));
		MERCPROFILESTRUCT* const pProfile = &gMercProfiles[uiProfileId];

		if (ReadIniBool(ini, szSection, "AimAvailability", FALSE))
		{
			gAimAvailability[uiProfileId].uiIndex = static_cast<UINT8>(uiProfileId);
			gAimAvailability[uiProfileId].ProfilId = static_cast<UINT8>(uiProfileId);
			gAimAvailability[uiProfileId].ubAimArrayID = static_cast<UINT8>(uiProfileId);
		}

		INT32 val = ReadIniInt(ini, szSection, "AimBio", -1);
		if (val >= 0) gAimAvailability[uiProfileId].AimBio = val;

		val = ReadIniInt(ini, szSection, "ProfilType", -1);
		if (val >= 1 && val <= 6)
		{
			tempProfiles[uiProfileId].Type = static_cast<UINT8>(val);
		}

		val = ReadIniInt(ini, szSection, "CivilianGroup", -1);
		if (val >= 0 && val < NUM_CIV_GROUPS)
		{
			pProfile->ubCivilianGroup = static_cast<UINT8>(val);
		}
		else
		{
			pProfile->ubCivilianGroup = NON_CIV_GROUP;
		}

		if (ReadIniBool(ini, szSection, "GEN2", FALSE))
		{
			ApplyGen2Stats(pProfile, ReadIniInt(ini, szSection, "GEN2_ExpLevel", 1));
		}

		// Core attributes
		val = ReadIniInt(ini, szSection, "Life", -1);         if (val >= 0) pProfile->bLife = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "LifeMax", -1);      if (val >= 0) pProfile->bLifeMax = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Agility", -1);      if (val >= 0) pProfile->bAgility = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Leadership", -1);   if (val >= 0) pProfile->bLeadership = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Dexterity", -1);    if (val >= 0) pProfile->bDexterity = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Strength", -1);     if (val >= 0) pProfile->bStrength = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Wisdom", -1);       if (val >= 0) pProfile->bWisdom = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "ExpLevel", -1);     if (val >= 0) pProfile->bExpLevel = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Marksmanship", -1); if (val >= 0) pProfile->bMarksmanship = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Medical", -1);
		if (val < 0) val = ReadIniInt(ini, szSection, "Mediacal", -1); // handle typo in Legion 2 prof*.ini
		if (val >= 0) pProfile->bMedical = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Mechanical", -1);   if (val >= 0) pProfile->bMechanical = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Explosive", -1);    if (val >= 0) pProfile->bExplosive = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Scientific", -1);   if (val >= 0) pProfile->bScientific = static_cast<INT8>(val);

		val = ReadIniInt(ini, szSection, "SkillTrait1", -1);  if (val >= 0) pProfile->bSkillTraits[0] = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "SkillTrait2", -1);  if (val >= 0) pProfile->bSkillTraits[1] = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Sex", -1);          if (val >= 0 && val <= 1) pProfile->bSex = static_cast<INT8>(val);

		val = ReadIniInt(ini, szSection, "BodyType", -1);
		const INT32 iMappedBody = MapLegion2BodyType(val);
		if (iMappedBody >= 0 && iMappedBody < TOTALBODYTYPES)
		{
			pProfile->ubBodyType = static_cast<UINT8>(iMappedBody);
		}

		// Appearance palettes
		static const char* const kHairPalettes[5] = { "BROWNHEAD", "BLACKHEAD", "WHITEHEAD", "BLONDEHEAD", "REDHEAD" };
		static const char* const kVestPalettes[11] = {
			"WHITEVEST", "BLACKSHIRT", "PURPLESHIRT", "BLUEVEST", "BROWNVEST",
			"JEANVEST", "REDVEST", "GYELLOWSHIRT", "GREENVEST", "greyVEST", "YELLOWVEST"
		};
		static const char* const kPantsPalettes[4] = { "TANPANTS", "BEIGEPANTS", "GREENPANTS", "JEANPANTS" };
		static const char* const kSkinPalettes[4] = { "PINKSKIN", "TANSKIN", "DARKSKIN", "BLACKSKIN" };

		val = ReadIniInt(ini, szSection, "Head", -1);
		if (val < 0) val = ReadIniInt(ini, szSection, "HEAD", -1);
		if (val >= 0 && val < 5) SET_PALETTEREP_ID(pProfile->HAIR, kHairPalettes[val]);

		val = ReadIniInt(ini, szSection, "VEST", -1);
		if (val >= 0 && val < 11) SET_PALETTEREP_ID(pProfile->VEST, kVestPalettes[val]);

		val = ReadIniInt(ini, szSection, "PANTS", -1);
		if (val >= 0 && val < 4) SET_PALETTEREP_ID(pProfile->PANTS, kPantsPalettes[val]);

		val = ReadIniInt(ini, szSection, "SKIN", -1);
		if (val >= 0 && val < 4) SET_PALETTEREP_ID(pProfile->SKIN, kSkinPalettes[val]);

		val = ReadIniInt(ini, szSection, "FaceIndex", -1);           if (val >= 0) pProfile->ubFaceIndex = static_cast<UINT8>(val);
		val = ReadIniInt(ini, szSection, "EyesX", -1);               if (val >= 0) pProfile->usEyesX = static_cast<UINT16>(val);
		val = ReadIniInt(ini, szSection, "EyesY", -1);               if (val >= 0) pProfile->usEyesY = static_cast<UINT16>(val);
		val = ReadIniInt(ini, szSection, "MouthX", -1);              if (val >= 0) pProfile->usMouthX = static_cast<UINT16>(val);
		val = ReadIniInt(ini, szSection, "MouthY", -1);              if (val >= 0) pProfile->usMouthY = static_cast<UINT16>(val);
		val = ReadIniInt(ini, szSection, "BlinkFrequency", -1);      if (val >= 0) pProfile->uiBlinkFrequency = static_cast<UINT32>(val);
		val = ReadIniInt(ini, szSection, "ExpressionFrequency", -1); if (val >= 0) pProfile->uiExpressionFrequency = static_cast<UINT32>(val);
		val = ReadIniInt(ini, szSection, "PersonalityTrait", -1);    if (val >= 0) pProfile->bDisability = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Attitude", -1);            if (val >= 0) pProfile->bAttitude = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Sexist", -1);              if (val >= 0) pProfile->bSexist = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Evolution", -1);           if (val >= 0) pProfile->bEvolution = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "BaseMorale", -1);          if (val >= 0) pProfile->bBaseMorale = static_cast<INT8>(val);

		val = ReadIniInt(ini, szSection, "MedicalDeposit", -1);
		if (val >= 0)
		{
			pProfile->bMedicalDeposit = static_cast<INT8>(val);
			if (val > 0)
			{
				pProfile->sMedicalDepositAmount = CalcMedicalDeposit(pProfile);
			}
			else
			{
				pProfile->sMedicalDepositAmount = 0;
			}
		}

		val = ReadIniInt(ini, szSection, "Salary", -1);          if (val >= 0) pProfile->sSalary = static_cast<INT16>(val);
		val = ReadIniInt(ini, szSection, "WeeklySalary", -1);    if (val >= 0) pProfile->uiWeeklySalary = static_cast<UINT32>(val);
		val = ReadIniInt(ini, szSection, "Bi-WeeklySalary", -1); if (val >= 0) pProfile->uiBiWeeklySalary = static_cast<UINT32>(val);
		val = ReadIniInt(ini, szSection, "NeedForSleep", -1);    if (val >= 0) pProfile->ubNeedForSleep = static_cast<UINT8>(val);
		val = ReadIniInt(ini, szSection, "DeathRate", -1);       if (val >= 0) pProfile->bDeathRate = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Friendly", -1);        if (val >= 0) pProfile->bFriendlyOrDirectDefaultResponseUsedRecently = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Recruit", -1);         if (val >= 0) pProfile->bRecruitDefaultResponseUsedRecently = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Threaten", -1);        if (val >= 0) pProfile->bThreatenDefaultResponseUsedRecently = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "MISC_FLAG1", -1);      if (val >= 0 && val <= 7) pProfile->ubMiscFlags = static_cast<UINT8>(1u << val);
		val = ReadIniInt(ini, szSection, "MISC_FLAG2", -1);      if (val >= 0 && val <= 6) pProfile->ubMiscFlags2 = static_cast<UINT8>(1u << val);
		val = ReadIniInt(ini, szSection, "MISC_FLAG3", -1);      if (val >= 0 && val <= 7) pProfile->ubMiscFlags3 = static_cast<UINT32>(1u << val);

		// Inventory slots
		ApplyProfileSlotItem(pProfile, HELMETPOS, ini, szSection, "HELMET");
		ApplyProfileSlotItem(pProfile, VESTPOS, ini, szSection, "VEST2");
		ApplyProfileSlotItem(pProfile, LEGPOS, ini, szSection, "LEG");
		ApplyProfileSlotItem(pProfile, HEAD1POS, ini, szSection, "HEAD1");
		ApplyProfileSlotItem(pProfile, HEAD2POS, ini, szSection, "HEAD2");
		ApplyProfileSlotItem(pProfile, HANDPOS, ini, szSection, "HAND");
		ApplyProfileSlotItem(pProfile, SECONDHANDPOS, ini, szSection, "SECOND_HAND");
		ApplyProfileSlotItem(pProfile, BIGPOCK1POS, ini, szSection, "BIGPOCK1");
		ApplyProfileSlotItem(pProfile, BIGPOCK2POS, ini, szSection, "BIGPOCK2");
		ApplyProfileSlotItem(pProfile, BIGPOCK3POS, ini, szSection, "BIGPOCK3");
		ApplyProfileSlotItem(pProfile, BIGPOCK4POS, ini, szSection, "BIGPOCK4");
		ApplyProfileSlotItem(pProfile, SMALLPOCK1POS, ini, szSection, "SMALLPOCK1");
		ApplyProfileSlotItem(pProfile, SMALLPOCK2POS, ini, szSection, "SMALLPOCK2");
		ApplyProfileSlotItem(pProfile, SMALLPOCK3POS, ini, szSection, "SMALLPOCK3");
		ApplyProfileSlotItem(pProfile, SMALLPOCK4POS, ini, szSection, "SMALLPOCK4");
		ApplyProfileSlotItem(pProfile, SMALLPOCK5POS, ini, szSection, "SMALLPOCK5");
		ApplyProfileSlotItem(pProfile, SMALLPOCK6POS, ini, szSection, "SMALLPOCK6");
		ApplyProfileSlotItem(pProfile, SMALLPOCK7POS, ini, szSection, "SMALLPOCK7");
		ApplyProfileSlotItem(pProfile, SMALLPOCK8POS, ini, szSection, "SMALLPOCK8");

		// Sector placement (fixed or 1-of-N random via RANDOM_SECTOR / RANDOM_SECTOR_VAL)
		const BOOLEAN fRandSector = ReadIniBool(ini, szSection, "RANDOM_SECTOR", FALSE) ||
			ReadIniBool(ini, szSection, "Sector_Random", FALSE);
		if (!fRandSector)
		{
			val = ReadIniInt(ini, szSection, "SectorX", 0);
			if (val > 0 && val <= 16) pProfile->sSectorX = static_cast<INT16>(val);
			val = ReadIniInt(ini, szSection, "SectorY", 0);
			if (val > 0 && val <= 16) pProfile->sSectorY = static_cast<INT16>(val);
			val = ReadIniInt(ini, szSection, "SectorZ", -1);
			if (val >= 0 && val <= 3) pProfile->bSectorZ = static_cast<INT8>(val);
			val = ReadIniInt(ini, szSection, "Sector_Grido", -1);
			if (val >= 0)
			{
				pProfile->sGridNo = val;
				pProfile->fUseProfileInsertionInfo = TRUE;
				pProfile->ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
				pProfile->usStrategicInsertionData = val;
			}
		}
		else
		{
			INT32 iRandCount = ReadIniInt(ini, szSection, "RANDOM_SECTOR_VAL", 4);
			if (iRandCount < 1) iRandCount = 1;
			const UINT32 pick = Random(static_cast<UINT32>(iRandCount)) + 1u;
			char kX[32], kY[32], kZ[32], kG[32];
			std::snprintf(kX, sizeof(kX), "SectorX_Random%u", pick);
			std::snprintf(kY, sizeof(kY), "SectorY_Random%u", pick);
			std::snprintf(kZ, sizeof(kZ), "SectorZ_Random%u", pick);
			std::snprintf(kG, sizeof(kG), "Sector_Grido%u", pick);

			val = ReadIniInt(ini, szSection, kX, 0);
			if (val > 0 && val <= 16) pProfile->sSectorX = static_cast<INT16>(val);
			val = ReadIniInt(ini, szSection, kY, 0);
			if (val > 0 && val <= 16) pProfile->sSectorY = static_cast<INT16>(val);
			val = ReadIniInt(ini, szSection, kZ, -1);
			if (val >= 0 && val <= 3) pProfile->bSectorZ = static_cast<INT8>(val);
			val = ReadIniInt(ini, szSection, kG, -1);
			if (val >= 0)
			{
				pProfile->sGridNo = val;
				pProfile->fUseProfileInsertionInfo = TRUE;
				pProfile->ubStrategicInsertionCode = INSERTION_CODE_GRIDNO;
				pProfile->usStrategicInsertionData = val;
			}
		}

		// Relationships
		val = ReadIniInt(ini, szSection, "HatedTime1", -1);      if (val >= 0) pProfile->bHatedTime[0] = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "HatedTime2", -1);      if (val >= 0) pProfile->bHatedTime[1] = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "LearnToHateTime", -1); if (val >= 0) pProfile->bLearnToHateTime = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "LearnToLikeTime", -1); if (val >= 0) pProfile->bLearnToLikeTime = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Buddy1", -1);          if (val >= 0) pProfile->bBuddy[0] = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Buddy2", -1);          if (val >= 0) pProfile->bBuddy[1] = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Hated1", -1);          if (val >= 0) pProfile->bHated[0] = static_cast<INT8>(val);
		val = ReadIniInt(ini, szSection, "Hated2", -1);          if (val >= 0) pProfile->bHated[1] = static_cast<INT8>(val);

		return TRUE;
	}
#endif
}
