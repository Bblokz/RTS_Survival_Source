// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainMotion.h"

namespace ShieldRailTrainMotionPrivate
{
	constexpr double Acceleration = 120.0;
	constexpr double Braking = 200.0;
	// Drives at least this fast up to where it stops, so that it gets there.
	constexpr double CreepSpeed = 15.0;
	constexpr double Arrived = 1.0;
	constexpr double KeptBehind = 1500.0;

	FTransform MakeUpright(const FVector& Location, const FVector& Direction)
	{
		return FTransform(Direction.Rotation(), Location);
	}
}

void FShieldRailTrainMotion::PutOn(const FShieldRailTrainLine& Line, const double FrontDistance, const int32 WagonCount)
{
	M_Line = Line;
	M_Front = FrontDistance;
	M_WagonCount = WagonCount;
	M_Speed = 0.0;
	bM_IsMotorLeading = true;
}

void FShieldRailTrainMotion::GoOnAlong(const FShieldRailTrainLine& Next)
{
	M_Line.CutAfter(GetPlanStart());
	M_Line.Append(Next);
	ForgetLineBehind();
}

void FShieldRailTrainMotion::StopHere()
{
	// Not in the bend of a junction: from there no new way can start.
	M_Line.CutAfter(M_Line.GetPlanStart(M_Front + GetBrakingLength()));
}

void FShieldRailTrainMotion::DropLeadingWagon()
{
	M_Front -= ShieldRailTrainKit::WagonPitch;
	--M_WagonCount;
}

void FShieldRailTrainMotion::Reverse()
{
	if (not GetIsStanding())
	{
		return;
	}
	const double Back = GetBack();
	const double Length = M_Line.GetLength();
	M_Line = M_Line.GetReversed();
	M_Front = Length - Back;
	bM_IsMotorLeading = not bM_IsMotorLeading;
}

FShieldRailTrainMotion FShieldRailTrainMotion::GetTurnedAt(const double Front) const
{
	FShieldRailTrainMotion Turned = *this;
	Turned.M_Front = Front;
	Turned.M_Speed = 0.0;
	Turned.Reverse();
	return Turned;
}

double FShieldRailTrainMotion::GetBrakingLength() const
{
	return M_Speed * M_Speed / (2.0 * ShieldRailTrainMotionPrivate::Braking);
}

void FShieldRailTrainMotion::Advance(const double Seconds, const double TopSpeed, const double RoomAhead)
{
	using namespace ShieldRailTrainMotionPrivate;
	const double Left = FMath::Min(GetTrackAhead(), RoomAhead);
	if (Left <= Arrived)
	{
		M_Speed = 0.0;
		return;
	}
	const double Wanted = FMath::Min(TopSpeed, TopSpeed > 0.0 ? FMath::Sqrt(2.0 * Braking * Left) * 0.95 + CreepSpeed : 0.0);
	M_Speed = Wanted > M_Speed
		          ? FMath::Min(Wanted, M_Speed + Acceleration * Seconds)
		          : FMath::Max(Wanted, M_Speed - Braking * 1.5 * Seconds);
	M_Front += FMath::Min(M_Speed * Seconds, Left);
}

double FShieldRailTrainMotion::GetWagonDistance(const int32 WagonIndex) const
{
	const int32 FromFront = bM_IsMotorLeading ? WagonIndex : M_WagonCount - 1 - WagonIndex;
	return M_Front - ShieldRailTrainKit::HalfWagon - FromFront * ShieldRailTrainKit::WagonPitch;
}

FShieldRailWagonSeat FShieldRailTrainMotion::GetSeat(const int32 WagonIndex) const
{
	using namespace ShieldRailTrainKit;
	const double Middle = GetWagonDistance(WagonIndex);
	// Wagon one looks along the line while it leads; the others face with it.
	const double Along = bM_IsMotorLeading ? BogieOffset : -BogieOffset;
	const FVector Front = M_Line.GetLocation(Middle + Along);
	const FVector Rear = M_Line.GetLocation(Middle - Along);
	const double Sign = bM_IsMotorLeading ? 1.0 : -1.0;
	FShieldRailWagonSeat Seat;
	Seat.Body = ShieldRailTrainMotionPrivate::MakeUpright((Front + Rear) * 0.5, Front - Rear);
	Seat.Bogies[0] = ShieldRailTrainMotionPrivate::MakeUpright(
		Front, FVector(M_Line.GetDirection(Middle + Along) * Sign, 0.0));
	Seat.Bogies[1] = ShieldRailTrainMotionPrivate::MakeUpright(
		Rear, FVector(M_Line.GetDirection(Middle - Along) * Sign, 0.0));
	return Seat;
}

void FShieldRailTrainMotion::ForgetLineBehind()
{
	// A bend is kept whole: when the train changes its leading end there, its new way starts behind that bend.
	const double Forgotten = M_Line.GetBendStart(GetBack() - ShieldRailTrainMotionPrivate::KeptBehind);
	if (Forgotten <= 0.0)
	{
		return;
	}
	const double Before = M_Line.GetLength();
	M_Line.CutBefore(Forgotten);
	M_Front -= Before - M_Line.GetLength();
}
