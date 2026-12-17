// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSHostVisibilitySubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

int32 URTSHostVisibilitySubsystem::M_NumActiveGrids = 0;

namespace RTSHostVisibilityStatics
{
	const TCHAR* const GridSwitch = TEXT("HostVisibilityGrid");
#if RTS_WITH_MAP_TESTS
	// The map tests of the grid read it, so their switches turn it on as well.
	const TCHAR* const ValidateSwitch = TEXT("HostVisibilityGridValidate");
	const TCHAR* const CompareSwitch = TEXT("HostVisibilityGridCompare");
#endif
	constexpr float RebuildIntervalSeconds = 0.2f;
	constexpr double MicrosecondsPerSecond = 1000000.0;

	bool GetIsAnyGridSwitchOnCommandLine()
	{
		const TCHAR* const CommandLine = FCommandLine::Get();
		if (FParse::Param(CommandLine, GridSwitch))
		{
			return true;
		}
#if RTS_WITH_MAP_TESTS
		return FParse::Param(CommandLine, ValidateSwitch) || FParse::Param(CommandLine, CompareSwitch);
#else
		return false;
#endif
	}
}

bool URTSHostVisibilitySubsystem::GetIsRequestedOnCommandLine()
{
	static const bool bIsRequested = RTSHostVisibilityStatics::GetIsAnyGridSwitchOnCommandLine();
	return bIsRequested;
}

void URTSHostVisibilitySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Hook for multiplayer: a host that serves a second human player turns the grid on from where that player
	// registers (URTSPlayerStatesSubsystem::RegisterPlayerController) by calling Activate. Until then the command
	// line is the only way in.
	if (not InWorld.IsGameWorld() || not GetIsRequestedOnCommandLine())
	{
		return;
	}
	Activate();
}

void URTSHostVisibilitySubsystem::Deinitialize()
{
	if (bM_IsActive)
	{
		bM_IsActive = false;
		--M_NumActiveGrids;
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_RebuildTimerHandle);
		}
	}
	Super::Deinitialize();
}

const URTSHostVisibilitySubsystem* URTSHostVisibilitySubsystem::GetIfActive(const UObject* WorldContextObject)
{
	if (M_NumActiveGrids <= 0 || GEngine == nullptr)
	{
		return nullptr;
	}
	const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject,
	                                                         EGetWorldErrorMode::ReturnNull);
	if (World == nullptr)
	{
		return nullptr;
	}
	const URTSHostVisibilitySubsystem* Subsystem = World->GetSubsystem<URTSHostVisibilitySubsystem>();
	return Subsystem != nullptr && Subsystem->bM_IsActive ? Subsystem : nullptr;
}

uint8 URTSHostVisibilitySubsystem::GetMaskAtLocation(const FVector& Location) const
{
	return M_PublishedGrid.GetMaskAtLocation(FVector2D(Location.X, Location.Y));
}

bool URTSHostVisibilitySubsystem::GetIsLocationVisibleToPlayer(const FVector& Location, const int32 Player) const
{
	return (GetMaskAtLocation(Location) & FRTSPlayers::GetFriendlyMask(Player)) != 0;
}

void URTSHostVisibilitySubsystem::Activate()
{
	UWorld* World = GetWorld();
	if (bM_IsActive || not IsValid(World))
	{
		return;
	}
	bM_IsActive = true;
	++M_NumActiveGrids;
	World->GetTimerManager().SetTimer(M_RebuildTimerHandle, this, &URTSHostVisibilitySubsystem::RebuildGrid,
	                                  RTSHostVisibilityStatics::RebuildIntervalSeconds, true);
}

bool URTSHostVisibilitySubsystem::EnsureGridsFitFogManager()
{
	if (M_FowManager.IsValid() && M_PublishedGrid.GetIsInitialized())
	{
		return true;
	}
	// The fog manager is placed on the map; on a map without one this search repeats with every timer call.
	M_FowManager = FRTS_Statics::GetFowManager(this);
	const AFowManager* FowManager = M_FowManager.Get();
	if (not IsValid(FowManager))
	{
		return false;
	}
	const FVector MapCenter = FowManager->GetActorLocation();
	const FVector2D MapCenter2D(MapCenter.X, MapCenter.Y);
	const float MapExtent = FowManager->GetMapExtent();
	return M_BuildGrid.Init(MapCenter2D, MapExtent) && M_PublishedGrid.Init(MapCenter2D, MapExtent);
}

void URTSHostVisibilitySubsystem::RebuildGrid()
{
	if (not EnsureGridsFitFogManager())
	{
		return;
	}
	const uint64 StartCycles = FPlatformTime::Cycles64();

	M_VisionSources.Reset();
	M_FowManager->AppendVisionSources(M_VisionSources);
	M_BuildGrid.Clear();
	for (const FRTSVisionSource& EachSource : M_VisionSources)
	{
		M_BuildGrid.StampCircle(EachSource.Location, EachSource.Radius, FRTSPlayers::GetPlayerBit(EachSource.Owner));
	}
	Swap(M_BuildGrid, M_PublishedGrid);

	M_LastRebuildMicroseconds = FPlatformTime::ToSeconds64(FPlatformTime::Cycles64() - StartCycles)
		* RTSHostVisibilityStatics::MicrosecondsPerSecond;
	M_MaxRebuildMicroseconds = FMath::Max(M_MaxRebuildMicroseconds, M_LastRebuildMicroseconds);
	M_TotalRebuildMicroseconds += M_LastRebuildMicroseconds;
	++M_RebuildCount;
}
