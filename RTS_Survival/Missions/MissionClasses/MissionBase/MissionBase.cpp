#include "MissionBase.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Components/ActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/Audio/Settings/RTSAudioType.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/RouteHighlights/RTSMiniMapRouteHighlightSubsystem.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionCinematicTakeOverSession.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionLocationIntroSession.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/TriggerAreas/TriggerArea.h"
#include "RTS_Survival/Missions/MissionTrigger/MissionTrigger.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/GameUI/InfoTakeover/InfoTakeoverSubsystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
namespace MissionBaseFilePrivate
{
	EAttachmentRule ToNativeAttachmentRule(const EMissionAttachmentRule Rule)
	{
		switch (Rule)
		{
		case EMissionAttachmentRule::KeepRelative:
			return EAttachmentRule::KeepRelative;
		case EMissionAttachmentRule::KeepWorld:
			return EAttachmentRule::KeepWorld;
		case EMissionAttachmentRule::SnapToTarget:
			return EAttachmentRule::SnapToTarget;
		default:
			return EAttachmentRule::KeepRelative;
		}
	}
}
UMissionBase::UMissionBase()
{
	MissionState.bIsMissionComplete = false;
}
void UMissionBase::LoadMission(AMissionManager* MissionManager)
{
	M_MissionManager = MissionManager;
	MissionState.bIsMissionComplete = false;
	DebugMission("Loading mission " + GetName());
	LoadMissionGetRTSAsyncSpawner();
	if (LoadToStartDelay > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(M_LoadToStartTimerHandle, this, &UMissionBase::OnMissionStart,
		                                       LoadToStartDelay, false);
	}
	else
	{
		OnMissionStart();
	}
}
bool UMissionBase::GetCanCheckTrigger() const
{
	return not MissionState.bIsTriggered && GetHasValidTrigger();
}
void UMissionBase::OnMissionComplete()
{
	if (MissionState.bIsMissionComplete)
	{
		RTSFunctionLibrary::ReportError("Mission already completed: " + GetName());
		return;
	}
	// Mark the widget as free to be able to be used by another mission.
	MarkWidgetAsFree();
	RemoveAllTriggerAreas();
	StopPlayerResourceSafetyNetIfOwner();
	MissionState.bIsMissionComplete = true;
	// Stop any tick behaviour.
	MissionState.bTickOnMission = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
	}
	M_AbilityCooldownCommands = nullptr;
	Tracking_ClearState();
	EnemyInBuilding_ClearTracking();
	TeamWeaponSquadTracking_Clear();
	UnitGroupMarkers_Clear();
	DebugMission("Completed mission " + GetName());
	if (GetMissionManagerChecked())
	{
		const bool bPlaySound = not bIsTextOnlyMission and not bHideObjectivePlate;
		M_MissionManager->OnAnyMissionCompleted(this, bPlaySound);
	}
	if (not bStartNextMissionWhenAirDeliveredHQLands)
	{
		// Load the new mission that comes after this one is completed.
		ActivateNextMissionIfConfigured();
		BP_OnMissionComplete();
		return;
	}
	// The completion event starts the HQ delivery; the next mission waits until the HQ is on the ground.
	BP_OnMissionComplete();
	if (M_PendingAirDeliveredHQCount > 0)
	{
		bM_IsNextMissionWaitingForAirDeliveredHQ = true;
		return;
	}
	ActivateNextMissionIfConfigured();
}
void UMissionBase::ActivateNextMissionIfConfigured()
{
	if (not NextMission || not GetIsValidMissionManager())
	{
		return;
	}
	M_MissionManager->ActivateNewMission(NextMission);
}
void UMissionBase::OnMissionFailed()
{
	MissionState.bIsMissionComplete = true;
	StopPlayerResourceSafetyNetIfOwner();
	// End the intro now, so it does not hand the HUD back later over the defeat screen.
	CancelActiveLocationIntro();
	CancelActiveCameraTour();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
	}
	M_AbilityCooldownCommands = nullptr;
	Tracking_ClearState();
	EnemyInBuilding_ClearTracking();
	TeamWeaponSquadTracking_Clear();
	UnitGroupMarkers_Clear();
	DebugMission("Failed mission " + GetName());
	if (GetMissionManagerChecked())
	{
		M_MissionManager->OnAnyMissionFailed(this);
	}
	// Mark the widget as free to be able to be used by another mission.
	RemoveAllTriggerAreas();
	MarkWidgetAsFree();
	BP_OnMissionFailed();
}
void UMissionBase::OnOtherMissionEnded(const UMissionBase* EndedMission, const bool bCompleted)
{
	if (not IsValid(EndedMission))
	{
		return;
	}
	// Before the trigger fired the stage's graph has not started (no BP_OnMissionStart yet), so it has nothing to react.
	if (MissionState.bIsMissionComplete || not MissionState.bIsMissionStarted || not MissionState.bIsTriggered)
	{
		return;
	}
	const TSubclassOf<UMissionBase> EndedMissionClass = EndedMission->GetClass();
	OnOtherMissionEndedNative(EndedMissionClass, bCompleted);
	BP_OnOtherMissionEnded(EndedMissionClass, bCompleted);
}
bool UMissionBase::GetHasMissionClassCompleted(TSubclassOf<UMissionBase> MissionClass) const
{
	const AMissionManager* MissionManager = GetMissionManagerChecked();
	if (not IsValid(MissionManager))
	{
		return false;
	}
	return MissionManager->GetHasCompletedMissionClassExact(MissionClass);
}
bool UMissionBase::GetHasMissionClassFailed(TSubclassOf<UMissionBase> MissionClass) const
{
	const AMissionManager* MissionManager = GetMissionManagerChecked();
	if (not IsValid(MissionManager))
	{
		return false;
	}
	return MissionManager->GetHasFailedMissionClassExact(MissionClass);
}
void UMissionBase::StartNextMissionIgnoringTrigger()
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	if (not GetHasConfiguredNextMission())
	{
		return;
	}
	NextMission->bM_IgnoreTriggerOnMissionStart = true;
	GetMissionManagerChecked()->ActivateNewMission(NextMission);
}
void UMissionBase::TriggerMissionFromArray(const int32 TriggerableMissionIndex)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	if (not GetHasValidTriggerableMissionIndex(TriggerableMissionIndex))
	{
		return;
	}
	UMissionBase* MissionToTrigger = TriggerableMissions[TriggerableMissionIndex];
	MissionToTrigger->bM_IgnoreTriggerOnMissionStart = true;
	GetMissionManagerChecked()->ActivateNewMission(MissionToTrigger);
}

void UMissionBase::RemoveDontLoseCommanderMission(
	const ERemoveDontLoseCommanderPost PostRemovalAction,
	const TSubclassOf<UMissionBase> MissionClassToActivate)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->RemoveDontLoseCommanderMission(PostRemovalAction, MissionClassToActivate);
}

void UMissionBase::StartEnemyStrategicAIThinking()
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->StartEnemyStrategicAIThinkingFromMission();
}

void UMissionBase::OnEnemyUnitsDestroyedCallback(const int32 ID, const EEnemyUnitQueryType EnemyUnitQueryType)
{
	BP_OnCallBackEnemyActorsDestroyed(ID, EnemyUnitQueryType);
}

#include "MissionBase_HumanRoster.inl"

FName UMissionBase::AddCustomMiniMapIcon(const FName IconId,
	                                    const EMinimapIconType IconType,
	                                    const FVector WorldLocation,
	                                    const FRotator WorldRotation,
	                                    const FMinimapIconTextPayload TextPayload)
{
	AMissionManager* const MissionManager = GetMissionManagerChecked();
	if (MissionManager == nullptr)
	{
		return NAME_None;
	}

	return URTSBlueprintFunctionLibrary::BP_AddCustomMiniMapIcon(
		MissionManager,
		IconId,
		IconType,
		WorldLocation,
		WorldRotation,
		TextPayload);
}

FName UMissionBase::AddCustomMiniMapIconAttachedToActor(const FName IconId,
	                                                   const EMinimapIconType IconType,
	                                                   const FVector WorldLocation,
	                                                   AActor* AttachedActor,
	                                                   const FRotator StaticWorldRotation,
	                                                   const bool bUseStaticRotation,
	                                                   const FMinimapIconTextPayload TextPayload)
{
	AMissionManager* const MissionManager = GetMissionManagerChecked();
	if (MissionManager == nullptr)
	{
		return NAME_None;
	}

	return URTSBlueprintFunctionLibrary::BP_AddCustomMiniMapIconAttachedToActor(
		MissionManager,
		IconId,
		IconType,
		WorldLocation,
		AttachedActor,
		StaticWorldRotation,
		bUseStaticRotation,
		TextPayload);
}

void UMissionBase::ShowReinforcementsOnMiniMap(const FVector WorldLocation, const float DurationSeconds)
{
	const AMissionManager* const MissionManager = GetMissionManagerChecked();
	if (MissionManager == nullptr)
	{
		return;
	}
	const UWorld* const World = MissionManager->GetWorld();
	URTSCombatPingSubsystem* const CombatPingSubsystem = IsValid(World)
		                                                     ? World->GetSubsystem<URTSCombatPingSubsystem>()
		                                                     : nullptr;
	if (not IsValid(CombatPingSubsystem))
	{
		RTSFunctionLibrary::ReportError("No combat ping subsystem in ShowReinforcementsOnMiniMap.");
		return;
	}
	CombatPingSubsystem->AddReinforcementsPing(WorldLocation, DurationSeconds);
}

void UMissionBase::ShowRouteOnMiniMap(const TArray<FVector>& WorldPoints, const float DrawSeconds,
                                      const float HoldSeconds, const FLinearColor Color, const float Thickness)
{
	const AMissionManager* const MissionManager = GetMissionManagerChecked();
	if (MissionManager == nullptr)
	{
		return;
	}
	const UWorld* const World = MissionManager->GetWorld();
	URTSMiniMapRouteHighlightSubsystem* const RouteHighlightSubsystem = IsValid(World)
		? World->GetSubsystem<URTSMiniMapRouteHighlightSubsystem>()
		: nullptr;
	if (not IsValid(RouteHighlightSubsystem))
	{
		RTSFunctionLibrary::ReportError("No route highlight subsystem in ShowRouteOnMiniMap.");
		return;
	}
	RouteHighlightSubsystem->AddRouteHighlight(WorldPoints, DrawSeconds, HoldSeconds, Color, Thickness);
}

bool UMissionBase::RemoveCustomMiniMapIcon(const FName IconId)
{
	AMissionManager* const MissionManager = GetMissionManagerChecked();
	if (MissionManager == nullptr)
	{
		return false;
	}

	return URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(MissionManager, IconId);
}

bool UMissionBase::SwapCustomMiniMapIcon(const FName IconId, const EMinimapIconType NewIconType)
{
	AMissionManager* const MissionManager = GetMissionManagerChecked();
	if (MissionManager == nullptr)
	{
		return false;
	}

	return URTSBlueprintFunctionLibrary::BP_SwapCustomMiniMapIcon(MissionManager, IconId, NewIconType);
}

ATriggerArea* UMissionBase::CreateTriggerAreaSphere(const FVector& Location,
                                                    const FRotator& Rotation,
                                                    const FVector& Scale,
                                                    const ETriggerOverlapLogic TriggerOverlapLogic,
                                                    const float DelayBetweenCallbacks,
                                                    const int32 MaxCallbacks,
                                                    const int32 TriggerId)
{
	if (not GetIsValidMissionManager())
	{
		return nullptr;
	}

	return GetMissionManagerChecked()->CreateMissionTriggerAreaSphere(
		this,
		Location,
		Rotation,
		Scale,
		TriggerOverlapLogic,
		DelayBetweenCallbacks,
		MaxCallbacks,
		TriggerId
	);
}

ATriggerArea* UMissionBase::CreateTriggerAreaRectangle(const FVector& Location,
                                                       const FRotator& Rotation,
                                                       const FVector& Scale,
                                                       const ETriggerOverlapLogic TriggerOverlapLogic,
                                                       const float DelayBetweenCallbacks,
                                                       const int32 MaxCallbacks,
                                                       const int32 TriggerId)
{
	if (not GetIsValidMissionManager())
	{
		return nullptr;
	}

	return GetMissionManagerChecked()->CreateMissionTriggerAreaRectangle(
		this,
		Location,
		Rotation,
		Scale,
		TriggerOverlapLogic,
		DelayBetweenCallbacks,
		MaxCallbacks,
		TriggerId
	);
}

void UMissionBase::RemoveTriggerAreasById(const int32 TriggerId)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->RemoveMissionTriggerAreasById(this, TriggerId);
}

void UMissionBase::RemoveAllTriggerAreas()
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->RemoveAllMissionTriggerAreasForMission(this);
}

void UMissionBase::OnTriggerAreaCallback(AActor* OverlappingActor, const int32 TriggerID, ATriggerArea* TriggerVolume)
{
	BP_OnTriggerAreaCallback(OverlappingActor, TriggerID, TriggerVolume);
}

void UMissionBase::TickMission(float DeltaTime)
{
	// Default does nothing.
	// Derived missions can implement per-frame updates if necessary.
}

UW_MissionTimer* UMissionBase::SpawnMissionTimerWidget(TSubclassOf<UW_MissionTimer> MissionTimerWidgetClass,
                                                       const FText& TimerText,
                                                       float TimerInSeconds,
                                                       const FMissionTimerLifetimeSettings& LifetimeSettings)
{
	AMissionManager* MissionManager = GetMissionManagerChecked();
	if (not MissionManager)
	{
		return nullptr;
	}

	return MissionManager->CreateAndInitMissionTimerWidget(
		MissionTimerWidgetClass,
		TimerText,
		TimerInSeconds,
		LifetimeSettings);
}

int32 UMissionBase::ScheduleRepeatedCallback(
	const FMissionScheduledCallback& Callback,
	const int32 TotalCalls,
	const int32 IntervalSeconds,
	const int32 InitialDelaySeconds,
	const bool bFireBeforeFirstInterval,
	const bool bRepeatForever
)
{
	if (not GetIsValidMissionManager())
	{
		RTSFunctionLibrary::ReportError("Mission tried to schedule callback while mission manager is invalid.");
		return INDEX_NONE;
	}

	const TArray<AActor*> RequiredActors = {};
	const int32 TaskID = GetMissionManagerChecked()->ScheduleMissionCallback(
		Callback,
		TotalCalls,
		IntervalSeconds,
		InitialDelaySeconds,
		this,
		RequiredActors,
		bFireBeforeFirstInterval,
		bRepeatForever
	);

	RegisterScheduledTaskID(TaskID);
	return TaskID;
}

int32 UMissionBase::ScheduleRepeatedCallbackWithRequirement(const FMissionScheduledCallback& Callback,
                                                            const int32 TotalCalls, const int32 IntervalSeconds,
                                                            const int32 InitialDelaySeconds,
                                                            const TArray<AActor*>& RequiredActors,
                                                            const bool bFireBeforeFirstInterval,
                                                            const bool bRepeatForever)
{
	if (not GetIsValidMissionManager())
	{
		RTSFunctionLibrary::ReportError("Mission tried to schedule callback while mission manager is invalid.");
		return INDEX_NONE;
	}

	const int32 TaskID = GetMissionManagerChecked()->ScheduleMissionCallback(
		Callback,
		TotalCalls,
		IntervalSeconds,
		InitialDelaySeconds,
		this,
		RequiredActors,
		bFireBeforeFirstInterval,
		bRepeatForever
	);

	RegisterScheduledTaskID(TaskID);
	return TaskID;
}

int32 UMissionBase::ScheduleSingleCallback(
	const FMissionScheduledCallback& Callback,
	const int32 DelaySeconds
)
{
	if (not GetIsValidMissionManager())
	{
		RTSFunctionLibrary::ReportError("Mission tried to schedule single callback while mission manager is invalid.");
		return INDEX_NONE;
	}
	const TArray<AActor*> RequiredActors = {};

	static const FName CraterDone(TEXT("OnCraterLineDone"));
	const bool bOfferSkip = Callback.GetFunctionName() == CraterDone && Callback.GetUObject() == this
		&& M_BriefingTaskID == INDEX_NONE && IsBerlinArrival();
	FMissionScheduledCallback ScheduledCallback = Callback;
	if (bOfferSkip)
	{
		ScheduledCallback.BindDynamic(this, &UMissionBase::FinishBriefing);
	}
	const int32 TaskID = GetMissionManagerChecked()->ScheduleSingleMissionCallback(
		ScheduledCallback,
		DelaySeconds,
		this,
		RequiredActors
	);
	RegisterScheduledTaskID(TaskID);
	if (bOfferSkip && TaskID != INDEX_NONE)
	{
		M_AfterBriefing = Callback;
		M_BriefingTaskID = TaskID;
		ShowBriefingPrompt();
	}
	return TaskID;
}

int32 UMissionBase::ScheduleSingleCallbackWithRequirement(const FMissionScheduledCallback& Callback,
                                                          const int32 DelaySeconds,
                                                          const TArray<AActor*>& RequiredActors)
{
	if (not GetIsValidMissionManager())
	{
		RTSFunctionLibrary::ReportError("Mission tried to schedule single callback while mission manager is invalid.");
		return INDEX_NONE;
	}

	const int32 TaskID = GetMissionManagerChecked()->ScheduleSingleMissionCallback(
		Callback,
		DelaySeconds,
		this,
		RequiredActors
	);
	RegisterScheduledTaskID(TaskID);
	return TaskID;
}

void UMissionBase::CancelScheduledCallback(const int32 TaskID)
{
	if (TaskID == M_BriefingTaskID)
	{
		ClearBriefingPrompt();
	}
	if (not GetIsValidMissionManager())
	{
		RTSFunctionLibrary::ReportError("Mission tried to cancel callback while mission manager is invalid.");
		return;
	}

	PruneInactiveScheduledTaskIDs();
	if (not GetMissionManagerChecked()->GetIsMissionCallbackActive(TaskID))
	{
		RemoveTrackedTaskID(TaskID);
		return;
	}

	GetMissionManagerChecked()->CancelMissionCallback(TaskID);
	RemoveTrackedTaskID(TaskID);
}

void UMissionBase::CancelAllScheduledCallbacks()
{
	ClearBriefingPrompt();
	if (not GetIsValidMissionManager())
	{
		return;
	}

	PruneInactiveScheduledTaskIDs();
	GetMissionManagerChecked()->CancelAllCallbacksForObject(this);
	M_ScheduledTaskIds.Empty();
}

bool UMissionBase::GetIsScheduledTaskActive(const int32 TaskID) const
{
	if (not GetIsValidMissionManager())
	{
		return false;
	}

	return GetMissionManagerChecked()->GetIsMissionCallbackActive(TaskID);
}

void UMissionBase::OnCleanUpMission()
{
	ClearBriefingPrompt();
	if (M_ActiveCinematicTakeOverSession != nullptr)
	{
		M_ActiveCinematicTakeOverSession->RequestCancel();
	}
	CancelActiveLocationIntro();
	CancelActiveCameraTour();

	Tracking_ClearState();
	EnemyInBuilding_ClearTracking();
	TeamWeaponSquadTracking_Clear();
	UnitGroupMarkers_Clear();
	M_AbilityCooldownCommands = nullptr;
	if (GetIsValidMissionManager())
	{
		CancelAllScheduledCallbacks();
		RemoveAllTriggerAreas();
	}
	else
	{
		M_ScheduledTaskIds.Empty();
	}

	if (not GetWorld())
	{
		return;
	}
	MarkWidgetAsFree();
	GetWorld()->GetTimerManager().ClearTimer(M_LoadToStartTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(M_TextOnlyDurationHandle);
	GetWorld()->GetTimerManager().ClearTimer(M_TrackingValidityTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
	AirDelivery_ClearHQExitPoll();
	CleanUp_TimerHandles(GetWorld());
	BP_OnMissionCleanUp();
}

void UMissionBase::BeginDestroy()
{
	if (M_ActiveCinematicTakeOverSession != nullptr)
	{
		M_ActiveCinematicTakeOverSession->RequestCancel();
	}
	CancelActiveLocationIntro();
	CancelActiveCameraTour();

	Tracking_ClearState();
	EnemyInBuilding_ClearTracking();
	TeamWeaponSquadTracking_Clear();
	UObject::BeginDestroy();
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_TextOnlyDurationHandle);
		GetWorld()->GetTimerManager().ClearTimer(M_LoadToStartTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(M_TrackingValidityTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(M_HQLeavingGliderPollHandle);
	}
}

AMissionManager* UMissionBase::GetMissionManagerChecked() const
{
	if (not GetIsValidMissionManager())
	{
		return nullptr;
	}

	return M_MissionManager.Get();
}

bool UMissionBase::GetIsMissionComplete() const
{
	return MissionState.bIsMissionComplete;
}

TArray<FTrainingOption> UMissionBase::GetTrainingOptionsDifficultyAdjusted(TArray<FTrainingOption> EasyOptions,
                                                                           TArray<FTrainingOption> NormalOptions,
                                                                           TArray<FTrainingOption> HardOptions,
                                                                           TArray<FTrainingOption> BrutalOptions,
                                                                           TArray<FTrainingOption> IronmanOptions) const
{
	if (not GetGameDifficulty().bIsInitialized)
	{
		RTSFunctionLibrary::ReportError(
			"Mission attempted to get training options but game difficulty is not initialized!"
			"\n Mission : " + GetName());
	}
	if (GetIsGameDifficultyIronMan())
	{
		return IronmanOptions;
	}
	if (GetIsGameDifficultyBrutalOrHigher())
	{
		return BrutalOptions;
	}
	if (GetIsGameDifficultyHardOrHigher())
	{
		return HardOptions;
	}
	if (GetIsGameDifficultyNormalOrHigher())
	{
		return NormalOptions;
	}
	return EasyOptions;
}

ERTSFaction UMissionBase::GetPlayerFaction() const
{
	if (not GetIsValidMissionManager())
	{
		return ERTSFaction::GerStrikeDivision;
	}
	return M_MissionManager->GetPlayerFaction();
}

bool UMissionBase::CreateSingleAttackMoveDifficultyConditional(ERTSGameDifficulty MinimalDifficulty,
                                                               TArray<FVector> SpawnLocations,
                                                               TArray<FTrainingOption> TrainingOptions,
                                                               TArray<FVector> WayPoints,
                                                               FRotator FinalRotation,
                                                               const int32 MaxFormationWidth, float TimeTillWave,
                                                               const float FormationOffsetMultiplier,
                                                               const float HelpOffsetRadiusMltMax,
                                                               const float HelpOffsetRadiusMltMin,
                                                               const float MaxAttackTimeBeforeAdvancingToNextWayPoint,
                                                               const int32 MaxTriesFindNavPointForHelpOffset,
                                                               const float ProjectionScale)
{
	AEnemyController* EnemyController = GetEnemyControllerChecked();
	if (not EnemyController)
	{
		return false;
	}
	if (not GetIsDifficultyAtLeast(MinimalDifficulty))
	{
		return false;
	}
	if (TrainingOptions.IsEmpty() || SpawnLocations.IsEmpty() || WayPoints.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"Mission attempted to create single attack move wave but one of the required arrays is empty!"
			"\n Mission : " + GetName());
		return false;
	}

	TArray<FAttackWaveElement> WaveElements;
	for (const FVector& EachSpawnLocation : SpawnLocations)
	{
		FAttackWaveElement NewWaveElement;
		NewWaveElement.SpawnLocation = EachSpawnLocation;
		NewWaveElement.UnitOptions = TrainingOptions;
		WaveElements.Add(NewWaveElement);
	}
	ConfigureSingleWaveEntry(WaveElements, WayPoints);
	EnemyController->CreateSingleAttackMoveWave(
		EEnemyWaveType::Wave_NoOwningBuilding,
		WaveElements,
		WayPoints,
		FinalRotation,
		MaxFormationWidth,
		TimeTillWave,
		nullptr,
		FormationOffsetMultiplier,
		HelpOffsetRadiusMltMax,
		HelpOffsetRadiusMltMin,
		MaxAttackTimeBeforeAdvancingToNextWayPoint,
		MaxTriesFindNavPointForHelpOffset,
		ProjectionScale);
	return true;
}

bool UMissionBase::CreateSingleRandomPatrolWithAttackMoveDifficultyConditional(
	ERTSGameDifficulty MinimalDifficulty,
	TArray<FVector> SpawnLocations,
	TArray<FTrainingOption> TrainingOptions,
	TArray<FVector> PatrolPoints,
	const int32 OverrideFirstPatrolPointIndex,
	const int32 AmountIterationsAtPatrolPoint,
	const float GuardTimePerPatrolPointIteration,
	const float GuardSphereRadius,
	const int32 MaxFormationWidth,
	float TimeTillPatrol,
	const float FormationOffsetMultiplier,
	const float HelpOffsetRadiusMltMax,
	const float HelpOffsetRadiusMltMin,
	const float MaxAttackTimeBeforeAdvancingToNextWayPoint,
	const int32 MaxTriesFindNavPointForHelpOffset,
	const float ProjectionScale)
{
	AEnemyController* EnemyController = GetEnemyControllerChecked();
	if (not EnemyController)
	{
		return false;
	}
	if (not GetIsDifficultyAtLeast(MinimalDifficulty))
	{
		return false;
	}
	if (TrainingOptions.IsEmpty() || SpawnLocations.IsEmpty() || PatrolPoints.Num() < 2)
	{
		RTSFunctionLibrary::ReportError(
			"Mission attempted to create random patrol with attack move but one of the required arrays is invalid!"
			"\n Mission : " + GetName());
		return false;
	}

	EnemyController->CreateSingleRandomPatrolWithAttackMoveWave(
		SpawnLocations,
		TrainingOptions,
		PatrolPoints,
		OverrideFirstPatrolPointIndex,
		AmountIterationsAtPatrolPoint,
		GuardTimePerPatrolPointIteration,
		GuardSphereRadius,
		MaxFormationWidth,
		TimeTillPatrol,
		FormationOffsetMultiplier,
		HelpOffsetRadiusMltMax,
		HelpOffsetRadiusMltMin,
		MaxAttackTimeBeforeAdvancingToNextWayPoint,
		MaxTriesFindNavPointForHelpOffset,
		ProjectionScale);
	return true;
}


FRTSGameDifficulty UMissionBase::GetGameDifficulty() const
{
	if (not GetIsValidMissionManager())
	{
		return FRTSGameDifficulty();
	}
	return M_MissionManager->GetCurrentGameDifficulty();
}

int32 UMissionBase::GetGameDifficultyPercentage() const
{
	if (not GetIsValidMissionManager())
	{
		return 100;
	}
	return M_MissionManager->GetCurrentGameDifficulty().DifficultyPercentage;
}

int32 UMissionBase::GetGameDifficultyPercentageDividedBy(const int32 Divisor) const
{
	if (not GetIsValidMissionManager())
	{
		return FMath::Max(1, 100 / Divisor);
	}
	return FMath::Max(1, M_MissionManager->GetCurrentGameDifficulty().DifficultyPercentage / Divisor);
}

bool UMissionBase::GetIsGameDifficultyNormalOrHigher() const
{
	return GetGameDifficulty().IsNormalOrHigher();
}

bool UMissionBase::GetIsGameDifficultyHardOrHigher() const
{
	return GetGameDifficulty().IsHardOrHigher();
}

bool UMissionBase::GetIsGameDifficultyBrutalOrHigher() const
{
	return GetGameDifficulty().IsBrutalOrHigher();
}

bool UMissionBase::GetIsGameDifficultyIronMan() const
{
	return GetGameDifficulty().IsIronman();
}

bool UMissionBase::GetIsDifficultyAtLeast(const ERTSGameDifficulty DifficultyLevel) const
{
	if (not GetGameDifficulty().bIsInitialized)
	{
		RTSFunctionLibrary::ReportError("Mission attempted to get game difficulty but it is not initialized!"
			"\n Mission : " + GetName());
		return false;
	}
	return GetGameDifficulty().DifficultyLevel >= DifficultyLevel;
}

void UMissionBase::CallbackOnEnemyUnitsDestroyed(
	const EEnemyUnitQueryType EnemyUnitQueryType,
	const int32 ID)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->CallBackOnMissionWhenEnemyUnitsDestroyed(
		EnemyUnitQueryType,
		this,
		ID);
}


AEnemyController* UMissionBase::GetEnemyControllerChecked() const
{
	if (AEnemyController* EnemyController = FRTS_Statics::GetEnemyController(M_MissionManager.Get()))
	{
		return EnemyController;
	}
	RTSFunctionLibrary::ReportError("Mission attempted to get enemy controller but it is not valid!"
		"\n Mission : " + GetName());
	return nullptr;
}

UW_Mission* UMissionBase::GetMissionWidgetChecked() const
{
	if (not GetIsValidMissionWidget())
	{
		RTSFunctionLibrary::ReportError("Blueprint mission instance attempted to get mission widget but is invalid!"
		);
		return nullptr;
	}
	return M_MissionWidget.Get();
}

void UMissionBase::PlaySound2D(USoundBase* SoundToPlay) const
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	M_MissionManager->PlaySound2DForMission(SoundToPlay);
}

void UMissionBase::PlayPortrait(const ERTSPortraitTypes PortraitType, USoundBase* VoiceLine) const
{
	const auto PlayerPortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (not PlayerPortraitManager)
	{
		RTSFunctionLibrary::ReportError("Mission attempted to play portrait but player portrait manager is not valid!"
			"\n Mission : " + GetName());
		return;
	}
	PlayerPortraitManager->PlayPortrait(PortraitType, VoiceLine);
}

void UMissionBase::StartCommandVehicleWarningSystem(
	const float HealthPercentageTrigger,
	const float TimeBetweenTriggers,
	const FMissionCommandVehicleWarningPortraitSettings& PortraitSettings,
	UNiagaraSystem* OneShotVFX,
	const FVector CommanderOffset,
	const FVector VFXScale,
	USoundBase* OneShotSound,
	USoundAttenuation* SoundAttenuation,
	USoundConcurrency* SoundConcurrency)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->StartCommandVehicleWarningSystem(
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

void UMissionBase::StopCommandVehicleWarningSystem()
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->StopCommandVehicleWarningSystem();
}

void UMissionBase::PlayPlayerAnnouncerLine(const EAnnouncerVoiceLineType AnnouncerLineType) const
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	if (bMatch)
	{
		UWorld* const World = M_MissionManager->GetWorld();
		if (not World || FRTSNetRole::GetIsConnectedClient(World))
		{
			return;
		}
		const int32 Viewer = FRTSPlayerStates::GetLocalPlayer(World);
		const FRTSPlayerRoles Remote = RTSPlayerOneUI::RemoteAnnouncerRecipients(FRTSPlayers::CaptureRoles(), Viewer);
		RTSPlayerOneUI::ForEachHuman(Remote, [World, AnnouncerLineType](const uint8 Player)
		{
			FRTSNetEventNotes::NotePlayerNotice(World, Player, ERTSNetNoticeKind::Announcer,
				static_cast<uint8>(AnnouncerLineType), nullptr);
		});
	}
	const auto PlayerAudioController = FRTS_Statics::GetPlayerAudioController(M_MissionManager.Get());
	if (not PlayerAudioController)
	{
		return;
	}
	// Preserve the original local playback guard for unmarked network worlds.
	if (FRTSPlayerStates::NetworkWorlds && not bMatch && FRTSNetRole::GetIsNetworkedMatch(PlayerAudioController->GetWorld())
		&& not FRTSPlayerStates::IsLocalPlayer(PlayerAudioController, RTSPlayers::HumanPlayer))
	{
		return;
	}
	PlayerAudioController->PlayAnnouncerVoiceLine(AnnouncerLineType, true, true);
}

bool UMissionBase::ShowVehicleInfoTakeover(ATankMaster* Vehicle, const FName LibraryEntry)
{
	UInfoTakeoverSubsystem* const InfoTakeovers = GetInfoTakeoverSubsystem();
	return InfoTakeovers != nullptr && InfoTakeovers->QueueVehicleTakeoverFromLibrary(Vehicle, LibraryEntry);
}

bool UMissionBase::ShowCustomVehicleInfoTakeover(ATankMaster* Vehicle, const FVehicleInfoTakeoverEntry& Info)
{
	UInfoTakeoverSubsystem* const InfoTakeovers = GetInfoTakeoverSubsystem();
	return InfoTakeovers != nullptr && InfoTakeovers->QueueVehicleTakeover(Vehicle, Info);
}

TArray<FName> UMissionBase::GetVehicleInfoTakeoverNames()
{
	return UInfoTakeoverSubsystem::GetVehicleLibraryEntryNames();
}

bool UMissionBase::ShowSquadInfoTakeover(AActor* Squad, const FName LibraryEntry)
{
	UInfoTakeoverSubsystem* const InfoTakeovers = GetInfoTakeoverSubsystem();
	return InfoTakeovers != nullptr && InfoTakeovers->QueueSquadTakeoverFromLibrary(Squad, LibraryEntry);
}

bool UMissionBase::ShowCustomSquadInfoTakeover(AActor* Squad, const FSquadInfoTakeoverEntry& Info)
{
	UInfoTakeoverSubsystem* const InfoTakeovers = GetInfoTakeoverSubsystem();
	return InfoTakeovers != nullptr && InfoTakeovers->QueueSquadTakeover(Squad, Info);
}

TArray<FName> UMissionBase::GetSquadInfoTakeoverNames()
{
	return UInfoTakeoverSubsystem::GetSquadLibraryEntryNames();
}

UInfoTakeoverSubsystem* UMissionBase::GetInfoTakeoverSubsystem() const
{
	if (not GetIsValidMissionManager())
	{
		return nullptr;
	}
	UWorld* const World = M_MissionManager->GetWorld();
	return World != nullptr ? World->GetSubsystem<UInfoTakeoverSubsystem>() : nullptr;
}

bool UMissionBase::OnCinematicTakeOverFromMission(const bool bCinematicStarted) const
{
	// A showing location intro would hand the screen back in the middle of the cinematic, so it gives way; a waiting
	// one shows after the cinematic. The session clears M_ActiveLocationIntroSession through
	// OnLocationIntroSessionEnded.
	if (bCinematicStarted && M_ActiveLocationIntroSession != nullptr
		&& M_ActiveLocationIntroSession->GetIsHoldingScreen())
	{
		M_ActiveLocationIntroSession->RequestCancel();
	}
	if (not GetIsValidMissionManager())
	{
		RTSFunctionLibrary::ReportError("Mission cinematic take over failed!");
		return false;
	}

	ACPPController* PlayerController = FRTS_Statics::GetRTSController(M_MissionManager.Get());
	if (not IsValid(PlayerController))
	{
		RTSFunctionLibrary::ReportError("Mission cinematic take over failed! Player controller is not valid!");
		return false;
	}

	if (bCinematicStarted)
	{
		if (UPlayerPortraitManager* PlayerPortraitManager = FRTS_Statics::GetPlayerPortraitManager(this))
		{
			PlayerPortraitManager->StopCurrentPortraitPlayback();
		}

		if (not ApplyCinematicAudioVolumesFromMissionSettings())
		{
			RTSFunctionLibrary::ReportError(
				"Mission cinematic take over failed! Could not apply cinematic audio settings.");
			return false;
		}
	}
	else if (not RestoreCinematicAudioVolumes())
	{
		RTSFunctionLibrary::ReportError(
			"Mission cinematic take over failed! Could not restore cinematic audio settings.");
		return false;
	}
	// Weird bug; when hiding and showing this cause the mission manager to be layed over the main menu?
	M_MissionManager->SetMissionWidgetManagerVisibility(not bCinematicStarted);


	const bool bCinematicTakeOverSucceeded = PlayerController->OnCinematicTakeOver(bCinematicStarted);
	if (not bCinematicTakeOverSucceeded)
	{
		return false;
	}

	return true;
}

UMissionCinematicTakeOverSession* UMissionBase::OnCinematicTakeOverWithSkipping(
	UMovieSceneSequencePlayer* SequencePlayer,
	const bool bAllowOptionalSkipping,
	bool& bStartedSuccessfully)
{
	bStartedSuccessfully = false;

	if (M_ActiveCinematicTakeOverSession != nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("Mission already has an active cinematic takeover session."));
		return nullptr;
	}

	UMissionCinematicTakeOverSession* const CinematicSession = NewObject<UMissionCinematicTakeOverSession>(this);
	if (CinematicSession == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("Failed to allocate a mission cinematic takeover session."));
		return nullptr;
	}

	if (not CinematicSession->StartSession(this, SequencePlayer, bAllowOptionalSkipping))
	{
		return nullptr;
	}

	M_ActiveCinematicTakeOverSession = CinematicSession;
	bStartedSuccessfully = true;
	return CinematicSession;
}

void UMissionBase::ClearActiveCinematicTakeOverSession(const UMissionCinematicTakeOverSession* CinematicSession)
{
	if (M_ActiveCinematicTakeOverSession == nullptr)
	{
		return;
	}

	if (M_ActiveCinematicTakeOverSession != CinematicSession)
	{
		return;
	}

	M_ActiveCinematicTakeOverSession = nullptr;
}

bool UMissionBase::ApplyCinematicAudioVolumesFromMissionSettings() const
{
	const bool bShouldOverrideVoicelines = M_CinematicTakeOverVoicelinesVolume >= 0.0f;
	const bool bShouldOverrideVfx = M_CinematicTakeOverVfxVolume >= 0.0f;
	if (not bShouldOverrideVoicelines && not bShouldOverrideVfx)
	{
		M_CinematicAudioRuntimeState.bM_AudioOverridesAreApplied = false;
		M_CinematicAudioRuntimeState.bM_AudioVolumesAreCached = false;
		M_CinematicAudioRuntimeState.bM_OverrodeVoicelinesVolume = false;
		M_CinematicAudioRuntimeState.bM_OverrodeVfxVolume = false;
		return true;
	}

	const URTSGameUserSettings* const GameUserSettings = URTSGameUserSettings::Get();
	if (GameUserSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not cache audio settings because URTSGameUserSettings was invalid."));
		return false;
	}

	if (not M_CinematicAudioRuntimeState.bM_AudioVolumesAreCached)
	{
		M_CinematicAudioRuntimeState.M_CachedVoicelinesVolume = GameUserSettings->GetVoicelinesVolume();
		M_CinematicAudioRuntimeState.M_CachedVfxVolume = GameUserSettings->GetSfxAndWeaponsVolume();
		M_CinematicAudioRuntimeState.bM_AudioVolumesAreCached = true;
	}

	M_CinematicAudioRuntimeState.bM_OverrodeVoicelinesVolume = false;
	M_CinematicAudioRuntimeState.bM_OverrodeVfxVolume = false;

	if (bShouldOverrideVoicelines && not ApplyAudioVolumeOverride(ERTSAudioType::Voicelines,
	                                                              M_CinematicTakeOverVoicelinesVolume))
	{
		return false;
	}
	M_CinematicAudioRuntimeState.bM_OverrodeVoicelinesVolume = bShouldOverrideVoicelines;

	if (bShouldOverrideVfx && not ApplyAudioVolumeOverride(ERTSAudioType::SFXAndWeapons, M_CinematicTakeOverVfxVolume))
	{
		return false;
	}
	M_CinematicAudioRuntimeState.bM_OverrodeVfxVolume = bShouldOverrideVfx;

	M_CinematicAudioRuntimeState.bM_AudioOverridesAreApplied = true;
	return true;
}

bool UMissionBase::RestoreCinematicAudioVolumes() const
{
	if (not M_CinematicAudioRuntimeState.bM_AudioOverridesAreApplied)
	{
		return true;
	}

	if (not M_CinematicAudioRuntimeState.bM_AudioVolumesAreCached)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission cinematic audio override restore failed because no cached values were available."));
		return false;
	}

	if (M_CinematicAudioRuntimeState.bM_OverrodeVoicelinesVolume
		&& not ApplyAudioVolumeOverride(ERTSAudioType::Voicelines,
		                                M_CinematicAudioRuntimeState.M_CachedVoicelinesVolume))
	{
		return false;
	}

	if (M_CinematicAudioRuntimeState.bM_OverrodeVfxVolume
		&& not ApplyAudioVolumeOverride(ERTSAudioType::SFXAndWeapons, M_CinematicAudioRuntimeState.M_CachedVfxVolume))
	{
		return false;
	}

	M_CinematicAudioRuntimeState.bM_AudioOverridesAreApplied = false;
	M_CinematicAudioRuntimeState.bM_AudioVolumesAreCached = false;
	M_CinematicAudioRuntimeState.bM_OverrodeVoicelinesVolume = false;
	M_CinematicAudioRuntimeState.bM_OverrodeVfxVolume = false;
	return true;
}

bool UMissionBase::ApplyAudioVolumeOverride(const ERTSAudioType AudioType, const float VolumeToApply) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not apply audio volume override because World is invalid."));
		return false;
	}

	const URTSAudioDeveloperSettings* const AudioSettings = GetDefault<URTSAudioDeveloperSettings>();
	if (AudioSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not apply audio volume override because URTSAudioDeveloperSettings was invalid."));
		return false;
	}

	if (AudioSettings->UserSettingsSoundMix.IsNull())
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not apply audio volume override because UserSettingsSoundMix was not configured."));
		return false;
	}

	const TSoftObjectPtr<USoundClass>* const FoundSoundClass = AudioSettings->SoundClassesByType.Find(AudioType);
	if (FoundSoundClass == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not apply audio volume override because the sound class mapping is missing."));
		return false;
	}

	if (FoundSoundClass->IsNull())
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not apply audio volume override because the mapped sound class was null."));
		return false;
	}

	USoundMix* const SettingsSoundMix = AudioSettings->UserSettingsSoundMix.LoadSynchronous();
	if (SettingsSoundMix == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not apply audio volume override because the settings sound mix failed to load."));
		return false;
	}

	USoundClass* const SoundClassToOverride = FoundSoundClass->LoadSynchronous();
	if (SoundClassToOverride == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Mission could not apply audio volume override because the sound class failed to load."));
		return false;
	}

	const float DefaultPitch = 1.0f;
	const float DefaultFadeInTime = 0.0f;
	const bool bApplyToChildren = true;

	UGameplayStatics::SetSoundMixClassOverride(
		World,
		SettingsSoundMix,
		SoundClassToOverride,
		VolumeToApply,
		DefaultPitch,
		DefaultFadeInTime,
		bApplyToChildren
	);
	UGameplayStatics::PushSoundMixModifier(World, SettingsSoundMix);

	return true;
}

void UMissionBase::AddArchiveItem(const ERTSArchiveItem ItemType, const FTrainingOption OptionalUnit,
                                  const int32 SortingPriority, const float NotificationTime) const
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	UMainGameUI* MainGameUI = FRTS_Statics::GetMainGameUI(M_MissionManager.Get());
	if (not MainGameUI)
	{
		RTSFunctionLibrary::ReportError("Mission failed to add acrhive item as main menu reference is null!");
		return;
	}
	MainGameUI->AddNewArchiveItem(ItemType, OptionalUnit, SortingPriority, NotificationTime);
}

void UMissionBase::AddCustomArchiveItem(const FArchiveCustomContent& Content, const int32 SortingPriority,
                                        const float NotificationTime) const
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	UMainGameUI* MainGameUI = FRTS_Statics::GetMainGameUI(M_MissionManager.Get());
	if (not MainGameUI)
	{
		RTSFunctionLibrary::ReportError("Mission failed to add a custom archive item as the main game UI is null."
			"\nAt UMissionBase::AddCustomArchiveItem()");
		return;
	}
	MainGameUI->AddNewCustomArchiveItem(Content, SortingPriority, NotificationTime);
}

AActor* UMissionBase::FindActorInRange(
	const FVector Location,
	const float Range,
	const TSubclassOf<AActor> ActorClass,
	const bool bFindClosest, const bool bFindPlayerUnits)
{
	// 1) Validate pointers
	if (not GetIsValidMissionManager())
	{
		return nullptr;
	}
	UWorld* World = M_MissionManager->GetWorld();
	if (not World)
	{
		return nullptr;
	}

	// 2) Build a sphere
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Range);

	// 3) Set up query params: ignore the MissionManager’s owner, no complex collision
	FCollisionQueryParams QueryParams(TEXT("FindActorInRange"), false);
	if (const AActor* Owner = M_MissionManager->GetOwner())
	{
		QueryParams.AddIgnoredActor(Owner);
	}
	QueryParams.bTraceComplex = false;
	const ECollisionChannel TraceChannel = bFindPlayerUnits ? COLLISION_OBJ_PLAYER : COLLISION_OBJ_ENEMY;

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(TraceChannel);
	if (FRTSPlayers::HasMatchRoles())
	{
		ObjectParams.AddObjectTypesToQuery(bFindPlayerUnits ? COLLISION_OBJ_ENEMY : COLLISION_OBJ_PLAYER);
	}

	// 5) Perform the overlap
	TArray<FOverlapResult> Hits;
	bool bGotHits = World->OverlapMultiByObjectType(
		Hits,
		Location,
		FQuat::Identity,
		ObjectParams,
		Sphere,
		QueryParams
	);

	if (not bGotHits || Hits.Num() == 0)
	{
		return nullptr;
	}

	AActor* BestActor = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();

	for (const FOverlapResult& R : Hits)
	{
		AActor* HitActor = R.GetActor();
		if (not IsValid(HitActor))
		{
			continue;
		}

		if (FRTSPlayers::HasMatchRoles() && not EnemyMissionPlayers::MatchesSide(
			FRTSPlayers::GetOwningPlayerOfActor(HitActor), bFindPlayerUnits, FRTSPlayers::CaptureRoles()))
		{
			continue;
		}

		if (ActorClass && not HitActor->IsA(ActorClass))
		{
			continue;
		}

		if (bFindClosest)
		{
			float DistSq = FVector::DistSquared(Location, HitActor->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				BestActor = HitActor;
			}
		}
		else
		{
			// early exit on first valid hit
			return HitActor;
		}
	}

	return BestActor;
}

void UMissionBase::RegisterCallbackOnDestructibleCollapse(ADestructableEnvActor* ActorToTrackWhenCollapse)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not IsValid(ActorToTrackWhenCollapse))
	{
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto MissionCallBack = [WeakThis, ActorToTrackWhenCollapse]()-> void
	{
		if (WeakThis.IsValid())
		{
			WeakThis.Get()->BP_OnCallBackDestructibleCollapse(ActorToTrackWhenCollapse);
		}
	};
	ActorToTrackWhenCollapse->OnDestructibleCollapse.AddLambda(MissionCallBack);
}

void UMissionBase::TrackingFunction(const EMissionTrackingType TrackingType,
                                    const TArray<AActor*>& ActorsToTrack,
                                    const float ValidityCheckInterval,
                                    const FString& Prefix,
                                    const FString& Partitive,
                                    const FString& Postfix,
                                    const ERTSRichText RichCountType)
{
	Tracking_Start(
		TrackingType,
		ActorsToTrack,
		ValidityCheckInterval,
		Prefix,
		Partitive,
		Postfix,
		RichCountType,
		false,
		0.0f,
		FLinearColor::White);
}

void UMissionBase::TrackActorsWithMiniMapProgress(const EMissionTrackingType TrackingType,
	                                              const TArray<AActor*>& ActorsToTrack,
	                                              const float ValidityCheckInterval,
	                                              const FString& Prefix,
	                                              const FString& Partitive,
	                                              const FString& Postfix,
	                                              const ERTSRichText RichCountType,
	                                              const float MiniMapTextSizePixels,
	                                              const FLinearColor MiniMapTextColor)
{
	Tracking_Start(
		TrackingType,
		ActorsToTrack,
		ValidityCheckInterval,
		Prefix,
		Partitive,
		Postfix,
		RichCountType,
		true,
		MiniMapTextSizePixels,
		MiniMapTextColor);
}

void UMissionBase::Tracking_Start(const EMissionTrackingType TrackingType,
	                              const TArray<AActor*>& ActorsToTrack,
	                              const float ValidityCheckInterval,
	                              const FString& Prefix,
	                              const FString& Partitive,
	                              const FString& Postfix,
	                              const ERTSRichText RichCountType,
	                              const bool bAddMiniMapProgressText,
	                              const float MiniMapTextSizePixels,
	                              const FLinearColor& MiniMapTextColor)
{
	Tracking_ClearState();
	const uint32 TrackingSessionGeneration = M_TrackingSessionGeneration;

	if (TrackingType == EMissionTrackingType::NoTracking)
	{
		return;
	}

	if (not Tracking_GetCanStart(
		TrackingType,
		ActorsToTrack,
		ValidityCheckInterval,
		bAddMiniMapProgressText,
		MiniMapTextSizePixels))
	{
		return;
	}

	Tracking_InitializeRuntimeState(
		TrackingType,
		ActorsToTrack.Num(),
		Prefix,
		Partitive,
		Postfix,
		RichCountType,
		bAddMiniMapProgressText,
		MiniMapTextSizePixels,
		MiniMapTextColor);

	if (not Tracking_ConfigureActors(TrackingType, ActorsToTrack))
	{
		if (TrackingSessionGeneration == M_TrackingSessionGeneration)
		{
			Tracking_ClearState();
		}
		return;
	}

	Tracking_FinalizeStart(ValidityCheckInterval, TrackingSessionGeneration);
}

void UMissionBase::Tracking_InitializeRuntimeState(const EMissionTrackingType TrackingType,
	                                               const int32 MaxCount,
	                                               const FString& Prefix,
	                                               const FString& Partitive,
	                                               const FString& Postfix,
	                                               const ERTSRichText RichCountType,
	                                               const bool bAddMiniMapProgressText,
	                                               const float MiniMapTextSizePixels,
	                                               const FLinearColor& MiniMapTextColor)
{
	M_MissionTrackingRuntimeState.TrackingType = TrackingType;
	M_MissionTrackingRuntimeState.Prefix = Prefix;
	M_MissionTrackingRuntimeState.Partitive = Partitive;
	M_MissionTrackingRuntimeState.Postfix = Postfix;
	M_MissionTrackingRuntimeState.RichCountType = RichCountType;
	M_MissionTrackingRuntimeState.MaxCount = MaxCount;
	M_MissionTrackingRuntimeState.CurrentCount = 0;
	const bool bUseArea = bAddMiniMapProgressText && not MiniMapObjectiveArea.Label.IsEmpty();
	M_MissionTrackingMiniMapRuntimeState.bM_UsesArea = bUseArea;
	M_MissionTrackingMiniMapRuntimeState.bM_IsEnabled = bAddMiniMapProgressText && not bUseArea;
	M_MissionTrackingMiniMapRuntimeState.M_TextSizePixels = MiniMapTextSizePixels;
	M_MissionTrackingMiniMapRuntimeState.M_TextColor = MiniMapTextColor;
}

void UMissionBase::Tracking_FinalizeStart(const float ValidityCheckInterval,
	                                      const uint32 TrackingSessionGeneration)
{
	// Initial invalid entries can complete and clear the mission while actors are being configured.
	if (TrackingSessionGeneration != M_TrackingSessionGeneration
		|| M_MissionTrackingRuntimeState.TrackingType == EMissionTrackingType::NoTracking)
	{
		return;
	}

	Tracking_ShowArea();
	Tracking_SetupMiniMapProgressText();
	Tracking_ApplyWidgetTitleUpdate();
	if (Tracking_GetHasReachedMaxCount())
	{
		Tracking_OnReachedMaxCount();
		return;
	}

	Tracking_StartBackupValidityTimer(ValidityCheckInterval);
}

bool UMissionBase::Tracking_GetCanStart(const EMissionTrackingType TrackingType,
	                                    const TArray<AActor*>& ActorsToTrack,
	                                    const float ValidityCheckInterval,
	                                    const bool bAddMiniMapProgressText,
	                                    const float MiniMapTextSizePixels) const
{
	if (MissionState.bIsMissionComplete)
	{
		RTSFunctionLibrary::ReportError(
			"Cannot start mission tracking because the mission is already complete."
			"\n See function: UMissionBase::Tracking_GetCanStart");
		return false;
	}

	if (ActorsToTrack.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"Cannot start mission tracking because ActorsToTrack is empty."
			"\n See function: UMissionBase::Tracking_GetCanStart");
		return false;
	}

	if (not Tracking_GetIsSupportedType(TrackingType))
	{
		RTSFunctionLibrary::ReportError(
			"Cannot start mission tracking because TrackingType is unsupported."
			"\n Tracking type: " + UEnum::GetValueAsString(TrackingType) +
			"\n See function: UMissionBase::Tracking_GetCanStart");
		return false;
	}

	if (not FMath::IsFinite(ValidityCheckInterval))
	{
		RTSFunctionLibrary::ReportError(
			"Cannot start mission tracking because ValidityCheckInterval is not finite."
			"\n See function: UMissionBase::Tracking_GetCanStart");
		return false;
	}

	if (bAddMiniMapProgressText
		&& (not FMath::IsFinite(MiniMapTextSizePixels) || MiniMapTextSizePixels <= 0.0f))
	{
		RTSFunctionLibrary::ReportError(
			"Cannot start minimap mission tracking because MiniMapTextSizePixels must be finite and larger than zero."
			"\n See function: UMissionBase::Tracking_GetCanStart");
		return false;
	}

	return true;
}

void UMissionBase::Tracking_ClearState()
{
	++M_TrackingSessionGeneration;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TrackingValidityTimerHandle);
	}

	if (UMiniMapObjectiveAreaSubsystem* const Areas = Tracking_GetAreaSubsystem())
	{
		Areas->RemoveArea(this);
	}
	Tracking_ClearMiniMapProgressText();
	Tracking_ClearRegisteredCallbacks();
	M_TrackedActors.Empty();
	M_TrackingHasCountedInvalid.Empty();
	M_TrackingEventDelegateHandles.Empty();
	M_MissionTrackingRuntimeState = FMissionTrackingRuntimeState();
	M_MissionTrackingMiniMapRuntimeState = FMissionTrackingMiniMapRuntimeState();
}

void UMissionBase::Tracking_ClearRegisteredCallbacks()
{
	for (int32 TrackingIndex = 0; TrackingIndex < M_TrackedActors.Num(); ++TrackingIndex)
	{
		AActor* const TrackedActor = M_TrackedActors[TrackingIndex].Get();
		if (not IsValid(TrackedActor))
		{
			continue;
		}

		if (M_MissionTrackingRuntimeState.TrackingType == EMissionTrackingType::TrackOnActorsDestroyed)
		{
			TrackedActor->OnDestroyed.RemoveDynamic(this, &UMissionBase::Tracking_OnTrackedActorDestroyed);
			continue;
		}

		if (not M_TrackingEventDelegateHandles.IsValidIndex(TrackingIndex)
			|| not M_TrackingEventDelegateHandles[TrackingIndex].IsValid())
		{
			continue;
		}

		const FDelegateHandle DelegateHandle = M_TrackingEventDelegateHandles[TrackingIndex];
		if (M_MissionTrackingRuntimeState.TrackingType == EMissionTrackingType::TrackDestructablesCollapse)
		{
			if (ADestructableEnvActor* const DestructableActor = Cast<ADestructableEnvActor>(TrackedActor))
			{
				DestructableActor->OnDestructibleCollapse.Remove(DelegateHandle);
			}
			continue;
		}

		if (M_MissionTrackingRuntimeState.TrackingType == EMissionTrackingType::TrackScavengablesScavenged)
		{
			if (AScavengeableObject* const ScavengableObject = Cast<AScavengeableObject>(TrackedActor))
			{
				ScavengableObject->OnScavengedOrDestroyed.Remove(DelegateHandle);
			}
		}
	}
}

void UMissionBase::Tracking_ClearMiniMapProgressText()
{
	if (M_MissionTrackingMiniMapRuntimeState.M_TextIds.IsEmpty())
	{
		return;
	}

	AFowManager* const FowManager = FRTS_Statics::GetFowManager(this);
	if (not IsValid(FowManager))
	{
		return;
	}

	for (const FName TextId : M_MissionTrackingMiniMapRuntimeState.M_TextIds)
	{
		if (TextId.IsNone())
		{
			continue;
		}

		FowManager->RemoveCustomMiniMapText(TextId);
	}
}

bool UMissionBase::Tracking_GetIsSupportedType(const EMissionTrackingType TrackingType) const
{
	switch (TrackingType)
	{
	case EMissionTrackingType::TrackDestructablesCollapse:
	case EMissionTrackingType::TrackOnActorsDestroyed:
	case EMissionTrackingType::TrackScavengablesScavenged:
		return true;
	default:
		return false;
	}
}

void UMissionBase::OnEnemyInBuilding(const TArray<AActor*>& BuildingsToTrack, const int32 HowOftenTrigger)
{
	EnemyInBuilding_ClearTracking();

	if (HowOftenTrigger <= 0)
	{
		return;
	}

	M_EnemyInBuildingTriggersRemaining = HowOftenTrigger;
	for (AActor* Building : BuildingsToTrack)
	{
		if (not IsValid(Building))
		{
			continue;
		}

		UCargo* CargoComponent = Building->FindComponentByClass<UCargo>();
		if (not IsValid(CargoComponent))
		{
			continue;
		}

		const bool bAlreadyTracked = M_EnemyInBuildingCargoComponents.ContainsByPredicate(
			[CargoComponent](const TWeakObjectPtr<UCargo>& TrackedCargo)
			{
				return TrackedCargo.Get() == CargoComponent;
			});
		if (bAlreadyTracked)
		{
			continue;
		}

		CargoComponent->GetOnSquadEnteredCargo().AddUObject(
			this, &UMissionBase::EnemyInBuilding_OnSquadEntered);
		M_EnemyInBuildingCargoComponents.Add(CargoComponent);
	}

	if (M_EnemyInBuildingCargoComponents.IsEmpty())
	{
		M_EnemyInBuildingTriggersRemaining = 0;
	}
}

void UMissionBase::EnemyInBuilding_OnSquadEntered(UCargo* CargoComponent, ASquadController* EnteringSquad)
{
	if (M_EnemyInBuildingTriggersRemaining <= 0 || not EnemyInBuilding_GetIsEnemySquad(EnteringSquad))
	{
		return;
	}

	AActor* Building = IsValid(CargoComponent) ? CargoComponent->GetCargoOwnerActor() : nullptr;
	if (not IsValid(Building))
	{
		return;
	}

	--M_EnemyInBuildingTriggersRemaining;
	if (M_EnemyInBuildingTriggersRemaining == 0)
	{
		EnemyInBuilding_ClearTracking();
	}

	BP_OnEnemyEnteredBuilding(Building);
}

bool UMissionBase::EnemyInBuilding_GetIsEnemySquad(const ASquadController* EnteringSquad) const
{
	if (not IsValid(EnteringSquad))
	{
		return false;
	}

	const URTSComponent* RTSComponent = EnteringSquad->GetRTSComponent();
	if (not IsValid(RTSComponent))
	{
		return false;
	}

	// A mission's "enemy" is any AI player; unset and neutral owners never counted and still do not.
	return FRTSPlayers::IsValidAIPlayer(RTSComponent->GetOwningPlayer());
}

void UMissionBase::EnemyInBuilding_ClearTracking()
{
	for (const TWeakObjectPtr<UCargo>& TrackedCargo : M_EnemyInBuildingCargoComponents)
	{
		UCargo* CargoComponent = TrackedCargo.Get();
		if (not IsValid(CargoComponent))
		{
			continue;
		}

		CargoComponent->GetOnSquadEnteredCargo().RemoveAll(this);
	}

	M_EnemyInBuildingCargoComponents.Empty();
	M_EnemyInBuildingTriggersRemaining = 0;
}

bool UMissionBase::Tracking_ConfigureActors(const EMissionTrackingType TrackingType,
                                            const TArray<AActor*>& ActorsToTrack)
{
	const uint32 TrackingSessionGeneration = M_TrackingSessionGeneration;
	M_TrackedActors.Reserve(ActorsToTrack.Num());
	M_TrackingHasCountedInvalid.SetNum(ActorsToTrack.Num());
	M_TrackingEventDelegateHandles.SetNum(ActorsToTrack.Num());

	for (int32 TrackingIndex = 0; TrackingIndex < ActorsToTrack.Num(); ++TrackingIndex)
	{
		AActor* ActorToTrack = ActorsToTrack[TrackingIndex];
		M_TrackedActors.Add(ActorToTrack);
		M_TrackingHasCountedInvalid[TrackingIndex] = false;

		if (not IsValid(ActorToTrack))
		{
			Tracking_OnActorInvalidatedByIndex(TrackingIndex);
			if (TrackingSessionGeneration != M_TrackingSessionGeneration)
			{
				return false;
			}
			continue;
		}

		switch (TrackingType)
		{
		case EMissionTrackingType::TrackDestructablesCollapse:
			Tracking_ConfigureDestructableActorAtIndex(ActorToTrack, TrackingIndex);
			break;
		case EMissionTrackingType::TrackOnActorsDestroyed:
			Tracking_ConfigureActorDestroyedAtIndex(ActorToTrack, TrackingIndex);
			break;
		case EMissionTrackingType::TrackScavengablesScavenged:
			Tracking_ConfigureScavengableActorAtIndex(ActorToTrack, TrackingIndex);
			break;
		default:
			return false;
		}

		if (TrackingSessionGeneration != M_TrackingSessionGeneration)
		{
			return false;
		}
	}

	return true;
}

void UMissionBase::Tracking_ConfigureDestructableActorAtIndex(AActor* ActorToTrack, const int32 TrackingIndex)
{
	ADestructableEnvActor* DestructableActor = Cast<ADestructableEnvActor>(ActorToTrack);
	if (not IsValid(DestructableActor))
	{
		Tracking_OnActorInvalidatedByIndex(TrackingIndex);
		return;
	}

	Tracking_RegisterDestructableCallbacks(DestructableActor, TrackingIndex);
}

void UMissionBase::Tracking_ConfigureActorDestroyedAtIndex(AActor* ActorToTrack, const int32 TrackingIndex)
{
	if (not IsValid(ActorToTrack))
	{
		Tracking_OnActorInvalidatedByIndex(TrackingIndex);
		return;
	}

	Tracking_RegisterActorDestroyedCallback(ActorToTrack);
}

void UMissionBase::Tracking_ConfigureScavengableActorAtIndex(AActor* ActorToTrack, const int32 TrackingIndex)
{
	AScavengeableObject* const ScavengableObject = Cast<AScavengeableObject>(ActorToTrack);
	if (not IsValid(ScavengableObject))
	{
		Tracking_OnActorInvalidatedByIndex(TrackingIndex);
		return;
	}

	if (ScavengableObject->GetIsScavengedOrDestroyed())
	{
		Tracking_OnActorInvalidatedByIndex(TrackingIndex);
		return;
	}

	Tracking_RegisterScavengableCallbacks(ScavengableObject, TrackingIndex);
}

void UMissionBase::Tracking_RegisterDestructableCallbacks(ADestructableEnvActor* DestructableActor,
                                                          const int32 TrackingIndex)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not IsValid(DestructableActor))
	{
		return;
	}

	const TWeakObjectPtr<UMissionBase> WeakThis(this);
	const uint32 TrackingSessionGeneration = M_TrackingSessionGeneration;
	const FDelegateHandle DelegateHandle = DestructableActor->OnDestructibleCollapse.AddLambda(
		[WeakThis, TrackingIndex, TrackingSessionGeneration]()
	{
		if (not WeakThis.IsValid()
			|| WeakThis->M_TrackingSessionGeneration != TrackingSessionGeneration)
		{
			return;
		}

		WeakThis->Tracking_OnActorInvalidatedByIndex(TrackingIndex);
	});

	if (M_TrackingEventDelegateHandles.IsValidIndex(TrackingIndex))
	{
		M_TrackingEventDelegateHandles[TrackingIndex] = DelegateHandle;
	}
}

void UMissionBase::Tracking_RegisterActorDestroyedCallback(AActor* ActorToTrack)
{
	if (not IsValid(ActorToTrack))
	{
		return;
	}

	ActorToTrack->OnDestroyed.AddUniqueDynamic(this, &UMissionBase::Tracking_OnTrackedActorDestroyed);
}

void UMissionBase::Tracking_RegisterScavengableCallbacks(AScavengeableObject* ScavengableObject,
	                                                      const int32 TrackingIndex)
{
	if (not IsValid(ScavengableObject))
	{
		return;
	}

	const TWeakObjectPtr<UMissionBase> WeakThis(this);
	const uint32 TrackingSessionGeneration = M_TrackingSessionGeneration;
	const FDelegateHandle DelegateHandle = ScavengableObject->OnScavengedOrDestroyed.AddLambda(
		[WeakThis, TrackingIndex, TrackingSessionGeneration]()
	{
		if (not WeakThis.IsValid()
			|| WeakThis->M_TrackingSessionGeneration != TrackingSessionGeneration)
		{
			return;
		}

		WeakThis->Tracking_OnActorInvalidatedByIndex(TrackingIndex);
	});

	if (M_TrackingEventDelegateHandles.IsValidIndex(TrackingIndex))
	{
		M_TrackingEventDelegateHandles[TrackingIndex] = DelegateHandle;
	}
}

void UMissionBase::Tracking_OnTrackedActorDestroyed(AActor* DestroyedActor)
{
	if (DestroyedActor == nullptr)
	{
		return;
	}
	// A client of a networked match takes a copy out of its world because the host said so: the mission's
	// answer to a destroyed actor is the host's to give. Never true in a standalone game.
	if (FRTSNetRole::GetIsConnectedClient(*DestroyedActor))
	{
		return;
	}

	const uint32 TrackingSessionGeneration = M_TrackingSessionGeneration;
	for (int32 TrackingIndex = 0; TrackingIndex < M_TrackedActors.Num(); ++TrackingIndex)
	{
		if (M_TrackedActors[TrackingIndex].Get() != DestroyedActor)
		{
			continue;
		}

		Tracking_OnActorInvalidatedByIndex(TrackingIndex);
		if (TrackingSessionGeneration != M_TrackingSessionGeneration)
		{
			return;
		}
	}
}

void UMissionBase::Tracking_StartBackupValidityTimer(const float ValidityCheckInterval)
{
	if (not FMath::IsFinite(ValidityCheckInterval) || ValidityCheckInterval <= 0.0f)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	const TWeakObjectPtr<UMissionBase> WeakThis(this);
	FTimerDelegate ValidityCheckTimerDelegate;
	ValidityCheckTimerDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->Tracking_CheckForInvalidActorsByTimer();
	});

	World->GetTimerManager().SetTimer(
		M_TrackingValidityTimerHandle,
		ValidityCheckTimerDelegate,
		ValidityCheckInterval,
		true
	);
}

void UMissionBase::Tracking_OnActorInvalidatedByIndex(const int32 TrackingIndex)
{
	if (not M_TrackingHasCountedInvalid.IsValidIndex(TrackingIndex))
	{
		return;
	}

	if (M_TrackingHasCountedInvalid[TrackingIndex])
	{
		return;
	}

	const uint32 TrackingSessionGeneration = M_TrackingSessionGeneration;
	M_TrackingHasCountedInvalid[TrackingIndex] = true;
	M_MissionTrackingRuntimeState.CurrentCount += 1;
	if (UMiniMapObjectiveAreaSubsystem* const Areas = Tracking_GetAreaSubsystem())
	{
		Areas->RemoveTarget(this, TrackingIndex);
	}
	Tracking_RemoveMiniMapProgressTextAtIndex(TrackingIndex);
	Tracking_UpdateMiniMapProgressText();
	AActor* TrackedActor = nullptr;
	if (M_TrackedActors.IsValidIndex(TrackingIndex))
	{
		TrackedActor = M_TrackedActors[TrackingIndex].Get();
	}

	BP_OnTrackedActorInvalidated(
		TrackedActor,
		TrackingIndex,
		M_MissionTrackingRuntimeState.CurrentCount,
		M_MissionTrackingRuntimeState.MaxCount
	);
	if (TrackingSessionGeneration != M_TrackingSessionGeneration)
	{
		return;
	}

	Tracking_ApplyWidgetTitleUpdate();

	if (not Tracking_GetHasReachedMaxCount())
	{
		return;
	}

	Tracking_OnReachedMaxCount();
}

void UMissionBase::Tracking_CheckForInvalidActorsByTimer()
{
	const uint32 TrackingSessionGeneration = M_TrackingSessionGeneration;
	if (M_MissionTrackingMiniMapRuntimeState.bM_IsEnabled
		&& M_MissionTrackingMiniMapRuntimeState.M_TextIds.IsEmpty())
	{
		Tracking_SetupMiniMapProgressText();
	}

	for (int32 TrackingIndex = 0; TrackingIndex < M_TrackedActors.Num(); ++TrackingIndex)
	{
		if (M_TrackingHasCountedInvalid.IsValidIndex(TrackingIndex) && M_TrackingHasCountedInvalid[TrackingIndex])
		{
			continue;
		}

		AActor* TrackedActor = nullptr;
		if (M_TrackedActors.IsValidIndex(TrackingIndex))
		{
			TrackedActor = M_TrackedActors[TrackingIndex].Get();
		}

		if (IsValid(TrackedActor))
		{
			continue;
		}

		Tracking_OnActorInvalidatedByIndex(TrackingIndex);
		if (TrackingSessionGeneration != M_TrackingSessionGeneration)
		{
			return;
		}
	}
}

UMiniMapObjectiveAreaSubsystem* UMissionBase::Tracking_GetAreaSubsystem() const
{
	if (not M_MissionTrackingMiniMapRuntimeState.bM_UsesArea)
	{
		return nullptr;
	}
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetSubsystem<UMiniMapObjectiveAreaSubsystem>() : nullptr;
}

void UMissionBase::Tracking_ShowArea()
{
	UMiniMapObjectiveAreaSubsystem* const Areas = Tracking_GetAreaSubsystem();
	if (not IsValid(Areas) || Tracking_GetHasReachedMaxCount())
	{
		return;
	}

	FMiniMapObjectiveArea& Area = Areas->AddArea(this);
	Area.Style = MiniMapObjectiveArea;
	Area.LiveTargets.SetNum(M_TrackedActors.Num());
	for (int32 Index = 0; Index < M_TrackedActors.Num(); ++Index)
	{
		AActor* const Target = M_TrackedActors[Index].Get();
		if (not IsValid(Target) || M_TrackingHasCountedInvalid[Index])
		{
			continue;
		}
		Area.InitialLocations.Add(Target->GetActorLocation());
		Area.LiveTargets[Index] = Target;
	}
}

void UMissionBase::Tracking_SetupMiniMapProgressText()
{
	if (not M_MissionTrackingMiniMapRuntimeState.bM_IsEnabled)
	{
		return;
	}

	AFowManager* const FowManager = FRTS_Statics::GetFowManager(this);
	if (not IsValid(FowManager))
	{
		return;
	}

	++M_TrackingMiniMapGeneration;
	if (M_TrackingMiniMapGeneration == 0)
	{
		++M_TrackingMiniMapGeneration;
	}

	M_MissionTrackingMiniMapRuntimeState.M_TextIds.SetNum(M_TrackedActors.Num());
	const FText ProgressText = Tracking_BuildMiniMapProgressText();
	for (int32 TrackingIndex = 0; TrackingIndex < M_TrackedActors.Num(); ++TrackingIndex)
	{
		if (M_TrackingHasCountedInvalid.IsValidIndex(TrackingIndex)
			&& M_TrackingHasCountedInvalid[TrackingIndex])
		{
			continue;
		}

		AActor* const TrackedActor = M_TrackedActors[TrackingIndex].Get();
		if (not IsValid(TrackedActor))
		{
			continue;
		}

		const FName TextId = Tracking_CreateMiniMapTextId(TrackingIndex);
		M_MissionTrackingMiniMapRuntimeState.M_TextIds[TrackingIndex] =
			FowManager->AddCustomMiniMapTextAttachedToActor(
				TextId,
				TrackedActor,
				ProgressText,
				M_MissionTrackingMiniMapRuntimeState.M_TextSizePixels,
				M_MissionTrackingMiniMapRuntimeState.M_TextColor);
	}
}

void UMissionBase::Tracking_RemoveMiniMapProgressTextAtIndex(const int32 TrackingIndex)
{
	if (not M_MissionTrackingMiniMapRuntimeState.M_TextIds.IsValidIndex(TrackingIndex))
	{
		return;
	}

	const FName TextId = M_MissionTrackingMiniMapRuntimeState.M_TextIds[TrackingIndex];
	M_MissionTrackingMiniMapRuntimeState.M_TextIds[TrackingIndex] = NAME_None;
	if (TextId.IsNone())
	{
		return;
	}

	if (AFowManager* const FowManager = FRTS_Statics::GetFowManager(this))
	{
		FowManager->RemoveCustomMiniMapText(TextId);
	}
}

void UMissionBase::Tracking_UpdateMiniMapProgressText()
{
	if (not M_MissionTrackingMiniMapRuntimeState.bM_IsEnabled
		|| M_MissionTrackingMiniMapRuntimeState.M_TextIds.IsEmpty())
	{
		return;
	}

	AFowManager* const FowManager = FRTS_Statics::GetFowManager(this);
	if (not IsValid(FowManager))
	{
		return;
	}

	const FText ProgressText = Tracking_BuildMiniMapProgressText();
	for (FName& TextId : M_MissionTrackingMiniMapRuntimeState.M_TextIds)
	{
		if (TextId.IsNone())
		{
			continue;
		}

		if (not FowManager->UpdateCustomMiniMapText(TextId, ProgressText))
		{
			TextId = NAME_None;
		}
	}
}

FName UMissionBase::Tracking_CreateMiniMapTextId(const int32 TrackingIndex) const
{
	return FName(*FString::Printf(
		TEXT("MissionTracking_%u_%u_%d"),
		GetUniqueID(),
		M_TrackingMiniMapGeneration,
		TrackingIndex));
}

FText UMissionBase::Tracking_BuildMiniMapProgressText() const
{
	const FString CurrentCountAsText = FString::FromInt(M_MissionTrackingRuntimeState.CurrentCount);
	const FString MaxCountAsText = FString::FromInt(M_MissionTrackingRuntimeState.MaxCount);
	return FText::FromString(
		CurrentCountAsText + M_MissionTrackingRuntimeState.Partitive + MaxCountAsText);
}

void UMissionBase::Tracking_ApplyWidgetTitleUpdate()
{
	if (M_MissionTrackingRuntimeState.TrackingType == EMissionTrackingType::NoTracking)
	{
		return;
	}

	if (not M_MissionTrackingMiniMapRuntimeState.bM_UsesArea || not MiniMapObjectiveArea.bKeepMissionTitle)
	{
		MissionWidgetState.MissionTitle = Tracking_BuildTitleText();
	}

	if (not GetHasMissionWidget())
	{
		return;
	}

	M_MissionWidget->RefreshMissionWidget(MissionWidgetState);
	M_MissionWidget->EnsureMissionShowsTitleOnly();
}

FText UMissionBase::Tracking_BuildTitleText() const
{
	const FString CurrentCountAsText = FString::FromInt(M_MissionTrackingRuntimeState.CurrentCount);
	const FString MaxCountAsText = FString::FromInt(M_MissionTrackingRuntimeState.MaxCount);
	const FString CountText = CurrentCountAsText + M_MissionTrackingRuntimeState.Partitive + MaxCountAsText;
	const FString RichCountText = FRTSRichTextConverter::MakeRTSRich(
		CountText, M_MissionTrackingRuntimeState.RichCountType);

	FString FinalTitleText;
	if (not M_MissionTrackingRuntimeState.Prefix.IsEmpty())
	{
		FinalTitleText += M_MissionTrackingRuntimeState.Prefix + TEXT(" ");
	}

	FinalTitleText += RichCountText;

	if (not M_MissionTrackingRuntimeState.Postfix.IsEmpty())
	{
		FinalTitleText += TEXT(" ") + M_MissionTrackingRuntimeState.Postfix;
	}

	return FText::FromString(FinalTitleText);
}

bool UMissionBase::Tracking_GetHasReachedMaxCount() const
{
	return M_MissionTrackingRuntimeState.CurrentCount >= M_MissionTrackingRuntimeState.MaxCount;
}

void UMissionBase::Tracking_OnReachedMaxCount()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TrackingValidityTimerHandle);
	}

	if (MissionState.bIsMissionComplete)
	{
		return;
	}

	OnTrackingReachedMaxCountNative();
	BP_OnTrackingReachedMaxCount();
	// The event may already have ended the mission (e.g. a graph that completes or fails at once).
	if (not bCompleteMissionWhenTrackingDone || MissionState.bIsMissionComplete)
	{
		return;
	}
	OnMissionComplete();
}

void UMissionBase::RegisterCallbackOnScavengableObjectScavenged(AScavengeableObject* ScavengableObject)
{
	if (not IsValid(ScavengableObject))
	{
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto MissionCallBack = [WeakThis, ScavengableObject]()-> void
	{
		if (WeakThis.IsValid())
		{
			WeakThis.Get()->BP_OnCallBackScavengableObjectScavenged(ScavengableObject);
		}
	};
	ScavengableObject->OnScavenged.AddLambda(MissionCallBack);
}


void UMissionBase::RegisterCallbackOnNomadicVehicle(ANomadicVehicle* NomadicVehicle,
                                                    const bool bCallBackOnBuildingConversion)
{
	if (not EnsureNomadicIsValid(NomadicVehicle))
	{
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto MissionCallBack = [WeakThis, NomadicVehicle, bCallBackOnBuildingConversion]()-> void
	{
		if (WeakThis.IsValid())
		{
			WeakThis.Get()->BP_OnCallBackNomadicVehicle(NomadicVehicle, bCallBackOnBuildingConversion);
		}
	};
	if (bCallBackOnBuildingConversion)
	{
		// The event fires when the conversion starts: a nomadic already converting would never call back.
		const ENomadStatus Status = NomadicVehicle->GetNomadicStatus();
		if (Status == ENomadStatus::CreatingBuildingRotating || Status == ENomadStatus::CreatingBuildingTruckAnim
			|| Status == ENomadStatus::CreatingBuildingMeshAnim)
		{
			MissionCallBack();
			return;
		}
		NomadicVehicle->OnNomadConvertToBuilding.AddLambda(MissionCallBack);
	}
	else
	{
		NomadicVehicle->OnNomadConvertToVehicle.AddLambda(MissionCallBack);
	}
}

void UMissionBase::RegisterCallbackOnTankDies(ATankMaster* Tank)
{
	if (not EnsureTankIsValid(Tank))
	{
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto MissionCallBack = [WeakThis, Tank]()-> void
	{
		if (WeakThis.IsValid())
		{
			WeakThis.Get()->BP_OnCallBackTankDies(Tank);
		}
	};
	Tank->OnUnitDies.AddLambda(MissionCallBack);
}

void UMissionBase::RegisterCallbackOnTankDiesAndAttach(
	const FMissionAttachmentTransformRules& AttachmentRules,
	const TSubclassOf<AActor> ActorClassToAttach,
	ATankMaster* Tank)
{
	if (not EnsureTankIsValid(Tank) || not *ActorClassToAttach)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = Tank;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* const AttachedActor = World->SpawnActor<AActor>(
		ActorClassToAttach,
		Tank->GetActorLocation(),
		Tank->GetActorRotation(),
		SpawnParameters);
	if (not IsValid(AttachedActor))
	{
		return;
	}

	const FAttachmentTransformRules NativeAttachmentRules(
		MissionBaseFilePrivate::ToNativeAttachmentRule(AttachmentRules.LocationRule),
		MissionBaseFilePrivate::ToNativeAttachmentRule(AttachmentRules.RotationRule),
		MissionBaseFilePrivate::ToNativeAttachmentRule(AttachmentRules.ScaleRule),
		AttachmentRules.bWeldSimulatedBodies);

	AttachedActor->SetActorEnableCollision(false);
	TInlineComponentArray<UActorComponent*> ActorComponents;
	AttachedActor->GetComponents(ActorComponents);
	for (UActorComponent* const ActorComponent : ActorComponents)
	{
		if (not IsValid(ActorComponent))
		{
			continue;
		}

		ActorComponent->SetCanEverAffectNavigation(false);
		UPrimitiveComponent* const PrimitiveComponent = Cast<UPrimitiveComponent>(ActorComponent);
		if (not IsValid(PrimitiveComponent))
		{
			continue;
		}

		PrimitiveComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PrimitiveComponent->SetSimulatePhysics(false);
	}

	if (not AttachedActor->AttachToActor(Tank, NativeAttachmentRules))
	{
		AttachedActor->Destroy();
		return;
	}

	RegisterCallbackOnTankDies(Tank);
	const TWeakObjectPtr<AActor> WeakAttachedActor = AttachedActor;
	Tank->OnUnitDies.AddLambda([WeakAttachedActor]()
	{
		if (not WeakAttachedActor.IsValid())
		{
			return;
		}

		WeakAttachedActor->Destroy();
	});
}

void UMissionBase::RegisterCallbackOnSquadTWAbandonedOrLostWeapon(
	ATeamWeaponController* TeamWeaponSquad)
{
	if (not EnsureTeamWeaponSquadIsValid(TeamWeaponSquad))
	{
		return;
	}

	const int32 ExistingTrackingIndex = M_TeamWeaponSquadCallbackTracking.IndexOfByPredicate(
		[TeamWeaponSquad](const FMissionTeamWeaponSquadCallbackTracking& Tracking)
		{
			return Tracking.M_TeamWeaponSquad.Get() == TeamWeaponSquad;
		});
	if (ExistingTrackingIndex != INDEX_NONE)
	{
		TeamWeaponSquadTracking_RemoveAt(ExistingTrackingIndex);
	}

	FMissionTeamWeaponSquadCallbackTracking& Tracking = M_TeamWeaponSquadCallbackTracking.Emplace_GetRef();
	Tracking.M_TeamWeaponSquad = TeamWeaponSquad;
	Tracking.M_AbandonedDelegateHandle = TeamWeaponSquad->OnTeamWeaponAbandonedForInsufficientCrew.AddUObject(
		this,
		&UMissionBase::TeamWeaponSquadTracking_OnTriggered);
	Tracking.M_LostWeaponDelegateHandle = TeamWeaponSquad->OnControlledTeamWeaponLost.AddUObject(
		this,
		&UMissionBase::TeamWeaponSquadTracking_OnTriggered);
}

bool UMissionBase::EnsureTeamWeaponSquadIsValid(const ATeamWeaponController* TeamWeaponSquad) const
{
	if (IsValid(TeamWeaponSquad))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(
		TEXT("TeamWeaponSquad is invalid in UMissionBase::RegisterCallbackOnSquadTWAbandonedOrLostWeapon"));
	return false;
}

void UMissionBase::TeamWeaponSquadTracking_OnTriggered(ATeamWeaponController* TeamWeaponSquad)
{
	const int32 TrackingIndex = M_TeamWeaponSquadCallbackTracking.IndexOfByPredicate(
		[TeamWeaponSquad](const FMissionTeamWeaponSquadCallbackTracking& Tracking)
		{
			return Tracking.M_TeamWeaponSquad.Get() == TeamWeaponSquad;
		});
	if (TrackingIndex == INDEX_NONE)
	{
		return;
	}

	const TWeakObjectPtr<ATeamWeaponController> TeamWeaponSquadToCallback = TeamWeaponSquad;
	TeamWeaponSquadTracking_RemoveAt(TrackingIndex);
	if (not TeamWeaponSquadToCallback.IsValid())
	{
		return;
	}

	BP_OnCallbackSquadTWAbandonedOrLostWeapon(TeamWeaponSquadToCallback.Get());
}

void UMissionBase::TeamWeaponSquadTracking_RemoveAt(const int32 TrackingIndex)
{
	if (not M_TeamWeaponSquadCallbackTracking.IsValidIndex(TrackingIndex))
	{
		return;
	}

	const FMissionTeamWeaponSquadCallbackTracking Tracking =
		M_TeamWeaponSquadCallbackTracking[TrackingIndex];
	M_TeamWeaponSquadCallbackTracking.RemoveAtSwap(TrackingIndex);

	ATeamWeaponController* TeamWeaponSquad = Tracking.M_TeamWeaponSquad.Get();
	if (not IsValid(TeamWeaponSquad))
	{
		return;
	}

	TeamWeaponSquad->OnTeamWeaponAbandonedForInsufficientCrew.Remove(Tracking.M_AbandonedDelegateHandle);
	TeamWeaponSquad->OnControlledTeamWeaponLost.Remove(Tracking.M_LostWeaponDelegateHandle);
}

void UMissionBase::TeamWeaponSquadTracking_Clear()
{
	while (not M_TeamWeaponSquadCallbackTracking.IsEmpty())
	{
		TeamWeaponSquadTracking_RemoveAt(M_TeamWeaponSquadCallbackTracking.Num() - 1);
	}
}

void UMissionBase::RegisterCallbackOnBXPDies(ABuildingExpansion* BuildingExpansion)
{
	if (not EnsureBxpIsValid(BuildingExpansion))
	{
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto MissionCallBack = [WeakThis, BuildingExpansion]()-> void
	{
		if (WeakThis.IsValid())
		{
			WeakThis.Get()->BP_OnCallBackBXPDies(BuildingExpansion);
		}
	};
	BuildingExpansion->OnUnitDies.AddLambda(MissionCallBack);
}

void UMissionBase::DiginFortifyVehicleOverTime(ATankMaster* Tank, const float TimeTillStartDigIn, const int32 ID)
{
	if (not EnsureTankIsValid(Tank) || TimeTillStartDigIn <= 0.0f)
	{
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	// The tank can die and be freed while the timer runs.
	TWeakObjectPtr<ATankMaster> WeakTank(Tank);
	auto MissionCallBack = [WeakThis, WeakTank, ID]()-> void
	{
		if (not WeakThis.IsValid() || not WeakTank.IsValid())
		{
			return;
		}
		WeakTank->DigIn(true);
		// Digging in runs other code, which may have ended the mission or the tank.
		if (not WeakThis.IsValid() || not WeakTank.IsValid())
		{
			return;
		}
		WeakThis->BP_OnCallBackTankDigIn(WeakTank.Get(), ID);
	};
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	FTimerHandle TimerHandle;
	World->GetTimerManager().SetTimer(TimerHandle, MissionCallBack, TimeTillStartDigIn, false);
}

void UMissionBase::RegisterCallBackOnPickUpWeapon(ASquadController* SquadController)
{
	if (not EnsureSquadIsValid(SquadController))
	{
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto MissionCallBack = [WeakThis, SquadController]()-> void
	{
		if (WeakThis.IsValid())
		{
			WeakThis.Get()->BP_OnCallBackSquadPickupWeapon(SquadController);
		}
	};
	SquadController->OnWeaponPickup.AddLambda(MissionCallBack);
}

void UMissionBase::RegisterCallBackOnAbilityOnCoolDown(const EAbilityID AbilityId,
                                                       int32 CustomType,
                                                       TScriptInterface<ICommands> Commands)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			"World",
			"RegisterCallBackOnAbilityOnCoolDown",
			this
		);
		return;
	}

	if (not IsValid(Commands.GetObject()) || Commands.GetInterface() == nullptr)
	{
		RTSFunctionLibrary::ReportError(
			"Mission failed to register ability cooldown callback because commands is invalid.");
		return;
	}

	M_AbilityCooldownAbilityId = AbilityId;
	M_AbilityCooldownCustomType = CustomType;
	M_AbilityCooldownCommands = Commands;

	constexpr float AbilityCooldownPollingIntervalSeconds = 1.0f;
	World->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
	World->GetTimerManager().SetTimer(
		M_AbilityCooldownPollingTimerHandle,
		this,
		&UMissionBase::OnAbilityCooldownPollTimer,
		AbilityCooldownPollingIntervalSeconds,
		true
	);
}

bool UMissionBase::GetIsValidAbilityCooldownCommands() const
{
	if (IsValid(M_AbilityCooldownCommands.GetObject()) && M_AbilityCooldownCommands.GetInterface() != nullptr)
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_AbilityCooldownCommands",
		"GetIsValidAbilityCooldownCommands",
		this
	);
	return false;
}

void UMissionBase::OnAbilityOnCooldownCallback(const EAbilityID AbilityId,
                                               const int32 CustomType,
                                               const TScriptInterface<ICommands>& Commands)
{
	BP_OnCallBackAbilityUsed(AbilityId, CustomType, Commands);
}

void UMissionBase::OnAbilityCooldownPollTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			"World",
			"OnAbilityCooldownPollTimer",
			this
		);
		return;
	}

	if (not GetIsValidAbilityCooldownCommands())
	{
		World->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
		return;
	}

	const UCommandData* UnitCommandData = M_AbilityCooldownCommands->GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		World->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
		RTSFunctionLibrary::ReportError("Mission failed ability cooldown callback because command data is invalid.");
		return;
	}

	const TArray<FUnitAbilityEntry>& AbilityEntries = UnitCommandData->GetAbilities();
	if (not GetHasAbilityCooldownStarted(AbilityEntries))
	{
		return;
	}

	OnAbilityOnCooldownCallback(
		M_AbilityCooldownAbilityId,
		M_AbilityCooldownCustomType,
		M_AbilityCooldownCommands
	);

	World->GetTimerManager().ClearTimer(M_AbilityCooldownPollingTimerHandle);
	M_AbilityCooldownCommands = nullptr;
}

bool UMissionBase::GetHasAbilityCooldownStarted(const TArray<FUnitAbilityEntry>& AbilityEntries) const
{
	for (const FUnitAbilityEntry& AbilityEntry : AbilityEntries)
	{
		if (AbilityEntry.AbilityId != M_AbilityCooldownAbilityId)
		{
			continue;
		}

		if (AbilityEntry.CustomType != M_AbilityCooldownCustomType)
		{
			continue;
		}

		return AbilityEntry.CooldownRemaining != 0;
	}

	return false;
}

void UMissionBase::DestroyActorsInRange(
	float Range,
	const TArray<TSubclassOf<AActor>>& ActorClasses,
	const FVector& Location
)
{
	UWorld* World = GetWorld();
	if (not World || ActorClasses.Num() == 0)
	{
		return;
	}

	const float RangeSq = Range * Range;
	for (const TSubclassOf<AActor>& Class : ActorClasses)
	{
		if (not *Class)
		{
			continue;
		}

		TArray<AActor*> FoundActors;
		UGameplayStatics::GetAllActorsOfClass(World, Class, FoundActors);

		for (AActor* Actor : FoundActors)
		{
			if (not IsValid(Actor))
			{
				continue;
			}

			if ((Actor->GetActorLocation() - Location).SizeSquared() > RangeSq)
			{
				continue;
			}

			Actor->Destroy();
		}
	}
}


void UMissionBase::OnMissionStart()
{
	MissionState.bIsMissionStarted = true;
	DebugMission("Starting mission " + GetName());
	if (bM_IgnoreTriggerOnMissionStart)
	{
		bM_IgnoreTriggerOnMissionStart = false;
		DebugMission("Mission trigger was bypassed by explicit start request. + " + GetName());
	}
	else if (GetHasValidTrigger())
	{
		DebugMission("Mission has a valid trigger. + " + GetName());
		MissionTrigger->InitTrigger(this);
		// Set to false now as we wait for the trigger to be evaluated.
		MissionState.bIsTriggered = false;
		// Wait till the trigger activates the mission UI.
		return;
	}
	DebugMission("Mission has no trigger. + " + GetName());
	CompleteMissionStartSetUIAndNotifyMgr();
	SetCameraControllerReference();
	if (bIsTextOnlyMission)
	{
		TextOnlyMission_SetAutoCompleteTimer();
	}
}

void UMissionBase::DebugMission(const FString& Message) const
{
	if constexpr (DeveloperSettings::Debugging::GMissions_CompileDebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message, FColor::Blue);
	}
}

void UMissionBase::CleanUp_TimerHandles(const UWorld* World)
{
	if (not World)
	{
		return;
	}
	for (auto EachTimer : M_DelaySpawnTimerHandles)
	{
		World->GetTimerManager().ClearTimer(EachTimer);
	}
}

bool UMissionBase::GetHasValidTrigger() const
{
	return IsValid(MissionTrigger) && MissionTrigger->GetTriggerType() != EMissionTriggerType::None;
}

bool UMissionBase::GetHasConfiguredNextMission() const
{
	if (NextMission)
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(
		"Mission attempted to start NextMission ignoring trigger, but no NextMission is configured."
		"\n Mission : " + GetName());
	return false;
}

bool UMissionBase::GetHasValidTriggerableMissionIndex(const int32 TriggerableMissionIndex) const
{
	if (not TriggerableMissions.IsValidIndex(TriggerableMissionIndex))
	{
		RTSFunctionLibrary::ReportError(
			"Mission attempted to trigger a mission from TriggerableMissions with an invalid index."
			"\n Mission : " + GetName() +
			"\n Index : " + FString::FromInt(TriggerableMissionIndex) +
			"\n TriggerableMissions.Num() : " + FString::FromInt(TriggerableMissions.Num()));
		return false;
	}

	if (IsValid(TriggerableMissions[TriggerableMissionIndex]))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(
		"Mission attempted to trigger a mission from TriggerableMissions but the selected mission is null."
		"\n Mission : " + GetName() +
		"\n Index : " + FString::FromInt(TriggerableMissionIndex));
	return false;
}

bool UMissionBase::GetIsValidMissionManager() const
{
	if (M_MissionManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Mission manager not valid for mission: " + GetName());
	return false;
}

void UMissionBase::RegisterScheduledTaskID(const int32 TaskID)
{
	if (TaskID == INDEX_NONE)
	{
		return;
	}

	M_ScheduledTaskIds.Add(TaskID);
}

void UMissionBase::RemoveTrackedTaskID(const int32 TaskID)
{
	M_ScheduledTaskIds.Remove(TaskID);
}

void UMissionBase::PruneInactiveScheduledTaskIDs()
{
	if (not GetIsValidMissionManager())
	{
		M_ScheduledTaskIds.Empty();
		return;
	}

	const AMissionManager* MissionManager = GetMissionManagerChecked();
	if (not MissionManager)
	{
		M_ScheduledTaskIds.Empty();
		return;
	}

	for (int32 TaskIndex = M_ScheduledTaskIds.Num() - 1; TaskIndex >= 0; --TaskIndex)
	{
		const int32 TaskID = M_ScheduledTaskIds[TaskIndex];
		if (MissionManager->GetIsMissionCallbackActive(TaskID))
		{
			continue;
		}

		M_ScheduledTaskIds.RemoveAtSwap(TaskIndex);
	}
}

int32 UMissionBase::GetNextAsyncSpawnId()
{
	const int32 NextSpawnId = M_NextAsyncSpawnId;
	++M_NextAsyncSpawnId;
	return NextSpawnId;
}

void UMissionBase::AsyncSpawnActor(
	const FTrainingOption& TrainingOption, const int32 ID, AActor* SpawnPointActor)
{
	if (not EnsureValidRTSSpawner() || not EnsureValidSpawnPoint(SpawnPointActor, TrainingOption))
	{
		return;
	}
	M_MapIdToRotation.Add(ID, SpawnPointActor->GetActorRotation());
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	M_RTSAsyncSpawner->AsyncSpawnOptionAtLocation(TrainingOption,
	                                              SpawnPointActor->GetActorLocation() + FVector(0, 0, 50), this, ID,
	                                              [WeakThis](const FTrainingOption& Option, AActor* SpawnedActor,
	                                                         const int32 ID)-> void
	                                              {
		                                              if (not WeakThis.IsValid())
		                                              {
			                                              return;
		                                              }
		                                              WeakThis->OnAsyncSpawnComplete(Option, SpawnedActor, ID);
	                                              }, FRotator::ZeroRotator);
}


void UMissionBase::AsyncSpawnActorAtLocation(const FTrainingOption& TrainingOption, const int32 ID,
                                             const FVector SpawnLocation, const FRotator Rotation)
{
	if (not EnsureValidRTSSpawner())
	{
		return;
	}
	M_MapIdToRotation.Add(ID, Rotation);
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	M_RTSAsyncSpawner->AsyncSpawnOptionAtLocation(TrainingOption, SpawnLocation, this, ID,
	                                              [WeakThis](const FTrainingOption& Option, AActor* SpawnedActor,
	                                                         const int32 ID)-> void
	                                              {
		                                              if (not WeakThis.IsValid())
		                                              {
			                                              return;
		                                              }
		                                              WeakThis->OnAsyncSpawnComplete(Option, SpawnedActor, ID);
	                                              }, FRotator::ZeroRotator);
}


void UMissionBase::AsyncSpawnActorAtLocationWithDelay(const FTrainingOption& TrainingOption, const int32 ID,
                                                      const FVector SpawnLocation, const FRotator Rotation,
                                                      const float Delay)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	const UWorld* World = M_MissionManager->GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("Mission attempted async spawn with delay but world is not valid!"
			"\n Mission : " + GetName() +
			"\n Attempted Spawn option: " + FRTS_Statics::Global_GetTrainingOptionString(TrainingOption));
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto DelayedSpawn = [WeakThis, TrainingOption, ID, SpawnLocation, Rotation]()-> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->AsyncSpawnActorAtLocation(
			TrainingOption,
			ID,
			SpawnLocation,
			Rotation);
	};
	FTimerHandle TimerHandle;
	World->GetTimerManager().SetTimer(TimerHandle, DelayedSpawn, Delay, false);
	M_DelaySpawnTimerHandles.Add(TimerHandle);
}

void UMissionBase::AsyncSpawnActorAtLocationWithQueue(
	const FTrainingOption& TrainingOption,
	const int32 ID,
	const FVector SpawnLocation,
	const FRotator Rotation,
	const TArray<TSubclassOf<class UBehaviour>>& BehavioursToApply,
	const TArray<FMissionSpawnCommandQueueOrder>& CommandQueue)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->SpawnActorAtLocationWithCommandQueue(
		TrainingOption,
		ID,
		SpawnLocation,
		Rotation,
		BehavioursToApply,
		CommandQueue,
		this);
}

void UMissionBase::SpawnPlayerCommandVehicle(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerCommandVehicleTrainingOption = URTSBlueprintFunctionLibrary::GetGerPlayerCommandVehicle(
		this);
	AsyncSpawnActorAtLocation(
		PlayerCommandVehicleTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerSpecialArmoredCar(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerSpecialArmoredCarTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerSpecialArmoredCar(this);
	AsyncSpawnActorAtLocation(
		PlayerSpecialArmoredCarTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerGerArmoredCar250_251Mortar(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerArmoredCarTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerGerArmored_Transport_251_Or_250(this);
	AsyncSpawnActorAtLocation(
		PlayerArmoredCarTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerArmoredCarTankDestroyer_250_37mm_251_75mm(
	const FVector SpawnLocation,
	const FRotator SpawnRotation)
{
	const FTrainingOption PlayerArmoredCarTankDestroyerTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerArmoredCarTankDestroyer_251_75mm_250_37mm(this);
	AsyncSpawnActorAtLocation(
		PlayerArmoredCarTankDestroyerTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerLightMediumTank_PZIII_J_Or_PZIV_F1(const FVector SpawnLocation,
                                                                 const FRotator SpawnRotation)
{
	const FTrainingOption PlayerLightMediumVehicleTrainingOption = URTSBlueprintFunctionLibrary::
		GetPlayerLightMediumTank_PZIII_J_Or_PZIV_F1(this);
	AsyncSpawnActorAtLocation(
		PlayerLightMediumVehicleTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerMediumTank_IIIM_Or_PZIVRockets(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerMediumVehicleTrainingOption =
		URTSBlueprintFunctionLibrary::GetGerPlayerMediumTank_IIIM_Or_PZIV_Rail(this);
	AsyncSpawnActorAtLocation(
		PlayerMediumVehicleTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerPZIIIAAOrPZ38Rail(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerMediumVehicleTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerPanzerIIIAAOrRail38T(this);
	AsyncSpawnActorAtLocation(
		PlayerMediumVehicleTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerJaguarOrPzIVG(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerMediumVehicleTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerJaguarOrPanzerIVG(this);
	AsyncSpawnActorAtLocation(
		PlayerMediumVehicleTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerGerMediumTankDestroyer_StugIII_OrMarder(
	const FVector SpawnLocation,
	const FRotator SpawnRotation)
{
	const FTrainingOption PlayerMediumTankDestroyerTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerGerMediumTankDestroyer_StugIII_OrMarder(this);
	AsyncSpawnActorAtLocation(
		PlayerMediumTankDestroyerTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerFlak88_Or_PanzerIV_Rail(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerFlak88OrPanzerIVRailTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerFlak88_Or_PanzerIV_Rail(this);
	AsyncSpawnActorAtLocation(
		PlayerFlak88OrPanzerIVRailTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerLightTankDestroyer_PZjager_PzJagerLaser(
	const FVector SpawnLocation,
	const FRotator SpawnRotation)
{
	const FTrainingOption PlayerLightTankDestroyerTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerLightTankDestroyer_PZjager_PzJagerLaser(this);
	AsyncSpawnActorAtLocation(
		PlayerLightTankDestroyerTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerHeavyTank_Tiger_Panther(const FVector SpawnLocation, const FRotator SpawnRotation)
{
	const FTrainingOption PlayerHeavyTankTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerHeavyTank_Tiger_Panther(this);
	AsyncSpawnActorAtLocation(
		PlayerHeavyTankTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnPlayerAdvancedHeavyTank_TigerII_PantherII(
	const FVector SpawnLocation,
	const FRotator SpawnRotation)
{
	const FTrainingOption PlayerAdvancedHeavyTankTrainingOption =
		URTSBlueprintFunctionLibrary::GetPlayerAdvancedHeavyTank_TigerII_PantherII(this);
	AsyncSpawnActorAtLocation(
		PlayerAdvancedHeavyTankTrainingOption,
		GetNextAsyncSpawnId(),
		SpawnLocation,
		SpawnRotation);
}

void UMissionBase::SpawnTowedTeamWeapon(const ETankSubtype TankSubtype, const ESquadSubtype SquadSubtype,
                                        const FVector SpawnLocation)
{
	AMissionManager* MissionManager = GetMissionManagerChecked();
	if (not IsValid(MissionManager))
	{
		return;
	}

	MissionManager->SpawnTowedTeamWeapon(TankSubtype, SquadSubtype, SpawnLocation);
}

void UMissionBase::SpawnCargoSquadWithVehicle(
	const ETankSubtype TankSubtype,
	const ESquadSubtype SquadSubtype,
	const FVector SpawnLocation,
	const FRotator SpawnRotation,
	const FVector MoveLocationAfterEnter)
{
	AMissionManager* MissionManager = GetMissionManagerChecked();
	if (not IsValid(MissionManager))
	{
		return;
	}

	MissionManager->SpawnCargoSquadWithVehicle(
		TankSubtype,
		SquadSubtype,
		SpawnLocation,
		SpawnRotation,
		MoveLocationAfterEnter);
}

void UMissionBase::SpawnSeededChoiceGroups(const TArray<FSeededChoices>& SeededChoicesArray, const int32 ID)
{
	if (not GetIsValidMissionManager())
	{
		return;
	}

	GetMissionManagerChecked()->SpawnSeededChoiceGroups(SeededChoicesArray, this, ID);
}

void UMissionBase::OnSeededChoiceGroupsSpawnComplete(const TArray<AActor*>& SpawnedActors, const int32 ID)
{
	BP_OnSeededChoiceGroupsSpawnComplete(SpawnedActors, ID);
}

bool UMissionBase::PlaceActorAtSeededLocation(
	AActor* ActorToPlace,
	const TArray<FVector>& CandidateLocations,
	const int32 GroupIndex) const
{
	if (not IsValid(ActorToPlace))
	{
		RTSFunctionLibrary::ReportError("PlaceActorAtSeededLocation failed because ActorToPlace was invalid.");
		return false;
	}

	if (CandidateLocations.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"PlaceActorAtSeededLocation failed because CandidateLocations was empty."
		);
		return false;
	}

	if (not GetIsValidMissionManager())
	{
		return false;
	}

	const int32 CampaignSeed = GetMissionManagerChecked()->GetGenerationSeed();
	const uint32 SeedHash = HashCombineFast(
		static_cast<uint32>(CampaignSeed),
		static_cast<uint32>(GroupIndex + 1)
	);
	const int32 SelectedLocationIndex = static_cast<int32>(
		SeedHash % static_cast<uint32>(CandidateLocations.Num())
	);
	if (not CandidateLocations.IsValidIndex(SelectedLocationIndex))
	{
		RTSFunctionLibrary::ReportError(
			"PlaceActorAtSeededLocation generated an invalid location index."
		);
		return false;
	}

	ActorToPlace->SetActorLocation(CandidateLocations[SelectedLocationIndex]);
	return true;
}

void UMissionBase::MoveCamera(const FMovePlayerCamera CameraMove)
{
	SetCameraControllerReference();
	if (not GetIsValidPlayerCameraController())
	{
		return;
	}
	M_PlayerCameraController->MoveCameraOverTime(CameraMove);
}

bool UMissionBase::RegisterCameraBoundary(const FCameraBoundaryRegistrationParams& BoundaryRegistrationParams)
{
	SetCameraControllerReference();
	if (not GetIsValidPlayerCameraController())
	{
		return false;
	}

	return M_PlayerCameraController->RegisterAdditionalCameraBoundary(BoundaryRegistrationParams);
}

bool UMissionBase::RemoveCameraBoundaryById(const FName BoundaryId)
{
	SetCameraControllerReference();
	if (not GetIsValidPlayerCameraController())
	{
		return false;
	}

	return M_PlayerCameraController->RemoveAdditionalCameraBoundaryById(BoundaryId);
}

void UMissionBase::RemoveAllCameraBoundaries()
{
	SetCameraControllerReference();
	if (not GetIsValidPlayerCameraController())
	{
		return;
	}

	M_PlayerCameraController->RemoveAllAdditionalCameraBounds();
}

FTrainingOption UMissionBase::SelectSquadOnDifficultyAt() const
{
	FTrainingOption Option = FTrainingOption(EAllUnitType::UNType_Squad,
	                                         static_cast<uint8>(ESquadSubtype::Squad_Rus_Okhotnik));
	if (not GetIsValidMissionManager())
	{
		return Option;
	}
	switch (GetGameDifficulty().DifficultyLevel)
	{
	case ERTSGameDifficulty::NewToRTS:
		break;
	case ERTSGameDifficulty::Normal:
		break;
	case ERTSGameDifficulty::Hard:
		Option.SubtypeValue = static_cast<uint8>(ESquadSubtype::Squad_Rus_LargePTRS);
		break;
	case ERTSGameDifficulty::Brutal:
		Option.SubtypeValue = static_cast<uint8>(ESquadSubtype::Squad_Rus_RedHamerPTRS);
		break;
	case ERTSGameDifficulty::Ironman:
		Option.SubtypeValue = static_cast<uint8>(ESquadSubtype::Squad_Rus_RedHamerPTRS);
		break;
	}
	return Option;
}

FTrainingOption UMissionBase::SelectSquadOnDifficultyAntiInfantry() const
{
	FTrainingOption Option = FTrainingOption(EAllUnitType::UNType_Squad,
	                                         static_cast<uint8>(ESquadSubtype::Squad_Rus_HazmatEngineers));
	if (not GetIsValidMissionManager())
	{
		return Option;
	}
	switch (GetGameDifficulty().DifficultyLevel)
	{
	case ERTSGameDifficulty::NewToRTS:
		break;
	case ERTSGameDifficulty::Normal:
		break;
	case ERTSGameDifficulty::Hard:
		Option.SubtypeValue = static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin);
		break;
	case ERTSGameDifficulty::Brutal:
		Option.SubtypeValue = static_cast<uint8>(ESquadSubtype::Squad_Rus_RedHammer);
		break;
	case ERTSGameDifficulty::Ironman:
		Option.SubtypeValue = static_cast<uint8>(ESquadSubtype::Squad_Rus_RedHammer);
		break;
	}
	return Option;
}

FTrainingOption UMissionBase::SelectLightTankOnDifficulty() const
{
	const FTrainingOption BackupOption = FTrainingOption(EAllUnitType::UNType_Tank,
	                                                     static_cast<uint8>(ETankSubtype::Tank_BT7));
	if (not GetIsValidMissionManager())
	{
		return BackupOption;
	}
	switch (GetGameDifficulty().DifficultyLevel)
	{
	case ERTSGameDifficulty::NewToRTS:
		return M_MissionManager->SelectSeededTankOption({
			ETankSubtype::Tank_Ba12, ETankSubtype::Tank_BT7, ETankSubtype::Tank_BT7_4
		});
	case ERTSGameDifficulty::Normal:
		return M_MissionManager->SelectSeededTankOption({
			ETankSubtype::Tank_Ba14, ETankSubtype::Tank_T26, ETankSubtype::Tank_BT7_4
		});
	case ERTSGameDifficulty::Hard:
		return M_MissionManager->SelectSeededTankOption({
			ETankSubtype::Tank_Ba14, ETankSubtype::Tank_T70, ETankSubtype::Tank_T70
		});
	// Falls through (brutal and ironman always share)
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman:
		return URTSBlueprintFunctionLibrary::GetHeavyTank_T28();
	}
	return BackupOption;
}

FTrainingOption UMissionBase::SelectT34OnDifficulty() const
{
	return SelectTankOptionPerDifficultySeeded(
		{ETankSubtype::Tank_T34_76},
		{ETankSubtype::Tank_T34_76_L, ETankSubtype::Tank_T34E},
		{ETankSubtype::Tank_T34_85},
		{ETankSubtype::Tank_T34_85, ETankSubtype::Tank_T34_100}
	);
}

FTrainingOption UMissionBase::SelectHeavyOnDifficulty() const
{
	return SelectTankOptionPerDifficultySeeded(
		{ETankSubtype::Tank_KV_1, ETankSubtype::Tank_T28},
		{ETankSubtype::Tank_KV_1, ETankSubtype::Tank_KV_1E},
		{ETankSubtype::Tank_KV_1E, ETankSubtype::Tank_KV_1, ETankSubtype::Tank_IS_1},
		{ETankSubtype::Tank_KV_2, ETankSubtype::Tank_IS_2, ETankSubtype::Tank_KV_1_Arc}
	);
}

FTrainingOption UMissionBase::SelectTDOnDifficulty() const
{
	return SelectTankOptionPerDifficultySeeded(
		{ETankSubtype::Tank_SU_76},
		{ETankSubtype::Tank_SU_85, ETankSubtype::Tank_T34_100},
		{
			ETankSubtype::Tank_SU_85, ETankSubtype::Tank_SU_100,
			ETankSubtype::Tank_T34_100, ETankSubtype::Tank_T34_100, ETankSubtype::Tank_SU_100
		},
		{ETankSubtype::Tank_SU_100, ETankSubtype::Tank_T34_100, ETankSubtype::Tank_T34_100}
	);
}

FTrainingOption UMissionBase::SelectSuperHeavyOnDifficulty() const
{
	return SelectTankOptionPerDifficultySeeded(
		{ETankSubtype::Tank_IS_1, ETankSubtype::Tank_KV_1E},
		{ETankSubtype::Tank_KV_1_Arc, ETankSubtype::Tank_IS_2},
		{ETankSubtype::Tank_IS_3},
		{ETankSubtype::Tank_IS_3, ETankSubtype::Tank_KV_5}
	);
}

void UMissionBase::SetCameraControllerReference()
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	M_PlayerCameraController = FRTS_Statics::GetPlayerCameraController(GetMissionManagerChecked());
}

bool UMissionBase::GetIsValidPlayerCameraController() const
{
	if (not M_PlayerCameraController.IsValid())
	{
		RTSFunctionLibrary::ReportError("Invalid Player Camera Controller for mission " + GetName());
		return false;
	}
	return true;
}

bool UMissionBase::EnsureNomadicIsValid(const TObjectPtr<ANomadicVehicle>& NomadicVehicle) const
{
	if (IsValid(NomadicVehicle))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("For mission : " + GetName() +
		" Nomadic vehicle is not valid!");
	return false;
}

bool UMissionBase::EnsureTankIsValid(const TObjectPtr<ATankMaster>& Tank) const
{
	if (IsValid(Tank))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("For mission : " + GetName() +
		" Tank is not valid!");
	return false;
}

bool UMissionBase::EnsureBxpIsValid(const TObjectPtr<ABuildingExpansion>& BXP) const
{
	if (IsValid(BXP))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("For mission : " + GetName() +
		" Building expansion is not valid!");
	return false;
}

bool UMissionBase::EnsureSquadIsValid(const TObjectPtr<ASquadController>& SquadController) const
{
	if (IsValid(SquadController))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("For mission : " + GetName() +
		" Squad controller is not valid!");
	return false;
}

void UMissionBase::TextOnlyMission_SetAutoCompleteTimer()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	if (TextOnlyMissionDuration <= 0)
	{
		// Purely information missions may want to finish instantly.
		OnMissionComplete();
		return;
	}
	TWeakObjectPtr<UMissionBase> WeakThis(this);
	auto AutoComplete = [WeakThis]()-> void
	{
		if (WeakThis.IsValid())
		{
			WeakThis->OnMissionComplete();
		}
	};
	World->GetTimerManager().SetTimer(M_TextOnlyDurationHandle, AutoComplete, TextOnlyMissionDuration,
	                                  false);
}

FTrainingOption UMissionBase::SelectTankOptionPerDifficultySeeded(TArray<ETankSubtype> NewToRTSTypes,
                                                                  TArray<ETankSubtype> NormalDiffTypes,
                                                                  TArray<ETankSubtype> HardDiffTypes, TArray<
	                                                                  ETankSubtype> BrutalAndIronManTypes) const
{
	FTrainingOption Option = FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T26));
	if (not GetIsValidMissionManager())
	{
		return Option;
	}
	TArray<ETankSubtype> SelectedArray = NewToRTSTypes;
	switch (GetGameDifficulty().DifficultyLevel)
	{
	case ERTSGameDifficulty::NewToRTS:
		break;
	case ERTSGameDifficulty::Normal:
		SelectedArray = NormalDiffTypes;
		break;
	case ERTSGameDifficulty::Hard:
		SelectedArray = HardDiffTypes;
		break;
	case ERTSGameDifficulty::Brutal:
		SelectedArray = BrutalAndIronManTypes;
		break;
	case ERTSGameDifficulty::Ironman:
		SelectedArray = BrutalAndIronManTypes;
		break;
	}

	if (SelectedArray.Num() == 1)
	{
		Option = FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(SelectedArray[0]));
		return Option;
	}
	Option = M_MissionManager->SelectSeededTankOption(SelectedArray);
	return Option;
}

FTrainingOption UMissionBase::SelectSquadOptionPerDifficultySeeded(TArray<ESquadSubtype> NewToRTSTypes,
                                                                   TArray<ESquadSubtype> NormalDiffTypes,
                                                                   TArray<ESquadSubtype> HardDiffTypes,
                                                                   TArray<ESquadSubtype> BrutalAndIronManTypes) const
{
	FTrainingOption Option = FTrainingOption(EAllUnitType::UNType_Squad,
	                                         static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
	if (not GetIsValidMissionManager())
	{
		return Option;
	}
	TArray<ESquadSubtype> SelectedArray = NewToRTSTypes;
	switch (GetGameDifficulty().DifficultyLevel)
	{
	case ERTSGameDifficulty::NewToRTS:
		break;
	case ERTSGameDifficulty::Normal:
		SelectedArray = NormalDiffTypes;
		break;
	case ERTSGameDifficulty::Hard:
		SelectedArray = HardDiffTypes;
		break;
	case ERTSGameDifficulty::Brutal:
		SelectedArray = BrutalAndIronManTypes;
		break;
	case ERTSGameDifficulty::Ironman:
		SelectedArray = BrutalAndIronManTypes;
		break;
	}
	if (SelectedArray.Num() == 1)
	{
		Option = FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(SelectedArray[0]));
		return Option;
	}
	Option = M_MissionManager->SelectSeededSquadOption(SelectedArray);
	return Option;
}

FTrainingOption UMissionBase::SelectMixOptionPerDifficultySeeded(
	const FSeededDifficultyMixPool NewToRTSMix,
	const FSeededDifficultyMixPool NormalMix,
	const FSeededDifficultyMixPool HardMix,
	const FSeededDifficultyMixPool BrutalAndIronManMix) const
{
	const FTrainingOption FallbackOption = FTrainingOption(EAllUnitType::UNType_Squad,
	                                                       static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
	if (not GetIsValidMissionManager())
	{
		return FallbackOption;
	}

	const FSeededDifficultyMixPool SelectedDifficultyMix = SelectDifficultyMixPool(
		NewToRTSMix,
		NormalMix,
		HardMix,
		BrutalAndIronManMix
	);
	return SelectSeededOptionFromMixPool(SelectedDifficultyMix, FallbackOption);
}

FSeededDifficultyMixPool UMissionBase::SelectDifficultyMixPool(
	const FSeededDifficultyMixPool& NewToRTSMix,
	const FSeededDifficultyMixPool& NormalMix,
	const FSeededDifficultyMixPool& HardMix,
	const FSeededDifficultyMixPool& BrutalAndIronManMix) const
{
	switch (GetGameDifficulty().DifficultyLevel)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTSMix;
	case ERTSGameDifficulty::Normal:
		return NormalMix;
	case ERTSGameDifficulty::Hard:
		return HardMix;
	case ERTSGameDifficulty::Brutal:
		return BrutalAndIronManMix;
	case ERTSGameDifficulty::Ironman:
		return BrutalAndIronManMix;
	}
	return NewToRTSMix;
}

FTrainingOption UMissionBase::SelectSeededOptionFromMixPool(
	const FSeededDifficultyMixPool& DifficultyMixPool,
	const FTrainingOption& FallbackOption) const
{
	TArray<FTrainingOption> ValidOptions;
	ValidOptions.Reserve(8);

	const TArray<FTrainingOption> CandidateOptions = {
		DifficultyMixPool.Option01,
		DifficultyMixPool.Option02,
		DifficultyMixPool.Option03,
		DifficultyMixPool.Option04,
		DifficultyMixPool.Option05,
		DifficultyMixPool.Option06,
		DifficultyMixPool.Option07,
		DifficultyMixPool.Option08
	};
	for (const FTrainingOption& CandidateOption : CandidateOptions)
	{
		if (CandidateOption.IsNone())
		{
			continue;
		}
		ValidOptions.Add(CandidateOption);
	}

	if (ValidOptions.IsEmpty())
	{
		return FallbackOption;
	}

	const int32 Seed = GetMissionManagerChecked()->GetGenerationSeed();
	const int32 SelectedIndex = static_cast<int32>(
		static_cast<uint32>(Seed) % static_cast<uint32>(ValidOptions.Num())
	);
	return ValidOptions[SelectedIndex];
}


bool UMissionBase::GetIsValidMissionWidget() const
{
	if (M_MissionWidget.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Mission widget not valid for mission: " + GetName());
	return false;
}

bool UMissionBase::GetHasMissionWidget() const
{
	return M_MissionWidget.IsValid();
}

void UMissionBase::MarkWidgetAsFree() const
{
	// Untriggered stages are still in the manager's active list at end play but never asked for a plate.
	const bool bIsMissingWidgetExpected = bHideObjectivePlate || bM_IsObjectivePlateReleased
		|| not bM_HasRequestedMissionWidget;
	if (bIsMissingWidgetExpected and not GetHasMissionWidget())
	{
		return;
	}
	if (not GetIsValidMissionWidget())
	{
		return;
	}
	M_MissionWidget->MarkWidgetAsFree();
}

void UMissionBase::CompleteMissionStartSetUIAndNotifyMgr()
{
	if (GetMissionManagerChecked())
	{
		M_MissionManager->OnAnyMissionStarted(this);
		if (not bHideObjectivePlate)
		{
			bM_HasRequestedMissionWidget = true;
			M_MissionWidget = M_MissionManager->OnMissionRequestSetupWidget(this);
		}
	}
	if (M_MissionWidget.IsValid())
	{
		M_MissionWidget->InitMissionWidget(MissionWidgetState, this,
		                                   bIsTextOnlyMission, bStartAsCollapsedWidget);
	}
	OnMissionStartedNative();
	BP_OnMissionStart();

	// The stage has now started its route or scheduled the wait leading to it.
	if (not MissionState.bIsMissionComplete && GetHasMissionWidget() && GetIsValidMissionManager())
	{
		M_MissionWidget->StartConvoyCountdown(M_MissionManager->FindComponentByClass<UMissionScheduler>());
	}
}

void UMissionBase::OnTriggerActivated()
{
	if (MissionState.bIsTriggered)
	{
		RTSFunctionLibrary::ReportError("Undefined state: trigger attempted to trigger mission start but the mission "
			"was already triggered!"
			"\n Mission : " + GetName());
		return;
	}
	// Makes sure that the mission is not triggered twice.
	MissionState.bIsTriggered = true;
	// If the mission had set loading time before starting then we wait for that to complete before updating the UI.
	if (LoadToStartDelay > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(M_LoadToStartTimerHandle, this,
		                                       &UMissionBase::CompleteMissionStartSetUIAndNotifyMgr,
		                                       LoadToStartDelay, false);
	}
	else
	{
		CompleteMissionStartSetUIAndNotifyMgr();
	}
	if (bIsTextOnlyMission)
	{
		TextOnlyMission_SetAutoCompleteTimer();
	}
}

void UMissionBase::LoadMissionGetRTSAsyncSpawner()
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	M_RTSAsyncSpawner = FRTS_Statics::GetAsyncSpawner(M_MissionManager.Get());
}

bool UMissionBase::EnsureValidRTSSpawner()
{
	if (M_RTSAsyncSpawner.IsValid())
	{
		return true;
	}
	if (not GetIsValidMissionManager())
	{
		return false;
	}
	M_RTSAsyncSpawner = FRTS_Statics::GetAsyncSpawner(M_MissionManager.Get());
	return M_RTSAsyncSpawner.IsValid();
}

void UMissionBase::OnAsyncSpawnComplete(const FTrainingOption& TrainingOption, AActor* SpawnedActor, const int32 ID)
{
	if (not EnsureSpawnedActorIsValid(SpawnedActor))
	{
		BP_OnAsyncSpawnComplete(TrainingOption, SpawnedActor, ID);
		return;
	}
	if (M_MapIdToRotation.Contains(ID))
	{
		SpawnedActor->SetActorRotation(M_MapIdToRotation[ID], ETeleportType::ResetPhysics);
		M_MapIdToRotation.Remove(ID);
	}
	BP_OnAsyncSpawnComplete(TrainingOption, SpawnedActor, ID);
}

bool UMissionBase::EnsureSpawnedActorIsValid(const AActor* SpawnedActor) const
{
	if (not IsValid(SpawnedActor))
	{
		RTSFunctionLibrary::ReportError("Mission failed to async load and spawn actor!, "
			"\n Mission : " + GetName());
		return false;
	}
	return true;
}

bool UMissionBase::EnsureValidSpawnPoint(AActor* SpawnPointActor, const FTrainingOption& TrainingOption)
{
	if (not IsValid(SpawnPointActor))
	{
		const FString MainEnumTypeName = UEnum::GetValueAsString(TrainingOption.UnitType);
		const FString SubEnumTypeName = FString::FromInt(TrainingOption.SubtypeValue);
		RTSFunctionLibrary::ReportError("Invalid spawn point provided, cannot spawn training option"
			"\n Main type: " + MainEnumTypeName +
			"\n Sub type: " + SubEnumTypeName);
		return false;
	}
	return true;
}
