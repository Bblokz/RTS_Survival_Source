// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyRetreatController/EnemyRetreatController.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace RTSCrashSuite::EnemyControl::Retreat
{
	const TCHAR* const TankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const SquadPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const HazmatPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_HazmatEngineers.Rus_Squad_HazmatEngineers_C");

	constexpr int32 EnemyPlayer = 2;
	constexpr float UnitSpacing = 450.f;
	constexpr float PathLength = 2500.f;
	constexpr float FarRallyDistance = 3000.f;
	constexpr float NearRallyDistance = 700.f;
	constexpr float LoadTimeoutSeconds = 15.f;
	constexpr float SettleSeconds = 1.f;
	constexpr float MoveBeforeRetreatSeconds = 3.f;
	// One retreat check is 8.4 s.
	constexpr float RetreatCheckSeconds = 9.f;
	constexpr float ReachedTimeoutSeconds = 20.f;
	constexpr float MaxWaitSeconds = 6.f;
	constexpr float LongMaxWaitSeconds = 60.f;
	constexpr float PostReachDelaySeconds = 3.f;
	constexpr float AfterTimerSeconds = 4.f;
	constexpr int32 FormationWidth = 2;
	constexpr float OffsetMultiplier = 1.f;
	constexpr float FallbackInterval = 0.2f;
	constexpr float FallbackMinCombatSeconds = 0.4f;
	constexpr float FallbackLossFraction = 0.3f;
	constexpr float FleeTimeoutSeconds = 8.f;
	constexpr float SoldierLethalDamage = 100000000.f;
	constexpr float DamagedHealthTarget = 0.15f;
	constexpr float DamagePerHitFraction = 0.05f;
	constexpr int32 MaxDamageHits = 200;
	constexpr float BaseDistance = 3000.f;
	// The damaged vehicle check is 1.5 s.
	constexpr float DamagedCheckSeconds = 2.f;
	constexpr float DamagedTimeoutSeconds = 8.f;
	constexpr float DamagedHealthLimit = 0.2f;
	constexpr int32 SquadDeathDivisor = 2;
	constexpr float TwoSpacings = 2.f * UnitSpacing;
	constexpr float TwoDamagedChecksSeconds = 2.f * DamagedCheckSeconds;
	constexpr float CounterAttackTimeoutSeconds = MaxWaitSeconds + RetreatCheckSeconds;

	struct FState
	{
		TArray<TWeakObjectPtr<AActor>> Units;
		TWeakObjectPtr<AActor> Tank;
		TWeakObjectPtr<AActor> Hazmat;
		int32 SavedWaveSupply = 0;
		int32 AllReachedCalls = 0;
		FDelegateHandle ReachedHandle;
		TArray<FVector> SavedBaseLocations;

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
				if (ATankMaster* FoundTank = Cast<ATankMaster>(Unit))
				{
					Tanks.Add(FoundTank);
				}
			}
			return Tanks;
		}
	};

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

	AActor* SpawnEnemy(FScenario& Scenario, const TSharedRef<FState>& State, const TCHAR* Path, const FVector& Offset)
	{
		AActor* Unit = Scenario.SpawnUnit(Path, EnemyPlayer, Scenario.GetGround(Offset));
		State->Units.Add(Unit);
		return Unit;
	}

	void SaveWaveSupply(const FScenario& Scenario, FState& State)
	{
		if (const AEnemyController* Enemy = Scenario.GetEnemy())
		{
			State.SavedWaveSupply = Enemy->GetEnemyWaveSupply();
		}
	}

	void QueueWaitLoaded(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		Scenario.WaitUntil(TEXT("squads loaded"), [State] { return GetAreAllSquadsLoaded(*State); }, LoadTimeoutSeconds);
		Scenario.Wait(SettleSeconds);
	}

	void QueueSpawnGroup(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		Scenario.Do(TEXT("spawn group"), [&Scenario, State]
		{
			SaveWaveSupply(Scenario, *State);
			SpawnEnemy(Scenario, State, TankPath, FVector::ZeroVector);
			SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, UnitSpacing, 0.f));
			SpawnEnemy(Scenario, State, TankPath, FVector(0.f, -UnitSpacing, 0.f));
			SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, TwoSpacings, 0.f));
		});
		QueueWaitLoaded(Scenario, State);
	}

	void QueueRestoreSupply(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		Scenario.Do(TEXT("restore wave supply"), [&Scenario, State]
		{
			if (AEnemyController* Enemy = Scenario.GetEnemy())
			{
				Enemy->SetEnemyWaveSupply(State->SavedWaveSupply);
			}
		});
	}

	bool GetIsAnyRetreating(const FScenario& Scenario, const FState& State)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		const UEnemyRetreatController* Retreats = IsValid(Enemy) ? Enemy->GetEnemyRetreatController() : nullptr;
		if (not IsValid(Retreats))
		{
			return false;
		}
		for (const AActor* Unit : State.GetAlive())
		{
			if (Retreats->GetIsUnitRetreating(Unit))
			{
				return true;
			}
		}
		return false;
	}

	/**
	 * @brief Puts the group in a formation and retreats every formation of the enemy.
	 * @param RetreatPoint The formation's average spawn location, which is where the units retreat to.
	 */
	void StartFormationAndRetreat(const FScenario& Scenario, const FState& State, const FVector& RetreatPoint,
	                              const EPostRetreatCounterStrategy Strategy, const float MaxWait)
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (not IsValid(Enemy))
		{
			return;
		}
		const TArray<FVector> Waypoints = {Scenario.GetGround(FVector(PathLength, 0.f, 0.f))};
		Enemy->MoveFormationToLocation(State.GetSquads(), State.GetTanks(), Waypoints, FRotator::ZeroRotator,
		                               FormationWidth, OffsetMultiplier, RetreatPoint);
		Enemy->RetreatAllFormations(Scenario.GetGround(FVector(PathLength, PathLength, 0.f)), Strategy,
		                            PostReachDelaySeconds, MaxWait);
	}

	bool GetIsAnyInFormation(const FScenario& Scenario, const FState& State)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		const UEnemyFormationController* Formations = IsValid(Enemy) ? Enemy->GetEnemyFormationController() : nullptr;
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

	UEnemyFallbackSubsystem* GetFallback(const FScenario& Scenario)
	{
		return UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(Scenario.GetEnemy());
	}

	void StartWatch(const FScenario& Scenario, const float RallyDistance)
	{
		UEnemyFallbackSubsystem* Fallback = GetFallback(Scenario);
		if (not IsValid(Fallback))
		{
			return;
		}
		FEnemyFallbackSettings Settings;
		Settings.RallyLocation = Scenario.GetGround(FVector(-RallyDistance, 0.f, 0.f));
		Settings.OwningPlayerToWatch = EnemyPlayer;
		Settings.CheckIntervalSeconds = FallbackInterval;
		Settings.MinCombatSeconds = FallbackMinCombatSeconds;
		Settings.LossFractionToFallBack = FallbackLossFraction;
		Settings.StayAndFightRadius = 0.f;
		Fallback->StartFallbackWatch(Settings);
	}

	void QueueStopWatch(FScenario& Scenario)
	{
		Scenario.Do(TEXT("stop fallback watch"), [&Scenario]
		{
			if (UEnemyFallbackSubsystem* Fallback = GetFallback(Scenario))
			{
				Fallback->StopFallbackWatch();
			}
		});
	}

	bool GetIsAnyFleeing(const FScenario& Scenario, const FState& State)
	{
		const UEnemyFallbackSubsystem* Fallback = GetFallback(Scenario);
		if (not IsValid(Fallback))
		{
			return false;
		}
		for (const AActor* Unit : State.GetAlive())
		{
			if (Fallback->GetIsFleeing(Unit))
			{
				return true;
			}
		}
		return false;
	}

	/** Kills half of every squad's soldiers without counting it as the scenario's kill. */
	void BleedSquads(const FState& State)
	{
		for (ASquadController* Squad : State.GetSquads())
		{
			const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
			for (int32 Index = 0; Index < Soldiers.Num() / SquadDeathDivisor; ++Index)
			{
				UGameplayStatics::ApplyDamage(Soldiers[Index], SoldierLethalDamage, nullptr, nullptr, nullptr);
			}
		}
	}

	void DamageVehicle(AActor* Vehicle)
	{
		const ATankMaster* Tank = Cast<ATankMaster>(Vehicle);
		const UHealthComponent* Health = IsValid(Tank) ? Tank->GetHealthComponent() : nullptr;
		if (not IsValid(Health))
		{
			return;
		}
		const float DamagePerHit = Health->GetMaxHealth() * DamagePerHitFraction;
		for (int32 Hit = 0; Hit < MaxDamageHits && Health->GetHealthPercentage() > DamagedHealthTarget; ++Hit)
		{
			UGameplayStatics::ApplyDamage(Vehicle, DamagePerHit, nullptr, nullptr, nullptr);
		}
	}

	bool GetIsDamagedEnough(const AActor* Vehicle)
	{
		const ATankMaster* Tank = Cast<ATankMaster>(Vehicle);
		const UHealthComponent* Health = IsValid(Tank) ? Tank->GetHealthComponent() : nullptr;
		return IsValid(Health) && Health->GetHealthPercentage() <= DamagedHealthLimit;
	}

	UEnemyDirectControlComponent* GetDirectControl(const FScenario& Scenario)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		return IsValid(Enemy) ? Enemy->GetEnemyDirectControlComponent() : nullptr;
	}

	bool GetIsExcludedByDirectControl(const FScenario& Scenario, const AActor* Unit)
	{
		const UEnemyDirectControlComponent* DirectControl = GetDirectControl(Scenario);
		if (not IsValid(DirectControl) || not IsValid(Unit))
		{
			return false;
		}
		return DirectControl->GetRetreatGroupUnitsToExclude().Contains(Unit);
	}

	/** Adds a base behind the units, so direct control has somewhere to send a damaged vehicle. */
	void AddBasePoint(const FScenario& Scenario, FState& State)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		UEnemyStrategicAIComponent* Strategic = IsValid(Enemy) ? Enemy->GetEnemyStrategicAIComponent() : nullptr;
		if (not IsValid(Strategic))
		{
			return;
		}
		FEnemyBasePointCoreBuildings BasePoint;
		BasePoint.BaseLocation = Scenario.GetGround(FVector(-BaseDistance, 0.f, 0.f));
		State.SavedBaseLocations.Add(BasePoint.BaseLocation);
		Strategic->GetEditableStrategicAIBlackboard().EnemyBasePoints.Add(BasePoint);
	}

	void RemoveBasePoint(const FScenario& Scenario, const FState& State)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		UEnemyStrategicAIComponent* Strategic = IsValid(Enemy) ? Enemy->GetEnemyStrategicAIComponent() : nullptr;
		if (not IsValid(Strategic))
		{
			return;
		}
		Strategic->GetEditableStrategicAIBlackboard().EnemyBasePoints.RemoveAll(
			[&State](const FEnemyBasePointCoreBuildings& BasePoint)
			{
				return State.SavedBaseLocations.Contains(BasePoint.BaseLocation);
			});
	}
}

using namespace RTSCrashSuite;

// Retreating units die while the max-wait counterattack timer is pending, then the counterattack formation dies.
RTS_CRASH_SCENARIO(FEnemyControlRetreatAttack, "Enemy.Retreat.MaxWaitCounterAttack", EGroup::Enemy,
                   TEXT("retreating"), TEXT("counterattacking"))
{
	using namespace EnemyControl::Retreat;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("retreat"), [&Scenario, State]
	{
		StartFormationAndRetreat(Scenario, *State, Scenario.GetGround(FVector(-FarRallyDistance, 0.f, 0.f)),
		                         EPostRetreatCounterStrategy::Attack, MaxWaitSeconds);
		(void)Scenario.Check(GetIsAnyRetreating(Scenario, *State), TEXT("units_retreat"));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("retreating"), [State] { return State->GetAlive(); });
	Scenario.WaitUntil(TEXT("counterattack formation"), [&Scenario, State]
	{
		return GetIsAnyInFormation(Scenario, *State) || State->GetAlive().IsEmpty();
	}, CounterAttackTimeoutSeconds);
	Scenario.KillPoint(TEXT("counterattacking"), [State] { return State->GetAlive(); });
	Scenario.Wait(AfterTimerSeconds);
	QueueRestoreSupply(Scenario, State);
}

// Every unit has reached the retreat point and the post-reach timer is pending when they die. About 16 s.
RTS_CRASH_SCENARIO(FEnemyControlRetreatReached, "Enemy.Retreat.ReachedTimerPending", EGroup::Enemy,
                   TEXT("reached"))
{
	using namespace EnemyControl::Retreat;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("retreat on the spot"), [&Scenario, State]
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		UEnemyRetreatController* Retreats = IsValid(Enemy) ? Enemy->GetEnemyRetreatController() : nullptr;
		if (not Scenario.Check(IsValid(Retreats), TEXT("retreat_controller")))
		{
			return;
		}
		State->ReachedHandle = Retreats->OnRetreatAllUnitsReachedForTest.AddLambda(
			[State](const int32, const float) { ++State->AllReachedCalls; });
		StartFormationAndRetreat(Scenario, *State, Scenario.GetArena(), EPostRetreatCounterStrategy::Attack,
		                         LongMaxWaitSeconds);
	});
	Scenario.WaitUntil(TEXT("all reached"), [State] { return State->AllReachedCalls > 0; }, ReachedTimeoutSeconds);
	Scenario.KillPoint(TEXT("reached"), [State] { return State->GetAlive(); });
	Scenario.Wait(PostReachDelaySeconds + AfterTimerSeconds);
	Scenario.Do(TEXT("unhook"), [&Scenario, State]
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		if (IsValid(Enemy) && IsValid(Enemy->GetEnemyRetreatController()))
		{
			Enemy->GetEnemyRetreatController()->OnRetreatAllUnitsReachedForTest.Remove(State->ReachedHandle);
		}
	});
	QueueRestoreSupply(Scenario, State);
}

// The retreat controller destroys arriving units itself while others of the same retreat die. About 14 s.
RTS_CRASH_SCENARIO(FEnemyControlRetreatRemove, "Enemy.Retreat.RemoveUnits", EGroup::Enemy, TEXT("retreating"))
{
	using namespace EnemyControl::Retreat;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	Scenario.Do(TEXT("retreat to be removed"), [&Scenario, State]
	{
		StartFormationAndRetreat(Scenario, *State, Scenario.GetGround(FVector(-NearRallyDistance, 0.f, 0.f)),
		                         EPostRetreatCounterStrategy::RemoveUnits, LongMaxWaitSeconds);
		(void)Scenario.Check(GetIsAnyRetreating(Scenario, *State), TEXT("units_retreat"));
	});
	Scenario.Wait(MoveBeforeRetreatSeconds);
	Scenario.KillPoint(TEXT("retreating"), [State] { return State->GetAlive(); });
	Scenario.Wait(RetreatCheckSeconds);
	QueueRestoreSupply(Scenario, State);
}

// Units forced to fall back die while running to the rally point; the survivors are ordered to fall back again.
RTS_CRASH_SCENARIO(FEnemyControlFallbackForced, "Enemy.Fallback.ForcedRunner", EGroup::Enemy, TEXT("running"))
{
	using namespace EnemyControl::Retreat;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueSpawnGroup(Scenario, State);
	const auto ForceAll = [&Scenario, State]
	{
		UEnemyFallbackSubsystem* Fallback = GetFallback(Scenario);
		if (not IsValid(Fallback))
		{
			return;
		}
		for (AActor* Unit : State->GetAlive())
		{
			(void)Fallback->ForceUnitToFallBack(Unit);
		}
	};
	Scenario.Do(TEXT("watch"), [&Scenario] { StartWatch(Scenario, FarRallyDistance); });
	Scenario.Do(TEXT("force fallback"), ForceAll);
	Scenario.Do(TEXT("check fleeing"), [&Scenario, State]
	{
		(void)Scenario.Check(GetIsAnyFleeing(Scenario, *State), TEXT("units_flee"));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("running"), [State] { return State->GetAlive(); });
	Scenario.Do(TEXT("force survivors again"), ForceAll);
	Scenario.Wait(RetreatCheckSeconds);
	QueueStopWatch(Scenario);
	QueueRestoreSupply(Scenario, State);
}

// The escorting vehicle of a watched group dies, the squads run, and die on the way.
RTS_CRASH_SCENARIO(FEnemyControlFallbackEscort, "Enemy.Fallback.EscortedGroup", EGroup::Enemy,
                   TEXT("escorting"), TEXT("fleeing"))
{
	using namespace EnemyControl::Retreat;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn escort"), [&Scenario, State]
	{
		SaveWaveSupply(Scenario, *State);
		State->Tank = SpawnEnemy(Scenario, State, TankPath, FVector::ZeroVector);
		SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, UnitSpacing, 0.f));
		SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, -UnitSpacing, 0.f));
	});
	QueueWaitLoaded(Scenario, State);
	Scenario.Do(TEXT("watch escort"), [&Scenario, State]
	{
		StartWatch(Scenario, FarRallyDistance);
		if (UEnemyFallbackSubsystem* Fallback = GetFallback(Scenario))
		{
			Fallback->WatchVehicleEscortedGroup(State->GetAlive());
		}
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("escorting"), [State] { return State->GetAlive(); });
	// Without a kill in this phase the vehicle is removed here, so the squads flee in every other run.
	Scenario.Do(TEXT("remove the vehicle"), [State]
	{
		if (State->Tank.IsValid())
		{
			State->Tank->Destroy();
		}
	});
	Scenario.WaitUntil(TEXT("squads flee"), [&Scenario, State]
	{
		return GetIsAnyFleeing(Scenario, *State) || State->GetAlive().IsEmpty();
	}, FleeTimeoutSeconds);
	Scenario.KillPoint(TEXT("fleeing"), [State] { return State->GetAlive(); });
	Scenario.Wait(RetreatCheckSeconds);
	QueueStopWatch(Scenario);
	QueueRestoreSupply(Scenario, State);
}

// Squads that lost half their men give up; soldiers die between the watch ticks and the whole squad on the way.
RTS_CRASH_SCENARIO(FEnemyControlFallbackLosses, "Enemy.Fallback.Losses", EGroup::Enemy,
                   TEXT("losing"), TEXT("fleeing"))
{
	using namespace EnemyControl::Retreat;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn squads"), [&Scenario, State]
	{
		SaveWaveSupply(Scenario, *State);
		SpawnEnemy(Scenario, State, SquadPath, FVector::ZeroVector);
		SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, UnitSpacing, 0.f));
	});
	QueueWaitLoaded(Scenario, State);
	Scenario.Do(TEXT("watch"), [&Scenario] { StartWatch(Scenario, FarRallyDistance); });
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("half the men die"), [State] { BleedSquads(*State); });
	Scenario.KillPoint(TEXT("losing"), [State] { return State->GetAlive(); });
	Scenario.WaitUntil(TEXT("squads flee"), [&Scenario, State]
	{
		return GetIsAnyFleeing(Scenario, *State) || State->GetAlive().IsEmpty();
	}, FleeTimeoutSeconds);
	Scenario.KillPoint(TEXT("fleeing"), [State] { return State->GetAlive(); });
	Scenario.Wait(RetreatCheckSeconds);
	QueueStopWatch(Scenario);
	QueueRestoreSupply(Scenario, State);
}

// Direct control's damaged-vehicle flow: the vehicle dies while reversing, the repairing hazmat squad on its way.
RTS_CRASH_SCENARIO(FEnemyControlDamagedVehicle, "Enemy.Retreat.DamagedVehicleRepair", EGroup::Enemy,
                   TEXT("vehicle_reversing"), TEXT("hazmat_assigned"))
{
	using namespace EnemyControl::Retreat;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn vehicle and hazmat"), [&Scenario, State]
	{
		SaveWaveSupply(Scenario, *State);
		State->Tank = SpawnEnemy(Scenario, State, TankPath, FVector::ZeroVector);
		State->Hazmat = SpawnEnemy(Scenario, State, HazmatPath, FVector(0.f, TwoSpacings, 0.f));
	});
	QueueWaitLoaded(Scenario, State);
	Scenario.Do(TEXT("register and damage"), [&Scenario, State]
	{
		UEnemyDirectControlComponent* DirectControl = GetDirectControl(Scenario);
		if (not Scenario.Check(IsValid(DirectControl), TEXT("direct_control")))
		{
			return;
		}
		const TArray<ASquadController*> Hazmats = State->GetSquads();
		// The repair order is refused without this ability, and direct control then never retries that squad.
		(void)Scenario.Check(not Hazmats.IsEmpty() && Hazmats[0]->HasAbility(EAbilityID::IdRepair),
		                     TEXT("hazmat_has_repair_ability"));
		AddBasePoint(Scenario, *State);
		DirectControl->RegisterDirectControlUnits(State->GetAlive());
		DamageVehicle(State->Tank.Get());
		(void)Scenario.Check(GetIsDamagedEnough(State->Tank.Get()), TEXT("vehicle_damaged"));
	});
	Scenario.WaitUntil(TEXT("vehicle retreats"), [&Scenario, State]
	{
		return GetIsExcludedByDirectControl(Scenario, State->Tank.Get());
	}, DamagedTimeoutSeconds);
	Scenario.KillPoint(TEXT("vehicle_reversing"), [State] { return TArray<AActor*>{State->Tank.Get()}; });
	Scenario.WaitUntil(TEXT("hazmat assigned"), [&Scenario, State]
	{
		return not State->Tank.IsValid() || GetIsExcludedByDirectControl(Scenario, State->Hazmat.Get());
	}, DamagedTimeoutSeconds);
	Scenario.KillPoint(TEXT("hazmat_assigned"), [State]
	{
		return TArray<AActor*>{State->Hazmat.Get(), State->Tank.Get()};
	});
	Scenario.Wait(TwoDamagedChecksSeconds);
	Scenario.Do(TEXT("remove base point"), [&Scenario, State] { RemoveBasePoint(Scenario, *State); });
	QueueRestoreSupply(Scenario, State);
}

#endif // RTS_WITH_CRASH_SUITE
