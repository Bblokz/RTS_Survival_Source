// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"

#include "WarsawGrainTruck.generated.h"

class UWarsawTrucksPart;

/**
 * @brief A Harvest grain truck. Captured like any surrendering truck, but it pays no resources and does not look for a
 * drop-off: UWarsawTrucksPart tells it where to drive, and may change its mind at any time.
 * It stays in the base class's "surrendered" state on purpose, so the supply run of the base never starts.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawGrainTruck : public ASurrenderingCargoTruck
{
	GENERATED_BODY()

public:
	AWarsawGrainTruck(const FObjectInitializer& ObjectInitializer);

	/** @brief Drives to a place; the same place again changes nothing. */
	void DriveTo(const FTransform& Goal);
	void Stop();

	/** @brief Repeats lost orders. @return True when the truck stands at its goal. */
	bool StepDrive(float Seconds);

	// Destroyed grain leaves nothing to pick up.
	virtual bool GetDropsConvoyCargoCache() const override { return false; }

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnTaken(ASurrenderingCargoTruck* Truck);

	UFUNCTION()
	void OnGone(ASurrenderingCargoTruck* Truck);

	void Order();
	void WatchProgress(float Seconds);

	FTransform M_Goal;
	bool bM_HasGoal = false;
	int32 M_Orders = 0;
	float M_StuckSeconds = 0.f;
	FVector M_LastPlace = FVector::ZeroVector;
};
