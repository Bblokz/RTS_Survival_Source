// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "Misc/Optional.h"
// ChassisAnimInstance.h uses timers without including them.
#include "TimerManager.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/WheeledAnimationInstance/WheeledAnimationInstance.h"
#include "TrackLinkPath.h"
#include "TrackSuspensionSolver.h"
#include "SprungWheelAnimInstance.generated.h"

class USkeletalMesh;
class UTrackSuspensionComponent;

/** The last pose update, in mesh centimetres and radians. Rolled distance is signed. */
struct FSprungWheelState
{
	FName Bone;
	float Deflection = 0.f;
	float SteerAngle = 0.f;
	double RolledDistance = 0.0;
};

/** The hull's movement since the last update, in mesh centimetres and radians, with positive yaw toward +Y. */
struct FSprungWheelMotion
{
	FVector2D PivotTravel = FVector2D::ZeroVector;
	double Yaw = 0.0;

	/**
	 * @brief Puts the pivot among the rigid wheels, or between the ends for an all-steered hull.
	 * @param AxleX The midpoint X of each axle in layout order.
	 * @param NumRoadAxles The number of rigid axles at the front of that list.
	 * @return Pivot X in mesh centimetres.
	 */
	static double GetPivotX(TConstArrayView<double> AxleX, int32 NumRoadAxles);

	/**
	 * @brief Aims this wheel along its curve while keeping its steering lock through a pivot turn.
	 * @param Offset XY of the wheel relative to the pivot.
	 * @param MaxSteerAngle The steering lock in radians.
	 * @param PreviousAngle The pose to hold when there is too little movement to infer steering.
	 * @return The desired steering angle in radians, before smoothing.
	 */
	float GetSteerAngle(const FVector2D& Offset, float MaxSteerAngle, float PreviousAngle) const;

	/**
	 * @brief Projects this wheel's movement onto the direction the tyre can roll.
	 * @param Offset XY of the wheel relative to the pivot.
	 * @param SteerAngle The wheel's current steering angle in radians.
	 * @return Signed distance in mesh centimetres.
	 */
	double GetRolledDistance(const FVector2D& Offset, float SteerAngle) const;
};

/** Snapshots the suspension on the game thread so wheel updates and poses can run on a worker. */
class FSprungWheelAnimProxy : public FAnimInstanceProxy
{
public:
	explicit FSprungWheelAnimProxy(UAnimInstance* Instance);

	/**
	 * @brief Resolves the reference poses once so the worker needs no skeletal mesh access.
	 * @param SkeletalMesh Mesh with the wheel bones.
	 * @param Layout Wheel order, steering lock and suspension travel.
	 */
	void InitRunningGear(const USkeletalMesh& SkeletalMesh, const FTrackRunningGearLayout& Layout);
	void CopyWheelStates(TArray<FSprungWheelState>& OutStates) const;

protected:
	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual void UpdateAnimationNode(const FAnimationUpdateContext& Context) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	struct FMontageSlot
	{
		FName Name;
		FSlotNodeWeightInfo Weight;
	};

	/** Holds everything needed to pose one wheel against its reference parent. */
	struct FWheel
	{
		int32 BoneIndex = INDEX_NONE;
		FTransform RestPose;
		FTransform ParentRestPose;
		FVector RestContact;
		FVector2D PivotOffset;
		float Radius = 0.f;
		bool bSteered = false;
		FSprungWheelState State;
	};

	// Same order as the ground samples: left by layout order, then right.
	TArray<FWheel> M_Wheels;
	TArray<FTrackGroundSample> M_GroundSamples;
	float M_MaxCompression = 0.f;
	float M_MaxDroop = 0.f;
	float M_MaxSteerAngle = 0.f;
	double M_PivotX = 0.0;
	double M_UpdateSeconds = 0.0;
	double M_LastPoseSeconds = 0.0;
	FTransform M_LastPosedTransform = FTransform::Identity;
	bool bM_HasPose = false;

	// Weights belong to the same montage snapshot that the engine uses to extract poses.
	TArray<FMontageSlot> M_MontageSlots;
	TArray<FName> M_RegisteredMontageSlots;

	TOptional<FSprungWheelMotion> GetMotion(double Scale, double ElapsedSeconds) const;
	void UpdateWheels(const FSprungWheelMotion& Motion, float StepSeconds, double Scale);
	float GetWantedDeflection(const FWheel& Wheel, int32 WheelIndex, double Scale) const;
	void UpdateMontageSlot(FName SlotName, float GlobalWeight);
	void EvaluateMontageSlots(FPoseContext& Output);
};

/**
 * @brief Installed on a chassis with a wheeled running gear layout. The inherited wheeled Blueprint initialization
 * still sets up the chassis effects, while the proxy poses the wheels from hull motion and suspension samples.
 */
UCLASS()
class RTS_SURVIVAL_API USprungWheelAnimInstance : public UWheeledAnimationInstance
{
	GENERATED_BODY()

public:
	/** Game thread only. Waits for any parallel pose and copies the left wheels by layout order, then the right. */
	void CopyWheelStates(TArray<FSprungWheelState>& OutStates) const;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeInitializeAnimation() override;

private:
	friend class FSprungWheelAnimProxy;
	/** SetupVehicle adds the suspension after this instance, so it is looked up until it is there. */
	const UTrackSuspensionComponent* FindSuspension();

	TWeakObjectPtr<const UTrackSuspensionComponent> M_Suspension;
};
