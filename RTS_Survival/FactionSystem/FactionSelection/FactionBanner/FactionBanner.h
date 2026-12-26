// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "FactionBanner.generated.h"

/**
 * @brief Place this actor in the faction selection map so Blueprint banners can react to the current faction.
 */
UCLASS()
class AFactionBanner : public AActor
{
	GENERATED_BODY()

public:
	AFactionBanner();

	/** @brief Shows the logo of the faction in the team colour the player picked. */
	void ShowFaction(ERTSFaction CurrentFaction);

	UFUNCTION(BlueprintImplementableEvent, Category = "Faction Selection")
	void BP_OnFactionChanged(ERTSFaction CurrentFaction);
};
