// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class FRuinFallMotion;

/**
 * @brief What happens after a section hits the ground: it breaks into its chunks, each keeps a part of the speed it had,
 * tumbles, lies for a moment and sinks into the rubble while the dust hides it. Fixed steps and a seeded stream: the same
 * on every machine. A plain picture, nothing collides with it.
 */
class FRuinBreakMotion
{
public:
	/**
	 * @param ChunkBounds Bounds of each chunk in house space.
	 * @param Fall The fall in the step it hit the ground.
	 * @param Seed From section and direction.
	 */
	void Start(TConstArrayView<FBox> ChunkBounds, const FRuinFallMotion& Fall, int32 Seed);

	/** @brief A heap that only sinks away: no speed, no tumbling. */
	void StartSinking(const FBox& Bounds, const FTransform& House);

	void Advance(float DeltaSeconds);

	int32 Num() const { return M_Chunks.Num(); }
	FTransform GetTransform(int32 Chunk) const;

	/** @return World box of everything that lies there. */
	FBox GetWorldBox() const;

	/** @return True from the moment the rubble takes over. */
	bool GetIsSinking() const;
	bool GetIsDone() const;

private:
	struct FChunk
	{
		FVector HalfSize = FVector::ZeroVector;
		FVector Centre = FVector::ZeroVector;
		FVector LocalCentre = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		FVector Velocity = FVector::ZeroVector;
		FVector Spin = FVector::ZeroVector;
		float SinkDepth = 0.f;

		FBox GetBox() const;
	};

	void Step();
	void StepChunk(FChunk& Chunk) const;

	TArray<FChunk> M_Chunks;
	FVector M_Scale = FVector::OneVector;
	float M_GroundZ = 0.f;
	float M_Seconds = 0.f;
	float M_Pending = 0.f;
};
