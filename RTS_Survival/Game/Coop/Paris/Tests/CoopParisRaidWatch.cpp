// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisRaidWatch.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyController.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisRaids.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisRaidWatch, Log, All);

namespace CoopParisRaidWatchPrivate
{
	constexpr double LookSeconds = 1.0;
	// A unit that moves less than this has not gone on.
	constexpr double StandCm = 300.0;
	constexpr double CmPerMetre = 100.0;
	constexpr double Never = -1.0;
}

void FCoopParisRaidWatch::Step(const UWorld& World, const double Seconds)
{
	using namespace CoopParisRaidWatchPrivate;
	if (Seconds < M_NextLook)
	{
		return;
	}
	M_NextLook = Seconds + LookSeconds;
	if (not M_Controller.IsValid())
	{
		TActorIterator<ACoopParisEnemyController> It(&World);
		M_Controller = It ? *It : nullptr;
	}
	if (not M_Controller.IsValid())
	{
		return;
	}
	TSet<TWeakObjectPtr<AActor>> Out;
	for (int32 Bank = 0; Bank < FCoopParisRaids::Banks; ++Bank)
	{
		for (const TWeakObjectPtr<AActor>& Unit : M_Controller->GetRaids().GetRaiders(Bank))
		{
			if (RTSFunctionLibrary::RTSIsValid(Unit.Get()))
			{
				Out.Add(Unit);
				LookAt(*Unit, Bank, M_Controller->GetRaids().GetTarget(Bank), Seconds);
			}
		}
	}
	for (auto It = M_Raiders.CreateIterator(); It; ++It)
	{
		if (not Out.Contains(It.Key()))
		{
			LogEnd(It.Value(), RTSFunctionLibrary::RTSIsValid(It.Key().Get()), Seconds);
			It.RemoveCurrent();
		}
	}
}

void FCoopParisRaidWatch::LookAt(AActor& Unit, const int32 Bank, const FVector& Target, const double Seconds)
{
	using namespace CoopParisRaidWatchPrivate;
	const FVector Place = SkirmishUnitOrders::GetUnitLocation(Unit);
	FRaider* Raider = M_Raiders.Find(&Unit);
	if (Raider == nullptr)
	{
		Raider = &M_Raiders.Add(&Unit);
		Raider->Name = Unit.GetName();
		Raider->Bank = Bank;
		Raider->StartedAt = Seconds;
		Raider->Place = Place;
		Raider->StandsSince = Seconds;
	}
	const double DistanceCm = FVector::Dist2D(Place, Target);
	Raider->NearestCm = FMath::Min(Raider->NearestCm, DistanceCm);
	if (Raider->ArrivedAt.IsSet())
	{
		return;
	}
	if (DistanceCm <= FCoopParisRaids::ArrivedCm)
	{
		Raider->ArrivedAt = Seconds;
		return;
	}
	if (FVector::Dist2D(Place, Raider->Place) > StandCm)
	{
		Raider->Place = Place;
		Raider->StandsSince = Seconds;
		return;
	}
	if (Seconds - Raider->StandsSince > Raider->LongestStand)
	{
		Raider->LongestStand = Seconds - Raider->StandsSince;
		Raider->LongestStandAt = Place;
	}
}

void FCoopParisRaidWatch::LogEnd(const FRaider& Raider, const bool bIsAlive, const double Seconds)
{
	using namespace CoopParisRaidWatchPrivate;
	UE_LOG(LogCoopParisRaidWatch, Display,
	       TEXT("RTS_PARIS_RAID t=%.0f %s %s end=%s seconds=%.0f arrived=%.0f nearest=%.0fm longest_stand=%.0f at=(%.0f,%.0f)"), Seconds,
	       Raider.Bank == 0 ? TEXT("south") : TEXT("north"), *Raider.Name, bIsAlive ? TEXT("released") : TEXT("lost"),
	       Seconds - Raider.StartedAt, Raider.ArrivedAt.IsSet() ? Raider.ArrivedAt.GetValue() - Raider.StartedAt : Never,
	       Raider.NearestCm / CmPerMetre, Raider.LongestStand, Raider.LongestStandAt.X, Raider.LongestStandAt.Y);
}

#endif
