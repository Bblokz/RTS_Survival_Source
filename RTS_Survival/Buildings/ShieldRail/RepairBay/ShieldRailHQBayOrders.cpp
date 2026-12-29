// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHQBayOrders.h"

#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBay.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

IShieldRailHQBay* FShieldRailHQBayOrders::FindBay(const AActor* Building)
{
	if (not IsValid(Building) || FRTSNetRole::GetIsConnectedClient(*Building))
	{
		return nullptr;
	}
	return Cast<IShieldRailHQBay>(Building->FindComponentByInterface(UShieldRailHQBay::StaticClass()));
}

bool FShieldRailHQBayOrders::GetWouldTake(const AActor* Building, const AActor* Unit)
{
	const IShieldRailHQBay* Bay = FindBay(Building);
	return Bay != nullptr && IsValid(Unit) && Bay->GetCanServe(*Unit);
}

TArray<AActor*> FShieldRailHQBayOrders::SendUnits(
	const AActor* Building, const TArray<AActor*>& Units, FText& OutRefusal)
{
	TArray<AActor*> Sent;
	OutRefusal = FText::GetEmpty();
	IShieldRailHQBay* Bay = FindBay(Building);
	if (Bay == nullptr)
	{
		return Sent;
	}
	for (AActor* Unit : Units)
	{
		if (not IsValid(Unit))
		{
			continue;
		}
		if (Bay->GetCanServe(*Unit) && Bay->OrderInto(*Unit))
		{
			Sent.Add(Unit);
			continue;
		}
		OutRefusal = OutRefusal.IsEmpty() ? Bay->GetRefusal(*Unit) : OutRefusal;
	}
	return Sent;
}
