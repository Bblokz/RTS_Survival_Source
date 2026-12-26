// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AOEBehaviourComponent/RadiusAOEBehaviourComponent/RepairAura/RadiusRepairAura.h"
#include "RTS_Survival/RTSComponents/AOEBehaviourComponent/RadiusAOEBehaviourComponent/RepairAura/RepairCrane/RepairCraneMotion.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "VehicleRepairCraneComponent.generated.h"

class ATankMaster;
class UStaticMeshComponent;

/**
 * @brief Repair aura of a crane truck: repairs the damaged vehicles in range while the truck stands still, turns the
 * crane to the closest one, lowers its load and keeps the load hanging plumb.
 * @note Blueprint: static mesh components tagged CraneSlew (on the hull), CraneRope and CraneGrab (both on the slew
 * part, at their rest pose) as for UBxpCraneRigComponent, and optionally CraneJacks (on the hull, feet on the ground).
 * @note Clients of a networked match run no aura; their crane finds the closest damaged vehicle by itself.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UVehicleRepairCraneComponent : public URadiusRepairAura
{
	GENERATED_BODY()

public:
	UVehicleRepairCraneComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/** @return Whether the truck has stood long enough to repair. */
	bool GetIsStanding() const { return bM_IsStanding; }
	/** @return The vehicle the crane points at, or null. */
	AActor* GetRepairTarget() const { return M_RepairTarget.Get(); }

protected:
	virtual void BeginPlay() override;
	virtual bool IsValidTarget(AActor* ValidActor) const override;
	virtual void OnTickComponentsInRange(const TArray<UBehaviourComp*>& BehaviourComponentsInRange) override;

	// Slew angle straight behind the truck is 180. The crane never points nearer to the nose than this.
	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "0", ClampMax = "180", Units = "Degrees"))
	float M_MinAngleFromNose = 58.f;

	// Slew angle while parked without work, Unreal yaw.
	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (Units = "Degrees"))
	float M_ParkedYaw = -152.f;

	// Slew angle on the road: the load hangs behind the bed and stays inside the truck's width.
	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (Units = "Degrees"))
	float M_DrivingYaw = -168.f;

	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "1"))
	float M_SlewDegreesPerSecond = 24.f;

	// How far the load goes down over the vehicle under repair.
	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_WorkDropCm = 45.f;

	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "1"))
	float M_HoistCmPerSecond = 40.f;

	// Lift of the jack feet for driving, and how fast they move.
	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_JackLiftCm = 34.f;

	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "1"))
	float M_JackCmPerSecond = 40.f;

	// A truck that drove must have stood still this long before it repairs.
	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "0", Units = "Seconds"))
	float M_SecondsStillBeforeRepair = 1.f;

	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "0"))
	float M_SwingDamping = 1.4f;

	UPROPERTY(EditDefaultsOnly, Category = "Repair Crane", meta = (ClampMin = "0", ClampMax = "45", Units = "Degrees"))
	float M_MaxSwingDeg = 4.f;

private:
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Truck;
	bool GetIsValidTruck() const;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_SlewMesh;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_RopeMesh;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_LoadMesh;

	// Optional: a crane truck without jacks has none.
	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_JackMesh;

	// Vehicle the crane works on; it keeps it until the vehicle is repaired or out of range.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_RepairTarget;

	float M_SecondsSinceTargetSeen = 0.f;
	float M_SecondsSinceStandingCheck = 0.f;
	FVehicleStandStill M_StandStill;
	// A new truck counts as standing, so its crane does not swing about first.
	bool bM_IsStanding = true;
	bool bM_IsConnectedClient = false;

	FRepairCraneSwing M_Swing;
	FVector M_RopeTop = FVector::ZeroVector;
	FQuat M_LoadRestRotation = FQuat::Identity;
	FVector M_JackRestLocation = FVector::ZeroVector;
	float M_RestRopeLengthCm = 0.f;
	// See RepairCraneMotion: 0 to 360 from the nose.
	float M_SlewAngle = 0.f;
	float M_DropCm = 0.f;
	float M_JackCm = 0.f;

	bool BeginPlay_FindParts();
	bool GetHasParts() const;

	void UpdateStanding(float DeltaTime);
	void UpdateTarget(float DeltaTime);
	/** @brief Keeps the present target while it is a candidate, else takes the closest one. */
	void PickTarget(const TArray<AActor*>& Candidates);
	TArray<AActor*> NetCopy_FindDamagedVehicles() const;

	float GetWantedSlewAngle() const;
	void MoveParts(float DeltaTime);
	void UpdateSwing(float DeltaTime);
	void ApplyPose() const;
	/** @brief A crane that hangs still only has to look for work now and then. */
	void UpdateTickRate();
	float GetRopeLength() const;
};
