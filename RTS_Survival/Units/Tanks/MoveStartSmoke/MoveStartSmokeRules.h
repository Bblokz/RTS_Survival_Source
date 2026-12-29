// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

namespace MoveStartSmokeRules
{
	// A replay outside the stationary nav settle window would put the puff on a moving hull.
	constexpr float StartWindowSeconds = 0.4f;
	constexpr int32 MaxPerFrame = 8;
	// Leave room for the last indivisible pair and for work outside the dispatcher.
	constexpr double YieldSeconds = 0.00055;

	inline bool IsFresh(const float LateSeconds)
	{
		return LateSeconds >= 0.f && LateSeconds < StartWindowSeconds;
	}

	/** @brief Supply the local vehicle's presentation result, including shared allied sight, on each view. */
	struct FVisibility
	{
		bool bShownLocally;
		bool bAlive;
		bool bHidden;
		bool bCarried;
		bool bAllied;
		bool bConcealed;
		bool bSoloFogTag = false;

		bool AllowsSmoke() const
		{
			return bShownLocally && bAlive && not bHidden && not bCarried && (bAllied || (not bConcealed && not bSoloFogTag));
		}
	};

	inline bool KeepVisible(const bool bWasVisible, const FVisibility& Visibility)
	{
		return bWasVisible && Visibility.AllowsSmoke();
	}

	/** @brief Count vehicles in pairs of systems so that a group order never gets a single track. */
	struct FBudget
	{
		uint64 Frame = 0;
		int32 Started = 0;

		bool HasRoom(const uint64 ThisFrame, const int32 Active, const int32 PerFrame, const int32 Total) const
		{
			return Active < Total && (Frame == ThisFrame ? Started : 0) < FMath::Min(PerFrame, MaxPerFrame);
		}

		void Record(const uint64 ThisFrame)
		{
			Started = Frame == ThisFrame ? Started + 1 : 1;
			Frame = ThisFrame;
		}
	};

	/** @brief Keep the closest visible orders, closest last so dispatch needs no shifting or allocations. */
	template<typename KeyType>
	struct TStartQueue
	{
		struct FRequest
		{
			KeyType Vehicle;
			double DistanceSquared;
			double OrderSeconds;
		};

		TArray<FRequest> Pending;

		void Prune(const double Now)
		{
			Pending.RemoveAll([Now](const FRequest& Item) { return not IsFresh(float(Now - Item.OrderSeconds)); });
		}

		bool Enqueue(const FRequest& Request, const int32 Capacity)
		{
			if (Capacity <= 0 || Pending.ContainsByPredicate([&Request](const FRequest& Item) { return Item.Vehicle == Request.Vehicle; }))
			{
				return false;
			}
			if (Pending.Num() >= Capacity)
			{
				if (Pending[0].DistanceSquared <= Request.DistanceSquared)
				{
					return false;
				}
				Pending.RemoveAt(0, 1, EAllowShrinking::No);
			}
			int32 Index = Pending.Num();
			while (Index > 0 && Pending[Index - 1].DistanceSquared <= Request.DistanceSquared)
			{
				--Index;
			}
			Pending.Insert(Request, Index);
			return true;
		}

		template<typename TryPlay>
		void Drain(FBudget& Budget, const uint64 Frame, int32 Active, const int32 PerFrame, const int32 Total,
			TryPlay Play, TFunctionRef<bool()> ShouldYield)
		{
			while (not Pending.IsEmpty() && Budget.HasRoom(Frame, Active, PerFrame, Total) && not ShouldYield())
			{
				const FRequest Item = Pending.Pop(EAllowShrinking::No);
				if (Play(Item))
				{
					Budget.Record(Frame);
					++Active;
				}
			}
		}
	};

	inline bool IsDuplicate(const double ElapsedSeconds)
	{
		return ElapsedSeconds < StartWindowSeconds;
	}

	inline bool InView(const FVector2D& Center, const FVector2D& Viewport, const double WidthPixels, const float MinimumPixels)
	{
		constexpr double MarginWidths = 1.5;
		const double Margin = MarginWidths * WidthPixels;
		return Viewport.X > 0 && Viewport.Y > 0 && WidthPixels >= MinimumPixels
			&& Center.X >= -Margin && Center.X <= Viewport.X + Margin && Center.Y >= -Margin && Center.Y <= Viewport.Y + Margin;
	}

	/** @brief Work in chassis space so the side offsets follow both the mesh pivot and its scale. */
	struct FPlacement
	{
		FBox Bounds;
		bool bWheeled;
		TOptional<double> RearAxleX;

		FVector Contact(const double Side) const
		{
			constexpr double TrackedRearFraction = 0.52;
			constexpr double WheeledRearFraction = 0.68;
			const FVector Center = Bounds.GetCenter();
			const FVector Extent = Bounds.GetExtent();
			const double RearX = Center.X - Extent.X * (bWheeled ? WheeledRearFraction : TrackedRearFraction);
			return FVector(RearAxleX.Get(RearX), Center.Y + Side * Extent.Y, Bounds.Min.Z);
		}

		float Size(const double ScaleY, const float TrackedSize, const float WheeledSize) const
		{
			constexpr double ReferenceHalfWidth = 140.;
			constexpr double MinimumScale = 0.55;
			constexpr double MaximumScale = 1.5;
			const double Ratio = Bounds.GetExtent().Y * FMath::Abs(ScaleY) / ReferenceHalfWidth;
			return float(FMath::Clamp(Ratio, MinimumScale, MaximumScale)) * (bWheeled ? WheeledSize : TrackedSize);
		}
	};

	/**
	 * @brief Reflect only Y on the left so the two systems both face forward and blow outwards.
	 * @param Point Landscape contact under the side.
	 * @param Normal Surface up.
	 * @param Forward Chassis heading.
	 * @param Side Negative for left, positive for right.
	 * @return World placement independent of later chassis motion.
	 */
	inline FTransform OnGround(const FVector& Point, const FVector& Normal, const FVector& Forward, const double Side)
	{
		return FTransform(FRotationMatrix::MakeFromZX(Normal, Forward).ToQuat(), Point, FVector(1., Side, 1.));
	}
}
