#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/Archive/ArchiveItemTypes/ArchiveItemTypes.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/GameUI/MiniMap/MiniMapObjectiveAreaSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Missions/MissionManager/EnemyUnitQueryType.h"
#include "RTS_Survival/Missions/MissionManager/MissionScheduler/MissionScheduler.h"
#include "RTS_Survival/Missions/MissionManager/MissionSpawnCommandQueueOrder.h"
#include "RTS_Survival/Missions/MissionManager/MissionCommandVehicleWarningState.h"
#include "RTS_Survival/Missions/MissionWidgets/MissionWidgetState/MissionWidgetState.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionTrackingType.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseCommanderMission/RemoveDontLoseCommanderPost.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/CollisionSetup/TriggerOverlapLogic.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "UObject/NoExportTypes.h"
#include "Engine/OverlapResult.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "RTS_Survival/Missions/NomadicAirDelivery/NomadicAirDeliveryTypes.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerResourceSafetyNetTypes.h"
#include "RTS_Survival/GameUI/InfoTakeover/InfoTakeoverTypes.h"
#include "RTS_Survival/GameUI/LocationIntro/LocationIntroTypes.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"
#include "MissionBase.generated.h"

struct FAttackWaveElement;
class UMaterialInterface;
enum class ERTSFaction : uint8;
enum class ERTSAudioType : uint8;
struct FSeededChoices;
class ADestructableEnvActor;
enum class ERTSPortraitTypes : uint8;
enum class ERTSResourceType : uint8;
enum class EBuildingExpansionType : uint8;
enum class EAircraftSubtype : uint8;
class AEnemyController;
class ASquadController;
class ATeamWeaponController;
class ATankMaster;
class ANomadicVehicle;
class AScavengeableObject;
class UPlayerCameraController;
class UCargo;
struct FMovePlayerCamera;
struct FTrainingOption;
class ARTSAsyncSpawner;
class UMissionTrigger;
class UMissionCinematicTakeOverSession;
class UMissionLocationIntroSession;
enum class ELocationIntroSessionEnd : uint8;
class UMissionCameraTourSession;
enum class EMissionCameraTourEnd : uint8;
class UInfoTakeoverSubsystem;
class UMovieSceneSequencePlayer;
class UW_Mission;
class UW_HoldToSkip;
class UW_MissionTimer;
class UMissionArrivalForceData;
struct FMissionWidgetState;
struct FMissionTimerLifetimeSettings;
class AMissionManager;
class ATriggerArea;

UENUM(BlueprintType)
enum class EMissionAttachmentRule : uint8
{
	KeepRelative,
	KeepWorld,
	SnapToTarget
};

/**
 * @brief Blueprint-safe attachment settings converted to native scene attachment rules at the call site.
 */
USTRUCT(BlueprintType)
struct FMissionAttachmentTransformRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EMissionAttachmentRule LocationRule = EMissionAttachmentRule::KeepRelative;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EMissionAttachmentRule RotationRule = EMissionAttachmentRule::KeepRelative;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EMissionAttachmentRule ScaleRule = EMissionAttachmentRule::KeepRelative;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bWeldSimulatedBodies = false;
};


USTRUCT(Blueprintable)
struct FMissionState
{
	GENERATED_BODY()

	UPROPERTY()
	bool bIsMissionComplete = false;

	// Set to true after finished loading.
	// After being set this allows for the mission tick to be called.
	UPROPERTY()
	bool bIsMissionStarted = false;

	// Whether this mission is triggered. If set to false we call the trigger tick to check the condition.
	// This is only set to false if the mission has a valid trigger to check.
	UPROPERTY()
	bool bIsTriggered = true;

	UPROPERTY(BlueprintReadWrite)
	bool bTickOnMission = false;
};

USTRUCT(BlueprintType)
struct FSeededDifficultyMixPool
{
	GENERATED_BODY()

	// Designers can leave any option as default (None) to skip that slot.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option01 = FTrainingOption();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option02 = FTrainingOption();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option03 = FTrainingOption();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option04 = FTrainingOption();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option05 = FTrainingOption();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option06 = FTrainingOption();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option07 = FTrainingOption();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seeded Selection")
	FTrainingOption Option08 = FTrainingOption();
};

USTRUCT()
struct FMissionTrackingRuntimeState
{
	GENERATED_BODY()

	UPROPERTY()
	int32 CurrentCount = 0;

	UPROPERTY()
	int32 MaxCount = 0;

	UPROPERTY()
	FString Prefix;

	UPROPERTY()
	FString Partitive = "/";

	UPROPERTY()
	FString Postfix;

	UPROPERTY()
	ERTSRichText RichCountType = ERTSRichText::Text_SubTitle;

	UPROPERTY()
	EMissionTrackingType TrackingType = EMissionTrackingType::NoTracking;
};

USTRUCT()
struct FMissionTrackingMiniMapRuntimeState
{
	GENERATED_BODY()

	UPROPERTY()
	bool bM_IsEnabled = false;

	bool bM_UsesArea = false;

	UPROPERTY()
	float M_TextSizePixels = 0.0f;

	UPROPERTY()
	FLinearColor M_TextColor = FLinearColor::White;

	UPROPERTY()
	TArray<FName> M_TextIds;
};

/** One unit group a mission shows on the minimap with the survival wave chevron and badge. */
USTRUCT()
struct FMissionUnitGroupMarker
{
	GENERATED_BODY()

	// Mission-chosen ID; BP_OnUnitGroupDefeated reports it.
	FName GroupId = NAME_None;

	// Base ID of the chevron and badge icons.
	FName IconId = NAME_None;

	FVector Location = FVector::ZeroVector;

	// Where the heading was last measured from; the heading follows the group's progress, not its jitter.
	FVector HeadingAnchor = FVector::ZeroVector;

	float HeadingYaw = 0.f;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> Units;
};

USTRUCT()
struct FMissionCinematicAudioRuntimeState
{
	GENERATED_BODY()

	UPROPERTY()
	bool bM_AudioVolumesAreCached = false;

	UPROPERTY()
	bool bM_AudioOverridesAreApplied = false;

	UPROPERTY()
	bool bM_OverrodeVoicelinesVolume = false;

	UPROPERTY()
	bool bM_OverrodeVfxVolume = false;

	UPROPERTY()
	float M_CachedVoicelinesVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY()
	float M_CachedVfxVolume = RTSGameUserSettingsRanges::DefaultVolume;
};

USTRUCT()
struct FMissionTeamWeaponSquadCallbackTracking
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ATeamWeaponController> M_TeamWeaponSquad;

	FDelegateHandle M_AbandonedDelegateHandle;
	FDelegateHandle M_LostWeaponDelegateHandle;
};

/**
 * Base class for missions.
 * Marking with EditInlineNew allows missions to be created as subobjects in the editor.
 * @note On Triggers:
 * @note If a trigger is specified on the mission instance then the OnMissionStart function will behave a bit different;
 * @note The trigger is init with this mission and the bool started is set to true regardless; this allows the mgr to tick the trigger.
 * @note When the trigger is activated:  OnTriggerActivated is called with finalizes the start of the mission with Notify Mgr and UI updates.
 * @note when no trigger is provided we simply immediately call the notify Mgr and UI update function.
 */
UCLASS(Abstract, Blueprintable, EditInlineNew)
class UMissionBase : public UObject
{
	GENERATED_BODY()

	// to call OnTriggerActivated.
	friend class RTS_SURVIVAL_API UMissionTrigger;
	// to call on spawn complete for bp.
	friend struct FMissionSpawnCommandQueueState;
	friend class UMissionCinematicTakeOverSession;
	friend class UMissionLocationIntroSession;
	friend class UMissionCameraTourSession;
	// An airstrip's take-off shot runs as a takeover hosted by an active mission (reveal, tour check, takeover).
	friend class UEnemyRunwayTakeOffCinematic;
	// Headless tests start a location intro on a throwaway mission.
	friend class UMissionMapTestLibrary;


public:
	UMissionBase();

	/** Starts loading the mission, called by the mission manager. */
	void LoadMission(AMissionManager* MissionManager);

	inline bool GetCanTickMission() const
	{
		return MissionState.bTickOnMission && MissionState.bIsMissionStarted;
	};

	bool GetCanCheckTrigger() const;

	inline bool GetHasMissionStarted() const { return MissionState.bIsMissionStarted; }


	/**
	 * Called when the mission is complete.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MissionEnding")
	virtual void OnMissionComplete();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MissionEnding")
	virtual void OnMissionFailed();

	// Starts NextMission immediately and bypasses its trigger requirement for this activation.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MissionEnding")
	void StartNextMissionIgnoringTrigger();

	/**
	 * @brief Activates one mission from the TriggerableMissions array by index through the mission manager.
	 * @param TriggerableMissionIndex Index in TriggerableMissions that should be activated.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MissionEnding")
	void TriggerMissionFromArray(const int32 TriggerableMissionIndex);

	/**
	 * @brief Ends the active commander-loss guard and optionally replaces it with a newly created mission.
	 * @param PostRemovalAction Whether the manager should only remove the guard or activate a replacement.
	 * @param MissionClassToActivate Optional mission class used when PostRemovalAction requests activation.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MissionEnding")
	void RemoveDontLoseCommanderMission(
		ERemoveDontLoseCommanderPost PostRemovalAction,
		TSubclassOf<UMissionBase> MissionClassToActivate = nullptr);

	void OnEnemyUnitsDestroyedCallback(const int32 ID, const EEnemyUnitQueryType EnemyUnitQueryType);

	/**
	 * @brief Forwards the completed seeded spawn batch to mission-specific C++ or blueprint handling.
	 * @param SpawnedActors Successfully spawned actors gathered from the entire seeded spawn request.
	 * @param ID Mission-defined callback id associated with the originating SpawnSeededChoiceGroups call.
	 */
	void OnSeededChoiceGroupsSpawnComplete(const TArray<AActor*>& SpawnedActors, const int32 ID);

	/** * Optional tick function for per-frame mission logic.
	 * Derived classes can override if needed.
	 */
	virtual void TickMission(float DeltaTime);

	/**
	 * @brief Creates a mission timer through the manager so missions can start self-managed countdown widgets safely.
	 * @param MissionTimerWidgetClass Widget class derived from W_MissionTimer to instantiate.
	 * @param TimerText Label shown for the timer purpose.
	 * @param TimerInSeconds Initial countdown duration in seconds.
	 * @param LifetimeSettings Optional chained timer entries consumed after each expiration.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Timer")
	UW_MissionTimer* SpawnMissionTimerWidget(TSubclassOf<UW_MissionTimer> MissionTimerWidgetClass,
	                                         const FText& TimerText,
	                                         float TimerInSeconds,
	                                         const FMissionTimerLifetimeSettings& LifetimeSettings);

	/**
	 * @brief Schedules a mission-owned callback through the manager for deterministic shared ticking.
	 * @param Callback Delegate to execute.
	 * @param TotalCalls Total amount of executions requested.
	 * @param IntervalSeconds Interval between calls in scheduler ticks.
	 * @param InitialDelaySeconds Initial delay before first non-immediate callback call.
	 * @param bFireBeforeFirstInterval If true, one call executes immediately before interval ticking starts.
	 * @param bRepeatForever If true, callback keeps running until canceled.
	 * @return Task id used for scheduler tracking, or INDEX_NONE when no scheduled task remains.
	 */
	UFUNCTION(BlueprintCallable, Category="Mission|Scheduler")
	int32 ScheduleRepeatedCallback(
		const FMissionScheduledCallback& Callback,
		const int32 TotalCalls,
		const int32 IntervalSeconds,
		const int32 InitialDelaySeconds,
		const bool bFireBeforeFirstInterval = true,
		const bool bRepeatForever = false
	);
	/**
	 * @brief Schedules a mission-owned callback through the manager for deterministic shared ticking.
	 * @param Callback Delegate to execute.
	 * @param TotalCalls Total amount of executions requested.
	 * @param IntervalSeconds Interval between calls in scheduler ticks.
	 * @param InitialDelaySeconds Initial delay before first non-immediate callback call.
	 * @param bFireBeforeFirstInterval If true, one call executes immediately before interval ticking starts.
	 * @param bRepeatForever If true, callback keeps running until canceled.
	 * @return Task id used for scheduler tracking, or INDEX_NONE when no scheduled task remains.
	 */
	UFUNCTION(BlueprintCallable, Category="Mission|Scheduler")
	int32 ScheduleRepeatedCallbackWithRequirement(
		const FMissionScheduledCallback& Callback,
		const int32 TotalCalls,
		const int32 IntervalSeconds,
		const int32 InitialDelaySeconds,
		const TArray<AActor*>& RequiredActors,
		const bool bFireBeforeFirstInterval = true,
		const bool bRepeatForever = false
	);
	UFUNCTION(BlueprintCallable, Category="Mission|Scheduler")
	int32 ScheduleSingleCallback(
		const FMissionScheduledCallback& Callback,
		const int32 DelaySeconds
	);

	UFUNCTION(BlueprintCallable, Category="Mission|Scheduler")
	int32 ScheduleSingleCallbackWithRequirement(
		const FMissionScheduledCallback& Callback,
		const int32 DelaySeconds,
		const TArray<AActor*>& RequiredActors
	);

	UFUNCTION(BlueprintCallable, Category="Mission|Scheduler")
	void CancelScheduledCallback(const int32 TaskID);

	UFUNCTION(BlueprintCallable, Category="Mission|Scheduler")
	void CancelAllScheduledCallbacks();

	UFUNCTION(BlueprintCallable, Category="Mission|Scheduler")
	bool GetIsScheduledTaskActive(const int32 TaskID) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget")
	FMissionWidgetState MissionWidgetState;

	UPROPERTY(EditAnywhere, Category = "Mission|Tracking")
	FMiniMapObjectiveAreaStyle MiniMapObjectiveArea;

	// Can be left null, or set to the next mission to start when this one is complete.	
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category = "BaseSettings")
	UMissionBase* NextMission;

	// Missions that can only be manually triggered from this mission through TriggerMissionFromArray.
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category = "BaseSettings")
	TArray<UMissionBase*> TriggerableMissions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BaseSettings")
	float LoadToStartDelay = 0.0f;

	// For a mission that ends by flying the player HQ in (DeliverPlayerHQByMammutGlider in BP_OnMissionComplete):
	// the next mission only starts once the HQ is on the ground, so it finds the player HQ when it starts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BaseSettings")
	bool bStartNextMissionWhenAirDeliveredHQLands = false;

	// For stages without starting units. Zero leaves the location intro under normal fog of war.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Location Intro", meta = (ClampMin = "0.0"))
	float LocationIntroRevealRadius = 0.f;

	// Keep the drop zone visible until the first arrivals can provide their own vision.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Location Intro", meta = (ClampMin = "0.0"))
	float LocationIntroRevealHoldSeconds = 0.f;

	// Aircraft, beacon and landing distances of DeliverPlayerNomadicByCargoPlane and DeliverPlayerHQByMammutGlider.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|AirDelivery")
	FNomadicAirDeliverySettings AirDeliverySettings;

	// Used by StartPlayerResourceSafetyNet: the purchases a build-up stage needs and how supply crates are dropped
	// when the player cannot afford them.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Resource Safety Net")
	FPlayerResourceSafetyNetSettings PlayerResourceSafetyNet;

	// If set to true then this mission will use a widget with the next button which will instantly complete the mission
	// once it is clicked and not play any mission completed sounds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BaseSettings")
	bool bIsTextOnlyMission = false;

	// How long before the mission as text-only will auto complete.
	// Is not used for regular missions.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BaseSettings")
	float TextOnlyMissionDuration = 5.0f;

	// If set to true the mission will display as title first and the user needs to expand the widget to read the desc.
	// and or to click the next button on TextOnlyMissions.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BaseSettings")
	bool bStartAsCollapsedWidget = false;

	// A background stage that runs logic only: no objective plate is taken from the mission panel and completing it
	// plays no completion sound. Another stage shows its progress (Berlin patrols feed the "Prevent alarm" plate).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BaseSettings")
	bool bHideObjectivePlate = false;

	// NEW: Optional mission trigger. If non-null and not "None" as type, the mission waits for the trigger.
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category = "Trigger")
	UMissionTrigger* MissionTrigger;

	/** @return Whether the mission was triggered by its trigger or by default when no trigger was specified. */
	inline bool GetIsMissionTriggered() const { return MissionState.bIsTriggered; };

	// The next start skips the mission trigger, as when another mission starts this one (test starts use it too).
	void SetIgnoreTriggerOnNextStart() { bM_IgnoreTriggerOnMissionStart = true; }

	// Called when the map is unloaded.
	virtual void OnCleanUpMission();

	virtual void BeginDestroy() override;

	virtual void OnTriggerAreaCallback(AActor* OverlappingActor, const int32 TriggerID, ATriggerArea* TriggerVolume);

	/**
	 * @brief Called by the mission manager when another mission completed or failed. Only started missions (trigger
	 * fired) that are not complete pass it on to OnOtherMissionEndedNative and BP_OnOtherMissionEnded.
	 * @param EndedMission The mission that ended.
	 * @param bCompleted True when it completed, false when it failed.
	 */
	void OnOtherMissionEnded(const UMissionBase* EndedMission, const bool bCompleted);

protected:
	/** Allow a stage to route its scripted bonus through the same entry as its regular waves. */
	virtual void ConfigureSingleWaveEntry(TArray<FAttackWaveElement>& Elements, TArray<FVector>& Waypoints) const
	{
	}

	/** @return Whether a mission of exactly this class has completed on this map; use the Blueprint class, not a parent. */
	UFUNCTION(BlueprintPure, Category = "Mission|OtherMissions")
	bool GetHasMissionClassCompleted(TSubclassOf<UMissionBase> MissionClass) const;

	/** @return Whether a mission of exactly this class has failed on this map; use the Blueprint class, not a parent. */
	UFUNCTION(BlueprintPure, Category = "Mission|OtherMissions")
	bool GetHasMissionClassFailed(TSubclassOf<UMissionBase> MissionClass) const;

	// When true (default) the mission completes itself once TrackingFunction / TrackActorsWithMiniMapProgress counts
	// every tracked actor. Turn it off for a stage whose graph plays lines and waits before calling OnMissionComplete.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Tracking")
	bool bCompleteMissionWhenTrackingDone = true;

	// Native twin of BP_OnTrackingReachedMaxCount for C++ mission classes; runs right before it.
	virtual void OnTrackingReachedMaxCountNative() {}

	// Every tracked actor is counted. Fires whether or not bCompleteMissionWhenTrackingDone completes the mission next.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|Tracking")
	void BP_OnTrackingReachedMaxCount();

	// Native twin of BP_OnOtherMissionEnded for C++ mission classes; runs right before it.
	virtual void OnOtherMissionEndedNative(TSubclassOf<UMissionBase> EndedMissionClass, const bool bCompleted) {}

	// Another mission completed or failed (e.g. the alarm stage failing), so this stage can react in its own event
	// graph without polling. Not sent to the mission that ended, nor before this mission's trigger fired.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|OtherMissions")
	void BP_OnOtherMissionEnded(TSubclassOf<UMissionBase> EndedMissionClass, const bool bCompleted);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	AMissionManager* GetMissionManagerChecked() const;
	
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	bool GetIsMissionComplete() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	TArray<FTrainingOption> GetTrainingOptionsDifficultyAdjusted(TArray<FTrainingOption> EasyOptions,
	                                                             TArray<FTrainingOption> NormalOptions,
	                                                             TArray<FTrainingOption> HardOptions,
	                                                             TArray<FTrainingOption> BrutalOptions,
	                                                             TArray<FTrainingOption> IronmanOptions) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	ERTSFaction GetPlayerFaction() const;

	// Only creates if the current game difficulty is at least the minimal difficulty specified.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	bool CreateSingleAttackMoveDifficultyConditional(
		ERTSGameDifficulty MinimalDifficulty,
		TArray<FVector> SpawnLocations,
		TArray<FTrainingOption> TrainingOptions,
		TArray<FVector> WayPoints,
		FRotator FinalRotation = FRotator::ZeroRotator,
		const int32 MaxFormationWidth = 2,
		float TimeTillWave = 0.f,
		const float FormationOffsetMultiplier = 1.f,
		const float HelpOffsetRadiusMltMax = 1.5,
		const float HelpOffsetRadiusMltMin = 1.2,
		const float MaxAttackTimeBeforeAdvancingToNextWayPoint = 0.f,
		const int32 MaxTriesFindNavPointForHelpOffset = 3,
		const float ProjectionScale = 1.f);

	/**
	 * @brief Creates a random patrol with attack-move support only when the current difficulty meets the threshold.
	 * @param MinimalDifficulty Minimal required difficulty level for spawning the patrol.
	 * @param SpawnLocations Spawn positions used to create patrol units.
	 * @param TrainingOptions Unit options that can be spawned at each spawn location.
	 * @param PatrolPoints Patrol points picked at random after each guard cycle.
	 * @param OverrideFirstPatrolPointIndex Optional first patrol point index override.
	 * @param AmountIterationsAtPatrolPoint Number of guard iterations per patrol point.
	 * @param GuardTimePerPatrolPointIteration Delay between guard iterations.
	 * @param GuardSphereRadius Radius used when sampling guard offsets.
	 * @param MaxFormationWidth Formation width used by the spawned patrol units.
	 * @param TimeTillPatrol Delay before patrol starts.
	 * @param FormationOffsetMultiplier Formation offset multiplier.
	 * @param HelpOffsetRadiusMltMax Max support offset multiplier used by attack-move assistance.
	 * @param HelpOffsetRadiusMltMin Min support offset multiplier used by attack-move assistance.
	 * @param MaxAttackTimeBeforeAdvancingToNextWayPoint Max combat linger time before patrol advances.
	 * @param MaxTriesFindNavPointForHelpOffset Max attempts for support nav projections.
	 * @param ProjectionScale Nav projection scale used by assist logic.
	 * @return True when the patrol request is submitted to the enemy controller.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	bool CreateSingleRandomPatrolWithAttackMoveDifficultyConditional(
		ERTSGameDifficulty MinimalDifficulty,
		TArray<FVector> SpawnLocations,
		TArray<FTrainingOption> TrainingOptions,
		TArray<FVector> PatrolPoints,
		const int32 OverrideFirstPatrolPointIndex = -1,
		const int32 AmountIterationsAtPatrolPoint = 3,
		const float GuardTimePerPatrolPointIteration = 2.f,
		const float GuardSphereRadius = 600.f,
		const int32 MaxFormationWidth = 2,
		float TimeTillPatrol = 0.f,
		const float FormationOffsetMultiplier = 1.f,
		const float HelpOffsetRadiusMltMax = 1.5f,
		const float HelpOffsetRadiusMltMin = 1.2f,
		const float MaxAttackTimeBeforeAdvancingToNextWayPoint = 0.f,
		const int32 MaxTriesFindNavPointForHelpOffset = 3,
		const float ProjectionScale = 1.f);


	UFUNCTION(BlueprintCallable, NotBlueprintable)
	FRTSGameDifficulty GetGameDifficulty() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	int32 GetGameDifficultyPercentage() const;
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	int32 GetGameDifficultyPercentageDividedBy(const int32 Divisor = 2) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	bool GetIsGameDifficultyNormalOrHigher() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	bool GetIsGameDifficultyHardOrHigher() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	bool GetIsGameDifficultyBrutalOrHigher() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	bool GetIsGameDifficultyIronMan() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	bool GetIsDifficultyAtLeast(const ERTSGameDifficulty DifficultyLevel) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission")
	void CallbackOnEnemyUnitsDestroyed(
		const EEnemyUnitQueryType EnemyUnitQueryType,
		const int32 ID);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	int32 DoesPlayerHaveAnySquadsOfType(const TArray<ESquadSubtype>& SquadTypes) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	int32 DoesPlayerHaveAnyTankMastersOfType(const TArray<ETankSubtype>& TankTypes) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	int32 DoesPlayerHaveAnyBuildingExpansionsOfType(const TArray<EBuildingExpansionType>& BuildingExpansionTypes) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	int32 DoesPlayerHaveAnyAircraftMastersOfType(const TArray<EAircraftSubtype>& AircraftTypes) const;

	/**
	 * @brief Tutorials: from now on the player can only train these options; every other option shows as locked by
	 * the mission until AllowPlayerTrainingOptions adds it or ClearPlayerTrainingRestriction ends the restriction.
	 * @param AllowedOptions Options that stay trainable (also field defenses, they train from the same menu).
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Training")
	void RestrictPlayerTrainingTo(const TArray<FTrainingOption>& AllowedOptions);

	// Adds options to an active restriction (RestrictPlayerTrainingTo); does nothing without one.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Training")
	void AllowPlayerTrainingOptions(const TArray<FTrainingOption>& OptionsToAllow);

	/** @brief Ends the tutorial's locks and highlights: training and building expansion restrictions alike. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Training")
	void ClearPlayerTrainingRestriction();

	/**
	 * @brief Tutorials: pulses the training buttons of these options in gold until the player clicks them (the tab
	 * too while the button is behind another one). Replaces the previous training highlights.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Training")
	void HighlightPlayerTrainingOptions(const TArray<FTrainingOption>& Options);

	/**
	 * @brief Tutorials: pulses the empty expansion slots of buildings of this type and these entries in the
	 * expansion list in gold until the player picks the entry.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Training")
	void HighlightPlayerBuildingExpansions(const ENomadicSubtype Owner,
	                                       const TArray<EBuildingExpansionType>& Types);

	/**
	 * @brief Tutorials: the player's buildings of this type can only expand with these until
	 * ClearPlayerTrainingRestriction.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Training")
	void RestrictPlayerBuildingExpansionsTo(const ENomadicSubtype Owner,
	                                        const TArray<EBuildingExpansionType>& AllowedTypes);

	/**
	 * @brief Puts a golden ring around the player's built converters of these types that are switched off, and
	 * pulses their switch-on button, until the player switches conversion on.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Training")
	void HighlightPlayerResourceConverters(const TArray<EBuildingExpansionType>& ConverterTypes,
	                                       UMaterialInterface* RingMaterial);

	/**
	 * @brief Multi-step missions (tutorials) change their objective while they run: sets the widget title and
	 * description and refreshes the mission widget when it is shown.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Widget")
	void SetMissionObjectiveText(const FText& Title, const FText& Description);

	/**
	 * @brief Takes the objective plate off the mission panel while the stage keeps running, or puts it back with the
	 * new-objective sound. Berlin's "Stop the runners" plate is gone while nobody flees and returns with a new runner.
	 * Repeated calls with the same value do nothing; set the text first so a returning plate shows it at once.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Widget")
	void SetObjectivePlateShown(const bool bShow);

	/** @return False while SetObjectivePlateShown(false) keeps the plate off the panel. */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|Widget")
	bool GetIsObjectivePlateShown() const { return not bM_IsObjectivePlateReleased; }

	/** @return The player's nomadics of this subtype, trucks and buildings alike (trained ones included). */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	TArray<ANomadicVehicle*> GetPlayerNomadicsOfType(const ENomadicSubtype NomadicSubtype) const;

	/** @return True once the nomadic stands as a finished building (not a truck, not still unfolding). */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|Units")
	bool GetIsNomadicDeployedAsBuilding(const ANomadicVehicle* NomadicVehicle) const;

	/**
	 * @return Player building expansions of these types that are fully built; unlike
	 * DoesPlayerHaveAnyBuildingExpansionsOfType it skips ones still being placed or constructed.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	int32 GetPlayerBuiltBuildingExpansionCountOfTypes(const TArray<EBuildingExpansionType>& BuildingExpansionTypes) const;

	/**
	 * @brief Uses the mission manager as world context so mission blueprints can register fixed minimap icons safely.
	 * @param IconId Stable ID used to remove or swap this icon later.
	 * @param IconType Data asset key deciding which custom texture and size to draw.
	 * @param WorldLocation World-space location represented by this icon.
	 * @param WorldRotation World-space rotation projected onto minimap 2D space for this icon.
	 * @param TextPayload Optional text rendered at the same minimap location as the icon.
	 * @return The added ID on success; NAME_None if the icon could not be added.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|MiniMap",
		meta = (AdvancedDisplay = "TextPayload"))
	FName AddCustomMiniMapIcon(const FName IconId,
	                           const EMinimapIconType IconType,
	                           const FVector WorldLocation,
	                           const FRotator WorldRotation,
	                           const FMinimapIconTextPayload TextPayload);

	/**
	 * @brief Uses the mission manager as world context so mission blueprints can register actor-following icons safely.
	 * @param IconId Stable ID used to remove or swap this icon later.
	 * @param IconType Data asset key deciding which custom texture and size to draw.
	 * @param WorldLocation Initial world-space location cached before the actor location is refreshed.
	 * @param AttachedActor Actor whose location and optionally rotation drives this icon until it becomes invalid.
	 * @param StaticWorldRotation Rotation used when the icon should not follow actor rotation.
	 * @param bUseStaticRotation True when the supplied static rotation should be used at all times.
	 * @param TextPayload Optional text rendered at the same actor-driven minimap location as the icon.
	 * @return The added ID on success; NAME_None if the icon could not be added.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|MiniMap",
		meta = (AdvancedDisplay = "TextPayload"))
	FName AddCustomMiniMapIconAttachedToActor(const FName IconId,
	                                          const EMinimapIconType IconType,
	                                          const FVector WorldLocation,
	                                          AActor* AttachedActor,
	                                          const FRotator StaticWorldRotation,
	                                          const bool bUseStaticRotation,
	                                          const FMinimapIconTextPayload TextPayload);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|MiniMap")
	bool RemoveCustomMiniMapIcon(const FName IconId);

	/**
	 * @brief Shows a circle with "Reinforcements" written in it on the minimap and tactical map.
	 * @param WorldLocation World location the circle is placed at on the map.
	 * @param DurationSeconds Real seconds the circle stays on the map (RTSReinforcementsPingConstants default).
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|MiniMap")
	void ShowReinforcementsOnMiniMap(const FVector WorldLocation, const float DurationSeconds = 5.f);

	/**
	 * @brief Lights up a route on the minimap and tactical map: the line grows from the first to the last point, stays
	 * and is wiped away towards its end (AEnemyConvoyRoute does this at each convoy launch, about 10 s in all).
	 * @param WorldPoints The route in world space, start to end (Z is ignored).
	 * @param DrawSeconds Real seconds the line takes to grow from start to end; 0 shows it whole at once.
	 * @param HoldSeconds Real seconds the full line stays afterwards; then it is wiped away towards its end over
	 * RTSMiniMapRouteHighlightConstants::DefaultEraseSeconds.
	 * @param Color Line colour; alpha scales the whole line.
	 * @param Thickness Line thickness in minimap pixels (the tactical map draws it thicker).
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|MiniMap")
	void ShowRouteOnMiniMap(const TArray<FVector>& WorldPoints, const float DrawSeconds = 3.f,
	                        const float HoldSeconds = 2.f,
	                        const FLinearColor Color = FLinearColor(1.f, 0.45f, 0.08f, 1.f),
	                        const float Thickness = 3.f);

	/**
	 * @brief Build-up stages: once the player HQ stands, supply crates are parachuted next to it whenever the player
	 * stays unable to pay for the PlayerResourceSafetyNet purchases not owned yet (pinged on the minimap). Ends by
	 * itself when all are owned or this mission ends.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Resource Safety Net")
	void StartPlayerResourceSafetyNet();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Resource Safety Net")
	void StopPlayerResourceSafetyNet();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|MiniMap")
	bool SwapCustomMiniMapIcon(const FName IconId, const EMinimapIconType NewIconType);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	AEnemyController* GetEnemyControllerChecked() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	UW_Mission* GetMissionWidgetChecked() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Sounds")
	void PlaySound2D(USoundBase* SoundToPlay) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Sounds")
	void PlayPortrait(ERTSPortraitTypes PortraitType, USoundBase* VoiceLine) const;

	/**
	 * @brief Relays a persistent command-vehicle low-health warning setup to the mission manager.
	 * @param HealthPercentageTrigger Health fraction below which warnings may trigger.
	 * @param TimeBetweenTriggers Minimum seconds between warnings while health remains below the threshold.
	 * @param PortraitSettings Optional portrait and shuffled voice-line cycle.
	 * @param OneShotVFX Optional Niagara one-shot attached to the command vehicle.
	 * @param CommanderOffset Relative offset shared by the one-shot sound and VFX.
	 * @param VFXScale Relative scale applied to the Niagara one-shot.
	 * @param OneShotSound Optional spatial sound attached to the command vehicle.
	 * @param SoundAttenuation Optional attenuation settings for OneShotSound.
	 * @param SoundConcurrency Optional concurrency settings for OneShotSound.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Command Vehicle Warning")
	void StartCommandVehicleWarningSystem(
		float HealthPercentageTrigger,
		float TimeBetweenTriggers,
		const FMissionCommandVehicleWarningPortraitSettings& PortraitSettings,
		UNiagaraSystem* OneShotVFX,
		FVector CommanderOffset,
		FVector VFXScale,
		USoundBase* OneShotSound,
		USoundAttenuation* SoundAttenuation,
		USoundConcurrency* SoundConcurrency);

	/** Stops the manager-owned command-vehicle warning session and removes any active temporary effects. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Command Vehicle Warning")
	void StopCommandVehicleWarningSystem();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Sounds")
	void PlayPlayerAnnouncerLine(EAnnouncerVoiceLineType AnnouncerLineType) const;

	/**
	 * @brief Pauses the game with the vehicle info takeover of a prefab from the vehicle library
	 * (GameUI/InfoTakeover/DT_VehicleInfoTakeovers), so one write-up can be reused in any mission.
	 * @param Vehicle The vehicle to introduce; its weapons and armour are read off it.
	 * @param LibraryEntry Row of the library to show.
	 * @return False when the player turned info takeovers off or the vehicle or row is missing. Waits in a queue
	 * while another takeover or a cinematic holds the screen.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Info Takeover")
	bool ShowVehicleInfoTakeover(ATankMaster* Vehicle,
	                             UPARAM(meta = (GetOptions = "GetVehicleInfoTakeoverNames")) FName LibraryEntry);

	/**
	 * @brief As ShowVehicleInfoTakeover with the text written on the node instead of in the library.
	 * @param Vehicle The vehicle to introduce; its weapons and armour are read off it.
	 * @param Info Description, production year ("????" when fictional), and optional name and picture.
	 * @return False when the player turned info takeovers off or the vehicle is missing.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Info Takeover")
	bool ShowCustomVehicleInfoTakeover(ATankMaster* Vehicle, const FVehicleInfoTakeoverEntry& Info);

	// Options of the LibraryEntry dropdown of ShowVehicleInfoTakeover; static so a graph pin can call it without a mission.
	UFUNCTION()
	static TArray<FName> GetVehicleInfoTakeoverNames();

	/**
	 * @brief Pauses the game with the squad info takeover of a prefab from the squad library
	 * (GameUI/InfoTakeover/DT_SquadInfoTakeovers), so one write-up can be reused in any mission.
	 * @param Squad A squad controller or a solo infantry unit; its soldiers, health and weapons are read off it.
	 * @param LibraryEntry Row of the library to show.
	 * @return False when the player turned info takeovers off or the squad or row is missing. Waits in a queue
	 * while another takeover or a cinematic holds the screen.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Info Takeover")
	bool ShowSquadInfoTakeover(AActor* Squad,
	                           UPARAM(meta = (GetOptions = "GetSquadInfoTakeoverNames")) FName LibraryEntry);

	/**
	 * @brief As ShowSquadInfoTakeover with the text written on the node instead of in the library.
	 * @param Squad A squad controller or a solo infantry unit; its soldiers, health and weapons are read off it.
	 * @param Info Description, service year ("????" when fictional), and optional name and picture.
	 * @return False when the player turned info takeovers off or the squad is missing.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Info Takeover")
	bool ShowCustomSquadInfoTakeover(AActor* Squad, const FSquadInfoTakeoverEntry& Info);

	// Options of the LibraryEntry dropdown of ShowSquadInfoTakeover; static so a graph pin can call it without a mission.
	UFUNCTION()
	static TArray<FName> GetSquadInfoTakeoverNames();


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Cinematics")
	bool OnCinematicTakeOverFromMission(const bool bCinematicStarted) const;

	/**
	 * @brief Starts a managed mission cinematic takeover and plays the provided runtime sequence player.
	 * @param SequencePlayer Runtime playback instance that reports natural finish and external stop events.
	 * @param bAllowOptionalSkipping Whether to show the hold-to-skip widget and allow Space-based skipping.
	 * @param bStartedSuccessfully True when takeover state, completion tracking, and playback startup all initialized successfully.
	 * @return Session handle that later broadcasts the completion result, or nullptr when startup fails.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Cinematics")
	UMissionCinematicTakeOverSession* OnCinematicTakeOverWithSkipping(
		UMovieSceneSequencePlayer* SequencePlayer,
		const bool bAllowOptionalSkipping,
		bool& bStartedSuccessfully);

	// Temporary voiceline volume while mission cinematic takeover is active.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cinematics|Audio")
	float M_CinematicTakeOverVoicelinesVolume = RTSGameUserSettingsRanges::DefaultVolume;

	// Temporary VFX/SFX volume while mission cinematic takeover is active.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cinematics|Audio")
	float M_CinematicTakeOverVfxVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void AddArchiveItem(const ERTSArchiveItem ItemType, const FTrainingOption OptionalUnit = FTrainingOption(),
	                    const int32 SortingPriority = 0, const float NotificationTime = 20) const;

	/**
	 * @brief Adds an archive entry with its own title, text and image (lore found in a mission, e.g. the Demeter pod),
	 * where AddArchiveItem only takes the fixed DT_ArchiveItem rows.
	 * @param Content Title, rich-text description, optional image and archive tab (SortType).
	 * @param SortingPriority Higher sorts first in its tab.
	 * @param NotificationTime Seconds the "new archive entry" notification shows.
	 */
	// BlueprintPure=false: a const BlueprintCallable is otherwise a pure node, which never runs without an output.
	UFUNCTION(BlueprintCallable, BlueprintPure = false, NotBlueprintable, Category = "Mission|Archive",
		meta = (AutoCreateRefTerm = "Content"))
	void AddCustomArchiveItem(const FArchiveCustomContent& Content, const int32 SortingPriority = 0,
	                          const float NotificationTime = 20) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="FindUnits")
	AActor* FindActorInRange(
		const FVector Location,
		const float Range,
		const TSubclassOf<AActor> ActorClasses,
		const bool bFindClosest = false, const bool bFindPlayerUnits = true);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallbackOnDestructibleCollapse(ADestructableEnvActor* ActorToTrackWhenCollapse);

	/**
	 * @brief Enables optional mission title tracking and refreshes the mission widget title when progress changes.
	 * @param TrackingType Type of actor tracking to apply; NoTracking disables tracking.
	 * @param ActorsToTrack Source actors used for tracking. Max count equals the original array length.
	 * @param ValidityCheckInterval Optional backup poll interval; values <= 0 disable the timer.
	 * @param Prefix Optional text rendered before the rich count block.
	 * @param Partitive Separator inserted between current and max count.
	 * @param Postfix Optional text rendered after the rich count block.
	 * @param RichCountType Rich-text style applied to the count section.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Tracking")
	void TrackingFunction(const EMissionTrackingType TrackingType,
	                      const TArray<AActor*>& ActorsToTrack,
	                      const float ValidityCheckInterval,
	                      const FString& Prefix,
	                      const FString& Partitive,
	                      const FString& Postfix,
	                      const ERTSRichText RichCountType);

	/**
	 * @brief Starts regular mission tracking and mirrors its shared progress over every remaining actor on the minimap.
	 * @param TrackingType Completion event used for each supplied actor.
	 * @param ActorsToTrack Source actors used by both regular and minimap tracking.
	 * @param ValidityCheckInterval Optional backup poll interval; values <= 0 disable the timer.
	 * @param Prefix Optional mission-title text rendered before the rich count block.
	 * @param Partitive Separator used between current and maximum count in both displays.
	 * @param Postfix Optional mission-title text rendered after the rich count block.
	 * @param RichCountType Rich-text style applied to the mission widget count.
	 * @param MiniMapTextSizePixels Slate font size used for actor-attached minimap progress.
	 * @param MiniMapTextColor Tint applied to actor-attached minimap progress.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Tracking")
	void TrackActorsWithMiniMapProgress(const EMissionTrackingType TrackingType,
	                                    const TArray<AActor*>& ActorsToTrack,
	                                    const float ValidityCheckInterval,
	                                    const FString& Prefix,
	                                    const FString& Partitive,
	                                    const FString& Postfix,
	                                    const ERTSRichText RichCountType,
	                                    const float MiniMapTextSizePixels = 14.0f,
	                                    const FLinearColor MiniMapTextColor = FLinearColor::White);

	/**
	 * @brief Shows the units on the minimap as one group, like a survival wave: a chevron along the group's heading
	 * plus a badge at the centroid of its living units. When the last unit is gone the icons go and
	 * BP_OnUnitGroupDefeated fires with GroupId, so a mission can complete on it without any objective text.
	 * @param GroupId Mission-chosen ID of the group; tracking the same ID again replaces that group.
	 * @param Units The group's units (invalid entries are skipped; with none valid the group is defeated at once).
	 * @param HeadingTarget Where the group heads; its first heading points there until it has moved.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|MiniMap")
	void TrackUnitGroupOnMiniMap(const FName GroupId, const TArray<AActor*>& Units, const FVector HeadingTarget);

	/**
	 * @brief TrackUnitGroupOnMiniMap with other icons than the survival wave chevron and skull badge.
	 * @param HeadingIcon Turned to the group's heading; None draws none.
	 * @param BadgeIcon Drawn upright at the group's centre; None draws none.
	 */
	void TrackUnitGroupOnMiniMapWithIcons(const FName GroupId, const TArray<AActor*>& Units,
	                                      const FVector HeadingTarget, const EMinimapIconType HeadingIcon,
	                                      const EMinimapIconType BadgeIcon);

	/** @return How many unit groups (TrackUnitGroupOnMiniMap) still have living units. */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|MiniMap")
	int32 GetTrackedUnitGroupCount() const { return M_UnitGroupMarkers.Num(); }

	/**
	 * @return The group's minimap marker location (the centroid of its living units); ZeroVector when the group is
	 * not tracked (never was, or its last unit is gone).
	 */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|MiniMap")
	FVector GetUnitGroupMarkerLocation(const FName GroupId) const;

	// The last unit of a group from TrackUnitGroupOnMiniMap is gone; its minimap marker was removed.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|MiniMap")
	void BP_OnUnitGroupDefeated(const FName GroupId);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackDestructibleCollapse(ADestructableEnvActor* ActorCollapsed);

	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|Tracking")
	void BP_OnTrackedActorInvalidated(AActor* TrackedActor, int32 TrackingIndex, int32 CurrentCount, int32 MaxCount);

	/**
	 * @brief Observes cargo entry so missions can react to enemies occupying important buildings.
	 * @param BuildingsToTrack Actors whose cargo components should be observed as one shared tracker.
	 * @param HowOftenTrigger Number of enemy entries allowed before all registrations are removed.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Tracking")
	void OnEnemyInBuilding(const TArray<AActor*>& BuildingsToTrack, const int32 HowOftenTrigger);

	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|Tracking")
	void BP_OnEnemyEnteredBuilding(AActor* Building);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallbackOnScavengableObjectScavenged(AScavengeableObject* ScavengableObject);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackScavengableObjectScavenged(AScavengeableObject* ScavengableObject);

	/**
	 * @brief To be able to execute logic when a specific nomadic vehicle converts to building or to truck state.
	 * @param NomadicVehicle The nomadic vehicle to track the behavior of. 
	 * @param bCallBackOnBuildingConversion Whether to call back when the vehicle converts to building or the other way around.
	 * if true the callback will be called when the vehicle converts to building. False otherwise.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallbackOnNomadicVehicle(ANomadicVehicle* NomadicVehicle, const bool bCallBackOnBuildingConversion);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackNomadicVehicle(ANomadicVehicle* NomadicVehicle, const bool bCallBackOnBuildingConversion);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallbackOnTankDies(ATankMaster* Tank);

	/**
	 * @brief Spawns an inert actor on a tank and removes it when the tank dies while preserving the normal death callback.
	 * @param AttachmentRules Transform rules used when attaching the spawned actor to the tank.
	 * @param ActorClassToAttach Actor class to spawn at the tank location and attach.
	 * @param Tank Tank whose death should trigger the existing mission callback and attached actor cleanup.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallbackOnTankDiesAndAttach(
		const FMissionAttachmentTransformRules& AttachmentRules,
		const TSubclassOf<AActor> ActorClassToAttach,
		ATankMaster* Tank);
	
	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackTankDies(ATankMaster* Tank);

	/**
	 * @brief Lets a mission react once when a team-weapon squad can no longer operate its tracked weapon.
	 * @param TeamWeaponSquad Squad to observe for insufficient crew or loss of its controlled weapon actor.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallbackOnSquadTWAbandonedOrLostWeapon(ATeamWeaponController* TeamWeaponSquad);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallbackSquadTWAbandonedOrLostWeapon(ATeamWeaponController* TeamWeaponSquad);
	
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallbackOnBXPDies(ABuildingExpansion* BuildingExpansion);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackBXPDies(ABuildingExpansion* Tank);
	

	

	// Sets a timer to digin the provided vehicle; calls BP_OnCallBackTankDigin with the ID and Tank when finished.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void DiginFortifyVehicleOverTime(
		ATankMaster* Tank, const float TimeTillStartDigIn = 5,
		const int32 ID = 0);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackTankDigIn(ATankMaster* Tank, const int32 ID);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallBackOnPickUpWeapon(ASquadController* SquadController);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackSquadPickupWeapon(ASquadController* SquadController);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RegisterCallBackOnAbilityOnCoolDown(const EAbilityID AbilityId, int32 CustomType, TScriptInterface<ICommands> Commands);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackAbilityUsed(const EAbilityID AbilityId, const int32 SubType, const TScriptInterface<ICommands>& Commands);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCallBackEnemyActorsDestroyed(const int32 ID, const EEnemyUnitQueryType EnemyUnitQueryType);

	/**
	 * @brief Spawns a sphere trigger via mission manager so callback ownership and cleanup stay centralized.
	 * @param Location World location for the spawned trigger actor.
	 * @param Rotation World rotation for the spawned trigger actor.
	 * @param Scale Shape scale applied to the trigger collision component.
	 * @param TriggerOverlapLogic Overlap channel filter for player/enemy trigger behavior.
	 * @param DelayBetweenCallbacks Minimum time between callback executions for this trigger.
	 * @param MaxCallbacks Maximum callbacks before destroy, negative for infinite callbacks.
	 * @param TriggerId Mission-defined callback identifier.
	 * @return Spawned trigger actor or nullptr when creation failed.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|TriggerArea")
	ATriggerArea* CreateTriggerAreaSphere(const FVector& Location,
	                                      const FRotator& Rotation,
	                                      const FVector& Scale,
	                                      const ETriggerOverlapLogic TriggerOverlapLogic,
	                                      const float DelayBetweenCallbacks,
	                                      const int32 MaxCallbacks,
	                                      const int32 TriggerId);

	/**
	 * @brief Spawns a rectangle trigger via mission manager so callback ownership and cleanup stay centralized.
	 * @param Location World location for the spawned trigger actor.
	 * @param Rotation World rotation for the spawned trigger actor.
	 * @param Scale Shape scale applied to the trigger collision component.
	 * @param TriggerOverlapLogic Overlap channel filter for player/enemy trigger behavior.
	 * @param DelayBetweenCallbacks Minimum time between callback executions for this trigger.
	 * @param MaxCallbacks Maximum callbacks before destroy, negative for infinite callbacks.
	 * @param TriggerId Mission-defined callback identifier.
	 * @return Spawned trigger actor or nullptr when creation failed.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|TriggerArea")
	ATriggerArea* CreateTriggerAreaRectangle(const FVector& Location,
	                                         const FRotator& Rotation,
	                                         const FVector& Scale,
	                                         const ETriggerOverlapLogic TriggerOverlapLogic,
	                                         const float DelayBetweenCallbacks,
	                                         const int32 MaxCallbacks,
	                                         const int32 TriggerId);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|TriggerArea")
	void RemoveTriggerAreasById(const int32 TriggerId);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|TriggerArea")
	void RemoveAllTriggerAreas();


	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnTriggerAreaCallback(AActor* OverlappingActor, const int32 TriggerID, ATriggerArea* TriggerVolume);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Mission")
	void DestroyActorsInRange(
		float Range,
		const TArray<TSubclassOf<AActor>>& ActorClasses,
		const FVector& Location);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Enemy AI")
	void StartEnemyStrategicAIThinking();

	virtual auto OnMissionStart() -> void;

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnMissionStart();

	// Native twin of BP_OnMissionStart for C++ mission classes: runs right before it, once the mission really starts
	// (after its trigger, with the mission widget set up).
	virtual void OnMissionStartedNative() {}

	// Native twin of BP_OnCameraTourFinished for C++ mission classes; runs right before it.
	virtual void OnCameraTourFinishedNative(const int32 ID, const bool bWasShown) {}

	// Native twin of BP_OnCameraTourShotStarted; runs right before it.
	virtual void OnCameraTourShotStartedNative(const int32 ID, const int32 ShotIndex) {}

	// Called by cpp function in base do NOT CALL DIRECTLY.
	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnMissionComplete();

	// Called by cpp function in base do NOT CALL DIRECTLY.
	// For specific mission logic when the mission is failed.
	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnMissionFailed();

	// Called by cpp function in base do NOT CALL DIRECTLY.
	// For any cleanup of objects on the map spawned by the mission.
	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnMissionCleanUp();

	UPROPERTY(BlueprintReadWrite)
	FMissionState MissionState;

	void DebugMission(const FString& Message) const;
	bool GetIsValidMissionManager() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "SpawnCreateActor")
	void AsyncSpawnActor(const FTrainingOption& TrainingOption, const int32 ID, AActor*
	                     SpawnPointActor);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "SpawnCreateActor")
	void AsyncSpawnActorAtLocation(const FTrainingOption& TrainingOption, const int32 ID, const FVector SpawnLocation,
	                               const FRotator Rotation);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "SpawnCreateActor")
	void AsyncSpawnActorAtLocationWithDelay(const FTrainingOption& TrainingOption, const int32 ID,
	                                        const FVector SpawnLocation, const FRotator Rotation,
	                                        const float Delay);

	/**
	 * @brief Spawns one unit asynchronously and applies startup behaviours and orders once the unit is fully ready.
	 * @param TrainingOption Training option used by the async spawner.
	 * @param ID Mission callback id forwarded to BP_OnAsyncSpawnComplete.
	 * @param SpawnLocation World location used for the actor spawn.
	 * @param Rotation Rotation applied after spawn callback resolves.
	 * @param BehavioursToApply Optional behaviour classes added on the spawned actor behaviour component.
	 * @param CommandQueue Orders executed in sequence; first order resets queue, remaining orders append.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "SpawnCreateActor")
	void AsyncSpawnActorAtLocationWithQueue(const FTrainingOption& TrainingOption, const int32 ID,
	                                        const FVector SpawnLocation, const FRotator Rotation,
	                                        const TArray<TSubclassOf<class UBehaviour>>& BehavioursToApply,
	                                        const TArray<FMissionSpawnCommandQueueOrder>& CommandQueue);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerCommandVehicle(const FVector SpawnLocation, const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerSpecialArmoredCar(const FVector SpawnLocation, const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerGerArmoredCar250_251Mortar(const FVector SpawnLocation, const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerArmoredCarTankDestroyer_250_37mm_251_75mm(
		const FVector SpawnLocation,
		const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerLightMediumTank_PZIII_J_Or_PZIV_F1(const FVector SpawnLocation, const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerMediumTank_IIIM_Or_PZIVRockets(const FVector SpawnLocation, const FRotator SpawnRotation);
	
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerPZIIIAAOrPZ38Rail(const FVector SpawnLocation, const FRotator SpawnRotation);
	
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerJaguarOrPzIVG(const FVector SpawnLocation, const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerGerMediumTankDestroyer_StugIII_OrMarder(
		const FVector SpawnLocation,
		const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerFlak88_Or_PanzerIV_Rail(const FVector SpawnLocation, const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerLightTankDestroyer_PZjager_PzJagerLaser(
		const FVector SpawnLocation,
		const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerHeavyTank_Tiger_Panther(const FVector SpawnLocation, const FRotator SpawnRotation);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnPlayerAdvancedHeavyTank_TigerII_PantherII(
		const FVector SpawnLocation,
		const FRotator SpawnRotation);

	/**
	 * @brief Spawns a tank and team-weapon squad asynchronously and links tow once both are ready.
	 * @param TankSubtype Tank subtype used for the towing vehicle spawn.
	 * @param SquadSubtype Squad subtype expected to be a team weapon controller.
	 * @param SpawnLocation Spawn location for the tank; team weapon squad spawns behind this location.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnTowedTeamWeapon(const ETankSubtype TankSubtype, const ESquadSubtype SquadSubtype,
	                          const FVector SpawnLocation);

	/**
	 * @brief Drives the player's start force along a road, e.g. up to the base in an arrival cinematic. Each unit gets
	 * the route as queued moves; at the last point the units fan out in rows of three across the road.
	 * @param GatherCentre Player vehicles and squads within GatherRadius of it are ordered.
	 * @param GatherRadius Radius around GatherCentre (cm).
	 * @param Route Waypoints in driving order; the last one is where the column ends up.
	 * @param EndSpacing Distance between the units around the last point (cm).
	 * @return How many units were ordered; 0 when none stood near GatherCentre or the route is empty.
	 */
	/**
	 * @brief A small mission reward: adds the resource straight to the player's stock (up to their storage) and shows
	 * how much arrived as a notification.
	 * @param Resource The resource to add.
	 * @param Amount How much to add.
	 * @return False when the player's storage could not take all of it (or there is no resource manager).
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Resources")
	bool GivePlayerResources(const ERTSResourceType Resource, const int32 Amount);

	/** @return True once the player's deck units (and the HQ) have spawned; a start without a deck counts too. */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|Units")
	bool GetHasPlayerProfileLoaded() const;

	/**
	 * @brief Starts the map's opening arrival force instead of the profile's start units (map RTS_PLayerStart with
	 * DoNotLoadProfileUnits): the HQ spawns and deploys at once, the faction's columns drive in to the HQ
	 * (UMissionArrivalForceSubsystem). Once per world.
	 * @param ArrivalForce HQ spot, entry points and the units per faction.
	 * @return False when it could not start.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	bool StartArrivalForce(UMissionArrivalForceData* ArrivalForce);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Units")
	int32 MovePlayerUnitsAlongRoute(const FVector GatherCentre, const float GatherRadius,
	                                const TArray<FVector>& Route, const float EndSpacing = 800.f);

	/**
	 * @brief Spawns vehicle + squad, waits for squad load and cargo entry, then optionally orders vehicle move.
	 * @param TankSubtype Vehicle subtype that is expected to contain a cargo component.
	 * @param SquadSubtype Squad subtype to board into the vehicle.
	 * @param SpawnLocation World location used for the vehicle spawn.
	 * @param SpawnRotation Rotation applied to both spawned actors.
	 * @param MoveLocationAfterEnter Optional move location issued after cargo entry; ignored when zero vector.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnCargoSquadWithVehicle(const ETankSubtype TankSubtype, const ESquadSubtype SquadSubtype,
	                                const FVector SpawnLocation, const FRotator SpawnRotation,
	                                const FVector MoveLocationAfterEnter = FVector::ZeroVector);

	/**
	 * @brief Resolves and spawns seeded choice groups through the mission manager for BP-authored map setups.
	 * @param SeededChoicesArray Groups containing deterministic spawn choices keyed by campaign generation seed.
	 * @param ID Mission-defined callback id forwarded when the seeded spawn batch is fully complete.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnSeededChoiceGroups(const TArray<FSeededChoices>& SeededChoicesArray, const int32 ID);

	/**
	 * @brief Repositions an actor to a deterministically selected location using the seeded choice-group algorithm.
	 * @param ActorToPlace Actor that should be moved to one of the candidate locations.
	 * @param CandidateLocations Candidate world locations to pick from.
	 * @param GroupIndex Optional seeded group index salt; use distinct values for independent deterministic picks.
	 * @return True when a valid location was selected and applied to the actor.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	bool PlaceActorAtSeededLocation(AActor* ActorToPlace, const TArray<FVector>& CandidateLocations, const int32 GroupIndex = 0) const;

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnAsyncSpawnComplete(const FTrainingOption TrainingOption, AActor* SpawnedActor, const int32 ID);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnSeededChoiceGroupsSpawnComplete(const TArray<AActor*>& SpawnedActors, const int32 ID);

	/**
	 * @brief Flies a player nomadic truck in under a cargo plane on ropes, sets it down on the spot and builds it there
	 * at once, also outside the HQ build radius. A blue smoke beacon marks the spot until the truck is down.
	 * @param NomadicSubtype The nomadic to deliver.
	 * @param BuildLocation Where the building goes; the ground below it is used. Pick open, flat ground.
	 * @param BuildRotation Only the yaw is used.
	 * @param ID Handed back in BP_OnAirDeliveredNomadicLanded.
	 * @param bBuildOnLanding False only sets the truck down there, so the player deploys it (tutorials).
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|AirDelivery")
	void DeliverPlayerNomadicByCargoPlane(const ENomadicSubtype NomadicSubtype, const FVector BuildLocation,
	                                      const FRotator BuildRotation, const int32 ID = 0,
	                                      const bool bBuildOnLanding = true);

	/**
	 * @brief Brings the player HQ in by the Mammut glider of the super heavy drops: it lands, the HQ drives out to
	 * the spot and builds there at once. A blue smoke beacon marks the spot until the HQ is out.
	 * @param BuildLocation Where the HQ goes; the glider stops short of it. Pick open, flat ground.
	 * @param BuildRotation Only the yaw is used.
	 * @param GliderTouchdownLocation Where the glider touches down; it skids toward BuildLocation, so leave a long
	 * flat run between them. Zero: it comes in from the aircraft spawn side.
	 * @param ID Handed back in BP_OnAirDeliveredNomadicLanded and BP_OnAirDeliveredHQOutOfGlider.
	 * @param bBuildOnLanding False leaves the HQ truck where it drove out of the glider, so the player converts it
	 * (tutorials); BP_OnAirDeliveredHQOutOfGlider then fires once it stands there.
	 * @note Either way the HQ is registered as the player HQ the moment the glider releases it.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|AirDelivery")
	void DeliverPlayerHQByMammutGlider(const FVector BuildLocation, const FRotator BuildRotation,
	                                   const FVector GliderTouchdownLocation, const int32 ID = 0,
	                                   const bool bBuildOnLanding = true);

	// The truck is on the ground and has just been ordered to build (unless bBuildOnLanding was false); null when
	// the delivery failed. A glider HQ is still in the glider's nose at this point.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|AirDelivery")
	void BP_OnAirDeliveredNomadicLanded(ANomadicVehicle* NomadicVehicle, const ENomadicSubtype NomadicSubtype,
	                                    const int32 ID);

	// Glider HQ delivered with bBuildOnLanding false: the truck has driven out of the glider and stands idle (at most
	// 30 s after the release). Not fired when the HQ died on the way out.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|AirDelivery")
	void BP_OnAirDeliveredHQOutOfGlider(ANomadicVehicle* NomadicVehicle, const int32 ID);

	/**
	 * @brief Flies a player vehicle (a harvester, a tank) in under a cargo plane on ropes, like
	 * DeliverPlayerNomadicByCargoPlane, and sets it down on the spot. A blue smoke beacon marks the spot until it is down.
	 * @param VehicleSubtype The vehicle to deliver; the player's faction must have a class for it.
	 * @param DropLocation Where it is set down; the ground below it is used. Pick open, flat ground.
	 * @param DropRotation Only the yaw is used.
	 * @param ID Handed back in BP_OnAirDeliveredVehicleLanded.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|AirDelivery")
	void DeliverPlayerVehicleByCargoPlane(const ETankSubtype VehicleSubtype, const FVector DropLocation,
	                                      const FRotator DropRotation, const int32 ID = 0);

	/**
	 * @brief DeliverPlayerVehicleByCargoPlane for a training option, so a faction pick such as
	 * GetPlayerLightMediumTank_PZIII_J_Or_PZIV_F1 can be flown in straight from its node. Tanks only.
	 * @param Vehicle A tank training option (UNType_Tank); anything else is reported and ignored.
	 * @param DropLocation Where it is set down; the ground below it is used.
	 * @param DropRotation Only the yaw is used.
	 * @param ID Handed back in BP_OnAirDeliveredVehicleLanded.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|AirDelivery")
	void DeliverPlayerTrainingOptionByCargoPlane(const FTrainingOption& Vehicle, const FVector DropLocation,
	                                             const FRotator DropRotation, const int32 ID = 0);

	// The vehicle of DeliverPlayerVehicleByCargoPlane is on the ground; null when the delivery failed.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|AirDelivery")
	void BP_OnAirDeliveredVehicleLanded(ATankMaster* Vehicle, const ETankSubtype VehicleSubtype, const int32 ID);

	/**
	 * @brief Parachutes squads in beside the player's tanks (the tank nearest their centre, so a spread-out force still
	 * gets them on open, reachable ground), e.g. a repair crew before its field manual. Free, no ability card.
	 * @param Squads The squads to drop, one entry per squad.
	 * @param OnLanded Runs once every paratrooper is down (or the plane is lost); wire a custom event.
	 * @return False when the player has no living tank or nothing could be launched; OnLanded never runs then.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|AirDelivery")
	bool ParadropPlayerSquadsNearPlayerTanks(const TArray<ESquadSubtype>& Squads,
	                                         const FMissionScheduledCallback& OnLanded);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void MoveCamera(FMovePlayerCamera CameraMove);

	/**
	 * @brief Cinematic introduction of a place: the HUD hides, the player camera drifts (and optionally turns) while
	 * the location appears top centre and the date types out bottom left; then the HUD comes back.
	 * When a cinematic, info takeover, tech tree or archive holds the screen, or a MoveCamera move is still under way,
	 * the intro waits until that is over.
	 * Stops a playing portrait and mutes regular voice lines for its length, like a cinematic takeover.
	 * @param Location Large, top centre, in capitals (e.g. "Berlin").
	 * @param Date Typed bottom left (e.g. "21 April 1945").
	 * @param DriftAxis World axis the camera moves along.
	 * @param DriftDistance Units moved along DriftAxis over the whole intro; negative moves the other way. The move
	 * stops early at a camera boundary.
	 * @param DurationSeconds Real seconds the intro takes; the texts fade out at its end. Zero or less uses 7; it is
	 * lengthened when the texts would not have time to type out before the fade.
	 * @param bPanCamera Also turn the camera (PanSettings), an orbit around the point it looks at.
	 * @param PanSettings Turn angles and whether the camera turns back before the intro ends.
	 * @param ID Handed back in BP_OnLocationIntroFinished.
	 * @param LocationSubtitle Optional smaller line under the location.
	 * @param TimeOfDay Optional line typed under the date (e.g. "05:40 hrs").
	 * @param Presentation Cinema bars, fade from black, timings and sounds; the defaults are the tuned look.
	 * @return False when this mission already runs an intro (or the player camera is missing); BP_OnLocationIntroFinished
	 * then still fires next frame with bWasShown false, so a chain on it never stalls.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Camera",
		meta = (AdvancedDisplay = "ID,LocationSubtitle,TimeOfDay,Presentation", AutoCreateRefTerm =
			"Location,Date,PanSettings,LocationSubtitle,TimeOfDay,Presentation", CPP_Default_DriftAxis = "WorldX",
			CPP_Default_DriftDistance = "1500.000000", CPP_Default_DurationSeconds = "7.000000"))
	bool ShowLocationIntro(const FText& Location,
	                       const FText& Date,
	                       const ELocationIntroDriftAxis DriftAxis,
	                       const float DriftDistance,
	                       const float DurationSeconds,
	                       const bool bPanCamera,
	                       const FLocationIntroPanSettings& PanSettings,
	                       const int32 ID,
	                       const FText& LocationSubtitle,
	                       const FText& TimeOfDay,
	                       const FLocationIntroPresentation& Presentation);

	/** @return True from ShowLocationIntro until BP_OnLocationIntroFinished (waiting for the screen included). */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|Camera")
	bool GetIsLocationIntroPlaying() const;

	// Ends a running location intro early (HUD back, camera input back) without firing BP_OnLocationIntroFinished.
	void CancelActiveLocationIntro();

	// The location intro of ShowLocationIntro ended and the HUD is back. bWasShown is false when it never showed (the
	// screen stayed busy for 45 s, or another intro of this mission ran). Not fired when the intro is cut short by
	// the mission failing or by a cinematic started over it.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|Camera")
	void BP_OnLocationIntroFinished(const int32 ID, const bool bWasShown);

	/**
	 * @brief Plays a short in-map camera tour: the HUD hides, cinema bars slide in and the RTS camera moves through
	 * the shots (each one eases from its start to its end pose, with an optional caption bottom centre), then eases
	 * back to the player's own view and zoom and the HUD returns. Waits like ShowLocationIntro while the screen is
	 * busy (skipped after 45 s). Like any cinematic takeover it stops a playing portrait and mutes voice lines.
	 * @param Shots The shots in order; empty is refused.
	 * @param Settings Bars, the ease back to the player's view and an optional start sound.
	 * @param ID Handed back in BP_OnCameraTourFinished.
	 * @return False when the tour cannot run (no shots, no camera, a tour of this mission already runs);
	 * BP_OnCameraTourFinished then still fires next frame with bWasShown false.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Camera",
		meta = (AdvancedDisplay = "ID", AutoCreateRefTerm = "Settings"))
	bool PlayCameraTour(const TArray<FMissionCameraTourShot>& Shots, const FMissionCameraTourSettings& Settings,
	                    const int32 ID = 0);

	// Ends a running camera tour early (view, HUD and camera input back) without firing BP_OnCameraTourFinished.
	void CancelActiveCameraTour();

	/** @return True from PlayCameraTour until BP_OnCameraTourFinished (waiting for the screen included). */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|Camera")
	bool GetIsCameraTourPlaying() const;

	/** @return Index of the tour shot on screen, or -1 when no tour shot shows. */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Mission|Camera")
	int32 GetCameraTourShotIndex() const;

	// The camera tour of PlayCameraTour ended and the HUD is back. bWasShown is false when it never showed.
	// Not fired when the tour is cut short by the mission failing or being cleaned up.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|Camera")
	void BP_OnCameraTourFinished(const int32 ID, const bool bWasShown);

	// A shot of the camera tour of PlayCameraTour came on screen (0 = the first). Shots a skip jumps over never fire,
	// so anything the world needs (units released, gates opened) must also run from BP_OnCameraTourFinished.
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission|Camera")
	void BP_OnCameraTourShotStarted(const int32 ID, const int32 ShotIndex);

	/**
	 * @brief Lifts the fog of war for the player over a circle for a while, like a recon flight's vision bubble.
	 * @param Location Centre of the revealed circle (ground height is fine).
	 * @param Radius Radius in cm.
	 * @param Seconds How long the area stays revealed.
	 * @return The bubble actor (gone after Seconds), or nullptr when it could not spawn.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|FogOfWar")
	AActor* RevealAreaForSeconds(const FVector Location, const float Radius, const float Seconds);

	/**
	 * @brief Registers an additional camera blocking boundary through mission blueprint logic.
	 * @param BoundaryRegistrationParams Boundary registration payload forwarded to the player camera controller.
	 * @return True if the boundary registration succeeded.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Camera")
	bool RegisterCameraBoundary(const FCameraBoundaryRegistrationParams& BoundaryRegistrationParams);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Camera")
	bool RemoveCameraBoundaryById(FName BoundaryId);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Camera")
	void RemoveAllCameraBoundaries();

	/**
	 * @brief Depending on mission difficulty get mosin-ptrs squad
	 * @note Hard: large ptrs
	 * @note Brutal: RedHammer Ptrs
	 * @note IronMan: RedHammer Ptrs
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectSquadOnDifficultyAt() const;

	/**
	 * @brief Depending on mission difficulty get Hazmat engineers squad
	 * @note Hard: mosin squad
	 * @note Brutal: RedHammer 
	 * @note IronMan: RedHammer 
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectSquadOnDifficultyAntiInfantry() const;

	/**
	 * @brief Selects an early-war light tank pool that scales into guaranteed T-28 on top difficulties.
	 * @note NewToRTS: ba-12 or bt-7 or bt-7-4
	 * @note Normal: ba-14 or t-26 or bt-7-4
	 * @note Hard: ba-14 or t-70
	 * @note Brutal and IronMan: t-28
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectLightTankOnDifficulty() const;


	/**
	 * @brief Selects medium T-34 variants that progress from early 76 models to late upgrades.
	 * @note NewToRTS: t-34-76
	 * @note Normal: t-34-76-l or t-34e
	 * @note Hard: t-34-85
	 * @note Brutal and IronMan: t-34-85 or t-34-100
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectT34OnDifficulty() const;

	/**
	 * @brief Selects heavy armor options with stronger pools as mission difficulty increases.
	 * @note NewToRTS: kv-1 or t-28
	 * @note Normal: kv-1 or kv-1e
	 * @note Hard: kv-1e or kv-1 or is-1
	 * @note Brutal and IronMan: kv-2 or is-2 or kv-1-arc
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectHeavyOnDifficulty() const;

	/**
	 * @brief Selects tank destroyer options, increasing access to SU-100 and T-34-100 at higher tiers.
	 * @note NewToRTS: su-76
	 * @note Normal: su-85 or t-34-100
	 * @note Hard: su-85 or su-100 or t-34-100
	 * @note Brutal and IronMan: su-100 or t-34-100
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectTDOnDifficulty() const;

	/**
	 * @brief Selects late-game armor options with top-end super-heavy choices on highest difficulties.
	 * @note NewToRTS: is-1 or kv-1e
	 * @note Normal: kv-1-arc or is-2
	 * @note Hard: is-3
	 * @note Brutal and IronMan: is-3 or kv-5
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectSuperHeavyOnDifficulty() const;

	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectTankOptionPerDifficultySeeded(
		TArray<ETankSubtype> NewToRTSTypes,
		TArray<ETankSubtype> NormalDiffTypes,
		TArray<ETankSubtype> HardDiffTypes,
		TArray<ETankSubtype> BrutalAndIronManTypes) const;
	

	


	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectSquadOptionPerDifficultySeeded(
		TArray<ESquadSubtype> NewToRTSTypes,
		TArray<ESquadSubtype> NormalDiffTypes,
		TArray<ESquadSubtype> HardDiffTypes,
		TArray<ESquadSubtype> BrutalAndIronManTypes) const;

	/**
	 * @brief Picks one seeded training option from the difficulty-specific mix pools without requiring blueprint arrays.
	 * @param NewToRTSMix Options used for NewToRTS difficulty.
	 * @param NormalMix Options used for Normal difficulty.
	 * @param HardMix Options used for Hard difficulty.
	 * @param BrutalAndIronManMix Options used for Brutal and Ironman difficulties.
	 * @return Seeded option from the selected difficulty mix, or fallback when all slots are None.
	 */
	UFUNCTION(BlueprintPure, BlueprintCallable, NotBlueprintable, Category = "Seeded Selection")
	FTrainingOption SelectMixOptionPerDifficultySeeded(
		const FSeededDifficultyMixPool NewToRTSMix,
		const FSeededDifficultyMixPool NormalMix,
		const FSeededDifficultyMixPool HardMix,
		const FSeededDifficultyMixPool BrutalAndIronManMix
	) const;
private:
	UPROPERTY()
	TWeakObjectPtr<AMissionManager> M_MissionManager;

	// Used so mission cleanup can always cancel every task this mission created.
	UPROPERTY()
	TArray<int32> M_ScheduledTaskIds;

	// Berlin Arrival schedules the tower tour immediately after queuing the crater briefing.
	UPROPERTY(Transient)
	TObjectPtr<UW_HoldToSkip> M_BriefingPrompt;
	FMissionScheduledCallback M_AfterBriefing;
	int32 M_BriefingTaskID = INDEX_NONE;

	bool IsBerlinArrival() const;
	bool GetIsValidBriefingPrompt() const;
	void ShowBriefingPrompt();
	void ClearBriefingPrompt();

	UFUNCTION()
	void SkipBriefing();

	UFUNCTION()
	void FinishBriefing();

	FTimerHandle M_LoadToStartTimerHandle;

	void CleanUp_TimerHandles(const UWorld* World);

	UPROPERTY()
	TWeakObjectPtr<UW_Mission> M_MissionWidget;

	// Set by SetObjectivePlateShown(false): the stage runs without a plate, so ending it has no widget to free.
	bool bM_IsObjectivePlateReleased = false;

	// Set once the stage asked the manager for a plate (trigger fired and load-to-start delay passed). A stage that
	// is cleaned up before that, still waiting for its trigger, has no plate to free and must not report one missing.
	bool bM_HasRequestedMissionWidget = false;

	void ReleaseObjectivePlate();
	void ReacquireObjectivePlate();

	bool GetHasValidTrigger() const;
	bool GetHasConfiguredNextMission() const;
	bool GetHasValidTriggerableMissionIndex(const int32 TriggerableMissionIndex) const;
	bool GetIsValidMissionWidget() const;
	bool GetHasMissionWidget() const;
	// Free the associated widget so it is able to sever another mission base derived class.
	void MarkWidgetAsFree() const;

	void CompleteMissionStartSetUIAndNotifyMgr();

	// Do not call directly only called by associated tigger.
	void OnTriggerActivated();

	void LoadMissionGetRTSAsyncSpawner();

	// Added to when delay spawning.
	TArray<FTimerHandle> M_DelaySpawnTimerHandles;

	UPROPERTY()
	TWeakObjectPtr<ARTSAsyncSpawner> M_RTSAsyncSpawner;
	bool EnsureValidRTSSpawner();

	void OnAsyncSpawnComplete(const FTrainingOption& TrainingOption, AActor* SpawnedActor, const int32 ID);

	bool EnsureSpawnedActorIsValid(const AActor* SpawnedActor) const;

	bool EnsureValidSpawnPoint(AActor* SpawnPointActor, const FTrainingOption& TrainingOption);
	bool ApplyCinematicAudioVolumesFromMissionSettings() const;
	bool RestoreCinematicAudioVolumes() const;
	bool ApplyAudioVolumeOverride(const ERTSAudioType AudioType, const float VolumeToApply) const;

	// To keep track of the rotations that we want for spawned actors
	UPROPERTY()
	TMap<int32, FRotator> M_MapIdToRotation;


	UPROPERTY()
	TWeakObjectPtr<UPlayerCameraController> M_PlayerCameraController;

	void SetCameraControllerReference();

	bool GetIsValidPlayerCameraController() const;

	bool EnsureNomadicIsValid(const TObjectPtr<ANomadicVehicle>& NomadicVehicle) const;
	bool EnsureTankIsValid(const TObjectPtr<ATankMaster>& Tank) const;
	bool EnsureBxpIsValid(const TObjectPtr<ABuildingExpansion>& BXP) const;
	bool EnsureSquadIsValid(const TObjectPtr<ASquadController>& SquadController) const;
	bool GetIsValidAbilityCooldownCommands() const;
	void OnAbilityOnCooldownCallback(const EAbilityID AbilityId, const int32 CustomType, const TScriptInterface<ICommands>& Commands);
	void OnAbilityCooldownPollTimer();
	bool GetHasAbilityCooldownStarted(const TArray<FUnitAbilityEntry>& AbilityEntries) const;

	FSeededDifficultyMixPool SelectDifficultyMixPool(
		const FSeededDifficultyMixPool& NewToRTSMix,
		const FSeededDifficultyMixPool& NormalMix,
		const FSeededDifficultyMixPool& HardMix,
		const FSeededDifficultyMixPool& BrutalAndIronManMix
	) const;

	FTrainingOption SelectSeededOptionFromMixPool(
		const FSeededDifficultyMixPool& DifficultyMixPool,
		const FTrainingOption& FallbackOption
	) const;

	void RegisterScheduledTaskID(const int32 TaskID);
	void RemoveTrackedTaskID(const int32 TaskID);
	void PruneInactiveScheduledTaskIDs();
	int32 GetNextAsyncSpawnId();
	void ClearActiveCinematicTakeOverSession(const UMissionCinematicTakeOverSession* CinematicSession);
	UInfoTakeoverSubsystem* GetInfoTakeoverSubsystem() const;

	UPROPERTY()
	FTimerHandle M_TextOnlyDurationHandle;

	UPROPERTY()
	FMissionTrackingRuntimeState M_MissionTrackingRuntimeState;

	UPROPERTY()
	FMissionTrackingMiniMapRuntimeState M_MissionTrackingMiniMapRuntimeState;

	// Keeps a safe per-mission cache for temporary cinematic audio overrides.
	UPROPERTY(Transient)
	mutable FMissionCinematicAudioRuntimeState M_CinematicAudioRuntimeState;

	// Keeps the returned cinematic handle alive until it broadcasts completion or gets cancelled.
	UPROPERTY()
	TObjectPtr<UMissionCinematicTakeOverSession> M_ActiveCinematicTakeOverSession = nullptr;

	// The running ShowLocationIntro; it hides the HUD, so every way out of the mission must cancel it.
	UPROPERTY()
	TObjectPtr<UMissionLocationIntroSession> M_ActiveLocationIntroSession = nullptr;

	// Called when this mission completes or fails: ends the resource safety net if this mission started it.
	void StopPlayerResourceSafetyNetIfOwner();
	// Called by the session once it handed the screen back.
	void OnLocationIntroSessionEnded(const UMissionLocationIntroSession* Session, const int32 ID,
	                                 const ELocationIntroSessionEnd EndReason);
	void LocationIntro_ReportSkippedNextFrame(const int32 ID);

	// The running PlayCameraTour; it hides the HUD, so every way out of the mission must cancel it.
	UPROPERTY()
	TObjectPtr<UMissionCameraTourSession> M_ActiveCameraTourSession = nullptr;

	// Called by the session once it handed the screen back.
	void OnCameraTourSessionEnded(const UMissionCameraTourSession* Session, const int32 ID,
	                              const EMissionCameraTourEnd EndReason);
	void CameraTour_ReportFinishedNextFrame(const int32 ID, const bool bWasShown);
	// Called by the running tour session when one of its shots comes on screen.
	void OnCameraTourShotStarted(const UMissionCameraTourSession* Session, const int32 ID, const int32 ShotIndex);

	// Tracks actor validity transitions so each tracked element increments at most once.
	UPROPERTY()
	TArray<bool> M_TrackingHasCountedInvalid;

	// Tracked actors that still need to be observed for invalidation.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_TrackedActors;

	// Native delegate handles are retained so repeated tracking setup cannot leave stale callbacks behind.
	TArray<FDelegateHandle> M_TrackingEventDelegateHandles;

	// Keeps both team-weapon failure signals paired so the first signal can remove the complete request.
	UPROPERTY()
	TArray<FMissionTeamWeaponSquadCallbackTracking> M_TeamWeaponSquadCallbackTracking;

	// Cargo components observed by the shared enemy-entry trigger counter.
	UPROPERTY()
	TArray<TWeakObjectPtr<UCargo>> M_EnemyInBuildingCargoComponents;

	int32 M_EnemyInBuildingTriggersRemaining = 0;

	FTimerHandle M_TrackingValidityTimerHandle;

	FTimerHandle M_AbilityCooldownPollingTimerHandle;

	// Keeps a strong UObject reference for polling so interface access stays GC-safe.
	UPROPERTY()
	TScriptInterface<ICommands> M_AbilityCooldownCommands;

	UPROPERTY()
	EAbilityID M_AbilityCooldownAbilityId = EAbilityID::IdNoAbility;

	UPROPERTY()
	int32 M_AbilityCooldownCustomType = 0;

	int32 M_NextAsyncSpawnId = 1;

	uint32 M_TrackingMiniMapGeneration = 0;

	uint32 M_TrackingSessionGeneration = 0;

	void TextOnlyMission_SetAutoCompleteTimer();
	/**
	 * @brief Centralizes setup so regular and minimap-enabled tracking have identical completion semantics.
	 * @param TrackingType Completion event used for each supplied actor.
	 * @param ActorsToTrack Actors whose completion or invalidation advances progress.
	 * @param ValidityCheckInterval Optional backup poll interval; values <= 0 disable the timer.
	 * @param Prefix Optional mission-title prefix.
	 * @param Partitive Separator used between current and maximum count.
	 * @param Postfix Optional mission-title postfix.
	 * @param RichCountType Rich-text style used by the mission title.
	 * @param bAddMiniMapProgressText Whether actor-attached minimap progress should be created.
	 * @param MiniMapTextSizePixels Slate font size used by minimap progress.
	 * @param MiniMapTextColor Tint applied to minimap progress.
	 */
	void Tracking_Start(const EMissionTrackingType TrackingType,
	                    const TArray<AActor*>& ActorsToTrack,
	                    const float ValidityCheckInterval,
	                    const FString& Prefix,
	                    const FString& Partitive,
	                    const FString& Postfix,
	                    const ERTSRichText RichCountType,
	                    const bool bAddMiniMapProgressText,
	                    const float MiniMapTextSizePixels,
	                    const FLinearColor& MiniMapTextColor);
	/**
	 * @brief Rejects setup that would silently complete, never receive callbacks, or create invalid Slate text.
	 * @param TrackingType Completion event requested by the caller.
	 * @param ActorsToTrack Actors expected to participate in tracking.
	 * @param ValidityCheckInterval Optional finite backup poll interval.
	 * @param bAddMiniMapProgressText Whether minimap text settings need validation.
	 * @param MiniMapTextSizePixels Slate font size requested by the caller.
	 * @return True when the shared tracking setup can safely proceed.
	 */
	bool Tracking_GetCanStart(const EMissionTrackingType TrackingType,
	                          const TArray<AActor*>& ActorsToTrack,
	                          const float ValidityCheckInterval,
	                          const bool bAddMiniMapProgressText,
	                          const float MiniMapTextSizePixels) const;
	/**
	 * @brief Stores one validated setup in the shared runtime state before actor callbacks can fire.
	 * @param TrackingType Completion event used for each actor.
	 * @param MaxCount Original number of tracking entries.
	 * @param Prefix Optional mission-title prefix.
	 * @param Partitive Separator used between current and maximum count.
	 * @param Postfix Optional mission-title postfix.
	 * @param RichCountType Rich-text style used by the mission title.
	 * @param bAddMiniMapProgressText Whether actor-attached minimap progress is enabled.
	 * @param MiniMapTextSizePixels Slate font size used by minimap progress.
	 * @param MiniMapTextColor Tint applied to minimap progress.
	 */
	void Tracking_InitializeRuntimeState(const EMissionTrackingType TrackingType,
	                                     const int32 MaxCount,
	                                     const FString& Prefix,
	                                     const FString& Partitive,
	                                     const FString& Postfix,
	                                     const ERTSRichText RichCountType,
	                                     const bool bAddMiniMapProgressText,
	                                     const float MiniMapTextSizePixels,
	                                     const FLinearColor& MiniMapTextColor);
	/**
	 * @brief Finishes setup only if actor configuration did not synchronously replace or complete this session.
	 * @param ValidityCheckInterval Optional backup poll interval; values <= 0 disable the timer.
	 * @param TrackingSessionGeneration Session token captured before actor callbacks were registered.
	 */
	void Tracking_FinalizeStart(const float ValidityCheckInterval, const uint32 TrackingSessionGeneration);
	void Tracking_ClearState();
	void Tracking_ClearRegisteredCallbacks();
	void Tracking_ClearMiniMapProgressText();
	bool Tracking_GetIsSupportedType(const EMissionTrackingType TrackingType) const;
	bool Tracking_ConfigureActors(const EMissionTrackingType TrackingType, const TArray<AActor*>& ActorsToTrack);
	void Tracking_ConfigureDestructableActorAtIndex(AActor* ActorToTrack, const int32 TrackingIndex);
	void Tracking_ConfigureActorDestroyedAtIndex(AActor* ActorToTrack, const int32 TrackingIndex);
	void Tracking_ConfigureScavengableActorAtIndex(AActor* ActorToTrack, const int32 TrackingIndex);
	void Tracking_RegisterDestructableCallbacks(ADestructableEnvActor* DestructableActor, const int32 TrackingIndex);
	void Tracking_RegisterActorDestroyedCallback(AActor* ActorToTrack);
	void Tracking_RegisterScavengableCallbacks(AScavengeableObject* ScavengableObject, const int32 TrackingIndex);
	UFUNCTION()
	void Tracking_OnTrackedActorDestroyed(AActor* DestroyedActor);
	void Tracking_StartBackupValidityTimer(const float ValidityCheckInterval);
	void Tracking_OnActorInvalidatedByIndex(const int32 TrackingIndex);
	void Tracking_CheckForInvalidActorsByTimer();
	void Tracking_SetupMiniMapProgressText();
	UMiniMapObjectiveAreaSubsystem* Tracking_GetAreaSubsystem() const;
	void Tracking_ShowArea();
	void Tracking_RemoveMiniMapProgressTextAtIndex(const int32 TrackingIndex);
	void Tracking_UpdateMiniMapProgressText();
	FName Tracking_CreateMiniMapTextId(const int32 TrackingIndex) const;
	FText Tracking_BuildMiniMapProgressText() const;
	void Tracking_ApplyWidgetTitleUpdate();
	FText Tracking_BuildTitleText() const;
	bool Tracking_GetHasReachedMaxCount() const;
	void Tracking_OnReachedMaxCount();
	void EnemyInBuilding_OnSquadEntered(UCargo* CargoComponent, ASquadController* EnteringSquad);
	bool EnemyInBuilding_GetIsEnemySquad(const ASquadController* EnteringSquad) const;
	void EnemyInBuilding_ClearTracking();
	bool EnsureTeamWeaponSquadIsValid(const ATeamWeaponController* TeamWeaponSquad) const;
	void TeamWeaponSquadTracking_OnTriggered(ATeamWeaponController* TeamWeaponSquad);
	void TeamWeaponSquadTracking_RemoveAt(const int32 TrackingIndex);
	void TeamWeaponSquadTracking_Clear();

	bool bM_IgnoreTriggerOnMissionStart = false;

	// HQ air deliveries of this mission that have not landed yet; with bStartNextMissionWhenAirDeliveredHQLands the
	// next mission waits for them.
	int32 M_PendingAirDeliveredHQCount = 0;
	bool bM_IsNextMissionWaitingForAirDeliveredHQ = false;

	void ActivateNextMissionIfConfigured();
	void AirDelivery_Start(const FNomadicAirDeliveryOrder& Order, const int32 ID);
	/**
	 * @brief Where ParadropPlayerSquadsNearPlayerTanks sets its men down: beside the living player tank nearest the
	 * tanks' centre, behind it (away from its guns), projected onto the navmesh.
	 * @param OutLandingPoint The point when found.
	 * @return False when the player has no living tank.
	 */
	bool GetParadropPointNearPlayerTanks(FVector& OutLandingPoint) const;
	void AirDelivery_OnLanded(ANomadicVehicle* NomadicVehicle, const ENomadicSubtype NomadicSubtype,
	                          const bool bIsHQDelivery, const bool bWaitForGliderExit, const int32 ID);
	void AirDelivery_RegisterPlayerHQ(ANomadicVehicle* NomadicVehicle) const;
	void AirDelivery_StartHQExitPoll(ANomadicVehicle* NomadicVehicle, const int32 ID);
	void AirDelivery_PollHQExit();
	void AirDelivery_ClearHQExitPoll();

	// Glider HQ (bBuildOnLanding false) that is still driving out of the glider; BP_OnAirDeliveredHQOutOfGlider
	// fires once it is idle.
	TWeakObjectPtr<ANomadicVehicle> M_HQLeavingGlider;
	int32 M_HQLeavingGliderID = 0;
	float M_HQLeavingGliderSeconds = 0.f;
	FTimerHandle M_HQLeavingGliderPollHandle;

	// Unit groups shown on the minimap (TrackUnitGroupOnMiniMap) until their last unit is gone.
	UPROPERTY()
	TArray<FMissionUnitGroupMarker> M_UnitGroupMarkers;

	FTimerHandle M_UnitGroupMarkerTimerHandle;
	int32 M_NextUnitGroupMarkerIndex = 0;

	void UnitGroupMarkers_EnsureUpdateTimer();
	void UnitGroupMarkers_Update();
	void UnitGroupMarkers_RemoveGroup(const FName GroupId);
	// Removes every group's icons without reporting defeats (mission end or clean-up).
	void UnitGroupMarkers_Clear();
};
