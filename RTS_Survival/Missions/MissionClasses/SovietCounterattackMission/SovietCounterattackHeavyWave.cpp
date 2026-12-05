// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SovietCounterattackMission.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/InfoTakeover/InfoTakeoverSubsystem.h"
#include "RTS_Survival/GameUI/InfoTakeover/W_InfoTakeover.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackHeavyWaveSettings.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace SovietCounterattackHeavyWaveConstants
{
	// Heavy-wave spawn keys: GroupId * this + slot index (same scheme as the regular ground groups).
	constexpr int32 SpawnKeysPerGroup = 1000;
	constexpr float SpawnZLift = 50.f;
	// A route point closer than this to the spawn does not give the group a heading.
	constexpr float MinFacingDistance = 2000.f;
	constexpr float PresentationPollSeconds = 0.25f;
	constexpr float IconPollSeconds = 0.5f;
	constexpr float CameraTickSeconds = 0.01f;
	constexpr float CameraLookLift = 150.f;
	constexpr float ActorLifeSpanAfterShot = 0.5f;
	constexpr float RevealExtraSeconds = 3.f;
	// Slot placement: a slot must project onto its unit's navmesh and have a full path to the group's front point,
	// else it is pulled in towards the row centre and stepped towards the map interior (owner 2026-12-04: escorts on
	// the row's ends spawned off the navmesh and never moved).
	const FVector SlotProjectionExtent(300.f, 300.f, 600.f);
	const TArray<float> SlotLateralScales = {1.f, 0.6f, 0.3f, 0.f};
	constexpr int32 SlotForwardSteps = 4;
	// A slot this close to its anchor needs no path test.
	constexpr float SlotPathTestMinDistance = 150.f;
	// The anchor's own path test only runs when the facing point is this close (longer paths hit the search limit).
	constexpr float AnchorPathTestMaxDistance = 40000.f;
	const FName InfantryAgentName(TEXT("Character"));
	const FName HeavyTankAgentName(TEXT("HeavyTank"));
}

namespace
{
	FVector GetHeavyWaveUnitLocation(const AActor* Unit)
	{
		return IsValid(Unit) ? Unit->GetActorLocation() : FVector::ZeroVector;
	}

	const ANavigationData* GetSpawnSlotNavData(const UNavigationSystemV1* NavSystem, const bool bInfantry)
	{
		using namespace SovietCounterattackHeavyWaveConstants;
		if (not IsValid(NavSystem))
		{
			return nullptr;
		}
		// Vehicles test on the heavy-tank navmesh, the narrowest: a slot that fits a heavy tank fits every vehicle.
		const ANavigationData* NavData = NavSystem->GetNavDataForAgentName(
			bInfantry ? InfantryAgentName : HeavyTankAgentName);
		return IsValid(NavData) ? NavData : NavSystem->GetDefaultNavDataInstance();
	}

	bool ProjectHeavyWaveSlot(const ANavigationData* NavData, const FVector& Point, FVector& OutProjected)
	{
		FNavLocation Projected;
		if (not IsValid(NavData)
			|| not NavData->ProjectPoint(Point, Projected, SovietCounterattackHeavyWaveConstants::SlotProjectionExtent))
		{
			return false;
		}
		OutProjected = Projected.Location;
		return true;
	}

	bool GetHasFullHeavyWavePath(UNavigationSystemV1* NavSystem, const ANavigationData* NavData, const FVector& Start,
	                             const FVector& End)
	{
		if (FVector::Dist2D(Start, End) < SovietCounterattackHeavyWaveConstants::SlotPathTestMinDistance)
		{
			return true;
		}
		FPathFindingQuery Query(nullptr, *NavData, Start, End);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Result = NavSystem->FindPathSync(Query);
		return Result.IsSuccessful() && Result.Path.IsValid() && not Result.IsPartial();
	}
}

// ------------------------------------------------------------------
// Schedule and spawn
// ------------------------------------------------------------------

const USovietCounterattackHeavyWaveSettings* USovietCounterattackMission::HeavyWave_GetSettings() const
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = IsValid(Settings) ? Settings->HeavyWave.Get() : nullptr;
	return IsValid(HeavyWave) && HeavyWave->bEnabled ? HeavyWave : nullptr;
}

void USovietCounterattackMission::HeavyWave_Schedule()
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	UWorld* const World = GetWorld();
	if (HeavyWave == nullptr || World == nullptr || M_WaveCount <= 0 || M_HeavyWave.bSpawned)
	{
		return;
	}
	const float SurviveSeconds = static_cast<float>(M_WaveCount * M_SecondsBetweenWaves);
	M_HeavyWave.SpawnDelaySeconds = SurviveSeconds * HeavyWave->SurviveTimeFraction;
	if (M_HeavyWave.SpawnDelaySeconds <= 0.f)
	{
		HeavyWave_Spawn();
		return;
	}
	World->GetTimerManager().SetTimer(M_HeavyWave.SpawnTimer, this, &USovietCounterattackMission::HeavyWave_Spawn,
	                                  M_HeavyWave.SpawnDelaySeconds, false);
	RTSFunctionLibrary::PrintString(FString::Printf(
		TEXT("Soviet counterattack: heavy wave in %.0f s (half of the %.0f s Survive countdown)"),
		M_HeavyWave.SpawnDelaySeconds, SurviveSeconds));
}

void USovietCounterattackMission::SpawnHeavyWaveNow()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_HeavyWave.SpawnTimer);
	}
	HeavyWave_Spawn();
}

TArray<ESovietCounterattackHeavySlot> USovietCounterattackMission::HeavyWave_BuildSlots(
	TArray<FVector>& OutLocations, FRotator& OutFacing) const
{
	using namespace SovietCounterattackHeavyWaveConstants;
	TArray<ESovietCounterattackHeavySlot> Slots;
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	if (HeavyWave == nullptr)
	{
		return Slots;
	}
	const FSovietCounterattackHeavyWaveComposition& Composition =
		HeavyWave->GetComposition(GetGameDifficulty().DifficultyLevel);
	// The group's own spot, or the counterattack's centre spawn it forms behind.
	const FVector Origin = Spawn_GetGroundLocation(HeavyWave->bUseOwnSpawnLocation
		                                               ? HeavyWave->SpawnLocation
		                                               : Settings->Spawns.CenterSpawnLocation);
	FVector FacingTarget = GetHQLocation();
	for (const FVector& RoutePoint : GetAttackRoutePoints(ESovietCounterattackSpawn::Center))
	{
		if (FVector::Dist2D(RoutePoint, Origin) > MinFacingDistance)
		{
			FacingTarget = RoutePoint;
			break;
		}
	}
	FVector Forward = (FacingTarget - Origin).GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::ForwardVector;
	}
	const FVector Right(-Forward.Y, Forward.X, 0.f);
	OutFacing = FRotator(0.f, Forward.Rotation().Yaw, 0.f);
	const FVector GroupFront = HeavyWave->bUseOwnSpawnLocation
		                           ? Origin
		                           : Origin - Forward * HeavyWave->DistanceBehindCentreSpawn;

	// Front row: half the heavy tanks, the priority tanks, the other half (the priority tanks stand in the middle).
	const int32 HeavyLeft = Composition.HeavyTankCount / 2;
	TArray<ESovietCounterattackHeavySlot> FrontRow;
	FrontRow.Init(ESovietCounterattackHeavySlot::HeavyTank, HeavyLeft);
	for (int32 Index = 0; Index < Composition.PriorityTankCount; ++Index)
	{
		FrontRow.Add(ESovietCounterattackHeavySlot::PriorityTank);
	}
	for (int32 Index = HeavyLeft; Index < Composition.HeavyTankCount; ++Index)
	{
		FrontRow.Add(ESovietCounterattackHeavySlot::HeavyTank);
	}
	UNavigationSystemV1* const NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	UE_LOG(LogTemp, Display, TEXT("HEAVY_WAVE spawn: own location %s, origin %s, front %s, facing %s"),
	       HeavyWave->bUseOwnSpawnLocation ? TEXT("on") : TEXT("off"), *Origin.ToCompactString(),
	       *GroupFront.ToCompactString(), *FacingTarget.ToCompactString());
	const auto PlaceRow = [&](const int32 Count, const float Spacing, const FVector& RowCentre,
	                          const ESovietCounterattackHeavySlot* Kinds, const ESovietCounterattackHeavySlot Fill)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const ESovietCounterattackHeavySlot Kind = Kinds != nullptr ? Kinds[Index] : Fill;
			const float Lateral = (Index - (Count - 1) * 0.5f) * Spacing;
			OutLocations.Add(FindReachableSpawnSlot(NavSystem, Kind == ESovietCounterattackHeavySlot::Escort,
			                                        RowCentre, Right * Lateral, Forward, Spacing, GroupFront,
			                                        FacingTarget, Index, TEXT("HEAVY_WAVE"))
				+ FVector(0.f, 0.f, SpawnZLift));
			Slots.Add(Kind);
		}
	};
	PlaceRow(FrontRow.Num(), HeavyWave->TankSpacing, GroupFront, FrontRow.GetData(),
	         ESovietCounterattackHeavySlot::HeavyTank);
	PlaceRow(Composition.EscortSquadCount, HeavyWave->EscortSpacing,
	         GroupFront - Forward * HeavyWave->EscortRowDistance, nullptr, ESovietCounterattackHeavySlot::Escort);
	return Slots;
}

FVector USovietCounterattackMission::FindReachableSpawnSlot(UNavigationSystemV1* NavSystem, const bool bInfantry,
                                                            const FVector& RowCentre, const FVector& LateralOffset,
                                                            const FVector& Forward, const float Spacing,
                                                            const FVector& GroupFront, const FVector& FacingTarget,
                                                            const int32 SlotIndex, const TCHAR* LogTag) const
{
	using namespace SovietCounterattackHeavyWaveConstants;
	const FVector Desired = RowCentre + LateralOffset;
	const ANavigationData* const NavData = GetSpawnSlotNavData(NavSystem, bInfantry);
	const TCHAR* const KindName = bInfantry ? TEXT("squad") : TEXT("vehicle");
	FVector Anchor = GroupFront;
	if (not IsValid(NavData) || not ProjectHeavyWaveSlot(NavData, GroupFront, Anchor))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the spawn point " +
			GroupFront.ToCompactString() + " is not on the navmesh; move it onto open ground (" + LogTag + ").");
		return Desired;
	}
	if (FVector::Dist2D(Anchor, FacingTarget) <= AnchorPathTestMaxDistance)
	{
		FVector ProjectedFacing;
		if (not ProjectHeavyWaveSlot(NavData, FacingTarget, ProjectedFacing)
			|| not GetHasFullHeavyWavePath(NavSystem, NavData, Anchor, ProjectedFacing))
		{
			UE_LOG(LogTemp, Warning, TEXT("%s spawn point %s has no full %s path to its route %s"), LogTag,
			       *Anchor.ToCompactString(), KindName, *FacingTarget.ToCompactString());
		}
	}
	int32 Tries = 0;
	for (int32 Step = 0; Step < SlotForwardSteps; ++Step)
	{
		for (const float LateralScale : SlotLateralScales)
		{
			if (Step == 0 && LateralScale == 0.f && not LateralOffset.IsNearlyZero())
			{
				// The row centre itself belongs to the middle slot; keep the others apart.
				continue;
			}
			++Tries;
			const FVector Candidate = RowCentre + LateralOffset * LateralScale + Forward * (Step * Spacing);
			FVector Projected;
			if (ProjectHeavyWaveSlot(NavData, Candidate, Projected)
				&& GetHasFullHeavyWavePath(NavSystem, NavData, Projected, Anchor))
			{
				UE_LOG(LogTemp, Display, TEXT("%s slot %d (%s): wanted %s, placed %s after %d tr%s"), LogTag,
				       SlotIndex, KindName, *Desired.ToCompactString(), *Projected.ToCompactString(), Tries,
				       Tries == 1 ? TEXT("y") : TEXT("ies"));
				return Projected;
			}
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("%s slot %d (%s): nothing reachable near %s, placed at the spawn point %s"), LogTag,
	       SlotIndex, KindName, *Desired.ToCompactString(), *Anchor.ToCompactString());
	return Anchor;
}

void USovietCounterattackMission::HeavyWave_Spawn()
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	if (HeavyWave == nullptr || M_HeavyWave.bSpawned || M_Phase != EPhase::Waves)
	{
		return;
	}
	ARTSAsyncSpawner* const AsyncSpawner = FRTS_Statics::GetAsyncSpawner(GetMissionManagerChecked());
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no async spawner for the "
			"heavy wave.");
		return;
	}
	TArray<FVector> Locations;
	FRotator Facing;
	M_HeavyWave.SlotKinds = HeavyWave_BuildSlots(Locations, Facing);
	if (M_HeavyWave.SlotKinds.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the heavy wave has no units "
			"on this difficulty.");
		return;
	}
	M_HeavyWave.bSpawned = true;
	M_HeavyWave.SlotUnits.SetNum(M_HeavyWave.SlotKinds.Num());

	const int32 GroupId = M_NextGroupId++;
	FSovietCounterattackGroundGroup& Group = M_GroundGroups.AddDefaulted_GetRef();
	Group.GroupId = GroupId;
	Group.Spawn = ESovietCounterattackSpawn::Center;
	Group.WaveNumber = FMath::Max(1, M_SpawnedWaveCount);
	Group.bIsHeavyWave = true;
	for (int32 SlotIndex = 0; SlotIndex < M_HeavyWave.SlotKinds.Num(); ++SlotIndex)
	{
		Group.PendingSpawnKeys.Add(GroupId * SovietCounterattackHeavyWaveConstants::SpawnKeysPerGroup + SlotIndex);
	}

	TWeakObjectPtr<USovietCounterattackMission> WeakThis(this);
	for (int32 SlotIndex = 0; SlotIndex < M_HeavyWave.SlotKinds.Num(); ++SlotIndex)
	{
		const int32 SpawnKey = GroupId * SovietCounterattackHeavyWaveConstants::SpawnKeysPerGroup + SlotIndex;
		const auto OnSpawned = [WeakThis, GroupId, SpawnKey, SlotIndex](const FTrainingOption&, AActor* SpawnedActor,
		                                                                const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->HeavyWave_OnSlotSpawned(GroupId, SpawnKey, SlotIndex, SpawnedActor);
			}
		};
		const ESovietCounterattackHeavySlot Kind = M_HeavyWave.SlotKinds[SlotIndex];
		bool bQueued = false;
		if (Kind == ESovietCounterattackHeavySlot::Escort)
		{
			const FTrainingOption Escort(EAllUnitType::UNType_Squad, static_cast<uint8>(HeavyWave->EscortSquad));
			bQueued = AsyncSpawner->AsyncSpawnOptionAtLocation(Escort, Locations[SlotIndex], this, SpawnKey, OnSpawned,
			                                                   Facing);
		}
		else
		{
			const TSoftClassPtr<ATankMaster>& TankClass = Kind == ESovietCounterattackHeavySlot::PriorityTank
				                                              ? HeavyWave->PriorityTankClass
				                                              : HeavyWave->HeavyTankClass;
			// Exact classes (the regular variants), spawned for the AI player like the regular waves' units.
			bQueued = AsyncSpawner->AsyncSpawnClassAtLocation(
				TSoftClassPtr<AActor>(TankClass.ToSoftObjectPath()), FTrainingOption(), Locations[SlotIndex], this,
				SpawnKey, OnSpawned, Facing, RTSPlayers::FirstAIPlayer);
		}
		if (not bQueued)
		{
			HeavyWave_OnSlotSpawned(GroupId, SpawnKey, SlotIndex, nullptr);
		}
	}
	RTSFunctionLibrary::PrintString(FString::Printf(TEXT("Soviet counterattack: heavy wave spawning (%d units)"),
	                                                M_HeavyWave.SlotKinds.Num()));
}

void USovietCounterattackMission::HeavyWave_OnSlotSpawned(const int32 GroupId, const int32 SpawnKey,
                                                          const int32 SlotIndex, AActor* SpawnedActor)
{
	if (M_HeavyWave.SlotUnits.IsValidIndex(SlotIndex) && IsValid(SpawnedActor))
	{
		M_HeavyWave.SlotUnits[SlotIndex] = SpawnedActor;
	}
	OnGroundUnitSpawned(GroupId, SpawnKey, SpawnedActor);
}

void USovietCounterattackMission::HeavyWave_OnGroupReady(const FSovietCounterattackGroundGroup& Group)
{
	M_HeavyWave.bGroupReady = true;
	TArray<TWeakObjectPtr<AActor>> Ordered;
	for (int32 SlotIndex = 0; SlotIndex < M_HeavyWave.SlotUnits.Num(); ++SlotIndex)
	{
		AActor* const Unit = M_HeavyWave.SlotUnits[SlotIndex].Get();
		if (not IsValid(Unit))
		{
			continue;
		}
		Ordered.Add(Unit);
		ATankMaster* const Tank = Cast<ATankMaster>(Unit);
		const ESovietCounterattackHeavySlot Kind = M_HeavyWave.SlotKinds[SlotIndex];
		if (Kind == ESovietCounterattackHeavySlot::PriorityTank && not M_HeavyWave.PriorityTank.IsValid())
		{
			M_HeavyWave.PriorityTank = Tank;
		}
		else if (Kind == ESovietCounterattackHeavySlot::HeavyTank && not M_HeavyWave.HeavyTank.IsValid())
		{
			M_HeavyWave.HeavyTank = Tank;
		}
	}
	if (Ordered.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no heavy-wave unit spawned.");
		return;
	}
	// Slot order keeps the priority tanks in the middle of the tanks the formation is built from.
	OrderGroupAfterDelay(Ordered, Group.Spawn, Group.WaveNumber);
	HeavyWave_AddPriorityIcon();
	HeavyWave_TryStartPresentation();
}

TArray<AActor*> USovietCounterattackMission::GetHeavyWaveUnits() const
{
	TArray<AActor*> Units;
	for (const TWeakObjectPtr<AActor>& Unit : M_HeavyWave.SlotUnits)
	{
		if (RTSFunctionLibrary::RTSIsValidWeak(Unit))
		{
			Units.Add(Unit.Get());
		}
	}
	return Units;
}

// ------------------------------------------------------------------
// Priority tank marker
// ------------------------------------------------------------------

void USovietCounterattackMission::HeavyWave_AddPriorityIcon()
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	ATankMaster* const PriorityTank = M_HeavyWave.PriorityTank.Get();
	UWorld* const World = GetWorld();
	if (HeavyWave == nullptr || not IsValid(PriorityTank) || World == nullptr)
	{
		return;
	}
	const FName IconId(*FString::Printf(TEXT("SovietCounterattackHeavy_%u"), GetUniqueID()));
	M_HeavyWave.PriorityIconId = AddCustomMiniMapIconAttachedToActor(
		IconId, HeavyWave->PriorityTankIcon, PriorityTank->GetActorLocation(), PriorityTank, FRotator::ZeroRotator,
		true, FMinimapIconTextPayload());
	if (M_HeavyWave.PriorityIconId.IsNone())
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_HeavyWave.IconTimer, this,
	                                  &USovietCounterattackMission::HeavyWave_PollPriorityIcon,
	                                  SovietCounterattackHeavyWaveConstants::IconPollSeconds, true);
}

void USovietCounterattackMission::HeavyWave_PollPriorityIcon()
{
	if (not RTSFunctionLibrary::RTSIsValidWeak(M_HeavyWave.PriorityTank))
	{
		HeavyWave_RemovePriorityIcon();
	}
}

void USovietCounterattackMission::HeavyWave_RemovePriorityIcon()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_HeavyWave.IconTimer);
	}
	if (not M_HeavyWave.PriorityIconId.IsNone())
	{
		RemoveCustomMiniMapIcon(M_HeavyWave.PriorityIconId);
	}
	M_HeavyWave.PriorityIconId = NAME_None;
}

// ------------------------------------------------------------------
// Presentation: shot -> two info takeovers -> announcer line
// ------------------------------------------------------------------

void USovietCounterattackMission::HeavyWave_TryStartPresentation()
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	UWorld* const World = GetWorld();
	if (HeavyWave == nullptr || World == nullptr || M_Phase == EPhase::Done)
	{
		return;
	}
	const UInfoTakeoverSubsystem* const Takeovers = World->GetSubsystem<UInfoTakeoverSubsystem>();
	const bool bArrivalBusy = IsValid(M_ArrivalSession);
	const bool bTakeoverOpen = IsValid(Takeovers) && IsValid(Takeovers->GetActiveTakeover());
	const float Now = World->GetTimeSeconds();
	if (M_HeavyWave.WaitStartWorldSeconds < 0.f)
	{
		M_HeavyWave.WaitStartWorldSeconds = Now;
	}
	const bool bWaitedTooLong = Now - M_HeavyWave.WaitStartWorldSeconds > HeavyWave->MaxWaitForOtherCinematicSeconds;
	if ((bArrivalBusy || bTakeoverOpen) && not bWaitedTooLong)
	{
		World->GetTimerManager().SetTimer(M_HeavyWave.PresentationTimer, this,
		                                  &USovietCounterattackMission::HeavyWave_TryStartPresentation,
		                                  SovietCounterattackHeavyWaveConstants::PresentationPollSeconds, false);
		return;
	}
	const bool bShotStarted = HeavyWave->bShowCinematic && not bArrivalBusy && HeavyWave_StartCinematic();
	// Queued now: the takeover subsystem holds them while the shot has the screen, so they open right after it
	// (finished or skipped), or at once when there is no shot.
	HeavyWave_QueueInfoTakeovers();
	RTSFunctionLibrary::PrintString(FString::Printf(TEXT("Soviet counterattack: heavy wave shot %s, %d info takeovers"),
	                                                bShotStarted ? TEXT("playing") : TEXT("skipped"),
	                                                M_HeavyWave.QueuedInfoTakeovers));
	World->GetTimerManager().SetTimer(M_HeavyWave.PresentationTimer, this,
	                                  &USovietCounterattackMission::HeavyWave_PollVoiceLine,
	                                  SovietCounterattackHeavyWaveConstants::PresentationPollSeconds, true);
}

bool USovietCounterattackMission::HeavyWave_StartCinematic()
{
	using namespace SovietCounterattackHeavyWaveConstants;
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	UWorld* const World = GetWorld();
	ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	ATankMaster* const Subject = M_HeavyWave.PriorityTank.IsValid()
		                             ? M_HeavyWave.PriorityTank.Get()
		                             : M_HeavyWave.HeavyTank.Get();
	if (HeavyWave == nullptr || World == nullptr || not IsValid(PlayerController) || not IsValid(Subject))
	{
		return false;
	}
	ULevelSequence* const Sequence = HeavyWave->Sequence.LoadSynchronous();
	if (Sequence == nullptr)
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the heavy wave has no level "
			"sequence; no shot.");
		return false;
	}
	FMovieSceneSequencePlaybackSettings PlaybackSettings;
	// Pausing at the end reports OnFinished without an OnStop first, so the session sees a natural finish.
	PlaybackSettings.bPauseAtEnd = true;
	ALevelSequenceActor* SequenceActor = nullptr;
	ULevelSequencePlayer* const Player = ULevelSequencePlayer::CreateLevelSequencePlayer(
		World, Sequence, PlaybackSettings, SequenceActor);
	if (not IsValid(Player) || not IsValid(SequenceActor))
	{
		return false;
	}
	M_HeavyWave.SequenceActor = SequenceActor;
	Player->SetTimeRange(0.f, HeavyWave->CinematicSeconds);

	// Ahead of the group (towards the base, inside the map), beside and above it, pushing in over the shot.
	const FVector SubjectLocation = Subject->GetActorLocation();
	const FRotator Facing = Subject->GetActorRotation();
	const FVector Forward = FRotator(0.f, Facing.Yaw, 0.f).Vector();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
	M_HeavyWave.CameraStart = SubjectLocation + Forward * HeavyWave->CameraAhead + Right * HeavyWave->CameraSide
		+ FVector(0.f, 0.f, HeavyWave->CameraHeight);
	const FVector TowardsSubject = (SubjectLocation - M_HeavyWave.CameraStart).GetSafeNormal2D();
	M_HeavyWave.CameraEnd = M_HeavyWave.CameraStart + TowardsSubject * HeavyWave->CameraPushIn;

	FActorSpawnParameters CameraParams;
	CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CameraParams.ObjectFlags |= RF_Transient;
	M_HeavyWave.Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), M_HeavyWave.CameraStart,
	                                                     FRotator::ZeroRotator, CameraParams);
	if (not IsValid(M_HeavyWave.Camera))
	{
		HeavyWave_ClearCinematic();
		return false;
	}
	if (UCameraComponent* const CameraComponent = M_HeavyWave.Camera->GetCameraComponent())
	{
		CameraComponent->SetFieldOfView(HeavyWave->FieldOfView);
		CameraComponent->SetConstraintAspectRatio(false);
	}
	RevealAreaForSeconds(SubjectLocation, HeavyWave->RevealRadius, HeavyWave->CinematicSeconds + RevealExtraSeconds);
	// The mission timer is not part of the HUD the takeover hides.
	if (M_TimerWidget.IsValid() && M_TimerWidget->IsVisible())
	{
		M_HeavyWave.TimerVisibility = M_TimerWidget->GetVisibility();
		M_TimerWidget->SetVisibility(ESlateVisibility::Collapsed);
		M_HeavyWave.bHidTimer = true;
	}
	M_HeavyWave.CinematicStartWorldSeconds = World->GetTimeSeconds();
	HeavyWave_TickCamera();

	bool bStarted = false;
	M_HeavyWave.Session = OnCinematicTakeOverWithSkipping(Player, HeavyWave->bAllowSkipping, bStarted);
	if (not bStarted || not IsValid(M_HeavyWave.Session))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the heavy wave shot did not "
			"start.");
		M_HeavyWave.Session = nullptr;
		HeavyWave_ClearCinematic();
		return false;
	}
	M_HeavyWave.bCinematicPlaying = true;
	M_HeavyWave.Session->OnCompletedWithResult.AddDynamic(this, &USovietCounterattackMission::HeavyWave_OnSessionCompleted);
	PlayerController->SetViewTargetWithBlend(M_HeavyWave.Camera, 0.f);
	World->GetTimerManager().SetTimer(M_HeavyWave.CameraTimer, this, &USovietCounterattackMission::HeavyWave_TickCamera,
	                                  CameraTickSeconds, true);
	return true;
}

void USovietCounterattackMission::HeavyWave_TickCamera()
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	const UWorld* const World = GetWorld();
	if (HeavyWave == nullptr || World == nullptr || not IsValid(M_HeavyWave.Camera))
	{
		return;
	}
	const float Alpha = FMath::Clamp((World->GetTimeSeconds() - M_HeavyWave.CinematicStartWorldSeconds)
	                                 / FMath::Max(HeavyWave->CinematicSeconds, KINDA_SMALL_NUMBER), 0.f, 1.f);
	const FVector Location = FMath::Lerp(M_HeavyWave.CameraStart, M_HeavyWave.CameraEnd,
	                                     FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f));
	const AActor* const Subject = M_HeavyWave.PriorityTank.IsValid()
		                              ? static_cast<AActor*>(M_HeavyWave.PriorityTank.Get())
		                              : static_cast<AActor*>(M_HeavyWave.HeavyTank.Get());
	const FVector LookAt = (IsValid(Subject) ? GetHeavyWaveUnitLocation(Subject) : M_HeavyWave.CameraEnd)
		+ FVector(0.f, 0.f, SovietCounterattackHeavyWaveConstants::CameraLookLift);
	M_HeavyWave.Camera->SetActorLocationAndRotation(Location, (LookAt - Location).Rotation());
}

void USovietCounterattackMission::HeavyWave_OnSessionCompleted(const EMissionCinematicTakeOverResult Result)
{
	M_HeavyWave.CinematicResult = static_cast<int32>(Result) + 1;
	HeavyWave_ClearCinematic();
}

void USovietCounterattackMission::HeavyWave_ClearCinematic()
{
	using namespace SovietCounterattackHeavyWaveConstants;
	UWorld* const World = GetWorld();
	if (World != nullptr)
	{
		World->GetTimerManager().ClearTimer(M_HeavyWave.CameraTimer);
	}
	M_HeavyWave.bCinematicPlaying = false;
	UMissionCinematicTakeOverSession* const Session = M_HeavyWave.Session;
	M_HeavyWave.Session = nullptr;
	if (IsValid(Session))
	{
		Session->OnCompletedWithResult.RemoveAll(this);
		if (not Session->GetHasCompleted())
		{
			Session->RequestCancel();
		}
	}
	if (IsValid(M_HeavyWave.Camera))
	{
		ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
		if (IsValid(PlayerController) && PlayerController->GetViewTarget() == M_HeavyWave.Camera)
		{
			PlayerController->SetViewTargetWithBlend(PlayerController->GetPawn(), 0.f);
		}
		M_HeavyWave.Camera->SetLifeSpan(ActorLifeSpanAfterShot);
	}
	M_HeavyWave.Camera = nullptr;
	if (IsValid(M_HeavyWave.SequenceActor))
	{
		// The session may end inside this actor's player broadcast: let it go a moment later.
		M_HeavyWave.SequenceActor->SetLifeSpan(ActorLifeSpanAfterShot);
	}
	M_HeavyWave.SequenceActor = nullptr;
	if (M_HeavyWave.bHidTimer && M_TimerWidget.IsValid())
	{
		M_TimerWidget->SetVisibility(M_HeavyWave.TimerVisibility);
	}
	M_HeavyWave.bHidTimer = false;
}

void USovietCounterattackMission::HeavyWave_QueueInfoTakeovers()
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	if (HeavyWave == nullptr)
	{
		return;
	}
	// Each returns false when the player turned unit intel off (or the row is missing); then nothing is queued.
	if (M_HeavyWave.HeavyTank.IsValid() && not HeavyWave->HeavyTankInfoEntry.IsNone()
		&& ShowVehicleInfoTakeover(M_HeavyWave.HeavyTank.Get(), HeavyWave->HeavyTankInfoEntry))
	{
		++M_HeavyWave.QueuedInfoTakeovers;
	}
	if (M_HeavyWave.PriorityTank.IsValid() && not HeavyWave->PriorityTankInfoEntry.IsNone()
		&& ShowVehicleInfoTakeover(M_HeavyWave.PriorityTank.Get(), HeavyWave->PriorityTankInfoEntry))
	{
		++M_HeavyWave.QueuedInfoTakeovers;
	}
}

void USovietCounterattackMission::HeavyWave_PollVoiceLine()
{
	const USovietCounterattackHeavyWaveSettings* const HeavyWave = HeavyWave_GetSettings();
	UWorld* const World = GetWorld();
	if (HeavyWave == nullptr || World == nullptr || M_HeavyWave.bVoiceLinePlayed)
	{
		return;
	}
	const UInfoTakeoverSubsystem* const Takeovers = World->GetSubsystem<UInfoTakeoverSubsystem>();
	const bool bTakeoverPending = IsValid(Takeovers)
		&& (IsValid(Takeovers->GetActiveTakeover()) || Takeovers->GetQueuedTakeoverCount() > 0);
	if (M_HeavyWave.bCinematicPlaying || bTakeoverPending)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_HeavyWave.PresentationTimer);
	M_HeavyWave.bVoiceLinePlayed = true;
	if (HeavyWave->VoiceLine != nullptr)
	{
		PlayPortrait(HeavyWave->VoiceLinePortrait, HeavyWave->VoiceLine);
	}
}

void USovietCounterattackMission::HeavyWave_Clear()
{
	if (UWorld* const World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(M_HeavyWave.SpawnTimer);
		Timers.ClearTimer(M_HeavyWave.PresentationTimer);
	}
	HeavyWave_ClearCinematic();
	HeavyWave_RemovePriorityIcon();
	M_HeavyWave = FSovietCounterattackHeavyWaveRuntime();
}
