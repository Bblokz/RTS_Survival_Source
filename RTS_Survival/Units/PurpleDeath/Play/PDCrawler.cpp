// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCrawler.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "PDReach.h"
#include "PDUnitNumbers.h"
#include "PDUnits.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDSquadLegsAnimInstance.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "TimerManager.h"

namespace PDCrawlerStatics
{
	constexpr float GrowthCheckSeconds = 0.5f;
	// A new path at most this often, spread so that a pack does not ask for six paths in one frame.
	constexpr float LeastSecondsBetweenPaths = 0.45f;
	constexpr float MostSecondsBetweenPaths = 0.75f;
	// The prey may move this far before the way to it is asked again.
	constexpr float PreyMovedCm = 120.f;
}

APDCrawler::APDCrawler(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void APDCrawler::PostInitializeComponents()
{
	// The procedural legs fold it up; the ragdoll and corpse code is made for soldiers.
	M_RagdollSettings.bEnableRagdoll = false;
	Super::PostInitializeComponents();
}

void APDCrawler::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitGrowthCheck();
}

void APDCrawler::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_GrowthTimer);
	}
	Super::EndPlay(EndPlayReason);
}

float APDCrawler::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                             AController* EventInstigator, AActor* DamageCauser)
{
	// A killing hit dies inside Super, which lets the body fall this way.
	M_PushOfLastHit = PDUnits::GetPushOfHit(*this, DamageCauser);
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void APDCrawler::UnitDies(const ERTSDeathType DeathType)
{
	const USkeletalMeshComponent* const Body = GetMesh();
	UPDSquadLegsAnimInstance* const Legs = IsValid(Body) ? Cast<UPDSquadLegsAnimInstance>(Body->GetAnimInstance())
		                                       : nullptr;
	if (IsUnitAlive() && IsValid(Legs) && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		// First: the death clip that follows knows no direction, and a creature that falls already ignores it.
		Legs->StartDeath(M_PushOfLastHit);
	}
	Super::UnitDies(DeathType);
}

void APDCrawler::BeginPlay_InitGrowthCheck()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_GrowthTimer, this, &APDCrawler::UpdateSpeedOnGrowth,
	                                  PDCrawlerStatics::GrowthCheckSeconds, bLoops,
	                                  FMath::FRandRange(0.f, PDCrawlerStatics::GrowthCheckSeconds));
}

void APDCrawler::UpdateSpeedOnGrowth()
{
	const bool bIsOnGrowth = PDUnits::GetStandsOnGrowth(*this);
	if (bIsOnGrowth == bM_IsQuickOnGrowth || not IsUnitAlive())
	{
		return;
	}
	bM_IsQuickOnGrowth = bIsOnGrowth;
	constexpr float Quicker = PDUnitNumbers::Crawler::SpeedOnGrowthMlt;
	const float Factor = bIsOnGrowth ? Quicker : 1.f / Quicker;
	ScaleMovementSpeed(Factor, Factor);
}

bool APDCrawler::GetIsFighting() const
{
	const EAbilityID Command = GetActiveCommand();
	return Command == EAbilityID::IdAttack || Command == EAbilityID::IdNoAbility_MoveCloserToTarget;
}

bool APDCrawler::GetIsChaseUpToDate(const FVector& Goal) const
{
	return GetActiveCommand() == EAbilityID::IdNoAbility_MoveCloserToTarget && GetIsPathFollowingActive()
		&& FVector::DistSquared(Goal, M_ChaseGoal) < FMath::Square(PDCrawlerStatics::PreyMovedCm);
}

void APDCrawler::OnSpecificTargetOutOfRange(const FVector& TargetLocation)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	const AInfantryWeaponMaster* const Sting = GetInfantryWeapon();
	const AActor* const Prey = IsValid(Sting) ? Sting->GetCurrentTargetActor() : nullptr;
	if (not IsValid(Prey) || not IsValid(GetRTSComponent()))
	{
		Super::OnSpecificTargetOutOfRange(TargetLocation);
		return;
	}
	if (not GetIsFighting() || World->GetTimeSeconds() < M_NextChaseTime)
	{
		return;
	}
	FVector Goal = TargetLocation;
	(void)PDReach::FindNearestSurface(*Prey, GetActorLocation(),
	                                  FRTSPlayerCollision::GetWeaponTraceChannel(GetRTSComponent()->GetOwningPlayer()),
	                                  Goal);
	if (GetIsChaseUpToDate(Goal))
	{
		return;
	}
	using namespace PDCrawlerStatics;
	M_NextChaseTime = World->GetTimeSeconds() + FMath::FRandRange(LeastSecondsBetweenPaths, MostSecondsBetweenPaths);
	M_ChaseGoal = Goal;
	constexpr bool bUsePathfinding = true;
	ExecuteMoveToSelfPathFinding(Goal, EAbilityID::IdNoAbility_MoveCloserToTarget, bUsePathfinding);
}
