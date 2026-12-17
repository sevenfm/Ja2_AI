#ifndef __INTERACTIVE_ACTIONS_INTERNAL_H
#define __INTERACTIVE_ACTIONS_INTERNAL_H

#include "Feature/InteractiveActions/InteractiveActionsTypes.h"

// travnik: shared state between the feature's runtime (InteractiveActions.cpp) and its
// xml parser (InteractiveActionsXml.cpp). Not part of the public feature API.
namespace InteractiveActions
{
	// travnik: upper bound of the action table (mirrors the xml capacity).
	const UINT32 MAX_STRUCTURES = 200;

	extern Structure gStructures[MAX_STRUCTURES];
	extern UINT32 gStructureCount;
}

#endif
