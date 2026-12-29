// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "PDLegsAnimProxy.h"
#include "PDLegsGrabVehicle.h"
#include "PDLegsGroundTrace.h"
#include "PDWormSolver.h"

class USkeletalMeshComponent;

/** Runs the body of one worm: asks for the ground on the game thread, solves on a worker thread, writes the bones. */
struct RTS_SURVIVAL_API FPDWormAnimProxy : public FAnimInstanceProxy
{
	explicit FPDWormAnimProxy(UAnimInstance* Instance);
	virtual ~FPDWormAnimProxy() override;

	/** Reads the skeleton. A mesh that is no worm stays in its rest pose. */
	void InitWorm(USkeletalMeshComponent* Mesh, EPDWormWay Way);
	/** @return True once it has a body that lies in the world. */
	bool GetIsReady() const { return bM_IsReady && bM_HasRestarted; }

	/** @return False when it finds no hold there or is busy. */
	bool StartCoil(USkeletalMeshComponent* Mesh, AActor* Vehicle);
	void StartDeath(bool bSinksAway);

	FPDWormSolver& GetSolver() { return M_Solver; }
	const FPDWormSolver& GetSolver() const { return M_Solver; }

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	FPDWormSolver M_Solver;
	bool bM_IsReady = false;
	bool bM_HasRestarted = false;
	TSharedRef<FPDLegsPoseTiming> M_Timing = MakeShared<FPDLegsPoseTiming>();
	FPDLegsGroundTrace M_GroundTrace;
	TArray<FPDWormQuestion> M_Questions;
	FTransform M_DrawnTransform = FTransform::Identity;
	double M_WorldSeconds = -1.0;
	double M_PendingSeconds = 0.0;
	FPDGrabVehicle M_Vehicle;
	TWeakObjectPtr<AActor> M_VehicleActor;

	void FollowVehicle(USkeletalMeshComponent& Mesh);
	/** A bent worm reaches out of the bounds of the straight mesh, and may not vanish at the edge of the screen. */
	void FitBounds(USkeletalMeshComponent& Mesh) const;
	void AskGround(const UWorld& World, const AActor* Owner);
	void PoseSpine(FPoseContext& Output) const;
	void PoseMouth(FPoseContext& Output) const;
	static FCompactPoseBoneIndex GetIndex(const FPoseContext& Output, int32 Bone);
};
