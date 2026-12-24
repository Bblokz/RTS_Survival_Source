// Copyright (C) Bas Blokzijl - All rights reserved.

// Skirmish AI crash scenarios: its base (construction, crane queue, trainers, refinery, air drop field, cold mortar,
// defence lines). Army and match: SkirmishScenarios.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"
#include "RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishColdMortarComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace RTSCrashSuite::Skirmish::Base
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 SovietPlayer = 3;
	constexpr int32 BuildingPoints = 200;
	constexpr int32 TrainingCost = 1;
	constexpr int32 QueuedJobs = 3;
	constexpr float FastTrainingTimeMlt = 0.05f;
	constexpr float BeginPlaySeconds = 1.5f;
	constexpr float RefineryTrainingTimeoutSeconds = 10.f;
	constexpr float AfterKillSeconds = 5.f;
	constexpr float ConstructionTimeoutSeconds = 12.f;
	constexpr float CraneTimeoutSeconds = 18.f;
	constexpr float TrainedTimeoutSeconds = 15.f;
	constexpr float HarvesterTrainSeconds = 2.f;
	constexpr float HarvesterTimeoutSeconds = 15.f;
	constexpr int32 RefineryStock = 300;
	constexpr float HarvestSeconds = 3.f;
	constexpr float DropInterval = 2.f;
	constexpr float DropTimeoutSeconds = 12.f;
	// A paratroop run lasts until its bomber has left the map: often more than 45 s.
	constexpr float DropDeliveryTimeoutSeconds = 90.f;
	constexpr float MortarTestDelaySeconds = 1.f;
	constexpr float MortarTimeoutSeconds = 12.f;
	constexpr float MortarAfterKillSeconds = 3.f;
	constexpr float TrenchTimeoutSeconds = 25.f;
	constexpr float SightingTimeoutSeconds = 20.f;
	constexpr float DiggingSeconds = 4.f;
	constexpr int32 MaxRefineryHarvesters = 2;

	const TCHAR* const Barracks =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Rus_Building_Barracks.Rus_Building_Barracks_C");
	const TCHAR* const LargeTent =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Rus_Building_LargeTent.Rus_Building_LargeTent_C");
	const TCHAR* const Factory =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Rus_Building_Factory.Rus_Building_Factory_C");
	const TCHAR* const Refinery =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietRefinery/Rus_Building_SovietRefinery_G2.Rus_Building_SovietRefinery_G2_C");
	const TCHAR* const PlannerBarracks =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Rus_Building_Barracks_Concrete.Rus_Building_Barracks_Concrete_C");
	const TCHAR* const PlannerFactory =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Rus_Building_Factory_Concrete.Rus_Building_Factory_Concrete_C");
	const TCHAR* const PlannerRefinery =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietRefinery/Rus_Building_SovietRefinery_G2_Concrete.Rus_Building_SovietRefinery_G2_Concrete_C");
	const TCHAR* const Crane =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/ConstructionCrane/Rus_Bxp_ConstructionCrane_Concrete.Rus_Bxp_ConstructionCrane_Concrete_C");
	const TCHAR* const DropField =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/AirDropField/Rus_Bxp_AirDropField_Concrete.Rus_Bxp_AirDropField_Concrete_C");
	const TCHAR* const ColdMortar =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/ColdMortar/Rus_Bxp_ColdMortar_Concrete.Rus_Bxp_ColdMortar_Concrete_C");
	const TCHAR* const SovietSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const GermanStructure =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/SupplyCrane/Ger_Bxp_SupplyCrane.Ger_Bxp_SupplyCrane_C");
	const TCHAR* const ResourceClasses[] =
	{
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	const FVector ResourceOffsets[] = {FVector(-800.f, -3200.f, 0.f), FVector(800.f, -3200.f, 0.f)};

	/** Shortens the Cold Mortar's first strike delay for one run; puts it back when the run's state goes. */
	struct FMortarDelayOverride
	{
		const float Saved;

		explicit FMortarDelayOverride(const float TestDelay)
			: Saved(GetDefault<UFreezeStrikeSettings>()->SkirmishMortarFirstStrikeDelaySeconds)
		{
			GetMutableDefault<UFreezeStrikeSettings>()->SkirmishMortarFirstStrikeDelaySeconds = TestDelay;
		}

		~FMortarDelayOverride()
		{
			if (UObjectInitialized())
			{
				GetMutableDefault<UFreezeStrikeSettings>()->SkirmishMortarFirstStrikeDelaySeconds = Saved;
			}
		}
	};

	/** What one run spawned; shared by its steps and by the trainer's observer. */
	struct FBaseState
	{
		TWeakObjectPtr<ASkirmishEnemyController> Controller;
		TWeakObjectPtr<AActor> First;
		TWeakObjectPtr<AActor> Second;
		TWeakObjectPtr<AActor> Third;
		TArray<TWeakObjectPtr<AActor>> TrainedUnits;
		TSet<TWeakObjectPtr<AActor>> ActorsBefore;
		TUniquePtr<FMortarDelayOverride> MortarDelay;

		TArray<AActor*> ControllerVictim() const { return {Controller.Get()}; }
		TArray<AActor*> Buildings() const { return {First.Get(), Second.Get(), Third.Get()}; }

		UEnemyStrategicAIComponent* GetStrategy() const
		{
			return Controller.IsValid() ? Controller->GetEnemyStrategicAIComponent() : nullptr;
		}

		template <typename TComponent>
		TComponent* GetControllerComponent() const
		{
			return Controller.IsValid() ? Controller->FindComponentByClass<TComponent>() : nullptr;
		}
	};

	template <typename TComponent>
	TComponent* FindOn(const TWeakObjectPtr<AActor>& Actor)
	{
		return Actor.IsValid() ? Actor->FindComponentByClass<TComponent>() : nullptr;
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

	void SpawnController(FScenario& Scenario, FBaseState& State)
	{
		for (TActorIterator<AActor> It(&Scenario.GetWorld()); It; ++It)
		{
			State.ActorsBefore.Add(*It);
		}
		const FTransform Transform(FRotator::ZeroRotator, Scenario.GetGround(FVector::ZeroVector));
		ASkirmishEnemyController* Controller = Scenario.GetWorld().SpawnActorDeferred<ASkirmishEnemyController>(
			ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not Scenario.Check(IsValid(Controller), TEXT("skirmish_controller_spawns")))
		{
			return;
		}
		Controller->ConfigureSkirmishPlayer(SovietPlayer, false, ESkirmishPersonality::Balanced,
		                                    ESkirmishBuildFocus::Normal);
		Controller->FinishSpawning(Transform);
		Scenario.Track(Controller);
		State.Controller = Controller;
	}

	AActor* SpawnBuilding(FScenario& Scenario, const TCHAR* ClassPath, const FVector& Offset,
	                      const int32 Player = SovietPlayer)
	{
		return Scenario.SpawnUnit(ClassPath, Player, Scenario.GetGround(Offset));
	}

	/** Drops, trenches, wrecks and shells are no units: they are handed to the suite for removal. */
	void Finish(FScenario& Scenario, const TSharedRef<FBaseState>& State)
	{
		Scenario.Do(TEXT("collect what the AI made"), [&Scenario, State]
		{
			for (TActorIterator<AActor> It(&Scenario.GetWorld()); It; ++It)
			{
				const FString ClassName = It->GetClass()->GetName();
				const bool bIsLeftOver = ClassName.Contains(TEXT("AirDrop")) || ClassName.Contains(TEXT("Trench"))
					|| ClassName.Contains(TEXT("StaticMeshActor")) || ClassName.Contains(TEXT("ColdMortar"))
					|| ClassName.Contains(TEXT("RadixiteNuke"));
				if (bIsLeftOver && not State->ActorsBefore.Contains(*It))
				{
					Scenario.Track(*It);
				}
			}
		});
	}

	TArray<AActor*> GetConstructionSites(const FScenario& Scenario)
	{
		TArray<AActor*> Sites;
		for (TActorIterator<ABuildingExpansion> It(&Scenario.GetWorld()); It; ++It)
		{
			if (It->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild
				&& FRTSPlayers::GetOwningPlayerOfActor(*It) == SovietPlayer)
			{
				Sites.Add(*It);
			}
		}
		return Sites;
	}

	void GiveBuildingPoints(const FBaseState& State)
	{
		if (UEnemyStrategicAIComponent* Strategy = State.GetStrategy())
		{
			Strategy->AddBuildingPoints(BuildingPoints);
		}
	}

	/** Queues jobs directly on the building, and remembers every unit it hands out. */
	void QueueJobs(FScenario& Scenario, const TSharedRef<FBaseState>& State, const TWeakObjectPtr<AActor>& Building,
	               const FTrainingOption& Option)
	{
		UEnemyBuildingTrainerComponent* Trainer = FindOn<UEnemyBuildingTrainerComponent>(Building);
		if (not Scenario.Check(IsValid(Trainer), TEXT("building_has_trainer")))
		{
			return;
		}
		Trainer->TrainingTimeMlt = FastTrainingTimeMlt;
		Trainer->OnTrainingEventNative.AddLambda(
			[State](const EEnemyBuildingTrainingEvent Event, const FTrainingOption&, AActor* Unit, float)
			{
				if (Event == EEnemyBuildingTrainingEvent::Finished)
				{
					State->TrainedUnits.Add(Unit);
				}
			});
		for (int32 Job = 0; Job < QueuedJobs; ++Job)
		{
			(void)Scenario.Check(Trainer->EnqueueTraining(Option, TrainingCost, State->GetStrategy()),
			                     TEXT("job_is_queued"));
		}
	}

	TArray<AActor*> GetTrainedUnits(const FBaseState& State)
	{
		TArray<AActor*> Units;
		for (const TWeakObjectPtr<AActor>& Unit : State.TrainedUnits)
		{
			if (Unit.IsValid())
			{
				Units.Add(Unit.Get());
			}
		}
		return Units;
	}

	TArray<AActor*> GetRefineryHarvesters(const FBaseState& State)
	{
		const USovietRefineryComponent* Component = FindOn<USovietRefineryComponent>(State.First);
		return IsValid(Component) ? Component->GetHarvesters() : TArray<AActor*>();
	}

	void SetupRefinery(FScenario& Scenario, FBaseState& State)
	{
		SpawnResources(Scenario);
		SpawnController(Scenario, State);
		State.First = SpawnBuilding(Scenario, Refinery, FVector(1800.f, 0.f, 0.f));
		USovietRefineryComponent* Component = FindOn<USovietRefineryComponent>(State.First);
		if (not Scenario.Check(IsValid(Component), TEXT("refinery_component")))
		{
			return;
		}
		Component->MapTest_SetHarvesterTrainSeconds(HarvesterTrainSeconds);
		Component->MapTest_SetMaxHarvestersOverride(MaxRefineryHarvesters);
	}

	void SpawnDropField(FScenario& Scenario, FBaseState& State)
	{
		SpawnController(Scenario, State);
		State.First = SpawnBuilding(Scenario, DropField, FVector(2000.f, 0.f, 0.f));
		UAirDropFieldComponent* Field = FindOn<UAirDropFieldComponent>(State.First);
		if (not Scenario.Check(IsValid(Field), TEXT("air_drop_field_component")))
		{
			return;
		}
		Field->SetTestDropInterval(DropInterval);
	}
}

using namespace RTSCrashSuite;

// The AI's own planner builds; the site and then the AI die while the structure rises.
RTS_CRASH_SCENARIO(FSkirmishConstruction, "Skirmish.Base.Construction", EGroup::Skirmish,
                   TEXT("site"), TEXT("controller"))
{
	using namespace RTSCrashSuite::Skirmish::Base;
	const TSharedRef<FBaseState> State = MakeShared<FBaseState>();
	Scenario.Do(TEXT("spawn the AI"), [&Scenario, State]
	{
		SpawnResources(Scenario);
		SpawnController(Scenario, *State);
		GiveBuildingPoints(*State);
	});
	Scenario.WaitUntil(TEXT("a structure is being built"),
	                   [&Scenario] { return not GetConstructionSites(Scenario).IsEmpty(); }, ConstructionTimeoutSeconds);
	Scenario.KillPoint(TEXT("site"), [&Scenario] { return GetConstructionSites(Scenario); });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(AfterKillSeconds);
	Finish(Scenario, State);
}

// The crane, its site and the AI die while the crane's own queue builds.
RTS_CRASH_SCENARIO(FSkirmishCraneQueue, "Skirmish.Base.CraneQueue", EGroup::Skirmish,
                   TEXT("crane"), TEXT("sites"), TEXT("controller"))
{
	using namespace RTSCrashSuite::Skirmish::Base;
	const TSharedRef<FBaseState> State = MakeShared<FBaseState>();
	Scenario.Do(TEXT("spawn the AI with a crane"), [&Scenario, State]
	{
		SpawnResources(Scenario);
		SpawnController(Scenario, *State);
		State->First = SpawnBuilding(Scenario, Crane, FVector(-1800.f, 1200.f, 0.f));
		State->Second = SpawnBuilding(Scenario, PlannerBarracks, FVector(1500.f, 1500.f, 0.f));
		GiveBuildingPoints(*State);
	});
	Scenario.WaitUntil(TEXT("crane queue builds"), [State]
	{
		const USkirmishConstructionComponent* Construction =
			State->GetControllerComponent<USkirmishConstructionComponent>();
		return IsValid(Construction) && Construction->GetIsCraneQueueBusy();
	}, CraneTimeoutSeconds);
	Scenario.KillPoint(TEXT("crane"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.KillPoint(TEXT("sites"), [&Scenario] { return GetConstructionSites(Scenario); });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(AfterKillSeconds);
	Finish(Scenario, State);
}

// Barracks, factory and the AI die with jobs queued; the trained unit dies the moment it is handed to the AI.
RTS_CRASH_SCENARIO(FSkirmishTrainers, "Skirmish.Base.Trainers", EGroup::Skirmish,
                   TEXT("trainers"), TEXT("controller"), TEXT("trained_unit"), TEXT("trainers_next_job"))
{
	using namespace RTSCrashSuite::Skirmish::Base;
	const TSharedRef<FBaseState> State = MakeShared<FBaseState>();
	Scenario.Do(TEXT("spawn the AI with trainers"), [&Scenario, State]
	{
		SpawnController(Scenario, *State);
		State->First = SpawnBuilding(Scenario, Barracks, FVector(1500.f, -1500.f, 0.f));
		State->Second = SpawnBuilding(Scenario, Factory, FVector(1500.f, 2000.f, 0.f));
		// Shows the squad it trains, loaded asynchronously.
		State->Third = SpawnBuilding(Scenario, LargeTent, FVector(-2500.f, 0.f, 0.f));
	});
	Scenario.Wait(BeginPlaySeconds);
	Scenario.Do(TEXT("queue squads and tanks"), [&Scenario, State]
	{
		const FTrainingOption Squad(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
		const FTrainingOption Tank(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_76));
		QueueJobs(Scenario, State, State->First, Squad);
		QueueJobs(Scenario, State, State->Second, Tank);
		QueueJobs(Scenario, State, State->Third, Squad);
	});
	Scenario.KillPoint(TEXT("trainers"), [State] { return State->Buildings(); });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.WaitUntil(TEXT("a unit is trained"), [State]
	{
		return not GetTrainedUnits(*State).IsEmpty() || not State->Controller.IsValid();
	}, TrainedTimeoutSeconds);
	Scenario.KillPoint(TEXT("trained_unit"), [State] { return GetTrainedUnits(*State); });
	Scenario.KillPoint(TEXT("trainers_next_job"), [State] { return State->Buildings(); });
	Scenario.Wait(AfterKillSeconds);
	Finish(Scenario, State);
}

// The refinery, its harvesters and the AI die while a harvester trains and while harvesters and stock are out.
RTS_CRASH_SCENARIO(FSkirmishRefinery, "Skirmish.Base.Refinery", EGroup::Skirmish,
                   TEXT("refinery_training"), TEXT("controller_training"), TEXT("harvester"),
                   TEXT("refinery_working"))
{
	using namespace RTSCrashSuite::Skirmish::Base;
	const TSharedRef<FBaseState> State = MakeShared<FBaseState>();
	Scenario.Do(TEXT("spawn the AI with a refinery"), [&Scenario, State] { SetupRefinery(Scenario, *State); });
	Scenario.WaitUntil(TEXT("a harvester is training"), [State]
	{
		const USovietRefineryComponent* Component = FindOn<USovietRefineryComponent>(State->First);
		float Fill = 0.f;
		return IsValid(Component) && Component->MapTest_GetTrainingProgress(Fill);
	}, RefineryTrainingTimeoutSeconds);
	Scenario.KillPoint(TEXT("refinery_training"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.KillPoint(TEXT("controller_training"), [State] { return State->ControllerVictim(); });
	Scenario.WaitUntil(TEXT("harvester rolled out"), [State]
	{
		return not State->First.IsValid() || not GetRefineryHarvesters(*State).IsEmpty();
	}, HarvesterTimeoutSeconds);
	Scenario.Do(TEXT("fill the stock"), [State]
	{
		if (USovietRefineryComponent* Component = FindOn<USovietRefineryComponent>(State->First))
		{
			Component->MapTest_AddStock(ERTSResourceType::Resource_Radixite, RefineryStock);
			Component->MapTest_AddStock(ERTSResourceType::Resource_Metal, RefineryStock);
		}
	});
	Scenario.KillPoint(TEXT("harvester"), [State] { return GetRefineryHarvesters(*State); });
	Scenario.Wait(HarvestSeconds);
	Scenario.KillPoint(TEXT("refinery_working"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.Wait(AfterKillSeconds);
	Finish(Scenario, State);
}

// The field and the AI die while the transport flies; the field dies again after the units landed.
RTS_CRASH_SCENARIO(FSkirmishAirDropField, "Skirmish.Base.AirDropField", EGroup::Skirmish,
                   TEXT("field_in_flight"), TEXT("controller_in_flight"), TEXT("field_delivered"))
{
	using namespace RTSCrashSuite::Skirmish::Base;
	const TSharedRef<FBaseState> State = MakeShared<FBaseState>();
	Scenario.Do(TEXT("spawn the AI with a drop field"), [&Scenario, State] { SpawnDropField(Scenario, *State); });
	Scenario.WaitUntil(TEXT("drop in flight"), [State]
	{
		const UAirDropFieldComponent* Field = FindOn<UAirDropFieldComponent>(State->First);
		return IsValid(Field) && Field->GetIsDropInFlight();
	}, DropTimeoutSeconds);
	Scenario.KillPoint(TEXT("field_in_flight"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.KillPoint(TEXT("controller_in_flight"), [State] { return State->ControllerVictim(); });
	Scenario.WaitUntil(TEXT("drop finished"), [State]
	{
		const UAirDropFieldComponent* Field = FindOn<UAirDropFieldComponent>(State->First);
		return not IsValid(Field) || Field->GetDropsFinished() > 0;
	}, DropDeliveryTimeoutSeconds);
	Scenario.KillPoint(TEXT("field_delivered"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.Wait(AfterKillSeconds);
	Finish(Scenario, State);
}

// The mortar, its target and the AI die right after a strike left the barrel; a new mortar then replaces the wreck.
RTS_CRASH_SCENARIO(FSkirmishColdMortar, "Skirmish.Base.ColdMortar", EGroup::Skirmish,
                   TEXT("mortar"), TEXT("target"), TEXT("controller"))
{
	using namespace RTSCrashSuite::Skirmish::Base;
	const TSharedRef<FBaseState> State = MakeShared<FBaseState>();
	Scenario.Do(TEXT("spawn the AI, its mortar and a target"), [&Scenario, State]
	{
		State->MortarDelay = MakeUnique<FMortarDelayOverride>(MortarTestDelaySeconds);
		SpawnController(Scenario, *State);
		State->First = SpawnBuilding(Scenario, ColdMortar, FVector(-1800.f, 0.f, 0.f));
		State->Second = SpawnBuilding(Scenario, GermanStructure, FVector(4500.f, 0.f, 0.f), HumanPlayer);
	});
	Scenario.WaitUntil(TEXT("a strike is fired"), [State]
	{
		const USkirmishColdMortarComponent* Mortar = State->GetControllerComponent<USkirmishColdMortarComponent>();
		return IsValid(Mortar) && Mortar->GetStrikesFired() > 0;
	}, MortarTimeoutSeconds);
	Scenario.KillPoint(TEXT("mortar"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.KillPoint(TEXT("target"), [State] { return TArray<AActor*>{State->Second.Get()}; });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(MortarAfterKillSeconds);
	Scenario.Do(TEXT("a new mortar goes up"), [&Scenario, State]
	{
		State->Third = SpawnBuilding(Scenario, ColdMortar, FVector(-1800.f, 500.f, 0.f));
	});
	Scenario.Wait(MortarAfterKillSeconds);
	Scenario.Do(TEXT("restore the mortar delay"), [State] { State->MortarDelay.Reset(); });
	Finish(Scenario, State);
}

// The base the defence lines surround, and the AI, die once a trench of its lines is being dug.
RTS_CRASH_SCENARIO(FSkirmishDefenseLines, "Skirmish.Base.DefenseLines", EGroup::Skirmish,
                   TEXT("buildings"), TEXT("controller"))
{
	using namespace RTSCrashSuite::Skirmish::Base;
	const TSharedRef<FBaseState> State = MakeShared<FBaseState>();
	// Lines face the threats known when a site is first planned (no other side starts on this map), and a plan stands
	// for 45 s: the enemy is seen before there is a base to plan.
	Scenario.Do(TEXT("spawn the AI, an enemy structure and who sees it"), [&Scenario, State]
	{
		SpawnResources(Scenario);
		SpawnController(Scenario, *State);
		// Its planner would put its own structures where the base below goes: it never gets to think.
		if (USkirmishConstructionComponent* Construction =
			State->GetControllerComponent<USkirmishConstructionComponent>())
		{
			Scenario.GetWorld().GetTimerManager().ClearAllTimersForObject(Construction);
		}
		(void)SpawnBuilding(Scenario, GermanStructure, FVector(8500.f, 0.f, 0.f), HumanPlayer);
		(void)Scenario.SpawnUnit(SovietSquad, SovietPlayer, Scenario.GetGround(FVector(6800.f, 0.f, 0.f)));
	});
	Scenario.WaitUntil(TEXT("the enemy structure is known"), [State]
	{
		const USkirmishScoutingComponent* Scouting = State->GetControllerComponent<USkirmishScoutingComponent>();
		return IsValid(Scouting) && not Scouting->GetKnownHostileStructureLocations().IsEmpty();
	}, SightingTimeoutSeconds);
	Scenario.Do(TEXT("the core base stands"), [&Scenario, State]
	{
		State->First = SpawnBuilding(Scenario, PlannerBarracks, FVector(1800.f, -2000.f, 0.f));
		State->Second = SpawnBuilding(Scenario, PlannerFactory, FVector(1800.f, 2200.f, 0.f));
		State->Third = SpawnBuilding(Scenario, PlannerRefinery, FVector(-4000.f, -500.f, 0.f));
	});
	Scenario.WaitUntil(TEXT("a trench is being dug"), [State]
	{
		const USkirmishDefenseLineComponent* Lines = State->GetControllerComponent<USkirmishDefenseLineComponent>();
		return IsValid(Lines) && Lines->GetDugMetres() > 0.f;
	}, TrenchTimeoutSeconds);
	Scenario.Wait(DiggingSeconds);
	Scenario.KillPoint(TEXT("buildings"), [State] { return State->Buildings(); });
	Scenario.KillPoint(TEXT("controller"), [State] { return State->ControllerVictim(); });
	Scenario.Wait(AfterKillSeconds + DiggingSeconds);
	Finish(Scenario, State);
}

#endif // RTS_WITH_CRASH_SUITE
