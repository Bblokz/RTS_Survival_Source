// Copyright (C) Bas Blokzijl - All rights reserved.

// Skirmish AI crash scenarios: its army (base defence, supply capture, attacks, harvester escorts), the Strike
// Division's opening and the match outcome. Base buildings: SkirmishBaseScenarios.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/Skirmish/HarvesterEscort/SkirmishHarvesterEscortComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.h"
#include "RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Skirmish/SkirmishOutcomeSubsystem.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSCrashSuite::Skirmish::Army
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 SovietPlayer = 3;
	constexpr int32 StrikePlayer = 4;
	constexpr float UnitSpacing = 600.f;
	constexpr float SquadLoadSeconds = 2.f;
	constexpr float AfterKillSeconds = 5.f;
	constexpr float CaptureAfterKillSeconds = 6.f;
	constexpr float DefenseTimeoutSeconds = 25.f;
	constexpr float CaptureTimeoutSeconds = 15.f;
	constexpr float ScoutTimeoutSeconds = 20.f;
	constexpr float AttackTimeoutSeconds = 30.f;
	constexpr float DropStartTimeoutSeconds = 15.f;
	constexpr float DeliveryTimeoutSeconds = 45.f;
	constexpr float StrikeOrderTimeoutSeconds = 10.f;
	constexpr float StrikeTruckTimeoutSeconds = 15.f;
	constexpr float StrikeDeployTimeoutSeconds = 60.f;
	constexpr float StrikeTrainingTimeoutSeconds = 20.f;
	constexpr int32 StrikeTrainingPoints = 40;
	constexpr float KnockoutTimeoutSeconds = 25.f;
	constexpr float ArmedTimeoutSeconds = 5.f;
	// With the squad load wait: the hostiles arrive just before the first base defence think (12 s).
	constexpr float BeforeHostilesSeconds = 9.f;
	constexpr int32 DefenderTanks = 2;
	constexpr int32 DefenderSquads = 2;
	constexpr int32 HostileTanks = 3;
	constexpr int32 HostileSquads = 3;
	constexpr int32 CaptureTanks = 1;
	constexpr int32 CaptureSquads = 2;
	constexpr int32 WaveTanks = 6;
	constexpr int32 HarvesterCount = 2;
	constexpr float EscortRedropSeconds = 1.f;
	constexpr float ChainTimeoutSeconds = 40.f;
	constexpr int32 ChainUnitCount = 4;

	const TCHAR* const SovietTank =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476_Soviet.Rus_Vehicle_T3476_Soviet_C");
	const TCHAR* const SovietSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const SovietHarvester =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker.Rus_Harvester_T34Breaker_C");
	const TCHAR* const NomadTruck =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck.Rus_HQ_Truck_C");
	const TCHAR* const GermanTank =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const GermanSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const GermanStructure =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/SupplyCrane/Ger_Bxp_SupplyCrane.Ger_Bxp_SupplyCrane_C");
	const TCHAR* const SupplyPointClass =
		TEXT("/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/BP_SupplyPoint_TowerCrane.BP_SupplyPoint_TowerCrane_C");
	const TCHAR* const ResourceClasses[] =
	{
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	const FVector ResourceOffsets[] = {FVector(-800.f, -3200.f, 0.f), FVector(800.f, -3200.f, 0.f)};

	/** What one run spawned; shared by its steps. */
	struct FArmyState
	{
		TWeakObjectPtr<ASkirmishEnemyController> Controller;
		TArray<TWeakObjectPtr<AActor>> Own;
		TArray<TWeakObjectPtr<AActor>> Hostiles;
		TWeakObjectPtr<AActor> Target;
		TSet<TWeakObjectPtr<AActor>> ActorsBefore;

		static TArray<AActor*> Alive(const TArray<TWeakObjectPtr<AActor>>& Actors)
		{
			TArray<AActor*> Result;
			for (const TWeakObjectPtr<AActor>& Actor : Actors)
			{
				if (Actor.IsValid())
				{
					Result.Add(Actor.Get());
				}
			}
			return Result;
		}

		TArray<AActor*> ControllerVictim() const { return {Controller.Get()}; }

		template <typename TComponent>
		TComponent* GetComponent() const
		{
			return Controller.IsValid() ? Controller->FindComponentByClass<TComponent>() : nullptr;
		}
	};

	void RememberActors(FScenario& Scenario, FArmyState& State)
	{
		for (TActorIterator<AActor> It(&Scenario.GetWorld()); It; ++It)
		{
			State.ActorsBefore.Add(*It);
		}
	}

	/** Drops, trenches and everything else the AI made that is no unit is handed to the suite for removal. */
	void TrackNewActors(FScenario& Scenario, const FArmyState& State)
	{
		for (TActorIterator<AActor> It(&Scenario.GetWorld()); It; ++It)
		{
			const FString ClassName = It->GetClass()->GetName();
			const bool bIsLeftOver = ClassName.Contains(TEXT("AirDrop")) || ClassName.Contains(TEXT("Trench"));
			if (bIsLeftOver && not State.ActorsBefore.Contains(*It))
			{
				Scenario.Track(*It);
			}
		}
	}

	void SpawnController(FScenario& Scenario, FArmyState& State, const int32 Player, const bool bStrikeDivision)
	{
		const FTransform Transform(FRotator::ZeroRotator, Scenario.GetGround(FVector::ZeroVector));
		ASkirmishEnemyController* Controller = Scenario.GetWorld().SpawnActorDeferred<ASkirmishEnemyController>(
			ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not Scenario.Check(IsValid(Controller), TEXT("skirmish_controller_spawns")))
		{
			return;
		}
		Controller->ConfigureSkirmishPlayer(Player, bStrikeDivision, ESkirmishPersonality::Balanced,
		                                    ESkirmishBuildFocus::Normal);
		Controller->FinishSpawning(Transform);
		Scenario.Track(Controller);
		State.Controller = Controller;
	}

	void SpawnResources(FScenario& Scenario)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(ResourceClasses); ++Index)
		{
			UClass* ResourceClass = LoadClass<AActor>(nullptr, ResourceClasses[Index]);
			if (not Scenario.Check(IsValid(ResourceClass), TEXT("resource_class_loads")))
			{
				continue;
			}
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Scenario.Track(Scenario.GetWorld().SpawnActor<AActor>(
				ResourceClass, Scenario.GetGround(ResourceOffsets[Index]), FRotator::ZeroRotator, Parameters));
		}
	}

	void SpawnRow(FScenario& Scenario, const TCHAR* ClassPath, const int32 Player, const FVector& Offset,
	              const int32 Count, TArray<TWeakObjectPtr<AActor>>& OutUnits)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector Location = Scenario.GetGround(Offset + FVector(0.f, Index * UnitSpacing, 0.f));
			OutUnits.Add(Scenario.SpawnUnit(ClassPath, Player, Location));
		}
	}

	void GiveUnitsToArmy(const FArmyState& State)
	{
		UEnemyDirectControlComponent* DirectControl = State.Controller.IsValid()
			                                              ? State.Controller->GetEnemyDirectControlComponent()
			                                              : nullptr;
		if (not IsValid(DirectControl))
		{
			return;
		}
		for (AActor* Unit : FArmyState::Alive(State.Own))
		{
			DirectControl->RegisterDirectControlUnit(Unit);
		}
	}

	/** A Soviet AI with a small army in its pool. */
	void BuildArmy(FScenario& Scenario, const TSharedRef<FArmyState>& State, const int32 Tanks, const int32 Squads)
	{
		Scenario.Do(TEXT("spawn the AI and its army"), [&Scenario, State, Tanks, Squads]
		{
			RememberActors(Scenario, *State);
			SpawnController(Scenario, *State, SovietPlayer, false);
			SpawnRow(Scenario, SovietTank, SovietPlayer, FVector(900.f, -900.f, 0.f), Tanks, State->Own);
			SpawnRow(Scenario, SovietSquad, SovietPlayer, FVector(1500.f, -900.f, 0.f), Squads, State->Own);
		});
		Scenario.Wait(SquadLoadSeconds);
		Scenario.Do(TEXT("units join the AI's pool"), [State] { GiveUnitsToArmy(*State); });
	}

	void Finish(FScenario& Scenario, const TSharedRef<FArmyState>& State)
	{
		Scenario.Do(TEXT("collect what the AI made"), [&Scenario, State] { TrackNewActors(Scenario, *State); });
	}

	TArray<AActor*> GetCapturers(const FArmyState& State)
	{
		TArray<AActor*> Capturers = FArmyState::Alive(State.Own);
		Capturers.RemoveAll([](const AActor* Unit)
		{
			return not Unit->ActorHasTag(SkirmishSupplyCapture::CapturerTag);
		});
		return Capturers;
	}

	TArray<AActor*> GetStrikeTrucks(const FScenario& Scenario)
	{
		TArray<AActor*> Trucks;
		for (TActorIterator<ANomadicVehicle> It(&Scenario.GetWorld()); It; ++It)
		{
			if (FRTSPlayers::GetOwningPlayerOfActor(*It) == StrikePlayer && not It->IsActorBeingDestroyed())
			{
				Trucks.Add(*It);
			}
		}
		return Trucks;
	}

	bool GetHasDeployedStrikeTruck(const FScenario& Scenario)
	{
		return GetStrikeTrucks(Scenario).ContainsByPredicate([](AActor* Actor)
		{
			return CastChecked<ANomadicVehicle>(Actor)->GetNomadicStatus() == ENomadStatus::Building;
		});
	}

	TArray<AActor*> GetEscorts(const FArmyState& State)
	{
		TArray<AActor*> Escorts;
		const USkirmishHarvesterEscortComponent* Escort = State.GetComponent<USkirmishHarvesterEscortComponent>();
		if (not IsValid(Escort))
		{
			return Escorts;
		}
		for (const FSkirmishHarvesterEscortPair& Pair : Escort->GetPairs())
		{
			if (Pair.Escort.IsValid())
			{
				Escorts.Add(Pair.Escort.Get());
			}
		}
		return Escorts;
	}

	TArray<AActor*> GetGuardedHarvesters(const FArmyState& State)
	{
		TArray<AActor*> Harvesters;
		const USkirmishHarvesterEscortComponent* Escort = State.GetComponent<USkirmishHarvesterEscortComponent>();
		if (not IsValid(Escort))
		{
			return Harvesters;
		}
		for (const FSkirmishHarvesterEscortPair& Pair : Escort->GetPairs())
		{
			if (Pair.Escort.IsValid() && Pair.Harvester.IsValid())
			{
				Harvesters.Add(Pair.Harvester.Get());
			}
		}
		return Harvesters;
	}

	/** A tank or squad of the player that the run did not spawn itself: what a transport delivered. */
	bool GetHasDeliveredUnit(const FScenario& Scenario, const FArmyState& State)
	{
		for (TActorIterator<AActor> It(&Scenario.GetWorld()); It; ++It)
		{
			const bool bIsUnit = It->IsA<ATankMaster>() || It->IsA<ASquadController>();
			if (bIsUnit && FRTSPlayers::GetOwningPlayerOfActor(*It) == SovietPlayer && not State.Own.Contains(*It))
			{
				return true;
			}
		}
		return false;
	}

	/** The Strike Division's own tests set this faction before the AI builds; a faction already chosen stays. */
	void EnsurePlayerFaction(const FScenario& Scenario)
	{
		URTSGameInstance* Instance = Scenario.GetWorld().GetGameInstance<URTSGameInstance>();
		if (IsValid(Instance) && not Instance->GetHasPlayerFaction())
		{
			Instance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
		}
	}

	USkirmishOutcomeSubsystem* GetOutcome(const FScenario& Scenario)
	{
		return Scenario.GetWorld().GetSubsystem<USkirmishOutcomeSubsystem>();
	}

	FSkirmishOutcomePlayerSetup MakeWatched(const int32 Player, const int32 Team, const bool bIsHuman)
	{
		FSkirmishOutcomePlayerSetup Setup;
		Setup.Player = Player;
		Setup.Team = Team;
		Setup.bIsHuman = bIsHuman;
		return Setup;
	}

	/** Player 3 is watched with one production truck and an army; 1 and 4 are never armed, so no match end. */
	void SpawnWatchedMatch(FScenario& Scenario, FArmyState& State)
	{
		RememberActors(Scenario, State);
		SpawnController(Scenario, State, SovietPlayer, false);
		// Its planner would put up new production and keep player 3 in the match: it never gets to think.
		if (USkirmishConstructionComponent* Construction = State.GetComponent<USkirmishConstructionComponent>())
		{
			Scenario.GetWorld().GetTimerManager().ClearAllTimersForObject(Construction);
		}
		State.Target = Scenario.SpawnUnit(NomadTruck, SovietPlayer, Scenario.GetGround(FVector(-1200.f, 0.f, 0.f)));
		SpawnRow(Scenario, SovietTank, SovietPlayer, FVector(900.f, -900.f, 0.f), ChainUnitCount, State.Own);
		SpawnRow(Scenario, SovietSquad, SovietPlayer, FVector(1800.f, -900.f, 0.f), ChainUnitCount, State.Own);
		USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario);
		if (not Scenario.Check(IsValid(Outcome), TEXT("outcome_subsystem")))
		{
			return;
		}
		constexpr int32 HumanTeam = 0;
		constexpr int32 AITeam = 1;
		Outcome->StartWatching({MakeWatched(HumanPlayer, HumanTeam, true), MakeWatched(SovietPlayer, AITeam, false),
			MakeWatched(StrikePlayer, AITeam, false)});
	}
}

using namespace RTSCrashSuite;

// Attackers, defenders and the AI die while the base is on alert (defence, perception and scouting all hold them).
RTS_CRASH_SCENARIO(FSkirmishBaseAlert, "Skirmish.Army.BaseAlert", EGroup::Skirmish,
                   TEXT("attackers"), TEXT("defenders"), TEXT("controller"))
{
	using namespace RTSCrashSuite::Skirmish::Army;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	BuildArmy(Scenario, State, DefenderTanks, DefenderSquads);
	Scenario.Wait(BeforeHostilesSeconds);
	Scenario.Do(TEXT("hostiles arrive"), [&Scenario, State]
	{
		SpawnRow(Scenario, GermanTank, HumanPlayer, FVector(6000.f, -1200.f, 0.f), HostileTanks, State->Hostiles);
		SpawnRow(Scenario, GermanSquad, HumanPlayer, FVector(5400.f, -600.f, 0.f), HostileSquads, State->Hostiles);
	});
	Scenario.WaitUntil(TEXT("base on alert"), [State]
	{
		const USkirmishBaseDefenseComponent* Defense = State->GetComponent<USkirmishBaseDefenseComponent>();
		return IsValid(Defense) && Defense->GetIsBaseUnderAttack();
	}, DefenseTimeoutSeconds);
	Scenario.KillPoint(TEXT("attackers"), [State] { return FArmyState::Alive(State->Hostiles); });
	Scenario.KillPoint(TEXT("defenders"), [State] { return FArmyState::Alive(State->Own); });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(AfterKillSeconds);
	Finish(Scenario, State);
}

// The capturer, the point and the AI die while a unit is assigned to a supply point.
RTS_CRASH_SCENARIO(FSkirmishSupplyCapture, "Skirmish.Army.SupplyCapture", EGroup::Skirmish,
                   TEXT("capturer"), TEXT("point"), TEXT("controller"))
{
	using namespace RTSCrashSuite::Skirmish::Army;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	Scenario.Do(TEXT("place a supply point"), [&Scenario, State]
	{
		UClass* PointClass = LoadClass<ASupplyPoint>(nullptr, SupplyPointClass);
		if (not Scenario.Check(IsValid(PointClass), TEXT("supply_point_class_loads")))
		{
			return;
		}
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		State->Target = Scenario.GetWorld().SpawnActor<AActor>(
			PointClass, Scenario.GetGround(FVector(3500.f, 0.f, 0.f)), FRotator::ZeroRotator, Parameters);
		Scenario.Track(State->Target.Get());
	});
	BuildArmy(Scenario, State, CaptureTanks, CaptureSquads);
	Scenario.WaitUntil(TEXT("a unit is sent to the point"), [State] { return not GetCapturers(*State).IsEmpty(); },
	                   CaptureTimeoutSeconds);
	Scenario.KillPoint(TEXT("capturer"), [State] { return GetCapturers(*State); });
	Scenario.KillPoint(TEXT("point"), [State] { return TArray<AActor*>{State->Target.Get()}; });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(CaptureAfterKillSeconds);
	Finish(Scenario, State);
}

// A known structure and the units die while the AI scouts and after it ordered an attack on the structure.
RTS_CRASH_SCENARIO(FSkirmishAttackWave, "Skirmish.Army.AttackWave", EGroup::Skirmish,
                   TEXT("scouting"), TEXT("target"), TEXT("attackers"), TEXT("controller"))
{
	using namespace RTSCrashSuite::Skirmish::Army;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	Scenario.Do(TEXT("place a hostile structure"), [&Scenario, State]
	{
		State->Target = Scenario.SpawnUnit(GermanStructure, HumanPlayer,
		                                   Scenario.GetGround(FVector(8500.f, 0.f, 0.f)));
	});
	BuildArmy(Scenario, State, WaveTanks, 0);
	Scenario.WaitUntil(TEXT("scout sent"), [State]
	{
		const USkirmishScoutingComponent* Scouting = State->GetComponent<USkirmishScoutingComponent>();
		return IsValid(Scouting) && Scouting->GetScoutMoveCount() > 0;
	}, ScoutTimeoutSeconds);
	Scenario.KillPoint(TEXT("scouting"), [State] { return FArmyState::Alive(State->Own); });
	Scenario.Do(TEXT("one unit looks at the structure"), [&Scenario]
	{
		(void)Scenario.SpawnUnit(SovietSquad, SovietPlayer, Scenario.GetGround(FVector(6800.f, 0.f, 0.f)));
	});
	Scenario.WaitUntil(TEXT("attack ordered"), [State]
	{
		const USkirmishScoutingComponent* Scouting = State->GetComponent<USkirmishScoutingComponent>();
		return not IsValid(Scouting) || Scouting->GetAttackOrderCount() > 0;
	}, AttackTimeoutSeconds);
	Scenario.KillPoint(TEXT("target"), [State] { return TArray<AActor*>{State->Target.Get()}; });
	Scenario.KillPoint(TEXT("attackers"), [State] { return FArmyState::Alive(State->Own); });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(CaptureAfterKillSeconds);
	Finish(Scenario, State);
}

// Harvesters, escorts and the AI die while the escort transport flies and while the escort guards.
RTS_CRASH_SCENARIO(FSkirmishHarvesterEscort, "Skirmish.Army.HarvesterEscort", EGroup::Skirmish,
                   TEXT("harvester_drop_in_flight"), TEXT("controller_drop_in_flight"), TEXT("escort"),
                   TEXT("guarded_harvester"))
{
	using namespace RTSCrashSuite::Skirmish::Army;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	Scenario.Do(TEXT("spawn the AI and two harvesters"), [&Scenario, State]
	{
		RememberActors(Scenario, *State);
		SpawnController(Scenario, *State, SovietPlayer, false);
		SpawnRow(Scenario, SovietHarvester, SovietPlayer, FVector(1200.f, -900.f, 0.f), HarvesterCount, State->Own);
		if (USkirmishHarvesterEscortComponent* Escort = State->GetComponent<USkirmishHarvesterEscortComponent>())
		{
			Escort->SetTestRedropDelay(EscortRedropSeconds);
		}
	});
	Scenario.WaitUntil(TEXT("escort drop started"), [State]
	{
		const USkirmishHarvesterEscortComponent* Escort = State->GetComponent<USkirmishHarvesterEscortComponent>();
		return IsValid(Escort) && Escort->GetDropsStarted() > 0;
	}, DropStartTimeoutSeconds);
	Scenario.KillPoint(TEXT("harvester_drop_in_flight"), [State] { return FArmyState::Alive(State->Own); });
	Scenario.KillPoint(TEXT("controller_drop_in_flight"), [State] { return State->ControllerVictim(); });
	Scenario.WaitUntil(TEXT("escort delivered"), [&Scenario, State]
	{
		const USkirmishHarvesterEscortComponent* Escort = State->GetComponent<USkirmishHarvesterEscortComponent>();
		if (not IsValid(Escort))
		{
			return GetHasDeliveredUnit(Scenario, *State);
		}
		return not GetEscorts(*State).IsEmpty() || (Scenario.GetHasKilled() && Escort->GetEscortsDelivered() > 0);
	}, DeliveryTimeoutSeconds);
	Scenario.KillPoint(TEXT("escort"), [State] { return GetEscorts(*State); });
	Scenario.KillPoint(TEXT("guarded_harvester"), [State] { return GetGuardedHarvesters(*State); });
	Scenario.Wait(AfterKillSeconds);
	Finish(Scenario, State);
}

// The Strike Division AI and its HQ truck die while the HQ is ordered, on its way or unpacking, and while it trains.
RTS_CRASH_SCENARIO(FSkirmishStrikeOpening, "Skirmish.Army.StrikeOpening", EGroup::Skirmish,
                   TEXT("controller_ordering"), TEXT("hq_truck"), TEXT("hq_training"), TEXT("controller_training"))
{
	using namespace RTSCrashSuite::Skirmish::Army;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	Scenario.Do(TEXT("spawn the Strike Division AI"), [&Scenario, State]
	{
		RememberActors(Scenario, *State);
		EnsurePlayerFaction(Scenario);
		SpawnResources(Scenario);
		SpawnController(Scenario, *State, StrikePlayer, true);
	});
	Scenario.WaitUntil(TEXT("HQ ordered"), [&Scenario, State]
	{
		// A class that is already loaded spawns within the order, so the truck is proof too.
		const UStrikeDivisionSkirmishComponent* Strike = State->GetComponent<UStrikeDivisionSkirmishComponent>();
		return not GetStrikeTrucks(Scenario).IsEmpty()
			|| (IsValid(Strike) && not Strike->DescribeOrders().Contains(TEXT("building=none")));
	}, StrikeOrderTimeoutSeconds);
	Scenario.KillPoint(TEXT("controller_ordering"), [State] { return State->ControllerVictim(); });
	Scenario.WaitUntil(TEXT("HQ truck exists"), [&Scenario, State]
	{
		return not State->Controller.IsValid() || not GetStrikeTrucks(Scenario).IsEmpty();
	}, StrikeTruckTimeoutSeconds);
	Scenario.KillPoint(TEXT("hq_truck"), [&Scenario] { return GetStrikeTrucks(Scenario); });
	Scenario.WaitUntil(TEXT("HQ deployed"), [&Scenario, State]
	{
		return not State->Controller.IsValid() || GetStrikeTrucks(Scenario).IsEmpty()
			|| GetHasDeployedStrikeTruck(Scenario);
	}, StrikeDeployTimeoutSeconds);
	Scenario.Do(TEXT("training points"), [State]
	{
		UEnemyStrategicAIComponent* Strategy = State->Controller.IsValid()
			                                       ? State->Controller->GetEnemyStrategicAIComponent()
			                                       : nullptr;
		if (IsValid(Strategy))
		{
			Strategy->AddBonusTrainingPoints(StrikeTrainingPoints);
		}
	});
	Scenario.WaitUntil(TEXT("HQ is training"), [&Scenario, State]
	{
		const UStrikeDivisionSkirmishComponent* Strike = State->GetComponent<UStrikeDivisionSkirmishComponent>();
		return not IsValid(Strike) || GetStrikeTrucks(Scenario).IsEmpty()
			|| not Strike->DescribeOrders().Contains(TEXT("training=none"));
	}, StrikeTrainingTimeoutSeconds);
	Scenario.KillPoint(TEXT("hq_training"), [&Scenario] { return GetStrikeTrucks(Scenario); });
	Scenario.KillPoint(TEXT("controller_training"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(CaptureAfterKillSeconds);
	Finish(Scenario, State);
}

// A knocked-out AI's self-destruct chain runs over actors that die under it.
RTS_CRASH_SCENARIO(FSkirmishOutcomeChain, "Skirmish.Army.OutcomeSelfDestruct", EGroup::Skirmish,
                   TEXT("production"), TEXT("during_warning"), TEXT("during_chain"))
{
	using namespace RTSCrashSuite::Skirmish::Army;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	Scenario.Do(TEXT("start a watched match"), [&Scenario, State] { SpawnWatchedMatch(Scenario, *State); });
	Scenario.Wait(SquadLoadSeconds);
	Scenario.WaitUntil(TEXT("player 3 armed"), [&Scenario]
	{
		const USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario);
		return IsValid(Outcome) && Outcome->GetIsPlayerArmed(SovietPlayer);
	}, ArmedTimeoutSeconds);
	Scenario.KillPoint(TEXT("production"), [State] { return TArray<AActor*>{State->Target.Get()}; });
	Scenario.Do(TEXT("player 3 loses its production"), [State]
	{
		if (AActor* Truck = State->Target.Get())
		{
			Truck->Destroy();
		}
	});
	Scenario.WaitUntil(TEXT("player 3 knocked out"), [&Scenario]
	{
		const USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario);
		return IsValid(Outcome) && Outcome->GetIsPlayerKnockedOut(SovietPlayer);
	}, KnockoutTimeoutSeconds);
	Scenario.KillPoint(TEXT("during_warning"), [State] { return FArmyState::Alive(State->Own); });
	const TSharedRef<int32> OwnedBeforeChain = MakeShared<int32>(0);
	Scenario.Do(TEXT("count what the chain will destroy"), [&Scenario, OwnedBeforeChain]
	{
		if (const USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario))
		{
			*OwnedBeforeChain = Outcome->GetLivingOwnedActors(SovietPlayer).Num();
		}
	});
	Scenario.WaitUntil(TEXT("chain is destroying"), [&Scenario, OwnedBeforeChain]
	{
		const USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario);
		return not IsValid(Outcome) || Outcome->GetLivingOwnedActors(SovietPlayer).Num() < *OwnedBeforeChain
			|| (Scenario.GetHasKilled() && *OwnedBeforeChain == 0);
	}, ChainTimeoutSeconds);
	Scenario.KillPoint(TEXT("during_chain"), [&Scenario]
	{
		const USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario);
		return IsValid(Outcome) ? Outcome->GetLivingOwnedActors(SovietPlayer) : TArray<AActor*>();
	});
	Scenario.WaitUntil(TEXT("chain finished"), [&Scenario]
	{
		const USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario);
		return not IsValid(Outcome) || not Outcome->GetIsSelfDestructRunning(SovietPlayer);
	}, ChainTimeoutSeconds);
	Scenario.Do(TEXT("stop judging the match"), [&Scenario]
	{
		if (USkirmishOutcomeSubsystem* Outcome = GetOutcome(Scenario))
		{
			Scenario.GetWorld().GetTimerManager().ClearAllTimersForObject(Outcome);
		}
	});
	Finish(Scenario, State);
}

#endif // RTS_WITH_CRASH_SUITE
