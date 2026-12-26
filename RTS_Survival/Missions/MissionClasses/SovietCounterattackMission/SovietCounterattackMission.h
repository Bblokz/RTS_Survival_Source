// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once
#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/GameUI/InfoTakeover/InfoTakeoverSubsystem.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionCinematicTakeOverSession.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"

#include "SovietCounterattackMission.generated.h"

class AAircraftMaster;
class ACameraActor;
class AEnemyAirDrop;
class ALevelSequenceActor;
class ASovietCargoTrain;
class ARTSAsyncSpawner;
class ATankMaster;
class UMissionCinematicTakeOverSession;
class UNavigationSystemV1;
class UMovieSceneSequencePlayer;
class UStaticMesh;
class USovietCounterattackSettings;
class USovietCounterattackHeavyWaveSettings;
class UW_MissionTimer;
struct FSovietCounterattackDifficulty;

/** The three places a wave's units come from; each place's share of a wave attacks as its own group. */
UENUM()
enum class ESovietCounterattackSpawn : uint8
{
	Center,
	AirDrop,
	Train
};

/** One unit of the landing field queue; the queue runs across waves, four units (one per pad) per batch. */
USTRUCT()
struct FSovietCounterattackQueuedAirUnit
{
	GENERATED_BODY()

	FEnemyPlacementUnit Unit;
	int32 WaveNumber = 0;
};

/** One pad of the running landing field batch. */
USTRUCT()
struct FSovietCounterattackAirSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AEnemyAirDrop> AirDrop;

	UPROPERTY()
	TWeakObjectPtr<AActor> DeliveredUnit;

	// The unit is on the ground (or will never come: its air drop finished without it).
	bool bResolved = false;
	// Its aircraft delivered and left, or was shot down.
	bool bFinished = false;
};

/** A ground group (centre or train) whose units are still spawning. */
USTRUCT()
struct FSovietCounterattackGroundGroup
{
	GENERATED_BODY()

	int32 GroupId = INDEX_NONE;
	FVector RoadEntryCenter = FVector::ZeroVector;
	ESovietCounterattackSpawn Spawn = ESovietCounterattackSpawn::Center;
	int32 WaveNumber = 0;
	// The heavy wave's group: ordered by the mission's heavy-wave code once spawned, not by FinishGroundGroupIfDone.
	bool bIsHeavyWave = false;

	// One key per unit still spawning; each spawn resolves its key once (spawned or failed).
	TSet<int32> PendingSpawnKeys;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> Units;
};

/** What a heavy-wave unit slot holds; the front row is ordered so the priority tanks stand in the middle. */
UENUM()
enum class ESovietCounterattackHeavySlot : uint8
{
	HeavyTank,
	PriorityTank,
	Escort
};

/** Runtime state of the heavy wave (USovietCounterattackHeavyWaveSettings): spawn, cinematic, intel, line, icon. */
USTRUCT()
struct FSovietCounterattackHeavyWaveRuntime
{
	GENERATED_BODY()

	// Seconds after the waves started at which the wave spawns; negative while not scheduled.
	float SpawnDelaySeconds = -1.f;
	bool bSpawned = false;
	bool bGroupReady = false;
	bool bVoiceLinePlayed = false;
	// World time the presentation started waiting for another cinematic to end; negative while not waiting.
	float WaitStartWorldSeconds = -1.f;
	// EMissionCinematicTakeOverResult as int + 1; 0 while the shot has not ended (or never played).
	int32 CinematicResult = 0;
	bool bCinematicPlaying = false;
	int32 QueuedInfoTakeovers = 0;
	FName PriorityIconId = NAME_None;
	FVector CameraStart = FVector::ZeroVector;
	FVector CameraEnd = FVector::ZeroVector;
	float CinematicStartWorldSeconds = 0.f;
	bool bHidTimer = false;
	ESlateVisibility TimerVisibility = ESlateVisibility::Visible;

	// Slot kind per spawn index, and the unit that came out of each slot (null when it failed).
	TArray<ESovietCounterattackHeavySlot> SlotKinds;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> SlotUnits;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> PriorityTank;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> HeavyTank;

	UPROPERTY()
	TObjectPtr<UMissionCinematicTakeOverSession> Session = nullptr;

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera = nullptr;

	UPROPERTY()
	TObjectPtr<ALevelSequenceActor> SequenceActor = nullptr;

	FTimerHandle SpawnTimer;
	FTimerHandle CameraTimer;
	FTimerHandle PresentationTimer;
	FTimerHandle IconTimer;
};

/** Runtime state of the last wave's extra tank (USovietCounterattackSettings::LastWaveTank): its unit and marker. */
USTRUCT()
struct FSovietCounterattackLastWaveTankRuntime
{
	GENERATED_BODY()

	// The class the last wave's train carries for it; null when this difficulty has none (or before the last wave).
	TSoftClassPtr<ATankMaster> TankClass;

	// Its spawn was queued (on unload, or at the station without a train); it is no longer counted as undelivered.
	bool bSpawnQueued = false;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> Tank;

	FName MarkerId = NAME_None;
	FTimerHandle MarkerTimer;
};

/** One Soviet unit marked on the minimap after the Survive timer ran out. */
USTRUCT()
struct FSovietCounterattackRemainingUnit
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Unit;

	FName IconId = NAME_None;
};

/**
 * @brief Defend-the-base mission: a "Prepare to defend" countdown, then WaveCount Soviet waves (one every
 * SecondsBetweenWaves) under a "Survive" countdown of WaveCount x SecondsBetweenWaves; afterwards the player kills the
 * Soviet units still alive (counted in the objective, marked on the minimap) to complete it.
 * Each wave's units are drawn from the difficulty's pool and split as evenly as possible over three spawns: a grid
 * at the centre spawn, the landing field (Pe-8s, one unit per pad, batches of four) and a cargo train to the station.
 * Each spawn's share attack-moves as its own group along the shared route (with that spawn's offset) to the player HQ.
 * @note All values are in USovietCounterattackSettings (Settings); the Blueprint child only sets it.
 */
UCLASS(Blueprintable, EditInlineNew)
class USovietCounterattackMission : public UMissionBase
{
	GENERATED_BODY()

public:
	virtual void OnMissionComplete() override;
	virtual void OnMissionFailed() override;
	virtual void OnCleanUpMission() override;

	/**
	 * @brief Needs no settings, so the co-op rail unloads its trains with the same reachable slots.
	 * @param World World whose navigation the slots must reach.
	 * @param Center Grid centre, the middle of the front row.
	 * @param Count Slots wanted.
	 * @param FacingTarget Where the group heads; the rows trail away from it.
	 * @param InfantrySlots Slot i holds a squad (tested on the infantry navmesh); missing entries are vehicles.
	 * @param Spacing Distance between slots.
	 */
	TArray<FVector> BuildSpawnGridAt(UWorld* World, const FVector& Center, const int32 Count,
	                                 const FVector& FacingTarget, const TArray<bool>& InfantrySlots,
	                                 const float Spacing) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Soviet Counterattack")
	TObjectPtr<USovietCounterattackSettings> Settings = nullptr;

	// Debug/tests: the first wave comes now instead of when the prepare countdown runs out.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Soviet Counterattack")
	void SkipPreparation();

	/**
	 * @brief Keep the separate convoy bonus on its scripted route while counting its actual spawn.
	 * @param SpawnLocations Original rally for the bonus.
	 * @param TrainingOptions Unit choices for the bonus.
	 * @param WayPoints Attack route after the rally.
	 * @param TimeTillWave Scripted launch delay.
	 */
	UFUNCTION(BlueprintCallable, Category = "Soviet Counterattack")
	void LaunchCounterattackBonus(const TArray<FVector>& SpawnLocations, const TArray<FTrainingOption>& TrainingOptions,
	                              TArray<FVector> WayPoints, float TimeTillWave);

	// 0 = preparing, 1 = waves (survive timer running), 2 = kill the remaining Soviets, 3 = done.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	int32 GetPhase() const { return static_cast<int32>(M_Phase); }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	int32 GetSpawnedWaveCount() const { return M_SpawnedWaveCount; }

	// The stage is won, and its last wave still comes again and again (Settings: Repeating last wave).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	bool GetIsRepeatingLastWave() const;

	// Every Soviet unit this mission spawned that still lives.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	TArray<AActor*> GetLivingSovietUnits() const;

	// Where each unit of GetLivingSovietUnits is, same order (a squad's soldiers' centre, not its controller).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	TArray<FVector> GetLivingSovietUnitLocations() const;

	// Units still on their way (spawning, in an aircraft, on the train, or queued for the landing field).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	int32 GetUndeliveredUnitCount() const;

	// Kill-the-remaining phase: how many units have their own minimap icon (0 when marked per group).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	int32 GetRemainingUnitIconCount() const;

	// IDs of the attack group markers on the minimap (GetUnitGroupMarkerLocation gives each one's centre).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack")
	TArray<FName> GetGroupMarkerIds() const { return M_GroupMarkerIds; }

	// 0 = not started, 1 = Dig In takeover open, 2 = camera tour, 3 = done (the prepare countdown runs).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	int32 GetDigInIntroStage() const { return static_cast<int32>(M_IntroStage); }

	// Dig-in markers currently in the world (they stay for the prepare phase).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	TArray<AActor*> GetDigInMarkers() const;

	// Dig-in positions a dug-in player vehicle holds right now (prepare phase).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	int32 GetDigInPositionsHeld() const;

	// True once the all-positions-held reward was paid (when the waves started).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	bool GetAllPositionsRewardPaid() const { return bM_AllPositionsRewardPaid; }

	// Pad the arrival cinematic films (index into the landing pads), -1 before it is chosen.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	int32 GetArrivalPadIndex() const { return M_ArrivalPadIndex; }

	// 0 = not started, 1 = waiting for the first wave's aircraft, 2 = train shot, 3 = drop shot, 4 = over.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	int32 GetArrivalCinematicStage() const { return static_cast<int32>(M_ArrivalStage); }

	// How the arrival cinematic ended (EMissionCinematicTakeOverResult as int; 0 while it has not ended).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	int32 GetArrivalCinematicResult() const { return M_ArrivalResult; }

	// The camera of the arrival cinematic while it plays (tests: screenshot / location checks).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	AActor* GetArrivalCinematicCamera() const;

	// The arrival cinematic's takeover session while it plays (tests can skip it like the player would).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	UMissionCinematicTakeOverSession* GetArrivalCinematicSession() const { return M_ArrivalSession; }

	/**
	 * @brief Plays the base reinforcements line and flies BaseReinforcements' vehicles for the player's faction into
	 * the base, one aircraft each. Runs on its own once the first wave's arrival cinematic is over; only once.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	void DropBaseReinforcements();

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Presentation")
	bool GetBaseReinforcementsDropped() const { return bM_BaseReinforcementsDropped; }

	// ---- Heavy wave (Settings->HeavyWave) ----
	// Debug/tests: the heavy wave comes now (waves phase only, once).
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	void SpawnHeavyWaveNow();

	// Seconds after the first wave at which the heavy wave comes; negative when it is not scheduled.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	float GetHeavyWaveSpawnDelaySeconds() const { return M_HeavyWave.SpawnDelaySeconds; }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	bool GetHasHeavyWaveSpawned() const { return M_HeavyWave.bSpawned; }

	// The heavy wave's living units in slot order (front row left to right, then the escorts).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	TArray<AActor*> GetHeavyWaveUnits() const;

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	ATankMaster* GetHeavyWavePriorityTank() const { return M_HeavyWave.PriorityTank.Get(); }

	// Minimap icon on the priority tank; None once it died (or before it spawned).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	FName GetHeavyWavePriorityIconId() const { return M_HeavyWave.PriorityIconId; }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	bool GetIsHeavyWaveCinematicPlaying() const { return M_HeavyWave.bCinematicPlaying; }

	// How the heavy-wave shot ended: EMissionCinematicTakeOverResult as int + 1; 0 while not ended or never played.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	int32 GetHeavyWaveCinematicResult() const { return M_HeavyWave.CinematicResult; }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	UMissionCinematicTakeOverSession* GetHeavyWaveCinematicSession() const { return M_HeavyWave.Session; }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	int32 GetHeavyWaveQueuedInfoTakeovers() const { return M_HeavyWave.QueuedInfoTakeovers; }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Heavy Wave")
	bool GetHasHeavyWaveVoiceLinePlayed() const { return M_HeavyWave.bVoiceLinePlayed; }

	// ---- Last wave tank (Settings->LastWaveTank) ----
	// The extra tank of the last wave once it spawned (null before, after it died, or on a difficulty without one).
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Last Wave Tank")
	ATankMaster* GetLastWaveTank() const { return M_LastWaveTank.Tank.Get(); }

	// Its minimap marker; None before it spawned and once it died.
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Soviet Counterattack|Last Wave Tank")
	FName GetLastWaveTankMarkerId() const { return M_LastWaveTank.MarkerId; }

	// The first wave's arrival cinematic is over: it finished, was skipped, or never played (bWasShown false).
	UFUNCTION(BlueprintImplementableEvent, Category = "Soviet Counterattack|Presentation")
	void BP_OnArrivalCinematicOver(const bool bWasShown, const bool bWasSkipped);

protected:
	virtual void ConfigureSingleWaveEntry(TArray<FAttackWaveElement>& Elements, TArray<FVector>& Waypoints) const override;
	virtual void OnMissionStartedNative() override;
	virtual void OnCameraTourFinishedNative(const int32 ID, const bool bWasShown) override;

private:
	enum class EPhase : uint8
	{
		Preparing,
		Waves,
		KillRemaining,
		Done,
		// Completed, but the last wave keeps coming until the railway is sabotaged.
		RepeatLastWave
	};

	EPhase M_Phase = EPhase::Preparing;

	// Difficulty values copied at the start.
	int32 M_WaveCount = 0;
	int32 M_SecondsBetweenWaves = 1;
	int32 M_SpawnedWaveCount = 0;

	FTimerHandle M_PrepareTimer;
	FTimerHandle M_WaveTimer;
	FTimerHandle M_SurviveEndTimer;
	FTimerHandle M_RemainingPollTimer;
	FTimerHandle M_RoadTourTimer;
	FTimerHandle M_RepeatWaveTimer;

	void RepeatWave_StartIfWanted(AMissionManager* MissionManager);
	void RepeatWave_Send();
	bool RepeatWave_GetIsRailwayWorking() const;
	// Resolved at spawn time, before visibility changes can switch the preferred edge.
	FVector M_RoadTourEntry = FVector::ZeroVector;
	ESovietCounterattackSpawn M_RoadTourSpawn = ESovietCounterattackSpawn::Center;
	void ScheduleRoadTour();
	void PlayRoadTour();
	void RefreshLiveObjective(int32 AliveCount);
	void OnBonusSpawned(int32 WaveId, const TArray<AActor*>& Units);

	UPROPERTY()
	TWeakObjectPtr<UW_MissionTimer> M_TimerWidget;

	// Every unit this mission spawned (alive or not).
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_SpawnedUnits;

	int32 M_NextGroupId = 1;

	// ----- Start -----
	bool GetHasValidSettings() const;
	const FSovietCounterattackDifficulty* GetDifficulty() const;
	void Start_Preparation();
	// The "Prepare to defend" countdown (and the timer widget); runs once the dig-in intro is over.
	void Start_PrepareCountdown();
	int32 M_PrepareSeconds = 0;
	bool bM_PrepareCountdownStarted = false;

	// ----- Dig-in intro (takeover -> markers -> tour -> countdown) -----
	enum class EIntroStage : uint8
	{
		NotStarted,
		Takeover,
		Tour,
		Done
	};

	EIntroStage M_IntroStage = EIntroStage::NotStarted;
	int32 M_DigInTakeoverRequestId = INDEX_NONE;
	// The takeover can finish inside the queue call, before its request id is known.
	bool bM_IntroTakeoverQueuing = false;
	bool bM_IntroTakeoverFinishedWhileQueuing = false;
	FDelegateHandle M_DigInTakeoverHandle;
	FTimerHandle M_IntroVoiceLineTimer;

	// One slot per dig-in position (MarkerLocations order); a slot is empty when its marker could not spawn.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_DigInMarkers;

	// Minimap icon per position; NAME_None while the position is held (or the icon failed).
	TArray<FName> M_DigInMarkerIconIds;

	// Ground location of each position and whether a dug-in player vehicle holds it now.
	TArray<FVector> M_DigInPositions;
	TArray<bool> M_PositionHeld;
	FTimerHandle M_PositionPollTimer;
	bool bM_FirstPositionLinePlayed = false;
	bool bM_AllPositionsRewardPaid = false;

	void Positions_Poll();
	void Positions_SetHeld(const int32 Index, const bool bHeld);
	void Positions_SetIcon(const int32 Index, const bool bShow);
	void Positions_SetMarkerText(const int32 Index, const FText& Text) const;
	// Shows or hides a marker's ghost wall and arrow (every primitive but its text widget).
	void Positions_SetMarkerGhostVisible(const int32 Index, const bool bVisible) const;
	/** @return The position a dug-in player vehicle holds (closest in PositionRadius), or INDEX_NONE. */
	int32 Positions_FindHeldIndex(const ATankMaster* Tank) const;
	void Positions_RefreshObjective();
	// Pays AllPositionsHeldReward (and plays its line) when every position is held as the waves start.
	void Positions_OnWavesStart();

	void Intro_Start();
	void Intro_OnTakeoverFinished(const int32 RequestId, const EInfoTakeoverRequestResult Result);
	void Intro_SpawnMarkers();
	void Intro_RemoveMarkers();
	// Lifts the fog over the dig-in positions for the tour (and a while after), so the ridges are seen.
	void Intro_RevealPositions();
	void Intro_StartTour();
	// Polls until the tour shows its first shot, then starts the voice line after its delay.
	void Intro_WaitForFirstTourShot();
	void Intro_Finish();
	void Intro_UnbindTakeover();
	FVector Intro_GetGroundLocation(const FVector& Location) const;
	void SetObjective(const FText& Title, const FText& Description);

	// ----- Waves -----
	void OnPreparationOver();
	void SpawnNextWave();
	/**
	 * @brief Sends one rolled wave on its way over the three spawns.
	 * @param Difficulty The mission's difficulty values.
	 * @param WaveNumber Which wave's numbers to roll, counting from 1.
	 * @param bArmArrivalCinematic The first wave's first aircraft or train is filmed.
	 */
	void SendWave(const FSovietCounterattackDifficulty& Difficulty, const int32 WaveNumber,
	              const bool bArmArrivalCinematic);
	void OnSurviveTimerOver();
	TArray<FEnemyPlacementUnit> RollWaveUnits(const FSovietCounterattackDifficulty& Difficulty, const int32 WaveNumber) const;
	// Splits the units as evenly as possible over the three spawns (leftovers go to random spawns); everything goes to
	// the train with Spawns.bAllUnitsByTrain.
	void SplitOverSpawns(TArray<FEnemyPlacementUnit> Units, TArray<FEnemyPlacementUnit>& OutCenter,
	                     TArray<FEnemyPlacementUnit>& OutAirDrop, TArray<FEnemyPlacementUnit>& OutTrain) const;

	// ----- Groups and route -----
	FVector GetHQLocation() const;
	// The spawn's route points (AttackRoute, or TrainAttackRoute for the station), then the HQ, shifted by the spawn's
	// offset and projected.
	TArray<FVector> BuildRoute(const ESovietCounterattackSpawn Spawn, const FVector& GroupLocation) const;
	const TArray<FVector>& GetAttackRoutePoints(const ESovietCounterattackSpawn Spawn) const;
	FVector2D GetRouteOffset(const ESovietCounterattackSpawn Spawn) const;
	void RegisterSpawnedUnit(AActor* Unit);
	// Attack-moves the group along its spawn's route after OrderDelaySeconds.
	void OrderGroupAfterDelay(const TArray<TWeakObjectPtr<AActor>>& Units, const ESovietCounterattackSpawn Spawn,
	                          const int32 WaveNumber);
	void OrderGroup(const TArray<TWeakObjectPtr<AActor>>& Units, const ESovietCounterattackSpawn Spawn,
	                const int32 WaveNumber);
	FName MakeGroupMarkerId(const ESovietCounterattackSpawn Spawn, const int32 WaveNumber, const int32 GroupId) const;

	// Group markers currently on the minimap (removed when the remaining phase starts, unless it marks per group).
	TArray<FName> M_GroupMarkerIds;

	// ----- Ground spawns (centre grid, station grid) -----
	bool UsesRoadEntry(ESovietCounterattackSpawn Spawn) const;

	/**
	 * @brief Keep the station and centre groups apart on the same road.
	 * @param Spawn Which rally the group will visit.
	 * @param SlotCount Includes the optional last-wave tank.
	 * @return World positions with spawn lift, or empty when the data has too few slots.
	 */
	TArray<FVector> BuildRoadEntryGrid(ESovietCounterattackSpawn Spawn, int32 SlotCount) const;

	UPROPERTY()
	TArray<FSovietCounterattackGroundGroup> M_GroundGroups;

	/**
	 * @brief Spawns one ground group on its grid or road entry; it attack-moves once its last unit is in.
	 * @param Units The group's units (subtypes).
	 * @param Spawn Where the group comes from (route, offset and minimap marker).
	 * @param WaveNumber The wave, counting from 1.
	 * @param Center Grid centre or first rally for road arrivals.
	 * @param bWithLastWaveTank Also spawns the last wave's extra tank (exact class) at the head of the group.
	 */
	void SpawnGroundGroup(const TArray<FEnemyPlacementUnit>& Units, const ESovietCounterattackSpawn Spawn,
	                      const int32 WaveNumber, const FVector& Center, const bool bWithLastWaveTank = false);
	// InfantrySlots[i]: slot i holds a squad (tested on the infantry navmesh); missing entries are vehicles.
	TArray<FVector> BuildSpawnGrid(const FVector& Center, const int32 Count, const FVector& FacingTarget,
	                               const TArray<bool>& InfantrySlots) const;
	void OnGroundUnitSpawned(const int32 GroupId, const int32 SpawnKey, AActor* SpawnedActor);
	void FinishGroundGroupIfDone(const int32 GroupId);

	// ----- Landing field -----
	TArray<FSovietCounterattackQueuedAirUnit> M_AirQueue;

	UPROPERTY()
	TArray<FSovietCounterattackAirSlot> M_AirSlots;

	// Wave of the running batch's units (the batch's first unit's wave).
	int32 M_AirBatchWave = 0;
	bool bM_AirBatchOrdered = false;
	int32 M_AirDropSerial = 0;

	void AirDrop_LaunchNextBatchIfIdle();
	void AirDrop_OnUnitDelivered(AEnemyAirDrop* AirDrop, AActor* Unit);
	UFUNCTION()
	void AirDrop_OnFinished(AEnemyAirDrop* AirDrop);
	FSovietCounterattackAirSlot* AirDrop_FindSlot(const AEnemyAirDrop* AirDrop);
	void AirDrop_CheckBatch();
	FVector AirDrop_GetPadLocation(const int32 PadIndex) const;
	// A settings point with z 0 is traced to the ground below it (then the navmesh); other points are used as is.
	FVector Spawn_GetGroundLocation(const FVector& Point) const;
	void AirDrop_ClearBatch(const bool bDestroyAirDrops);

	// ----- Train -----
	struct FPendingTrainRun
	{
		TWeakObjectPtr<ASovietCargoTrain> Train;
		TArray<FEnemyPlacementUnit> Units;
		int32 WaveNumber = 0;
		// Carries the last wave's extra tank on its own flatcar (cleared once it unloads).
		bool bCarriesLastWaveTank = false;
		FTimerHandle UnloadTimer;
		FTimerHandle DepartTimer;
	};

	TArray<FPendingTrainRun> M_TrainRuns;

	// Trains wait here while another one is on the rails (one track).
	struct FQueuedTrain
	{
		TArray<FEnemyPlacementUnit> Units;
		int32 WaveNumber = 0;
		bool bCarriesLastWaveTank = false;
	};

	TArray<FQueuedTrain> M_TrainQueue;

	// The first wave's train waits for the arrival cinematic (see FSovietCounterattackArrivalCinematicSettings).
	bool bM_HoldTrainForCinematic = false;

	void Train_Start(const TArray<FEnemyPlacementUnit>& Units, const int32 WaveNumber,
	                 const bool bCarriesLastWaveTank = false);
	void Train_StartNextIfIdle();
	bool GetCanUseTrain() const;
	void Train_OnArrived(ASovietCargoTrain* Train);
	void Train_OnDeparted(ASovietCargoTrain* Train);
	void Train_Unload(ASovietCargoTrain* Train);
	FPendingTrainRun* Train_FindRun(const ASovietCargoTrain* Train);

	// ----- First wave arrival cinematic -----
	enum class EArrivalStage : uint8
	{
		NotStarted,
		Waiting,
		TrainShot,
		DropShot,
		Over
	};

	EArrivalStage M_ArrivalStage = EArrivalStage::NotStarted;
	int32 M_ArrivalResult = 0;
	FTimerHandle M_ArrivalPollTimer;
	FTimerHandle M_ArrivalCameraTimer;
	float M_ArrivalWaitSeconds = 0.f;
	// Pad (index into M_AirSlots / LandingPadCenters) the drop shot films.
	int32 M_ArrivalPadIndex = INDEX_NONE;
	FVector M_ArrivalPadGround = FVector::ZeroVector;
	// Closing speed of the filmed aircraft (cm/s, smoothed) and its last 2D distance to the pad.
	float M_ArrivalClosingSpeed = 0.f;
	float M_ArrivalLastPadDistance = -1.f;
	bool bM_ArrivalTrainReleased = false;
	// The first wave has a train, held back so the cinematic opens on it.
	bool bM_ArrivalFilmsTrain = false;
	// The mission timer widget was collapsed for the cinematic.
	bool bM_ArrivalHidTimer = false;
	ESlateVisibility M_ArrivalTimerVisibility = ESlateVisibility::SelfHitTestInvisible;
	FVector M_ArrivalTrainDirection = FVector::ForwardVector;
	bool bM_ArrivalUnitDelivered = false;
	// Sequence seconds at which the drop shot starts / the shot should end.
	float M_ArrivalDropShotStart = 0.f;
	FVector M_ArrivalTrainCameraLocation = FVector::ZeroVector;
	FVector M_ArrivalLookAt = FVector::ZeroVector;
	bool bM_ArrivalHasLookAt = false;

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> M_ArrivalAircraft;

	// The filmed pad's unit once it is on the ground; the drop shot ends looking at it.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_ArrivalDeliveredUnit;

	// Game speed before the cinematic slowed it (Cinematic.TimeDilation); restored when it ends.
	float M_ArrivalPreviousTimeDilation = 1.f;
	bool bM_ArrivalChangedTimeDilation = false;

	UPROPERTY()
	TObjectPtr<ACameraActor> M_ArrivalCamera = nullptr;

	UPROPERTY()
	TObjectPtr<ALevelSequenceActor> M_ArrivalSequenceActor = nullptr;

	UPROPERTY()
	TObjectPtr<UMissionCinematicTakeOverSession> M_ArrivalSession = nullptr;

	void Arrival_Arm(const TArray<FEnemyPlacementUnit>& AirUnits, const bool bHasTrain);
	void Arrival_Poll();
	AAircraftMaster* Arrival_FindAircraft() const;
	void Arrival_ReleaseTrain();
	bool Arrival_StartCinematic();
	// The runtime camera both shots film through (field of view from the settings).
	bool Arrival_SpawnCamera();
	/** @brief Fixes the train shot's camera ahead of the train's front flatcar, beside and above the rails. */
	void Arrival_SetupTrainShot(const ASovietCargoTrain& Train, const float TrainShotSeconds);
	/** @return The 2D direction of travel of the train path at the point closest to Location. */
	FVector Arrival_GetTrackDirectionAt(const FVector& Location) const;
	void Arrival_TickCamera();
	void Arrival_EnterDropShot();
	void Arrival_OnUnitDelivered(AActor* Unit);
	void Arrival_SetSequenceLength(const float Seconds) const;
	float Arrival_GetSequenceSeconds() const;
	UMovieSceneSequencePlayer* Arrival_GetPlayer() const;
	UFUNCTION()
	void Arrival_OnSessionCompleted(EMissionCinematicTakeOverResult Result);
	// Stops waiting / playing; bReleaseTrain lets a held train go.
	void Arrival_Clear(const bool bReleaseTrain);
	// Once per mission, from every way the arrival cinematic can end (not from the clean-up).
	void Arrival_OnOver();
	bool bM_ArrivalOverHandled = false;

	// ----- Base reinforcements (BaseReinforcements) -----
	bool bM_BaseReinforcementsDropped = false;
	FTimerHandle M_BaseReinforcementsTimer;
	void DropReinforcementsFor(uint8 Player);
	FVector BaseReinforcements_GetLandingPoint(uint8 Player) const;
	/** @return The HQ (or the fallback point) plus OffsetFromHQ on the navmesh, ClearanceRadius from buildings. */
	FVector BaseReinforcements_GetDropPoint(uint8 Player, const FVector& OffsetFromHQ, float ClearanceRadius) const;
	/** @return The faction's cargo plane payload: subtypes with their class overrides, Tank_None entries left out. */
	FPlayerAirDropPayload BaseReinforcements_BuildPayload(bool bStrikeDivision) const;
	/** Lands the faction's glider tank, if it has one. @return True when a glider was launched. */
	bool BaseReinforcements_LaunchGlider(uint8 Player, UPlayerAirDropSubsystem* AirDrop, bool bStrikeDivision);

	// ----- Kill the remaining Soviets -----
	UPROPERTY()
	TArray<FSovietCounterattackRemainingUnit> M_RemainingUnits;

	int32 M_NextRemainingIconIndex = 0;

	/** @brief bCancelArrivalsWhenSurviveOver: calls off everything that is not on the map yet. */
	void Arrivals_CancelPending();
	void Remaining_Start();
	// Settings->bMarkRemainingPerGroup, with the group markers on (bMarkAttackGroupsOnMiniMap).
	bool GetMarksRemainingPerGroup() const;
	void Remaining_Poll();
	void Remaining_AddUnit(AActor* Unit);
	void Remaining_RefreshObjective(const int32 AliveCount);

	void ClearRuntime(const bool bDestroyPendingActors);

	// ----- Last wave tank (Settings->LastWaveTank) -----
	UPROPERTY()
	FSovietCounterattackLastWaveTankRuntime M_LastWaveTank;

	/** @return True when this wave brings the extra tank; the class is kept in M_LastWaveTank for its spawn. */
	bool LastWaveTank_PrepareForWave(const int32 WaveNumber);
	/** @return False when the spawn could not be queued (error reported); the tank is then dropped. */
	bool LastWaveTank_QueueSpawn(ARTSAsyncSpawner* AsyncSpawner, const int32 GroupId, const int32 SpawnKey,
	                             const FVector& Location, const FRotator& Facing);
	void LastWaveTank_OnSpawned(AActor* SpawnedActor);
	void LastWaveTank_PollMarker();
	void LastWaveTank_RemoveMarker();
	void LastWaveTank_Clear();
	// Cargo mesh of the extra flatcar (LastWaveTank.CargoMesh, else the next of Train.CargoTankMeshes).
	UStaticMesh* LastWaveTank_GetCargoMesh(const int32 CargoIndex) const;

	// ----- Heavy wave (SovietCounterattackHeavyWave.cpp) -----
	UPROPERTY()
	FSovietCounterattackHeavyWaveRuntime M_HeavyWave;

	const USovietCounterattackHeavyWaveSettings* HeavyWave_GetSettings() const;
	// From OnPreparationOver: times the wave at SurviveTimeFraction of the Survive countdown.
	void HeavyWave_Schedule();
	void HeavyWave_Spawn();
	/**
	 * @brief Lays out the group behind the centre spawn: the front row with the priority tanks in the middle, the
	 * escorts in a row behind.
	 * @param OutLocations Ground spawn location per slot.
	 * @param OutFacing Rotation every unit spawns with (towards its route).
	 * @return Slot kinds in spawn order; empty when the settings give no units.
	 */
	/** Settings->bTriggerVictoryOnComplete: the map is won DelaySeconds after the counterattack's last Soviet died. */
	static void ScheduleVictory(AMissionManager* MissionManager, UWorld* World, const float DelaySeconds);

	TArray<ESovietCounterattackHeavySlot> HeavyWave_BuildSlots(TArray<FVector>& OutLocations, FRotator& OutFacing) const;
	/**
	 * @brief A spawn slot on its unit's navmesh (infantry, or heavy tank for any vehicle) with a full path to the
	 * group's spawn point: the wanted spot, else pulled in towards the row centre and stepped forward (towards the
	 * route). Owner 2026-12-04: slots at the map edge put squads off the navmesh, where they never moved.
	 * @return The slot location; the projected spawn point when nothing near is reachable.
	 */
	FVector FindReachableSpawnSlot(UNavigationSystemV1* NavSystem, const bool bInfantry, const FVector& RowCentre,
	                               const FVector& LateralOffset, const FVector& Forward, const float Spacing,
	                               const FVector& GroupFront, const FVector& FacingTarget, const int32 SlotIndex,
	                               const TCHAR* LogTag) const;
	void HeavyWave_OnSlotSpawned(const int32 GroupId, const int32 SpawnKey, const int32 SlotIndex,
	                             AActor* SpawnedActor);
	// From FinishGroundGroupIfDone: orders the group in slot order, then starts the icon and the presentation.
	void HeavyWave_OnGroupReady(const FSovietCounterattackGroundGroup& Group);
	void HeavyWave_AddPriorityIcon();
	void HeavyWave_PollPriorityIcon();
	void HeavyWave_RemovePriorityIcon();
	// Waits for another cinematic (the arrival) or an open takeover to end, then plays the shot and queues the intel.
	void HeavyWave_TryStartPresentation();
	bool HeavyWave_StartCinematic();
	void HeavyWave_TickCamera();
	UFUNCTION()
	void HeavyWave_OnSessionCompleted(EMissionCinematicTakeOverResult Result);
	void HeavyWave_ClearCinematic();
	void HeavyWave_QueueInfoTakeovers();
	// Plays the line once the shot is over and no info takeover is open or queued.
	void HeavyWave_PollVoiceLine();
	void HeavyWave_Clear();
};
