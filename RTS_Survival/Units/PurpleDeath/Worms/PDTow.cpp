// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDTow.h"

namespace PDTowStatics
{
	constexpr double MostTurnPerLength = 1.5;
}

void FPDTow::Start(const FVector& Puller, const FTransform& Load)
{
	M_Load = Load;
	M_Length = FVector::Dist2D(Puller, Load.GetLocation());
	M_LineYaw = (Puller - Load.GetLocation()).Rotation().Yaw;
}

const FTransform& FPDTow::Update(const FVector& Puller)
{
	using namespace PDTowStatics;
	const FVector Place = M_Load.GetLocation();
	const FVector ToLoad = (Place - Puller) * FVector(1.0, 1.0, 0.0);
	// It is pulled and never pushed.
	if (ToLoad.Size() <= M_Length || ToLoad.IsNearlyZero())
	{
		return M_Load;
	}
	const FVector NewPlace = FVector(Puller.X, Puller.Y, Place.Z) + ToLoad.GetSafeNormal() * M_Length;
	// It turns by no more than its way allows, also when the line was slack before.
	const double Pulled = FVector::Dist2D(NewPlace, Place);
	const float MostTurn = FMath::RadiansToDegrees(MostTurnPerLength * Pulled / FMath::Max(M_Length, 1.f));
	const float Turn = FMath::Clamp(
		FMath::FindDeltaAngleDegrees(M_LineYaw, (-ToLoad).Rotation().Yaw), -MostTurn, MostTurn);
	M_LineYaw += Turn;
	M_Load.SetLocation(NewPlace);
	M_Load.SetRotation(FQuat(FVector::UpVector, FMath::DegreesToRadians(Turn)) * M_Load.GetRotation());
	return M_Load;
}

void FPDTow::SetGround(const float GroundHeight)
{
	FVector Place = M_Load.GetLocation();
	Place.Z = GroundHeight + M_OverGround;
	M_Load.SetLocation(Place);
}
