// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TowedCarriageData.h"

#include "Engine/SkeletalMesh.h"

namespace TowedCarriageDataPrivate
{
	constexpr float MinRadius = 5.f;
	constexpr float MinDrawbar = 40.f;
	constexpr float MinHullSize = 10.f;
}

bool FTowedCarriageLayout::GetIsValid(FString& OutProblem) const
{
	using namespace TowedCarriageDataPrivate;
	int32 NumCarrying = 0;
	double CarryingX = 0.0;
	for (const FTowedCarriageAxle& Axle : Axles)
	{
		if (Axle.LeftBone.IsNone() || Axle.RightBone.IsNone() || Axle.Radius < MinRadius)
		{
			OutProblem = TEXT("an axle has no bones or no radius");
			return false;
		}
		if (Axle.LeftCentre.Y >= Axle.RightCentre.Y)
		{
			OutProblem = TEXT("the left wheel has to be on the -Y side");
			return false;
		}
		if (Axle.bCarriesWeight)
		{
			++NumCarrying;
			CarryingX += (Axle.LeftCentre.X + Axle.RightCentre.X) * 0.5;
		}
	}
	if (NumCarrying == 0)
	{
		OutProblem = TEXT("no axle carries the gun");
		return false;
	}
	if (FMath::Abs(CarryingX / NumCarrying - TowEye.X) < MinDrawbar)
	{
		OutProblem = TEXT("the tow eye is on top of the wheels");
		return false;
	}
	if (HullSize.GetMin() < MinHullSize)
	{
		OutProblem = TEXT("the hull has no size");
		return false;
	}
	return true;
}

FTowedCarriageLayout FTowedCarriageLayout::GetScaled(const float Scale) const
{
	FTowedCarriageLayout Scaled = *this;
	for (FTowedCarriageAxle& Axle : Scaled.Axles)
	{
		Axle.LeftCentre *= Scale;
		Axle.RightCentre *= Scale;
		Axle.Radius *= Scale;
		Axle.TrackThickness *= Scale;
	}
	Scaled.TowEye *= Scale;
	Scaled.CentreOfMass *= Scale;
	Scaled.HullSize *= Scale;
	Scaled.DrawbarPlay *= Scale;
	return Scaled;
}

const UTowedCarriageData* UTowedCarriageData::FindOn(const USkeletalMesh* Mesh)
{
	if (not IsValid(Mesh))
	{
		return nullptr;
	}
	// The engine only offers a getter that is not const; nothing is changed here.
	return const_cast<USkeletalMesh*>(Mesh)->GetAssetUserData<UTowedCarriageData>();
}
