#ifndef __SAVE_SECTIONS_H
#define __SAVE_SECTIONS_H

#include "Types.h"
#include "Feature/SaveSections/SaveSectionTypes.h"

// travnik: фасад фичи forward-совместимого формата сейвов.
// travnik: Секции пишутся в самом конце сейва, после замороженного
// travnik: legacy-префикса. Новый читатель пропускает неизвестные секции по
// travnik: их размеру; старый исполняемый файл о секциях не знает и просто не
// travnik: читает хвост. Правила и обоснование — в docs/SAVE_SECTIONS_FORWARD_COMPAT.md.

class SaveSections
{
public:
	// travnik: записать область секций после legacy-префикса (включая терминатор).
	static BOOLEAN WriteAll(HWFILE hFile);

	// travnik: прочитать область секций; неизвестные секции пропускаются по размеру.
	static BOOLEAN ReadAll(HWFILE hFile);

private:
	// travnik: обработчики одной секции. pWrite сам пишет заголовок и payload
	// travnik: через WriteSection; pRead читает ровно uiSize байт payload.
	typedef BOOLEAN (*SectionWriteFn)(HWFILE hFile);
	typedef BOOLEAN (*SectionReadFn)(HWFILE hFile, UINT32 uiSectionVersion, UINT32 uiSize);

	// travnik: запись реестра секций: id -> пара обработчиков.
	struct SectionEntry
	{
		UINT32			uiId;
		SectionWriteFn	pWrite;
		SectionReadFn	pRead;
	};

	// travnik: реестр секций, терминированный записью с uiId == SAVE_SECTION_INVALID.
	static const SectionEntry* GetRegistry();

	// travnik: поиск обработчика по id; NULL, если секция неизвестна.
	static const SectionEntry* FindEntry(UINT32 uiId);

	// travnik: запись секции: заголовок + payload. pData может быть NULL при uiSize == 0.
	static BOOLEAN WriteSection(HWFILE hFile, UINT32 uiId, UINT32 uiVersion,
								const void* pData, UINT32 uiSize);

	// travnik: пропуск payload неизвестной секции без его чтения.
	static BOOLEAN SkipSection(HWFILE hFile, UINT32 uiSize);
};

#endif
