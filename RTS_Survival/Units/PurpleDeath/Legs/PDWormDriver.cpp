// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormDriver.h"

namespace PDWormDriverPrivate
{
	// Largest bend at one joint that the waves alone may cause, in radians.
	constexpr double WaveBend = 0.31;
	constexpr double SideShare = 0.45;
	constexpr double Gain = 3.0;
	constexpr double Acceleration = 900.0;
	constexpr double FastestSpeed = 1600.0;
	constexpr double SteeringGain = 3.0;
	constexpr double AimGain = 9.0;
	// Close enough: it does not creep after the last centimetres.
	constexpr double CloseEnough = 25.0;
	constexpr double SlowGoal = 20.0;
	// It comes up or goes down over this many lengths of a wave, and begins to swing sideways over the same way.
	constexpr double ChangeWaves = 1.0;

	double GetWaveLength(const double Height, const double Curvature)
	{
		return UE_DOUBLE_TWO_PI * FMath::Sqrt(Height / Curvature);
	}
}

FPDWormWaves FPDWormWaves::Make(const FPDWormRig& Rig, const EPDWormWay Way)
{
	using namespace PDWormDriverPrivate;
	const double Radius = Rig.BodyRadius;
	const double Curvature = WaveBend / Rig.GetLongestBone();
	FPDWormWaves Waves;
	Waves.HiddenLevel = -3.4 * Radius;
	Waves.HiddenUp = 0.35 * Radius;
	Waves.TurnRadius = FMath::Max(4.0 / Curvature, 5.0 * Radius);
	if (Way == EPDWormWay::Screw)
	{
		Waves.Level = 1.35 * Radius;
		Waves.HiddenUp = 0.0;
		Waves.WaitsWithin = 750.0;
		return Waves;
	}
	const bool bIsSnake = Way == EPDWormWay::Snake;
	Waves.Up = Radius * (bIsSnake ? 0.12 : 1.45);
	Waves.Level = Radius * (bIsSnake ? 0.95 : -0.35);
	Waves.Side = Radius * (bIsSnake ? 1.7 : 0.6);
	Waves.UpLength = GetWaveLength(FMath::Max(Waves.Up, 0.5 * Radius), Curvature);
	Waves.SideLength = GetWaveLength(Waves.Side, Curvature * (bIsSnake ? 0.85 : SideShare));
	return Waves;
}

void FPDWormDriver::Restart(const FVector& Place, const FVector& Direction, const bool bShows)
{
	M_Place = Place;
	M_Yaw = FMath::Atan2(Direction.Y, Direction.X);
	M_Speed = 0.0;
	M_Way = 0.0;
	M_Shown = bShows ? 1.0 : 0.0;
}

void FPDWormDriver::Update(const FVector& Goal, const FVector& GoalVelocity, const bool bShows, const double Seconds)
{
	using namespace PDWormDriverPrivate;
	const FVector ToGoal(Goal.X - M_Place.X, Goal.Y - M_Place.Y, 0.0);
	const double Distance = ToGoal.Size();
	const double GoalSpeed = GoalVelocity.Size2D();
	const bool bAims = M_AimSpeed > 0.0;
	const double Ahead = FVector::DotProduct(ToGoal, GetDirection());
	// A goal that stands inside its turning circle is never reached: it stays where it is.
	const bool bIsThere = GoalSpeed < SlowGoal && (Distance < CloseEnough || (Ahead < 0.5 * Distance && Distance < M_Waves.TurnRadius));
	const bool bWaits = Ahead < 0.0 && Distance < M_Waves.WaitsWithin &&
		FVector::DotProduct(GoalVelocity, GetDirection()) >= 0.5 * GoalSpeed;
	const double Follows = FMath::Max(GoalSpeed + Gain * Ahead, 0.35 * GoalSpeed + 0.5 * Distance);
	const double Wanted = bIsThere || bWaits ? 0.0 : FMath::Clamp(Follows, 0.0, bAims ? M_AimSpeed : FastestSpeed);
	M_Speed = FMath::Clamp(Wanted, M_Speed - 2.0 * Acceleration * Seconds, M_Speed + Acceleration * Seconds);
	if (not bIsThere && not bWaits && Distance > CloseEnough)
	{
		const double Off = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(GetDirection(), ToGoal), FVector::UpVector), Ahead);
		const double MostTurn = M_Speed / M_Waves.TurnRadius;
		M_Yaw += FMath::Clamp(Off * (bAims ? AimGain : SteeringGain), -MostTurn, MostTurn) * Seconds;
	}
	GoOn(M_Speed * Seconds, bShows);
}

double FPDWormDriver::GetWayBack(const FVector& Place, const FVector& Direction, const FVector& Goal) const
{
	// The steering is a little behind, so it needs more room than the bend itself.
	constexpr double Room = 1.15;
	const double Radius = Room * M_Waves.TurnRadius;
	const FVector Forward = FVector(Direction.X, Direction.Y, 0.0).GetSafeNormal();
	const FVector ToGoal(Goal.X - Place.X, Goal.Y - Place.Y, 0.0);
	const double Ahead = FVector::DotProduct(ToGoal, Forward);
	const double Aside = FMath::Min((ToGoal - Forward * Ahead).Size(), Radius);
	return FMath::Sqrt(FMath::Square(Radius) - FMath::Square(Radius - Aside)) - Ahead;
}

void FPDWormDriver::GoOn(const double Way, const bool bShows)
{
	M_Place += GetDirection() * Way;
	M_Way += Way;
	const double Change = Way / (PDWormDriverPrivate::ChangeWaves * M_Waves.UpLength);
	M_Shown = FMath::Clamp(M_Shown + (bShows ? Change : -Change), 0.0, 1.0);
}

double FPDWormDriver::GetStartHeight(const bool bShows) const
{
	return bShows ? M_Waves.Level - M_Waves.Up : M_Waves.HiddenLevel - M_Waves.HiddenUp;
}

FVector FPDWormDriver::GetPlace(const double GroundHeight) const
{
	using namespace PDWormDriverPrivate;
	const double Shown = FMath::SmoothStep(0.0, 1.0, M_Shown);
	const double Level = FMath::Lerp(M_Waves.HiddenLevel, M_Waves.Level, Shown);
	const double Up = FMath::Lerp(M_Waves.HiddenUp, M_Waves.Up, Shown);
	const double Starts = FMath::SmoothStep(0.0, 1.0, M_Way / (ChangeWaves * M_Waves.SideLength));
	const double Side = Starts * M_Waves.Side * FMath::Sin(UE_DOUBLE_TWO_PI * M_Way / M_Waves.SideLength);
	const FVector Place = M_Place + FVector::CrossProduct(FVector::UpVector, GetDirection()) * Side;
	return FVector(Place.X, Place.Y, GroundHeight + Level - Up * FMath::Cos(UE_DOUBLE_TWO_PI * M_Way / M_Waves.UpLength));
}
