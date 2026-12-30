// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "PDCarrierBody.h"

class USkeletalMeshComponent;

/** Runs the body of one Carrier: reads its motion on the game thread, solves on a worker thread, writes the bones. */
struct RTS_SURVIVAL_API FPDCarrierAnimProxy : public FAnimInstanceProxy
{
	explicit FPDCarrierAnimProxy(UAnimInstance* Instance);

	/** Reads the skeleton. Without a mesh the pose stays the rest pose. */
	void InitBody(const USkeletalMeshComponent* Mesh);
	void StartDeath(USkeletalMeshComponent* Mesh, const FVector& WorldPush);

	FPDCarrierBody& GetBody() { return M_Body; }
	const FPDCarrierBody& GetBody() const { return M_Body; }

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	FPDCarrierBody M_Body;
	FTransform M_Place = FTransform::Identity;
	FVector M_Velocity = FVector::ZeroVector;
	double M_WorldSeconds = -1.0;
	double M_PendingSeconds = 0.0;
};
