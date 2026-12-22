// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/BombComponent/BombActor/BombActor.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"

namespace RTSCrashSuite::Weapons::Guns
{
#define RTS_CRASH_GER_TANKS "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
#define RTS_CRASH_SQUADS "/Game/RTS_Survival/Blueprints/Squads/"

	const TCHAR* const T34Path = TEXT(RTS_CRASH_GER_TANKS "Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const PanzerIVPath = TEXT(
		RTS_CRASH_GER_TANKS "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const PantherPath = TEXT(
		RTS_CRASH_GER_TANKS "Ger_Heavy/PantherG/Ger_Vehicle_PantherG.Ger_Vehicle_PantherG_C");
	const TCHAR* const RailTigerPath = TEXT(
		RTS_CRASH_GER_TANKS "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1_Rail.Ger_Vehicle_TigerH1_Rail_C");
	const TCHAR* const ShieldTankPath = TEXT(
		RTS_CRASH_GER_TANKS
		"Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J_Commander.Ger_Vehicle_PanzerIII_J_Commander_C");
	const TCHAR* const ScattererPath = TEXT(
		RTS_CRASH_GER_TANKS
		"Ger_Heavy/SturmTiger/Scatterer/Ger_Vehicle_SturmTiger_Scatterer.Ger_Vehicle_SturmTiger_Scatterer_C");
	const TCHAR* const BeamPumaPath = TEXT(
		RTS_CRASH_GER_TANKS
		"Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma_OverchargedBeam.Ger_ArmoredCar_Puma_OverchargedBeam_C");
	const TCHAR* const UnarmedTruckPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/OpelBlitz_Ref/"
		"Ger_Refinery_Truck.Ger_Refinery_Truck_C");
	const TCHAR* const FlameTroopersPath = TEXT(
		RTS_CRASH_SQUADS "Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers.Squad_Ger_FlameTroopers_C");
	const TCHAR* const LaserSquadPath = TEXT(
		RTS_CRASH_SQUADS "Rus/Elite/Rus_Squad_Elite_Kvarc77_LaserAT.Rus_Squad_Elite_Kvarc77_LaserAT_C");
	const TCHAR* const SniperSquadPath = TEXT(
		RTS_CRASH_SQUADS "Ger/ArmoryUnlocked/Squad_Ger_HazmatSniperTeam.Squad_Ger_HazmatSniperTeam_C");
	const TCHAR* const MosinPath = TEXT(RTS_CRASH_SQUADS "Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const MauserPath = TEXT(RTS_CRASH_SQUADS "Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const AirborneStukaPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/JU_87VTO/"
		"Ger_Aircraft_StukaJu87_Airborne.Ger_Aircraft_StukaJu87_Airborne_C");
	const TCHAR* const StrafeStukaPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/JU_87VTO/Ju87G/"
		"Ger_Aircraft_StukaJu87G_Airborne.Ger_Aircraft_StukaJu87G_Airborne_C");

#undef RTS_CRASH_GER_TANKS
#undef RTS_CRASH_SQUADS

	constexpr int32 ShooterPlayer = 2;
	constexpr int32 TargetPlayer = 1;
	// The AI (slot 2) only targets what the fog put in its vision; the human slot targets whatever is not hidden.
	constexpr int32 HumanSlot = 1;
	constexpr int32 AiSlot = 2;
	// Vehicles such as the refinery truck finish setting up a second after their spawn.
	constexpr float LateSetupSeconds = 2.f;
	constexpr float TankDistance = 1800.f;
	constexpr float InfantryDistance = 900.f;
	constexpr float FlameDistance = 600.f;
	constexpr float ArtilleryDistance = 3500.f;
	constexpr float SecondTargetOffset = 700.f;
	constexpr float AircraftHeight = 1800.f;
	constexpr float AircraftApproachDistance = 4000.f;
	constexpr float LoadTimeoutSeconds = 20.f;
	constexpr float FireTimeoutSeconds = 20.f;
	constexpr float AircraftTimeoutSeconds = 40.f;
	constexpr float BurstSeconds = 0.6f;
	constexpr float ReloadSeconds = 2.f;
	constexpr float AfterSeconds = 2.f;
	constexpr float NearlyDeadHealth = 1.f;

	struct FDuel
	{
		TWeakObjectPtr<AActor> Shooter;
		TWeakObjectPtr<AActor> Target;
		TWeakObjectPtr<AActor> SecondTarget;
		float TargetStrength = 0.f;
		int32 ShooterSlot = HumanSlot;
		int32 TargetSlot = AiSlot;
	};

	/** What a click picks: a squad is attacked through one of its soldiers, its controller is a hidden actor. */
	AActor* GetAimActor(const TWeakObjectPtr<AActor>& Unit)
	{
		ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		if (not IsValid(Squad))
		{
			return Unit.Get();
		}
		const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
		return Soldiers.IsEmpty() ? nullptr : Soldiers[0];
	}

	bool GetIsLoaded(const TWeakObjectPtr<AActor>& Unit)
	{
		if (not Unit.IsValid())
		{
			return false;
		}
		const ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		return not IsValid(Squad) || Squad->GetIsSquadFullyLoadedAndInitialized();
	}

	float GetHealthOf(const AActor* Actor)
	{
		if (not IsValid(Actor))
		{
			return 0.f;
		}
		const UHealthComponent* Health = Actor->FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	}

	/** Health of a unit, for a squad of all its soldiers together. */
	float GetStrength(const TWeakObjectPtr<AActor>& Unit)
	{
		ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		if (not IsValid(Squad))
		{
			return GetHealthOf(Unit.Get());
		}
		float Strength = 0.f;
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			Strength += GetHealthOf(Soldier);
		}
		return Strength;
	}

	int32 CountProjectilesInFlight(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<AProjectile> It(&World); It; ++It)
		{
			Count += It->IsHidden() ? 0 : 1;
		}
		return Count;
	}

	int32 CountFallingBombs(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<ABombActor> It(&World); It; ++It)
		{
			Count += not It->IsHidden() && It->GetVelocity().Z < 0.f ? 1 : 0;
		}
		return Count;
	}

	/** A shell is on its way or the target already lost health. */
	bool GetIsUnderFire(UWorld& World, const TSharedRef<FDuel>& Duel)
	{
		return CountProjectilesInFlight(World) > 0 || GetStrength(Duel->Target) < Duel->TargetStrength;
	}

	void OrderAttack(FScenario& Scenario, const TWeakObjectPtr<AActor>& Unit, const TWeakObjectPtr<AActor>& Target)
	{
		ICommands* Commands = Cast<ICommands>(Unit.Get());
		AActor* AimActor = GetAimActor(Target);
		if (Commands == nullptr || not IsValid(AimActor))
		{
			return;
		}
		const ECommandQueueError Error = Commands->AttackActor(AimActor, true);
		// After a kill a dying unit may refuse an order; that is no failure.
		(void)Scenario.Check(Scenario.GetHasKilled() || Error == ECommandQueueError::NoError,
		                     TEXT("attack_order_accepted"));
	}

	void OrderSurvivor(FScenario& Scenario, const TSharedRef<FDuel>& Duel)
	{
		if (not Duel->Shooter.IsValid())
		{
			return;
		}
		if (Duel->SecondTarget.IsValid())
		{
			OrderAttack(Scenario, Duel->Shooter, Duel->SecondTarget);
			return;
		}
		ICommands* Commands = Cast<ICommands>(Duel->Shooter.Get());
		if (Commands != nullptr)
		{
			Commands->AttackGround(Scenario.GetGround(FVector(TankDistance, -SecondTargetOffset, 0.f)), true);
		}
	}

	void SpawnDuel(FScenario& Scenario, const TSharedRef<FDuel>& Duel, const TCHAR* ShooterPath,
	               const TCHAR* TargetPath, const float Distance)
	{
		Scenario.Do(TEXT("spawn duel"), [&Scenario, Duel, ShooterPath, TargetPath, Distance]
		{
			Duel->Shooter = Scenario.SpawnUnit(ShooterPath, Duel->ShooterSlot, Scenario.GetGround(FVector::ZeroVector));
			Duel->Target = Scenario.SpawnUnit(TargetPath, Duel->TargetSlot,
			                                  Scenario.GetGround(FVector(Distance, 0.f, 0.f)));
			Duel->SecondTarget = Scenario.SpawnUnit(
				TargetPath, Duel->TargetSlot, Scenario.GetGround(FVector(Distance, SecondTargetOffset, 0.f)));
		});
		Scenario.WaitUntil(TEXT("units loaded"), [Duel]
		{
			return GetIsLoaded(Duel->Shooter) && GetIsLoaded(Duel->Target) && GetIsLoaded(Duel->SecondTarget);
		}, LoadTimeoutSeconds);
		Scenario.Wait(LateSetupSeconds);
		// A weapon silently drops an order on a target its side cannot see.
		Scenario.WaitUntil(TEXT("shooter sees target"), [Duel]
		{
			return RTSFunctionLibrary::RTSIsVisibleTarget(GetAimActor(Duel->Target), Duel->ShooterSlot);
		}, LoadTimeoutSeconds);
	}

	/**
	 * @brief Shooter and target die at each stage of one engagement: aiming, first shot in the air, burst, reload.
	 * The survivor is sent after the next target, which is when what it cached about the dead one is used.
	 */
	void BuildDuel(FScenario& Scenario, const TCHAR* ShooterPath, const TCHAR* TargetPath, const float Distance)
	{
		const TSharedRef<FDuel> Duel = MakeShared<FDuel>();
		SpawnDuel(Scenario, Duel, ShooterPath, TargetPath, Distance);
		Scenario.Do(TEXT("attack"), [&Scenario, Duel]
		{
			Duel->TargetStrength = GetStrength(Duel->Target);
			OrderAttack(Scenario, Duel->Shooter, Duel->Target);
		});
		Scenario.Wait(0.1f);
		Scenario.KillPoint(TEXT("aim_target"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.WaitUntil(TEXT("under fire"), [&Scenario, Duel]
		{
			return Scenario.GetHasKilled() || GetIsUnderFire(Scenario.GetWorld(), Duel);
		}, FireTimeoutSeconds);
		Scenario.KillPoint(TEXT("shot_shooter"), [Duel] { return TArray<AActor*>{Duel->Shooter.Get()}; });
		Scenario.KillPoint(TEXT("shot_target"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.Wait(BurstSeconds);
		Scenario.KillPoint(TEXT("burst_both"),
		                   [Duel] { return TArray<AActor*>{Duel->Shooter.Get(), Duel->Target.Get()}; });
		Scenario.Do(TEXT("order survivor"), [&Scenario, Duel] { OrderSurvivor(Scenario, Duel); });
		Scenario.Wait(ReloadSeconds);
		// Return fire can wipe out an infantry shooter first; then a surviving target takes its place.
		Scenario.KillPoint(TEXT("reload_shooter"), [Duel]
		{
			return TArray<AActor*>{Duel->Shooter.IsValid() ? Duel->Shooter.Get() : Duel->SecondTarget.Get()};
		});
		Scenario.Wait(AfterSeconds);
	}

	/** The shell that is in the air kills its target after the unit that fired it is gone: kill credit and XP. */
	void BuildLethalShellFromDeadShooter(FScenario& Scenario)
	{
		const TSharedRef<FDuel> Duel = MakeShared<FDuel>();
		SpawnDuel(Scenario, Duel, PanzerIVPath, UnarmedTruckPath, TankDistance);
		Scenario.Do(TEXT("weaken targets and attack"), [&Scenario, Duel]
		{
			for (const TWeakObjectPtr<AActor>& Target : {Duel->Target, Duel->SecondTarget})
			{
				UHealthComponent* Health = Target.IsValid()
					                           ? Target->FindComponentByClass<UHealthComponent>()
					                           : nullptr;
				if (IsValid(Health))
				{
					Health->SetCurrentHealth(NearlyDeadHealth);
				}
			}
			OrderAttack(Scenario, Duel->Shooter, Duel->Target);
		});
		Scenario.WaitUntil(TEXT("shell in air"),
		                   [&Scenario] { return CountProjectilesInFlight(Scenario.GetWorld()) > 0; },
		                   FireTimeoutSeconds);
		Scenario.Do(TEXT("still weakened"), [&Scenario, Duel]
		{
			(void)Scenario.Check(GetHealthOf(Duel->Target.Get()) <= NearlyDeadHealth, TEXT("target_still_weakened"));
		});
		Scenario.KillPoint(TEXT("shell_in_air"), [Duel] { return TArray<AActor*>{Duel->Shooter.Get()}; });
		Scenario.WaitUntil(TEXT("weakened target dies"), [&Scenario, Duel]
		{
			return Scenario.GetHasKilled() || GetHealthOf(Duel->Target.Get()) <= 0.f;
		}, FireTimeoutSeconds);
		Scenario.Wait(AfterSeconds);
		Scenario.Do(TEXT("order survivor"), [&Scenario, Duel] { OrderSurvivor(Scenario, Duel); });
		Scenario.Wait(AfterSeconds * 2.f);
	}

	/** Units with next-tick and short timers from BeginPlay die in the frame they spawned. */
	void BuildSpawnFrameDeath(FScenario& Scenario, const TCHAR* ClassPath)
	{
		const TSharedRef<FDuel> Duel = MakeShared<FDuel>();
		Scenario.Do(TEXT("spawn"), [&Scenario, Duel, ClassPath]
		{
			Duel->Shooter = Scenario.SpawnUnit(ClassPath, TargetPlayer, Scenario.GetGround(FVector::ZeroVector));
			Duel->Target = Scenario.SpawnUnit(ClassPath, TargetPlayer,
			                                  Scenario.GetGround(FVector(0.f, SecondTargetOffset, 0.f)));
		});
		const FVictimGetter GetBoth = [Duel]
		{
			return TArray<AActor*>{Duel->Shooter.Get(), Duel->Target.Get()};
		};
		Scenario.KillPoint(TEXT("same_frame"), GetBoth);
		Scenario.Wait(0.05f);
		Scenario.KillPoint(TEXT("next_tick"), GetBoth);
		Scenario.Wait(0.7f);
		Scenario.KillPoint(TEXT("first_timers"), GetBoth);
		Scenario.Wait(AfterSeconds);
	}

	bool GetIsShieldUp(const TWeakObjectPtr<AActor>& Unit)
	{
		const UShieldComponent* Shield = Unit.IsValid() ? Unit->FindComponentByClass<UShieldComponent>() : nullptr;
		return IsValid(Shield) && Shield->GetIsShieldActive();
	}

	/** A shielded tank is shot at; it dies with its shield up, hit and recharging, with shield timers running. */
	void BuildShieldedTarget(FScenario& Scenario)
	{
		const TSharedRef<FDuel> Duel = MakeShared<FDuel>();
		SpawnDuel(Scenario, Duel, T34Path, ShieldTankPath, TankDistance);
		Scenario.Wait(1.f);
		Scenario.Do(TEXT("raise shields"), [&Scenario, Duel]
		{
			for (const TWeakObjectPtr<AActor>& Target : {Duel->Target, Duel->SecondTarget})
			{
				ICommands* Commands = Cast<ICommands>(Target.Get());
				if (Commands != nullptr)
				{
					const ECommandQueueError Error = Commands->ActivateShield(true);
					(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("shield_order_accepted"));
				}
			}
		});
		Scenario.WaitUntil(TEXT("shield active"), [Duel] { return GetIsShieldUp(Duel->Target); }, LoadTimeoutSeconds);
		Scenario.KillPoint(TEXT("active"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.Do(TEXT("attack"), [&Scenario, Duel] { OrderAttack(Scenario, Duel->Shooter, Duel->Target); });
		Scenario.WaitUntil(TEXT("shell in air"), [&Scenario]
		{
			return Scenario.GetHasKilled() || CountProjectilesInFlight(Scenario.GetWorld()) > 0;
		}, FireTimeoutSeconds);
		Scenario.KillPoint(TEXT("shot_target"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.WaitUntil(TEXT("shield took damage"), [&Scenario, Duel]
		{
			const UShieldComponent* Shield =
				Duel->Target.IsValid() ? Duel->Target->FindComponentByClass<UShieldComponent>() : nullptr;
			return Scenario.GetHasKilled()
				|| (IsValid(Shield) && Shield->GetCurrentShields() < Shield->GetMaxShields());
		}, FireTimeoutSeconds);
		Scenario.KillPoint(TEXT("damaged"),
		                   [Duel] { return TArray<AActor*>{Duel->Target.Get(), Duel->SecondTarget.Get()}; });
		Scenario.Do(TEXT("order survivor"), [&Scenario, Duel] { OrderSurvivor(Scenario, Duel); });
		Scenario.Wait(AfterSeconds * 2.f);
	}

	/** A splitter shell holds a timer on weapon and shell for its apex; the shooter dies before it. */
	void BuildSplitterShell(FScenario& Scenario)
	{
		const TSharedRef<FDuel> Duel = MakeShared<FDuel>();
		SpawnDuel(Scenario, Duel, ScattererPath, UnarmedTruckPath, ArtilleryDistance);
		Scenario.Do(TEXT("attack"), [&Scenario, Duel] { OrderAttack(Scenario, Duel->Shooter, Duel->Target); });
		Scenario.WaitUntil(TEXT("shell in air"),
		                   [&Scenario] { return CountProjectilesInFlight(Scenario.GetWorld()) > 0; },
		                   AircraftTimeoutSeconds);
		Scenario.KillPoint(TEXT("before_apex"), [Duel] { return TArray<AActor*>{Duel->Shooter.Get()}; });
		Scenario.KillPoint(TEXT("target_gone"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.Wait(5.f);
	}

	void SpawnAirAttack(FScenario& Scenario, const TSharedRef<FDuel>& Duel, const TCHAR* AircraftPath)
	{
		Scenario.Do(TEXT("spawn aircraft and targets"), [&Scenario, Duel, AircraftPath]
		{
			const FVector Sky = Scenario.GetGround(FVector::ZeroVector) + FVector(0.f, 0.f, AircraftHeight);
			Duel->Shooter = Scenario.SpawnUnit(AircraftPath, TargetPlayer, Sky);
			Duel->Target = Scenario.SpawnUnit(
				T34Path, ShooterPlayer, Scenario.GetGround(FVector(AircraftApproachDistance, 0.f, 0.f)));
			Duel->SecondTarget = Scenario.SpawnUnit(
				T34Path, ShooterPlayer,
				Scenario.GetGround(FVector(AircraftApproachDistance, SecondTargetOffset, 0.f)));
		});
		Scenario.Wait(1.f);
	}

	UBombComponent* GetBombBay(const TWeakObjectPtr<AActor>& Aircraft)
	{
		const AAircraftMaster* Master = Cast<AAircraftMaster>(Aircraft.Get());
		return IsValid(Master) ? Master->GetBombComponent() : nullptr;
	}

	/** Bombs in the air and the interval timer running while aircraft or target go. */
	void BuildFallingBombs(FScenario& Scenario)
	{
		const TSharedRef<FDuel> Duel = MakeShared<FDuel>();
		SpawnAirAttack(Scenario, Duel, AirborneStukaPath);
		Scenario.Do(TEXT("drop bombs on target"), [&Scenario, Duel]
		{
			UBombComponent* Bombs = GetBombBay(Duel->Shooter);
			if (Scenario.Check(IsValid(Bombs), TEXT("has_bomb_bay")) && Duel->Target.IsValid())
			{
				Bombs->StartThrowingBombs(Duel->Target.Get());
			}
		});
		Scenario.WaitUntil(TEXT("bombs falling"),
		                   [&Scenario] { return CountFallingBombs(Scenario.GetWorld()) > 0; }, FireTimeoutSeconds);
		Scenario.KillPoint(TEXT("target"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.Wait(0.3f);
		Scenario.KillPoint(TEXT("aircraft"), [Duel] { return TArray<AActor*>{Duel->Shooter.Get()}; });
		Scenario.Wait(5.f);
	}

	/** The whole attack run by order: dive bombing or strafing, with the delayed impacts of the strafe gun. */
	void BuildAttackRun(FScenario& Scenario, const TCHAR* AircraftPath)
	{
		const TSharedRef<FDuel> Duel = MakeShared<FDuel>();
		SpawnAirAttack(Scenario, Duel, AircraftPath);
		Scenario.Do(TEXT("attack"), [&Scenario, Duel]
		{
			Duel->TargetStrength = GetStrength(Duel->Target);
			OrderAttack(Scenario, Duel->Shooter, Duel->Target);
		});
		Scenario.Wait(1.f);
		Scenario.KillPoint(TEXT("approach_target"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.WaitUntil(TEXT("attack reaches target"), [&Scenario, Duel]
		{
			return Scenario.GetHasKilled() || GetIsUnderFire(Scenario.GetWorld(), Duel)
				|| CountFallingBombs(Scenario.GetWorld()) > 0;
		}, AircraftTimeoutSeconds);
		Scenario.KillPoint(TEXT("firing_aircraft"), [Duel] { return TArray<AActor*>{Duel->Shooter.Get()}; });
		Scenario.KillPoint(TEXT("firing_target"), [Duel] { return TArray<AActor*>{Duel->Target.Get()}; });
		Scenario.Wait(0.3f);
		Scenario.Do(TEXT("order survivor"), [&Scenario, Duel]
		{
			OrderAttack(Scenario, Duel->Shooter, Duel->SecondTarget);
		});
		Scenario.Wait(5.f);
	}
}

using namespace RTSCrashSuite;

#define RTS_CRASH_DUEL_PHASES \
	TEXT("aim_target"), TEXT("shot_shooter"), TEXT("shot_target"), TEXT("burst_both"), TEXT("reload_shooter")

RTS_CRASH_SCENARIO(FWeaponsTankShell, "Weapons.Duel.TankShell", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, PanzerIVPath, T34Path, TankDistance);
}

// PantherG carries a hull machine gun with its own search timer next to the turret.
RTS_CRASH_SCENARIO(FWeaponsHullGun, "Weapons.Duel.HullGun", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, PantherPath, MosinPath, InfantryDistance);
}

RTS_CRASH_SCENARIO(FWeaponsSmallArms, "Weapons.Duel.SmallArms", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, MauserPath, MosinPath, InfantryDistance);
}

RTS_CRASH_SCENARIO(FWeaponsFlame, "Weapons.Duel.FlameThrower", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, FlameTroopersPath, MosinPath, FlameDistance);
}

RTS_CRASH_SCENARIO(FWeaponsLaser, "Weapons.Duel.Laser", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, LaserSquadPath, UnarmedTruckPath, InfantryDistance);
}

RTS_CRASH_SCENARIO(FWeaponsBeam, "Weapons.Duel.OverchargedBeam", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, BeamPumaPath, T34Path, TankDistance);
}

RTS_CRASH_SCENARIO(FWeaponsRailgun, "Weapons.Duel.Railgun", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, RailTigerPath, T34Path, TankDistance);
}

RTS_CRASH_SCENARIO(FWeaponsSniper, "Weapons.Duel.Sniper", EGroup::Field, RTS_CRASH_DUEL_PHASES)
{
	using namespace RTSCrashSuite::Weapons::Guns;
	BuildDuel(Scenario, SniperSquadPath, MosinPath, InfantryDistance);
}

#undef RTS_CRASH_DUEL_PHASES

RTS_CRASH_SCENARIO(FWeaponsDeadShooterKills, "Weapons.Shell.DeadShooterKills", EGroup::Field, TEXT("shell_in_air"))
{
	RTSCrashSuite::Weapons::Guns::BuildLethalShellFromDeadShooter(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsSplitter, "Weapons.Shell.Splitter", EGroup::Field, TEXT("before_apex"),
                   TEXT("target_gone"))
{
	RTSCrashSuite::Weapons::Guns::BuildSplitterShell(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsShield, "Weapons.Shield.TargetDies", EGroup::Field, TEXT("active"), TEXT("shot_target"),
                   TEXT("damaged"))
{
	RTSCrashSuite::Weapons::Guns::BuildShieldedTarget(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsBombs, "Weapons.Air.FallingBombs", EGroup::Field, TEXT("target"), TEXT("aircraft"))
{
	RTSCrashSuite::Weapons::Guns::BuildFallingBombs(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsDive, "Weapons.Air.DiveAttack", EGroup::Field, TEXT("approach_target"),
                   TEXT("firing_aircraft"), TEXT("firing_target"))
{
	RTSCrashSuite::Weapons::Guns::BuildAttackRun(Scenario, RTSCrashSuite::Weapons::Guns::AirborneStukaPath);
}

RTS_CRASH_SCENARIO(FWeaponsStrafe, "Weapons.Air.Strafe", EGroup::Field, TEXT("approach_target"),
                   TEXT("firing_aircraft"), TEXT("firing_target"))
{
	RTSCrashSuite::Weapons::Guns::BuildAttackRun(Scenario, RTSCrashSuite::Weapons::Guns::StrafeStukaPath);
}

RTS_CRASH_SCENARIO(FWeaponsSpawnShieldTank, "Weapons.SpawnFrame.ShieldTank", EGroup::Field, TEXT("same_frame"),
                   TEXT("next_tick"), TEXT("first_timers"))
{
	RTSCrashSuite::Weapons::Guns::BuildSpawnFrameDeath(Scenario, RTSCrashSuite::Weapons::Guns::ShieldTankPath);
}

RTS_CRASH_SCENARIO(FWeaponsSpawnSquad, "Weapons.SpawnFrame.Squad", EGroup::Field, TEXT("same_frame"),
                   TEXT("next_tick"), TEXT("first_timers"))
{
	RTSCrashSuite::Weapons::Guns::BuildSpawnFrameDeath(Scenario, RTSCrashSuite::Weapons::Guns::FlameTroopersPath);
}

#endif // RTS_WITH_CRASH_SUITE
