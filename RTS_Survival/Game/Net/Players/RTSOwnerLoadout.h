#pragma once

#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

class UDeckCardCatalog;
class UUnitVariantDataAsset;
class UTrainingLayoutDataAsset;

/** @brief Resolve faction layout slots and the selected tank class without mutating shared spawn tables. */
struct FRTSOwnerLoadout
{
	FRTSCoopChoices Choices;
	FTrainingOption Support;
	FTrainingOption Armour;
	TSoftClassPtr<AActor> TankClass;
	bool bGranted = false;
	bool Resolve(const UDeckCardCatalog& Catalog, const UUnitVariantDataAsset& Variants);
	static const FRTSOwnerLoadout* Find(const UObject* Context, int32 Owner);
	static bool Install(UWorld& World);
	void GrantStart(UWorld& World, uint8 Owner);
};
