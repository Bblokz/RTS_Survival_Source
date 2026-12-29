// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisBots.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/SlateWrapperTypes.h"
#include "CoopParisFireLine.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisStorm, Log, All);

namespace CoopParisBotsStormPrivate
{
	// Units wait in a fan this far from their headquarters, and count as being there up to the second distance.
	constexpr double HomeStandCm = 3500.0;
	constexpr double HomeReachCm = 7000.0;
	constexpr double NestReachCm = 10000.0;
	constexpr double AssemblyStandCm = 1500.0;
	constexpr double AssemblyReachCm = 4000.0;
	// Before the nest on the way from home: outside its cover and the reach of its spines.
	constexpr double AssemblyBeforeNestCm = 9000.0;
	// Within this distance of the target a tank with a clear line stays where it is.
	constexpr double FireReachCm = 5000.0;
	constexpr double FirePlaceReachCm = 600.0;
	constexpr double StoppedReachCm = 1500.0;
	constexpr float FitFrom = 0.7f;
	constexpr float MendsBelow = 0.35f;
	constexpr float MendsUntil = 0.8f;

	float GetHealth(const AActor& Unit)
	{
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetHealthPercentage() : 1.f;
	}

	bool GetIsWithin(AActor& Unit, const FVector& Place, const double ReachCm)
	{
		return FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Place) < ReachCm;
	}

	/** @return The place on the way from home that lies the wanted distance before the nest. */
	FVector FindAssembly(UWorld& World, const FVector& Home, const FVector& Nest)
	{
		const FVector Beside = Nest + (Home - Nest).GetSafeNormal2D() * AssemblyBeforeNestCm;
		const UNavigationPath* const Path = UNavigationSystemV1::FindPathToLocationSynchronously(&World, Home, Nest);
		if (not IsValid(Path) || Path->PathPoints.Num() < 2)
		{
			return Beside;
		}
		double Left = AssemblyBeforeNestCm;
		for (int32 Index = Path->PathPoints.Num() - 1; Index > 0; --Index)
		{
			const FVector From = Path->PathPoints[Index];
			const FVector To = Path->PathPoints[Index - 1];
			const double Length = FVector::Dist2D(From, To);
			if (Length >= Left)
			{
				return FMath::Lerp(From, To, Left / FMath::Max(Length, 1.0));
			}
			Left -= Length;
		}
		return Home;
	}
}

void FCoopParisBots::StepStorm(UWorld& World, const FVector& Home, const uint8 Player, TArray<FPlan>& Plans)
{
	using namespace CoopParisBotsStormPrivate;
	FCoopParisNestStorm& Storm = M_Sides[Player - 1].Storm;
	const FPlan* const First = Plans.FindByPredicate([](const FPlan& Plan) { return Plan.Goal.Nest.IsSet(); });
	const FString Nest = First ? First->Goal.Nest->ToCompactString() : FString();
	if (Nest != Storm.GetNest())
	{
		const FVector Place = First ? *First->Goal.Nest : Home;
		Storm.Reset(Nest, Place, First ? FindAssembly(World, Home, Place) : Home, M_Seconds);
		for (TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
		{
			Entry.Value.bIsInStorm = false;
			Entry.Value.bIsMending = false;
		}
	}
	if (not Storm.GetIsOn())
	{
		return;
	}
	for (const FPlan& Plan : Plans)
	{
		const float Health = GetHealth(*Plan.Unit);
		Plan.Job->bIsMending = Plan.Unit->IsA<ATankMaster>() && Health < (Plan.Job->bIsMending ? MendsUntil : MendsBelow);
	}
	const ECoopParisStormStage Before = Storm.GetStage();
	const FCoopParisStormCount Count = CountStorm(Storm, Home, Plans);
	if (Storm.Step(Count, M_Seconds))
	{
		ChooseStormUnits(Storm, Before, Home, Plans);
		UE_LOG(LogCoopParisStorm, Display, TEXT("RTS_PARIS_STORM t=%.0f %s %s nest=(%.0f,%.0f) assembly=(%.0f,%.0f) fit_anywhere=%d "
			       "fit_nest=%d alive=%d fit=%d assembled=%d fighting=%d"), M_Seconds,
		       Player == FRTSMatchSlots::Host ? TEXT("south") : TEXT("north"), FCoopParisNestStorm::GetName(Storm.GetStage()),
		       Storm.GetPlace().X, Storm.GetPlace().Y, Storm.GetAssembly().X, Storm.GetAssembly().Y, Count.FitAnywhere,
		       Count.FitAtNest, Count.Alive, Count.Fit, Count.Assembled, Count.Fighting);
	}
	ChooseFirePlaces(World, Storm, Player, Plans);
	for (FPlan& Plan : Plans)
	{
		Plan.Goal = Plan.Goal.Nest.IsSet() ? GetStormGoal(Storm, Home, Plan) : Plan.Goal;
	}
}

FCoopParisStormCount FCoopParisBots::CountStorm(const FCoopParisNestStorm& Storm, const FVector& Home, const TArray<FPlan>& Plans)
{
	using namespace CoopParisBotsStormPrivate;
	FCoopParisStormCount Count;
	for (const FPlan& Plan : Plans)
	{
		if (not Plan.Goal.Nest.IsSet() || not Plan.Unit->IsA<ATankMaster>())
		{
			continue;
		}
		const bool bIsFit = not Plan.Job->bIsMending && GetHealth(*Plan.Unit) >= FitFrom;
		const bool bIsReady = not Plan.Job->bIsMending && not Plan.Job->bIsLeaving;
		const bool bIsNearNest = GetIsWithin(*Plan.Unit, Storm.GetPlace(), NestReachCm);
		Count.FitAnywhere += bIsFit && bIsReady ? 1 : 0;
		Count.FitAtNest += bIsFit && bIsReady && bIsNearNest ? 1 : 0;
		if (not Plan.Job->bIsInStorm)
		{
			continue;
		}
		++Count.Alive;
		Count.Fit += bIsFit ? 1 : 0;
		Count.Assembled += bIsReady && GetIsWithin(*Plan.Unit, Storm.GetAssembly(), AssemblyReachCm) ? 1 : 0;
		Count.Fighting += bIsReady ? 1 : 0;
	}
	return Count;
}

void FCoopParisBots::ChooseStormUnits(const FCoopParisNestStorm& Storm, const ECoopParisStormStage Before, const FVector& Home,
                                      const TArray<FPlan>& Plans)
{
	using namespace CoopParisBotsStormPrivate;
	const bool bIsMarch = Storm.GetStage() == ECoopParisStormStage::March;
	for (const FPlan& Plan : Plans)
	{
		if (not Plan.Goal.Nest.IsSet() || Storm.GetStage() == ECoopParisStormStage::Muster)
		{
			Plan.Job->bIsInStorm = false;
			continue;
		}
		const bool bIsTank = Plan.Unit->IsA<ATankMaster>();
		const bool bIsFit = not bIsTank || (not Plan.Job->bIsMending && GetHealth(*Plan.Unit) >= FitFrom);
		// Only a group that sets out from home, or stands before a new nest, is put together afresh.
		Plan.Job->bIsInStorm = Before == ECoopParisStormStage::Muster
			? bIsFit && (bIsMarch || GetIsWithin(*Plan.Unit, Storm.GetPlace(), NestReachCm))
			: Plan.Job->bIsInStorm && (bIsFit || not bIsMarch);
	}
}

FCoopParisBots::FGoal FCoopParisBots::GetStormGoal(const FCoopParisNestStorm& Storm, const FVector& Home, const FPlan& Plan)
{
	using namespace CoopParisBotsStormPrivate;
	const bool bBelongs = Plan.Job->bIsInStorm && not Plan.Job->bIsMending;
	if (bBelongs && Storm.GetStage() == ECoopParisStormStage::Fight)
	{
		return GetFireGoal(Plan);
	}
	FGoal Goal;
	const bool bIsMarch = bBelongs && Storm.GetStage() == ECoopParisStormStage::March;
	Goal.Name = bIsMarch ? TEXT("Assembly") : TEXT("Muster");
	Goal.Place = bIsMarch ? Storm.GetAssembly() : Home;
	Goal.StandCm = bIsMarch ? AssemblyStandCm : HomeStandCm;
	return Goal;
}

void FCoopParisBots::ChooseFirePlaces(const UWorld& World, const FCoopParisNestStorm& Storm, const uint8 Player,
                                      const TArray<FPlan>& Plans) const
{
	using namespace CoopParisBotsStormPrivate;
	TArray<const FPlan*> Tanks;
	bool bIsNewTarget = false;
	for (const FPlan& Plan : Plans)
	{
		const bool bFires = Storm.GetStage() == ECoopParisStormStage::Fight && Plan.Goal.Nest.IsSet() && Plan.Goal.Target.IsValid()
			&& Plan.Job->bIsInStorm && not Plan.Job->bIsMending && Plan.Unit->IsA<ATankMaster>();
		if (not bFires)
		{
			Plan.Job->FirePlace.Reset();
			Plan.Job->FireTarget = nullptr;
			continue;
		}
		Tanks.Add(&Plan);
		bIsNewTarget |= Plan.Job->FireTarget != Plan.Goal.Target;
	}
	if (Tanks.IsEmpty() || not bIsNewTarget)
	{
		return;
	}
	const AActor& Target = *Tanks[0]->Goal.Target;
	const TArray<FVector> Places = CoopParisFireLine::FindPlaces(World, Target, Storm.GetAssembly(), Player, Tanks.Num());
	int32 Ready = 0;
	for (int32 Index = 0; Index < Tanks.Num(); ++Index)
	{
		FSoldierJob& Job = *Tanks[Index]->Job;
		Job.FireTarget = Tanks[Index]->Goal.Target;
		// From where it stands it may hit the next root as well.
		Job.bHasOpenedFire = GetIsWithin(*Tanks[Index]->Unit, Target.GetActorLocation(), FireReachCm)
			&& CoopParisFireLine::GetIsClear(World, SkirmishUnitOrders::GetUnitLocation(*Tanks[Index]->Unit), Target, Player);
		Job.FirePlace = Places.IsValidIndex(Index) ? TOptional<FVector>(Places[Index]) : TOptional<FVector>();
		Ready += Job.bHasOpenedFire ? 1 : 0;
	}
	UE_LOG(LogCoopParisStorm, Display, TEXT("RTS_PARIS_STORM t=%.0f %s target=%s tanks=%d can_fire_now=%d places_with_clear_line=%d"), M_Seconds,
	       Player == FRTSMatchSlots::Host ? TEXT("south") : TEXT("north"), *Target.GetName(), Tanks.Num(), Ready, Places.Num());
}

FCoopParisBots::FGoal FCoopParisBots::GetFireGoal(const FPlan& Plan)
{
	using namespace CoopParisBotsStormPrivate;
	FSoldierJob& Job = *Plan.Job;
	// Another tank may stand on the place: one that has stopped close by has arrived too.
	ICommands* const Commands = Cast<ICommands>(Plan.Unit);
	const bool bHasStopped = Commands != nullptr && Commands->GetIsUnitIdle();
	const double ReachCm = bHasStopped ? StoppedReachCm : FirePlaceReachCm;
	Job.bHasOpenedFire |= Job.FirePlace.IsSet() && GetIsWithin(*Plan.Unit, *Job.FirePlace, ReachCm);
	if (Job.bHasOpenedFire || not Job.FirePlace.IsSet())
	{
		return Plan.Goal;
	}
	FGoal Goal;
	Goal.Name = TEXT("Fire_") + Plan.Goal.Name;
	Goal.Place = *Job.FirePlace;
	Goal.StandCm = 0.0;
	Goal.bIsPlainMove = true;
	return Goal;
}

void FCoopParisBots::CommandMechanic(AActor& Squad, FSoldierJob& Job, const FVector& Home, const uint8 Player)
{
	using namespace CoopParisBotsStormPrivate;
	constexpr bool bReplacesOrders = true;
	// Scratches are not worth the walk.
	constexpr float WorthRepair = 0.95f;
	ICommands* const Commands = Cast<ICommands>(&Squad);
	if (Commands == nullptr || not SkirmishUnitOrders::GetIsFreeForOrders(Squad))
	{
		return;
	}
	AActor* Worst = nullptr;
	for (const TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
	{
		AActor* const Unit = Entry.Key.Get();
		const bool bCounts = RTSFunctionLibrary::RTSIsValid(Unit) && Unit->IsA<ATankMaster>()
			&& GetHealth(*Unit) < WorthRepair && GetIsWithin(*Unit, Home, HomeReachCm);
		Worst = bCounts && (Worst == nullptr || GetHealth(*Unit) < GetHealth(*Worst)) ? Unit : Worst;
	}
	Job.Goal = Worst != nullptr ? TEXT("Repair_") + Worst->GetName() : FString(TEXT("Home"));
	Job.Place = Home;
	if (Worst != nullptr)
	{
		Job.Answer = static_cast<int32>(Commands->RepairActor(Worst, bReplacesOrders));
	}
	else if (not GetIsWithin(Squad, Home, HomeReachCm))
	{
		constexpr double HomeExtentCm = 1500.0;
		(void)SkirmishUnitOrders::IssueMove(Squad, Home, HomeExtentCm);
	}
}

bool FCoopParisBots::GetNeedsMechanic(const uint8 Player) const
{
	for (const TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
	{
		if (Entry.Value.Job == EJob::Mechanic && RTSFunctionLibrary::RTSIsValid(Entry.Key.Get()))
		{
			return false;
		}
	}
	return true;
}

bool FCoopParisBots::GetNeedsTanks(const uint8 Player) const
{
	// Some fall on the way, so a player builds more than the fewest.
	constexpr int32 WantedTanks = FCoopParisNestStorm::FewestTanks + 2;
	int32 Tanks = 0;
	for (const TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
	{
		AActor* const Unit = Entry.Key.Get();
		Tanks += RTSFunctionLibrary::RTSIsValid(Unit) && Unit->IsA<ATankMaster>() ? 1 : 0;
	}
	return (M_Sides[Player - 1].Storm.GetIsOn() || M_HeartStorm.GetIsOn()) && Tanks < WantedTanks;
}
#endif
