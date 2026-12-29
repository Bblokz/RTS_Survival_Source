// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainRightOfWay.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"

namespace ShieldRailTrainRightOfWayPrivate
{
	// A small loop is never free for as long as that. A car with a few seconds of work only needs this long after it arrives,
	// and leaves again when the train is this near.
	constexpr double BriefStaySeconds = 9.0;
	constexpr double BriefLeaveSeconds = 4.0;
	constexpr double StepSeconds = 0.5;
	// Of the way that is looked at, from the front.
	constexpr double LongestWayAhead = 30000.0;
	constexpr double HalfCar = 500.0;
	// Side by side, from middle to middle: both half widths and a hand.
	constexpr double Clearance = 520.0;
	constexpr double BodyStep = 300.0;
	// A meeting this near to the front end is one with the front.
	constexpr double FrontLength = 700.0;
	constexpr double GapBeforeCar = 250.0;
	// What a car on the track can do, and how long it takes until it notices.
	constexpr double CarBraking = 500.0;
	constexpr double CarNoticesAfter = 0.3;
	constexpr double RoomSearch = 5000.0;
	constexpr double RoomStep = 50.0;
	constexpr double UnderTrain = 300.0;
	constexpr double TrackStep = 200.0;

	/** @return Places on the train while its front is somewhere along its way, the front first. */
	TArray<FVector> GetBody(const FShieldRailTrainPresence& Train, const double Front)
	{
		TArray<FVector> Body;
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Train.Length / BodyStep));
		for (int32 Step = 0; Step <= StepCount; ++Step)
		{
			Body.Add(Train.Way.GetLocation(Front - Train.Length * Step / StepCount));
		}
		return Body;
	}

	/** @return The middle and both ends of a car after a time. */
	TArray<FVector> GetCar(const FShieldRailCarOnTrack& Car, const double Seconds)
	{
		const FShieldRailMover& Mover = Car.Mover;
		if (not Mover.bIsDriving)
		{
			const FVector Half(Car.Forward * HalfCar, 0.0);
			return {Mover.Location, Mover.Location + Half, Mover.Location - Half};
		}
		const double Along = FMath::Min(Mover.Distance + Mover.Speed * Seconds, Mover.Way.GetLength());
		const FVector Middle = Mover.Way.GetLocation(Along);
		const FVector Behind = Mover.Way.GetLocation(FMath::Max(0.0, Along - HalfCar));
		return {Middle, Middle + (Middle - Behind).GetSafeNormal2D() * HalfCar, Behind};
	}

	bool GetIsNear(const TArray<FVector>& Points, const FVector& Place, const double Reach)
	{
		return Points.ContainsByPredicate([&Place, Reach](const FVector& Point)
		{
			return FVector::DistSquared2D(Point, Place) < FMath::Square(Reach);
		});
	}

	/** @return How far ahead a car has to be clear of the train where it goes now. */
	double GetHorizon(const FShieldRailWayGivingQuery& Query, const FShieldRailMover& Mover)
	{
		using ShieldRailTrainRightOfWay::LookAheadSeconds;
		if (not Query.bIsBriefAtGoal)
		{
			return LookAheadSeconds;
		}
		if (Mover.bIsDriving)
		{
			return FMath::Min(LookAheadSeconds, Mover.GetLeft() / Mover.Speed + BriefStaySeconds);
		}
		return Query.bIsAtGoal ? BriefLeaveSeconds : LookAheadSeconds;
	}

	double GetGap(const TArray<FVector>& Points, const FVector& Place)
	{
		double Gap = UE_DOUBLE_BIG_NUMBER;
		for (const FVector& Point : Points)
		{
			Gap = FMath::Min(Gap, FVector::Dist2D(Point, Place));
		}
		return Gap;
	}
}

FShieldRailTrainPresence FShieldRailTrainPresence::Make(const FShieldRailTrainMotion& Motion, const bool bDrives)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	FShieldRailTrainPresence Presence;
	if (Motion.GetWagonCount() <= 0 || Motion.GetLine().Points.Num() < 2)
	{
		return Presence;
	}
	const FShieldRailTrainLine& Line = Motion.GetLine();
	const double Back = Motion.GetBack();
	const double End = bDrives ? FMath::Min(Line.GetLength(), Motion.GetFront() + LongestWayAhead) : Motion.GetFront();
	Presence.Length = Motion.GetLength();
	const auto AddPoint = [&Presence, &Line, Back](const double Distance)
	{
		Presence.Way.Points.Add(Line.GetLocation(Distance));
		Presence.Way.Distances.Add(Distance - Back);
	};
	AddPoint(Back);
	for (const double Distance : Line.Distances)
	{
		if (Distance > Back && Distance < End)
		{
			AddPoint(Distance);
		}
	}
	AddPoint(End);
	return Presence;
}

FShieldRailTrainPresence FShieldRailTrainPresence::MakeStopping() const
{
	constexpr double StopRoom = 600.0;
	if (not GetIsThere())
	{
		return *this;
	}
	FShieldRailTrainPresence Stopping;
	Stopping.Length = Length;
	Stopping.Speed = Speed;
	const double End = FMath::Min(Way.GetLength(), Length + StopRoom);
	for (int32 Index = 0; Index < Way.Points.Num() && Way.Distances[Index] < End; ++Index)
	{
		Stopping.Way.Points.Add(Way.Points[Index]);
		Stopping.Way.Distances.Add(Way.Distances[Index]);
	}
	Stopping.Way.Points.Add(Way.GetLocation(End));
	Stopping.Way.Distances.Add(End);
	return Stopping;
}

FShieldRailMover FShieldRailTrainPresence::MakeMover() const
{
	FShieldRailMover Mover;
	Mover.Location = Way.GetLocation(Length);
	Mover.Way = Way;
	Mover.Distance = Length;
	Mover.LengthBehind = Length;
	Mover.Speed = Speed;
	Mover.bIsDriving = true;
	return Mover;
}

EShieldRailTrainMeeting ShieldRailTrainRightOfWay::FindMeeting(
	const FShieldRailCarOnTrack& Car, const FShieldRailTrainPresence& Train, const double Horizon)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	if (not Train.GetIsThere())
	{
		return EShieldRailTrainMeeting::None;
	}
	const double WayLength = Train.Way.GetLength();
	for (double Seconds = 0.0; Seconds <= Horizon; Seconds += StepSeconds)
	{
		const double Front = FMath::Min(Train.Length + Train.Speed * Seconds, WayLength);
		const TArray<FVector> Body = GetBody(Train, Front);
		const TArray<FVector> CarPlaces = GetCar(Car, Seconds);
		const int32 Met = Body.IndexOfByPredicate([&CarPlaces](const FVector& Place)
		{
			return GetIsNear(CarPlaces, Place, Clearance);
		});
		if (Met == INDEX_NONE)
		{
			continue;
		}
		const double FromFront = Train.Length * Met / (Body.Num() - 1);
		return FromFront < FrontLength ? EShieldRailTrainMeeting::InFrontOfTrain : EShieldRailTrainMeeting::CarRunsIntoTrain;
	}
	return EShieldRailTrainMeeting::None;
}

bool ShieldRailTrainRightOfWay::GetCanLetBy(const FShieldRailCarOnTrack& Onward, const FShieldRailTrainPresence& Train)
{
	return Onward.Mover.bIsDriving && FindMeeting(Onward, Train.MakeStopping()) == EShieldRailTrainMeeting::None;
}

double ShieldRailTrainRightOfWay::GetRoomAhead(
	const FShieldRailTrainPresence& Train, const TArray<FShieldRailCarOnTrack>& Cars)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	constexpr double Free = TNumericLimits<double>::Max();
	if (not Train.GetIsThere())
	{
		return Free;
	}
	TArray<FVector> Places;
	const FVector Front = Train.Way.GetLocation(Train.Length);
	for (const FShieldRailCarOnTrack& Car : Cars)
	{
		if (FVector::Dist2D(Car.Mover.Location, Front) < RoomSearch)
		{
			FShieldRailCarOnTrack Standing = Car;
			Standing.Mover.bIsDriving = false;
			Places.Append(GetCar(Standing, 0.0));
		}
	}
	const double End = FMath::Min(Train.Way.GetLength(), Train.Length + RoomSearch);
	for (double Along = Train.Length; Along <= End && not Places.IsEmpty(); Along += RoomStep)
	{
		if (GetIsNear(Places, Train.Way.GetLocation(Along), Clearance))
		{
			return FMath::Max(0.0, Along - Train.Length - GapBeforeCar);
		}
	}
	return Free;
}

bool ShieldRailTrainRightOfWay::GetMustHold(
	const FShieldRailMover& Car, const FShieldRailTrainPresence& Train, const double CurrentSpeed)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	constexpr double Step = 150.0;
	if (not Train.GetIsThere() || not Car.bIsDriving)
	{
		return false;
	}
	const TArray<FVector> Body = GetBody(Train, Train.Length);
	// It may always get away from the train, so only a way that comes nearer counts.
	const double GapNow = GetGap(Body, Car.Location);
	const double RoomToStop = FMath::Square(CurrentSpeed) / (2.0 * CarBraking) + CurrentSpeed * CarNoticesAfter;
	const double LookAhead = FMath::Max(HalfCar, RoomToStop) + GapBeforeCar;
	for (double Ahead = Step; Ahead <= LookAhead; Ahead += Step)
	{
		const double Gap = GetGap(Body, Car.Way.GetLocation(FMath::Min(Car.Distance + Ahead, Car.Way.GetLength())));
		if (Gap < Clearance && Gap < GapNow)
		{
			return true;
		}
	}
	return false;
}

bool ShieldRailTrainRightOfWay::GetIsWayOpen(const FShieldRailMover& Car, const FShieldRailTrainPresence& Train)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	const TArray<FVector> Body = GetBody(Train, Train.Length);
	return not Body.ContainsByPredicate([&Car](const FVector& Place)
	{
		return Car.Way.GetGapTo(Place, Car.Distance + BodyStep) < Clearance;
	});
}

FShieldRailNetwork ShieldRailTrainRightOfWay::CloseTrackUnder(
	const FShieldRailNetwork& Network, const FShieldRailTrainPresence& Train, const TArray<FVector>& Cars)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	FShieldRailNetwork Closed = Network;
	const TArray<FVector> Body = GetBody(Train, Train.Length);
	TSet<TPair<int32, int32>> Under;
	TSet<TPair<int32, int32>> Kept;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		const double Length = Stretch.Curve.GetLength();
		for (double Along = 0.0; Along <= Length; Along += TrackStep)
		{
			const FVector Place = Stretch.Curve.GetLocation(Along);
			const TPair<int32, int32> Section(
				Stretch.TrackId, Network.GetSectionAt(Stretch.TrackId, Stretch.TrackStart + Along));
			if (GetIsNear(Body, Place, UnderTrain))
			{
				Under.Add(Section);
			}
			if (GetIsNear(Cars, Place, TrackStep))
			{
				Kept.Add(Section);
			}
		}
	}
	for (const TPair<int32, int32>& Section : Under.Difference(Kept))
	{
		Closed.SetSectionCut(Section.Key, Section.Value, true);
	}
	return Closed;
}

TArray<FShieldRailObstacle> ShieldRailTrainRightOfWay::GetExitsKeptFree(
	const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
{
	constexpr double Step = 400.0;
	constexpr double HalfWidth = 150.0;
	TArray<FShieldRailObstacle> Areas;
	if (not Region.GetIsForTrain())
	{
		return Areas;
	}
	const FShieldRailTrack* First = ShieldRailSpur::Find(Network, Region);
	const FShieldRailTrack* Second = ShieldRailSpur::FindSecond(Network, Region);
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		const bool bIsExit = (First != nullptr && Stretch.TrackId == First->Id) ||
			(Second != nullptr && Stretch.TrackId == Second->Id);
		const double Length = bIsExit ? Stretch.Curve.GetLength() : 0.0;
		for (double Along = Step * 0.5; Along < Length; Along += Step)
		{
			Areas.Add(FShieldRailObstacle::MakeBox(
				Stretch.Curve.GetPoint(Along), FMath::RadiansToDegrees(Stretch.Curve.GetYawAt(Along)),
				FVector2D(Step * 0.6, HalfWidth)));
		}
	}
	return Areas;
}

bool ShieldRailTrainRightOfWay::FindWayAhead(
	const FShieldRailNetwork& Network, const FShieldRailMover& Car, const FShieldRailTrainPresence& Train,
	FShieldRailWay& OutWay)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	constexpr double EndRoom = 600.0;
	constexpr double SmallestGain = 400.0;
	constexpr int32 TryCount = 8;
	const FShieldRailSpot From = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Car.Location));
	const TArray<FVector> Body = GetBody(Train, Train.Length);
	const double Longest = Train.Way.GetLength() - EndRoom;
	for (int32 Try = 0; Try < TryCount && From.GetIsValid(); ++Try)
	{
		// The farthest place first; at the end of a round trip that is right behind the train.
		const double Along = FMath::Lerp(Longest, Train.Length, static_cast<double>(Try) / TryCount);
		const FVector Place = Train.Way.GetLocation(Along);
		const FShieldRailSpot Goal = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Place), false);
		FShieldRailMover Runner = Car;
		Runner.Distance = 0.0;
		const bool bIsReached = GetGap(Body, Place) > ShieldRailMeetings::SafeDistance * 2.0 && Goal.GetIsValid() &&
			ShieldRailTravel::FindRoute(Network, From, Goal, Runner.Way);
		if (bIsReached && Runner.Way.GetLength() > SmallestGain && GetIsWayOpen(Runner, Train))
		{
			OutWay = Runner.Way;
			return true;
		}
	}
	return false;
}

FShieldRailWayGiving ShieldRailTrainRightOfWay::Decide(
	const FShieldRailNetwork& ClosedNetwork, const FShieldRailWayGivingQuery& Query, const FShieldRailTrainPresence& Train)
{
	using namespace ShieldRailTrainRightOfWayPrivate;
	constexpr double SmallestDrive = 100.0;
	const bool bIsOnwardFree = Query.Onward.bIsDriving && FindMeeting(
		{Query.Onward, Query.Car.Forward}, Train, GetHorizon(Query, Query.Onward)) == EShieldRailTrainMeeting::None;
	if (Query.bIsMakingWay && bIsOnwardFree)
	{
		return {EShieldRailWayGivingStep::ToGoal, {}};
	}
	FShieldRailCarOnTrack Standing = Query.Car;
	Standing.Mover.bIsDriving = false;
	const bool bIsPlaceFree = FindMeeting(Standing, Train, GetHorizon(Query, Standing.Mover)) ==
		EShieldRailTrainMeeting::None;
	if (Query.bIsMakingWay && Query.bIsAtGoal && bIsPlaceFree)
	{
		return {EShieldRailWayGivingStep::ToGoal, {}};
	}
	// A car that is getting out of the way needs the train to wait, not another way.
	const FShieldRailMover& Mover = Query.Car.Mover;
	const bool bIsUnderWay = Query.bIsMakingWay && Mover.bIsDriving && GetIsWayOpen(Mover, Train);
	const double Horizon = Query.bIsMakingWay ? LookAheadSeconds : GetHorizon(Query, Mover);
	if (bIsUnderWay || FindMeeting(Query.Car, Train, Horizon) != EShieldRailTrainMeeting::InFrontOfTrain)
	{
		return {};
	}
	const bool bWillTrainPass = Train.Way.GetLength() > Train.Length + SmallestDrive;
	if (Mover.bIsDriving && bWillTrainPass && bIsPlaceFree)
	{
		return {EShieldRailWayGivingStep::Hold, {}};
	}
	if (bIsOnwardFree)
	{
		return {EShieldRailWayGivingStep::ToGoal, {}};
	}
	FShieldRailWaitingPlace Place;
	if (ShieldRailMeetings::FindWaitingPlace(ClosedNetwork, Standing.Mover, Train.MakeMover(), Query.Taken, Place))
	{
		return {EShieldRailWayGivingStep::MakeWay, Place.Way};
	}
	FShieldRailWay WayAhead;
	return FindWayAhead(ClosedNetwork, Standing.Mover, Train, WayAhead)
		       ? FShieldRailWayGiving{EShieldRailWayGivingStep::MakeWay, WayAhead}
		       : FShieldRailWayGiving();
}
