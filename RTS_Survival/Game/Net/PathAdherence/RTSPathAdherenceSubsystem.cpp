// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPathAdherenceSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTSPathAdherenceMeasurement.h"

namespace RTSPathAdherenceSubsystemPrivate
{
	const TCHAR* const MeasureSwitch = TEXT("PathAdherenceMeasure");
}

bool URTSPathAdherenceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), RTSPathAdherenceSubsystemPrivate::MeasureSwitch);
}

void URTSPathAdherenceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_Measurement = new RTSPathAdherence::FMeasurement();
}

void URTSPathAdherenceSubsystem::Deinitialize()
{
	if (M_Measurement != nullptr)
	{
		// A run without a length ends with its world.
		M_Measurement->LogEndOfRunOnce();
		delete M_Measurement;
		M_Measurement = nullptr;
	}
	Super::Deinitialize();
}

TStatId URTSPathAdherenceSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSPathAdherenceSubsystem, STATGROUP_Tickables);
}

void URTSPathAdherenceSubsystem::Tick(const float DeltaTime)
{
	UWorld* World = GetWorld();
	if (M_Measurement == nullptr || not IsValid(World))
	{
		return;
	}
	M_Measurement->Tick(*World);
}

#else // RTS_WITH_MAP_TESTS

bool URTSPathAdherenceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void URTSPathAdherenceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void URTSPathAdherenceSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

TStatId URTSPathAdherenceSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSPathAdherenceSubsystem, STATGROUP_Tickables);
}

void URTSPathAdherenceSubsystem::Tick(const float DeltaTime)
{
}

#endif // RTS_WITH_MAP_TESTS
