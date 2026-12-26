// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WarsawGrainCargoComponent.generated.h"

class UWarsawDeathTuning;

/** @brief Put on a grain truck: when the truck dies, for whatever reason, its load falls where it stands. */
UCLASS(ClassGroup = (Warsaw), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UWarsawGrainCargoComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWarsawGrainCargoComponent();

	/** @brief An unloaded truck spills nothing. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Purple Death")
	void SetHasGrain(const bool bHasGrain) { bM_HasGrain = bHasGrain; }

	UFUNCTION(BlueprintPure, Category = "Warsaw|Purple Death")
	bool GetHasGrain() const { return bM_HasGrain; }

	/** @return True for a loaded truck of a convoy; a captured one waits for the road instead of clearing it. */
	bool GetIsOfConvoy() const;

	void SetTuning(const UWarsawDeathTuning* NewTuning) { Tuning = NewTuning; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<const UWarsawDeathTuning> Tuning;

	// How many ordinary truck loads this one carries.
	UPROPERTY(EditAnywhere, Category = "Purple Death", meta = (ClampMin = "1", ClampMax = "4"))
	int32 NumLoads = 1;

	UPROPERTY(EditAnywhere, Category = "Purple Death", meta = (DisplayName = "Has Grain"))
	bool bM_HasGrain = true;

	FDelegateHandle M_DeathHandle;

	void OnTruckDied();
};
