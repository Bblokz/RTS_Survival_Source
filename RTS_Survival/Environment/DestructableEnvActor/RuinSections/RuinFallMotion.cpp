// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinFallMotion.h"

namespace RuinFallMotionConstants
{
	constexpr float StepSeconds = 1.f / 60.f;
	constexpr float Gravity = 980.f;
	// Crumbling masonry brakes itself.
	constexpr float SlumpGravity = 420.f;
	// Speed at the end of the lean: from there a tall wall needs about two seconds to the ground.
	constexpr float StartTurnSpeed = 0.14f;
	constexpr float StartAngle = 0.03f;
	// While the crack runs the wall gives way in this many jerks, together this far. Then it leans slowly, for all to see.
	constexpr int32 CrackJerks = 3;
	constexpr float JerkTimeShare = 0.55f;
	constexpr float CrackLean = 0.022f;
	constexpr float CrackDrop = 5.f;
	// A flat wall lies down just before 90 degrees: rubble is under it.
	constexpr float LyingAngle = 1.45f;
	// Above the ground a wall slides off its seat at about 30 degrees.
	constexpr float SlideAngle = 0.52f;
	constexpr float FollowTurnSpeed = 0.45f;
	constexpr float FollowPush = 130.f;
	constexpr float SlumpDepthShare = 0.8f;
	constexpr float ToppleCrackSeconds = 0.9f;
	constexpr float FollowCrackSeconds = 0.4f;
	constexpr float WornCrackSeconds = 1.f;
	constexpr float CrackShakeCm = 0.7f;
	constexpr float MaxFallSeconds = 6.f;
	// Walls thinner than this share of their length tip over their face only.
	constexpr float FlatShare = 0.6f;
}

FVector FRuinFall::GetDirection() const
{
	return FRotator(0., FRotator::DecompressAxisFromByte(Yaw), 0.).Vector();
}

FVector FRuinFallMotion::GetFallAxisDirection(const FBox& LocalBounds, const FTransform& House, const FVector& Outward,
                                              const FVector& Wanted)
{
	const FVector Size = LocalBounds.GetSize();
	const FVector WantedFlat = Wanted.GetSafeNormal2D();
	const bool bIsFlat = FMath::Min(Size.X, Size.Y) < FMath::Max(Size.X, Size.Y) * RuinFallMotionConstants::FlatShare;
	if (Outward.IsNearlyZero() && not bIsFlat)
	{
		return WantedFlat.IsNearlyZero() ? House.TransformVectorNoScale(FVector::ForwardVector) : WantedFlat;
	}
	const FVector LocalNormal = Outward.IsNearlyZero()
		                            ? (Size.X < Size.Y ? FVector::ForwardVector : FVector::RightVector)
		                            : Outward;
	const FVector Normal = House.TransformVectorNoScale(LocalNormal).GetSafeNormal2D();
	return (WantedFlat | Normal) < 0. ? -Normal : Normal;
}

void FRuinFallMotion::Start(const FBox& LocalBounds, const FTransform& InHouse, const FRuinFall& InFall,
                            const float InGroundZ, const bool bOnGround)
{
	using namespace RuinFallMotionConstants;
	M_House = InHouse;
	M_Mode = InFall.Mode;
	bM_OnGround = bOnGround;
	M_GroundZ = InGroundZ;
	M_HalfSize = LocalBounds.GetExtent() * InHouse.GetScale3D().GetAbs();
	M_StartCentre = InHouse.TransformPosition(LocalBounds.GetCenter());
	M_Centre = M_StartCentre;
	M_Direction = InFall.GetDirection();
	M_Axis = FVector::CrossProduct(FVector::UpVector, M_Direction).GetSafeNormal();
	const FVector LocalDirection = InHouse.InverseTransformVectorNoScale(M_Direction);
	double Reach = FMath::Min(FMath::Abs(LocalDirection.X) * M_HalfSize.X + FMath::Abs(LocalDirection.Y) * M_HalfSize.Y, 60.);
	// Tipping along its own length the wall turns about its middle: the open end goes down, the other comes up.
	const double AlongShare = FMath::Abs(M_HalfSize.X > M_HalfSize.Y ? LocalDirection.X : LocalDirection.Y);
	const bool bIsFlat = FMath::Min(M_HalfSize.X, M_HalfSize.Y) < FMath::Max(M_HalfSize.X, M_HalfSize.Y) * FlatShare;
	Reach = bIsFlat && AlongShare > 0.7 ? 0. : Reach;
	M_Pivot = M_Centre + M_Direction * Reach - FVector(0., 0., M_HalfSize.Z);
	M_CrackSeconds = InFall.bWornDown ? WornCrackSeconds
	                 : M_Mode == ERuinFallMode::Follow ? FollowCrackSeconds : ToppleCrackSeconds;
	M_TurnSpeed = 0.f;
	M_Stage = ERuinFallStage::Crack;
	M_StageSeconds = 0.f;
	M_Turn = FQuat::Identity;
	M_Angle = 0.f;
	M_Velocity = FVector::ZeroVector;
	M_Pending = 0.f;
}

void FRuinFallMotion::RotateAbout(const FVector& Pivot, const float Radians)
{
	const FQuat Turn(M_Axis, Radians);
	M_Centre = Pivot + Turn.RotateVector(M_Centre - Pivot);
	M_Turn = Turn * M_Turn;
	M_Angle += Radians;
}

void FRuinFallMotion::StepTopple()
{
	using namespace RuinFallMotionConstants;
	const float Height = FMath::Max(150.f, static_cast<float>(M_HalfSize.Z) * 2.f);
	M_TurnSpeed += 1.5f * Gravity / Height * FMath::Sin(M_Angle + StartAngle) * StepSeconds;
	RotateAbout(M_Pivot, M_TurnSpeed * StepSeconds);
	if (bM_OnGround || M_Angle < SlideAngle)
	{
		return;
	}
	// Off its seat: it keeps the speed its middle had.
	M_Velocity = FVector::CrossProduct(M_Axis * M_TurnSpeed, M_Centre - M_Pivot);
	M_Mode = ERuinFallMode::Follow;
}

void FRuinFallMotion::StepFree()
{
	using namespace RuinFallMotionConstants;
	const float Pull = M_Mode == ERuinFallMode::Slump ? SlumpGravity : Gravity;
	M_Velocity.Z -= Pull * StepSeconds;
	M_Centre += M_Velocity * StepSeconds;
	if (M_TurnSpeed > 0.f)
	{
		RotateAbout(M_Centre, M_TurnSpeed * StepSeconds);
	}
}

void FRuinFallMotion::StepCrack()
{
	using namespace RuinFallMotionConstants;
	// Each jerk is over in a quarter of its share of the time.
	constexpr float JerkShare = 0.25f;
	const float JerkSeconds = M_CrackSeconds * JerkTimeShare;
	if (M_StageSeconds > JerkSeconds)
	{
		if (M_Mode == ERuinFallMode::Topple)
		{
			M_TurnSpeed = StartTurnSpeed * FMath::Min(1.f, (M_StageSeconds - JerkSeconds) / (M_CrackSeconds - JerkSeconds));
			RotateAbout(M_Pivot, M_TurnSpeed * StepSeconds);
		}
		return;
	}
	const float Share = CrackJerks * FMath::Min(1.f, M_StageSeconds / JerkSeconds);
	const float InJerk = FMath::Fmod(Share, 1.f);
	if (InJerk > JerkShare)
	{
		return;
	}
	const float StepShare = StepSeconds / JerkSeconds / JerkShare;
	if (M_Mode == ERuinFallMode::Topple)
	{
		RotateAbout(M_Pivot, CrackLean * StepShare);
		return;
	}
	M_Centre.Z -= CrackDrop * StepShare;
}

FVector FRuinFallMotion::GetVelocityAt(const FVector& WorldPoint) const
{
	const FVector About = M_Mode == ERuinFallMode::Topple ? M_Pivot : M_Centre;
	const FVector Middle = M_Mode == ERuinFallMode::Topple ? FVector::ZeroVector : M_Velocity;
	return Middle + FVector::CrossProduct(GetSpin(), WorldPoint - About);
}

bool FRuinFallMotion::GetHasHitGround() const
{
	using namespace RuinFallMotionConstants;
	if (M_StageSeconds > MaxFallSeconds)
	{
		return true;
	}
	if (bM_OnGround && M_Mode == ERuinFallMode::Topple)
	{
		return M_Angle >= LyingAngle;
	}
	if (bM_OnGround)
	{
		return M_StartCentre.Z - M_Centre.Z >= M_HalfSize.Z * 2. * SlumpDepthShare;
	}
	return GetWorldBox().Min.Z <= M_GroundZ;
}

bool FRuinFallMotion::Step()
{
	using namespace RuinFallMotionConstants;
	M_StageSeconds += StepSeconds;
	switch (M_Stage)
	{
	case ERuinFallStage::Crack:
		StepCrack();
		if (M_StageSeconds >= M_CrackSeconds)
		{
			M_Stage = ERuinFallStage::Moving;
			M_StageSeconds = 0.f;
			const bool bIsFollowing = M_Mode == ERuinFallMode::Follow;
			M_TurnSpeed = bIsFollowing ? FollowTurnSpeed : M_TurnSpeed;
			M_Velocity = bIsFollowing ? M_Direction * FollowPush : FVector::ZeroVector;
		}
		return false;
	case ERuinFallStage::Moving:
		if (M_Mode == ERuinFallMode::Topple)
		{
			StepTopple();
		}
		else
		{
			StepFree();
		}
		if (GetHasHitGround())
		{
			M_Stage = ERuinFallStage::Landed;
			return true;
		}
		return false;
	default:
		return false;
	}
}

bool FRuinFallMotion::Advance(const float DeltaSeconds)
{
	bool bHasHit = false;
	M_Pending += FMath::Min(DeltaSeconds, 0.5f);
	while (M_Pending >= RuinFallMotionConstants::StepSeconds && M_Stage != ERuinFallStage::Landed)
	{
		M_Pending -= RuinFallMotionConstants::StepSeconds;
		bHasHit |= Step();
	}
	return bHasHit;
}

FTransform FRuinFallMotion::GetPieceTransform() const
{
	FVector Middle = M_Centre;
	if (M_Stage == ERuinFallStage::Crack)
	{
		// A shudder that grows towards the break.
		const float Strength = RuinFallMotionConstants::CrackShakeCm * M_StageSeconds / M_CrackSeconds;
		Middle += M_Direction * (Strength * FMath::Sin(M_StageSeconds * 71.f));
		Middle.Z += Strength * 0.5f * FMath::Sin(M_StageSeconds * 97.f);
	}
	const FVector ToOrigin = M_House.GetLocation() - M_StartCentre;
	return FTransform(M_Turn * M_House.GetRotation(), Middle + M_Turn.RotateVector(ToOrigin), M_House.GetScale3D());
}

FBox FRuinFallMotion::GetWorldBox() const
{
	const FTransform Box(M_Turn * M_House.GetRotation(), M_Centre);
	return FBox(-M_HalfSize, M_HalfSize).TransformBy(Box);
}
