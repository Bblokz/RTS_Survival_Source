// Copyright (C) Bas Blokzijl - All rights reserved.

// Placed enemy mission actors: wave spawner, strongpoint (garrison and work circuit), battalion muster, division army.
// The actors have no health, so a damage kill of one is a no-op; their destroy variants are the ones that matter.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMusterData.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Enemy/ItemSites/EnemyDivisionArmySpawner.h"
#include "RTS_Survival/Enemy/ItemSites/EnemyItemSiteTypes.h"
#include "RTS_Survival/Enemy/Strongpoint/EnemyStrongpoint.h"
#include "RTS_Survival/Game/RTSGameInstance/WorldMissionContext/WorldMissionEnemyArmy.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace RTSCrashSuite::Placement::Ground
{
	const TCHAR* const RussianTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const PlayerHqPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughHQ/Ger_HQ_Truck_Breakthrough.Ger_HQ_Truck_Breakthrough_C");

	constexpr int32 WaveSupply = 500;
	constexpr int32 RepeatedWaveCount = 3;
	constexpr float SettleSeconds = 1.f;
	constexpr float AftermathSeconds = 3.f;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr int32 MusterMaxUnits = 2;
	constexpr float PathLength = 3000.f;
	constexpr float UnitSpacing = 700.f;
	constexpr float WaveIntervalSeconds = 1.5f;
	constexpr float FirstWaveDelaySeconds = 1.f;
	constexpr float SpawnTimeoutSeconds = 20.f;
	constexpr float MusterFirstUnitDelaySeconds = 0.5f;
	constexpr float MusterSecondsPerUnit = 5.f;
	constexpr float MusterMaxWaitSeconds = 2.f;
	constexpr float MusterDistance = 1500.f;
	constexpr float DigInDelaySeconds = 1.5f;
	constexpr float CircuitWorkSeconds = 2.f;
	constexpr float CircuitMaxWalkSeconds = 2.5f;
	constexpr float CircuitLegLength = 800.f;
	constexpr float CircuitTimeoutSeconds = 15.f;
	constexpr float LossFractionForOrders = 0.2f;
	constexpr float HqDistance = 5000.f;

	struct FPlacementState
	{
		TWeakObjectPtr<AEnemyWaveSpawner> Spawner;
		TWeakObjectPtr<AEnemyStrongpoint> Strongpoint;
		TWeakObjectPtr<AEnemyBattalionMuster> Muster;
		TWeakObjectPtr<AActor> Owner;
		TArray<TWeakObjectPtr<AActor>> Buildings;
		TWeakObjectPtr<UEnemyDivisionArmySpawner> Army;
		int32 OriginalWaveSupply = 0;
		bool bHasRaisedSupply = false;
	};

	// The size check keeps a changed property type from turning into a crash of the test itself.
	template <typename TValue>
	TValue* FindPropertyValue(UObject& Object, const TCHAR* PropertyName)
	{
		const FProperty* Property = Object.GetClass()->FindPropertyByName(PropertyName);
		return Property != nullptr and Property->GetSize() == sizeof(TValue)
			       ? Property->ContainerPtrToValuePtr<TValue>(&Object) : nullptr;
	}

	// The placed actors keep their settings protected (the level editor sets them), so they are set by reflection.
	template <typename TValue>
	void SetProperty(FScenario& Scenario, UObject& Object, const TCHAR* PropertyName, const TValue& Value)
	{
		TValue* Target = FindPropertyValue<TValue>(Object, PropertyName);
		if (Scenario.Check(Target != nullptr, FString::Printf(TEXT("property_exists:%s"), PropertyName)))
		{
			*Target = Value;
		}
	}

	FEnemyPlacementUnit TankUnit()
	{
		return FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_SU_85);
	}

	FEnemyPlacementUnit SquadUnit()
	{
		return FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin);
	}

	FEnemyWaveSpawnerUnitEntry MakeEntry(const FEnemyPlacementUnit& Unit, const int32 Count)
	{
		FEnemyWaveSpawnerUnitEntry Entry;
		Entry.UnitOptions = {Unit};
		Entry.Count = Count;
		return Entry;
	}

	struct FSpawnerSetup
	{
		EEnemyWaveSpawnerBehaviour Behaviour = EEnemyWaveSpawnerBehaviour::AttackWave;
		bool bFleesWhenVehiclesLost = false;
		FEnemyWaveSpawnerOwnership Ownership;
		float FirstWaveDelay = 0.f;
	};

	void ConfigureSpawner(FScenario& Scenario, AEnemyWaveSpawner& Spawner, const FSpawnerSetup& Setup)
	{
		FEnemyWaveSpawnerTiming Timing;
		Timing.bStartOnBeginPlay = false;
		Timing.FirstWaveDelay = Setup.FirstWaveDelay;
		Timing.Repeat = EEnemyWaveSpawnerRepeat::FixedCount;
		Timing.WaveCount = RepeatedWaveCount;
		Timing.WaveInterval = WaveIntervalSeconds;
		Timing.IntervalVarianceFraction = 0.f;
		Timing.bAddsOwnWaveSupply = false;
		Spawner.SetTiming(Timing);

		FEnemyWaveSpawnerUnits Units;
		Units.BaseUnits = {MakeEntry(TankUnit(), 1), MakeEntry(SquadUnit(), 1)};
		Spawner.SetUnits(Units);

		SetProperty(Scenario, Spawner, TEXT("Behaviour"), Setup.Behaviour);
		SetProperty(Scenario, Spawner, TEXT("Ownership"), Setup.Ownership);
		SetProperty(Scenario, Spawner, TEXT("SpawnPoints"),
		            TArray<FVector>{FVector::ZeroVector, FVector(0.f, UnitSpacing, 0.f)});
		SetProperty(Scenario, Spawner, TEXT("Waypoints"),
		            TArray<FVector>{FVector(PathLength, 0.f, 0.f), FVector(PathLength, PathLength, 0.f)});
		FEnemyWaveSpawnerAttackSettings AttackSettings;
		AttackSettings.bInfantryFleesWhenVehiclesLost = Setup.bFleesWhenVehiclesLost;
		SetProperty(Scenario, Spawner, TEXT("AttackSettings"), AttackSettings);
		FEnemyWaveSpawnerMinimapSettings Minimap;
		Minimap.bShowOnMinimap = true;
		SetProperty(Scenario, Spawner, TEXT("Minimap"), Minimap);
	}

	AEnemyWaveSpawner* SpawnSpawner(FScenario& Scenario, const FSpawnerSetup& Setup, const FVector& Offset)
	{
		const FTransform Transform(Scenario.GetGround(Offset));
		AEnemyWaveSpawner* Spawner = Scenario.GetWorld().SpawnActorDeferred<AEnemyWaveSpawner>(
			AEnemyWaveSpawner::StaticClass(), Transform);
		if (not Scenario.Check(IsValid(Spawner), TEXT("spawner_spawns")))
		{
			return nullptr;
		}
		ConfigureSpawner(Scenario, *Spawner, Setup);
		Spawner->FinishSpawning(Transform);
		Scenario.Track(Spawner);
		return Spawner;
	}

	void RaiseWaveSupply(FScenario& Scenario, FPlacementState& State)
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

	void RestoreWaveSupply(FScenario& Scenario, const FPlacementState& State)
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (IsValid(Enemy) and State.bHasRaisedSupply)
		{
			Enemy->SetEnemyWaveSupply(State.OriginalWaveSupply);
		}
	}

	void StartSpawnerStep(FScenario& Scenario, const TSharedRef<FPlacementState>& State, const FSpawnerSetup& Setup)
	{
		RaiseWaveSupply(Scenario, *State);
		State->Spawner = SpawnSpawner(Scenario, Setup, FVector::ZeroVector);
		if (State->Spawner.IsValid())
		{
			State->Spawner->StartSpawner();
		}
	}

	bool GetHasSpawnedWave(const FPlacementState& State)
	{
		// A dead spawner counts as done so the kill runs do not sit out the timeout.
		return not State.Spawner.IsValid() or State.Spawner->GetSpawnedWaveCount() > 0;
	}

	TArray<AActor*> GetSpawnerUnits(const FPlacementState& State)
	{
		return State.Spawner.IsValid() ? State.Spawner->GetUnitsAvailableForRelease() : TArray<AActor*>();
	}

	TArray<AActor*> GetSpawnerVehicles(const FPlacementState& State)
	{
		TArray<AActor*> Vehicles = GetSpawnerUnits(State);
		Vehicles.RemoveAll([](const AActor* Unit) { return not Unit->IsA<ATankMaster>(); });
		return Vehicles;
	}

	void OrderAttackMove(const TArray<AActor*>& Units, const FVector& Target)
	{
		for (AActor* Unit : Units)
		{
			if (ICommands* Commands = Cast<ICommands>(Unit))
			{
				Commands->AttackMoveToLocation(Target, true, FRotator::ZeroRotator);
			}
		}
	}

	void UseSpawnerAfterDeaths(FScenario& Scenario, const FPlacementState& State)
	{
		AEnemyWaveSpawner* Spawner = State.Spawner.Get();
		if (not IsValid(Spawner))
		{
			return;
		}
		const FVector Target = Scenario.GetGround(FVector(0.f, PathLength, 0.f));
		(void)Spawner->GetLivingSpawnedUnitCount();
		if (Spawner->SendPatrolsToAttack(Target) == 0)
		{
			OrderAttackMove(Spawner->ReleaseLivingUnitsForExternalControl(), Target);
		}
	}

	TArray<AActor*> GetAliveActors(const TArray<TWeakObjectPtr<AActor>>& Actors)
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

	// ---------------------------------------------------------------- Strongpoint

	TArray<AActor*> GetDefenders(const FPlacementState& State)
	{
		TArray<AActor*> Units;
		AEnemyStrongpoint* Strongpoint = State.Strongpoint.Get();
		if (not IsValid(Strongpoint))
		{
			return Units;
		}
		const TArray<FEnemyStrongpointDefender>* Defenders =
			FindPropertyValue<TArray<FEnemyStrongpointDefender>>(*Strongpoint, TEXT("M_Defenders"));
		if (Defenders == nullptr)
		{
			return Units;
		}
		for (const FEnemyStrongpointDefender& Defender : *Defenders)
		{
			if (Defender.Unit.IsValid())
			{
				Units.Add(Defender.Unit.Get());
			}
		}
		return Units;
	}

	TArray<AActor*> GetDefenderSoldiers(const FPlacementState& State)
	{
		TArray<AActor*> Soldiers;
		for (AActor* Defender : GetDefenders(State))
		{
			ASquadController* Squad = Cast<ASquadController>(Defender);
			if (not IsValid(Squad))
			{
				continue;
			}
			Soldiers.Append(TArray<AActor*>(Squad->GetSquadUnitsChecked()));
		}
		return Soldiers;
	}

	AEnemyStrongpoint* SpawnStrongpoint(FScenario& Scenario, const TArray<FEnemyStrongpointPost>& Posts,
	                                    AEnemyWaveSpawner* Reinforcements)
	{
		const FTransform Transform(Scenario.GetGround(FVector::ZeroVector));
		AEnemyStrongpoint* Strongpoint = Scenario.GetWorld().SpawnActorDeferred<AEnemyStrongpoint>(
			AEnemyStrongpoint::StaticClass(), Transform);
		if (not Scenario.Check(IsValid(Strongpoint), TEXT("strongpoint_spawns")))
		{
			return nullptr;
		}
		FEnemyStrongpointTiming Timing;
		Timing.bSpawnOnBeginPlay = false;
		Timing.SpawnDelay = 0.f;
		Timing.DigInDelay = DigInDelaySeconds;
		SetProperty(Scenario, *Strongpoint, TEXT("Timing"), Timing);
		SetProperty(Scenario, *Strongpoint, TEXT("Posts"), Posts);
		FEnemyStrongpointRelease Release;
		Release.Release = EEnemyStrongpointRelease::OnLosses;
		Release.LossFraction = LossFractionForOrders;
		Release.bReleaseDugInDefenders = true;
		SetProperty(Scenario, *Strongpoint, TEXT("Release"), Release);
		FEnemyStrongpointReinforcements Reinforcement;
		Reinforcement.LossFraction = LossFractionForOrders;
		if (IsValid(Reinforcements))
		{
			Reinforcement.Spawners = {Reinforcements};
		}
		SetProperty(Scenario, *Strongpoint, TEXT("Reinforcements"), Reinforcement);
		FEnemyStrongpointMinimap Minimap;
		Minimap.bShowOnMinimap = true;
		SetProperty(Scenario, *Strongpoint, TEXT("Minimap"), Minimap);
		Strongpoint->FinishSpawning(Transform);
		Scenario.Track(Strongpoint);
		return Strongpoint;
	}

	FEnemyStrongpointPost MakePost(const FEnemyPlacementUnit& Unit, const FVector& Location)
	{
		FEnemyStrongpointPost Post;
		Post.Post.SetLocation(Location);
		Post.UnitOptions = {Unit};
		Post.bTakeNearbyCover = false;
		return Post;
	}

	bool GetIsGarrisonReady(const FPlacementState& State, const int32 ExpectedDefenders)
	{
		return not State.Strongpoint.IsValid() or GetDefenders(State).Num() >= ExpectedDefenders;
	}

	void StartGarrison(FScenario& Scenario, const TSharedRef<FPlacementState>& State)
	{
		RaiseWaveSupply(Scenario, *State);
		State->Spawner = SpawnSpawner(Scenario, FSpawnerSetup(), FVector(0.f, -PathLength, 0.f));
		const TArray<FEnemyStrongpointPost> Posts = {
			MakePost(TankUnit(), FVector(UnitSpacing, 0.f, 0.f)),
			MakePost(SquadUnit(), FVector(0.f, UnitSpacing, 0.f)),
			MakePost(TankUnit(), FVector(-UnitSpacing, 0.f, 0.f))
		};
		State->Strongpoint = SpawnStrongpoint(Scenario, Posts, State->Spawner.Get());
		if (State->Strongpoint.IsValid())
		{
			State->Strongpoint->SpawnGarrison();
		}
	}

	// ---------------------------------------------------------------- Battalion muster

	UEnemyBattalionMusterData* MakeMusterData()
	{
		UEnemyBattalionMusterData* Data = NewObject<UEnemyBattalionMusterData>(GetTransientPackage());
		FEnemyBattalionMusterLevel Level;
		Level.SecondsPerAddedUnit = MusterSecondsPerUnit;
		Level.UnitOptions = {TankUnit()};
		Level.MaxUnits = MusterMaxUnits;
		Data->NewToRTS = Level;
		Data->Normal = Level;
		Data->Hard = Level;
		Data->Brutal = Level;
		Data->FirstUnitDelaySeconds = MusterFirstUnitDelaySeconds;
		Data->MaxWaitForArrivalsSeconds = MusterMaxWaitSeconds;
		return Data;
	}

	void StartBattalionMuster(FScenario& Scenario, const TSharedRef<FPlacementState>& State)
	{
		// The battalion only leaves when there is a player HQ to attack.
		(void)Scenario.SpawnUnit(PlayerHqPath, HumanPlayer, Scenario.GetGround(FVector(-HqDistance, 0.f, 0.f)));
		State->Owner = Scenario.SpawnUnit(RussianTankPath, EnemyPlayer,
		                                  Scenario.GetGround(FVector(0.f, -PathLength, 0.f)));
		const FTransform Transform(Scenario.GetGround(FVector::ZeroVector));
		AEnemyBattalionMuster* Muster = Scenario.GetWorld().SpawnActorDeferred<AEnemyBattalionMuster>(
			AEnemyBattalionMuster::StaticClass(), Transform);
		if (not Scenario.Check(IsValid(Muster), TEXT("muster_spawns")))
		{
			return;
		}
		SetProperty(Scenario, *Muster, TEXT("MusterData"), TObjectPtr<UEnemyBattalionMusterData>(MakeMusterData()));
		SetProperty(Scenario, *Muster, TEXT("MusterOnlyWhileAlive"), TObjectPtr<AActor>(State->Owner.Get()));
		SetProperty(Scenario, *Muster, TEXT("MusterPoint"), FVector(MusterDistance, 0.f, 0.f));
		SetProperty(Scenario, *Muster, TEXT("SpawnPoints"),
		            TArray<FVector>{FVector::ZeroVector, FVector(0.f, UnitSpacing, 0.f)});
		Muster->FinishSpawning(Transform);
		Scenario.Track(Muster);
		State->Muster = Muster;
		Muster->StartMuster();
	}

	TArray<AActor*> GetMusteringUnits(const FPlacementState& State)
	{
		TArray<AActor*> Units;
		AEnemyBattalionMuster* Muster = State.Muster.Get();
		if (not IsValid(Muster))
		{
			return Units;
		}
		const TArray<FEnemyBattalionMusterUnit>* MusterUnits =
			FindPropertyValue<TArray<FEnemyBattalionMusterUnit>>(*Muster, TEXT("M_MusteringUnits"));
		if (MusterUnits == nullptr)
		{
			return Units;
		}
		for (const FEnemyBattalionMusterUnit& MusterUnit : *MusterUnits)
		{
			if (MusterUnit.Unit.IsValid())
			{
				Units.Add(MusterUnit.Unit.Get());
			}
		}
		return Units;
	}

	// ---------------------------------------------------------------- Division army

	void StartDivisionArmy(FScenario& Scenario, const TSharedRef<FPlacementState>& State)
	{
		AActor* Owner = Scenario.GetWorld().SpawnActor<AActor>();
		if (not Scenario.Check(IsValid(Owner), TEXT("army_owner_spawns")))
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Owner);
		Owner->SetRootComponent(Root);
		Root->RegisterComponent();
		Owner->SetActorLocation(Scenario.GetArena());
		Scenario.Track(Owner);
		State->Owner = Owner;

		UEnemyDivisionArmySpawner* Army = NewObject<UEnemyDivisionArmySpawner>(Owner);
		Army->RegisterComponent();
		State->Army = Army;
		FWorldMissionEnemyArmy Roster;
		Roster.Vehicles = {ETankSubtype::Tank_SU_85, ETankSubtype::Tank_SU_85};
		Roster.Squads = {ESquadSubtype::Squad_Rus_Mosin, ESquadSubtype::Squad_Rus_Mosin};
		(void)Scenario.Check(Army->StartSpawningArmy(Roster, FEnemyDivisionArmySettings(), EnemyPlayer),
		                     TEXT("army_starts"));
	}

	TArray<AActor*> GetArmyUnits(const FPlacementState& State)
	{
		return State.Army.IsValid() ? State.Army->GetLivingUnits() : TArray<AActor*>();
	}
}

using namespace RTSCrashSuite;

// The spawner dies before its first wave, and between two waves with units marching and a minimap timer running.
RTS_CRASH_SCENARIO(FPlacementSpawnerDies, "Enemy.Placement.Spawner.Dies", EGroup::Enemy, TEXT("waiting"),
                   TEXT("between"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	Scenario.Do(TEXT("start spawner"), [&Scenario, State]
	{
		FSpawnerSetup Setup;
		Setup.FirstWaveDelay = FirstWaveDelaySeconds;
		StartSpawnerStep(Scenario, State, Setup);
	});
	Scenario.KillPoint(TEXT("waiting"), [State] { return TArray<AActor*>{State->Spawner.Get()}; });
	Scenario.WaitUntil(TEXT("first wave"), [State] { return GetHasSpawnedWave(*State); }, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("between"), [State] { return TArray<AActor*>{State->Spawner.Get()}; });
	Scenario.Wait(2.f * WaveIntervalSeconds);
	Scenario.Do(TEXT("restore supply"), [&Scenario, State] { RestoreWaveSupply(Scenario, *State); });
}

// The owning building and the power generators die before the launch and between two waves.
RTS_CRASH_SCENARIO(FPlacementSpawnerBuildingDies, "Enemy.Placement.Spawner.BuildingsDie", EGroup::Enemy,
                   TEXT("armed"), TEXT("between"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	Scenario.Do(TEXT("start owned spawner"), [&Scenario, State]
	{
		for (int32 Index = 0; Index < RepeatedWaveCount; ++Index)
		{
			State->Buildings.Add(Scenario.SpawnUnit(
				RussianTankPath, EnemyPlayer,
				Scenario.GetGround(FVector(-PathLength, Index * UnitSpacing, 0.f))));
		}
		const TArray<AActor*> Buildings = GetAliveActors(State->Buildings);
		if (not Scenario.Check(Buildings.Num() == RepeatedWaveCount, TEXT("buildings_spawn")))
		{
			return;
		}
		FSpawnerSetup Setup;
		Setup.FirstWaveDelay = FirstWaveDelaySeconds;
		Setup.Ownership.WaveType = EEnemyWaveType::Wave_OwningBuildingAndPowerGenerators;
		Setup.Ownership.OwningBuilding = Buildings[0];
		Setup.Ownership.PowerGenerators = {Buildings[1], Buildings[2]};
		StartSpawnerStep(Scenario, State, Setup);
	});
	// One victim is the owning building, all victims take the generators with it.
	Scenario.KillPoint(TEXT("armed"), [State] { return GetAliveActors(State->Buildings); });
	Scenario.WaitUntil(TEXT("first wave"), [State]
	{
		return GetHasSpawnedWave(*State) or not State->Spawner->GetIsSpawnerRunning();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("between"), [State] { return GetAliveActors(State->Buildings); });
	Scenario.Wait(3.f * WaveIntervalSeconds);
	Scenario.Do(TEXT("restore supply"), [&Scenario, State] { RestoreWaveSupply(Scenario, *State); });
}

// Vehicles of a wave die while the flee watch holds its infantry; the survivors are then released and ordered.
RTS_CRASH_SCENARIO(FPlacementSpawnerFleeWatch, "Enemy.Placement.Spawner.FleeWatch", EGroup::Enemy,
                   TEXT("vehicles"), TEXT("fleeing"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	Scenario.Do(TEXT("start spawner"), [&Scenario, State]
	{
		FSpawnerSetup Setup;
		Setup.bFleesWhenVehiclesLost = true;
		StartSpawnerStep(Scenario, State, Setup);
	});
	Scenario.WaitUntil(TEXT("first wave"), [State] { return GetHasSpawnedWave(*State); }, SpawnTimeoutSeconds);
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("vehicles"), [State] { return GetSpawnerVehicles(*State); });
	Scenario.Wait(0.5f * SettleSeconds);
	Scenario.KillPoint(TEXT("fleeing"), [State]
	{
		// Every living unit of the spawner, the ones running to the rally point included.
		TArray<AActor*> Units;
		if (State->Spawner.IsValid())
		{
			const TArray<TWeakObjectPtr<AActor>>* Spawned = Placement::Ground::FindPropertyValue<
				TArray<TWeakObjectPtr<AActor>>>(*State->Spawner, TEXT("M_SpawnedUnits"));
			Units = Spawned != nullptr ? GetAliveActors(*Spawned) : TArray<AActor*>();
		}
		return Units;
	});
	Scenario.Wait(2.f * SettleSeconds);
	Scenario.Do(TEXT("release survivors"), [&Scenario, State] { UseSpawnerAfterDeaths(Scenario, *State); });
	Scenario.Wait(2.f * SettleSeconds);
	Scenario.Do(TEXT("restore supply"), [&Scenario, State] { RestoreWaveSupply(Scenario, *State); });
}

// Patrol units die before the alarm and while they answer it; the next wave joins an alarm that already went.
RTS_CRASH_SCENARIO(FPlacementSpawnerPatrolAlarm, "Enemy.Placement.Spawner.PatrolAlarm", EGroup::Enemy,
                   TEXT("patrolling"), TEXT("converging"), TEXT("attacking"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	Scenario.Do(TEXT("start patrol"), [&Scenario, State]
	{
		FSpawnerSetup Setup;
		Setup.Behaviour = EEnemyWaveSpawnerBehaviour::PatrolWave;
		StartSpawnerStep(Scenario, State, Setup);
	});
	Scenario.WaitUntil(TEXT("patrol spawned"), [State] { return GetHasSpawnedWave(*State); }, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("patrolling"), [State] { return GetSpawnerUnits(*State); });
	Scenario.Do(TEXT("alarm"), [&Scenario, State]
	{
		(void)AEnemyWaveSpawner::ConvergeAllPatrolsOnAlarm(
			&Scenario.GetWorld(), Scenario.GetGround(FVector(0.f, PathLength, 0.f)), 1.f, 0.f);
	});
	Scenario.KillPoint(TEXT("converging"), [State] { return GetSpawnerUnits(*State); });
	Scenario.Wait(2.f * SettleSeconds);
	Scenario.Do(TEXT("patrols attack"), [&Scenario, State]
	{
		(void)AEnemyWaveSpawner::SendAllPatrolsToAttack(
			&Scenario.GetWorld(), Scenario.GetGround(FVector(PathLength, -PathLength, 0.f)));
	});
	Scenario.KillPoint(TEXT("attacking"), [State] { return GetSpawnerUnits(*State); });
	Scenario.Wait(2.f * WaveIntervalSeconds);
	Scenario.Do(TEXT("stop and restore"), [&Scenario, State]
	{
		if (State->Spawner.IsValid())
		{
			State->Spawner->StopSpawner();
			(void)State->Spawner->GetLivingSpawnedUnitCount();
		}
		RestoreWaveSupply(Scenario, *State);
	});
}

// Garrison: the strongpoint dies while defenders load, defenders die before their dig-in timer and after release.
RTS_CRASH_SCENARIO(FPlacementStrongpointGarrison, "Enemy.Placement.Strongpoint.Garrison", EGroup::Enemy,
                   TEXT("loading"), TEXT("digging"), TEXT("released"), TEXT("reinforcer"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	Scenario.Do(TEXT("start strongpoint"), [&Scenario, State] { StartGarrison(Scenario, State); });
	Scenario.KillPoint(TEXT("loading"), [State] { return TArray<AActor*>{State->Strongpoint.Get()}; });
	Scenario.WaitUntil(TEXT("garrison spawned"), [State] { return GetIsGarrisonReady(*State, 3); },
	                   SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("digging"), [State] { return GetDefenders(*State); });
	// The reinforcement spawner can be gone when the losses call it.
	Scenario.KillPoint(TEXT("reinforcer"), [State] { return TArray<AActor*>{State->Spawner.Get()}; });
	// One loss makes the watch release the garrison and call the reinforcements.
	Scenario.Do(TEXT("cause a loss"), [State]
	{
		const TArray<AActor*> Defenders = GetDefenders(*State);
		if (not Defenders.IsEmpty())
		{
			Defenders[0]->Destroy();
		}
	});
	Scenario.Wait(DigInDelaySeconds + 1.f);
	Scenario.Do(TEXT("check reinforcements"), [&Scenario, State]
	{
		if (not Scenario.GetHasKilled() and State->Spawner.IsValid())
		{
			(void)Scenario.Check(State->Spawner->GetIsSpawnerRunning() or State->Spawner->GetSpawnedWaveCount() > 0,
			                     TEXT("reinforcements_called"));
		}
	});
	Scenario.KillPoint(TEXT("released"), [State] { return GetDefenders(*State); });
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("release again"), [&Scenario, State]
	{
		if (State->Strongpoint.IsValid())
		{
			State->Strongpoint->ReleaseGarrisonToEnemyAI();
			State->Strongpoint->CallReinforcements();
			(void)State->Strongpoint->GetAliveDefenderCount();
		}
		RestoreWaveSupply(Scenario, *State);
	});
	Scenario.Wait(SettleSeconds);
}

// Work circuit: the squad or its strongpoint dies while the runner's tick walks and animates it.
RTS_CRASH_SCENARIO(FPlacementStrongpointCircuit, "Enemy.Placement.Strongpoint.WorkCircuit", EGroup::Enemy,
                   TEXT("walking"), TEXT("working"), TEXT("soldiers"), TEXT("strongpoint"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	Scenario.Do(TEXT("start circuit"), [&Scenario, State]
	{
		FEnemyStrongpointPost Post = MakePost(SquadUnit(), FVector::ZeroVector);
		Post.bDigIn = false;
		Post.WorkCircuit.bEnabled = true;
		Post.WorkCircuit.Points = {FVector(CircuitLegLength, 0.f, 0.f), FVector(0.f, CircuitLegLength, 0.f)};
		Post.WorkCircuit.WorkSeconds = CircuitWorkSeconds;
		Post.WorkCircuit.MaxWalkSeconds = CircuitMaxWalkSeconds;
		State->Strongpoint = SpawnStrongpoint(Scenario, {Post}, nullptr);
		if (State->Strongpoint.IsValid())
		{
			State->Strongpoint->SpawnGarrison();
		}
	});
	Scenario.WaitUntil(TEXT("circuit runs"), [State]
	{
		return not State->Strongpoint.IsValid() or State->Strongpoint->GetRunningWorkCircuitCount() > 0;
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("walking"), [State] { return GetDefenders(*State); });
	Scenario.WaitUntil(TEXT("squad works"), [State]
	{
		return not State->Strongpoint.IsValid() or State->Strongpoint->GetWorkingCircuitCount() > 0
			|| GetDefenders(*State).IsEmpty();
	}, CircuitTimeoutSeconds);
	Scenario.KillPoint(TEXT("working"), [State] { return GetDefenders(*State); });
	Scenario.KillPoint(TEXT("soldiers"), [State] { return GetDefenderSoldiers(*State); });
	Scenario.KillPoint(TEXT("strongpoint"), [State] { return TArray<AActor*>{State->Strongpoint.Get()}; });
	Scenario.Wait(CircuitWorkSeconds + 2.f);
}

// Muster: the muster, its owner or a gathering unit dies around the add, arrival and launch timers. About 10 s.
RTS_CRASH_SCENARIO(FPlacementMuster, "Enemy.Placement.Muster.Gather", EGroup::Enemy, TEXT("loading"),
                   TEXT("gathering"), TEXT("owner"), TEXT("full"), TEXT("launched"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	const TSharedRef<TArray<TWeakObjectPtr<AActor>>> Battalion = MakeShared<TArray<TWeakObjectPtr<AActor>>>();
	Scenario.Do(TEXT("start muster"), [&Scenario, State] { StartBattalionMuster(Scenario, State); });
	Scenario.KillPoint(TEXT("loading"), [State] { return TArray<AActor*>{State->Muster.Get()}; });
	Scenario.WaitUntil(TEXT("first unit"), [State]
	{
		return not State->Muster.IsValid() or not GetMusteringUnits(*State).IsEmpty();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("gathering"), [State] { return GetMusteringUnits(*State); });
	Scenario.KillPoint(TEXT("owner"), [State] { return TArray<AActor*>{State->Owner.Get()}; });
	Scenario.WaitUntil(TEXT("battalion full"), [State]
	{
		return not State->Muster.IsValid() or not State->Muster->GetIsMusterRunning()
			|| GetMusteringUnits(*State).Num() >= MusterMaxUnits;
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("full"), [State] { return GetMusteringUnits(*State); });
	Scenario.Do(TEXT("remember battalion"), [State, Battalion]
	{
		Battalion->Append(GetMusteringUnits(*State));
	});
	Scenario.Wait(MusterMaxWaitSeconds + 2.f);
	Scenario.Do(TEXT("check launch"), [&Scenario, State]
	{
		if (not Scenario.GetHasKilled() and State->Muster.IsValid())
		{
			(void)Scenario.Check(State->Muster->GetLaunchedBattalionCount() > 0, TEXT("battalion_launches"));
		}
	});
	Scenario.KillPoint(TEXT("launched"), [Battalion] { return GetAliveActors(*Battalion); });
	Scenario.Wait(2.f * SettleSeconds);
}

// Division army: the owner dies while its units load, units die before and after the handoff to the enemy AI.
RTS_CRASH_SCENARIO(FPlacementDivisionArmy, "Enemy.Placement.DivisionArmy", EGroup::Enemy, TEXT("loading"),
                   TEXT("spawned"), TEXT("handed"))
{
	using namespace Placement::Ground;
	const TSharedRef<FPlacementState> State = MakeShared<FPlacementState>();
	Scenario.Do(TEXT("start army"), [&Scenario, State] { StartDivisionArmy(Scenario, State); });
	Scenario.KillPoint(TEXT("loading"), [State] { return TArray<AActor*>{State->Owner.Get()}; });
	Scenario.WaitUntil(TEXT("army spawned"), [State]
	{
		return not State->Army.IsValid() or State->Army->GetIsArmySpawned();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("spawned"), [State] { return GetArmyUnits(*State); });
	Scenario.Do(TEXT("hand to enemy AI"), [&Scenario, State]
	{
		if (State->Army.IsValid())
		{
			State->Army->SetEnemyController(Scenario.GetEnemy());
		}
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("handed"), [State] { return GetArmyUnits(*State); });
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("count losses"), [State]
	{
		if (State->Army.IsValid())
		{
			(void)State->Army->GetLostUnits();
		}
	});
}

#endif // RTS_WITH_CRASH_SUITE
