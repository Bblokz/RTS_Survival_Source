// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "RTSHostVisibilityReads.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

int32 URTSHostVisibilitySubsystem::M_NumActiveGrids = 0;

bool FRTSHostVisibilityReads::bM_IsEnabled = false;
uint8 FRTSHostVisibilityReads::M_HumanPlayersMask = RTSPlayers::HumanPlayerBit;

bool FRTSHostVisibilityReads::GetIsEnabledInWorldOf(const UObject& WorldContextObject)
{
	return URTSHostVisibilitySubsystem::GetIfReadByGameplay(&WorldContextObject) != nullptr;
}

bool FRTSHostVisibilityReads::GetIsHumanViewerInWorldOf(const UObject& WorldContextObject, const int32 Player)
{
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfReadByGameplay(&WorldContextObject);
	return Grid != nullptr && FRTSPlayers::IsPlayerInMask(Player, Grid->GetHumanPlayersMask());
}

bool FRTSHostVisibilityReads::GetIsHiddenForNonFogReason(const AActor& Actor)
{
	using DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog;
	if (not Actor.IsHidden())
	{
		return false;
	}
	// Everything else that hides a unit also turns its collision off, so a fog mark on such a unit does not count:
	// the rule RTSFunctionLibrary::RTSIsVisibleTarget goes by.
	return not(Actor.GetActorEnableCollision() && Actor.Tags.Contains(TagUnitHiddenByFog));
}

namespace RTSHostVisibilityStatics
{
	const TCHAR* const GridSwitch = TEXT("HostVisibilityGrid");
#if RTS_WITH_MAP_TESTS
	// The map tests of the grid read it, so their switches turn it on as well.
	const TCHAR* const ValidateSwitch = TEXT("HostVisibilityGridValidate");
	const TCHAR* const CompareSwitch = TEXT("HostVisibilityGridCompare");
	const TCHAR* const ReadsValidateSwitch = TEXT("HostVisibilityReadsValidate");
	// Makes a slot count as driven by a person without a second player controller, for runs with one machine.
	const TCHAR* const HumanSlotSwitch = TEXT("HostVisibilityHumanSlot=");
#endif
	constexpr float RebuildIntervalSeconds = 0.2f;
	constexpr double MicrosecondsPerSecond = 1000000.0;

	// The subsystems whose world reads its grid, in the order they turned their reads on. One entry in a game;
	// several game worlds in one process (play in editor with more than one) each get their own.
	TArray<const URTSHostVisibilitySubsystem*, TInlineAllocator<2>> SubsystemsReadByGameplay;

	bool GetIsAnyGridSwitchOnCommandLine()
	{
		const TCHAR* const CommandLine = FCommandLine::Get();
		if (FParse::Param(CommandLine, GridSwitch))
		{
			return true;
		}
#if RTS_WITH_MAP_TESTS
		return FParse::Param(CommandLine, ValidateSwitch) || FParse::Param(CommandLine, CompareSwitch)
			|| FParse::Param(CommandLine, ReadsValidateSwitch);
#else
		return false;
#endif
	}

#if RTS_WITH_MAP_TESTS
	/** @return The slot -HostVisibilityHumanSlot= names, or INDEX_NONE without the switch; read once. */
	int32 GetHumanSlotOnCommandLine()
	{
		static const int32 HumanSlot = []()
		{
			int32 ParsedSlot = INDEX_NONE;
			return FParse::Value(FCommandLine::Get(), HumanSlotSwitch, ParsedSlot) ? ParsedSlot : INDEX_NONE;
		}();
		return HumanSlot;
	}
#endif

	// What the grid multiplies the vision radius of a person's units with, so its circles match what the fog on
	// screen reveals. Measured 2026-12-17 on Berlin and Marder: the fog shows an enemy up to 0.90 of the radius.
	// Units of AI players keep the full radius: the fog tags a unit as seen by the enemy up to 1.00 of it.
	TAutoConsoleVariable<float> CVarRadiusScale(
		TEXT("RTS.HostVisibility.RadiusScale"),
		0.9f,
		TEXT("Factor on the vision radius of human players' units when the host visibility grid is stamped. Read once per rebuild."),
		ECVF_Default);
}

bool URTSHostVisibilitySubsystem::GetIsRequestedOnCommandLine()
{
	static const bool bIsRequested = RTSHostVisibilityStatics::GetIsAnyGridSwitchOnCommandLine();
	return bIsRequested;
}

void URTSHostVisibilitySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	if (FRTSStartGate::Matches && FRTSStartGate::Defer(*this))
	{
		return;
	}
	Super::OnWorldBeginPlay(InWorld);
	// A second person turns the grid on later, from where that player registers
	// (URTSPlayerStatesSubsystem::RegisterPlayerController calls SetIsHumanPlayer).
	if (not InWorld.IsGameWorld())
	{
		return;
	}
	if (GetIsRequestedOnCommandLine())
	{
		Activate();
	}
#if RTS_WITH_MAP_TESTS
	const int32 HumanSlotOnCommandLine = RTSHostVisibilityStatics::GetHumanSlotOnCommandLine();
	if (HumanSlotOnCommandLine != INDEX_NONE)
	{
		SetIsHumanPlayer(HumanSlotOnCommandLine, true);
	}
#endif
}

void URTSHostVisibilitySubsystem::Deinitialize()
{
	Deactivate();
	M_OtherHumanPlayersMask = 0;
	PublishReadsState();
	Super::Deinitialize();
}

void URTSHostVisibilitySubsystem::SetIsHumanPlayer(const int32 Player, const bool bIsHuman)
{
	if (not FRTSPlayers::IsValidPlayer(Player) || FRTSPlayers::IsHumanPlayer(Player))
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->IsGameWorld())
	{
		return;
	}
	const uint8 PlayerBit = FRTSPlayers::GetPlayerBit(Player);
	const uint8 NewMask = bIsHuman
		                      ? static_cast<uint8>(M_OtherHumanPlayersMask | PlayerBit)
		                      : static_cast<uint8>(M_OtherHumanPlayersMask & ~PlayerBit);
	if (NewMask == M_OtherHumanPlayersMask)
	{
		return;
	}
	M_OtherHumanPlayersMask = NewMask;
	if (M_OtherHumanPlayersMask != 0)
	{
		Activate();
	}
	else if (not GetIsRequestedOnCommandLine())
	{
		Deactivate();
	}
	PublishReadsState();
}

void URTSHostVisibilitySubsystem::PublishReadsState()
{
	using RTSHostVisibilityStatics::SubsystemsReadByGameplay;
	const bool bIsReadByGameplay = bM_IsActive && M_OtherHumanPlayersMask != 0;
	if (bIsReadByGameplay != bM_HasEnabledReads)
	{
		bM_HasEnabledReads = bIsReadByGameplay;
		if (bIsReadByGameplay)
		{
			SubsystemsReadByGameplay.Add(this);
		}
		else
		{
			SubsystemsReadByGameplay.RemoveSingle(this);
		}
	}
	// The process-wide state follows every world that reads, not the world that published last: the flag is on
	// while one is left, and the mask is never that of a world that does not read.
	if (SubsystemsReadByGameplay.IsEmpty())
	{
		FRTSHostVisibilityReads::bM_IsEnabled = false;
		FRTSHostVisibilityReads::M_HumanPlayersMask = RTSPlayers::HumanPlayerBit;
		return;
	}
	FRTSHostVisibilityReads::bM_IsEnabled = true;
	FRTSHostVisibilityReads::M_HumanPlayersMask = SubsystemsReadByGameplay.Last()->GetHumanPlayersMask();
}

uint8 URTSHostVisibilitySubsystem::GetHumanPlayersMask() const
{
	return static_cast<uint8>(RTSPlayers::HumanPlayerBit | M_OtherHumanPlayersMask);
}

void URTSHostVisibilitySubsystem::RestartGrid()
{
	if (not bM_IsActive)
	{
		return;
	}
	Deactivate();
	Activate();
	PublishReadsState();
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

const URTSHostVisibilitySubsystem* URTSHostVisibilitySubsystem::GetIfReadByGameplay(
	const UObject* WorldContextObject)
{
	if (not FRTSHostVisibilityReads::bM_IsEnabled)
	{
		return nullptr;
	}
	const URTSHostVisibilitySubsystem* Subsystem = GetIfActive(WorldContextObject);
	return Subsystem != nullptr && Subsystem->bM_HasEnabledReads ? Subsystem : nullptr;
}

uint8 URTSHostVisibilitySubsystem::GetMaskAtLocation(const FVector& Location) const
{
	return M_PublishedGrid.GetMaskAtLocation(FVector2D(Location.X, Location.Y));
}

bool URTSHostVisibilitySubsystem::GetHasPicture() const
{
	// The fog manager can go between two rebuilds; the timer notices only at the next one.
	return bM_HasPicture && M_FowManager.IsValid();
}

bool URTSHostVisibilitySubsystem::TryGetMaskAtLocation(const FVector& Location, uint8& OutMask) const
{
	const FVector2D Location2D(Location.X, Location.Y);
	if (not GetHasPicture() || not M_PublishedGrid.GetIsLocationInside(Location2D))
	{
		return false;
	}
	OutMask = M_PublishedGrid.GetMaskAtLocation(Location2D);
	return true;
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

void URTSHostVisibilitySubsystem::Deactivate()
{
	if (not bM_IsActive)
	{
		return;
	}
	bM_IsActive = false;
	--M_NumActiveGrids;
	// The next time the grid is turned on nothing may answer from this picture.
	ClearPicture();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RebuildTimerHandle);
	}
}

void URTSHostVisibilitySubsystem::ClearPicture()
{
	if (not bM_HasPicture)
	{
		return;
	}
	bM_HasPicture = false;
	M_PublishedGrid.Clear();
}

bool URTSHostVisibilitySubsystem::EnsureGridsFitFogManager()
{
	if (M_FowManager.IsValid() && M_PublishedGrid.GetIsInitialized())
	{
		return true;
	}
	// The picture came from a fog manager that is gone, if there was one.
	ClearPicture();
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
	if (FRTSVisionBindings::Enabled(*this) || not EnsureGridsFitFogManager())
	{
		return;
	}
	const uint64 StartCycles = FPlatformTime::Cycles64();

	M_VisionSources.Reset();
	M_FowManager->AppendVisionSources(M_VisionSources);
	M_BuildGrid.Clear();
	M_RadiusScale = FMath::Max(RTSHostVisibilityStatics::CVarRadiusScale.GetValueOnGameThread(), 0.f);
	const uint8 HumanPlayersMask = GetHumanPlayersMask();
	for (const FRTSVisionSource& EachSource : M_VisionSources)
	{
		const uint8 OwnerBit = FRTSPlayers::GetPlayerBit(EachSource.Owner);
		const float OwnerScale = (OwnerBit & HumanPlayersMask) != 0 ? M_RadiusScale : 1.f;
		M_BuildGrid.StampCircle(EachSource.Location, EachSource.Radius * OwnerScale, OwnerBit);
	}
	Swap(M_BuildGrid, M_PublishedGrid);
	bM_HasPicture = true;

	M_LastRebuildMicroseconds = FPlatformTime::ToSeconds64(FPlatformTime::Cycles64() - StartCycles)
		* RTSHostVisibilityStatics::MicrosecondsPerSecond;
	M_MaxRebuildMicroseconds = FMath::Max(M_MaxRebuildMicroseconds, M_LastRebuildMicroseconds);
	M_TotalRebuildMicroseconds += M_LastRebuildMicroseconds;
	++M_RebuildCount;
}
