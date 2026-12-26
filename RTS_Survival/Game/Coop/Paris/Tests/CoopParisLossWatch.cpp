// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisLossWatch.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/SlateWrapperTypes.h"
#include "Engine/Engine.h"
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisLosses, Log, All);

namespace CoopParisLossWatchPrivate
{
	// Fights for a crown reach about this far; a base is as large as the contact distance.
	constexpr double CrownCm = 6500.0;
	constexpr double BaseCm = 9000.0;
	constexpr double StartSeconds = 10.0;
	constexpr double MovedCm = 200.0;
	constexpr double GoalCm = 1000.0;

	const TCHAR* GetSide(const int32 Player)
	{
		switch (Player)
		{
		case FRTSMatchSlots::Host: return TEXT("south");
		case FRTSMatchSlots::Guest: return TEXT("north");
		case FRTSMatchSlots::Soviet: return TEXT("soviets");
		default: return TEXT("nobody");
		}
	}

	FString GetPlace(const FCoopParisMap& Map, const FVector& Location)
	{
		for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
		{
			const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
			if (FVector::Dist2D(Location, Map.GetCrownLocation(Crown)) < CrownCm)
			{
				return CoopParis::Name(Crown);
			}
		}
		for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
		{
			if (FVector::Dist2D(Location, Map.Starts[Player - 1].GetLocation()) < BaseCm)
			{
				return FString(GetSide(Player)) + TEXT("_base");
			}
		}
		return TEXT("on_the_way");
	}

	void Log(const double Seconds, const TCHAR* Kind, TMap<FString, int32> Counts)
	{
		Counts.ValueSort([](const int32 One, const int32 Other) { return One > Other; });
		FString Line;
		for (const TPair<FString, int32>& Entry : Counts)
		{
			Line += FString::Printf(TEXT(" [%s %d]"), *Entry.Key, Entry.Value);
		}
		UE_LOG(LogCoopParisLosses, Display, TEXT("RTS_PARIS_SUM t=%.0f lost_%s%s"), Seconds, Kind, *Line);
	}
}

void FCoopParisLossWatch::RecordDeath(const FCoopParisMap& Map, const FMapTestDamageReport& Report)
{
	using namespace CoopParisLossWatchPrivate;
	const AActor* const Victim = Report.Victim.Get();
	if (not Report.bKilled || not IsValid(Victim))
	{
		return;
	}
	const bool bIsSoldier = Victim->IsA<ASquadUnit>();
	if (not bIsSoldier && (not Victim->IsA<ATankMaster>() || Victim->IsA<ANomadicVehicle>()))
	{
		return;
	}
	const FString Who = FString(GetSide(Report.VictimOwner)) + (bIsSoldier ? TEXT(" soldiers ") : TEXT(" vehicles "));
	++M_ByPlace.FindOrAdd(Who + GetPlace(Map, Victim->GetActorLocation()));
	const AActor* const Killer = Report.AttackingActor.Get();
	const FString Weapon = IsValid(Killer) ? Killer->GetClass()->GetName() : TEXT("unnamed");
	++M_ByKiller.FindOrAdd(Who + TEXT("by ") + GetSide(Report.AttackingPlayer) + TEXT(" ") + Weapon);
}

void FCoopParisLossWatch::RecordOrder(AActor& Unit, const FVector& Goal, const double Seconds)
{
	const FVector From = SkirmishUnitOrders::GetUnitLocation(Unit);
	M_Ordered.Add(&Unit);
	if (FVector::Dist2D(From, Goal) < CoopParisLossWatchPrivate::GoalCm)
	{
		M_Open.Remove(&Unit);
		return;
	}
	const FOrder* const Open = M_Open.Find(&Unit);
	// A repeated order to a unit that still stands must not start the clock again.
	const bool bIsRepeated = Open != nullptr && Open->Goal.Equals(Goal, CoopParisLossWatchPrivate::GoalCm);
	if (not bIsRepeated)
	{
		M_Open.Add(&Unit, {From, Goal, Seconds});
	}
}

void FCoopParisLossWatch::WatchOrders(const double Seconds)
{
	using namespace CoopParisLossWatchPrivate;
	for (auto It = M_Open.CreateIterator(); It; ++It)
	{
		AActor* const Unit = It.Key().Get();
		const FOrder& Order = It.Value();
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			It.RemoveCurrent();
			continue;
		}
		const FVector Now = SkirmishUnitOrders::GetUnitLocation(*Unit);
		if (FVector::Dist2D(Now, Order.From) > MovedCm)
		{
			It.RemoveCurrent();
			continue;
		}
		if (Seconds - Order.GivenAt < StartSeconds)
		{
			continue;
		}
		++M_NotStarted;
		UE_LOG(LogCoopParisLosses, Display, TEXT("RTS_PARIS_STUCK t=%.0f %s waits=%.0f at=(%.0f,%.0f) goal=(%.0f,%.0f) near_goal=%d near_unit=%d %s"),
		       Seconds, *Unit->GetName(), Seconds - Order.GivenAt, Now.X, Now.Y, Order.Goal.X, Order.Goal.Y,
		       CountNear(Order.Goal), CountNear(Now), SkirmishUnitOrders::GetIsFreeForOrders(*Unit) ? TEXT("free") : TEXT("busy"));
		It.RemoveCurrent();
	}
}

int32 FCoopParisLossWatch::CountNear(const FVector& Place) const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AActor>& Entry : M_Ordered)
	{
		AActor* const Unit = Entry.Get();
		const bool bIsNear = RTSFunctionLibrary::RTSIsValid(Unit)
			&& FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Place) < CoopParisLossWatchPrivate::GoalCm;
		Count += bIsNear ? 1 : 0;
	}
	return Count;
}

void FCoopParisLossWatch::Report(const double Seconds) const
{
	CoopParisLossWatchPrivate::Log(Seconds, TEXT("by_place"), M_ByPlace);
	CoopParisLossWatchPrivate::Log(Seconds, TEXT("by_killer"), M_ByKiller);
	UE_LOG(LogCoopParisLosses, Display, TEXT("RTS_PARIS_SUM t=%.0f orders_not_started=%d"), Seconds, M_NotStarted);
}

#endif
