	#include "Types.h"
	#include "GameVersion.h"

// sevenfm_AI: include auto-generated git revision header when available
#if defined(__has_include)
	#if __has_include("build/GeneratedRevision.h")
		#include "build/GeneratedRevision.h"
	#endif
#endif

#ifndef JA2_REV_SHORT
	#define JA2_REV_SHORT "dev"
#endif
#ifndef JA2_REV_FULL
	#define JA2_REV_FULL "dev"
#endif
 
//
//	Keeps track of the game version
//
 
// ------------------------------
// MAP EDITOR (Release and Debug) BUILD VERSION
// ------------------------------
#ifdef JA2EDITOR
	
	#ifdef JA2UB
		CHAR16 zVersionLabel[256]		= { L"Unfinished Business - Map Editor v1.13.7609 (2014 Official Release)" }; 
	#else
		// sevenfm_AI: drop "(Unofficial Release)" from version label
		CHAR16 zVersionLabel[256]		= { L"Map Editor v1.13.7609+AI" }; 
	#endif

	#ifdef _DEBUG
		#define JA2_BUILD_CONFIG "MapEditorD"
	#else
		#define JA2_BUILD_CONFIG "MapEditor"
	#endif

// ------------------------------
// DEBUG BUILD VERSIONS
// ------------------------------
#elif defined JA2BETAVERSION

	//DEBUG BUILD VERSION	
	#ifdef JA2UB
		CHAR16 zVersionLabel[256]		= { L"Debug: Unfinished Business - v1.13.7609 (2014 Official Release)" }; 
	#else
		// sevenfm_AI: drop "(Unofficial Release)" from version label
		CHAR16 zVersionLabel[256]		= { L"Debug: Jagged Alliance 2 v1.13.7609+AI" }; 
	#endif

	#ifdef _DEBUG
		#define JA2_BUILD_CONFIG "Debug"
	#else
		#define JA2_BUILD_CONFIG "Beta"
	#endif

#else

	//RELEASE BUILD VERSION	
	#ifdef JA2UB
		CHAR16		zVersionLabel[256]		= { L"Unfinished Business - v1.13.7609 (2014 Official Release)" };
	#else
		// sevenfm_AI: drop "(Unofficial release)" from version label
		CHAR16		zVersionLabel[256]		= { L"Jagged Alliance 2 v1.13.7609+AI" };
	#endif

	#ifdef _DEBUG
		#define JA2_BUILD_CONFIG "Debug"
	#else
		#define JA2_BUILD_CONFIG "Release"
	#endif

#endif
										
// sevenfm_AI: auto-populated from git tag revision at build time
CHAR8		czVersionNumber[16]	= { JA2_REV_SHORT };
CHAR16		zTrackingNumber[16]	= { L"Z" };
CHAR8		czBuildInfo[128]	= { JA2_REV_FULL " [" JA2_BUILD_CONFIG "]" };
	
// SAVE_GAME_VERSION is defined in header, change it there
