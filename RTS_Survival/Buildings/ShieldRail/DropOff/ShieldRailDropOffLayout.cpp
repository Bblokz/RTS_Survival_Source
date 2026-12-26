// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailDropOffLayout.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"

namespace ShieldRailCraneYardLayoutPrivate
{
	// Between the yard and the outer legs of the crane, with room for the car.
	const FVector2D OnPlate(-1115.0, -910.0);
	// Outside the legs, within reach of the long girder.
	const FVector2D OutsidePlate(-2180.0, -1710.0);
	// Of the middle of the cart from the middle of the yard; the portal still reaches the bins at both its ends.
	constexpr double LargestOffset = 440.0;
	constexpr double OffsetStep = 110.0;
	constexpr double HalfCar = 460.0;
	constexpr double LargestBend = 40.0;

	bool GetIsBetween(const FVector2D& Range, const double Value)
	{
		return Value >= Range.X && Value <= Range.Y;
	}

	TOptional<FShieldRailCartStop> TryStopAt(
		const FShieldRailNetwork& Network, const FTransform& Yard, const FVector2D& Place)
	{
		const FVector2D Wanted(Yard.TransformPositionNoScale(FVector(Place, 0.0)));
		const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, Wanted, false);
		const FShieldRailStretch* Stretch = Spot.GetIsValid() ? Network.FindStretch(Spot.StretchId) : nullptr;
		if (Stretch == nullptr)
		{
			return {};
		}
		FShieldRailCartStop Stop;
		Stop.Location = Stretch->Curve.GetLocation(Spot.Distance);
		const FVector Local = Yard.InverseTransformPositionNoScale(Stop.Location);
		Stop.Across = Local.Y;
		Stop.bNeedsLongGirder = not GetIsBetween(OnPlate, Local.Y);
		for (const double End : {-HalfCar, HalfCar})
		{
			// Also over a switch, where another stretch goes on.
			const FVector2D AtEnd(Yard.TransformPositionNoScale(FVector(Local.X + End, Local.Y, 0.0)));
			const FShieldRailSpot Rail = ShieldRailTravel::FindNearestSpot(Network, AtEnd, false);
			if (FVector2D::Distance(FVector2D(ShieldRailTravel::GetLocation(Network, Rail)), AtEnd) > LargestBend)
			{
				return {};
			}
		}
		const bool bIsInReach = GetIsBetween(OnPlate, Local.Y) || GetIsBetween(OutsidePlate, Local.Y);
		return bIsInReach && FMath::Abs(Local.X) < LargestOffset + 1.0 ? TOptional<FShieldRailCartStop>(Stop)
			       : TOptional<FShieldRailCartStop>();
	}

	/** @brief Looks from the middle outwards: a switch or a bend can take up part of the yard's side. */
	TOptional<FShieldRailCartStop> TryStopIn(
		const FShieldRailNetwork& Network, const FTransform& Yard, const FVector2D& Range)
	{
		const double Across = (Range.X + Range.Y) * 0.5;
		for (double Offset = 0.0; Offset <= LargestOffset; Offset += OffsetStep)
		{
			for (const double Along : {Offset, -Offset})
			{
				const TOptional<FShieldRailCartStop> Stop = TryStopAt(Network, Yard, {Along, Across});
				if (Stop.IsSet() && GetIsBetween(Range, Stop->Across))
				{
					return Stop;
				}
			}
		}
		return {};
	}
}

int32 ShieldRailCraneYardLayout::GetBayToFill(const int32 Stored, const int32 BayCapacity)
{
	return FMath::Clamp(Stored / FMath::Max(1, BayCapacity), 0, BayCount - 1);
}

double ShieldRailCraneYardLayout::GetBayFill(const int32 BayIndex, const int32 Stored, const int32 BayCapacity)
{
	return FMath::Clamp(static_cast<double>(Stored) / FMath::Max(1, BayCapacity) - BayIndex, 0.0, 1.0);
}

TOptional<FShieldRailCartStop> ShieldRailCraneYardLayout::FindCartStop(
	const FShieldRailNetwork& Network, const FTransform& Yard)
{
	using namespace ShieldRailCraneYardLayoutPrivate;
	const TOptional<FShieldRailCartStop> Near = TryStopIn(Network, Yard, OnPlate);
	return Near.IsSet() ? Near : TryStopIn(Network, Yard, OutsidePlate);
}
