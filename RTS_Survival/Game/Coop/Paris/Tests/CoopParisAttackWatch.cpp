// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisAttackWatch.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisCrownKeeper.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyController.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisAttacks, Log, All);

namespace CoopParisAttackWatchPrivate
{
	constexpr double CmPerMetre = 100.0;
	constexpr double Never = -1.0;

	/** @return Seconds since the start of the attack, or -1 for what never happened. */
	double After(const TOptional<double>& Moment, const double StartedAt)
	{
		return Moment.IsSet() ? Moment.GetValue() - StartedAt : Never;
	}
}

void FCoopParisAttackWatch::Step(const UWorld& World, const UCoopParisDirector& Director, const double Seconds)
{
	constexpr double LookSeconds = 1.0;
	if (Seconds < M_NextLook)
	{
		return;
	}
	M_NextLook = Seconds + LookSeconds;
	const UCoopParisCrownKeeper* const Keeper = FindKeeper(World);
	if (not IsValid(Keeper))
	{
		return;
	}
	TSet<int32> Running;
	for (const FCoopParisCaptureGroup& Group : Keeper->GetGroups())
	{
		const ASupplyPoint* const Point = Director.GetMap().GetCrown(Group.Target);
		if (IsValid(Point))
		{
			Running.Add(Group.Id);
			LookAtGroup(Group, *Point, Seconds);
		}
	}
	for (TPair<int32, FAttack>& Entry : M_Attacks)
	{
		FAttack& Attack = Entry.Value;
		if (not Attack.bIsRunning)
		{
			continue;
		}
		LogLosses(Entry.Key, Attack, Seconds);
		if (Running.Contains(Entry.Key))
		{
			continue;
		}
		Attack.bIsRunning = false;
		const ASupplyPoint* const Point = Director.GetMap().GetCrown(Attack.Target);
		LogEnd(Entry.Key, Attack, IsValid(Point) && Point->GetOwningPlayer() == FRTSMatchSlots::Soviet, Seconds);
	}
}

const UCoopParisCrownKeeper* FCoopParisAttackWatch::FindKeeper(const UWorld& World)
{
	if (M_Keeper.IsValid())
	{
		return M_Keeper.Get();
	}
	for (TActorIterator<ACoopParisEnemyController> It(&World); It; ++It)
	{
		M_Keeper = It->FindComponentByClass<UCoopParisCrownKeeper>();
	}
	return M_Keeper.Get();
}

void FCoopParisAttackWatch::LookAtGroup(const FCoopParisCaptureGroup& Group, const ASupplyPoint& Point, const double Seconds)
{
	FAttack* Attack = M_Attacks.Find(Group.Id);
	if (Attack == nullptr)
	{
		Attack = &M_Attacks.Add(Group.Id);
		Attack->Target = Group.Target;
		Attack->StartedAt = Seconds;
	}
	if (not Group.bIsGathering && not Attack->LeftGatheringAt.IsSet())
	{
		Attack->LeftGatheringAt = Seconds;
	}
	for (const TWeakObjectPtr<AActor>& Unit : Group.Units)
	{
		if (RTSFunctionLibrary::RTSIsValid(Unit.Get()))
		{
			LookAtUnit(Group.Id, *Attack, *Unit, Point, Seconds);
		}
	}
}

void FCoopParisAttackWatch::LookAtUnit(const int32 Id, FAttack& Attack, AActor& Actor, const ASupplyPoint& Point,
                                       const double Seconds)
{
	using namespace CoopParisAttackWatchPrivate;
	FUnit& Unit = Attack.Units.FindOrAdd(&Actor);
	Unit.Name = Actor.GetName();
	Unit.DistanceCm = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Actor), Point.GetActorLocation());
	Attack.NearestCm = FMath::Min(Attack.NearestCm, Unit.DistanceCm);
	if (Unit.DistanceCm > Point.GetSupplyPointSettings().CaptureRadius)
	{
		return;
	}
	Attack.LowestFlag = FMath::Min(Attack.LowestFlag, Point.GetCaptureProgress());
	if (Unit.InsideSince.IsSet())
	{
		return;
	}
	Unit.InsideSince = Seconds;
	if (not Attack.FirstInsideAt.IsSet())
	{
		Attack.FirstInsideAt = Seconds;
	}
	UE_LOG(LogCoopParisAttacks, Display, TEXT("RTS_PARIS_ATTACK t=%.0f %d on %s: %s enters the circle after=%.0f"), Seconds, Id,
	       CoopParis::Name(Attack.Target), *Unit.Name, Seconds - Attack.StartedAt);
}

void FCoopParisAttackWatch::LogLosses(const int32 Id, FAttack& Attack, const double Seconds)
{
	using namespace CoopParisAttackWatchPrivate;
	for (TPair<TWeakObjectPtr<AActor>, FUnit>& Entry : Attack.Units)
	{
		FUnit& Unit = Entry.Value;
		if (not Unit.bIsAlive || RTSFunctionLibrary::RTSIsValid(Entry.Key.Get()))
		{
			continue;
		}
		Unit.bIsAlive = false;
		UE_LOG(LogCoopParisAttacks, Display, TEXT("RTS_PARIS_ATTACK t=%.0f %d on %s: %s lost after=%.0f since_inside=%.0f from_flag=%.0fm"),
		       Seconds, Id, CoopParis::Name(Attack.Target), *Unit.Name, Seconds - Attack.StartedAt,
		       Unit.InsideSince.IsSet() ? Seconds - Unit.InsideSince.GetValue() : Never, Unit.DistanceCm / CmPerMetre);
	}
}

void FCoopParisAttackWatch::LogEnd(const int32 Id, const FAttack& Attack, const bool bIsTaken, const double Seconds)
{
	using namespace CoopParisAttackWatchPrivate;
	int32 Inside = 0;
	int32 Alive = 0;
	for (const TPair<TWeakObjectPtr<AActor>, FUnit>& Entry : Attack.Units)
	{
		Inside += Entry.Value.InsideSince.IsSet() ? 1 : 0;
		Alive += Entry.Value.bIsAlive ? 1 : 0;
	}
	UE_LOG(LogCoopParisAttacks, Display,
	       TEXT("RTS_PARIS_ATTACK t=%.0f %d on %s ended taken=%d seconds=%.0f came=%d inside=%d alive=%d left_gathering=%.0f "
		       "first_inside=%.0f nearest=%.0fm lowest_flag=%.2f"),
	       Seconds, Id, CoopParis::Name(Attack.Target), bIsTaken ? 1 : 0, Seconds - Attack.StartedAt, Attack.Units.Num(), Inside, Alive,
	       After(Attack.LeftGatheringAt, Attack.StartedAt), After(Attack.FirstInsideAt, Attack.StartedAt),
	       Attack.Units.IsEmpty() ? Never : Attack.NearestCm / CmPerMetre, Attack.LowestFlag);
}

#endif
