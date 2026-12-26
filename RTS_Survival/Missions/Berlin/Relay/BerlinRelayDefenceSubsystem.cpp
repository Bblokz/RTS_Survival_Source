// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BerlinRelayDefenceSubsystem.h"

#include "W_BerlinRelayProgress.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingTruckSubsystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace BerlinRelayDefence
{
	const FName FlagTag(TEXT("BerlinRelayFlag"));
	constexpr float SweepSeconds = 1.f;
	// A new way costs several path searches; units close together share one, so a wave still turns round at once.
	constexpr double SharedRouteCm = 2500.;
	constexpr double ArrivedInfantryCm = 1400.;
	constexpr double ArrivedVehicleCm = 3200.;
	// Infantry farther than this from the bunker retreats to it instead of fighting its way there.
	constexpr double FarInfantryCm = 8000.;
	// Enemies this close to a player HQ are attacking it, whatever group they belong to.
	constexpr double AtHQCm = 9000.;
	constexpr double LegReachedCm = 1200.;
	// Farther from its goal than it already was: another system called the unit away.
	constexpr double CalledAwayCm = 2500.;
	constexpr double RetrySeconds = 6.;
	constexpr double ProjectionCm = 900.;
	constexpr double WideProjectionCm = 2500.;
	// Above the roof guns; the flag stands on the northern roof edge.
	const FVector TextOffset(-150., -450., 900.);
}

UBerlinRelayDefenceSubsystem* UBerlinRelayDefenceSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* const World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	return IsValid(World) ? World->GetSubsystem<UBerlinRelayDefenceSubsystem>() : nullptr;
}

void UBerlinRelayDefenceSubsystem::StartRelayDefence(const UObject* WorldContextObject, const FVector& BunkerLocation)
{
	if (auto* const Defence = Get(WorldContextObject))
	{
		Defence->Start(BunkerLocation);
	}
}

void UBerlinRelayDefenceSubsystem::StopRelayDefence(const UObject* WorldContextObject)
{
	if (auto* const Defence = Get(WorldContextObject))
	{
		Defence->Stop();
	}
	HideRelayProgress(WorldContextObject);
}

bool UBerlinRelayDefenceSubsystem::GetIsDefending(const AActor* Unit)
{
	const auto* const Defence = Get(Unit);
	return Defence && Defence->bM_IsRunning && Defence->M_DefendingUnits.Contains(const_cast<AActor*>(Unit));
}

void UBerlinRelayDefenceSubsystem::Deinitialize()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SweepTimer);
	}
	Super::Deinitialize();
}

// ------------------------------------------------------------------
// Defence
// ------------------------------------------------------------------

void UBerlinRelayDefenceSubsystem::Start(const FVector& BunkerLocation)
{
	const UWorld* const World = GetWorld();
	if (bM_IsRunning || not IsValid(World) || World->GetNetMode() == NM_Client)
	{
		return;
	}
	bM_IsRunning = true;
	M_Bunker = BunkerLocation;
	UE_LOG(LogTemp, Display, TEXT("BERLIN_RELAY defence starts at %s"), *M_Bunker.ToCompactString());
	World->GetTimerManager().SetTimer(M_SweepTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		Sweep();
	}), BerlinRelayDefence::SweepSeconds, true, 0.f);
}

void UBerlinRelayDefenceSubsystem::Stop()
{
	if (not bM_IsRunning)
	{
		return;
	}
	bM_IsRunning = false;
	GetWorld()->GetTimerManager().ClearTimer(M_SweepTimer);
	TArray<AActor*> Living;
	for (const FBerlinRelayDefender& Defender : M_Defenders)
	{
		if (UEnemyFallbackSubsystem::GetIsUnitActorAlive(Defender.Unit.Get()))
		{
			Living.Add(Defender.Unit.Get());
		}
	}
	M_Defenders.Reset();
	M_DefendingUnits.Reset();
	M_SharedLegs.Reset();
	UE_LOG(LogTemp, Display, TEXT("BERLIN_RELAY defence ends, %d units return to the enemy AI"), Living.Num());
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		FCoopEnemyPolicy::Active->ReleaseDefenders(Living);
		return;
	}
	const AEnemyController* const Controller = FindEnemyController();
	auto* const Pool = IsValid(Controller) ? Controller->GetEnemyDirectControlComponent() : nullptr;
	if (IsValid(Pool))
	{
		Pool->RegisterDirectControlUnits(Living);
	}
}

AEnemyController* UBerlinRelayDefenceSubsystem::FindEnemyController() const
{
	return FRTS_Statics::GetEnemyControllerForPlayer(this, FRTSPlayers::EnemySeat());
}

void UBerlinRelayDefenceSubsystem::Sweep()
{
	AEnemyController* const Controller = FindEnemyController();
	if (not IsValid(Controller))
	{
		return;
	}
	M_Defenders.RemoveAll([this](const FBerlinRelayDefender& Defender)
	{
		if (GetMayDefend(Defender.Unit.Get()))
		{
			return false;
		}
		M_DefendingUnits.Remove(Defender.Unit);
		return true;
	});
	bool bMayPlanRoute = true;
	for (AActor* const Unit : FindAttackersAndPatrols(*Controller))
	{
		if (M_DefendingUnits.Contains(Unit))
		{
			// The alarm, a wave or the strategic AI put it in a formation again: the bunker comes first.
			if (auto* const Defender = M_Defenders.FindByPredicate([Unit](const FBerlinRelayDefender& Entry)
			{
				return Entry.Unit == Unit;
			}))
			{
				Defender->bOrdered = false;
			}
			continue;
		}
		const bool bMayDefend = GetMayDefend(Unit)
			&& (not FCoopEnemyPolicy::AppliesTo(this) || FCoopEnemyPolicy::Active->MayDefendRelay(Unit));
		if (bMayDefend && PlanRoute(SkirmishUnitOrders::GetUnitLocation(*Unit), bMayPlanRoute))
		{
			Enlist(*Unit);
		}
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (FBerlinRelayDefender& Defender : M_Defenders)
	{
		Advance(Defender, *Controller, Now);
	}
}

bool UBerlinRelayDefenceSubsystem::PlanRoute(const FVector& From, bool& bInOutMayPlan)
{
	if (not M_SharedLegs.IsEmpty() && FVector::Dist2D(From, M_SharedFrom) <= BerlinRelayDefence::SharedRouteCm)
	{
		return true;
	}
	if (not bInOutMayPlan)
	{
		return false;
	}
	bInOutMayPlan = false;
	M_SharedFrom = From;
	M_SharedLegs = FEnemyAttackRoute::BuildLeggedRoute(this, From, M_Bunker);
	return true;
}

TArray<AActor*> UBerlinRelayDefenceSubsystem::FindAttackersAndPatrols(const AEnemyController& Controller) const
{
	TArray<AActor*> Units;
	if (const auto* const Formations = Controller.GetEnemyFormationController())
	{
		Formations->GetAttackAndPatrolUnits(Units);
	}
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager))
	{
		return Units;
	}
	TArray<FVector> Bases;
	FEnemyAttackRoute::ForEachHostileHQ(this, FRTSPlayers::EnemySeat(), [&Bases](const FVector& Location)
	{
		Bases.Add(Location);
	});
	for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*UnitManager, FRTSPlayers::EnemySeat()))
	{
		if (not IsValid(Unit) || M_DefendingUnits.Contains(Unit))
		{
			continue;
		}
		const FVector Location = SkirmishUnitOrders::GetUnitLocation(*Unit);
		if (Bases.ContainsByPredicate([&Location](const FVector& Base)
		{
			return FVector::Dist2D(Base, Location) < BerlinRelayDefence::AtHQCm;
		}))
		{
			Units.AddUnique(Unit);
		}
	}
	return Units;
}

bool UBerlinRelayDefenceSubsystem::GetMayDefend(AActor* Unit) const
{
	if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit))
	{
		return false;
	}
	if (const auto* const Squad = Cast<ASquadController>(Unit); Squad && not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return false;
	}
	const auto* const Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this);
	return SkirmishUnitOrders::GetIsCombatUnit(*Unit) && not (Fallback && Fallback->GetIsFleeing(Unit));
}

void UBerlinRelayDefenceSubsystem::TakeFromOtherOrders(AActor& Unit, AEnemyController& Controller)
{
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Tanks;
	if (auto* const Squad = Cast<ASquadController>(&Unit))
	{
		Squads.Add(Squad);
	}
	else if (auto* const Tank = Cast<ATankMaster>(&Unit))
	{
		Tanks.Add(Tank);
	}
	if (auto* const Formations = Controller.GetEnemyFormationController())
	{
		Formations->RemoveUnitsFromAnyFormation(Squads, Tanks);
	}
	if (auto* const Pool = Controller.GetEnemyDirectControlComponent())
	{
		Pool->DeregisterDirectControlUnit(&Unit);
	}
}

void UBerlinRelayDefenceSubsystem::Enlist(AActor& Unit)
{
	using namespace BerlinRelayDefence;
	const bool bIsInfantry = Unit.IsA<ASquadController>();
	const FVector From = SkirmishUnitOrders::GetUnitLocation(Unit);
	FBerlinRelayDefender& Defender = M_Defenders.AddDefaulted_GetRef();
	Defender.Unit = &Unit;
	Defender.Legs = M_SharedLegs;
	Defender.Legs.Last() = PickPost(bIsInfantry);
	Defender.bFallsBack = bIsInfantry && FVector::Dist2D(From, M_Bunker) > FarInfantryCm;
	M_DefendingUnits.Add(&Unit);
	M_FallenBackCount += Defender.bFallsBack;
	UE_LOG(LogTemp, Display, TEXT("BERLIN_RELAY %s defends the bunker from %.0f m how=%s legs=%d"), *Unit.GetName(),
		FVector::Dist2D(From, M_Bunker) / 100., Defender.bFallsBack ? TEXT("retreat") : TEXT("attack_move"),
		Defender.Legs.Num());
}

FVector UBerlinRelayDefenceSubsystem::PickPost(const bool bIsInfantry)
{
	// Infantry goes inside, where it stops the transfer; vehicles close the ring around the bunker.
	constexpr double GoldenAngle = 137.5;
	constexpr double InfantryRadius = 450.;
	constexpr double VehicleRadius = 2200.;
	const FVector Outward = FVector::ForwardVector.RotateAngleAxis(GoldenAngle * M_NextPost++, FVector::UpVector);
	return M_Bunker + Outward * (bIsInfantry ? InfantryRadius : VehicleRadius);
}

void UBerlinRelayDefenceSubsystem::Advance(FBerlinRelayDefender& Defender, AEnemyController& Controller,
	const double Now)
{
	using namespace BerlinRelayDefence;
	AActor* const Unit = Defender.Unit.Get();
	auto* const Orders = Cast<ICommands>(Unit);
	if (not Orders || not Defender.Legs.IsValidIndex(Defender.NextLeg))
	{
		return;
	}
	const FVector Here = SkirmishUnitOrders::GetUnitLocation(*Unit);
	double Distance = FVector::Dist2D(Here, Defender.Legs[Defender.NextLeg]);
	const bool bWasLast = Defender.NextLeg == Defender.Legs.Num() - 1;
	if (not bWasLast && Distance < LegReachedCm)
	{
		++Defender.NextLeg;
		Distance = FVector::Dist2D(Here, Defender.Legs[Defender.NextLeg]);
		Defender.bOrdered = false;
	}
	const bool bIsLast = Defender.NextLeg == Defender.Legs.Num() - 1;
	const bool bCalledAway = Defender.bOrdered && Distance > Defender.ClosestCm + CalledAwayCm;
	const double ArrivedCm = Unit->IsA<ASquadController>() ? ArrivedInfantryCm : ArrivedVehicleCm;
	const bool bStands = Orders->GetIsUnitIdle() && Now - Defender.LastOrderSeconds >= RetrySeconds
		&& (not bIsLast || FVector::Dist2D(Here, M_Bunker) > ArrivedCm);
	Defender.ClosestCm = FMath::Min(Defender.ClosestCm, Distance);
	if (Defender.bOrdered && not bCalledAway && not bStands)
	{
		return;
	}
	if (bStands && Defender.bOrdered)
	{
		// It cannot get closer to this point: another post or the next point may be reachable from here.
		if (bIsLast)
		{
			Defender.Legs.Last() = PickPost(Unit->IsA<ASquadController>());
		}
		else
		{
			++Defender.NextLeg;
		}
		Distance = FVector::Dist2D(Here, Defender.Legs[Defender.NextLeg]);
	}
	TakeFromOtherOrders(*Unit, Controller);
	Defender.LastOrderSeconds = Now;
	Defender.ClosestCm = Distance;
	Defender.bOrdered = OrderTo(Defender, *Unit, Defender.Legs[Defender.NextLeg]);
}

bool UBerlinRelayDefenceSubsystem::OrderTo(FBerlinRelayDefender& Defender, AActor& Unit, const FVector& Point)
{
	using namespace BerlinRelayDefence;
	FVector Goal = FVector::ZeroVector;
	if (not SkirmishUnitOrders::TryProjectForUnit(Unit, Point, ProjectionCm, Goal)
		&& not SkirmishUnitOrders::TryProjectForUnit(Unit, Point, WideProjectionCm, Goal))
	{
		return false;
	}
	auto* const Orders = Cast<ICommands>(&Unit);
	const FRotator Facing(0., (Goal - SkirmishUnitOrders::GetUnitLocation(Unit)).Rotation().Yaw, 0.);
	constexpr bool bSetUnitToIdle = true;
	const bool bIsLast = Defender.NextLeg == Defender.Legs.Num() - 1;
	if (Defender.bFallsBack && not bIsLast)
	{
		// Straight orders, not the skirmish helpers: in co-op those ask the war economy, which does not pay for this.
		return (Orders->HasAbility(EAbilityID::IdRetreat)
				&& Orders->RetreatToLocation(Goal, bSetUnitToIdle) == ECommandQueueError::NoError)
			|| Orders->MoveToLocation(Goal, bSetUnitToIdle, Facing) == ECommandQueueError::NoError;
	}
	return Orders->AttackMoveToLocation(Goal, bSetUnitToIdle, Facing) == ECommandQueueError::NoError;
}

// ------------------------------------------------------------------
// Progress text
// ------------------------------------------------------------------

UWidgetComponent* UBerlinRelayDefenceSubsystem::EnsureProgressComponent()
{
	if (M_ProgressComponent.IsValid())
	{
		return M_ProgressComponent.Get();
	}
	TArray<AActor*> Flags;
	UGameplayStatics::GetAllActorsWithTag(this, BerlinRelayDefence::FlagTag, Flags);
	if (Flags.IsEmpty() || not IsValid(Flags[0]) || GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}
	AActor* const Flag = Flags[0];
	// Screen space: always faces the camera at a fixed size.
	auto* const Component = NewObject<UWidgetComponent>(Flag, TEXT("RelayProgressText"));
	Component->SetWidgetSpace(EWidgetSpace::Screen);
	Component->SetDrawAtDesiredSize(true);
	Component->SetPivot(FVector2D(0.5f, 1.f));
	Component->SetWidgetClass(UW_BerlinRelayProgress::StaticClass());
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetupAttachment(Flag->GetRootComponent());
	Component->RegisterComponent();
	Component->SetWorldLocation(Flag->GetActorLocation() + BerlinRelayDefence::TextOffset);
	const auto* const HiddenUI = USurrenderingTruckSubsystem::Get(this);
	auto* const Widget = Cast<UW_BerlinRelayProgress>(Component->GetUserWidgetObject());
	if (HiddenUI && HiddenUI->GetIsGameUIHidden() && Widget)
	{
		Widget->OnHideAllGameUI(true);
	}
	M_ProgressComponent = Component;
	return Component;
}

void UBerlinRelayDefenceSubsystem::ShowRelayProgress(const UObject* WorldContextObject, const int32 Seconds,
	const int32 TotalSeconds, const bool bPlayerInside, const bool bEnemyInside)
{
	auto* const Defence = Get(WorldContextObject);
	UWidgetComponent* const Component = Defence ? Defence->EnsureProgressComponent() : nullptr;
	if (not IsValid(Component))
	{
		return;
	}
	if (auto* const Widget = Cast<UW_BerlinRelayProgress>(Component->GetUserWidgetObject()))
	{
		Widget->SetProgress(FMath::Clamp(Seconds, 0, TotalSeconds), TotalSeconds, not bPlayerInside || bEnemyInside);
	}
}

void UBerlinRelayDefenceSubsystem::HideRelayProgress(const UObject* WorldContextObject)
{
	auto* const Defence = Get(WorldContextObject);
	if (Defence && Defence->M_ProgressComponent.IsValid())
	{
		Defence->M_ProgressComponent->DestroyComponent();
		Defence->M_ProgressComponent.Reset();
	}
}

FText UBerlinRelayDefenceSubsystem::GetShownProgress() const
{
	const auto* const Component = M_ProgressComponent.Get();
	const auto* const Widget = Component ? Cast<UW_BerlinRelayProgress>(Component->GetUserWidgetObject()) : nullptr;
	return Widget ? Widget->GetShownText() : FText::GetEmpty();
}
