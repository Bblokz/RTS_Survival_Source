// Copyright (C) Bas Blokzijl - All rights reserved.
#include "EnemyBattalionMuster.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "EngineUtils.h"
#include "EnemyBattalionMusterData.h"
#include "TimerManager.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementShapesComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopVehicleRescue.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/UnitGroupMiniMapMarker.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogEnemyBattalionMuster, Log, All);

namespace EnemyBattalionMusterConstants
{
	constexpr float MinSecondsPerUnit = 5.f;
	constexpr float LaunchCheckIntervalSeconds = 2.f;
	constexpr float LossCheckIntervalSeconds = 2.f;
	// A battalion that never got this share of its units together does not count as destroyed.
	constexpr float LostBattalionShare = 0.5f;
	// Units added while the async spawner still loads count toward the battalion.
	constexpr int32 MaxUnitsWithoutData = 8;

	// Editor drawing.
	constexpr float SpawnPointRadius = 350.f;
	constexpr float SlotRadius = 300.f;
	constexpr float PathThickness = 8.f;
	constexpr float PathLiftZ = 150.f;
	constexpr float RingThickness = 4.f;
	constexpr float LeadInDashSize = 150.f;
	constexpr float FacingLength = 1500.f;
	constexpr float OriginLinkThickness = 1.5f;
	constexpr float DimmedBrightness = 0.6f;
}

namespace
{
	FVector LiftMusterPathPoint(const FVector& Point)
	{
		return Point + FVector(0.f, 0.f, EnemyBattalionMusterConstants::PathLiftZ);
	}
}

AEnemyBattalionMuster::AEnemyBattalionMuster()
{
	AttackFormation.MaxFormationWidth = 3;
	AttackFormation.FormationOffsetMultiplier = 1.2f;
	AttackCombatSupport.HelpOffsetRadiusMltMax = 1.2f;
	AttackCombatSupport.HelpOffsetRadiusMltMin = 1.f;
	AttackCombatSupport.MaxAttackTimeBeforeAdvancingToNextWayPoint = 30.f;
	AttackCombatSupport.MaxTriesFindNavPointForHelpOffset = 3;
	AttackCombatSupport.ProjectionScale = 1.f;
	// Heavy tanks are slow and some get stuck in rubble: the battalion moves on without them after a while.
	AttackCombatSupport.MaxStragglerWaitSeconds = 45.f;
	Minimap.bShowOnMinimap = true;
	// The KV-1 hexagon alone marks the battalion: a heading chevron under it would be hidden by the hexagon.
	Minimap.HeadingIcon = EMinimapIconType::None;
	Minimap.BadgeIcon = EMinimapIconType::HeavyTankBattalion;
#if WITH_EDITORONLY_DATA
	struct FConstructorStatics
	{
		ConstructorHelpers::FObjectFinderOptional<UTexture2D> MusterSprite;

		FConstructorStatics()
			: MusterSprite(TEXT("/Engine/EditorResources/S_TargetPoint"))
		{
		}
	};
	static FConstructorStatics ConstructorStatics;
	M_MusterSprite = ConstructorStatics.MusterSprite.Get();
#endif
}

void AEnemyBattalionMuster::BeginPlay()
{
	Super::BeginPlay();
	bM_HasOwner = MusterOnlyWhileAlive != nullptr;
	M_Owner = MusterOnlyWhileAlive.Get();
	if (bStartOnBeginPlay)
	{
		StartMuster();
	}
}

void AEnemyBattalionMuster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopTimers();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_MinimapTimerHandle);
	}
	RemoveAllMinimapMarkers();
	M_MusteringUnits.Empty();
	Super::EndPlay(EndPlayReason);
}

// ------------------------------------------------------------------
// Start / stop
// ------------------------------------------------------------------

void AEnemyBattalionMuster::StartMuster()
{
	if (bM_IsRunning || bM_IsStoppedForGood || not GetIsValidMusterData())
	{
		return;
	}
	if (not GetIsOwnerAlive())
	{
		UE_LOG(LogEnemyBattalionMuster, Display, TEXT("BATTALION_MUSTER %s: its owner is already destroyed; no units."),
		       *MusterId.ToString());
		bM_IsStoppedForGood = true;
		return;
	}
	bM_IsRunning = true;
	UE_LOG(LogEnemyBattalionMuster, Display, TEXT("BATTALION_MUSTER %s: started, first unit in %.0f s."),
	       *MusterId.ToString(), MusterData->FirstUnitDelaySeconds);
	WaitForEnemyAI(MusterData->FirstUnitDelaySeconds);
}

void AEnemyBattalionMuster::StopMuster()
{
	bM_IsRunning = false;
	CancelWaitForEnemyAI();
	StopTimers();
}

void AEnemyBattalionMuster::StopTimers()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AddUnitTimerHandle);
		World->GetTimerManager().ClearTimer(M_LaunchCheckTimerHandle);
		World->GetTimerManager().ClearTimer(M_NextBattalionTimerHandle);
	}
}

int32 AEnemyBattalionMuster::StartAllBattalionMusters(const UObject* WorldContextObject)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return 0;
	}
	int32 MustersStarted = 0;
	for (TActorIterator<AEnemyBattalionMuster> It(World); It; ++It)
	{
		if (not IsValid(*It) || It->bM_IsRunning)
		{
			continue;
		}
		It->StartMuster();
		MustersStarted += It->bM_IsRunning ? 1 : 0;
	}
	return MustersStarted;
}

void AEnemyBattalionMuster::OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	if (not bM_IsRunning)
	{
		return;
	}
	M_EnemyController = EnemyController;
	M_Difficulty = Difficulty;
	const FEnemyBattalionMusterLevel& Level = MusterData->GetLevelForDifficulty(Difficulty);
	if (Level.UnitOptions.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Battalion muster " + MusterId.ToString() + ": " + MusterData->GetName() +
			" has no unit options for " + UEnum::GetValueAsString(Difficulty) + "; it adds nothing.");
		StopMuster();
		return;
	}
	const float Period = FMath::Max(Level.SecondsPerAddedUnit, EnemyBattalionMusterConstants::MinSecondsPerUnit);
	UE_LOG(LogEnemyBattalionMuster, Display,
	       TEXT("BATTALION_MUSTER %s: %s, one unit every %.0f s, battalion of %d, %d unit type(s)."),
	       *MusterId.ToString(), *UEnum::GetValueAsString(Difficulty), Period, Level.MaxUnits,
	       Level.UnitOptions.Num());
	TryAddUnit();
	StartAddUnitTimer();
}

void AEnemyBattalionMuster::OnEnemyAINeverReady()
{
	StopMuster();
}

bool AEnemyBattalionMuster::GetIsValidMusterData() const
{
	if (IsValid(MusterData))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Battalion muster " + GetName() + " has no MusterData asset; it adds no units.");
	return false;
}

bool AEnemyBattalionMuster::GetIsValidEnemyController() const
{
	if (M_EnemyController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Battalion muster " + GetName() + " has no enemy controller.");
	return false;
}

bool AEnemyBattalionMuster::GetIsOwnerAlive() const
{
	// A destroyed owner is nulled by garbage collection, so whether one was set is remembered at BeginPlay.
	if (not bM_HasOwner)
	{
		return true;
	}
	return RTSFunctionLibrary::RTSIsValid(M_Owner.Get());
}

int32 AEnemyBattalionMuster::GetMaxUnits() const
{
	if (not IsValid(MusterData))
	{
		return EnemyBattalionMusterConstants::MaxUnitsWithoutData;
	}
	return FMath::Max(1, MusterData->GetLevelForDifficulty(M_Difficulty).MaxUnits);
}

int32 AEnemyBattalionMuster::GetMusteringUnitCount() const
{
	int32 Count = 0;
	for (const FEnemyBattalionMusterUnit& MusterUnit : M_MusteringUnits)
	{
		Count += UEnemyFallbackSubsystem::GetIsUnitActorAlive(MusterUnit.Unit.Get()) ? 1 : 0;
	}
	return Count;
}

// ------------------------------------------------------------------
// Adding units
// ------------------------------------------------------------------

void AEnemyBattalionMuster::StartAddUnitTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not bM_IsRunning || not GetIsValidMusterData())
	{
		return;
	}
	float Period = MusterData->GetLevelForDifficulty(M_Difficulty).SecondsPerAddedUnit;
	if (bM_HasLostBattalion)
	{
		Period *= MusterData->NextBattalionPeriodMultiplier;
	}
	World->GetTimerManager().SetTimer(M_AddUnitTimerHandle, this, &AEnemyBattalionMuster::OnAddUnitTimer,
	                                  FMath::Max(Period, EnemyBattalionMusterConstants::MinSecondsPerUnit), true);
}

void AEnemyBattalionMuster::CheckLostAtMuster()
{
	const int32 Needed = FMath::CeilToInt32(GetMaxUnits() * EnemyBattalionMusterConstants::LostBattalionShare);
	M_MostGathered = FMath::Max(M_MostGathered, M_MusteringUnits.Num());
	if (not M_MusteringUnits.IsEmpty() || M_PendingSpawns > 0 || M_MostGathered < Needed)
	{
		return;
	}
	M_MostGathered = 0;
	if (bM_HasLostBattalion)
	{
		return;
	}
	bM_HasLostBattalion = true;
	UE_LOG(LogEnemyBattalionMuster, Display, TEXT("BATTALION_MUSTER %s: destroyed at the muster; the next is slower."),
	       *MusterId.ToString());
	StartAddUnitTimer();
}

void AEnemyBattalionMuster::OnAddUnitTimer()
{
	if (not bM_IsRunning)
	{
		return;
	}
	TryAddUnit();
}

void AEnemyBattalionMuster::TryAddUnit()
{
	if (not GetIsOwnerAlive())
	{
		UE_LOG(LogEnemyBattalionMuster, Display,
		       TEXT("BATTALION_MUSTER %s: owner destroyed; no more units (%d stay at the muster)."),
		       *MusterId.ToString(), GetMusteringUnitCount());
		bM_IsStoppedForGood = true;
		StopMuster();
		return;
	}
	PruneMusteringUnits();
	CheckLostAtMuster();
	if (M_MusteringUnits.Num() + M_PendingSpawns >= GetMaxUnits())
	{
		// Full (or the last units are still loading): wait for the launch.
		EnsureLaunchCheckTimer();
		return;
	}
	FTrainingOption Option;
	ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not TryPickUnitOption(Option) || not IsValid(AsyncSpawner) || not GetIsValidEnemyController())
	{
		return;
	}
	// Beside a quay the ground around the spawn point can be a harbour bed no way leads out of.
	const FVector SpawnLocation = FCoopVehicleRescue::FindMusterSpawn(*this);
	const FVector SlotLocation = GetSlotLocation(GetFreeSlotIndex());
	const FRotator SpawnRotation(0.f, (SlotLocation - SpawnLocation).Rotation().Yaw, 0.f);
	++M_PendingSpawns;
	const TSharedRef<bool> bResolved = MakeShared<bool>(false);
	const TWeakObjectPtr<AEnemyBattalionMuster> WeakThis(this);
	auto OnSpawned = [WeakThis, bResolved](const FTrainingOption& SpawnedOption, AActor* SpawnedActor, const int32)
	{
		if (*bResolved)
		{
			return;
		}
		*bResolved = true;
		if (not WeakThis.IsValid())
		{
			return;
		}
		if (IsValid(SpawnedActor))
		{
			WeakThis->OnUnitSpawned(SpawnedActor);
			return;
		}
		WeakThis->OnUnitFailedToSpawn(SpawnedOption);
	};
	const bool bStarted = AsyncSpawner->AsyncSpawnOptionAtLocation(Option, SpawnLocation, this, M_SpawnedUnitCount,
	                                                               OnSpawned, SpawnRotation,
	                                                               M_EnemyController->GetSpawnOwnerOverride());
	if (not bStarted && not *bResolved)
	{
		*bResolved = true;
		OnUnitFailedToSpawn(Option);
	}
}

bool AEnemyBattalionMuster::TryPickUnitOption(FTrainingOption& OutOption) const
{
	const TArray<FEnemyPlacementUnit>& Options = MusterData->GetLevelForDifficulty(M_Difficulty).UnitOptions;
	TArray<FEnemyPlacementUnit> SetOptions;
	for (const FEnemyPlacementUnit& Option : Options)
	{
		if (Option.GetIsSet())
		{
			SetOptions.Add(Option);
		}
	}
	if (SetOptions.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Battalion muster " + MusterId.ToString() + ": no unit option is set for " +
			UEnum::GetValueAsString(M_Difficulty) + ".");
		return false;
	}
	OutOption = SetOptions[FMath::RandHelper(SetOptions.Num())].ToTrainingOption();
	return true;
}

FVector AEnemyBattalionMuster::GetNextSpawnLocation()
{
	const TArray<FVector> WorldSpawnPoints = GetWorldPoints(SpawnPoints);
	if (WorldSpawnPoints.IsEmpty())
	{
		return GetActorLocation();
	}
	// No spread: the last unit left long ago, and beside a quay a spread one appears in the water.
	const int32 PointIndex = M_NextSpawnPointIndex % WorldSpawnPoints.Num();
	++M_NextSpawnPointIndex;
	return WorldSpawnPoints[PointIndex];
}

void AEnemyBattalionMuster::OnUnitSpawned(AActor* SpawnedUnit)
{
	M_PendingSpawns = FMath::Max(0, M_PendingSpawns - 1);
	++M_SpawnedUnitCount;
	if (M_EnemyController.IsValid())
	{
		M_EnemyController->LogSpawnedUnitOwnerMismatch(SpawnedUnit);
	}
	PruneMusteringUnits();
	FEnemyBattalionMusterUnit MusterUnit;
	MusterUnit.Unit = SpawnedUnit;
	MusterUnit.SlotIndex = GetFreeSlotIndex();
	M_MusteringUnits.Add(MusterUnit);
	M_MostGathered = FMath::Max(M_MostGathered, M_MusteringUnits.Num());
	SendUnitToSlot(SpawnedUnit, MusterUnit.SlotIndex);
	UE_LOG(LogEnemyBattalionMuster, Display, TEXT("BATTALION_MUSTER %s: added %s (slot %d), %d/%d gathering."),
	       *MusterId.ToString(), *SpawnedUnit->GetName(), MusterUnit.SlotIndex, M_MusteringUnits.Num(),
	       GetMaxUnits());
	if (M_MusteringUnits.Num() >= GetMaxUnits())
	{
		EnsureLaunchCheckTimer();
	}
}

void AEnemyBattalionMuster::OnUnitFailedToSpawn(const FTrainingOption& Option)
{
	M_PendingSpawns = FMath::Max(0, M_PendingSpawns - 1);
	RTSFunctionLibrary::ReportError("Battalion muster " + MusterId.ToString() + " could not spawn " +
		Option.GetDisplayName() + "; the enemy player may have no Blueprint for it.");
}

void AEnemyBattalionMuster::PruneMusteringUnits()
{
	M_MusteringUnits.RemoveAll([](const FEnemyBattalionMusterUnit& MusterUnit)
	{
		return not UEnemyFallbackSubsystem::GetIsUnitActorAlive(MusterUnit.Unit.Get());
	});
}

int32 AEnemyBattalionMuster::GetFreeSlotIndex() const
{
	TSet<int32> UsedSlots;
	for (const FEnemyBattalionMusterUnit& MusterUnit : M_MusteringUnits)
	{
		UsedSlots.Add(MusterUnit.SlotIndex);
	}
	int32 SlotIndex = 0;
	while (UsedSlots.Contains(SlotIndex))
	{
		++SlotIndex;
	}
	return SlotIndex;
}

FVector AEnemyBattalionMuster::GetSlotLocation(const int32 SlotIndex) const
{
	const int32 UnitsPerRow = FMath::Max(1, Formation.UnitsPerRow);
	const int32 RowCount = FMath::DivideAndRoundUp(FMath::Max(GetMaxUnits(), SlotIndex + 1), UnitsPerRow);
	const int32 Row = SlotIndex / UnitsPerRow;
	const int32 Column = SlotIndex % UnitsPerRow;
	// The formation is centred on MusterPoint; row 0 is the front row, on the FacingYaw side.
	const float Forward = ((RowCount - 1) * 0.5f - Row) * Formation.SlotSpacing;
	const float Right = (Column - (UnitsPerRow - 1) * 0.5f) * Formation.SlotSpacing;
	const FRotator Facing(0.f, Formation.FacingYaw, 0.f);
	const FVector WorldMusterPoint = GetActorTransform().TransformPosition(MusterPoint);
	const FVector Desired = WorldMusterPoint + Facing.RotateVector(FVector(Forward, Right, 0.f));
	return EnemyPlacement::ProjectToNavigationIfPossible(GetWorld(), Desired);
}

TArray<FVector> AEnemyBattalionMuster::BuildApproachRoute(const FVector& From, const FVector& SlotLocation) const
{
	TArray<FVector> Route;
	FVector Previous = From;
	TArray<FVector> Targets = GetWorldPoints(ApproachWaypoints);
	Targets.Add(SlotLocation);
	for (const FVector& Target : Targets)
	{
		// No staging point: these are drive legs, not an attack.
		Route.Append(FEnemyAttackRoute::BuildLeggedRoute(this, Previous, Target,
		                                                 EnemyAttackRouteConstants::DefaultMaxLegLength, 0.f));
		Previous = Target;
	}
	return Route;
}

void AEnemyBattalionMuster::SendUnitToSlot(AActor* Unit, const int32 SlotIndex) const
{
	ICommands* Commands = Cast<ICommands>(Unit);
	if (Commands == nullptr)
	{
		RTSFunctionLibrary::ReportError("Battalion muster " + MusterId.ToString() + ": " + Unit->GetName() +
			" takes no commands; it stays at the spawn point.");
		return;
	}
	const FVector SlotLocation = GetSlotLocation(SlotIndex);
	const TArray<FVector> Route = BuildApproachRoute(Unit->GetActorLocation(), SlotLocation);
	const FRotator Facing(0.f, Formation.FacingYaw, 0.f);
	for (int32 Index = 0; Index < Route.Num(); ++Index)
	{
		const bool bIsFirst = Index == 0;
		const bool bIsLast = Index == Route.Num() - 1;
		const FRotator LegRotation = bIsLast
			                             ? Facing
			                             : FRotator(0.f, (Route[Index] - (bIsFirst
				                                                  ? Unit->GetActorLocation()
				                                                  : Route[Index - 1])).Rotation().Yaw, 0.f);
		// The first move replaces whatever the unit does; the rest queue behind it.
		Commands->MoveToLocation(Route[Index], bIsFirst, LegRotation, bIsLast);
	}
}

// ------------------------------------------------------------------
// Launch
// ------------------------------------------------------------------

void AEnemyBattalionMuster::EnsureLaunchCheckTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_LaunchCheckTimerHandle))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_LaunchCheckTimerHandle, this, &AEnemyBattalionMuster::CheckLaunch,
	                                  EnemyBattalionMusterConstants::LaunchCheckIntervalSeconds, true);
}

void AEnemyBattalionMuster::CheckLaunch()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	if (not GetIsOwnerAlive())
	{
		TryAddUnit();
		return;
	}
	PruneMusteringUnits();
	if (M_MusteringUnits.Num() < GetMaxUnits())
	{
		// A unit died on the way or at the muster: the add timer replaces it first.
		M_FullSinceSeconds = -1.0;
		World->GetTimerManager().ClearTimer(M_LaunchCheckTimerHandle);
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	if (M_FullSinceSeconds < 0.0)
	{
		M_FullSinceSeconds = NowSeconds;
	}
	if (GetHaveAllUnitsArrived())
	{
		LaunchBattalion(false);
		return;
	}
	if (NowSeconds - M_FullSinceSeconds >= MusterData->MaxWaitForArrivalsSeconds)
	{
		LaunchBattalion(true);
	}
}

bool AEnemyBattalionMuster::GetHasUnitArrived(const FEnemyBattalionMusterUnit& MusterUnit) const
{
	const AActor* Unit = MusterUnit.Unit.Get();
	if (not IsValid(Unit))
	{
		return false;
	}
	const float Distance = FVector::Dist2D(Unit->GetActorLocation(), GetSlotLocation(MusterUnit.SlotIndex));
	return Distance <= Formation.ArrivalRadius;
}

bool AEnemyBattalionMuster::GetHaveAllUnitsArrived() const
{
	for (const FEnemyBattalionMusterUnit& MusterUnit : M_MusteringUnits)
	{
		if (not GetHasUnitArrived(MusterUnit))
		{
			return false;
		}
	}
	return true;
}

void AEnemyBattalionMuster::LaunchBattalion(const bool bOnlyArrivedUnits)
{
	UWorld* World = GetWorld();
	FVector HQLocation;
	if (not IsValid(World) || not GetIsValidEnemyController() || not FEnemyAttackRoute::FindPlayerHQLocation(
		this, HQLocation, FRTSPlayers::HasMatchRoles() ? FMath::RandBool() : 0, GetEnemyPlayer()))
	{
		// No HQ (yet): keep waiting at the muster; the check runs again.
		return;
	}
	TArray<AActor*> Units;
	for (int32 Index = M_MusteringUnits.Num() - 1; Index >= 0; --Index)
	{
		const FEnemyBattalionMusterUnit& MusterUnit = M_MusteringUnits[Index];
		if (bOnlyArrivedUnits && not GetHasUnitArrived(MusterUnit))
		{
			// Late: it keeps its slot and joins the next battalion.
			continue;
		}
		Units.Add(MusterUnit.Unit.Get());
		M_MusteringUnits.RemoveAt(Index);
	}
	World->GetTimerManager().ClearTimer(M_LaunchCheckTimerHandle);
	M_FullSinceSeconds = -1.0;
	if (Units.IsEmpty())
	{
		return;
	}
	const TArray<FVector> LeadIn = GetWorldPoints(AttackLeadInPoints);
	const int32 UnitsSent = M_EnemyController->SendUnitsToAttackLocation(
		Units, HQLocation, AttackCombatSupport, AttackFormation.MaxFormationWidth,
		AttackFormation.FormationOffsetMultiplier, LeadIn);
	++M_LaunchedBattalionCount;
	UE_LOG(LogEnemyBattalionMuster, Display,
	       TEXT("BATTALION_MUSTER %s: battalion %d attacks the HQ at %s with %d unit(s)%s; %d late unit(s) stay."),
	       *MusterId.ToString(), M_LaunchedBattalionCount, *HQLocation.ToCompactString(), UnitsSent,
	       bOnlyArrivedUnits ? TEXT(" (arrival wait over)") : TEXT(""), M_MusteringUnits.Num());
	if (Minimap.bShowOnMinimap)
	{
		AddMinimapMarker(Units, LeadIn.IsEmpty() ? HQLocation : LeadIn[0]);
	}
	WaitForBattalionLoss(Units);
	OnBattalionLaunched.Broadcast(this, Units);
}

// ------------------------------------------------------------------
// Next battalion
// ------------------------------------------------------------------

void AEnemyBattalionMuster::WaitForBattalionLoss(const TArray<AActor*>& Units)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	M_AttackingUnits.Reset();
	M_AttackingUnits.Append(Units);
	M_LaunchedAtSeconds = World->GetTimeSeconds();
	M_MostGathered = 0;
	World->GetTimerManager().ClearTimer(M_AddUnitTimerHandle);
	World->GetTimerManager().SetTimer(M_NextBattalionTimerHandle, this, &AEnemyBattalionMuster::CheckBattalionLoss,
	                                  EnemyBattalionMusterConstants::LossCheckIntervalSeconds, true);
}

void AEnemyBattalionMuster::CheckBattalionLoss()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidMusterData())
	{
		return;
	}
	M_AttackingUnits.RemoveAll([](const TWeakObjectPtr<AActor>& Unit)
	{
		return not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit.Get());
	});
	const bool bWaitedTooLong =
		World->GetTimeSeconds() - M_LaunchedAtSeconds >= MusterData->MaxSecondsUntilNextBattalion;
	if (not M_AttackingUnits.IsEmpty() && not bWaitedTooLong)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_NextBattalionTimerHandle);
	bM_HasLostBattalion = true;
	UE_LOG(LogEnemyBattalionMuster, Display, TEXT("BATTALION_MUSTER %s: battalion %d %s; the next one gathers, slower."),
	       *MusterId.ToString(), M_LaunchedBattalionCount,
	       M_AttackingUnits.IsEmpty() ? TEXT("destroyed") : TEXT("still fights but took too long"));
	StartAddUnitTimer();
}

// ------------------------------------------------------------------
// Minimap
// ------------------------------------------------------------------

void AEnemyBattalionMuster::AddMinimapMarker(const TArray<AActor*>& Units, const FVector& FirstTarget)
{
	FEnemyWaveSpawnerMinimapMarker Marker;
	for (AActor* Unit : Units)
	{
		if (IsValid(Unit))
		{
			Marker.Units.Add(Unit);
		}
	}
	if (not RTSUnitGroupMiniMapMarker::UpdateFromUnits(Marker.Units, Marker.Location, Marker.HeadingAnchor,
	                                                   Marker.HeadingYaw))
	{
		return;
	}
	Marker.HeadingAnchor = Marker.Location;
	Marker.HeadingYaw = (FirstTarget - Marker.Location).Rotation().Yaw;
	const FString IdBase = MusterId.IsNone() ? GetName() : MusterId.ToString();
	Marker.IconId = FName(*FString::Printf(TEXT("BattalionMuster_%s_%d"), *IdBase, M_NextMarkerIndex++));
	RTSUnitGroupMiniMapMarker::AddIcons(this, Marker.IconId, Marker.Location, Marker.HeadingYaw, Minimap.HeadingIcon,
	                                    Minimap.BadgeIcon);
	M_MinimapMarkers.Add(Marker);
	EnsureMinimapTimer();
}

void AEnemyBattalionMuster::EnsureMinimapTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_MinimapTimerHandle))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_MinimapTimerHandle, this, &AEnemyBattalionMuster::UpdateMinimapMarkers,
	                                  RTSUnitGroupMiniMapMarker::UpdateIntervalSeconds, true);
}

void AEnemyBattalionMuster::UpdateMinimapMarkers()
{
	for (int32 MarkerIndex = M_MinimapMarkers.Num() - 1; MarkerIndex >= 0; --MarkerIndex)
	{
		FEnemyWaveSpawnerMinimapMarker& Marker = M_MinimapMarkers[MarkerIndex];
		if (RTSUnitGroupMiniMapMarker::UpdateFromUnits(Marker.Units, Marker.Location, Marker.HeadingAnchor,
		                                               Marker.HeadingYaw))
		{
			RTSUnitGroupMiniMapMarker::MoveIcons(this, Marker.IconId, Marker.Location, Marker.HeadingYaw);
			continue;
		}
		RTSUnitGroupMiniMapMarker::RemoveIcons(this, Marker.IconId);
		M_MinimapMarkers.RemoveAt(MarkerIndex);
	}
	if (M_MinimapMarkers.IsEmpty())
	{
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_MinimapTimerHandle);
		}
	}
}

void AEnemyBattalionMuster::RemoveAllMinimapMarkers()
{
	for (const FEnemyWaveSpawnerMinimapMarker& Marker : M_MinimapMarkers)
	{
		RTSUnitGroupMiniMapMarker::RemoveIcons(this, Marker.IconId);
	}
	M_MinimapMarkers.Empty();
}

// ------------------------------------------------------------------
// Editor
// ------------------------------------------------------------------

FColor AEnemyBattalionMuster::GetPlacementColor() const
{
	return EnemyPlacementColors::AttackWave;
}

FString AEnemyBattalionMuster::GetPlacementKindName() const
{
	return TEXT("BATTALION MUSTER");
}

UTexture2D* AEnemyBattalionMuster::GetEditorSpriteTexture() const
{
#if WITH_EDITORONLY_DATA
	return M_MusterSprite;
#else
	return nullptr;
#endif
}

FString AEnemyBattalionMuster::GetConfigurationProblem() const
{
	if (MusterData == nullptr)
	{
		return TEXT("no muster data asset");
	}
	if (SpawnPoints.IsEmpty())
	{
		return TEXT("no spawn points");
	}
	return FString();
}

void AEnemyBattalionMuster::BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemyBattalionMusterConstants;
	const FColor Color = GetPlacementColor();
	const FColor Dimmed = EnemyPlacementColors::GetDimmed(Color, DimmedBrightness);
	const TArray<FVector> WorldSpawnPoints = GetWorldPoints(SpawnPoints);
	for (const FVector& SpawnPoint : WorldSpawnPoints)
	{
		OutSummary.Spheres.Emplace(SpawnPointRadius, SpawnPoint, FLinearColor(Color));
		OutDetail.Lines.Emplace(GetActorLocation(), SpawnPoint, Color, OriginLinkThickness);
	}
	// Approach path: spawn -> waypoints -> muster point.
	FVector Previous = WorldSpawnPoints.IsEmpty() ? GetActorLocation() : WorldSpawnPoints[0];
	TArray<FVector> Path = GetWorldPoints(ApproachWaypoints);
	const FVector WorldMusterPoint = GetActorTransform().TransformPosition(MusterPoint);
	Path.Add(WorldMusterPoint);
	for (const FVector& Point : Path)
	{
		OutSummary.ArrowLines.Emplace(LiftMusterPathPoint(Previous), LiftMusterPathPoint(Point), Dimmed);
		OutSummary.Lines.Emplace(LiftMusterPathPoint(Previous), LiftMusterPathPoint(Point), Dimmed, PathThickness);
		Previous = Point;
	}
	// The slots of the largest battalion of any difficulty.
	int32 MaxSlots = MaxUnitsWithoutData;
	if (IsValid(MusterData))
	{
		MaxSlots = FMath::Max(FMath::Max(MusterData->NewToRTS.MaxUnits, MusterData->Normal.MaxUnits),
		                      FMath::Max(MusterData->Hard.MaxUnits, MusterData->Brutal.MaxUnits));
	}
	const int32 UnitsPerRow = FMath::Max(1, Formation.UnitsPerRow);
	const int32 RowCount = FMath::DivideAndRoundUp(MaxSlots, UnitsPerRow);
	const FRotator Facing(0.f, Formation.FacingYaw, 0.f);
	for (int32 SlotIndex = 0; SlotIndex < MaxSlots; ++SlotIndex)
	{
		const float Forward = ((RowCount - 1) * 0.5f - SlotIndex / UnitsPerRow) * Formation.SlotSpacing;
		const float Right = (SlotIndex % UnitsPerRow - (UnitsPerRow - 1) * 0.5f) * Formation.SlotSpacing;
		OutSummary.AddCircle(WorldMusterPoint + Facing.RotateVector(FVector(Forward, Right, 0.f)), SlotRadius, Color,
		                     RingThickness);
	}
	OutSummary.ArrowLines.Emplace(LiftMusterPathPoint(WorldMusterPoint),
	                              LiftMusterPathPoint(WorldMusterPoint + Facing.Vector() * FacingLength),
	                              EnemyPlacementColors::Facing);
	Previous = WorldMusterPoint;
	for (const FVector& LeadIn : GetWorldPoints(AttackLeadInPoints))
	{
		OutSummary.DashedLines.Emplace(LiftMusterPathPoint(Previous), LiftMusterPathPoint(LeadIn), Color,
		                               LeadInDashSize);
		Previous = LeadIn;
	}
}
