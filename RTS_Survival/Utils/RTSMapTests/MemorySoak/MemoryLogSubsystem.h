// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"

#include "MemoryLogSubsystem.generated.h"

/** Garbage collection timing gathered between two memory samples. */
struct FMemoryLogGCTiming
{
	int32 RunsTotal = 0;
	int32 RunsSinceSample = 0;
	double LastMilliseconds = 0.0;
	double MaxMillisecondsSinceSample = 0.0;
	// FPlatformTime::Seconds() when the running collection started; negative while none runs.
	double CollectionStartSeconds = -1.0;
};

/**
 * @brief Writes the process memory, the live UObject count and the GC times to a CSV for leak hunting in long runs
 * (-RTSMemLog, also on with -RTSSoak). Lives on the game instance, so it keeps one timeline across map reloads.
 * Every -RTSMemLogFullGCSeconds it forces a full GC and writes the object count per class to a second CSV; the
 * soak report (Source/Tools/Debugging/memory_soak_report.py) turns both into slopes and a class diff.
 * Only created in builds with RTS_WITH_MAP_TESTS (development builds and the Shipping map test target).
 */
UCLASS()
class RTS_SURVIVAL_API UMemoryLogSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override { return bM_IsActive; }
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

	/** Asks for a full GC at the end of this frame, then writes a post_gc sample plus the object count per class. */
	void ForceFullGCSample(const FString& Reason);

private:
	void ReadCommandLine();
	void WriteCsvHeaders() const;
	void TickWaitForForcedGC();
	void OnPreGarbageCollect();
	void OnPostGarbageCollect();
	void OnPostLoadMap(UWorld* LoadedWorld);

	/**
	 * @brief One CSV row and one RTS_MEM log line with the current memory, object and unit counts.
	 * @param Kind sample (timed), post_gc (right after a forced full GC) or map_loaded.
	 */
	void WriteSample(const FString& Kind);
	void WriteClassCounts(double RealSeconds) const;
	// Memory per LLM tag (Textures, RHIMisc, Audio, ...) after a forced GC; needs a non-Shipping build run with -llm.
	void WriteLlmTags(double RealSeconds, const FString& Kind) const;
	double GetRealSecondsRun() const;

	bool bM_IsActive = false;
	// Set from a forced GC request until the collection has run, so the post_gc row measures after it.
	bool bM_IsWaitingForForcedGC = false;
	int32 M_GCRunsBeforeForcedGC = 0;
	double M_ForcedGCRequestSeconds = 0.0;
	// CSV kind of the pending forced GC row: post_gc, or post_gc_reload for the sample at a fixed point after a reload.
	FString M_ForcedGCKind = TEXT("post_gc");
	double M_StartRealSeconds = 0.0;
	double M_NextSampleSeconds = 0.0;
	double M_NextFullGCSeconds = 0.0;
	float M_SampleIntervalSeconds = 30.f;
	float M_FullGCIntervalSeconds = 600.f;
	int32 M_ClassesToWrite = 200;
	int32 M_MapLoads = 0;
	FString M_CsvPath;
	FString M_ClassCsvPath;
	FString M_LlmCsvPath;
	FMemoryLogGCTiming M_GCTiming;

	FDelegateHandle M_PreGCHandle;
	FDelegateHandle M_PostGCHandle;
	FDelegateHandle M_PostLoadMapHandle;
};
