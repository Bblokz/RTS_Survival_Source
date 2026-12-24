// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSCrashSuite::Squads::Cargo
{
	const TCHAR* const MauserSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const MachineGunSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_MG34.Squad_Ger_MG34_C");
	const TCHAR* const MosinSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const HalfTrack = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_Transport/Ger_ArmoredCar_251_Transport.Ger_ArmoredCar_251_Transport_C");
	const TCHAR* const GarrisonBunker = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/GarrisonableBuildings/Bunkers/BP_Garrison_Bunker_1.BP_Garrison_Bunker_1_C");
	const TCHAR* const FieldKitSoldier = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Ger_Inf_ScavengerRifle.Ger_Inf_ScavengerRifle_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float LoadTimeoutSeconds = 15.f;
	constexpr float BoardTimeoutSeconds = 10.f;
	constexpr float ShortWaitSeconds = 0.5f;
	constexpr float ShuffleWaitSeconds = 3.5f;
	constexpr float AftermathSeconds = 3.f;
	constexpr float CarrierDistance = 900.f;
	constexpr float SecondSquadOffset = 500.f;
	constexpr float EnemyDistance = 2200.f;
	constexpr float DriveDistance = 3000.f;
	constexpr float BailOutHealthKept = 0.5f;
	constexpr int32 GarrisonDamagePercent = 40;
	constexpr int32 FullDamagePercent = 100;
	constexpr float SettleSeconds = 1.f;
	constexpr float ApproachAftermathSeconds = 5.f;
	constexpr float BoardingWaitSeconds = 4.f;
	constexpr float DriveSeconds = 1.f;
	constexpr float ExitStepSeconds = 0.1f;
	constexpr float FieldKitLoadSeconds = 3.f;
	constexpr float FireFightSeconds = 2.f;
	constexpr float SoldierKillDamage = 100000000.f;

	using FSquadPtr = TWeakObjectPtr<ASquadController>;

	struct FState
	{
		FSquadPtr Own;
		FSquadPtr Second;
		FSquadPtr Enemy;
		TWeakObjectPtr<AActor> Carrier;
		TWeakObjectPtr<AActor> OtherCarrier;
	};

	using FStateRef = TSharedRef<FState>;

	TArray<AActor*> Soldiers(const FSquadPtr& Squad)
	{
		TArray<AActor*> Result;
		if (not Squad.IsValid())
		{
			return Result;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			Result.Add(Soldier);
		}
		return Result;
	}

	TArray<AActor*> Controller(const FSquadPtr& Squad)
	{
		return TArray<AActor*>{Squad.Get()};
	}

	TArray<AActor*> Single(const TWeakObjectPtr<AActor>& Actor)
	{
		return TArray<AActor*>{Actor.Get()};
	}

	bool IsReady(const FSquadPtr& Squad)
	{
		return not Squad.IsValid() || Squad->GetIsSquadFullyLoadedAndInitialized();
	}

	bool IsInside(const FSquadPtr& Squad)
	{
		if (not Squad.IsValid())
		{
			return false;
		}
		const UCargoSquad* const CargoSquad = Squad->FindComponentByClass<UCargoSquad>();
		return IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
	}

	UCargo* GetCargo(const TWeakObjectPtr<AActor>& Carrier)
	{
		return Carrier.IsValid() ? Carrier->FindComponentByClass<UCargo>() : nullptr;
	}

	FSquadPtr SpawnSquad(FScenario& Scenario, const TCHAR* ClassPath, const int32 Player, const FVector& Offset)
	{
		return Scenario.SpawnUnitAs<ASquadController>(ClassPath, Player, Scenario.GetGround(Offset));
	}

	void QueueSquadAndCarrier(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("spawn squad and half track"), [&Scenario, State]
		{
			State->Own = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector::ZeroVector);
			State->Carrier = Scenario.SpawnUnit(HalfTrack, HumanPlayer,
			                                    Scenario.GetGround(FVector(CarrierDistance, 0.f, 0.f)));
		});
		Scenario.WaitUntil(TEXT("squad loaded"), [State] { return IsReady(State->Own); }, LoadTimeoutSeconds);
		Scenario.Wait(SettleSeconds);
	}

	void OrderEnter(FScenario& Scenario, const FSquadPtr& Squad, const TWeakObjectPtr<AActor>& Carrier,
	                const bool bMustBeAccepted)
	{
		if (not Squad.IsValid() || not Carrier.IsValid())
		{
			return;
		}
		const ECommandQueueError Error = Squad->EnterCargo(Carrier.Get(), true);
		if (bMustBeAccepted)
		{
			(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("enter_accepted"));
		}
	}

	/** Writes where every soldier is, so a missed arrival can be told apart from a refused or never issued order. */
	void LogArrival(const TCHAR* What, const FSquadPtr& Squad, const AActor* Target)
	{
		if (not Squad.IsValid() || not IsValid(Target))
		{
			return;
		}
		const FVector TargetLocation = Target->GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("RTS_CRASH_DIAG %s squad=%s command=%s target=%s target_speed=%.0f"), What,
		       *Squad->GetName(), *UEnum::GetValueAsString(Squad->GetActiveCommandID()), *TargetLocation.ToCompactString(),
		       Target->GetVelocity().Size());
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_CRASH_DIAG %s soldier=%s at=%s distance_2d=%.0f speed=%.0f pathing=%d"),
			       What, *Soldier->GetName(), *Soldier->GetActorLocation().ToCompactString(),
			       FVector::Dist2D(Soldier->GetActorLocation(), TargetLocation), Soldier->GetVelocity().Size(),
			       Soldier->GetIsPathFollowingActive() ? 1 : 0);
		}
	}

	void QueueBoard(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("board"), [&Scenario, State] { OrderEnter(Scenario, State->Own, State->Carrier, true); });
		Scenario.WaitUntil(TEXT("squad inside"), [State]
		{
			return not State->Own.IsValid() || not State->Carrier.IsValid() || IsInside(State->Own);
		}, BoardTimeoutSeconds);
		Scenario.Do(TEXT("log boarding"), [State] { LogArrival(TEXT("board"), State->Own, State->Carrier.Get()); });
	}

	void OrderExit(const FSquadPtr& Squad)
	{
		if (Squad.IsValid())
		{
			(void)Squad->ExitCargo(true);
		}
	}

	/** Gets every surviving squad out and marching, whatever happened to its carrier. */
	void QueueExitAndMarch(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("survivors leave"), [State]
		{
			OrderExit(State->Own);
			OrderExit(State->Second);
		});
		Scenario.Wait(SettleSeconds);
		Scenario.Do(TEXT("survivors march"), [&Scenario, State]
		{
			for (const FSquadPtr& Squad : {State->Own, State->Second})
			{
				if (Squad.IsValid())
				{
					(void)Squad->MoveToLocation(Scenario.GetGround(FVector(0.f, CarrierDistance, 0.f)), true,
					                            FRotator::ZeroRotator);
				}
			}
		});
		Scenario.Wait(AftermathSeconds);
	}

	void DriveCarrier(FScenario& Scenario, const FStateRef& State)
	{
		if (ICommands* const Carrier = Cast<ICommands>(State->Carrier.Get()))
		{
			(void)Carrier->MoveToLocation(Scenario.GetGround(FVector(DriveDistance, 0.f, 0.f)), true,
			                              FRotator::ZeroRotator);
		}
	}

	void QueueSpawnBunker(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("spawn squad and bunker"), [&Scenario, State]
		{
			State->Own = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector::ZeroVector);
			UClass* const BunkerClass = LoadClass<AActor>(nullptr, GarrisonBunker);
			if (not Scenario.Check(IsValid(BunkerClass), TEXT("bunker_class_loads")))
			{
				return;
			}
			State->Carrier = Scenario.GetWorld().SpawnActor<AActor>(
				BunkerClass, Scenario.GetGround(FVector(CarrierDistance, 0.f, 0.f)), FRotator::ZeroRotator);
			(void)Scenario.Check(State->Carrier.IsValid(), TEXT("bunker_spawns"));
			Scenario.Track(State->Carrier.Get());
		});
		Scenario.WaitUntil(TEXT("squad loaded"), [State] { return IsReady(State->Own); }, LoadTimeoutSeconds);
		Scenario.Wait(SettleSeconds);
	}

	/** One soldier dies where it is, in every run of the scenario, before the kill points that follow. */
	void QueueLoseOneSoldier(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.Do(TEXT("one soldier dies"), [State]
		{
			const TArray<AActor*> Own = Soldiers(State->Own);
			if (not Own.IsEmpty())
			{
				UGameplayStatics::ApplyDamage(Own[0], SoldierKillDamage, nullptr, nullptr, UDamageType::StaticClass());
			}
		});
	}

	/** The second squad is inside, or gave the order up (no room left or the carrier is gone). */
	void QueueSecondSettled(FScenario& Scenario, const FStateRef& State)
	{
		Scenario.WaitUntil(TEXT("second squad settled"), [&Scenario, State]
		{
			if (Scenario.GetHasKilled() || not State->Second.IsValid())
			{
				return true;
			}
			return IsInside(State->Second) || State->Second->GetActiveCommandID() != EAbilityID::IdEnterCargo;
		}, BoardTimeoutSeconds);
		Scenario.Do(TEXT("log second"), [State] { LogArrival(TEXT("second"), State->Second, State->Carrier.Get()); });
	}
}

using namespace RTSCrashSuite;

// The carrier, soldiers or the controller die while the squad walks to the entrance.
RTS_CRASH_SCENARIO(FSquadsCargoApproach, "Field.Squads.Cargo.Approach", EGroup::Field, TEXT("carrier"),
                   TEXT("soldiers"), TEXT("controller"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSquadAndCarrier(Scenario, State);
	Scenario.Do(TEXT("board"), [&Scenario, State] { OrderEnter(Scenario, State->Own, State->Carrier, true); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("carrier"), [State] { return Single(State->Carrier); });
	Scenario.KillPoint(TEXT("soldiers"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("controller"), [State] { return Controller(State->Own); });
	Scenario.Wait(ApproachAftermathSeconds);
	QueueExitAndMarch(Scenario, State);
}

// A soldier dies on its seat, the 3 s seat shuffle runs over the gap, then the carrier dies and the squad exits.
RTS_CRASH_SCENARIO(FSquadsCargoSeated, "Field.Squads.Cargo.Seated", EGroup::Field, TEXT("seat_carrier"),
                   TEXT("shuffle_soldiers"), TEXT("shuffle_carrier"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSquadAndCarrier(Scenario, State);
	QueueBoard(Scenario, State);
	Scenario.KillPoint(TEXT("seat_carrier"), [State] { return Single(State->Carrier); });
	QueueLoseOneSoldier(Scenario, State);
	Scenario.Wait(ShuffleWaitSeconds);
	Scenario.KillPoint(TEXT("shuffle_soldiers"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("shuffle_carrier"), [State] { return Single(State->Carrier); });
	Scenario.Wait(ShuffleWaitSeconds);
	QueueExitAndMarch(Scenario, State);
}

// The squad inside is wiped out; a second squad then boards the same carrier and takes over the freed seats.
RTS_CRASH_SCENARIO(FSquadsCargoRefill, "Field.Squads.Cargo.Refill", EGroup::Field, TEXT("second_boarding"), TEXT("second_inside"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSquadAndCarrier(Scenario, State);
	QueueBoard(Scenario, State);
	Scenario.Do(TEXT("wipe the first squad"), [State]
	{
		for (AActor* Soldier : Soldiers(State->Own))
		{
			UGameplayStatics::ApplyDamage(Soldier, SoldierKillDamage, nullptr, nullptr, UDamageType::StaticClass());
		}
	});
	Scenario.Do(TEXT("second squad"), [&Scenario, State]
	{
		State->Second = SpawnSquad(Scenario, MachineGunSquad, HumanPlayer, FVector(0.f, SecondSquadOffset, 0.f));
	});
	Scenario.WaitUntil(TEXT("second loaded"), [State] { return IsReady(State->Second); }, LoadTimeoutSeconds);
	Scenario.Do(TEXT("second boards"), [&Scenario, State]
	{
		OrderEnter(Scenario, State->Second, State->Carrier, false);
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("second_boarding"), [State] { return Single(State->Carrier); });
	QueueSecondSettled(Scenario, State);
	Scenario.KillPoint(TEXT("second_inside"), [State] { return Soldiers(State->Second); });
	Scenario.Wait(ShuffleWaitSeconds);
	QueueExitAndMarch(Scenario, State);
}

// Passengers leave a driving carrier: ordered by the squad or by the carrier, with deaths in the same moment.
RTS_CRASH_SCENARIO(FSquadsCargoExit, "Field.Squads.Cargo.Exit", EGroup::Field, TEXT("driving"),
                   TEXT("exit_carrier"), TEXT("exit_soldiers"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSquadAndCarrier(Scenario, State);
	QueueBoard(Scenario, State);
	Scenario.Do(TEXT("drive off"), [&Scenario, State] { DriveCarrier(Scenario, State); });
	Scenario.Wait(DriveSeconds);
	Scenario.KillPoint(TEXT("driving"), [State] { return Soldiers(State->Own); });
	Scenario.Do(TEXT("carrier unloads"), [State]
	{
		if (ICommands* const Carrier = Cast<ICommands>(State->Carrier.Get()))
		{
			(void)Carrier->ExitCargo(true);
		}
	});
	Scenario.KillPoint(TEXT("exit_carrier"), [State] { return Single(State->Carrier); });
	Scenario.Wait(ExitStepSeconds);
	Scenario.KillPoint(TEXT("exit_soldiers"), [State] { return Soldiers(State->Own); });
	QueueExitAndMarch(Scenario, State);
}

// With bail-out enabled, two squads are thrown out of a dying carrier while soldiers already died inside.
RTS_CRASH_SCENARIO(FSquadsCargoBailOut, "Field.Squads.Cargo.BailOut", EGroup::Field, TEXT("first_squad_gone"), TEXT("carrier"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSquadAndCarrier(Scenario, State);
	Scenario.Do(TEXT("second squad and bail out"), [&Scenario, State]
	{
		State->Second = SpawnSquad(Scenario, MachineGunSquad, HumanPlayer, FVector(0.f, SecondSquadOffset, 0.f));
		if (UCargo* const Cargo = GetCargo(State->Carrier))
		{
			Cargo->SetPassengersBailOutOnOwnerDeath(BailOutHealthKept);
		}
	});
	Scenario.WaitUntil(TEXT("second loaded"), [State] { return IsReady(State->Second); }, LoadTimeoutSeconds);
	QueueBoard(Scenario, State);
	Scenario.Do(TEXT("second boards"), [&Scenario, State]
	{
		OrderEnter(Scenario, State->Second, State->Carrier, false);
	});
	QueueSecondSettled(Scenario, State);
	QueueLoseOneSoldier(Scenario, State);
	Scenario.KillPoint(TEXT("first_squad_gone"), [State] { return Controller(State->Own); });
	Scenario.KillPoint(TEXT("carrier"), [State] { return Single(State->Carrier); });
	Scenario.Wait(SettleSeconds);
	QueueExitAndMarch(Scenario, State);
}

// A seated squad is ordered into another carrier; either carrier dies during the change.
RTS_CRASH_SCENARIO(FSquadsCargoTransfer, "Field.Squads.Cargo.Transfer", EGroup::Field, TEXT("old_carrier"),
                   TEXT("new_carrier"), TEXT("squad"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSquadAndCarrier(Scenario, State);
	Scenario.Do(TEXT("second half track"), [&Scenario, State]
	{
		State->OtherCarrier = Scenario.SpawnUnit(
			HalfTrack, HumanPlayer, Scenario.GetGround(FVector(0.f, CarrierDistance, 0.f)));
	});
	QueueBoard(Scenario, State);
	Scenario.Do(TEXT("order into the other one"), [&Scenario, State]
	{
		OrderEnter(Scenario, State->Own, State->OtherCarrier, false);
	});
	Scenario.KillPoint(TEXT("old_carrier"), [State] { return Single(State->Carrier); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("new_carrier"), [State] { return Single(State->OtherCarrier); });
	Scenario.KillPoint(TEXT("squad"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(BoardingWaitSeconds);
	QueueExitAndMarch(Scenario, State);
}

// A field kit soldier is added to a squad in cargo; squad or carrier die before the async class load ends.
RTS_CRASH_SCENARIO(FSquadsCargoFieldKit, "Field.Squads.Cargo.FieldKit", EGroup::Field, TEXT("loading_squad"),
                   TEXT("loading_carrier"), TEXT("joined"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSquadAndCarrier(Scenario, State);
	QueueBoard(Scenario, State);
	Scenario.Do(TEXT("add field kit soldier"), [State]
	{
		if (State->Own.IsValid())
		{
			State->Own->AddFieldKitSoldier(TSoftClassPtr<ASquadUnit>(FSoftObjectPath(FieldKitSoldier)));
		}
	});
	Scenario.KillPoint(TEXT("loading_squad"), [State] { return Controller(State->Own); });
	Scenario.KillPoint(TEXT("loading_carrier"), [State] { return Single(State->Carrier); });
	Scenario.Wait(FieldKitLoadSeconds);
	Scenario.KillPoint(TEXT("joined"), [State] { return Soldiers(State->Own); });
	QueueExitAndMarch(Scenario, State);
}

// Garrisoned squad under fire from the bunker: the bunker, its target, the soldiers or the squad die.
RTS_CRASH_SCENARIO(FSquadsGarrison, "Field.Squads.Cargo.Garrison", EGroup::Field, TEXT("entering"),
                   TEXT("firing_target"), TEXT("garrison_soldiers"), TEXT("garrison_bunker"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSpawnBunker(Scenario, State);
	Scenario.Do(TEXT("enter"), [&Scenario, State] { OrderEnter(Scenario, State->Own, State->Carrier, true); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("entering"), [State] { return Single(State->Carrier); });
	Scenario.WaitUntil(TEXT("garrisoned"), [State]
	{
		return not State->Own.IsValid() || not State->Carrier.IsValid() || IsInside(State->Own);
	}, BoardTimeoutSeconds);
	Scenario.Do(TEXT("log garrison"), [State] { LogArrival(TEXT("garrison"), State->Own, State->Carrier.Get()); });
	Scenario.Do(TEXT("enemy"), [&Scenario, State]
	{
		State->Enemy = SpawnSquad(Scenario, MosinSquad, EnemyPlayer, FVector(EnemyDistance, 0.f, 0.f));
	});
	Scenario.WaitUntil(TEXT("enemy loaded"), [State] { return IsReady(State->Enemy); }, LoadTimeoutSeconds);
	Scenario.Wait(FireFightSeconds);
	Scenario.KillPoint(TEXT("firing_target"), [State] { return Soldiers(State->Enemy); });
	Scenario.KillPoint(TEXT("garrison_soldiers"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("garrison_bunker"), [State] { return Single(State->Carrier); });
	Scenario.Do(TEXT("damage the garrison"), [State]
	{
		if (UCargo* const Cargo = GetCargo(State->Carrier))
		{
			Cargo->ApplyDamageToGarrisonedSquads(GarrisonDamagePercent);
		}
	});
	Scenario.Wait(ShortWaitSeconds);
	QueueExitAndMarch(Scenario, State);
}

// Full percentage damage wipes the garrison while the cargo walks its inside squads.
RTS_CRASH_SCENARIO(FSquadsGarrisonWipe, "Field.Squads.Cargo.GarrisonWipe", EGroup::Field, TEXT("one_left"))
{
	using namespace Squads::Cargo;
	const FStateRef State = MakeShared<FState>();
	QueueSpawnBunker(Scenario, State);
	QueueBoard(Scenario, State);
	Scenario.KillPoint(TEXT("one_left"), [State] { return Soldiers(State->Own); });
	Scenario.Do(TEXT("lethal garrison damage"), [State]
	{
		if (UCargo* const Cargo = GetCargo(State->Carrier))
		{
			Cargo->ApplyDamageToGarrisonedSquads(FullDamagePercent);
		}
	});
	Scenario.Wait(ShuffleWaitSeconds);
	Scenario.Do(TEXT("a wiped squad left the cargo"), [&Scenario, State]
	{
		const UCargo* const Cargo = GetCargo(State->Carrier);
		if (IsValid(Cargo) && not State->Own.IsValid())
		{
			(void)Scenario.Check(Cargo->GetCurrentSquads() == 0, TEXT("wiped_squad_left_the_vacancy"));
		}
	});
}

#endif // RTS_WITH_CRASH_SUITE
