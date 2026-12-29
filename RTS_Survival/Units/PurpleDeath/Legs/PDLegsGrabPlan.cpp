// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsGrabPlan.h"

#include "PDLegRig.h"
#include "PDLegsMath.h"

namespace PDLegsGrabPlanPrivate
{
	using namespace PDLegsMath;

	// The roof is looked at in rings round the middle, as wide as the trunk of the creature.
	constexpr double RoofRings[] = {12.0, 28.0, 44.0};
	constexpr int32 RoofSpokes = 8;

	// Directions that a leg tries, away from its natural one, in degrees.
	constexpr double LargestTurn = 32.0;
	constexpr double TurnStep = 8.0;
	constexpr double TurnCost = 0.5;
	constexpr double FirstReach = 0.18;
	constexpr double LastReach = 0.92;

	// Lower than this below its deck the hull is running gear, nothing to hold on to.
	constexpr double DeckDepth = 75.0;
	constexpr double EdgeStep = 1.5;
	// The claw closes round the edge from outside.
	constexpr double HookOutside = 1.0;
	constexpr double HookDepth = 9.0;
	constexpr double ApproachOut = 36.0;
	constexpr double ApproachUp = 26.0;
	constexpr double GripApproachUp = 55.0;

	// A leg that is bent like this grips best.
	constexpr double BestBend = 0.72;
	constexpr double BendCost = 1.6;
	constexpr double GripCost = 0.55;

	constexpr double LegThickness = 14.0;
	constexpr double ClashCost = 0.1;
	constexpr double WorstClash = 14.0;
	constexpr double ClashStep = 0.2;
	// The last piece of the claw touches the hull and has to.
	constexpr double ClawTouches = 0.65;

	/** The vehicle cut along the direction of a leg: heights at even distances from the hip. */
	struct FOutline
	{
		static constexpr double Step = 6.0;
		FVector From = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		TArray<double> Heights;
		TArray<bool> IsHull;

		FVector GetPlace(const double Distance) const { return GetFlat(From + Direction * Distance); }
		double GetHeight(const double Distance) const
		{
			const int32 Index = FMath::RoundToInt32(Distance / Step);
			return Heights.IsValidIndex(Index) ? Heights[Index] : FPDGrabField::Nothing;
		}
	};

	double GetDeck(const FPDGrabTarget& Target)
	{
		return Target.Parts[0].GetHighest();
	}

	FOutline CutOutline(const FPDLeg& Leg, const FPDGrabTarget& Target, const FVector& Hip, const FVector& Direction)
	{
		FOutline Outline;
		Outline.From = Hip;
		Outline.Direction = Direction;
		const double Drop = Hip.Z - GetDeck(Target);
		const double Furthest = FMath::Sqrt(FMath::Max(FMath::Square(LastReach * Leg.Length) - Drop * Drop, 0.0));
		for (double Distance = 0.0; Distance <= Furthest; Distance += FOutline::Step)
		{
			bool bIsTurret = false;
			Outline.Heights.Add(Target.GetHeight(Outline.GetPlace(Distance), bIsTurret));
			Outline.IsHull.Add(not bIsTurret);
		}
		return Outline;
	}

	/** @return Index of the first point that is far enough from the hip. */
	int32 GetFirstPoint(const FPDLeg& Leg)
	{
		return FMath::CeilToInt32(FirstReach * Leg.Length / FOutline::Step);
	}

	/** Hooks round the outer edge of the hull. */
	bool FindHook(const FPDLeg& Leg, const FPDGrabTarget& Target, const FOutline& Outline, FPDGrabHold& OutHold)
	{
		const double Least = GetDeck(Target) - DeckDepth;
		int32 LastOn = INDEX_NONE;
		for (int32 Point = GetFirstPoint(Leg); Point < Outline.Heights.Num(); ++Point)
		{
			LastOn = Outline.IsHull[Point] && Outline.Heights[Point] > Least ? Point : LastOn;
		}
		// The hull has to end within reach, or there is no edge to hook round.
		if (LastOn == INDEX_NONE || LastOn == Outline.Heights.Num() - 1)
		{
			return false;
		}
		double Edge = LastOn * FOutline::Step;
		double Height = Outline.Heights[LastOn];
		for (double Further = Edge; Further < Edge + FOutline::Step; Further += EdgeStep)
		{
			bool bIsTurret = false;
			const double There = Target.GetHeight(Outline.GetPlace(Further), bIsTurret);
			Edge = There > Least ? Further : Edge;
			Height = There > Least ? There : Height;
		}
		const FVector Lip = Outline.GetPlace(Edge + HookOutside) + FVector(0.0, 0.0, Height);
		OutHold.Claw = Lip - FVector(0.0, 0.0, HookDepth);
		OutHold.Approach = Lip + Outline.Direction * ApproachOut + FVector(0.0, 0.0, ApproachUp);
		OutHold.bIsHooked = true;
		return true;
	}

	/** Stands on the hull where no edge is within reach. */
	bool FindGrip(const FPDLeg& Leg, const FPDGrabTarget& Target, const FOutline& Outline, FPDGrabHold& OutHold)
	{
		double Best = MAX_dbl;
		for (int32 Point = GetFirstPoint(Leg); Point < Outline.Heights.Num(); ++Point)
		{
			const FVector Place = Outline.GetPlace(Point * FOutline::Step) + FVector(0.0, 0.0, Outline.Heights[Point]);
			const double Bend = FMath::Abs(FVector::Dist(Place, Outline.From) / Leg.Length - BestBend);
			if (Outline.IsHull[Point] && Outline.Heights[Point] > GetDeck(Target) - DeckDepth && Bend < Best)
			{
				Best = Bend;
				OutHold.Claw = Place;
			}
		}
		OutHold.Approach = OutHold.Claw + FVector(0.0, 0.0, GripApproachUp);
		OutHold.Cost = GripCost;
		return Best < MAX_dbl;
	}

	/** @return How deep the bent leg would run through the hull or the turret, in cm. */
	double GetClash(const FPDLeg& Leg, const FTransform& Seat, const FOutline& Outline, const FPDGrabHold& Hold)
	{
		FPDLeg::FPose Pose;
		Leg.Solve(Seat.GetRotation().UnrotateVector(Hold.Claw - Seat.GetLocation()), Pose);
		double Deepest = 0.0;
		for (int32 Part = 0; Part < Leg.NumParts; ++Part)
		{
			const double Last = Part == Leg.NumParts - 1 ? ClawTouches : 1.0;
			for (double Share = ClashStep; Share <= Last; Share += ClashStep)
			{
				const FVector Point = Seat.TransformPosition(FMath::Lerp(Pose.Joints[Part], Pose.Joints[Part + 1], Share));
				const double Distance = FVector::DotProduct(Point - Outline.From, Outline.Direction);
				Deepest = FMath::Max(Deepest, Outline.GetHeight(Distance) + LegThickness - Point.Z);
			}
		}
		return Deepest;
	}

	TArray<FPDGrabHold> FindHolds(const FPDLeg& Leg, const FPDGrabTarget& Target, const FTransform& Seat)
	{
		TArray<FPDGrabHold> Holds;
		const FVector Hip = Seat.TransformPosition(Leg.GetHip());
		const FVector Natural = Seat.GetRotation().RotateVector(GetFlat(Leg.GetRestTip() - Leg.GetHip()).GetSafeNormal());
		for (double Turn = -LargestTurn; Turn <= LargestTurn; Turn += TurnStep)
		{
			FPDGrabHold Hold;
			Hold.Outward = FQuat(FVector::UpVector, FMath::DegreesToRadians(Turn)).RotateVector(Natural);
			const FOutline Outline = CutOutline(Leg, Target, Hip, Hold.Outward);
			if (not FindHook(Leg, Target, Outline, Hold) && not FindGrip(Leg, Target, Outline, Hold))
			{
				continue;
			}
			const double Bend = FVector::Dist(Hold.Claw, Hip) / Leg.Length;
			const double Clash = GetClash(Leg, Seat, Outline, Hold);
			Hold.Cost += TurnCost * FMath::Square(Turn / LargestTurn) + BendCost * FMath::Square(Bend - BestBend) +
				ClashCost * Clash;
			if (Bend < LastReach && Clash < WorstClash)
			{
				Holds.Add(Hold);
			}
		}
		Holds.Sort([](const FPDGrabHold& First, const FPDGrabHold& Second)
		{
			return First.Cost < Second.Cost;
		});
		return Holds;
	}

	FTransform FindSeat(const FPDLegRig& Rig, const FPDGrabTarget& Target, const FVector& Heading)
	{
		// Above the axis of the turret, so that the sting stays in its hole when the turret turns.
		const FVector Middle = GetFlat(Target.bHasTurret ? Target.Axis
			: Target.Parts[0].Place.TransformPosition(Target.Parts[0].Field->GetBox().GetCenter()));
		bool bIsTurret = false;
		double Roof = Target.GetHeight(Middle, bIsTurret);
		for (const double Ring : RoofRings)
		{
			for (int32 Spoke = 0; Spoke < RoofSpokes; ++Spoke)
			{
				const double Angle = UE_DOUBLE_TWO_PI * Spoke / RoofSpokes;
				const FVector Place = Middle + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Ring;
				Roof = FMath::Max(Roof, Target.GetHeight(Place, bIsTurret));
			}
		}
		// The creature is alike in front and behind; along the hull its legs fit best.
		const FQuat Turn(FVector::UpVector, Heading.X < 0.0 ? UE_DOUBLE_PI : 0.0);
		const FVector Sting = Turn.RotateVector(Rig.Sting);
		return FTransform(Turn, FVector(Middle.X - Sting.X, Middle.Y - Sting.Y, Roof - Sting.Z));
	}
}

double FPDGrabTarget::GetHeight(const FVector& Place, bool& bOutIsTurret) const
{
	double Height = FPDGrabField::Nothing;
	bOutIsTurret = false;
	for (const FPDGrabPart& Part : Parts)
	{
		if (not Part.Field)
		{
			continue;
		}
		const FVector Local = Part.Place.GetRotation().UnrotateVector(PDLegsMath::GetFlat(Place - Part.Place.GetLocation()));
		const FVector Scale = Part.Place.GetScale3D();
		const double OnPart = Part.Field->GetHeight(Local.X / Scale.X, Local.Y / Scale.Y);
		const double There = OnPart * Scale.Z + Part.Place.GetLocation().Z;
		if (OnPart > FPDGrabField::Nothing && There > Height)
		{
			Height = There;
			bOutIsTurret = Part.bIsTurret;
		}
	}
	return Height;
}

bool FPDGrabPlan::GetIsPossible() const
{
	int32 NumHolding = 0;
	for (const TArray<FPDGrabHold>& LegHolds : Holds)
	{
		NumHolding += LegHolds.IsEmpty() ? 0 : 1;
	}
	return NumHolding > 0 && NumHolding >= Holds.Num() - 1;
}

FPDGrabPlan FPDGrabPlan::Make(const FPDLegRig& Rig, const FPDGrabTarget& Target, const FVector& Heading)
{
	using namespace PDLegsGrabPlanPrivate;
	FPDGrabPlan Plan;
	if (not Target.GetIsValid())
	{
		return Plan;
	}
	Plan.Seat = FindSeat(Rig, Target, Heading);
	for (const FPDLeg& Leg : Rig.Legs)
	{
		Plan.Holds.Add(FindHolds(Leg, Target, Plan.Seat));
	}
	return Plan;
}
