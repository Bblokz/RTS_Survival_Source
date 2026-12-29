// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackSuspensionSolver.h"
#include "TowedCarriageSolver.h"
#include "TowedCarriageComponent.generated.h"

class UPoseableMeshComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class USkinnedMeshComponent;

/** How one wheel stands, in centimetres and radians at the size of the mesh. */
struct FTowedWheelState
{
	float Deflection = 0.f;
	float SteerAngle = 0.f;
	double RollAngle = 0.0;
};

/**
 * @brief Rolls a gun on its own wheels. On the hook of a truck the gun is a rigid body on springs; pushed by its crew only
 * the wheels follow the ground. The guns whose mesh has UTowedCarriageData get it by themselves when they begin play.
 * @note Runs on every machine of a match by itself: nothing of it is sent.
 */
UCLASS()
class RTS_SURVIVAL_API UTowedCarriageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTowedCarriageComponent();

	/**
	 * @brief Adds the component to a gun whose mesh describes its carriage.
	 * @param Gun Owner; its root is moved while it is towed.
	 * @param Mesh Mesh with the wheels.
	 * @return Null for a gun without a carriage: that one keeps the old sway.
	 */
	static UTowedCarriageComponent* SetupOn(AActor& Gun, USkeletalMeshComponent& Mesh);

	/** @return False when RTS.TowPhysics 0 puts the old sway back, to compare the two. */
	static bool GetIsSwitchedOn();

	/** Call every frame the gun hangs on a hook. */
	void KeepTowing();
	void EndTow();
	/** Call when the gun is hooked on. */
	void StartTow();
	/** Call when the collision of the gun is set up again: a new owner does that, also while it is towed. */
	void OnGunCollisionReset();
	bool GetIsTowing() const { return bM_IsTowing; }
	/** @return True while the gun hangs on the hook by its muzzle, so that a barrel that aims would leave the hook. */
	bool GetIsHookedByMuzzle() const;

	/** @return The carriage in the space of the mesh; the wheel states have its order: left and right per axle. */
	const FTowedCarriageLayout& GetMeshLayout() const { return M_MeshLayout; }
	TConstArrayView<FTowedWheelState> GetWheelStates() const { return M_Wheels; }
	const FTowedCarriageSolver& GetSolver() const { return M_Solver; }
	/** @return The mesh the wheels are on: the gun itself, or the travelling carriage under it. */
	USkinnedMeshComponent* GetWheelMesh() const;
	/** @return How high the gun stands on a travelling carriage; 0 for a gun on its own wheels. */
	float GetHeightOnCarriage() const { return M_HeightOnCarriage; }

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FGroundSpot
	{
		FTrackGroundSample Sample;
		// Where the ray went down.
		FVector2D Looked = FVector2D::ZeroVector;
		double Seconds = -UE_DOUBLE_BIG_NUMBER;
	};

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> M_Mesh;

	// Only for a gun without wheels of its own.
	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> M_TravelCarriage;
	// How high the gun stands on it; 0 for a gun on its own wheels.
	float M_HeightOnCarriage = 0.f;

	FTowedCarriageLayout M_MeshLayout;
	// At the size of this gun.
	FTowedCarriageLayout M_Layout;
	FTowedCarriageTuning M_Tuning;
	FTowedCarriageSolver M_Solver;
	TArray<FTowedWheelState> M_Wheels;
	TArray<FGroundSpot> M_Ground;
	// Wheels that carry weight, in the order of the solver.
	TArray<int32> M_CarryingWheels;
	TArray<FTrackGroundSample> M_SolverSamples;
	float M_Scale = 1.f;

	bool bM_IsTowing = false;
	// Parts of the gun that count as ground when it does not hang on a hook.
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_PartsThatAreGround;
	uint64 M_LastTowedFrame = 0;
	FVector M_LastHook = FVector::ZeroVector;
	float M_LastTruckYaw = 0.f;
	float M_LastDeltaTime = 0.f;
	float M_LastHookSpeed = 0.f;
	// Direction in which the gun trails, in the space of the truck.
	FVector M_BackwardsInTruck = FVector::BackwardVector;
	float M_RestingSeconds = 0.f;

	bool bM_HasLastGunTransform = false;
	FTransform M_LastGunTransform = FTransform::Identity;
	bool bM_AreWheelsSettled = false;

	void InitCarriage(const USkeletalMeshComponent& Mesh, const FTowedCarriageLayout& Layout, const FTowedCarriageTuning& Tuning);
	void AddTravelCarriage(AActor& Gun, USkeletalMesh& CarriageMesh, float Height);
	void ShowTravelCarriage(bool bShow) const;
	void PoseTravelCarriage() const;
	/** @return True for a gun on the hook of a truck on the machine of a guest, where nobody calls KeepTowing. */
	bool GetIsTowedOnGuest() const;
	/** @return The time in which the hook went this far. */
	float GetHookSeconds(float HookStep, float DeltaTime);
	/** @return False when the gun hangs on nothing. */
	bool TryGetHook(FVector& OutHook, const AActor*& OutTruck) const;
	void TickTow(float DeltaTime);
	void PlaceGun() const;
	void TraceTow(const FTowHookMotion& Motion, float DeltaTime) const;
	/** @brief A gun on the hook is no ground for the trucks around it, least of all for the one that pulls it. */
	void SetIsTowing(bool bIsTowing);
	void StopBeingGround();
	void BeginTow(const FVector& Hook, const AActor& Truck);
	void SampleGroundForSolver(float TopHeight);
	bool GetIsAtRest(const FVector& Hook, float DeltaTime);

	void TickWheels(float DeltaTime);
	/**
	 * @brief Turns a wheel by the way it went and puts it on the ground under it.
	 * @param WheelIndex Left and right per axle.
	 * @param Gun Where the gun is now.
	 * @param bHasMoved Off when there is no earlier place to roll from.
	 * @param DeltaTime Length of the frame.
	 * @return Whether the wheel still goes up or down.
	 */
	bool UpdateWheel(int32 WheelIndex, const FTransform& Gun, bool bHasMoved, float DeltaTime);
	void UpdateSteering(FTowedWheelState& Wheel, const FVector& Travel, const FTransform& Gun) const;

	const FTowedCarriageAxle& GetAxle(const int32 WheelIndex) const { return M_Layout.Axles[WheelIndex / 2]; }
	const FVector& GetWheelCentre(int32 WheelIndex) const;
	const FTrackGroundSample& LookUpGround(int32 WheelIndex, const FVector& Contact, float TopHeight);
	FTrackGroundSample TraceGround(const FVector& Contact, float TopHeight) const;
};
