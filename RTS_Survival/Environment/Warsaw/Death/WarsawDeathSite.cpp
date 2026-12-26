// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawDeathSite.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "WarsawDeathSubsystem.h"

namespace WarsawDeathSite
{
	// The growth picks its player seat when it first opens; by then the match has to know its players.
	constexpr float RegisterDelaySeconds = 2.f;
}

AWarsawDeathSite::AWarsawDeathSite()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	M_Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(M_Root);
}

FVector AWarsawDeathSite::GetGrowthLocation() const
{
	return GetActorTransform().TransformPositionNoScale(GrainOffset);
}

void AWarsawDeathSite::Setup(const UWarsawDeathTuning* NewTuning, const EWarsawDeathPhase NewOpensIn,
                             const float NewReachCm, const float NewFront)
{
	Tuning = NewTuning;
	OpensIn = NewOpensIn;
	ReachCm = NewReachCm;
	FrontCmPerSecond = NewFront;
}

void AWarsawDeathSite::BeginPlay()
{
	Super::BeginPlay();
	if (UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>())
	{
		Death->RegisterTuning(Tuning);
	}
	GetWorldTimerManager().SetTimer(M_RegisterTimer, this, &AWarsawDeathSite::Register,
	                                WarsawDeathSite::RegisterDelaySeconds, false);
}

void AWarsawDeathSite::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_RegisterTimer);
	Super::EndPlay(EndPlayReason);
}

void AWarsawDeathSite::Register()
{
	if (UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>())
	{
		Death->RegisterSite(this);
	}
}
