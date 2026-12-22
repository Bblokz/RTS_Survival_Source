// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Missions/MissionClasses/MoveCamera/MoveCameraMission.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/OderWarthe/DecoyRadioTruck.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerSquadSafetyNetSubsystem.h"
#include "RTS_Survival/ScriptedTriggers/ScriptedTriggerActor.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/GliderDelivery/GliderTankDelivery.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSCrashSuite::MissionsActors
{
	const TCHAR* const PanzerPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1.Ger_Vehicle_PanzerIV_F1_C");
	const TCHAR* const MauserPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const MosinPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float UnitSpacing = 600.f;
	constexpr float DriveDistance = 4000.f;
	constexpr float DeliveryDistance = 2000.f;
	constexpr float GliderRunIn = 6000.f;
	constexpr float ShortSeconds = 0.5f;
	constexpr float MediumSeconds = 1.5f;
	constexpr float LongSeconds = 4.f;
	constexpr float SpawnTimeoutSeconds = 20.f;
	constexpr float FlightTimeoutSeconds = 60.f;
	constexpr float ApproachFraction = 0.15f;
	constexpr float AreaScale = 30.f;
	constexpr float AreaDelay = 0.1f;
	constexpr float SafetyCheckSeconds = 0.5f;
	constexpr float SafetyDropCooldownSeconds = 8.f;
	constexpr float SafetyOffSeconds = 1000.f;
	constexpr float TourShotSeconds = 2.f;
	constexpr float WarningInterval = 0.5f;
	constexpr int32 CallbackId = 11;
	constexpr int32 SafetyHelpAt = 1;
	constexpr int32 SafetyTarget = 3;

	struct FState
	{
		TWeakObjectPtr<AMissionManager> Manager;
		TWeakObjectPtr<UMissionBase> Mission;
		TWeakObjectPtr<AActor> Owner;
		TArray<TWeakObjectPtr<AActor>> Units;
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

	template <typename TActor>
	TArray<AActor*> AllOf(UWorld& World)
	{
		TArray<AActor*> Result;
		for (TActorIterator<TActor> It(&World); It; ++It)
		{
			Result.Add(*It);
		}
		return Result;
	}

	TArray<AActor*> WorldUnits(UWorld& World)
	{
		TArray<AActor*> Result = AllOf<ATankMaster>(World);
		Result.Append(AllOf<ASquadController>(World));
		return Result;
	}

	void Spawn(FScenario& Scenario, const FStateRef& State, const TCHAR* Path, const int32 Player,
	           const FVector& Offset)
	{
		AActor* const Unit = Scenario.SpawnUnit(Path, Player, Scenario.GetGround(Offset));
		if (Scenario.Check(IsValid(Unit), TEXT("unit_spawns")))
		{
			State->Units.Add(Unit);
		}
	}

	void SpawnGroup(FScenario& Scenario, const FStateRef& State)
	{
		Spawn(Scenario, State, PanzerPath, HumanPlayer, FVector::ZeroVector);
		Spawn(Scenario, State, MauserPath, HumanPlayer, FVector(0.f, UnitSpacing, 0.f));
		Spawn(Scenario, State, MosinPath, EnemyPlayer, FVector(DriveDistance, 0.f, 0.f));
	}

	void StartHost(FScenario& Scenario, const FStateRef& State, AMissionManager* Manager)
	{
		if (not Scenario.Check(IsValid(Manager), TEXT("mission_manager")))
		{
			return;
		}
		UMoveCameraMission* const Mission = NewObject<UMoveCameraMission>(Manager);
		Mission->bHideObjectivePlate = true;
		Mission->AirDeliverySettings.CargoPlaneApproachFraction = ApproachFraction;
		State->Manager = Manager;
		State->Mission = Mission;
		Manager->ActivateNewMission(Mission);
		(void)Scenario.Check(Manager->GetActiveMissions().Contains(Mission), TEXT("mission_active"));
	}

	void StartMapHost(FScenario& Scenario, const FStateRef& State)
	{
		TActorIterator<AMissionManager> It(&Scenario.GetWorld());
		StartHost(Scenario, State, It ? *It : nullptr);
	}

	void EndMission(const FStateRef& State)
	{
		AMissionManager* const Manager = State->Manager.Get();
		UMissionBase* const Mission = State->Mission.Get();
		if (not IsValid(Manager) || not IsValid(Mission) || not Manager->GetActiveMissions().Contains(Mission))
		{
			return;
		}
		Mission->OnMissionFailed();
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

	/** Waits for something of this class; a kill that removed the reason for it also ends the wait. */
	template <typename TActor>
	void WaitForActor(FScenario& Scenario, const TCHAR* Label)
	{
		Scenario.WaitUntil(Label, [&Scenario]
		{
			return Scenario.GetHasKilled() || not AllOf<TActor>(Scenario.GetWorld()).IsEmpty();
		}, FlightTimeoutSeconds);
	}

	void CreateScriptedAreas(FScenario& Scenario, const FStateRef& State)
	{
		AScriptedTriggerActor* const Trigger = Scenario.GetWorld().SpawnActor<AScriptedTriggerActor>(
			Scenario.GetGround(FVector::ZeroVector), FRotator::ZeroRotator);
		if (not Scenario.Check(IsValid(Trigger), TEXT("scripted_trigger_spawns")))
		{
			return;
		}
		Scenario.Track(Trigger);
		State->Owner = Trigger;
		const FVector Location = Scenario.GetGround(FVector::ZeroVector);
		(void)Trigger->CreateTriggerAreaSphere(Location, FRotator::ZeroRotator, FVector(AreaScale),
		                                       ETriggerOverlapLogic::OverlapBoth, AreaDelay, -1, CallbackId);
		(void)Trigger->CreateTriggerAreaRectangle(Location, FRotator::ZeroRotator, FVector(AreaScale),
		                                          ETriggerOverlapLogic::OverlapBoth, AreaDelay, 1, CallbackId + 1);
	}

	TArray<AActor*> OwnerAsVictim(const FStateRef& State)
	{
		TArray<AActor*> Result;
		if (State->Owner.IsValid())
		{
			Result.Add(State->Owner.Get());
		}
		return Result;
	}
}

using namespace RTSCrashSuite;

// Units die inside scripted trigger areas, then the trigger's owner dies with units still overlapping.
RTS_CRASH_SCENARIO(FMissionsScriptedTrigger, "Missions.ScriptedTrigger.UnitsAndOwnerDie", EGroup::Field,
                   TEXT("units_inside"), TEXT("owner"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("areas then units"), [&Scenario, State]
	{
		CreateScriptedAreas(Scenario, State);
		SpawnGroup(Scenario, State);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("units_inside"), [State] { return Alive(State->Units); });
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("owner"), [State] { return OwnerAsVictim(State); });
	Scenario.Do(TEXT("drive through"), [State]
	{
		for (AActor* Unit : Alive(State->Units))
		{
			if (ICommands* const Commands = Cast<ICommands>(Unit))
			{
				Commands->MoveToLocation(Unit->GetActorLocation() + FVector(DriveDistance, 0.f, 0.f), true,
				                         FRotator::ZeroRotator, false);
			}
		}
	});
	Scenario.Wait(LongSeconds);
}

namespace RTSCrashSuite::MissionsActors
{
	/** Plane, slung load and ordering mission die while a nomadic or vehicle flies in under a cargo plane. */
	void BuildCargoDelivery(FScenario& Scenario, const FStateRef& State)
	{
		WaitForActor<AAircraftMaster>(Scenario, TEXT("cargo plane"));
		Scenario.KillPoint(TEXT("plane"), [&Scenario] { return AllOf<AAircraftMaster>(Scenario.GetWorld()); });
		Scenario.Wait(LongSeconds);
		Scenario.KillPoint(TEXT("payload"), [&Scenario] { return AllOf<ATankMaster>(Scenario.GetWorld()); });
		Scenario.Wait(MediumSeconds);
		Scenario.Do(TEXT("end ordering mission"), [&Scenario, State]
		{
			EndMission(State);
			Scenario.CollectGarbageNow();
		});
		Scenario.KillPoint(TEXT("orphaned"), [&Scenario]
		{
			TArray<AActor*> Victims = AllOf<AAircraftMaster>(Scenario.GetWorld());
			Victims.Append(AllOf<ATankMaster>(Scenario.GetWorld()));
			return Victims;
		});
		Scenario.Wait(LongSeconds);
	}
}

// The HQ truck under its cargo plane, the plane or the ordering mission dies mid-delivery.
RTS_CRASH_SCENARIO(FMissionsNomadicCargoPlane, "Missions.AirDelivery.NomadicCargoPlane", EGroup::Field,
                   TEXT("plane"), TEXT("payload"), TEXT("orphaned"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("order HQ"), [&Scenario, State]
	{
		StartMapHost(Scenario, State);
		struct FParams
		{
			ENomadicSubtype NomadicSubtype = ENomadicSubtype::Nomadic_GerHq;
			FVector BuildLocation = FVector::ZeroVector;
			FRotator BuildRotation = FRotator::ZeroRotator;
			int32 ID = CallbackId;
			bool bBuildOnLanding = true;
		} Params;
		Params.BuildLocation = Scenario.GetGround(FVector(DeliveryDistance, 0.f, 0.f));
		Call(Scenario, State, TEXT("DeliverPlayerNomadicByCargoPlane"), Params);
	});
	BuildCargoDelivery(Scenario, State);
}

// The same flight with a tank as cargo, which reports to its own delegate.
RTS_CRASH_SCENARIO(FMissionsVehicleCargoPlane, "Missions.AirDelivery.VehicleCargoPlane", EGroup::Field,
                   TEXT("plane"), TEXT("payload"), TEXT("orphaned"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("order tank"), [&Scenario, State]
	{
		StartMapHost(Scenario, State);
		struct FParams
		{
			ETankSubtype VehicleSubtype = ETankSubtype::Tank_PzIV_F1;
			FVector DropLocation = FVector::ZeroVector;
			FRotator DropRotation = FRotator::ZeroRotator;
			int32 ID = CallbackId;
		} Params;
		Params.DropLocation = Scenario.GetGround(FVector(DeliveryDistance, 0.f, 0.f));
		Call(Scenario, State, TEXT("DeliverPlayerVehicleByCargoPlane"), Params);
	});
	BuildCargoDelivery(Scenario, State);
}

// The glider that carries the HQ dies on approach, or the HQ dies as it drives out.
RTS_CRASH_SCENARIO(FMissionsHqGlider, "Missions.AirDelivery.HqGlider", EGroup::Field, TEXT("approach"),
                   TEXT("landed"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("order HQ by glider"), [&Scenario, State]
	{
		StartMapHost(Scenario, State);
		struct FParams
		{
			FVector BuildLocation = FVector::ZeroVector;
			FRotator BuildRotation = FRotator::ZeroRotator;
			FVector GliderTouchdownLocation = FVector::ZeroVector;
			int32 ID = CallbackId;
			bool bBuildOnLanding = true;
		} Params;
		Params.BuildLocation = Scenario.GetGround(FVector(DeliveryDistance, 0.f, 0.f));
		Params.GliderTouchdownLocation = Scenario.GetGround(FVector(DeliveryDistance - GliderRunIn, 0.f, 0.f));
		Call(Scenario, State, TEXT("DeliverPlayerHQByMammutGlider"), Params);
	});
	WaitForActor<AGliderTankDelivery>(Scenario, TEXT("glider"));
	Scenario.KillPoint(TEXT("approach"), [&Scenario] { return AllOf<AGliderTankDelivery>(Scenario.GetWorld()); });
	WaitForActor<ANomadicVehicle>(Scenario, TEXT("HQ truck"));
	Scenario.Wait(LongSeconds);
	Scenario.KillPoint(TEXT("landed"), [&Scenario] { return AllOf<ANomadicVehicle>(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
	Scenario.Do(TEXT("end mission"), [State] { EndMission(State); });
}

// Transport planes die with their cargo aboard, then the dropped units die on the way down.
RTS_CRASH_SCENARIO(FMissionsPlayerAirDrop, "Missions.AirDrop.VehicleAndParatroops", EGroup::Field,
                   TEXT("planes"), TEXT("dropped"))
{
	using namespace MissionsActors;
	Scenario.Do(TEXT("call drop"), [&Scenario]
	{
		UPlayerAirDropSubsystem* const AirDrop = UPlayerAirDropSubsystem::Get(Scenario.GetPlayer());
		if (not Scenario.Check(IsValid(AirDrop), TEXT("air_drop_subsystem")))
		{
			return;
		}
		FPlayerAirDropPayload Payload;
		Payload.Vehicles = {ETankSubtype::Tank_PzIV_F1};
		Payload.Squads = {ESquadSubtype::Squad_Ger_Vultures, ESquadSubtype::Squad_Ger_Vultures};
		(void)Scenario.Check(AirDrop->DeliverPlayerUnitsByAir(Scenario.GetGround(FVector::ZeroVector), Payload),
		                     TEXT("drop_starts"));
	});
	WaitForActor<AAircraftMaster>(Scenario, TEXT("transport planes"));
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("planes"), [&Scenario] { return AllOf<AAircraftMaster>(Scenario.GetWorld()); });
	WaitForActor<ASquadController>(Scenario, TEXT("paratroops"));
	Scenario.KillPoint(TEXT("dropped"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
}

// The heavy tank glider of the drop abilities dies in the air, and its tank as it rolls out.
RTS_CRASH_SCENARIO(FMissionsTankGlider, "Missions.AirDrop.TankGlider", EGroup::Field, TEXT("glider"),
                   TEXT("tank"))
{
	using namespace MissionsActors;
	Scenario.Do(TEXT("call glider"), [&Scenario]
	{
		UPlayerAirDropSubsystem* const AirDrop = UPlayerAirDropSubsystem::Get(Scenario.GetPlayer());
		if (not Scenario.Check(IsValid(AirDrop), TEXT("air_drop_subsystem")))
		{
			return;
		}
		(void)Scenario.Check(AirDrop->DeliverPlayerTankByGlider(Scenario.GetGround(FVector::ZeroVector),
		                                                        EGlobalAbility::GA_GerKingTiger105Drop, true, 0.f),
		                     TEXT("glider_drop_starts"));
	});
	WaitForActor<AGliderTankDelivery>(Scenario, TEXT("glider"));
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("glider"), [&Scenario] { return AllOf<AGliderTankDelivery>(Scenario.GetWorld()); });
	WaitForActor<ATankMaster>(Scenario, TEXT("tank"));
	Scenario.KillPoint(TEXT("tank"), [&Scenario] { return AllOf<ATankMaster>(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
}

// The tank a mission paradrop aims at dies, the planes die, and the mission that wants the callback ends.
RTS_CRASH_SCENARIO(FMissionsMissionParadrop, "Missions.AirDrop.BesideTanks", EGroup::Field, TEXT("tank"),
                   TEXT("planes"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn tank"), [&Scenario, State]
	{
		Spawn(Scenario, State, PanzerPath, HumanPlayer, FVector::ZeroVector);
	});
	Scenario.Do(TEXT("order paradrop"), [&Scenario, State]
	{
		StartMapHost(Scenario, State);
		struct FParams
		{
			TArray<ESquadSubtype> Squads = {ESquadSubtype::Squad_Ger_Vultures};
			FMissionScheduledCallback OnLanded;
			bool ReturnValue = false;
		} Params;
		Call(Scenario, State, TEXT("ParadropPlayerSquadsNearPlayerTanks"), Params);
		(void)Scenario.Check(Params.ReturnValue, TEXT("paradrop_starts"));
	});
	Scenario.KillPoint(TEXT("tank"), [State] { return Alive(State->Units); });
	WaitForActor<AAircraftMaster>(Scenario, TEXT("transport plane"));
	Scenario.Do(TEXT("end mission"), [&Scenario, State]
	{
		EndMission(State);
		Scenario.CollectGarbageNow();
	});
	Scenario.KillPoint(TEXT("planes"), [&Scenario] { return AllOf<AAircraftMaster>(Scenario.GetWorld()); });
	WaitForActor<ASquadController>(Scenario, TEXT("paratroops"));
	Scenario.Wait(LongSeconds);
}

namespace RTSCrashSuite::MissionsActors
{
	void StartSafetyNet(FScenario& Scenario, const FStateRef& State)
	{
		UPlayerSquadSafetyNetSubsystem* const Net = UPlayerSquadSafetyNetSubsystem::Get(Scenario.GetPlayer());
		StartMapHost(Scenario, State);
		if (not Scenario.Check(IsValid(Net), TEXT("safety_net")) || not State->Manager.IsValid())
		{
			return;
		}
		FPlayerSquadSafetyNetSettings Settings;
		Settings.bEnabled = true;
		Settings.SquadSubtype = ESquadSubtype::Squad_Ger_Vultures;
		Settings.HelpAtOrBelowSquadCount = SafetyHelpAt;
		Settings.TargetSquadCount = SafetyTarget;
		Settings.CheckIntervalSeconds = SafetyCheckSeconds;
		Settings.MinSecondsBetweenDrops = SafetyDropCooldownSeconds;
		Settings.LandingPoints = {Scenario.GetGround(FVector::ZeroVector)};
		Net->StartSafetyNet(Settings, State->Manager.Get());
		struct FSpawnParams
		{
			FTrainingOption TrainingOption;
			int32 ID = CallbackId;
			FVector SpawnLocation = FVector::ZeroVector;
			FRotator Rotation = FRotator::ZeroRotator;
		} Spawn;
		Spawn.TrainingOption = FTrainingOption(EAllUnitType::UNType_Squad,
		                                       static_cast<uint8>(ESquadSubtype::Squad_Ger_Vultures));
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Spawn.SpawnLocation = Scenario.GetGround(FVector(0.f, Index * UnitSpacing, 0.f));
			Call(Scenario, State, TEXT("AsyncSpawnActorAtLocation"), Spawn);
		}
	}

	/** The net cannot be switched off; point it at a squad type nobody fields so later runs are left alone. */
	void ParkSafetyNet(FScenario& Scenario, const FStateRef& State)
	{
		UPlayerSquadSafetyNetSubsystem* const Net = UPlayerSquadSafetyNetSubsystem::Get(Scenario.GetPlayer());
		if (not IsValid(Net))
		{
			return;
		}
		FPlayerSquadSafetyNetSettings Parked;
		Parked.bEnabled = true;
		Parked.SquadSubtype = ESquadSubtype::Squad_Ger_PaK40;
		Parked.HelpAtOrBelowSquadCount = 0;
		Parked.TargetSquadCount = 1;
		Parked.CheckIntervalSeconds = SafetyOffSeconds;
		Net->StartSafetyNet(Parked, State->Manager.Get());
	}
}

// The squads the safety net counts die, then its rescue planes and the rescue squads die mid-drop.
RTS_CRASH_SCENARIO(FMissionsSquadSafetyNet, "Missions.AirDrop.SquadSafetyNet", EGroup::Field, TEXT("counted"),
                   TEXT("incoming"), TEXT("rescued"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("arm net"), [&Scenario, State] { StartSafetyNet(Scenario, State); });
	Scenario.WaitUntil(TEXT("net armed"), [&Scenario]
	{
		const UPlayerSquadSafetyNetSubsystem* const Net =
			UPlayerSquadSafetyNetSubsystem::Get(Scenario.GetPlayer());
		return IsValid(Net) && Net->GetIsArmed();
	}, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("counted"), [&Scenario] { return AllOf<ASquadController>(Scenario.GetWorld()); });
	Scenario.Do(TEXT("lose the squads"), [&Scenario]
	{
		for (AActor* Squad : AllOf<ASquadController>(Scenario.GetWorld()))
		{
			Squad->Destroy();
		}
	});
	WaitForActor<AAircraftMaster>(Scenario, TEXT("rescue planes"));
	Scenario.KillPoint(TEXT("incoming"), [&Scenario] { return AllOf<AAircraftMaster>(Scenario.GetWorld()); });
	WaitForActor<ASquadController>(Scenario, TEXT("rescue squads"));
	Scenario.KillPoint(TEXT("rescued"), [&Scenario] { return AllOf<ASquadController>(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
	Scenario.Do(TEXT("park net"), [&Scenario, State]
	{
		ParkSafetyNet(Scenario, State);
		EndMission(State);
	});
}

namespace RTSCrashSuite::MissionsActors
{
	void ShowTakeovers(FScenario& Scenario, const FStateRef& State)
	{
		for (AActor* Unit : Alive(State->Units))
		{
			if (ATankMaster* const Tank = Cast<ATankMaster>(Unit))
			{
				struct FVehicleParams
				{
					ATankMaster* Vehicle = nullptr;
					FVehicleInfoTakeoverEntry Info;
					bool ReturnValue = false;
				} Vehicle;
				Vehicle.Vehicle = Tank;
				Call(Scenario, State, TEXT("ShowCustomVehicleInfoTakeover"), Vehicle);
				continue;
			}
			struct FSquadParams
			{
				AActor* Squad = nullptr;
				FSquadInfoTakeoverEntry Info;
				bool ReturnValue = false;
			} Squad;
			Squad.Squad = Unit;
			Call(Scenario, State, TEXT("ShowCustomSquadInfoTakeover"), Squad);
		}
	}
}

// The presented vehicle and the queued squad die while the info takeover holds the screen.
RTS_CRASH_SCENARIO(FMissionsInfoTakeover, "Missions.Takeover.PresentedUnitDies", EGroup::Field, TEXT("presenting"),
                   TEXT("later"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State]
	{
		Spawn(Scenario, State, PanzerPath, HumanPlayer, FVector::ZeroVector);
		Spawn(Scenario, State, MauserPath, HumanPlayer, FVector(0.f, UnitSpacing, 0.f));
	});
	Scenario.Do(TEXT("present"), [&Scenario, State]
	{
		StartMapHost(Scenario, State);
		ShowTakeovers(Scenario, State);
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("presenting"), [State] { return Alive(State->Units); });
	Scenario.Wait(LongSeconds);
	Scenario.KillPoint(TEXT("later"), [State] { return Alive(State->Units); });
	Scenario.Wait(LongSeconds);
	Scenario.Do(TEXT("end mission"), [State] { EndMission(State); });
}

namespace RTSCrashSuite::MissionsActors
{
	void StartScreenSessions(FScenario& Scenario, const FStateRef& State)
	{
		struct FTourParams
		{
			TArray<FMissionCameraTourShot> Shots;
			FMissionCameraTourSettings Settings;
			int32 ID = CallbackId;
			bool ReturnValue = false;
		} Tour;
		FMissionCameraTourShot Shot;
		Shot.FocusStart = Scenario.GetGround(FVector::ZeroVector);
		Shot.FocusEnd = Scenario.GetGround(FVector(DriveDistance, 0.f, 0.f));
		Shot.Seconds = TourShotSeconds;
		Tour.Shots = {Shot, Shot};
		Call(Scenario, State, TEXT("PlayCameraTour"), Tour);
		struct FIntroParams
		{
			FText Location = FText::FromString(TEXT("Crash suite"));
			FText Date;
			ELocationIntroDriftAxis DriftAxis = ELocationIntroDriftAxis::WorldX;
			float DriftDistance = DeliveryDistance;
			float DurationSeconds = TourShotSeconds;
			bool bPanCamera = false;
			FLocationIntroPanSettings PanSettings;
			int32 ID = CallbackId;
			FText LocationSubtitle;
			FText TimeOfDay;
			FLocationIntroPresentation Presentation;
			bool ReturnValue = false;
		} Intro;
		Call(Scenario, State, TEXT("ShowLocationIntro"), Intro);
	}
}

// A camera tour and a waiting location intro lose their mission and its manager.
RTS_CRASH_SCENARIO(FMissionsScreenSessions, "Missions.Cinematic.ManagerDiesDuringTour", EGroup::Field,
                   TEXT("touring"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("tour on a second manager"), [&Scenario, State]
	{
		AMissionManager* const Manager = Scenario.GetWorld().SpawnActor<AMissionManager>();
		if (IsValid(Manager))
		{
			Scenario.Track(Manager);
			State->Owner = Manager;
		}
		StartHost(Scenario, State, Manager);
		StartScreenSessions(Scenario, State);
	});
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("touring"), [State] { return OwnerAsVictim(State); });
	Scenario.Do(TEXT("collect"), [&Scenario] { Scenario.CollectGarbageNow(); });
	Scenario.Wait(LongSeconds);
	Scenario.Wait(LongSeconds);
	Scenario.Do(TEXT("remove second manager"), [State]
	{
		EndMission(State);
		if (State->Owner.IsValid())
		{
			State->Owner->Destroy();
		}
	});
}

// The command vehicle dies while its low-health warning loop is playing on it.
RTS_CRASH_SCENARIO(FMissionsCommandVehicleWarning, "Missions.Warning.CommandVehicleDies", EGroup::Field,
                   TEXT("warning"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn command vehicle"), [&Scenario, State]
	{
		StartMapHost(Scenario, State);
		struct FVehicleParams
		{
			FVector SpawnLocation = FVector::ZeroVector;
			FRotator SpawnRotation = FRotator::ZeroRotator;
		} Params;
		Params.SpawnLocation = Scenario.GetGround(FVector::ZeroVector);
		Call(Scenario, State, TEXT("SpawnPlayerCommandVehicle"), Params);
	});
	WaitForActor<ATankMaster>(Scenario, TEXT("command vehicle"));
	Scenario.Wait(MediumSeconds);
	Scenario.Do(TEXT("start warning"), [&Scenario, State]
	{
		struct FParams
		{
			float HealthPercentageTrigger = 1.f;
			float TimeBetweenTriggers = WarningInterval;
			FMissionCommandVehicleWarningPortraitSettings PortraitSettings;
			UNiagaraSystem* OneShotVFX = nullptr;
			FVector CommanderOffset = FVector::ZeroVector;
			FVector VFXScale = FVector::OneVector;
			USoundBase* OneShotSound = nullptr;
			USoundAttenuation* SoundAttenuation = nullptr;
			USoundConcurrency* SoundConcurrency = nullptr;
		} Params;
		Call(Scenario, State, TEXT("StartCommandVehicleWarningSystem"), Params);
	});
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("warning"), [&Scenario] { return AllOf<ATankMaster>(Scenario.GetWorld()); });
	Scenario.Wait(LongSeconds);
	Scenario.Do(TEXT("end mission"), [State] { EndMission(State); });
}

namespace RTSCrashSuite::MissionsActors
{
	/** The truck's setup is protected and normally placed in a map; it is filled in before BeginPlay. */
	ADecoyRadioTruck* SpawnDecoy(FScenario& Scenario)
	{
		const FTransform Transform(Scenario.GetGround(FVector::ZeroVector));
		ADecoyRadioTruck* const Decoy = Scenario.GetWorld().SpawnActorDeferred<ADecoyRadioTruck>(
			ADecoyRadioTruck::StaticClass(), Transform);
		if (not IsValid(Decoy))
		{
			return nullptr;
		}
		UClass* const Class = ADecoyRadioTruck::StaticClass();
		const FStructProperty* const Truck = FindFProperty<FStructProperty>(Class, TEXT("TruckOption"));
		const FStructProperty* const Escort = FindFProperty<FStructProperty>(Class, TEXT("EscortOption"));
		const FArrayProperty* const Route = FindFProperty<FArrayProperty>(Class, TEXT("Route"));
		const FEnumProperty* const Difficulty = FindFProperty<FEnumProperty>(Class, TEXT("MinimumDifficulty"));
		if (not Scenario.Check(Truck && Escort && Route && Difficulty, TEXT("decoy_properties")))
		{
			Decoy->Destroy();
			return nullptr;
		}
		*Truck->ContainerPtrToValuePtr<FTrainingOption>(Decoy) = FTrainingOption(
			EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_SU_85));
		*Escort->ContainerPtrToValuePtr<FTrainingOption>(Decoy) = FTrainingOption(
			EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
		*Difficulty->ContainerPtrToValuePtr<ERTSGameDifficulty>(Decoy) = ERTSGameDifficulty::NewToRTS;
		TArray<FDecoyTruckRoutePoint>& Points = *Route->ContainerPtrToValuePtr<TArray<FDecoyTruckRoutePoint>>(Decoy);
		FDecoyTruckRoutePoint Start;
		FDecoyTruckRoutePoint End;
		End.Location = FVector(DriveDistance, 0.f, 0.f);
		Points = {Start, End};
		Decoy->FinishSpawning(Transform);
		return Decoy;
	}
}

// The radio truck or its escort dies on the drive, then the placement actor that steers them.
RTS_CRASH_SCENARIO(FMissionsDecoyRadioTruck, "Missions.OderWarthe.DecoyRadioTruck", EGroup::Enemy,
                   TEXT("driving"), TEXT("owner"))
{
	using namespace MissionsActors;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("place decoy"), [&Scenario, State]
	{
		ADecoyRadioTruck* const Decoy = SpawnDecoy(Scenario);
		if (IsValid(Decoy))
		{
			Scenario.Track(Decoy);
			State->Owner = Decoy;
		}
	});
	Scenario.WaitUntil(TEXT("truck spawned"), [State]
	{
		const ADecoyRadioTruck* const Decoy = Cast<ADecoyRadioTruck>(State->Owner.Get());
		return IsValid(Decoy) && IsValid(Decoy->GetRadioTruck());
	}, SpawnTimeoutSeconds);
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("driving"), [&Scenario] { return WorldUnits(Scenario.GetWorld()); });
	Scenario.Wait(MediumSeconds);
	Scenario.KillPoint(TEXT("owner"), [State] { return OwnerAsVictim(State); });
	Scenario.Wait(LongSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
