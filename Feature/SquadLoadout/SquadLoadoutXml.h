#ifndef __SQUAD_LOADOUT_XML_H
#define __SQUAD_LOADOUT_XML_H

#include "Feature/SquadLoadout/SquadLoadoutTypes.h"

// travnik: Loader for TableData\SquadLoadout\SquadLoadout.xml.
// The file is optional: when it is missing or unreadable the module keeps the
// built-in defaults (see SquadLoadoutData::Config). Parsing never throws.
namespace SquadLoadoutXml
{
	// travnik: load the XML once and cache the result; forceReload re-reads it.
	// Returns TRUE when the file was parsed, FALSE when it is unavailable (the
	// caller then uses defaults).
	BOOLEAN EnsureLoaded(BOOLEAN forceReload = FALSE);

	// travnik: the currently active configuration (defaults if the XML is absent).
	const SquadLoadoutData::Config& GetConfig();
}

#endif
