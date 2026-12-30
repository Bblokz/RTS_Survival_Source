#pragma once

#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "PDMergeGiftsTestSoldier.generated.h"

/** @brief Gives an automation-only world a soldier with native health, ownership and weapon collision. */
UCLASS(NotPlaceable, Transient, NotBlueprintable)
class APDMergeGiftsTestSoldier : public ASquadUnit
{
	GENERATED_BODY()

public:
	APDMergeGiftsTestSoldier(const FObjectInitializer& ObjectInitializer);
	void Prepare(uint8 OwningPlayerId, float Health);
};
