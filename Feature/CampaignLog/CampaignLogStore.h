#ifndef __CAMPAIGN_LOG_STORE_H
#define __CAMPAIGN_LOG_STORE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace CampaignLogData
{
	// Wire format version for SAVE_SECTION_CAMPAIGN_LOG (0x00000004).
	constexpr uint32_t SECTION_VERSION = 1;

	// Hard ceiling on serialized section payload (1 MB).
	constexpr uint32_t MAX_SECTION_BYTES = 1024u * 1024u;

	// Max stored events in the in-memory ring buffer (60,000 * 16 B = 960 KB,
	// leaving ~88 KB headroom under the 1 MB hard cap for header & snapshots).
	constexpr uint32_t MAX_EVENTS = 60000u;

	// Max distinct environment snapshots retained per campaign.
	constexpr uint16_t MAX_ENV_SNAPSHOTS = 64u;

	// Max byte length per UTF-8 string field inside an environment snapshot.
	constexpr uint16_t MAX_ENV_STRING_BYTES = 512u;

	// Sentinel values for EventRecord fields.
	constexpr uint8_t  SECTOR_NONE = 0xFFu;
	constexpr int8_t   SECTOR_Z_NONE = -1;
	constexpr uint16_t ARG_NONE = 0xFFFFu;

	// Permanent numeric event IDs persisted in savegames. Never renumber.
	enum EventType : uint8_t
	{
		EVT_NONE            = 0,
		EVT_CAMPAIGN_START  = 1,  // arg1 = modId
		EVT_ENV_CHANGED     = 2,  // arg1 = oldSnapIdx, arg2 = newSnapIdx, arg3 = diffMask
		EVT_FACT_CHANGED    = 3,  // arg1 = factId, arg2 = newVal (0/1), arg3 = source (0=C++, 1=Lua)
		EVT_QUEST_CHANGED   = 4,  // arg1 = questId, arg2 = oldState, arg3 = newState, arg4 = source (0=Start, 1=End, 2=LuaSet)
		EVT_NPC_CONVERSE    = 5,  // arg1 = npcProfile, arg2 = mercProfile, arg3 = approach, arg4 = matchedRecord (0xFFFF=default/none)
		EVT_NPC_TRIGGER     = 6,  // arg1 = npcProfile, arg2 = record, arg3 = approach (0xFFFF=none), arg4 = flags (bit0=Imm, bit1=Dialogue, bit2=LoadErr)
		EVT_NPC_ACTION      = 7,  // arg1 = npcProfile, arg2 = actionCode, arg3 = quoteNum
		EVT_NPC_ITEM_GIVEN  = 8,  // arg1 = npcProfile, arg2 = itemId, arg3 = invPos
		EVT_NPC_RECRUITED   = 9,  // arg1 = profileId
		EVT_NPC_DIED        = 10, // arg1 = profileId, arg2 = team, arg3 = attackerProfile (0xFF=none)
		EVT_SECTOR_ENTER    = 11, // arg1 = visitedBefore (0/1), arg2 = numEnemies
		EVT_BOXING_STATE    = 12, // arg1 = newState, arg2 = matchesWon, arg3 = lastWonByPlayer
		EVT_STRATEGIC_EVENT = 13, // arg1 = callbackId, arg2 = paramLo16, arg3 = paramHi16, arg4 = handledByMod (0/1)
		EVT_CUSTOM_MOD      = 14, // arg1 = customCode, arg2..arg4 = user args
	};

	// Bitmask values for EVT_ENV_CHANGED arg3.
	enum EnvDiffFlags : uint16_t
	{
		ENV_DIFF_NONE         = 0x0000u,
		ENV_DIFF_VFS_INI      = 0x0001u,
		ENV_DIFF_VFS_PROFILES = 0x0002u,
		ENV_DIFF_BUILD_INFO   = 0x0004u,
		ENV_DIFF_LANGUAGE     = 0x0008u,
		ENV_DIFF_CAMPAIGN_MOD = 0x0010u,
	};

	// Bitmask values for EVT_NPC_TRIGGER arg4.
	enum NpcTriggerFlags : uint16_t
	{
		NPC_TRIG_NONE          = 0x0000u,
		NPC_TRIG_IMMEDIATE     = 0x0001u,
		NPC_TRIG_FROM_DIALOGUE = 0x0002u,
		NPC_TRIG_LOAD_ERROR    = 0x0004u,
	};

	// Fixed-size 16-byte binary event record (serialized little-endian field-by-field).
	struct EventRecord
	{
		uint32_t uiWorldTimeMin;
		uint8_t  ubType;
		uint8_t  ubSector;
		int8_t   bSectorZ;
		uint8_t  ubRepeatCount;
		uint16_t usArg1;
		uint16_t usArg2;
		uint16_t usArg3;
		uint16_t usArg4;
	};
	static_assert(sizeof(EventRecord) == 16, "EventRecord must be exactly 16 bytes");

	struct EnvSnapshot
	{
		uint32_t    uiFirstSeenWorldMin;
		uint16_t    usCampaignModId;
		std::string vfsConfigIni;
		std::string vfsProfiles;
		std::string buildInfo;
		std::string language;

		EnvSnapshot()
			: uiFirstSeenWorldMin(0)
			, usCampaignModId(0)
		{
		}
	};

	uint16_t ComputeEnvDiffMask(const EnvSnapshot& a, const EnvSnapshot& b);

	// Pure C++14 in-memory store + bounded ring buffer + little-endian v1 codec.
	class CampaignLogStore
	{
	public:
		CampaignLogStore();

		void Reset();

		// Record environment snapshot; appends only if empty or different from the
		// latest stored snapshot (up to MAX_ENV_SNAPSHOTS). When emitChangeEvent is
		// true and a prior snapshot exists, pushes EVT_ENV_CHANGED on diff.
		// Returns the diff mask (0 if initial or unchanged).
		uint16_t RecordEnvSnapshot(const EnvSnapshot& snap,
		                           uint32_t uiWorldTimeMin,
		                           uint8_t ubSector,
		                           int8_t bSectorZ,
		                           bool fEmitChangeEvent);

		// Append an event record (consecutive identical events collapse up to 255).
		void PushEvent(const EventRecord& rec);

		// Serialize to v1 little-endian wire format, strictly <= MAX_SECTION_BYTES.
		bool Serialize(std::vector<uint8_t>& outBytes) const;

		// Deserialize from v1 (or newer) wire format. Replaces current state on success.
		// Returns false without corrupting state if malformed/truncated.
		bool Deserialize(const uint8_t* pData, size_t uiSize, uint32_t uiSectionVersion = SECTION_VERSION);

		uint32_t GetTotalEvents() const noexcept { return m_uiTotalEvents; }
		uint32_t GetDroppedEvents() const noexcept { return m_uiDroppedEvents; }
		uint32_t GetEventCount() const noexcept { return static_cast<uint32_t>(m_events.size()); }
		const std::vector<EnvSnapshot>& GetEnvSnapshots() const noexcept { return m_envSnapshots; }

		// Access events in chronological order (0 = oldest, GetEventCount()-1 = newest).
		const EventRecord& GetEventAt(uint32_t uiIndex) const;

	private:
		EventRecord& MutableBack();
		const EventRecord& ConstAt(uint32_t uiIndex) const;

		std::vector<EnvSnapshot> m_envSnapshots;
		std::vector<EventRecord> m_events;
		uint32_t                 m_uiHead;          // ring start index when m_events.size() == MAX_EVENTS
		uint32_t                 m_uiTotalEvents;
		uint32_t                 m_uiDroppedEvents;
	};
}

#endif
