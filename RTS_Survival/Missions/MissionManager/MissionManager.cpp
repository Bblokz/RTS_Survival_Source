#include "MissionManager.h"

#include "RTS_Survival/Audio/Ambience/RTSAmbienceSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/Tests/AllGlobalAbilities/AllGlobalAbilitiesUnlock.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameMapsSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseCommanderMission/DontLoseCommanderMission.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/MissionManager/MissionTriggerVolumesManager/MissionTriggerVolumesManager.h"
#include "RTS_Survival/Missions/DivisionEntry/MissionDivisionEntryDirector.h"
#include "RTS_Survival/Missions/TriggerAreas/TriggerArea.h"
#include "RTS_Survival/Missions/MissionTrigger/MissionTrigger.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Missions/MissionWidgets/MissionWidgetManager/W_MissionWidgetManager.h"
#include "RTS_Survival/Missions/MissionDebrief/MissionDebriefStage.h"
#include "RTS_Survival/Missions/MissionDebrief/W_MissionEnd.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/RTSGameInstance/DeveloperSettings/RTSGameInstancePIEDeveloperSettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Tests/MissionTestStartAtStage.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

void FMissionSeededSpawnBatchState::Init(UMissionBase* Mission, const int32 CallbackID)
{
	M_Mission = Mission;
	M_CallbackID = CallbackID;
	M_PendingSpawnCount = 0;
	bM_IsRegistrationComplete = false;
	M_SpawnedActors.Reset();
}

int32 FMissionSeededSpawnBatchState::RegisterPendingSpawn()
{
	++M_PendingSpawnCount;
	return M_SpawnedActors.Add(nullptr);
}

void FMissionSeededSpawnBatchState::CompletePendingSpawn(const int32 SpawnResultIndex, AActor* SpawnedActor)
{
	if (M_PendingSpawnCount <= 0)
	{
		RTSFunctionLibrary::ReportError(
			"Mission seeded spawn batch completed more async items than were registered."
		);
		return;
	}

	--M_PendingSpawnCount;
	if (not M_SpawnedActors.IsValidIndex(SpawnResultIndex))
	{
		RTSFunctionLibrary::ReportError(
			"Mission seeded spawn batch produced an invalid spawn result index."
		);
		return;
	}

	if (IsValid(SpawnedActor))
	{
		M_SpawnedActors[SpawnResultIndex] = SpawnedActor;
	}
}

bool FMissionSeededSpawnBatchState::GetHasPendingSpawns() const
{
	return M_PendingSpawnCount > 0;
}

void FMissionSeededSpawnBatchState::MarkRegistrationComplete()
{
	bM_IsRegistrationComplete = true;
}

bool FMissionSeededSpawnBatchState::GetCanNotifyMission() const
{
	return bM_IsRegistrationComplete && not GetHasPendingSpawns();
}

TWeakObjectPtr<UMissionBase> FMissionSeededSpawnBatchState::GetMission() const
{
	return M_Mission;
}

int32 FMissionSeededSpawnBatchState::GetCallbackID() const
{
	return M_CallbackID;
}

TArray<AActor*> FMissionSeededSpawnBatchState::GetValidSpawnedActors() const
{
	TArray<AActor*> ValidSpawnedActors;
	ValidSpawnedActors.Reserve(M_SpawnedActors.Num());

	for (const TWeakObjectPtr<AActor>& SpawnedActor : M_SpawnedActors)
	{
		if (SpawnedActor.IsValid())
		{
			ValidSpawnedActors.Add(SpawnedActor.Get());
		}
	}

	return ValidSpawnedActors;
}

void FMissionEnemyUnitDestroyedCallbackState::Init(
	UMissionBase* Mission,
	const EEnemyUnitQueryType EnemyUnitQueryType,
	const int32 CallbackID,
	const TArray<AActor*>& TrackedActors)
{
	M_Mission = Mission;
	M_EnemyUnitQueryType = EnemyUnitQueryType;
	M_CallbackID = CallbackID;
	M_AllTrackedActors.Empty();
	M_RemainingTrackedActors.Empty();
	bM_HasNotifiedMission = false;

	for (AActor* TrackedActor : TrackedActors)
	{
		if (not RTSFunctionLibrary::RTSIsValid(TrackedActor))
		{
			continue;
		}

		M_AllTrackedActors.Add(TrackedActor);
		M_RemainingTrackedActors.Add(TrackedActor);
	}
}

bool FMissionEnemyUnitDestroyedCallbackState::GetIsTrackingActor(const AActor* Actor) const
{
	if (not IsValid(Actor))
	{
		return false;
	}

	for (const TWeakObjectPtr<AActor>& TrackedActor : M_RemainingTrackedActors)
	{
		if (TrackedActor.Get() == Actor)
		{
			return true;
		}
	}

	return false;
}

void FMissionEnemyUnitDestroyedCallbackState::OnTrackedActorDestroyed(AActor* DestroyedActor)
{
	if (not IsValid(DestroyedActor))
	{
		return;
	}

	M_RemainingTrackedActors.Remove(DestroyedActor);
}

bool FMissionEnemyUnitDestroyedCallbackState::TryNotifyMission()
{
	if (M_RemainingTrackedActors.Num() > 0 || bM_HasNotifiedMission)
	{
		return false;
	}

	if (not M_Mission.IsValid())
	{
		bM_HasNotifiedMission = true;
		return true;
	}

	M_Mission->OnEnemyUnitsDestroyedCallback(M_CallbackID, M_EnemyUnitQueryType);
	bM_HasNotifiedMission = true;
	return true;
}

bool FMissionEnemyUnitDestroyedCallbackState::GetShouldCleanup() const
{
	if (bM_HasNotifiedMission)
	{
		return true;
	}

	if (not M_Mission.IsValid())
	{
		return true;
	}

	return M_RemainingTrackedActors.IsEmpty();
}

TArray<AActor*> FMissionEnemyUnitDestroyedCallbackState::GetTrackedActorsForCleanup() const
{
	TArray<AActor*> TrackedActors;
	for (const TWeakObjectPtr<AActor>& TrackedActor : M_AllTrackedActors)
	{
		AActor* TrackedActorRaw = TrackedActor.Get();
		if (not IsValid(TrackedActorRaw))
		{
			continue;
		}

		TrackedActors.Add(TrackedActorRaw);
	}

	return TrackedActors;
}

AMissionManager::AMissionManager()
{
	// Set to true to tick missions.
	PrimaryActorTick.bCanEverTick = true;
	M_MissionTriggerVolumesManager = CreateDefaultSubobject<UMissionTriggerVolumesManager>(
		TEXT("MissionTriggerVolumesManager"));
	M_DivisionEntryDirector = CreateDefaultSubobject<UMissionDivisionEntryDirector>(TEXT("DivisionEntryDirector"));
	M_MissionEndWidgetClass = UW_MissionEnd::StaticClass();
	M_DebriefStageClass = AMissionDebriefStage::StaticClass();
}

void AMissionManager::OnAnyMissionCompleted(UMissionBase* CompletedMission, const bool bPlaySound)
{
	if (not EnsureMissionIsValid(CompletedMission))
	{
		return;
	}

	const UClass* CompletedMissionClass = CompletedMission->GetClass();
	if (not IsValid(CompletedMissionClass))
	{
		RTSFunctionLibrary::ReportError("Mission manager could not resolve class for completed mission.");
		return;
	}

	M_CompletedMissionClassPaths.Add(CompletedMissionClass->GetClassPathName());
	// One line per stage change, so a play log shows where a mission chain stopped.
	UE_LOG(LogTemp, Display, TEXT("RTS_MISSION completed %s at %.1f s"), *CompletedMissionClass->GetName(),
	       GetWorld() ? GetWorld()->GetTimeSeconds() : -1.f);
	RemoveAllMissionTriggerAreasForMission(CompletedMission);
	RemoveActiveMission(CompletedMission);
	if (bPlaySound)
	{
		PlayMissionSound(EMissionSoundType::MissionCompleted);
	}
	NotifyActiveMissionsOfEndedMission(CompletedMission, true);
}

void AMissionManager::OnAnyMissionStarted(UMissionBase* LoadedMission)
{
	UE_LOG(LogTemp, Display, TEXT("RTS_MISSION started %s at %.1f s"),
	       IsValid(LoadedMission) ? *LoadedMission->GetClass()->GetName() : TEXT("<invalid>"),
	       GetWorld() ? GetWorld()->GetTimeSeconds() : -1.f);
	PlayMissionSound(EMissionSoundType::MissionLoaded);
}

void AMissionManager::OnAnyMissionFailed(UMissionBase* FailedMission)
{
	if (EnsureMissionIsValid(FailedMission) && IsValid(FailedMission->GetClass()))
	{
		M_FailedMissionClassPaths.Add(FailedMission->GetClass()->GetClassPathName());
		UE_LOG(LogTemp, Display, TEXT("RTS_MISSION failed %s at %.1f s"), *FailedMission->GetClass()->GetName(),
		       GetWorld() ? GetWorld()->GetTimeSeconds() : -1.f);
	}
	RemoveAllMissionTriggerAreasForMission(FailedMission);
	RemoveActiveMission(FailedMission);
	PlayMissionSound(EMissionSoundType::MissionFailed);
	NotifyActiveMissionsOfEndedMission(FailedMission, false);
}

void AMissionManager::OnMissionObjectivePlateReturned()
{
	PlayMissionSound(EMissionSoundType::MissionLoaded);
}

void AMissionManager::NotifyActiveMissionsOfEndedMission(const UMissionBase* EndedMission, const bool bCompleted)
{
	if (not IsValid(EndedMission))
	{
		return;
	}
	// A stage may complete, fail or activate missions from its event, which changes M_ActiveMissions: use a snapshot.
	TArray<TWeakObjectPtr<UMissionBase>> MissionsToNotify;
	MissionsToNotify.Reserve(M_ActiveMissions.Num());
	for (UMissionBase* ActiveMission : M_ActiveMissions)
	{
		MissionsToNotify.Add(ActiveMission);
	}
	for (const TWeakObjectPtr<UMissionBase>& MissionToNotify : MissionsToNotify)
	{
		if (not MissionToNotify.IsValid() || MissionToNotify.Get() == EndedMission)
		{
			continue;
		}
		MissionToNotify->OnOtherMissionEnded(EndedMission, bCompleted);
	}
}

void AMissionManager::SetMissionDifficulty(const int32 NewDifficultyPercentage, const ERTSGameDifficulty GameDifficulty)
{
	M_GameDifficulty.DifficultyLevel = GameDifficulty;
	M_GameDifficulty.DifficultyPercentage = NewDifficultyPercentage;
	M_GameDifficulty.bIsInitialized = true;
	PropagateGameDifficultyToEnemyStrategicAI(M_GameDifficulty);
}

UW_GameDifficultyPicker* AMissionManager::CreateRestartDifficultyPicker() const
{
	UW_GameDifficultyPicker* const DifficultyPickerWidget = CreateDifficultyPickerWidget();
	if (not IsValid(DifficultyPickerWidget))
	{
		return nullptr;
	}

	DifficultyPickerWidget->ConfigureForRestartCurrentMap();
	return DifficultyPickerWidget;
}

void AMissionManager::SetMissionWidgetManagerVisibility(const bool bVisible) const
{
	if (not EnsureMissionWidgetIsValid())
	{
		return;
	}

	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
	M_MissionWidgetManager->SetVisibility(NewVisibility);
	// if (bVisible)
	// {
	// 	M_MissionWidgetManager->RemoveFromParent();
	// 	M_MissionWidgetManager->AddToViewport(0);
	// }
}

void AMissionManager::AddOnAllUnitsLostOfTypeGlobalAbility(FMissionLostAllUnitsGlobalAbilityCheck GlobalAbilityCheck)
{
	if (not IsValid(GlobalAbilityCheck.M_GlobalAbilityClass))
	{
		return;
	}
	UGlobalAbility* GlobalAbility = NewObject<UGlobalAbility>(this, GlobalAbilityCheck.M_GlobalAbilityClass);
	if (not IsValid(GlobalAbility))
	{
		RTSFunctionLibrary::ReportError("GlobalAbility is invalid. FAILED TO CREATE in Mission Manager");
	}
	GlobalAbilityCheck.M_GlobalAbility = GlobalAbility;
	// Optional: Call an initialization function if your ability requires it
	// GlobalAbility->InitializeAbility(); 
	M_LostAllUnitsGlobalAbilityChecks.Add(GlobalAbilityCheck);
}

ERTSFaction AMissionManager::GetPlayerFaction() const
{
	if (M_PlayerFaction == ERTSFaction::NotInitialised)
	{
		RTSFunctionLibrary::ReportError("Attempted to retreive player faction from mission manager before it was "
			"initialized!!");
	}
	return M_PlayerFaction;
}

ERTSCommander AMissionManager::GetPlayerCommander() const
{
	URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (not IsValid(GameInstance))
	{
		RTSFunctionLibrary::ReportError("no valid game instance in GetPlayerCommander");
		return ERTSCommander();
	}
	return GameInstance->GetPlayerCommander();
}

FRTSGameDifficulty AMissionManager::GetCurrentGameDifficulty() const
{
	if (not M_GameDifficulty.bIsInitialized)
	{
		RTSFunctionLibrary::ReportError("Game difficulty requested but not initialized yet in mission manager.");
		return FRTSGameDifficulty();
	}
	return M_GameDifficulty;
}

UW_Mission* AMissionManager::OnMissionRequestSetupWidget(UMissionBase* RequestingMission)
{
	if (not EnsureMissionIsValid(RequestingMission) || not EnsureMissionWidgetIsValid())
	{
		return nullptr;
	}
	if (not M_ActiveMissions.Contains(RequestingMission))
	{
		RTSFunctionLibrary::ReportError("A mission requested for a widget to be setup for it but this mission is not"
			"registered as an active mission on the manager."
			"\n Mission : " + RequestingMission->GetName() +
			"\n See function : OnMissionRequestSetupWidget");
		return nullptr;
	}
	UW_Mission* MissionWidget = M_MissionWidgetManager->GetFreeMissionWidget();
	if (MissionWidget)
	{
		return MissionWidget;
	}
	RTSFunctionLibrary::ReportError("A mission requested a widget but could not get a free one"
		"\n Mission : " + RequestingMission->GetName());
	return nullptr;
}

UW_MissionTimer* AMissionManager::CreateAndInitMissionTimerWidget(TSubclassOf<UW_MissionTimer> MissionTimerWidgetClass,
                                                                  const FText& TimerText,
                                                                  float TimerInSeconds,
                                                                  const FMissionTimerLifetimeSettings& LifetimeSettings)
{
	if (not EnsureValidPlayerController())
	{
		return nullptr;
	}

	if (not MissionTimerWidgetClass)
	{
		RTSFunctionLibrary::ReportError("Mission timer widget class is not set on mission manager.");
		return nullptr;
	}

	UW_MissionTimer* MissionTimerWidget = CreateWidget<UW_MissionTimer>(M_PlayerController.Get(),
	                                                                    MissionTimerWidgetClass);
	if (not IsValid(MissionTimerWidget))
	{
		RTSFunctionLibrary::ReportError("Mission manager failed to create mission timer widget.");
		return nullptr;
	}

	constexpr int32 MissionTimerWidgetZOrder = 11;
	MissionTimerWidget->AddToViewport(MissionTimerWidgetZOrder);
	MissionTimerWidget->InitMissionTimer(TimerText, TimerInSeconds, LifetimeSettings);
	return MissionTimerWidget;
}

void AMissionManager::ExecuteGlobalAbility(UGlobalAbility* GlobalAbility, const int32 OwningPlayer,
                                           FVector ExecuteLocation)
{
	if (not IsValid(GlobalAbility))
	{
		RTSFunctionLibrary::ReportError("Global Ability is invalid, see Execute global ability on mission manager");
		return;
	}
	UGlobalAbilitiesManager* AbilitiesManager = nullptr;
	ACPPController* PlayerController = FRTS_Statics::GetRTSController(this);
	// The manager of the AI player the ability is executed for; any other owner gets the default controller's.
	AEnemyController* EnemyController = FRTS_Statics::GetEnemyControllerForPlayer(this, OwningPlayer);
	if (OwningPlayer == 1 && IsValid(PlayerController))
	{
		AbilitiesManager = PlayerController->GetGlobalAbilitiesManager();
	}
	else if (IsValid(EnemyController))
	{
		AbilitiesManager = EnemyController->GetGlobalAbilitiesManager();
	}
	M_GlobalAbilityOneShots.Add(GlobalAbility);
	GlobalAbility->InitGlobalAbility(OwningPlayer, AbilitiesManager, PlayerController);
	GlobalAbility->ExecuteAbilityAtLocation(ExecuteLocation);
}

void AMissionManager::PlaySound2DForMission(USoundBase* SoundToPlay) const
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	UGameplayStatics::PlaySound2D(World, SoundToPlay, 1, 1, 0);
}

void AMissionManager::StartCommandVehicleWarningSystem(
	const float HealthPercentageTrigger,
	const float TimeBetweenTriggers,
	const FMissionCommandVehicleWarningPortraitSettings& PortraitSettings,
	UNiagaraSystem* OneShotVFX,
	const FVector& CommanderOffset,
	const FVector& VFXScale,
	USoundBase* OneShotSound,
	USoundAttenuation* SoundAttenuation,
	USoundConcurrency* SoundConcurrency)
{
	StopCommandVehicleWarningSystem();

	UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning system could not start because GameUnitManager is invalid.");
		return;
	}

	ATankMaster* CommandVehicle = GameUnitManager->GetPlayerCommandVehicle();
	if (not RTSFunctionLibrary::RTSIsValid(CommandVehicle))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning system could not start because no living player command vehicle was found.");
		return;
	}

	UHealthComponent* HealthComponent = CommandVehicle->GetHealthComponent();
	if (not IsValid(HealthComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning system could not start because the command vehicle health component is invalid.");
		return;
	}

	M_CommandVehicleWarningState.Init(
		CommandVehicle,
		HealthPercentageTrigger,
		TimeBetweenTriggers,
		PortraitSettings,
		OneShotVFX,
		CommanderOffset,
		VFXScale,
		OneShotSound,
		SoundAttenuation,
		SoundConcurrency);
}

void AMissionManager::StopCommandVehicleWarningSystem()
{
	M_CommandVehicleWarningState.Reset();
}

int32 AMissionManager::ScheduleMissionCallback(
	const FMissionScheduledCallback& Callback,
	const int32 TotalCalls,
	const int32 IntervalSeconds,
	const int32 InitialDelaySeconds,
	UObject* CallbackOwner,
	const TArray<AActor*>& RequiredActors,
	const bool bFireBeforeFirstInterval,
	const bool bRepeatForever
)
{
	if (not GetIsValidMissionScheduler())
	{
		return INDEX_NONE;
	}

	const int32 TaskID = M_MissionScheduler->ScheduleCallback(
		Callback,
		TotalCalls,
		IntervalSeconds,
		InitialDelaySeconds,
		CallbackOwner,
		RequiredActors,
		bFireBeforeFirstInterval,
		bRepeatForever
	);
	KeepEndedMissionWhileCallbacksPending(CallbackOwner);
	return TaskID;
}

int32 AMissionManager::ScheduleSingleMissionCallback(
	const FMissionScheduledCallback& Callback,
	const int32 DelaySeconds,
	UObject* CallbackOwner,
	const TArray<AActor*>& RequiredActors
)
{
	if (not GetIsValidMissionScheduler())
	{
		return INDEX_NONE;
	}

	const int32 TaskID = M_MissionScheduler->ScheduleSingleCallback(Callback, DelaySeconds, CallbackOwner,
	                                                                RequiredActors);
	// A stage may schedule right after it completed (completion and scheduling in one event).
	KeepEndedMissionWhileCallbacksPending(CallbackOwner);
	return TaskID;
}

void AMissionManager::KeepEndedMissionWhileCallbacksPending(UObject* CallbackOwner)
{
	UMissionBase* const Mission = Cast<UMissionBase>(CallbackOwner);
	if (not IsValid(Mission) || not IsValid(M_MissionScheduler) || M_ActiveMissions.Contains(Mission))
	{
		return;
	}
	if (not M_MissionScheduler->GetHasPendingOneOffTaskForObject(Mission))
	{
		return;
	}
	M_EndedMissionsWithPendingCallbacks.AddUnique(Mission);
}

void AMissionManager::PruneEndedMissionsWithoutPendingCallbacks()
{
	if (M_EndedMissionsWithPendingCallbacks.IsEmpty())
	{
		return;
	}
	const UMissionScheduler* const Scheduler = M_MissionScheduler;
	M_EndedMissionsWithPendingCallbacks.RemoveAll([Scheduler](const TObjectPtr<UMissionBase>& Mission)
	{
		return not IsValid(Mission) || not IsValid(Scheduler)
			|| not Scheduler->GetHasPendingOneOffTaskForObject(Mission);
	});
}

void AMissionManager::CancelMissionCallback(const int32 TaskID)
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->CancelTask(TaskID);
}

void AMissionManager::CancelAllCallbacksForObject(const UObject* CallbackOwner)
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->CancelAllTasksForObject(CallbackOwner);
}

void AMissionManager::PauseMissionCallback(const int32 TaskID)
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->PauseTask(TaskID);
}

void AMissionManager::ResumeMissionCallback(const int32 TaskID)
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->ResumeTask(TaskID);
}

void AMissionManager::PauseAllCallbacksForObject(const UObject* CallbackOwner)
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->PauseAllTasksForObject(CallbackOwner);
}

void AMissionManager::ResumeAllCallbacksForObject(const UObject* CallbackOwner)
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->ResumeAllTasksForObject(CallbackOwner);
}

void AMissionManager::PauseAllCallbacks()
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->PauseAllTasks();
}

void AMissionManager::ResumeAllCallbacks()
{
	if (not GetIsValidMissionScheduler())
	{
		return;
	}

	M_MissionScheduler->ResumeAllTasks();
}

bool AMissionManager::GetIsMissionCallbackActive(const int32 TaskID) const
{
	if (not GetIsValidMissionScheduler())
	{
		return false;
	}

	return M_MissionScheduler->GetIsTaskActive(TaskID);
}

int32 AMissionManager::GetCallbackCountForObject(const UObject* CallbackOwner) const
{
	if (not GetIsValidMissionScheduler())
	{
		return 0;
	}

	return M_MissionScheduler->GetTaskCountForObject(CallbackOwner);
}

int32 AMissionManager::GetTotalScheduledCallbackCount() const
{
	if (not GetIsValidMissionScheduler())
	{
		return 0;
	}

	return M_MissionScheduler->GetTotalScheduledTaskCount();
}

ATriggerArea* AMissionManager::CreateMissionTriggerAreaSphere(UMissionBase* Mission,
                                                              const FVector& Location,
                                                              const FRotator& Rotation,
                                                              const FVector& Scale,
                                                              const ETriggerOverlapLogic TriggerOverlapLogic,
                                                              const float DelayBetweenCallbacks,
                                                              const int32 MaxCallbacks,
                                                              const int32 TriggerId)
{
	if (not GetIsValidMissionTriggerVolumesManager())
	{
		return nullptr;
	}

	return M_MissionTriggerVolumesManager->CreateTriggerAreaForMission(
		Mission,
		EMissionTriggerAreaShape::Sphere,
		Location,
		Rotation,
		Scale,
		TriggerOverlapLogic,
		DelayBetweenCallbacks,
		MaxCallbacks,
		TriggerId
	);
}

ATriggerArea* AMissionManager::CreateMissionTriggerAreaRectangle(UMissionBase* Mission,
                                                                 const FVector& Location,
                                                                 const FRotator& Rotation,
                                                                 const FVector& Scale,
                                                                 const ETriggerOverlapLogic TriggerOverlapLogic,
                                                                 const float DelayBetweenCallbacks,
                                                                 const int32 MaxCallbacks,
                                                                 const int32 TriggerId)
{
	if (not GetIsValidMissionTriggerVolumesManager())
	{
		return nullptr;
	}

	return M_MissionTriggerVolumesManager->CreateTriggerAreaForMission(
		Mission,
		EMissionTriggerAreaShape::Rectangle,
		Location,
		Rotation,
		Scale,
		TriggerOverlapLogic,
		DelayBetweenCallbacks,
		MaxCallbacks,
		TriggerId
	);
}

void AMissionManager::RemoveMissionTriggerAreasById(UMissionBase* Mission, const int32 TriggerId)
{
	if (not GetIsValidMissionTriggerVolumesManager())
	{
		return;
	}

	M_MissionTriggerVolumesManager->RemoveTriggerAreasForMissionById(Mission, TriggerId);
}

void AMissionManager::RemoveAllMissionTriggerAreasForMission(UMissionBase* Mission)
{
	if (not GetIsValidMissionTriggerVolumesManager())
	{
		return;
	}

	M_MissionTriggerVolumesManager->RemoveAllTriggerAreasForMission(Mission);
}

void AMissionManager::CallBackOnMissionWhenEnemyUnitsDestroyed(
	const EEnemyUnitQueryType EnemyUnitQueryType,
	TWeakObjectPtr<UMissionBase> Mission,
	const int32 CallbackID)
{
	if (not Mission.IsValid())
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager received enemy units destroyed callback request with invalid mission.");
		return;
	}

	if (EnemyUnitQueryType == EEnemyUnitQueryType::None)
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager received enemy units destroyed callback request with query type None.");
		return;
	}

	const TArray<AActor*> EnemyActorsToTrack = GetEnemyActorsForQueryType(EnemyUnitQueryType);
	if (EnemyActorsToTrack.IsEmpty())
	{
		Mission->OnEnemyUnitsDestroyedCallback(CallbackID, EnemyUnitQueryType);
		return;
	}

	FMissionEnemyUnitDestroyedCallbackState NewCallbackState;
	NewCallbackState.Init(Mission.Get(), EnemyUnitQueryType, CallbackID, EnemyActorsToTrack);
	const TArray<AActor*> TrackedActors = NewCallbackState.GetTrackedActorsForCleanup();
	if (TrackedActors.IsEmpty())
	{
		Mission->OnEnemyUnitsDestroyedCallback(CallbackID, EnemyUnitQueryType);
		return;
	}

	for (AActor* TrackedActor : TrackedActors)
	{
		RegisterTrackedEnemyActor(TrackedActor);
	}

	M_EnemyUnitDestroyedCallbacks.Add(NewCallbackState);
}

void AMissionManager::ActivateNewMission(UMissionBase* NewMission)
{
	if (not EnsureMissionIsValid(NewMission))
	{
		return;
	}
	M_ActiveMissions.Add(NewMission);
	NewMission->LoadMission(this);
}

bool AMissionManager::GetHasCompletedMissionClassExact(TSubclassOf<UMissionBase> MissionClass) const
{
	if (not MissionClass)
	{
		return false;
	}

	const UClass* MissionClassRaw = MissionClass.Get();
	if (not IsValid(MissionClassRaw))
	{
		return false;
	}

	return M_CompletedMissionClassPaths.Contains(MissionClassRaw->GetClassPathName());
}

bool AMissionManager::GetHasFailedMissionClassExact(TSubclassOf<UMissionBase> MissionClass) const
{
	if (not MissionClass)
	{
		return false;
	}

	const UClass* MissionClassRaw = MissionClass.Get();
	if (not IsValid(MissionClassRaw))
	{
		return false;
	}

	return M_FailedMissionClassPaths.Contains(MissionClassRaw->GetClassPathName());
}

void AMissionManager::RemoveDontLoseCommanderMission(
	const ERemoveDontLoseCommanderPost PostRemovalAction,
	const TSubclassOf<UMissionBase> MissionClassToActivate)
{
	UDontLoseCommanderMission* DontLoseCommanderMission = FindActiveDontLoseCommanderMission();
	if (not IsValid(DontLoseCommanderMission))
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager could not remove DontLoseCommanderMission because no active matching mission was found.");
		return;
	}

	UMissionBase* ConfiguredNextMission = DontLoseCommanderMission->NextMission;
	DontLoseCommanderMission->NextMission = nullptr;
	UMissionBase* MissionToComplete = DontLoseCommanderMission;
	MissionToComplete->OnMissionComplete();
	DontLoseCommanderMission->NextMission = ConfiguredNextMission;

	if (PostRemovalAction == ERemoveDontLoseCommanderPost::NoAction)
	{
		return;
	}

	if (PostRemovalAction != ERemoveDontLoseCommanderPost::ActivateNewMission)
	{
		RTSFunctionLibrary::ReportError("Mission manager received an unsupported commander mission post-removal action.");
		return;
	}

	CreateAndActivateMission(MissionClassToActivate);
}

UDontLoseCommanderMission* AMissionManager::FindActiveDontLoseCommanderMission() const
{
	for (UMissionBase* ActiveMission : M_ActiveMissions)
	{
		if (not IsValid(ActiveMission))
		{
			continue;
		}

		if (ActiveMission->IsA(UDontLoseCommanderMission::StaticClass()))
		{
			return Cast<UDontLoseCommanderMission>(ActiveMission);
		}
	}

	return nullptr;
}

void AMissionManager::CreateAndActivateMission(const TSubclassOf<UMissionBase> MissionClassToActivate)
{
	UClass* MissionClass = MissionClassToActivate.Get();
	if (not IsValid(MissionClass))
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager was asked to activate a new mission after removing DontLoseCommanderMission, "
			"but no valid mission class was provided.");
		return;
	}

	if (MissionClass->HasAnyClassFlags(CLASS_Abstract))
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager cannot activate the abstract mission class provided after removing DontLoseCommanderMission.");
		return;
	}

	UMissionBase* NewMission = NewObject<UMissionBase>(this, MissionClass);
	if (not IsValid(NewMission))
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager failed to create the mission requested after removing DontLoseCommanderMission.");
		return;
	}

	ActivateNewMission(NewMission);
}

void AMissionManager::SpawnTowedTeamWeapon(const ETankSubtype TankSubtype, const ESquadSubtype SquadSubtype,
                                           const FVector& TankSpawnLocation)
{
	ARTSAsyncSpawner* RTSAsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not EnsureValidTowAsyncSpawner(RTSAsyncSpawner))
	{
		return;
	}

	FMissionTowTeamWeaponSpawnState NewTowSpawnState;
	const int32 RequestId = M_NextTowedTeamWeaponSpawnRequestId++;
	NewTowSpawnState.Init(RequestId, this, TankSubtype, SquadSubtype, TankSpawnLocation);
	M_TowedTeamWeaponSpawnStates.Add(NewTowSpawnState);

	FMissionTowTeamWeaponSpawnState* TowSpawnState = FindTowedTeamWeaponSpawnState(RequestId);
	if (not EnsureValidTowedTeamWeaponSpawnState(TowSpawnState))
	{
		return;
	}

	if (not TowSpawnState->StartAsyncSpawn(RTSAsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Mission manager failed to start SpawnTowedTeamWeapon async requests.");
		return;
	}
}

void AMissionManager::SpawnCargoSquadWithVehicle(
	const ETankSubtype TankSubtype,
	const ESquadSubtype SquadSubtype,
	const FVector& SpawnLocation,
	const FRotator& SpawnRotation,
	const FVector& MoveLocationAfterEnter)
{
	ARTSAsyncSpawner* RTSAsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not EnsureValidTowAsyncSpawner(RTSAsyncSpawner))
	{
		return;
	}

	FMissionCargoSquadWithVehicleSpawnState NewCargoVehicleSpawnState;
	const int32 RequestId = M_NextCargoVehicleSpawnRequestId++;
	NewCargoVehicleSpawnState.Init(
		RequestId,
		this,
		TankSubtype,
		SquadSubtype,
		SpawnLocation,
		SpawnRotation,
		MoveLocationAfterEnter);
	M_CargoVehicleSpawnStates.Add(NewCargoVehicleSpawnState);

	FMissionCargoSquadWithVehicleSpawnState* CargoVehicleSpawnState = FindCargoVehicleSpawnState(RequestId);
	if (not EnsureValidCargoVehicleSpawnState(CargoVehicleSpawnState))
	{
		return;
	}

	if (not CargoVehicleSpawnState->StartAsyncSpawn(RTSAsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Mission manager failed to start SpawnCargoSquadWithVehicle async requests.");
	}
}

void AMissionManager::SpawnActorAtLocationWithCommandQueue(
	const FTrainingOption& TrainingOption,
	const int32 SpawnId,
	const FVector& SpawnLocation,
	const FRotator& SpawnRotation,
	const TArray<TSubclassOf<class UBehaviour>>& BehavioursToApply,
	const TArray<FMissionSpawnCommandQueueOrder>& CommandQueue,
	UMissionBase* MissionOwner)
{
	ARTSAsyncSpawner* RTSAsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not EnsureValidSpawnCommandQueueAsyncSpawner(RTSAsyncSpawner))
	{
		return;
	}

	FMissionSpawnCommandQueueState NewSpawnCommandQueueState;
	const int32 RequestId = M_NextSpawnCommandQueueRequestId++;
	NewSpawnCommandQueueState.Init(
		RequestId,
		this,
		MissionOwner,
		TrainingOption,
		SpawnId,
		SpawnLocation,
		SpawnRotation,
		BehavioursToApply,
		CommandQueue);
	M_SpawnCommandQueueStates.Add(NewSpawnCommandQueueState);

	FMissionSpawnCommandQueueState* SpawnCommandQueueState = FindSpawnCommandQueueState(RequestId);
	if (not EnsureValidSpawnCommandQueueState(SpawnCommandQueueState))
	{
		return;
	}

	if (not SpawnCommandQueueState->StartAsyncSpawn(RTSAsyncSpawner))
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager failed to start SpawnActorAtLocationWithCommandQueue request.");
		return;
	}
}

void AMissionManager::HandleSpawnTowedTeamWeaponTankSpawned(const int32 RequestId, AActor* SpawnedTankActor)
{
	FMissionTowTeamWeaponSpawnState* TowSpawnState = FindTowedTeamWeaponSpawnState(RequestId);
	if (not EnsureValidTowedTeamWeaponSpawnState(TowSpawnState))
	{
		return;
	}

	if (not TowSpawnState->HandleTankSpawnedActor(SpawnedTankActor))
	{
		return;
	}

	TryCompleteTowedTeamWeaponSpawnRequest(RequestId);
}

void AMissionManager::HandleSpawnTowedTeamWeaponSquadSpawned(const int32 RequestId, AActor* SpawnedSquadActor)
{
	FMissionTowTeamWeaponSpawnState* TowSpawnState = FindTowedTeamWeaponSpawnState(RequestId);
	if (not EnsureValidTowedTeamWeaponSpawnState(TowSpawnState))
	{
		return;
	}

	if (not TowSpawnState->HandleSquadSpawnedActor(SpawnedSquadActor))
	{
		return;
	}

	TryCompleteTowedTeamWeaponSpawnRequest(RequestId);
}

void AMissionManager::HandleSpawnTowedTeamWeaponSquadReady(const int32 RequestId)
{
	FMissionTowTeamWeaponSpawnState* TowSpawnState = FindTowedTeamWeaponSpawnState(RequestId);
	if (not EnsureValidTowedTeamWeaponSpawnState(TowSpawnState))
	{
		return;
	}

	if (not TowSpawnState->HandleSquadDataReady())
	{
		return;
	}

	TryCompleteTowedTeamWeaponSpawnRequest(RequestId);
}

void AMissionManager::HandleSpawnCargoVehicleTankSpawned(const int32 RequestId, AActor* SpawnedTankActor)
{
	FMissionCargoSquadWithVehicleSpawnState* CargoVehicleSpawnState = FindCargoVehicleSpawnState(RequestId);
	if (not EnsureValidCargoVehicleSpawnState(CargoVehicleSpawnState))
	{
		return;
	}

	if (not CargoVehicleSpawnState->HandleTankSpawnedActor(SpawnedTankActor))
	{
		return;
	}

	TryProgressCargoVehicleSpawnRequest(RequestId);
}

void AMissionManager::HandleSpawnCargoVehicleSquadSpawned(const int32 RequestId, AActor* SpawnedSquadActor)
{
	FMissionCargoSquadWithVehicleSpawnState* CargoVehicleSpawnState = FindCargoVehicleSpawnState(RequestId);
	if (not EnsureValidCargoVehicleSpawnState(CargoVehicleSpawnState))
	{
		return;
	}

	if (not CargoVehicleSpawnState->HandleSquadSpawnedActor(SpawnedSquadActor))
	{
		return;
	}

	TryProgressCargoVehicleSpawnRequest(RequestId);
}

void AMissionManager::HandleSpawnCargoVehicleSquadReady(const int32 RequestId)
{
	FMissionCargoSquadWithVehicleSpawnState* CargoVehicleSpawnState = FindCargoVehicleSpawnState(RequestId);
	if (not EnsureValidCargoVehicleSpawnState(CargoVehicleSpawnState))
	{
		return;
	}

	if (not CargoVehicleSpawnState->HandleSquadDataReady())
	{
		return;
	}

	TryProgressCargoVehicleSpawnRequest(RequestId);
}

void AMissionManager::HandleSpawnActorWithCommandQueueSpawned(const int32 RequestId, AActor* SpawnedActor)
{
	FMissionSpawnCommandQueueState* SpawnCommandQueueState = FindSpawnCommandQueueState(RequestId);
	if (not EnsureValidSpawnCommandQueueState(SpawnCommandQueueState))
	{
		return;
	}

	if (not SpawnCommandQueueState->HandleSpawnedActor(SpawnedActor))
	{
		return;
	}

	TryTickSpawnCommandQueueRequest(RequestId);
}

void AMissionManager::BeginPlay()
{
	Super::BeginPlay();
	M_CompletedMissionClassPaths.Empty();
	M_FailedMissionClassPaths.Empty();
	BeginPlay_InitPlayerController();
	BeginPlay_InitMissionScheduler();
	BeginPlay_InitMissionTriggerVolumesManager();
	BeginPlay_CheckForDifficultyOverrideWithWidget();
	BeginPlay_InitUnexploredFogReveal();
	BeginPlay_InitPlayerSquadSafetyNet();
	BeginPlay_InitAmbience();
	BeginPlay_InitDynamicMusic();
	BeginPlay_InitDivisionEntries();
}

void AMissionManager::BeginPlay_InitDivisionEntries()
{
	if (not GetIsValidDivisionEntryDirector())
	{
		return;
	}

	M_DivisionEntryDirector->InitDivisionEntries(DivisionEntrySettings);
}

void AMissionManager::StartDivisionEntryClock()
{
	if (not GetIsValidDivisionEntryDirector())
	{
		return;
	}

	M_DivisionEntryDirector->StartDivisionClock();
}

bool AMissionManager::GetIsValidDivisionEntryDirector() const
{
	if (IsValid(M_DivisionEntryDirector))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_DivisionEntryDirector",
	                                                      "GetIsValidDivisionEntryDirector", this);
	return false;
}

void AMissionManager::BeginPlay_InitDynamicMusic() const
{
	if (not bUseDynamicBattleMusic)
	{
		return;
	}
	// No subsystem outside game worlds.
	if (URTSDynamicMusicSubsystem* const DynamicMusicSubsystem = URTSDynamicMusicSubsystem::Get(this))
	{
		DynamicMusicSubsystem->StartDynamicMusic(DynamicMusicProfile);
	}
}

void AMissionManager::SetDynamicMusicProfile(const FRTSDynamicMusicProfile& NewProfile)
{
	DynamicMusicProfile = NewProfile;
	if (URTSDynamicMusicSubsystem* const DynamicMusicSubsystem = URTSDynamicMusicSubsystem::Get(this))
	{
		DynamicMusicSubsystem->SetMissionProfile(NewProfile);
	}
}

void AMissionManager::BeginPlay_InitAmbience() const
{
	if (M_AmbienceType == ERTSAmbienceType::None)
	{
		return;
	}
	// No subsystem outside game worlds.
	if (URTSAmbienceSubsystem* const AmbienceSubsystem = URTSAmbienceSubsystem::Get(this))
	{
		AmbienceSubsystem->StartAmbience(M_AmbienceType);
	}
}

void AMissionManager::BeginPlay_InitPlayerSquadSafetyNet()
{
	if (not PlayerSquadSafetyNet.bEnabled)
	{
		return;
	}
	UPlayerSquadSafetyNetSubsystem* const SafetyNet = UPlayerSquadSafetyNetSubsystem::Get(this);
	if (SafetyNet == nullptr)
	{
		RTSFunctionLibrary::ReportError("Mission manager: no squad safety net subsystem in this world.");
		return;
	}
	SafetyNet->StartSafetyNet(PlayerSquadSafetyNet, this);
}

void AMissionManager::BeginPlay_InitUnexploredFogReveal() const
{
	if (not bRevealUnexploredFog)
	{
		return;
	}
	AFowManager* const FowManager = FRTS_Statics::GetFowManager(this);
	if (not IsValid(FowManager))
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager wants to reveal unexplored fog but there is no fow manager on this map."
			"\n See function: AMissionManager::BeginPlay_InitUnexploredFogReveal");
		return;
	}
	FowManager->SetUnexploredFogReveal(UnexploredFogReveal);
}

void AMissionManager::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PostInit_CheckOverrideFaction();
	PostInit_CheckOverrideCommander();

	SetFactionAndCampaignGenerationSettingsWithGameInstance();
	SetGameDifficultyWithGameInstance();
}

void AMissionManager::PostInit_CheckOverrideFaction() const
{
	if (not PlayerFactionBackupData.bSetFactionManually)
	{
		return;
	}
	URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);

	if (not GameInstance)
	{
		return;
	}
	// The backup is for launching the map directly; never replace the faction the player picked.
	if (GameInstance->GetIsPlayerFactionChosenByPlayer())
	{
		return;
	}
	GameInstance->SetPlayerFaction(PlayerFactionBackupData.PlayerFaction);
}

void AMissionManager::PostInit_CheckOverrideCommander() const
{
	if (not PlayerFactionBackupData.bSetCommanderManually)
	{
		return;
	}
	URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (not GameInstance)
	{
		return;
	}
	// The backup is for launching the map directly; a campaign operation keeps the campaign's commander.
	if (GameInstance->GetIsCampaignOperation())
	{
		return;
	}
	GameInstance->SetPlayerCommander(PlayerFactionBackupData.PlayerCommander);
}

void AMissionManager::InitMissionSounds(const FMissionSoundSettings MissionSettings)
{
	M_MissionSoundSettings = MissionSettings;
}

void AMissionManager::SetMissionManagerWidgetClass(TSubclassOf<UW_MissionWidgetManager> WidgetClass)
{
	M_WidgetManagerClass = WidgetClass;
}

void AMissionManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopCommandVehicleWarningSystem();

	for (const TPair<TWeakObjectPtr<AActor>, int32>& TrackedActorPair : M_TrackedEnemyActorRefCounts)
	{
		AActor* TrackedActor = TrackedActorPair.Key.Get();
		if (not IsValid(TrackedActor))
		{
			continue;
		}

		TrackedActor->OnDestroyed.RemoveDynamic(this, &AMissionManager::OnTrackedEnemyActorDestroyed);
	}

	M_TrackedEnemyActorRefCounts.Empty();
	M_EnemyUnitDestroyedCallbacks.Empty();
	M_CompletedMissionClassPaths.Empty();
	M_FailedMissionClassPaths.Empty();

	for (UMissionBase* Mission : M_ActiveMissions)
	{
		if (not EnsureMissionIsValid(Mission))
		{
			continue;
		}

		Mission->OnCleanUpMission();
	}

	M_ActiveMissions.Empty();
	M_EndedMissionsWithPendingCallbacks.Empty();
	Super::EndPlay(EndPlayReason);
}

void AMissionManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (int32 MissionIndex = M_ActiveMissions.Num() - 1; MissionIndex >= 0; --MissionIndex)
	{
		UMissionBase* Mission = M_ActiveMissions[MissionIndex];
		if (not EnsureMissionIsValid(Mission))
		{
			continue;
		}
		if (Mission->GetCanCheckTrigger())
		{
			Mission->MissionTrigger->TickTrigger();
		}
		if (Mission->GetCanTickMission())
		{
			Mission->TickMission(DeltaSeconds);
		}
	}
	TickTowSpawnRequests();
	TickCargoVehicleSpawnRequests();
	TickSpawnCommandQueueRequests();
	RemoveFinishedTowSpawnRequests();
	RemoveFinishedCargoVehicleSpawnRequests();
	RemoveFinishedSpawnCommandQueueRequests();
	RemoveCompletedEnemyUnitDestroyedCallbacks();
	PruneEndedMissionsWithoutPendingCallbacks();
	TickLostAllUnitsGlobalAbilityChecks();
	TickCommandVehicleWarningSystem();
}

void AMissionManager::TickCommandVehicleWarningSystem()
{
	if (not M_CommandVehicleWarningState.GetIsActive())
	{
		return;
	}

	ATankMaster* CommandVehicle = M_CommandVehicleWarningState.GetCommandVehicle();
	if (not RTSFunctionLibrary::RTSIsValid(CommandVehicle))
	{
		StopCommandVehicleWarningSystem();
		return;
	}

	UHealthComponent* HealthComponent = CommandVehicle->GetHealthComponent();
	if (not IsValid(HealthComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning tracking stopped because the health component became invalid.");
		StopCommandVehicleWarningSystem();
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		StopCommandVehicleWarningSystem();
		return;
	}

	if (not M_CommandVehicleWarningState.TryBeginTrigger(
		HealthComponent->GetHealthPercentage(),
		World->GetTimeSeconds()))
	{
		return;
	}

	TriggerCommandVehicleWarning();
}

void AMissionManager::TriggerCommandVehicleWarning()
{
	ATankMaster* CommandVehicle = M_CommandVehicleWarningState.GetCommandVehicle();
	if (not RTSFunctionLibrary::RTSIsValid(CommandVehicle))
	{
		StopCommandVehicleWarningSystem();
		return;
	}

	M_CommandVehicleWarningState.CleanupTransientEffects();
	SpawnCommandVehicleWarningEffects(CommandVehicle);
	PlayCommandVehicleWarningPortrait();
}

void AMissionManager::SpawnCommandVehicleWarningEffects(ATankMaster* CommandVehicle)
{
	if (not RTSFunctionLibrary::RTSIsValid(CommandVehicle))
	{
		return;
	}

	USceneComponent* AttachComponent = CommandVehicle->GetRootComponent();
	if (not IsValid(AttachComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning could not spawn attached effects because the vehicle root is invalid.");
		return;
	}

	SpawnCommandVehicleWarningVFX(AttachComponent);
	SpawnCommandVehicleWarningSound(AttachComponent);
}

void AMissionManager::SpawnCommandVehicleWarningVFX(USceneComponent* AttachComponent)
{
	if (not IsValid(AttachComponent))
	{
		return;
	}

	UNiagaraSystem* OneShotVFX = M_CommandVehicleWarningState.GetOneShotVFX();
	if (not IsValid(OneShotVFX))
	{
		return;
	}

	UNiagaraComponent* NiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
		OneShotVFX,
		AttachComponent,
		NAME_None,
		M_CommandVehicleWarningState.GetCommanderOffset(),
		FRotator::ZeroRotator,
		M_CommandVehicleWarningState.GetVFXScale(),
		EAttachLocation::KeepRelativeOffset,
		true,
		ENCPoolMethod::None,
		true,
		true);
	M_CommandVehicleWarningState.SetWarningNiagaraComponent(NiagaraComponent);
}

void AMissionManager::SpawnCommandVehicleWarningSound(USceneComponent* AttachComponent)
{
	if (not IsValid(AttachComponent))
	{
		return;
	}

	USoundBase* OneShotSound = M_CommandVehicleWarningState.GetOneShotSound();
	if (not IsValid(OneShotSound))
	{
		return;
	}

	constexpr float DefaultVolumeMultiplier = 1.0f;
	constexpr float DefaultPitchMultiplier = 1.0f;
	constexpr float StartTimeSeconds = 0.0f;
	UAudioComponent* AudioComponent = UGameplayStatics::SpawnSoundAttached(
		OneShotSound,
		AttachComponent,
		NAME_None,
		M_CommandVehicleWarningState.GetCommanderOffset(),
		EAttachLocation::KeepRelativeOffset,
		true,
		DefaultVolumeMultiplier,
		DefaultPitchMultiplier,
		StartTimeSeconds,
		M_CommandVehicleWarningState.GetSoundAttenuation(),
		M_CommandVehicleWarningState.GetSoundConcurrency(),
		true);
	M_CommandVehicleWarningState.SetWarningAudioComponent(AudioComponent);
}

void AMissionManager::PlayCommandVehicleWarningPortrait()
{
	USoundBase* PortraitVoiceLine = M_CommandVehicleWarningState.GetNextPortraitVoiceLine();
	if (not IsValid(PortraitVoiceLine))
	{
		return;
	}

	UPlayerPortraitManager* PlayerPortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (not IsValid(PlayerPortraitManager))
	{
		RTSFunctionLibrary::ReportError(
			"Command vehicle warning could not play its portrait because PlayerPortraitManager is invalid.");
		return;
	}

	PlayerPortraitManager->PlayPortrait(
		M_CommandVehicleWarningState.GetPortraitType(),
		PortraitVoiceLine);
}


void AMissionManager::TickLostAllUnitsGlobalAbilityChecks()
{
	for (int32 CheckIndex = M_LostAllUnitsGlobalAbilityChecks.Num() - 1; CheckIndex >= 0; --CheckIndex)
	{
		TickLostAllUnitsGlobalAbilityCheck(M_LostAllUnitsGlobalAbilityChecks[CheckIndex]);
	}
}

void AMissionManager::TickLostAllUnitsGlobalAbilityCheck(
	FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck)
{
	if (LostAllUnitsCheck.bM_IsExecutingGlobalAbility)
	{
		return;
	}

	if (not IsValid(LostAllUnitsCheck.M_GlobalAbility))
	{
		RTSFunctionLibrary::ReportError("Lost all units global ability check has no valid global ability.");
		return;
	}

	if (GetHasPlayerUnitsForLostAllUnitsCheck(LostAllUnitsCheck))
	{
		return;
	}

	FVector ExecuteLocation = FVector::ZeroVector;
	if (not TryGetLostAllUnitsGlobalAbilityLocation(LostAllUnitsCheck, ExecuteLocation))
	{
		return;
	}

	ExecuteLostAllUnitsGlobalAbility(LostAllUnitsCheck, ExecuteLocation);
}

bool AMissionManager::GetHasPlayerUnitsForLostAllUnitsCheck(
	const FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError("Lost all units global ability check could not get the game unit manager.");
		return true;
	}

	switch (LostAllUnitsCheck.M_UnitType)
	{
	case EAllUnitType::UNType_Squad:
		return GameUnitManager->GetHasPlayerSquadOfType(LostAllUnitsCheck.M_SquadSubtype);
	case EAllUnitType::UNType_Tank:
		return GameUnitManager->GetHasPlayerTankOfType(LostAllUnitsCheck.M_TankSubtype);
	case EAllUnitType::UNType_Nomadic:
		return GameUnitManager->GetHasPlayerNomadicOfType(LostAllUnitsCheck.M_NomadicSubtype);
	default:
		RTSFunctionLibrary::ReportError("Lost all units global ability check has no supported unit type configured.");
		return true;
	}
}

bool AMissionManager::TryGetLostAllUnitsGlobalAbilityLocation(
	const FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck,
	FVector& OutLocation) const
{
	FVector TargetLocation = FVector::ZeroVector;
	if (LostAllUnitsCheck.M_AirdropLocation == EReinforcementAirdropLocation::OverrideLocation)
	{
		TargetLocation = LostAllUnitsCheck.M_OverrideLocation;
		return TryProjectLostAllUnitsGlobalAbilityLocation(TargetLocation, OutLocation);
	}

	if (not TryGetLostAllUnitsLocationByType(LostAllUnitsCheck.M_AirdropLocation, TargetLocation))
	{
		return false;
	}

	TargetLocation = AddLostAllUnitsCheckOffset(TargetLocation, LostAllUnitsCheck.M_XYOffset);
	return TryProjectLostAllUnitsGlobalAbilityLocation(TargetLocation, OutLocation);
}

bool AMissionManager::TryGetLostAllUnitsLocationByType(
	const EReinforcementAirdropLocation AirdropLocation,
	FVector& OutLocation) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError("Lost all units global ability location could not get the game unit manager.");
		return false;
	}

	AActor* LocationActor = nullptr;
	switch (AirdropLocation)
	{
	case EReinforcementAirdropLocation::CommanderVehicleLocation:
		LocationActor = GameUnitManager->GetPlayerCommandVehicle();
		break;
	case EReinforcementAirdropLocation::HQLocation:
		LocationActor = GameUnitManager->GetPlayerHQ();
		break;
	default:
		RTSFunctionLibrary::ReportError(
			"Lost all units global ability check has no valid airdrop location configured.");
		return false;
	}

	if (IsValid(LocationActor))
	{
		OutLocation = LocationActor->GetActorLocation();
		return true;
	}

	return TryGetFallbackPlayerTankLocation(OutLocation);
}

bool AMissionManager::TryGetFallbackPlayerTankLocation(FVector& OutLocation) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError("Lost all units global ability fallback could not get the game unit manager.");
		return false;
	}

	const TArray<ATankMaster*> PlayerTanks = GameUnitManager->GetPlayerTanks(1);
	for (const ATankMaster* PlayerTank : PlayerTanks)
	{
		if (not IsValid(PlayerTank))
		{
			continue;
		}

		OutLocation = PlayerTank->GetActorLocation();
		return true;
	}

	RTSFunctionLibrary::ReportError(
		"Lost all units global ability check could not resolve a player fallback tank location.");
	return false;
}

FVector AMissionManager::AddLostAllUnitsCheckOffset(const FVector& Location, const FVector2D& XYOffset) const
{
	return Location + FVector(XYOffset.X, XYOffset.Y, 0.f);
}

bool AMissionManager::TryProjectLostAllUnitsGlobalAbilityLocation(
	const FVector& Location,
	FVector& OutProjectedLocation) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}

	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	if (not IsValid(NavSys))
	{
		RTSFunctionLibrary::ReportError("Lost all units global ability check could not get navigation system.");
		return false;
	}

	FNavLocation ProjectedLocation;
	constexpr float ProjectionExtentValue = 500.f;
	const FVector ProjectionExtent(ProjectionExtentValue);
	if (not NavSys->ProjectPointToNavigation(Location, ProjectedLocation, ProjectionExtent))
	{
		RTSFunctionLibrary::ReportError("Lost all units global ability check could not project location to navmesh.");
		return false;
	}

	OutProjectedLocation = ProjectedLocation.Location;
	return true;
}

void AMissionManager::ExecuteLostAllUnitsGlobalAbility(
	FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck,
	const FVector& ExecuteLocation)
{
	UGlobalAbility* GlobalAbility = LostAllUnitsCheck.M_GlobalAbility;
	if (not IsValid(GlobalAbility))
	{
		RTSFunctionLibrary::ReportError("Lost all units global ability became invalid before execution.");
		return;
	}

	LostAllUnitsCheck.bM_IsExecutingGlobalAbility = true;
	GlobalAbility->OnGlobalAbilityEnded.RemoveAll(this);
	GlobalAbility->OnGlobalAbilityEnded.AddUObject(this, &AMissionManager::OnLostAllUnitsGlobalAbilityEnded);
	ExecuteGlobalAbility(GlobalAbility, 1, ExecuteLocation);
}

void AMissionManager::OnLostAllUnitsGlobalAbilityEnded(UGlobalAbility* GlobalAbility)
{
	if (not IsValid(GlobalAbility))
	{
		return;
	}

	for (int32 CheckIndex = M_LostAllUnitsGlobalAbilityChecks.Num() - 1; CheckIndex >= 0; --CheckIndex)
	{
		FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck = M_LostAllUnitsGlobalAbilityChecks[CheckIndex];
		if (LostAllUnitsCheck.M_GlobalAbility != GlobalAbility)
		{
			continue;
		}

		GlobalAbility->OnGlobalAbilityEnded.RemoveAll(this);
		M_GlobalAbilityOneShots.Remove(GlobalAbility);
		if (LostAllUnitsCheck.bM_RenablePostGAComplete)
		{
			LostAllUnitsCheck.bM_IsExecutingGlobalAbility = false;
			continue;
		}

		M_LostAllUnitsGlobalAbilityChecks.RemoveAt(CheckIndex);
	}
}

void AMissionManager::InitMissionManagerWidget()
{
	if (EnsureMissionWidgetIsValid())
	{
		return;
	}

	OnCouldNotInitWidgetManager();
}

void AMissionManager::OnCouldNotInitWidgetManager() const
{
	RTSFunctionLibrary::ReportError("At InitMissionManagerWidget the mission widget manager could not be initialized."
		"\n Reported by mission manager."
		"\n See AMissionManager::InitMissionManagerWidget");
}

void AMissionManager::BeginPlay_InitPlayerController()
{
	ACPPController* PlayerController = FRTS_Statics::GetRTSController(this);
	if (not PlayerController)
	{
		RTSFunctionLibrary::ReportError("Could not get player controller in mission manager.");
		return;
	}
	M_PlayerController = PlayerController;
}


void AMissionManager::OnMainGameUIReadyAndInitialized(UW_MissionWidgetManager* MissionManagerWidget)
{
	if (not EnsureValidPlayerController())
	{
		return;
	}
	SetMissionManagerWidget(MissionManagerWidget);
	HidePlayerGlobalAbilityPanelIfNeeded();
	StartConfiguredMissionsIfNeeded();
}


void AMissionManager::StartConfiguredMissionsIfNeeded()
{
	if (bM_HasStartedConfiguredMissions)
	{
		return;
	}

	if (not EnsureMissionWidgetIsValid())
	{
		OnCouldNotInitWidgetManager();
		return;
	}

	bM_HasStartedConfiguredMissions = true;
	AMissionTestStartAtStage* TestStart = nullptr;
	UMissionBase* const TestStartMission = ApplyTestStartAtStage(TestStart);
	for (UMissionBase* Mission : Missions)
	{
		ActivateNewMission(Mission);
	}
	Missions.Empty();
	if (IsValid(TestStart) && IsValid(TestStartMission))
	{
		TestStart->OnStartMissionActivated(TestStartMission);
	}
}

void AMissionManager::SetMissionManagerWidget(UW_MissionWidgetManager* MissionManagerWidget)
{
	M_MissionWidgetManager = MissionManagerWidget;
}

void AMissionManager::HidePlayerGlobalAbilityPanelIfNeeded() const
{
#if RTS_WITH_ALL_GLOBAL_ABILITIES
	// Ability test target: the player keeps every global ability on every mission.
	return;
#else
	if (not bHideGlobalAbilitiesForPlayer)
	{
		return;
	}

	if (not EnsureValidPlayerController())
	{
		return;
	}

	UMainGameUI* MainGameUI = M_PlayerController.Get()->GetMainMenuUI();
	if (not IsValid(MainGameUI))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Could not hide global abilities because the main game UI is not valid."));
		return;
	}

	MainGameUI->HideGlobalAbilityPanelForMission();
#endif
}

void AMissionManager::BeginPlay_CheckForDifficultyOverrideWithWidget() const
{
	URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (IsValid(GameInstance) && GameInstance->ConsumeRestartWithNewDifficultyRequest())
	{
		return;
	}

	if (not bSetGameDifficultyWithWidget)
	{
		// The Game instance will have determined the difficulty set at post init.
		return;
	}

	constexpr int32 DifficultyWidgetZOrder = 100;
	UW_GameDifficultyPicker* const DifficultyPickerWidget = CreateDifficultyPickerWidget();
	if (not IsValid(DifficultyPickerWidget))
	{
		return;
	}

	DifficultyPickerWidget->AddToViewport(DifficultyWidgetZOrder);
}

UW_GameDifficultyPicker* AMissionManager::CreateDifficultyPickerWidget() const
{
	if (not EnsureValidPlayerController())
	{
		return nullptr;
	}

	if (not GetIsValidGameDifficultyPickerWidgetClass())
	{
		return nullptr;
	}

	UW_GameDifficultyPicker* const DifficultyPickerWidget = CreateWidget<UW_GameDifficultyPicker>(
		M_PlayerController.Get(), M_GameDifficultyPickerWidgetClass);
	if (not IsValid(DifficultyPickerWidget))
	{
		RTSFunctionLibrary::ReportError(
			"Failed to create game difficulty picker widget on mission manager.");
	}

	return DifficultyPickerWidget;
}

bool AMissionManager::GetIsValidGameDifficultyPickerWidgetClass() const
{
	if (IsValid(M_GameDifficultyPickerWidgetClass.Get()))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		TEXT("M_GameDifficultyPickerWidgetClass"),
		TEXT("AMissionManager::GetIsValidGameDifficultyPickerWidgetClass"),
		this
	);
	return false;
}

void AMissionManager::BeginPlay_InitMissionScheduler()
{
	M_MissionScheduler = NewObject<UMissionScheduler>(this);
	if (not IsValid(M_MissionScheduler))
	{
		RTSFunctionLibrary::ReportError("Failed to create MissionScheduler");
		return;
	}

	M_MissionScheduler->RegisterComponent();
}

void AMissionManager::BeginPlay_InitMissionTriggerVolumesManager()
{
	GetIsValidMissionTriggerVolumesManager();
}

bool AMissionManager::EnsureValidPlayerController() const
{
	if (M_PlayerController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Player controller is not valid in mission manager.");
	return false;
}

bool AMissionManager::GetIsValidMissionScheduler() const
{
	if (IsValid(M_MissionScheduler))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_MissionScheduler",
		"GetIsValidMissionScheduler",
		this
	);
	return false;
}

bool AMissionManager::GetIsValidMissionTriggerVolumesManager() const
{
	if (IsValid(M_MissionTriggerVolumesManager))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_MissionTriggerVolumesManager",
		"GetIsValidMissionTriggerVolumesManager",
		this
	);
	return false;
}

void AMissionManager::SetFactionAndCampaignGenerationSettingsWithGameInstance()
{
	const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (not GameInstance)
	{
		RTSFunctionLibrary::ReportError("Could not get game instance in mission manager.");
		return;
	}
	M_CampaignGenerationSettings = GameInstance->GetCampaignGenerationSettings();
	if (not M_CampaignGenerationSettings.bAreSettingsLoaded)
	{
		RTSFunctionLibrary::ReportError("Game instance has no valid Campaign generattion settings loaded while"
			"the mission manager requested it!"
			"\n see AMissionManager::SetCampaignGenerationSettingsWithGameInstance");
	}
	// Note that we do not clash with the player faction override settings in the mission manager as those are used
	// at PostInit rather than beginplay.
	if (GameInstance->GetPlayerFaction() == ERTSFaction::NotInitialised)
	{
		RTSFunctionLibrary::ReportError("Game instance has no valid player faction loaded while"
			"the mission manager requested it!"
			"\n see AMissionManager::SetFactionAndCampaignGenerationSettingsWithGameInstance");
		M_PlayerFaction = ERTSFaction::GerStrikeDivision;
	}
	else
	{
		M_PlayerFaction = GameInstance->GetPlayerFaction();
	}
}

void AMissionManager::SetGameDifficultyWithGameInstance()
{
	const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (not GameInstance)
	{
		RTSFunctionLibrary::ReportError("Could not get game instance in mission manager.");
		return;
	}
	const FRTSGameDifficulty GameDifficulty = GameInstance->GetSelectedGameDifficulty();
	if (not GameDifficulty.bIsInitialized)
	{
		RTSFunctionLibrary::ReportError("Game instance has no valid game difficulty loaded while"
			"the mission manager requested it!"
			"\n see AMissionManager::SetGameDifficultyWithGameInstance"
			"\n WILL LOAD BACKUP PIE DIFFICULTY SETTINGS");
		SetGameDifficultyWithBackupSettingsFromPIE();
		return;
	}
	M_GameDifficulty = GameDifficulty;
	PropagateGameDifficultyToEnemyStrategicAI(M_GameDifficulty);
}

void AMissionManager::RemoveActiveMission(UMissionBase* Mission)
{
	if (not EnsureMissionIsValid(Mission))
	{
		return;
	}
	if (not M_ActiveMissions.Contains(Mission))
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to remove active mission that is not registered as active on the manager"
			"\n Mission : " + Mission->GetName());
	}
	M_ActiveMissions.Remove(Mission);
	KeepEndedMissionWhileCallbacksPending(Mission);
}

bool AMissionManager::EnsureMissionIsValid(UMissionBase* Mission)
{
	if (not IsValid(Mission))
	{
		RTSFunctionLibrary::ReportError("A mission is not valid for the mission manager.");
		return false;
	}
	return true;
}

bool AMissionManager::EnsureMissionWidgetIsValid() const
{
	if (not IsValid(M_MissionWidgetManager))
	{
		RTSFunctionLibrary::ReportError("Mission widget manager is not valid in mission manager.");
		return false;
	}
	return true;
}

bool AMissionManager::EnsureMissionIsNotAlreadyActivated(UMissionBase* Mission)
{
	if (not EnsureMissionIsValid(Mission))
	{
		return false;
	}
	if (M_ActiveMissions.Contains(Mission))
	{
		RTSFunctionLibrary::ReportError("Mission already activated.");
		return false;
	}
	return true;
}

void AMissionManager::PlayMissionSound(const EMissionSoundType SoundType)
{
	switch (SoundType)
	{
	case EMissionSoundType::None:
		return;
	case EMissionSoundType::MissionLoaded:
		PlayMissionLoaded();
		break;
	case EMissionSoundType::MissionCompleted:
		PlayMissionCompleted();
		break;
	case EMissionSoundType::MissionFailed:
		PlayMissionFailed();
		break;
	}
}

void AMissionManager::PlayMissionLoaded()
{
	USoundCue* MissionLoadedSound = M_MissionSoundSettings.MissionLoadedSound;
	if (not IsValid(MissionLoadedSound))
	{
		RTSFunctionLibrary::ReportError("NO mission loaded sound set on mission manager");
		return;
	}
	UGameplayStatics::PlaySound2D(this, MissionLoadedSound, 1, 1, 0,
	                              M_MissionSoundSettings.MissionSoundConcurrency);
}

void AMissionManager::PlayMissionCompleted()
{
	USoundCue* MissionCompletedSound = M_MissionSoundSettings.MissionCompleteSound;
	if (not IsValid(MissionCompletedSound))
	{
		RTSFunctionLibrary::ReportError("NO mission completed sound set on mission manager");
		return;
	}
	UGameplayStatics::PlaySound2D(this, MissionCompletedSound, 1, 1, 0,
	                              M_MissionSoundSettings.MissionSoundConcurrency);
}

void AMissionManager::PlayMissionFailed()
{
	USoundCue* MissionFailedSound = M_MissionSoundSettings.MissionFailedSound;
	if (not IsValid(MissionFailedSound))
	{
		RTSFunctionLibrary::ReportError("NO mission failed sound set on mission manager");
		return;
	}
	UGameplayStatics::PlaySound2D(this, MissionFailedSound, 1, 1, 0,
	                              M_MissionSoundSettings.MissionSoundConcurrency);
}

FMissionTowTeamWeaponSpawnState* AMissionManager::FindTowedTeamWeaponSpawnState(const int32 RequestId)
{
	for (FMissionTowTeamWeaponSpawnState& TowSpawnState : M_TowedTeamWeaponSpawnStates)
	{
		if (TowSpawnState.GetBelongsToRequest(RequestId))
		{
			return &TowSpawnState;
		}
	}
	return nullptr;
}

FMissionCargoSquadWithVehicleSpawnState* AMissionManager::FindCargoVehicleSpawnState(const int32 RequestId)
{
	for (FMissionCargoSquadWithVehicleSpawnState& CargoVehicleSpawnState : M_CargoVehicleSpawnStates)
	{
		if (CargoVehicleSpawnState.GetBelongsToRequest(RequestId))
		{
			return &CargoVehicleSpawnState;
		}
	}

	return nullptr;
}

FMissionSpawnCommandQueueState* AMissionManager::FindSpawnCommandQueueState(const int32 RequestId)
{
	for (FMissionSpawnCommandQueueState& SpawnCommandQueueState : M_SpawnCommandQueueStates)
	{
		if (SpawnCommandQueueState.GetBelongsToRequest(RequestId))
		{
			return &SpawnCommandQueueState;
		}
	}
	return nullptr;
}

void AMissionManager::TryCompleteTowedTeamWeaponSpawnRequest(const int32 RequestId)
{
	FMissionTowTeamWeaponSpawnState* TowSpawnState = FindTowedTeamWeaponSpawnState(RequestId);
	if (not EnsureValidTowedTeamWeaponSpawnState(TowSpawnState))
	{
		return;
	}

	TowSpawnState->TryFinishInstantTow();
}

void AMissionManager::TryProgressCargoVehicleSpawnRequest(const int32 RequestId)
{
	FMissionCargoSquadWithVehicleSpawnState* CargoVehicleSpawnState = FindCargoVehicleSpawnState(RequestId);
	if (not EnsureValidCargoVehicleSpawnState(CargoVehicleSpawnState))
	{
		return;
	}

	CargoVehicleSpawnState->TryProgressState();
}

void AMissionManager::TryTickSpawnCommandQueueRequest(const int32 RequestId)
{
	FMissionSpawnCommandQueueState* SpawnCommandQueueState = FindSpawnCommandQueueState(RequestId);
	if (not EnsureValidSpawnCommandQueueState(SpawnCommandQueueState))
	{
		return;
	}
	SpawnCommandQueueState->TickExecution();
}

void AMissionManager::RemoveFinishedTowSpawnRequests()
{
	M_TowedTeamWeaponSpawnStates.RemoveAll([](const FMissionTowTeamWeaponSpawnState& TowSpawnState)-> bool
	{
		return TowSpawnState.GetIsFinished();
	});
}

void AMissionManager::RemoveFinishedCargoVehicleSpawnRequests()
{
	M_CargoVehicleSpawnStates.RemoveAll([](const FMissionCargoSquadWithVehicleSpawnState& CargoVehicleSpawnState)-> bool
	{
		return CargoVehicleSpawnState.GetIsFinished();
	});
}

void AMissionManager::RemoveFinishedSpawnCommandQueueRequests()
{
	M_SpawnCommandQueueStates.RemoveAll([](const FMissionSpawnCommandQueueState& SpawnCommandQueueState)-> bool
	{
		return SpawnCommandQueueState.GetIsFinished();
	});
}

void AMissionManager::TickTowSpawnRequests()
{
	for (FMissionTowTeamWeaponSpawnState& TowSpawnState : M_TowedTeamWeaponSpawnStates)
	{
		if (TowSpawnState.GetIsFinished())
		{
			continue;
		}

		TowSpawnState.TryFinishInstantTow();
	}
}

void AMissionManager::TickCargoVehicleSpawnRequests()
{
	for (FMissionCargoSquadWithVehicleSpawnState& CargoVehicleSpawnState : M_CargoVehicleSpawnStates)
	{
		if (CargoVehicleSpawnState.GetIsFinished())
		{
			continue;
		}

		CargoVehicleSpawnState.TryProgressState();
	}
}

void AMissionManager::TickSpawnCommandQueueRequests()
{
	for (FMissionSpawnCommandQueueState& SpawnCommandQueueState : M_SpawnCommandQueueStates)
	{
		if (SpawnCommandQueueState.GetIsFinished())
		{
			continue;
		}
		SpawnCommandQueueState.TickExecution();
	}
}

bool AMissionManager::EnsureValidTowedTeamWeaponSpawnState(FMissionTowTeamWeaponSpawnState* TowSpawnState) const
{
	if (TowSpawnState != nullptr)
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Mission manager could not find requested tow spawn state.");
	return false;
}

bool AMissionManager::EnsureValidCargoVehicleSpawnState(
	FMissionCargoSquadWithVehicleSpawnState* CargoVehicleSpawnState) const
{
	if (CargoVehicleSpawnState != nullptr)
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Mission manager could not find requested cargo vehicle spawn state.");
	return false;
}

bool AMissionManager::EnsureValidSpawnCommandQueueState(FMissionSpawnCommandQueueState* SpawnCommandQueueState) const
{
	if (SpawnCommandQueueState != nullptr)
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Mission manager could not find requested spawn command queue state.");
	return false;
}

bool AMissionManager::EnsureValidTowAsyncSpawner(ARTSAsyncSpawner* RTSAsyncSpawner) const
{
	if (IsValid(RTSAsyncSpawner))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Mission manager failed SpawnTowedTeamWeapon because async spawner is invalid.");
	return false;
}

bool AMissionManager::EnsureValidSpawnCommandQueueAsyncSpawner(ARTSAsyncSpawner* RTSAsyncSpawner) const
{
	if (IsValid(RTSAsyncSpawner))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(
		"Mission manager failed SpawnActorAtLocationWithCommandQueue because async spawner is invalid.");
	return false;
}

bool AMissionManager::EnsureEnemyControllerIsValid(const AEnemyController* EnemyController) const
{
	if (IsValid(EnemyController))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Mission manager could not fetch a valid enemy controller.");
	return false;
}

TArray<AActor*> AMissionManager::GetEnemyActorsForQueryType(const EEnemyUnitQueryType EnemyUnitQueryType) const
{
	TArray<AActor*> EnemyActors;
	const TArray<AEnemyController*> EnemyControllers = FRTS_Statics::GetAllEnemyControllers(this);
	if (EnemyControllers.IsEmpty())
	{
		(void)EnsureEnemyControllerIsValid(nullptr);
		return EnemyActors;
	}

	const bool bTrackTanks = EnemyUnitQueryType == EEnemyUnitQueryType::TrackTanks
		|| EnemyUnitQueryType == EEnemyUnitQueryType::TrackTanksAndSquads;
	const bool bTrackSquads = EnemyUnitQueryType == EEnemyUnitQueryType::TrackSquads
		|| EnemyUnitQueryType == EEnemyUnitQueryType::TrackTanksAndSquads;
	for (const AEnemyController* EnemyController : EnemyControllers)
	{
		// The mission's enemies are the AI players the human fights; an AI player allied to the human is not tracked.
		if (not IsValid(EnemyController) || not FRTSPlayers::IsHostileToHuman(EnemyController->GetControlledPlayer()))
		{
			continue;
		}
		if (bTrackTanks)
		{
			EnemyActors.Append(EnemyController->GetAllTankActorsInFormations());
		}
		if (bTrackSquads)
		{
			EnemyActors.Append(EnemyController->GetAllSquadControllerActorsInFormations());
		}
	}

	return EnemyActors;
}

void AMissionManager::RegisterTrackedEnemyActor(AActor* EnemyActor)
{
	if (not RTSFunctionLibrary::RTSIsValid(EnemyActor))
	{
		return;
	}

	TWeakObjectPtr<AActor> WeakEnemyActor = EnemyActor;
	const int32 ExistingRefCount = M_TrackedEnemyActorRefCounts.FindRef(WeakEnemyActor);
	if (ExistingRefCount > 0)
	{
		M_TrackedEnemyActorRefCounts.Add(WeakEnemyActor, ExistingRefCount + 1);
		return;
	}

	EnemyActor->OnDestroyed.AddUniqueDynamic(this, &AMissionManager::OnTrackedEnemyActorDestroyed);
	M_TrackedEnemyActorRefCounts.Add(WeakEnemyActor, 1);
}

void AMissionManager::UnregisterTrackedEnemyActor(AActor* EnemyActor)
{
	if (EnemyActor == nullptr)
	{
		return;
	}

	TWeakObjectPtr<AActor> WeakEnemyActor = EnemyActor;
	const int32 ExistingRefCount = M_TrackedEnemyActorRefCounts.FindRef(WeakEnemyActor);
	if (ExistingRefCount <= 1)
	{
		M_TrackedEnemyActorRefCounts.Remove(WeakEnemyActor);
		if (IsValid(EnemyActor))
		{
			EnemyActor->OnDestroyed.RemoveDynamic(this, &AMissionManager::OnTrackedEnemyActorDestroyed);
		}
		return;
	}

	M_TrackedEnemyActorRefCounts.Add(WeakEnemyActor, ExistingRefCount - 1);
}

void AMissionManager::RemoveCompletedEnemyUnitDestroyedCallbacks()
{
	for (int32 CallbackIndex = M_EnemyUnitDestroyedCallbacks.Num() - 1; CallbackIndex >= 0; --CallbackIndex)
	{
		FMissionEnemyUnitDestroyedCallbackState& CallbackState = M_EnemyUnitDestroyedCallbacks[CallbackIndex];
		CallbackState.TryNotifyMission();
		if (not CallbackState.GetShouldCleanup())
		{
			continue;
		}

		for (AActor* TrackedActor : CallbackState.GetTrackedActorsForCleanup())
		{
			UnregisterTrackedEnemyActor(TrackedActor);
		}

		M_EnemyUnitDestroyedCallbacks.RemoveAtSwap(CallbackIndex);
	}
}

void AMissionManager::OnTrackedEnemyActorDestroyed(AActor* DestroyedActor)
{
	// A client of a networked match takes a copy out of its world because the host said so: what follows from
	// a destroyed enemy is the host's to decide. Never true in a standalone game.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	for (FMissionEnemyUnitDestroyedCallbackState& CallbackState : M_EnemyUnitDestroyedCallbacks)
	{
		if (not CallbackState.GetIsTrackingActor(DestroyedActor))
		{
			continue;
		}

		CallbackState.OnTrackedActorDestroyed(DestroyedActor);
	}

	UnregisterTrackedEnemyActor(DestroyedActor);
	RemoveCompletedEnemyUnitDestroyedCallbacks();
}

FTrainingOption AMissionManager::SelectSeededTankOption(const TArray<ETankSubtype>& TankOptions)
{
	FTrainingOption Option = FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T26));
	// Ensure the array is not empty to avoid division by zero
	if (TankOptions.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("TankOptions array is empty. Returning default FTrainingOptions."));
		return Option;
	}

	// Use the GenerationSeed to determine the index. Cast to uint32 so negative seeds stay in bounds.
	const int32 Index = static_cast<int32>(
		static_cast<uint32>(GetGenerationSeed()) % static_cast<uint32>(TankOptions.Num())
	);

	// Return the selected option
	Option.SubtypeValue = static_cast<uint8>(TankOptions[Index]);
	return Option;
}

FTrainingOption AMissionManager::SelectSeededSquadOption(const TArray<ESquadSubtype>& SquadOptions)
{
	FTrainingOption Option = FTrainingOption(EAllUnitType::UNType_Squad,
	                                         static_cast<uint8>(ESquadSubtype::Squad_Rus_HazmatEngineers));
	// Ensure the array is not empty to avoid division by zero
	if (SquadOptions.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("SquadOptions array is empty. Returning default FTrainingOptions."));
		return Option;
	}

	// Use the GenerationSeed to determine the index. Cast to uint32 so negative seeds stay in bounds.
	const int32 Index = static_cast<int32>(
		static_cast<uint32>(GetGenerationSeed()) % static_cast<uint32>(SquadOptions.Num())
	);

	// Return the selected option
	Option.SubtypeValue = static_cast<uint8>(SquadOptions[Index]);
	return Option;
}

void AMissionManager::SpawnSeededChoiceGroups(const TArray<FSeededChoices>& SeededChoicesArray,
                                              UMissionBase* Mission,
                                              const int32 ID)
{
	if (not EnsureMissionIsValid(Mission))
	{
		return;
	}

	const int32 SeededSpawnBatchRequestId = M_NextSeededSpawnBatchRequestId++;
	FMissionSeededSpawnBatchState& SeededSpawnBatchState = M_SeededSpawnBatchStates.FindOrAdd(
		SeededSpawnBatchRequestId
	);
	SeededSpawnBatchState.Init(Mission, ID);

	for (int32 GroupIndex = 0; GroupIndex < SeededChoicesArray.Num(); ++GroupIndex)
	{
		const FSeededChoices& SeededChoicesGroup = SeededChoicesArray[GroupIndex];
		if (SeededChoicesGroup.Choices.IsEmpty())
		{
			continue;
		}

		const int32 SelectedChoiceIndex = GetSeededChoiceIndex(SeededChoicesGroup.Choices, GroupIndex);
		if (not SeededChoicesGroup.Choices.IsValidIndex(SelectedChoiceIndex))
		{
			continue;
		}

		const FSeededSpawnChoice& SelectedChoice = SeededChoicesGroup.Choices[SelectedChoiceIndex];
		if (not GetIsSeededChoiceConfigured(SelectedChoice))
		{
			RTSFunctionLibrary::ReportError(
				"Mission manager selected a seeded choice with empty TrainingOptionSpawns and SoftActorSpawns."
			);
			continue;
		}

		SpawnSeededChoice(SelectedChoice, SeededSpawnBatchRequestId);
	}

	SeededSpawnBatchState.MarkRegistrationComplete();
	TryCompleteSeededSpawnBatch(SeededSpawnBatchRequestId);
}

void AMissionManager::SpawnSeededChoice(
	const FSeededSpawnChoice& SeededChoice,
	const int32 SeededSpawnBatchRequestId)
{
	SpawnSeededChoiceTrainingOptions(SeededChoice.TrainingOptionSpawns, SeededSpawnBatchRequestId);
	SpawnSeededChoiceSoftActors(SeededChoice.SoftActorSpawns, SeededSpawnBatchRequestId);
}

void AMissionManager::SpawnSeededChoiceTrainingOptions(
	const TArray<FSeededSpawnTrainingOptionEntry>& TrainingOptionSpawns,
	const int32 SeededSpawnBatchRequestId)
{
	if (TrainingOptionSpawns.IsEmpty())
	{
		return;
	}

	ARTSAsyncSpawner* RTSAsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not EnsureValidTowAsyncSpawner(RTSAsyncSpawner))
	{
		return;
	}

	for (const FSeededSpawnTrainingOptionEntry& TrainingOptionSpawn : TrainingOptionSpawns)
	{
		if (TrainingOptionSpawn.TrainingOption.IsNone())
		{
			continue;
		}

		FMissionSeededSpawnBatchState* SeededSpawnBatchState = M_SeededSpawnBatchStates.Find(
			SeededSpawnBatchRequestId
		);
		if (not SeededSpawnBatchState)
		{
			RTSFunctionLibrary::ReportError(
				"Mission manager failed to find seeded spawn batch state before starting an async training-option spawn."
			);
			return;
		}

		const int32 SpawnResultIndex = SeededSpawnBatchState->RegisterPendingSpawn();

		const TSharedRef<bool, ESPMode::NotThreadSafe> bCallbackTriggered = MakeShared<bool, ESPMode::NotThreadSafe>(
			false
		);
		const TWeakObjectPtr<AMissionManager> WeakMissionManager(this);
		const bool bRequestStarted = RTSAsyncSpawner->AsyncSpawnOptionAtLocation(
			TrainingOptionSpawn.TrainingOption,
			TrainingOptionSpawn.SpawnLocation,
			this,
			SeededSpawnBatchRequestId,
			[WeakMissionManager, bCallbackTriggered, SpawnResultIndex](const FTrainingOption&, AActor* SpawnedActor,
			                                                           const int32 ID)
			{
				*bCallbackTriggered = true;
				if (not WeakMissionManager.IsValid())
				{
					return;
				}

				WeakMissionManager->HandleSeededSpawnBatchItemComplete(ID, SpawnResultIndex, SpawnedActor);
			}, FRotator::ZeroRotator
		);

		if (not bRequestStarted && not*bCallbackTriggered)
		{
			HandleSeededSpawnBatchItemComplete(SeededSpawnBatchRequestId, SpawnResultIndex, nullptr);
		}
	}
}

void AMissionManager::SpawnSeededChoiceSoftActors(
	const TArray<FSeededSpawnSoftActorEntry>& SoftActorSpawns,
	const int32 SeededSpawnBatchRequestId)
{
	if (SoftActorSpawns.IsEmpty())
	{
		return;
	}

	for (const FSeededSpawnSoftActorEntry& SoftActorSpawn : SoftActorSpawns)
	{
		if (SoftActorSpawn.ActorClass.IsNull())
		{
			continue;
		}

		FMissionSeededSpawnBatchState* SeededSpawnBatchState = M_SeededSpawnBatchStates.Find(
			SeededSpawnBatchRequestId
		);
		if (not SeededSpawnBatchState)
		{
			RTSFunctionLibrary::ReportError(
				"Mission manager failed to find seeded spawn batch state before starting an async soft-actor load."
			);
			return;
		}

		const int32 SpawnResultIndex = SeededSpawnBatchState->RegisterPendingSpawn();

		const TSoftClassPtr<AActor> ActorClassToLoad = SoftActorSpawn.ActorClass;
		const FVector SpawnLocation = SoftActorSpawn.SpawnLocation;
		const TWeakObjectPtr<AMissionManager> WeakMissionManager = this;
		const TWeakObjectPtr<AActor> WeakSpawnOwner(this);
		TSharedPtr<FStreamableHandle> LoadingHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			ActorClassToLoad.ToSoftObjectPath(),
			FStreamableDelegate::CreateLambda(
				[
					WeakMissionManager,
					WeakSpawnOwner,
					ActorClassToLoad,
					SpawnLocation,
					SeededSpawnBatchRequestId,
					SpawnResultIndex
				]()
				{
					if (not WeakMissionManager.IsValid())
					{
						return;
					}

					WeakMissionManager->HandleSeededSpawnSoftActorLoadComplete(
						SeededSpawnBatchRequestId,
						SpawnResultIndex,
						ActorClassToLoad,
						SpawnLocation,
						WeakSpawnOwner
					);
				})
		);

		if (LoadingHandle.IsValid())
		{
			M_SeededSpawnAssetLoadHandles.Add(LoadingHandle);
			continue;
		}

		HandleSeededSpawnBatchItemComplete(SeededSpawnBatchRequestId, SpawnResultIndex, nullptr);
	}
}

void AMissionManager::HandleSeededSpawnBatchItemComplete(
	const int32 SeededSpawnBatchRequestId,
	const int32 SpawnResultIndex,
	AActor* SpawnedActor)
{
	FMissionSeededSpawnBatchState* SeededSpawnBatchState = M_SeededSpawnBatchStates.Find(
		SeededSpawnBatchRequestId
	);
	if (not SeededSpawnBatchState)
	{
		return;
	}

	SeededSpawnBatchState->CompletePendingSpawn(SpawnResultIndex, SpawnedActor);
	TryCompleteSeededSpawnBatch(SeededSpawnBatchRequestId);
}

void AMissionManager::HandleSeededSpawnSoftActorLoadComplete(
	const int32 SeededSpawnBatchRequestId,
	const int32 SpawnResultIndex,
	const TSoftClassPtr<AActor>& ActorClassToLoad,
	const FVector& SpawnLocation,
	const TWeakObjectPtr<AActor>& WeakSpawnOwner)
{
	UWorld* MissionWorld = GetWorld();
	if (not MissionWorld)
	{
		HandleSeededSpawnBatchItemComplete(SeededSpawnBatchRequestId, SpawnResultIndex, nullptr);
		return;
	}

	UClass* LoadedClass = ActorClassToLoad.Get();
	if (not IsValid(LoadedClass))
	{
		HandleSeededSpawnBatchItemComplete(SeededSpawnBatchRequestId, SpawnResultIndex, nullptr);
		return;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = WeakSpawnOwner.IsValid() ? WeakSpawnOwner.Get() : this;
	SpawnParameters.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AActor* SpawnedActor = MissionWorld->SpawnActor<AActor>(
		LoadedClass,
		SpawnLocation,
		FRotator::ZeroRotator,
		SpawnParameters
	);
	HandleSeededSpawnBatchItemComplete(SeededSpawnBatchRequestId, SpawnResultIndex, SpawnedActor);
}

void AMissionManager::TryCompleteSeededSpawnBatch(const int32 SeededSpawnBatchRequestId)
{
	FMissionSeededSpawnBatchState* SeededSpawnBatchState = M_SeededSpawnBatchStates.Find(
		SeededSpawnBatchRequestId
	);
	if (not SeededSpawnBatchState || not SeededSpawnBatchState->GetCanNotifyMission())
	{
		return;
	}

	const TWeakObjectPtr<UMissionBase> WeakMission = SeededSpawnBatchState->GetMission();
	const int32 CallbackID = SeededSpawnBatchState->GetCallbackID();
	const TArray<AActor*> SpawnedActors = SeededSpawnBatchState->GetValidSpawnedActors();
	M_SeededSpawnBatchStates.Remove(SeededSpawnBatchRequestId);

	if (WeakMission.IsValid())
	{
		WeakMission->OnSeededChoiceGroupsSpawnComplete(SpawnedActors, CallbackID);
	}
}

int32 AMissionManager::GetSeededChoiceIndex(const TArray<FSeededSpawnChoice>& Choices, const int32 GroupIndex)
{
	if (Choices.IsEmpty())
	{
		return INDEX_NONE;
	}

	const int32 CampaignSeed = GetGenerationSeed();
	const uint32 SeedHash = HashCombineFast(
		static_cast<uint32>(CampaignSeed),
		static_cast<uint32>(GroupIndex + 1)
	);
	return static_cast<int32>(SeedHash % static_cast<uint32>(Choices.Num()));
}

bool AMissionManager::GetIsSeededChoiceConfigured(const FSeededSpawnChoice& SeededChoice) const
{
	return SeededChoice.TrainingOptionSpawns.Num() > 0 || SeededChoice.SoftActorSpawns.Num() > 0;
}

void AMissionManager::SetGameDifficultyWithBackupSettingsFromPIE()
{
	const URTSGameInstancePIEDeveloperSettings* const PIEStartupSettings = GetDefault<
		URTSGameInstancePIEDeveloperSettings>();
	if (PIEStartupSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("PIE startup settings were missing while attempting to load"
			"backup difficulty settings in mission manager."));
		return;
	}

	if (not PIEStartupSettings->bApplyPIEStartupOverrides)
	{
		return;
	}

	FRTSGameDifficulty PIEGameDifficulty;
	PIEGameDifficulty.DifficultyLevel = PIEStartupSettings->DifficultyLevel;
	PIEGameDifficulty.DifficultyPercentage = PIEStartupSettings->DifficultyPercentage;
	PIEGameDifficulty.bIsInitialized = true;
	M_GameDifficulty = PIEGameDifficulty;
}

void AMissionManager::SetGameCampaignGenerationSettingsWithBackupSettingsFromPIE()
{
	const URTSGameInstancePIEDeveloperSettings* const PIEStartupSettings = GetDefault<
		URTSGameInstancePIEDeveloperSettings>();
	if (PIEStartupSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("PIE startup settings were missing while attempting to load"
			"backup difficulty settings in mission manager."));
		return;
	}

	if (not PIEStartupSettings->bApplyPIEStartupOverrides)
	{
		return;
	}

	FCampaignGenerationSettings PIECampaignGenerationSettings;
	PIECampaignGenerationSettings.bAreSettingsLoaded = true;
	PIECampaignGenerationSettings.GenerationSeed = PIEStartupSettings->CampaignGenerationSeed;
	PIECampaignGenerationSettings.EnemyWorldPersonality = PIEStartupSettings->EnemyWorldPersonality;
	M_CampaignGenerationSettings = PIECampaignGenerationSettings;
}

void AMissionManager::PropagateGameDifficultyToEnemyStrategicAI(const FRTSGameDifficulty& GameDifficulty) const
{
	// Every AI player's controller plays at the mission's difficulty.
	const TArray<AEnemyController*> EnemyAIControllers = FRTS_Statics::GetAllEnemyControllers(this);
	if (EnemyAIControllers.IsEmpty())
	{
		(void)EnsureEnemyControllerIsValid(nullptr);
		return;
	}
	for (const AEnemyController* EnemyAIController : EnemyAIControllers)
	{
		PropagateGameDifficultyToEnemyController(EnemyAIController, GameDifficulty);
	}
}

void AMissionManager::PropagateGameDifficultyToEnemyController(
	const AEnemyController* EnemyAIController,
	const FRTSGameDifficulty& GameDifficulty) const
{
	if (not EnsureEnemyControllerIsValid(EnemyAIController))
	{
		return;
	}
	UEnemyStrategicAIComponent* const StrategicAIComponent = EnemyAIController->GetEnemyStrategicAIComponent();
	if (not IsValid(StrategicAIComponent))
	{
		RTSFunctionLibrary::ReportError(
			"Failed to propagate the game difficulty to the enemy AI controller's blackboard"
			"as its strategic AI component is invalid!!");
		return;
	}

	FStrategicAIBlackboard& StrategicAIBlackboard = StrategicAIComponent->GetEditableStrategicAIBlackboard();
	StrategicAIBlackboard.GameDifficulty = GameDifficulty;
}

void AMissionManager::StartEnemyStrategicAIThinkingFromMission() const
{
	// Every AI player's controller that waits for the mission trigger starts thinking.
	const TArray<AEnemyController*> EnemyAIControllers = FRTS_Statics::GetAllEnemyControllers(this);
	if (EnemyAIControllers.IsEmpty())
	{
		(void)EnsureEnemyControllerIsValid(nullptr);
		return;
	}
	for (AEnemyController* EnemyAIController : EnemyAIControllers)
	{
		if (IsValid(EnemyAIController))
		{
			EnemyAIController->StartStrategicAIThinkingFromMission();
		}
	}
}


void AMissionManager::TriggerDefeat(const ERTSDefeatType DefeatType)
{
	if (DefeatType == ERTSDefeatType::Uninitialized)
	{
		RTSFunctionLibrary::ReportError("Mission manager received TriggerDefeat with Uninitialized defeat type.");
		return;
	}
	if (not EnsureValidPlayerController())
	{
		return;
	}
	PlayEndStateMusic(ERTSMusicType::Defeat);
	M_PlayerController->PauseAndLockGame(true);
	ShowMissionEnd(EMissionDebriefOutcome::Defeat, GetDefeatReasonText(DefeatType), false);
}

void AMissionManager::TriggerVictory(const bool bShowBackToMenu)
{
	TriggerVictoryWithReason(bShowBackToMenu, NSLOCTEXT("MissionEnd", "VictoryReason", "All objectives secured"));
}

void AMissionManager::TriggerVictoryWithReason(const bool bShowBackToMenu, const FText& ReasonText)
{
	if (not EnsureValidPlayerController())
	{
		return;
	}
	PlayEndStateMusic(ERTSMusicType::Victory);
	if (URTSGameInstance* CampaignGameInstance = Cast<URTSGameInstance>(GetGameInstance()))
	{
		// No effect outside a campaign operation. A defeat is only reported when the player gives the mission up.
		CampaignGameInstance->ReportWorldMissionResult(EWorldMissionOutcome::Victory);
	}
	if (not M_MissionEndWidget && M_MissionEndWidgetClass.LoadSynchronous() == nullptr)
	{
		// Without the end screen a paused and locked game would leave the player stuck: continue at once instead.
		RTSFunctionLibrary::ReportError("Mission manager has no mission end widget class; continuing without an end screen.");
		UGameplayStatics::OpenLevelBySoftObjectPtr(this, GetVictoryContinueLevel(), true, FString());
		return;
	}
	M_PlayerController->PauseAndLockGame(true);
	if (bShowBackToMenu)
	{
		(void)GetIsValidMenuLevelToLoadOnVictory();
	}
	ShowMissionEnd(EMissionDebriefOutcome::Victory, ReasonText, bShowBackToMenu);
}

void AMissionManager::ShowMissionEnd(const EMissionDebriefOutcome Outcome, const FText& ReasonText,
                                     const bool bShowBackToMenu)
{
	if (IsValid(M_MissionEndWidget) && M_MissionEndWidget->IsInViewport())
	{
		// The mission already ended; a second victory or defeat call changes nothing.
		return;
	}
	// The end screen owns the whole screen: the HUD and the mission list go away as in a cinematic.
	M_PlayerController->OnCinematicTakeOver(true);
	SetMissionWidgetManagerVisibility(false);
	UW_MissionEnd* const EndWidget = ShowMissionEnd_CreateWidget(Outcome, ReasonText, bShowBackToMenu);
	if (not IsValid(EndWidget))
	{
		return;
	}
	if (not ShowMissionEnd_StartStage(Outcome))
	{
		EndWidget->SkipFadeIn();
		EndWidget->RevealButtons();
	}
}

UW_MissionEnd* AMissionManager::ShowMissionEnd_CreateWidget(const EMissionDebriefOutcome Outcome,
                                                            const FText& ReasonText, const bool bShowBackToMenu)
{
	if (not M_MissionEndWidget)
	{
		const TSubclassOf<UW_MissionEnd> WidgetClass = M_MissionEndWidgetClass.LoadSynchronous();
		if (WidgetClass == nullptr)
		{
			RTSFunctionLibrary::ReportError("Mission manager could not load the mission end widget class.");
			return nullptr;
		}
		M_MissionEndWidget = CreateWidget<UW_MissionEnd>(M_PlayerController.Get(), WidgetClass);
		if (not IsValid(M_MissionEndWidget))
		{
			RTSFunctionLibrary::ReportError("Mission manager failed to create the mission end widget.");
			return nullptr;
		}
	}
	// The game is already paused and locked here, so a missing level must not stop the end screen: the player
	// would be stuck. A missing level is still reported, and the widget falls back to the main menu map.
	M_MissionEndWidget->SetupEndScreen(Outcome, ReasonText, GetVictoryContinueLevel(),
	                                   GetVictoryMenuLevelOrDefaultMap(), bShowBackToMenu);
	constexpr int32 MissionEndWidgetZOrder = 300;
	M_MissionEndWidget->AddToViewport(MissionEndWidgetZOrder);
	return M_MissionEndWidget;
}

bool AMissionManager::ShowMissionEnd_StartStage(const EMissionDebriefOutcome Outcome)
{
	UWorld* const World = GetWorld();
	if (M_DebriefStageClass == nullptr || World == nullptr)
	{
		return false;
	}
	// High above any map: the stage is a closed room, so neither the level nor its fog reach into it.
	const FVector StageLocation(0.0, 0.0, 250000.0);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_DebriefStage = World->SpawnActor<AMissionDebriefStage>(M_DebriefStageClass, StageLocation, FRotator::ZeroRotator,
	                                                        SpawnParameters);
	if (not IsValid(M_DebriefStage))
	{
		RTSFunctionLibrary::ReportError("Mission manager could not spawn the mission debrief stage.");
		return false;
	}
	M_DebriefStage->OnButtonsDue.BindUObject(this, &AMissionManager::HandleDebriefButtonsDue);
	if (M_DebriefStage->StartDebrief(Outcome, M_PlayerController.Get()))
	{
		return true;
	}
	M_DebriefStage->Destroy();
	M_DebriefStage = nullptr;
	return false;
}

void AMissionManager::HandleDebriefButtonsDue()
{
	if (not IsValid(M_MissionEndWidget))
	{
		return;
	}
	M_MissionEndWidget->RevealButtons();
}

FText AMissionManager::GetDefeatReasonText(const ERTSDefeatType DefeatType)
{
	switch (DefeatType)
	{
	case ERTSDefeatType::LostHQ:
		return NSLOCTEXT("MissionEnd", "LostHQ", "Headquarters destroyed");
	case ERTSDefeatType::LostCommandVehicle:
		return NSLOCTEXT("MissionEnd", "LostCommandVehicle", "Command vehicle lost");
	case ERTSDefeatType::LostMainObjective:
		return NSLOCTEXT("MissionEnd", "LostMainObjective", "Main objective failed");
	case ERTSDefeatType::SkirmishEliminated:
		return NSLOCTEXT("MissionEnd", "SkirmishEliminated", "All production lost");
	default:
		return NSLOCTEXT("MissionEnd", "Defeated", "The mission was lost");
	}
}

TSoftObjectPtr<UWorld> AMissionManager::GetVictoryContinueLevel() const
{
	// A campaign operation always returns to the world map, whatever this map was set up to continue to.
	const URTSGameInstance* CampaignGameInstance = Cast<URTSGameInstance>(GetGameInstance());
	if (IsValid(CampaignGameInstance) && CampaignGameInstance->GetIsCampaignOperation())
	{
		return URTSGameInstance::GetWorldCampaignMap();
	}
	return GetIsValidMapToLoadOnContinueVictory() ? M_MapToLoadOnContinueVictory : GetVictoryMenuLevelOrDefaultMap();
}

TSoftObjectPtr<UWorld> AMissionManager::GetVictoryMenuLevelOrDefaultMap() const
{
	if (not M_MenuLevelToLoadOnVictory.IsNull())
	{
		return M_MenuLevelToLoadOnVictory;
	}
	// The project's default map leads to the main menu, as the escape menu's exit does.
	const UGameMapsSettings* GameMapsSettings = GetDefault<UGameMapsSettings>();
	return GameMapsSettings != nullptr
		       ? TSoftObjectPtr<UWorld>(FSoftObjectPath(GameMapsSettings->GetGameDefaultMap()))
		       : TSoftObjectPtr<UWorld>();
}

bool AMissionManager::GetIsValidMapToLoadOnContinueVictory() const
{
	if (not M_MapToLoadOnContinueVictory.IsNull())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_MapToLoadOnContinueVictory",
		"GetIsValidMapToLoadOnContinueVictory",
		this
	);
	return false;
}

bool AMissionManager::GetIsValidMenuLevelToLoadOnVictory() const
{
	if (not M_MenuLevelToLoadOnVictory.IsNull())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_MenuLevelToLoadOnVictory",
		"GetIsValidMenuLevelToLoadOnVictory",
		this
	);
	return false;
}

void AMissionManager::PlayEndStateMusic(const ERTSMusicType MusicType) const
{
	const URTSGameInstance* RTSGameInstance = Cast<URTSGameInstance>(GetGameInstance());
	if (not IsValid(RTSGameInstance))
	{
		RTSFunctionLibrary::ReportError("Mission manager failed to play end state music because game instance is invalid.");
		return;
	}

	URTSMusicManager* MusicManager = RTSGameInstance->GetMusicManager();
	if (not IsValid(MusicManager))
	{
		RTSFunctionLibrary::ReportError("Mission manager failed to play end state music because music manager is invalid.");
		return;
	}

	// The mission is over: the end music must stay, whatever still fights.
	if (URTSDynamicMusicSubsystem* const DynamicMusicSubsystem = URTSDynamicMusicSubsystem::Get(this))
	{
		DynamicMusicSubsystem->StopDynamicMusic();
	}
	MusicManager->PlayNewMusicTracks(MusicType);
}

int32 AMissionManager::GetGenerationSeed()
{
	if (not M_CampaignGenerationSettings.bAreSettingsLoaded)
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager requested campaign generation seed but settings were not loaded."
			"\n WILL LOAD BACKUP PIE SETTINGS INSTEAD");
		SetGameCampaignGenerationSettingsWithBackupSettingsFromPIE();
	}
	return M_CampaignGenerationSettings.GenerationSeed;
}
