#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/EngineBaseTypes.h"

/** @brief Partition the same post-actor to post-actor interval as PERF frame on the load fixture. */
struct FRTSFrameTrace : TSharedFromThis<FRTSFrameTrace>
{
	void Install(UWorld& World);
	void Stop();
	static uint64 ThreadCycles();
	void Report(uint32 Tick, double Previous, double Now);
	bool bDetail = false;
	double TickStart = 0.;
	double BoundaryEnd = 0.;
	double ActorEnd = 0.;
	double CoopEnd = 0.;
	double VisionEnd = 0.;
	double OwnerStart = 0.;
	uint64 VisionCycles = 0;

private:
	TWeakObjectPtr<UWorld> M_World;
	double M_ActorStart = 0.;
	double M_TickEnd = 0.;
	double M_GCStart = 0.;
	double M_GCSeconds = 0.;
	int32 M_Flushes = 0;
	int32 M_Loads = 0;
	int32 M_Spawns = 0;
	int32 M_Removals = 0;
	FString M_Package;
	FDelegateHandle M_Spawn;
	FDelegateHandle M_Remove;
	void PreActors(UWorld* World, ELevelTick, float);
	void EndWorld(UWorld* World, ELevelTick, float);
	void BeginGC();
	void EndGC();
	void Flush();
	void SyncLoad(const FString& Package);
	void Spawned(AActor*);
	void Removed(AActor*);
};
#endif
