// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderAirPatrols.h"

#include "Algo/AnyOf.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawnerTypes.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderAirPatrols, Log, All);

namespace WorldBuilderAirPatrolsPrivate
{
	// Longer than the planes of one drop are apart; what lands later makes a patrol of its own.
	constexpr double LongestWaitSeconds = 20.0;

	bool GetIsLoading(const TWeakObjectPtr<AActor>& Unit)
	{
		const ASquadController* const Squad = Cast<ASquadController>(Unit.Get());
		return IsValid(Squad) && not Squad->GetIsSquadFullyLoaded();
	}
}

bool FWorldBuilderAirPatrols::GetIsWanted(const FWorldBuilderGroup& Group)
{
	return Group.Type == EWorldBuilderGroupType::AirDrop && Group.Route.Num() >= WorldBuilderMissionLimits::MinPatrolPoints;
}

bool FWorldBuilderAirPatrols::GetSetsOff(const int32 StillComing, const bool bIsDropOver, const bool bIsLoading,
                                         const double SecondsSinceLanding)
{
	const bool bIsComplete = StillComing <= 0 || bIsDropOver;
	return (bIsComplete && not bIsLoading) || SecondsSinceLanding >= WorldBuilderAirPatrolsPrivate::LongestWaitSeconds;
}

void FWorldBuilderAirPatrols::NoteLanded(const AActor* const AirDrop, AActor* const Unit, const int32 Key, const int32 StillComing)
{
	if (not IsValid(AirDrop) || not IsValid(Unit))
	{
		return;
	}
	FLanding* Landing = M_Landings.FindByPredicate([AirDrop](const FLanding& Each) { return Each.AirDrop == AirDrop; });
	if (not Landing)
	{
		Landing = &M_Landings.AddDefaulted_GetRef();
		Landing->AirDrop = AirDrop;
		Landing->Key = Key;
	}
	Landing->Units.Add(Unit);
	Landing->StillComing = StillComing;
	Landing->LastSeconds = Unit->GetWorld()->GetTimeSeconds();
}

void FWorldBuilderAirPatrols::Advance(const FWorldBuilderMission& Mission, AEnemyController* const Enemy,
                                      const TFunctionRef<FVector(const FVector2D&)> GetPlace)
{
	if (M_Landings.IsEmpty() || not IsValid(Enemy))
	{
		return;
	}
	const double Now = Enemy->GetWorld()->GetTimeSeconds();
	for (int32 Index = M_Landings.Num() - 1; Index >= 0; --Index)
	{
		const FLanding& Landing = M_Landings[Index];
		const bool bIsLoading = Algo::AnyOf(Landing.Units, WorldBuilderAirPatrolsPrivate::GetIsLoading);
		if (not GetSetsOff(Landing.StillComing, not Landing.AirDrop.IsValid(), bIsLoading, Now - Landing.LastSeconds))
		{
			continue;
		}
		if (const FWorldBuilderGroup* const Group = Mission.FindGroup(Landing.Key))
		{
			SendAway(Landing, *Group, *Enemy, GetPlace);
		}
		M_Landings.RemoveAt(Index);
	}
}

void FWorldBuilderAirPatrols::SendAway(const FLanding& Landing, const FWorldBuilderGroup& Group, AEnemyController& Enemy,
                                       const TFunctionRef<FVector(const FVector2D&)> GetPlace)
{
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Vehicles;
	FVector Sum = FVector::ZeroVector;
	for (const TWeakObjectPtr<AActor>& Unit : Landing.Units)
	{
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit.Get()))
		{
			continue;
		}
		if (ASquadController* const Squad = Cast<ASquadController>(Unit.Get()))
		{
			Squads.Add(Squad);
			Sum += Squad->GetActorLocation();
		}
		else if (ATankMaster* const Vehicle = Cast<ATankMaster>(Unit.Get()))
		{
			Vehicles.Add(Vehicle);
			Sum += Vehicle->GetActorLocation();
		}
	}
	const int32 Count = Squads.Num() + Vehicles.Num();
	if (Count == 0)
	{
		return;
	}
	TArray<FVector> Stops;
	for (const FWorldBuilderStop& Stop : Group.Route)
	{
		Stops.Add(GetPlace(Stop.Position));
	}
	// The same as a patrol of the wave spawner.
	const FEnemyWaveSpawnerPatrolSettings Settings;
	constexpr int32 FirstStop = 0;
	Enemy.MoveRandomPatrolWithAttackMoveFormation(
		Squads, Vehicles, Stops, FirstStop, Settings.Patrol.AmountIterationsAtPatrolPoint,
		Settings.Patrol.GuardTimePerPatrolPointIteration, Settings.Patrol.GuardSphereRadius, Settings.Formation.MaxFormationWidth,
		Settings.Formation.FormationOffsetMultiplier, Settings.Patrol.AttackMoveSettings, Sum / Count);
	UE_LOG(LogWorldBuilderAirPatrols, Display, TEXT("RTS_CUSTOM_MISSION %d units of air drop %d patrol %d stops"), Count, Landing.Key,
	       Stops.Num());
}
