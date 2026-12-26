// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "UnitDescriptionBakeSubsystem.generated.h"

enum class EBuildingExpansionType : uint8;

/** One unit class to measure, or a trench position, which is built from code instead of a class. */
struct FUnitDescriptionBakeJob
{
	FName StatsKey = NAME_None;
	FSoftObjectPath UnitClass;
	EBuildingExpansionType TrenchPosition{};
};

/**
 * @brief Measures the weapons, health, armor, speed and abilities of every unit for the description panels, started
 * with -UnitDescriptionBake=<file.json> on an empty test map. Spawns every class of the async spawner and every variant
 * in small groups, reads them once they have set themselves up, writes the file and quits.
 * fill_unit_descriptions.py puts the file into DA_UnitDescriptions. Not in shipping.
 */
UCLASS()
class UUnitDescriptionBakeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	// The map starts paused behind the start-game widget, which this run has to dismiss.
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

private:
	bool GetIsReadyToMeasure() const;
	void GatherJobs();
	void AddJob(FName StatsKey, const FSoftObjectPath& UnitClass);
	void SpawnGroup();
	void MeasureGroup();
	void WriteFileAndQuit() const;

	TArray<FUnitDescriptionBakeJob> M_Jobs;
	int32 M_NextJob = 0;
	bool bM_HasJobs = false;
	float M_GroupStartSeconds = 0.f;

	// The units on the map now, by the index of their job.
	TMap<int32, TWeakObjectPtr<AActor>> M_Group;

	TArray<TSharedPtr<class FJsonValue>> M_Measured;
	int32 M_FailedCount = 0;
};
