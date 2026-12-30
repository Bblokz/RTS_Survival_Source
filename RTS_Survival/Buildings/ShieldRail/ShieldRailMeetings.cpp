// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMeetings.h"

#include "ShieldRailNetwork.h"

namespace ShieldRailMeetingsPrivate
{
	constexpr double LookAheadSeconds = 60.0;
	constexpr double StepSeconds = 0.5;
	// Less than between the tracks of a passing bay, more than half of what two cars close in per step.
	constexpr double SameTrack = 450.0;
	// Of the middle and both ends of a waiting car to the way of the other one; both are 532 wide.
	constexpr double ClearOfWay = 580.0;
	constexpr double HalfCar = 500.0;
	constexpr double EndRoom = 620.0;
	constexpr double SpotStep = 200.0;
	constexpr double LargestReach = 20000.0;
	// The other car stops at the smaller one, so that it never blocks a switch that was free when the place was picked.
	constexpr double LetInDistance = 1350.0;
	constexpr double RoomToTurnOff = 1700.0;
	constexpr double Arrived = 50.0;

	struct FCandidate
	{
		FShieldRailSpot Spot;
		FVector Location = FVector::ZeroVector;
		double Distance = 0.0;
	};

	bool GetIsUsable(const FShieldRailNetwork& Network, const FShieldRailStretch& Stretch)
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		return Track != nullptr && Track->bIsBuilt && Track->Source != EShieldRailTrackSource::Exit &&
			Track->Source != EShieldRailTrackSource::Spur && Track->Source != EShieldRailTrackSource::Supply;
	}

	bool GetIsCarClear(const FShieldRailCurve& Curve, const double Distance, const FShieldRailMover& Passer)
	{
		if (not Passer.bIsDriving)
		{
			return FVector::Dist2D(Curve.GetLocation(Distance), Passer.Location) > ShieldRailMeetings::SafeDistance;
		}
		const double Length = Curve.GetLength();
		for (const double Offset : {-HalfCar, 0.0, HalfCar})
		{
			const FVector Point = Curve.GetLocation(FMath::Clamp(Distance + Offset, 0.0, Length));
			if (Passer.Way.GetGapTo(Point, Passer.Distance - Passer.LengthBehind) < ClearOfWay)
			{
				return false;
			}
		}
		return true;
	}

	/** @return The nearest free place on each stretch, the nearest of all first. */
	TArray<FCandidate> GetCandidates(
		const FShieldRailNetwork& Network, const FShieldRailMover& Waiter, const FShieldRailMover& Passer,
		const TArray<FVector>& Taken)
	{
		TArray<FCandidate> Candidates;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			const double Length = Stretch.Curve.GetLength();
			if (Length < 2.0 * EndRoom || not GetIsUsable(Network, Stretch))
			{
				continue;
			}
			const TArray<FVector2D> Cuts = Network.GetCutsOnStretch(Stretch);
			FCandidate Best;
			Best.Distance = LargestReach;
			const int32 StepCount = FMath::CeilToInt32((Length - 2.0 * EndRoom) / SpotStep) + 1;
			for (int32 Step = 0; Step <= StepCount; ++Step)
			{
				const double Along = EndRoom + (Length - 2.0 * EndRoom) * Step / StepCount;
				const FVector Location = Stretch.Curve.GetLocation(Along);
				const double Distance = FVector::Dist2D(Location, Waiter.Location);
				const auto GetIsTaken = [&Location](const FVector& Other)
				{
					return FVector::Dist2D(Location, Other) < ShieldRailMeetings::SafeDistance;
				};
				const auto GetIsCut = [Along](const FVector2D& Cut)
				{
					return Cut.X < Along + HalfCar && Cut.Y > Along - HalfCar;
				};
				if (Distance < Best.Distance && not GetIsTaken(Passer.Location) && not Taken.ContainsByPredicate(GetIsTaken) &&
					not Cuts.ContainsByPredicate(GetIsCut) && GetIsCarClear(Stretch.Curve, Along, Passer))
				{
					Best = {{Stretch.Id, Along}, Location, Distance};
				}
			}
			if (Best.Spot.GetIsValid())
			{
				Candidates.Add(Best);
			}
		}
		Candidates.Sort([](const FCandidate& Left, const FCandidate& Right) { return Left.Distance < Right.Distance; });
		return Candidates;
	}

	/** @return Whether nobody stands on a way. */
	bool GetIsWayFree(const FShieldRailWay& Way, const TArray<FVector>& Taken)
	{
		return not Taken.ContainsByPredicate([&Way](const FVector& Other) { return Way.GetGapTo(Other, 0.0) < SameTrack; });
	}

	/** @return Whether a car on this way meets none of the cars that drive to a waiting place. */
	bool GetIsClearOfAll(
		const FShieldRailMover& Waiter, const FShieldRailWay& Way, const TArray<FShieldRailMover>& UnderWay)
	{
		FShieldRailMover Moving = Waiter;
		Moving.Way = Way;
		Moving.Distance = 0.0;
		Moving.bIsDriving = true;
		return not UnderWay.ContainsByPredicate([&Moving](const FShieldRailMover& Other)
		{
			return ShieldRailMeetings::GetWillMeet(Moving, Other);
		});
	}
}

FVector FShieldRailMover::GetLocationAfter(const double Seconds) const
{
	return bIsDriving ? Way.GetLocation(Distance + Speed * Seconds) : Location;
}

TOptional<FVector> FShieldRailMover::GetStopWithin(const double Seconds) const
{
	const bool bStopsInTime = bIsDriving && GetLeft() <= Speed * Seconds;
	return bStopsInTime ? Way.GetLocation(Way.GetLength()) : TOptional<FVector>();
}

bool ShieldRailMeetings::GetWillMeet(const FShieldRailMover& First, const FShieldRailMover& Second)
{
	using namespace ShieldRailMeetingsPrivate;
	if (not First.bIsDriving && not Second.bIsDriving)
	{
		return false;
	}
	const double LastSecond = FMath::Min(
		LookAheadSeconds, FMath::Max(First.GetLeft() / First.Speed, Second.GetLeft() / Second.Speed));
	for (double Seconds = 0.0; Seconds <= LastSecond; Seconds += StepSeconds)
	{
		const FVector FirstHere = First.GetLocationAfter(Seconds);
		const FVector SecondHere = Second.GetLocationAfter(Seconds);
		if (FVector::Dist2D(FirstHere, SecondHere) >= SameTrack)
		{
			continue;
		}
		const FVector FirstStep = First.GetLocationAfter(Seconds + StepSeconds) - FirstHere;
		const FVector SecondStep = Second.GetLocationAfter(Seconds + StepSeconds) - SecondHere;
		// A car that is nearly there stops beside the other one.
		const bool bFirstGoesOn = First.GetLeft() - First.Speed * Seconds > SafeDistance;
		const bool bSecondGoesOn = Second.GetLeft() - Second.Speed * Seconds > SafeDistance;
		const bool bAreHeadOn = FVector::DotProduct(FirstStep.GetSafeNormal2D(), SecondStep.GetSafeNormal2D()) < -0.5;
		if (bFirstGoesOn && bSecondGoesOn ? bAreHeadOn : bFirstGoesOn || bSecondGoesOn)
		{
			return true;
		}
	}
	return false;
}

bool ShieldRailMeetings::FindWaitingPlace(
	const FShieldRailNetwork& Network, const FShieldRailMover& Waiter, const FShieldRailMover& Passer,
	const TArray<FVector>& Taken, FShieldRailWaitingPlace& OutPlace, const TArray<FShieldRailMover>& UnderWay,
	const int32 LargestRouteCount)
{
	using namespace ShieldRailMeetingsPrivate;
	const FShieldRailSpot From = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Waiter.Location));
	if (not From.GetIsValid())
	{
		return false;
	}
	// It may drive towards the other car only as long as the switch is well before that one.
	const double Room = FMath::Min(RoomToTurnOff, FVector::Dist2D(Waiter.Location, Passer.Location) - Arrived);
	bool bHasPlace = false;
	int32 RouteCount = 0;
	for (const FCandidate& Candidate : GetCandidates(Network, Waiter, Passer, Taken))
	{
		// A way is never shorter than the straight line.
		const bool bIsFarther = bHasPlace && Candidate.Distance / Waiter.Speed >= OutPlace.Seconds;
		if (bIsFarther || RouteCount++ >= LargestRouteCount)
		{
			break;
		}
		FShieldRailWay Way;
		if (not ShieldRailTravel::FindRoute(Network, From, Candidate.Spot, Way) ||
			Way.GetGapTo(Passer.Location, 0.0) < Room || not GetIsWayFree(Way, Taken) ||
			not GetIsClearOfAll(Waiter, Way, UnderWay))
		{
			continue;
		}
		const double Seconds = Way.GetLength() / Waiter.Speed;
		if (not bHasPlace || Seconds < OutPlace.Seconds)
		{
			OutPlace = {Candidate.Location, MoveTemp(Way), Seconds};
			bHasPlace = true;
		}
	}
	return bHasPlace;
}

bool ShieldRailMeetings::GetIsClearOf(
	const FShieldRailNetwork& Network, const FVector& Place, const FShieldRailMover& Passer)
{
	const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Place));
	const FShieldRailStretch* Stretch = Network.FindStretch(Spot.StretchId);
	return Stretch != nullptr && ShieldRailMeetingsPrivate::GetIsCarClear(Stretch->Curve, Spot.Distance, Passer);
}

bool ShieldRailMeetings::GetMustLetIn(const FShieldRailMover& Passer, const FShieldRailMover& Waiter)
{
	using namespace ShieldRailMeetingsPrivate;
	return Waiter.GetLeft() > Arrived &&
		Waiter.Way.GetGapTo(Passer.Location, Waiter.Distance) < LetInDistance;
}

TOptional<FVector> ShieldRailMeetings::FindRefuge(
	const FShieldRailNetwork& Network, const TArray<FShieldRailSpot>& Spots, const FVector& From,
	const FShieldRailMover& Passer)
{
	// The passer may have to back up for it, so a place on track that it has behind it is the second choice.
	for (const double PasserDistance : {0.0, Passer.Distance})
	{
		TOptional<FVector> Refuge;
		for (const FShieldRailSpot& Spot : Spots)
		{
			const FVector Place = ShieldRailTravel::GetLocation(Network, Spot);
			const bool bIsNearer = not Refuge.IsSet() ||
				FVector::DistSquared2D(Place, From) < FVector::DistSquared2D(Refuge.GetValue(), From);
			if (bIsNearer && Passer.Way.GetGapTo(Place, PasserDistance) > SafeDistance)
			{
				Refuge = Place;
			}
		}
		if (Refuge.IsSet())
		{
			return Refuge;
		}
	}
	return {};
}

bool ShieldRailMeetings::GetIsPast(const FShieldRailMover& Passer, const FVector& Place)
{
	return not Passer.bIsDriving || Passer.Way.GetGapTo(Place, Passer.Distance) > SafeDistance;
}

bool ShieldRailMeetings::GetCanGoOn(const FShieldRailMover& Onward, const FShieldRailMover& Passer)
{
	using namespace ShieldRailMeetingsPrivate;
	if (GetWillMeet(Onward, Passer))
	{
		return false;
	}
	// Not into the side of a car that is just driving by.
	const FVector Here = Passer.Location;
	double Gap = UE_DOUBLE_BIG_NUMBER;
	for (double Along = 0.0; Along <= FMath::Min(LetInDistance, Onward.Way.GetLength()); Along += 100.0)
	{
		Gap = FMath::Min(Gap, FVector::Dist2D(Onward.Way.GetLocation(Along), Here));
	}
	return not Passer.bIsDriving || Gap > SafeDistance;
}
