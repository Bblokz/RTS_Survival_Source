// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_ChargeRules.h"

#include "PDAbility_ChargeNumbers.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"

namespace PDAbilityChargeRulesStatics
{
	// Degrees off the rush line, towards the victim's own side; negative ones cross to the other side.
	constexpr float PushAngles[] = {65.f, 90.f, 40.f, -70.f, -100.f, 15.f};
	constexpr float DistanceShares[] = {1.f, 0.8f, 0.6f, 0.45f};

	/** Vehicles that no weight can throw. */
	bool GetIsTooHeavy(const ETankSubtype Subtype)
	{
		switch (Subtype)
		{
		case ETankSubtype::Tank_Maus:
		case ETankSubtype::Tank_E100:
		case ETankSubtype::Tank_E75:
		case ETankSubtype::Tank_KingTiger:
		case ETankSubtype::Tank_JagdTiger:
		case ETankSubtype::Tank_KV_5:
		case ETankSubtype::Tank_T35:
		case ETankSubtype::Tank_FuelTrain:
		case ETankSubtype::Tank_LightTrain:
		case ETankSubtype::Tank_MediumTrain:
		case ETankSubtype::Tank_HeavyTrain:
			return true;
		default:
			return false;
		}
	}
}

bool FPDRamRect::GetOverlaps(const FPDRamRect& Other) const
{
	FRTSVehicleFootprint Mine;
	Mine.HalfLength = HalfLength;
	Mine.HalfWidth = HalfWidth;
	FRTSVehicleFootprint Theirs;
	Theirs.HalfLength = Other.HalfLength;
	Theirs.HalfWidth = Other.HalfWidth;
	return RTSVehicleFootprint::GetPenetrationDepth2D(Center, Forward, Mine, Other.Center, Other.Forward, Theirs) > 0.f;
}

bool FPDRamRect::GetContains(const FVector2D& Point) const
{
	const FVector2D Delta = Point - Center;
	return FMath::Abs(FVector2D::DotProduct(Delta, Forward)) <= HalfLength
		&& FMath::Abs(FVector2D::DotProduct(Delta, FVector2D(-Forward.Y, Forward.X))) <= HalfWidth;
}

FPDRamRect FPDRamRect::Expanded(const float Cm) const
{
	FPDRamRect Result = *this;
	Result.HalfLength += Cm;
	Result.HalfWidth += Cm;
	return Result;
}

EPDRamWeight PDAbilityChargeRules::GetWeight(const ETankSubtype Subtype)
{
	if (PDAbilityChargeRulesStatics::GetIsTooHeavy(Subtype))
	{
		return EPDRamWeight::Fixed;
	}
	if (Global_GetIsArmoredCar(Subtype))
	{
		return EPDRamWeight::Car;
	}
	if (Global_GetIsLightTank(Subtype) || Subtype == ETankSubtype::Tank_PzI_Harvester)
	{
		return EPDRamWeight::Light;
	}
	if (Global_GetIsHeavyTank(Subtype))
	{
		return EPDRamWeight::Heavy;
	}
	return EPDRamWeight::Medium;
}

float PDAbilityChargeRules::GetPushDistanceCm(const EPDRamWeight Weight)
{
	using namespace PDAbilityChargeNumbers;
	switch (Weight)
	{
	case EPDRamWeight::Car: return PushCarCm;
	case EPDRamWeight::Light: return PushLightCm;
	case EPDRamWeight::Medium: return PushMediumCm;
	case EPDRamWeight::Heavy: return PushHeavyCm;
	case EPDRamWeight::Fixed: break;
	}
	return 0.f;
}

TArray<float> PDAbilityChargeRules::GetTryDistancesCm(const EPDRamWeight Weight)
{
	TArray<float> Result;
	const float Full = GetPushDistanceCm(Weight);
	for (const float Share : PDAbilityChargeRulesStatics::DistanceShares)
	{
		if (Full * Share >= PDAbilityChargeNumbers::ShortestPushCm)
		{
			Result.Add(Full * Share);
		}
	}
	return Result;
}

float PDAbilityChargeRules::GetSideSign(const FVector2D& RamLocation, const FVector2D& RushDirection,
                                        const FVector2D& Victim)
{
	const FVector2D Right(-RushDirection.Y, RushDirection.X);
	return FVector2D::DotProduct(Victim - RamLocation, Right) >= 0.f ? 1.f : -1.f;
}

FVector2D PDAbilityChargeRules::GetPushDirection(const FVector2D& RushDirection, const float SideSign,
                                                 const float DegreesFromRush)
{
	const FVector2D Right(-RushDirection.Y, RushDirection.X);
	const float Radians = FMath::DegreesToRadians(DegreesFromRush);
	return (RushDirection * FMath::Cos(Radians) + Right * (SideSign * FMath::Sin(Radians))).GetSafeNormal();
}

TOptional<FVector2D> PDAbilityChargeRules::ChooseLanding(
	const FVector2D& Victim, const FVector2D& RushDirection, const float SideSign, const EPDRamWeight Weight,
	const TFunctionRef<bool(const FVector2D& Place, bool bMustClearPath)> IsGood)
{
	const TArray<float> Distances = GetTryDistancesCm(Weight);
	for (const bool bMustClearPath : {true, false})
	{
		for (const float Distance : Distances)
		{
			for (const float Angle : PDAbilityChargeRulesStatics::PushAngles)
			{
				const FVector2D Place = Victim + GetPushDirection(RushDirection, SideSign, Angle) * Distance;
				if (IsGood(Place, bMustClearPath))
				{
					return Place;
				}
			}
		}
	}
	return TOptional<FVector2D>();
}

float PDAbilityChargeRules::GetRushLengthCm(const float DistanceToPointCm)
{
	using namespace PDAbilityChargeNumbers;
	return FMath::Clamp(DistanceToPointCm + OvershootCm, ShortestRushCm, LongestRushCm);
}

float PDAbilityChargeRules::GetRollSeconds(const float DistanceCm)
{
	using namespace PDAbilityChargeNumbers;
	return RollBaseSeconds + FMath::Max(DistanceCm, 0.f) / RollCmPerExtraSecond;
}

float PDAbilityChargeRules::GetRollSign(const FVector& RollAxis, const FVector2D& PushDirection)
{
	// A small turn about the axis moves the top of the hull towards Axis x Up.
	const FVector TopGoes = FVector::CrossProduct(RollAxis, FVector::UpVector);
	return FVector2D::DotProduct(FVector2D(TopGoes), PushDirection) >= 0.f ? 1.f : -1.f;
}

FTransform PDAbilityChargeRules::GetRollTransform(const FPDRamRollPath& Path, const float Alpha)
{
	const float Time = FMath::Clamp(Alpha, 0.f, 1.f);
	const float Turn = FMath::SmoothStep(0.f, 1.f, Time);
	// Struck at once, it slows as it comes to rest.
	const float Slide = FMath::Sin(Time * HALF_PI);
	const float Angle = Path.RollSign * 2.f * PI * Turn;
	const FQuat Rotation = FQuat(Path.RollAxis, Angle) * FQuat::Slerp(Path.StartRotation, Path.EndRotation, Turn);
	FVector Center = FMath::Lerp(Path.StartCenter, Path.EndCenter, Slide);
	// The box stays on the ground while it goes over its edges, and leaves it for a hop in between.
	const float Support = FMath::Abs(FMath::Sin(Angle)) * Path.HalfWidth
		+ FMath::Abs(FMath::Cos(Angle)) * Path.HalfHeight;
	Center.Z += Support - Path.HalfHeight + Path.HopCm * 4.f * Time * (1.f - Time);
	return FTransform(Rotation, Center - Rotation.RotateVector(Path.LocalCenter), Path.Scale);
}
