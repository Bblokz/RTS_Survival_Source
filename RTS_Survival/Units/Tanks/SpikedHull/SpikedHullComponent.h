// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"

#include "SpikedHullComponent.generated.h"

class ASquadUnit;
class ATankMaster;

/**
 * @brief A spiked hull (the T-34E "Dikobraz"): hostile infantry touching the hull take damage, and driving into a
 * hostile light vehicle hurts it. Add it to a tank Blueprint; all damage is dealt by the server from one timer.
 */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API USpikedHullComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USpikedHullComponent();

	/** @return Damage dealt so far to soldiers touching the hull; tests read it. */
	float GetTotalContactDamage() const { return M_TotalContactDamage; }

	/** @return Rams that hit a light vehicle so far; tests read it. */
	int32 GetRamCount() const { return M_RamCount; }

	/** @return Whether Actor carries a ram that breaks the walls only heavy tanks break otherwise. */
	static bool GetRamBreaksHeavyWalls(const AActor* Actor);

	/** @return Whether Actor carries a ram that breaks houses, and props, as a heavy tank does. */
	static bool GetRamBreaksHouses(const AActor* Actor);

	/** @return Whether this ram breaks houses; tests read it. */
	bool GetBreaksHouses() const { return bM_RamBreaksHouses; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// TUNABLE, untested balance numbers. Basic infantry has 160 health.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Infantry", meta = (ClampMin = "0"))
	float M_ContactDamagePerSecond = 25.f;

	// How far beyond the hull's collision a soldier still counts as touching it.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Infantry", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_ContactReachCm = 60.f;

	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Ram", meta = (ClampMin = "0"))
	float M_RamDamage = 120.f;

	// Gap between the hulls that still counts as a hit. Wider than a touch: vehicle steering passes other vehicles
	// about two metres off, so a tank ordered through a light vehicle would otherwise never ram it.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Ram", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_RamReachCm = 250.f;

	// Speed needed to ram a vehicle that is ahead or alongside; a parked tank rams nothing.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Ram", meta = (ClampMin = "0"))
	float M_RamMinSpeed = 100.f;

	// One vehicle is not rammed again within this time.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Ram", meta = (ClampMin = "0", Units = "Seconds"))
	float M_RamCooldownSeconds = 2.f;

	// The bow ram also breaks the walls and ruins only heavy tanks break (the Yozh). Which side's walls a tank may
	// break does not change.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Ram")
	bool bM_RamBreaksHeavyWalls = false;

	// The ram also drives through houses and crushes the props only heavy tanks crush (the flame ram). A flag of its own,
	// so the Yozh keeps going round houses.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes|Ram")
	bool bM_RamBreaksHouses = false;

	UPROPERTY(EditDefaultsOnly, Category = "Spikes", meta = (ClampMin = "0.05", Units = "Seconds"))
	float M_CheckIntervalSeconds = 0.25f;

	// A threshing drum at the bow also breaks barbed wire and hedgehogs it comes up against.
	UPROPERTY(EditDefaultsOnly, Category = "Spikes")
	bool M_bClearsObstacles = false;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Tank;

	FRTSVehicleFootprint M_Footprint;
	// Velocity at the previous check: a collision can stop the tank before the check that sees the contact.
	FVector2D M_PreviousVelocity = FVector2D::ZeroVector;
	FVector2D M_RamVelocity = FVector2D::ZeroVector;
	FTimerHandle M_CheckTimer;
	TMap<TWeakObjectPtr<ATankMaster>, float> M_NextRamSecondsByTarget;
	float M_TotalContactDamage = 0.f;
	int32 M_RamCount = 0;

	bool GetIsValidTank() const;
	void CheckSpikes();
	void DamageTouchingSoldiers(uint8 HostileMask, const FVector2D& HullCenter, const FVector2D& Forward);
	void RamLightVehicles(uint8 HostileMask, const FVector2D& HullCenter, const FVector2D& Forward);
	void TryRam(ATankMaster& Target, const FVector2D& HullCenter, const FVector2D& Forward);
	void ClearObstacles(const FVector2D& HullCenter, const FVector2D& Forward);
};
