#include <algorithm>
#include <cstring>

#include "Feature/CampaignLog/CampaignLogStore.h"

namespace CampaignLogData
{
	namespace
	{
		constexpr uint32_t WIRE_HEADER_SIZE = 24u;
		constexpr uint32_t WIRE_EVENT_SIZE = 16u;

		void AppendU8(std::vector<uint8_t>& buf, uint8_t v)
		{
			buf.push_back(v);
		}

		void AppendU16(std::vector<uint8_t>& buf, uint16_t v)
		{
			buf.push_back(static_cast<uint8_t>(v & 0xFFu));
			buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
		}

		void AppendU32(std::vector<uint8_t>& buf, uint32_t v)
		{
			buf.push_back(static_cast<uint8_t>(v & 0xFFu));
			buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
			buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
			buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
		}

		std::string ClampUtf8String(const std::string& src)
		{
			if (src.size() <= MAX_ENV_STRING_BYTES)
				return src;

			size_t len = MAX_ENV_STRING_BYTES;
			// Avoid cutting a multi-byte UTF-8 sequence mid-character.
			while (len > 0 && (static_cast<uint8_t>(src[len]) & 0xC0u) == 0x80u)
			{
				--len;
			}
			return src.substr(0, len);
		}

		void AppendString(std::vector<uint8_t>& buf, const std::string& s)
		{
			const std::string clamped = ClampUtf8String(s);
			const uint16_t len = static_cast<uint16_t>(clamped.size());
			AppendU16(buf, len);
			if (len > 0)
			{
				const size_t pos = buf.size();
				buf.resize(pos + len);
				std::memcpy(&buf[pos], clamped.data(), len);
			}
		}

		bool ReadU8(const uint8_t* data, size_t size, size_t& pos, uint8_t& out)
		{
			if (pos + 1 > size)
				return false;
			out = data[pos];
			pos += 1;
			return true;
		}

		bool ReadU16(const uint8_t* data, size_t size, size_t& pos, uint16_t& out)
		{
			if (pos + 2 > size)
				return false;
			out = static_cast<uint16_t>(data[pos]) |
			      static_cast<uint16_t>(static_cast<uint16_t>(data[pos + 1]) << 8);
			pos += 2;
			return true;
		}

		bool ReadU32(const uint8_t* data, size_t size, size_t& pos, uint32_t& out)
		{
			if (pos + 4 > size)
				return false;
			out = static_cast<uint32_t>(data[pos]) |
			      (static_cast<uint32_t>(data[pos + 1]) << 8) |
			      (static_cast<uint32_t>(data[pos + 2]) << 16) |
			      (static_cast<uint32_t>(data[pos + 3]) << 24);
			pos += 4;
			return true;
		}

		bool ReadString(const uint8_t* data, size_t size, size_t& pos, std::string& out)
		{
			uint16_t len = 0;
			if (!ReadU16(data, size, pos, len))
				return false;
			if (len > MAX_ENV_STRING_BYTES || pos + len > size)
				return false;
			out.assign(reinterpret_cast<const char*>(data + pos), len);
			pos += len;
			return true;
		}

		bool AreEventsIdenticalForCollapse(const EventRecord& a, const EventRecord& b) noexcept
		{
			return a.ubType == b.ubType &&
			       a.ubSector == b.ubSector &&
			       a.bSectorZ == b.bSectorZ &&
			       a.usArg1 == b.usArg1 &&
			       a.usArg2 == b.usArg2 &&
			       a.usArg3 == b.usArg3 &&
			       a.usArg4 == b.usArg4;
		}

		EnvSnapshot NormalizeSnapshot(const EnvSnapshot& src)
		{
			EnvSnapshot norm;
			norm.uiFirstSeenWorldMin = src.uiFirstSeenWorldMin;
			norm.usCampaignModId = src.usCampaignModId;
			norm.vfsConfigIni = ClampUtf8String(src.vfsConfigIni);
			norm.vfsProfiles = ClampUtf8String(src.vfsProfiles);
			norm.buildInfo = ClampUtf8String(src.buildInfo);
			norm.language = ClampUtf8String(src.language);
			return norm;
		}
	}

	uint16_t ComputeEnvDiffMask(const EnvSnapshot& a, const EnvSnapshot& b)
	{
		uint16_t mask = ENV_DIFF_NONE;
		if (a.vfsConfigIni != b.vfsConfigIni)
			mask |= ENV_DIFF_VFS_INI;
		if (a.vfsProfiles != b.vfsProfiles)
			mask |= ENV_DIFF_VFS_PROFILES;
		if (a.buildInfo != b.buildInfo)
			mask |= ENV_DIFF_BUILD_INFO;
		if (a.language != b.language)
			mask |= ENV_DIFF_LANGUAGE;
		if (a.usCampaignModId != b.usCampaignModId)
			mask |= ENV_DIFF_CAMPAIGN_MOD;
		return mask;
	}

	CampaignLogStore::CampaignLogStore()
		: m_uiHead(0)
		, m_uiTotalEvents(0)
		, m_uiDroppedEvents(0)
	{
	}

	void CampaignLogStore::Reset()
	{
		m_envSnapshots.clear();
		m_events.clear();
		m_uiHead = 0;
		m_uiTotalEvents = 0;
		m_uiDroppedEvents = 0;
	}

	uint16_t CampaignLogStore::RecordEnvSnapshot(const EnvSnapshot& snap,
	                                             uint32_t uiWorldTimeMin,
	                                             uint8_t ubSector,
	                                             int8_t bSectorZ,
	                                             bool fEmitChangeEvent)
	{
		EnvSnapshot norm = NormalizeSnapshot(snap);
		norm.uiFirstSeenWorldMin = uiWorldTimeMin;

		if (m_envSnapshots.empty())
		{
			m_envSnapshots.push_back(norm);
			return ENV_DIFF_NONE;
		}

		const uint16_t oldIdx = static_cast<uint16_t>(m_envSnapshots.size() - 1);
		const uint16_t diffMask = ComputeEnvDiffMask(m_envSnapshots[oldIdx], norm);
		if (diffMask == ENV_DIFF_NONE)
			return ENV_DIFF_NONE;

		uint16_t newIdx;
		if (m_envSnapshots.size() < MAX_ENV_SNAPSHOTS)
		{
			newIdx = static_cast<uint16_t>(m_envSnapshots.size());
			m_envSnapshots.push_back(norm);
		}
		else
		{
			// Preserve index 0 (initial campaign env); overwrite the latest slot when capped.
			m_envSnapshots[MAX_ENV_SNAPSHOTS - 1] = norm;
			newIdx = static_cast<uint16_t>(MAX_ENV_SNAPSHOTS - 1);
		}

		if (fEmitChangeEvent)
		{
			EventRecord ev = {};
			ev.uiWorldTimeMin = uiWorldTimeMin;
			ev.ubType = EVT_ENV_CHANGED;
			ev.ubSector = ubSector;
			ev.bSectorZ = bSectorZ;
			ev.ubRepeatCount = 1;
			ev.usArg1 = oldIdx;
			ev.usArg2 = newIdx;
			ev.usArg3 = diffMask;
			ev.usArg4 = 0;
			PushEvent(ev);
		}

		return diffMask;
	}

	void CampaignLogStore::PushEvent(const EventRecord& rec)
	{
		EventRecord normalized = rec;
		if (normalized.ubRepeatCount == 0)
			normalized.ubRepeatCount = 1;

		++m_uiTotalEvents;

		if (!m_events.empty())
		{
			EventRecord& tail = MutableBack();
			if (AreEventsIdenticalForCollapse(tail, normalized) &&
			    static_cast<uint32_t>(tail.ubRepeatCount) + static_cast<uint32_t>(normalized.ubRepeatCount) <= 255u)
			{
				tail.ubRepeatCount = static_cast<uint8_t>(tail.ubRepeatCount + normalized.ubRepeatCount);
				return;
			}
		}

		if (m_events.size() < MAX_EVENTS)
		{
			m_events.push_back(normalized);
		}
		else
		{
			const EventRecord& evicted = m_events[m_uiHead];
			m_uiDroppedEvents += (evicted.ubRepeatCount > 0) ? evicted.ubRepeatCount : 1u;
			m_events[m_uiHead] = normalized;
			m_uiHead = (m_uiHead + 1u) % MAX_EVENTS;
		}
	}

	const EventRecord& CampaignLogStore::GetEventAt(uint32_t uiIndex) const
	{
		return ConstAt(uiIndex);
	}

	EventRecord& CampaignLogStore::MutableBack()
	{
		if (m_events.size() < MAX_EVENTS || m_uiHead == 0)
		{
			return m_events.back();
		}
		return m_events[m_uiHead - 1u];
	}

	const EventRecord& CampaignLogStore::ConstAt(uint32_t uiIndex) const
	{
		const uint32_t count = static_cast<uint32_t>(m_events.size());
		if (count < MAX_EVENTS || m_uiHead == 0)
		{
			return m_events[uiIndex];
		}
		return m_events[(m_uiHead + uiIndex) % MAX_EVENTS];
	}

	bool CampaignLogStore::Serialize(std::vector<uint8_t>& outBytes) const
	{
		outBytes.clear();

		// Pre-encode snapshots so we know the exact remaining byte budget for events.
		std::vector<uint8_t> snapBuf;
		const uint16_t snapCount = static_cast<uint16_t>((std::min)(m_envSnapshots.size(), static_cast<size_t>(MAX_ENV_SNAPSHOTS)));
		for (uint16_t i = 0; i < snapCount; ++i)
		{
			const EnvSnapshot& s = m_envSnapshots[i];
			AppendU32(snapBuf, s.uiFirstSeenWorldMin);
			AppendU16(snapBuf, s.usCampaignModId);
			AppendU16(snapBuf, 0u); // reserved
			AppendString(snapBuf, s.vfsConfigIni);
			AppendString(snapBuf, s.vfsProfiles);
			AppendString(snapBuf, s.buildInfo);
			AppendString(snapBuf, s.language);
		}

		const size_t prefixBytes = WIRE_HEADER_SIZE + snapBuf.size();
		if (prefixBytes > MAX_SECTION_BYTES)
			return false;

		const uint32_t maxEventsByBudget = static_cast<uint32_t>((MAX_SECTION_BYTES - prefixBytes) / WIRE_EVENT_SIZE);
		const uint32_t storedCount = static_cast<uint32_t>(m_events.size());
		uint32_t startIdx = 0;
		uint32_t writeCount = storedCount;
		uint32_t extraDropped = 0;

		if (storedCount > maxEventsByBudget)
		{
			startIdx = storedCount - maxEventsByBudget;
			writeCount = maxEventsByBudget;
			for (uint32_t i = 0; i < startIdx; ++i)
			{
				const EventRecord& ev = ConstAt(i);
				extraDropped += (ev.ubRepeatCount > 0) ? ev.ubRepeatCount : 1u;
			}
		}

		outBytes.reserve(prefixBytes + static_cast<size_t>(writeCount) * WIRE_EVENT_SIZE);

		// Fixed 24-byte header
		AppendU32(outBytes, 0u);                                // uiFormatFlags
		AppendU32(outBytes, m_uiTotalEvents);                   // uiTotalEvents
		AppendU32(outBytes, m_uiDroppedEvents + extraDropped);  // uiDroppedEvents
		AppendU16(outBytes, snapCount);                         // usEnvSnapshotCount
		AppendU16(outBytes, 0u);                                // usReserved
		AppendU32(outBytes, writeCount);                        // uiEventCount
		AppendU32(outBytes, WIRE_EVENT_SIZE);                   // uiEventRecordSize

		// Snapshots
		if (!snapBuf.empty())
		{
			const size_t pos = outBytes.size();
			outBytes.resize(pos + snapBuf.size());
			std::memcpy(&outBytes[pos], snapBuf.data(), snapBuf.size());
		}

		// Events (chronological oldest -> newest)
		for (uint32_t i = 0; i < writeCount; ++i)
		{
			const EventRecord& ev = ConstAt(startIdx + i);
			AppendU32(outBytes, ev.uiWorldTimeMin);
			AppendU8(outBytes, ev.ubType);
			AppendU8(outBytes, ev.ubSector);
			AppendU8(outBytes, static_cast<uint8_t>(ev.bSectorZ));
			AppendU8(outBytes, ev.ubRepeatCount);
			AppendU16(outBytes, ev.usArg1);
			AppendU16(outBytes, ev.usArg2);
			AppendU16(outBytes, ev.usArg3);
			AppendU16(outBytes, ev.usArg4);
		}

		return outBytes.size() <= MAX_SECTION_BYTES;
	}

	bool CampaignLogStore::Deserialize(const uint8_t* pData, size_t uiSize, uint32_t uiSectionVersion)
	{
		if (pData == nullptr || uiSize < WIRE_HEADER_SIZE || uiSize > MAX_SECTION_BYTES)
			return false;

		if (uiSectionVersion == 0)
			return false;

		size_t pos = 0;
		uint32_t uiFormatFlags = 0;
		uint32_t uiTotalEvents = 0;
		uint32_t uiDroppedEvents = 0;
		uint16_t usEnvSnapshotCount = 0;
		uint16_t usReserved = 0;
		uint32_t uiEventCount = 0;
		uint32_t uiEventRecordSize = 0;

		if (!ReadU32(pData, uiSize, pos, uiFormatFlags) ||
		    !ReadU32(pData, uiSize, pos, uiTotalEvents) ||
		    !ReadU32(pData, uiSize, pos, uiDroppedEvents) ||
		    !ReadU16(pData, uiSize, pos, usEnvSnapshotCount) ||
		    !ReadU16(pData, uiSize, pos, usReserved) ||
		    !ReadU32(pData, uiSize, pos, uiEventCount) ||
		    !ReadU32(pData, uiSize, pos, uiEventRecordSize))
		{
			return false;
		}

		(void)uiFormatFlags;
		(void)usReserved;

		if (usEnvSnapshotCount > MAX_ENV_SNAPSHOTS)
			return false;

		if (uiEventRecordSize < WIRE_EVENT_SIZE || uiEventRecordSize > 256u)
			return false;

		std::vector<EnvSnapshot> parsedSnaps;
		parsedSnaps.reserve(usEnvSnapshotCount);
		for (uint16_t i = 0; i < usEnvSnapshotCount; ++i)
		{
			EnvSnapshot s;
			uint16_t snapReserved = 0;
			if (!ReadU32(pData, uiSize, pos, s.uiFirstSeenWorldMin) ||
			    !ReadU16(pData, uiSize, pos, s.usCampaignModId) ||
			    !ReadU16(pData, uiSize, pos, snapReserved) ||
			    !ReadString(pData, uiSize, pos, s.vfsConfigIni) ||
			    !ReadString(pData, uiSize, pos, s.vfsProfiles) ||
			    !ReadString(pData, uiSize, pos, s.buildInfo) ||
			    !ReadString(pData, uiSize, pos, s.language))
			{
				return false;
			}
			(void)snapReserved;
			parsedSnaps.push_back(std::move(s));
		}

		// Guard against integer overflow on uiEventCount * uiEventRecordSize.
		const size_t remaining = uiSize - pos;
		if (uiEventCount > remaining / uiEventRecordSize)
			return false;

		// If a newer save contained more events than our in-memory MAX_EVENTS, keep the newest.
		uint32_t skipCount = 0;
		uint32_t keepCount = uiEventCount;
		if (uiEventCount > MAX_EVENTS)
		{
			skipCount = uiEventCount - MAX_EVENTS;
			keepCount = MAX_EVENTS;
		}

		uint32_t extraDropped = 0;
		for (uint32_t i = 0; i < skipCount; ++i)
		{
			const uint8_t repeat = pData[pos + 7];
			extraDropped += (repeat > 0) ? repeat : 1u;
			pos += uiEventRecordSize;
		}

		std::vector<EventRecord> parsedEvents;
		parsedEvents.reserve(keepCount);
		for (uint32_t i = 0; i < keepCount; ++i)
		{
			const size_t recStart = pos;
			EventRecord ev = {};
			uint8_t rawZ = 0;
			if (!ReadU32(pData, uiSize, pos, ev.uiWorldTimeMin) ||
			    !ReadU8(pData, uiSize, pos, ev.ubType) ||
			    !ReadU8(pData, uiSize, pos, ev.ubSector) ||
			    !ReadU8(pData, uiSize, pos, rawZ) ||
			    !ReadU8(pData, uiSize, pos, ev.ubRepeatCount) ||
			    !ReadU16(pData, uiSize, pos, ev.usArg1) ||
			    !ReadU16(pData, uiSize, pos, ev.usArg2) ||
			    !ReadU16(pData, uiSize, pos, ev.usArg3) ||
			    !ReadU16(pData, uiSize, pos, ev.usArg4))
			{
				return false;
			}
			ev.bSectorZ = static_cast<int8_t>(rawZ);
			if (ev.ubRepeatCount == 0)
				ev.ubRepeatCount = 1;

			// Forward-compatible: skip extra bytes per record if uiEventRecordSize > 16.
			pos = recStart + uiEventRecordSize;
			parsedEvents.push_back(ev);
		}

		// Commit atomically.
		m_envSnapshots = std::move(parsedSnaps);
		m_events = std::move(parsedEvents);
		m_uiHead = 0;
		m_uiTotalEvents = uiTotalEvents;
		m_uiDroppedEvents = uiDroppedEvents + extraDropped;
		return true;
	}
}
