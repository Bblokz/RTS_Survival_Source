// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSFireMeasureSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTSFireMeasureMeasurement.h"

namespace RTSFireMeasureSubsystemPrivate
{
	const TCHAR* const MeasureSwitch = TEXT("FireMeasure");
}

bool URTSFireMeasureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), RTSFireMeasureSubsystemPrivate::MeasureSwitch);
}

void URTSFireMeasureSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_Measurement = new RTSFireMeasure::FMeasurement();
}

void URTSFireMeasureSubsystem::Deinitialize()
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

TStatId URTSFireMeasureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSFireMeasureSubsystem, STATGROUP_Tickables);
}

void URTSFireMeasureSubsystem::Tick(const float DeltaTime)
{
	UWorld* World = GetWorld();
	if (M_Measurement == nullptr || not IsValid(World))
	{
		return;
	}
	M_Measurement->Tick(*World);
}

#else // RTS_WITH_MAP_TESTS

bool URTSFireMeasureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void URTSFireMeasureSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void URTSFireMeasureSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

TStatId URTSFireMeasureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSFireMeasureSubsystem, STATGROUP_Tickables);
}

void URTSFireMeasureSubsystem::Tick(const float DeltaTime)
{
}

#endif // RTS_WITH_MAP_TESTS
