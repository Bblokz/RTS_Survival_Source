// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCartRules.h"

namespace ShieldRailCartRulesPrivate
{
	// The last cut of a saw often leaves a hold a little short.
	constexpr double FullShare = 0.95;
	// No trip for a handful, unless that is all there is.
	constexpr int32 SmallestDelivery = 100;

	bool GetIsWorthTrip(const int32 Amount, const int32 Room)
	{
		return Amount > 0 && Room >= FMath::Min(Amount, SmallestDelivery);
	}
}

int32 FShieldRailCartCargo::GetLoadSize(const ERTSResourceType Resource) const
{
	switch (Resource)
	{
	case ERTSResourceType::Resource_Radixite:
		return RadixiteLoad;
	case ERTSResourceType::Resource_Metal:
		return MetalLoad;
	default:
		return 0;
	}
}

int32 FShieldRailCartCargo::GetAmount(const ERTSResourceType Resource) const
{
	int32 Amount = 0;
	for (const FShieldRailCartLoad& Bin : Bins)
	{
		Amount += Bin.Resource == Resource ? Bin.Amount : 0;
	}
	return Amount;
}

int32 FShieldRailCartCargo::GetRoom(const ERTSResourceType Resource) const
{
	int32 Room = 0;
	for (const FShieldRailCartLoad& Bin : Bins)
	{
		if (Bin.GetIsEmpty() || Bin.Resource == Resource)
		{
			Room += FMath::Max(0, GetLoadSize(Resource) - Bin.Amount);
		}
	}
	return Room;
}

bool FShieldRailCartCargo::GetIsEmpty() const
{
	return Bins[0].GetIsEmpty() && Bins[1].GetIsEmpty();
}

bool FShieldRailCartCargo::GetIsFull() const
{
	for (const FShieldRailCartLoad& Bin : Bins)
	{
		if (Bin.GetIsEmpty() || Bin.Amount < GetLoadSize(Bin.Resource) * ShieldRailCartRulesPrivate::FullShare)
		{
			return false;
		}
	}
	return true;
}

int32 FShieldRailCartCargo::FindBinFor(const ERTSResourceType Resource) const
{
	// A bin that has some of it comes first, so that a small load does not take the room of the other resource.
	for (int32 Index = 0; Index < BinCount; ++Index)
	{
		if (not Bins[Index].GetIsEmpty() && Bins[Index].Resource == Resource && Bins[Index].Amount < GetLoadSize(Resource))
		{
			return Index;
		}
	}
	for (int32 Index = 0; Index < BinCount; ++Index)
	{
		if (Bins[Index].GetIsEmpty() && GetLoadSize(Resource) > 0)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

int32 FShieldRailCartCargo::Add(const ERTSResourceType Resource, const int32 Amount)
{
	int32 Left = FMath::Max(0, Amount);
	while (Left > 0)
	{
		const int32 Index = FindBinFor(Resource);
		if (Index == INDEX_NONE)
		{
			break;
		}
		FShieldRailCartLoad& Bin = Bins[Index];
		const int32 Added = FMath::Min(Left, GetLoadSize(Resource) - Bin.Amount);
		Bin.Resource = Resource;
		Bin.Amount += Added;
		Left -= Added;
	}
	return Left;
}

int32 FShieldRailCartCargo::Take(const int32 BinIndex, const int32 LargestAmount)
{
	if (BinIndex < 0 || BinIndex >= BinCount)
	{
		return 0;
	}
	FShieldRailCartLoad& Bin = Bins[BinIndex];
	const int32 Taken = FMath::Clamp(LargestAmount, 0, FMath::Max(0, Bin.Amount));
	Bin.Amount -= Taken;
	if (Bin.GetIsEmpty())
	{
		Bin = FShieldRailCartLoad();
	}
	return Taken;
}

bool ShieldRailCartRules::GetIsReadyToLeave(const FShieldRailCartView& View)
{
	if (View.Cargo == nullptr || View.Cargo->GetIsEmpty() || View.bIsHarvesterAtCart)
	{
		return false;
	}
	return View.Cargo->GetIsFull() || (not View.bIsHarvesterComing && View.SecondsSinceLastLoad >= View.LongestWait);
}

EShieldRailCartGoal ShieldRailCartRules::FindGoalOfLoad(const FShieldRailCartView& View)
{
	using ShieldRailCartRulesPrivate::GetIsWorthTrip;
	if (View.Cargo == nullptr)
	{
		return EShieldRailCartGoal::Stop;
	}
	const int32 Radixite = View.Cargo->GetAmount(ERTSResourceType::Resource_Radixite);
	const int32 Metal = View.Cargo->GetAmount(ERTSResourceType::Resource_Metal);
	if (GetIsWorthTrip(Radixite, View.CraneYardRoom))
	{
		return EShieldRailCartGoal::CraneYard;
	}
	const bool bFitsAtHQ = GetIsWorthTrip(Radixite, View.HeadquartersRadixiteRoom) ||
		GetIsWorthTrip(Metal, View.HeadquartersMetalRoom);
	return bFitsAtHQ ? EShieldRailCartGoal::Headquarters : EShieldRailCartGoal::Stop;
}
