// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisBots.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/SlateWrapperTypes.h"
#include "CoopParisFireLine.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevour.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisStatus.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisHeart, Log, All);

namespace CoopParisBotsHeartPrivate
{
	// The cover of the mother nest ends 150 m from it.
	constexpr double GatherFromHeartCm = 16500.0;
	constexpr double GatherStandCm = 2500.0;
	constexpr double GatherReachCm = 6000.0;
	// This near a tank need not go back to the gathering place first.
	constexpr double NearHeartCm = 13000.0;
	// Tanks this near when a wave begins belong to it: they arrive less than a minute after the first.
	constexpr double JoinsWaveCm = 25000.0;
	constexpr float FitFrom = 0.5f;
	constexpr float MendsBelow = 0.35f;
	constexpr float MendsUntil = 0.8f;

	float GetHealth(const AActor& Unit)
	{
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetHealthPercentage() : 1.f;
	}

	double GetDistance(AActor& Unit, const FVector& Place)
	{
		return FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Place);
	}

	/** @return The point of the way from home that lies far enough from the mother nest and stays free of any growth. */
	FVector FindGatheringPlace(UWorld& World, const UPurpleDeathGrowthSubsystem& Growth, const FVector& Home, const FVector& Heart)
	{
		constexpr double StepCm = 1000.0;
		constexpr float FreeForSeconds = 60.f;
		const UNavigationPath* const Path = UNavigationSystemV1::FindPathToLocationSynchronously(&World, Home, Heart);
		const TArray<FVector> Points = IsValid(Path) && Path->PathPoints.Num() > 1 ? Path->PathPoints : TArray<FVector>({Home, Heart});
		FVector Place = Home;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const int32 Steps = FMath::CeilToInt(FVector::Dist2D(Points[Index - 1], Points[Index]) / StepCm);
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				const FVector Next = FMath::Lerp(Points[Index - 1], Points[Index], static_cast<double>(Step) / Steps);
				if (FVector::Dist2D(Next, Heart) < GatherFromHeartCm || Growth.IsCoveredSoon(Next, FreeForSeconds))
				{
					return Place;
				}
				Place = Next;
			}
		}
		return Place;
	}

	/** @return How far it is in a straight line until the cover ends. */
	double GetWayOutCm(const UPurpleDeathGrowthSubsystem& Growth, const FVector& From, const FVector& To)
	{
		constexpr double StepCm = 500.0;
		const double Length = FVector::Dist2D(From, To);
		double WayCm = 0.0;
		while (WayCm < Length && Growth.IsCovered(FMath::Lerp(From, To, WayCm / Length)))
		{
			WayCm += StepCm;
		}
		return WayCm;
	}
}

bool FCoopParisBots::GetGathersForHeart()
{
	static const bool bGathers = FParse::Param(FCommandLine::Get(), TEXT("ParisHeartStorm"));
	return bGathers;
}

void FCoopParisBots::StepHeartStorm(UWorld& World, const FVector& Home, const uint8 Player, TArray<FPlan>& Plans)
{
	using namespace CoopParisBotsHeartPrivate;
	const UPurpleDeathGrowthSubsystem* const Growth = World.GetSubsystem<UPurpleDeathGrowthSubsystem>();
	AActor* const Heart = GetGathersForHeart() ? FindOpenHeart(World) : nullptr;
	if (Heart == nullptr || not IsValid(Growth))
	{
		M_HeartStorm.Stop();
		return;
	}
	FSide& Side = M_Sides[Player - 1];
	const FVector Place = Heart->GetActorLocation();
	// The growth spreads: once it has reached the place, the next one lies farther out.
	if (not Side.HeartGathering.IsSet() || (not M_HeartStorm.GetIsAttacking() && Growth->IsCoveredSoon(*Side.HeartGathering, 0.f)))
	{
		Side.HeartGathering = FindGatheringPlace(World, *Growth, Home, Place);
	}
	if (Player == FRTSMatchSlots::Host)
	{
		Side.HeartCount = CountHeart(Side, Place, Plans);
		StepHeartWave(Place);
	}
	if (Side.HeartWave != M_HeartStorm.GetWave())
	{
		Side.HeartWave = M_HeartStorm.GetWave();
		ChooseHeartWave(World, *Heart, Player, Plans);
	}
	Side.HeartCount = CountHeart(Side, Place, Plans);
	for (FPlan& Plan : Plans)
	{
		Plan.Goal = Plan.Goal.bIsHeart ? GetHeartGoal(Side, Home, Plan) : Plan.Goal;
	}
}

AActor* FCoopParisBots::FindOpenHeart(const UWorld& World) const
{
	if (not M_Director.IsValid() || not M_Director->GetStatus()->GetSnapshot().bIsHeartExposed)
	{
		return nullptr;
	}
	for (TActorIterator<APurpleDeathTarget> It(&World); It; ++It)
	{
		if (It->GetTargetKind() == EPurpleDeathTargetKind::Heart && It->GetHealthShare() > 0.f)
		{
			return *It;
		}
	}
	return nullptr;
}

void FCoopParisBots::StepHeartWave(const FVector& Heart)
{
	const FCoopParisHeartCount Count = M_Sides[0].HeartCount + M_Sides[1].HeartCount;
	if (not M_HeartStorm.Step(Count, M_Seconds))
	{
		return;
	}
	UE_LOG(LogCoopParisHeart, Display, TEXT("RTS_PARIS_HEART t=%.0f %s wave=%d ready=%d/%d fighting=%d heart=(%.0f,%.0f)"), M_Seconds,
	       M_HeartStorm.GetIsAttacking() ? TEXT("attack") : TEXT("gather"), M_HeartStorm.GetWave(), M_Sides[0].HeartCount.Ready,
	       M_Sides[1].HeartCount.Ready, Count.Fighting, Heart.X, Heart.Y);
}

FCoopParisHeartCount FCoopParisBots::CountHeart(const FSide& Side, const FVector& Heart, const TArray<FPlan>& Plans) const
{
	using namespace CoopParisBotsHeartPrivate;
	FCoopParisHeartCount Count;
	for (const FPlan& Plan : Plans)
	{
		if (not Plan.Goal.bIsHeart || not Plan.Unit->IsA<ATankMaster>())
		{
			continue;
		}
		const float Health = GetHealth(*Plan.Unit);
		Plan.Job->bIsMending = Health < (Plan.Job->bIsMending ? MendsUntil : MendsBelow);
		const bool bIsThere = GetDistance(*Plan.Unit, *Side.HeartGathering) < GatherReachCm || GetDistance(*Plan.Unit, Heart) < NearHeartCm;
		const bool bIsFit = not Plan.Job->bIsMending && not Plan.Job->bIsLeaving && Health >= FitFrom;
		Count.Ready += bIsFit && bIsThere ? 1 : 0;
		Count.Fighting += GetIsInHeartWave(*Plan.Job) && not Plan.Job->bIsMending ? 1 : 0;
	}
	return Count;
}

bool FCoopParisBots::GetIsInHeartWave(const FSoldierJob& Job) const
{
	return M_HeartStorm.GetIsAttacking() && Job.HeartWave == M_HeartStorm.GetWave();
}

void FCoopParisBots::ChooseHeartWave(const UWorld& World, const AActor& Heart, const uint8 Player, const TArray<FPlan>& Plans)
{
	using namespace CoopParisBotsHeartPrivate;
	const FSide& Side = M_Sides[Player - 1];
	TArray<FSoldierJob*> Tanks;
	for (const FPlan& Plan : Plans)
	{
		const bool bIsTank = Plan.Unit->IsA<ATankMaster>();
		const bool bIsFit = not bIsTank || (not Plan.Job->bIsMending && GetHealth(*Plan.Unit) >= FitFrom);
		const bool bIsNear = GetDistance(*Plan.Unit, Heart.GetActorLocation()) < JoinsWaveCm
			|| GetDistance(*Plan.Unit, *Side.HeartGathering) < GatherReachCm;
		if (not Plan.Goal.bIsHeart || not bIsFit || not bIsNear)
		{
			continue;
		}
		Plan.Job->HeartWave = Side.HeartWave;
		Plan.Job->bHasOpenedFire = false;
		Plan.Job->FirePlace.Reset();
		if (bIsTank)
		{
			Tanks.Add(Plan.Job);
		}
	}
	const TArray<FVector> Places = FindHeartFirePlaces(World, Heart, Player, Tanks.Num());
	for (int32 Index = 0; Index < FMath::Min(Tanks.Num(), Places.Num()); ++Index)
	{
		Tanks[Index]->FirePlace = Places[Index];
	}
	UE_LOG(LogCoopParisHeart, Display, TEXT("RTS_PARIS_HEART t=%.0f %s wave=%d tanks=%d places_with_clear_line=%d gathering=(%.0f,%.0f)"),
	       M_Seconds, Player == FRTSMatchSlots::Host ? TEXT("south") : TEXT("north"), Side.HeartWave, Tanks.Num(), Places.Num(),
	       Side.HeartGathering->X, Side.HeartGathering->Y);
}

TArray<FVector> FCoopParisBots::FindHeartFirePlaces(const UWorld& World, const AActor& Heart, const uint8 Player, const int32 Count) const
{
	// Two tanks side by side, with room to turn.
	constexpr double ApartCm = 900.0;
	const FSide& Other = M_Sides[Player == FRTSMatchSlots::Host ? 1 : 0];
	TArray<FVector> Taken;
	for (const TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : Other.Units)
	{
		if (Entry.Key.IsValid() && Entry.Value.FirePlace.IsSet() && GetIsInHeartWave(Entry.Value))
		{
			Taken.Add(*Entry.Value.FirePlace);
		}
	}
	TArray<FVector> Places = CoopParisFireLine::FindPlaces(World, Heart, *M_Sides[Player - 1].HeartGathering, Player, Count + Taken.Num());
	Places.RemoveAll([&Taken](const FVector& Place)
	{
		return Taken.ContainsByPredicate([&Place](const FVector& Used) { return FVector::Dist2D(Used, Place) < ApartCm; });
	});
	return Places;
}

FCoopParisBots::FGoal FCoopParisBots::GetHeartGoal(const FSide& Side, const FVector& Home, const FPlan& Plan) const
{
	using namespace CoopParisBotsHeartPrivate;
	if (GetIsInHeartWave(*Plan.Job) && not Plan.Job->bIsMending)
	{
		return GetFireGoal(Plan);
	}
	FGoal Goal;
	Goal.Name = Plan.Job->bIsMending ? TEXT("Mend") : TEXT("Gather");
	Goal.Place = Plan.Job->bIsMending ? Home : *Side.HeartGathering;
	Goal.StandCm = GatherStandCm;
	return Goal;
}

bool FCoopParisBots::GetIsLeavingHeart(const UWorld& World, AActor& Unit, FSoldierJob& Job, const uint8 Player) const
{
	using namespace CoopParisBotsHeartPrivate;
	constexpr double OutsideExtentCm = 1500.0;
	constexpr float ClearForSeconds = 10.f;
	// The clock runs back outside; a tank with an old clock would be back out after a few shots.
	constexpr float RestedShare = 0.1f;
	const UPurpleDeathGrowthSubsystem* const Growth = World.GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const FVector Outside = *M_Sides[Player - 1].HeartGathering;
	const FVector Place = SkirmishUnitOrders::GetUnitLocation(Unit);
	const float Share = FPurpleDeathDevour::GetClockShare(Unit);
	const bool bIsInside = Growth->IsCoveredSoon(Place, ClearForSeconds);
	if (Job.bIsLeaving && not bIsInside && Share < RestedShare)
	{
		Job.bIsLeaving = false;
		Job.bHasOpenedFire = false;
		// Counts as a new goal, so it gets an order at once.
		Job.Goal.Reset();
		return false;
	}
	const double WayOutCm = GetWayOutCm(*Growth, Place, Outside);
	const ICommands* const Commands = Cast<ICommands>(&Unit);
	const bool bHasStopped = Commands != nullptr && const_cast<ICommands*>(Commands)->GetIsUnitIdle();
	const bool bNeedsOrder = Job.bIsLeaving ? bIsInside && bHasStopped : FCoopParisHeartStorm::GetMustLeave(Share, WayOutCm);
	if (bNeedsOrder)
	{
		Job.bIsLeaving = SkirmishUnitOrders::IssueMove(Unit, Outside, OutsideExtentCm) == ESkirmishOrderResult::Issued || Job.bIsLeaving;
		UE_LOG(LogCoopParisHeart, Display, TEXT("RTS_PARIS_HEART t=%.0f leaves %s share=%.2f way_out_m=%.0f"), M_Seconds, *Unit.GetName(),
		       Share, WayOutCm / 100.0);
	}
	return Job.bIsLeaving;
}
#endif
