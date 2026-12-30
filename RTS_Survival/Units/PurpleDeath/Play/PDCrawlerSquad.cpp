// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCrawlerSquad.h"

#include "Engine/World.h"
#include "PDCarrier.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/SquadTargetAcquisition/SquadTargetAcquisition.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace PDCrawlerSquadStatics
{
	/** @return The middle and a ring round it: every two places are at least the spacing apart. */
	TArray<FVector> MakePlaces()
	{
		constexpr int32 NumOnRing = 6;
		TArray<FVector> Places = {FVector::ZeroVector};
		for (int32 Index = 0; Index < NumOnRing; ++Index)
		{
			const FRotator Direction(0.f, 360.f / NumOnRing * Index, 0.f);
			Places.Add(Direction.Vector() * PDUnitNumbers::Crawler::SpacingCm);
		}
		return Places;
	}
}

float APDCrawlerSquad::GetSquadRange()
{
	return PDUnitNumbers::Crawler::HuntRangeCm;
}

ECommandQueueError APDCrawlerSquad::EnterCargo(AActor* const CarrierActor, const bool bSetUnitToIdle)
{
	if (not IsValid(CarrierActor) || not CarrierActor->IsA<APDCarrier>())
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	return Super::EnterCargo(CarrierActor, bSetUnitToIdle);
}

bool APDCrawlerSquad::GetIsCarried() const
{
	return IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
}

void APDCrawlerSquad::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	SetSubtypeOfPack();
	M_SqPath_Offsets = PDCrawlerSquadStatics::MakePlaces();
}

bool APDCrawlerSquad::TryTakePlannedMove(const FVector& MoveToLocation, FSquadPlannedMove& OutPlannedMove)
{
	// Taken and thrown away, so that it does not wait for a later order to the same place.
	(void)Super::TryTakePlannedMove(MoveToLocation, OutPlannedMove);
	return false;
}

void APDCrawlerSquad::StartGeneratingSpawnLocations(const FVector& GridOriginLocation)
{
	Super::StartGeneratingSpawnLocations(GridOriginLocation);
	M_Offsets = PDCrawlerSquadStatics::MakePlaces();
}

void APDCrawlerSquad::BeginPlay()
{
	SetAutomaticCoverBlocked(true);
	Super::BeginPlay();
	// Soldiers on hold still fire at what comes in range. A pack on hold would stand and be shot.
	SetAggroStance(ERTSAggroBehaviour::Stance_Aggressive);
}

void APDCrawlerSquad::OnUnitIdleAndNoNewCommands()
{
	Super::OnUnitIdleAndNoNewCommands();
	HuntNextPrey();
}

void APDCrawlerSquad::HuntNextPrey()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || FRTSNetRole::BlockClientFire(World) || World->GetTimeSeconds() < M_NextHuntTime
		|| GetIsCarried() || GetEngagementStance() != ERTSAggroBehaviour::Stance_Aggressive)
	{
		return;
	}
	USquadTargetAcquisition* const Acquisition = FindComponentByClass<USquadTargetAcquisition>();
	if (not IsValid(Acquisition))
	{
		// The squad controller already reported that it is missing.
		return;
	}
	constexpr double SecondsBetweenHunts = 1.0;
	M_NextHuntTime = World->GetTimeSeconds() + SecondsBetweenHunts;
	constexpr bool bAlsoBeyondHuntRange = false;
	// A pack of the player lives with the growth: it does not hunt the nests and spines by itself.
	TWeakObjectPtr<APDCrawlerSquad> WeakThis(this);
	Acquisition->RequestAttackMoveTarget(bAlsoBeyondHuntRange, [](const AActor& Prey) { return not Prey.IsA<APurpleDeathTarget>(); },
		[WeakThis](AActor* const Prey)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->AttackIfStillIdle(Prey);
			}
		});
}

void APDCrawlerSquad::AttackIfStillIdle(AActor* const Prey)
{
	if (GetIsUnitIdle() && not GetIsCarried() && IsValid(Prey))
	{
		IssueAutonomousAttack(Prey);
	}
}

void APDCrawlerSquad::SetSubtypeOfPack() const
{
	if (not IsValid(RTSComponent))
	{
		// The squad controller already reported that it is missing.
		return;
	}
	RTSComponent->SetUnitSubtype(ENomadicSubtype::Nomadic_None, ETankSubtype::Tank_None,
	                             ESquadSubtype::Squad_PD_Crawlers);
}
