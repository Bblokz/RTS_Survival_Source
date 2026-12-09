// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MissionDivisionEntryDirector.h"

#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "MissionDivisionEntryPoint.h"
#include "MissionDivisionOutcomeRules.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/Enemy/ItemSites/EnemyDivisionArmySpawner.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

UMissionDivisionEntryDirector::UMissionDivisionEntryDirector()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UMissionDivisionEntryDirector* UMissionDivisionEntryDirector::Get(const UObject* WorldContextObject)
{
	// Silent lookup: maps without a mission manager are normal here, and UI polls this.
	if (not IsValid(WorldContextObject))
	{
		return nullptr;
	}

	const AMissionManager* MissionManager = Cast<AMissionManager>(
		UGameplayStatics::GetActorOfClass(WorldContextObject, AMissionManager::StaticClass()));
	return IsValid(MissionManager) ? MissionManager->GetDivisionEntryDirector() : nullptr;
}

void UMissionDivisionEntryDirector::InitDivisionEntries(const FMissionDivisionEntrySettings& Settings)
{
	if (bM_IsInitialised)
	{
		return;
	}

	bM_IsInitialised = true;
	M_Settings = Settings;
	if (not M_Settings.bEnableDivisionEntries)
	{
		return;
	}

	BuildArrivalSchedule(GatherEnteringDivisions());
	if (M_Arrivals.IsEmpty())
	{
		return;
	}

	BindToWorldMissionResultReporting();
	OnArrivalsChanged.Broadcast();
	if (M_Settings.ClockStart == EMissionDivisionClockStart::OnMissionStart)
	{
		StartDivisionClock();
	}
}

TArray<FWorldMissionEnteringDivision> UMissionDivisionEntryDirector::GatherEnteringDivisions() const
{
	TArray<FWorldMissionEnteringDivision> Divisions;
	const URTSGameInstance* GameInstance = Cast<URTSGameInstance>(GetWorld() ? GetWorld()->GetGameInstance() : nullptr);
	const bool bIsCampaignOperation = IsValid(GameInstance) && GameInstance->GetWorldMissionContext().GetIsCampaignOperation();
	if (bIsCampaignOperation)
	{
		Divisions = GameInstance->GetWorldMissionContext().EnteringDivisions;
	}
#if WITH_EDITOR
	else
	{
		Divisions = M_Settings.EditorTestDivisions;
	}
#endif

	Divisions.RemoveAll([](const FWorldMissionEnteringDivision& Division)
	{
		return Division.Army.GetUnitCount() <= 0;
	});
	return Divisions;
}

TArray<AMissionDivisionEntryPoint*> UMissionDivisionEntryDirector::GatherEntryPoints() const
{
	TArray<AMissionDivisionEntryPoint*> EntryPoints;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return EntryPoints;
	}

	for (TActorIterator<AMissionDivisionEntryPoint> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			EntryPoints.Add(*It);
		}
	}

	EntryPoints.Sort([](const AMissionDivisionEntryPoint& A, const AMissionDivisionEntryPoint& B)
	{
		if (A.GetEntryOrder() != B.GetEntryOrder())
		{
			return A.GetEntryOrder() < B.GetEntryOrder();
		}

		return A.GetName() < B.GetName();
	});
	return EntryPoints;
}

int32 UMissionDivisionEntryDirector::GetAssignmentSeed() const
{
	const URTSGameInstance* GameInstance = Cast<URTSGameInstance>(GetWorld() ? GetWorld()->GetGameInstance() : nullptr);
	if (not IsValid(GameInstance) || not GameInstance->GetWorldMissionContext().GetIsCampaignOperation())
	{
		return 0;
	}

	return GameInstance->GetWorldMissionContext().OperationSeed;
}

void UMissionDivisionEntryDirector::BuildArrivalSchedule(const TArray<FWorldMissionEnteringDivision>& Divisions)
{
	if (Divisions.IsEmpty())
	{
		return;
	}

	const TArray<AMissionDivisionEntryPoint*> EntryPoints = GatherEntryPoints();
	if (EntryPoints.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_DIVISION_ENTRY %d divisions should enter this map, but it has no ")
		       TEXT("AMissionDivisionEntryPoint; none enters."), Divisions.Num());
		return;
	}

	// Round robin in arrival order; a campaign seed picks which entry point the first division uses, so the same
	// operation always plays the same way while different operations vary.
	const int32 FirstEntryIndex = FMath::Abs(GetAssignmentSeed()) % EntryPoints.Num();
	for (int32 DivisionIndex = 0; DivisionIndex < Divisions.Num(); ++DivisionIndex)
	{
		AMissionDivisionEntryPoint* EntryPoint = EntryPoints[(FirstEntryIndex + DivisionIndex) % EntryPoints.Num()];
		FMissionDivisionArrival& Arrival = M_Arrivals.AddDefaulted_GetRef();
		Arrival.Division = Divisions[DivisionIndex];
		Arrival.EntryPoint = EntryPoint;
		Arrival.EntryLabel = EntryPoint->GetEntryLabelOrName();
		Arrival.Status = EMissionDivisionArrivalStatus::Waiting;
		UE_LOG(LogTemp, Display, TEXT("RTS_DIVISION_ENTRY scheduled index=%d division=%s entry=%s units=%d"),
		       DivisionIndex, *Arrival.Division.GetDisplayNameOrTypeName().ToString(), *Arrival.EntryLabel.ToString(),
		       Arrival.Division.Army.GetUnitCount());
	}
}

void UMissionDivisionEntryDirector::StartDivisionClock()
{
	UWorld* World = GetWorld();
	if (bM_IsClockRunning || M_Arrivals.IsEmpty() || not IsValid(World))
	{
		return;
	}

	bM_IsClockRunning = true;
	const float ClockStartSeconds = World->GetTimeSeconds();
	for (int32 ArrivalIndex = 0; ArrivalIndex < M_Arrivals.Num(); ++ArrivalIndex)
	{
		M_Arrivals[ArrivalIndex].ArrivalWorldTimeSeconds = ClockStartSeconds + M_Settings.FirstDivisionDelaySeconds +
			ArrivalIndex * M_Settings.SecondsBetweenDivisions;
	}

	UE_LOG(LogTemp, Display, TEXT("RTS_DIVISION_ENTRY clock started divisions=%d first_in=%.0fs gap=%.0fs"),
	       M_Arrivals.Num(), M_Settings.FirstDivisionDelaySeconds, M_Settings.SecondsBetweenDivisions);
	ScheduleNextArrivalTimer();
	OnArrivalsChanged.Broadcast();
}

void UMissionDivisionEntryDirector::ScheduleNextArrivalTimer()
{
	UWorld* World = GetWorld();
	const int32 NextIndex = GetNextWaitingArrivalIndex();
	if (NextIndex == INDEX_NONE || not IsValid(World))
	{
		return;
	}

	// World timers stop while the game is paused, like GetTimeSeconds, so the timer and the countdown agree.
	const float DelaySeconds = FMath::Max(GetSecondsUntilArrival(NextIndex), KINDA_SMALL_NUMBER);
	TWeakObjectPtr<UMissionDivisionEntryDirector> WeakThis(this);
	World->GetTimerManager().SetTimer(M_NextArrivalTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->OnArrivalTimerDue();
		}
	}), DelaySeconds, false);
}

void UMissionDivisionEntryDirector::OnArrivalTimerDue()
{
	// Several can be due at once when SecondsBetweenDivisions is 0.
	for (int32 ArrivalIndex = 0; ArrivalIndex < M_Arrivals.Num(); ++ArrivalIndex)
	{
		if (M_Arrivals[ArrivalIndex].Status == EMissionDivisionArrivalStatus::Waiting
			&& GetSecondsUntilArrival(ArrivalIndex) <= KINDA_SMALL_NUMBER)
		{
			StartArrival(ArrivalIndex);
		}
	}

	ScheduleNextArrivalTimer();
}

void UMissionDivisionEntryDirector::StartArrival(const int32 ArrivalIndex)
{
	if (not M_Arrivals.IsValidIndex(ArrivalIndex))
	{
		return;
	}

	AMissionDivisionEntryPoint* EntryPoint = M_Arrivals[ArrivalIndex].EntryPoint.Get();
	if (not IsValid(EntryPoint))
	{
		RTSFunctionLibrary::ReportError("Division entry: the entry point of division " +
			M_Arrivals[ArrivalIndex].Division.GetDisplayNameOrTypeName().ToString() + " is gone; it does not enter.");
		SetArrivalStatus(ArrivalIndex, EMissionDivisionArrivalStatus::Failed);
		return;
	}

	SetArrivalStatus(ArrivalIndex, EMissionDivisionArrivalStatus::Entering);
	TWeakObjectPtr<UMissionDivisionEntryDirector> WeakThis(this);
	EntryPoint->BeginDivisionEntry(M_Arrivals[ArrivalIndex].Division,
	                               FOnMissionDivisionEntryFinished::CreateLambda(
		                               [WeakThis, ArrivalIndex](const int32 SpawnedUnitCount,
		                                                        UEnemyDivisionArmySpawner* ArmySpawner)
		                               {
			                               if (WeakThis.IsValid())
			                               {
				                               WeakThis->HandleArrivalFinished(ArrivalIndex, SpawnedUnitCount,
				                                                               ArmySpawner);
			                               }
		                               }));
}

void UMissionDivisionEntryDirector::HandleArrivalFinished(const int32 ArrivalIndex, const int32 SpawnedUnitCount,
                                                          UEnemyDivisionArmySpawner* ArmySpawner)
{
	if (not M_Arrivals.IsValidIndex(ArrivalIndex))
	{
		return;
	}

	M_Arrivals[ArrivalIndex].SpawnedUnitCount = SpawnedUnitCount;
	M_Arrivals[ArrivalIndex].ArmySpawner = ArmySpawner;
	UE_LOG(LogTemp, Display, TEXT("RTS_DIVISION_ENTRY arrived index=%d division=%s spawned=%d"), ArrivalIndex,
	       *M_Arrivals[ArrivalIndex].Division.GetDisplayNameOrTypeName().ToString(), SpawnedUnitCount);
	SetArrivalStatus(ArrivalIndex, SpawnedUnitCount > 0
		                               ? EMissionDivisionArrivalStatus::Arrived
		                               : EMissionDivisionArrivalStatus::Failed);
	if (SpawnedUnitCount > 0)
	{
		ShowArrivalOnMiniMap(ArrivalIndex);
	}
}

void UMissionDivisionEntryDirector::SetArrivalStatus(const int32 ArrivalIndex,
                                                     const EMissionDivisionArrivalStatus NewStatus)
{
	if (not M_Arrivals.IsValidIndex(ArrivalIndex))
	{
		return;
	}

	M_Arrivals[ArrivalIndex].Status = NewStatus;
	OnArrivalsChanged.Broadcast();
}

float UMissionDivisionEntryDirector::GetSecondsUntilArrival(const int32 ArrivalIndex) const
{
	const UWorld* World = GetWorld();
	if (not bM_IsClockRunning || not M_Arrivals.IsValidIndex(ArrivalIndex) || not IsValid(World))
	{
		return -1.f;
	}

	return FMath::Max(0.f, M_Arrivals[ArrivalIndex].ArrivalWorldTimeSeconds - World->GetTimeSeconds());
}

int32 UMissionDivisionEntryDirector::GetNextWaitingArrivalIndex() const
{
	for (int32 ArrivalIndex = 0; ArrivalIndex < M_Arrivals.Num(); ++ArrivalIndex)
	{
		if (M_Arrivals[ArrivalIndex].Status == EMissionDivisionArrivalStatus::Waiting)
		{
			return ArrivalIndex;
		}
	}

	return INDEX_NONE;
}

int32 UMissionDivisionEntryDirector::GetWaitingArrivalCount() const
{
	int32 WaitingCount = 0;
	for (const FMissionDivisionArrival& Arrival : M_Arrivals)
	{
		if (Arrival.Status == EMissionDivisionArrivalStatus::Waiting)
		{
			WaitingCount++;
		}
	}

	return WaitingCount;
}

void UMissionDivisionEntryDirector::ShowArrivalOnMiniMap(const int32 ArrivalIndex) const
{
	UWorld* World = GetWorld();
	const AMissionDivisionEntryPoint* EntryPoint = M_Arrivals.IsValidIndex(ArrivalIndex)
		                                               ? M_Arrivals[ArrivalIndex].EntryPoint.Get()
		                                               : nullptr;
	URTSCombatPingSubsystem* CombatPingSubsystem = IsValid(World)
		                                               ? World->GetSubsystem<URTSCombatPingSubsystem>()
		                                               : nullptr;
	// Quiet on purpose: maps without a minimap (tests, menus) have no ping subsystem.
	if (not IsValid(EntryPoint) || not IsValid(CombatPingSubsystem))
	{
		return;
	}

	CombatPingSubsystem->AddEnemyDivisionPing(EntryPoint->GetActorLocation());
}

int32 UMissionDivisionEntryDirector::GetLivingUnitCount(const int32 ArrivalIndex) const
{
	if (not M_Arrivals.IsValidIndex(ArrivalIndex))
	{
		return 0;
	}

	const UEnemyDivisionArmySpawner* ArmySpawner = M_Arrivals[ArrivalIndex].ArmySpawner.Get();
	return IsValid(ArmySpawner) ? ArmySpawner->GetLivingUnits().Num() : 0;
}

TArray<FWorldMissionDivisionOutcome> UMissionDivisionEntryDirector::BuildDivisionOutcomes() const
{
	TArray<FWorldMissionDivisionOutcome> Outcomes;
	Outcomes.Reserve(M_Arrivals.Num());
	for (int32 ArrivalIndex = 0; ArrivalIndex < M_Arrivals.Num(); ++ArrivalIndex)
	{
		Outcomes.Add(BuildDivisionOutcome(ArrivalIndex));
	}

	return Outcomes;
}

FWorldMissionDivisionOutcome UMissionDivisionEntryDirector::BuildDivisionOutcome(const int32 ArrivalIndex) const
{
	const FMissionDivisionArrival& Arrival = M_Arrivals[ArrivalIndex];
	const UEnemyDivisionArmySpawner* ArmySpawner = Arrival.ArmySpawner.Get();
	const bool bIsTracked = IsValid(ArmySpawner);
	FWorldMissionDivisionOutcome Outcome;
	Outcome.DivisionKey = Arrival.Division.DivisionKey;
	Outcome.SpawnedUnitCount = Arrival.SpawnedUnitCount;
	// Untracked (spawner gone): nothing proves a loss, so the full division counts as alive.
	Outcome.SurvivingUnitCount = bIsTracked ? ArmySpawner->GetLivingUnits().Num() : Arrival.SpawnedUnitCount;
	Outcome.Fate = MissionDivisionOutcomeRules::GetDivisionFate(
		Arrival.Status == EMissionDivisionArrivalStatus::Arrived, Arrival.SpawnedUnitCount, bIsTracked,
		Outcome.SurvivingUnitCount);
	if (Outcome.Fate == EWorldMissionDivisionFate::NotEntered)
	{
		Outcome.SurvivingUnitCount = 0;
		return Outcome;
	}

	if (not bIsTracked)
	{
		return Outcome;
	}

	for (const FEnemyPlacementUnit& LostUnit : ArmySpawner->GetLostUnits())
	{
		if (LostUnit.Kind == EEnemyPlacementUnitKind::Vehicle)
		{
			Outcome.LostVehicles.Add(LostUnit.VehicleSubtype);
			continue;
		}

		Outcome.LostSquads.Add(LostUnit.SquadSubtype);
	}
	return Outcome;
}

void UMissionDivisionEntryDirector::BindToWorldMissionResultReporting()
{
	URTSGameInstance* GameInstance = Cast<URTSGameInstance>(GetWorld() ? GetWorld()->GetGameInstance() : nullptr);
	if (not IsValid(GameInstance) || M_ResultReportingHandle.IsValid())
	{
		return;
	}

	// The game instance only broadcasts for campaign operations; elsewhere this binding never fires.
	M_ResultReportingHandle = GameInstance->OnWorldMissionResultReporting.AddUObject(
		this, &UMissionDivisionEntryDirector::HandleWorldMissionResultReporting);
}

void UMissionDivisionEntryDirector::UnbindFromWorldMissionResultReporting()
{
	URTSGameInstance* GameInstance = Cast<URTSGameInstance>(GetWorld() ? GetWorld()->GetGameInstance() : nullptr);
	if (IsValid(GameInstance) && M_ResultReportingHandle.IsValid())
	{
		GameInstance->OnWorldMissionResultReporting.Remove(M_ResultReportingHandle);
	}

	M_ResultReportingHandle.Reset();
}

void UMissionDivisionEntryDirector::HandleWorldMissionResultReporting(FWorldMissionResult& Result) const
{
	Result.EnteringDivisionOutcomes = BuildDivisionOutcomes();
	for (const FWorldMissionDivisionOutcome& Outcome : Result.EnteringDivisionOutcomes)
	{
		UE_LOG(LogTemp, Display,
		       TEXT("RTS_DIVISION_ENTRY outcome division=%s fate=%s spawned=%d surviving=%d lost_vehicles=%d lost_squads=%d"),
		       *Outcome.DivisionKey.ToString(), *UEnum::GetValueAsString(Outcome.Fate), Outcome.SpawnedUnitCount,
		       Outcome.SurvivingUnitCount, Outcome.LostVehicles.Num(), Outcome.LostSquads.Num());
	}
}

void UMissionDivisionEntryDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_NextArrivalTimerHandle);
	}

	UnbindFromWorldMissionResultReporting();

	OnArrivalsChanged.Clear();
	Super::EndPlay(EndPlayReason);
}
