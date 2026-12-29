// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertColumnRules.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

namespace VelbertColumnRulesPrivate
{
	double GetDistanceToLeg(const FVector& Place, const FVector& From, const FVector& To)
	{
		const FVector OnGround(Place.X, Place.Y, 0.0);
		return FMath::PointDistToSegment(OnGround, FVector(From.X, From.Y, 0.0), FVector(To.X, To.Y, 0.0));
	}

	/** @return The index of the nearest point from First on. */
	int32 FindNearest(const TArray<FVector>& Road, const FVector& Place, const int32 First)
	{
		int32 Best = First;
		for (int32 Index = First + 1; Index < Road.Num(); ++Index)
		{
			if (FVector::DistSquared2D(Road[Index], Place) < FVector::DistSquared2D(Road[Best], Place))
			{
				Best = Index;
			}
		}
		return Best;
	}

	/** @return The last point before the look where a waiting vehicle is not in the way of the one that comes back. */
	int32 FindWait(const TArray<FVector>& Road, const int32 Look)
	{
		constexpr double RoomCm = 1500.0;
		const TArray<FVector> WayBack(Road.GetData() + Look, Road.Num() - Look);
		int32 Wait = Look - 1;
		while (Wait > 0 && VelbertColumnRules::GetDistanceToRoad(Road[Wait], WayBack) <= RoomCm)
		{
			--Wait;
		}
		return Wait;
	}
}

FVelbertColumnPlan VelbertColumnRules::MakePlan(const TArray<FVector>& Road, const FVector& LieMiddle)
{
	using namespace VelbertColumnRulesPrivate;
	FVelbertColumnPlan Plan;
	Plan.Long = Road;
	Plan.Short = Road;
	if (Road.IsEmpty())
	{
		return Plan;
	}
	const int32 Look = FindNearest(Road, LieMiddle, 0);
	if (Look < 1 || Look >= Road.Num() - 1)
	{
		return Plan;
	}
	Plan.Look = Look;
	Plan.Wait = FindWait(Road, Look);
	Plan.Junction = Plan.Wait;
	Plan.Rejoin = FindNearest(Road, Road[Plan.Wait + 1], Look + 1);
	Plan.Short = TArray<FVector>(Road.GetData(), Plan.Wait + 1);
	Plan.Short.Append(Road.GetData() + Plan.Rejoin, Road.Num() - Plan.Rejoin);
	return Plan;
}

void VelbertColumnRules::MoveWaitBack(FVelbertColumnPlan& Plan, const FVector& Guns, const double FromGunsCm)
{
	constexpr double StepCm = 100.0;
	if (not Plan.GetHasClimb() || FVector::Dist2D(Plan.Long[Plan.Wait], Guns) >= FromGunsCm)
	{
		return;
	}
	for (int32 To = Plan.Wait; To > 1; --To)
	{
		const FVector Leg = Plan.Long[To - 1] - Plan.Long[To];
		const int32 Steps = FMath::FloorToInt32(Leg.Size2D() / StepCm);
		for (int32 Step = 1; Step < Steps; ++Step)
		{
			const FVector Place = Plan.Long[To] + Leg * (static_cast<double>(Step) / Steps);
			if (FVector::Dist2D(Place, Guns) < FromGunsCm)
			{
				continue;
			}
			// Both ways are the same up to the junction, so all later points move up by one.
			Plan.Long.Insert(Place, To);
			Plan.Short.Insert(Place, To);
			Plan.Wait = To;
			++Plan.Junction;
			++Plan.Look;
			++Plan.Rejoin;
			return;
		}
	}
}

bool VelbertColumnRules::GetIsAimedAtColumn(const FVector& Place, const TArray<FVector>& Vehicles, const double SplashCm)
{
	constexpr double LeastReachCm = 1500.0;
	// Shells do not fall exactly where they were aimed.
	constexpr double SpreadCm = 500.0;
	const double Reach = FMath::Max(LeastReachCm, SplashCm + SpreadCm);
	return Vehicles.ContainsByPredicate([&Place, Reach](const FVector& Vehicle) { return FVector::Dist2D(Vehicle, Place) <= Reach; });
}

bool VelbertColumnRules::GetIsStrikeOnRoad(const FVector& LineStart, const FVector& LineEnd, const TArray<FVector>& Road, const double ReachCm)
{
	const auto Flatten = [](const FVector& Place) { return FVector(Place.X, Place.Y, 0.0); };
	for (int32 Index = 1; Index < Road.Num(); ++Index)
	{
		FVector OnLine;
		FVector OnRoad;
		FMath::SegmentDistToSegmentSafe(Flatten(LineStart), Flatten(LineEnd), Flatten(Road[Index - 1]), Flatten(Road[Index]), OnLine, OnRoad);
		if (FVector::Dist2D(OnLine, OnRoad) <= ReachCm)
		{
			return true;
		}
	}
	return false;
}

FVelbertColumnWay VelbertColumnRules::GetFleeWay(const FVelbertColumnPlan& Plan, const FVelbertColumnWay& Way)
{
	if (not Plan.GetHasClimb() || not Way.bIsLong || Way.Next > Plan.Look)
	{
		return Way;
	}
	FVelbertColumnWay Out = Way;
	Out.bIsLong = Way.Next > Plan.Junction;
	Out.Next = Out.bIsLong ? Plan.Rejoin : Way.Next;
	return Out;
}

bool VelbertColumnRules::GetIsUp(const FVelbertColumnPlan& Plan, const FVelbertColumnWay& Way)
{
	return Plan.GetHasClimb() && Way.bIsLong && Way.Next > Plan.Wait && Way.Next <= Plan.Rejoin;
}

double VelbertColumnRules::GetDistanceToRoad(const FVector& Place, const TArray<FVector>& Road)
{
	double Least = Road.IsEmpty() ? TNumericLimits<double>::Max() : FVector::Dist2D(Place, Road[0]);
	for (int32 Index = 1; Index < Road.Num(); ++Index)
	{
		Least = FMath::Min(Least, VelbertColumnRulesPrivate::GetDistanceToLeg(Place, Road[Index - 1], Road[Index]));
	}
	return Least;
}

bool VelbertColumnRules::GetIsInSight(const FVector& Unit, const TArray<FVector>& Road, const FVector& Vehicle,
                                      const double StripCm, const double LookCm)
{
	return FVector::DistSquared2D(Unit, Vehicle) <= FMath::Square(LookCm) && GetDistanceToRoad(Unit, Road) <= StripCm;
}

bool VelbertColumnRules::GetIsStripShown(const FVelbertState& State, const FName Film, const float FilmSeconds)
{
	// The second at which the film of the arrival lights the strip up.
	constexpr float StripSecond = 4.4f;
	const bool bIsComing = State.Stage == EVelbertStageId::GoHome && not State.bIsLieBroken && not State.GetIsOver()
		&& not State.Column.bIsGone;
	if (not bIsComing || Film == TEXT("LieFalls3"))
	{
		return false;
	}
	return Film != TEXT("ColumnArrives") || FilmSeconds >= StripSecond;
}

bool VelbertColumnRules::GetMustStand(const bool bStandsNow, const double ToNextVehicle, const double GapCm)
{
	constexpr double TooCloseShare = 0.6;
	return ToNextVehicle < (bStandsNow ? GapCm : GapCm * TooCloseShare);
}

FVector VelbertColumnRules::GetPlaceBeforeEnd(const TArray<FVector>& Way, const double Cm, int32& OutNext)
{
	OutNext = 0;
	if (Way.IsEmpty())
	{
		return FVector::ZeroVector;
	}
	double Left = Cm;
	for (int32 Next = Way.Num() - 1; Next > 0; --Next)
	{
		const double Leg = FVector::Dist2D(Way[Next], Way[Next - 1]);
		if (Leg > 0.0 && Left <= Leg)
		{
			OutNext = Next;
			return FMath::Lerp(Way[Next], Way[Next - 1], Left / Leg);
		}
		Left -= Leg;
	}
	return Way[0];
}
