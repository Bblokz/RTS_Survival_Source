// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class URTSRequirement;
enum class EBuildingExpansionType : uint8;
enum class ESquadSubtype : uint8;
enum class ETankSubtype : uint8;
struct FTrainingLayoutBuilding;
struct FTrainingOption;

/** What the HQ and the buildings of a player with a Shield rail base offer. The menus themselves are the usual ones. */
namespace ShieldRailMenus
{
	/** @return The Depot menu: Buildings, Defenses, Rail, Barriers and Support. */
	const FTrainingLayoutBuilding& GetHeadquartersLayout();
	/** @return What a building trains; null for a building that trains nothing. */
	const FTrainingLayoutBuilding* FindProductionLayout(EBuildingExpansionType Building);
	/** @return The entries of the Depot menu that the training menu has no time and requirement for yet. */
	TArray<EBuildingExpansionType> GetDepotEntries();
	/** @return Squads the training menu may not know yet, with how long they train. */
	TArray<TPair<ESquadSubtype, int32>> GetSquadSeconds();
	/** @return The same for tanks. */
	TArray<TPair<ETankSubtype, int32>> GetTankSeconds();
	/** @return What has to stand before something can be picked; null when nothing has to. */
	URTSRequirement* CreateRequirement(const FTrainingOption& Option, UObject* Outer);
}
