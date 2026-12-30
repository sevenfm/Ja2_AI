#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "Feature/CampaignLog/CampaignLog.h"
#include "Feature/CampaignLog/CampaignLogStore.h"
#include "Feature/CampaignMod/CampaignMod.h"
#include "Feature/SaveSections/SaveSections.h"
#include "Feature/SaveSections/SaveSectionTypes.h"

#include "Campaign Types.h"
#include "FileMan.h"
#include "Game Clock.h"
#include "GameVersion.h"
#include "Items.h"
#include "Language Defines.h"
#include "Message.h"
#include "Quests.h"
#include "sgp.h"
#include "Soldier Profile.h"
#include "strategicmap.h"
#include "Font Control.h"

#include <vfs/Core/vfs.h>
#include <vfs/Core/vfs_profile.h>

extern STR szFact[];
extern STR szQuest[];
extern STR8 ApproachStr8[];

namespace
{
	CampaignLogData::CampaignLogStore gStore;

	const char* GetBuildLanguageCode() noexcept
	{
#if defined(RUSSIAN)
		return "RU";
#elif defined(GERMAN)
		return "DE";
#elif defined(POLISH)
		return "PL";
#elif defined(FRENCH)
		return "FR";
#elif defined(ITALIAN)
		return "IT";
#elif defined(DUTCH)
		return "NL";
#elif defined(CHINESE)
		return "CN";
#elif defined(ENGLISH)
		return "EN";
#else
		return "UNKNOWN";
#endif
	}

	uint8_t PackSector(INT16 sX, INT16 sY) noexcept
	{
		if (sX >= 1 && sX <= 16 && sY >= 1 && sY <= 16)
		{
			return static_cast<uint8_t>(SECTOR(sX, sY));
		}
		return CampaignLogData::SECTOR_NONE;
	}

	uint8_t GetCurrentPackedSector() noexcept
	{
		return PackSector(gWorldSectorX, gWorldSectorY);
	}

	int8_t GetCurrentSectorZ() noexcept
	{
		if (gWorldSectorX >= 1 && gWorldSectorX <= 16 && gWorldSectorY >= 1 && gWorldSectorY <= 16)
		{
			return static_cast<int8_t>(gbWorldSectorZ);
		}
		return CampaignLogData::SECTOR_Z_NONE;
	}

	std::string BuildVfsProfileStackString()
	{
		std::string result;
		vfs::CVirtualFileSystem* pVfs = getVFS();
		if (pVfs == nullptr)
			return result;

		vfs::CProfileStack* pStack = pVfs->getProfileStack();
		if (pStack == nullptr)
			return result;

		for (vfs::CProfileStack::Iterator it = pStack->begin(); !it.end(); it.next())
		{
			vfs::CVirtualProfile* pProf = it.value();
			if (pProf == nullptr)
				continue;

			if (!result.empty())
				result += " | ";

			result += pProf->cName.utf8();
			const std::string root = vfs::String::as_utf8(pProf->cRoot.c_str());
			if (!root.empty())
			{
				result += "(";
				result += root;
				result += ")";
			}
		}
		return result;
	}

	CampaignLogData::EnvSnapshot CaptureCurrentEnvSnapshot()
	{
		CampaignLogData::EnvSnapshot snap;
		snap.uiFirstSeenWorldMin = GetWorldTotalMin();
		snap.usCampaignModId = static_cast<uint16_t>(CampaignMod::GetActiveModId());

		CHAR8 szIniList[512] = {};
		GetVFSConfigIniList(szIniList, static_cast<UINT32>(sizeof(szIniList)));
		snap.vfsConfigIni = szIniList;

		snap.vfsProfiles = BuildVfsProfileStackString();
		snap.buildInfo = czBuildInfo;
		snap.language = GetBuildLanguageCode();
		return snap;
	}

	CampaignLogData::EventRecord MakeStampedEvent(uint8_t ubType, uint16_t a1, uint16_t a2, uint16_t a3, uint16_t a4)
	{
		CampaignLogData::EventRecord ev = {};
		ev.uiWorldTimeMin = GetWorldTotalMin();
		ev.ubType = ubType;
		ev.ubSector = GetCurrentPackedSector();
		ev.bSectorZ = GetCurrentSectorZ();
		ev.ubRepeatCount = 1;
		ev.usArg1 = a1;
		ev.usArg2 = a2;
		ev.usArg3 = a3;
		ev.usArg4 = a4;
		return ev;
	}

	void FormatSector(uint8_t ubSector, int8_t bZ, char* szOut, size_t uiOutSize)
	{
		if (ubSector == CampaignLogData::SECTOR_NONE)
		{
			std::snprintf(szOut, uiOutSize, "--");
			return;
		}
		const int x = SECTORX(ubSector);
		const int y = SECTORY(ubSector);
		if (x >= 1 && x <= 16 && y >= 1 && y <= 16)
		{
			std::snprintf(szOut, uiOutSize, "%c%d-%d", 'A' + (y - 1), x, static_cast<int>(bZ));
		}
		else
		{
			std::snprintf(szOut, uiOutSize, "S%u:%d", static_cast<unsigned>(ubSector), static_cast<int>(bZ));
		}
	}

	std::string WideToUtf8Safe(const CHAR16* pWide)
	{
		if (pWide == nullptr || pWide[0] == L'\0')
			return std::string();
		return vfs::String::as_utf8(pWide);
	}

	std::string FormatProfileName(uint16_t usProfile)
	{
		if (usProfile < NUM_PROFILES)
		{
			const std::string nick = WideToUtf8Safe(gMercProfiles[usProfile].zNickname);
			if (!nick.empty())
				return nick + "<" + std::to_string(usProfile) + ">";
		}
		return "<" + std::to_string(usProfile) + ">";
	}

	std::string FormatFactName(uint16_t usFact)
	{
		if (usFact <= FACT_WALDO_MET)
			return std::string(szFact[usFact]) + "(" + std::to_string(usFact) + ")";
		if (usFact == FACT_GLOBAL_OFFENSIVE_1_ORDERED)
			return "FACT_GLOBAL_OFFENSIVE_1_ORDERED(" + std::to_string(usFact) + ")";
		if (usFact == FACT_GLOBAL_OFFENSIVE_2_ORDERED)
			return "FACT_GLOBAL_OFFENSIVE_2_ORDERED(" + std::to_string(usFact) + ")";
		if (usFact == FACT_CONVO_MANUEL)
			return "FACT_CONVO_MANUEL(" + std::to_string(usFact) + ")";
		return "FACT_" + std::to_string(usFact);
	}

	std::string FormatQuestName(uint16_t usQuest)
	{
		if (usQuest <= QUEST_KILL_DEIDRANNA)
			return std::string(szQuest[usQuest]) + "(" + std::to_string(usQuest) + ")";
		return "QUEST_" + std::to_string(usQuest);
	}

	const char* FormatQuestState(uint16_t usState) noexcept
	{
		switch (usState)
		{
		case QUESTNOTSTARTED: return "NOTSTARTED";
		case QUESTINPROGRESS: return "INPROGRESS";
		case QUESTDONE:       return "DONE";
		default:              return "?";
		}
	}

	std::string FormatApproachName(uint16_t usApproach)
	{
		// ApproachStr8 has 31 entries (0..30).
		if (usApproach <= 30u)
			return std::string(ApproachStr8[usApproach]) + "(" + std::to_string(usApproach) + ")";
		if (usApproach == CampaignLogData::ARG_NONE)
			return "NONE";
		return "APPROACH_" + std::to_string(usApproach);
	}

	std::string FormatItemName(uint16_t usItem)
	{
		if (usItem < gMAXITEMS_READ)
		{
			const std::string name = WideToUtf8Safe(Item[usItem].szItemName);
			if (!name.empty())
				return name + "(" + std::to_string(usItem) + ")";
		}
		return "ITEM_" + std::to_string(usItem);
	}

	const char* FormatModId(uint16_t usModId) noexcept
	{
		switch (usModId)
		{
		case CampaignMod::MOD_ID_VANILLA:            return "Vanilla";
		case CampaignMod::MOD_ID_LEGION2:            return "Legion2";
		case CampaignMod::MOD_ID_VENGEANCE_RELOADED: return "VengeanceReloaded";
		case CampaignMod::MOD_ID_RENEGADE_REPUBLIC:  return "RenegadeRepublic";
		default:                                     return "UnknownMod";
		}
	}

	std::string FormatDiffMask(uint16_t mask)
	{
		std::string s;
		auto add = [&](uint16_t bit, const char* name)
		{
			if ((mask & bit) != 0)
			{
				if (!s.empty()) s += "|";
				s += name;
			}
		};
		add(CampaignLogData::ENV_DIFF_VFS_INI, "VFS_INI");
		add(CampaignLogData::ENV_DIFF_VFS_PROFILES, "VFS_PROFILES");
		add(CampaignLogData::ENV_DIFF_BUILD_INFO, "BUILD");
		add(CampaignLogData::ENV_DIFF_LANGUAGE, "LANG");
		add(CampaignLogData::ENV_DIFF_CAMPAIGN_MOD, "MOD");
		return s.empty() ? "NONE" : s;
	}

	void FormatWorldTime(uint32_t uiWorldMin, char* szOut, size_t uiOutSize)
	{
		const uint32_t day = (uiWorldMin / (24u * 60u)) + 1u;
		const uint32_t rem = uiWorldMin % (24u * 60u);
		const uint32_t hour = rem / 60u;
		const uint32_t minute = rem % 60u;
		std::snprintf(szOut, uiOutSize, "D%03u %02u:%02u", day, hour, minute);
	}

	void FormatEventLine(const CampaignLogData::EventRecord& ev, char* szOut, size_t uiOutSize)
	{
		char szTime[32] = {};
		char szSec[16] = {};
		FormatWorldTime(ev.uiWorldTimeMin, szTime, sizeof(szTime));
		FormatSector(ev.ubSector, ev.bSectorZ, szSec, sizeof(szSec));

		char szBody[512] = {};
		switch (ev.ubType)
		{
		case CampaignLogData::EVT_CAMPAIGN_START:
			std::snprintf(szBody, sizeof(szBody), "CAMPAIGN_START mod=%s(%u)", FormatModId(ev.usArg1), static_cast<unsigned>(ev.usArg1));
			break;
		case CampaignLogData::EVT_ENV_CHANGED:
			std::snprintf(szBody, sizeof(szBody), "ENV_CHANGED snap %u -> %u diff=[%s]",
			              static_cast<unsigned>(ev.usArg1), static_cast<unsigned>(ev.usArg2), FormatDiffMask(ev.usArg3).c_str());
			break;
		case CampaignLogData::EVT_FACT_CHANGED:
			std::snprintf(szBody, sizeof(szBody), "FACT %s = %s%s",
			              FormatFactName(ev.usArg1).c_str(),
			              ev.usArg2 ? "TRUE" : "FALSE",
			              ev.usArg3 ? " [Lua]" : "");
			break;
		case CampaignLogData::EVT_QUEST_CHANGED:
		{
			const char* src = (ev.usArg4 == 0) ? "Start" : ((ev.usArg4 == 1) ? "End" : "LuaSet");
			std::snprintf(szBody, sizeof(szBody), "QUEST %s: %s -> %s [%s]",
			              FormatQuestName(ev.usArg1).c_str(),
			              FormatQuestState(ev.usArg2),
			              FormatQuestState(ev.usArg3),
			              src);
			break;
		}
		case CampaignLogData::EVT_NPC_CONVERSE:
		{
			char szRec[32] = {};
			if (ev.usArg4 == CampaignLogData::ARG_NONE)
				std::snprintf(szRec, sizeof(szRec), "default/none");
			else
				std::snprintf(szRec, sizeof(szRec), "rec=%u", static_cast<unsigned>(ev.usArg4));
			std::snprintf(szBody, sizeof(szBody), "NPC_CONVERSE merc=%s -> npc=%s approach=%s %s",
			              FormatProfileName(ev.usArg2).c_str(),
			              FormatProfileName(ev.usArg1).c_str(),
			              FormatApproachName(ev.usArg3).c_str(),
			              szRec);
			break;
		}
		case CampaignLogData::EVT_NPC_TRIGGER:
			std::snprintf(szBody, sizeof(szBody), "NPC_TRIGGER npc=%s rec=%u approach=%s flags=0x%X",
			              FormatProfileName(ev.usArg1).c_str(),
			              static_cast<unsigned>(ev.usArg2),
			              FormatApproachName(ev.usArg3).c_str(),
			              static_cast<unsigned>(ev.usArg4));
			break;
		case CampaignLogData::EVT_NPC_ACTION:
			std::snprintf(szBody, sizeof(szBody), "NPC_ACTION npc=%s action=%u quote=%u",
			              FormatProfileName(ev.usArg1).c_str(),
			              static_cast<unsigned>(ev.usArg2),
			              static_cast<unsigned>(ev.usArg3));
			break;
		case CampaignLogData::EVT_NPC_ITEM_GIVEN:
			std::snprintf(szBody, sizeof(szBody), "NPC_ITEM_GIVEN npc=%s item=%s invPos=%d",
			              FormatProfileName(ev.usArg1).c_str(),
			              FormatItemName(ev.usArg2).c_str(),
			              static_cast<int>(static_cast<int16_t>(ev.usArg3)));
			break;
		case CampaignLogData::EVT_NPC_RECRUITED:
			std::snprintf(szBody, sizeof(szBody), "NPC_RECRUITED %s", FormatProfileName(ev.usArg1).c_str());
			break;
		case CampaignLogData::EVT_NPC_DIED:
			std::snprintf(szBody, sizeof(szBody), "NPC_DIED %s team=%d killer=%s",
			              FormatProfileName(ev.usArg1).c_str(),
			              static_cast<int>(static_cast<int16_t>(ev.usArg2)),
			              (ev.usArg3 == 0xFFu || ev.usArg3 == CampaignLogData::ARG_NONE) ? "none" : FormatProfileName(ev.usArg3).c_str());
			break;
		case CampaignLogData::EVT_SECTOR_ENTER:
			std::snprintf(szBody, sizeof(szBody), "SECTOR_ENTER visited=%u enemies=%u",
			              static_cast<unsigned>(ev.usArg1), static_cast<unsigned>(ev.usArg2));
			break;
		case CampaignLogData::EVT_BOXING_STATE:
			std::snprintf(szBody, sizeof(szBody), "BOXING_STATE state=%d matchesWon=%u lastWonByPlayer=%u",
			              static_cast<int>(static_cast<int16_t>(ev.usArg1)),
			              static_cast<unsigned>(ev.usArg2),
			              static_cast<unsigned>(ev.usArg3));
			break;
		case CampaignLogData::EVT_STRATEGIC_EVENT:
		{
			const uint32_t param = static_cast<uint32_t>(ev.usArg2) | (static_cast<uint32_t>(ev.usArg3) << 16);
			std::snprintf(szBody, sizeof(szBody), "STRATEGIC_EVENT callback=%u param=%u%s",
			              static_cast<unsigned>(ev.usArg1),
			              static_cast<unsigned>(param),
			              ev.usArg4 ? " [Mod]" : "");
			break;
		}
		case CampaignLogData::EVT_CUSTOM_MOD:
			std::snprintf(szBody, sizeof(szBody), "CUSTOM_MOD code=%u args=(%u, %u, %u)",
			              static_cast<unsigned>(ev.usArg1),
			              static_cast<unsigned>(ev.usArg2),
			              static_cast<unsigned>(ev.usArg3),
			              static_cast<unsigned>(ev.usArg4));
			break;
		default:
			std::snprintf(szBody, sizeof(szBody), "EVENT_%u (%u, %u, %u, %u)",
			              static_cast<unsigned>(ev.ubType),
			              static_cast<unsigned>(ev.usArg1),
			              static_cast<unsigned>(ev.usArg2),
			              static_cast<unsigned>(ev.usArg3),
			              static_cast<unsigned>(ev.usArg4));
			break;
		}

		if (ev.ubRepeatCount > 1)
		{
			std::snprintf(szOut, uiOutSize, "%s [%-6s] %s (x%u)", szTime, szSec, szBody, static_cast<unsigned>(ev.ubRepeatCount));
		}
		else
		{
			std::snprintf(szOut, uiOutSize, "%s [%-6s] %s", szTime, szSec, szBody);
		}
	}
}

namespace CampaignLog
{
	BOOLEAN WriteSaveSection(HWFILE hFile)
	{
		// Ensure at least one environment snapshot exists even for saves migrated from older builds.
		if (gStore.GetEnvSnapshots().empty())
		{
			const CampaignLogData::EnvSnapshot snap = CaptureCurrentEnvSnapshot();
			gStore.RecordEnvSnapshot(snap, snap.uiFirstSeenWorldMin, GetCurrentPackedSector(), GetCurrentSectorZ(), false);
		}

		std::vector<uint8_t> bytes;
		if (!gStore.Serialize(bytes))
			return FALSE;

		SaveSections::SectionWriteContext ctx = {};
		if (!SaveSections::BeginSection(hFile, SaveSectionsData::SAVE_SECTION_CAMPAIGN_LOG, CampaignLogData::SECTION_VERSION, &ctx))
			return FALSE;

		if (!bytes.empty())
		{
			if (!SaveSections::WriteBlob(hFile, bytes.data(), static_cast<UINT32>(bytes.size())))
				return FALSE;
		}

		return SaveSections::EndSection(hFile, &ctx);
	}

	BOOLEAN ReadSaveSection(HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize)
	{
		if (uiSize == 0 || uiSize > CampaignLogData::MAX_SECTION_BYTES)
		{
			return SaveSections::SkipBytes(hFile, uiSize);
		}

		std::vector<uint8_t> buf(uiSize);
		UINT32 uiNumBytesRead = 0;
		if (!FileRead(hFile, buf.data(), uiSize, &uiNumBytesRead) || uiNumBytesRead != uiSize)
			return FALSE;

		// Diagnostic log must never prevent loading a campaign save if corrupt or from an incompatible future format.
		if (!gStore.Deserialize(buf.data(), buf.size(), uiSectionVersion))
		{
			gStore.Reset();
		}
		return TRUE;
	}

	void ResetSaveSection()
	{
		gStore.Reset();
	}

	void OnNewGame()
	{
		gStore.Reset();
		const CampaignLogData::EnvSnapshot snap = CaptureCurrentEnvSnapshot();
		gStore.RecordEnvSnapshot(snap, snap.uiFirstSeenWorldMin, GetCurrentPackedSector(), GetCurrentSectorZ(), false);
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_CAMPAIGN_START,
			static_cast<uint16_t>(CampaignMod::GetActiveModId()),
			0, 0, 0));
	}

	void OnPostLoadSaveGame()
	{
		const CampaignLogData::EnvSnapshot snap = CaptureCurrentEnvSnapshot();
		const bool hadPriorSnapshot = !gStore.GetEnvSnapshots().empty();
		gStore.RecordEnvSnapshot(snap, snap.uiFirstSeenWorldMin, GetCurrentPackedSector(), GetCurrentSectorZ(), hadPriorSnapshot);

#ifdef _DEBUG
		DumpToFile("Logs\\SaveCampaignLog.txt", NULL);
#endif
	}

	void LogFactChanged(UINT16 usFact, BOOLEAN fNewValue, BOOLEAN fFromLua)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_FACT_CHANGED,
			usFact,
			fNewValue ? 1u : 0u,
			fFromLua ? 1u : 0u,
			0));
	}

	void LogQuestChanged(UINT8 ubQuest, UINT8 ubOldState, UINT8 ubNewState, UINT8 ubSource)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_QUEST_CHANGED,
			ubQuest,
			ubOldState,
			ubNewState,
			ubSource));
	}

	void LogNpcConverse(UINT8 ubNPC, UINT8 ubMerc, INT8 bApproach, UINT16 usMatchedRecord)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_NPC_CONVERSE,
			ubNPC,
			ubMerc,
			static_cast<uint16_t>(static_cast<uint8_t>(bApproach)),
			usMatchedRecord));
	}

	void LogNpcTrigger(UINT8 ubTargetNPC, UINT8 ubRecord, UINT16 usApproach, UINT16 usFlags)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_NPC_TRIGGER,
			ubTargetNPC,
			ubRecord,
			usApproach,
			usFlags));
	}

	void LogNpcAction(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_NPC_ACTION,
			ubTargetNPC,
			usActionCode,
			ubQuoteNum,
			0));
	}

	void LogNpcItemGiven(UINT8 ubNPC, UINT16 usItem, INT8 bInvPos)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_NPC_ITEM_GIVEN,
			ubNPC,
			usItem,
			static_cast<uint16_t>(static_cast<int16_t>(bInvPos)),
			0));
	}

	void LogNpcRecruited(UINT8 ubProfileID)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_NPC_RECRUITED,
			ubProfileID,
			0, 0, 0));
	}

	void LogNpcDied(UINT8 ubProfileID, INT8 bTeam, UINT8 ubAttackerProfile)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_NPC_DIED,
			ubProfileID,
			static_cast<uint16_t>(static_cast<int16_t>(bTeam)),
			ubAttackerProfile,
			0));
	}

	void LogSectorEnter(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fVisitedBefore, UINT16 usNumEnemies)
	{
		CampaignLogData::EventRecord ev = {};
		ev.uiWorldTimeMin = GetWorldTotalMin();
		ev.ubType = CampaignLogData::EVT_SECTOR_ENTER;
		ev.ubSector = PackSector(sSectorX, sSectorY);
		ev.bSectorZ = static_cast<int8_t>(bSectorZ);
		ev.ubRepeatCount = 1;
		ev.usArg1 = fVisitedBefore ? 1u : 0u;
		ev.usArg2 = usNumEnemies;
		ev.usArg3 = 0;
		ev.usArg4 = 0;
		gStore.PushEvent(ev);
	}

	void LogBoxingState(INT8 bNewState, UINT8 ubMatchesWon, BOOLEAN fLastWonByPlayer)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_BOXING_STATE,
			static_cast<uint16_t>(static_cast<int16_t>(bNewState)),
			ubMatchesWon,
			fLastWonByPlayer ? 1u : 0u,
			0));
	}

	void LogStrategicEvent(UINT8 ubCallbackID, UINT32 uiParam, BOOLEAN fHandledByMod)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_STRATEGIC_EVENT,
			ubCallbackID,
			static_cast<uint16_t>(uiParam & 0xFFFFu),
			static_cast<uint16_t>((uiParam >> 16) & 0xFFFFu),
			fHandledByMod ? 1u : 0u));
	}

	void LogCustomEvent(UINT16 usCode, UINT16 usArg1, UINT16 usArg2, UINT16 usArg3)
	{
		gStore.PushEvent(MakeStampedEvent(
			CampaignLogData::EVT_CUSTOM_MOD,
			usCode,
			usArg1,
			usArg2,
			usArg3));
	}

	BOOLEAN DumpToFile(const CHAR8* szPath, UINT32* pOutEventCount)
	{
		if (szPath == nullptr || szPath[0] == '\0')
			return FALSE;

		// Ensure Logs directory exists if path starts with "Logs\\" or "Logs/".
		if (std::strncmp(szPath, "Logs\\", 5) == 0 || std::strncmp(szPath, "Logs/", 5) == 0)
		{
			CreateDirectoryA("Logs", nullptr);
		}

		FILE* fp = std::fopen(szPath, "wt");
		if (fp == nullptr)
			return FALSE;

		const std::vector<CampaignLogData::EnvSnapshot>& snaps = gStore.GetEnvSnapshots();
		const uint32_t eventCount = gStore.GetEventCount();
		if (pOutEventCount != nullptr)
			*pOutEventCount = eventCount;

		std::fprintf(fp, "=== JA2_AI Campaign Log ===\n");
		std::fprintf(fp, "Total events: %u | Stored records: %u | Dropped events: %u | Env snapshots: %u\n\n",
		             static_cast<unsigned>(gStore.GetTotalEvents()),
		             static_cast<unsigned>(eventCount),
		             static_cast<unsigned>(gStore.GetDroppedEvents()),
		             static_cast<unsigned>(snaps.size()));

		std::fprintf(fp, "--- Environment Snapshots ---\n");
		for (size_t i = 0; i < snaps.size(); ++i)
		{
			const CampaignLogData::EnvSnapshot& s = snaps[i];
			char szTime[32] = {};
			FormatWorldTime(s.uiFirstSeenWorldMin, szTime, sizeof(szTime));
			std::fprintf(fp, "[#%u] FirstSeen=%s Mod=%s(%u) Lang=%s Build=%s\n",
			             static_cast<unsigned>(i),
			             szTime,
			             FormatModId(s.usCampaignModId),
			             static_cast<unsigned>(s.usCampaignModId),
			             s.language.c_str(),
			             s.buildInfo.c_str());
			std::fprintf(fp, "     VFS_CONFIG_INI = %s\n", s.vfsConfigIni.c_str());
			std::fprintf(fp, "     VFS_PROFILES   = %s\n", s.vfsProfiles.c_str());
		}

		std::fprintf(fp, "\n--- Event Timeline (%u records) ---\n", static_cast<unsigned>(eventCount));
		char szLine[768] = {};
		for (uint32_t i = 0; i < eventCount; ++i)
		{
			FormatEventLine(gStore.GetEventAt(i), szLine, sizeof(szLine));
			std::fprintf(fp, "%s\n", szLine);
		}

		std::fclose(fp);
		return TRUE;
	}

	void HandleDumpHotkey()
	{
		UINT32 uiCount = 0;
		if (DumpToFile("Logs\\SaveCampaignLog.txt", &uiCount))
		{
			ScreenMsg(FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, L"Campaign log dumped to Logs\\SaveCampaignLog.txt (%u records)", uiCount);
		}
		else
		{
			ScreenMsg(FONT_MCOLOR_RED, MSG_INTERFACE, L"Failed to write Logs\\SaveCampaignLog.txt");
		}
	}
}
