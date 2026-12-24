// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderMissionSubsystem.h"

// What events and conditions ask about the units of a side, and about the health and the fights of one target.

namespace WorldBuilderTriggerAsksPrivate
{
	/** @return What is left of a unit or building, from 0 to 1. */
	float GetShareLeft(AActor* const Actor)
	{
		constexpr float Whole = 1.f;
		if (not RTSFunctionLibrary::RTSIsValid(Actor))
		{
			return 0.f;
		}
		const ASquadController* const Squad = Cast<ASquadController>(Actor);
		const UHealthComponent* const Health = Actor->FindComponentByClass<UHealthComponent>();
		// The soldiers of a squad load after it, and until then it has no health.
		const bool bIsLoading = IsValid(Squad) && not Squad->GetIsSquadFullyLoaded();
		if (bIsLoading || not IsValid(Health) || Health->GetMaxHealth() <= 0.f)
		{
			return Whole;
		}
		return FMath::Clamp(Health->GetHealthPercentage(), 0.f, Whole);
	}

	/** @return Whether what holds a squad is no vehicle. A base building is one that has unfolded. */
	bool GetIsBuilding(const AActor& Holder)
	{
		const ANomadicVehicle* const Base = Cast<ANomadicVehicle>(&Holder);
		return IsValid(Base) ? not Base->GetIsInTruckMode() : not Holder.IsA<APawn>();
	}

	int32 CountSquads(const UGameUnitManager& Units, const uint8 Player, const ESquadSubtype Type)
	{
		TSet<const ASquadController*> Squads;
		for (const ASquadUnit* const Soldier : Units.GetSquadUnitsOfPlayer(Player))
		{
			const ASquadController* const Squad = Soldier->GetSquadControllerChecked();
			const URTSComponent* const Info = IsValid(Squad) ? Squad->GetRTSComponent() : nullptr;
			if (IsValid(Info) && Info->GetSubtypeAsSquadSubtype() == Type)
			{
				Squads.Add(Squad);
			}
		}
		return Squads.Num();
	}
}

TArray<uint8> FWorldBuilderTriggerWorld::ListPlayers(const EWorldBuilderTriggerSide Side) const
{
	return Side == EWorldBuilderTriggerSide::Enemy ? TArray<uint8>{static_cast<uint8>(M_Mission.GetEnemyPlayer())} : ListPeople(Side);
}

int32 FWorldBuilderTriggerWorld::CountUnitsOf(const EWorldBuilderTriggerSide Side) const
{
	int32 Count = 0;
	for (const uint8 Player : ListPlayers(Side))
	{
		Count += M_Mission.CountUnitsOf(Player);
	}
	return Count;
}

int32 FWorldBuilderTriggerWorld::CountUnitsOfKind(const EWorldBuilderTriggerSide Side, const FName UnitId) const
{
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&M_Mission);
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderUnitEntry* const Entry = IsValid(Catalog) ? Catalog->FindUnit(UnitId) : nullptr;
	if (not Entry || not IsValid(Units))
	{
		return 0;
	}
	int32 Count = 0;
	for (const uint8 Player : ListPlayers(Side))
	{
		Count += Entry->Unit.Kind == EEnemyPlacementUnitKind::Squad
			         ? WorldBuilderTriggerAsksPrivate::CountSquads(*Units, Player, Entry->Unit.SquadSubtype)
			         : Units->GetPlayerTankCountOfTypes(Player, {Entry->Unit.VehicleSubtype});
	}
	return Count;
}

float FWorldBuilderTriggerWorld::GetPercentLeft(const int32 Key) const
{
	constexpr float WholePercent = 100.f;
	// Of a force that comes again and again only the latest arrival counts; its dead stay in this list.
	const TArray<AActor*> Units = ListArrived(Key);
	if (Units.IsEmpty())
	{
		return M_Mission.GetIsLost(Key) ? 0.f : WholePercent;
	}
	float Left = 0.f;
	for (AActor* const Unit : Units)
	{
		Left += WorldBuilderTriggerAsksPrivate::GetShareLeft(Unit);
	}
	return WholePercent * Left / Units.Num();
}

bool FWorldBuilderTriggerWorld::GetIsFighting(const int32 Key) const
{
	return M_Mission.GetActors(Key).ContainsByPredicate([](AActor* const Actor)
	{
		const ICommands* const Commands = Cast<ICommands>(Actor);
		return Commands && RTSFunctionLibrary::RTSIsValid(Actor) && Commands->GetIsUnitInCombat();
	});
}

bool FWorldBuilderTriggerWorld::GetHoldsCrane(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const TArray<uint8> Players = ListPlayers(Side);
	for (TActorIterator<ASupplyPoint> Crane(M_Mission.GetWorld()); Region && Crane; ++Crane)
	{
		if (Players.Contains(Crane->GetOwningPlayer()) && Region->GetContains(FVector2D(Crane->GetActorLocation())))
		{
			return true;
		}
	}
	return false;
}

bool FWorldBuilderTriggerWorld::GetHasSquadInBuilding(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&M_Mission);
	if (not Region || not IsValid(Units))
	{
		return false;
	}
	const auto GetIsInside = [Region](ASquadUnit* const Soldier)
	{
		// Somebody inside is attached to what holds them.
		const AActor* const Holder = RTSFunctionLibrary::RTSIsValid(Soldier) ? Soldier->GetAttachParentActor() : nullptr;
		return IsValid(Holder) && WorldBuilderTriggerAsksPrivate::GetIsBuilding(*Holder) && Region->GetContains(FVector2D(Holder->GetActorLocation()))
			&& Soldier->GetIsSquadInsideCargo();
	};
	for (const uint8 Player : ListPlayers(Side))
	{
		if (Units->GetSquadUnitsOfPlayer(Player).ContainsByPredicate(GetIsInside))
		{
			return true;
		}
	}
	return false;
}
