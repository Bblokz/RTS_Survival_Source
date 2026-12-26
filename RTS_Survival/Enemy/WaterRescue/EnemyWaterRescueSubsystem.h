// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "EnemyWaterRescueSubsystem.generated.h"

class ATankMaster;

/**
 * @brief Puts enemy tanks that got into a river or harbour back on the bank. The bed is drivable ground without a way
 * out, so such a tank would drive along under water and end there. Works on the flat water planes of a level; a map
 * without them costs nothing. Runs in solo and on the co-op host.
 */
UCLASS()
class RTS_SURVIVAL_API UEnemyWaterRescueSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * @brief The surface of the water that covers a place.
	 * @param Place Any point, for example the location of a tank.
	 * @param OutSurfaceZ Height of that surface; only set when the place is under water.
	 * @return Whether the place is under water.
	 */
	bool GetIsUnderWater(const FVector& Place, double& OutSurfaceZ) const;

private:
	// Bounds of the water planes. They never move, so they are collected once.
	TArray<FBox> M_WaterPlanes;
	// How often each tank in the water was tried, so a next try looks at other places on the bank.
	TMap<TWeakObjectPtr<ATankMaster>, int32> M_Tries;
	FTimerHandle M_CheckTimerHandle;

	void CollectWaterPlanes(const UWorld& World);
	void CheckTanks();
	void BringAshore(ATankMaster& Tank, double SurfaceZ);
};
