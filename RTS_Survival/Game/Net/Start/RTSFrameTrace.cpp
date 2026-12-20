#include "RTSFrameTrace.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/CoreDelegates.h"
#include "UObject/UObjectGlobals.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

uint64 FRTSFrameTrace::ThreadCycles()
{
#if PLATFORM_WINDOWS
	ULONG64 Cycles = 0;
	::QueryThreadCycleTime(::GetCurrentThread(), &Cycles);
	return Cycles;
#else
	return 0;
#endif
}

void FRTSFrameTrace::Install(UWorld& World)
{
	M_World = &World;
	FWorldDelegates::OnWorldPreActorTick.AddSP(AsShared(), &FRTSFrameTrace::PreActors);
	FWorldDelegates::OnWorldTickEnd.AddSP(AsShared(), &FRTSFrameTrace::EndWorld);
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddSP(AsShared(), &FRTSFrameTrace::BeginGC);
	FCoreUObjectDelegates::GetPostGarbageCollect().AddSP(AsShared(), &FRTSFrameTrace::EndGC);
	FCoreDelegates::OnAsyncLoadingFlush.AddSP(AsShared(), &FRTSFrameTrace::Flush);
	FCoreDelegates::OnSyncLoadPackage.AddSP(AsShared(), &FRTSFrameTrace::SyncLoad);
	M_Spawn = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateSP(AsShared(), &FRTSFrameTrace::Spawned));
	M_Remove = World.AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateSP(AsShared(), &FRTSFrameTrace::Removed));
}

void FRTSFrameTrace::Stop()
{
	FWorldDelegates::OnWorldPreActorTick.RemoveAll(this);
	FWorldDelegates::OnWorldTickEnd.RemoveAll(this);
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().RemoveAll(this);
	FCoreUObjectDelegates::GetPostGarbageCollect().RemoveAll(this);
	FCoreDelegates::OnAsyncLoadingFlush.RemoveAll(this);
	FCoreDelegates::OnSyncLoadPackage.RemoveAll(this);
	if (auto* World = M_World.Get())
	{
		World->RemoveOnActorSpawnedHandler(M_Spawn);
		World->RemoveOnActorDestroyedHandler(M_Remove);
	}
}

void FRTSFrameTrace::PreActors(UWorld* World, ELevelTick, float)
{
	if (World == M_World.Get())
	{
		M_ActorStart = FPlatformTime::Seconds();
	}
}

void FRTSFrameTrace::EndWorld(UWorld* World, ELevelTick, float)
{
	if (World == M_World.Get())
	{
		M_TickEnd = FPlatformTime::Seconds();
	}
}

void FRTSFrameTrace::BeginGC()
{
	M_GCStart = FPlatformTime::Seconds();
}

void FRTSFrameTrace::EndGC()
{
	if (M_GCStart > 0.)
	{
		M_GCSeconds += FPlatformTime::Seconds() - M_GCStart;
		M_GCStart = 0.;
	}
}

void FRTSFrameTrace::Flush()
{
	if (IsInGameThread())
	{
		++M_Flushes;
	}
}

void FRTSFrameTrace::SyncLoad(const FString& Package)
{
	if (IsInGameThread() && ++M_Loads == 1)
	{
		M_Package = Package;
	}
}

void FRTSFrameTrace::Spawned(AActor*)
{
	++M_Spawns;
}

void FRTSFrameTrace::Removed(AActor*)
{
	++M_Removals;
}

void FRTSFrameTrace::Report(const uint32 Tick, const double Previous, const double Now)
{
	constexpr double DetailSeconds = 0.024;
	constexpr double ToMs = 1000.;
	if (Previous > 0. && (bDetail || Now - Previous >= DetailSeconds || M_Flushes || M_GCSeconds > 0.))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FRAME_DETAIL frame=%u ms=%.3f previous_tail=%.3f outside_world=%.3f boundary=%.3f pre_actors=%.3f actors=%.3f coop=%.3f to_vision_end=%.3f selection=%.3f owner_tick=%.3f gc=%.3f flush=%d loads=%d first=%s spawn=%d destroyed=%d"),
			Tick, (Now - Previous) * ToMs, (M_TickEnd - Previous) * ToMs, (TickStart - M_TickEnd) * ToMs,
			(BoundaryEnd - TickStart) * ToMs, (M_ActorStart - BoundaryEnd) * ToMs, (ActorEnd - M_ActorStart) * ToMs,
			(CoopEnd - ActorEnd) * ToMs, (VisionEnd - CoopEnd) * ToMs, (OwnerStart - VisionEnd) * ToMs,
			(Now - OwnerStart) * ToMs, M_GCSeconds * ToMs, M_Flushes, M_Loads, *M_Package, M_Spawns, M_Removals);
	}
	M_GCSeconds = 0.;
	M_Loads = M_Flushes = M_Spawns = M_Removals = 0;
	bDetail = false;
	M_Package.Reset();
}
#endif
