// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailShunter.h"

namespace ShieldRailShunterPrivate
{
	// Along the way out, the middle of the turntable: the first wagon has to stand on the line completely.
	constexpr double LeadIn = 460.0;
	constexpr double HalfTurn = 180.0;
	constexpr double QuarterTurn = 90.0;

	/** @return The shortest turn that lays a track along a direction; it does not matter which end. */
	double GetTurn(const double FromYaw, const double ToYaw)
	{
		// Of two quarter turns it is always the same one, also when the numbers are not exact.
		constexpr double Rounding = 0.5;
		const double Turn = FMath::Fmod(FMath::Fmod(ToYaw - FromYaw, HalfTurn) + HalfTurn, HalfTurn);
		return Turn > QuarterTurn + Rounding ? Turn - HalfTurn : Turn;
	}

	/** Moves a value to zero with a soft end. @return How far it moved. */
	double Approach(const double Left, const double Seconds, const double TopSpeed, double& InOutSpeed)
	{
		constexpr double SecondsToFullSpeed = 0.8;
		constexpr double SlowestShare = 0.08;
		const double Acceleration = TopSpeed / SecondsToFullSpeed;
		const double Braking = FMath::Sqrt(2.0 * Acceleration * FMath::Abs(Left)) + TopSpeed * SlowestShare;
		InOutSpeed = FMath::Min3(InOutSpeed + Acceleration * Seconds, TopSpeed, Braking);
		return FMath::Clamp(Left, -InOutSpeed * Seconds, InOutSpeed * Seconds);
	}
}

void FShieldRailShunter::StartOut(
	const TArray<int32>& Stalls, const double ExitYaw, const FShieldRailTrainLine& LineOut)
{
	using namespace ShieldRailShunterPrivate;
	M_Wagons.Reset();
	for (const int32 Stall : Stalls)
	{
		FShieldRailLooseWagon& Wagon = M_Wagons.AddDefaulted_GetRef();
		Wagon.Stall = Stall;
		Wagon.TrackYaw = ShieldRailRoundhouseKit::GetStallYaw(Stall);
		Wagon.Radius = ShieldRailRoundhouseKit::StallRadius;
		// So that it looks out when the table has turned it to the exit.
		Wagon.WagonYaw = ExitYaw - GetTurn(Wagon.TrackYaw, ExitYaw);
	}
	M_LineOut = LineOut;
	if (LineOut.Points.Num() > 1)
	{
		M_LineOut = FShieldRailTrainLine();
		const FVector Out = (LineOut.Points[1] - LineOut.Points[0]).GetSafeNormal();
		M_LineOut.AddPoint(LineOut.Points[0] - Out * LeadIn);
		M_LineOut.Append(LineOut);
	}
	M_ExitYaw = ExitYaw;
	M_Current = 0;
	M_Speed = 0.0;
	bM_IsGoingOut = true;
	M_Step = Stalls.IsEmpty() ? EStep::None : EStep::ToStall;
}

void FShieldRailShunter::StartHome(const TArray<int32>& Stalls, const double ExitYaw)
{
	M_Wagons.Reset();
	for (const int32 Stall : Stalls)
	{
		FShieldRailLooseWagon& Wagon = M_Wagons.AddDefaulted_GetRef();
		Wagon.Stall = Stall;
		Wagon.TrackYaw = ExitYaw;
		Wagon.WagonYaw = ExitYaw;
		Wagon.bIsCoupled = true;
	}
	M_ExitYaw = ExitYaw;
	// The table should lie there already, see SetRestYaw.
	M_TableYaw += ShieldRailShunterPrivate::GetTurn(M_TableYaw, ExitYaw);
	M_Current = Stalls.Num() - 1;
	M_Speed = 0.0;
	bM_IsGoingOut = false;
	M_Step = Stalls.IsEmpty() ? EStep::None : EStep::TrainMoves;
}

void FShieldRailShunter::Abort()
{
	M_Wagons.RemoveAll([](const FShieldRailLooseWagon& Wagon) { return not Wagon.bIsCoupled; });
	M_Step = EStep::None;
}

bool FShieldRailShunter::Advance(
	const double Seconds, const FShieldRailShunterSpeeds& Speeds, FShieldRailTrainMotion& InOutTrain, const double RoomAhead)
{
	MoveDoors(Seconds, Speeds);
	if (M_Step == EStep::None)
	{
		TurnTable(Seconds, Speeds.TableDegreesPerSecond, M_RestYaw, nullptr);
		return false;
	}
	FShieldRailLooseWagon& Wagon = M_Wagons[M_Current];
	bool bIsReady = false;
	switch (M_Step)
	{
	case EStep::ToStall:
		bIsReady = TurnTable(Seconds, Speeds.TableDegreesPerSecond, ShieldRailRoundhouseKit::GetStallYaw(Wagon.Stall),
		                     bM_IsGoingOut ? nullptr : &Wagon) && M_Doors[Wagon.Stall] >= 1.0;
		break;
	case EStep::Roll:
		bIsReady = Roll(Seconds, Speeds.WagonSpeed, bM_IsGoingOut ? 0.0 : ShieldRailRoundhouseKit::StallRadius, Wagon);
		break;
	case EStep::ToExit:
		bIsReady = TurnTable(Seconds, Speeds.TableDegreesPerSecond, M_ExitYaw, bM_IsGoingOut ? &Wagon : nullptr);
		break;
	case EStep::TrainMoves:
		bIsReady = MoveTrain(Seconds, Speeds, RoomAhead, InOutTrain);
		break;
	default:
		break;
	}
	return bIsReady && StartNextStep(InOutTrain);
}

void FShieldRailShunter::MoveDoors(const double Seconds, const FShieldRailShunterSpeeds& Speeds)
{
	for (int32 Stall = 0; Stall < ShieldRailRoundhouseKit::StallCount; ++Stall)
	{
		const bool bIsWanted = (M_Step == EStep::ToStall || M_Step == EStep::Roll) && M_Wagons[M_Current].Stall == Stall;
		M_Doors[Stall] = FMath::Clamp(M_Doors[Stall] + (bIsWanted ? 1.0 : -1.0) * Seconds / Speeds.DoorSeconds, 0.0, 1.0);
	}
}

bool FShieldRailShunter::TurnTable(
	const double Seconds, const double Speed, const double Yaw, FShieldRailLooseWagon* Load)
{
	using namespace ShieldRailShunterPrivate;
	constexpr double Arrived = 0.05;
	const double Turn = GetTurn(M_TableYaw, Yaw);
	const double Moved = FMath::Abs(Turn) < Arrived ? Turn : Approach(Turn, Seconds, Speed, M_Speed);
	M_TableYaw += Moved;
	if (Load != nullptr)
	{
		Load->TrackYaw += Moved;
		Load->WagonYaw += Moved;
	}
	return FMath::Abs(Turn) < Arrived;
}

bool FShieldRailShunter::Roll(
	const double Seconds, const double Speed, const double Radius, FShieldRailLooseWagon& Wagon)
{
	constexpr double Arrived = 0.5;
	// A stall may lie at the other end of the track of the table.
	const double StallYaw = ShieldRailRoundhouseKit::GetStallYaw(Wagon.Stall);
	Wagon.TrackYaw = StallYaw;
	const double Left = Radius - Wagon.Radius;
	const bool bIsThere = FMath::Abs(Left) < Arrived;
	Wagon.Radius += bIsThere ? Left : ShieldRailShunterPrivate::Approach(Left, Seconds, Speed, M_Speed);
	return bIsThere;
}

bool FShieldRailShunter::MoveTrain(
	const double Seconds, const FShieldRailShunterSpeeds& Speeds, const double RoomAhead,
	FShieldRailTrainMotion& InOutTrain) const
{
	constexpr double Arrived = 2.0;
	const double Goal = bM_IsGoingOut
		                    ? ShieldRailShunterPrivate::LeadIn + ShieldRailTrainKit::HalfWagon +
		                    ShieldRailTrainKit::WagonPitch * (M_Current + 1)
		                    : InOutTrain.GetLine().GetLength();
	const double Left = Goal - InOutTrain.GetFront();
	InOutTrain.Advance(Seconds, Speeds.WagonSpeed, FMath::Min(Left, RoomAhead));
	return Left <= Arrived;
}

void FShieldRailShunter::Couple(FShieldRailTrainMotion& InOutTrain)
{
	M_Wagons[M_Current].bIsCoupled = true;
	if (M_Current == 0)
	{
		InOutTrain.PutOn(M_LineOut, ShieldRailShunterPrivate::LeadIn + ShieldRailTrainKit::HalfWagon, 1);
		return;
	}
	InOutTrain.SetWagonCount(M_Current + 1);
}

bool FShieldRailShunter::StartNextStep(FShieldRailTrainMotion& InOutTrain)
{
	M_Speed = 0.0;
	switch (M_Step)
	{
	case EStep::ToStall:
		M_Step = EStep::Roll;
		return false;
	case EStep::Roll:
		if (not bM_IsGoingOut)
		{
			// In its stall; the table fetches the next one.
			--M_Current;
		}
		M_Step = M_Current < 0 ? EStep::None : EStep::ToExit;
		return M_Current < 0;
	case EStep::ToExit:
		if (bM_IsGoingOut)
		{
			Couple(InOutTrain);
		}
		M_Step = EStep::TrainMoves;
		return false;
	default:
		break;
	}
	if (bM_IsGoingOut)
	{
		++M_Current;
		M_Step = M_Current >= M_Wagons.Num() ? EStep::None : EStep::ToStall;
		return M_Step == EStep::None;
	}
	FShieldRailLooseWagon& Wagon = M_Wagons[M_Current];
	Wagon.bIsCoupled = false;
	Wagon.TrackYaw = M_TableYaw;
	Wagon.Radius = 0.0;
	Wagon.WagonYaw = M_ExitYaw;
	InOutTrain.DropLeadingWagon();
	M_Step = EStep::ToStall;
	return false;
}
