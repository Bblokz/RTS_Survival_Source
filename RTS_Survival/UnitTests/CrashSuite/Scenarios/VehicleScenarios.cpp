// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/DigInWall.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/CrewRepairAbilityTypes.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleTypes.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/VehicleCrush/RTSVehicleCrushSettings.h"
#include "RTS_Survival/Units/Tanks/VehicleCrush/RTSVehicleCrushSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSCrashSuite::Vehicles::Tanks
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float SettleSeconds = 1.5f;
	constexpr float ShortSeconds = 0.5f;
	constexpr float FightSeconds = 3.f;
	constexpr float AfterKillSeconds = 3.f;
	constexpr float EventTimeoutSeconds = 30.f;
	constexpr float DigTimeoutSeconds = 40.f;
	constexpr float CombatRange = 2500.f;
	constexpr float CloseRange = 1600.f;
	constexpr float DriveDistance = 3500.f;
	constexpr float CrushSquadDistance = 1600.f;
	constexpr float SoldierSpacingAcross = 55.f;
	constexpr float SoldierSpacingAlong = 90.f;
	constexpr float SoldierLift = 100.f;
	constexpr float QueueSeconds = 6.f;
	constexpr float NavSettleSeconds = 3.f;
	constexpr float RepairSquadForward = 300.f;
	constexpr float RepairSquadSide = 900.f;
	constexpr float SideOffset = 600.f;
	constexpr float DamagedHealthShare = 0.5f;
	constexpr float DamagedModuleFraction = 0.3f;
	constexpr int32 ForcedSurvivors = 3;
	constexpr float LethalDamage = 1.e8f;

	const TCHAR* const PanzerIV = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/"
		"Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const Tiger = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/"
		"Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C");
	const TCHAR* const T34 = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/"
		"Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const DigInCar = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz231/"
		"Ger_ArmoredCar_Sdkfz_231_MG231.Ger_ArmoredCar_Sdkfz_231_MG231_C");
	const TCHAR* const RocketTank = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/JagdPanther/"
		"Ger_Vehicle_JagdPanther.Ger_Vehicle_JagdPanther_C");
	const TCHAR* const AimAbilityCarrier = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Panzerwerfer/"
		"Ger_Vehicle_Panzerwerfer.Ger_Vehicle_Panzerwerfer_C");
	const TCHAR* const AttachedMortarCarrier = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer38T/"
		"Ger_Vehicle_Panzer38T.Ger_Vehicle_Panzer38T_C");
	const TCHAR* const AttachedWeaponCarrier = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/E50/"
		"Ger_Vehicle_E50.Ger_Vehicle_E50_C");
	const TCHAR* const BehaviourCarrier = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/E25/"
		"Ger_Vehicle_E25.Ger_Vehicle_E25_C");
	const TCHAR* const ModeCarrier = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Wespe/"
		"Ger_Vehicle_Wespe_CamouflagedNest.Ger_Vehicle_Wespe_CamouflagedNest_C");
	const TCHAR* const RusSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const Engineers = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers.Squad_Ger_SturmPioneers_C");
	const TCHAR* const SurvivorsVariable = TEXT("rts.CrewEscape.ForceSurvivors");

	/** The actors of one run; weak because any of them can be the victim. */
	struct FCombatants
	{
		TWeakObjectPtr<AActor> Lead;
		TWeakObjectPtr<AActor> Wingman;
		TWeakObjectPtr<AActor> Target;
		TWeakObjectPtr<AActor> Wall;
		TArray<TWeakObjectPtr<ASquadController>> EscapeSquads;
		TSet<TWeakObjectPtr<AActor>> DestructiblesBefore;
		float DodgeChanceBefore = 0.f;
		float Value = 0.f;
		int32 Count = 0;
	};

	using FState = TSharedRef<FCombatants>;

	TArray<AActor*> Existing(const TArray<TWeakObjectPtr<AActor>>& Actors)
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

	/** @return The commands of a unit that can still take orders; the player cannot order a wreck. */
	ICommands* GetLivingCommands(const TWeakObjectPtr<AActor>& Unit)
	{
		if (not Unit.IsValid() || not RTSFunctionLibrary::RTSIsValid(Unit.Get()))
		{
			return nullptr;
		}
		return Cast<ICommands>(Unit.Get());
	}

	FRotator FacingForward()
	{
		return FRotator::ZeroRotator;
	}

	void OrderAttack(const TWeakObjectPtr<AActor>& Unit, const TWeakObjectPtr<AActor>& Target)
	{
		ICommands* Commands = GetLivingCommands(Unit);
		if (Commands && Target.IsValid())
		{
			(void)Commands->AttackActor(Target.Get(), true);
		}
	}

	/** Gives every survivor new work, which is when references to the dead are used again. */
	void OrderSurvivors(const FScenario& Scenario, const FState& State)
	{
		const FVector Far = Scenario.GetGround(FVector(DriveDistance, SideOffset, 0.f));
		for (const TWeakObjectPtr<AActor>& Unit : {State->Lead, State->Wingman, State->Target})
		{
			ICommands* Commands = GetLivingCommands(Unit);
			if (not Commands)
			{
				continue;
			}
			(void)Commands->AttackGround(Far, true);
			(void)Commands->StopCommand();
			(void)Commands->AttackMoveToLocation(Far, true, FacingForward());
		}
	}

	void SpawnDuel(FScenario& Scenario, const FState& State, const TCHAR* LeadClass, const float Range,
	               const TCHAR* TargetClass = T34)
	{
		Scenario.Do(TEXT("spawn"), [&Scenario, State, LeadClass, Range, TargetClass]
		{
			State->Lead = Scenario.SpawnUnit(LeadClass, HumanPlayer, Scenario.GetGround(FVector::ZeroVector));
			State->Target = Scenario.SpawnUnit(TargetClass, EnemyPlayer, Scenario.GetGround(FVector(Range, 0.f, 0.f)));
			(void)Scenario.Check(State->Lead.IsValid() && State->Target.IsValid(), TEXT("units_spawned"));
		});
		Scenario.Wait(SettleSeconds);
	}

	void LockWeapons(const TWeakObjectPtr<AActor>& Unit)
	{
		if (ATankMaster* Tank = Cast<ATankMaster>(Unit.Get()))
		{
			Tank->AcquireMountedWeaponLock(Tank);
		}
	}

	bool GetIsSquadReady(const TWeakObjectPtr<AActor>& Unit)
	{
		const ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		return not Squad || Squad->GetIsSquadFullyLoadedAndInitialized();
	}

	bool FireAbility(ICommands& Commands, const EAbilityID Ability, const FVector& Location)
	{
		const TArray<FUnitAbilityEntry> Entries = Commands.GetUnitAbilityEntries();
		const FUnitAbilityEntry* Entry = Entries.FindByPredicate(
			[Ability](const FUnitAbilityEntry& Candidate) { return Candidate.AbilityId == Ability; });
		if (Entry == nullptr)
		{
			return false;
		}
		ECommandQueueError Result = ECommandQueueError::NoError;
		if (Ability == EAbilityID::IdFireRockets)
		{
			Result = Commands.FireRockets(true);
		}
		else if (Ability == EAbilityID::IdAimAbility)
		{
			Result = Commands.AimAbility(Location, true, static_cast<EAimAbilityType>(Entry->CustomType));
		}
		else if (Ability == EAbilityID::IdAttachedWeapon)
		{
			Result = Commands.FireAttachedWeaponAbility(
				Location, true, static_cast<EAttachWeaponAbilitySubType>(Entry->CustomType));
		}
		else if (Ability == EAbilityID::IdApplyBehaviour)
		{
			Result = Commands.ActivateBehaviourAbility(static_cast<EBehaviourAbilityType>(Entry->CustomType), true);
		}
		else if (Ability == EAbilityID::IdActivateMode)
		{
			Result = Commands.ActivateModeAbility(static_cast<EModeAbilityType>(Entry->CustomType), true);
		}
		return Result == ECommandQueueError::NoError;
	}

	/** Carrier uses one ability on an enemy and dies (or loses the target) right away and while it is running. */
	void BuildAbility(FScenario& Scenario, const TCHAR* CarrierClass, const EAbilityID Ability,
	                  const TCHAR* TargetClass = T34)
	{
		const FState State = MakeShared<FCombatants>();
		SpawnDuel(Scenario, State, CarrierClass, CombatRange, TargetClass);
		if (TargetClass == Tiger)
		{
			Scenario.Do(TEXT("target holds fire"), [State] { LockWeapons(State->Target); });
		}
		Scenario.Do(TEXT("use ability"), [&Scenario, State, Ability]
		{
			ICommands* Commands = GetLivingCommands(State->Lead);
			const FVector Aim = State->Target.IsValid() ? State->Target->GetActorLocation() : Scenario.GetArena();
			(void)Scenario.Check(Commands && FireAbility(*Commands, Ability, Aim), TEXT("ability_accepted"));
		});
		const FVictimGetter Victims = [State] { return Existing({State->Lead, State->Target}); };
		Scenario.KillPoint(TEXT("ordered"), Victims);
		Scenario.Wait(ShortSeconds);
		Scenario.KillPoint(TEXT("active"), Victims);
		Scenario.Wait(FightSeconds);
		Scenario.Do(TEXT("target still there"), [&Scenario, State]
		{
			(void)Scenario.Check(Scenario.GetHasKilled() || GetLivingCommands(State->Target), TEXT("target_alive"));
		});
		Scenario.KillPoint(TEXT("late"), Victims);
		Scenario.Do(TEXT("order survivors"), [&Scenario, State] { OrderSurvivors(Scenario, State); });
		Scenario.Wait(AfterKillSeconds);
	}

	void StartDigging(FScenario& Scenario, const FState& State)
	{
		Scenario.Do(TEXT("spawn"), [&Scenario, State]
		{
			State->Lead = Scenario.SpawnUnit(DigInCar, HumanPlayer, Scenario.GetGround(FVector::ZeroVector));
		});
		Scenario.Wait(SettleSeconds);
		Scenario.Do(TEXT("dig in"), [&Scenario, State]
		{
			ICommands* Commands = GetLivingCommands(State->Lead);
			(void)Scenario.Check(Commands && Commands->DigIn(true) == ECommandQueueError::NoError, TEXT("dig_in"));
		});
		Scenario.WaitUntil(TEXT("wall spawned"), [&Scenario, State]
		{
			for (TActorIterator<ADigInWall> Wall(&Scenario.GetWorld()); Wall; ++Wall)
			{
				State->Wall = *Wall;
				Scenario.Track(*Wall);
				return true;
			}
			return false;
		}, EventTimeoutSeconds);
	}

	bool GetIsDugIn(const FState& State)
	{
		const AActor* Lead = State->Lead.Get();
		const UDigInComponent* DigIn = Lead ? Lead->FindComponentByClass<UDigInComponent>() : nullptr;
		return DigIn && DigIn->GetIsDugIn();
	}

	void OrderOutOfCover(const FScenario& Scenario, const FState& State)
	{
		if (ICommands* Commands = GetLivingCommands(State->Lead))
		{
			(void)Commands->BreakCover(true);
			(void)Commands->MoveToLocation(
				Scenario.GetGround(FVector(DriveDistance, 0.f, 0.f)), false, FacingForward());
		}
	}

	/** Damages a tank's modules as a save game would, so crew repair has work. */
	bool DamageModules(ATankMaster& Tank)
	{
		FVehicleModuleSaveData Data = Tank.ExportVehicleModuleSaveData();
		for (FVehicleModuleSavedInstance& Module : Data.Modules)
		{
			Module.HealthFraction = DamagedModuleFraction;
		}
		return not Data.Modules.IsEmpty() && Tank.ImportVehicleModuleSaveData(Data);
	}

	float GetHealth(const TWeakObjectPtr<AActor>& Unit)
	{
		const AActor* Actor = Unit.Get();
		const UHealthComponent* Health = Actor ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		return Health ? Health->GetCurrentHealth() : 0.f;
	}

	void SetForcedSurvivors(const int32 Survivors)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(SurvivorsVariable))
		{
			Variable->Set(Survivors, ECVF_SetByCode);
		}
	}

	/** @return The squads that exist now but not before; those are the escaping crew. */
	TArray<AActor*> FindCrewSquads(const FScenario& Scenario, const FState& State)
	{
		TArray<AActor*> Crew;
		for (TActorIterator<ASquadController> Squad(&Scenario.GetWorld()); Squad; ++Squad)
		{
			if (not State->EscapeSquads.Contains(*Squad))
			{
				Crew.Add(*Squad);
			}
		}
		return Crew;
	}

	void KillTankForEscape(FScenario& Scenario, const FState& State)
	{
		SetForcedSurvivors(ForcedSurvivors);
		for (TActorIterator<ASquadController> Squad(&Scenario.GetWorld()); Squad; ++Squad)
		{
			State->EscapeSquads.Add(*Squad);
		}
		if (not Scenario.Check(State->Lead.IsValid(), TEXT("tank_spawned")))
		{
			return;
		}
		for (TActorIterator<ADestructableEnvActor> Actor(&Scenario.GetWorld()); Actor; ++Actor)
		{
			State->DestructiblesBefore.Add(*Actor);
		}
		UGameplayStatics::ApplyDamage(State->Lead.Get(), LethalDamage, nullptr, nullptr, UDamageType::StaticClass());
	}

	/** @return The wreck (spawned by the death, possibly later than it) and the dead tank while it still exists. */
	TArray<AActor*> FindWreck(FScenario& Scenario, const FState& State)
	{
		TArray<AActor*> Wreck;
		for (TActorIterator<ADestructableEnvActor> Actor(&Scenario.GetWorld()); Actor; ++Actor)
		{
			if (not State->DestructiblesBefore.Contains(*Actor))
			{
				Scenario.Track(*Actor);
				Wreck.Add(*Actor);
			}
		}
		if (State->Lead.IsValid())
		{
			Wreck.Add(State->Lead.Get());
		}
		return Wreck;
	}

	/** Puts the soldiers right in the tank's lane with dodging off, so the hull is sure to reach them. */
	void PlaceSoldiersInLane(FScenario& Scenario, const FState& State)
	{
		ASquadController* Squad = Cast<ASquadController>(State->Target.Get());
		URTSVehicleCrushSettings* Settings = GetMutableDefault<URTSVehicleCrushSettings>();
		State->DodgeChanceBefore = Settings->DodgeChance;
		Settings->DodgeChance = 0.f;
		if (not IsValid(Squad))
		{
			return;
		}
		int32 Index = 0;
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			if (not IsValid(Soldier))
			{
				continue;
			}
			const float Across = ((Index % 3) - 1) * SoldierSpacingAcross;
			const float Along = CrushSquadDistance + (Index / 3) * SoldierSpacingAlong;
			const FVector Spot = Scenario.GetGround(FVector(Along, Across, 0.f)) + FVector(0.f, 0.f, SoldierLift);
			Soldier->Force_TerminateMovement();
			Soldier->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			++Index;
		}
		(void)Scenario.Check(Index > 0 || Scenario.GetHasKilled(), TEXT("soldiers_in_lane"));
	}

	bool GetIsEscapeRunning(const FScenario& Scenario)
	{
		const UVehicleCrewEscapeSubsystem* Escape = Scenario.GetWorld().GetSubsystem<UVehicleCrewEscapeSubsystem>();
		return Escape && Escape->GetActiveRunCount() > 0;
	}

	int32 GetCrushCount(const FScenario& Scenario)
	{
		const URTSVehicleCrushSubsystem* Crush = Scenario.GetWorld().GetSubsystem<URTSVehicleCrushSubsystem>();
		return Crush ? Crush->GetCrushCount() : 0;
	}
}

using namespace RTSCrashSuite;

// Turrets aiming and shells in the air while the shooter, the target or a second shooter dies.
RTS_CRASH_SCENARIO(FVehiclesDuel, "Vehicles.Tank.Duel", EGroup::Field, TEXT("aiming"), TEXT("shooting"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	SpawnDuel(Scenario, State, Tiger, CombatRange, Tiger);
	Scenario.Do(TEXT("open fire"), [&Scenario, State]
	{
		State->Wingman = Scenario.SpawnUnit(PanzerIV, HumanPlayer, Scenario.GetGround(FVector(0.f, SideOffset, 0.f)));
		OrderAttack(State->Lead, State->Target);
		OrderAttack(State->Wingman, State->Target);
		OrderAttack(State->Target, State->Lead);
	});
	const FVictimGetter Victims = [State] { return Existing({State->Target, State->Lead}); };
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("aiming"), Victims);
	Scenario.Wait(FightSeconds);
	Scenario.Do(TEXT("still fighting"), [&Scenario, State]
	{
		(void)Scenario.Check(Scenario.GetHasKilled() || GetLivingCommands(State->Target), TEXT("target_alive"));
	});
	Scenario.KillPoint(TEXT("shooting"), Victims);
	Scenario.Do(TEXT("order survivors"), [&Scenario, State] { OrderSurvivors(Scenario, State); });
	Scenario.Wait(AfterKillSeconds);
}

// Orders queued on an enemy that dies before the queue reaches them.
RTS_CRASH_SCENARIO(FVehiclesQueuedTarget, "Vehicles.Tank.QueuedTarget", EGroup::Field,
                   TEXT("queued"), TEXT("moving"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	SpawnDuel(Scenario, State, PanzerIV, DriveDistance);
	Scenario.Do(TEXT("queue move, attack, move"), [&Scenario, State]
	{
		ICommands* Commands = GetLivingCommands(State->Lead);
		if (not Scenario.Check(Commands && State->Target.IsValid(), TEXT("units_ready")))
		{
			return;
		}
		const FVector Side = Scenario.GetGround(FVector(0.f, DriveDistance, 0.f));
		(void)Commands->MoveToLocation(Side, true, FacingForward());
		(void)Scenario.Check(Commands->AttackActor(State->Target.Get(), false) == ECommandQueueError::NoError,
		                     TEXT("attack_queued"));
		(void)Commands->RotateTowards(FRotator(0.f, 180.f, 0.f), false);
		(void)Commands->ReverseUnitToLocation(Scenario.GetArena(), false);
	});
	const FVictimGetter Victims = [State] { return Existing({State->Target, State->Lead}); };
	Scenario.KillPoint(TEXT("queued"), Victims);
	Scenario.Wait(FightSeconds);
	Scenario.KillPoint(TEXT("moving"), Victims);
	Scenario.Wait(QueueSeconds);
}

// Crush overlap bookkeeping while the hull or the soldiers under it die.
RTS_CRASH_SCENARIO(FVehiclesCrush, "Vehicles.Tank.Crush", EGroup::Field, TEXT("approaching"), TEXT("crushing"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	Scenario.Do(TEXT("spawn and drive through"), [&Scenario, State]
	{
		State->Lead = Scenario.SpawnUnit(Tiger, HumanPlayer, Scenario.GetGround(FVector::ZeroVector));
		State->Target = Scenario.SpawnUnit(
			RusSquad, EnemyPlayer, Scenario.GetGround(FVector(CrushSquadDistance, 0.f, 0.f)));
		State->Count = GetCrushCount(Scenario);
	});
	Scenario.WaitUntil(TEXT("squad loaded"), [State] { return GetIsSquadReady(State->Target); },
	                   EventTimeoutSeconds);
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("drive"), [&Scenario, State]
	{
		// The tank's machine guns would kill the soldiers before the hull reaches them.
		LockWeapons(State->Lead);
		PlaceSoldiersInLane(Scenario, State);
		ICommands* Commands = GetLivingCommands(State->Lead);
		const FVector Goal = Scenario.GetGround(FVector(DriveDistance, 0.f, 0.f));
		(void)Scenario.Check(
			Commands && Commands->MoveToLocation(Goal, true, FacingForward()) == ECommandQueueError::NoError,
			TEXT("drive_ordered"));
	});
	const FVictimGetter Victims = [State] { return Existing({State->Lead, State->Target}); };
	Scenario.KillPoint(TEXT("approaching"), Victims);
	Scenario.WaitUntil(TEXT("first crush"), [&Scenario, State] { return GetCrushCount(Scenario) > State->Count; },
	                   EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("crushing"), Victims);
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("restore dodging"), [State]
	{
		GetMutableDefault<URTSVehicleCrushSettings>()->DodgeChance = State->DodgeChanceBefore;
	});
}

// Dig-in: the wall's mesh load and build timer against the death of the tank or of the wall.
RTS_CRASH_SCENARIO(FVehiclesDigBuilding, "Vehicles.DigIn.Building", EGroup::Field, TEXT("tank"), TEXT("wall"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	StartDigging(Scenario, State);
	Scenario.KillPoint(TEXT("tank"), [State] { return Existing({State->Lead}); });
	Scenario.KillPoint(TEXT("wall"), [State] { return Existing({State->Wall}); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("order out"), [&Scenario, State] { OrderOutOfCover(Scenario, State); });
	Scenario.Wait(AfterKillSeconds);
}

RTS_CRASH_SCENARIO(FVehiclesDugIn, "Vehicles.DigIn.DugIn", EGroup::Field, TEXT("tank"), TEXT("wall"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	StartDigging(Scenario, State);
	Scenario.WaitUntil(TEXT("dug in"), [State] { return GetIsDugIn(State); }, DigTimeoutSeconds);
	Scenario.KillPoint(TEXT("tank"), [State] { return Existing({State->Lead}); });
	Scenario.KillPoint(TEXT("wall"), [State] { return Existing({State->Wall}); });
	Scenario.Do(TEXT("order out"), [&Scenario, State] { OrderOutOfCover(Scenario, State); });
	Scenario.Wait(AfterKillSeconds);
}

// Cover is broken while the wall still rises, then both ends die.
RTS_CRASH_SCENARIO(FVehiclesDigBreak, "Vehicles.DigIn.Break", EGroup::Field, TEXT("breaking"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	StartDigging(Scenario, State);
	Scenario.Do(TEXT("break cover"), [&Scenario, State] { OrderOutOfCover(Scenario, State); });
	Scenario.KillPoint(TEXT("breaking"), [State] { return Existing({State->Lead, State->Wall}); });
	Scenario.Wait(AfterKillSeconds);
}

// Crew escape: preload, spawn and run of the crew against the wreck or the crew itself disappearing.
RTS_CRASH_SCENARIO(FVehiclesCrewEscape, "Vehicles.Death.CrewEscape", EGroup::Field,
                   TEXT("wreck_at_once"), TEXT("wreck_running"), TEXT("crew"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State]
	{
		State->Lead = Scenario.SpawnUnit(PanzerIV, HumanPlayer, Scenario.GetGround(FVector::ZeroVector));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("knock out"), [&Scenario, State] { KillTankForEscape(Scenario, State); });
	Scenario.KillPoint(TEXT("wreck_at_once"), [&Scenario, State] { return FindWreck(Scenario, State); });
	Scenario.WaitUntil(TEXT("escape runs"), [&Scenario] { return GetIsEscapeRunning(Scenario); },
	                   EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("wreck_running"), [&Scenario, State] { return FindWreck(Scenario, State); });
	Scenario.WaitUntil(TEXT("crew out"), [&Scenario, State] { return not FindCrewSquads(Scenario, State).IsEmpty(); },
	                   EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("crew"), [&Scenario, State] { return FindCrewSquads(Scenario, State); });
	Scenario.Wait(FightSeconds);
	Scenario.Do(TEXT("restore"), [] { SetForcedSurvivors(INDEX_NONE); });
}

// Engineers walk to a damaged tank and repair it; the tank drives off, or either side dies.
RTS_CRASH_SCENARIO(FVehiclesRepair, "Vehicles.Repair.Engineers", EGroup::Field,
                   TEXT("walking"), TEXT("repairing"), TEXT("driving_off"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	Scenario.Do(TEXT("spawn and damage"), [&Scenario, State]
	{
		State->Lead = Scenario.SpawnUnit(Tiger, HumanPlayer, Scenario.GetGround(FVector(CloseRange, 0.f, 0.f)));
		State->Wingman = Scenario.SpawnUnit(
			Engineers, HumanPlayer, Scenario.GetGround(FVector(RepairSquadForward, RepairSquadSide, 0.f)));
	});
	// The order needs a loaded squad and navigation rebuilt around the parked tank.
	Scenario.WaitUntil(TEXT("squad loaded"), [State] { return GetIsSquadReady(State->Wingman); },
	                   EventTimeoutSeconds);
	Scenario.Wait(NavSettleSeconds);
	Scenario.WaitUntil(TEXT("navigation built"), [&Scenario]
	{
		return not UNavigationSystemV1::IsNavigationBeingBuilt(&Scenario.GetWorld());
	}, EventTimeoutSeconds);
	Scenario.Do(TEXT("order repair"), [&Scenario, State]
	{
		ICommands* Squad = GetLivingCommands(State->Wingman);
		if (not Scenario.Check(Squad && State->Lead.IsValid(), TEXT("units_ready")))
		{
			return;
		}
		const float Damage = GetHealth(State->Lead) * DamagedHealthShare;
		UGameplayStatics::ApplyDamage(State->Lead.Get(), Damage, nullptr, nullptr, UDamageType::StaticClass());
		State->Value = GetHealth(State->Lead);
		(void)Scenario.Check(Squad->RepairActor(State->Lead.Get(), true) == ECommandQueueError::NoError,
		                     TEXT("repair_ordered"));
	});
	const FVictimGetter Victims = [State] { return Existing({State->Lead, State->Wingman}); };
	Scenario.KillPoint(TEXT("walking"), Victims);
	Scenario.WaitUntil(TEXT("health rises"), [State] { return GetHealth(State->Lead) > State->Value; },
	                   EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("repairing"), Victims);
	Scenario.Do(TEXT("drive off"), [&Scenario, State]
	{
		if (ICommands* Tank = GetLivingCommands(State->Lead))
		{
			(void)Tank->MoveToLocation(
				Scenario.GetGround(FVector(DriveDistance, 0.f, 0.f)), true, FacingForward());
		}
	});
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("driving_off"), Victims);
	Scenario.Wait(QueueSeconds);
}

// The vehicle's own crew repair holds weapon and ability locks and a timer when it dies or is switched off.
RTS_CRASH_SCENARIO(FVehiclesSelfRepair, "Vehicles.Repair.Crew", EGroup::Field, TEXT("repairing"), TEXT("stopped"))
{
	using namespace Vehicles::Tanks;
	const FState State = MakeShared<FCombatants>();
	SpawnDuel(Scenario, State, PanzerIV, DriveDistance);
	Scenario.Do(TEXT("damage modules and repair"), [&Scenario, State]
	{
		ATankMaster* Tank = Cast<ATankMaster>(State->Lead.Get());
		if (not Scenario.Check(IsValid(Tank) && DamageModules(*Tank), TEXT("modules_damaged")))
		{
			return;
		}
		ICommands* Commands = Cast<ICommands>(Tank);
		(void)Commands->CrewRepair(ECrewRepairAbilityType::EnableRepair, true);
		(void)Scenario.Check(Tank->GetIsCrewRepairActive(), TEXT("crew_repair_active"));
	});
	const FVictimGetter Victims = [State] { return Existing({State->Lead}); };
	Scenario.Wait(FightSeconds);
	Scenario.KillPoint(TEXT("repairing"), Victims);
	Scenario.Do(TEXT("stop repair"), [State]
	{
		if (ICommands* Commands = GetLivingCommands(State->Lead))
		{
			(void)Commands->CrewRepair(ECrewRepairAbilityType::DisableRepair, true);
		}
	});
	Scenario.KillPoint(TEXT("stopped"), Victims);
	Scenario.Wait(AfterKillSeconds);
}

RTS_CRASH_SCENARIO(FVehiclesRockets, "Vehicles.Ability.Rockets", EGroup::Field,
                   TEXT("ordered"), TEXT("active"), TEXT("late"))
{
	using namespace Vehicles::Tanks;
	BuildAbility(Scenario, RocketTank, EAbilityID::IdFireRockets);
}

RTS_CRASH_SCENARIO(FVehiclesAimAbility, "Vehicles.Ability.Aim", EGroup::Field,
                   TEXT("ordered"), TEXT("active"), TEXT("late"))
{
	using namespace Vehicles::Tanks;
	BuildAbility(Scenario, AimAbilityCarrier, EAbilityID::IdAimAbility);
}

RTS_CRASH_SCENARIO(FVehiclesAttachedWeapon, "Vehicles.Ability.AttachedWeapon", EGroup::Field,
                   TEXT("ordered"), TEXT("active"), TEXT("late"))
{
	using namespace Vehicles::Tanks;
	BuildAbility(Scenario, AttachedWeaponCarrier, EAbilityID::IdAttachedWeapon, Tiger);
}

RTS_CRASH_SCENARIO(FVehiclesAttachedMortar, "Vehicles.Ability.AttachedMortar", EGroup::Field,
                   TEXT("ordered"), TEXT("active"), TEXT("late"))
{
	using namespace Vehicles::Tanks;
	BuildAbility(Scenario, AttachedMortarCarrier, EAbilityID::IdAttachedWeapon, Tiger);
}

RTS_CRASH_SCENARIO(FVehiclesBehaviourAbility, "Vehicles.Ability.Behaviour", EGroup::Field,
                   TEXT("ordered"), TEXT("active"), TEXT("late"))
{
	using namespace Vehicles::Tanks;
	BuildAbility(Scenario, BehaviourCarrier, EAbilityID::IdApplyBehaviour);
}

RTS_CRASH_SCENARIO(FVehiclesModeAbility, "Vehicles.Ability.Mode", EGroup::Field,
                   TEXT("ordered"), TEXT("active"), TEXT("late"))
{
	using namespace Vehicles::Tanks;
	BuildAbility(Scenario, ModeCarrier, EAbilityID::IdActivateMode);
}

#endif // RTS_WITH_CRASH_SUITE
