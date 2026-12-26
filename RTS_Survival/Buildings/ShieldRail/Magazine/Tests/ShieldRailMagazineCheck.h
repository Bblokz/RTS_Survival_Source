// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailMagazineCycle.h"

/** What no pose of the sunken magazine may do: go through a hatch, the roof, the guard house, a tray or the cart. */
namespace ShieldRailMagazineCheck
{
	using namespace ShieldRailMagazineLayout;

	// The guard house on the roof end, the highest thing the crane swings over.
	constexpr double HighestFixedPart = 412.0;
	constexpr double Tiny = 0.01;

	inline bool GetIsStowed(const FShieldRailMagazinePose& Pose)
	{
		return FMath::Abs(Pose.Yaw) < Tiny && FMath::Abs(Pose.Reach - StowedReach) < 0.2 &&
			FMath::Abs(Pose.Turn - StowedTurn) < 0.2 && not Pose.bIsHolding;
	}

	/** @return What is wrong with a pose; null when it is right. */
	inline const TCHAR* FindFault(const FShieldRailMagazinePose& Pose)
	{
		for (int32 Kind = 0; Kind < KindCount; ++Kind)
		{
			if (Pose.Lift[Kind] > Tiny && Pose.Well[Kind] < 1.0 - Tiny)
			{
				return TEXT("a lift goes through its hatch");
			}
		}
		if (Pose.Mast > Tiny && Pose.Pit < 1.0 - Tiny)
		{
			return TEXT("the crane goes through its hatch");
		}
		if (Pose.Mast < 1.0 - Tiny && not GetIsStowed(Pose))
		{
			return TEXT("the crane turns before it is up");
		}
		if (Pose.Mast < Tiny && (Pose.GetJibHeight() + JibThickness > LeafBottom || Pose.Hook - SpreaderDepth < PlateTop))
		{
			return TEXT("the crane does not fit in its pit");
		}
		const double LowestLoad = Pose.Hook - (Pose.bIsHolding ? HookAboveTray : SpreaderDepth);
		if (Pose.Mast >= 1.0 - Tiny && not GetIsStowed(Pose) && Pose.Hook >= Pose.GetTravelHook() - 0.5 &&
			LowestLoad < FMath::Max(HighestFixedPart, LiftHigh + TrayHeight))
		{
			return TEXT("the load hangs too low to cross");
		}
		return nullptr;
	}

	/** @return What is wrong between two poses that follow each other; null when it is right. */
	inline const TCHAR* FindFault(const FShieldRailMagazinePose& Before, const FShieldRailMagazinePose& After)
	{
		const bool bIsHookLow = After.Hook < After.GetTravelHook() - 1.0 || Before.Hook < Before.GetTravelHook() - 1.0;
		const FVector From = Before.GetHookLocation();
		const FVector To = After.GetHookLocation();
		if (bIsHookLow && FVector2D::Distance(FVector2D(From.X, From.Y), FVector2D(To.X, To.Y)) > 0.6)
		{
			return TEXT("the crane moves sideways with its hook down");
		}
		for (int32 Kind = 0; Kind < KindCount; ++Kind)
		{
			if (bIsHookLow && FMath::Abs(Before.Lift[Kind] - After.Lift[Kind]) > Tiny)
			{
				return TEXT("a lift moves under the hook");
			}
			const bool bWasOut = Before.Well[Kind] > Tiny && After.Well[Kind] > Tiny;
			for (int32 Tray = 0; Tray < TraysPerLift && bWasOut; ++Tray)
			{
				if (not Before.Trays[Kind][Tray] && After.Trays[Kind][Tray] && not Before.bIsHolding)
				{
					return TEXT("a tray comes out of nothing");
				}
			}
		}
		return FindFault(After);
	}
}
