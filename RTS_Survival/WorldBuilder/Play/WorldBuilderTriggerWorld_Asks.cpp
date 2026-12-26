// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderUnitRules.h"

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

	/** @return Whether a plane is a unit, and not one that only comes by for a strike or a delivery: nobody can select those. */
	bool GetIsUnit(const AAircraftMaster* const Plane)
	{
		const USelectionComponent* const Selection = IsValid(Plane) ? Plane->GetSelectionComponent() : nullptr;
		return IsValid(Selection) && Selection->GetCanBeSelected();
	}

	/** @param Wanted The one type of unit that a search asks for, or null. @return A unit as a search sees it. */
	FWorldBuilderFoundUnit Describe(AActor& Unit, const FVector2D& Place, const FWorldBuilderUnitEntry* const Wanted)
	{
		constexpr float WholePercent = 100.f;
		FWorldBuilderFoundUnit Found;
		Found.Position = Place;
		Found.HealthPercent = GetShareLeft(&Unit) * WholePercent;
		const ICommands* const Commands = Cast<ICommands>(&Unit);
		Found.bIsFighting = Commands && Commands->GetIsUnitInCombat();
		Found.bIsBuilding = FWorldBuilderTriggerWorld::GetIsBuilding(Unit) && not Unit.IsA<ASquadController>();
		Found.bIsVehicle = Unit.IsA<ATankMaster>() && not Found.bIsBuilding;
		if (const URTSComponent* const Info = Unit.FindComponentByClass<URTSComponent>(); IsValid(Info))
		{
			const FTrainingOption Option = Info->GetUnitTrainingOption();
			Found.Kind = WorldBuilderUnitRules::GetKind(Option);
			Found.UnitId = Wanted && Wanted->Unit.ToTrainingOption() == Option ? Wanted->Id : NAME_None;
		}
		return Found;
	}

	int32 CountSquads(const UGameUnitManager& Units, const uint8 Player, const ESquadSubtype Type)
	{
		TSet<const ASquadController*> Squads;
		for (const ASquadUnit* const Soldier : Units.GetSquadUnitsOfPlayer(Player))
		{
			const ASquadController* const Squad = IsValid(Soldier) ? Soldier->GetSquadControllerChecked() : nullptr;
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
	return MakeRules().ListPlayers(Side);
}

FWorldBuilderTriggerWorld::FSeenUnit FWorldBuilderTriggerWorld::See(AActor& Unit)
{
	const URTSComponent* const Info = Unit.FindComponentByClass<URTSComponent>();
	FSeenUnit Seen;
	Seen.Unit = WorldBuilderTriggerAsksPrivate::Describe(Unit, GetPlaceOf(Unit), nullptr);
	Seen.Option = IsValid(Info) ? Info->GetUnitTrainingOption() : FTrainingOption();
	Seen.Player = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
	return Seen;
}

FWorldBuilderTriggerWorld::FSeenUnit FWorldBuilderTriggerWorld::SeeType(const FTrainingOption& Option)
{
	const EAllUnitType Type = Option.UnitType;
	FSeenUnit Seen;
	Seen.Option = Option;
	Seen.Unit.Kind = WorldBuilderUnitRules::GetKind(Option);
	Seen.Unit.bIsVehicle = Type == EAllUnitType::UNType_Tank || Type == EAllUnitType::UNType_Harvester
		|| Type == EAllUnitType::UNType_Nomadic;
	Seen.Unit.bIsBuilding = Type == EAllUnitType::UNType_BuildingExpansion;
	return Seen;
}

bool FWorldBuilderTriggerWorld::GetFits(const FSeenUnit& Seen, const FWorldBuilderPlace& Search) const
{
	return MakeRules().GetFits(Seen, Search);
}

bool FWorldBuilderTriggerWorld::GetDoesFit(const int32 Units, const FWorldBuilderPlace& Search) const
{
	TArray<AActor*> Living = M_Mission.GetActors(Units);
	Living.RemoveAll([](AActor* const Unit) { return not RTSFunctionLibrary::RTSIsValid(Unit); });
	if (not Living.IsEmpty())
	{
		return Living.ContainsByPredicate([this, &Search](AActor* const Unit) { return GetFits(See(*Unit), Search); });
	}
	const FCause* const Cause = M_Causes.Find(Units);
	const TOptional<FSeenUnit> Seen = Cause ? Cause->Seen : M_LastSeen.FindRef(Units);
	return Seen && GetFits(*Seen, Search);
}

void FWorldBuilderTriggerWorld::AdvanceSeen()
{
	for (TPair<int32, TOptional<FSeenUnit>>& Asked : M_LastSeen)
	{
		const TArray<AActor*> Units = M_Mission.GetActors(Asked.Key);
		AActor* const* const First = Units.FindByPredicate([](AActor* const Unit) { return RTSFunctionLibrary::RTSIsValid(Unit); });
		if (First)
		{
			Asked.Value = See(**First);
		}
	}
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

TArray<FWorldBuilderFoundUnit> FWorldBuilderTriggerWorld::ListForSearch(const FWorldBuilderPlace& Search) const
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderUnitEntry* const Wanted = IsValid(Catalog) ? Catalog->FindUnit(Search.UnitId) : nullptr;
	TArray<FWorldBuilderFoundUnit> Found;
	for (AActor* const Actor : ListActorsForSearch(Search))
	{
		Found.Add(WorldBuilderTriggerAsksPrivate::Describe(*Actor, GetPlaceOf(*Actor), Wanted));
	}
	return Found;
}

TArray<int32> FWorldBuilderTriggerWorld::HoldMatching(const int32 PointKey, const FWorldBuilderPlace& Search)
{
	// Each has a round of a loop; more would only slow the match down.
	constexpr int32 MaxHeld = 200;
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	TArray<int32> Held;
	if (not Region && PointKey != INDEX_NONE)
	{
		return Held;
	}
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderUnitEntry* const Wanted = IsValid(Catalog) ? Catalog->FindUnit(Search.UnitId) : nullptr;
	for (AActor* const Actor : ListActorsForSearch(Search))
	{
		const FWorldBuilderFoundUnit Unit = WorldBuilderTriggerAsksPrivate::Describe(*Actor, GetPlaceOf(*Actor), Wanted);
		if (Held.Num() < MaxHeld && WorldBuilderPlaces::GetFits(Search, Region, Unit))
		{
			const int32 Number = --M_LastSent;
			NoteUnits(Number, {Actor}, FRTSPlayers::GetOwningPlayerOfActor(Actor) == M_Mission.GetEnemyPlayer());
			Held.Add(Number);
		}
	}
	return Held;
}

TArray<AActor*> FWorldBuilderTriggerWorld::ListActorsForSearch(const FWorldBuilderPlace& Search) const
{
	TArray<AActor*> Found;
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&M_Mission);
	if (not IsValid(Units))
	{
		return Found;
	}
	TSet<AActor*> Actors;
	for (const uint8 Player : ListPlayers(Search.Side))
	{
		for (ASquadUnit* const Soldier : Units->GetSquadUnitsOfPlayer(Player))
		{
			Actors.Add(IsValid(Soldier) ? Soldier->GetSquadControllerChecked() : nullptr);
		}
		Actors.Append(TArray<AActor*>(Units->GetPlayerTanks(Player)));
		for (AAircraftMaster* const Plane : Units->GetPlayerAircraft(Player))
		{
			Actors.Add(WorldBuilderTriggerAsksPrivate::GetIsUnit(Plane) ? Plane : nullptr);
		}
		// Only those who ask for buildings get the expansions, so that "any unit" stays what it was.
		for (ABuildingExpansion* const Expansion : Units->GetPlayerBxps(Player))
		{
			const bool bIsAsked = Search.Type == EWorldBuilderSearchType::Buildings && IsValid(Expansion)
				&& Expansion->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built;
			Actors.Add(bIsAsked ? Expansion : nullptr);
		}
	}
	for (AActor* const Actor : Actors)
	{
		if (WorldBuilderUnitRules::GetIsOnMap(Actor))
		{
			Found.Add(Actor);
		}
	}
	return Found;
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
	return FindHeldCrane(PointKey, Side) != nullptr;
}

AActor* FWorldBuilderTriggerWorld::FindHeldCrane(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const TArray<uint8> Players = ListPlayers(Side);
	for (TActorIterator<ASupplyPoint> Crane(M_Mission.GetWorld()); Region && Crane; ++Crane)
	{
		if (Players.Contains(Crane->GetOwningPlayer()) && Region->GetContains(FVector2D(Crane->GetActorLocation())))
		{
			return *Crane;
		}
	}
	return nullptr;
}

bool FWorldBuilderTriggerWorld::GetHasSquadInBuilding(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	return FindSquadInBuilding(PointKey, Side).Key != nullptr;
}

bool FWorldBuilderTriggerWorld::GetIsBuilding(const AActor& Holder)
{
	const ANomadicVehicle* const Base = Cast<ANomadicVehicle>(&Holder);
	return IsValid(Base) ? not Base->GetIsInTruckMode() : not Holder.IsA<APawn>();
}

TPair<AActor*, AActor*> FWorldBuilderTriggerWorld::FindSquadInBuilding(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&M_Mission);
	if (not Region || not IsValid(Units))
	{
		return {nullptr, nullptr};
	}
	const auto GetIsInside = [Region](ASquadUnit* const Soldier)
	{
		// Somebody inside is attached to what holds them.
		const AActor* const Holder = RTSFunctionLibrary::RTSIsValid(Soldier) ? Soldier->GetAttachParentActor() : nullptr;
		return IsValid(Holder) && GetIsBuilding(*Holder) && Region->GetContains(FVector2D(Holder->GetActorLocation()))
			&& Soldier->GetIsSquadInsideCargo();
	};
	for (const uint8 Player : ListPlayers(Side))
	{
		const auto Soldiers = Units->GetSquadUnitsOfPlayer(Player);
		if (const auto* const Inside = Soldiers.FindByPredicate(GetIsInside))
		{
			ASquadUnit* const Soldier = *Inside;
			return {Soldier->GetAttachParentActor(), Soldier->GetSquadControllerChecked()};
		}
	}
	return {nullptr, nullptr};
}
