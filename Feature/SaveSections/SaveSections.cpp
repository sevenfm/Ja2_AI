#include <string.h>

#include "Feature/SaveSections/SaveSections.h"
#include "Feature/CampaignLog/CampaignLog.h"
#include "Feature/CampaignMod/CampaignMod.h"
#include "Feature/Reinforcements/ReinforcementState.h"
#include "Feature/InteractiveActions/InteractiveActions.h"
#include "FileMan.h"

using namespace SaveSectionsData;

namespace
{
	// travnik: обработчики одной секции. pWrite пишет заголовок и payload сам
	// travnik: (через BeginSection/EndSection/WriteBlob); pRead читает ровно uiSize
	// travnik: байт payload; pReset сбрасывает состояние фичи перед чтением.
	typedef BOOLEAN (*SectionWriteFn)(HWFILE hFile);
	typedef BOOLEAN (*SectionReadFn)(HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize);
	typedef void    (*SectionResetFn)();

	// travnik: запись реестра секций: id -> тройка обработчиков.
	struct SectionEntry
	{
		UINT32			uiId;
		SectionWriteFn	pWrite;
		SectionReadFn	pRead;
		SectionResetFn	pReset;
	};

	// travnik: реестр секций фичи, терминированный записью с uiId == SAVE_SECTION_INVALID.
	// travnik: Порядок записей не важен; id никогда не переиспользуется. При merge с
	// travnik: ветками, добавляющими свои секции, обе записи сохраняются (id уникальны).
	const SectionEntry gRegistry[] =
	{
		// travnik: { uiId, pWrite, pRead, pReset },
		// sevenfm_AI: persist reinforcement wave timers, militia return origins, and arrival AP flags
		{ SAVE_SECTION_REINFORCEMENTS, Reinforcements::State::WriteSaveSection, Reinforcements::State::ReadSaveSection, Reinforcements::State::ResetSaveSection },
		{ SAVE_SECTION_INTERACTIVE_ACTIONS, InteractiveActions::SaveSection, InteractiveActions::LoadSection, InteractiveActions::ResetSection },
		// sevenfm_AI: persist active campaign mod state (0 bytes written in vanilla mode)
		{ SAVE_SECTION_CAMPAIGN_MOD, CampaignMod::WriteSaveSection, CampaignMod::ReadSaveSection, CampaignMod::ResetSaveSection },
		// sevenfm_AI: persist compact campaign quest/NPC event history and VFS/build metadata
		{ SAVE_SECTION_CAMPAIGN_LOG, CampaignLog::WriteSaveSection, CampaignLog::ReadSaveSection, CampaignLog::ResetSaveSection },
		{ SAVE_SECTION_INVALID, NULL, NULL, NULL },	// travnik: терминатор реестра
	};

	// travnik: поиск обработчика по id; NULL, если секция неизвестна.
	const SectionEntry* FindEntry(UINT32 uiId)
	{
		for (const SectionEntry* pEntry = gRegistry;
			 pEntry->uiId != SAVE_SECTION_INVALID; ++pEntry)
		{
			if (pEntry->uiId == uiId)
				return pEntry;
		}

		return NULL;
	}

	// travnik: пропуск payload неизвестной секции. Делегируем публичному SkipBytes,
	// travnik: чтобы границы проверялись в одном месте.
	BOOLEAN SkipSection(HWFILE hFile, UINT32 uiSize)
	{
		return SaveSections::SkipBytes(hFile, uiSize);
	}

	// travnik: записать magic + версию формата + флаги (шапка хвоста).
	BOOLEAN WriteTailHeader(HWFILE hFile)
	{
		UINT32 uiNumBytesWritten = 0;

		if (!FileWrite(hFile, const_cast<char*>(SAVE_SECTIONS_MAGIC), sizeof(SAVE_SECTIONS_MAGIC), &uiNumBytesWritten) ||
			uiNumBytesWritten != sizeof(SAVE_SECTIONS_MAGIC))
		{
			return FALSE;
		}

		const UINT16 usFormat = SAVE_SECTIONS_FORMAT_VERSION;
		const UINT16 usFlags = 0;	// travnik: зарезервировано

		if (!FileWrite(hFile, const_cast<UINT16*>(&usFormat), sizeof(usFormat), &uiNumBytesWritten) ||
			uiNumBytesWritten != sizeof(usFormat))
		{
			return FALSE;
		}

		if (!FileWrite(hFile, const_cast<UINT16*>(&usFlags), sizeof(usFlags), &uiNumBytesWritten) ||
			uiNumBytesWritten != sizeof(usFlags))
		{
			return FALSE;
		}

		return TRUE;
	}
}

BOOLEAN SaveSections::BeginSection(HWFILE hFile, UINT32 uiId, UINT32 uiVersion, SectionWriteContext* pCtx)
{
	if (pCtx == NULL)
		return FALSE;

	// travnik: reserved ids must never be written as a data section (SAVE_SECTION_END
	// travnik: would truncate the reader; SAVE_SECTION_INVALID is the registry terminator).
	if (uiId == SAVE_SECTION_INVALID || uiId == SAVE_SECTION_END)
		return FALSE;

	UINT32 uiNumBytesWritten = 0;

	// travnik: запоминаем позицию поля uiSize, чтобы дозаписать его в EndSection.
	pCtx->iSizePos = FileGetPos(hFile);
	if (pCtx->iSizePos < 0)
		return FALSE;

	SaveSectionHeader header;
	header.uiId = uiId;
	header.uiVersion = uiVersion;
	header.uiSize = 0;	// travnik: заглушка, уточняется в EndSection

	if (!FileWrite(hFile, &header, sizeof(header), &uiNumBytesWritten) ||
		uiNumBytesWritten != sizeof(header))
	{
		return FALSE;
	}

	pCtx->iStartPos = FileGetPos(hFile);
	if (pCtx->iStartPos < 0)
		return FALSE;

	return TRUE;
}

BOOLEAN SaveSections::EndSection(HWFILE hFile, SectionWriteContext* pCtx)
{
	if (pCtx == NULL || pCtx->iStartPos < 0 || pCtx->iSizePos < 0)
		return FALSE;

	const INT32 iEndPos = FileGetPos(hFile);
	if (iEndPos < pCtx->iStartPos)
		return FALSE;

	const UINT32 uiSize = (UINT32)(iEndPos - pCtx->iStartPos);

	// travnik: a section larger than the read-side limit would be rejected as corrupt
	// travnik: on load; fail here instead of writing an unloadable section.
	if (uiSize > SAVE_SECTION_MAX_SIZE)
		return FALSE;

	// travnik: вернуться к полю uiSize (id + 4, version + 4) и записать точный размер.
	const UINT32 uiSizeFieldPos = (UINT32)(pCtx->iSizePos + sizeof(UINT32) + sizeof(UINT32));
	if (!FileSeek(hFile, uiSizeFieldPos, FILE_SEEK_FROM_START))
		return FALSE;

	UINT32 uiNumBytesWritten = 0;
	if (!FileWrite(hFile, const_cast<UINT32*>(&uiSize), sizeof(uiSize), &uiNumBytesWritten) ||
		uiNumBytesWritten != sizeof(uiSize))
	{
		return FALSE;
	}

	// travnik: вернуться в конец секции, чтобы следующий заголовок шёл подряд.
	return FileSeek(hFile, (UINT32)iEndPos, FILE_SEEK_FROM_START);
}

BOOLEAN SaveSections::WriteBlob(HWFILE hFile, const void* pData, UINT32 uiSize)
{
	if (uiSize == 0)
		return TRUE;

	if (pData == NULL)
		return FALSE;

	UINT32 uiNumBytesWritten = 0;
	return FileWrite(hFile, const_cast<void*>(pData), uiSize, &uiNumBytesWritten)
		&& uiNumBytesWritten == uiSize;
}

BOOLEAN SaveSections::SkipBytes(HWFILE hFile, UINT32 uiSize)
{
	if (uiSize == 0)
		return TRUE;

	// travnik: самозащита: не пропускаем больше лимита секции и не уходим за EOF.
	// travnik: Иначе повреждённый размер подблока (>= 0x80000000) снова дал бы
	// travnik: знаковое приведение INT32 в FileSeek и отрицательное смещение.
	if (uiSize > SAVE_SECTION_MAX_SIZE)
		return FALSE;

	const INT32 iPos = FileGetPos(hFile);
	const UINT32 uiFileSize = FileGetSize(hFile);
	if (iPos < 0 || (UINT32)iPos > uiFileSize || uiSize > uiFileSize - (UINT32)iPos)
		return FALSE;

	return FileSeek(hFile, uiSize, FILE_SEEK_FROM_CURRENT);
}

void SaveSections::ResetAll()
{
	for (const SectionEntry* pEntry = gRegistry;
		 pEntry->uiId != SAVE_SECTION_INVALID; ++pEntry)
	{
		if (pEntry->pReset != NULL)
			pEntry->pReset();
	}
}

BOOLEAN SaveSections::WriteAll(HWFILE hFile)
{
	// travnik: if no registered feature writes data, omit the tail entirely so the
	// travnik: savegame stays byte-identical to the frozen 151 format.
	BOOLEAN fAnySection = FALSE;
	for (const SectionEntry* pEntry = gRegistry;
		 pEntry->uiId != SAVE_SECTION_INVALID; ++pEntry)
	{
		if (pEntry->pWrite != NULL)
		{
			fAnySection = TRUE;
			break;
		}
	}

	if (!fAnySection)
		return TRUE;

	if (!WriteTailHeader(hFile))
		return FALSE;

	for (const SectionEntry* pEntry = gRegistry;
		 pEntry->uiId != SAVE_SECTION_INVALID; ++pEntry)
	{
		if (pEntry->pWrite == NULL)
			continue;

		if (!pEntry->pWrite(hFile))
			return FALSE;
	}

	// travnik: терминатор хвоста: отличает нормальный конец от обрыва файла.
	SaveSectionHeader terminator;
	terminator.uiId = SAVE_SECTION_END;
	terminator.uiVersion = 0;
	terminator.uiSize = 0;

	UINT32 uiNumBytesWritten = 0;
	if (!FileWrite(hFile, &terminator, sizeof(terminator), &uiNumBytesWritten) ||
		uiNumBytesWritten != sizeof(terminator))
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN SaveSections::ReadAll(HWFILE hFile)
{
	const INT32 iPos = FileGetPos(hFile);
	const UINT32 uiFileSize = FileGetSize(hFile);

	// travnik: FileGetPos error (-1) is a real failure, not "no tail".
	if (iPos < 0)
		return FALSE;

	// travnik: если дошли до EOF — хвоста нет (старый сейв), это не ошибка.
	if ((UINT32)iPos >= uiFileSize)
		return TRUE;

	// travnik: fewer bytes than the magic cannot be a tail; treat as "no tail"
	// travnik: instead of failing on a short read.
	if (uiFileSize - (UINT32)iPos < sizeof(SAVE_SECTIONS_MAGIC))
		return TRUE;

	// travnik: сигнатура хвоста.
	char pMagic[sizeof(SAVE_SECTIONS_MAGIC)];
	UINT32 uiNumBytesRead = 0;
	if (!FileRead(hFile, pMagic, sizeof(pMagic), &uiNumBytesRead) ||
		uiNumBytesRead != sizeof(pMagic))
	{
		return FALSE;
	}

	// travnik: нет сигнатуры — считаем, что хвоста нет (устойчивость к чужим данным).
	if (memcmp(pMagic, SAVE_SECTIONS_MAGIC, sizeof(SAVE_SECTIONS_MAGIC)) != 0)
		return TRUE;

	UINT16 usFormat = 0;
	UINT16 usFlags = 0;
	if (!FileRead(hFile, &usFormat, sizeof(usFormat), &uiNumBytesRead) ||
		uiNumBytesRead != sizeof(usFormat))
	{
		return FALSE;
	}
	if (!FileRead(hFile, &usFlags, sizeof(usFlags), &uiNumBytesRead) ||
		uiNumBytesRead != sizeof(usFlags))
	{
		return FALSE;
	}

	// travnik: a zeroed header (usFormat == 0) is corruption, not a valid tail.
	if (usFormat == 0)
		return FALSE;

	// travnik: более новый формат хвоста — не умеем разбирать, но и не падаем:
	// travnik: новые фичи останутся в дефолте, а сейв загрузится.
	if (usFormat > SAVE_SECTIONS_FORMAT_VERSION)
		return TRUE;

	for (UINT32 uiCount = 0; uiCount < SAVE_SECTION_MAX_COUNT; ++uiCount)
	{
		SaveSectionHeader header;
		if (!FileRead(hFile, &header, sizeof(header), &uiNumBytesRead) ||
			uiNumBytesRead != sizeof(header))
		{
			return FALSE;
		}

		if (header.uiId == SAVE_SECTION_END)
			return TRUE;

		// travnik: границы payload: не больше остатка файла и разумного лимита.
		// travnik: защищает FileSeek (знаковое приведение) от отрицательного смещения.
		const INT32 iCurPos = FileGetPos(hFile);
		if (iCurPos < 0 || (UINT32)iCurPos > uiFileSize)
			return FALSE;

		const UINT32 uiRemaining = uiFileSize - (UINT32)iCurPos;

		if (header.uiSize > uiRemaining || header.uiSize > SAVE_SECTION_MAX_SIZE)
			return FALSE;

		const SectionEntry* pEntry = FindEntry(header.uiId);

		if (pEntry == NULL || pEntry->pRead == NULL)
		{
			// travnik: секция неизвестна текущей версии — пропускаем её payload.
			if (!SkipSection(hFile, header.uiSize))
				return FALSE;

			continue;
		}

		// travnik: обработчик обязан прочитать ровно uiSize байт; сверяем по позиции.
		const INT32 iPosBefore = FileGetPos(hFile);
		if (!pEntry->pRead(hFile, header.uiVersion, header.uiSize))
			return FALSE;

		const INT32 iPosAfter = FileGetPos(hFile);
		if (iPosBefore < 0 || iPosAfter < iPosBefore || (UINT32)(iPosAfter - iPosBefore) != header.uiSize)
			return FALSE;
	}

	// travnik: превышено максимальное число секций — файл повреждён.
	return FALSE;
}
