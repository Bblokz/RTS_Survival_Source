// Copyright (C) Bas Blokzijl - All rights reserved.
#include "BxpPaidConstruction.h"

#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"

namespace BxpPaidConstructionState
{
	// Increases with every started construction so that expansions of one owner build in placement order.
	int64 GNextQueueOrder = 1;
}

void FBxpPaidConstruction::Start(const TMap<ERTSResourceType, int32>& TotalCost, const float BuildingTime,
                                 UPlayerResourceManager* ResourceManager)
{
	M_TotalCost = TotalCost;
	M_PaidCost.Reset();
	M_ResourceManager = ResourceManager;
	M_TotalTicks = FMath::Max(1, FMath::CeilToInt32(BuildingTime));
	M_PaidTicks = 0;
	M_QueueOrder = BxpPaidConstructionState::GNextQueueOrder++;
	bM_IsStarted = true;
}

bool FBxpPaidConstruction::TryPayNextTick(EPlayerError& OutShortfall)
{
	OutShortfall = EPlayerError::Error_None;
	if (not GetIsActive() || not M_ResourceManager.IsValid())
	{
		return false;
	}
	const TMap<ERTSResourceType, int32> TickCost = GetNextTickCost();
	OutShortfall = M_ResourceManager->GetCanPayForCost(TickCost);
	if (OutShortfall != EPlayerError::Error_None)
	{
		return false;
	}
	M_ResourceManager->PayForCostsNoCheck(TickCost);
	for (const TPair<ERTSResourceType, int32>& EachCost : TickCost)
	{
		M_PaidCost.FindOrAdd(EachCost.Key) += EachCost.Value;
	}
	++M_PaidTicks;
	return true;
}

float FBxpPaidConstruction::GetPaidFraction() const
{
	if (M_TotalTicks <= 0)
	{
		return 0.f;
	}
	return FMath::Clamp(static_cast<float>(M_PaidTicks) / static_cast<float>(M_TotalTicks), 0.f, 1.f);
}

TMap<ERTSResourceType, int32> FBxpPaidConstruction::GetRemainingCost() const
{
	TMap<ERTSResourceType, int32> RemainingCost;
	for (const TPair<ERTSResourceType, int32>& EachCost : M_TotalCost)
	{
		RemainingCost.Add(EachCost.Key, FMath::Max(0, EachCost.Value - M_PaidCost.FindRef(EachCost.Key)));
	}
	return RemainingCost;
}

void FBxpPaidConstruction::Reset()
{
	*this = FBxpPaidConstruction();
}

TMap<ERTSResourceType, int32> FBxpPaidConstruction::GetNextTickCost() const
{
	// Same spread as a training queue item: tick N pays the difference between N and N-1 slices of the total.
	TMap<ERTSResourceType, int32> TickCost;
	const int32 TickNumber = M_PaidTicks + 1;
	for (const TPair<ERTSResourceType, int32>& EachCost : M_TotalCost)
	{
		const int32 PaidBefore = M_PaidTicks * EachCost.Value / M_TotalTicks;
		const int32 PaidAfter = TickNumber * EachCost.Value / M_TotalTicks;
		TickCost.Add(EachCost.Key, PaidAfter - PaidBefore);
	}
	return TickCost;
}
