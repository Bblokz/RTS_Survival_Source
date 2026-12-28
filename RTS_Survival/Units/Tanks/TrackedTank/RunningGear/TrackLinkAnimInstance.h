// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
// TrackedAnimationInstance.h uses timers without including them.
#include "TimerManager.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedAnimationInstance.h"
#include "TrackLinkPath.h"
#include "TrackSuspensionSolver.h"
#include "TrackLinkAnimInstance.generated.h"

class UTrackLinkAnimInstance;
class UTrackSuspensionComponent;

/** The wheels and links on one side of the vehicle: which bones they are and how far they have moved. */
struct FTrackSideGear
{
	// Indices in the mesh skeleton, front to back and along the loop.
	TArray<int32> AxleBones;
	TArray<FTransform> AxleRestPoses;
	// From the space of the mesh to that of the bone each axle and link hangs on.
	TArray<FTransform> AxleParentInverses;
	TArray<int32> LinkBones;
	FTransform LinkParentInverse;
	float SideOffset = 0.f;

	double TravelledDistance = 0.0;
	FVector LastTrackPoint = FVector::ZeroVector;
	TArray<float> Deflections;
	FTrackLoop Loop;
	TArray<FTrackLinkPose> LinkPoses;
	// Ready to copy into the pose, in the space of the parent bones: first the axles, then the links.
	TArray<FTransform> BonePoses;
};

/**
 * @brief Poses the wheels and every track link on a worker thread: the wheels stand on the ground samples of the
 * suspension and the links are laid around the wheels. An anim Blueprint of this class gives the pose of all other bones,
 * for a chassis mesh with a turret in it (T-26); without one those bones stay at rest.
 */
USTRUCT()
struct FTrackLinkAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FTrackLinkAnimProxy() = default;
	explicit FTrackLinkAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	/**
	 * @brief Looks the bones of the running gear up in the mesh.
	 * @param SkeletalMesh Mesh with the axle and link bones.
	 * @param Layout Names and sizes of the running gear.
	 */
	void InitRunningGear(const USkeletalMesh& SkeletalMesh, const FTrackRunningGearLayout& Layout);

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	static constexpr int32 NumSides = 2;

	FTrackRunningGearLayout M_Layout;
	FTrackSideGear M_Sides[NumSides];
	// From the steered wheels to the middle of the tracks; 0 without steered wheels.
	float M_SteeringBase = 0.f;
	float M_SteerAngle = 0.f;

	// Copied from the game thread before every update.
	FTransform M_HullTransform;
	TArray<FTrackGroundSample> M_GroundSamples;

	// More than one frame when a vehicle was out of view: the optimizer stops its poses there.
	double M_LastUpdateSeconds = 0.0;
	float M_SecondsSinceUpdate = 0.f;

	bool bM_HasAnimGraph = false;
	FTransform M_LastPosedTransform;
	bool bM_HasPose = false;
	bool bM_IsSettled = false;

	void InitSide(const USkeletalMesh& SkeletalMesh, int32 SideIndex);
	void InitSteering();
	/** @return How far this side moved forward over the ground. */
	float AdvanceTrack(FTrackSideGear& Side) const;
	/** Points the front wheels of a half-track along the curve it drives. @return How far they still have to turn. */
	float SteerWheels(float ForwardDistance);
	/** @return Largest distance a wheel still has to go to where the ground wants it. */
	float MoveWheels(FTrackSideGear& Side, int32 FirstSample) const;
	void PoseSide(FTrackSideGear& Side) const;
	static void CopySideToPose(const FTrackSideGear& Side, FPoseContext& Output);
};

/**
 * @brief Anim class for a tracked mesh with real links (bones T_L1.., T_R1..) in place of a sliding track texture. Set
 * it as the anim class of the chassis mesh; the vehicle Blueprint starts it like every other tracked vehicle.
 * With a UTrackSuspensionComponent on the vehicle the wheels follow the ground, without one they stay at rest height.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API UTrackLinkAnimInstance : public UTrackedAnimationInstance
{
	GENERATED_BODY()

public:
	const UTrackSuspensionComponent* GetSuspension() const { return M_Suspension; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeInitializeAnimation() override;
	virtual void NativeBeginPlay() override;
	// The links move themselves, so nothing slides over them.
	virtual bool GetUsesSlidingTrackMaterial() const override { return false; }
	virtual UMaterialInterface* ChooseTrackMaterial(UMaterialInterface* VehicleMaterial) const override;

private:
	UPROPERTY()
	TObjectPtr<UTrackSuspensionComponent> M_Suspension;

	void InitRunningGear();
};
