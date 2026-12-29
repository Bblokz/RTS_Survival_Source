// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawEnemyRules.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"

namespace WarsawEnemyRulesPrivate
{
	// The golden angle spreads units without two of them on one line.
	constexpr double SpreadDegrees = 137.5;

	bool GetIsSameUnit(const FEnemyPlacementUnit& First, const FEnemyPlacementUnit& Second)
	{
		if (First.Kind != Second.Kind)
		{
			return false;
		}
		return First.Kind == EEnemyPlacementUnitKind::Vehicle
			? First.VehicleSubtype == Second.VehicleSubtype : First.SquadSubtype == Second.SquadSubtype;
	}

	struct FUnitCount
	{
		FEnemyPlacementUnit Unit;
		int32 Count = 0;
	};

	TArray<FUnitCount> CountKinds(const TArray<FEnemyPlacementUnit>& Units)
	{
		TArray<FUnitCount> Kinds;
		for (const FEnemyPlacementUnit& Unit : Units)
		{
			if (not Unit.GetIsSet())
			{
				continue;
			}
			FUnitCount* const Known = Kinds.FindByPredicate(
				[&Unit](const FUnitCount& Kind) { return GetIsSameUnit(Kind.Unit, Unit); });
			FUnitCount& Kind = Known ? *Known : Kinds.Add_GetRef({Unit, 0});
			++Kind.Count;
		}
		return Kinds;
	}
}

TArray<FEnemyPlacementUnit> WarsawEnemyRules::ScaleUnits(const TArray<FEnemyPlacementUnit>& Units, const float Factor)
{
	using namespace WarsawEnemyRulesPrivate;
	TArray<FEnemyPlacementUnit> Scaled;
	int32 BaseSoFar = 0;
	int32 ScaledSoFar = 0;
	for (const FUnitCount& Kind : CountKinds(Units))
	{
		// Rounding the running total carries the rest of one kind over to the next.
		BaseSoFar += Kind.Count;
		const int32 WantedSoFar = FMath::RoundToInt32(BaseSoFar * Factor);
		const int32 Count = FMath::Max(1, WantedSoFar - ScaledSoFar);
		ScaledSoFar += Count;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Scaled.Add(Kind.Unit);
		}
	}
	return Scaled;
}

EWarsawStuckAction WarsawEnemyRules::WatchProgress(FWarsawProgress& InOutProgress, const double Remaining,
                                                   const float Seconds, const bool bIsBusy,
                                                   const FWarsawFighterNumbers& Numbers)
{
	const bool bIsFirstLook = InOutProgress.BestRemaining < 0.0;
	if (bIsFirstLook || Remaining <= InOutProgress.BestRemaining - Numbers.ProgressCm)
	{
		InOutProgress.BestRemaining = Remaining;
		InOutProgress.SecondsWithout = 0.f;
		InOutProgress.OrdersWithout = 0;
		return EWarsawStuckAction::None;
	}
	if (bIsBusy)
	{
		return EWarsawStuckAction::None;
	}
	InOutProgress.SecondsWithout += Seconds;
	if (InOutProgress.SecondsWithout < Numbers.StuckSeconds)
	{
		return EWarsawStuckAction::None;
	}
	InOutProgress.SecondsWithout = 0.f;
	if (InOutProgress.OrdersWithout >= Numbers.StuckOrders)
	{
		return EWarsawStuckAction::Remove;
	}
	++InOutProgress.OrdersWithout;
	return EWarsawStuckAction::OrderAgain;
}

double WarsawEnemyRules::GetRemaining(const FVector& From, const TArray<FVector>& Path, const int32 Next)
{
	double Way = 0.0;
	FVector Place = From;
	for (int32 Index = FMath::Max(0, Next); Index < Path.Num(); ++Index)
	{
		Way += FVector::Dist2D(Place, Path[Index]);
		Place = Path[Index];
	}
	return Way;
}

FVector WarsawEnemyRules::GetSpread(const int32 Index, const int32 Count, const double Radius)
{
	if (Count <= 1)
	{
		return FVector::ZeroVector;
	}
	constexpr double MiddleOfRing = 0.5;
	const double Distance = Radius * FMath::Sqrt((Index + MiddleOfRing) / Count);
	return FRotator(0.0, WarsawEnemyRulesPrivate::SpreadDegrees * Index, 0.0).Vector() * Distance;
}

EWarsawPostFit WarsawEnemyRules::GetFit(const FEnemyPlacementUnit& Unit)
{
	if (Unit.Kind == EEnemyPlacementUnitKind::Vehicle)
	{
		return EWarsawPostFit::Vehicle;
	}
	const bool bIsGun = Unit.SquadSubtype == ESquadSubtype::Squad_Rus_Maxim
		|| Unit.SquadSubtype == ESquadSubtype::Squad_Rus_53K_45MM || Unit.SquadSubtype == ESquadSubtype::Squad_Rus_Zis_76MM;
	return bIsGun ? EWarsawPostFit::Gun : EWarsawPostFit::Squad;
}

TArray<int32> WarsawEnemyRules::TakePosts(const TArray<EWarsawPostFit>& Posts, const TArray<EWarsawPostFit>& Units)
{
	TArray<int32> Taken;
	for (const EWarsawPostFit Unit : Units)
	{
		int32 Free = INDEX_NONE;
		for (int32 Post = 0; Post < Posts.Num() && Free == INDEX_NONE; ++Post)
		{
			Free = Posts[Post] == Unit && not Taken.Contains(Post) ? Post : INDEX_NONE;
		}
		Taken.Add(Free);
	}
	return Taken;
}

namespace WarsawBatteryWarningPrivate
{
	constexpr double PauseSeconds = 5.0;
	constexpr double LongestLineSeconds = 12.0;
	constexpr double LongestWait = 40.0;
}

bool FWarsawBatteryWarning::Step(const double Now, const bool bHasTarget, const TOptional<double>& ToldAt, const bool bIsSpeaking)
{
	using namespace WarsawBatteryWarningPrivate;
	if (bM_MayFire)
	{
		return true;
	}
	if (bHasTarget && not M_WantedAt.IsSet())
	{
		M_WantedAt = Now;
	}
	if (not ToldAt.IsSet())
	{
		bM_MayFire = M_WantedAt.IsSet() && Now - M_WantedAt.GetValue() >= LongestWait;
		return bM_MayFire;
	}
	const bool bIsLineOver = not bIsSpeaking || Now - ToldAt.GetValue() >= LongestLineSeconds;
	if (bIsLineOver && not M_QuietSince.IsSet())
	{
		M_QuietSince = Now;
	}
	bM_MayFire = M_QuietSince.IsSet() && Now - M_QuietSince.GetValue() >= PauseSeconds;
	return bM_MayFire;
}

FVector WarsawEnemyRules::GetLanding(const FVector& From, const FVector& Velocity, const double Gravity, const double GroundZ)
{
	const double Fall = FMath::Max(-Gravity, 1.0);
	const double Root = FMath::Square(Velocity.Z) + 2.0 * Fall * (From.Z - GroundZ);
	const double Seconds = (Velocity.Z + FMath::Sqrt(FMath::Max(Root, 0.0))) / Fall;
	return FVector(From.X + Velocity.X * Seconds, From.Y + Velocity.Y * Seconds, GroundZ);
}

bool WarsawEnemyRules::GetHasBatteryShells(const FWarsawState& State)
{
	return not State.GetIsOver() && not State.GetIsSiteDone(EWarsawSite::AmmoDump);
}

bool WarsawEnemyRules::GetMayBatteryFireAt(const FVector& Target, const FVector& Battery, const double Range,
                                           const TArray<FVector>& Yards, const double YardRadius)
{
	if (FVector::DistSquared2D(Target, Battery) > FMath::Square(Range))
	{
		return false;
	}
	return not Yards.ContainsByPredicate([&Target, YardRadius](const FVector& Yard)
	{
		return FVector::DistSquared2D(Target, Yard) <= FMath::Square(YardRadius);
	});
}
