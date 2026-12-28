// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AsyncTickActorComponent.h"
#include "TrackLinkPath.h"
#include "TrackSuspensionSolver.h"
#include "TrackSuspensionComponent.generated.h"

class AController;
class APawn;
class USkeletalMeshComponent;
class UTrackPhysicsMovement;
class UTrackSuspensionSubsystem;
namespace Chaos
{
	class FRigidBodyHandle_Internal;
}

/**
 * @brief Lets the hull of a tracked vehicle ride on sprung wheels that follow the ground, instead of sliding on the rigid
 * spheres of its physics asset. The physics asset must keep clear of the ground at rest.
 * @note Vehicles get it by themselves when their chassis mesh has UTrackRunningGearData; InitTrackedTank starts it and
 * UTrackPhysicsMovement keeps steering the vehicle.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UTrackSuspensionComponent : public UAsyncTickActorComponent
{
	GENERATED_BODY()

public:
	UTrackSuspensionComponent();

	/**
	 * @brief Reads the wheels from the mesh and starts to carry the hull.
	 * @param ChassisMesh Simulating mesh with the axle bones.
	 * @param Movement Drives the vehicle and takes the ground plane from here.
	 */
	void InitTrackSuspension(USkeletalMeshComponent* ChassisMesh, UTrackPhysicsMovement* Movement);

	/** @return The running gear at the size of this vehicle; no axles when the chassis has no track links. */
	const FTrackRunningGearLayout& GetLayout() const { return M_Layout; }

	/**
	 * @brief Copies the ground under the wheels for the anim instance.
	 * @param OutSamples First the left side from front to back, then the right side.
	 */
	void CopyGroundSamples(TArray<FTrackGroundSample>& OutSamples) const;

	/**
	 * @brief The engine works all bones out again after the physics, and sends them to the renderer, to put the
	 * simulated hull in the pose. The hull is the only body and the mesh already follows it, so nothing changes by it.
	 * It also holds the lock of the physics scene meanwhile, and the game thread waits for that when it moves vehicles.
	 */
	void UpdatePhysicsBlending(bool bLeavesOutBlending) const;

	// ---- Guest of a networked game: the host puts the hull in place and only sends where it is and its heading. The
	// springs do nothing then; the ground is looked up for the wheels and to lean the hull with it.
	/** @return True while the host moves this hull over the ground; not when it is carried. */
	bool GetIsPlacedByHostNow() const;
	bool GetIsPlacedByHost() const { return bM_IsPlacedByHost; }
	/** Call with the physics thread kept out: from then on only the game thread, or only the physics thread, uses the samples. */
	void SetIsPlacedByHost(bool bIsPlacedByHost);
	/** @return False when this hull does not simulate, so that nothing would turn it back up. */
	bool TryStartRighting();
	void ReadPlacedHull();
	void RefreshGroundOfPlacedHull_AnyThread(float DeltaTime);
	/** Leaves the heading as the host sent it. */
	void LeanPlacedHull(float DeltaTime);

	// ---- Physics thread
	/** @return False while the hull hangs in the air or before the first step. */
	bool TryGetGroundNormal(FVector& OutGroundNormal) const;
	/** @return From the centre of mass to where the tracks pull the hull. */
	FVector GetDriveForceOffset() const;

	/** @return The part of the vehicle's weight the springs carried in the last step: 1 at rest, 0 when they do nothing. */
	float GetCarriedShare() const { return M_CarriedShare.Load(); }
	void Solve_AnyThread(float DeltaTime);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void AsyncTick(float DeltaTime) override;

private:
	// Both come from the chassis mesh.
	FTrackRunningGearLayout M_Layout;
	FTrackSuspensionTuning M_Tuning;

	// How far (cm) a corner of the path may lie off the vehicle's height and still count as reached; corners float over
	// dips. Above 0 the vehicle also measures the way to its goal along the ground instead of in 3D.
	UPROPERTY(EditDefaultsOnly, Category = "Running gear", meta = (AllowPrivateAccess = "true"))
	float M_PathPointHeightTolerance = 100.f;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> M_ChassisMesh;

	UPROPERTY()
	TObjectPtr<UTrackPhysicsMovement> M_Movement;

	UPROPERTY()
	TObjectPtr<UTrackSuspensionSubsystem> M_Subsystem;

	// ---- Physics thread only, once started
	FTrackSuspensionSolver M_Solver;
	TArray<FVector> M_AxleLocations;
	TArray<FTrackGroundSample> M_Samples;
	// When the ground under each wheel was looked up, on the clock of this component.
	TArray<double> M_SampleSeconds;
	TAtomic<float> M_CarriedShare{0.f};
	FTrackGroundMemory M_LeftGroundMemory;
	FTrackGroundMemory M_RightGroundMemory;
	double M_SolvedSeconds = 0.0;
	FTrackSuspensionResult M_Result;
	bool bM_IsSolverReady = false;
	bool bM_HasFreshResult = false;
	bool bM_CarriesHull = false;
	// Set while the springs do not carry the hull although it does not fall: it lies on something the ground rays do not see.
	bool bM_LooksForSolidGround = false;
	float M_BadlyCarriedSeconds = 0.f;
	double M_StopLookingSeconds = 0.0;

	// What the hull itself runs into, without units; read once at the start.
	TEnumAsByte<ECollisionChannel> M_HullChannel = ECC_WorldDynamic;
	FCollisionResponseContainer M_SolidGroundResponses;

	// ---- Guest of a networked game only
	bool bM_IsPlacedByHost = false;
	// False until the hull leans with the ground it stands on now.
	bool bM_HasLean = false;
	FVector M_LeanNormal = FVector::UpVector;
	FTrackHullState M_PlacedHull;
	// The simulated body in the space of the mesh.
	FTransform M_HullBody = FTransform::Identity;

	TAtomic<bool> bM_IsStarted{false};
	// Above 0 while the hull is turned back up.
	TAtomic<float> M_RightingSecondsLeft{0.f};
	// Physics thread only.
	float M_RightingRate = 0.f;

	mutable FCriticalSection M_SharedSamplesLock;
	TArray<FTrackGroundSample> M_SharedSamples;

	/** Switches it on for the path following of this vehicle only, now and for every later controller. */
	/**
	 * The hull spheres of a sprung vehicle sit as high as its lower hull. A part that travels along with physics collision
	 * would overlap them and push the hull on and on; shots and traces still hit the part afterwards.
	 */
	void StopPartsFromPushingHull(const USkeletalMeshComponent& ChassisMesh) const;
	void InitMeasuringAlongGround();
	UFUNCTION()
	void OnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	bool ReadRunningGear(const USkeletalMeshComponent& ChassisMesh);
	bool ReadAxleLocations(const USkeletalMeshComponent& ChassisMesh);
	void ReadSolidGround(const USkeletalMeshComponent& ChassisMesh);
	/**
	 * @brief The rays look for ground in the landscape channel, as all vehicles do. A floor or bridge that is not in that
	 * channel holds the hull up by its collision spheres; the rays look for whatever the hull runs into then.
	 */
	void UpdateSolidGroundSearch(const FTrackHullState& Hull, float DeltaTime);
	void InitSolver(const FVector& CentreOfMass);
	void ShareGroundSamples();
	bool GetMustCarryHull(const Chaos::FRigidBodyHandle_Internal& RigidBody) const;
	bool RefreshGroundSamples(const FTrackHullState& Hull, float DeltaTime);
	/** Takes the ground another wheel of this side found here, or looks it up with a ray. */
	void RefreshGroundSample(const int32 PointIndex, const FVector& ContactPoint, const double OldestSeconds);
	FTrackGroundSample TraceGround(const FVector& ContactPoint);
	void HoldParkedHull(Chaos::FRigidBodyHandle_Internal& RigidBody) const;
	/** Turns a hull on its side back over the shortest way, with its weight still on whatever it lies on. */
	void RightHull(const Chaos::FRigidBodyHandle_Internal& RigidBody, float DeltaTime);
};
