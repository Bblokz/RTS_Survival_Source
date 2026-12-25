// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/EnemyAirWarnings/EnemyAirWarningSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Missions/NomadicAirDelivery/NomadicAirDeliverySubsystem.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderStrikeAbilities.h"
#include "WorldBuilderUnitRules.h"

// What triggers let come from the air, all of it with what the game has for commanders and missions.

namespace WorldBuilderAirPrivate
{
	// How far vehicles and trucks come down from the middle of a building, as in the missions of the game.
	constexpr float UnitClearanceCm = 800.f;
	constexpr float BuildingClearanceCm = 1800.f;
	// A field has 14 mines, and those that nobody drives over stay.
	constexpr int32 MostMines = 200;
	// Longer than a plane needs over the largest map.
	constexpr double MostFlightSeconds = 120.0;

	bool GetHasTooManyMines(const UWorld& World)
	{
		int32 Mines = 0;
		for (TActorIterator<AFieldMine> Mine(&World); Mine; ++Mine)
		{
			++Mines;
		}
		return Mines >= MostMines;
	}

	/** The one strike that no commander has. It warns the players by itself. */
	void FireFreezeStrike(const UObject& WorldContext, const int32 Player, const FVector& Ground)
	{
		UFreezeStrikeSubsystem* const Strikes = UFreezeStrikeSubsystem::Get(&WorldContext);
		FFreezeStrikeOrder Order;
		Order.FiringPlayer = Player;
		if (not IsValid(Strikes) || not Strikes->FireStrikeAt(Ground, Order))
		{
			RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not call the freeze strike."));
		}
	}

	FPlayerAirDropPayload MakePayload(const FEnemyPlacementUnit& Unit, const int32 Count, const uint8 Player)
	{
		FPlayerAirDropPayload Payload;
		Payload.OwningPlayer = Player;
		Payload.BuildingClearanceRadius = UnitClearanceCm;
		if (Unit.Kind == EEnemyPlacementUnitKind::Squad)
		{
			Payload.Squads.Init(Unit.SquadSubtype, Count);
			// A crew cannot jump with its gun.
			Payload.bParachuteSquads = WorldBuilderUnitRules::GetKind(Unit.ToTrainingOption()) == EWorldBuilderUnitKind::Infantry;
			return Payload;
		}
		Payload.Vehicles.Init(Unit.VehicleSubtype, Count);
		return Payload;
	}
}

int32 FWorldBuilderTriggerWorld::BringByAir(const FWorldBuilderStatement& Statement)
{
	const TOptional<FVector2D> Place = FindPlace(Statement.PointKey);
	if (not Place)
	{
		return INDEX_NONE;
	}
	const FVector Ground = M_Mission.GetStandingPlace(Place.GetValue());
	const int32 Number = --M_LastSent;
	bool bIsComing = false;
	for (const uint8 Player : ListPeople(Statement.Side))
	{
		bIsComing |= Statement.Kind == EWorldBuilderStatementKind::FlyInUnits
			             ? FlyInUnits(Statement, Player, Ground, Number)
			             : DeliverBuilding(Statement.Building, Player, Ground, Number);
	}
	if (not bIsComing)
	{
		return INDEX_NONE;
	}
	FWorldBuilderSentUnits& Sent = M_SentUnits.Add(Number);
	Sent.Key = Number;
	Sent.bIsEnemy = false;
	Sent.GiveUpSeconds = M_Mission.GetWorld()->GetTimeSeconds() + WorldBuilderAirPrivate::MostFlightSeconds;
	return Number;
}

void FWorldBuilderTriggerWorld::CallStrike(const FWorldBuilderStatement& Statement, const FVector& Ground)
{
	using namespace WorldBuilderAirPrivate;
	const bool bIsEnemy = Statement.Side == EWorldBuilderTriggerSide::Enemy;
	const TArray<uint8> Players = ListPlayers(Statement.Side);
	if (Players.IsEmpty())
	{
		// For a second player who is not in this match.
		return;
	}
	// One strike, also when it is for both people.
	const int32 Player = Players[0];
	if (Statement.Strike == EWorldBuilderStrike::FreezeStrike)
	{
		FireFreezeStrike(M_Mission, Player, Ground);
		return;
	}
	const bool bIsFull = (Statement.Strike == EWorldBuilderStrike::Paratroopers && M_Mission.GetRoomFor(Player) <= 0)
		|| (Statement.Strike == EWorldBuilderStrike::Minefield && GetHasTooManyMines(*M_Mission.GetWorld()));
	if (bIsFull)
	{
		Report(TEXT("calls no strike: too many units or mines"));
		return;
	}
	const bool bIsSoviet = bIsEnemy && not WorldBuilderEnemyFactions::GetIsGerman(M_Mission.M_Document->Mission.EnemyAI.Faction);
	const EGlobalAbility Type = WorldBuilderStrikeAbilities::Get(Statement.Strike, bIsSoviet);
	if (Type == EGlobalAbility::GA_None)
	{
		Report(TEXT("this side does not have the strike"));
		return;
	}
	AEnemyController* const Enemy = bIsEnemy ? FRTS_Statics::GetEnemyControllerForPlayer(&M_Mission, Player) : nullptr;
	UGlobalAbilitiesManager* const Manager = bIsEnemy
		? (IsValid(Enemy) ? Enemy->GetGlobalAbilitiesManager() : nullptr) : GlobalAirDelivery::Manager(&M_Mission, Player);
	UGlobalAbility* const Strike = IsValid(Manager) ? WorldBuilderStrikeAbilities::Copy(Type) : nullptr;
	if (not IsValid(Strike))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not call its strike."));
		return;
	}
	// First, because one that cannot fly ends at once.
	M_Mission.HoldStrike(*Strike);
	ACPPController* const Caller = bIsEnemy ? nullptr : Cast<ACPPController>(Manager->GetOwner());
	Strike->InitGlobalAbility(bIsEnemy ? Player : GlobalAirDelivery::Recipient(Player, FRTSPlayers::HasMatchRoles()), Manager, Caller);
	Strike->ExecuteAbilityAtLocation(Ground);
	UEnemyAirWarningSubsystem* const Warnings = bIsEnemy ? UEnemyAirWarningSubsystem::Get(&M_Mission) : nullptr;
	if (IsValid(Warnings))
	{
		// The announcer only knows the Soviet ones; the warnings do not say whose aircraft they are.
		constexpr bool bIsSovietStrike = true;
		(void)Warnings->OnEnemyAbilityExecuted(WorldBuilderStrikeAbilities::Get(Statement.Strike, bIsSovietStrike));
	}
}

bool FWorldBuilderTriggerWorld::FlyInUnits(const FWorldBuilderStatement& Statement, const uint8 Player, const FVector& Ground,
                                           const int32 Number)
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderUnitEntry* const Unit = IsValid(Catalog) ? Catalog->FindUnit(Statement.UnitId) : nullptr;
	UPlayerAirDropSubsystem* const Planes = UPlayerAirDropSubsystem::Get(&M_Mission);
	const int32 Count = FMath::Min(Statement.Number, M_Mission.GetRoomFor(Player));
	if (not Unit || not IsValid(Planes))
	{
		return false;
	}
	if (Count <= 0)
	{
		Report(FString::Printf(TEXT("flies in no units: player %d has too many"), Player));
		return false;
	}
	// They count for the unit limit from now on.
	const int32 SpawnId = M_Mission.AddPendingSpawn(Number, Player, Count);
	const auto Finish = [WeakMission = TWeakObjectPtr<UWorldBuilderMissionSubsystem>(&M_Mission), SpawnId]
	{
		if (WeakMission.IsValid())
		{
			WeakMission->FinishPendingSpawn(SpawnId, {});
		}
	};
	const auto NoteLanded = [WeakMission = TWeakObjectPtr<UWorldBuilderMissionSubsystem>(&M_Mission), SpawnId](AActor* const Landed)
	{
		if (WeakMission.IsValid())
		{
			WeakMission->NoteUnitLanded(SpawnId, Landed);
		}
	};
	const bool bIsComing = Planes->DeliverPlayerUnitsByAirThen(
		Ground, WorldBuilderAirPrivate::MakePayload(Unit->Unit, Count, Player), Finish, NoteLanded);
	if (not bIsComing)
	{
		Finish();
	}
	return bIsComing;
}

bool FWorldBuilderTriggerWorld::DeliverBuilding(const EWorldBuilderBuilding Building, const uint8 Player, const FVector& Ground,
                                                const int32 Number)
{
	using namespace WorldBuilderAirPrivate;
	UNomadicAirDeliverySubsystem* const Planes = M_Mission.GetWorld()->GetSubsystem<UNomadicAirDeliverySubsystem>();
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&M_Mission);
	const ENomadicSubtype Type = WorldBuilderUnitRules::GetGameBuilding(Building);
	const FTrainingOption Truck(EAllUnitType::UNType_Nomadic, static_cast<uint8>(Type));
	if (not IsValid(Planes) || not IsValid(Spawner) || not Spawner->GetHasClassForTrainingOption(Truck))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not deliver its building."));
		return false;
	}
	const auto GetIsFree = [this](const FVector& Spot)
	{
		return not M_ComingBuildings->ContainsByPredicate([&Spot](const FVector2D& Taken)
		{
			return FVector2D::Distance(Taken, FVector2D(Spot)) < BuildingClearanceCm;
		});
	};
	FNomadicAirDeliveryOrder Order;
	Order.NomadicSubtype = Type;
	Order.OwningPlayer = GlobalAirDelivery::Recipient(Player, FRTSPlayers::HasMatchRoles());
	// Without a free place nearby it comes down where the map wants it.
	(void)FBuildingFreeDropSpots::FindBuildingFreeSpot(&M_Mission, Ground, BuildingClearanceCm, GetIsFree, Order.BuildLocation);
	const FVector2D Spot(Order.BuildLocation);
	M_ComingBuildings->Add(Spot);
	// A building does not count for the unit limit.
	constexpr int32 NoUnits = 0;
	const int32 SpawnId = M_Mission.AddPendingSpawn(Number, Player, NoUnits);
	const auto HandleLanded = [WeakSpots = TWeakPtr<TArray<FVector2D>>(M_ComingBuildings), Spot, SpawnId,
			WeakMission = TWeakObjectPtr<UWorldBuilderMissionSubsystem>(&M_Mission)](ANomadicVehicle* const Truck)
	{
		if (WeakMission.IsValid())
		{
			WeakMission->NoteUnitLanded(SpawnId, Truck);
			WeakMission->FinishPendingSpawn(SpawnId, {});
		}
		if (const TSharedPtr<TArray<FVector2D>> Spots = WeakSpots.Pin())
		{
			(void)Spots->RemoveSingle(Spot);
		}
	};
	const bool bIsComing = Planes->StartDelivery(Order, FOnNomadicAirDeliveryLanded::CreateLambda(HandleLanded)) != INDEX_NONE;
	if (not bIsComing)
	{
		HandleLanded(nullptr);
	}
	return bIsComing;
}
