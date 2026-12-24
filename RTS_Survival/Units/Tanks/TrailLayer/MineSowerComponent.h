// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/TrailLayer/TowedTrailLayerComponent.h"
#include "MineSowerComponent.generated.h"

class AFieldMine;

/**
 * @brief Seed Drill of the Harvest T-70: sows field mines behind the vehicle while it drives forward.
 * The mines are ordinary AFieldMine Blueprints, so trigger, damage, ownership and concealment follow the mine rules.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UMineSowerComponent : public UTowedTrailLayerComponent
{
	GENERATED_BODY()

public:
	UMineSowerComponent();

	/** @return Mines of this vehicle that have not gone off yet. */
	int32 GetStandingMineCount() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnLayingStarted() override;
	virtual bool DropAt(const FTransform& GroundTransform, uint8 OwningPlayer) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mine Sower")
	TSubclassOf<AFieldMine> MineClass;

	// Mines land alternately this far left and right of the vehicle's track.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mine Sower", meta = (ClampMin = "0.0"))
	float SideOffsetCm = 60.f;

	// When one more would stand, the vehicle's oldest mine is taken away.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mine Sower", meta = (ClampMin = "1"))
	int32 MaxStandingMines = 12;

	// Component that shows the mines in the hopper; hidden from the start of a sowing run until RefillSeconds later.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mine Sower")
	FName LoadComponentName = TEXT("SeedLoad");

	// Keep equal to the ability's cooldown.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mine Sower", meta = (ClampMin = "0.1"))
	float RefillSeconds = 60.f;

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<AFieldMine>> M_StandingMines;

	UPROPERTY()
	TWeakObjectPtr<USceneComponent> M_LoadComponent;

	FTimerHandle M_RefillTimer;

	void ShowLoad();
	void RemoveOldestMinesAboveLimit();
};
