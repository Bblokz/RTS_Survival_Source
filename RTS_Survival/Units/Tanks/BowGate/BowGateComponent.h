// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Tanks/BowGate/BowGateMotion.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "RTS_Survival/Units/Tanks/VehicleOrderHold.h"
#include "BowGateComponent.generated.h"

class AAssaultTank;
class UBehaviour;
class UBehaviourComp;
class UStaticMeshComponent;

/** @brief Names, pose and times of the gate. Unreal cm, in the space of the parts' common parent. */
USTRUCT(BlueprintType)
struct FBowGateSettings
{
	GENERATED_BODY()

	// The gate goes up while this behaviour is on the vehicle.
	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate")
	TSubclassOf<UBehaviour> RaisingBehaviour;

	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate")
	FName GateTag = TEXT("BowGate");

	// Optional: the ram barrels turn on the hull, the ram rods hang on the gate's eye. Both point at each other.
	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate")
	FName RamBarrelsTag = TEXT("BowGateRamBarrels");

	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate")
	FName RamRodsTag = TEXT("BowGateRamRods");

	// Negative pitch turns the lying plate forward and up. The mesh is modelled lowered (pitch 0).
	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate", meta = (Units = "Degrees"))
	float RaisedPitch = -48.f;

	// Where the rods hold the gate, in the gate's own space.
	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate")
	FVector RamEyeOnGate = FVector(11.41, 0.0, 39.07);

	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate", meta = (ClampMin = "0.1", Units = "Seconds"))
	float RaiseSeconds = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate", meta = (ClampMin = "0.1", Units = "Seconds"))
	float LowerSeconds = 0.5f;

	// Above this speed (cm/s) the vehicle counts as driving and the gate stays down.
	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate", meta = (ClampMin = "1"))
	float DrivingSpeedCmPerSecond = 40.f;
};

/**
 * @brief Armoured plate on the bow of an assault gun that is raised while a behaviour (Ambush) runs.
 * Add it to an AAssaultTank Blueprint and tag the gate and its ram meshes. The gate stops shells only while it is up;
 * register its armour with InitArmorCalculation like any other armoured mesh.
 * A move or reverse order lowers the gate first. Turning on the spot does not: the plate is clear of the ground.
 * @note Clients of a networked match see the host's behaviours, so the gate moves there without traffic of its own.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UBowGateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBowGateComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * @brief Called by the tank when an order that drives the hull starts.
	 * @return True when the gate is still up: the order waits, the gate comes down and the order starts again.
	 */
	bool LowerBeforeHullDrives();

	/** @return 0 lowered, 1 raised. */
	UFUNCTION(BlueprintPure, Category = "Bow Gate")
	float GetRaiseAlpha() const { return M_Motion.GetAlpha(); }

	/** @return Whether shells hit the gate now. */
	UFUNCTION(BlueprintPure, Category = "Bow Gate")
	bool GetIsArmorUp() const { return M_Motion.GetIsArmorUp(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Bow Gate")
	FBowGateSettings M_Settings;

	UPROPERTY()
	TWeakObjectPtr<AAssaultTank> M_Tank;
	bool GetIsValidTank() const;

	UPROPERTY()
	TWeakObjectPtr<UBehaviourComp> M_BehaviourComponent;
	bool GetIsValidBehaviourComponent() const;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_Gate;
	bool GetIsValidGate() const;

	// Optional, together.
	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_RamBarrels;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_RamRods;

	FTimerHandle M_StateTimer;
	FVehicleStandStill M_StandStill;
	FVehicleOrderHold M_OrderHold;
	FBowGateMotion M_Motion;

	/** @return False when the Blueprint is not set up; the gate then stays down and holds no orders. */
	bool BeginPlay_FindParts();
	bool GetIsRaisingBehaviourSet() const;
	void CheckState();
	bool GetIsRaisingBehaviourActive() const;
	bool UpdateIsDriving();
	void SetWantsUp(bool bWantsUp);
	void ApplyPose() const;
	void UpdateGateCollision() const;
	void SetHoldingOrders(bool bHold);
	void StopForGood();
};
