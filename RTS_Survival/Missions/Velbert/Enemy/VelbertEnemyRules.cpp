// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertEnemyRules.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

namespace VelbertEnemyStartsPrivate
{
	double GetNearestCm(const FVector& Start, const TArray<FVector>& Others)
	{
		double NearestCm = TNumericLimits<double>::Max();
		for (const FVector& Other : Others)
		{
			NearestCm = FMath::Min(NearestCm, FVector::Dist2D(Other, Start));
		}
		return NearestCm;
	}
}

namespace VelbertEnemyRulesPrivate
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

TArray<FEnemyPlacementUnit> VelbertEnemyRules::ScaleUnits(const TArray<FEnemyPlacementUnit>& Units, const float Factor)
{
	using namespace VelbertEnemyRulesPrivate;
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

TArray<FEnemyPlacementUnit> VelbertEnemyRules::TakePart(const TArray<FEnemyPlacementUnit>& Units, const int32 Part, const int32 Parts)
{
	TArray<FEnemyPlacementUnit> Taken;
	for (int32 Index = FMath::Max(0, Part); Index < Units.Num(); Index += FMath::Max(1, Parts))
	{
		Taken.Add(Units[Index]);
	}
	return Taken;
}

const FVelbertUnits* VelbertEnemyRules::FindAttack(const TArray<FVelbertUnits>& Attacks, const TArray<FVelbertUnits>& SmallAttacks,
                                                   const int32 Lie, const int32 Number)
{
	const TArray<FVelbertUnits>& Lists = Number <= 1 ? Attacks : SmallAttacks;
	return Lists.IsValidIndex(Lie) ? &Lists[Lie] : nullptr;
}

EVelbertPlace VelbertEnemyRules::GetNextGoal(const FVelbertState& State)
{
	if (State.GetIsOver())
	{
		return EVelbertPlace::None;
	}
	if (State.bIsLieBroken)
	{
		return EVelbertPlace::Workshop;
	}
	const int32 Lie = State.GetActiveLie();
	return Lie == INDEX_NONE ? EVelbertPlace::None : FVelbertState::GetPlaceOfLie(Lie);
}

int32 VelbertEnemyRules::CountReservesDue(const float HoldSeconds, const float HoldLeft, const float AgainSeconds)
{
	if (AgainSeconds <= 0.f || HoldLeft <= 0.f)
	{
		return 0;
	}
	// Rounding must not make the first reserve one step late.
	return FMath::FloorToInt32(FMath::Max(0.f, HoldSeconds - HoldLeft) / AgainSeconds + UE_KINDA_SMALL_NUMBER);
}

int32 VelbertEnemyRules::FindHiddenStart(const TArray<FVector>& Starts, const TArray<FVector>& Units, const TArray<FVector>& Cameras,
                                         const double HiddenCm)
{
	int32 Best = INDEX_NONE;
	for (int32 Start = 0; Start < Starts.Num(); ++Start)
	{
		if (VelbertEnemyStartsPrivate::GetNearestCm(Starts[Start], Units) < HiddenCm)
		{
			continue;
		}
		if (VelbertEnemyStartsPrivate::GetNearestCm(Starts[Start], Cameras) >= HiddenCm)
		{
			return Start;
		}
		Best = Best == INDEX_NONE ? Start : Best;
	}
	return Best;
}

int32 VelbertEnemyRules::FindFarthestStart(const TArray<FVector>& Starts, const TArray<FVector>& Units)
{
	int32 Best = INDEX_NONE;
	double BestCm = -1.0;
	for (int32 Start = 0; Start < Starts.Num(); ++Start)
	{
		const double NearestCm = VelbertEnemyStartsPrivate::GetNearestCm(Starts[Start], Units);
		if (NearestCm > BestCm)
		{
			Best = Start;
			BestCm = NearestCm;
		}
	}
	return Best;
}

TArray<FVector> VelbertEnemyRules::CutPath(const TArray<FVector>& Path, const double DrivenCm, const double LeastLeft)
{
	if (Path.Num() < 2)
	{
		return Path;
	}
	double ToCut = FMath::Min(DrivenCm, GetRemaining(Path[0], Path, 1) - LeastLeft);
	if (ToCut <= 0.0)
	{
		return Path;
	}
	for (int32 Next = 1; Next < Path.Num(); ++Next)
	{
		const double Leg = FVector::Dist2D(Path[Next - 1], Path[Next]);
		if (Leg <= ToCut)
		{
			ToCut -= Leg;
			continue;
		}
		TArray<FVector> Left = {FMath::Lerp(Path[Next - 1], Path[Next], ToCut / Leg)};
		Left.Append(Path.GetData() + Next, Path.Num() - Next);
		return Left;
	}
	return {Path.Last()};
}

EVelbertStuckAction VelbertEnemyRules::WatchProgress(FVelbertProgress& InOutProgress, const double Remaining,
                                                   const float Seconds, const bool bIsBusy,
                                                   const FVelbertFighterNumbers& Numbers)
{
	const bool bIsFirstLook = InOutProgress.BestRemaining < 0.0;
	if (bIsFirstLook || Remaining <= InOutProgress.BestRemaining - Numbers.ProgressCm)
	{
		InOutProgress.BestRemaining = Remaining;
		InOutProgress.SecondsWithout = 0.f;
		InOutProgress.OrdersWithout = 0;
		return EVelbertStuckAction::None;
	}
	if (bIsBusy)
	{
		return EVelbertStuckAction::None;
	}
	InOutProgress.SecondsWithout += Seconds;
	if (InOutProgress.SecondsWithout < Numbers.StuckSeconds)
	{
		return EVelbertStuckAction::None;
	}
	InOutProgress.SecondsWithout = 0.f;
	if (InOutProgress.OrdersWithout >= Numbers.StuckOrders)
	{
		return EVelbertStuckAction::Remove;
	}
	++InOutProgress.OrdersWithout;
	return EVelbertStuckAction::OrderAgain;
}

double VelbertEnemyRules::GetRemaining(const FVector& From, const TArray<FVector>& Path, const int32 Next)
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

int32 VelbertEnemyRules::FindMostCentral(const TArray<FVector>& Places)
{
	int32 Best = INDEX_NONE;
	double Least = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		double Total = 0.0;
		for (const FVector& Other : Places)
		{
			Total += FVector::Dist2D(Places[Index], Other);
		}
		if (Total < Least)
		{
			Least = Total;
			Best = Index;
		}
	}
	return Best;
}

FVector VelbertEnemyRules::GetSpread(const int32 Index, const int32 Count, const double Radius)
{
	if (Count <= 1)
	{
		return FVector::ZeroVector;
	}
	constexpr double MiddleOfRing = 0.5;
	const double Distance = Radius * FMath::Sqrt((Index + MiddleOfRing) / Count);
	return FRotator(0.0, VelbertEnemyRulesPrivate::SpreadDegrees * Index, 0.0).Vector() * Distance;
}

EVelbertPostFit VelbertEnemyRules::GetFit(const FEnemyPlacementUnit& Unit)
{
	if (Unit.Kind == EEnemyPlacementUnitKind::Vehicle)
	{
		return EVelbertPostFit::Vehicle;
	}
	const bool bIsGun = Unit.SquadSubtype == ESquadSubtype::Squad_Rus_Maxim
		|| Unit.SquadSubtype == ESquadSubtype::Squad_Rus_53K_45MM || Unit.SquadSubtype == ESquadSubtype::Squad_Rus_Zis_76MM;
	return bIsGun ? EVelbertPostFit::Gun : EVelbertPostFit::Squad;
}

TArray<int32> VelbertEnemyRules::TakePosts(const TArray<EVelbertPostFit>& Posts, const TArray<EVelbertPostFit>& Units)
{
	TArray<int32> Taken;
	for (const EVelbertPostFit Unit : Units)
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
