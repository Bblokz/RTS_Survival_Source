// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinBreakMotion.h"

#include "RuinFallMotion.h"

namespace RuinBreakMotionConstants
{
	constexpr float StepSeconds = 1.f / 60.f;
	constexpr float Gravity = 980.f;
	constexpr float LieSeconds = 0.75f;
	constexpr float SinkSeconds = 1.1f;
	// Part of the speed left after the blow.
	constexpr float FlatSpeedShare = 0.45f;
	constexpr float FallSpeedShare = 0.55f;
	constexpr float BounceShare = 0.14f;
	constexpr float SpinShare = 0.5f;
	constexpr float MaxSpeed = 900.f;
	// Chunks this far off the ground keep falling.
	constexpr float AirCm = 60.f;
	constexpr float PushMin = 40.f;
	constexpr float PushMax = 170.f;
	constexpr float RandomSpin = 0.9f;
	// Per step on the ground.
	constexpr float SlideDrag = 0.88f;
	constexpr float SpinDrag = 0.8f;
	constexpr float SinkSpare = 30.f;
}

FBox FRuinBreakMotion::FChunk::GetBox() const
{
	return FBox(-HalfSize, HalfSize).TransformBy(FTransform(Rotation, Centre));
}

void FRuinBreakMotion::Start(const TConstArrayView<FBox> ChunkBounds, const FRuinFallMotion& Fall, const int32 Seed)
{
	using namespace RuinBreakMotionConstants;
	const FTransform Piece = Fall.GetPieceTransform();
	FRandomStream Random(Seed);
	M_Scale = Piece.GetScale3D();
	M_GroundZ = Fall.GetGroundZ();
	M_Seconds = 0.f;
	M_Pending = 0.f;
	M_Chunks.Reset();
	for (const FBox& Bounds : ChunkBounds)
	{
		FChunk& Chunk = M_Chunks.AddDefaulted_GetRef();
		Chunk.HalfSize = Bounds.GetExtent() * M_Scale.GetAbs();
		Chunk.LocalCentre = Bounds.GetCenter();
		Chunk.Centre = Piece.TransformPosition(Chunk.LocalCentre);
		Chunk.Rotation = Piece.GetRotation();
		const FVector Had = Fall.GetVelocityAt(Chunk.Centre).GetClampedToMaxSize(MaxSpeed);
		const bool bInAir = Chunk.GetBox().Min.Z > M_GroundZ + AirCm;
		Chunk.Velocity = FVector(Had.X, Had.Y, 0.) * FlatSpeedShare;
		Chunk.Velocity.Z = bInAir ? Had.Z * FallSpeedShare : FMath::Abs(Had.Z) * BounceShare;
		// The chunks burst apart, most of them the way the wall fell.
		const FVector Aside = FVector::CrossProduct(FVector::UpVector, Fall.GetDirection());
		Chunk.Velocity += Fall.GetDirection() * Random.FRandRange(PushMin, PushMax) * (ChunkBounds.Num() > 1 ? 1.f : 0.3f);
		Chunk.Velocity += Aside * Random.FRandRange(-PushMin, PushMin) * 2.f;
		Chunk.Spin = Fall.GetSpin() * SpinShare + Random.GetUnitVector() * Random.FRandRange(0.2f, RandomSpin);
	}
}

void FRuinBreakMotion::StartSinking(const FBox& Bounds, const FTransform& House)
{
	M_Scale = House.GetScale3D();
	M_Pending = 0.f;
	M_Chunks.Reset();
	FChunk& Chunk = M_Chunks.AddDefaulted_GetRef();
	Chunk.HalfSize = Bounds.GetExtent() * M_Scale.GetAbs();
	Chunk.LocalCentre = Bounds.GetCenter();
	Chunk.Centre = House.TransformPosition(Chunk.LocalCentre);
	Chunk.Rotation = House.GetRotation();
	M_GroundZ = static_cast<float>(Chunk.GetBox().Min.Z);
	M_Seconds = RuinBreakMotionConstants::LieSeconds;
}

void FRuinBreakMotion::StepChunk(FChunk& Chunk) const
{
	using namespace RuinBreakMotionConstants;
	Chunk.Velocity.Z -= Gravity * StepSeconds;
	Chunk.Centre += Chunk.Velocity * StepSeconds;
	const float Turn = static_cast<float>(Chunk.Spin.Size()) * StepSeconds;
	if (Turn > UE_KINDA_SMALL_NUMBER)
	{
		Chunk.Rotation = FQuat(Chunk.Spin.GetSafeNormal(), Turn) * Chunk.Rotation;
	}
	const double Below = M_GroundZ - Chunk.GetBox().Min.Z;
	if (Below <= 0.)
	{
		return;
	}
	// A sharp corner presses into the rubble instead of lifting the whole piece.
	constexpr double LiftShare = 0.35;
	Chunk.Centre.Z += Below * LiftShare;
	Chunk.Velocity = FVector(Chunk.Velocity.X * SlideDrag, Chunk.Velocity.Y * SlideDrag, FMath::Max(0., Chunk.Velocity.Z));
	Chunk.Spin *= SpinDrag;
}

void FRuinBreakMotion::Step()
{
	using namespace RuinBreakMotionConstants;
	M_Seconds += StepSeconds;
	const float Sunk = FMath::Clamp((M_Seconds - LieSeconds) / SinkSeconds, 0.f, 1.f);
	for (FChunk& Chunk : M_Chunks)
	{
		if (Sunk <= 0.f)
		{
			StepChunk(Chunk);
			continue;
		}
		Chunk.SinkDepth = FMath::Square(Sunk) * (static_cast<float>(Chunk.GetBox().Max.Z) - M_GroundZ + SinkSpare);
	}
}

void FRuinBreakMotion::Advance(const float DeltaSeconds)
{
	using namespace RuinBreakMotionConstants;
	M_Pending += FMath::Min(DeltaSeconds, 0.5f);
	while (M_Pending >= StepSeconds && not GetIsDone())
	{
		M_Pending -= StepSeconds;
		Step();
	}
}

FTransform FRuinBreakMotion::GetTransform(const int32 Chunk) const
{
	const FChunk& Body = M_Chunks[Chunk];
	const FVector Middle = Body.Centre - FVector(0., 0., Body.SinkDepth);
	return FTransform(Body.Rotation, Middle - Body.Rotation.RotateVector(Body.LocalCentre * M_Scale), M_Scale);
}

FBox FRuinBreakMotion::GetWorldBox() const
{
	FBox Box(ForceInit);
	for (const FChunk& Chunk : M_Chunks)
	{
		Box += Chunk.GetBox().ShiftBy(FVector(0., 0., -Chunk.SinkDepth));
	}
	return Box;
}

bool FRuinBreakMotion::GetIsSinking() const
{
	return M_Seconds >= RuinBreakMotionConstants::LieSeconds;
}

bool FRuinBreakMotion::GetIsDone() const
{
	return M_Chunks.IsEmpty() || M_Seconds >= RuinBreakMotionConstants::LieSeconds + RuinBreakMotionConstants::SinkSeconds;
}
