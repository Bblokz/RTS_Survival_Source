// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDLegsGrabPlan.h"

/** A tank made of boxes, for tests without the engine. */
namespace PDLegsTestTank
{
	constexpr double Deck = 170.0;
	constexpr double RoofHeight = 270.0;
	constexpr double FenderHeight = 125.0;

	inline void AddBox(TArray<FVector>& Points, TArray<uint32>& Indices, const FVector& Low, const FVector& High)
	{
		// The top is all that counts from above.
		const uint32 First = Points.Num();
		Points.Add(FVector(Low.X, Low.Y, High.Z));
		Points.Add(FVector(High.X, Low.Y, High.Z));
		Points.Add(High);
		Points.Add(FVector(Low.X, High.Y, High.Z));
		Points.Add(FVector(Low.X, Low.Y, Low.Z));
		for (const uint32 Corner : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 1u, 4u})
		{
			Indices.Add(First + Corner);
		}
	}

	/** A tank with fenders that stand out, a turret with a bin behind it, and a rod that nothing can hold on to. */
	inline FPDGrabTarget MakeTank()
	{
		TArray<FVector> Points;
		TArray<uint32> Indices;
		AddBox(Points, Indices, FVector(-280.0, -100.0, 40.0), FVector(260.0, 100.0, Deck));
		AddBox(Points, Indices, FVector(-290.0, -155.0, 110.0), FVector(270.0, 155.0, FenderHeight));
		AddBox(Points, Indices, FVector(-200.0, 175.0, 110.0), FVector(200.0, 178.0, FenderHeight));
		FPDGrabTarget Tank;
		Tank.Parts.Add({MakeShared<const FPDGrabField>(FPDGrabField::Build(Points, Indices)), FTransform::Identity, false});
		Points.Reset();
		Indices.Reset();
		AddBox(Points, Indices, FVector(-110.0, -90.0, 0.0), FVector(110.0, 90.0, RoofHeight - Deck));
		AddBox(Points, Indices, FVector(-180.0, -60.0, 10.0), FVector(-100.0, 60.0, 70.0));
		Tank.Parts.Add({MakeShared<const FPDGrabField>(FPDGrabField::Build(Points, Indices)), FTransform::Identity, true});
		Tank.bHasTurret = true;
		Tank.bHasGun = true;
		return Tank;
	}
}
