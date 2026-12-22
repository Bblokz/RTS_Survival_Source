// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace RTSCrashSuite::EnemyControl::Formation
{
	const TCHAR* const TankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const SquadPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const PlayerTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");

	constexpr int32 EnemyPlayer = 2;
	constexpr int32 HumanPlayer = 1;
	constexpr float UnitSpacing = 450.f;
	constexpr float LegLength = 700.f;
	constexpr float LoadTimeoutSeconds = 15.f;
	constexpr float ArrivalTimeoutSeconds = 20.f;
	constexpr float SettleSeconds = 1.f;
	// One formation check is 3.25 s.
	constexpr float FormationCheckSeconds = 3.6f;
	constexpr int32 FormationWidth = 2;
	constexpr float OffsetMultiplier = 1.f;
	constexpr int32 ArrivalsAfterFirstLeg = 5;
	constexpr float StragglerWaitSeconds = 1.f;
	// Far enough that the straggler cannot arrive before the two formation checks that drop it.
	constexpr float StragglerDistanceBehind = 4000.f;
	constexpr int32 StragglerArrivalsNeeded = 3;
	constexpr float CombatAdvanceSeconds = 4.f;
	constexpr float PlayerDistance = 1200.f;
	// The formation only starts trading fire after its drive; 20 s was marginal.
	constexpr float CombatTimeoutSeconds = 30.f;
	constexpr int32 PatrolIterations = 3;
	constexpr float PatrolGuardSeconds = 1.f;
	constexpr float PatrolGuardRadius = 500.f;
	constexpr int32 PatrolArrivalsNeeded = 4;
	constexpr float ConvergeCombatSeconds = 2.f;
	constexpr int32 ThreeLegs = 3;
	constexpr int32 TwoLegs = 2;
	constexpr int32 OneLeg = 1;
	constexpr float TwoSpacings = 2.f * UnitSpacing;
	constexpr float TwoChecksSeconds = 2.f * FormationCheckSeconds;

	struct FState
	{
		TArray<TWeakObjectPtr<AActor>> Units;
		TWeakObjectPtr<AActor> Target;
		TWeakObjectPtr<AActor> SecondTarget;
		TWeakObjectPtr<AActor> FirstArrived;
		int32 Arrivals = 0;
		int32 SavedWaveSupply = 0;
		int32 FirstFormationID = INDEX_NONE;
		FDelegateHandle ArrivalHandle;

		TArray<AActor*> GetAlive() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<AActor>& Unit : Units)
			{
				if (Unit.IsValid())
				{
					Alive.Add(Unit.Get());
				}
			}
			return Alive;
		}

		TArray<ASquadController*> GetSquads() const
		{
			TArray<ASquadController*> Squads;
			for (AActor* Unit : GetAlive())
			{
				if (ASquadController* Squad = Cast<ASquadController>(Unit))
				{
					Squads.Add(Squad);
				}
			}
			return Squads;
		}

		TArray<ATankMaster*> GetTanks() const
		{
			TArray<ATankMaster*> Tanks;
			for (AActor* Unit : GetAlive())
			{
				if (ATankMaster* Tank = Cast<ATankMaster>(Unit))
				{
					Tanks.Add(Tank);
				}
			}
			return Tanks;
		}
	};

	UEnemyFormationController* GetFormations(const FScenario& Scenario)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		return IsValid(Enemy) ? Enemy->GetEnemyFormationController() : nullptr;
	}

	bool GetAreAllSquadsLoaded(const FState& State)
	{
		for (const ASquadController* Squad : State.GetSquads())
		{
			if (not Squad->GetIsSquadFullyLoadedAndInitialized())
			{
				return false;
			}
		}
		return true;
	}

	void SpawnEnemy(FScenario& Scenario, const TSharedRef<FState>& State, const TCHAR* Path, const FVector& Offset)
	{
		State->Units.Add(Scenario.SpawnUnit(Path, EnemyPlayer, Scenario.GetGround(Offset)));
	}

	/** Queues: two tanks and two squads, loaded, plus the arrival hook. */
	void QueueSpawnGroup(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		Scenario.Do(TEXT("spawn group"), [&Scenario, State]
		{
			SpawnEnemy(Scenario, State, TankPath, FVector::ZeroVector);
			SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, UnitSpacing, 0.f));
			SpawnEnemy(Scenario, State, TankPath, FVector(0.f, -UnitSpacing, 0.f));
			SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, TwoSpacings, 0.f));
			UEnemyFormationController* Formations = GetFormations(Scenario);
			AEnemyController* Enemy = Scenario.GetEnemy();
			if (not Scenario.Check(IsValid(Formations) && IsValid(Enemy), TEXT("formation_controller")))
			{
				return;
			}
			State->SavedWaveSupply = Enemy->GetEnemyWaveSupply();
			State->ArrivalHandle = Formations->OnFormationUnitReachedWaypointForTest.AddLambda(
				[State](AActor* UnitActor, const FVector&, const int32)
				{
					if (not State->Units.Contains(UnitActor))
					{
						return;
					}
					++State->Arrivals;
					if (not State->FirstArrived.IsValid())
					{
						State->FirstArrived = UnitActor;
					}
				});
		});
		Scenario.WaitUntil(TEXT("squads loaded"), [State] { return GetAreAllSquadsLoaded(*State); }, LoadTimeoutSeconds);
		Scenario.Wait(SettleSeconds);
	}

	void QueueRestore(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		Scenario.Do(TEXT("restore"), [&Scenario, State]
		{
			if (UEnemyFormationController* Formations = GetFormations(Scenario))
			{
				Formations->OnFormationUnitReachedWaypointForTest.Remove(State->ArrivalHandle);
			}
			if (AEnemyController* Enemy = Scenario.GetEnemy())
			{
				Enemy->SetEnemyWaveSupply(State->SavedWaveSupply);
			}
		});
	}

	TArray<FVector> MakeForwardWaypoints(const FScenario& Scenario, const int32 LegCount)
	{
		TArray<FVector> Waypoints;
		for (int32 Leg = 1; Leg <= LegCount; ++Leg)
		{
			Waypoints.Add(Scenario.GetGround(FVector(Leg * LegLength, 0.f, 0.f)));
		}
		return Waypoints;
	}

	void StartMove(const FScenario& Scenario, const FState& State, const TArray<FVector>& Waypoints)
	{
		if (AEnemyController* Enemy = Scenario.GetEnemy())
		{
			Enemy->MoveFormationToLocation(State.GetSquads(), State.GetTanks(), Waypoints, FRotator::ZeroRotator,
			                               FormationWidth, OffsetMultiplier, Scenario.GetArena());
		}
	}

	void StartAttackMove(const FScenario& Scenario, const FState& State, const TArray<FVector>& Waypoints,
	                     const FAttackMoveWaveSettings& Settings)
	{
		if (AEnemyController* Enemy = Scenario.GetEnemy())
		{
			Enemy->MoveAttackMoveFormationToLocation(State.GetSquads(), State.GetTanks(), Waypoints,
			                                         FRotator::ZeroRotator, FormationWidth, OffsetMultiplier,
			                                         Settings, Scenario.GetArena());
		}
	}

	bool GetIsAnyInFormation(const FScenario& Scenario, const FState& State)
	{
		const UEnemyFormationController* Formations = GetFormations(Scenario);
		if (not IsValid(Formations))
		{
			return false;
		}
		for (const AActor* Unit : State.GetAlive())
		{
			if (Formations->GetIsUnitInActiveFormation(Unit))
			{
				return true;
			}
		}
		return false;
	}

	/** The unit that reported first goes first, then the rest of the group. */
	TArray<AActor*> GetArrivedFirst(const FState& State)
	{
		TArray<AActor*> Victims = State.GetAlive();
		AActor* Arrived = State.FirstArrived.Get();
		if (IsValid(Arrived) && Victims.Remove(Arrived) > 0)
		{
			Victims.Insert(Arrived, 0);
		}
		return Victims;
	}

	/** @return The first alive unit of the group that reports being in combat. */
	AActor* FindFightingUnit(const FState& State)
	{
		for (AActor* Unit : State.GetAlive())
		{
			const ICommands* Commands = Cast<ICommands>(Unit);
			if (Commands && Commands->GetIsUnitInCombat())
			{
				return Unit;
			}
		}
		return nullptr;
	}

	bool GetDoesFormationHold(const FFormationData& Formation, const AActor* Unit)
	{
		return Formation.FormationUnits.ContainsByPredicate([Unit](const FFormationUnitData& FormationUnit)
		{
			return FormationUnit.Unit.GetObject() == Unit;
		});
	}

	/** @return The id of the formation that holds the unit, INDEX_NONE when in none. */
	int32 FindFormationID(const FScenario& Scenario, const AActor* Unit)
	{
		const UEnemyFormationController* Formations = GetFormations(Scenario);
		if (not IsValid(Formations) || not IsValid(Unit))
		{
			return INDEX_NONE;
		}
		TArray<FFormationData> Data;
		Formations->GetActiveFormationData(Data);
		const FFormationData* Holder = Data.FindByPredicate([Unit](const FFormationData& Formation)
		{
			return GetDoesFormationHold(Formation, Unit);
		});
		return Holder ? Holder->FormationID : INDEX_NONE;
	}

	bool GetIsAnyOrdered(const FState& State)
	{
		for (AActor* Unit : State.GetAlive())
		{
			ICommands* Commands = Cast<ICommands>(Unit);
			if (Commands && not Commands->GetIsUnitIdle())
			{
				return true;
			}
		}
		return false;
	}
}

using namespace RTSCrashSuite;

// Units die between the first arrival at a waypoint and the advance, and again on the next leg.
RTS_CRASH_SCENARIO(FEnemyControlFormationAdvance, "Enemy.Formation.WaypointAdvance", EGroup::Enemy,
                   TEXT("first_arrived"), TEXT("later_leg"))
{
	using namespace EnemyControl::Formation;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("move"), [&Scenario, State] { StartMove(Scenario, *State, MakeForwardWaypoints(Scenario, ThreeLegs)); });
	Scenario.WaitUntil(TEXT("first arrival"), [State] { return State->Arrivals > 0; }, ArrivalTimeoutSeconds);
	Scenario.KillPoint(TEXT("first_arrived"), [State] { return GetArrivedFirst(*State); });
	Scenario.WaitUntil(TEXT("second leg"), [State]
	{
		return State->Arrivals >= ArrivalsAfterFirstLeg || State->GetAlive().IsEmpty();
	}, ArrivalTimeoutSeconds);
	Scenario.KillPoint(TEXT("later_leg"), [State] { return State->GetAlive(); });
	Scenario.Wait(FormationCheckSeconds);
	QueueRestore(Scenario, State);
}

// The formation is finished; the units die afterwards, with OnDestroyed bound and direct control holding them.
RTS_CRASH_SCENARIO(FEnemyControlFormationFinished, "Enemy.Formation.DiesAfterArrival", EGroup::Enemy,
                   TEXT("finished"))
{
	using namespace EnemyControl::Formation;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("move"), [&Scenario, State] { StartMove(Scenario, *State, MakeForwardWaypoints(Scenario, OneLeg)); });
	Scenario.WaitUntil(TEXT("formation finished"), [&Scenario, State]
	{
		return State->Arrivals > 0 && not GetIsAnyInFormation(Scenario, *State);
	}, ArrivalTimeoutSeconds);
	Scenario.KillPoint(TEXT("finished"), [State] { return State->GetAlive(); });
	Scenario.Wait(FormationCheckSeconds);
	QueueRestore(Scenario, State);
}

// Units are stopped mid-move so the check re-orders them (second idle binding), then die.
RTS_CRASH_SCENARIO(FEnemyControlFormationReorder, "Enemy.Formation.IdleReorder", EGroup::Enemy,
                   TEXT("stopped"), TEXT("reordered"))
{
	using namespace EnemyControl::Formation;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("move"), [&Scenario, State] { StartMove(Scenario, *State, MakeForwardWaypoints(Scenario, ThreeLegs)); });
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("stop every unit"), [&Scenario, State]
	{
		(void)Scenario.Check(GetIsAnyInFormation(Scenario, *State) || Scenario.GetHasKilled(), TEXT("in_formation"));
		for (AActor* Unit : State->GetAlive())
		{
			if (ICommands* Commands = Cast<ICommands>(Unit))
			{
				Commands->SetUnitToIdle();
			}
		}
	});
	Scenario.KillPoint(TEXT("stopped"), [State] { return State->GetAlive(); });
	Scenario.WaitUntil(TEXT("ordered again"), [State]
	{
		return GetIsAnyOrdered(*State) || State->GetAlive().IsEmpty();
	}, TwoChecksSeconds);
	Scenario.KillPoint(TEXT("reordered"), [State] { return State->GetAlive(); });
	Scenario.Wait(FormationCheckSeconds);
	QueueRestore(Scenario, State);
}

// An attack-move formation fights at its waypoint: the target, a fighter or a helper dies while help is ordered.
RTS_CRASH_SCENARIO(FEnemyControlFormationCombat, "Enemy.Formation.AttackMoveCombat", EGroup::Enemy,
                   TEXT("target_fighting"), TEXT("fighter"))
{
	using namespace EnemyControl::Formation;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("attack move at a player tank"), [&Scenario, State]
	{
		State->Target = Scenario.SpawnUnit(PlayerTankPath, HumanPlayer,
		                                   Scenario.GetGround(FVector(PlayerDistance, 0.f, 0.f)));
		State->SecondTarget = Scenario.SpawnUnit(PlayerTankPath, HumanPlayer,
		                                         Scenario.GetGround(FVector(PlayerDistance, UnitSpacing, 0.f)));
		FAttackMoveWaveSettings Settings;
		Settings.MaxAttackTimeBeforeAdvancingToNextWayPoint = CombatAdvanceSeconds;
		StartAttackMove(Scenario, *State, MakeForwardWaypoints(Scenario, TwoLegs), Settings);
	});
	Scenario.WaitUntil(TEXT("unit in combat"), [State] { return FindFightingUnit(*State) != nullptr; },
	                   CombatTimeoutSeconds);
	Scenario.Wait(FormationCheckSeconds);
	Scenario.KillPoint(TEXT("target_fighting"), [State] { return TArray<AActor*>{State->Target.Get(), State->SecondTarget.Get()}; });
	Scenario.KillPoint(TEXT("fighter"), [State]
	{
		TArray<AActor*> Victims = State->GetAlive();
		AActor* Fighter = FindFightingUnit(*State);
		if (IsValid(Fighter) && Victims.Remove(Fighter) > 0)
		{
			Victims.Insert(Fighter, 0);
		}
		return Victims;
	});
	Scenario.Wait(TwoChecksSeconds);
	QueueRestore(Scenario, State);
}

// A squad far behind is dropped from the formation and started as its own group; units die before and after.
RTS_CRASH_SCENARIO(FEnemyControlFormationStraggler, "Enemy.Formation.StragglerDrop", EGroup::Enemy,
                   TEXT("waiting"), TEXT("dropped"))
{
	using namespace EnemyControl::Formation;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn straggler"), [&Scenario, State]
	{
		SpawnEnemy(Scenario, State, SquadPath, FVector(-StragglerDistanceBehind, 0.f, 0.f));
	});
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("attack move"), [&Scenario, State]
	{
		FAttackMoveWaveSettings Settings;
		Settings.MaxStragglerWaitSeconds = StragglerWaitSeconds;
		StartAttackMove(Scenario, *State, MakeForwardWaypoints(Scenario, TwoLegs), Settings);
		const TArray<AActor*> Alive = State->GetAlive();
		State->FirstFormationID = Alive.IsEmpty() ? INDEX_NONE : FindFormationID(Scenario, Alive[0]);
	});
	Scenario.WaitUntil(TEXT("most arrived"), [State] { return State->Arrivals >= StragglerArrivalsNeeded; },
	                   ArrivalTimeoutSeconds);
	Scenario.KillPoint(TEXT("waiting"), [State] { return State->GetAlive(); });
	Scenario.WaitUntil(TEXT("straggler has own group"), [&Scenario, State]
	{
		const AActor* Straggler = State->Units.IsEmpty() ? nullptr : State->Units[0].Get();
		const int32 FormationID = FindFormationID(Scenario, Straggler);
		return not IsValid(Straggler) || (FormationID != INDEX_NONE && FormationID != State->FirstFormationID);
	}, ArrivalTimeoutSeconds);
	Scenario.KillPoint(TEXT("dropped"), [State] { return State->GetAlive(); });
	Scenario.Wait(FormationCheckSeconds);
	QueueRestore(Scenario, State);
}

// A patrol formation dies while guarding a point and while converging on an alarm.
RTS_CRASH_SCENARIO(FEnemyControlFormationPatrol, "Enemy.Formation.PatrolAlarm", EGroup::Enemy,
                   TEXT("guarding"), TEXT("converging"))
{
	using namespace EnemyControl::Formation;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("patrol"), [&Scenario, State]
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (not Scenario.Check(IsValid(Enemy), TEXT("enemy_controller")))
		{
			return;
		}
		const TArray<FVector> PatrolPoints = MakeForwardWaypoints(Scenario, TwoLegs);
		Enemy->MoveRandomPatrolWithAttackMoveFormation(
			State->GetSquads(), State->GetTanks(), PatrolPoints, 0, PatrolIterations, PatrolGuardSeconds,
			PatrolGuardRadius, FormationWidth, OffsetMultiplier, FAttackMoveWaveSettings(), Scenario.GetArena());
	});
	Scenario.WaitUntil(TEXT("at patrol point"), [State] { return State->Arrivals >= PatrolArrivalsNeeded; },
	                   ArrivalTimeoutSeconds);
	Scenario.Wait(FormationCheckSeconds);
	Scenario.Do(TEXT("check guarding"), [&Scenario, State]
	{
		(void)Scenario.Check(Scenario.GetHasKilled() || GetIsAnyInFormation(Scenario, *State), TEXT("patrol_alive"));
	});
	Scenario.KillPoint(TEXT("guarding"), [State] { return State->GetAlive(); });
	Scenario.Do(TEXT("alarm"), [&Scenario, State]
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (not IsValid(Enemy))
		{
			return;
		}
		const int32 Sent = Enemy->ConvergePatrolFormationsOnLocation(
			State->GetAlive(), Scenario.GetGround(FVector(0.f, -LegLength, 0.f)), ConvergeCombatSeconds);
		(void)Scenario.Check(Sent > 0 || Scenario.GetHasKilled(), TEXT("patrol_converges"));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("converging"), [State] { return State->GetAlive(); });
	Scenario.Wait(FormationCheckSeconds);
	QueueRestore(Scenario, State);
}

// Units are pulled out of a moving formation (their idle binding stays) and sent on as a new group, then die.
RTS_CRASH_SCENARIO(FEnemyControlFormationResend, "Enemy.Formation.SendToAttack", EGroup::Enemy,
                   TEXT("resent"), TEXT("after_old_callbacks"))
{
	using namespace EnemyControl::Formation;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("move"), [&Scenario, State] { StartMove(Scenario, *State, MakeForwardWaypoints(Scenario, TwoLegs)); });
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("send to attack"), [&Scenario, State]
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (not IsValid(Enemy))
		{
			return;
		}
		const int32 Sent = Enemy->SendUnitsToAttackLocation(
			State->GetAlive(), Scenario.GetGround(FVector(0.f, LegLength, 0.f)), FAttackMoveWaveSettings());
		(void)Scenario.Check(Sent > 0, TEXT("units_sent"));
	});
	Scenario.KillPoint(TEXT("resent"), [State] { return State->GetAlive(); });
	Scenario.Wait(FormationCheckSeconds);
	Scenario.KillPoint(TEXT("after_old_callbacks"), [State] { return State->GetAlive(); });
	Scenario.Wait(FormationCheckSeconds);
	QueueRestore(Scenario, State);
}

#endif // RTS_WITH_CRASH_SUITE
