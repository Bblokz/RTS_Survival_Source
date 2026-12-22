// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseCommanderMission/DontLoseCommanderMission.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.h"
#include "RTS_Survival/Missions/MissionClasses/MoveCamera/MoveCameraMission.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/MissionTrigger/KillActorsTrigger/KillActorsMissionTrigger.h"
#include "RTS_Survival/Missions/MissionTrigger/PlayerUnitsNearTrigger/PlayerUnitsNearMissionTrigger.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSCrashSuite::Missions
{
	const TCHAR* const PanzerPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1.Ger_Vehicle_PanzerIV_F1_C");
	const TCHAR* const MauserPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const MosinPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const PakSquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Ger_SquadTW_Pak40_75MM.Ger_SquadTW_Pak40_75MM_C");
	const TCHAR* const HqTruckPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const TCHAR* const BarrelPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Airport/BP_Airport_Dest_BarrelStack.BP_Airport_Dest_BarrelStack_C");
	const TCHAR* const ScavPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/Radixite/BP_ScavObj_RadixiteTank.BP_ScavObj_RadixiteTank_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float UnitSpacing = 600.f;
	constexpr float EnemyDistance = 3500.f;
	constexpr float TrackingInterval = 0.2f;
	constexpr float ShortSeconds = 0.5f;
	constexpr float MediumSeconds = 1.5f;
	constexpr float LongSeconds = 3.f;
	constexpr float SpawnTimeoutSeconds = 20.f;
	constexpr float SpawnDelaySeconds = 1.f;
	constexpr float NeverSeconds = 1000000.f;
	constexpr float TriggerAreaScale = 30.f;
	constexpr float TriggerCallbackDelay = 0.1f;
	constexpr float NearRadius = 3000.f;
	constexpr int32 WaveSupply = 500;
	constexpr int32 CallbackId = 7;
	const FName CentreTag(TEXT("CrashSuiteCentre"));

	struct FState
	{
		TWeakObjectPtr<AMissionManager> Manager;
		TWeakObjectPtr<UMissionBase> Mission;
		TWeakObjectPtr<UMissionBase> Follower;
		TArray<TWeakObjectPtr<AActor>> Units;
		TArray<TWeakObjectPtr<AActor>> Others;
	};
	using FStateRef = TSharedRef<FState>;

	TArray<AActor*> Alive(const TArray<TWeakObjectPtr<AActor>>& Actors)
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

	TArray<AActor*> WorldUnits(UWorld& World)
	{
		TArray<AActor*> Result;
		for (TActorIterator<ATankMaster> It(&World); It; ++It)
		{
			Result.Add(*It);
		}
		for (TActorIterator<ASquadController> It(&World); It; ++It)
		{
			Result.Add(*It);
		}
		return Result;
	}

	void Spawn(FScenario& Scenario, TArray<TWeakObjectPtr<AActor>>& Into, const TCHAR* Path, const int32 Player,
	           const FVector& Offset)
	{
		AActor* const Unit = Scenario.SpawnUnit(Path, Player, Scenario.GetGround(Offset));
		if (Scenario.Check(IsValid(Unit), TEXT("unit_spawns")))
		{
			Into.Add(Unit);
		}
	}

	template <typename TMission = UMoveCameraMission>
	TMission* MakeMission(AMissionManager* Manager)
	{
		TMission* const Mission = NewObject<TMission>(Manager);
		Mission->bHideObjectivePlate = true;
		return Mission;
	}

	AMissionManager* FindManager(FScenario& Scenario, const FStateRef& State)
	{
		TActorIterator<AMissionManager> It(&Scenario.GetWorld());
		AMissionManager* const Manager = It ? *It : nullptr;
		State->Manager = Manager;
		(void)Scenario.Check(IsValid(Manager), TEXT("map_has_mission_manager"));
		return Manager;
	}

	void Activate(FScenario& Scenario, const FStateRef& State, UMissionBase* Mission)
	{
		AMissionManager* const Manager = State->Manager.Get();
		if (not IsValid(Manager) || not IsValid(Mission))
		{
			return;
		}
		State->Mission = Mission;
		Manager->ActivateNewMission(Mission);
		(void)Scenario.Check(Manager->GetActiveMissions().Contains(Mission), TEXT("mission_active"));
	}

	void StartHost(FScenario& Scenario, const FStateRef& State)
	{
		AMissionManager* const Manager = FindManager(Scenario, State);
		if (not IsValid(Manager))
		{
			return;
		}
		Activate(Scenario, State, MakeMission(Manager));
	}

	/** Missions stay on the shared manager between runs, so every scenario ends what it started. */
	void EndMission(const FStateRef& State, const TWeakObjectPtr<UMissionBase>& Mission)
	{
		AMissionManager* const Manager = State->Manager.Get();
		UMissionBase* const Active = Mission.Get();
		if (not IsValid(Manager) || not IsValid(Active) || not Manager->GetActiveMissions().Contains(Active))
		{
			return;
		}
		Active->OnMissionFailed();
	}

	void EndAll(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("end missions"), [State]
		{
			EndMission(State, State->Mission);
			EndMission(State, State->Follower);
		});
	}

	/** Calls a private BlueprintCallable mission function; the parameter struct mirrors its signature. */
	template <typename TParams>
	bool Call(FScenario& Scenario, const FStateRef& State, const TCHAR* FunctionName, TParams& Params)
	{
		UMissionBase* const Mission = State->Mission.Get();
		if (not IsValid(Mission))
		{
			return false;
		}
		UFunction* const Function = Mission->FindFunction(FName(FunctionName));
		const bool bUsable = Function != nullptr && Function->ParmsSize <= sizeof(TParams);
		if (not Scenario.Check(bUsable, FString::Printf(TEXT("function_%s"), FunctionName)))
		{
			return false;
		}
		Mission->ProcessEvent(Function, &Params);
		return true;
	}

	void SetFloatProperty(UObject* Object, const TCHAR* Name, const float Value)
	{
		const FFloatProperty* const Property = FindFProperty<FFloatProperty>(Object->GetClass(), Name);
		if (Property != nullptr)
		{
			Property->SetPropertyValue_InContainer(Object, Value);
		}
	}

	struct FTrackParams
	{
		EMissionTrackingType TrackingType = EMissionTrackingType::TrackOnActorsDestroyed;
		TArray<AActor*> ActorsToTrack;
		float ValidityCheckInterval = TrackingInterval;
		FString Prefix = TEXT("Destroy");
		FString Partitive = TEXT("of");
		FString Postfix = TEXT("targets");
		ERTSRichText RichCountType = ERTSRichText::Text_Armor;
		float MiniMapTextSizePixels = 14.f;
		FLinearColor MiniMapTextColor = FLinearColor::White;
	};

	struct FSpawnAtParams
	{
		FTrainingOption TrainingOption;
		int32 ID = CallbackId;
		FVector SpawnLocation = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		float Delay = SpawnDelaySeconds;
	};

	FTrainingOption TankOption()
	{
		return FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_SU_85));
	}

	FTrainingOption SquadOption()
	{
		return FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
	}

	void SpawnTargets(FScenario& Scenario, const FStateRef& State)
	{
		Spawn(Scenario, State->Units, PanzerPath, HumanPlayer, FVector::ZeroVector);
		Spawn(Scenario, State->Units, MauserPath, HumanPlayer, FVector(0.f, UnitSpacing, 0.f));
		Spawn(Scenario, State->Units, MosinPath, EnemyPlayer, FVector(EnemyDistance, 0.f, 0.f));
	}
}

using namespace RTSCrashSuite;

// Tracked targets die while the validity timer counts them; full progress completes the mission and starts the next.
RTS_CRASH_SCENARIO(FMissionsTrackDestroyed, "Missions.Tracking.ActorsDestroyed", EGroup::Field, TEXT("tracking"),
                   TEXT("last_target"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State] { SpawnTargets(Scenario, State); });
	Scenario.Do(TEXT("track"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		UMissionBase* const Mission = State->Mission.Get();
		if (not IsValid(Mission))
		{
			return;
		}
		State->Follower = MakeMission(State->Manager.Get());
		Mission->NextMission = State->Follower.Get();
		FTrackParams Params;
		Params.ActorsToTrack = Alive(State->Units);
		Call(Scenario, State, TEXT("TrackActorsWithMiniMapProgress"), Params);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("tracking"), [State] { return Alive(State->Units); });
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("last_target"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
	EndAll(Scenario, State);
}

// A minimap unit group loses soldiers and vehicles while its marker follows them, then the mission ends.
RTS_CRASH_SCENARIO(FMissionsUnitGroupMarker, "Missions.Tracking.UnitGroupMarker", EGroup::Field, TEXT("marked"),
                   TEXT("after_mission"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State] { SpawnTargets(Scenario, State); });
	Scenario.Do(TEXT("mark"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		struct FParams
		{
			FName GroupId = TEXT("CrashSuiteGroup");
			TArray<AActor*> Units;
			FVector HeadingTarget = FVector::ZeroVector;
		} Params;
		Params.Units = Alive(State->Units);
		Params.HeadingTarget = Scenario.GetGround(FVector(EnemyDistance, EnemyDistance, 0.f));
		Call(Scenario, State, TEXT("TrackUnitGroupOnMiniMap"), Params);
	});
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("marked"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
	EndAll(Scenario, State);
	Scenario.KillPoint(TEXT("after_mission"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
}

namespace RTSCrashSuite::Missions
{
	struct FAbilityParams
	{
		EAbilityID AbilityId = EAbilityID::IdThrowGrenade;
		int32 CustomType = 0;
		TScriptInterface<ICommands> Commands;
	};

	void RegisterTank(FScenario& Scenario, const FStateRef& State, ATankMaster* Tank)
	{
		struct FTankParams
		{
			ATankMaster* Tank = nullptr;
		} Dies;
		Dies.Tank = Tank;
		Call(Scenario, State, TEXT("RegisterCallbackOnTankDies"), Dies);
		struct FAttachParams
		{
			FMissionAttachmentTransformRules Rules;
			TSubclassOf<AActor> ActorClassToAttach;
			ATankMaster* Tank = nullptr;
		} Attach;
		Attach.ActorClassToAttach = AStaticMeshActor::StaticClass();
		Attach.Tank = Tank;
		Call(Scenario, State, TEXT("RegisterCallbackOnTankDiesAndAttach"), Attach);
		struct FNomadicParams
		{
			ANomadicVehicle* NomadicVehicle = nullptr;
			bool bCallBackOnBuildingConversion = false;
		} Nomadic;
		Nomadic.NomadicVehicle = Cast<ANomadicVehicle>(Tank);
		if (IsValid(Nomadic.NomadicVehicle))
		{
			Call(Scenario, State, TEXT("RegisterCallbackOnNomadicVehicle"), Nomadic);
		}
	}

	void RegisterSquad(FScenario& Scenario, const FStateRef& State, ASquadController* Squad)
	{
		struct FSquadParams
		{
			ASquadController* Squad = nullptr;
		} Params;
		Params.Squad = Squad;
		Call(Scenario, State, TEXT("RegisterCallBackOnPickUpWeapon"), Params);
		if (Squad->GetClass()->GetName().Contains(TEXT("SquadTW")))
		{
			Call(Scenario, State, TEXT("RegisterCallbackOnSquadTWAbandonedOrLostWeapon"), Params);
		}
	}

	void RegisterAll(FScenario& Scenario, const FStateRef& State)
	{
		for (AActor* Unit : Alive(State->Units))
		{
			if (ATankMaster* const Tank = Cast<ATankMaster>(Unit))
			{
				RegisterTank(Scenario, State, Tank);
			}
			if (ASquadController* const Squad = Cast<ASquadController>(Unit))
			{
				RegisterSquad(Scenario, State, Squad);
			}
		}
	}

	void SpawnCallbackUnits(FScenario& Scenario, const FStateRef& State)
	{
		Spawn(Scenario, State->Units, PanzerPath, HumanPlayer, FVector::ZeroVector);
		Spawn(Scenario, State->Units, HqTruckPath, HumanPlayer, FVector(0.f, 2.f * UnitSpacing, 0.f));
		Spawn(Scenario, State->Units, PakSquadPath, HumanPlayer, FVector(0.f, -2.f * UnitSpacing, 0.f));
		Spawn(Scenario, State->Units, MauserPath, HumanPlayer, FVector(UnitSpacing, -UnitSpacing, 0.f));
	}
}

// Every per-unit callback registered, the units die with the mission running and after it has ended.
RTS_CRASH_SCENARIO(FMissionsUnitCallbacks, "Missions.Callbacks.UnitDeaths", EGroup::Field, TEXT("registered"),
                   TEXT("mission_over"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State] { SpawnCallbackUnits(Scenario, State); });
	Scenario.Do(TEXT("register"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		RegisterAll(Scenario, State);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("registered"), [State] { return Alive(State->Units); });
	Scenario.Wait(ShortSeconds);
	EndAll(Scenario, State);
	Scenario.Do(TEXT("collect the ended mission"), [&Scenario] { Scenario.CollectGarbageNow(); });
	Scenario.KillPoint(TEXT("mission_over"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
}

// The ability cooldown poll and the dig-in timer hold on to a unit that dies first.
RTS_CRASH_SCENARIO(FMissionsDigInAndCooldown, "Missions.Callbacks.DigInAndCooldown", EGroup::Field, TEXT("waiting"),
                   TEXT("digging"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State] { SpawnTargets(Scenario, State); });
	Scenario.Do(TEXT("dig in and poll"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		const TArray<AActor*> Units = Alive(State->Units);
		struct FDigParams
		{
			ATankMaster* Tank = nullptr;
			float TimeTillStartDigIn = MediumSeconds;
			int32 ID = CallbackId;
		} Dig;
		Dig.Tank = Units.IsEmpty() ? nullptr : Cast<ATankMaster>(Units[0]);
		Call(Scenario, State, TEXT("DiginFortifyVehicleOverTime"), Dig);
		FAbilityParams Ability;
		if (Units.Num() > 1)
		{
			Ability.Commands = TScriptInterface<ICommands>(Units[1]);
		}
		Call(Scenario, State, TEXT("RegisterCallBackOnAbilityOnCoolDown"), Ability);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("waiting"), [State] { return Alive(State->Units); });
	Scenario.Wait(LongSeconds);
	Scenario.KillPoint(TEXT("digging"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
	EndAll(Scenario, State);
}

namespace RTSCrashSuite::Missions
{
	/** Environment actors are not units: they are spawned here and handed to the suite for removal. */
	void SpawnProp(FScenario& Scenario, const FStateRef& State, const TCHAR* Path, const FVector& Offset)
	{
		UClass* const Class = LoadClass<AActor>(nullptr, Path);
		if (not Scenario.Check(Class != nullptr, TEXT("prop_class_loads")))
		{
			return;
		}
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* const Prop = Scenario.GetWorld().SpawnActor<AActor>(Class, Scenario.GetGround(Offset),
		                                                           FRotator::ZeroRotator, Parameters);
		if (not Scenario.Check(IsValid(Prop), TEXT("prop_spawns")))
		{
			return;
		}
		Scenario.Track(Prop);
		State->Others.Add(Prop);
	}

	void RegisterProps(FScenario& Scenario, const FStateRef& State)
	{
		for (AActor* Prop : Alive(State->Others))
		{
			struct FScavParams
			{
				AScavengeableObject* Object = nullptr;
			} Scav;
			Scav.Object = Cast<AScavengeableObject>(Prop);
			if (IsValid(Scav.Object))
			{
				Call(Scenario, State, TEXT("RegisterCallbackOnScavengableObjectScavenged"), Scav);
				continue;
			}
			struct FCollapseParams
			{
				ADestructableEnvActor* Actor = nullptr;
			} Collapse;
			Collapse.Actor = Cast<ADestructableEnvActor>(Prop);
			if (IsValid(Collapse.Actor))
			{
				Call(Scenario, State, TEXT("RegisterCallbackOnDestructibleCollapse"), Collapse);
			}
		}
	}
}

// Scavengeable and destructible objects die while a mission tracks them and listens to their delegates.
RTS_CRASH_SCENARIO(FMissionsEnvironmentTracking, "Missions.Tracking.ScavengeAndCollapse", EGroup::Field,
                   TEXT("tracking"), TEXT("mission_over"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn props"), [&Scenario, State]
	{
		SpawnProp(Scenario, State, BarrelPath, FVector::ZeroVector);
		SpawnProp(Scenario, State, BarrelPath, FVector(0.f, UnitSpacing, 0.f));
		SpawnProp(Scenario, State, ScavPath, FVector(0.f, 2.f * UnitSpacing, 0.f));
	});
	Scenario.Wait(ShortSeconds);
	Scenario.Do(TEXT("track props"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		RegisterProps(Scenario, State);
		FTrackParams Params;
		Params.TrackingType = EMissionTrackingType::TrackScavengablesScavenged;
		Params.ActorsToTrack = Alive(State->Others).FilterByPredicate([](const AActor* Actor)
		{
			return Actor->IsA<AScavengeableObject>();
		});
		Call(Scenario, State, TEXT("TrackingFunction"), Params);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("tracking"), [State] { return Alive(State->Others); });
	Scenario.Wait(MediumSeconds);
	EndAll(Scenario, State);
	Scenario.KillPoint(TEXT("mission_over"), [State] { return Alive(State->Others); });
	Scenario.Wait(MediumSeconds);
}

// Spawns are still loading or delayed when the spawn point dies and the mission ends.
RTS_CRASH_SCENARIO(FMissionsPendingSpawns, "Missions.Spawn.PendingWhenMissionEnds", EGroup::Field, TEXT("pending"),
                   TEXT("mission_over"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("request spawns"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		SpawnProp(Scenario, State, BarrelPath, FVector::ZeroVector);
		const TArray<AActor*> Points = Alive(State->Others);
		struct FPointParams
		{
			FTrainingOption TrainingOption;
			int32 ID = CallbackId;
			AActor* SpawnPointActor = nullptr;
		} AtPoint;
		AtPoint.TrainingOption = SquadOption();
		AtPoint.SpawnPointActor = Points.IsEmpty() ? nullptr : Points[0];
		Call(Scenario, State, TEXT("AsyncSpawnActor"), AtPoint);
		FSpawnAtParams Params;
		Params.TrainingOption = TankOption();
		Params.SpawnLocation = Scenario.GetGround(FVector(0.f, 2.f * UnitSpacing, 0.f));
		Call(Scenario, State, TEXT("AsyncSpawnActorAtLocation"), Params);
		Params.SpawnLocation = Scenario.GetGround(FVector(0.f, 4.f * UnitSpacing, 0.f));
		Call(Scenario, State, TEXT("AsyncSpawnActorAtLocationWithDelay"), Params);
	});
	Scenario.KillPoint(TEXT("pending"), [State] { return Alive(State->Others); });
	Scenario.Wait(ShortSeconds);
	EndAll(Scenario, State);
	Scenario.Do(TEXT("collect the ended mission"), [&Scenario] { Scenario.CollectGarbageNow(); });
	Scenario.WaitUntil(TEXT("late spawns arrive"), [&Scenario]
	{
		return not WorldUnits(Scenario.GetWorld()).IsEmpty();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("mission_over"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
}

namespace RTSCrashSuite::Missions
{
	struct FQueueParams
	{
		FTrainingOption TrainingOption;
		int32 ID = CallbackId;
		FVector SpawnLocation = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		TArray<TSubclassOf<UBehaviour>> BehavioursToApply;
		TArray<FMissionSpawnCommandQueueOrder> CommandQueue;
	};

	void SpawnWithOrders(FScenario& Scenario, const FStateRef& State, const FTrainingOption& Option,
	                     const FVector& Offset)
	{
		const TArray<AActor*> Targets = Alive(State->Others);
		FQueueParams Params;
		Params.TrainingOption = Option;
		Params.SpawnLocation = Scenario.GetGround(Offset);
		FMissionSpawnCommandQueueOrder Attack;
		Attack.AbilityID = EAbilityID::IdAttack;
		Attack.TargetActor = Targets.IsEmpty() ? nullptr : Targets[0];
		FMissionSpawnCommandQueueOrder Move;
		Move.AbilityID = EAbilityID::IdMove;
		Move.TargetLocation = Scenario.GetGround(FVector(EnemyDistance, EnemyDistance, 0.f));
		Params.CommandQueue = {Attack, Move};
		Call(Scenario, State, TEXT("AsyncSpawnActorAtLocationWithQueue"), Params);
	}
}

// The order target dies before the queue of a mission spawn runs, or the spawned unit dies before or during it.
RTS_CRASH_SCENARIO(FMissionsSpawnCommandQueue, "Missions.Spawn.CommandQueue", EGroup::Field, TEXT("queued"),
                   TEXT("target_after"), TEXT("spawned_unit"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn target"), [&Scenario, State]
	{
		Spawn(Scenario, State->Others, PanzerPath, HumanPlayer, FVector(EnemyDistance, 0.f, 0.f));
	});
	Scenario.Do(TEXT("spawn with orders"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		SpawnWithOrders(Scenario, State, TankOption(), FVector::ZeroVector);
		SpawnWithOrders(Scenario, State, SquadOption(), FVector(0.f, UnitSpacing, 0.f));
	});
	Scenario.KillPoint(TEXT("queued"), [State] { return Alive(State->Others); });
	Scenario.WaitUntil(TEXT("orders' units spawned"), [&Scenario, State]
	{
		return WorldUnits(Scenario.GetWorld()).Num() >= 2 + Alive(State->Others).Num();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("spawned_unit"), [&Scenario, State]
	{
		return WorldUnits(Scenario.GetWorld()).FilterByPredicate([State](const AActor* Unit)
		{
			return not State->Others.Contains(Unit);
		});
	});
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("target_after"), [State] { return Alive(State->Others); });
	Scenario.Wait(LongSeconds);
	EndAll(Scenario, State);
}

namespace RTSCrashSuite::Missions
{
	void SpawnCargoAndTow(FScenario& Scenario, const FStateRef& State)
	{
		struct FCargoParams
		{
			ETankSubtype TankSubtype = ETankSubtype::Tank_Sdkfz251_Transport;
			ESquadSubtype SquadSubtype = ESquadSubtype::Squad_Ger_Vultures;
			FVector SpawnLocation = FVector::ZeroVector;
			FRotator SpawnRotation = FRotator::ZeroRotator;
			FVector MoveLocationAfterEnter = FVector::ZeroVector;
		} Cargo;
		Cargo.SpawnLocation = Scenario.GetGround(FVector::ZeroVector);
		Cargo.MoveLocationAfterEnter = Scenario.GetGround(FVector(EnemyDistance, 0.f, 0.f));
		Call(Scenario, State, TEXT("SpawnCargoSquadWithVehicle"), Cargo);
		struct FTowParams
		{
			ETankSubtype TankSubtype = ETankSubtype::Tank_Sdkfz250;
			ESquadSubtype SquadSubtype = ESquadSubtype::Squad_Ger_PaK38;
			FVector SpawnLocation = FVector::ZeroVector;
		} Tow;
		Tow.SpawnLocation = Scenario.GetGround(FVector(0.f, EnemyDistance, 0.f));
		Call(Scenario, State, TEXT("SpawnTowedTeamWeapon"), Tow);
	}
}

// The transport, the boarding squad or the towed gun dies between the spawn request and the end of the sequence.
RTS_CRASH_SCENARIO(FMissionsCargoAndTowSpawn, "Missions.Spawn.CargoAndTow", EGroup::Field, TEXT("loading"),
                   TEXT("boarding"), TEXT("driving"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("request"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		SpawnCargoAndTow(Scenario, State);
	});
	Scenario.WaitUntil(TEXT("something spawned"), [&Scenario]
	{
		return not WorldUnits(Scenario.GetWorld()).IsEmpty();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("loading"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("boarding"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
	Scenario.KillPoint(TEXT("driving"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(MediumSeconds);
	EndAll(Scenario, State);
}

namespace RTSCrashSuite::Missions
{
	void SpawnSeeded(FScenario& Scenario, const FStateRef& State)
	{
		AMissionManager* const Manager = State->Manager.Get();
		UMissionBase* const Mission = State->Mission.Get();
		if (not IsValid(Manager) || not IsValid(Mission))
		{
			return;
		}
		FSeededSpawnChoice Choice;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FSeededSpawnTrainingOptionEntry Entry;
			Entry.TrainingOption = Index == 1 ? SquadOption() : TankOption();
			Entry.SpawnLocation = Scenario.GetGround(FVector(0.f, Index * UnitSpacing, 0.f));
			Choice.TrainingOptionSpawns.Add(Entry);
		}
		FSeededSpawnSoftActorEntry Soft;
		Soft.ActorClass = TSoftClassPtr<AActor>(FSoftObjectPath(BarrelPath));
		Soft.SpawnLocation = Scenario.GetGround(FVector(UnitSpacing, 0.f, 0.f));
		Choice.SoftActorSpawns.Add(Soft);
		FSeededChoices Group;
		Group.Choices.Add(Choice);
		Manager->SpawnSeededChoiceGroups({Group}, Mission, CallbackId);
	}
}

// A seeded spawn batch is half done when its first units die and its mission ends.
RTS_CRASH_SCENARIO(FMissionsSeededSpawnBatch, "Missions.Spawn.SeededBatch", EGroup::Field, TEXT("first_spawned"),
                   TEXT("mission_over"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("request batch"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		SpawnSeeded(Scenario, State);
	});
	Scenario.WaitUntil(TEXT("batch spawning"), [&Scenario]
	{
		return not WorldUnits(Scenario.GetWorld()).IsEmpty();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("first_spawned"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	EndAll(Scenario, State);
	Scenario.Do(TEXT("collect the ended mission"), [&Scenario] { Scenario.CollectGarbageNow(); });
	Scenario.KillPoint(TEXT("mission_over"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
}

namespace RTSCrashSuite::Missions
{
	void CreateAreas(FScenario& Scenario, const FStateRef& State)
	{
		struct FAreaParams
		{
			FVector Location = FVector::ZeroVector;
			FRotator Rotation = FRotator::ZeroRotator;
			FVector Scale = FVector(TriggerAreaScale);
			ETriggerOverlapLogic Logic = ETriggerOverlapLogic::OverlapBoth;
			float DelayBetweenCallbacks = TriggerCallbackDelay;
			int32 MaxCallbacks = -1;
			int32 TriggerId = CallbackId;
			ATriggerArea* ReturnValue = nullptr;
		} Params;
		Params.Location = Scenario.GetGround(FVector::ZeroVector);
		Call(Scenario, State, TEXT("CreateTriggerAreaSphere"), Params);
		Params.MaxCallbacks = 2;
		Params.TriggerId = CallbackId + 1;
		Call(Scenario, State, TEXT("CreateTriggerAreaRectangle"), Params);
	}
}

// Units die inside mission trigger areas, then the areas go away with units still moving through them.
RTS_CRASH_SCENARIO(FMissionsTriggerAreas, "Missions.TriggerArea.UnitsDie", EGroup::Field, TEXT("inside"),
                   TEXT("removed"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("areas then units"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		CreateAreas(Scenario, State);
		SpawnTargets(Scenario, State);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("inside"), [State] { return Alive(State->Units); });
	Scenario.Wait(ShortSeconds);
	Scenario.Do(TEXT("remove one area"), [&Scenario, State]
	{
		struct FRemoveParams
		{
			int32 TriggerId = CallbackId;
		} Params;
		Call(Scenario, State, TEXT("RemoveTriggerAreasById"), Params);
	});
	EndAll(Scenario, State);
	Scenario.KillPoint(TEXT("removed"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
}

namespace RTSCrashSuite::Missions
{
	/** Host mission whose follow-up waits on a trigger that watches a unit or the arena. */
	void ChainBehindTrigger(FScenario& Scenario, const FStateRef& State, const bool bKillTrigger)
	{
		AMissionManager* const Manager = State->Manager.Get();
		UMissionBase* const Mission = State->Mission.Get();
		if (not IsValid(Manager) || not IsValid(Mission))
		{
			return;
		}
		UMoveCameraMission* const Follower = MakeMission(Manager);
		State->Follower = Follower;
		Mission->NextMission = Follower;
		if (bKillTrigger)
		{
			UKillActorsMissionTrigger* const Trigger = NewObject<UKillActorsMissionTrigger>(Follower);
			Trigger->ActorsToKill = Alive(State->Others);
			Follower->MissionTrigger = Trigger;
			return;
		}
		UPlayerUnitsNearMissionTrigger* const Trigger = NewObject<UPlayerUnitsNearMissionTrigger>(Follower);
		Trigger->CentreActorTag = CentreTag;
		Trigger->CentreLocation = Scenario.GetGround(FVector::ZeroVector);
		Trigger->Radius = NearRadius;
		Trigger->CheckIntervalSeconds = TrackingInterval;
		Follower->MissionTrigger = Trigger;
	}

	void BuildTriggerChain(FScenario& Scenario, const FStateRef& State, const bool bKillTrigger)
	{
		Scenario.Do(TEXT("spawn watched and players"), [&Scenario, State, bKillTrigger]
		{
			const float CentreDistance = bKillTrigger ? EnemyDistance : 3.f * NearRadius;
			Spawn(Scenario, State->Others, PanzerPath, EnemyPlayer, FVector(CentreDistance, 0.f, 0.f));
			for (AActor* Watched : Alive(State->Others))
			{
				Watched->Tags.Add(CentreTag);
			}
			Spawn(Scenario, State->Units, MauserPath, HumanPlayer, FVector::ZeroVector);
		});
		Scenario.Do(TEXT("complete host into triggered mission"), [&Scenario, State, bKillTrigger]
		{
			StartHost(Scenario, State);
			ChainBehindTrigger(Scenario, State, bKillTrigger);
			UMissionBase* const Mission = State->Mission.Get();
			if (IsValid(Mission))
			{
				Mission->OnMissionComplete();
			}
		});
		Scenario.Wait(MediumSeconds);
		Scenario.KillPoint(TEXT("polling"), [State]
		{
			TArray<AActor*> Victims = Alive(State->Others);
			Victims.Append(Alive(State->Units));
			return Victims;
		});
		Scenario.Do(TEXT("collect"), [&Scenario] { Scenario.CollectGarbageNow(); });
		Scenario.Wait(LongSeconds);
		EndAll(Scenario, State);
	}
}

// The actor a proximity trigger is centred on dies while the trigger polls it.
RTS_CRASH_SCENARIO(FMissionsNearTrigger, "Missions.Trigger.PlayerUnitsNear", EGroup::Field, TEXT("polling"))
{
	Missions::BuildTriggerChain(Scenario, MakeShared<Missions::FState>(), false);
}

// A kill trigger holds direct actor pointers to targets that die and are collected.
RTS_CRASH_SCENARIO(FMissionsKillTrigger, "Missions.Trigger.KillActors", EGroup::Field, TEXT("polling"))
{
	Missions::BuildTriggerChain(Scenario, MakeShared<Missions::FState>(), true);
}

namespace RTSCrashSuite::Missions
{
	void LoadOwnManager(FScenario& Scenario, const FStateRef& State)
	{
		AMissionManager* const Manager = Scenario.GetWorld().SpawnActor<AMissionManager>();
		if (not Scenario.Check(IsValid(Manager), TEXT("second_manager_spawns")))
		{
			return;
		}
		Scenario.Track(Manager);
		State->Manager = Manager;
		UMoveCameraMission* const Delayed = MakeMission(Manager);
		Delayed->LoadToStartDelay = LongSeconds;
		Delayed->bIsTextOnlyMission = true;
		Delayed->TextOnlyMissionDuration = ShortSeconds;
		Activate(Scenario, State, Delayed);
		State->Follower = Delayed;
		UMoveCameraMission* const TextOnly = MakeMission(Manager);
		TextOnly->bIsTextOnlyMission = true;
		TextOnly->TextOnlyMissionDuration = MediumSeconds;
		TextOnly->NextMission = MakeMission(Manager);
		Activate(Scenario, State, TextOnly);
		Activate(Scenario, State, MakeMission(Manager));
	}

	void FillWithPendingWork(FScenario& Scenario, const FStateRef& State)
	{
		SpawnTargets(Scenario, State);
		CreateAreas(Scenario, State);
		FTrackParams Track;
		Track.ActorsToTrack = Alive(State->Units);
		Call(Scenario, State, TEXT("TrackingFunction"), Track);
		FSpawnAtParams Spawn;
		Spawn.TrainingOption = TankOption();
		Spawn.SpawnLocation = Scenario.GetGround(FVector(0.f, 3.f * UnitSpacing, 0.f));
		Call(Scenario, State, TEXT("AsyncSpawnActorAtLocation"), Spawn);
		Call(Scenario, State, TEXT("AsyncSpawnActorAtLocationWithDelay"), Spawn);
		SpawnWithOrders(Scenario, State, SquadOption(), FVector(0.f, -3.f * UnitSpacing, 0.f));
		SpawnCargoAndTow(Scenario, State);
		SpawnSeeded(Scenario, State);
	}
}

// A mission manager with delayed starts, timers, spawns and areas pending is destroyed.
RTS_CRASH_SCENARIO(FMissionsManagerDestroyed, "Missions.Manager.DestroyedWithPendingWork", EGroup::Field,
                   TEXT("requested"), TEXT("running"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	const auto GetManager = [State]
	{
		TArray<AActor*> Result;
		if (State->Manager.IsValid())
		{
			Result.Add(State->Manager.Get());
		}
		return Result;
	};
	Scenario.Do(TEXT("second manager with work"), [&Scenario, State]
	{
		LoadOwnManager(Scenario, State);
		FillWithPendingWork(Scenario, State);
	});
	Scenario.KillPoint(TEXT("requested"), GetManager);
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("running"), GetManager);
	Scenario.Do(TEXT("collect"), [&Scenario] { Scenario.CollectGarbageNow(); });
	Scenario.Wait(LongSeconds);
	Scenario.Do(TEXT("remove second manager"), [State]
	{
		if (State->Manager.IsValid())
		{
			State->Manager->Destroy();
		}
	});
}

namespace RTSCrashSuite::Missions
{
	/** Losing the unit starts a defeat timer; it is pushed out of reach so the world never pauses. */
	template <typename TMission>
	void ActivateDontLose(FScenario& Scenario, const FStateRef& State, const TCHAR* DelayProperty)
	{
		AMissionManager* const Manager = FindManager(Scenario, State);
		if (not IsValid(Manager))
		{
			return;
		}
		TMission* const Mission = MakeMission<TMission>(Manager);
		SetFloatProperty(Mission, DelayProperty, NeverSeconds);
		Activate(Scenario, State, Mission);
	}
}

// The command vehicle dies before the mission has found it, while bound to it and with the health warning on.
RTS_CRASH_SCENARIO(FMissionsDontLoseCommander, "Missions.DontLose.Commander", EGroup::Field, TEXT("spawned"),
                   TEXT("bound"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("start"), [&Scenario, State]
	{
		ActivateDontLose<UDontLoseCommanderMission>(Scenario, State, TEXT("M_DefeatDelayAfterCommanderLost"));
		struct FVehicleParams
		{
			FVector SpawnLocation = FVector::ZeroVector;
			FRotator SpawnRotation = FRotator::ZeroRotator;
		} Params;
		Params.SpawnLocation = Scenario.GetGround(FVector::ZeroVector);
		Call(Scenario, State, TEXT("SpawnPlayerCommandVehicle"), Params);
	});
	Scenario.WaitUntil(TEXT("command vehicle"), [&Scenario]
	{
		return not WorldUnits(Scenario.GetWorld()).IsEmpty();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("spawned"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
	Scenario.KillPoint(TEXT("bound"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
	EndAll(Scenario, State);
}

// The HQ dies while the lose-the-HQ mission is bound to it, and again after that mission was removed.
RTS_CRASH_SCENARIO(FMissionsDontLoseHq, "Missions.DontLose.HQ", EGroup::Field, TEXT("bound"), TEXT("mission_over"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn hq"), [&Scenario, State]
	{
		Spawn(Scenario, State->Units, HqTruckPath, HumanPlayer, FVector::ZeroVector);
	});
	Scenario.Do(TEXT("start"), [&Scenario, State]
	{
		ActivateDontLose<UDontLoseHQMission>(Scenario, State, TEXT("M_DefeatDelayAfterHQLost"));
	});
	Scenario.Wait(LongSeconds);
	Scenario.KillPoint(TEXT("bound"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
	EndAll(Scenario, State);
	Scenario.Do(TEXT("collect"), [&Scenario] { Scenario.CollectGarbageNow(); });
	Scenario.KillPoint(TEXT("mission_over"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
}

namespace RTSCrashSuite::Missions
{
	void StartEnemyFormation(FScenario& Scenario, const FStateRef& State)
	{
		AEnemyController* const Enemy = Scenario.GetEnemy();
		if (not Scenario.Check(IsValid(Enemy), TEXT("enemy_controller")))
		{
			return;
		}
		FAttackWaveRequest Request;
		Request.Movement = EAttackWaveMovement::Formation;
		FAttackWaveElement Tank;
		Tank.SpawnLocation = Scenario.GetGround(FVector::ZeroVector);
		Tank.UnitOptions = {TankOption()};
		FAttackWaveElement Squad;
		Squad.SpawnLocation = Scenario.GetGround(FVector(0.f, UnitSpacing, 0.f));
		Squad.UnitOptions = {SquadOption()};
		Request.WaveElements = {Tank, Squad};
		Request.Waypoints = {Scenario.GetGround(FVector(EnemyDistance, 0.f, 0.f))};
		Request.OnUnitsSpawned.BindLambda([State](const int32, const TArray<AActor*>& Units)
		{
			for (AActor* Unit : Units)
			{
				State->Units.Add(Unit);
			}
		});
		Enemy->SetEnemyWaveSupply(WaveSupply);
		(void)Scenario.Check(Enemy->StartWaveFromRequest(Request) != INDEX_NONE, TEXT("wave_starts"));
	}
}

// Enemy formation units die while two missions count them for an all-destroyed callback.
RTS_CRASH_SCENARIO(FMissionsEnemyUnitsDestroyed, "Missions.Callbacks.EnemyUnitsDestroyed", EGroup::Enemy,
                   TEXT("counting"), TEXT("one_mission_left"))
{
	using namespace Missions;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("enemy formation"), [&Scenario, State] { StartEnemyFormation(Scenario, State); });
	Scenario.WaitUntil(TEXT("units spawned"), [State] { return State->Units.Num() >= 2; }, SpawnTimeoutSeconds);
	Scenario.Wait(ShortSeconds);
	Scenario.Do(TEXT("two missions count them"), [&Scenario, State]
	{
		StartHost(Scenario, State);
		struct FQueryParams
		{
			EEnemyUnitQueryType Type = EEnemyUnitQueryType::TrackTanksAndSquads;
			int32 ID = CallbackId;
		} Params;
		Call(Scenario, State, TEXT("CallbackOnEnemyUnitsDestroyed"), Params);
		State->Follower = State->Mission;
		StartHost(Scenario, State);
		Call(Scenario, State, TEXT("CallbackOnEnemyUnitsDestroyed"), Params);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("counting"), [State] { return Alive(State->Units); });
	Scenario.Do(TEXT("end one mission"), [State] { EndMission(State, State->Follower); });
	Scenario.KillPoint(TEXT("one_mission_left"), [State] { return Alive(State->Units); });
	Scenario.Wait(MediumSeconds);
	EndAll(Scenario, State);
}

#endif // RTS_WITH_CRASH_SUITE
