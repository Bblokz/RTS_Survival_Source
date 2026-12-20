#pragma once

#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

class UDeckCardCatalog;
class UUnitVariantDataAsset;
class UTrainingLayoutDataAsset;

/** @brief Resolve faction layout slots and the selected unit classes without mutating shared spawn tables. */
struct FRTSOwnerLoadout
{
	FRTSCoopChoices Choices;
	FTrainingOption Support;
	FTrainingOption Armour;
	// Chosen variants only, keyed as the spawner keys its units.
	TMap<FTrainingOption, TSoftClassPtr<AActor>> Classes;
	bool bGranted = false;
	bool Resolve(const UDeckCardCatalog& Catalog, const UUnitVariantDataAsset& Variants);
	static const FRTSOwnerLoadout* Find(const UObject* Context, int32 Owner);
	static bool Install(UWorld& World);
	void GrantStart(UWorld& World, uint8 Owner);
};
