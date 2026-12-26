// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisYardWatch.h"

namespace CoopParisYardWatchPrivate
{
	// The planner thinks every 2 s and tries a failed type again after 20 s; its slowest gun position takes 18 s.
	constexpr double StandstillSeconds = 25.0;
	// The dearest building of the planner. Stands for every type without a known price.
	constexpr int32 DearestPrice = 40;
}

void FCoopParisYardWatch::Start(const TArray<EBuildingExpansionType>& Order,
                                const TMap<EBuildingExpansionType, int32>& Prices)
{
	*this = FCoopParisYardWatch();
	M_Order = Order;
	M_Prices = Prices;
}

void FCoopParisYardWatch::Look(const FCoopParisYardSeen& Seen)
{
	for (auto It = M_Refused.CreateIterator(); It; ++It)
	{
		if (Seen.Counts.FindRef(*It) > 0)
		{
			It.RemoveCurrent();
		}
	}
	if (bM_HasLooked)
	{
		ReadStarted(Seen);
	}
	ReadStandstill(Seen);
	M_LastCounts = Seen.Counts;
	bM_HasLooked = true;
}

void FCoopParisYardWatch::ReadStarted(const FCoopParisYardSeen& Seen)
{
	int32 Furthest = 0;
	for (const EBuildingExpansionType Type : Seen.Started)
	{
		Furthest = FMath::Max(Furthest, M_Order.Find(Type));
	}
	for (int32 Index = 0; Index < Furthest; ++Index)
	{
		const EBuildingExpansionType Type = M_Order[Index];
		// Missing at both looks: it was not lost only just now.
		if (M_Prices.Contains(Type) && Seen.Counts.FindRef(Type) == 0 && M_LastCounts.FindRef(Type) == 0)
		{
			M_Refused.Add(Type);
		}
	}
}

void FCoopParisYardWatch::ReadStandstill(const FCoopParisYardSeen& Seen)
{
	using namespace CoopParisYardWatchPrivate;
	TMap<EBuildingExpansionType, int32> Wanted;
	int32 Needed = 0;
	for (const EBuildingExpansionType Type : M_Order)
	{
		if (Seen.Counts.FindRef(Type) >= ++Wanted.FindOrAdd(Type))
		{
			M_AffordableSince.Remove(Type);
			continue;
		}
		const int32* const Price = M_Prices.Find(Type);
		// The planner saves for the first missing building and does not look past it.
		Needed = FMath::Max(Needed, Price ? *Price : DearestPrice);
		if (Seen.bIsPlannerBuilding || Seen.Points < Needed)
		{
			M_AffordableSince.Remove(Type);
			continue;
		}
		const double Since = M_AffordableSince.FindOrAdd(Type, Seen.Now);
		if (Price && Seen.Now - Since >= StandstillSeconds)
		{
			M_Refused.Add(Type);
		}
	}
}
