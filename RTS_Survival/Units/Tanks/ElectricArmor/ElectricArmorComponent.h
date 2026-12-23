// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"

#include "ElectricArmorComponent.generated.h"

class ASquadUnit;
class ATankMaster;
class UAddOnArmorPanelsComponent;
enum class EArmorPlate : uint8;

/**
 * @brief Charged copper plates (the KV-5 "Kontur"): add it to a tank Blueprint next to the add-on armour panels.
 * A HEAT hit that penetrates a side spends one stored charge and loses most of its damage; charges come back one by
 * one. While a charge is stored, hostile infantry close to the hull is shocked and slowed. Server only.
 */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UElectricArmorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UElectricArmorComponent();

	/**
	 * @brief Lets the plates break up a HEAT jet that would otherwise penetrate.
	 * @param PlateHit The armour plate the shell resolved to.
	 * @param HitLocation World location of the impact; picks the side of a turret plate that covers sides and rear.
	 * @return Multiplier for the hit's damage; 1 when nothing was discharged.
	 */
	float TryDischargeAgainstHeat(EArmorPlate PlateHit, const FVector& HitLocation);

	int32 GetStoredCharges() const { return M_StoredCharges; }
	int32 GetDischargeCount() const { return M_DischargeCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// TUNABLE, untested proposals.
	UPROPERTY(EditDefaultsOnly, Category = "ElectricArmor|Charges", meta = (ClampMin = "1"))
	int32 M_MaxCharges = 3;

	UPROPERTY(EditDefaultsOnly, Category = "ElectricArmor|Charges", meta = (ClampMin = "0.1", Units = "Seconds"))
	float M_SecondsPerCharge = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "ElectricArmor|Charges", meta = (ClampMin = "0", ClampMax = "1"))
	float M_HeatDamageMultiplier = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "ElectricArmor|Infantry", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_ShockReachCm = 500.f;

	// Basic infantry has 160 health.
	UPROPERTY(EditDefaultsOnly, Category = "ElectricArmor|Infantry", meta = (ClampMin = "0"))
	float M_ShockDamagePerSecond = 8.f;

	UPROPERTY(EditDefaultsOnly, Category = "ElectricArmor|Infantry", meta = (ClampMin = "0.05", Units = "Seconds"))
	float M_ShockIntervalSeconds = 0.5f;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Tank;

	UPROPERTY()
	TWeakObjectPtr<UAddOnArmorPanelsComponent> M_Panels;

	FRTSVehicleFootprint M_Footprint;
	FTimerHandle M_ChargeTimer;
	FTimerHandle M_ShockTimer;
	int32 M_StoredCharges = 0;
	int32 M_DischargeCount = 0;

	void BeginPlay_FindHullPanels();
	void BeginPlay_InitTimers();
	bool GetIsValidTank() const;
	bool GetIsValidPanels() const;

	/** @return True when the plate is a side wall whose copper plates are still there. */
	bool GetIsCoveredByLivePlates(EArmorPlate PlateHit, const FVector& HitLocation) const;
	void RestoreCharge();
	void ShockNearbyInfantry();
	void CollectHostileSoldiersInReach(uint8 HostileMask, TArray<ASquadUnit*>& OutSoldiers) const;
	bool GetIsInReach(const ASquadUnit& Soldier, const FVector2D& HullCenter, const FVector2D& Forward) const;
};
