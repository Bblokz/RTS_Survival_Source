// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "EngineUtils.h"
#include "RTS_Survival/Environment/BuriedVehicle/BuriedVehicleSite.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "WorldBuilderMissionSubsystem.h"

// Resource fields, energy and buried vehicles. The actors of the first and last are found once, at the start.

void FWorldBuilderTriggerWorld::RememberSupplies()
{
	using EKind = EWorldBuilderStatementKind;
	bool bAsksForVehicles = false;
	for (FWorldBuilderTrigger Trigger : M_Mission.M_Document->Mission.Triggers)
	{
		Trigger.ForEachStatement([&](const FWorldBuilderStatement& Statement)
		{
			const bool bAsksForResources = Statement.Kind == EKind::ResourcesUsedUp || Statement.Kind == EKind::ResourcesRunLow
				|| Statement.Kind == EKind::ResourcesAreUsedUp || Statement.Kind == EKind::ResourcesAreLow;
			bAsksForVehicles |= Statement.Kind == EKind::VehicleDugOut;
			if (bAsksForResources && not M_Stocks.Contains(Statement.PointKey))
			{
				RememberResources(Statement.PointKey);
			}
		});
	}
	for (TActorIterator<ABuriedVehicleSite> Site(M_Mission.GetWorld()); bAsksForVehicles && Site; ++Site)
	{
		FBuriedVehicle& Buried = M_BuriedVehicles.AddDefaulted_GetRef();
		Buried.Site = *Site;
		Buried.Place = FVector2D(Site->GetActorLocation());
	}
}

void FWorldBuilderTriggerWorld::RememberResources(const int32 PointKey)
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	FResourceStock& Stock = M_Stocks.Add(PointKey);
	for (TActorIterator<ACPPResourceMaster> Field(M_Mission.GetWorld()); Region && Field; ++Field)
	{
		UResourceComponent* const Resource = Field->GetResourceComponent();
		if (IsValid(Resource) && Region->GetContains(FVector2D(Field->GetActorLocation())))
		{
			Stock.Fields.Add(Resource);
			Stock.AtStart += FMath::Max(Resource->GetTotalAmount(), 0);
		}
	}
	Report(FString::Printf(TEXT("region %d has %d resource fields with %lld in them"), PointKey, Stock.Fields.Num(), Stock.AtStart));
}

float FWorldBuilderTriggerWorld::GetResourcesLeft(const int32 PointKey) const
{
	constexpr float WholePercent = 100.f;
	const FResourceStock* const Stock = M_Stocks.Find(PointKey);
	if (not Stock || Stock->AtStart <= 0)
	{
		return WholePercent;
	}
	int64 Left = 0;
	for (const TWeakObjectPtr<UResourceComponent>& Field : Stock->Fields)
	{
		// One that is gone is empty.
		Left += Field.IsValid() ? FMath::Max(Field->GetTotalAmount(), 0) : 0;
	}
	return static_cast<float>(static_cast<double>(WholePercent) * Left / Stock->AtStart);
}

bool FWorldBuilderTriggerWorld::GetIsShortOfEnergy(const EWorldBuilderTriggerSide Side) const
{
	return ListPeople(Side).ContainsByPredicate([this](const uint8 Player)
	{
		return WorldBuilderTriggerEffects::GetIsShortOfEnergy(M_Mission, Player);
	});
}

void FWorldBuilderTriggerWorld::AdvanceBuriedVehicles()
{
	constexpr uint8 Nobody = 0;
	for (int32 Index = 0; Index < M_BuriedVehicles.Num(); ++Index)
	{
		FBuriedVehicle Buried = M_BuriedVehicles[Index];
		AActor* const Vehicle = Buried.Player == Nobody && Buried.Site.IsValid() ? Buried.Site->GetRecoveredVehicle() : nullptr;
		if (not IsValid(Vehicle))
		{
			continue;
		}
		Buried.Player = static_cast<uint8>(FMath::Max(FRTSPlayers::GetOwningPlayerOfActor(Vehicle), 0));
		Buried.Vehicle = Vehicle;
		if (Buried.Player == Nobody)
		{
			// Its owner comes with the vehicle; look again.
			continue;
		}
		Report(FString::Printf(TEXT("player %d has dug out a vehicle"), Buried.Player));
		// Behind those that came before it, in front of what still lies in the ground.
		M_BuriedVehicles.RemoveAt(Index);
		const int32 First = M_BuriedVehicles.IndexOfByPredicate([](const FBuriedVehicle& Each) { return Each.Player == Nobody; });
		M_BuriedVehicles.Insert(Buried, First == INDEX_NONE ? M_BuriedVehicles.Num() : First);
	}
}

int32 FWorldBuilderTriggerWorld::CountDugOut(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const TArray<uint8> Players = ListPlayers(Side);
	int32 Count = 0;
	for (const FBuriedVehicle& Buried : M_BuriedVehicles)
	{
		Count += Region && Players.Contains(Buried.Player) && Region->GetContains(Buried.Place) ? 1 : 0;
	}
	return Count;
}

AActor* FWorldBuilderTriggerWorld::FindDugOut(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const TArray<uint8> Players = ListPlayers(Side);
	AActor* Latest = nullptr;
	for (const FBuriedVehicle& Buried : M_BuriedVehicles)
	{
		const bool bCounts = Region && Players.Contains(Buried.Player) && Region->GetContains(Buried.Place);
		Latest = bCounts ? Buried.Vehicle.Get() : Latest;
	}
	return Latest;
}
