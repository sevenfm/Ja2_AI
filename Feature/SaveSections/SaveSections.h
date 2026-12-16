#ifndef __SAVE_SECTIONS_H
#define __SAVE_SECTIONS_H

#include "Types.h"
#include "Feature/SaveSections/SaveSectionTypes.h"

// travnik: фасад фичи forward-совместимого формата сейвов.
// travnik: Хвост пишется в самом конце файла, после замороженного legacy-префикса
// travnik: (версия сейва 151 не меняется). Новый читатель находит хвост по
// travnik: сигнатуре, читает известные секции и пропускает неизвестные по размеру;
// travnik: старый exe о хвосте не знает и просто закрывает файл.
// travnik: Реализация — namespace, а не класс со static-методами (см. CODING_GUIDELINES §1).

namespace SaveSections
{
	// travnik: контекст потоковой записи одной секции (BeginSection/EndSection).
	// travnik: Позволяет писать payload любыми потоковыми сериализаторами движка
	// travnik: (например, OBJECTTYPE::Save(hFile)) без буферизации в памяти.
	struct SectionWriteContext
	{
		INT32 iSizePos;		// travnik: позиция поля uiSize для дозаписи в EndSection
		INT32 iStartPos;	// travnik: позиция начала payload (сразу после заголовка)
	};

	// travnik: записать хвост (magic + формат + флаги + секции + терминатор) в конец файла.
	BOOLEAN WriteAll(HWFILE hFile);

	// travnik: прочитать хвост, если он есть; иначе — успех без чтения.
	BOOLEAN ReadAll(HWFILE hFile);

	// travnik: сбросить состояние всех фич с секциями (перед чтением и на новой игре).
	void ResetAll();

	// travnik: потоковый API для обработчиков секций.
	BOOLEAN BeginSection(HWFILE hFile, UINT32 uiId, UINT32 uiVersion, SectionWriteContext* pCtx);
	BOOLEAN EndSection(HWFILE hFile, SectionWriteContext* pCtx);
	BOOLEAN WriteBlob(HWFILE hFile, const void* pData, UINT32 uiSize);

	// travnik: пропустить uiSize байт payload внутри обработчика секции. Нужен
	// travnik: обработчику старой версии, встретившему более новый формат своей секции:
	// travnik: он пропускает неизвестный хвост payload и возвращает TRUE, не валя сейв.
	// travnik: Функция сама проверяет границы (uiSize <= лимита секции и остатка файла)
	// travnik: и возвращает FALSE при выходе за них.
	BOOLEAN SkipBytes(HWFILE hFile, UINT32 uiSize);
}

#endif
