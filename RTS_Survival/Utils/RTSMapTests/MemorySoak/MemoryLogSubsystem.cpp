// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MemoryLogSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/LowLevelMemTracker.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/UObjectArray.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSMemLog, Log, All);

namespace MemoryLogPrivate
{
	const TCHAR* const MemLogSwitch = TEXT("RTSMemLog");
	const TCHAR* const SoakSwitch = TEXT("RTSSoak");
	const TCHAR* const FileSwitch = TEXT("RTSMemLogFile=");
	const TCHAR* const IntervalSwitch = TEXT("RTSMemLogSeconds=");
	const TCHAR* const FullGCIntervalSwitch = TEXT("RTSMemLogFullGCSeconds=");
	const TCHAR* const ClassesSwitch = TEXT("RTSMemLogClasses=");
	const TCHAR* const DefaultFileName = TEXT("RTSMemLog.csv");
	const TCHAR* const ClassFileSuffix = TEXT("_classes.csv");
	const TCHAR* const LlmFileSuffix = TEXT("_llm.csv");
	constexpr double BytesPerMegabyte = 1024.0 * 1024.0;
	constexpr double MillisecondsPerSecond = 1000.0;
	constexpr float MinimumIntervalSeconds = 1.f;
	constexpr uint8 HumanPlayer = 1;
	constexpr uint8 EnemyPlayer = 2;
	constexpr int32 ClassesToLog = 25;

	bool GetWasRequested()
	{
		return FParse::Param(FCommandLine::Get(), MemLogSwitch) || FParse::Param(FCommandLine::Get(), SoakSwitch);
	}

	void AppendLine(const FString& Path, const FString& Line)
	{
		FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		                              &IFileManager::Get(), FILEWRITE_Append);
	}

	int32 CountActors(UWorld* World)
	{
		if (not IsValid(World))
		{
			return 0;
		}
		int32 ActorCount = 0;
		for (TActorIterator<AActor> ActorIterator(World); ActorIterator; ++ActorIterator)
		{
			++ActorCount;
		}
		return ActorCount;
	}

	int32 CountWorlds()
	{
		int32 WorldCount = 0;
		for (TObjectIterator<UWorld> WorldIterator; WorldIterator; ++WorldIterator)
		{
			++WorldCount;
		}
		return WorldCount;
	}

	int32 CountUnitsOfPlayer(const UGameUnitManager* GameUnitManager, const uint8 Player)
	{
		if (not IsValid(GameUnitManager))
		{
			return 0;
		}
		return GameUnitManager->GetSquadUnitsOfPlayerView(Player).Num()
			+ GameUnitManager->GetTanksOfPlayerView(Player).Num();
	}
}

bool UMemoryLogSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return MemoryLogPrivate::GetWasRequested();
}

void UMemoryLogSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ReadCommandLine();
	M_StartRealSeconds = FPlatformTime::Seconds();
	M_NextSampleSeconds = 0.0;
	M_NextFullGCSeconds = M_FullGCIntervalSeconds;
	M_PreGCHandle = FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddUObject(
		this, &UMemoryLogSubsystem::OnPreGarbageCollect);
	M_PostGCHandle = FCoreUObjectDelegates::GetPostGarbageCollect().AddUObject(
		this, &UMemoryLogSubsystem::OnPostGarbageCollect);
	M_PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(
		this, &UMemoryLogSubsystem::OnPostLoadMap);
	WriteCsvHeaders();
	bM_IsActive = true;
	UE_LOG(LogRTSMemLog, Display, TEXT("RTS_MEM begin csv=%s classes_csv=%s interval=%.0fs full_gc=%.0fs"),
	       *M_CsvPath, *M_ClassCsvPath, M_SampleIntervalSeconds, M_FullGCIntervalSeconds);
}

void UMemoryLogSubsystem::Deinitialize()
{
	if (bM_IsActive)
	{
		WriteSample(TEXT("shutdown"));
	}
	bM_IsActive = false;
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().Remove(M_PreGCHandle);
	FCoreUObjectDelegates::GetPostGarbageCollect().Remove(M_PostGCHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(M_PostLoadMapHandle);
	Super::Deinitialize();
}

void UMemoryLogSubsystem::ReadCommandLine()
{
	using namespace MemoryLogPrivate;
	M_CsvPath = FPaths::Combine(FPaths::ProjectLogDir(), DefaultFileName);
	FParse::Value(FCommandLine::Get(), FileSwitch, M_CsvPath);
	M_CsvPath = FPaths::ConvertRelativePathToFull(M_CsvPath);
	M_ClassCsvPath = FPaths::Combine(FPaths::GetPath(M_CsvPath), FPaths::GetBaseFilename(M_CsvPath) + ClassFileSuffix);
	M_LlmCsvPath = FPaths::Combine(FPaths::GetPath(M_CsvPath), FPaths::GetBaseFilename(M_CsvPath) + LlmFileSuffix);
	FParse::Value(FCommandLine::Get(), IntervalSwitch, M_SampleIntervalSeconds);
	FParse::Value(FCommandLine::Get(), FullGCIntervalSwitch, M_FullGCIntervalSeconds);
	FParse::Value(FCommandLine::Get(), ClassesSwitch, M_ClassesToWrite);
	M_SampleIntervalSeconds = FMath::Max(M_SampleIntervalSeconds, MinimumIntervalSeconds);
	M_FullGCIntervalSeconds = FMath::Max(M_FullGCIntervalSeconds, M_SampleIntervalSeconds);
}

void UMemoryLogSubsystem::WriteCsvHeaders() const
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(M_CsvPath), true);
	// A new run starts new files; an old timeline in the same file would read as one long run.
	IFileManager::Get().Delete(*M_CsvPath, false, true, true);
	IFileManager::Get().Delete(*M_ClassCsvPath, false, true, true);
	IFileManager::Get().Delete(*M_LlmCsvPath, false, true, true);
	MemoryLogPrivate::AppendLine(M_CsvPath, TEXT("real_s,game_s,kind,map,map_loads,used_phys_mb,used_virt_mb,")
	                             TEXT("peak_phys_mb,avail_phys_mb,uobjects,worlds,actors,player_units,enemy_units,")
	                             TEXT("gc_runs,gc_runs_since,gc_last_ms,gc_max_ms_since"));
	MemoryLogPrivate::AppendLine(M_ClassCsvPath, TEXT("real_s,class,count"));
	MemoryLogPrivate::AppendLine(M_LlmCsvPath, TEXT("real_s,kind,tracker,tag,mb"));
}

TStatId UMemoryLogSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMemoryLogSubsystem, STATGROUP_Tickables);
}

ETickableTickType UMemoryLogSubsystem::GetTickableTickType() const
{
	return HasAnyFlags(RF_ClassDefaultObject) ? ETickableTickType::Never : ETickableTickType::Conditional;
}

double UMemoryLogSubsystem::GetRealSecondsRun() const
{
	return FPlatformTime::Seconds() - M_StartRealSeconds;
}

void UMemoryLogSubsystem::Tick(const float DeltaTime)
{
	const double RealSeconds = GetRealSecondsRun();
	if (bM_IsWaitingForForcedGC)
	{
		TickWaitForForcedGC();
		return;
	}
	if (RealSeconds >= M_NextFullGCSeconds)
	{
		M_NextFullGCSeconds = RealSeconds + M_FullGCIntervalSeconds;
		ForceFullGCSample(TEXT("interval"));
		return;
	}
	if (RealSeconds >= M_NextSampleSeconds)
	{
		M_NextSampleSeconds = RealSeconds + M_SampleIntervalSeconds;
		WriteSample(TEXT("sample"));
	}
}

void UMemoryLogSubsystem::ForceFullGCSample(const FString& Reason)
{
	if (not bM_IsActive || GEngine == nullptr)
	{
		return;
	}
	// The after-reload sample is what compressed runs compare reload to reload; it is never dropped.
	const bool bIsReloadSample = Reason == TEXT("after_reload");
	if (bM_IsWaitingForForcedGC)
	{
		if (bIsReloadSample)
		{
			M_ForcedGCKind = TEXT("post_gc_reload");
		}
		return;
	}
	M_ForcedGCKind = bIsReloadSample ? TEXT("post_gc_reload") : TEXT("post_gc");
	UE_LOG(LogRTSMemLog, Display, TEXT("RTS_MEM requesting full GC (%s)"), *Reason);
	// The engine runs it at the end of the frame, outside any actor or tickable update.
	GEngine->ForceGarbageCollection(true);
	bM_IsWaitingForForcedGC = true;
	M_GCRunsBeforeForcedGC = M_GCTiming.RunsTotal;
	M_ForcedGCRequestSeconds = GetRealSecondsRun();
}

void UMemoryLogSubsystem::TickWaitForForcedGC()
{
	constexpr double ForcedGCTimeoutSeconds = 30.0;
	const bool bHasCollected = M_GCTiming.RunsTotal > M_GCRunsBeforeForcedGC;
	if (not bHasCollected && GetRealSecondsRun() - M_ForcedGCRequestSeconds < ForcedGCTimeoutSeconds)
	{
		return;
	}
	bM_IsWaitingForForcedGC = false;
	WriteSample(bHasCollected ? M_ForcedGCKind : FString(TEXT("post_gc_timeout")));
	WriteClassCounts(GetRealSecondsRun());
	WriteLlmTags(GetRealSecondsRun(), bHasCollected ? M_ForcedGCKind : FString(TEXT("post_gc_timeout")));
}

void UMemoryLogSubsystem::OnPreGarbageCollect()
{
	M_GCTiming.CollectionStartSeconds = FPlatformTime::Seconds();
}

void UMemoryLogSubsystem::OnPostGarbageCollect()
{
	if (M_GCTiming.CollectionStartSeconds < 0.0)
	{
		return;
	}
	const double Milliseconds = (FPlatformTime::Seconds() - M_GCTiming.CollectionStartSeconds)
		* MemoryLogPrivate::MillisecondsPerSecond;
	M_GCTiming.CollectionStartSeconds = -1.0;
	M_GCTiming.LastMilliseconds = Milliseconds;
	M_GCTiming.MaxMillisecondsSinceSample = FMath::Max(M_GCTiming.MaxMillisecondsSinceSample, Milliseconds);
	M_GCTiming.RunsTotal++;
	M_GCTiming.RunsSinceSample++;
}

void UMemoryLogSubsystem::OnPostLoadMap(UWorld* LoadedWorld)
{
	M_MapLoads++;
	WriteSample(TEXT("map_loaded"));
}

void UMemoryLogSubsystem::WriteSample(const FString& Kind)
{
	using namespace MemoryLogPrivate;
	const FPlatformMemoryStats MemoryStats = FPlatformMemory::GetStats();
	UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = IsValid(GameInstance) ? GameInstance->GetWorld() : nullptr;
	const UGameUnitManager* GameUnitManager = IsValid(World) ? FRTS_Statics::GetGameUnitManager(World) : nullptr;
	const double RealSeconds = GetRealSecondsRun();
	const double GameSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.0;
	const FString MapName = IsValid(World) ? World->GetMapName() : FString(TEXT("none"));
	const double UsedPhysicalMB = MemoryStats.UsedPhysical / BytesPerMegabyte;
	const double UsedVirtualMB = MemoryStats.UsedVirtual / BytesPerMegabyte;
	const double PeakPhysicalMB = MemoryStats.PeakUsedPhysical / BytesPerMegabyte;
	const double AvailablePhysicalMB = MemoryStats.AvailablePhysical / BytesPerMegabyte;
	const int32 UObjectCount = GUObjectArray.GetObjectArrayNumMinusAvailable();
	const int32 WorldCount = CountWorlds();
	const int32 ActorCount = CountActors(World);
	const int32 PlayerUnits = CountUnitsOfPlayer(GameUnitManager, HumanPlayer);
	const int32 EnemyUnits = CountUnitsOfPlayer(GameUnitManager, EnemyPlayer);
	const FString Row = FString::Printf(
		TEXT("%.1f,%.1f,%s,%s,%d,%.1f,%.1f,%.1f,%.1f,%d,%d,%d,%d,%d,%d,%d,%.1f,%.1f"),
		RealSeconds, GameSeconds, *Kind, *MapName, M_MapLoads, UsedPhysicalMB, UsedVirtualMB, PeakPhysicalMB,
		AvailablePhysicalMB, UObjectCount, WorldCount, ActorCount, PlayerUnits, EnemyUnits, M_GCTiming.RunsTotal,
		M_GCTiming.RunsSinceSample, M_GCTiming.LastMilliseconds, M_GCTiming.MaxMillisecondsSinceSample);
	AppendLine(M_CsvPath, Row);
	UE_LOG(LogRTSMemLog, Display,
	       TEXT("RTS_MEM %s real=%.0fs phys=%.0fMB virt=%.0fMB uobjects=%d worlds=%d actors=%d units=%d/%d gc_max=%.1fms"),
	       *Kind, RealSeconds, UsedPhysicalMB, UsedVirtualMB, UObjectCount, WorldCount, ActorCount, PlayerUnits,
	       EnemyUnits, M_GCTiming.MaxMillisecondsSinceSample);
	M_GCTiming.RunsSinceSample = 0;
	M_GCTiming.MaxMillisecondsSinceSample = 0.0;
}

void UMemoryLogSubsystem::WriteClassCounts(const double RealSeconds) const
{
	TMap<const UClass*, int32> CountPerClass;
	for (FThreadSafeObjectIterator ObjectIterator; ObjectIterator; ++ObjectIterator)
	{
		const UObject* Object = *ObjectIterator;
		if (Object != nullptr)
		{
			CountPerClass.FindOrAdd(Object->GetClass())++;
		}
	}
	CountPerClass.ValueSort([](const int32 Left, const int32 Right)
	{
		return Left > Right;
	});
	FString Rows;
	int32 Written = 0;
	for (const TPair<const UClass*, int32>& ClassCount : CountPerClass)
	{
		if (Written >= M_ClassesToWrite)
		{
			break;
		}
		const FString ClassName = IsValid(ClassCount.Key) ? ClassCount.Key->GetName() : FString(TEXT("null"));
		Rows += FString::Printf(TEXT("%.1f,%s,%d"), RealSeconds, *ClassName, ClassCount.Value) + LINE_TERMINATOR;
		if (Written < MemoryLogPrivate::ClassesToLog)
		{
			UE_LOG(LogRTSMemLog, Display, TEXT("RTS_MEM_CLASS real=%.0fs %s=%d"), RealSeconds, *ClassName,
			       ClassCount.Value);
		}
		++Written;
	}
	FFileHelper::SaveStringToFile(Rows, *M_ClassCsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
	                              &IFileManager::Get(), FILEWRITE_Append);
}

void UMemoryLogSubsystem::WriteLlmTags(const double RealSeconds, const FString& Kind) const
{
#if ENABLE_LOW_LEVEL_MEM_TRACKER
	// Only builds with the tracker compiled in (not Shipping) and runs started with -llm fill this file.
	if (not FLowLevelMemTracker::IsEnabled())
	{
		return;
	}
	FString Rows;
	const TPair<ELLMTracker, const TCHAR*> Trackers[] = {
		{ELLMTracker::Default, TEXT("default")}, {ELLMTracker::Platform, TEXT("platform")}};
	for (const TPair<ELLMTracker, const TCHAR*>& Tracker : Trackers)
	{
		TMap<FName, uint64> AmountPerTag;
		FLowLevelMemTracker::Get().GetTrackedTagsNamesWithAmount(AmountPerTag, Tracker.Key, ELLMTagSet::None);
		for (const TPair<FName, uint64>& TagAmount : AmountPerTag)
		{
			Rows += FString::Printf(TEXT("%.1f,%s,%s,%s,%.2f"), RealSeconds, *Kind, Tracker.Value,
			                        *TagAmount.Key.ToString().Replace(TEXT(","), TEXT(";")),
			                        static_cast<double>(TagAmount.Value) / MemoryLogPrivate::BytesPerMegabyte)
				+ LINE_TERMINATOR;
		}
	}
	FFileHelper::SaveStringToFile(Rows, *M_LlmCsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
	                              &IFileManager::Get(), FILEWRITE_Append);
#endif
}

#else

bool UMemoryLogSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UMemoryLogSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UMemoryLogSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UMemoryLogSubsystem::Tick(const float DeltaTime)
{
}

TStatId UMemoryLogSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMemoryLogSubsystem, STATGROUP_Tickables);
}

ETickableTickType UMemoryLogSubsystem::GetTickableTickType() const
{
	return ETickableTickType::Never;
}

void UMemoryLogSubsystem::ForceFullGCSample(const FString& Reason)
{
}

#endif
