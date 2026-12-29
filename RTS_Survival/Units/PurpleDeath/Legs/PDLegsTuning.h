// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegsTuning.generated.h"

/**
 * How a Purple Death creature walks. Distances are fractions of the length of its longest leg (hip to claw along the
 * bones), so the same numbers suit a Crawler and a Quill Walker.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FPDLegsTuning
{
	GENERATED_BODY()

	// Longer steps at the same speed mean fewer of them. The reach of the legs still limits every step.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steps", meta = (ClampMin = "0.3", ClampMax = "2.0"))
	float StrideScale = 1.f;

	// Furthest a claw stands ahead of or behind its natural place while walking.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steps", meta = (ClampMin = "0.05", ClampMax = "0.5"))
	float MaxHalfStride = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steps", meta = (ClampMin = "0.02", ClampMax = "0.5"))
	float StepHeight = 0.15f;

	// 0 = all creatures walk alike; 1 = each has its own cadence, step height and stance.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steps", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float Variation = 1.f;

	// How much higher or lower than the creature's own ground a claw looks for a foothold.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steps", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float LookForGround = 0.45f;

	// Share of the way to the middle of the carrying claws that the body moves.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Sway = 0.3f;

	// Share of the slope under the claws that the body follows.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FollowSlope = 0.8f;

	// Largest lean into a start, a stop or a turn.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (ClampMin = "0.0", ClampMax = "30.0", Units = "deg"))
	float Lean = 8.f;

	// How far the body gives when a group of claws lands.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (ClampMin = "0.0", ClampMax = "0.1"))
	float LandingDip = 0.012f;

	// How much lower the body is carried at full speed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (ClampMin = "0.0", ClampMax = "0.3"))
	float RunCrouch = 0.035f;

	// Breathing, weight shifts and feeling legs while it stands. 0 = still as a statue.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float IdleLife = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lunge", meta = (ClampMin = "0.0", ClampMax = "60.0", Units = "deg"))
	float LungeRearUp = 28.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lunge", meta = (ClampMin = "0.0", ClampMax = "0.6"))
	float LungeThrust = 0.26f;

	// How much wider than its natural stance it plants its claws when braced.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brace", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float BraceWiden = 0.16f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brace", meta = (ClampMin = "0.0", ClampMax = "0.4"))
	float BraceSink = 0.08f;

	// How far a recoil of strength 1 pushes the body back.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brace", meta = (ClampMin = "0.0", ClampMax = "0.4"))
	float RecoilTravel = 0.08f;

	// Share of its height that a creature without legs drops onto its belly when it dies. Others topple with their weight.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Death", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float BellyDrop = 0.03f;

	// How long a dead squad creature lies there before it has sunk away, counted from the hit.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Death", meta = (ClampMin = "1.0", Units = "s"))
	float DeathSeconds = 6.f;

	// Number of waves that run along one side of the fringe at a time.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fringe", meta = (ClampMin = "0.0", ClampMax = "6.0"))
	float FringeWaves = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fringe", meta = (ClampMin = "0.0", ClampMax = "60.0", Units = "deg"))
	float FringeSwing = 27.f;
};
