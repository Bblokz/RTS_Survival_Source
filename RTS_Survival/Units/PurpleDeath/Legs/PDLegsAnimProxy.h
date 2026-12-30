// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "Components/SceneComponent.h"
#include "Engine/EngineTypes.h"
#include "PDLegsGrabVehicle.h"
#include "PDLegsGroundTrace.h"
#include "PDLegsSolver.h"

class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * Tells where a mesh will be drawn. Characters move before their pose is made, tank hulls and the units of a co-op guest
 * after it; for those the claws would trail one frame behind the body.
 */
class RTS_SURVIVAL_API FPDLegsPoseTiming : public TSharedFromThis<FPDLegsPoseTiming>
{
public:
	void Watch(USkeletalMeshComponent& Mesh);
	void Unwatch();

	/**
	 * @brief Call once per frame before the pose is made.
	 * @param Component Place of the mesh now.
	 * @param Seconds World time since the last call.
	 * @return Place of the mesh when this frame is drawn.
	 */
	FTransform GetDrawnTransform(const FTransform& Component, double Seconds);

private:
	void OnMoved(USceneComponent* Moved, EUpdateTransformFlags Flags, ETeleportType Teleport);

	TWeakObjectPtr<USkeletalMeshComponent> M_Mesh;
	FDelegateHandle M_Handle;
	FTransform M_LastTransform = FTransform::Identity;
	double M_LastSeconds = 0.0;
	uint64 M_LastFrame = 0;
	// The mesh was moved after its pose was made in the frame before.
	bool bM_MovesLate = false;
	bool bM_HasLast = false;
};

/** Runs the legs of one creature: looks at the ground on the game thread, solves on a worker thread, writes the bones. */
struct RTS_SURVIVAL_API FPDLegsAnimProxy : public FAnimInstanceProxy
{
	explicit FPDLegsAnimProxy(UAnimInstance* Instance);
	virtual ~FPDLegsAnimProxy() override;

	/** @return The bones of the mesh at rest, as the legs code reads them. */
	static TArray<FPDRigBone> ReadBones(const USkeletalMesh& Mesh);

	/** @return Volume of the body and the head from the shapes that the unit is hit on. */
	static TArray<FPDHullBall> ReadHull(const USkeletalMesh& Mesh, TConstArrayView<FPDRigBone> Bones);

	/** Reads the skeleton. Without a mesh the pose stays the rest pose. */
	void InitLegs(USkeletalMeshComponent* Mesh);

	/**
	 * @brief Lets the creature die, beside what it carries on its back and not on top of it.
	 * @param Mesh The mesh that this proxy moves.
	 * @param bSinksAway True when the body has to be gone after the tuned time of a squad creature.
	 * @param WorldPush Where the last hit pushed it; zero when nobody knows.
	 */
	void StartDeath(USkeletalMeshComponent* Mesh, bool bSinksAway, const FVector& WorldPush);

	/**
	 * @brief Jumps onto a vehicle and holds on to its hull. The mesh itself stays where it is until its owner moves it.
	 * @param Mesh The mesh that this proxy moves.
	 * @param Vehicle The vehicle.
	 * @return False when the creature cannot hold on there or is busy.
	 */
	bool StartGrab(USkeletalMeshComponent* Mesh, AActor* Vehicle);
	/**
	 * @brief Lets go of the vehicle.
	 * @param Mesh The mesh that this proxy moves. Alive it jumps to where this stands by then.
	 * @param bDead True to die and fall off.
	 * @param bSinksAway True when a dead body has to be gone after the tuned time of a squad creature.
	 */
	void StopGrab(USkeletalMeshComponent* Mesh, bool bDead, bool bSinksAway);

	/** @param bMayHang Its legs dangle while its unit is attached to another actor, instead of looking for ground. */
	void SetMayHang(const bool bMayHang) { bM_MayHang = bMayHang; }
	bool GetIsHanging() const { return bM_IsHanging; }

	/** @param Scale Of the bone "swell"; a skeleton without that bone ignores it. */
	void SetSwelling(const float Scale) { M_Swelling = Scale; }

	FPDLegsSolver& GetSolver() { return M_Solver; }
	const FPDLegsSolver& GetSolver() const { return M_Solver; }

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	/** What it takes to turn a bone at its joint by a turn given in component space. */
	struct FTurnFrame
	{
		FQuat FromComponent = FQuat::Identity;
		FQuat RestRotation = FQuat::Identity;
	};

	FPDLegsSolver M_Solver;
	// One for each bone of the skeleton.
	TArray<FTurnFrame> M_TurnFrames;
	TSharedRef<FPDLegsPoseTiming> M_Timing = MakeShared<FPDLegsPoseTiming>();
	TArray<FPDGroundQuestion> M_Questions;
	FTransform M_DrawnTransform = FTransform::Identity;
	FPDGrabVehicle M_Vehicle;
	TWeakObjectPtr<AActor> M_VehicleActor;
	// The bounds of the mesh before the grab made them larger; below 0 without a grab.
	float M_BoundsBeforeGrab = -1.f;
	double M_WorldSeconds = -1.0;
	double M_PendingSeconds = 0.0;
	int32 M_SwellBone = INDEX_NONE;
	float M_Swelling = 1.f;
	bool bM_MayHang = false;
	bool bM_IsHanging = false;
	// 0 stands on its legs, 1 hangs.
	double M_HangShare = 0.0;
	FPDLegsGroundTrace M_GroundTrace;

	bool GetIsFar(const USkeletalMeshComponent& Mesh, const UWorld& World) const;
	void AskGround(const UWorld& World, const AActor* Owner);

	/** @return Whether it hangs now. Lets it stand again where it is when it was let go. */
	bool UpdateHanging(const AActor* Owner, double Seconds);
	void PoseHanging(FPoseContext& Output) const;

	void FollowVehicle(USkeletalMeshComponent& Mesh);
	/** Forgets the vehicle once the creature no longer needs it. */
	void ForgetVehicle(USkeletalMeshComponent& Mesh);

	void PrepareTurnFrames();
	/** No bone but the body ever moves in its parent, so turning is enough. */
	static void SetRotation(FPoseContext& Output, int32 Bone, const FQuat& Local);
	void PoseBody(FPoseContext& Output) const;
	void PoseLegs(FPoseContext& Output) const;
	void PoseLooseParts(FPoseContext& Output) const;
	void PoseSwelling(FPoseContext& Output) const;
	/** Turns a bone about its own joint by a turn given in component space. */
	void TurnBone(FPoseContext& Output, int32 Bone, const FQuat& Turn) const;
};
