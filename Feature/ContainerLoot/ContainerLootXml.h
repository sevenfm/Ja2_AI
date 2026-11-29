#ifndef __CONTAINER_LOOT_XML_H
#define __CONTAINER_LOOT_XML_H

#include "Feature/ContainerLoot/ContainerLootTypes.h"

#include <string>
#include <vector>

// travnik: Loader and selector for TableData\Loot\EnvironmentLoot.xml.
// travnik: C++ only validates XML and selects profiles; Lua receives plain tables
// travnik: through ctx.profiles.
class ContainerLootXml
{
public:
	// travnik: Load XML once and keep the cache retryable if the file is unavailable.
	static BOOLEAN EnsureLoaded(std::vector<ContainerLootData::LootProfile>& profiles,
		std::vector<ContainerLootData::LootTypeDef>& lootTypes,
		std::vector<ContainerLootData::ContainerSecurityProfile>& securityProfiles,
		std::vector<ContainerLootData::SectorSecurityModifier>& sectorSecurity,
		BOOLEAN forceReload = FALSE);

	// travnik: Force a reload for debug / hot reload.
	static BOOLEAN Reload(std::vector<ContainerLootData::LootProfile>& profiles,
		std::vector<ContainerLootData::LootTypeDef>& lootTypes,
		std::vector<ContainerLootData::ContainerSecurityProfile>& securityProfiles,
		std::vector<ContainerLootData::SectorSecurityModifier>& sectorSecurity);

	// travnik: Find a profile by tileset+usIndex, then by image+frame.
	static const ContainerLootData::LootProfile* FindProfile(
		const std::vector<ContainerLootData::LootProfile>& profiles,
		UINT8 tileset,
		UINT16 usIndex,
		const std::string& image,
		UINT16 frame,
		UINT8 kind);

	// travnik: Apply sector type/tags specificity and fallbackProfile.
	static const ContainerLootData::LootProfile* FindProfileForSector(
		const std::vector<ContainerLootData::LootProfile>& profiles,
		UINT8 tileset,
		UINT16 usIndex,
		const std::string& image,
		UINT16 frame,
		UINT8 kind,
		const std::string& sectorType,
		const std::vector<std::string>& sectorTags);
};

#endif
