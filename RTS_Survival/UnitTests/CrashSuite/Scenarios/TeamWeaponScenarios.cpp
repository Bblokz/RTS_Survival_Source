// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityTypes/AimAbilityTypes.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponBarrageLog.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponMover.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponState/TeamWeaponState.h"

namespace RTSCrashSuite::Squads::TeamWeaponCrash
{
	const TCHAR* const PakSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak38_50mm/Ger_SquadTW_Pak38.Ger_SquadTW_Pak38_C");
	const TCHAR* const MortarSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/WheeledMortar/Ger_SquadTW_80mmMortar.Ger_SquadTW_80mmMortar_C");
	const TCHAR* const HowitzerSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LefhHowitzer/Ger_SquadTW_Lefh.Ger_SquadTW_Lefh_C");
	const TCHAR* const FlakSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Ger_SquadTW_Flak88.Ger_SquadTW_Flak88_C");
	const TCHAR* const MauserSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const MosinSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const TowCar = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz-250/Ger_ArmoredCar_Sdkfz250.Ger_ArmoredCar_Sdkfz250_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float LoadTimeoutSeconds = 15.f;
	constexpr float StateTimeoutSeconds = 12.f;
	constexpr float TowTimeoutSeconds = 20.f;
	constexpr float ShortWaitSeconds = 0.5f;
	constexpr float AftermathSeconds = 3.f;
	constexpr float WalkDistance = 900.f;
	constexpr float FireDistance = 1800.f;
	constexpr float FarDistance = 3000.f;
	constexpr float BarrageDistance = 4000.f;
	constexpr float SettleSeconds = 1.f;
	constexpr float MovingSeconds = 1.f;
	constexpr float EngageSeconds = 1.5f;
	constexpr float LostGunOrderSeconds = 1.f;
	constexpr float SecondLossSeconds = 1.f;
	constexpr float RaceSeconds = 1.f;
	constexpr float RaceAftermathSeconds = 6.f;
	constexpr float HookingSeconds = 1.f;
	constexpr float TowDriveSeconds = 1.5f;
	constexpr float UnhookStepSeconds = 0.2f;
	constexpr float DiggingSeconds = 2.f;
	constexpr float DigInTimeoutSeconds = 20.f;
	constexpr float BarrageFireSeconds = 2.f;
	constexpr float BarrageAftermathSeconds = 5.f;
	constexpr float HeavyFireSeconds = 5.f;
	constexpr float RotateYawDegrees = 90.f;
	constexpr float LethalSoldierDamage = 100000000.f;

	using FSquadPtr = TWeakObjectPtr<ASquadController>;
	using FWeaponSquadPtr = TWeakObjectPtr<ATeamWeaponController>;

	struct FState
	{
		FWeaponSquadPtr Crew;
		TWeakObjectPtr<ATeamWeapon> Gun;
		FSquadPtr Second;
		FSquadPtr Third;
		FSquadPtr Enemy;
		TWeakObjectPtr<AActor> Truck;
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

	TArray<AActor*> CrewSoldiers(const FStateRef& State)
	{
		return Soldiers(FSquadPtr(State->Crew.Get()));
	}

	TArray<AActor*> CrewController(const FStateRef& State)
	{
		return TArray<AActor*>{State->Crew.Get()};
	}

	TArray<AActor*> Gun(const FStateRef& State)
	{
		return TArray<AActor*>{State->Gun.Get()};
	}

	bool IsReady(const FSquadPtr& Squad)
	{
		return not Squad.IsValid() || Squad->GetIsSquadFullyLoadedAndInitialized();
	}

	FSquadPtr SpawnSquad(FScenario& Scenario, const TCHAR* ClassPath, const int32 Player, const FVector& Offset)
	{
		return Scenario.SpawnUnitAs<ASquadController>(ClassPath, Player, Scenario.GetGround(Offset));
	}

	/** True when the crew reached the state, or when there is nothing left that could reach it. */
	bool IsInState(const FStateRef& State, const ETeamWeaponState Wanted)
	{
		return not State->Crew.IsValid() || not State->Gun.IsValid() || State->Crew->GetTeamWeaponState() == Wanted;
	}

	void QueueState(FScenario& Scenario, const FStateRef& State, const ETeamWeaponState Wanted)
	{
		Scenario.WaitUntil(FString::Printf(TEXT("weapon state %d"), static_cast<int32>(Wanted)),
		                   [&Scenario, State, Wanted] { return Scenario.GetHasKilled() || IsInState(State, Wanted); }, StateTimeoutSeconds);
	}

	/** Spawns the weapon squad and remembers the gun, so it stays a victim even after the crew is gone. */
	void QueueCrew(FScenario& Scenario, const FStateRef& State, const TCHAR* ClassPath)
	{
		Scenario.Do(TEXT("spawn weapon squad"), [&Scenario, State, ClassPath]
		{
			State->Crew = Scenario.SpawnUnitAs<ATeamWeaponController>(
				ClassPath, HumanPlayer, Scenario.GetGround(FVector::ZeroVector));
		});
		Scenario.WaitUntil(TEXT("crew and gun loaded"), [State]
		{
			return not State->Crew.IsValid()
				|| (State->Crew->GetIsSquadFullyLoadedAndInitialized() && State->Crew->GetHasControlledTeamWeapon());
		}, LoadTimeoutSeconds);
		Scenario.Do(TEXT("remember the gun"), [&Scenario, State]
		{
			if (not State->Crew.IsValid())
			{
				return;
			}
			State->Gun = State->Crew->GetControlledTeamWeaponNoReport();
			(void)Scenario.Check(State->Gun.IsValid(), TEXT("crew_has_gun"));
		});
	}

	void OrderCrewMove(FScenario& Scenario, const FStateRef& State, const FVector& Offset)
	{
		if (State->Crew.IsValid())
		{
			(void)State->Crew->MoveToLocation(Scenario.GetGround(Offset), true, FRotator::ZeroRotator);
		}
	}

	void QueueCrewMove(FScenario& Scenario, const FStateRef& State, const FVector& Offset)
	{
		Scenario.Do(TEXT("move"), [&Scenario, State, Offset] { OrderCrewMove(Scenario, State, Offset); });
	}

	void QueueEnemy(FScenario& Scenario, const FStateRef& State, const FVector& Offset)
	{
		Scenario.Do(TEXT("enemy"), [&Scenario, State, Offset]
		{
			State->Enemy = SpawnSquad(Scenario, MosinSquad, EnemyPlayer, Offset);
		});
		Scenario.WaitUntil(TEXT("enemy loaded"), [State] { return IsReady(State->Enemy); }, LoadTimeoutSeconds);
	}

	void QueueDistantEnemy(FScenario& Scenario, const FStateRef& State)
	{
		constexpr float BeyondRangeCm = 1500.f;
		Scenario.Do(TEXT("enemy out of range"), [&Scenario, State]
		{
			const float Range = State->Crew.IsValid() ? State->Crew->GetSquadRange() : BarrageDistance;
			State->Enemy = SpawnSquad(Scenario, MosinSquad, EnemyPlayer, FVector(Range + BeyondRangeCm, 0.f, 0.f));
		});
		Scenario.WaitUntil(TEXT("enemy loaded"), [State] { return IsReady(State->Enemy); }, LoadTimeoutSeconds);
	}

	void ReportWalks(ASquadController& Squad, const int32 Count, const EAbilityID Report = EAbilityID::IdMove)
	{
		for (int32 Soldier = 0; Soldier < Count; ++Soldier)
		{
			Squad.OnSquadUnitCommandComplete(Report);
		}
	}

	void AttackEnemy(const FStateRef& State)
	{
		const TArray<AActor*> Targets = Soldiers(State->Enemy);
		if (State->Crew.IsValid() && not Targets.IsEmpty())
		{
			(void)State->Crew->AttackActor(Targets[0], true);
		}
	}

	void QueueMortarApproach(FScenario& Scenario, const FStateRef& State)
	{
		QueueCrew(Scenario, State, MortarSquad);
		QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
		QueueDistantEnemy(Scenario, State);
		Scenario.Do(TEXT("attack"), [State] { AttackEnemy(State); });
	}

	void AttackGround(FScenario& Scenario, const FStateRef& State, const FVector& Offset)
	{
		if (State->Crew.IsValid())
		{
			(void)State->Crew->AttackGround(Scenario.GetGround(Offset), true);
		}
	}

	void Abandon(FScenario& Scenario, const FStateRef& State)
	{
		if (State->Gun.IsValid())
		{
			(void)Scenario.Check(State->Gun->ForceSetAbandonedStateForCapture(nullptr), TEXT("abandoned"));
		}
	}

	void OrderReman(FScenario& Scenario, const FSquadPtr& Squad, const FStateRef& State, const bool bMustBeAccepted)
	{
		if (not Squad.IsValid() || not State->Gun.IsValid())
		{
			return;
		}
		const ECommandQueueError Error = Squad->ManAbandonedTeamWeapon(State->Gun.Get(), true);
		if (bMustBeAccepted)
		{
			(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("reman_accepted"));
		}
	}

	/** Crew and gun are spawned, the tow car stands next to them and is ordered to hook the gun. */
	void QueueHookUp(FScenario& Scenario, const FStateRef& State)
	{
		QueueCrew(Scenario, State, PakSquad);
		QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
		Scenario.Do(TEXT("tow car"), [&Scenario, State]
		{
			State->Truck = Scenario.SpawnUnit(TowCar, HumanPlayer, Scenario.GetGround(FVector(-WalkDistance, 0.f, 0.f)));
		});
		Scenario.Wait(SettleSeconds);
		Scenario.Do(TEXT("tow"), [&Scenario, State]
		{
			ICommands* const Truck = Cast<ICommands>(State->Truck.Get());
			if (Truck == nullptr || not State->Gun.IsValid())
			{
				return;
			}
			(void)Scenario.Check(Truck->TowActor(State->Gun.Get(), ETowedActorTarget::TowTeamWeapon, true)
			                     == ECommandQueueError::NoError, TEXT("tow_accepted"));
		});
	}

	bool IsHooked(const FStateRef& State)
	{
		if (not State->Truck.IsValid() || not State->Gun.IsValid() || not State->Crew.IsValid())
		{
			return true;
		}
		return State->Crew->GetTeamWeaponState() == ETeamWeaponState::Towed
			&& State->Gun->GetAttachParentActor() == State->Truck.Get();
	}

	void DriveTruck(FScenario& Scenario, const FStateRef& State, const FVector& Offset)
	{
		if (ICommands* const Truck = Cast<ICommands>(State->Truck.Get()))
		{
			(void)Truck->MoveToLocation(Scenario.GetGround(Offset), true, FRotator::ZeroRotator);
		}
	}

	void DetachTow(const FStateRef& State)
	{
		if (ICommands* const Truck = Cast<ICommands>(State->Truck.Get()))
		{
			(void)Truck->DetachTow(true);
		}
	}
}

using namespace RTSCrashSuite;

// Crew, gun or controller die during the deploy timer, while pushing and during the pack timer.
RTS_CRASH_SCENARIO(FSquadsWeaponDeployMove, "Field.Squads.TeamWeapon.DeployMove", EGroup::Field,
                   TEXT("pack_gun"), TEXT("pack_crew"), TEXT("moving_gun"), TEXT("moving_controller"),
                   TEXT("redeploy_gun"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, PakSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	QueueCrewMove(Scenario, State, FVector(WalkDistance, 0.f, 0.f));
	QueueState(Scenario, State, ETeamWeaponState::Packing);
	Scenario.KillPoint(TEXT("pack_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("pack_crew"), [State] { return CrewSoldiers(State); });
	QueueState(Scenario, State, ETeamWeaponState::Moving);
	Scenario.Wait(MovingSeconds);
	Scenario.KillPoint(TEXT("moving_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("moving_controller"), [State] { return CrewController(State); });
	QueueState(Scenario, State, ETeamWeaponState::Deploying);
	Scenario.KillPoint(TEXT("redeploy_gun"), [State] { return Gun(State); });
	Scenario.Wait(AftermathSeconds);
	QueueCrewMove(Scenario, State, FVector::ZeroVector);
	Scenario.Wait(AftermathSeconds);
}

// The gun dies and is garbage collected while its crew controller lives on and keeps getting every order.
RTS_CRASH_SCENARIO(FSquadsWeaponLostGun, "Field.Squads.TeamWeapon.LostGun", EGroup::Field, TEXT("idle"),
                   TEXT("engaging"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, PakSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	QueueEnemy(Scenario, State, FVector(FireDistance, 0.f, 0.f));
	Scenario.KillPoint(TEXT("idle"), [State] { return Gun(State); });
	Scenario.Do(TEXT("attack"), [State] { AttackEnemy(State); });
	Scenario.Wait(EngageSeconds);
	Scenario.KillPoint(TEXT("engaging"), [State] { return Gun(State); });
	Scenario.Do(TEXT("collect garbage"), [&Scenario] { Scenario.CollectGarbageNow(); });
	QueueCrewMove(Scenario, State, FVector(0.f, WalkDistance, 0.f));
	Scenario.Wait(LostGunOrderSeconds);
	Scenario.Do(TEXT("attack after move"), [State] { AttackEnemy(State); });
	Scenario.Wait(LostGunOrderSeconds);
	Scenario.Do(TEXT("attack ground"), [&Scenario, State]
	{
		AttackGround(Scenario, State, FVector(-FireDistance, 0.f, 0.f));
	});
	Scenario.Wait(LostGunOrderSeconds);
	Scenario.Do(TEXT("rotate, stop, cover"), [State]
	{
		if (not State->Crew.IsValid())
		{
			return;
		}
		(void)State->Crew->RotateTowards(FRotator(0.f, RotateYawDegrees, 0.f), true);
		(void)State->Crew->StopCommand();
		(void)State->Crew->EnterCoverAndHold(true);
	});
	Scenario.Wait(AftermathSeconds);
}

// A target behind the gun forces pack, turn and deploy; the target or crewmen die during those steps.
RTS_CRASH_SCENARIO(FSquadsWeaponRearTarget, "Field.Squads.TeamWeapon.RearTarget", EGroup::Field, TEXT("turning"),
                   TEXT("turning_target"), TEXT("second_loss"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, PakSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	QueueEnemy(Scenario, State, FVector(-FireDistance, 0.f, 0.f));
	Scenario.Do(TEXT("attack behind"), [State] { AttackEnemy(State); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("turning"), [State] { return CrewSoldiers(State); });
	Scenario.KillPoint(TEXT("turning_target"), [State] { return Soldiers(State->Enemy); });
	Scenario.Do(TEXT("one crewman dies"), [State]
	{
		const TArray<AActor*> Crew = CrewSoldiers(State);
		if (not Crew.IsEmpty())
		{
			UGameplayStatics::ApplyDamage(Crew[0], LethalSoldierDamage, nullptr, nullptr, UDamageType::StaticClass());
		}
	});
	Scenario.Wait(SecondLossSeconds);
	Scenario.KillPoint(TEXT("second_loss"), [State] { return CrewSoldiers(State); });
	Scenario.Wait(AftermathSeconds);
	QueueCrewMove(Scenario, State, FVector(0.f, WalkDistance, 0.f));
	Scenario.Wait(AftermathSeconds);
}

// An abandoned gun is re-manned; walker, gun or the old crew die on the way and right after the take-over.
RTS_CRASH_SCENARIO(FSquadsWeaponReman, "Field.Squads.TeamWeapon.Reman", EGroup::Field, TEXT("walking_gun"),
                   TEXT("walking_squad"), TEXT("walking_old_crew"), TEXT("manned_gun"), TEXT("manned_crew"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, PakSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	Scenario.Do(TEXT("second squad"), [&Scenario, State]
	{
		State->Second = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector(-WalkDistance, 0.f, 0.f));
	});
	Scenario.WaitUntil(TEXT("second loaded"), [State] { return IsReady(State->Second); }, LoadTimeoutSeconds);
	Scenario.Do(TEXT("abandon and re-man"), [&Scenario, State]
	{
		Abandon(Scenario, State);
		OrderReman(Scenario, State->Second, State, true);
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("walking_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("walking_squad"), [State] { return Soldiers(State->Second); });
	Scenario.KillPoint(TEXT("walking_old_crew"), [State] { return CrewController(State); });
	Scenario.WaitUntil(TEXT("manned"), [State]
	{
		return not State->Gun.IsValid() || not State->Second.IsValid() || not State->Gun->GetIsAbandoned();
	}, StateTimeoutSeconds);
	Scenario.Wait(ShortWaitSeconds);
	Scenario.Do(TEXT("new crew takes over"), [State]
	{
		ATeamWeaponController* const NewCrew = State->Gun.IsValid() ? State->Gun->GetTeamWeaponController() : nullptr;
		if (IsValid(NewCrew))
		{
			State->Crew = NewCrew;
		}
	});
	Scenario.KillPoint(TEXT("manned_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("manned_crew"), [State] { return CrewSoldiers(State); });
	QueueCrewMove(Scenario, State, FVector(0.f, WalkDistance, 0.f));
	Scenario.Wait(AftermathSeconds);
}

// Two squads race for the same abandoned gun; one of them dies on the way.
RTS_CRASH_SCENARIO(FSquadsWeaponRemanRace, "Field.Squads.TeamWeapon.RemanRace", EGroup::Field, TEXT("first"),
                   TEXT("gun"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, PakSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	Scenario.Do(TEXT("two squads"), [&Scenario, State]
	{
		State->Second = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector(-WalkDistance, 0.f, 0.f));
		State->Third = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector(0.f, WalkDistance, 0.f));
	});
	Scenario.WaitUntil(TEXT("both loaded"), [State] { return IsReady(State->Second) && IsReady(State->Third); },
	                   LoadTimeoutSeconds);
	Scenario.Do(TEXT("abandon, both re-man"), [&Scenario, State]
	{
		Abandon(Scenario, State);
		OrderReman(Scenario, State->Second, State, true);
		OrderReman(Scenario, State->Third, State, false);
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("first"), [State] { return TArray<AActor*>{State->Second.Get()}; });
	Scenario.Wait(RaceSeconds);
	Scenario.KillPoint(TEXT("gun"), [State] { return Gun(State); });
	Scenario.Wait(RaceAftermathSeconds);
}

// Towing: car, gun or crew die while hooking up, while driving and in the middle of unhooking.
RTS_CRASH_SCENARIO(FSquadsWeaponTow, "Field.Squads.TeamWeapon.Tow", EGroup::Field, TEXT("hooking_car"),
                   TEXT("hooking_gun"), TEXT("hooking_crew"), TEXT("towed_car"), TEXT("towed_gun"),
                   TEXT("towed_crew"), TEXT("unhooking_car"), TEXT("unhooking_gun"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueHookUp(Scenario, State);
	Scenario.Wait(HookingSeconds);
	Scenario.KillPoint(TEXT("hooking_car"), [State] { return TArray<AActor*>{State->Truck.Get()}; });
	Scenario.KillPoint(TEXT("hooking_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("hooking_crew"), [State] { return CrewSoldiers(State); });
	Scenario.WaitUntil(TEXT("hooked"), [&Scenario, State] { return Scenario.GetHasKilled() || IsHooked(State); }, TowTimeoutSeconds);
	Scenario.Do(TEXT("drive"), [&Scenario, State] { DriveTruck(Scenario, State, FVector(FarDistance, 0.f, 0.f)); });
	Scenario.Wait(TowDriveSeconds);
	Scenario.KillPoint(TEXT("towed_car"), [State] { return TArray<AActor*>{State->Truck.Get()}; });
	Scenario.KillPoint(TEXT("towed_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("towed_crew"), [State] { return CrewSoldiers(State); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.Do(TEXT("unhook"), [State] { DetachTow(State); });
	Scenario.Wait(UnhookStepSeconds);
	Scenario.KillPoint(TEXT("unhooking_car"), [State] { return TArray<AActor*>{State->Truck.Get()}; });
	Scenario.KillPoint(TEXT("unhooking_gun"), [State] { return Gun(State); });
	Scenario.Wait(AftermathSeconds);
	QueueCrewMove(Scenario, State, FVector(0.f, WalkDistance, 0.f));
	Scenario.Do(TEXT("car moves on"), [&Scenario, State] { DriveTruck(Scenario, State, FVector::ZeroVector); });
	Scenario.Wait(AftermathSeconds);
}

// Dig-in: gun or crew die while the wall mesh loads and the crew digs; a move order then breaks the wall up.
RTS_CRASH_SCENARIO(FSquadsWeaponDigIn, "Field.Squads.TeamWeapon.DigIn", EGroup::Field, TEXT("starting_gun"),
                   TEXT("digging_gun"), TEXT("digging_crew"), TEXT("digging_controller"), TEXT("dug_in_gun"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, PakSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	Scenario.Do(TEXT("dig in"), [&Scenario, State]
	{
		if (State->Crew.IsValid())
		{
			(void)Scenario.Check(State->Crew->DigIn(true) == ECommandQueueError::NoError, TEXT("dig_in_accepted"));
		}
	});
	Scenario.KillPoint(TEXT("starting_gun"), [State] { return Gun(State); });
	Scenario.Wait(DiggingSeconds);
	Scenario.KillPoint(TEXT("digging_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("digging_crew"), [State] { return CrewSoldiers(State); });
	Scenario.KillPoint(TEXT("digging_controller"), [State] { return CrewController(State); });
	Scenario.WaitUntil(TEXT("dug in"), [&Scenario, State]
	{
		return Scenario.GetHasKilled() || not State->Crew.IsValid() || not State->Gun.IsValid()
			|| State->Crew->HasAbility(EAbilityID::IdBreakCover);
	}, DigInTimeoutSeconds);
	Scenario.KillPoint(TEXT("dug_in_gun"), [State] { return Gun(State); });
	QueueCrewMove(Scenario, State, FVector(WalkDistance, 0.f, 0.f));
	Scenario.Wait(AftermathSeconds);
}

// Mortar barrage: crew, gun or controller die while it deploys for the barrage and while shells are in the air.
RTS_CRASH_SCENARIO(FSquadsWeaponBarrage, "Field.Squads.TeamWeapon.Barrage", EGroup::Field, TEXT("preparing_gun"),
                   TEXT("firing_gun"), TEXT("firing_crew"), TEXT("firing_controller"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, MortarSquad);
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("barrage"), [&Scenario, State]
	{
		FTeamWeaponBarrageLog::SwitchOn();
		if (State->Crew.IsValid())
		{
			const FVector Target = Scenario.GetGround(FVector(BarrageDistance, 0.f, 0.f));
			(void)Scenario.Check(State->Crew->AimAbility(Target, true, EAimAbilityType::MortarBarrage)
			                     == ECommandQueueError::NoError, TEXT("barrage_accepted"));
		}
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("preparing_gun"), [State] { return Gun(State); });
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	Scenario.Wait(BarrageFireSeconds);
	Scenario.Do(TEXT("barrage is running"), [&Scenario, State]
	{
		if (Scenario.GetHasKilled() || not State->Crew.IsValid())
		{
			return;
		}
		(void)Scenario.Check(State->Crew->GetActiveCommandID() == EAbilityID::IdAimAbility, TEXT("barrage_running"));
	});
	Scenario.KillPoint(TEXT("firing_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("firing_crew"), [State] { return CrewSoldiers(State); });
	Scenario.KillPoint(TEXT("firing_controller"), [State] { return CrewController(State); });
	Scenario.Wait(BarrageAftermathSeconds);
}

// The crew takes its places while a barrage runs: every soldier reports his walk done, and the barrage must go on.
// Expected to fail until a finished crew walk no longer ends another order (ATeamWeaponController::OnSquadUnitCommandComplete).
RTS_CRASH_SCENARIO(FSquadsWeaponCrewWalk, "Field.Squads.TeamWeapon.CrewWalk", EGroup::Field)
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, MortarSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("barrage, then every soldier arrives"), [&Scenario, State]
	{
		if (not Scenario.Check(State->Crew.IsValid(), TEXT("crew_present")))
		{
			return;
		}
		FTeamWeaponBarrageLog::SwitchOn();
		const FVector Target = Scenario.GetGround(FVector(BarrageDistance, 0.f, 0.f));
		ASquadController& Squad = *State->Crew.Get();
		constexpr int32 HalfCrew = 2;
		(void)Scenario.Check(Squad.GetSquadUnitsForNetRoster().Num() == 2 * HalfCrew, TEXT("four_walkers"));
		// Start with a known zero count before simulating two early arrivals.
		AttackGround(Scenario, State, FVector(FireDistance, 0.f, 0.f));
		ReportWalks(Squad, Squad.GetSquadUnitsForNetRoster().Num());
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdAttackGround, TEXT("ground_goes_on"));
		AttackGround(Scenario, State, FVector(FireDistance, 0.f, 0.f));
		ReportWalks(Squad, Squad.GetSquadUnitsForNetRoster().Num(), EAbilityID::IdIdle);
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdAttackGround, TEXT("idle_reports_ignored"));
		(void)Squad.StopCommand();
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdIdle, TEXT("ground_stopped"));
		ReportWalks(Squad, HalfCrew);
		(void)Scenario.Check(State->Crew->AimAbility(Target, true, EAimAbilityType::MortarBarrage)
		                     == ECommandQueueError::NoError, TEXT("barrage_accepted"));
		(void)Scenario.Check(State->Crew->GetActiveCommandID() == EAbilityID::IdAimAbility, TEXT("barrage_started"));
		ReportWalks(Squad, HalfCrew);
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdAimAbility, TEXT("partial_walks_do_not_end_barrage"));
		ReportWalks(Squad, Squad.GetSquadUnitsForNetRoster().Num());
		(void)Scenario.Check(State->Crew->GetActiveCommandID() == EAbilityID::IdAimAbility, TEXT("barrage_goes_on"));
	});
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("stop barrage"), [State]
	{
		if (State->Crew.IsValid())
		{
			(void)State->Crew->StopCommand();
		}
	});
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	QueueDistantEnemy(Scenario, State);
	Scenario.Do(TEXT("turret alone requests an approach"), [State]
	{
		const TArray<AActor*> Targets = Soldiers(State->Enemy);
		if (State->Gun.IsValid() && not Targets.IsEmpty())
		{
			State->Gun->SetSpecificEngageTarget(Targets[0]);
		}
	});
	QueueState(Scenario, State, ETeamWeaponState::Packing);
	Scenario.Do(TEXT("reverse the gun"), [&Scenario, State]
	{
		if (State->Crew.IsValid())
		{
			(void)Scenario.Check(State->Crew->GetActiveCommandID() == EAbilityID::IdIdle, TEXT("approach_without_order"));
			(void)State->Crew->SwapAbility(EAbilityID::IdMove, EAbilityID::IdReverseMove);
			(void)State->Crew->ReverseUnitToLocation(Scenario.GetGround(FVector(FarDistance, 0.f, 0.f)), true);
		}
	});
	QueueState(Scenario, State, ETeamWeaponState::Moving);
	Scenario.Do(TEXT("reverse arrivals"), [&Scenario, State]
	{
		if (not Scenario.Check(State->Crew.IsValid() && State->Crew->GetActiveCommandID() == EAbilityID::IdReverseMove,
		                       TEXT("gun_reversing")))
		{
			return;
		}
		ReportWalks(*State->Crew.Get(), State->Crew->GetSquadUnitsForNetRoster().Num());
		(void)Scenario.Check(State->Crew->GetActiveCommandID() == EAbilityID::IdIdle, TEXT("gun_reverse_finished"));
	});
}

// The target is out of range: the gun moves up, deploys and keeps its attack order while the crew takes its places again.
// Moving up is ended by the arrival of the soldiers, so their reports must still count while the gun travels.
RTS_CRASH_SCENARIO(FSquadsWeaponMoveUp, "Field.Squads.TeamWeapon.MoveUp", EGroup::Field)
{
	using namespace Squads::TeamWeaponCrash;
	constexpr float MoveUpTimeoutSeconds = 40.f;
	const FStateRef State = MakeShared<FState>();
	QueueMortarApproach(Scenario, State);
	QueueState(Scenario, State, ETeamWeaponState::Moving);
	Scenario.Do(TEXT("moves up"), [&Scenario, State]
	{
		(void)Scenario.Check(State->Crew.IsValid() && State->Crew->GetTeamWeaponState() == ETeamWeaponState::Moving,
		                     TEXT("gun_moves_up"));
		(void)Scenario.Check(State->Crew.IsValid() && State->Crew->GetActiveCommandID() == EAbilityID::IdAttack,
		                     TEXT("attack_while_moving"));
	});
	Scenario.WaitUntil(TEXT("deployed again"), [State] { return IsInState(State, ETeamWeaponState::Ready_Deployed); },
	                   MoveUpTimeoutSeconds);
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("still attacks"), [&Scenario, State]
	{
		(void)Scenario.Check(State->Crew.IsValid() && State->Crew->GetTeamWeaponState() == ETeamWeaponState::Ready_Deployed,
		                     TEXT("gun_has_deployed_again"));
		const bool bHasTarget = not Soldiers(State->Enemy).IsEmpty();
		(void)Scenario.Check(not bHasTarget || (State->Crew.IsValid() && State->Crew->GetActiveCommandID() == EAbilityID::IdAttack),
		                     TEXT("attack_goes_on"));
	});
	Scenario.Wait(ShortWaitSeconds);
}

RTS_CRASH_SCENARIO(FSquadsWeaponPacking, "Field.Squads.TeamWeapon.Packing", EGroup::Field)
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueMortarApproach(Scenario, State);
	QueueState(Scenario, State, ETeamWeaponState::Packing);
	Scenario.Do(TEXT("replace while packing"), [&Scenario, State]
	{
		AttackGround(Scenario, State, FVector(FireDistance, 0.f, 0.f));
	});
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	Scenario.Do(TEXT("ground fire after packing"), [&Scenario, State]
	{
		(void)Scenario.Check(State->Crew.IsValid() && State->Crew->GetActiveCommandID() == EAbilityID::IdAttackGround,
		                     TEXT("ground_redeployed"));
	});
}

RTS_CRASH_SCENARIO(FSquadsWeaponAbandonPush, "Field.Squads.TeamWeapon.AbandonPush", EGroup::Field)
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueMortarApproach(Scenario, State);
	QueueState(Scenario, State, ETeamWeaponState::Moving);
	Scenario.Do(TEXT("abandon a push with another attack queued"), [&Scenario, State]
	{
		const TArray<AActor*> Targets = Soldiers(State->Enemy);
		if (not Scenario.Check(State->Crew.IsValid() && State->Gun.IsValid() && Targets.Num() >= 2
			&& IsValid(State->Gun->GetTeamWeaponMover()) && State->Gun->GetTeamWeaponMover()->GetIsPushedFollowingPath()
			&& State->Crew->GetActiveCommandID() == EAbilityID::IdAttack, TEXT("pushing_to_attack")))
		{
			return;
		}
		ASquadController& Squad = *State->Crew.Get();
		const UCommandData* const Data = Squad.GetIsValidCommandData();
		const uint64 Serial = Data ? Data->GetCurrentCommandExecutionSerial() : 0;
		(void)Scenario.Check(Squad.AttackActor(Targets[1], false) == ECommandQueueError::NoError, TEXT("attack_queued"));
		State->Gun->SetSpecificEngageTarget(Targets[0]);
		Abandon(Scenario, State);
		(void)Scenario.Check(State->Gun.IsValid() && State->Gun->GetSpecificEngageTarget() == nullptr,
		                     TEXT("abandoned_target_cleared"));
		(void)Scenario.Check(not State->Crew->GetHasControlledTeamWeapon() && Squad.GetActiveCommandID() == EAbilityID::IdAttack
			&& Squad.GetActiveCommandTargetActor() == Targets[1] && Data && Data->GetCurrentCommandExecutionSerial() == Serial + 1,
			TEXT("next_attack_once"));
		for (const ASquadUnit* Soldier : Squad.GetSquadUnitsForNetRoster())
		{
			(void)Scenario.Check(IsValid(Soldier) && Soldier->GetActiveCommand() == EAbilityID::IdAttack, TEXT("infantry_attack"));
			Squad.OnSquadUnitCommandComplete(EAbilityID::IdAttack);
		}
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdIdle, TEXT("infantry_attack_finished"));
	});
}

RTS_CRASH_SCENARIO(FSquadsWeaponSurvivors, "Field.Squads.TeamWeapon.Survivors", EGroup::Field)
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	QueueCrew(Scenario, State, MortarSquad);
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	QueueEnemy(Scenario, State, FVector(FireDistance, 0.f, 0.f));
	Scenario.Do(TEXT("abandon during attack with a move queued"), [&Scenario, State]
	{
		if (not Scenario.Check(State->Crew.IsValid(), TEXT("crew_present")))
		{
			return;
		}
		ASquadController& Squad = *State->Crew.Get();
		const FVector Goal = Scenario.GetGround(FVector(0.f, WalkDistance, 0.f));
		AttackEnemy(State);
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdAttack, TEXT("attacking"));
		(void)Scenario.Check(Squad.MoveToLocation(Goal, false, FRotator::ZeroRotator) == ECommandQueueError::NoError,
		                     TEXT("move_queued"));
		Abandon(Scenario, State);
		(void)Scenario.Check(not State->Crew->GetHasControlledTeamWeapon() && Squad.GetActiveCommandID() == EAbilityID::IdMove,
		                     TEXT("attack_ended_move_started"));
		const int32 Walkers = Squad.GetSquadUnitsForNetRoster().Num();
		(void)Scenario.Check(Walkers > 0 && IsValid(Squad.GetSquadUnitsForNetRoster()[0])
		                     && Squad.GetSquadUnitsForNetRoster()[0]->GetActiveCommand() == EAbilityID::IdMove,
		                     TEXT("survivors_walking"));
		ReportWalks(Squad, Walkers);
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdIdle, TEXT("survivors_arrived"));

		// Give infantry the reverse button so the queued id differs from their walk reports.
		(void)Squad.SwapAbility(EAbilityID::IdMove, EAbilityID::IdReverseMove);
		(void)Squad.ReverseUnitToLocation(Goal, true);
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdReverseMove, TEXT("reverse_started"));
		ReportWalks(Squad, Walkers);
		(void)Scenario.Check(Squad.GetActiveCommandID() == EAbilityID::IdIdle, TEXT("reverse_finished"));
	});
}

// Heavy guns with their own crews and animations: howitzer and 88 die while firing at the ground.
RTS_CRASH_SCENARIO(FSquadsWeaponHeavyFire, "Field.Squads.TeamWeapon.HeavyFire", EGroup::Field,
                   TEXT("howitzer_crew"), TEXT("howitzer_gun"), TEXT("flak_crew"), TEXT("flak_gun"))
{
	using namespace Squads::TeamWeaponCrash;
	const FStateRef State = MakeShared<FState>();
	const FStateRef Flak = MakeShared<FState>();
	QueueCrew(Scenario, State, HowitzerSquad);
	Scenario.Do(TEXT("flak"), [&Scenario, Flak]
	{
		Flak->Crew = Scenario.SpawnUnitAs<ATeamWeaponController>(
			FlakSquad, HumanPlayer, Scenario.GetGround(FVector(0.f, WalkDistance, 0.f)));
	});
	Scenario.WaitUntil(TEXT("flak loaded"), [Flak]
	{
		return not Flak->Crew.IsValid()
			|| (Flak->Crew->GetIsSquadFullyLoadedAndInitialized() && Flak->Crew->GetHasControlledTeamWeapon());
	}, LoadTimeoutSeconds);
	Scenario.Do(TEXT("remember the flak gun"), [Flak]
	{
		if (Flak->Crew.IsValid())
		{
			Flak->Gun = Flak->Crew->GetControlledTeamWeaponNoReport();
		}
	});
	QueueState(Scenario, State, ETeamWeaponState::Ready_Deployed);
	QueueState(Scenario, Flak, ETeamWeaponState::Ready_Deployed);
	Scenario.Do(TEXT("fire at the ground"), [&Scenario, State, Flak]
	{
		AttackGround(Scenario, State, FVector(BarrageDistance, 0.f, 0.f));
		AttackGround(Scenario, Flak, FVector(FarDistance, WalkDistance, 0.f));
	});
	Scenario.Wait(HeavyFireSeconds);
	Scenario.KillPoint(TEXT("howitzer_crew"), [State] { return CrewSoldiers(State); });
	Scenario.KillPoint(TEXT("howitzer_gun"), [State] { return Gun(State); });
	Scenario.KillPoint(TEXT("flak_crew"), [Flak] { return CrewSoldiers(Flak); });
	Scenario.KillPoint(TEXT("flak_gun"), [Flak] { return Gun(Flak); });
	Scenario.Wait(AftermathSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
