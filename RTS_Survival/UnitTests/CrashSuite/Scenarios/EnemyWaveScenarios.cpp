// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace RTSCrashSuite::EnemyWaves
{
	constexpr int32 WaveSupply = 500;
	constexpr float SpawnSpacing = 500.f;
	constexpr float PathLength = 2500.f;
	constexpr float SpawnTimeoutSeconds = 20.f;
	constexpr float WaveIntervalSeconds = 2.f;

	/** What a wave reported; shared with its callbacks, which can outlive the scenario's step. */
	struct FWaveState
	{
		int32 WaveID = INDEX_NONE;
		int32 SpawnedIterations = 0;
		int32 EndedCalls = 0;
		TArray<TWeakObjectPtr<AActor>> Units;
		TWeakObjectPtr<AActor> Creator;

		TArray<AActor*> GetUnits() const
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
	};

	FAttackWaveElement MakeElement(const FVector& Location, const FTrainingOption& Option)
	{
		FAttackWaveElement Element;
		Element.SpawnLocation = Location;
		Element.UnitOptions = {Option};
		return Element;
	}

	FAttackWaveRequest MakeRequest(const FScenario& Scenario, const EAttackWaveMovement Movement,
	                               const TSharedRef<FWaveState>& State)
	{
		const FTrainingOption Tank(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_SU_85));
		const FTrainingOption Squad(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
		FAttackWaveRequest Request;
		Request.Movement = Movement;
		Request.WaveElements = {
			MakeElement(Scenario.GetGround(FVector(0.f, 0.f, 0.f)), Tank),
			MakeElement(Scenario.GetGround(FVector(0.f, SpawnSpacing, 0.f)), Squad),
			MakeElement(Scenario.GetGround(FVector(0.f, 2.f * SpawnSpacing, 0.f)), Tank)
		};
		Request.Waypoints = {
			Scenario.GetGround(FVector(PathLength, 0.f, 0.f)), Scenario.GetGround(FVector(PathLength, PathLength, 0.f))
		};
		Request.OnUnitsSpawned.BindLambda([State](const int32, const TArray<AActor*>& Units)
		{
			++State->SpawnedIterations;
			for (AActor* Unit : Units)
			{
				State->Units.Add(Unit);
			}
		});
		Request.OnWaveEnded.BindLambda([State](const int32) { ++State->EndedCalls; });
		return Request;
	}

	void StartWave(FScenario& Scenario, const FAttackWaveRequest& Request, const TSharedRef<FWaveState>& State)
	{
		AEnemyController* Enemy = Scenario.GetEnemy();
		if (not Scenario.Check(IsValid(Enemy), TEXT("enemy_controller")))
		{
			return;
		}
		Enemy->SetEnemyWaveSupply(WaveSupply);
		State->WaveID = Enemy->StartWaveFromRequest(Request);
		(void)Scenario.Check(State->WaveID != INDEX_NONE, TEXT("wave_starts"));
	}

	/** One wave from spawn to arrival, with its units dying right after they spawned, on the march and at the end. */
	void BuildSingleWave(FScenario& Scenario, const EAttackWaveMovement Movement)
	{
		const TSharedRef<FWaveState> State = MakeShared<FWaveState>();
		Scenario.Do(TEXT("start wave"), [&Scenario, State, Movement]
		{
			StartWave(Scenario, MakeRequest(Scenario, Movement, State), State);
		});
		Scenario.WaitUntil(TEXT("units spawned"), [State] { return State->SpawnedIterations > 0; }, SpawnTimeoutSeconds);
		Scenario.KillPoint(TEXT("spawned"), [State] { return State->GetUnits(); });
		Scenario.Wait(1.5f);
		Scenario.KillPoint(TEXT("moving"), [State] { return State->GetUnits(); });
		Scenario.Wait(4.f);
	}
}

using namespace RTSCrashSuite;

RTS_CRASH_SCENARIO(FEnemyWaveFormation, "Enemy.Wave.Formation", EGroup::Enemy, TEXT("spawned"), TEXT("moving"))
{
	EnemyWaves::BuildSingleWave(Scenario, EAttackWaveMovement::Formation);
}

RTS_CRASH_SCENARIO(FEnemyWaveAttackMove, "Enemy.Wave.AttackMove", EGroup::Enemy, TEXT("spawned"), TEXT("moving"))
{
	EnemyWaves::BuildSingleWave(Scenario, EAttackWaveMovement::AttackMove);
}

RTS_CRASH_SCENARIO(FEnemyWavePatrol, "Enemy.Wave.Patrol", EGroup::Enemy, TEXT("spawned"), TEXT("moving"))
{
	EnemyWaves::BuildSingleWave(Scenario, EAttackWaveMovement::RandomPatrolWithAttackMove);
}

// The building that sends the waves dies while a wave loads and between two waves.
RTS_CRASH_SCENARIO(FEnemyWaveOwnerDies, "Enemy.Wave.OwnerDies", EGroup::Enemy, TEXT("submitted"), TEXT("between"))
{
	using namespace EnemyWaves;
	const TSharedRef<FWaveState> State = MakeShared<FWaveState>();
	Scenario.Do(TEXT("start repeating wave"), [&Scenario, State]
	{
		AActor* Creator = Scenario.GetWorld().SpawnActor<AActor>();
		Scenario.Track(Creator);
		State->Creator = Creator;
		FAttackWaveRequest Request = MakeRequest(Scenario, EAttackWaveMovement::AttackMove, State);
		Request.WaveType = EEnemyWaveType::Wave_OwningBuilding;
		Request.WaveCreator = Creator;
		Request.IterationCount = 3;
		Request.WaveInterval = WaveIntervalSeconds;
		StartWave(Scenario, Request, State);
	});
	Scenario.KillPoint(TEXT("submitted"), [State] { return TArray<AActor*>{State->Creator.Get()}; });
	Scenario.WaitUntil(TEXT("first wave"), [State] { return State->SpawnedIterations > 0; }, SpawnTimeoutSeconds);
	Scenario.KillPoint(TEXT("between"), [State] { return TArray<AActor*>{State->Creator.Get()}; });
	Scenario.Wait(3.f * WaveIntervalSeconds);
}

// Proof that the suite catches what it is for; runs only with -RTSCrashSuite=SelfTest and must crash the process.
RTS_CRASH_SCENARIO(FSelfTestStalePointer, "SelfTest.StalePointer", EGroup::Enemy)
{
	using namespace EnemyWaves;
	struct FStale
	{
		AActor* Raw = nullptr;
	};
	const TSharedRef<FStale> Stale = MakeShared<FStale>();
	const TSharedRef<FWaveState> State = MakeShared<FWaveState>();
	Scenario.Do(TEXT("start wave"), [&Scenario, State]
	{
		StartWave(Scenario, MakeRequest(Scenario, EAttackWaveMovement::Formation, State), State);
	});
	Scenario.WaitUntil(TEXT("units spawned"), [State] { return State->SpawnedIterations > 0; }, SpawnTimeoutSeconds);
	Scenario.Do(TEXT("keep a raw pointer and kill"), [&Scenario, State, Stale]
	{
		const TArray<AActor*> Units = State->GetUnits();
		Stale->Raw = Units.IsEmpty() ? nullptr : Units[0];
		Scenario.Kill(Stale->Raw, EDeath::Destroy);
	});
	Scenario.Wait(1.f);
	Scenario.Do(TEXT("use the raw pointer"), [&Scenario, Stale]
	{
		// What careless game code does. On ordinary memory it usually works and stays unnoticed; here it must fault.
		const bool bLooksAlive = IsValid(Stale->Raw);
		const FVector Location = bLooksAlive ? Stale->Raw->GetActorLocation() : FVector::ZeroVector;
		(void)Scenario.Check(false, FString::Printf(TEXT("stale_pointer_went_unnoticed:%d:%s"), bLooksAlive ? 1 : 0,
		                                            *Location.ToCompactString()));
	});
}

#endif // RTS_WITH_CRASH_SUITE
