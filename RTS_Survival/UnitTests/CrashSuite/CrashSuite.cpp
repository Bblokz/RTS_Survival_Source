// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "CrashSuiteRunner.h"
#include "FreedMemoryGuard.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace RTSCrashSuite
{
	namespace
	{
		constexpr float LethalDamage = 100000000.f;
		constexpr float GroundTraceHalfHeight = 50000.f;
		const FVector GroundNavExtent(600.f, 600.f, 2000.f);

		void DamageToDeath(AActor& Actor)
		{
			UGameplayStatics::ApplyDamage(&Actor, LethalDamage, nullptr, nullptr, UDamageType::StaticClass());
		}

		// The landscape where there is one: something left in the air by an earlier run must not become the ground.
		const FHitResult& PickGroundHit(const TArray<FHitResult>& Hits)
		{
			const FHitResult* const Landscape = Hits.FindByPredicate([](const FHitResult& Hit)
			{
				return Cast<ALandscapeProxy>(Hit.GetActor()) != nullptr;
			});
			const FHitResult& Ground = Landscape != nullptr ? *Landscape : Hits[0];
			constexpr float SuspiciousHeight = 1000.f;
			if (Hits[0].ImpactPoint.Z - Ground.ImpactPoint.Z > SuspiciousHeight)
			{
				UE_LOG(LogTemp, Display, TEXT("RTS_CRASH_DIAG overhead=%s height=%.0f"), *GetNameSafe(Hits[0].GetActor()),
				       Hits[0].ImpactPoint.Z - Ground.ImpactPoint.Z);
			}
			return Ground;
		}
	}

	FString FKillVariant::ToString() const
	{
		if (Phase == NoKillPhase)
		{
			return Phase;
		}
		return FString::Printf(TEXT("%s.%s.%s"), *Phase, Victims == EVictims::One ? TEXT("one") : TEXT("all"),
		                       Death == EDeath::Destroy ? TEXT("destroy") : TEXT("damage"));
	}

	FScenario::FScenario(UWorld& InWorld, const FKillVariant& InKill, const FVector& InArena)
		: M_World(&InWorld), M_Kill(InKill), M_Arena(InArena)
	{
	}

	FScenario& FScenario::Do(const FString& Label, TFunction<void()> Step)
	{
		FStep& Added = M_Steps.AddDefaulted_GetRef();
		Added.Type = FStep::EType::Do;
		Added.Label = Label;
		Added.Action = MoveTemp(Step);
		return *this;
	}

	FScenario& FScenario::Wait(const float SimSeconds)
	{
		FStep& Added = M_Steps.AddDefaulted_GetRef();
		Added.Type = FStep::EType::Wait;
		Added.Label = FString::Printf(TEXT("wait %.1f"), SimSeconds);
		Added.Seconds = SimSeconds;
		return *this;
	}

	FScenario& FScenario::WaitUntil(const FString& Label, TFunction<bool()> Condition, const float TimeoutSimSeconds)
	{
		FStep& Added = M_Steps.AddDefaulted_GetRef();
		Added.Type = FStep::EType::WaitUntil;
		Added.Label = Label;
		Added.Condition = MoveTemp(Condition);
		Added.Seconds = TimeoutSimSeconds;
		return *this;
	}

	FScenario& FScenario::KillPoint(const FString& Phase, FVictimGetter GetVictims)
	{
		FStep& Added = M_Steps.AddDefaulted_GetRef();
		Added.Type = FStep::EType::KillPoint;
		Added.Label = Phase;
		Added.GetVictims = MoveTemp(GetVictims);
		return *this;
	}

	FScenario& FScenario::StopIfKilled()
	{
		FStep& Added = M_Steps.AddDefaulted_GetRef();
		Added.Type = FStep::EType::StopIfKilled;
		Added.Label = TEXT("stop if killed");
		return *this;
	}

	UWorld& FScenario::GetWorld() const
	{
		UWorld* World = M_World.Get();
		check(World);
		return *World;
	}

	ACPPController* FScenario::GetPlayer() const
	{
		return Cast<ACPPController>(GetWorld().GetFirstPlayerController());
	}

	AEnemyController* FScenario::GetEnemy() const
	{
		return FRTS_Statics::GetEnemyController(&GetWorld());
	}

	FVector FScenario::GetGround(const FVector& Offset) const
	{
		FVector Location = M_Arena + Offset;
		TArray<FHitResult> Hits;
		const FVector TraceOffset(0.f, 0.f, GroundTraceHalfHeight);
		(void)GetWorld().LineTraceMultiByObjectType(Hits, Location + TraceOffset, Location - TraceOffset,
		                                            FCollisionObjectQueryParams(ECC_WorldStatic));
		if (not Hits.IsEmpty())
		{
			Location = PickGroundHit(Hits).ImpactPoint;
		}
		const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(&GetWorld());
		FNavLocation OnNavmesh;
		if (IsValid(Navigation) && Navigation->ProjectPointToNavigation(Location, OnNavmesh, GroundNavExtent))
		{
			return OnNavmesh.Location;
		}
		return Location;
	}

	AActor* FScenario::SpawnUnit(const TCHAR* ClassPath, const int32 Player, const FVector& Location)
	{
		constexpr float SpawnHeight = 100.f;
		UClass* UnitClass = LoadClass<AActor>(nullptr, ClassPath);
		if (not Check(IsValid(UnitClass), FString::Printf(TEXT("class_loads:%s"), ClassPath)))
		{
			return nullptr;
		}
		AActor* Unit = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			GetWorld(), UnitClass, FTransform(Location + FVector(0.f, 0.f, SpawnHeight)), static_cast<uint8>(Player));
		(void)Check(IsValid(Unit), FString::Printf(TEXT("unit_spawns:%s"), *UnitClass->GetName()));
		Track(Unit);
		return Unit;
	}

	void FScenario::Track(AActor* Actor)
	{
		if (IsValid(Actor))
		{
			M_Tracked.AddUnique(Actor);
		}
	}

	void FScenario::Kill(AActor* Actor, const EDeath Death)
	{
		if (not IsValid(Actor))
		{
			return;
		}
		bM_HasKilled = true;
		M_Victims.Add(Actor);
		M_VictimNames.Add(Actor->GetName());
		if (Death == EDeath::Destroy)
		{
			Actor->Destroy();
			return;
		}
		ASquadController* Squad = Cast<ASquadController>(Actor);
		if (not IsValid(Squad))
		{
			DamageToDeath(*Actor);
			return;
		}
		// A squad controller has no health of its own: it dies with its last soldier.
		const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
		for (ASquadUnit* Soldier : Soldiers)
		{
			if (IsValid(Soldier))
			{
				DamageToDeath(*Soldier);
			}
		}
	}

	void FScenario::CollectGarbageNow()
	{
		FFreedMemoryGuard::CollectGarbageGuarded();
	}

	bool FScenario::Check(const bool bPassed, const FString& Name)
	{
		if (bPassed)
		{
			++M_ChecksPassed;
			return true;
		}
		M_FailedChecks.AddUnique(Name);
		return false;
	}

	TArray<FRegisteredScenario>& GetRegisteredScenarios()
	{
		static TArray<FRegisteredScenario> Scenarios;
		return Scenarios;
	}

	FRegistration::FRegistration(const TCHAR* Name, const EGroup Group, const FBuildScenario Build,
	                             const std::initializer_list<const TCHAR*> KillPhases)
	{
		FRegisteredScenario& Added = GetRegisteredScenarios().AddDefaulted_GetRef();
		Added.Name = Name;
		Added.Group = Group;
		Added.Build = Build;
		for (const TCHAR* Phase : KillPhases)
		{
			Added.KillPhases.Add(Phase);
		}
	}
}

#endif // RTS_WITH_CRASH_SUITE
