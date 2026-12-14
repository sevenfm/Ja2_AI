#include "Feature/SquadBivouacCompat/SquadBivouacCompat.h"
#include "FileMan.h"
#include "Item Types.h"
#include "Squads.h"

namespace
{
	// travnik: форматные маркеры блока биваков соседней сборки.
	// travnik: v1 — без поля размера (парсится полностью); v2+ — с полем размера
	// travnik: (неизвестный маркер читатель пропускает через FileSeek).
	const UINT32 BIVOUAC_SAVEGAME_FORMAT_V1 = 1;

	// travnik: маркер заглушки этой сборки. Любое значение, кроме 1 и 2, соседняя
	// travnik: сборка трактует как «будущий формат» и пропускает по размеру.
	const UINT32 BIVOUAC_PLACEHOLDER_MARKER = 0xFFFFFFF0;

	// travnik: размеры блока соседней сборки (должны совпадать с её константами).
	const UINT32 BIVOUAC_COMPAT_NUM_SLOTS = 30;

	// travnik: предохранитель от повреждённого размера блока (как в соседней сборке).
	const UINT32 BIVOUAC_COMPAT_MAX_BLOCK_SIZE = 64 * 1024 * 1024;

	// travnik: размер тела заглушки: один байт после поля размера.
	const UINT32 BIVOUAC_PLACEHOLDER_BODY_SIZE = 1;
}

BOOLEAN SquadBivouacCompat::SkipBlock(HWFILE hFile)
{
	UINT32	uiNumBytesRead = 0;
	UINT32	uiVersionMarker = 0;

	FileRead(hFile, &uiVersionMarker, sizeof(UINT32), &uiNumBytesRead);
	if (uiNumBytesRead != sizeof(UINT32))
	{
		return FALSE;
	}

	// travnik: v1 не содержит поля размера — его нельзя пропустить seek-ом,
	// travnik: поэтому парсим полностью (в этой сборке есть OBJECTTYPE).
	if (uiVersionMarker == BIVOUAC_SAVEGAME_FORMAT_V1)
	{
		UINT32 uiNumSquads = 0;
		FileRead(hFile, &uiNumSquads, sizeof(UINT32), &uiNumBytesRead);
		if (uiNumBytesRead != sizeof(UINT32) || uiNumSquads != (UINT32)NUMBER_OF_SQUADS)
		{
			return FALSE;
		}

		for (UINT32 iSquad = 0; iSquad < uiNumSquads; ++iSquad)
		{
			UINT32 uiSlotCount = 0;
			FileRead(hFile, &uiSlotCount, sizeof(UINT32), &uiNumBytesRead);
			if (uiNumBytesRead != sizeof(UINT32) || uiSlotCount != BIVOUAC_COMPAT_NUM_SLOTS)
			{
				return FALSE;
			}

			for (UINT32 iSlot = 0; iSlot < uiSlotCount; ++iSlot)
			{
				OBJECTTYPE obj;
				obj.initialize();
				if (!obj.Load(hFile))
				{
					return FALSE;
				}
			}
		}

		return TRUE;
	}

	// travnik: v2+ и любой неизвестный маркер: читаем размер и пропускаем тело.
	UINT32 uiBlockSize = 0;
	FileRead(hFile, &uiBlockSize, sizeof(UINT32), &uiNumBytesRead);
	if (uiNumBytesRead != sizeof(UINT32))
	{
		return FALSE;
	}

	// travnik: защита от повреждённого размера вместо seek в никуда.
	if (uiBlockSize == 0 || uiBlockSize > BIVOUAC_COMPAT_MAX_BLOCK_SIZE)
	{
		return FALSE;
	}

	return FileSeek(hFile, uiBlockSize, FILE_SEEK_FROM_CURRENT);
}

BOOLEAN SquadBivouacCompat::WritePlaceholder(HWFILE hFile)
{
	UINT32	uiNumBytesWritten = 0;
	UINT32	uiVersionMarker = BIVOUAC_PLACEHOLDER_MARKER;
	UINT32	uiBlockSize = BIVOUAC_PLACEHOLDER_BODY_SIZE;
	UINT8	ubBody = 0;

	FileWrite(hFile, &uiVersionMarker, sizeof(UINT32), &uiNumBytesWritten);
	if (uiNumBytesWritten != sizeof(UINT32))
	{
		return FALSE;
	}

	FileWrite(hFile, &uiBlockSize, sizeof(UINT32), &uiNumBytesWritten);
	if (uiNumBytesWritten != sizeof(UINT32))
	{
		return FALSE;
	}

	FileWrite(hFile, &ubBody, sizeof(UINT8), &uiNumBytesWritten);
	if (uiNumBytesWritten != sizeof(UINT8))
	{
		return FALSE;
	}

	return TRUE;
}
