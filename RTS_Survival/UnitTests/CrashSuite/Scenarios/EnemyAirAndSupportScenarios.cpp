// Copyright (C) Bas Blokzijl - All rights reserved.

// Enemy support events: artillery battery and ammo bearers, air drop, air patrol, runway sorties, the Soviet air
// supply pad and the freeze strike.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolData.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieData.h"
#include "RTS_Survival/Enemy/AirSupply/SovietAirSupplyPad.h"
#include "RTS_Survival/Enemy/ArtilleryBattery/AmmoBearers/EnemyAmmoBearerRoute.h"
#include "RTS_Survival/Enemy/ArtilleryBattery/EnemyArtilleryBattery.h"
#include "RTS_Survival/Enemy/FreezeStrike/ColdMortar/ColdMortarBattery.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSubsystem.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "UObject/StrongObjectPtr.h"

namespace RTSCrashSuite::Placement::Air
{
	const TCHAR* const PlayerTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const HowitzerPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LefhHowitzer/Ger_SquadTW_Lefh.Ger_SquadTW_Lefh_C");
	const TCHAR* const PitPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/Pit/Rus_BXP_ML20Pit.Rus_BXP_ML20Pit_C");
	const TCHAR* const BearerRoutePath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/AmmoBearers/BP_EnemyAmmoBearerRoute.BP_EnemyAmmoBearerRoute_C");
	const TCHAR* const SupplyPadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/SovietAirSupply/BP_SovietAirSupplyPad.BP_SovietAirSupplyPad_C");
	const TCHAR* const PatrolDataPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_AirPatrols.DA_Berlin_AirPatrols");
	const TCHAR* const SortieDataPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_SturmovikSorties."
		"DA_Berlin_SturmovikSorties");

	constexpr float SettleSeconds = 1.f;
	constexpr float AftermathSeconds = 3.f;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float SuppliedSeconds = 60.f;
	constexpr float BarrageSeconds = 1.f;
	constexpr float BatteryStartSeconds = 3.f;
	constexpr float PitSpacing = 900.f;
	constexpr float TargetRange = 7000.f;
	constexpr float DropDelaySeconds = 1.f;
	constexpr float PatrolDelaySeconds = 1.f;
	constexpr float PatrolIntervalSeconds = 10.f;
	constexpr float PatrolLegLength = 3000.f;
	constexpr float SortiePauseSeconds = 10.f;
	constexpr float SortieDurationSeconds = 5.f;
	constexpr int32 SortieAircraft = 2;
	constexpr float FirstSortieSeconds = 1.f;
	constexpr float AirborneHeight = 500.f;
	constexpr float RunwayLength = 7000.f;
	constexpr float ClimbHeight = 2500.f;
	constexpr float PlaneDelaySeconds = 1.f;
	constexpr float PlaneApproachDistance = 6000.f;
	constexpr float FlightTimeoutSeconds = 60.f;
	constexpr float ShortTimeoutSeconds = 20.f;
	constexpr float StrikeWarningHalfSeconds = 4.f;
	constexpr float StrikeAfterImpactSeconds = 7.f;
	constexpr float BearerWalkSeconds = 4.f;

	struct FAirState
	{
		TWeakObjectPtr<AEnemyArtilleryBattery> Battery;
		TWeakObjectPtr<AActor> Bearers;
		TWeakObjectPtr<AEnemyAirDrop> AirDrop;
		TWeakObjectPtr<AEnemyAirPatrolBase> Patrol;
		TWeakObjectPtr<AEnemyRunwaySortieBase> Sortie;
		TWeakObjectPtr<ASovietAirSupplyPad> Pad;
		TWeakObjectPtr<AActor> Link;
		TArray<TWeakObjectPtr<AActor>> Pits;
		TArray<TWeakObjectPtr<AActor>> Targets;
		TArray<TWeakObjectPtr<AActor>> Delivered;
		TStrongObjectPtr<UObject> Data;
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

	template <typename TActor>
	TArray<AActor*> GetActorsInWorld(FScenario& Scenario)
	{
		TArray<AActor*> Actors;
		for (TActorIterator<TActor> It(&Scenario.GetWorld()); It; ++It)
		{
			Actors.Add(*It);
		}
		return Actors;
	}

	template <typename TActor>
	TActor* SpawnDeferredAt(FScenario& Scenario, UClass* Class, const FVector& Offset)
	{
		const FTransform Transform(Scenario.GetGround(Offset));
		TActor* Actor = IsValid(Class) ? Scenario.GetWorld().SpawnActorDeferred<TActor>(Class, Transform) : nullptr;
		(void)Scenario.Check(IsValid(Actor), TEXT("event_actor_spawns"));
		return Actor;
	}

	void FinishAndTrack(FScenario& Scenario, AActor& Actor)
	{
		Actor.FinishSpawning(Actor.GetActorTransform());
		Scenario.Track(&Actor);
	}

	TArray<AActor*> GetAirborne(FScenario& Scenario, TArray<AActor*> Actors)
	{
		const float MinimumHeight = Scenario.GetGround(FVector::ZeroVector).Z + AirborneHeight;
		Actors.RemoveAll([MinimumHeight](const AActor* Actor)
		{
			return Actor->IsHidden() or Actor->GetActorLocation().Z < MinimumHeight;
		});
		return Actors;
	}

	// ---------------------------------------------------------------- Artillery battery

	void StartBattery(FScenario& Scenario, FAirState& State)
	{
		State.Pits.Add(Scenario.SpawnUnit(HowitzerPath, EnemyPlayer,
		                                  Scenario.GetGround(FVector(0.f, PitSpacing, 0.f))));
		State.Pits.Add(Scenario.SpawnUnit(PitPath, EnemyPlayer,
		                                  Scenario.GetGround(FVector(0.f, -PitSpacing, 0.f))));
		AEnemyArtilleryBattery* Battery = SpawnDeferredAt<AEnemyArtilleryBattery>(
			Scenario, AEnemyArtilleryBattery::StaticClass(), FVector::ZeroVector);
		if (not IsValid(Battery))
		{
			return;
		}
		FEnemyArtilleryBatteryBarrageSettings Barrage;
		Barrage.BarrageIntervalSeconds = BarrageSeconds;
		SetProperty(Scenario, *Battery, TEXT("Barrage"), Barrage);
		FinishAndTrack(Scenario, *Battery);
		State.Battery = Battery;
	}

	TArray<AActor*> GetGuns(FScenario& Scenario, const FAirState& State)
	{
		TArray<AActor*> Guns = GetActorsInWorld<ATeamWeapon>(Scenario);
		if (State.Pits.IsValidIndex(1) and State.Pits[1].IsValid())
		{
			Guns.Add(State.Pits[1].Get());
		}
		return Guns;
	}

	void SupplyBattery(FScenario& Scenario, const FAirState& State)
	{
		AEnemyArtilleryBattery* Battery = State.Battery.Get();
		if (not IsValid(Battery))
		{
			return;
		}
		(void)Scenario.Check(Scenario.GetHasKilled() or Battery->GetRemainingPitCount() > 0, TEXT("battery_has_pits"));
		Battery->AddSuppliedSeconds(SuppliedSeconds);
	}

	void StartBearers(FScenario& Scenario, FAirState& State)
	{
		AActor* Route = SpawnDeferredAt<AActor>(
			Scenario, LoadClass<AEnemyAmmoBearerRoute>(nullptr, BearerRoutePath), FVector(-PitSpacing, 0.f, 0.f));
		if (not IsValid(Route))
		{
			return;
		}
		SetProperty(Scenario, *Route, TEXT("RoutePoints"),
		            TArray<FVector>{FVector::ZeroVector, FVector(PitSpacing, PitSpacing, 0.f)});
		SetProperty(Scenario, *Route, TEXT("Battery"), State.Battery.Get());
		SetProperty(Scenario, *Route, TEXT("BearerCount"), 2);
		SetProperty(Scenario, *Route, TEXT("DeliverToPit"),
		            TObjectPtr<AActor>(State.Pits.IsValidIndex(1) ? State.Pits[1].Get() : nullptr));
		FinishAndTrack(Scenario, *Route);
		State.Bearers = Route;
	}

	// ---------------------------------------------------------------- Air drop

	void StartDrop(FScenario& Scenario, FAirState& State, const EEnemyAirDropDelivery DeliveryType)
	{
		AEnemyAirDrop* Drop = SpawnDeferredAt<AEnemyAirDrop>(
			Scenario, AEnemyAirDrop::StaticClass(), FVector::ZeroVector);
		if (not IsValid(Drop))
		{
			return;
		}
		AActor* Link = Scenario.SpawnUnit(PlayerTankPath, EnemyPlayer,
		                                  Scenario.GetGround(FVector(-PatrolLegLength, 0.f, 0.f)));
		State.Link = Link;
		FEnemyAirDropUnitEntry Squads;
		Squads.UnitOptions = {FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin)};
		Squads.Count = 2;
		FEnemyAirDropUnitEntry Vehicle;
		Vehicle.UnitOptions = {FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_76)};
		FEnemyAirDropUnits Units;
		Units.BaseUnits = {Squads, Vehicle};
		FEnemyAirDropDeliverySettings Delivery;
		Delivery.Delivery = DeliveryType;
		Delivery.bWarnPlayer = false;
		Drop->InitRuntimeAirDrop(TEXT("CrashSuiteDrop"), Units, Delivery, DropDelaySeconds);
		FEnemyAirDropLink DropLink;
		DropLink.Rule = EEnemyAirDropLinkRule::OnlyWhileAlive;
		DropLink.LinkedActor = Link;
		SetProperty(Scenario, *Drop, TEXT("Link"), DropLink);
		FinishAndTrack(Scenario, *Drop);
		State.AirDrop = Drop;
		Drop->StartAirDrop();
	}

	void BindDelivery(const TSharedRef<FAirState>& State)
	{
		if (not State->AirDrop.IsValid())
		{
			return;
		}
		State->AirDrop->OnUnitDelivered.AddLambda([State](AEnemyAirDrop* AirDrop, AActor* Unit)
		{
			State->Delivered.Add(Unit);
		});
	}

	bool GetIsDropOver(const FAirState& State)
	{
		return not State.AirDrop.IsValid() or State.AirDrop->GetFinishedDropCount() > 0
			or not State.AirDrop->GetIsAirDropRunning();
	}

	void AddDropSteps(FScenario& Scenario, const TSharedRef<FAirState>& State, const EEnemyAirDropDelivery Delivery)
	{
		Scenario.Do(TEXT("start drop"), [&Scenario, State, Delivery]
		{
			StartDrop(Scenario, *State, Delivery);
			BindDelivery(State);
		});
		Scenario.KillPoint(TEXT("waiting"), [State] { return TArray<AActor*>{State->AirDrop.Get()}; });
		Scenario.WaitUntil(TEXT("plane in the air"), [&Scenario, State]
		{
			return GetIsDropOver(*State) or not GetActorsInWorld<AAircraftMaster>(Scenario).IsEmpty();
		}, ShortTimeoutSeconds);
		Scenario.KillPoint(TEXT("link"), [State] { return TArray<AActor*>{State->Link.Get()}; });
		Scenario.Wait(SettleSeconds);
		Scenario.KillPoint(TEXT("planes"), [&Scenario] { return GetActorsInWorld<AAircraftMaster>(Scenario); });
		if (Delivery == EEnemyAirDropDelivery::Parachute)
		{
			// Squads jump as their real soldiers; jumper proxies only exist for the crews of towed guns.
			Scenario.WaitUntil(TEXT("soldiers in the air"), [&Scenario, State]
			{
				return GetIsDropOver(*State)
					or not GetAirborne(Scenario, GetActorsInWorld<ASquadUnit>(Scenario)).IsEmpty();
			}, FlightTimeoutSeconds);
			Scenario.KillPoint(TEXT("jumpers"), [&Scenario]
			{
				return GetAirborne(Scenario, GetActorsInWorld<ASquadUnit>(Scenario));
			});
		}
		Scenario.WaitUntil(TEXT("first unit delivered"), [State]
		{
			return GetIsDropOver(*State) or not State->Delivered.IsEmpty();
		}, FlightTimeoutSeconds);
		// Jumping squads do not report as delivered; the arena has no other squads.
		Scenario.KillPoint(TEXT("delivered"), [&Scenario, State]
		{
			TArray<AActor*> Units = GetAlive(State->Delivered);
			Units.Append(GetActorsInWorld<ASquadController>(Scenario));
			return Units;
		});
		Scenario.KillPoint(TEXT("dropper"), [State] { return TArray<AActor*>{State->AirDrop.Get()}; });
		Scenario.Wait(AftermathSeconds);
	}

	// ---------------------------------------------------------------- Air patrol and sorties

	void StartPatrolBase(FScenario& Scenario, FAirState& State)
	{
		UEnemyAirPatrolData* Source = LoadObject<UEnemyAirPatrolData>(nullptr, PatrolDataPath);
		if (not Scenario.Check(IsValid(Source), TEXT("patrol_data_loads")))
		{
			return;
		}
		UEnemyAirPatrolData* Data = DuplicateObject<UEnemyAirPatrolData>(Source, GetTransientPackage());
		Data->FirstPatrolDelaySeconds = PatrolDelaySeconds;
		Data->PatrolIntervalSeconds = PatrolIntervalSeconds;
		Data->IntervalVarianceFraction = 0.f;
		State.Data.Reset(Data);
		AEnemyAirPatrolBase* Base = SpawnDeferredAt<AEnemyAirPatrolBase>(
			Scenario, AEnemyAirPatrolBase::StaticClass(), FVector::ZeroVector);
		if (not IsValid(Base))
		{
			return;
		}
		SetProperty(Scenario, *Base, TEXT("PatrolData"), TObjectPtr<UEnemyAirPatrolData>(Data));
		SetProperty(Scenario, *Base, TEXT("LandingPoints"), TArray<FVector>{FVector::ZeroVector});
		SetProperty(Scenario, *Base, TEXT("PatrolPoints"), TArray<FVector>{
			            FVector(PatrolLegLength, 0.f, 0.f), FVector(PatrolLegLength, PatrolLegLength, 0.f)
		            });
		FinishAndTrack(Scenario, *Base);
		State.Patrol = Base;
	}

	TArray<AActor*> GetPatrolUnits(const FAirState& State)
	{
		if (not State.Patrol.IsValid())
		{
			return TArray<AActor*>();
		}
		const TArray<TWeakObjectPtr<AActor>>* Units =
			FindPropertyValue<TArray<TWeakObjectPtr<AActor>>>(*State.Patrol, TEXT("M_PatrolUnits"));
		return Units != nullptr ? GetAlive(*Units) : TArray<AActor*>();
	}

	void StartSorties(FScenario& Scenario, FAirState& State)
	{
		State.Targets.Add(Scenario.SpawnUnit(PlayerTankPath, HumanPlayer,
		                                     Scenario.GetGround(FVector(TargetRange, TargetRange * 0.5f, 0.f))));
		UEnemyRunwaySortieData* Source = LoadObject<UEnemyRunwaySortieData>(nullptr, SortieDataPath);
		if (not Scenario.Check(IsValid(Source), TEXT("sortie_data_loads")))
		{
			return;
		}
		UEnemyRunwaySortieData* Data = DuplicateObject<UEnemyRunwaySortieData>(Source, GetTransientPackage());
		for (FEnemyRunwaySortieLevel* Level : {&Data->NewToRTS, &Data->Normal, &Data->Hard, &Data->Brutal})
		{
			Level->AircraftCount = SortieAircraft;
			Level->SecondsBetweenSorties = SortiePauseSeconds;
			Level->SortieDurationSeconds = SortieDurationSeconds;
		}
		// The take-off cinematic would take over the camera of the shared process.
		Data->FirstTakeOffCinematic.bEnabled = false;
		Data->FirstSortieDelaySeconds = FirstSortieSeconds;
		State.Data.Reset(Data);
		AEnemyRunwaySortieBase* Base = SpawnDeferredAt<AEnemyRunwaySortieBase>(
			Scenario, AEnemyRunwaySortieBase::StaticClass(), FVector::ZeroVector);
		if (not IsValid(Base))
		{
			return;
		}
		SetProperty(Scenario, *Base, TEXT("SortieData"), TObjectPtr<UEnemyRunwaySortieData>(Data));
		SetProperty(Scenario, *Base, TEXT("LiftOffPoint"), FVector(RunwayLength, 0.f, 0.f));
		SetProperty(Scenario, *Base, TEXT("ClimbOutPoints"),
		            TArray<FVector>{FVector(RunwayLength * 1.5f, 0.f, ClimbHeight)});
		FinishAndTrack(Scenario, *Base);
		State.Sortie = Base;
		Base->StartRunwaySorties();
	}

	// ---------------------------------------------------------------- Supply pad and freeze strike

	void StartSupplyPad(FScenario& Scenario, FAirState& State)
	{
		ASovietAirSupplyPad* Pad = SpawnDeferredAt<ASovietAirSupplyPad>(
			Scenario, LoadClass<ASovietAirSupplyPad>(nullptr, SupplyPadPath), FVector::ZeroVector);
		if (not IsValid(Pad))
		{
			return;
		}
		FSovietAirSupplySettings& Settings = Pad->MapTest_GetEditableSettings();
		Settings.bEnabled = true;
		Settings.EnemyPlayer = EnemyPlayer;
		Settings.FirstPlaneDelaySeconds = PlaneDelaySeconds;
		Settings.SecondsBetweenPlanes = PlaneDelaySeconds;
		// No points: the enemy's resources are shared with the other scenarios.
		Settings.TrainingPointsPerDelivery = 0;
		Settings.BuildingPointsPerDelivery = 0;
		Settings.FuelBarrelsPerPlane = 1;
		Settings.MunitionCratesPerPlane = 1;
		Settings.ApproachDistance = PlaneApproachDistance;
		Settings.DepartureDistance = PlaneApproachDistance;
		FinishAndTrack(Scenario, *Pad);
		State.Pad = Pad;
		Pad->SetDeliveriesEnabled(true);
	}

	bool GetHasSupplyState(const FAirState& State, const ESovietAirSupplyState Wanted)
	{
		return not State.Pad.IsValid() or State.Pad->GetSupplyState() == Wanted;
	}

	TArray<AActor*> GetSupplyPlane(const FAirState& State)
	{
		return State.Pad.IsValid() ? TArray<AActor*>{State.Pad->GetCurrentPlane()} : TArray<AActor*>();
	}

	void FireStrike(FScenario& Scenario, FAirState& State)
	{
		State.Targets.Add(Scenario.SpawnUnit(PlayerTankPath, HumanPlayer, Scenario.GetGround(FVector::ZeroVector)));
		State.Targets.Add(Scenario.SpawnUnit(HowitzerPath, HumanPlayer,
		                                     Scenario.GetGround(FVector(0.f, PitSpacing, 0.f))));
		UFreezeStrikeSubsystem* Strikes = UFreezeStrikeSubsystem::Get(&Scenario.GetWorld());
		if (not Scenario.Check(IsValid(Strikes), TEXT("freeze_subsystem")))
		{
			return;
		}
		FFreezeStrikeOrder Order;
		Order.FiringPlayer = EnemyPlayer;
		Order.bAffectsStructures = true;
		(void)Scenario.Check(Strikes->FireStrikeAt(Scenario.GetGround(FVector::ZeroVector), Order),
		                     TEXT("strike_fires"));
	}
}

using namespace RTSCrashSuite;

// Battery: guns, crews, targets and the battery die around the supply start, the range boosts and the barrage.
RTS_CRASH_SCENARIO(FPlacementArtilleryBattery, "Enemy.Placement.Artillery.Battery", EGroup::Enemy,
                   TEXT("starting"), TEXT("supplied"), TEXT("barrage_guns"), TEXT("barrage_crews"),
                   TEXT("targets"), TEXT("battery"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	Scenario.Do(TEXT("start battery"), [&Scenario, State] { StartBattery(Scenario, *State); });
	Scenario.KillPoint(TEXT("starting"), [&Scenario, State] { return GetGuns(Scenario, *State); });
	Scenario.Wait(BatteryStartSeconds);
	Scenario.Do(TEXT("supply and target"), [&Scenario, State]
	{
		State->Targets.Add(Scenario.SpawnUnit(PlayerTankPath, HumanPlayer,
		                                      Scenario.GetGround(FVector(TargetRange, 0.f, 0.f))));
		SupplyBattery(Scenario, *State);
	});
	Scenario.KillPoint(TEXT("supplied"), [&Scenario, State] { return GetGuns(Scenario, *State); });
	Scenario.Wait(BarrageSeconds * 3.f);
	Scenario.KillPoint(TEXT("barrage_guns"), [&Scenario, State] { return GetGuns(Scenario, *State); });
	Scenario.KillPoint(TEXT("barrage_crews"), [State] { return GetAlive(State->Pits); });
	Scenario.KillPoint(TEXT("targets"), [State] { return GetAlive(State->Targets); });
	Scenario.Wait(BarrageSeconds);
	Scenario.KillPoint(TEXT("battery"), [State] { return TArray<AActor*>{State->Battery.Get()}; });
	Scenario.Wait(BarrageSeconds * 2.f);
	Scenario.Do(TEXT("end supply"), [State]
	{
		if (State->Battery.IsValid())
		{
			State->Battery->EndSupplyNow();
			(void)State->Battery->GetRemainingPitCount();
		}
	});
	Scenario.Wait(SettleSeconds);
}

// Ammo bearers walk for a supplied battery while their gun, their battery or their own route actor dies.
RTS_CRASH_SCENARIO(FPlacementAmmoBearers, "Enemy.Placement.Artillery.AmmoBearers", EGroup::Enemy, TEXT("gun"),
                   TEXT("battery"), TEXT("bearers"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	Scenario.Do(TEXT("start battery"), [&Scenario, State] { StartBattery(Scenario, *State); });
	Scenario.Wait(BatteryStartSeconds);
	Scenario.Do(TEXT("bearers and supply"), [&Scenario, State]
	{
		StartBearers(Scenario, *State);
		SupplyBattery(Scenario, *State);
	});
	Scenario.Wait(BearerWalkSeconds);
	Scenario.Do(TEXT("check bearers"), [&Scenario, State]
	{
		if (not Scenario.GetHasKilled() and State->Bearers.IsValid())
		{
			(void)Scenario.Check(State->Bearers->IsActorTickEnabled(), TEXT("bearers_walk"));
		}
	});
	Scenario.KillPoint(TEXT("gun"), [State]
	{
		return TArray<AActor*>{State->Pits.IsValidIndex(1) ? State->Pits[1].Get() : nullptr};
	});
	Scenario.KillPoint(TEXT("battery"), [State] { return TArray<AActor*>{State->Battery.Get()}; });
	Scenario.KillPoint(TEXT("bearers"), [State] { return TArray<AActor*>{State->Bearers.Get()}; });
	Scenario.Wait(BearerWalkSeconds);
}

// Parachute drop: the drop actor, its linked actor, the planes and the delivered units die mid drop. Long flight.
RTS_CRASH_SCENARIO(FPlacementAirDropParachute, "Enemy.Placement.AirDrop.Parachute", EGroup::Enemy, TEXT("waiting"),
                   TEXT("link"), TEXT("planes"), TEXT("jumpers"), TEXT("delivered"), TEXT("dropper"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	AddDropSteps(Scenario, State, EEnemyAirDropDelivery::Parachute);
}

// Cargo plane drop: the plane lands and releases units after the drop actor or the units are gone. Long flight.
RTS_CRASH_SCENARIO(FPlacementAirDropCargo, "Enemy.Placement.AirDrop.CargoPlane", EGroup::Enemy, TEXT("waiting"),
                   TEXT("link"), TEXT("planes"), TEXT("delivered"), TEXT("dropper"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	AddDropSteps(Scenario, State, EEnemyAirDropDelivery::CargoPlane);
}

// Air patrol: the base, its plane or its patrol die between the flight, the delivery and an attack order.
RTS_CRASH_SCENARIO(FPlacementAirPatrol, "Enemy.Placement.AirPatrol", EGroup::Enemy, TEXT("inbound"), TEXT("planes"),
                   TEXT("delivering"), TEXT("patrol"), TEXT("base"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	Scenario.Do(TEXT("start patrols"), [&Scenario, State] { StartPatrolBase(Scenario, *State); });
	Scenario.WaitUntil(TEXT("flight in the air"), [&Scenario, State]
	{
		return not State->Patrol.IsValid() or not GetActorsInWorld<AAircraftMaster>(Scenario).IsEmpty();
	}, ShortTimeoutSeconds);
	Scenario.KillPoint(TEXT("inbound"), [State] { return TArray<AActor*>{State->Patrol.Get()}; });
	Scenario.KillPoint(TEXT("planes"), [&Scenario] { return GetActorsInWorld<AAircraftMaster>(Scenario); });
	Scenario.WaitUntil(TEXT("first unit delivered"), [State]
	{
		return not State->Patrol.IsValid() or not GetPatrolUnits(*State).IsEmpty();
	}, FlightTimeoutSeconds);
	Scenario.KillPoint(TEXT("delivering"), [State] { return GetPatrolUnits(*State); });
	Scenario.Wait(AftermathSeconds);
	Scenario.KillPoint(TEXT("patrol"), [State] { return GetPatrolUnits(*State); });
	Scenario.Do(TEXT("attack"), [&Scenario, State]
	{
		(void)AEnemyAirPatrolBase::SendAllAirPatrolsToAttack(
			&Scenario.GetWorld(), Scenario.GetGround(FVector(-PatrolLegLength, 0.f, 0.f)));
		if (State->Patrol.IsValid())
		{
			(void)State->Patrol->GetLivingPatrolUnitCount();
		}
	});
	Scenario.KillPoint(TEXT("base"), [State] { return TArray<AActor*>{State->Patrol.Get()}; });
	Scenario.Wait(AftermathSeconds);
}

// Runway sorties: aircraft or base die before the first take-off, on the take-off roll, on the strafe and between.
RTS_CRASH_SCENARIO(FPlacementRunwaySortie, "Enemy.Placement.AirSortie.Runway", EGroup::Enemy, TEXT("waiting"),
                   TEXT("rolling"), TEXT("airborne"), TEXT("target"), TEXT("base"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	Scenario.Do(TEXT("start sorties"), [&Scenario, State] { StartSorties(Scenario, *State); });
	Scenario.KillPoint(TEXT("waiting"), [State] { return TArray<AActor*>{State->Sortie.Get()}; });
	Scenario.WaitUntil(TEXT("aircraft on the runway"), [State]
	{
		return not State->Sortie.IsValid() or State->Sortie->GetActiveAircraftCount() > 0;
	}, ShortTimeoutSeconds);
	Scenario.Wait(0.5f * SettleSeconds);
	Scenario.KillPoint(TEXT("rolling"), [&Scenario] { return GetActorsInWorld<AAircraftMaster>(Scenario); });
	Scenario.WaitUntil(TEXT("aircraft airborne"), [&Scenario, State]
	{
		return not State->Sortie.IsValid()
			or not GetAirborne(Scenario, GetActorsInWorld<AAircraftMaster>(Scenario)).IsEmpty();
	}, ShortTimeoutSeconds);
	Scenario.KillPoint(TEXT("target"), [State] { return GetAlive(State->Targets); });
	Scenario.KillPoint(TEXT("airborne"), [&Scenario]
	{
		return GetAirborne(Scenario, GetActorsInWorld<AAircraftMaster>(Scenario));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("base"), [State] { return TArray<AActor*>{State->Sortie.Get()}; });
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("stop sorties"), [State]
	{
		if (State->Sortie.IsValid())
		{
			State->Sortie->StopRunwaySorties();
		}
	});
}

// Air supply: the plane or the pad dies on the approach, while the workers unload and on the take-off. Long flight.
RTS_CRASH_SCENARIO(FPlacementAirSupplyPad, "Enemy.Placement.AirSupply.Pad", EGroup::Enemy, TEXT("approach_plane"),
                   TEXT("approach_pad"), TEXT("unload_plane"), TEXT("unload_pad"), TEXT("leaving"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	Scenario.Do(TEXT("start pad"), [&Scenario, State] { StartSupplyPad(Scenario, *State); });
	Scenario.WaitUntil(TEXT("plane approaching"), [State]
	{
		return GetHasSupplyState(*State, ESovietAirSupplyState::PlaneApproaching);
	}, ShortTimeoutSeconds);
	Scenario.KillPoint(TEXT("approach_plane"), [State] { return GetSupplyPlane(*State); });
	Scenario.KillPoint(TEXT("approach_pad"), [State] { return TArray<AActor*>{State->Pad.Get()}; });
	Scenario.WaitUntil(TEXT("unloading"), [State]
	{
		return GetHasSupplyState(*State, ESovietAirSupplyState::Unloading);
	}, FlightTimeoutSeconds);
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("unload_plane"), [State] { return GetSupplyPlane(*State); });
	Scenario.KillPoint(TEXT("unload_pad"), [State] { return TArray<AActor*>{State->Pad.Get()}; });
	Scenario.WaitUntil(TEXT("delivered"), [State]
	{
		return not State->Pad.IsValid() or State->Pad->GetCompletedDeliveries() > 0
			or State->Pad->GetLostDeliveries() > 0;
	}, FlightTimeoutSeconds);
	Scenario.KillPoint(TEXT("leaving"), [State] { return GetSupplyPlane(*State); });
	Scenario.Do(TEXT("disable deliveries"), [State]
	{
		if (State->Pad.IsValid())
		{
			State->Pad->SetDeliveriesEnabled(false);
		}
	});
	Scenario.Wait(AftermathSeconds);
}

// Freeze strike: the vehicle and the gun die before the shell lands, while frozen and before the thaw. About 22 s.
RTS_CRASH_SCENARIO(FPlacementFreezeStrike, "Enemy.Placement.FreezeStrike.Impact", EGroup::Enemy, TEXT("warning"),
                   TEXT("frozen"), TEXT("thawing"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	Scenario.Do(TEXT("fire strike"), [&Scenario, State] { FireStrike(Scenario, *State); });
	Scenario.Wait(StrikeWarningHalfSeconds);
	Scenario.KillPoint(TEXT("warning"), [State] { return GetAlive(State->Targets); });
	Scenario.Wait(StrikeAfterImpactSeconds);
	Scenario.KillPoint(TEXT("frozen"), [State] { return GetAlive(State->Targets); });
	Scenario.Wait(StrikeAfterImpactSeconds);
	Scenario.KillPoint(TEXT("thawing"), [State] { return GetAlive(State->Targets); });
	Scenario.Wait(StrikeWarningHalfSeconds);
}

// Cold mortar: the mortar dies between its battery start and the next schedule poll.
RTS_CRASH_SCENARIO(FPlacementColdMortar, "Enemy.Placement.FreezeStrike.ColdMortar", EGroup::Enemy, TEXT("standing"))
{
	using namespace Placement::Air;
	const TSharedRef<FAirState> State = MakeShared<FAirState>();
	Scenario.Do(TEXT("raise mortar"), [&Scenario, State]
	{
		AColdMortarBattery* Mortar = SpawnDeferredAt<AColdMortarBattery>(
			Scenario, AColdMortarBattery::StaticClass(), FVector::ZeroVector);
		UFreezeStrikeSubsystem* Strikes = UFreezeStrikeSubsystem::Get(&Scenario.GetWorld());
		if (not IsValid(Mortar) or not IsValid(Strikes))
		{
			return;
		}
		FinishAndTrack(Scenario, *Mortar);
		State->Targets.Add(Mortar);
		Strikes->StartColdMortarBattery(Mortar);
		(void)Scenario.Check(Strikes->GetIsColdMortarBatteryActive(), TEXT("mortar_battery_active"));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("standing"), [State] { return GetAlive(State->Targets); });
	Scenario.Wait(2.f * SettleSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
