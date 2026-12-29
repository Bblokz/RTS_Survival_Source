// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWheelArm.h"

namespace ShieldRailWheelArmPrivate
{
	using namespace ShieldRailWheelLayout;

	// Per second.
	constexpr double JackSpeed = 1.2;
	constexpr double HubSpeed = 120.0;
	constexpr double YawSpeed = 38.0;
	constexpr double SlideSpeed = 150.0;
	constexpr double WheelSpeed = 70.0;
	constexpr double WheelAcceleration = 70.0;
	// The house swings to and fro in the ore, and the boom breathes with it.
	constexpr double SweepDegrees = 6.0;
	constexpr double SweepSeconds = 9.0;
	constexpr double SweepHeight = 14.0;
	// A field nearer than the wheel can stand is still cut by its rim.
	constexpr double RimReach = 170.0;

	/** @return The hub as seen from the pivot, along and across the house. */
	FVector2D GetHubFromPivot(const double Slide, const double HubHeight)
	{
		const double Length = ShortBoom + Slide;
		const double Rise = FMath::Clamp(HubHeight - Hinge.Z, -Length, Length);
		return FVector2D(Hinge.X + FMath::Sqrt(Length * Length - Rise * Rise), Hinge.Y + HubAcross);
	}

	double GetSlideFor(const double Along, const double HubHeight)
	{
		const double Rise = HubHeight - Hinge.Z;
		return FMath::Sqrt(FMath::Square(Along - Hinge.X) + Rise * Rise) - ShortBoom;
	}
}

double FShieldRailWheelPose::GetBoomPitch() const
{
	using namespace ShieldRailWheelLayout;
	return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp((HubHeight - Hinge.Z) / (ShortBoom + Slide), -1.0, 1.0)));
}

FVector FShieldRailWheelPose::GetHub() const
{
	const FVector2D Hub = ShieldRailWheelArmPrivate::GetHubFromPivot(Slide, HubHeight).GetRotated(Yaw);
	return FVector(Hub.X + ShieldRailWheelLayout::PivotAlong, Hub.Y, HubHeight);
}

double FShieldRailWheelArm::GetLargestReach()
{
	using namespace ShieldRailWheelArmPrivate;
	return GetHubFromPivot(LongestSlide, DiggingHubHeight).Size() + RimReach;
}

TOptional<FShieldRailWheelPose> FShieldRailWheelArm::FindPose(const FVector2D& Target)
{
	using namespace ShieldRailWheelArmPrivate;
	const FVector2D FromPivot = Target - FVector2D(PivotAlong, 0.0);
	const double Distance = FromPivot.Size();
	if (Distance > GetLargestReach() || Distance < SmallestHubReach)
	{
		return {};
	}
	// The hub stops short of the middle of the field, so that the rim cuts into it.
	const double Across = Hinge.Y + HubAcross;
	const double Longest = GetHubFromPivot(LongestSlide, DiggingHubHeight).Size();
	const double HubDistance = FMath::Clamp(Distance - RimReach, SmallestHubReach, Longest);
	const double Along = FMath::Sqrt(HubDistance * HubDistance - Across * Across);
	FShieldRailWheelPose Pose;
	Pose.HubHeight = DiggingHubHeight;
	Pose.Slide = FMath::Clamp(GetSlideFor(Along, DiggingHubHeight), 0.0, LongestSlide);
	const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(FromPivot.Y, FromPivot.X));
	Pose.Yaw = FMath::UnwindDegrees(Bearing - FMath::RadiansToDegrees(FMath::Atan2(Across, Along)));
	Pose.Jacks = 1.0;
	const double Turned = FMath::Abs(Pose.Yaw);
	if (Turned < SmallestYaw + SweepDegrees || Turned > LargestYaw - SweepDegrees)
	{
		return {};
	}
	return Pose;
}

void FShieldRailWheelArm::DigAt(const FVector2D& Target)
{
	if (M_Target.IsSet() && M_Target->Equals(Target, 1.0))
	{
		return;
	}
	const TOptional<FShieldRailWheelPose> Pose = FindPose(Target);
	if (not Pose.IsSet())
	{
		return;
	}
	M_Target = Target;
	M_Next = Pose;
}

void FShieldRailWheelArm::Stow()
{
	M_Target.Reset();
	M_Next.Reset();
}

bool FShieldRailWheelArm::Approach(double& Value, const double Goal, const double Speed, const double Seconds)
{
	Value = FMath::FInterpConstantTo(Value, Goal, Seconds, Speed);
	return FMath::IsNearlyEqual(Value, Goal, 0.001);
}

void FShieldRailWheelArm::TurnWheel(const double Seconds)
{
	using namespace ShieldRailWheelArmPrivate;
	const bool bTurns = M_Step == EShieldRailWheelStep::Dig || M_Step == EShieldRailWheelStep::Lower;
	M_WheelSpeed = FMath::FInterpConstantTo(M_WheelSpeed, bTurns ? WheelSpeed : 0.0, Seconds, WheelAcceleration);
	M_Pose.Turn = FMath::Fmod(M_Pose.Turn + M_WheelSpeed * Seconds, 360.0);
}

void FShieldRailWheelArm::TickDig(const double Seconds)
{
	using namespace ShieldRailWheelArmPrivate;
	if (not M_Target.IsSet() || M_Next.IsSet())
	{
		M_Step = EShieldRailWheelStep::Raise;
		return;
	}
	M_DigSeconds += Seconds;
	const double Phase = UE_DOUBLE_TWO_PI * M_DigSeconds / SweepSeconds;
	M_Pose.Yaw = M_Aim->Yaw + FMath::Sin(Phase) * SweepDegrees;
	M_Pose.HubHeight = DiggingHubHeight + (1.0 - FMath::Cos(Phase * 0.5)) * SweepHeight;
}

void FShieldRailWheelArm::Tick(const double Seconds)
{
	using namespace ShieldRailWheelArmPrivate;
	TurnWheel(Seconds);
	const bool bIsWanted = M_Target.IsSet();
	switch (M_Step)
	{
	case EShieldRailWheelStep::Stowed:
		if (bIsWanted)
		{
			M_Step = EShieldRailWheelStep::JacksOut;
		}
		return;
	case EShieldRailWheelStep::JacksOut:
		if (Approach(M_Pose.Jacks, 1.0, JackSpeed, Seconds))
		{
			M_Step = bIsWanted ? EShieldRailWheelStep::Lift : EShieldRailWheelStep::JacksIn;
		}
		return;
	case EShieldRailWheelStep::Lift:
		if (Approach(M_Pose.HubHeight, LiftedHubHeight, HubSpeed, Seconds))
		{
			M_Step = bIsWanted ? EShieldRailWheelStep::Reach : EShieldRailWheelStep::Return;
		}
		return;
	case EShieldRailWheelStep::Reach:
		{
			if (not bIsWanted)
			{
				M_Step = EShieldRailWheelStep::Return;
				return;
			}
			if (M_Next.IsSet())
			{
				M_Aim = M_Next;
				M_Next.Reset();
			}
			const bool bIsRound = Approach(M_Pose.Yaw, M_Aim->Yaw, YawSpeed, Seconds);
			// Out over the cabin of another car only once it points away from the track.
			const bool bIsClear = FMath::Abs(M_Pose.Yaw) >= SmallestYaw;
			const bool bIsOut = Approach(M_Pose.Slide, bIsClear ? M_Aim->Slide : M_Pose.Slide, SlideSpeed, Seconds) && bIsClear;
			if (bIsRound && bIsOut)
			{
				M_Step = EShieldRailWheelStep::Lower;
			}
			return;
		}
	case EShieldRailWheelStep::Lower:
		if (Approach(M_Pose.HubHeight, DiggingHubHeight, HubSpeed, Seconds))
		{
			M_DigSeconds = 0.0;
			M_Step = EShieldRailWheelStep::Dig;
		}
		return;
	case EShieldRailWheelStep::Dig:
		TickDig(Seconds);
		return;
	case EShieldRailWheelStep::Raise:
		if (Approach(M_Pose.HubHeight, LiftedHubHeight, HubSpeed, Seconds))
		{
			M_Step = bIsWanted ? EShieldRailWheelStep::Reach : EShieldRailWheelStep::Return;
		}
		return;
	case EShieldRailWheelStep::Return:
		{
			const bool bIsIn = Approach(M_Pose.Slide, 0.0, SlideSpeed, Seconds);
			// Not over the car before the boom is in.
			const double Yaw = bIsIn || FMath::Abs(M_Pose.Yaw) > SmallestYaw + YawSpeed * Seconds
				                   ? 0.0
				                   : M_Pose.Yaw;
			const bool bIsRound = Approach(M_Pose.Yaw, Yaw, YawSpeed, Seconds) && FMath::IsNearlyZero(M_Pose.Yaw, 0.001);
			if (bIsIn && bIsRound)
			{
				M_Pose.Yaw = 0.0;
				M_Step = EShieldRailWheelStep::Lay;
			}
			return;
		}
	case EShieldRailWheelStep::Lay:
		if (Approach(M_Pose.HubHeight, StowedHubHeight, HubSpeed, Seconds))
		{
			M_Step = EShieldRailWheelStep::JacksIn;
		}
		return;
	case EShieldRailWheelStep::JacksIn:
		if (Approach(M_Pose.Jacks, 0.0, JackSpeed, Seconds))
		{
			M_Aim.Reset();
			M_Step = EShieldRailWheelStep::Stowed;
		}
	}
}

int32 ShieldRailWheelRules::FindOre(const FTransform& Car, const TArray<FShieldRailOre>& Ore)
{
	int32 Best = INDEX_NONE;
	double BestDistance = UE_DOUBLE_BIG_NUMBER;
	for (int32 Index = 0; Index < Ore.Num(); ++Index)
	{
		const FVector Local = Car.InverseTransformPositionNoScale(Ore[Index].Location);
		// Ore on a slope: the boom does not reach far up or down.
		const bool bIsLevel = FMath::Abs(Local.Z) < 300.0;
		const double Distance = FVector2D(Local).Size();
		if (Ore[Index].Amount > 0 && bIsLevel && Distance < BestDistance &&
			FShieldRailWheelArm::FindPose(FVector2D(Local)).IsSet())
		{
			Best = Index;
			BestDistance = Distance;
		}
	}
	return Best;
}

int32 ShieldRailWheelRules::GetAmountInReach(const FTransform& Car, const TArray<FShieldRailOre>& Ore)
{
	int32 Amount = 0;
	for (const FShieldRailOre& Field : Ore)
	{
		Amount += FindOre(Car, {Field}) != INDEX_NONE ? Field.Amount : 0;
	}
	return Amount;
}

int32 ShieldRailWheelRules::FindBestPlace(
	const TArray<FTransform>& Places, const TArray<FShieldRailOre>& Ore, const int32 Enough, const FVector& From)
{
	int32 Best = INDEX_NONE;
	int32 BestAmount = 0;
	double BestDistance = UE_DOUBLE_BIG_NUMBER;
	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		const int32 Amount = FMath::Min(Enough, GetAmountInReach(Places[Index], Ore));
		const double Distance = FVector::Dist2D(Places[Index].GetLocation(), From);
		if (Amount > BestAmount || (Amount > 0 && Amount == BestAmount && Distance < BestDistance))
		{
			Best = Index;
			BestAmount = Amount;
			BestDistance = Distance;
		}
	}
	return Best;
}

int32 ShieldRailWheelRules::TakeWholePart(double& Debt)
{
	const int32 Whole = FMath::Max(0, FMath::FloorToInt32(Debt));
	Debt -= Whole;
	return Whole;
}
