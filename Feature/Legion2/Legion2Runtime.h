#ifndef __LEGION2_RUNTIME_H
#define __LEGION2_RUNTIME_H

#include "Feature/Legion2/Legion2Types.h"
#include "Feature/Legion2/Legion2Xml.h"

namespace Legion2
{
	// Internal runtime container owned by the Legion2Mod singleton (no globals in global namespace).
	struct Legion2Runtime
	{
		Legion2Options options;
		Legion2XmlTables xmlTables;
		Legion2SaveState saveState;
		SlotRule slotRules[MAX_PROFILES];
		NpcQuoteOverride npcOverrides[MAX_PROFILES][MAX_NPC_RECORDS];
		BOOLEAN fNpcDataLoaded[MAX_PROFILES];
		UINT32 uiPendingAltCivQuoteSet;
		INT32 iPendingHistoryLogId;
		UINT8 ubQuestGraphicType;
		BOOLEAN fOptionsApplied;
		BOOLEAN fOptionsLoaded;
		BOOLEAN fXmlLoaded;
	};

	// Returns the process-local runtime state owned by Legion2Mod.
	Legion2Runtime& GetRuntime() noexcept;
}

#endif
