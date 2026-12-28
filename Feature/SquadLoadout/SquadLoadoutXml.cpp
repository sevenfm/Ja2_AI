// travnik: SquadLoadout XML parser (Auto-Restock + Camouflage feature).
// Parses TableData\SquadLoadout\SquadLoadout.xml on Expat, following the
// ContainerLootXml / InteractiveActionsXml pattern. The file is optional; when
// it is missing or invalid the built-in defaults from SquadLoadoutData::Config
// are used and the feature keeps working.

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <string>

#include "Feature/SquadLoadout/SquadLoadoutXml.h"

#include "expat.h"
#include "FileMan.h"
#include "MemMan.h"
#include "Debug.h"
#include "message.h"

namespace
{
	const char* const SQUAD_LOADOUT_FILE = "TableData\\SquadLoadout\\SquadLoadout.xml";

	// travnik: module cache. Built-in defaults until the XML is successfully read.
	SquadLoadoutData::Config gConfig;
	BOOLEAN gLoaded = FALSE;
	// travnik: TRUE once a load attempt has been made (successful or not), so a
	// missing file does not re-open it on every GetConfig() call.
	BOOLEAN gLoadAttempted = FALSE;

	enum EState
	{
		STATE_ROOT = 0,
		STATE_SLOTS,
		STATE_ITEMS,
		STATE_WEAPONS
	};

	struct ParseData
	{
		ParseData()
			: state(STATE_ROOT), config(NULL), sawRoot(FALSE)
		{
		}

		EState		state;
		SquadLoadoutData::Config*	config;
		BOOLEAN		sawRoot;
	};

	const char* GetAttr(const XML_Char** atts, const char* name)
	{
		if (!atts)
			return NULL;

		for (INT32 i = 0; atts[i]; i += 2)
		{
			if (strcmp(atts[i], name) == 0)
				return atts[i + 1];
		}

		return NULL;
	}

	BOOLEAN ToBool(const char* value, BOOLEAN defaultValue)
	{
		if (!value || !*value)
			return defaultValue;

		return (strcmp(value, "1") == 0 ||
			_stricmp(value, "true") == 0 ||
			_stricmp(value, "yes") == 0) ? TRUE : FALSE;
	}

	std::string NormalizeToken(const char* value)
	{
		if (!value)
			return "";

		std::string token(value);
		const size_t first = token.find_first_not_of(" \t\r\n");
		if (first == std::string::npos)
			return "";

		const size_t last = token.find_last_not_of(" \t\r\n");
		token = token.substr(first, last - first + 1);
		for (size_t i = 0; i < token.size(); ++i)
			token[i] = (char)tolower((unsigned char)token[i]);

		return token;
	}

	void XMLCALL StartElement(void* userData, const XML_Char* name, const XML_Char** atts)
	{
		ParseData* data = (ParseData*)userData;

		if (strcmp(name, "SQUADLOADOUT") == 0 && data->state == STATE_ROOT)
		{
			data->sawRoot = TRUE;
			return;
		}

		if (strcmp(name, "SLOTS") == 0)
		{
			data->state = STATE_SLOTS;
			return;
		}
		if (strcmp(name, "ITEMS") == 0)
		{
			data->state = STATE_ITEMS;
			return;
		}
		if (strcmp(name, "WEAPONS") == 0)
		{
			data->state = STATE_WEAPONS;
			return;
		}

		if (data->state == STATE_SLOTS && strcmp(name, "SLOT") == 0)
		{
			const INT32 category = SquadLoadoutData::SlotCategoryFromName(NormalizeToken(GetAttr(atts, "name")));
			if (category >= 0 && category < SquadLoadoutData::SLOT_CATEGORY_COUNT)
				data->config->slotEnabled[category] = ToBool(GetAttr(atts, "enabled"), TRUE);
			return;
		}

		if (data->state == STATE_ITEMS && strcmp(name, "ITEM") == 0)
		{
			const INT32 category = SquadLoadoutData::ItemCategoryFromName(NormalizeToken(GetAttr(atts, "class")));
			if (category >= 0 && category < SquadLoadoutData::ITEM_CATEGORY_COUNT)
				data->config->itemEnabled[category] = ToBool(GetAttr(atts, "enabled"), TRUE);
			return;
		}

		if (data->state == STATE_WEAPONS)
		{
			const INT32 option = SquadLoadoutData::WeaponOptionFromName(NormalizeToken(name));
			if (option >= 0 && option < SquadLoadoutData::WEAPON_OPTION_COUNT)
				data->config->weaponOptionEnabled[option] = ToBool(GetAttr(atts, "enabled"), TRUE);
			return;
		}
	}

	void XMLCALL EndElement(void* userData, const XML_Char* name)
	{
		ParseData* data = (ParseData*)userData;

		if (strcmp(name, "SLOTS") == 0 ||
			strcmp(name, "ITEMS") == 0 ||
			strcmp(name, "WEAPONS") == 0)
		{
			data->state = STATE_ROOT;
		}
	}

	BOOLEAN LoadFile(SquadLoadoutData::Config& config)
	{
		HWFILE hFile = FileOpen((STR)SQUAD_LOADOUT_FILE, FILE_ACCESS_READ, FALSE);
		if (!hFile)
			return FALSE;

		const UINT32 size = FileGetSize(hFile);
		CHAR8* buffer = (CHAR8*)MemAlloc(size + 1);
		if (!buffer)
		{
			FileClose(hFile);
			return FALSE;
		}

		UINT32 bytesRead = 0;
		if (!FileRead(hFile, buffer, size, &bytesRead) || bytesRead != size)
		{
			MemFree(buffer);
			FileClose(hFile);
			return FALSE;
		}

		buffer[size] = 0;
		FileClose(hFile);

		XML_Parser parser = XML_ParserCreate(NULL);
		if (!parser)
		{
			MemFree(buffer);
			return FALSE;
		}

		ParseData data;
		data.config = &config;

		XML_SetUserData(parser, &data);
		XML_SetElementHandler(parser, StartElement, EndElement);

		// travnik: expat's XML_Parse takes an int length; cast the UINT32 size
		// explicitly to silence the narrowing warning. A config file far below
		// INT_MAX makes this safe.
		if (!XML_Parse(parser, buffer, (int)size, TRUE))
		{
			CHAR8 message[512];
			sprintf(message, "SquadLoadoutXml: parse error in SquadLoadout.xml: %s at line %d",
				XML_ErrorString(XML_GetErrorCode(parser)),
				XML_GetCurrentLineNumber(parser));
			DebugMsg(TOPIC_JA2, DBG_LEVEL_3, message);

			XML_ParserFree(parser);
			MemFree(buffer);
			return FALSE;
		}

		XML_ParserFree(parser);
		MemFree(buffer);

		return data.sawRoot ? TRUE : FALSE;
	}
}

namespace SquadLoadoutXml
{
	BOOLEAN EnsureLoaded(BOOLEAN forceReload)
	{
		if (forceReload || !gLoadAttempted)
		{
			// travnik: start from the built-in defaults, then let the XML override
			// individual entries. A missing file therefore keeps the defaults.
			gConfig = SquadLoadoutData::Config();

			if (LoadFile(gConfig))
			{
				gLoaded = TRUE;
				DebugMsg(TOPIC_JA2, DBG_LEVEL_3, "SquadLoadoutXml: loaded TableData\\SquadLoadout\\SquadLoadout.xml");
			}
			else
			{
				// travnik: keep the built-in defaults. Mark the attempt as done so a
				// missing/invalid file is not re-opened on every GetConfig() call
				// (GetConfig() is called inside per-item loops); only an explicit
				// forceReload (e.g. after an INI reload) retries the disk.
				gConfig = SquadLoadoutData::Config();
				gLoaded = FALSE;
			}

			gLoadAttempted = TRUE;
		}

		return gLoaded;
	}

	const SquadLoadoutData::Config& GetConfig()
	{
		EnsureLoaded();
		return gConfig;
	}
}
