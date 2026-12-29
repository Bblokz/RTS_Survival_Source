// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormCoil.h"

#include "PDLegsGrabPlan.h"
#include "PDWormArm.h"
#include "PDWormRig.h"

namespace PDWormCoilPrivate
{
	constexpr double WayStep = 12.0;
	// Largest bend at a joint in the ring, in radians.
	constexpr double RingBend = 0.39;
	constexpr double HeightBend = 0.33;
	constexpr double Room = 8.0;
	// It winds in towards the ring over this angle, and then goes on round it.
	constexpr double WindsIn = 2.6;
	constexpr double RingAngle = 4.7;
	constexpr double WindsFrom = 1.55;
	constexpr double StartsLater = 0.35;
	constexpr double GunRadius = 14.0;
	constexpr int32 NumSmoothings = 150;
	constexpr int32 NumLevelPoints = 24;

	double GetGunHeight(const FPDGrabTarget& Target, const FVector& Place, const double Radius)
	{
		if (not Target.bHasGun)
		{
			return FPDGrabField::Nothing;
		}
		const FVector Along(Target.GunTo.X - Target.GunFrom.X, Target.GunTo.Y - Target.GunFrom.Y, 0.0);
		const FVector Out(Place.X - Target.GunFrom.X, Place.Y - Target.GunFrom.Y, 0.0);
		const double Share = FMath::Clamp(FVector::DotProduct(Out, Along) / FMath::Max(FVector::DotProduct(Along, Along), 1.0), 0.0, 1.0);
		const double Off = (Out - Along * Share).Size();
		const double Reach = Radius + GunRadius;
		return Off < Reach ? Target.GunTo.Z + FMath::Sqrt(Reach * Reach - Off * Off) : FPDGrabField::Nothing;
	}

	/** Lifts the way where it would bend too sharply up or down, so it never sinks into anything. */
	void Smooth(TArray<FVector>& Way, const int32 First, const double Curvature)
	{
		// Over an edge it goes in a bend: the highest of all bends that touch the way from above.
		TArray<double> Heights;
		for (const FVector& Place : Way)
		{
			Heights.Add(Place.Z);
		}
		for (int32 Index = First; Index < Way.Num(); ++Index)
		{
			for (int32 Other = First; Other < Way.Num(); ++Other)
			{
				Way[Index].Z = FMath::Max(Way[Index].Z, Heights[Other] - 0.5 * Curvature * FMath::Square(WayStep * (Index - Other)));
			}
		}
		// And it does not fill narrow dips.
		const double Most = 0.5 * Curvature * WayStep * WayStep;
		for (int32 Round = 0; Round < NumSmoothings; ++Round)
		{
			for (int32 Index = First + 1; Index + 1 < Way.Num(); ++Index)
			{
				Way[Index].Z = FMath::Max(Way[Index].Z, 0.5 * (Way[Index - 1].Z + Way[Index + 1].Z) - Most);
			}
		}
	}
}

double FPDWormCoil::GetRestHeight(const FPDGrabTarget& Target, const FVector& Place, const double Radius)
{
	constexpr int32 NumSteps = 5;
	double Highest = FMath::Max(Target.GroundHeight + Radius, PDWormCoilPrivate::GetGunHeight(Target, Place, Radius));
	for (int32 Sample = 0; Sample < FMath::Square(2 * NumSteps + 1); ++Sample)
	{
		const FVector Off(Radius * (Sample % (2 * NumSteps + 1) - NumSteps) / NumSteps,
			Radius * (Sample / (2 * NumSteps + 1) - NumSteps) / NumSteps, 0.0);
		const double Rest = Radius * Radius - Off.X * Off.X - Off.Y * Off.Y;
		if (Rest < 0.0)
		{
			continue;
		}
		bool bIsTurret = false;
		Highest = FMath::Max(Highest, Target.GetHeight(Place + Off, bIsTurret) + FMath::Sqrt(Rest));
	}
	return Highest;
}

FPDWormCoil FPDWormCoil::Make(const FPDWormRig& Rig, const FPDGrabTarget& Target, const FVector& Head, const FVector& Direction)
{
	using namespace PDWormCoilPrivate;
	FPDWormCoil Coil;
	if (not Target.GetIsValid())
	{
		return Coil;
	}
	const FBox Hull = Target.Parts[0].Field->GetBox();
	const FVector Centre = Target.bHasTurret ? FVector(Target.Axis.X, Target.Axis.Y, 0.0) : Hull.GetCenter();
	double Ring = Rig.GetLongestBone() / RingBend;
	for (const FPDGrabPart& Part : Target.Parts)
	{
		const FBox Box = Part.Field->GetBox();
		Ring = Part.bIsTurret ? FMath::Max(Ring, FMath::Max(-Box.Min.Y, Box.Max.Y) + Rig.BodyRadius + Room) : Ring;
	}
	bool bIsTurret = false;
	Coil.Roof = FVector(Centre.X, Centre.Y, FMath::Max(Target.GetHeight(Centre, bIsTurret), Target.GroundHeight));

	const FVector Out(Head.X - Centre.X, Head.Y - Centre.Y, 0.0);
	const double Sense = FVector::CrossProduct(Out, Direction).Z < 0.0 ? -1.0 : 1.0;
	const double From = FMath::Atan2(Out.Y, Out.X) + Sense * StartsLater;
	const double Outer = FMath::Max(WindsFrom * Ring, FMath::Min(Out.Size(), 0.5 * Hull.GetSize().Size2D() + Rig.BodyRadius));
	TArray<FVector> Round;
	double Angle = 0.0;
	while (Angle < WindsIn + RingAngle)
	{
		const double Radius = FMath::Lerp(Outer, Ring, FMath::SmoothStep(0.0, 1.0, Angle / WindsIn));
		const double Turn = From + Sense * Angle;
		FVector Place = Centre + FVector(FMath::Cos(Turn) * Radius, FMath::Sin(Turn) * Radius, 0.0);
		Place.Z = GetRestHeight(Target, Place, Rig.BodyRadius);
		Round.Add(Place);
		Angle += WayStep / Radius;
	}
	FPDWormCourse Approach;
	Approach.Start(Head, 1.0);
	Approach.AddBend(Direction, Round[0], FVector(Round[1].X - Round[0].X, Round[1].Y - Round[0].Y, 0.0).GetSafeNormal());
	Coil.Way.Add(Head);
	while (not Approach.GetIsDone())
	{
		Coil.Way.Add(Approach.Advance(1.0, 0.0, WayStep));
	}
	const int32 First = Coil.Way.Num() / 2;
	for (int32 Index = First; Index < Coil.Way.Num(); ++Index)
	{
		Coil.Way[Index].Z = FMath::Max(Coil.Way[Index].Z, GetRestHeight(Target, Coil.Way[Index], Rig.BodyRadius));
	}
	for (int32 Index = FMath::Max(Round.Num() - NumLevelPoints, 1); Index < Round.Num(); ++Index)
	{
		// It ends level: from a way that goes down the neck would dip into the deck before it rises.
		Round[Index].Z = FMath::Max(Round[Index].Z, Round[Index - 1].Z);
	}
	Coil.Way.Append(Round);
	Smooth(Coil.Way, First, HeightBend / Rig.GetLongestBone());
	return Coil;
}
