// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSupplyRun.h"

#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrainRightOfWay.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailMeetings.h"
#include "ShieldRailSupplyRoute.h"

namespace ShieldRailSupplyRunPrivate
{
	constexpr double Arrived = 2.0;
	// The middle of a wagon that is this far into the track is still in the dark of the tunnel.
	constexpr double DarkLength = 560.0;

	// What a car on the track can do, and how long it takes until it notices.
	constexpr double CarBraking = 500.0;
	constexpr double CarNoticesAfter = 0.3;
	constexpr double SpareRoom = 100.0;

	double GetStoppingLength(const double Speed)
	{
		return Speed * Speed / (2.0 * CarBraking) + Speed * CarNoticesAfter + SpareRoom;
	}

	/** @return How far along a way it goes over a place, from a distance on; unset when it does not. */
	TOptional<double> FindOnWay(const FShieldRailWay& Way, const double From, const FVector2D& Place)
	{
		constexpr double OnCrossing = 60.0;
		for (int32 Index = 1; Index < Way.Points.Num(); ++Index)
		{
			const FVector2D Start(Way.Points[Index - 1]);
			const FVector2D Step = FVector2D(Way.Points[Index]) - Start;
			const double Length = Step.Size();
			const double Along = Length <= 0.0
				                     ? 0.0
				                     : FMath::Clamp(FVector2D::DotProduct(Place - Start, Step) / Length, 0.0, Length);
			const double Distance = Way.Distances[Index - 1] + Along;
			if (Distance >= From && FVector2D::Distance(Start + Step.GetSafeNormal() * Along, Place) < OnCrossing)
			{
				return Distance;
			}
		}
		return {};
	}

	/** @return How far a car still drives until it is on the crossing; unset when its way does not go there. */
	TOptional<double> GetWayTo(const FShieldRailMover& Car, const FVector2D& Crossing)
	{
		const TOptional<double> Distance = FindOnWay(Car.Way, Car.Distance, Crossing);
		return Distance.IsSet() ? TOptional<double>(Distance.GetValue() - Car.Distance) : TOptional<double>();
	}
}

void FShieldRailSupplyRun::SetTrack(const TArray<FVector>& Track)
{
	M_Line = FShieldRailTrainLine();
	if (Track.Num() < 2)
	{
		return;
	}
	const FVector Back = (Track[0] - Track[1]).GetSafeNormal2D();
	M_Line.AddPoint(Track[0] + Back * LengthBeforeTrack);
	for (const FVector& Point : Track)
	{
		M_Line.AddPoint(Point);
	}
}

void FShieldRailSupplyRun::SetStage(const EShieldRailSupplyStage Stage)
{
	M_Stage = Stage;
	M_StageSeconds = 0.0;
}

EShieldRailSupplyEvent FShieldRailSupplyRun::Advance(
	const double Seconds, const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times)
{
	M_StageSeconds += Seconds;
	switch (M_Stage)
	{
	case EShieldRailSupplyStage::Arriving:
		return Arrive(Seconds, Leave, Times);
	case EShieldRailSupplyStage::Unloading:
		return Unload(Leave, Times);
	case EShieldRailSupplyStage::Leaving:
		return DriveOut(Seconds, Leave, Times);
	default:
		return Wait(Leave, Times);
	}
}

EShieldRailSupplyEvent FShieldRailSupplyRun::Wait(const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times)
{
	if (M_StageSeconds < Times.WaitSeconds || not Leave.bCanSetOff || Leave.bMustLeave || not GetHasTrack())
	{
		return EShieldRailSupplyEvent::None;
	}
	M_Motion.PutOn(M_Line, LengthBeforeTrack, WagonCount);
	SetStage(EShieldRailSupplyStage::Arriving);
	return EShieldRailSupplyEvent::SetOff;
}

EShieldRailSupplyEvent FShieldRailSupplyRun::Arrive(
	const double Seconds, const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times)
{
	M_Motion.Advance(Seconds, Leave.bMustLeave ? 0.0 : Times.TopSpeed, Leave.RoomAhead);
	if (Leave.bMustLeave && M_Motion.GetIsStanding())
	{
		M_Motion.Reverse();
		SetStage(EShieldRailSupplyStage::Leaving);
		return EShieldRailSupplyEvent::None;
	}
	if (M_Motion.GetTrackAhead() > ShieldRailSupplyRunPrivate::Arrived || not M_Motion.GetIsStanding())
	{
		return EShieldRailSupplyEvent::None;
	}
	SetStage(EShieldRailSupplyStage::Unloading);
	return EShieldRailSupplyEvent::Docked;
}

EShieldRailSupplyEvent FShieldRailSupplyRun::Unload(
	const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times)
{
	const bool bIsDone = Leave.bCanUnload && M_StageSeconds >= Times.UnloadSeconds;
	if (not bIsDone && not Leave.bMustLeave)
	{
		return EShieldRailSupplyEvent::None;
	}
	M_Motion.Reverse();
	SetStage(EShieldRailSupplyStage::Leaving);
	return bIsDone && not Leave.bMustLeave ? EShieldRailSupplyEvent::Delivered : EShieldRailSupplyEvent::None;
}

EShieldRailSupplyEvent FShieldRailSupplyRun::DriveOut(
	const double Seconds, const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times)
{
	M_Motion.Advance(Seconds, Times.TopSpeed, Leave.RoomAhead);
	if (GetSpan().Y > LengthBeforeTrack)
	{
		return EShieldRailSupplyEvent::None;
	}
	SetStage(EShieldRailSupplyStage::Waiting);
	return EShieldRailSupplyEvent::Gone;
}

FVector2D FShieldRailSupplyRun::GetSpan() const
{
	if (not GetIsLeaving())
	{
		return FVector2D(M_Motion.GetBack(), M_Motion.GetFront());
	}
	const double Length = M_Motion.GetLine().GetLength();
	return FVector2D(Length - M_Motion.GetFront(), Length - M_Motion.GetBack());
}

TOptional<double> FShieldRailSupplyRun::GetRoomTo(const FVector2D& Part) const
{
	const FVector2D Span = GetSpan();
	const double Room = GetIsLeaving() ? Span.X - Part.Y : Part.X - Span.Y;
	return Room < 0.0 ? TOptional<double>() : TOptional<double>(Room);
}

bool FShieldRailSupplyRun::GetHasPassed(const FVector2D& Part) const
{
	const FVector2D Span = GetSpan();
	return GetIsLeaving() ? Span.Y < Part.X : Span.X > Part.Y;
}

bool FShieldRailSupplyRun::GetIsWagonShown(const int32 WagonIndex) const
{
	const double Middle = M_Motion.GetWagonDistance(WagonIndex);
	const double Along = GetIsLeaving() ? M_Motion.GetLine().GetLength() - Middle : Middle;
	return GetIsOut() && Along > LengthBeforeTrack + ShieldRailSupplyRunPrivate::DarkLength;
}

bool ShieldRailSupplyCrossing::GetIsTakenBy(const FShieldRailMover& Car, const FVector2D& Crossing, const double Speed)
{
	using namespace ShieldRailSupplyRunPrivate;
	const double Distance = FVector2D::Distance(FVector2D(Car.Location), Crossing);
	if (not Car.bIsDriving)
	{
		return Distance < ParkedClear;
	}
	const TOptional<double> Way = GetWayTo(Car, Crossing);
	return Distance < ClearOfCrossing || (Way.IsSet() && Way.GetValue() < ClearOfCrossing + GetStoppingLength(Speed));
}

bool ShieldRailSupplyCrossing::GetMustHold(const FShieldRailMover& Car, const FVector2D& Crossing, const double Speed)
{
	using namespace ShieldRailSupplyRunPrivate;
	if (not Car.bIsDriving)
	{
		return false;
	}
	const TOptional<double> Way = GetWayTo(Car, Crossing);
	// One that is nearer was there before the train, which waits for it.
	return Way.IsSet() && Way.GetValue() >= ClearOfCrossing - SpareRoom &&
		Way.GetValue() < ClearOfCrossing + GetStoppingLength(Speed) + SpareRoom;
}

TOptional<double> ShieldRailSupplyCrossing::GetTrainRoom(
	const FShieldRailTrainPresence& Train, const FVector2D& Crossing)
{
	// Half the width of the supply train and a hand.
	constexpr double Gap = 450.0;
	if (not Train.GetIsThere())
	{
		return {};
	}
	const TOptional<double> Distance = ShieldRailSupplyRunPrivate::FindOnWay(Train.Way, 0.0, Crossing);
	return Distance.IsSet()
		       ? TOptional<double>(FMath::Max(0.0, Distance.GetValue() - Train.Length - Gap))
		       : TOptional<double>();
}
