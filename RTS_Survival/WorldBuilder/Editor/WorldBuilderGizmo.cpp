// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderGizmo.h"

namespace WorldBuilderGizmoPrivate
{
	constexpr double LengthPerDistance = 0.14;
	constexpr double MinLengthCm = 150.0;
	// The arrows start a little away from the middle, so a click on the object itself does not take one.
	constexpr double GapShare = 0.15;
	constexpr double ReachPixels = 11.0;
	// The lines are long and the blocks are small, so a block wins where they meet, and an arrow wins from an arc.
	constexpr double BlockBonusPixels = 6.0;
	constexpr double ArcPenaltyPixels = 3.0;
	// A ray this close to the direction of the axis says nothing about the place along it.
	constexpr double LeastSine = 0.02;
	// Cosine of the angle within which a ground arrow counts as hidden by the upward one.
	constexpr double HiddenCosine = 0.5;
	// As shares of the length of an arrow.
	constexpr double BlockShare = 1.3;
	// Past the tip of an arrow, which it would cover on an object that is turned 45 degrees.
	constexpr double ScaleBlockShare = 1.2;
	constexpr double ArcShares[] = {0.62, 0.74, 0.86};
	constexpr double HalfArcDegrees = 50.0;
	constexpr double HalfCircleDegrees = 180.0;
	constexpr int32 ArcSteps = 32;
	// Below this the plane of an arc is seen too much from its side to follow the mouse on it.
	constexpr double EdgeOnCosine = 0.2;
	constexpr double LeastStretch = 0.02;
	constexpr double PixelsPerDoubling = 180.0;

	/** @return The part of a direction that lies in the plane of an axis, or any direction in that plane. */
	FVector GetInPlane(const FVector& Direction, const FVector& Axis)
	{
		const FVector Flat = FVector::VectorPlaneProject(Direction, Axis);
		if (not Flat.IsNearlyZero(LeastSine))
		{
			return Flat.GetSafeNormal();
		}
		FVector First;
		FVector Second;
		Axis.FindBestAxisVectors(First, Second);
		return First;
	}
}

void FWorldBuilderGizmo::Place(const FWorldBuilderGizmoPose& Pose, const FVector& Eye)
{
	using namespace WorldBuilderGizmoPrivate;
	bM_IsShown = true;
	M_Pose = Pose;
	M_LengthCm = FMath::Max(FVector::Distance(Pose.Origin, Eye) * LengthPerDistance, MinLengthCm);
	M_AwayFromEye = (Pose.Origin - Eye).GetSafeNormal2D();
	M_ToEye = (Eye - Pose.Origin).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
}

void FWorldBuilderGizmo::Hide()
{
	bM_IsShown = false;
	M_Hovered.Reset();
}

void FWorldBuilderGizmo::SetMode(const EWorldBuilderGizmoMode Mode)
{
	M_Mode = Mode;
	M_Hovered.Reset();
}

bool FWorldBuilderGizmo::GetHasMode(const EWorldBuilderGizmoMode Mode) const
{
	return bM_IsShown && (Mode != EWorldBuilderGizmoMode::Scale || M_Pose.bCanScale);
}

TArray<FWorldBuilderGizmoHandle> FWorldBuilderGizmo::GetHandles() const
{
	using enum EWorldBuilderAxis;
	using enum EWorldBuilderGizmoPart;
	TArray<FWorldBuilderGizmoHandle> Handles;
	const auto Add = [this, &Handles](const EWorldBuilderGizmoMode Mode, const bool bIsPossible, const EWorldBuilderGizmoPart Part,
	                                  const EWorldBuilderAxis Axis)
	{
		if (bM_IsShown && bIsPossible && (M_Mode == EWorldBuilderGizmoMode::All || M_Mode == Mode))
		{
			Handles.Add({Part, Axis});
		}
	};
	Add(EWorldBuilderGizmoMode::Turn, true, Turn, Up);
	Add(EWorldBuilderGizmoMode::Turn, M_Pose.bCanTilt, Turn, North);
	Add(EWorldBuilderGizmoMode::Turn, M_Pose.bCanTilt, Turn, East);
	Add(EWorldBuilderGizmoMode::Move, true, Move, North);
	Add(EWorldBuilderGizmoMode::Move, true, Move, East);
	Add(EWorldBuilderGizmoMode::Move, M_Pose.bCanLift, Move, Up);
	Add(EWorldBuilderGizmoMode::Scale, M_Pose.bCanStretch, Stretch, North);
	Add(EWorldBuilderGizmoMode::Scale, M_Pose.bCanStretch, Stretch, East);
	Add(EWorldBuilderGizmoMode::Scale, M_Pose.bCanStretch, Stretch, Up);
	Add(EWorldBuilderGizmoMode::Scale, M_Pose.bCanScale, Scale, North);
	return Handles;
}

FVector FWorldBuilderGizmo::GetTip(const EWorldBuilderAxis Axis) const
{
	const FVector Direction = GetDirection(Axis);
	const bool bIsHidden = FVector::DotProduct(Direction, M_AwayFromEye) > WorldBuilderGizmoPrivate::HiddenCosine;
	return M_Pose.Origin + Direction * (bIsHidden ? -M_LengthCm : M_LengthCm);
}

FVector FWorldBuilderGizmo::GetBlock(const FWorldBuilderGizmoHandle& Handle) const
{
	using namespace WorldBuilderGizmoPrivate;
	const auto GetSide = [this](const EWorldBuilderAxis Axis)
	{
		const FVector& Side = M_Pose.Sides[static_cast<int32>(Axis)];
		return FVector::DotProduct(Side, M_AwayFromEye) > HiddenCosine ? -Side : Side;
	};
	if (Handle.Part == EWorldBuilderGizmoPart::Scale)
	{
		const FVector Corner = (GetSide(EWorldBuilderAxis::North) + GetSide(EWorldBuilderAxis::East)).GetSafeNormal();
		return M_Pose.Origin + Corner * M_LengthCm * ScaleBlockShare;
	}
	return M_Pose.Origin + GetSide(Handle.Axis) * M_LengthCm * BlockShare;
}

bool FWorldBuilderGizmo::GetIsTurning() const
{
	return M_Mode == EWorldBuilderGizmoMode::Turn;
}

FVector FWorldBuilderGizmo::GetArcMiddle(const EWorldBuilderAxis Axis) const
{
	return WorldBuilderGizmoPrivate::GetInPlane(M_ToEye, M_Pose.TurnAxes[static_cast<int32>(Axis)]);
}

double FWorldBuilderGizmo::GetArcRadius(const EWorldBuilderAxis Axis) const
{
	return M_LengthCm * WorldBuilderGizmoPrivate::ArcShares[static_cast<int32>(Axis)];
}

TArray<FVector> FWorldBuilderGizmo::GetArc(const EWorldBuilderAxis Axis) const
{
	using namespace WorldBuilderGizmoPrivate;
	const FVector& TurnAxis = M_Pose.TurnAxes[static_cast<int32>(Axis)];
	const FVector Arm = GetArcMiddle(Axis) * GetArcRadius(Axis);
	const double Half = GetIsTurning() ? HalfCircleDegrees : HalfArcDegrees;
	TArray<FVector> Points;
	Points.Reserve(ArcSteps + 1);
	for (int32 Step = 0; Step <= ArcSteps; ++Step)
	{
		const double Degrees = FMath::Lerp(-Half, Half, static_cast<double>(Step) / ArcSteps);
		Points.Add(M_Pose.Origin + Arm.RotateAngleAxis(Degrees, TurnAxis));
	}
	return Points;
}

TOptional<double> FWorldBuilderGizmo::GetDistance(const FWorldBuilderGizmoHandle& Handle, const FVector2D& Mouse,
                                                  const FProject& Project) const
{
	using namespace WorldBuilderGizmoPrivate;
	const bool bIsBlock = Handle.Part == EWorldBuilderGizmoPart::Stretch || Handle.Part == EWorldBuilderGizmoPart::Scale;
	if (bIsBlock)
	{
		FVector2D Place;
		return Project(GetBlock(Handle), Place) ? FVector2D::Distance(Mouse, Place) - BlockBonusPixels : TOptional<double>();
	}
	const bool bIsArc = Handle.Part == EWorldBuilderGizmoPart::Turn;
	const TArray<FVector> Points = bIsArc ? GetArc(Handle.Axis)
		                               : TArray<FVector>{FMath::Lerp(M_Pose.Origin, GetTip(Handle.Axis), GapShare), GetTip(Handle.Axis)};
	TOptional<double> Nearest;
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		FVector2D From;
		FVector2D To;
		if (Project(Points[Index - 1], From) && Project(Points[Index], To))
		{
			const double Distance = FVector2D::Distance(Mouse, FMath::ClosestPointOnSegment2D(Mouse, From, To));
			Nearest = FMath::Min(Nearest.Get(TNumericLimits<double>::Max()), Distance + (bIsArc ? ArcPenaltyPixels : 0.0));
		}
	}
	return Nearest;
}

void FWorldBuilderGizmo::Hover(const FVector2D& Mouse, const FProject& Project)
{
	M_Hovered.Reset();
	if (not bM_IsShown || not Project)
	{
		return;
	}
	double Nearest = WorldBuilderGizmoPrivate::ReachPixels;
	for (const FWorldBuilderGizmoHandle& Handle : GetHandles())
	{
		const TOptional<double> Distance = GetDistance(Handle, Mouse, Project);
		if (Distance.IsSet() && Distance.GetValue() < Nearest)
		{
			Nearest = Distance.GetValue();
			M_Hovered = Handle;
		}
	}
}

void FWorldBuilderGizmo::Grab(const FWorldBuilderGizmoHandle& Handle, const FVector& RayStart, const FVector& RayDirection)
{
	using namespace WorldBuilderGizmoPrivate;
	const int32 Axis = static_cast<int32>(Handle.Axis);
	M_Held = Handle;
	M_HeldOrigin = M_Pose.Origin;
	if (Handle.Part != EWorldBuilderGizmoPart::Turn)
	{
		M_HeldAxis = Handle.Part == EWorldBuilderGizmoPart::Move ? GetDirection(Handle.Axis) : M_Pose.Sides[Axis];
		M_HeldAlong = FindAlong(M_HeldOrigin, M_HeldAxis, RayStart, RayDirection);
		return;
	}
	M_HeldAxis = M_Pose.TurnAxes[Axis];
	M_HeldArm = GetArcMiddle(Handle.Axis);
	M_HeldWay = FVector::CrossProduct(M_HeldAxis, M_HeldArm);
	M_HeldRadius = GetArcRadius(Handle.Axis);
	bM_IsEdgeOn = FMath::Abs(FVector::DotProduct(M_HeldAxis, RayDirection.GetSafeNormal())) < EdgeOnCosine;
	M_HeldTurn = 0.0;
	M_HeldTurn = FindTurn(RayStart, RayDirection);
}

FVector FWorldBuilderGizmo::GetMove(const FVector& RayStart, const FVector& RayDirection) const
{
	return M_HeldAxis * (FindAlong(M_HeldOrigin, M_HeldAxis, RayStart, RayDirection) - M_HeldAlong);
}

double FWorldBuilderGizmo::FindTurn(const FVector& RayStart, const FVector& RayDirection) const
{
	using namespace WorldBuilderGizmoPrivate;
	const FVector Ray = RayDirection.GetSafeNormal();
	const double Cosine = FVector::DotProduct(M_HeldAxis, Ray);
	if (bM_IsEdgeOn)
	{
		// Seen from its side the arc is a line, so the mouse pulls it along that line.
		const double Along = FindAlong(M_HeldOrigin + M_HeldArm * M_HeldRadius, M_HeldWay, RayStart, RayDirection);
		return FMath::RadiansToDegrees(Along / M_HeldRadius);
	}
	if (FMath::Abs(Cosine) < LeastSine)
	{
		return M_HeldTurn;
	}
	const double Distance = FVector::DotProduct(M_HeldOrigin - RayStart, M_HeldAxis) / Cosine;
	const FVector Arm = RayStart + Ray * Distance - M_HeldOrigin;
	return FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Arm, M_HeldWay), FVector::DotProduct(Arm, M_HeldArm)));
}

double FWorldBuilderGizmo::GetTurnDegrees(const FVector& RayStart, const FVector& RayDirection) const
{
	return FindTurn(RayStart, RayDirection) - M_HeldTurn;
}

double FWorldBuilderGizmo::GetStretch(const FVector& RayStart, const FVector& RayDirection) const
{
	using namespace WorldBuilderGizmoPrivate;
	if (FMath::IsNearlyZero(M_HeldAlong))
	{
		return 1.0;
	}
	return FMath::Max(FindAlong(M_HeldOrigin, M_HeldAxis, RayStart, RayDirection) / M_HeldAlong, LeastStretch);
}

double FWorldBuilderGizmo::GetScaleFactor(const FVector2D& From, const FVector2D& To)
{
	const FVector2D Moved = To - From;
	return FMath::Pow(2.0, (Moved.X - Moved.Y) / WorldBuilderGizmoPrivate::PixelsPerDoubling);
}

double FWorldBuilderGizmo::FindAlong(const FVector& Origin, const FVector& Direction, const FVector& RayStart,
                                     const FVector& RayDirection)
{
	const FVector Ray = RayDirection.GetSafeNormal();
	const double Cosine = FVector::DotProduct(Direction, Ray);
	// The nearer to the axis one looks, the less the ray says about the place along it. Never less than this, so that the place
	// does not jump when the ray comes closer still.
	const double SineSquared = FMath::Max(1.0 - Cosine * Cosine, FMath::Square(WorldBuilderGizmoPrivate::LeastSine));
	const FVector Between = RayStart - Origin;
	const double Along = FVector::DotProduct(Between, Direction);
	return (Along - Cosine * FVector::DotProduct(Between, Ray)) / SineSquared;
}

FVector FWorldBuilderGizmo::GetDirection(const EWorldBuilderAxis Axis)
{
	switch (Axis)
	{
	case EWorldBuilderAxis::North: return FVector::ForwardVector;
	case EWorldBuilderAxis::East: return FVector::RightVector;
	default: return FVector::UpVector;
	}
}

FLinearColor FWorldBuilderGizmo::GetColor(const FWorldBuilderGizmoHandle& Handle)
{
	if (Handle.Part == EWorldBuilderGizmoPart::Scale)
	{
		return FLinearColor(0.85f, 0.85f, 0.85f);
	}
	switch (Handle.Axis)
	{
	case EWorldBuilderAxis::North: return FLinearColor(1.f, 0.08f, 0.05f);
	case EWorldBuilderAxis::East: return FLinearColor(0.15f, 0.85f, 0.1f);
	default: return FLinearColor(0.1f, 0.4f, 1.f);
	}
}
