#ifndef __INTERACTIVE_ACTIONS_INTERNAL_H
#define __INTERACTIVE_ACTIONS_INTERNAL_H

#include <vector>

#include "Feature/InteractiveActions/InteractiveActionsTypes.h"

// travnik: shared state between the feature's runtime (InteractiveActions.cpp) and its
// xml parser (InteractiveActionsXml.cpp). Not part of the public feature API.
namespace InteractiveActions
{
	// travnik: parsed action table (filled by InteractiveActionsXml.cpp / ReadStats).
	// Grown on demand - the previous fixed array (MAX_STRUCTURES = 200) could be
	// overflowed by a large InteractiveActions.xml.
	extern std::vector<Structure> gStructures;
}

#endif
