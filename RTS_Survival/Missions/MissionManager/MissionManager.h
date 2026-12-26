#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MissionSounds/MissionSounds.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "EnemyUnitQueryType.h"
#include "MissionCargoSquadWithVehicleSpawnState.h"
#include "MissionCommandVehicleWarningState.h"
#include "MissionSpawnCommandQueueState.h"
#include "MissionTowTeamWeaponSpawnState.h"
#include "MissionLostAllUnitsGlobalAbilityCheck.h"
#include "MissionScheduler/MissionScheduler.h"
#include "RTS_Survival/Music/RTSMusicTypes.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicTypes.h"
#include "RTS_Survival/Audio/Ambience/RTSAmbienceType.h"
#include "RTS_Survival/Enemy/EnemyAIBehaviour/EnemyAIBehaviour.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Utils/CollisionSetup/TriggerOverlapLogic.h"
#include "RTS_Survival/FactionSystem/FactionSelection/FactionPlayerController.h"
#include "RTS_Survival/Game/RTSGameInstance/GameInstCampaignGenerationSettings/GameInstCampaignGenerationSettings.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityTier.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/MissionPlayerGlobalAbilitySettings.h"
#include "RTS_Survival/Missions/Defeat/RTSDefeatType.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerSquadSafetyNetSubsystem.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseCommanderMission/RemoveDontLoseCommanderPost.h"
#include "RTS_Survival/Missions/DivisionEntry/MissionDivisionEntryTypes.h"
#include "MissionManager.generated.h"


class UGlobalAbility;
class UMissionDivisionEntryDirector;
class UW_Mission;
class UW_MissionTimer;
struct FMissionWidgetState;
struct FMissionTimerLifetimeSettings;
struct FMissionCargoSquadWithVehicleSpawnState;
class ACPPController;
class UW_MissionWidgetManager;
class UMissionBase;
class UDontLoseCommanderMission;
class AMissionTestStartAtStage;
class UW_GameDifficultyPicker;
class UW_MissionEnd;
class AMissionDebriefStage;
enum class EMissionDebriefOutcome : uint8;
class AActor;
class UObject;
class USceneComponent;
class AEnemyController;
class UMissionTriggerVolumesManager;
class ATriggerArea;
struct FStreamableHandle;

USTRUCT(BlueprintType)
struct FMissionStartingResources
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Starting Resources", meta=(ClampMin="0"))
	int32 M_Radixite = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Starting Resources", meta=(ClampMin="0"))
	int32 M_Metal = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Starting Resources", meta=(ClampMin="0"))
	int32 M_VehicleParts = 0;
	// Tops the player HQ up to its full storage once it is found, and again when the profile load completes (after
	// a mission bonus such as ACPPController::MissionOnHqSpawned raised that storage).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Starting Resources")
	bool bM_FillHQStorage = false;

	bool GetHasAnyStartingResources() const
	{
		return M_Radixite > 0 || M_Metal > 0 || M_VehicleParts > 0;
	}
	// A mission that sets its starting resources skips the profile's resource cards: the editor profile and a
	// packaged build's profile hold different cards, and the mission must start the same in both.
	bool GetOverridesProfileResourceCards() const
	{
		return GetHasAnyStartingResources() || bM_FillHQStorage;
	}
};



USTRUCT(BlueprintType)
struct FPlayerFactionBackupData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Difficulty|Faction Backup")
	bool bSetFactionManually = false;
	// Only show if bSetFactionManually is true
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Difficulty|Faction Backup", meta=(EditCondition="bSetFactionManually"))
	ERTSFaction PlayerFaction = ERTSFaction::NotInitialised;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Difficulty|Commander Backup")
	bool bSetCommanderManually = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Difficulty|Faction Backup", meta=(EditCondition="bSetCommanderManually"))
	ERTSCommander PlayerCommander = ERTSCommander::BalancedCommander;
	
};

USTRUCT(BlueprintType)
struct FSeededSpawnTrainingOptionEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Seeded Spawn")
	FTrainingOption TrainingOption = FTrainingOption();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Seeded Spawn")
	FVector SpawnLocation = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct FSeededSpawnSoftActorEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Seeded Spawn")
	TSoftClassPtr<AActor> ActorClass = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Seeded Spawn")
	FVector SpawnLocation = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct FSeededSpawnChoice
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Seeded Spawn")
	TArray<FSeededSpawnTrainingOptionEntry> TrainingOptionSpawns;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Seeded Spawn")
	TArray<FSeededSpawnSoftActorEntry> SoftActorSpawns;
};

USTRUCT(BlueprintType)
struct FSeededChoices
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Seeded Spawn")
	TArray<FSeededSpawnChoice> Choices;
};

USTRUCT()
struct FMissionSeededSpawnBatchState
{
	GENERATED_BODY()

	void Init(UMissionBase* Mission, const int32 CallbackID);
	int32 RegisterPendingSpawn();
	void CompletePendingSpawn(const int32 SpawnResultIndex, AActor* SpawnedActor);
	void MarkRegistrationComplete();
	bool GetHasPendingSpawns() const;
	bool GetCanNotifyMission() const;
	TWeakObjectPtr<UMissionBase> GetMission() const;
	int32 GetCallbackID() const;
	TArray<AActor*> GetValidSpawnedActors() const;

private:
	TWeakObjectPtr<UMissionBase> M_Mission = nullptr;
	int32 M_CallbackID = INDEX_NONE;
	int32 M_PendingSpawnCount = 0;
	bool bM_IsRegistrationComplete = false;
	TArray<TWeakObjectPtr<AActor>> M_SpawnedActors;
};

USTRUCT()
struct FMissionEnemyUnitDestroyedCallbackState
{
	GENERATED_BODY()

	void Init(
		UMissionBase* Mission,
		const EEnemyUnitQueryType EnemyUnitQueryType,
		const int32 CallbackID,
		const TArray<AActor*>& TrackedActors);

	bool GetIsTrackingActor(const AActor* Actor) const;
	void OnTrackedActorDestroyed(AActor* DestroyedActor);
	bool TryNotifyMission();
	bool GetShouldCleanup() const;
	TArray<AActor*> GetTrackedActorsForCleanup() const;

private:
	TWeakObjectPtr<UMissionBase> M_Mission = nullptr;
	EEnemyUnitQueryType M_EnemyUnitQueryType = EEnemyUnitQueryType::None;
	int32 M_CallbackID = INDEX_NONE;
	TSet<TWeakObjectPtr<AActor>> M_AllTrackedActors;
	TSet<TWeakObjectPtr<AActor>> M_RemainingTrackedActors;
	bool bM_HasNotifiedMission = false;
};
/**
 * @brief Keeps track of the currently active missions with the active array.
 * Missions can have sub missions and can be added dynamically at runtime.
 * @note Overview of mission lifecycle:
 * @note - On BP the mission widget manager is created.
 * @note - Then we activate each mission set from the BP instance.
 * @note - OnActivate starts the loading which uses a set loading time by the user.
 * @note - When the loading is done the mission notifies the Start of the mission on this manager
 * and asks for a free mission widget.
 * @note - OnMissionCompleted Removes the active mission and plays the mission completed sound, idem for failed.
 * @note ******************************
 * @note On text only missions:
 * @note - There are special types of missions that will only have the mission UI with a next button.
 * @note - Those missions are instantly completed and do not play sound by clicking the next button on them.
 * @note - This is handled through the weak ptr to the mission object that is stored on the mission widget after init.
 * @note ******************************
 * @note On Triggers for missions:
 * @note - If a trigger is specified then the start function of the mission will enable the tick on the trigger but not
 * init the mission UI until the trigger is activated.
 * @note - Triggers do also support the start delay that can be specified; when not zero, after trigger activation,
 * we use a timer to call the final part of the start function to update the UI.
 */
UCLASS()
class AMissionManager : public AActor
{
	GENERATED_BODY()

public:
	AMissionManager();

	void OnAnyMissionCompleted(UMissionBase* CompletedMission, const bool bPlaySound = true);

	/**
	 * @brief Keeps a completed stage with work left (the counterattack's repeating last wave) from garbage collection.
	 * @param Mission The completed stage; the map's end cleans it up.
	 */
	void HoldEndedMission(UMissionBase* Mission);
	void ReleaseEndedMission(UMissionBase* Mission);
	void OnAnyMissionStarted(UMissionBase* LoadedMission);
	void OnAnyMissionFailed(UMissionBase* FailedMission);
	// A running stage put its objective plate back on the panel (UMissionBase::SetObjectivePlateShown).
	void OnMissionObjectivePlateReturned();
	void SetMissionDifficulty(const int32 NewDifficultyPercentage, const ERTSGameDifficulty GameDifficulty);
	/** @return A configured picker that restarts the current map after the player chooses a difficulty. */
	UW_GameDifficultyPicker* CreateRestartDifficultyPicker() const;
	void SetMissionWidgetManagerVisibility(const bool bVisible) const;
	void StartEnemyStrategicAIThinkingFromMission() const;
	
	UFUNCTION(BlueprintCallable ,NotBlueprintable, Category="Global Abilities")
	void AddOnAllUnitsLostOfTypeGlobalAbility(FMissionLostAllUnitsGlobalAbilityCheck GlobalAbilityCheck);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	ERTSFaction GetPlayerFaction() const;
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	EEnemyDirector GetEnemyDirector() const { return M_EnemyDirector; }
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	ERTSCommander GetPlayerCommander() const;
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	FRTSGameDifficulty GetCurrentGameDifficulty() const;
	// Lets systems poll the difficulty before it is set without GetCurrentGameDifficulty reporting an error.
	bool GetIsGameDifficultyInitialized() const { return M_GameDifficulty.bIsInitialized; }
	UW_Mission* OnMissionRequestSetupWidget(UMissionBase* RequestingMission);
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Timer")
	UW_MissionTimer* CreateAndInitMissionTimerWidget(TSubclassOf<UW_MissionTimer> MissionTimerWidgetClass,
	                                                 const FText& TimerText,
	                                                 float TimerInSeconds,
	                                                 const FMissionTimerLifetimeSettings& LifetimeSettings);
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void ExecuteGlobalAbility(UGlobalAbility* GlobalAbility,
		const int32 OwningPlayer,
		FVector ExecuteLocation);
	
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void PlaySound2DForMission(USoundBase* SoundToPlay) const;

	/**
	 * @brief Starts or replaces the one manager-owned low-health warning session for the player command vehicle.
	 * @param HealthPercentageTrigger Health fraction below which warnings may trigger.
	 * @param TimeBetweenTriggers Minimum seconds between warnings while the vehicle remains below the threshold.
	 * @param PortraitSettings Optional portrait and shuffled voice-line cycle.
	 * @param OneShotVFX Optional Niagara one-shot attached to the command vehicle.
	 * @param CommanderOffset Relative offset shared by the one-shot sound and VFX.
	 * @param VFXScale Relative scale applied to the Niagara one-shot.
	 * @param OneShotSound Optional spatial sound attached to the command vehicle.
	 * @param SoundAttenuation Optional attenuation settings for OneShotSound.
	 * @param SoundConcurrency Optional concurrency settings for OneShotSound.
	 */
	void StartCommandVehicleWarningSystem(
		float HealthPercentageTrigger,
		float TimeBetweenTriggers,
		const FMissionCommandVehicleWarningPortraitSettings& PortraitSettings,
		UNiagaraSystem* OneShotVFX,
		const FVector& CommanderOffset,
		const FVector& VFXScale,
		USoundBase* OneShotSound,
		USoundAttenuation* SoundAttenuation,
		USoundConcurrency* SoundConcurrency);

	void StopCommandVehicleWarningSystem();
	/**
	 * @brief Routes mission callback scheduling to the dedicated scheduler component.
	 * @param Callback Delegate to execute on schedule.
	 * @param TotalCalls Total amount of executions requested.
	 * @param IntervalSeconds Interval between calls in scheduler ticks.
	 * @param InitialDelaySeconds Initial delay before first non-immediate callback call.
	 * @param CallbackOwner Owner object used for safety and cleanup.
	 * @param bFireBeforeFirstInterval If true, one callback call happens immediately.
	 * @param bRepeatForever If true, callback keeps running until canceled.
	 * @return Task id when the callback stays scheduled, or INDEX_NONE when scheduling fails or finishes instantly.
	 */
	int32 ScheduleMissionCallback(
		const FMissionScheduledCallback& Callback,
		const int32 TotalCalls,
		const int32 IntervalSeconds,
		const int32 InitialDelaySeconds,
		UObject* CallbackOwner,
		const TArray<AActor*>& RequiredActors = TArray<AActor*>(),
		const bool bFireBeforeFirstInterval = true,
		const bool bRepeatForever = false
	);
	int32 ScheduleSingleMissionCallback(
		const FMissionScheduledCallback& Callback,
		const int32 DelaySeconds,
		UObject* CallbackOwner,
		const TArray<AActor*>& RequiredActors = TArray<AActor*>()
	);
	void CancelMissionCallback(const int32 TaskID);
	void CancelAllCallbacksForObject(const UObject* CallbackOwner);
	void PauseMissionCallback(const int32 TaskID);
	void ResumeMissionCallback(const int32 TaskID);
	void PauseAllCallbacksForObject(const UObject* CallbackOwner);
	void ResumeAllCallbacksForObject(const UObject* CallbackOwner);
	void PauseAllCallbacks();
	void ResumeAllCallbacks();
	bool GetIsMissionCallbackActive(const int32 TaskID) const;
	int32 GetCallbackCountForObject(const UObject* CallbackOwner) const;
	int32 GetTotalScheduledCallbackCount() const;

	void SpawnTowedTeamWeapon(const ETankSubtype TankSubtype, const ESquadSubtype SquadSubtype,
	                          const FVector& TankSpawnLocation);
	/**
	 * @brief Spawns a cargo squad and vehicle, waits for squad load and cargo entry, then optionally orders movement.
	 * @param TankSubtype Vehicle subtype used for spawn and cargo target.
	 * @param SquadSubtype Squad subtype that should enter the vehicle cargo.
	 * @param SpawnLocation World location used for the vehicle spawn.
	 * @param SpawnRotation Rotation applied to vehicle and squad actors after spawn.
	 * @param MoveLocationAfterEnter Optional move location; only executed after cargo enter succeeds.
	 */
	void SpawnCargoSquadWithVehicle(
		const ETankSubtype TankSubtype,
		const ESquadSubtype SquadSubtype,
		const FVector& SpawnLocation,
		const FRotator& SpawnRotation,
		const FVector& MoveLocationAfterEnter = FVector::ZeroVector);
	void SpawnActorAtLocationWithCommandQueue(
		const FTrainingOption& TrainingOption,
		const int32 SpawnId,
		const FVector& SpawnLocation,
		const FRotator& SpawnRotation,
		const TArray<TSubclassOf<class UBehaviour>>& BehavioursToApply,
		const TArray<FMissionSpawnCommandQueueOrder>& CommandQueue,
		UMissionBase* MissionOwner);
	void HandleSpawnTowedTeamWeaponTankSpawned(int32 RequestId, AActor* SpawnedTankActor);
	void HandleSpawnTowedTeamWeaponSquadSpawned(int32 RequestId, AActor* SpawnedSquadActor);
	void HandleSpawnTowedTeamWeaponSquadReady(int32 RequestId);
	void HandleSpawnCargoVehicleTankSpawned(int32 RequestId, AActor* SpawnedTankActor);
	void HandleSpawnCargoVehicleSquadSpawned(int32 RequestId, AActor* SpawnedSquadActor);
	void HandleSpawnCargoVehicleSquadReady(int32 RequestId);
	void HandleSpawnActorWithCommandQueueSpawned(const int32 RequestId, AActor* SpawnedActor);
	FMissionStartingResources GetMissionStartingResources() const { return M_MissionStartingResources; }

	/**
	 * @brief Calls load on the mission and adds it to the active missions array. 
	 * @param NewMission The mission to activate either from bp provided missions or dynamically added
	 * at runtime.
	 */
	void ActivateNewMission(UMissionBase* NewMission);
	bool GetHasCompletedMissionClassExact(TSubclassOf<UMissionBase> MissionClass) const;
	bool GetHasFailedMissionClassExact(TSubclassOf<UMissionBase> MissionClass) const;
	/**
	 * @brief Completes the active commander-loss mission before optionally creating its replacement.
	 * @param PostRemovalAction Determines whether a replacement mission should be activated.
	 * @param MissionClassToActivate Optional replacement class instantiated with this manager as its owner.
	 */
	void RemoveDontLoseCommanderMission(
		ERemoveDontLoseCommanderPost PostRemovalAction,
		TSubclassOf<UMissionBase> MissionClassToActivate);

	/**
	 * Array of mission objects created as subobjects of the manager.
	 * With the Instanced specifier, level designers can add and configure missions in the editor.
	 */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category = "Missions")
	TArray<UMissionBase*> Missions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Starting Resources")
	FMissionStartingResources M_MissionStartingResources;



	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "Seeded Selection")
	FTrainingOption SelectSeededTankOption(const TArray<ETankSubtype>& TankOptions);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "Seeded Selection")
	FTrainingOption SelectSeededSquadOption(const TArray<ESquadSubtype>& SquadOptions);
	int32 GetGenerationSeed();
	/**
	 * @brief Resolves one choice per seeded group and spawns the configured results deterministically from campaign seed.
	 * @param SeededChoicesArray Groups of candidate spawn choices configured in blueprint.
	 * @param Mission Mission that owns the seeded spawn request and receives the completion callback.
	 * @param ID Mission-defined callback id returned when the full seeded spawn batch is complete.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Spawn")
	void SpawnSeededChoiceGroups(const TArray<FSeededChoices>& SeededChoicesArray, UMissionBase* Mission, const int32 ID);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Defeat")
	void TriggerDefeat(const ERTSDefeatType DefeatType);

	/** @brief TriggerDefeat with the reason the end screen shows instead of the usual one for the type. */
	void TriggerDefeatWithReason(ERTSDefeatType DefeatType, const FText& ReasonText);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Victory")
	void TriggerVictory(bool bShowBackToMenu);

	/** @brief TriggerVictory with the reason the end screen shows ("All objectives secured" there). */
	void TriggerVictoryWithReason(bool bShowBackToMenu, const FText& ReasonText);

	// The end screen once the mission ended (tests and tools); null before.
	UW_MissionEnd* GetMissionEndWidget() const { return M_MissionEndWidget; }
	// Map tests walk a mission chain from the missions that are active.
	const TArray<UMissionBase*>& GetActiveMissions() const { return M_ActiveMissions; }
	AMissionDebriefStage* GetDebriefStage() const { return M_DebriefStage; }
	void CallBackOnMissionWhenEnemyUnitsDestroyed(
		const EEnemyUnitQueryType EnemyUnitQueryType,
		TWeakObjectPtr<UMissionBase> Mission,
		const int32 CallbackID);

	/**
	 * @brief Spawns a sphere trigger area and wires mission callback ownership in one safe path.
	 * @param Mission Mission owner that receives callbacks.
	 * @param Location World spawn location for the trigger actor.
	 * @param Rotation Spawn rotation for the trigger actor.
	 * @param Scale Scale payload applied to the trigger collision shape.
	 * @param TriggerOverlapLogic Determines overlap channels used by the trigger collision.
	 * @param DelayBetweenCallbacks Minimum delay between mission callback invocations.
	 * @param MaxCallbacks Maximum amount of callbacks before auto-destroy, negative for infinite.
	 * @param TriggerId Mission-defined identifier returned in callback.
	 * @return Spawned trigger area actor or nullptr when setup failed.
	 */
	ATriggerArea* CreateMissionTriggerAreaSphere(UMissionBase* Mission,
	                                            const FVector& Location,
	                                            const FRotator& Rotation,
	                                            const FVector& Scale,
	                                            const ETriggerOverlapLogic TriggerOverlapLogic,
	                                            const float DelayBetweenCallbacks,
	                                            const int32 MaxCallbacks,
	                                            const int32 TriggerId);

	/**
	 * @brief Spawns a box trigger area and wires mission callback ownership in one safe path.
	 * @param Mission Mission owner that receives callbacks.
	 * @param Location World spawn location for the trigger actor.
	 * @param Rotation Spawn rotation for the trigger actor.
	 * @param Scale Scale payload applied to the trigger collision shape.
	 * @param TriggerOverlapLogic Determines overlap channels used by the trigger collision.
	 * @param DelayBetweenCallbacks Minimum delay between mission callback invocations.
	 * @param MaxCallbacks Maximum amount of callbacks before auto-destroy, negative for infinite.
	 * @param TriggerId Mission-defined identifier returned in callback.
	 * @return Spawned trigger area actor or nullptr when setup failed.
	 */
	ATriggerArea* CreateMissionTriggerAreaRectangle(UMissionBase* Mission,
	                                               const FVector& Location,
	                                               const FRotator& Rotation,
	                                               const FVector& Scale,
	                                               const ETriggerOverlapLogic TriggerOverlapLogic,
	                                               const float DelayBetweenCallbacks,
	                                               const int32 MaxCallbacks,
	                                               const int32 TriggerId);

	void RemoveMissionTriggerAreasById(UMissionBase* Mission, const int32 TriggerId);
	void RemoveAllMissionTriggerAreasForMission(UMissionBase* Mission);

	void OnMainGameUIReadyAndInitialized(UW_MissionWidgetManager* MissionManagerWidget);
	bool GetShouldHideGlobalAbilitiesForPlayer() const { return bHideGlobalAbilitiesForPlayer; }
	const FMissionPlayerGlobalAbilitySettings& GetPlayerGlobalAbilitySettings() const
	{
		return PlayerGlobalAbilitySettings;
	}
	EGlobalAbilityTier GetMaxPlayerGlobalAbilityTier() const { return PlayerGlobalAbilitySettings.MaxAllowedTier; }

	// Brings the enemy world divisions of this mission in at the map's AMissionDivisionEntryPoint actors.
	UMissionDivisionEntryDirector* GetDivisionEntryDirector() const { return M_DivisionEntryDirector; }

	// Starts the countdown to the first entering division; only needed when DivisionEntrySettings.ClockStart is
	// From Blueprint (for example on an alarm). A second call does nothing.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Division Entry")
	void StartDivisionEntryClock();


protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	
	void PostInit_CheckOverrideFaction() const;
	void PostInit_CheckOverrideCommander() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Difficulty")
	bool bSetGameDifficultyWithWidget = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Difficulty")
	TSubclassOf<UW_GameDifficultyPicker> M_GameDifficultyPickerWidgetClass;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Difficulty|Faction Backup")
	FPlayerFactionBackupData PlayerFactionBackupData;

	// Buttons and outcome line of the end screen; defaults to the C++ overlay, a Blueprint child can restyle it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|End Screen")
	TSoftClassPtr<UW_MissionEnd> M_MissionEndWidgetClass;

	// The 3D debrief (stamp, order, burn) spawned when the mission ends; none shows the buttons over the paused game.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|End Screen")
	TSubclassOf<AMissionDebriefStage> M_DebriefStageClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Victory")
	TSoftObjectPtr<UWorld> M_MapToLoadOnContinueVictory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Victory")
	TSoftObjectPtr<UWorld> M_MenuLevelToLoadOnVictory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Player")
	bool bHideGlobalAbilitiesForPlayer = false;

	// Early-mission help: tops the player's starting squads up again by paratroopers when nearly all are lost.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Player")
	FPlayerSquadSafetyNetSettings PlayerSquadSafetyNet;

	// Which tiers of the commander's kit the player may use here (higher tiers are hidden from the panel) and whether
	// the abilities cost resources. Set per mission, so two early missions can open different parts of a kit.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Player")
	FMissionPlayerGlobalAbilitySettings PlayerGlobalAbilitySettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Enemy")
	EEnemyDirector M_EnemyDirector = EEnemyDirector::DirectorOfShield;

	// Enemy world divisions near this operation on the world map enter the mission at the placed Mission Division
	// Entry Point actors: when the first comes and the gap between them. Which divisions come is the world map's call.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Division Entry")
	FMissionDivisionEntrySettings DivisionEntrySettings;

	// Never-explored ground shows as a dim, desaturated, cold-tinted image instead of pure black, so the player can
	// read the terrain on large maps. Explored ground keeps its own brighter, full-colour look.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Fog Of War")
	bool bRevealUnexploredFog = false;

	// Brightness of never-explored ground. Explored ground renders at 0.125 of the scene; the desaturation and tint
	// take roughly a quarter off this value, so up to 0.15 unexplored ground stays the darker of the two.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Fog Of War",
		meta=(EditCondition="bRevealUnexploredFog", ClampMin="0.0", ClampMax="0.15", UIMin="0.0", UIMax="0.15"))
	float UnexploredFogReveal = 0.1f;

	// The kind of level this map is: its ambience (looping bed + loose sounds) plays for the whole mission, the same
	// everywhere on the map. The sounds per type are set in Project Settings > Game > RTS Audio Settings > Ambience By
	// Type. None plays no ambience.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Ambience")
	ERTSAmbienceType M_AmbienceType = ERTSAmbienceType::None;

	// On: the music follows the fighting on this map (no combat, combat, intense combat) instead of only playing what
	// missions request. Music a mission requests still wins; when that has played through, or the mission calls
	// Release Scripted Music on the music manager, the music follows the fighting again. How much fighting counts
	// is set in Project Settings > Game > Dynamic Battle Music.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Music")
	bool bUseDynamicBattleMusic = false;

	// The music per battle state on this map, so each map has its own no combat and combat music. A state left
	// empty plays no music (only the map ambience); with every state empty the defaults from Project Settings >
	// Game > Dynamic Battle Music are used.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|Music",
		meta=(EditCondition="bUseDynamicBattleMusic"))
	FRTSDynamicMusicProfile DynamicMusicProfile;

	// Changes the music per battle state during the map (for instance when the fight moves into the city); used from
	// the next state change, the playing track is not cut.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Music")
	void SetDynamicMusicProfile(const FRTSDynamicMusicProfile& NewProfile);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void InitMissionSounds(const FMissionSoundSettings MissionSettings);


	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetMissionManagerWidgetClass(TSubclassOf<UW_MissionWidgetManager> WidgetClass);

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Optional: Tick to update missions if needed.
	virtual void Tick(float DeltaSeconds) override;
	
	UPROPERTY( BlueprintReadOnly, Category = "GlobalAbilities")
	TArray<FMissionLostAllUnitsGlobalAbilityCheck> M_LostAllUnitsGlobalAbilityChecks;
	

private:
	UPROPERTY()
	TArray<TObjectPtr< UGlobalAbility>> M_GlobalAbilityOneShots;
	// All missions that are currently active.
	// Missions provided by the blueprint edit anywhere array.
	UPROPERTY()
	TArray<UMissionBase*> M_ActiveMissions;

	// Tracks exact mission classes that have completed to support class-driven trigger branching.
	// We store class paths instead of raw UClass pointers to avoid stale class pointer crashes when classes unload.
	UPROPERTY(Transient)
	TSet<FTopLevelAssetPath> M_CompletedMissionClassPaths;

	// Same as M_CompletedMissionClassPaths for failed missions; class-completed triggers can opt in to these.
	UPROPERTY(Transient)
	TSet<FTopLevelAssetPath> M_FailedMissionClassPaths;

	/**
	 * @brief Tells every other started mission that a mission ended, so stages react in their own event graph.
	 * @param EndedMission The mission that just completed or failed; it is never notified itself.
	 * @param bCompleted True when it completed, false when it failed.
	 */
	void NotifyActiveMissionsOfEndedMission(const UMissionBase* EndedMission, const bool bCompleted);

	UPROPERTY()
	TSubclassOf<UW_MissionWidgetManager> M_WidgetManagerClass;

	void InitMissionManagerWidget();
	void OnCouldNotInitWidgetManager() const;
	void StartConfiguredMissionsIfNeeded();

	/**
	 * @brief Editor builds: a placed, enabled AMissionTestStartAtStage cuts Missions to its start stage (skipped
	 * stages count as completed) and sets the world up, before the missions activate.
	 * @param OutTester The test start actor that applied, or null.
	 * @return The start mission (hand it to OutTester once activated); null when no test start applies.
	 */
	UMissionBase* ApplyTestStartAtStage(AMissionTestStartAtStage*& OutTester);
	void SetMissionManagerWidget(UW_MissionWidgetManager* MissionManagerWidget);

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;

	UPROPERTY()
	TObjectPtr<UMissionScheduler> M_MissionScheduler;

	UPROPERTY()
	TObjectPtr<UMissionTriggerVolumesManager> M_MissionTriggerVolumesManager;

	UPROPERTY()
	TObjectPtr<UMissionDivisionEntryDirector> M_DivisionEntryDirector;

	void BeginPlay_InitDivisionEntries();
	bool GetIsValidDivisionEntryDirector() const;

	void BeginPlay_InitPlayerController();
	void BeginPlay_CheckForDifficultyOverrideWithWidget() const;
	UW_GameDifficultyPicker* CreateDifficultyPickerWidget() const;
	bool GetIsValidGameDifficultyPickerWidgetClass() const;
	void BeginPlay_InitMissionScheduler();
	void BeginPlay_InitMissionTriggerVolumesManager();
	void BeginPlay_InitUnexploredFogReveal() const;
	void BeginPlay_InitAmbience() const;
	void BeginPlay_InitDynamicMusic() const;
	void BeginPlay_InitPlayerSquadSafetyNet();
	void HidePlayerGlobalAbilityPanelIfNeeded() const;
	bool EnsureValidPlayerController() const;
	bool GetIsValidMissionScheduler() const;
	bool GetIsValidMissionTriggerVolumesManager() const;
	void SetFactionAndCampaignGenerationSettingsWithGameInstance();
	void SetGameDifficultyWithGameInstance();

	UPROPERTY()
	UW_MissionWidgetManager* M_MissionWidgetManager;

	void RemoveActiveMission(UMissionBase* Mission);

	// Completed or failed stages whose one-off callbacks have yet to fire. The scheduler holds owners weakly and
	// Missions[] is emptied once the stages start, so without this list a callback a stage scheduled around its
	// completion (Berlin Arrival's bunker intel) died silently at the next garbage collection. Only one-off callbacks
	// (one execution left) keep a stage here; repeating ones of a finished stage still end at garbage collection.
	UPROPERTY()
	TArray<TObjectPtr<UMissionBase>> M_EndedMissionsWithPendingCallbacks;

	// See HoldEndedMission.
	UPROPERTY()
	TArray<TObjectPtr<UMissionBase>> M_HeldEndedMissions;

	// Keeps CallbackOwner alive while it is a stage that is no longer active and still has one-off callbacks due.
	void KeepEndedMissionWhileCallbacksPending(UObject* CallbackOwner);
	void PruneEndedMissionsWithoutPendingCallbacks();

	UPROPERTY()
	TObjectPtr<UW_MissionEnd> M_MissionEndWidget;

	UPROPERTY()
	TObjectPtr<AMissionDebriefStage> M_DebriefStage;

	/**
	 * @brief Hides the HUD, shows the end screen widget and starts the 3D debrief behind it; the game is already paused.
	 * @param Outcome Victory or defeat.
	 * @param ReasonText Line under the outcome.
	 * @param bShowBackToMenu Victory: whether the Main Menu button shows.
	 */
	void ShowMissionEnd(const EMissionDebriefOutcome Outcome, const FText& ReasonText, const bool bShowBackToMenu);
	UW_MissionEnd* ShowMissionEnd_CreateWidget(const EMissionDebriefOutcome Outcome, const FText& ReasonText,
	                                           const bool bShowBackToMenu);
	// @return Whether the stage runs; without it the buttons show at once.
	bool ShowMissionEnd_StartStage(const EMissionDebriefOutcome Outcome);
	void HandleDebriefButtonsDue();
	static FText GetDefeatReasonText(const ERTSDefeatType DefeatType);
	bool GetIsValidMapToLoadOnContinueVictory() const;
	bool GetIsValidMenuLevelToLoadOnVictory() const;
	// The configured continue level; when a mission names none it is reported and the menu level is used instead.
	TSoftObjectPtr<UWorld> GetVictoryContinueLevel() const;
	// The configured menu level, else the project's default map (which leads to the main menu).
	TSoftObjectPtr<UWorld> GetVictoryMenuLevelOrDefaultMap() const;
	void PlayEndStateMusic(ERTSMusicType MusicType) const;


	bool EnsureMissionIsValid(UMissionBase* Mission);
	bool EnsureMissionWidgetIsValid() const;
	/** @return True when this mission in not in the active array and valid. */
	bool EnsureMissionIsNotAlreadyActivated(UMissionBase* Mission);
	UDontLoseCommanderMission* FindActiveDontLoseCommanderMission() const;
	void CreateAndActivateMission(TSubclassOf<UMissionBase> MissionClassToActivate);

	UPROPERTY(Transient)
	FMissionSoundSettings M_MissionSoundSettings;

	void PlayMissionSound(EMissionSoundType SoundType);
	void PlayMissionLoaded();
	void PlayMissionCompleted();
	void PlayMissionFailed();

	UPROPERTY()
	FRTSGameDifficulty M_GameDifficulty;

	UPROPERTY()
	FCampaignGenerationSettings M_CampaignGenerationSettings;

	UPROPERTY()
	ERTSFaction M_PlayerFaction;
	
	UPROPERTY()
	TArray<FMissionTowTeamWeaponSpawnState> M_TowedTeamWeaponSpawnStates;

	UPROPERTY()
	TArray<FMissionCargoSquadWithVehicleSpawnState> M_CargoVehicleSpawnStates;

	UPROPERTY()
	TArray<FMissionSpawnCommandQueueState> M_SpawnCommandQueueStates;

	int32 M_NextTowedTeamWeaponSpawnRequestId = 1;
	int32 M_NextCargoVehicleSpawnRequestId = 1;
	int32 M_NextSpawnCommandQueueRequestId = 1;

	FMissionTowTeamWeaponSpawnState* FindTowedTeamWeaponSpawnState(const int32 RequestId);
	FMissionCargoSquadWithVehicleSpawnState* FindCargoVehicleSpawnState(const int32 RequestId);
	FMissionSpawnCommandQueueState* FindSpawnCommandQueueState(const int32 RequestId);
	void TryCompleteTowedTeamWeaponSpawnRequest(const int32 RequestId);
	void TryProgressCargoVehicleSpawnRequest(const int32 RequestId);
	void TryTickSpawnCommandQueueRequest(const int32 RequestId);
	void TickTowSpawnRequests();
	void TickCargoVehicleSpawnRequests();
	void TickSpawnCommandQueueRequests();
	void RemoveFinishedTowSpawnRequests();
	void RemoveFinishedCargoVehicleSpawnRequests();
	void RemoveFinishedSpawnCommandQueueRequests();
	bool EnsureValidTowedTeamWeaponSpawnState(FMissionTowTeamWeaponSpawnState* TowSpawnState) const;
	bool EnsureValidCargoVehicleSpawnState(FMissionCargoSquadWithVehicleSpawnState* CargoVehicleSpawnState) const;
	bool EnsureValidSpawnCommandQueueState(FMissionSpawnCommandQueueState* SpawnCommandQueueState) const;
	bool EnsureValidTowAsyncSpawner(class ARTSAsyncSpawner* RTSAsyncSpawner) const;
	bool EnsureValidSpawnCommandQueueAsyncSpawner(class ARTSAsyncSpawner* RTSAsyncSpawner) const;
	bool EnsureEnemyControllerIsValid(const AEnemyController* EnemyController) const;
	// The formation units of every enemy controller whose player fights the human.
	TArray<AActor*> GetEnemyActorsForQueryType(const EEnemyUnitQueryType EnemyUnitQueryType) const;
	void RegisterTrackedEnemyActor(AActor* EnemyActor);
	void UnregisterTrackedEnemyActor(AActor* EnemyActor);
	void RemoveCompletedEnemyUnitDestroyedCallbacks();

	void TickLostAllUnitsGlobalAbilityChecks();
	void TickLostAllUnitsGlobalAbilityCheck(FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck);
	bool GetHasPlayerUnitsForLostAllUnitsCheck(const FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck) const;
	/** @brief Preserve the destination owner's rights when navigation moves the landing point.
	 * @param LostAllUnitsCheck Recovery configuration.
	 * @param OutLocation Projected delivery point.
	 * @param OutRecipient Destination owner, or the supplied default for a scripted point.
	 * @return True when a delivery point is available.
	 */
	bool TryGetLostAllUnitsGlobalAbilityLocation(const FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck, FVector& OutLocation, int32& OutRecipient) const;
	bool TryGetLostAllUnitsLocationByType(const EReinforcementAirdropLocation AirdropLocation, FVector& OutLocation, int32& OutRecipient) const;
	bool TryGetFallbackPlayerTankLocation(FVector& OutLocation, int32& OutRecipient) const;
	FVector AddLostAllUnitsCheckOffset(const FVector& Location, const FVector2D& XYOffset) const;
	bool TryProjectLostAllUnitsGlobalAbilityLocation(const FVector& Location, FVector& OutProjectedLocation) const;
	/** @brief Keep the recovery cast on the seat that supplied the landing point.
	 * @param LostAllUnitsCheck Tracks the outstanding cast.
	 * @param ExecuteLocation Projected delivery point.
	 * @param Recipient Economic owner of the replacement units.
	 */
	void ExecuteLostAllUnitsGlobalAbility(FMissionLostAllUnitsGlobalAbilityCheck& LostAllUnitsCheck, const FVector& ExecuteLocation, int32 Recipient);

	UPROPERTY(Transient)
	FMissionCommandVehicleWarningState M_CommandVehicleWarningState;

	UPROPERTY(Transient)
	FMissionCommandVehicleWarningState M_GuestCommandWarning;

	void TickCommandVehicleWarningSystem(FMissionCommandVehicleWarningState& Warning);
	void TriggerCommandVehicleWarning(FMissionCommandVehicleWarningState& Warning);
	void SpawnCommandVehicleWarningEffects(FMissionCommandVehicleWarningState& Warning, ATankMaster* CommandVehicle);
	void SpawnCommandVehicleWarningVFX(FMissionCommandVehicleWarningState& Warning, USceneComponent* AttachComponent);
	void SpawnCommandVehicleWarningSound(FMissionCommandVehicleWarningState& Warning, USceneComponent* AttachComponent);
	void PlayCommandVehicleWarningPortrait(FMissionCommandVehicleWarningState& Warning);

	UFUNCTION()
	void OnLostAllUnitsGlobalAbilityEnded(UGlobalAbility* GlobalAbility);

	UFUNCTION()
	void OnTrackedEnemyActorDestroyed(AActor* DestroyedActor);

	TArray<FMissionEnemyUnitDestroyedCallbackState> M_EnemyUnitDestroyedCallbacks;
	TMap<TWeakObjectPtr<AActor>, int32> M_TrackedEnemyActorRefCounts;

	// Keep load handles alive until callback executes so async soft actor class loads are guaranteed.
	TArray<TSharedPtr<FStreamableHandle>> M_SeededSpawnAssetLoadHandles;
	TMap<int32, FMissionSeededSpawnBatchState> M_SeededSpawnBatchStates;
	bool bM_HasStartedConfiguredMissions = false;

	void SpawnSeededChoice(const FSeededSpawnChoice& SeededChoice, const int32 SeededSpawnBatchRequestId);
	void SpawnSeededChoiceTrainingOptions(const TArray<FSeededSpawnTrainingOptionEntry>& TrainingOptionSpawns,
	                                      const int32 SeededSpawnBatchRequestId);
	void SpawnSeededChoiceSoftActors(const TArray<FSeededSpawnSoftActorEntry>& SoftActorSpawns,
	                                 const int32 SeededSpawnBatchRequestId);
	void HandleSeededSpawnBatchItemComplete(
		const int32 SeededSpawnBatchRequestId,
		const int32 SpawnResultIndex,
		AActor* SpawnedActor);
	/**
	 * @brief Finishes one soft-class seeded spawn request so batch completion stays synchronized with async loads.
	 * @param SeededSpawnBatchRequestId Internal batch id for the originating seeded spawn request.
	 * @param SpawnResultIndex Output slot used to preserve deterministic callback ordering.
	 * @param ActorClassToLoad Soft class that finished loading and should now be spawned.
	 * @param SpawnLocation World location used for the spawned actor.
	 * @param WeakSpawnOwner Actor owner forwarded to SpawnActor when still valid.
	 */
	void HandleSeededSpawnSoftActorLoadComplete(const int32 SeededSpawnBatchRequestId,
	                                            const int32 SpawnResultIndex,
	                                            const TSoftClassPtr<AActor>& ActorClassToLoad,
	                                            const FVector& SpawnLocation,
	                                            const TWeakObjectPtr<AActor>& WeakSpawnOwner);
	void TryCompleteSeededSpawnBatch(const int32 SeededSpawnBatchRequestId);
	int32 GetSeededChoiceIndex(const TArray<FSeededSpawnChoice>& Choices, const int32 GroupIndex);
	bool GetIsSeededChoiceConfigured(const FSeededSpawnChoice& SeededChoice) const;
	// For testing as standalone game.
	void SetGameDifficultyWithBackupSettingsFromPIE();
	// For testing as standalone game.
	void SetGameCampaignGenerationSettingsWithBackupSettingsFromPIE();
	int32 M_NextSeededSpawnBatchRequestId = 1;

	// Reaches the controller of every AI player.
	void PropagateGameDifficultyToEnemyStrategicAI(const FRTSGameDifficulty& GameDifficulty) const;
	void PropagateGameDifficultyToEnemyController(
		const AEnemyController* EnemyAIController,
		const FRTSGameDifficulty& GameDifficulty) const;
};
