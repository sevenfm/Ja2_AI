#ifndef __SAVE_SECTION_TYPES_H
#define __SAVE_SECTION_TYPES_H

#include "Types.h"

// travnik: общие типы фичи SaveSections — раскладка опционального TLV-хвоста сейва.
// travnik: Хвост дописывается В КОНЕЦ файла, после замороженного legacy-потока
// travnik: (версия сейва 151 не меняется). Старый exe читает legacy-поток и
// travnik: закрывает файл, не проверяя EOF, поэтому хвост ему не мешает. Новый exe
// travnik: находит хвост по сигнатуре, читает известные секции и пропускает
// travnik: неизвестные по размеру. Правила и обоснование — в docs/SAVE_SECTIONS_*.md.

namespace SaveSectionsData
{
	// travnik: 8-байтная сигнатура в начале хвоста. Отличает хвост от пустого конца
	// travnik: файла и от любых чужих данных после legacy-потока.
	const char SAVE_SECTIONS_MAGIC[8] = { 'J', 'A', '2', 'X', 'S', 'E', 'C', 'T' };

	// travnik: версия формата самого хвоста (не сейва). Растёт при изменении
	// travnik: раскладки magic/FormatVer/Flags, а не при добавлении новых секций.
	const UINT16 SAVE_SECTIONS_FORMAT_VERSION = 1;

	// travnik: идентификаторы служебных секций. 0 зарезервирован как невалидный.
	const UINT32 SAVE_SECTION_INVALID        = 0x00000000;
	// sevenfm_AI: per-battle reinforcement wave timers, militia origin tracking, and arrival AP flags
	const UINT32 SAVE_SECTION_REINFORCEMENTS = 0x00000001;
	const UINT32 SAVE_SECTION_END            = 0xFFFFFFF0;

	// travnik: центральный реестр id секций конкретных фич. Уникальны и НИКОГДА не
	// travnik: переиспользуются (удалённая фича оставляет id "выжженным").
	// travnik: занятые id: 0x1 — SAVE_SECTION_REINFORCEMENTS (sevenfm_AI, origin/main),
	// travnik: 0x2 — SAVE_SECTION_INTERACTIVE_ACTIONS. Новые фичи берут следующие
	// travnik: свободные id, чтобы merge не конфликтовал.
	// travnik: фича бивауков (SAVE_SECTION_SQUAD_BIVOUAC) зарезервировала id 1000 (0x3E8),
	// travnik: чтобы не сталкиваться с диапазоном низких id в этой ветке.
	const UINT32 SAVE_SECTION_INTERACTIVE_ACTIONS = 0x00000002;	// travnik: счётчики использования интерактивных объектов
	// sevenfm_AI: mod-specific campaign state (prefixed by CampaignMod::ModId; omitted in vanilla)
	const UINT32 SAVE_SECTION_CAMPAIGN_MOD        = 0x00000003;
	// sevenfm_AI: compact campaign quest/NPC/script event log + VFS/build environment metadata (max 1 MB)
	const UINT32 SAVE_SECTION_CAMPAIGN_LOG        = 0x00000004;

	// travnik: предохранители против повреждённого файла.
	const UINT32 SAVE_SECTION_MAX_SIZE  = 64 * 1024 * 1024;	// travnik: верхняя граница размера одной секции
	const UINT32 SAVE_SECTION_MAX_COUNT = 256;				// travnik: верхняя граница числа секций

	// travnik: заголовок одной секции. Пишется до payload.
	struct SaveSectionHeader
	{
		UINT32 uiId;		// travnik: идентификатор секции
		UINT32 uiVersion;	// travnik: версия конкретной секции (не сейва)
		UINT32 uiSize;		// travnik: размер payload в байтах
	};
}

#endif
