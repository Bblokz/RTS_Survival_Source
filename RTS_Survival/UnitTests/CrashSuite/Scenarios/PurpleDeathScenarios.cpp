// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevour.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponState/TeamWeaponState.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

/** Vehicles that the Purple Death takes while something else depends on them. */
namespace RTSCrashSuite::Swallowed
{
	const TCHAR* const HalfTrack = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_Transport/Ger_ArmoredCar_251_Transport.Ger_ArmoredCar_251_Transport_C");
	const TCHAR* const TowCar = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz-250/Ger_ArmoredCar_Sdkfz250.Ger_ArmoredCar_Sdkfz250_C");
	const TCHAR* const Panzer = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	const TCHAR* const HarvesterTank = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C");
	const TCHAR* const HqTruck = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const TCHAR* const RifleSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const PioneerSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers.Squad_Ger_SturmPioneers_C");
	const TCHAR* const GunSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak38_50mm/Ger_SquadTW_Pak38.Ger_SquadTW_Pak38_C");

	constexpr int32 HumanPlayer = 1;
	constexpr float LoadTimeoutSeconds = 15.f;
	constexpr float EventTimeoutSeconds = 25.f;
	constexpr float SettleSeconds = 1.5f;
	constexpr float HalfSinkSeconds = 2.f;
	constexpr float AftermathSeconds = 4.f;
	constexpr float VehicleDistance = 900.f;
	constexpr int32 HarvesterLoad = 300;
	constexpr float DamagedShare = 0.5f;
	// Four times what a half-track lasts: the cover has to reach it first.
	constexpr float TakenTimeoutSeconds = 120.f;
	constexpr float NestReachCm = 2500.f;
	constexpr float NestSpeedCm = 200.f;
	constexpr float NestDistance = 1300.f;
	constexpr float SlowedShare = 0.61f;

	struct FState
	{
		TWeakObjectPtr<ATankMaster> Vehicle;
		TWeakObjectPtr<ATankMaster> Headquarters;
		TWeakObjectPtr<ASquadController> Squad;
		TWeakObjectPtr<ATeamWeapon> Gun;
		TArray<TWeakObjectPtr<ASquadUnit>> Soldiers;
		int32 Resources = 0;
		// Only compared, never followed: the vehicle is gone by then.
		const void* VehicleAddress = nullptr;
		FName Nest;
	};

	using FStateRef = TSharedRef<FState>;

	bool GetIsAlive(const TWeakObjectPtr<ATankMaster>& Vehicle)
	{
		return Vehicle.IsValid() && Vehicle->IsUnitAlive();
	}

	int32 CountResources(const FScenario& Scenario)
	{
		const UPlayerResourceManager* const Manager = FRTS_Statics::GetPlayerResourceManager(&Scenario.GetWorld());
		int32 Sum = 0;
		for (const ERTSResourceType Type : {ERTSResourceType::Resource_Metal, ERTSResourceType::Resource_Radixite,
		                                    ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel})
		{
			Sum += IsValid(Manager) ? Manager->GetResourceAmount(Type) : 0;
		}
		return Sum;
	}

	// Not by number: units of the scenario before can still leave the list.
	bool GetIsOnList(const FScenario& Scenario, const void* const Vehicle)
	{
		const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&Scenario.GetWorld());
		return IsValid(Units) && Vehicle != nullptr && Units->GetTanksOfPlayerView(HumanPlayer).ContainsByPredicate(
			[Vehicle](const ATankMaster* const Tank) { return Tank == Vehicle; });
	}

	int32 CountLivingSoldiers(const FStateRef& State)
	{
		int32 Num = 0;
		for (const TWeakObjectPtr<ASquadUnit>& Soldier : State->Soldiers)
		{
			Num += Soldier.IsValid() && Soldier->IsUnitAlive() ? 1 : 0;
		}
		return Num;
	}

	TArray<AActor*> GetVehicle(const FStateRef& State)
	{
		return TArray<AActor*>{State->Vehicle.Get()};
	}

	/** The vehicle and, when wanted, a squad next to it. The counts are taken without the vehicle. */
	void QueueUnits(FScenario& Scenario, const FStateRef& State, const TCHAR* const VehicleClass, const TCHAR* const SquadClass)
	{
		Scenario.Do(TEXT("spawn units"), [&Scenario, State, VehicleClass, SquadClass]
		{
			State->Vehicle = Scenario.SpawnUnitAs<ATankMaster>(VehicleClass, HumanPlayer, Scenario.GetArena());
			State->Squad = SquadClass == nullptr ? nullptr : Scenario.SpawnUnitAs<ASquadController>(
				SquadClass, HumanPlayer, Scenario.GetGround(FVector(-VehicleDistance, 0.f, 0.f)));
		});
		Scenario.WaitUntil(TEXT("squad loaded"), [State]
		{
			return not State->Squad.IsValid() || State->Squad->GetIsSquadFullyLoadedAndInitialized();
		}, LoadTimeoutSeconds);
		Scenario.Wait(SettleSeconds);
		Scenario.Do(TEXT("count"), [&Scenario, State]
		{
			for (ASquadUnit* const Soldier : State->Squad.IsValid() ? State->Squad->GetSquadUnitsChecked() : TArray<ASquadUnit*>())
			{
				State->Soldiers.Add(Soldier);
			}
			State->Resources = CountResources(Scenario);
			State->VehicleAddress = State->Vehicle.Get();
			(void)Scenario.Check(GetIsOnList(Scenario, State->VehicleAddress), TEXT("vehicle_is_counted"));
		});
	}

	bool TryBoard(const FStateRef& State)
	{
		UCargoSquad* const Cargo = State->Squad.IsValid() ? State->Squad->FindComponentByClass<UCargoSquad>() : nullptr;
		constexpr bool bSwapAbilities = true;
		return IsValid(Cargo) && State->Vehicle.IsValid() && Cargo->EnterCargoImmediateInternal(State->Vehicle.Get(), bSwapAbilities);
	}

	bool GetIsInside(const FStateRef& State)
	{
		const UCargoSquad* const Cargo = State->Squad.IsValid() ? State->Squad->FindComponentByClass<UCargoSquad>() : nullptr;
		return IsValid(Cargo) && Cargo->GetIsInsideCargo();
	}

	/** The end of the clock without the clock: sinks, can be killed meanwhile, and is gone without giving anything. */
	void QueueSwallow(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("sinks"), [&Scenario, State]
		{
			if (State->Vehicle.IsValid())
			{
				State->Vehicle->BeginSwallowed();
			}
		});
		Scenario.Wait(HalfSinkSeconds);
		Scenario.KillPoint(TEXT("sinking"), [State] { return GetVehicle(State); });
		Scenario.Wait(HalfSinkSeconds);
		Scenario.Do(TEXT("is lost"), [State]
		{
			if (State->Vehicle.IsValid())
			{
				State->Vehicle->DieSwallowed();
			}
		});
		Scenario.Wait(AftermathSeconds);
		Scenario.Do(TEXT("look at the loss"), [&Scenario, State]
		{
			(void)Scenario.Check(not GetIsAlive(State->Vehicle), TEXT("vehicle_is_gone"));
			(void)Scenario.Check(not GetIsOnList(Scenario, State->VehicleAddress), TEXT("vehicle_is_no_longer_counted"));
			(void)Scenario.Check(CountResources(Scenario) == State->Resources, TEXT("nobody_gets_resources"));
		});
	}
}

using namespace RTSCrashSuite;

// Passengers that are still inside at the end die with the vehicle.
RTS_CRASH_SCENARIO(FSwallowedPassengers, "Vehicles.Swallowed.Passengers", EGroup::Field, TEXT("sinking"))
{
	using namespace Swallowed;
	const FStateRef State = MakeShared<FState>();
	QueueUnits(Scenario, State, HalfTrack, RifleSquad);
	Scenario.Do(TEXT("board"), [&Scenario, State] { (void)Scenario.Check(TryBoard(State), TEXT("squad_is_inside")); });
	Scenario.Wait(SettleSeconds);
	QueueSwallow(Scenario, State);
	Scenario.Do(TEXT("count the dead"), [&Scenario, State]
	{
		(void)Scenario.Check(Scenario.GetHasKilled() || CountLivingSoldiers(State) == 0, TEXT("passengers_died_with_it"));
	});
}

// The gun on the hook is let go: it stays on the ground with its crew.
RTS_CRASH_SCENARIO(FSwallowedTowCar, "Vehicles.Swallowed.TowCar", EGroup::Field, TEXT("sinking"))
{
	using namespace Swallowed;
	const FStateRef State = MakeShared<FState>();
	QueueUnits(Scenario, State, TowCar, GunSquad);
	Scenario.Do(TEXT("hook the gun"), [&Scenario, State]
	{
		const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(State->Squad.Get());
		State->Gun = IsValid(Crew) ? Crew->GetControlledTeamWeaponNoReport() : nullptr;
		(void)Scenario.Check(State->Gun.IsValid() && State->Vehicle.IsValid() && State->Vehicle->TowActor(
			State->Gun.Get(), ETowedActorTarget::TowTeamWeapon, true) == ECommandQueueError::NoError, TEXT("tow_accepted"));
	});
	Scenario.WaitUntil(TEXT("hooked"), [State]
	{
		return State->Gun.IsValid() && State->Vehicle.IsValid() && State->Gun->GetAttachParentActor() == State->Vehicle.Get();
	}, EventTimeoutSeconds);
	QueueSwallow(Scenario, State);
	Scenario.Do(TEXT("look at the gun"), [&Scenario, State]
	{
		(void)Scenario.Check(State->Gun.IsValid() && State->Gun->IsUnitAlive(), TEXT("gun_stays"));
		(void)Scenario.Check(State->Gun.IsValid() && State->Gun->GetAttachParentActor() == nullptr, TEXT("gun_is_off_the_hook"));
		(void)Scenario.Check(CountLivingSoldiers(State) == State->Soldiers.Num(), TEXT("gun_crew_lives"));
	});
}

// The load goes down with the harvester.
RTS_CRASH_SCENARIO(FSwallowedHarvester, "Vehicles.Swallowed.Harvester", EGroup::Field, TEXT("sinking"))
{
	using namespace Swallowed;
	const FStateRef State = MakeShared<FState>();
	QueueUnits(Scenario, State, HarvesterTank, nullptr);
	Scenario.Do(TEXT("load it"), [&Scenario, State]
	{
		UHarvester* const Harvester = State->Vehicle.IsValid() ? State->Vehicle->FindComponentByClass<UHarvester>() : nullptr;
		if (not Scenario.Check(IsValid(Harvester), TEXT("has_a_harvester")))
		{
			return;
		}
		Harvester->MapTest_SetCargo(ERTSResourceType::Resource_Metal, HarvesterLoad);
		(void)Scenario.Check(Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Metal) > 0, TEXT("has_a_load"));
	});
	QueueSwallow(Scenario, State);
}

// Pioneers repair it when it goes: their order ends and they live.
RTS_CRASH_SCENARIO(FSwallowedInRepair, "Vehicles.Swallowed.InRepair", EGroup::Field, TEXT("sinking"))
{
	using namespace Swallowed;
	const FStateRef State = MakeShared<FState>();
	const TSharedRef<float> DamagedHealth = MakeShared<float>(0.f);
	QueueUnits(Scenario, State, Panzer, PioneerSquad);
	Scenario.Do(TEXT("damage and repair"), [&Scenario, State, DamagedHealth]
	{
		const UHealthComponent* const Health = State->Vehicle.IsValid() ? State->Vehicle->FindComponentByClass<UHealthComponent>() : nullptr;
		if (not Scenario.Check(IsValid(Health) && State->Squad.IsValid(), TEXT("repair_setup")))
		{
			return;
		}
		(void)State->Vehicle->TakeDamage(Health->GetCurrentHealth() * DamagedShare, FDamageEvent(), nullptr, nullptr);
		*DamagedHealth = Health->GetCurrentHealth();
		(void)Scenario.Check(State->Squad->RepairActor(State->Vehicle.Get(), true) == ECommandQueueError::NoError, TEXT("repair_accepted"));
	});
	Scenario.WaitUntil(TEXT("health rises"), [State, DamagedHealth]
	{
		const UHealthComponent* const Health = State->Vehicle.IsValid() ? State->Vehicle->FindComponentByClass<UHealthComponent>() : nullptr;
		return IsValid(Health) && Health->GetCurrentHealth() > *DamagedHealth;
	}, EventTimeoutSeconds);
	QueueSwallow(Scenario, State);
	Scenario.Do(TEXT("look at the pioneers"), [&Scenario, State]
	{
		(void)Scenario.Check(CountLivingSoldiers(State) == State->Soldiers.Num(), TEXT("pioneers_live"));
		(void)Scenario.Check(State->Squad.IsValid() && State->Squad->GetActiveCommandID() != EAbilityID::IdRepair, TEXT("repair_has_ended"));
	});
}

namespace RTSCrashSuite::Swallowed
{
	/** Nothing but the clock may end this: the nest, the half-track and the headquarters stay healthy. */
	UPurpleDeathGrowthSubsystem* KeepAlive(const FScenario& Scenario, const FStateRef& State)
	{
		UPurpleDeathGrowthSubsystem* const Growth = Scenario.GetWorld().GetSubsystem<UPurpleDeathGrowthSubsystem>();
		if (not IsValid(Growth))
		{
			return nullptr;
		}
		constexpr float Everything = 1.f;
		(void)Growth->HealBody(State->Nest, Everything);
		for (const TWeakObjectPtr<ATankMaster>& Vehicle : {State->Vehicle, State->Headquarters})
		{
			UHealthComponent* const Health = GetIsAlive(Vehicle) ? Vehicle->FindComponentByClass<UHealthComponent>() : nullptr;
			if (IsValid(Health))
			{
				(void)Health->Heal(Health->GetMaxHealth());
			}
		}
		return Growth;
	}

	void QueueNest(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("headquarters truck and nest"), [&Scenario, State]
		{
			static int32 NumNests = 0;
			State->Nest = FName(TEXT("Nest_Crash"), ++NumNests);
			State->Headquarters = Scenario.SpawnUnitAs<ATankMaster>(
				HqTruck, HumanPlayer, Scenario.GetGround(FVector(2.f * NestDistance, 0.f, 0.f)));
			UPurpleDeathGrowthSubsystem* const Growth = Scenario.GetWorld().GetSubsystem<UPurpleDeathGrowthSubsystem>();
			if (not Scenario.Check(IsValid(Growth), TEXT("has_a_growth")))
			{
				return;
			}
			Growth->SetDangerous(true);
			(void)Scenario.Check(Growth->OpenNest(State->Nest, Scenario.GetGround(FVector(NestDistance, 0.f, 0.f)), NestReachCm,
			                                      NestSpeedCm), TEXT("nest_opens"));
		});
	}

	void QueueEndOfNest(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("nest dies"), [&Scenario, State]
		{
			if (UPurpleDeathGrowthSubsystem* const Growth = Scenario.GetWorld().GetSubsystem<UPurpleDeathGrowthSubsystem>())
			{
				Growth->KillGrowth(State->Nest);
				Growth->SetDangerous(false);
			}
		});
	}
}

// The whole clock: passengers get out at 60 %, nobody gets in again, it is lost; the headquarters beside it is not.
RTS_CRASH_SCENARIO(FSwallowedByCover, "Vehicles.Swallowed.ByCover", EGroup::Field, TEXT("slowed"))
{
	using namespace Swallowed;
	const FStateRef State = MakeShared<FState>();
	QueueUnits(Scenario, State, HalfTrack, RifleSquad);
	Scenario.Do(TEXT("board"), [&Scenario, State] { (void)Scenario.Check(TryBoard(State), TEXT("squad_is_inside")); });
	QueueNest(Scenario, State);
	Scenario.WaitUntil(TEXT("slowed"), [&Scenario, State]
	{
		(void)KeepAlive(Scenario, State);
		const float Share = State->Vehicle.IsValid() ? FPurpleDeathDevour::GetClockShare(*State->Vehicle) : 0.f;
		return Share > SlowedShare;
	}, TakenTimeoutSeconds);
	Scenario.Do(TEXT("look at the passengers"), [&Scenario, State]
	{
		(void)Scenario.Check(State->Squad.IsValid() && not GetIsInside(State), TEXT("passengers_got_out"));
		(void)Scenario.Check(CountLivingSoldiers(State) > 0, TEXT("passengers_got_out_alive"));
		(void)Scenario.Check(not TryBoard(State), TEXT("nobody_gets_in_again"));
	});
	Scenario.KillPoint(TEXT("slowed"), [State] { return GetVehicle(State); });
	Scenario.WaitUntil(TEXT("lost"), [&Scenario, State]
	{
		(void)KeepAlive(Scenario, State);
		return not GetIsAlive(State->Vehicle);
	}, TakenTimeoutSeconds);
	Scenario.Do(TEXT("look at the headquarters"), [&Scenario, State]
	{
		const UPurpleDeathGrowthSubsystem* const Growth = KeepAlive(Scenario, State);
		(void)Scenario.Check(GetIsAlive(State->Headquarters), TEXT("headquarters_stays"));
		(void)Scenario.Check(State->Headquarters.IsValid() && FPurpleDeathDevour::GetClockShare(*State->Headquarters) <= 0.f,
		                     TEXT("headquarters_has_no_clock"));
		(void)Scenario.Check(Scenario.GetHasKilled() || (IsValid(Growth) && State->Headquarters.IsValid() &&
			Growth->IsCovered(State->Headquarters->GetActorLocation())), TEXT("headquarters_stands_in_the_cover"));
		(void)Scenario.Check(CountResources(Scenario) == State->Resources, TEXT("nobody_gets_resources"));
	});
	QueueEndOfNest(Scenario, State);
	Scenario.Wait(AftermathSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
