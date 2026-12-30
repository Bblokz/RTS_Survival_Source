// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;

/** One claw, seen from above. */
struct RTS_SURVIVAL_API FPDFootMark
{
	/**
	 * @brief Notes where the claw is now.
	 * @param Place Seen from above, in the world.
	 * @return True once for each place where it has come to stand.
	 */
	bool GetHasLanded(const FVector2D& Place);

private:
	FVector2D M_LastPlace = FVector2D::ZeroVector;
	FVector2D M_LastMark = FVector2D::ZeroVector;
	bool bM_HasLastPlace = false;
	bool bM_HasLastMark = false;
};

/**
 * @brief Presses a small separate mark into the ground where a claw really lands, beside the ruts of the tanks
 * (UTankTrailSubsystem). It only reads the bones, so a creature that nobody sees, whose bones rest, leaves none.
 */
class RTS_SURVIVAL_API FPDFootMarks
{
public:
	/** @brief Finds the claws by their bone names. @param WidthCm Of one mark; 0 leaves none. */
	void Setup(const USkeletalMeshComponent* Mesh, float WidthCm);
	/** Call every frame while the creature stands on the ground by itself. */
	void Update(float DeltaSeconds);

	int32 GetNumClaws() const { return M_Claws.Num(); }
	/** @return How often a claw has landed since the start. */
	int32 GetNumLanded() const { return M_NumLanded; }

private:
	struct FClaw
	{
		FName Bone;
		FPDFootMark Mark;
	};

	TWeakObjectPtr<const USkeletalMeshComponent> M_Mesh;
	TArray<FClaw> M_Claws;
	float M_WidthCm = 0.f;
	float M_SecondsToLook = 0.f;
	int32 M_NumLanded = 0;
};
