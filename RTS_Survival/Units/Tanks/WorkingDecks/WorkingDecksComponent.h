// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/FoldingWingRowComponent.h"
#include "WorkingDecksComponent.generated.h"

class ACPPTurretsMaster;

/**
 * @brief Folds the working decks of a mortar carrier out while it stands still and its mortar has work, and in when it
 * drives. Looks only: it never delays a shot. The host decides, the clients' copies follow as for every folding row.
 * @note SET IN BP: M_Animations (mesh tag and open animation) and the tag of the mortar's child actor component.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UWorkingDecksComponent : public UFoldingWingRowComponent
{
	GENERATED_BODY()

public:
	UWorkingDecksComponent();

	/** Optional, from the mortar's fire event: opens the decks for shots without a target actor (attack ground). */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Working Decks")
	void OnMortarFired();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Component tag of the child actor component that spawns the mortar.
	UPROPERTY(EditDefaultsOnly, Category = "Working Decks")
	FName M_MortarTag = TEXT("MortarTurret");

	// How long the decks stay out after the last target or shot, so they do not flap between two targets.
	UPROPERTY(EditDefaultsOnly, Category = "Working Decks", meta = (ClampMin = "0.0", Units = "Seconds"))
	float M_StayOpenSeconds = 12.f;

	FTimerHandle M_CheckTimer;
	FVehicleStandStill M_VehicleStandStill;
	float M_SecondsOfWorkLeft = 0.f;

	void CheckWork();
	/** @return Null while the child actor has not spawned yet, which is normal in the first frames. */
	const ACPPTurretsMaster* FindMortarTurret() const;
};
