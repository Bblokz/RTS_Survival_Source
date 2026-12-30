#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

namespace PDMergeGifts
{
	// Ground cover rays follow the underside of the armed tendon. Cast coordinates stay on the ground.
	inline const FVector GroundClearance(0.0, 0.0, 40.0);

	/** @brief Orders candidates by distance or time, then by stable live squad and member identities. */
	struct FCandidatePriority
	{
		double Metric = 0.0;
		uint32 Squad = 0;
		uint32 Member = 0;

		bool operator<(const FCandidatePriority& Other) const
		{
			if (Metric != Other.Metric)
			{
				return Metric < Other.Metric;
			}
			return Squad != Other.Squad ? Squad < Other.Squad : Member < Other.Member;
		}
	};

	inline double Arms(const FPDGiftCast& Cast, const FPDMergeSettings& Settings)
	{
		return Cast.StartSeconds + Settings.DelaySeconds;
	}

	inline double Expiry(const FPDGiftCast& Cast, const FPDMergeSettings& Settings)
	{
		return Arms(Cast, Settings) + Settings.WireLifeSeconds;
	}

	inline bool IsArmedAt(const FPDGiftCast& Cast, const FPDMergeSettings& Settings, const double Seconds)
	{
		return Seconds >= Arms(Cast, Settings) && Seconds < Expiry(Cast, Settings);
	}

	inline FVector Direction(const FPDGiftCast& Cast)
	{
		return (Cast.Aim - Cast.Origin).GetSafeNormal2D();
	}

	inline bool InCone(const FVector& Forward, const FVector& Offset, const float HalfAngleDegrees)
	{
		const double Limit = FMath::Cos(FMath::DegreesToRadians(static_cast<double>(HalfAngleDegrees)));
		const FVector Bearing = Offset.GetSafeNormal2D();
		return Bearing.IsNearlyZero() || FVector::DotProduct(Forward, Bearing) >= Limit - UE_DOUBLE_SMALL_NUMBER;
	}

	inline bool InAimRange(const FVector& Forward, const FPDGiftCast& Cast, const FPDMergeSettings& Settings)
	{
		// The frozen origin is the Ram's nose or the Walker's centre, as used by the delivery and its tell.
		const double DistanceSquared = FVector::DistSquared2D(Cast.Origin, Cast.Aim);
		if (Direction(Cast).IsNearlyZero() || DistanceSquared < FMath::Square(Settings.MinRangeCm) ||
			DistanceSquared > FMath::Square(Settings.RangeCm) + UE_DOUBLE_KINDA_SMALL_NUMBER)
		{
			return false;
		}
		return Cast.Shape == EPDGiftShape::Wire ||
			InCone(Forward.GetSafeNormal2D(), Cast.Aim - Cast.Origin, Settings.AimHalfAngleDegrees);
	}

	inline FVector PositionAt(const FVector& From, const FVector& To, const double Start, const double End,
	                          const double Seconds)
	{
		const double Alpha = End > Start ? FMath::Clamp((Seconds - Start) / (End - Start), 0.0, 1.0) : 1.0;
		return FMath::Lerp(From, To, Alpha);
	}

	inline bool InFan(const FPDGiftCast& Cast, const FPDMergeSettings& Settings, const FVector& Point)
	{
		return FVector::DistSquared2D(Cast.Origin, Point) <= FMath::Square(Settings.RangeCm) + UE_DOUBLE_KINDA_SMALL_NUMBER &&
			InCone(Direction(Cast), Point - Cast.Origin, Settings.FanHalfAngleDegrees);
	}

	/** @brief Clips a soldier's sampled path to the wire rectangle, including occupants at arming.
	 * @param Cast Frozen wire centre and aim direction.
	 * @param Settings Resolved delivery dimensions.
	 * @param From Previous soldier position.
	 * @param To Current soldier position.
	 * @param OutFraction First intersection as a fraction of the sampled interval.
	 * @return Whether the closed rectangle intersects the path.
	 */
	inline bool FirstWireContact(const FPDGiftCast& Cast, const FPDMergeSettings& Settings,
	                            const FVector& From, const FVector& To, double& OutFraction)
	{
		const FVector AlongAim = Direction(Cast);
		const FVector AcrossAim = FVector::CrossProduct(FVector::UpVector, AlongAim);
		const FVector Offset = From - Cast.Aim;
		const FVector Motion = To - From;
		double Enter = 0.0;
		double Leave = 1.0;
		const auto ClipAxis = [&](const FVector& Axis, const double HalfExtent)
		{
			const double Start = FVector::DotProduct(Offset, Axis);
			const double Speed = FVector::DotProduct(Motion, Axis);
			if (FMath::IsNearlyZero(Speed, UE_DOUBLE_SMALL_NUMBER))
			{
				return FMath::Abs(Start) <= HalfExtent;
			}
			const double FirstBound = (-HalfExtent - Start) / Speed;
			const double SecondBound = (HalfExtent - Start) / Speed;
			Enter = FMath::Max(Enter, FMath::Min(FirstBound, SecondBound));
			Leave = FMath::Min(Leave, FMath::Max(FirstBound, SecondBound));
			return Enter <= Leave;
		};
		if (not ClipAxis(AlongAim, Settings.WireWidthCm * 0.5) ||
			not ClipAxis(AcrossAim, Settings.WireLengthCm * 0.5))
		{
			return false;
		}
		OutFraction = Enter;
		return true;
	}
}
