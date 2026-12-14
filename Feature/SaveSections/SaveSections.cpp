#include "Feature/SaveSections/SaveSections.h"
#include "FileMan.h"

using namespace SaveSectionsData;

// travnik: реестр секций фичи, терминированный записью с uiId == SAVE_SECTION_INVALID.
// travnik: Пока содержит только терминатор: секционный хвост пишется и читается
// travnik: корректно, но новых данных ещё нет. Каждая новая фича, которой нужны
// travnik: новые сохраняемые данные, добавляет сюда одну запись с уникальным uiId
// travnik: и парой обработчиков. Порядок записей не важен.
const SaveSections::SectionEntry* SaveSections::GetRegistry()
{
	static const SectionEntry sRegistry[] =
	{
		// travnik: { uiId, pWrite, pRead },
		{ SAVE_SECTION_INVALID, NULL, NULL },	// travnik: терминатор реестра
	};

	return sRegistry;
}

const SaveSections::SectionEntry* SaveSections::FindEntry(UINT32 uiId)
{
	const SectionEntry* pEntry = GetRegistry();

	for (; pEntry->uiId != SAVE_SECTION_INVALID; ++pEntry)
	{
		if (pEntry->uiId == uiId)
			return pEntry;
	}

	return NULL;
}

BOOLEAN SaveSections::WriteSection(HWFILE hFile, UINT32 uiId, UINT32 uiVersion,
								   const void* pData, UINT32 uiSize)
{
	UINT32 uiNumBytesWritten = 0;

	SaveSectionHeader header;
	header.uiId = uiId;
	header.uiVersion = uiVersion;
	header.uiSize = uiSize;

	if (!FileWrite(hFile, &header, sizeof(header), &uiNumBytesWritten) ||
		uiNumBytesWritten != sizeof(header))
	{
		return FALSE;
	}

	if (uiSize == 0)
		return TRUE;

	if (pData == NULL)
		return FALSE;

	if (!FileWrite(hFile, const_cast<void*>(pData), uiSize, &uiNumBytesWritten) ||
		uiNumBytesWritten != uiSize)
	{
		return FALSE;
	}

	return TRUE;
}

BOOLEAN SaveSections::SkipSection(HWFILE hFile, UINT32 uiSize)
{
	if (uiSize == 0)
		return TRUE;

	// travnik: неизвестную секцию пропускаем по её размеру, не читая payload.
	// travnik: основной поток сейва не шифруется, поэтому seek безопасен.
	return FileSeek(hFile, uiSize, FILE_SEEK_FROM_CURRENT);
}

BOOLEAN SaveSections::WriteAll(HWFILE hFile)
{
	const SectionEntry* pEntry = GetRegistry();

	for (; pEntry->uiId != SAVE_SECTION_INVALID; ++pEntry)
	{
		if (pEntry->pWrite == NULL)
			continue;

		if (!pEntry->pWrite(hFile))
		{
			return FALSE;
		}
	}

	// travnik: терминатор области секций: отличает нормальный конец от обрыва файла.
	return WriteSection(hFile, SAVE_SECTION_END, 0, NULL, 0);
}

BOOLEAN SaveSections::ReadAll(HWFILE hFile)
{
	for (;;)
	{
		SaveSectionHeader header;
		UINT32 uiNumBytesRead = 0;

		if (!FileRead(hFile, &header, sizeof(header), &uiNumBytesRead) ||
			uiNumBytesRead != sizeof(header))
		{
			// travnik: не удалось прочитать заголовок секции — файл повреждён или обрезан.
			return FALSE;
		}

		if (header.uiId == SAVE_SECTION_END)
			return TRUE;

		const SectionEntry* pEntry = FindEntry(header.uiId);

		if (pEntry == NULL || pEntry->pRead == NULL)
		{
			// travnik: секция неизвестна текущей версии — пропускаем её payload.
			if (!SkipSection(hFile, header.uiSize))
				return FALSE;

			continue;
		}

		// travnik: обработчик обязан прочитать ровно uiSize байт; сверяем по позиции
		// travnik: в файле, чтобы поймать рассинхрон внутри секции.
		const INT32 iPosBefore = FileGetPos(hFile);
		if (!pEntry->pRead(hFile, header.uiVersion, header.uiSize))
			return FALSE;

		const INT32 iPosAfter = FileGetPos(hFile);
		if (iPosBefore < 0 || iPosAfter < 0 || (UINT32)(iPosAfter - iPosBefore) != header.uiSize)
			return FALSE;
	}
}
