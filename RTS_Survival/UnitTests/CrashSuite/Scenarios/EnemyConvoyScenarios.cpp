// Copyright (C) Bas Blokzijl - All rights reserved.

// Convoys: the column itself, the placed route with its battle tracker and behaviours, surrendering trucks and the
// convoy pressure director. Convoy, route and director actors have no health, so only destroy kills of them act.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Enemy/Convoy/Convoy.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyDefinition.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRouteActor/EnemyConvoyRoute.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/Enemy/ConvoyPressure/ConvoyPressureDirector.h"
#include "RTS_Survival/Enemy/ConvoyPressure/DormantDefence/DormantDefenceSlot.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Enemy/ItemSites/EnemyConvoyBattleTracker.h"
#include "RTS_Survival/Enemy/ItemSites/EnemyItemSiteTypes.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "UObject/StrongObjectPtr.h"

namespace RTSCrashSuite::Placement::Convoy
{
	const TCHAR* const DefinitionPath = TEXT("/Game/RTS_Survival/Blueprints/Convoy/DA_Convoy_Fuel.DA_Convoy_Fuel");
	const TCHAR* const PlayerTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const EnemyTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const PlayerSquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const SurrenderTruckPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/Convoys/BP_Ore_CargoTruck.BP_Ore_CargoTruck_C");

	constexpr float SettleSeconds = 1.f;
	constexpr float AftermathSeconds = 3.f;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr int32 TruckCount = 2;
	constexpr int32 GuardTier = 1;
	constexpr float RouteLength = 7000.f;
	constexpr float ResampleSpacing = 500.f;
	constexpr float FormingSeconds = 1.f;
	constexpr float WreckWaitSeconds = 1.f;
	constexpr float CacheSpawnDelaySeconds = 0.5f;
	constexpr float CalmSeconds = 2.f;
	constexpr float GuardCargoSeconds = 4.f;
	constexpr float SpawnTimeoutSeconds = 25.f;
	constexpr float CombatTimeoutSeconds = 15.f;
	constexpr float DismountDistance = 4000.f;
	constexpr float DismountRadius = 600.f;
	// A tight column: with the definition's spacing three trucks start within the exit radius of this short route
	// and count as escaped the moment they formed.
	constexpr float TruckGap = 900.f;
	constexpr float LeadDistance = 1000.f;
	constexpr float RearDistance = 800.f;
	constexpr float StationRowSpacing = 600.f;
	constexpr float ExitRadius = 600.f;
	constexpr float ForkDistance = 5000.f;
	constexpr int32 WaveSupply = 500;
	constexpr float BranchLength = 3000.f;
	constexpr float DismountHaltSeconds = 3.f;
	constexpr float ScuttleSeconds = 3.f;
	constexpr float SurrenderStandSeconds = 1.f;
	constexpr float RetrySeconds = 1.f;
	constexpr float AttackerAhead = 3000.f;
	constexpr float SideOffset = 1500.f;
	constexpr float LethalDamage = 1000000.f;

	struct FConvoyState
	{
		TStrongObjectPtr<UConvoyDefinition> Definition;
		TWeakObjectPtr<AConvoy> Convoy;
		TWeakObjectPtr<AEnemyConvoyRoute> Route;
		TWeakObjectPtr<AActor> TrackerOwner;
		TWeakObjectPtr<UEnemyConvoyBattleTracker> Tracker;
		TWeakObjectPtr<AConvoyPressureDirector> Director;
		TArray<TWeakObjectPtr<AActor>> Extras;
		TArray<TWeakObjectPtr<AActor>> PlacementActors;
		int32 OriginalWaveSupply = 0;
		bool bHasRaisedSupply = false;
	};

	template <typename TValue>
	TValue* FindPropertyValue(UObject& Object, const TCHAR* PropertyName)
	{
		const FProperty* Property = Object.GetClass()->FindPropertyByName(PropertyName);
		return Property != nullptr and Property->GetSize() == sizeof(TValue)
			       ? Property->ContainerPtrToValuePtr<TValue>(&Object) : nullptr;
	}

	template <typename TValue>
	void SetProperty(FScenario& Scenario, UObject& Object, const TCHAR* PropertyName, const TValue& Value)
	{
		TValue* Target = FindPropertyValue<TValue>(Object, PropertyName);
		if (Scenario.Check(Target != nullptr, FString::Printf(TEXT("property_exists:%s"), PropertyName)))
		{
			*Target = Value;
		}
	}

	bool MakeDefinition(FScenario& Scenario, FConvoyState& State)
	{
		UConvoyDefinition* Source = LoadObject<UConvoyDefinition>(nullptr, DefinitionPath);
		if (not Scenario.Check(IsValid(Source), TEXT("definition_loads")))
		{
			return false;
		}
		UConvoyDefinition* Definition = DuplicateObject<UConvoyDefinition>(Source, GetTransientPackage());
		Definition->Speed.FormingSeconds = FormingSeconds;
		Definition->Speed.ExitRadius = ExitRadius;
		Definition->Spacing.TruckGap = TruckGap;
		Definition->Spacing.LeadDistance = LeadDistance;
		Definition->Spacing.RearDistance = RearDistance;
		Definition->Spacing.StationRowSpacing = StationRowSpacing;
		Definition->Cargo.WreckWaitSeconds = WreckWaitSeconds;
		Definition->Cargo.CacheSpawnDelaySeconds = CacheSpawnDelaySeconds;
		Definition->Combat.CalmSecondsToResume = CalmSeconds;
		Definition->Combat.GuardCargoSeconds = GuardCargoSeconds;
		State.Definition.Reset(Definition);
		return true;
	}

	void StartColumn(FScenario& Scenario, FConvoyState& State)
	{
		if (not MakeDefinition(Scenario, State))
		{
			return;
		}
		bool bReachedEnd = false;
		const TArray<FVector> Points = {
			Scenario.GetGround(FVector::ZeroVector), Scenario.GetGround(FVector(RouteLength, 0.f, 0.f))
		};
		const FConvoyRoute Route = UConvoyRouteLibrary::BuildNavigableRoute(
			&Scenario.GetWorld(), Points, ResampleSpacing, TEXT("CrashSuite_Column"), bReachedEnd);
		FConvoyStartParams Params;
		Params.OwningPlayer = EnemyPlayer;
		Params.GuardTierIndex = GuardTier;
		Params.TruckCountOverride = TruckCount;
		State.Convoy = AConvoy::StartConvoy(&Scenario.GetWorld(), State.Definition.Get(), Route, Params);
		if (Scenario.Check(State.Convoy.IsValid(), TEXT("convoy_starts")))
		{
			Scenario.Track(State.Convoy.Get());
		}
	}

	// The column of this state, started directly or by its route.
	AConvoy* GetConvoy(const FConvoyState& State)
	{
		if (State.Convoy.IsValid())
		{
			return State.Convoy.Get();
		}
		if (not State.Route.IsValid())
		{
			return nullptr;
		}
		const TArray<AConvoy*> Active = State.Route->GetActiveConvoys();
		return Active.IsEmpty() ? nullptr : Active[0];
	}

	TArray<AActor*> GetMembers(const FConvoyState& State, const bool bTrucks)
	{
		TArray<AActor*> Units;
		const AConvoy* Convoy = GetConvoy(State);
		if (not IsValid(Convoy))
		{
			return Units;
		}
		TArray<FConvoyMemberSnapshot> Snapshots;
		Convoy->GetMemberSnapshots(Snapshots);
		for (const FConvoyMemberSnapshot& Snapshot : Snapshots)
		{
			const bool bIsTruck = Snapshot.Role == EConvoyUnitRole::Truck;
			if (bIsTruck == bTrucks and Snapshot.Actor.IsValid())
			{
				Units.Add(Snapshot.Actor.Get());
			}
		}
		return Units;
	}

	TArray<AActor*> GetCaches(const FConvoyState& State)
	{
		TArray<AActor*> Caches;
		const AConvoy* Convoy = State.Convoy.Get();
		if (not IsValid(Convoy))
		{
			return Caches;
		}
		for (const FConvoyCargoCache& Cache : Convoy->GetCargoCaches())
		{
			if (Cache.Cache.IsValid())
			{
				Caches.Add(Cache.Cache.Get());
			}
		}
		return Caches;
	}

	TArray<AActor*> GetAlive(const TArray<TWeakObjectPtr<AActor>>& Actors)
	{
		TArray<AActor*> Alive;
		for (const TWeakObjectPtr<AActor>& Actor : Actors)
		{
			if (Actor.IsValid())
			{
				Alive.Add(Actor.Get());
			}
		}
		return Alive;
	}

	bool GetHasConvoyState(const FConvoyState& State, const EConvoyState Wanted)
	{
		// A gone column counts as reached so kill runs do not sit out the timeout.
		const AConvoy* Convoy = GetConvoy(State);
		return not IsValid(Convoy) or Convoy->GetConvoyState() == Wanted
			or Convoy->GetConvoyState() == EConvoyState::Finished;
	}

	bool GetIsColumnDriving(const FConvoyState& State)
	{
		const AConvoy* Convoy = GetConvoy(State);
		return IsValid(Convoy) and Convoy->GetConvoyState() != EConvoyState::Spawning
			and Convoy->GetConvoyState() != EConvoyState::Forming;
	}

	void Damage(AActor* Actor)
	{
		if (IsValid(Actor))
		{
			UGameplayStatics::ApplyDamage(Actor, LethalDamage, nullptr, nullptr, nullptr);
		}
	}

	// Not Scenario.Kill: that marks the run as killed. A squad controller dies with its soldiers.
	void DamageAll(const TArray<AActor*>& Units)
	{
		for (AActor* Unit : Units)
		{
			ASquadController* Squad = Cast<ASquadController>(Unit);
			if (not IsValid(Squad))
			{
				Damage(Unit);
				continue;
			}
			const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
			for (ASquadUnit* Soldier : Soldiers)
			{
				Damage(Soldier);
			}
		}
	}

	// Attack waves of the route and the director draw on the enemy wave supply.
	void RaiseWaveSupply(FScenario& Scenario, FConvoyState& State)
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (not Scenario.Check(IsValid(Enemy), TEXT("enemy_controller")))
		{
			return;
		}
		State.OriginalWaveSupply = Enemy->GetEnemyWaveSupply();
		State.bHasRaisedSupply = true;
		Enemy->SetEnemyWaveSupply(WaveSupply);
	}

	void RestoreWaveSupply(FScenario& Scenario, const FConvoyState& State)
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (IsValid(Enemy) and State.bHasRaisedSupply)
		{
			Enemy->SetEnemyWaveSupply(State.OriginalWaveSupply);
		}
	}

	// Columns a route starts are tracked so they do not outlive the run.
	void TrackRouteConvoys(FScenario& Scenario, const FConvoyState& State)
	{
		if (not State.Route.IsValid())
		{
			return;
		}
		for (AConvoy* Convoy : State.Route->GetActiveConvoys())
		{
			Scenario.Track(Convoy);
		}
	}

	bool GetIsDrivingOrGone(const FConvoyState& State)
	{
		return not IsValid(GetConvoy(State)) or GetIsColumnDriving(State);
	}

	void CheckEscortsExist(FScenario& Scenario, const FConvoyState& State)
	{
		if (not Scenario.GetHasKilled())
		{
			(void)Scenario.Check(not GetMembers(State, false).IsEmpty(), TEXT("column_has_escorts"));
		}
	}

	void SpawnExtra(FScenario& Scenario, FConvoyState& State, const TCHAR* ClassPath, const int32 Player,
	                const FVector& Offset)
	{
		State.Extras.Add(Scenario.SpawnUnit(ClassPath, Player, Scenario.GetGround(Offset)));
	}

	// ---------------------------------------------------------------- Route

	AEnemyConvoyRoute* SpawnRoute(FScenario& Scenario, FConvoyState& State)
	{
		if (not MakeDefinition(Scenario, State))
		{
			return nullptr;
		}
		const FTransform Transform(Scenario.GetGround(FVector::ZeroVector));
		AEnemyConvoyRoute* Route = Scenario.GetWorld().SpawnActorDeferred<AEnemyConvoyRoute>(
			AEnemyConvoyRoute::StaticClass(), Transform);
		if (not Scenario.Check(IsValid(Route), TEXT("route_spawns")))
		{
			return nullptr;
		}
		Route->SetConvoyDefinition(State.Definition.Get());
		SetProperty(Scenario, *Route, TEXT("RoutePoints"),
		            TArray<FVector>{FVector::ZeroVector, FVector(RouteLength, 0.f, 0.f)});
		FEnemyConvoyRouteTiming Timing;
		Timing.bStartOnBeginPlay = false;
		Timing.FirstConvoyDelay = 0.f;
		SetProperty(Scenario, *Route, TEXT("Timing"), Timing);
		Route->FinishSpawning(Transform);
		Scenario.Track(Route);
		State.Route = Route;
		return Route;
	}

	void StartTrackedBattle(FScenario& Scenario, FConvoyState& State)
	{
		AEnemyConvoyRoute* Route = SpawnRoute(Scenario, State);
		AActor* Owner = Scenario.GetWorld().SpawnActor<AActor>();
		if (not IsValid(Route) or not Scenario.Check(IsValid(Owner), TEXT("tracker_owner_spawns")))
		{
			return;
		}
		Scenario.Track(Owner);
		State.TrackerOwner = Owner;
		UEnemyConvoyBattleTracker* Tracker = NewObject<UEnemyConvoyBattleTracker>(Owner);
		Tracker->RegisterComponent();
		State.Tracker = Tracker;
		(void)Scenario.Check(Tracker->StartConvoyBattle(Route, TruckCount), TEXT("battle_starts"));
	}

	void ReadTracker(const FConvoyState& State)
	{
		if (State.Tracker.IsValid())
		{
			(void)State.Tracker->GetBattleState();
			(void)State.Tracker->GetLivingTrucks();
		}
		if (State.Route.IsValid())
		{
			(void)State.Route->GetActiveConvoys();
			(void)State.Route->GetSecondsUntilNextConvoy();
		}
	}

	void StartBehaviourRoute(FScenario& Scenario, FConvoyState& State)
	{
		SpawnExtra(Scenario, State, PlayerTankPath, HumanPlayer, FVector(RouteLength, -RouteLength * 0.5f, 0.f));
		AEnemyConvoyRoute* Route = SpawnRoute(Scenario, State);
		if (not IsValid(Route))
		{
			return;
		}
		FEnemyConvoyRouteBranch Branch;
		Branch.bEnabled = true;
		Branch.CargoType = State.Definition->Cargo.CargoType;
		SetProperty(Scenario, *Route, TEXT("Branch"), Branch);
		SetProperty(Scenario, *Route, TEXT("BranchPoints"), TArray<FVector>{
			            FVector(ForkDistance, 0.f, 0.f), FVector(ForkDistance, BranchLength, 0.f)
		            });
		FEnemyConvoyRouteHunters Hunters;
		Hunters.bEnabled = true;
		Hunters.SquadsPerTruck = {FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin)};
		Hunters.DismountHaltSeconds = DismountHaltSeconds;
		// The default radius already covers the start of the column.
		Hunters.DismountRadius = DismountRadius;
		Hunters.AttackTarget = State.Extras[0].Get();
		SetProperty(Scenario, *Route, TEXT("Hunters"), Hunters);
		SetProperty(Scenario, *Route, TEXT("DismountPoint"), FVector(DismountDistance, 0.f, 0.f));
		RaiseWaveSupply(Scenario, State);
		Route->StartRoute();
	}

	// ---------------------------------------------------------------- Surrender

	void StartSurrenderColumn(FScenario& Scenario, FConvoyState& State)
	{
		if (not MakeDefinition(Scenario, State))
		{
			return;
		}
		for (FConvoyTruckSpec& Truck : State.Definition->Trucks)
		{
			Truck.TruckClass = TSoftClassPtr<AActor>(FSoftObjectPath(SurrenderTruckPath));
		}
		bool bReachedEnd = false;
		const TArray<FVector> Points = {
			Scenario.GetGround(FVector::ZeroVector), Scenario.GetGround(FVector(RouteLength, 0.f, 0.f))
		};
		FConvoyStartParams Params;
		Params.OwningPlayer = EnemyPlayer;
		Params.GuardTierIndex = GuardTier;
		Params.TruckCountOverride = TruckCount;
		State.Convoy = AConvoy::StartConvoy(
			&Scenario.GetWorld(), State.Definition.Get(),
			UConvoyRouteLibrary::BuildNavigableRoute(&Scenario.GetWorld(), Points, ResampleSpacing,
			                                         TEXT("CrashSuite_Surrender"), bReachedEnd), Params);
		if (Scenario.Check(State.Convoy.IsValid(), TEXT("convoy_starts")))
		{
			Scenario.Track(State.Convoy.Get());
		}
	}

	ASurrenderingCargoTruck* FindSurrenderTruck(const FConvoyState& State)
	{
		// Extras[0] remembers the truck: it leaves the column when it surrenders.
		return State.Extras.IsEmpty() ? nullptr : Cast<ASurrenderingCargoTruck>(State.Extras[0].Get());
	}

	TArray<AActor*> GetSurrenderTrucks(const FConvoyState& State)
	{
		TArray<AActor*> Trucks = GetMembers(State, true);
		if (ASurrenderingCargoTruck* Truck = FindSurrenderTruck(State))
		{
			Trucks.Remove(Truck);
			Trucks.Insert(Truck, 0);
		}
		return Trucks;
	}

	void PrepareSurrender(FScenario& Scenario, FConvoyState& State)
	{
		const TArray<AActor*> Trucks = GetMembers(State, true);
		ASurrenderingCargoTruck* Truck = Trucks.IsEmpty() ? nullptr : Cast<ASurrenderingCargoTruck>(Trucks[0]);
		if (not IsValid(Truck))
		{
			(void)Scenario.Check(Scenario.GetHasKilled(), TEXT("surrender_truck_in_column"));
			return;
		}
		State.Extras.Insert(Truck, 0);
		for (AActor* Each : Trucks)
		{
			auto* Scuttle = FindPropertyValue<FSurrenderingTruckScuttleSettings>(*Each, TEXT("ScuttleSettings"));
			auto* Surrender = FindPropertyValue<FSurrenderingTruckSurrenderSettings>(*Each, TEXT("SurrenderSettings"));
			if (Scuttle == nullptr or Surrender == nullptr)
			{
				continue;
			}
			Scuttle->CountdownSeconds = ScuttleSeconds;
			Surrender->SurrenderStandSeconds = SurrenderStandSeconds;
		}
	}

	bool GetIsSurrenderDecided(const FConvoyState& State)
	{
		const ASurrenderingCargoTruck* Truck = FindSurrenderTruck(State);
		return not IsValid(Truck) or Truck->GetSurrenderState() != ESurrenderingTruckState::CanSurrender;
	}

	void CheckSurrenderState(FScenario& Scenario, const FConvoyState& State, const bool bDriving)
	{
		const ASurrenderingCargoTruck* Truck = FindSurrenderTruck(State);
		if (Scenario.GetHasKilled() or not IsValid(Truck))
		{
			return;
		}
		const ESurrenderingTruckState Current = Truck->GetSurrenderState();
		const bool bExpected = bDriving
			                       ? Current == ESurrenderingTruckState::DrivingToDropOff
			                       or Current == ESurrenderingTruckState::Delivered
			                       : Current == ESurrenderingTruckState::Surrendered;
		(void)Scenario.Check(bExpected, bDriving ? TEXT("truck_drives_to_dropoff") : TEXT("truck_stands"));
	}

	// ---------------------------------------------------------------- Pressure director

	AEnemyWaveSpawner* SpawnIdleSpawner(FScenario& Scenario, FConvoyState& State)
	{
		const FTransform Transform(Scenario.GetGround(FVector(0.f, -SideOffset * 2.f, 0.f)));
		AEnemyWaveSpawner* Spawner = Scenario.GetWorld().SpawnActorDeferred<AEnemyWaveSpawner>(
			AEnemyWaveSpawner::StaticClass(), Transform);
		if (not Scenario.Check(IsValid(Spawner), TEXT("spawner_spawns")))
		{
			return nullptr;
		}
		FEnemyWaveSpawnerTiming Timing;
		Timing.bStartOnBeginPlay = false;
		Timing.FirstWaveDelay = RetrySeconds;
		Spawner->SetTiming(Timing);
		FEnemyWaveSpawnerUnitEntry Entry;
		Entry.UnitOptions = {FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_SU_85)};
		Entry.Count = 1;
		FEnemyWaveSpawnerUnits Units;
		Units.BaseUnits = {Entry};
		Spawner->SetUnits(Units);
		Spawner->FinishSpawning(Transform);
		Scenario.Track(Spawner);
		State.PlacementActors.Add(Spawner);
		return Spawner;
	}

	ADormantDefenceSlot* SpawnDefenceSlot(FScenario& Scenario, FConvoyState& State, const float OffsetX)
	{
		const FTransform Transform(Scenario.GetGround(FVector(OffsetX, SideOffset * 2.f, 0.f)));
		ADormantDefenceSlot* Slot = Scenario.GetWorld().SpawnActorDeferred<ADormantDefenceSlot>(
			ADormantDefenceSlot::StaticClass(), Transform);
		if (not Scenario.Check(IsValid(Slot), TEXT("slot_spawns")))
		{
			return nullptr;
		}
		SetProperty(Scenario, *Slot, TEXT("DefenceClass"),
		            TSoftClassPtr<AActor>(FSoftObjectPath(EnemyTankPath)));
		Slot->FinishSpawning(Transform);
		Scenario.Track(Slot);
		State.PlacementActors.Add(Slot);
		return Slot;
	}

	FConvoyPressureTierResponse MakeAttackResponse(AActor* Target)
	{
		FConvoyPressureTierResponse Response;
		Response.TargetedAttack.bEnabled = true;
		Response.TargetedAttack.Targets = {Target};
		FEnemyWaveSpawnerUnitEntry Entry;
		Entry.UnitOptions = {
			FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_SU_85)
		};
		Entry.Count = 2;
		Response.TargetedAttack.Units = {Entry};
		return Response;
	}

	void StartDirector(FScenario& Scenario, FConvoyState& State)
	{
		RaiseWaveSupply(Scenario, State);
		SpawnExtra(Scenario, State, PlayerTankPath, HumanPlayer, FVector(RouteLength, -SideOffset, 0.f));
		// An own unit is never a hostile target, so tier 1 stays in the retry timer.
		SpawnExtra(Scenario, State, EnemyTankPath, EnemyPlayer, FVector(0.f, -SideOffset, 0.f));
		AEnemyConvoyRoute* Route = SpawnRoute(Scenario, State);
		AEnemyWaveSpawner* Spawner = SpawnIdleSpawner(Scenario, State);
		ADormantDefenceSlot* TierSlot = SpawnDefenceSlot(Scenario, State, 0.f);
		ADormantDefenceSlot* CargoSlot = SpawnDefenceSlot(Scenario, State, SideOffset);
		const FTransform Transform(Scenario.GetGround(FVector::ZeroVector));
		AConvoyPressureDirector* Director = Scenario.GetWorld().SpawnActorDeferred<AConvoyPressureDirector>(
			AConvoyPressureDirector::StaticClass(), Transform);
		if (not Scenario.Check(IsValid(Director), TEXT("director_spawns")))
		{
			return;
		}
		FConvoyPressureTierResponse First = MakeAttackResponse(State.Extras[1].Get());
		First.PlacementActorsToStart = {Spawner, TierSlot};
		SetProperty(Scenario, *Director, TEXT("TierResponses"), TArray<FConvoyPressureTierResponse>{
			            First, MakeAttackResponse(State.Extras[0].Get())
		            });
		FConvoyPressureCargoResponse Cargo;
		Cargo.CargoType = EConvoyCargoType::Concrete;
		Cargo.DormantDefences = {CargoSlot};
		Cargo.DormantDefencesPerEscapedTruck = 1;
		SetProperty(Scenario, *Director, TEXT("CargoResponses"), TArray<FConvoyPressureCargoResponse>{Cargo});
		SetProperty(Scenario, *Director, TEXT("WatchedRoutes"),
		            TArray<TObjectPtr<AEnemyConvoyRoute>>{Route});
		SetProperty(Scenario, *Director, TEXT("TargetedAttackRetrySeconds"), RetrySeconds);
		Director->FinishSpawning(Transform);
		Scenario.Track(Director);
		State.Director = Director;
		if (IsValid(Route))
		{
			(void)Route->StartSingleConvoy(1);
		}
	}
}

using namespace RTSCrashSuite;

// Column members, caches and the convoy actor die while spawning, forming, driving and with cache timers pending.
RTS_CRASH_SCENARIO(FPlacementConvoyColumn, "Enemy.Placement.Convoy.Column", EGroup::Enemy, TEXT("loading"),
                   TEXT("forming"), TEXT("escorts"), TEXT("trucks"), TEXT("wreck_pending"), TEXT("caches"))
{
	using namespace Placement::Convoy;
	const TSharedRef<FConvoyState> State = MakeShared<FConvoyState>();
	Scenario.Do(TEXT("start column"), [&Scenario, State] { StartColumn(Scenario, *State); });
	Scenario.KillPoint(TEXT("loading"), [State] { return TArray<AActor*>{State->Convoy.Get()}; });
	Scenario.WaitUntil(TEXT("forming"), [State]
	{
		return not State->Convoy.IsValid() or State->Convoy->GetConvoyState() != EConvoyState::Spawning;
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("forming"), [State] { return GetMembers(*State, true); });
	Scenario.WaitUntil(TEXT("cruise"), [State] { return GetIsDrivingOrGone(*State); },
	                   SpawnTimeoutSeconds);
	Scenario.Do(TEXT("check escorts"), [&Scenario, State] { CheckEscortsExist(Scenario, *State); });
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("escorts"), [State] { return GetMembers(*State, false); });
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("trucks"), [State] { return GetMembers(*State, true); });
	Scenario.Do(TEXT("wreck the trucks"), [State] { DamageAll(GetMembers(*State, true)); });
	Scenario.Wait(0.2f * SettleSeconds);
	Scenario.KillPoint(TEXT("wreck_pending"), [State] { return TArray<AActor*>{State->Convoy.Get()}; });
	Scenario.WaitUntil(TEXT("caches"), [State]
	{
		return not State->Convoy.IsValid() or not GetCaches(*State).IsEmpty();
	}, CombatTimeoutSeconds);
	Scenario.KillPoint(TEXT("caches"), [State] { return GetCaches(*State); });
	Scenario.Wait(GuardCargoSeconds + 2.f);
	Scenario.Do(TEXT("end convoy"), [State]
	{
		if (State->Convoy.IsValid())
		{
			(void)State->Convoy->GetCargoOutcome();
			State->Convoy->EndConvoy(true);
		}
	});
	Scenario.Wait(SettleSeconds);
}

// Attackers, escorts and trucks die in the middle of the column's fight; the convoy then ends with units engaged.
RTS_CRASH_SCENARIO(FPlacementConvoyCombat, "Enemy.Placement.Convoy.Combat", EGroup::Enemy, TEXT("attackers"),
                   TEXT("escorts"), TEXT("trucks"), TEXT("convoy"))
{
	using namespace Placement::Convoy;
	const TSharedRef<FConvoyState> State = MakeShared<FConvoyState>();
	Scenario.Do(TEXT("start column and ambush"), [&Scenario, State]
	{
		StartColumn(Scenario, *State);
		if (State->Definition.IsValid())
		{
			// This column spawns its caches from the class (async) instead of adopting wrecks.
			State->Definition->Cargo.bLootOnTruckWreck = false;
		}
		SpawnExtra(Scenario, *State, PlayerTankPath, HumanPlayer, FVector(AttackerAhead, SideOffset, 0.f));
		SpawnExtra(Scenario, *State, PlayerTankPath, HumanPlayer, FVector(AttackerAhead, -SideOffset, 0.f));
	});
	Scenario.WaitUntil(TEXT("under attack"), [State]
	{
		return GetHasConvoyState(*State, EConvoyState::UnderAttack);
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("attackers"), [State] { return GetAlive(State->Extras); });
	Scenario.KillPoint(TEXT("escorts"), [State] { return GetMembers(*State, false); });
	Scenario.KillPoint(TEXT("trucks"), [State] { return GetMembers(*State, true); });
	Scenario.Do(TEXT("wreck the trucks"), [State] { DamageAll(GetMembers(*State, true)); });
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("convoy"), [State] { return TArray<AActor*>{State->Convoy.Get()}; });
	Scenario.Wait(CalmSeconds + 2.f);
	Scenario.Do(TEXT("end convoy"), [State]
	{
		if (State->Convoy.IsValid())
		{
			State->Convoy->EndConvoy(false);
		}
	});
	Scenario.Wait(SettleSeconds);
}

// The route, its convoy, the trucks or the battle tracker's owner die while the tracker is bound to both.
RTS_CRASH_SCENARIO(FPlacementConvoyTracker, "Enemy.Placement.ConvoyRoute.BattleTracker", EGroup::Enemy,
                   TEXT("loading"), TEXT("tracker"), TEXT("route"), TEXT("convoy"), TEXT("trucks"))
{
	using namespace Placement::Convoy;
	const TSharedRef<FConvoyState> State = MakeShared<FConvoyState>();
	Scenario.Do(TEXT("start battle"), [&Scenario, State] { StartTrackedBattle(Scenario, *State); });
	Scenario.Wait(0.1f * SettleSeconds);
	Scenario.KillPoint(TEXT("loading"), [State] { return TArray<AActor*>{State->Route.Get()}; });
	Scenario.WaitUntil(TEXT("driving"), [State]
	{
		return not State->Route.IsValid() or GetIsColumnDriving(*State);
	}, SpawnTimeoutSeconds);
	Scenario.Do(TEXT("track convoy"), [&Scenario, State] { TrackRouteConvoys(Scenario, *State); });
	Scenario.KillPoint(TEXT("tracker"), [State] { return TArray<AActor*>{State->TrackerOwner.Get()}; });
	Scenario.KillPoint(TEXT("route"), [State] { return TArray<AActor*>{State->Route.Get()}; });
	Scenario.KillPoint(TEXT("convoy"), [State] { return TArray<AActor*>{GetConvoy(*State)}; });
	Scenario.KillPoint(TEXT("trucks"), [State] { return GetMembers(*State, true); });
	Scenario.Do(TEXT("read tracker"), [State] { ReadTracker(*State); });
	Scenario.Do(TEXT("wreck the trucks"), [State] { DamageAll(GetMembers(*State, true)); });
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("stop route"), [State]
	{
		ReadTracker(*State);
		if (State->Route.IsValid())
		{
			State->Route->StopRoute();
		}
	});
}

// Branch trucks and tank hunters: trucks, the attack target or the route die around the fork and the dismount.
RTS_CRASH_SCENARIO(FPlacementConvoyBehaviours, "Enemy.Placement.ConvoyRoute.BranchAndHunters", EGroup::Enemy,
                   TEXT("approach"), TEXT("target"), TEXT("dismounting"), TEXT("branching"), TEXT("route"),
                   TEXT("convoy"))
{
	using namespace Placement::Convoy;
	const TSharedRef<FConvoyState> State = MakeShared<FConvoyState>();
	Scenario.Do(TEXT("start route"), [&Scenario, State] { StartBehaviourRoute(Scenario, *State); });
	Scenario.WaitUntil(TEXT("driving"), [State]
	{
		return not State->Route.IsValid() or GetIsColumnDriving(*State);
	}, SpawnTimeoutSeconds);
	Scenario.Do(TEXT("track convoy"), [&Scenario, State] { TrackRouteConvoys(Scenario, *State); });
	Scenario.KillPoint(TEXT("approach"), [State] { return GetMembers(*State, true); });
	Scenario.KillPoint(TEXT("target"), [State] { return GetAlive(State->Extras); });
	Scenario.WaitUntil(TEXT("at the dismount"), [State]
	{
		const AConvoy* Convoy = GetConvoy(*State);
		return not IsValid(Convoy) or Convoy->GetColumnReferenceDistance() >= DismountDistance;
	}, SpawnTimeoutSeconds);
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("dismounting"), [State] { return GetMembers(*State, true); });
	Scenario.WaitUntil(TEXT("trucks branch off"), [State]
	{
		const AConvoy* Convoy = GetConvoy(*State);
		return not IsValid(Convoy) or Convoy->GetActiveBranchTruckCount() > 0;
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("branching"), [State] { return GetMembers(*State, true); });
	Scenario.KillPoint(TEXT("route"), [State] { return TArray<AActor*>{State->Route.Get()}; });
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("convoy"), [State] { return TArray<AActor*>{GetConvoy(*State)}; });
	Scenario.Wait(DismountHaltSeconds + AftermathSeconds);
	Scenario.Do(TEXT("restore supply"), [&Scenario, State] { RestoreWaveSupply(Scenario, *State); });
}

// Surrendering trucks without a captor: truck or convoy die around the escort loss and the scuttle countdown.
RTS_CRASH_SCENARIO(FPlacementConvoyScuttle, "Enemy.Placement.SurrenderTruck.Scuttle", EGroup::Enemy,
                   TEXT("escorted"), TEXT("countdown_trucks"), TEXT("countdown_convoy"))
{
	using namespace Placement::Convoy;
	const TSharedRef<FConvoyState> State = MakeShared<FConvoyState>();
	Scenario.Do(TEXT("start column"), [&Scenario, State] { StartSurrenderColumn(Scenario, *State); });
	Scenario.WaitUntil(TEXT("cruise"), [State] { return GetIsDrivingOrGone(*State); },
	                   SpawnTimeoutSeconds);
	Scenario.Do(TEXT("check escorts"), [&Scenario, State] { CheckEscortsExist(Scenario, *State); });
	Scenario.Do(TEXT("prepare trucks"), [&Scenario, State] { PrepareSurrender(Scenario, *State); });
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("escorted"), [State] { return GetSurrenderTrucks(*State); });
	Scenario.Do(TEXT("destroy escorts"), [State] { DamageAll(GetMembers(*State, false)); });
	Scenario.WaitUntil(TEXT("countdown"), [State] { return GetIsSurrenderDecided(*State); }, CombatTimeoutSeconds);
	Scenario.KillPoint(TEXT("countdown_trucks"), [State] { return GetSurrenderTrucks(*State); });
	Scenario.KillPoint(TEXT("countdown_convoy"), [State] { return TArray<AActor*>{State->Convoy.Get()}; });
	Scenario.Wait(ScuttleSeconds + 2.f);
}

// Surrender to a captor: captor, truck, convoy or drop-off die during the stand and the drive to the drop-off.
RTS_CRASH_SCENARIO(FPlacementConvoyCapture, "Enemy.Placement.SurrenderTruck.Capture", EGroup::Enemy,
                   TEXT("captor"), TEXT("standing"), TEXT("dropoff"), TEXT("driving"), TEXT("convoy"))
{
	using namespace Placement::Convoy;
	const TSharedRef<FConvoyState> State = MakeShared<FConvoyState>();
	const TSharedRef<TWeakObjectPtr<AActor>> Captor = MakeShared<TWeakObjectPtr<AActor>>();
	const TSharedRef<TWeakObjectPtr<AActor>> DropOff = MakeShared<TWeakObjectPtr<AActor>>();
	Scenario.Do(TEXT("start column"), [&Scenario, State] { StartSurrenderColumn(Scenario, *State); });
	Scenario.WaitUntil(TEXT("cruise"), [State] { return GetIsDrivingOrGone(*State); },
	                   SpawnTimeoutSeconds);
	Scenario.Do(TEXT("check escorts"), [&Scenario, State] { CheckEscortsExist(Scenario, *State); });
	Scenario.Do(TEXT("captor and drop-off"), [&Scenario, State, Captor, DropOff]
	{
		PrepareSurrender(Scenario, *State);
		ASurrenderingCargoTruck* Truck = FindSurrenderTruck(*State);
		if (not IsValid(Truck))
		{
			return;
		}
		*Captor = Scenario.SpawnUnit(PlayerSquadPath, HumanPlayer,
		                             Truck->GetActorLocation() + FVector(0.f, SideOffset * 0.5f, 0.f));
		*DropOff = Scenario.SpawnUnit(PlayerTankPath, HumanPlayer,
		                              Scenario.GetGround(FVector(0.f, SideOffset * 2.f, 0.f)));
		Truck->SetDropOffTarget(DropOff->Get());
	});
	Scenario.Wait(0.2f * SettleSeconds);
	Scenario.KillPoint(TEXT("captor"), [Captor] { return TArray<AActor*>{Captor->Get()}; });
	Scenario.Do(TEXT("destroy escorts"), [State] { DamageAll(GetMembers(*State, false)); });
	Scenario.WaitUntil(TEXT("decided"), [State] { return GetIsSurrenderDecided(*State); }, CombatTimeoutSeconds);
	Scenario.Do(TEXT("surrender"), [&Scenario, State]
	{
		ASurrenderingCargoTruck* Truck = FindSurrenderTruck(*State);
		if (IsValid(Truck) and not Truck->GetHasSurrendered())
		{
			const bool bSurrendered = Truck->SurrenderNow();
			(void)Scenario.Check(bSurrendered or Scenario.GetHasKilled(), TEXT("truck_surrenders"));
		}
	});
	Scenario.Do(TEXT("check standing"), [&Scenario, State] { CheckSurrenderState(Scenario, *State, false); });
	Scenario.KillPoint(TEXT("standing"), [State] { return TArray<AActor*>{FindSurrenderTruck(*State)}; });
	Scenario.KillPoint(TEXT("dropoff"), [DropOff] { return TArray<AActor*>{DropOff->Get()}; });
	Scenario.Wait(SurrenderStandSeconds + 1.f);
	Scenario.Do(TEXT("check driving"), [&Scenario, State] { CheckSurrenderState(Scenario, *State, true); });
	Scenario.KillPoint(TEXT("driving"), [State] { return TArray<AActor*>{FindSurrenderTruck(*State)}; });
	Scenario.KillPoint(TEXT("convoy"), [State] { return TArray<AActor*>{State->Convoy.Get()}; });
	Scenario.Wait(AftermathSeconds);
}

// Pressure director: targets, started actors, watched route or director die around its retry timer and responses.
RTS_CRASH_SCENARIO(FPlacementConvoyPressure, "Enemy.Placement.ConvoyPressure.Director", EGroup::Enemy,
                   TEXT("targets"), TEXT("placements"), TEXT("retrying"), TEXT("route"), TEXT("trucks"))
{
	using namespace Placement::Convoy;
	const TSharedRef<FConvoyState> State = MakeShared<FConvoyState>();
	Scenario.Do(TEXT("start director"), [&Scenario, State] { StartDirector(Scenario, *State); });
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("targets"), [State] { return GetAlive(State->Extras); });
	Scenario.KillPoint(TEXT("placements"), [State] { return GetAlive(State->PlacementActors); });
	Scenario.Do(TEXT("raise the alert"), [State]
	{
		if (State->Director.IsValid())
		{
			State->Director->ForceAlertTier(2);
		}
	});
	Scenario.Wait(RetrySeconds + 0.5f);
	Scenario.KillPoint(TEXT("retrying"), [State] { return TArray<AActor*>{State->Director.Get()}; });
	Scenario.KillPoint(TEXT("route"), [State] { return TArray<AActor*>{State->Route.Get()}; });
	Scenario.WaitUntil(TEXT("watched column drives"), [State]
	{
		return not State->Route.IsValid() or GetIsColumnDriving(*State);
	}, SpawnTimeoutSeconds);
	Scenario.Do(TEXT("track convoy"), [&Scenario, State] { TrackRouteConvoys(Scenario, *State); });
	Scenario.KillPoint(TEXT("trucks"), [State] { return GetMembers(*State, true); });
	Scenario.Do(TEXT("stop convoy and escape cargo"), [State]
	{
		DamageAll(GetMembers(*State, true));
		if (State->Director.IsValid())
		{
			State->Director->ApplyEscapedCargo(EConvoyCargoType::Concrete, 2);
		}
	});
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("restore supply"), [&Scenario, State] { RestoreWaveSupply(Scenario, *State); });
}

#endif // RTS_WITH_CRASH_SUITE
