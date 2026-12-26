// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

#include "Camera/CameraActor.h"
#include "Components/WidgetComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Missions/MissionProps/SovietCargoTrain/SovietCargoTrain.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace SovietCounterattackConstants
{
	constexpr float RemainingPollSeconds = 0.5f;
	// Ground spawn keys: GroupId * this + unit index.
	constexpr int32 SpawnKeysPerGroup = 1000;
	// Ground under a landing pad: traced from this far above and below the configured point.
	constexpr float PadTraceHalfHeight = 20000.f;
	constexpr float SpawnZLift = 50.f;
	// Seconds an air drop actor of a finished batch lives on (it is still inside its own broadcast).
	constexpr float FinishedAirDropLifeSpan = 1.f;
	// ID of the dig-in camera tour (handed back in OnCameraTourFinishedNative).
	constexpr int32 DigInTourId = 7301;
	// How often the intro checks whether the tour's first shot is on screen (to start the voice line).
	constexpr float IntroVoiceLinePollSeconds = 0.2f;
	// How often the dig-in positions are checked for dug-in player vehicles.
	constexpr float PositionPollSeconds = 0.5f;
	// Drop shot, after the filmed unit is on the ground: the camera turns to it.
	constexpr float ArrivalUnitLookLift = 150.f;
	// Dig-in markers: the ground under a marker point is traced this far above and below it.
	constexpr float MarkerTraceHalfHeight = 3000.f;
	// Arrival cinematic: how often the filmed aircraft is checked while waiting, and the closing-speed smoothing.
	constexpr float ArrivalPollSeconds = 0.1f;
	constexpr float ArrivalClosingSpeedBlend = 0.35f;
	// Below this closing speed (cm/s) the aircraft is not on its way in; within this 2D distance it is at the pad.
	constexpr float ArrivalMinClosingSpeed = 50.f;
	constexpr float ArrivalAtPadDistance = 1500.f;
	// Drop shot: the camera looks between the pad and the aircraft; the aircraft offset counts up to this length.
	constexpr float ArrivalMaxLookOffset = 5000.f;
	constexpr float ArrivalLookAtInterpSpeed = 2.5f;
	constexpr float ArrivalLookAtLift = 200.f;
	constexpr float ArrivalTrainLookLift = 150.f;
	// The sequence actor and camera outlive the session by this much (it ends inside the player's broadcast).
	constexpr float ArrivalActorLifeSpan = 0.5f;
	// Fog stays lifted a little longer than the cinematic.
	constexpr float ArrivalRevealExtraSeconds = 3.f;

	const FName MarkerSetTextEventName(TEXT("SetText"));

	struct FMarkerSetTextParams
	{
		FText NewText;
	};
}

namespace SovietCounterattackMissionFilePrivate
{
	FVector GetUnitLocation(const AActor* Unit)
	{
		if (const ICommands* Commands = Cast<ICommands>(Unit))
		{
			return Commands->GetOwnerLocation();
		}
		return IsValid(Unit) ? Unit->GetActorLocation() : FVector::ZeroVector;
	}

	FString GetSpawnName(const ESovietCounterattackSpawn Spawn)
	{
		switch (Spawn)
		{
		case ESovietCounterattackSpawn::Center:
			return TEXT("Center");
		case ESovietCounterattackSpawn::AirDrop:
			return TEXT("AirDrop");
		case ESovietCounterattackSpawn::Train:
			return TEXT("Train");
		default:
			return TEXT("Unknown");
		}
	}

	/**
	 * @brief The timer entries of the waves phase, in order, on the same clock as the wave timers: one "Survive"
	 * entry over all waves, or with bPerWaveTimer one entry of SecondsBetweenWaves per wave (the next wave's number,
	 * and after the last wave the hold-out label). Both add up to WaveCount x SecondsBetweenWaves.
	 */
	TArray<FTimerLifeTime> GetWavesPhaseCountdowns(const USovietCounterattackSettings& Settings, const int32 WaveCount,
	                                               const int32 SecondsBetweenWaves)
	{
		TArray<FTimerLifeTime> Countdowns;
		if (WaveCount <= 0 || SecondsBetweenWaves <= 0)
		{
			return Countdowns;
		}
		if (not Settings.bPerWaveTimer)
		{
			FTimerLifeTime& Survive = Countdowns.AddDefaulted_GetRef();
			Survive.M_TimerText = Settings.SurviveTimerText;
			Survive.M_Time = WaveCount * SecondsBetweenWaves;
			return Countdowns;
		}
		for (int32 WaveNumber = 1; WaveNumber <= WaveCount; ++WaveNumber)
		{
			FTimerLifeTime& Countdown = Countdowns.AddDefaulted_GetRef();
			Countdown.M_Time = SecondsBetweenWaves;
			if (WaveNumber == WaveCount)
			{
				Countdown.M_TimerText = Settings.LastWaveTimerText;
				continue;
			}
			FFormatNamedArguments Args;
			Args.Add(TEXT("Next"), WaveNumber + 1);
			Args.Add(TEXT("Total"), WaveCount);
			Countdown.M_TimerText = FText::Format(Settings.NextWaveTimerText, Args);
		}
		return Countdowns;
	}
}

// ------------------------------------------------------------------
// Mission lifetime
// ------------------------------------------------------------------

void USovietCounterattackMission::OnMissionStartedNative()
{
	Super::OnMissionStartedNative();
	ClearRuntime(true);
	M_RoadTourEntry = FVector::ZeroVector;
	if (not GetHasValidSettings())
	{
		return;
	}
	Start_Preparation();
}

void USovietCounterattackMission::OnMissionComplete()
{
	M_Phase = EPhase::Done;
	ClearRuntime(false);
	// Read before Super: the manager may release a completed mission.
	const bool bTriggerVictory = IsValid(Settings) && Settings->bTriggerVictoryOnComplete;
	const float VictoryDelaySeconds = IsValid(Settings) ? Settings->VictoryDelaySeconds : 0.f;
	AMissionManager* const MissionManager = GetMissionManagerChecked();
	UWorld* const World = GetWorld();
	Super::OnMissionComplete();
	if (bTriggerVictory)
	{
		ScheduleVictory(MissionManager, World, VictoryDelaySeconds);
		return;
	}
	RepeatWave_StartIfWanted(MissionManager);
}

void USovietCounterattackMission::RepeatWave_StartIfWanted(AMissionManager* MissionManager)
{
	UWorld* const World = GetWorld();
	if (not IsValid(Settings) || Settings->RepeatLastWaveSeconds <= 0.f || M_WaveCount <= 0
		|| not IsValid(MissionManager) || World == nullptr)
	{
		return;
	}
	MissionManager->HoldEndedMission(this);
	M_Phase = EPhase::RepeatLastWave;
	World->GetTimerManager().SetTimer(M_RepeatWaveTimer, this, &USovietCounterattackMission::RepeatWave_Send,
	                                  Settings->RepeatLastWaveSeconds, true);
}

void USovietCounterattackMission::RepeatWave_Send()
{
	const FSovietCounterattackDifficulty* Difficulty = GetDifficulty();
	UWorld* const World = GetWorld();
	if (M_Phase != EPhase::RepeatLastWave || Difficulty == nullptr || World == nullptr)
	{
		return;
	}
	if (not RepeatWave_GetIsRailwayWorking())
	{
		// The mission object stays held: a repeat that is already on its way still uses it.
		World->GetTimerManager().ClearTimer(M_RepeatWaveTimer);
		UE_LOG(LogTemp, Display, TEXT("SOVIET_COUNTERATTACK the railway is sabotaged: no more waves"));
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("SOVIET_COUNTERATTACK the railway still runs: wave %d again"), M_WaveCount);
	// An earlier repeat's heavy tank may still drive around; its marker goes to the new one.
	LastWaveTank_RemoveMarker();
	SendWave(*Difficulty, M_WaveCount, false);
}

bool USovietCounterattackMission::GetIsRepeatingLastWave() const
{
	const UWorld* const World = GetWorld();
	return World != nullptr && World->GetTimerManager().IsTimerActive(M_RepeatWaveTimer);
}

bool USovietCounterattackMission::RepeatWave_GetIsRailwayWorking() const
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings) || Settings->RailwayTargetClasses.IsEmpty())
	{
		return World != nullptr;
	}
	for (const TSoftClassPtr<AActor>& TargetClass : Settings->RailwayTargetClasses)
	{
		// A class that is not loaded has no actor on the map.
		UClass* const LoadedClass = TargetClass.Get();
		if (LoadedClass == nullptr)
		{
			continue;
		}
		for (TActorIterator<AActor> It(World, LoadedClass); It; ++It)
		{
			if (RTSFunctionLibrary::RTSIsValid(*It))
			{
				return true;
			}
		}
	}
	return false;
}

void USovietCounterattackMission::ScheduleVictory(AMissionManager* MissionManager, UWorld* World,
                                                  const float DelaySeconds)
{
	if (not IsValid(MissionManager))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission: no mission manager, so no victory.");
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("SOVIET_COUNTERATTACK every Soviet unit is dead: victory in %.1f s"), DelaySeconds);
	if (not IsValid(World) || DelaySeconds <= 0.f)
	{
		MissionManager->TriggerVictory(false);
		return;
	}
	// The timer holds the manager, not this mission: a completed mission may be released before it fires.
	TWeakObjectPtr<AMissionManager> WeakMissionManager(MissionManager);
	FTimerHandle VictoryTimerHandle;
	World->GetTimerManager().SetTimer(VictoryTimerHandle, FTimerDelegate::CreateLambda([WeakMissionManager]()
	{
		if (WeakMissionManager.IsValid())
		{
			WeakMissionManager->TriggerVictory(false);
		}
	}), DelaySeconds, false);
}

void USovietCounterattackMission::OnMissionFailed()
{
	M_Phase = EPhase::Done;
	ClearRuntime(false);
	Super::OnMissionFailed();
}

void USovietCounterattackMission::OnCleanUpMission()
{
	ClearRuntime(true);
	Super::OnCleanUpMission();
}

void USovietCounterattackMission::ClearRuntime(const bool bDestroyPendingActors)
{
	Arrival_Clear(false);
	HeavyWave_Clear();
	LastWaveTank_Clear();
	Intro_UnbindTakeover();
	Intro_RemoveMarkers();
	if (M_IntroStage != EIntroStage::NotStarted)
	{
		M_IntroStage = EIntroStage::Done;
	}
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_IntroVoiceLineTimer);
		World->GetTimerManager().ClearTimer(M_BaseReinforcementsTimer);
	}
	if (UWorld* const World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(M_PrepareTimer);
		Timers.ClearTimer(M_WaveTimer);
		Timers.ClearTimer(M_SurviveEndTimer);
		Timers.ClearTimer(M_RemainingPollTimer);
		Timers.ClearTimer(M_RoadTourTimer);
		Timers.ClearTimer(M_RepeatWaveTimer);
		for (FPendingTrainRun& Run : M_TrainRuns)
		{
			Timers.ClearTimer(Run.UnloadTimer);
			Timers.ClearTimer(Run.DepartTimer);
		}
	}
	if (M_TimerWidget.IsValid())
	{
		M_TimerWidget->RemoveFromParent();
	}
	M_TimerWidget.Reset();

	AirDrop_ClearBatch(bDestroyPendingActors);
	M_AirQueue.Empty();

	for (FPendingTrainRun& Run : M_TrainRuns)
	{
		ASovietCargoTrain* Train = Run.Train.Get();
		if (not IsValid(Train))
		{
			continue;
		}
		Train->OnArrived.RemoveAll(this);
		Train->OnDeparted.RemoveAll(this);
		if (bDestroyPendingActors)
		{
			Train->Destroy();
		}
		else if (Train->GetHasArrived())
		{
			Train->HideCargo();
			Train->Depart();
		}
	}
	M_TrainRuns.Empty();
	M_TrainQueue.Empty();

	for (const FSovietCounterattackRemainingUnit& Remaining : M_RemainingUnits)
	{
		if (not Remaining.IconId.IsNone())
		{
			RemoveCustomMiniMapIcon(Remaining.IconId);
		}
	}
	M_RemainingUnits.Empty();
	for (const FName& MarkerId : M_GroupMarkerIds)
	{
		// Tracking an ID with no units removes its marker.
		TrackUnitGroupOnMiniMap(MarkerId, {}, FVector::ZeroVector);
	}
	M_GroupMarkerIds.Empty();
	M_GroundGroups.Empty();
}

bool USovietCounterattackMission::GetHasValidSettings() const
{
	if (not IsValid(Settings))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + " has no Settings data asset.");
		return false;
	}
	if (Settings->AttackRoute.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the settings' AttackRoute is "
			"empty; groups only drive to the player HQ.");
	}
	return true;
}

const FSovietCounterattackDifficulty* USovietCounterattackMission::GetDifficulty() const
{
	if (not IsValid(Settings))
	{
		return nullptr;
	}
	return &Settings->GetDifficultySettings(GetGameDifficulty().DifficultyLevel);
}

void USovietCounterattackMission::SetObjective(const FText& Title, const FText& Description)
{
	SetMissionObjectiveText(Title, Description);
}

// ------------------------------------------------------------------
// Preparation and waves
// ------------------------------------------------------------------

void USovietCounterattackMission::Start_Preparation()
{
	const FSovietCounterattackDifficulty* Difficulty = GetDifficulty();
	UWorld* const World = GetWorld();
	if (Difficulty == nullptr || World == nullptr)
	{
		return;
	}
	M_Phase = EPhase::Preparing;
	M_WaveCount = FMath::Max(0, Difficulty->WaveCount);
	M_SecondsBetweenWaves = FMath::Max(1, Difficulty->SecondsBetweenWaves);
	M_SpawnedWaveCount = 0;
	M_PrepareSeconds = FMath::Max(0, Difficulty->SecondsUntilSovietsArrive);
	bM_PrepareCountdownStarted = false;
	bM_FirstPositionLinePlayed = false;
	bM_AllPositionsRewardPaid = false;

	SetObjective(Settings->PrepareObjectiveTitle, Settings->PrepareObjectiveDescription);

	if (Settings->DigInIntro.bEnabled)
	{
		// The countdown starts when the intro (takeover, markers, tour) is over.
		Intro_Start();
		Positions_RefreshObjective();
		return;
	}
	Start_PrepareCountdown();
}

void USovietCounterattackMission::Start_PrepareCountdown()
{
	UWorld* const World = GetWorld();
	if (bM_PrepareCountdownStarted || M_Phase != EPhase::Preparing || World == nullptr || not IsValid(Settings))
	{
		return;
	}
	bM_PrepareCountdownStarted = true;
	const int32 PrepareSeconds = M_PrepareSeconds;

	if (Settings->TimerWidgetClass)
	{
		// One widget for every countdown: it switches to "Survive" (or the first next-wave countdown) by itself when
		// the preparation runs out, on the same world timer clock as the waves below.
		FMissionTimerLifetimeSettings Lifetimes;
		Lifetimes.M_TimerLifetimes = SovietCounterattackMissionFilePrivate::GetWavesPhaseCountdowns(*Settings, M_WaveCount, M_SecondsBetweenWaves);
		M_TimerWidget = SpawnMissionTimerWidget(Settings->TimerWidgetClass, Settings->PrepareTimerText,
		                                        PrepareSeconds, Lifetimes);
	}
	else
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no TimerWidgetClass in the "
			"settings; the countdown is not shown.");
	}

	if (PrepareSeconds <= 0)
	{
		World->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateUObject(this, &USovietCounterattackMission::OnPreparationOver));
		return;
	}
	World->GetTimerManager().SetTimer(M_PrepareTimer, this, &USovietCounterattackMission::OnPreparationOver,
	                                  static_cast<float>(PrepareSeconds), false);
}

void USovietCounterattackMission::SkipPreparation()
{
	UWorld* const World = GetWorld();
	if (M_Phase != EPhase::Preparing || World == nullptr || not IsValid(Settings))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_PrepareTimer);
	Intro_UnbindTakeover();
	M_IntroStage = EIntroStage::Done;
	// The waves phase's first countdown now, the rest chained behind it.
	FMissionTimerLifetimeSettings Lifetimes;
	Lifetimes.M_TimerLifetimes = SovietCounterattackMissionFilePrivate::GetWavesPhaseCountdowns(*Settings, M_WaveCount, M_SecondsBetweenWaves);
	FTimerLifeTime First;
	if (not Lifetimes.M_TimerLifetimes.IsEmpty())
	{
		First = Lifetimes.M_TimerLifetimes[0];
		Lifetimes.M_TimerLifetimes.RemoveAt(0);
	}
	if (M_TimerWidget.IsValid())
	{
		M_TimerWidget->InitMissionTimer(First.M_TimerText, First.M_Time, Lifetimes);
	}
	else if (Settings->TimerWidgetClass && First.M_Time > 0.f)
	{
		// Skipped before the intro was over: the countdown widget was never made.
		M_TimerWidget = SpawnMissionTimerWidget(Settings->TimerWidgetClass, First.M_TimerText, First.M_Time,
		                                        Lifetimes);
	}
	bM_PrepareCountdownStarted = true;
	OnPreparationOver();
}

void USovietCounterattackMission::OnPreparationOver()
{
	UWorld* const World = GetWorld();
	if (M_Phase != EPhase::Preparing || World == nullptr || not IsValid(Settings))
	{
		return;
	}
	// Last look at the positions (reward when all are held), then they go: they were for the preparation.
	Positions_Poll();
	M_Phase = EPhase::Waves;
	Positions_OnWavesStart();
	Intro_RemoveMarkers();
	if (Settings->LiveAttackerCountFormat.IsEmpty())
	{
		SetObjective(Settings->SurviveObjectiveTitle, Settings->SurviveObjectiveDescription);
	}
	else
	{
		RefreshLiveObjective(GetLivingSovietUnits().Num());
		World->GetTimerManager().SetTimer(M_RemainingPollTimer, this, &USovietCounterattackMission::Remaining_Poll,
		                                  SovietCounterattackConstants::RemainingPollSeconds, true);
	}
	if (M_WaveCount <= 0)
	{
		OnSurviveTimerOver();
		return;
	}
	SpawnNextWave();
	if (M_WaveCount > 1)
	{
		World->GetTimerManager().SetTimer(M_WaveTimer, this, &USovietCounterattackMission::SpawnNextWave,
		                                  static_cast<float>(M_SecondsBetweenWaves), true);
	}
	World->GetTimerManager().SetTimer(M_SurviveEndTimer, this, &USovietCounterattackMission::OnSurviveTimerOver,
	                                  static_cast<float>(M_WaveCount * M_SecondsBetweenWaves), false);
	HeavyWave_Schedule();
}

void USovietCounterattackMission::SpawnNextWave()
{
	const FSovietCounterattackDifficulty* Difficulty = GetDifficulty();
	if (M_Phase != EPhase::Waves || Difficulty == nullptr)
	{
		return;
	}
	if (M_SpawnedWaveCount >= M_WaveCount)
	{
		if (UWorld* const World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_WaveTimer);
		}
		return;
	}
	++M_SpawnedWaveCount;
	const int32 WaveNumber = M_SpawnedWaveCount;
	if (M_SpawnedWaveCount >= M_WaveCount)
	{
		if (UWorld* const World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_WaveTimer);
		}
	}
	SendWave(*Difficulty, WaveNumber, WaveNumber == 1);
}

void USovietCounterattackMission::SendWave(const FSovietCounterattackDifficulty& Difficulty, const int32 WaveNumber,
                                           const bool bArmArrivalCinematic)
{
	TArray<FEnemyPlacementUnit> Center;
	TArray<FEnemyPlacementUnit> AirDrop;
	TArray<FEnemyPlacementUnit> Train;
	SplitOverSpawns(RollWaveUnits(Difficulty, WaveNumber), Center, AirDrop, Train);
	RTSFunctionLibrary::PrintString(FString::Printf(
		TEXT("Soviet counterattack wave %d/%d: %d centre, %d landing field, %d train"), WaveNumber, M_WaveCount,
		Center.Num(), AirDrop.Num(), Train.Num()));

	if (bArmArrivalCinematic)
	{
		// Before the air batch and the train start: the first train waits for the cinematic.
		Arrival_Arm(AirDrop, not Train.IsEmpty());
	}
	SpawnGroundGroup(Center, ESovietCounterattackSpawn::Center, WaveNumber,
	                 Spawn_GetGroundLocation(Settings->Spawns.CenterSpawnLocation));
	for (const FEnemyPlacementUnit& Unit : AirDrop)
	{
		FSovietCounterattackQueuedAirUnit& Queued = M_AirQueue.AddDefaulted_GetRef();
		Queued.Unit = Unit;
		Queued.WaveNumber = WaveNumber;
	}
	AirDrop_LaunchNextBatchIfIdle();
	Train_Start(Train, WaveNumber, LastWaveTank_PrepareForWave(WaveNumber));
}

TArray<FEnemyPlacementUnit> USovietCounterattackMission::RollWaveUnits(const FSovietCounterattackDifficulty& Difficulty,
                                                                       const int32 WaveNumber) const
{
	TArray<FEnemyPlacementUnit> Pool;
	for (const ETankSubtype Tank : Difficulty.TankTypes)
	{
		if (Tank != ETankSubtype::Tank_None)
		{
			Pool.Add(FEnemyPlacementUnit::MakeVehicle(Tank));
		}
	}
	for (const ESquadSubtype Squad : Difficulty.SquadTypes)
	{
		if (Squad != ESquadSubtype::Squad_None)
		{
			Pool.Add(FEnemyPlacementUnit::MakeSquad(Squad));
		}
	}
	if (Pool.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the unit pool of this "
			"difficulty has no tanks and no squads; wave " + FString::FromInt(WaveNumber) + " is empty.");
		return {};
	}
	const int32 Added = (WaveNumber - 1) * Difficulty.UnitsAddedPerWave;
	const int32 Min = FMath::Max(0, Difficulty.MinUnitsFirstWave + Added);
	const int32 Max = FMath::Max(Min, Difficulty.MaxUnitsFirstWave + Added);
	const int32 Count = FMath::RandRange(Min, Max);
	TArray<FEnemyPlacementUnit> Units;
	Units.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Units.Add(Pool[FMath::RandHelper(Pool.Num())]);
	}
	if (WaveNumber != 1)
	{
		return Units;
	}
	for (const ESquadSubtype Squad : Difficulty.AdditionalFirstWaveSquads)
	{
		if (Squad != ESquadSubtype::Squad_None)
		{
			Units.Add(FEnemyPlacementUnit::MakeSquad(Squad));
		}
	}
	return Units;
}

void USovietCounterattackMission::SplitOverSpawns(TArray<FEnemyPlacementUnit> Units,
                                                  TArray<FEnemyPlacementUnit>& OutCenter,
                                                  TArray<FEnemyPlacementUnit>& OutAirDrop,
                                                  TArray<FEnemyPlacementUnit>& OutTrain) const
{
	// Shuffle so each spawn gets a random mix of the rolled units.
	for (int32 Index = Units.Num() - 1; Index > 0; --Index)
	{
		Units.Swap(Index, FMath::RandRange(0, Index));
	}
	// Leftovers of the even split go to spawns in a random order.
	TArray<int32> SpawnOrder = {0, 1, 2};
	for (int32 Index = SpawnOrder.Num() - 1; Index > 0; --Index)
	{
		SpawnOrder.Swap(Index, FMath::RandRange(0, Index));
	}
	const int32 Base = Units.Num() / 3;
	const int32 Leftover = Units.Num() % 3;
	int32 Counts[3] = {Base, Base, Base};
	for (int32 Index = 0; Index < Leftover; ++Index)
	{
		++Counts[SpawnOrder[Index]];
	}
	TArray<FEnemyPlacementUnit>* Outputs[3] = {&OutCenter, &OutAirDrop, &OutTrain};
	int32 Next = 0;
	for (int32 SpawnIndex = 0; SpawnIndex < 3; ++SpawnIndex)
	{
		for (int32 Count = 0; Count < Counts[SpawnIndex]; ++Count)
		{
			Outputs[SpawnIndex]->Add(Units[Next++]);
		}
	}
	// Without pads the landing field's share comes from the centre.
	if (Settings->Spawns.LandingPadCenters.IsEmpty())
	{
		OutCenter.Append(OutAirDrop);
		OutAirDrop.Empty();
	}
	if (Settings->Spawns.bAllUnitsByTrain && GetCanUseTrain())
	{
		OutTrain.Append(OutCenter);
		OutTrain.Append(OutAirDrop);
		OutCenter.Empty();
		OutAirDrop.Empty();
	}
}

void USovietCounterattackMission::OnSurviveTimerOver()
{
	if (M_Phase != EPhase::Waves)
	{
		return;
	}
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_WaveTimer);
	}
	if (M_TimerWidget.IsValid())
	{
		M_TimerWidget->RemoveFromParent();
	}
	M_TimerWidget.Reset();
	if (IsValid(Settings) && Settings->bCancelArrivalsWhenSurviveOver)
	{
		Arrivals_CancelPending();
	}
	Remaining_Start();
}

void USovietCounterattackMission::Arrivals_CancelPending()
{
	// Emptied first: no further batch may start while the current one is called off.
	M_AirQueue.Empty();
	for (const FQueuedTrain& Queued : M_TrainQueue)
	{
		if (Queued.bCarriesLastWaveTank)
		{
			// Its train never leaves, so it is no longer awaited.
			M_LastWaveTank.TankClass.Reset();
		}
	}
	M_TrainQueue.Empty();

	// Copied: a drop that ends at once finishes its slot, which may clear the batch.
	TArray<TWeakObjectPtr<AEnemyAirDrop>> AirDrops;
	for (const FSovietCounterattackAirSlot& Slot : M_AirSlots)
	{
		AirDrops.Add(Slot.AirDrop);
	}
	for (const TWeakObjectPtr<AEnemyAirDrop>& WeakAirDrop : AirDrops)
	{
		AEnemyAirDrop* const AirDrop = WeakAirDrop.Get();
		if (not IsValid(AirDrop) || AirDrop->AbortAirDrop())
		{
			continue;
		}
		if (FSovietCounterattackAirSlot* const Slot = AirDrop_FindSlot(AirDrop))
		{
			// Its unit never comes.
			Slot->bResolved = true;
		}
	}
	AirDrop_CheckBatch();
	UE_LOG(LogTemp, Display, TEXT("SOVIET_COUNTERATTACK the survive time is over: pending arrivals called off"));
}

// ------------------------------------------------------------------
// Groups and route
// ------------------------------------------------------------------

FVector USovietCounterattackMission::GetHQLocation() const
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* HQ = EnemyMissionPlayers::TargetHQ(this, FRTSPlayers::EnemySeat(),
			EnemyMissionPlayers::Preferred(M_SpawnedWaveCount));
		return HQ ? HQ->GetActorLocation() : IsValid(Settings) ? Settings->FallbackHQLocation : FVector::ZeroVector;
	}
	const AMissionManager* const MissionManager = GetMissionManagerChecked();
	const ACPPController* const PlayerController = MissionManager
		                                               ? FRTS_Statics::GetRTSController(MissionManager)
		                                               : nullptr;
	ANomadicVehicle* const HQ = IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	if (RTSFunctionLibrary::RTSIsValid(HQ))
	{
		return HQ->GetActorLocation();
	}
	return IsValid(Settings) ? Settings->FallbackHQLocation : FVector::ZeroVector;
}

FVector2D USovietCounterattackMission::GetRouteOffset(const ESovietCounterattackSpawn Spawn) const
{
	if (not IsValid(Settings))
	{
		return FVector2D::ZeroVector;
	}
	switch (Spawn)
	{
	case ESovietCounterattackSpawn::AirDrop:
		return Settings->Spawns.AirDropRouteOffset;
	case ESovietCounterattackSpawn::Train:
		return Settings->Spawns.TrainRouteOffset;
	default:
		return Settings->Spawns.CenterRouteOffset;
	}
}

const TArray<FVector>& USovietCounterattackMission::GetAttackRoutePoints(const ESovietCounterattackSpawn Spawn) const
{
	if (Spawn == ESovietCounterattackSpawn::Train && Settings->bTrainUsesOwnRoute)
	{
		return Settings->TrainAttackRoute;
	}
	return Settings->AttackRoute;
}

TArray<FVector> USovietCounterattackMission::BuildRoute(const ESovietCounterattackSpawn Spawn,
                                                      const FVector& GroupLocation) const
{
	TArray<FVector> Route;
	if (not IsValid(Settings))
	{
		return Route;
	}
	const FVector2D Offset = GetRouteOffset(Spawn);
	TArray<FVector> Points = GetAttackRoutePoints(Spawn);
	if (UsesRoadEntry(Spawn))
	{
		// The rally is already in world space, outside the route's lateral offset.
		Route.Add(Spawn_GetGroundLocation(Spawn == ESovietCounterattackSpawn::Center
			                                 ? Settings->Spawns.CenterSpawnLocation : Settings->Spawns.StationSpawnLocation));
	}
	const FVector HQLocation = GetHQLocation();
	if (Settings->HQStagingDistance > 0.f)
	{
		const FVector Previous = Points.IsEmpty() ? GroupLocation : Points.Last();
		if (FVector::Dist2D(Previous, HQLocation) > Settings->HQStagingDistance * 1.5f)
		{
			Points.Add(HQLocation - (HQLocation - Previous).GetSafeNormal2D() * Settings->HQStagingDistance);
		}
	}
	Points.Add(HQLocation);
	const AMissionManager* const MissionManager = GetMissionManagerChecked();
	for (const FVector& Point : Points)
	{
		const FVector Shifted = Point + FVector(Offset.X, Offset.Y, 0.f);
		bool bProjected = false;
		const FVector Projected = RTSFunctionLibrary::GetLocationProjected(MissionManager, Shifted, true, bProjected);
		Route.Add(bProjected ? Projected : Shifted);
	}
	return Route;
}

void USovietCounterattackMission::RegisterSpawnedUnit(AActor* Unit)
{
	if (not IsValid(Unit))
	{
		return;
	}
	M_SpawnedUnits.AddUnique(Unit);
	if (M_Phase == EPhase::KillRemaining)
	{
		Remaining_AddUnit(Unit);
	}
}

FName USovietCounterattackMission::MakeGroupMarkerId(const ESovietCounterattackSpawn Spawn, const int32 WaveNumber,
                                                     const int32 GroupId) const
{
	return FName(*FString::Printf(TEXT("SovietCounterattack_%u_W%d_%s_%d"), GetUniqueID(), WaveNumber,
	                              *SovietCounterattackMissionFilePrivate::GetSpawnName(Spawn), GroupId));
}

void USovietCounterattackMission::OrderGroupAfterDelay(const TArray<TWeakObjectPtr<AActor>>& Units,
                                                       const ESovietCounterattackSpawn Spawn, const int32 WaveNumber)
{
	UWorld* const World = GetWorld();
	const float Delay = IsValid(Settings) ? Settings->OrderDelaySeconds : 0.f;
	if (World == nullptr || Delay <= 0.f)
	{
		OrderGroup(Units, Spawn, WaveNumber);
		return;
	}
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Units, Spawn, WaveNumber]()
	{
		OrderGroup(Units, Spawn, WaveNumber);
	}), Delay, false);
}

void USovietCounterattackMission::OrderGroup(const TArray<TWeakObjectPtr<AActor>>& Units,
                                             const ESovietCounterattackSpawn Spawn, const int32 WaveNumber)
{
	if (M_Phase == EPhase::Done)
	{
		return;
	}
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Tanks;
	TArray<AActor*> Actors;
	FVector Centroid = FVector::ZeroVector;
	for (const TWeakObjectPtr<AActor>& WeakUnit : Units)
	{
		AActor* const Unit = WeakUnit.Get();
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			continue;
		}
		if (ASquadController* const Squad = Cast<ASquadController>(Unit))
		{
			Squads.Add(Squad);
		}
		else if (ATankMaster* const Tank = Cast<ATankMaster>(Unit))
		{
			Tanks.Add(Tank);
		}
		else
		{
			continue;
		}
		Actors.Add(Unit);
		Centroid += SovietCounterattackMissionFilePrivate::GetUnitLocation(Unit);
	}
	if (Actors.IsEmpty())
	{
		return;
	}
	Centroid /= Actors.Num();
	AEnemyController* const EnemyController = GetEnemyControllerChecked();
	const TArray<FVector> Route = BuildRoute(Spawn, Centroid);
	if (not IsValid(EnemyController) || Route.IsEmpty())
	{
		return;
	}
	const FVector Previous = Route.Num() > 1 ? Route[Route.Num() - 2] : Centroid;
	const FRotator FinalDirection(0.f, (Route.Last() - Previous).GetSafeNormal2D().Rotation().Yaw, 0.f);
	EnemyController->MoveAttackMoveFormationToLocation(
		Squads,
		Tanks,
		Route,
		FinalDirection,
		FMath::Clamp(Settings->MaxFormationWidth, 1, Actors.Num()),
		Settings->FormationOffsetMultiplier,
		Settings->AttackMoveSettings,
		Centroid);

	// Groups ordered after the survive end (late trains, air batches) get a marker too when the remaining units are
	// marked per group.
	const bool bMarkGroup = Settings->bMarkAttackGroupsOnMiniMap
		&& (M_Phase == EPhase::Waves || M_Phase == EPhase::RepeatLastWave
			|| (M_Phase == EPhase::KillRemaining && GetMarksRemainingPerGroup()));
	if (bMarkGroup)
	{
		const FName MarkerId = MakeGroupMarkerId(Spawn, WaveNumber, M_NextGroupId++);
		if (Spawn == ESovietCounterattackSpawn::Train)
		{
			TrackUnitGroupOnMiniMapWithIcons(MarkerId, Actors, Route.Last(), Settings->Train.GroupHeadingIcon,
			                                 Settings->Train.GroupBadgeIcon);
		}
		else
		{
			TrackUnitGroupOnMiniMap(MarkerId, Actors, Route.Last());
		}
		M_GroupMarkerIds.Add(MarkerId);
	}
}

// ------------------------------------------------------------------
// Ground spawns
// ------------------------------------------------------------------

void USovietCounterattackMission::LaunchCounterattackBonus(const TArray<FVector>& SpawnLocations,
                                                           const TArray<FTrainingOption>& TrainingOptions,
                                                           TArray<FVector> WayPoints, const float TimeTillWave)
{
	AEnemyController* const Controller = GetEnemyControllerChecked();
	if (not IsValid(Controller) || SpawnLocations.Num() != 1 || TrainingOptions.IsEmpty() || WayPoints.IsEmpty())
	{
		return;
	}
	// Match the single attack move node's help offsets and use its road entry hook.
	constexpr float MaxHelpOffset = 1.5f;
	constexpr float MinHelpOffset = 1.2f;
	FAttackWaveRequest Request;
	FAttackWaveElement& Element = Request.WaveElements.AddDefaulted_GetRef();
	Element.SpawnLocation = SpawnLocations[0];
	Element.UnitOptions = TrainingOptions;
	ConfigureSingleWaveEntry(Request.WaveElements, WayPoints);
	if (IsValid(Settings) && Settings->AttackMoveSettings.bPushThroughWaypoints)
	{
		// The bonus graph has a fixed valley route. BuildRoute already includes the road rally and live HQ.
		Request.AttackMoveSettings = Settings->AttackMoveSettings;
		Request.Waypoints = BuildRoute(ESovietCounterattackSpawn::Center, SpawnLocations[0]);
	}
	else
	{
		Request.Waypoints = MoveTemp(WayPoints);
	}
	Request.FirstIterationDelay = TimeTillWave;
	Request.AttackMoveSettings.HelpOffsetRadiusMltMax = MaxHelpOffset;
	Request.AttackMoveSettings.HelpOffsetRadiusMltMin = MinHelpOffset;
	Request.OnUnitsSpawned.BindUObject(this, &USovietCounterattackMission::OnBonusSpawned);
	Controller->StartWaveFromRequest(Request);
}

void USovietCounterattackMission::OnBonusSpawned(const int32 WaveId, const TArray<AActor*>& Units)
{
	if (M_Phase == EPhase::Done)
	{
		return;
	}
	for (AActor* const Unit : Units)
	{
		RegisterSpawnedUnit(Unit);
	}
}

void USovietCounterattackMission::ConfigureSingleWaveEntry(TArray<FAttackWaveElement>& Elements,
                                                           TArray<FVector>& Waypoints) const
{
	if (not IsValid(Settings) || Settings->Spawns.RoadEntrySlots.IsEmpty() || Elements.Num() != 1)
	{
		return;
	}
	Elements[0].RoadEntry = Settings->Spawns.RoadEntrySlots.Last();
	Waypoints.Insert(Elements[0].SpawnLocation, 0);
}

TArray<FVector> USovietCounterattackMission::BuildSpawnGrid(const FVector& Center, const int32 Count,
                                                            const FVector& FacingTarget,
                                                            const TArray<bool>& InfantrySlots) const
{
	return BuildSpawnGridAt(GetWorld(), Center, Count, FacingTarget, InfantrySlots, Settings->Spawns.SpawnSpacing);
}

TArray<FVector> USovietCounterattackMission::BuildSpawnGridAt(UWorld* World, const FVector& Center, const int32 Count,
                                                              const FVector& FacingTarget,
                                                              const TArray<bool>& InfantrySlots,
                                                              const float Spacing) const
{
	TArray<FVector> Grid;
	if (Count <= 0)
	{
		return Grid;
	}
	FVector Forward = (FacingTarget - Center).GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::ForwardVector;
	}
	const FVector Right(-Forward.Y, Forward.X, 0.f);
	const int32 Columns = FMath::Max(1, FMath::CeilToInt(FMath::Sqrt(static_cast<float>(Count))));
	UNavigationSystemV1* const NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 Row = Index / Columns;
		const int32 Column = Index % Columns;
		const int32 ColumnsInRow = FMath::Min(Columns, Count - Row * Columns);
		// Rows trail behind the front row, away from where the group heads; a slot off the navmesh (or on an island)
		// moves in and forward until its unit can path from it.
		const FVector RowCentre = Center - Forward * (Row * Spacing);
		const FVector Lateral = Right * ((Column - (ColumnsInRow - 1) * 0.5f) * Spacing);
		const bool bInfantry = InfantrySlots.IsValidIndex(Index) && InfantrySlots[Index];
		Grid.Add(FindReachableSpawnSlot(NavSystem, bInfantry, RowCentre, Lateral, Forward, Spacing, Center,
		                                FacingTarget, Index, TEXT("COUNTERATTACK_SPAWN"))
			+ FVector(0.f, 0.f, SovietCounterattackConstants::SpawnZLift));
	}
	return Grid;
}

bool USovietCounterattackMission::UsesRoadEntry(const ESovietCounterattackSpawn Spawn) const
{
	return IsValid(Settings) && not Settings->Spawns.RoadEntrySlots.IsEmpty()
		&& (Spawn == ESovietCounterattackSpawn::Center
			|| (Spawn == ESovietCounterattackSpawn::Train && not GetCanUseTrain()));
}

TArray<FVector> USovietCounterattackMission::BuildRoadEntryGrid(const ESovietCounterattackSpawn Spawn,
                                                               const int32 SlotCount) const
{
	const TArray<FEnemyRoadEntrySlot>& Entries = Settings->Spawns.RoadEntrySlots;
	constexpr int32 BonusSlots = 1;
	const int32 Available = Entries.Num() - BonusSlots;
	if (SlotCount > Available)
	{
		RTSFunctionLibrary::ReportError(GetName() + " needs more road entry slots for this difficulty.");
		return {};
	}
	// The two groups draw from opposite ends so simultaneous spawns never share a slot.
	const int32 FirstSlot = Spawn == ESovietCounterattackSpawn::Center ? 0 : Available - SlotCount;
	bool bUseAlternate = false;
	for (int32 Index = FirstSlot; Index < FirstSlot + SlotCount; ++Index)
	{
		if (Entries[Index].ShouldUseAlternate(GetWorld()))
		{
			bUseAlternate = true;
			break;
		}
	}
	TArray<FVector> Grid;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const int32 Slot = Spawn == ESovietCounterattackSpawn::Center ? Index : Available - 1 - Index;
		const FVector& Position = bUseAlternate ? Entries[Slot].Alternate : Entries[Slot].Preferred;
		Grid.Add(Position + FVector::UpVector * SovietCounterattackConstants::SpawnZLift);
	}
	return Grid;
}

void USovietCounterattackMission::SpawnGroundGroup(const TArray<FEnemyPlacementUnit>& Units,
                                                   const ESovietCounterattackSpawn Spawn, const int32 WaveNumber,
                                                   const FVector& Center, const bool bWithLastWaveTank)
{
	if ((Units.IsEmpty() && not bWithLastWaveTank) || not IsValid(Settings))
	{
		return;
	}
	// The extra tank leads the group: grid slot 0 (front row), the regular units after it.
	const int32 FirstUnitSlot = bWithLastWaveTank ? 1 : 0;
	const int32 SlotCount = Units.Num() + FirstUnitSlot;
	ARTSAsyncSpawner* const AsyncSpawner = FRTS_Statics::GetAsyncSpawner(GetMissionManagerChecked());
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + " found no async spawner.");
		return;
	}
	// Face the first route point that is not the spawn itself (a spawn may sit on a route point).
	FVector FacingTarget = GetHQLocation();
	for (const FVector& RoutePoint : GetAttackRoutePoints(Spawn))
	{
		if (FVector::Dist2D(RoutePoint, Center) > 2000.f)
		{
			FacingTarget = RoutePoint;
			break;
		}
	}
	TArray<bool> InfantrySlots;
	InfantrySlots.Init(false, SlotCount);
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		InfantrySlots[FirstUnitSlot + Index] = Units[Index].Kind == EEnemyPlacementUnitKind::Squad;
	}
	TArray<FVector> Grid;
	FVector FacingOrigin = Center;
	if (UsesRoadEntry(Spawn))
	{
		Grid = BuildRoadEntryGrid(Spawn, SlotCount);
		if (Grid.IsEmpty())
		{
			return;
		}
		FacingOrigin = Grid[0];
		FacingTarget = Center;
	}
	else
	{
		Grid = BuildSpawnGrid(Center, SlotCount, FacingTarget, InfantrySlots);
	}
	const FRotator Facing(0.f, (FacingTarget - FacingOrigin).GetSafeNormal2D().Rotation().Yaw, 0.f);

	const int32 GroupId = M_NextGroupId++;
	FSovietCounterattackGroundGroup& Group = M_GroundGroups.AddDefaulted_GetRef();
	Group.GroupId = GroupId;
	if (WaveNumber == 1 && Settings->RoadTourStartSound != nullptr && UsesRoadEntry(Spawn))
	{
		Group.RoadEntryCenter = FBox(Grid).GetCenter();
	}
	Group.Spawn = Spawn;
	Group.WaveNumber = WaveNumber;
	for (int32 Slot = 0; Slot < SlotCount; ++Slot)
	{
		Group.PendingSpawnKeys.Add(GroupId * SovietCounterattackConstants::SpawnKeysPerGroup + Slot);
	}
	if (bWithLastWaveTank)
	{
		const int32 TankSpawnKey = GroupId * SovietCounterattackConstants::SpawnKeysPerGroup;
		if (not LastWaveTank_QueueSpawn(AsyncSpawner, GroupId, TankSpawnKey, Grid[0], Facing))
		{
			// Resolves the key unless the spawner's callback already did.
			OnGroundUnitSpawned(GroupId, TankSpawnKey, nullptr);
		}
	}

	TWeakObjectPtr<USovietCounterattackMission> WeakThis(this);
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		const int32 SpawnKey = GroupId * SovietCounterattackConstants::SpawnKeysPerGroup + FirstUnitSlot + Index;
		const bool bQueued = AsyncSpawner->AsyncSpawnOptionAtLocation(
			Units[Index].ToTrainingOption(),
			Grid[FirstUnitSlot + Index],
			this,
			SpawnKey,
			[WeakThis, GroupId, SpawnKey](const FTrainingOption&, AActor* SpawnedActor, const int32)
			{
				if (WeakThis.IsValid())
				{
					WeakThis->OnGroundUnitSpawned(GroupId, SpawnKey, SpawnedActor);
				}
			},
			Facing);
		if (not bQueued)
		{
			// The spawner reported why; resolves the key unless its callback already did.
			OnGroundUnitSpawned(GroupId, SpawnKey, nullptr);
		}
	}
}

void USovietCounterattackMission::OnGroundUnitSpawned(const int32 GroupId, const int32 SpawnKey, AActor* SpawnedActor)
{
	FSovietCounterattackGroundGroup* const Group = M_GroundGroups.FindByPredicate(
		[GroupId](const FSovietCounterattackGroundGroup& Each) { return Each.GroupId == GroupId; });
	if (Group == nullptr || Group->PendingSpawnKeys.Remove(SpawnKey) == 0)
	{
		return;
	}
	if (IsValid(SpawnedActor))
	{
		Group->Units.Add(SpawnedActor);
		RegisterSpawnedUnit(SpawnedActor);
	}
	FinishGroundGroupIfDone(GroupId);
}

void USovietCounterattackMission::FinishGroundGroupIfDone(const int32 GroupId)
{
	const int32 GroupIndex = M_GroundGroups.IndexOfByPredicate(
		[GroupId](const FSovietCounterattackGroundGroup& Each) { return Each.GroupId == GroupId; });
	if (GroupIndex == INDEX_NONE || not M_GroundGroups[GroupIndex].PendingSpawnKeys.IsEmpty())
	{
		return;
	}
	const FSovietCounterattackGroundGroup Group = M_GroundGroups[GroupIndex];
	M_GroundGroups.RemoveAt(GroupIndex);
	if (Group.bIsHeavyWave)
	{
		HeavyWave_OnGroupReady(Group);
		return;
	}
	if (not Group.RoadEntryCenter.IsNearlyZero())
	{
		if (not Group.Units.IsEmpty() && (Group.Spawn == ESovietCounterattackSpawn::Center || M_RoadTourEntry.IsNearlyZero()))
		{
			M_RoadTourEntry = Group.RoadEntryCenter;
			M_RoadTourSpawn = Group.Spawn;
		}
		ScheduleRoadTour();
	}
	if (not Group.Units.IsEmpty())
	{
		OrderGroupAfterDelay(Group.Units, Group.Spawn, Group.WaveNumber);
	}
}

void USovietCounterattackMission::ScheduleRoadTour()
{
	UWorld* const World = GetWorld();
	// The train fallback also arrives by road. Wait for both groups' async callbacks.
	if (World == nullptr || M_Phase != EPhase::Waves || M_RoadTourEntry.IsNearlyZero()
		|| M_GroundGroups.ContainsByPredicate([](const FSovietCounterattackGroundGroup& Pending)
		{
			return Pending.WaveNumber == 1 && not Pending.bIsHeavyWave;
		}))
	{
		return;
	}
	constexpr float ApproachSeconds = 3.5f;
	World->GetTimerManager().SetTimer(M_RoadTourTimer, this, &USovietCounterattackMission::PlayRoadTour,
	                                  ApproachSeconds, false);
}

void USovietCounterattackMission::PlayRoadTour()
{
	if (M_Phase != EPhase::Waves || not GetHasValidSettings() || GetLivingSovietUnits().IsEmpty())
	{
		return;
	}
	constexpr float EntrySeconds = 3.f;
	constexpr float RevealRadius = 6500.f;
	constexpr float ArmLength = 5500.f;
	constexpr float PanCentimetersPerSecond = 3200.f;
	constexpr float MinLegSeconds = 1.5f;
	constexpr float MinLegDistance = 250.f;
	TArray<FMissionCameraTourShot> Shots;
	FMissionCameraTourShot Shot;
	Shot.FocusStart = M_RoadTourEntry;
	Shot.FocusEnd = M_RoadTourEntry;
	Shot.ArmLengthStart = ArmLength;
	Shot.ArmLengthEnd = ArmLength;
	Shot.RevealRadius = RevealRadius;
	Shot.BlendInSeconds = 0.f;
	Shot.Seconds = EntrySeconds;
	Shots.Add(Shot);

	TArray<FVector> Route = BuildRoute(M_RoadTourSpawn, M_RoadTourEntry);
	// The formation has a lateral offset. Finish on the HQ itself.
	if (not Route.IsEmpty())
	{
		Route.Last() = GetHQLocation();
	}
	for (const FVector& Point : Route)
	{
		const float Distance = FVector::Dist2D(Shot.FocusEnd, Point);
		if (Distance < MinLegDistance)
		{
			continue;
		}
		Shot.FocusStart = Shot.FocusEnd;
		Shot.FocusEnd = Point;
		Shot.Seconds = FMath::Max(MinLegSeconds, Distance / PanCentimetersPerSecond);
		Shots.Add(Shot);
	}
	constexpr int32 RoadTourId = 7302;
	FMissionCameraTourSettings Tour;
	Tour.bAllowSkipping = true;
	Tour.StartSound = Settings->RoadTourStartSound;
	PlayCameraTour(Shots, Tour, RoadTourId);
}

// ------------------------------------------------------------------
// Landing field
// ------------------------------------------------------------------

FVector USovietCounterattackMission::AirDrop_GetPadLocation(const int32 PadIndex) const
{
	return Spawn_GetGroundLocation(Settings->Spawns.LandingPadCenters[PadIndex]);
}

FVector USovietCounterattackMission::Spawn_GetGroundLocation(const FVector& Point) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not FMath::IsNearlyZero(Point.Z))
	{
		return Point;
	}
	using SovietCounterattackConstants::PadTraceHalfHeight;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SovietCounterattackGround), false);
	const FVector Start(Point.X, Point.Y, PadTraceHalfHeight);
	const FVector End(Point.X, Point.Y, -PadTraceHalfHeight);
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		return Hit.ImpactPoint;
	}
	bool bProjected = false;
	const FVector Projected = RTSFunctionLibrary::GetLocationProjected(GetMissionManagerChecked(), Point, true,
	                                                                   bProjected);
	return bProjected ? Projected : Point;
}

void USovietCounterattackMission::AirDrop_LaunchNextBatchIfIdle()
{
	UWorld* const World = GetWorld();
	if (not M_AirSlots.IsEmpty() || M_AirQueue.IsEmpty() || World == nullptr || not IsValid(Settings)
		|| M_Phase == EPhase::Done)
	{
		return;
	}
	const int32 PadCount = Settings->Spawns.LandingPadCenters.Num();
	if (PadCount <= 0)
	{
		return;
	}
	const int32 BatchSize = FMath::Min(PadCount, M_AirQueue.Num());
	M_AirBatchWave = M_AirQueue[0].WaveNumber;
	bM_AirBatchOrdered = false;
	const FSovietCounterattackAirDropSettings& AirSettings = Settings->AirDrop;

	// All slots exist before any air drop starts: a drop that fails at once must not see a half-made batch.
	M_AirSlots.SetNum(BatchSize);
	TArray<AEnemyAirDrop*> ToFinish;
	TArray<FTransform> Transforms;
	for (int32 PadIndex = 0; PadIndex < BatchSize; ++PadIndex)
	{
		const FTransform SpawnTransform(AirDrop_GetPadLocation(PadIndex));
		AEnemyAirDrop* const AirDrop = World->SpawnActorDeferred<AEnemyAirDrop>(
			AEnemyAirDrop::StaticClass(), SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(AirDrop))
		{
			RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName()
				+ " could not spawn the air drop of pad " + FString::FromInt(PadIndex) + ".");
			M_AirSlots[PadIndex].bResolved = true;
			M_AirSlots[PadIndex].bFinished = true;
			continue;
		}
		FEnemyAirDropUnitEntry Entry;
		Entry.UnitOptions = {M_AirQueue[PadIndex].Unit};
		Entry.Count = 1;
		FEnemyAirDropUnits Units;
		Units.BaseUnits = {Entry};
		FEnemyAirDropDeliverySettings Delivery;
		Delivery.Delivery = EEnemyAirDropDelivery::CargoPlane;
		Delivery.CargoPlaneAbility = AirSettings.CargoPlaneAbility;
		Delivery.bRopeSlungVehicles = AirSettings.bRopeSlungVehicles;
		Delivery.bWarnPlayer = AirSettings.bWarnPlayer && PadIndex == 0;
		Delivery.bHandUnitsToEnemyAI = false;
		const FName AirDropId(*FString::Printf(TEXT("SovietCounterattack_%u_%d"), GetUniqueID(), ++M_AirDropSerial));
		AirDrop->InitRuntimeAirDrop(AirDropId, Units, Delivery, PadIndex * AirSettings.StaggerSeconds);
		AirDrop->OnUnitDelivered.AddUObject(this, &USovietCounterattackMission::AirDrop_OnUnitDelivered);
		AirDrop->OnAirDropFinished.AddDynamic(this, &USovietCounterattackMission::AirDrop_OnFinished);
		M_AirSlots[PadIndex].AirDrop = AirDrop;
		ToFinish.Add(AirDrop);
		Transforms.Add(SpawnTransform);
	}
	M_AirQueue.RemoveAt(0, BatchSize);
	for (int32 Index = 0; Index < ToFinish.Num(); ++Index)
	{
		ToFinish[Index]->FinishSpawning(Transforms[Index]);
	}
	AirDrop_CheckBatch();
}

FSovietCounterattackAirSlot* USovietCounterattackMission::AirDrop_FindSlot(const AEnemyAirDrop* AirDrop)
{
	return M_AirSlots.FindByPredicate([AirDrop](const FSovietCounterattackAirSlot& Slot)
	{
		return Slot.AirDrop.Get() == AirDrop;
	});
}

void USovietCounterattackMission::AirDrop_OnUnitDelivered(AEnemyAirDrop* AirDrop, AActor* Unit)
{
	FSovietCounterattackAirSlot* const Slot = AirDrop_FindSlot(AirDrop);
	if (Slot == nullptr || not IsValid(Unit))
	{
		return;
	}
	RegisterSpawnedUnit(Unit);
	if (M_AirSlots.IsValidIndex(M_ArrivalPadIndex) && &M_AirSlots[M_ArrivalPadIndex] == Slot)
	{
		Arrival_OnUnitDelivered(Unit);
	}
	if (bM_AirBatchOrdered || Slot->bResolved)
	{
		// Too late for its group (or a second unit): it attacks on its own.
		OrderGroupAfterDelay(TArray<TWeakObjectPtr<AActor>>{TWeakObjectPtr<AActor>(Unit)},
		                     ESovietCounterattackSpawn::AirDrop, M_AirBatchWave);
		return;
	}
	Slot->DeliveredUnit = Unit;
	Slot->bResolved = true;
	AirDrop_CheckBatch();
}

void USovietCounterattackMission::AirDrop_OnFinished(AEnemyAirDrop* AirDrop)
{
	FSovietCounterattackAirSlot* const Slot = AirDrop_FindSlot(AirDrop);
	if (Slot == nullptr)
	{
		return;
	}
	// A drop that finished without a unit was shot down: that pad's unit never comes.
	Slot->bResolved = true;
	Slot->bFinished = true;
	AirDrop_CheckBatch();
}

void USovietCounterattackMission::AirDrop_CheckBatch()
{
	if (M_AirSlots.IsEmpty())
	{
		return;
	}
	bool bAllResolved = true;
	bool bAllFinished = true;
	for (const FSovietCounterattackAirSlot& Slot : M_AirSlots)
	{
		bAllResolved &= Slot.bResolved;
		bAllFinished &= Slot.bFinished;
	}
	if (bAllResolved && not bM_AirBatchOrdered)
	{
		// The batch's units are all on the ground: they attack together.
		bM_AirBatchOrdered = true;
		TArray<TWeakObjectPtr<AActor>> Units;
		for (const FSovietCounterattackAirSlot& Slot : M_AirSlots)
		{
			if (Slot.DeliveredUnit.IsValid())
			{
				Units.Add(Slot.DeliveredUnit);
			}
		}
		if (not Units.IsEmpty())
		{
			OrderGroupAfterDelay(Units, ESovietCounterattackSpawn::AirDrop, M_AirBatchWave);
		}
	}
	if (bAllFinished)
	{
		// Every aircraft has left the pads: the next four may come.
		AirDrop_ClearBatch(false);
		AirDrop_LaunchNextBatchIfIdle();
	}
}

void USovietCounterattackMission::AirDrop_ClearBatch(const bool bDestroyAirDrops)
{
	for (const FSovietCounterattackAirSlot& Slot : M_AirSlots)
	{
		AEnemyAirDrop* const AirDrop = Slot.AirDrop.Get();
		if (not IsValid(AirDrop))
		{
			continue;
		}
		AirDrop->OnUnitDelivered.RemoveAll(this);
		AirDrop->OnAirDropFinished.RemoveAll(this);
		if (bDestroyAirDrops)
		{
			AirDrop->Destroy();
		}
		else
		{
			// Usually called from inside its own finished broadcast.
			AirDrop->SetLifeSpan(SovietCounterattackConstants::FinishedAirDropLifeSpan);
		}
	}
	M_AirSlots.Empty();
}

// ------------------------------------------------------------------
// Train
// ------------------------------------------------------------------

bool USovietCounterattackMission::GetCanUseTrain() const
{
	return IsValid(Settings) && Settings->Train.TrainClass != nullptr && Settings->Train.PathPoints.Num() >= 2;
}

void USovietCounterattackMission::Train_Start(const TArray<FEnemyPlacementUnit>& Units, const int32 WaveNumber,
                                              const bool bCarriesLastWaveTank)
{
	if (Units.IsEmpty() && not bCarriesLastWaveTank)
	{
		return;
	}
	if (UsesRoadEntry(ESovietCounterattackSpawn::Train))
	{
		SpawnGroundGroup(Units, ESovietCounterattackSpawn::Train, WaveNumber,
		                 Spawn_GetGroundLocation(Settings->Spawns.StationSpawnLocation), bCarriesLastWaveTank);
		return;
	}
	if (not GetCanUseTrain())
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no train class or train path "
			"in the settings; the station units spawn without a train.");
		SpawnGroundGroup(Units, ESovietCounterattackSpawn::Train, WaveNumber, Settings->Spawns.StationSpawnLocation,
		                 bCarriesLastWaveTank);
		return;
	}
	FQueuedTrain& Queued = M_TrainQueue.AddDefaulted_GetRef();
	Queued.Units = Units;
	Queued.WaveNumber = WaveNumber;
	Queued.bCarriesLastWaveTank = bCarriesLastWaveTank;
	Train_StartNextIfIdle();
}

void USovietCounterattackMission::Train_StartNextIfIdle()
{
	UWorld* const World = GetWorld();
	if (not M_TrainRuns.IsEmpty() || M_TrainQueue.IsEmpty() || World == nullptr || M_Phase == EPhase::Done
		|| bM_HoldTrainForCinematic)
	{
		return;
	}
	const FQueuedTrain Queued = M_TrainQueue[0];
	M_TrainQueue.RemoveAt(0);
	const FSovietCounterattackTrainSettings& TrainSettings = Settings->Train;

	TArray<UStaticMesh*> CargoMeshes;
	int32 SquadCount = 0;
	for (const FEnemyPlacementUnit& Unit : Queued.Units)
	{
		if (Unit.Kind == EEnemyPlacementUnitKind::Squad)
		{
			++SquadCount;
			continue;
		}
		UStaticMesh* const Mesh = TrainSettings.CargoTankMeshes.IsEmpty()
			                          ? nullptr
			                          : TrainSettings.CargoTankMeshes[CargoMeshes.Num() % TrainSettings.CargoTankMeshes.
				                          Num()].Get();
		CargoMeshes.Add(Mesh);
	}
	if (Queued.bCarriesLastWaveTank)
	{
		CargoMeshes.Add(LastWaveTank_GetCargoMesh(CargoMeshes.Num()));
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASovietCargoTrain* const Train = World->SpawnActor<ASovietCargoTrain>(
		TrainSettings.TrainClass, TrainSettings.PathPoints[0], FRotator::ZeroRotator, Params);
	if (not IsValid(Train))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + " could not spawn the train; "
			"its units spawn at the station.");
		SpawnGroundGroup(Queued.Units, ESovietCounterattackSpawn::Train, Queued.WaveNumber,
		                 Settings->Spawns.StationSpawnLocation, Queued.bCarriesLastWaveTank);
		Train_StartNextIfIdle();
		return;
	}
	FPendingTrainRun& Run = M_TrainRuns.AddDefaulted_GetRef();
	Run.Train = Train;
	Run.Units = Queued.Units;
	Run.WaveNumber = Queued.WaveNumber;
	Run.bCarriesLastWaveTank = Queued.bCarriesLastWaveTank;
	Train->OnArrived.AddUObject(this, &USovietCounterattackMission::Train_OnArrived);
	Train->OnDeparted.AddUObject(this, &USovietCounterattackMission::Train_OnDeparted);
	// Squads ride in one goods wagon behind the flatcars.
	Train->StartRun(TrainSettings.PathPoints, TrainSettings.StopFrontLocation, CargoMeshes, SquadCount > 0 ? 1 : 0);
}

USovietCounterattackMission::FPendingTrainRun* USovietCounterattackMission::Train_FindRun(
	const ASovietCargoTrain* Train)
{
	return M_TrainRuns.FindByPredicate([Train](const FPendingTrainRun& Run) { return Run.Train.Get() == Train; });
}

void USovietCounterattackMission::Train_OnArrived(ASovietCargoTrain* Train)
{
	FPendingTrainRun* const Run = Train_FindRun(Train);
	UWorld* const World = GetWorld();
	if (Run == nullptr || World == nullptr)
	{
		return;
	}
	const float Delay = Settings->Train.UnloadDelaySeconds;
	const TWeakObjectPtr<ASovietCargoTrain> WeakTrain(Train);
	if (Delay <= 0.f)
	{
		Train_Unload(Train);
		return;
	}
	World->GetTimerManager().SetTimer(Run->UnloadTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakTrain]()
	{
		Train_Unload(WeakTrain.Get());
	}), Delay, false);
}

void USovietCounterattackMission::Train_Unload(ASovietCargoTrain* Train)
{
	FPendingTrainRun* const Run = Train_FindRun(Train);
	UWorld* const World = GetWorld();
	if (Run == nullptr || World == nullptr)
	{
		return;
	}
	const TArray<FEnemyPlacementUnit> Units = Run->Units;
	const int32 WaveNumber = Run->WaveNumber;
	const bool bWithLastWaveTank = Run->bCarriesLastWaveTank;
	Run->Units.Empty();
	Run->bCarriesLastWaveTank = false;
	if (IsValid(Train))
	{
		Train->HideCargo();
	}
	const TWeakObjectPtr<ASovietCargoTrain> WeakTrain(Train);
	World->GetTimerManager().SetTimer(Run->DepartTimer, FTimerDelegate::CreateWeakLambda(this, [WeakTrain]()
	{
		if (WeakTrain.IsValid())
		{
			WeakTrain->Depart();
		}
	}), FMath::Max(0.01f, Settings->Train.DepartDelaySeconds), false);
	// Last: the spawn callbacks may run inside this call and touch M_TrainRuns' neighbours.
	SpawnGroundGroup(Units, ESovietCounterattackSpawn::Train, WaveNumber, Settings->Spawns.StationSpawnLocation,
	                 bWithLastWaveTank);
}

void USovietCounterattackMission::Train_OnDeparted(ASovietCargoTrain* Train)
{
	const int32 RunIndex = M_TrainRuns.IndexOfByPredicate(
		[Train](const FPendingTrainRun& Run) { return Run.Train.Get() == Train; });
	if (RunIndex == INDEX_NONE)
	{
		return;
	}
	// A train that left without unloading (should not happen) still delivers its units at the station.
	const FPendingTrainRun Run = M_TrainRuns[RunIndex];
	M_TrainRuns.RemoveAt(RunIndex);
	if (not Run.Units.IsEmpty() || Run.bCarriesLastWaveTank)
	{
		SpawnGroundGroup(Run.Units, ESovietCounterattackSpawn::Train, Run.WaveNumber,
		                 Settings->Spawns.StationSpawnLocation, Run.bCarriesLastWaveTank);
	}
	Train_StartNextIfIdle();
}

// ------------------------------------------------------------------
// Kill the remaining Soviets
// ------------------------------------------------------------------

void USovietCounterattackMission::Remaining_Start()
{
	UWorld* const World = GetWorld();
	M_Phase = EPhase::KillRemaining;
	// Per group: the group markers stay (each goes with its group's last unit) and no unit gets its own icon.
	if (not GetMarksRemainingPerGroup())
	{
		for (const FName& MarkerId : M_GroupMarkerIds)
		{
			TrackUnitGroupOnMiniMap(MarkerId, {}, FVector::ZeroVector);
		}
		M_GroupMarkerIds.Empty();
	}
	for (const TWeakObjectPtr<AActor>& Unit : M_SpawnedUnits)
	{
		if (RTSFunctionLibrary::RTSIsValidWeak(Unit))
		{
			Remaining_AddUnit(Unit.Get());
		}
	}
	if (World != nullptr)
	{
		World->GetTimerManager().SetTimer(M_RemainingPollTimer, this, &USovietCounterattackMission::Remaining_Poll,
		                                  SovietCounterattackConstants::RemainingPollSeconds, true);
	}
	Remaining_Poll();
}

bool USovietCounterattackMission::GetMarksRemainingPerGroup() const
{
	return IsValid(Settings) && Settings->bMarkRemainingPerGroup && Settings->bMarkAttackGroupsOnMiniMap;
}

int32 USovietCounterattackMission::GetRemainingUnitIconCount() const
{
	int32 Count = 0;
	for (const FSovietCounterattackRemainingUnit& Remaining : M_RemainingUnits)
	{
		Count += Remaining.IconId.IsNone() ? 0 : 1;
	}
	return Count;
}

void USovietCounterattackMission::Remaining_AddUnit(AActor* Unit)
{
	if (not IsValid(Settings) || not RTSFunctionLibrary::RTSIsValid(Unit)
		|| M_RemainingUnits.ContainsByPredicate([Unit](const FSovietCounterattackRemainingUnit& Each)
		{
			return Each.Unit.Get() == Unit;
		}))
	{
		return;
	}
	FSovietCounterattackRemainingUnit& Remaining = M_RemainingUnits.AddDefaulted_GetRef();
	Remaining.Unit = Unit;
	// The heavy wave's priority tank and the last wave's tank keep their own markers; they still count as remaining. Per group, the unit's group
	// marker shows it (a unit still waiting for its order gets the marker with that order).
	if ((Unit == M_HeavyWave.PriorityTank.Get() && not M_HeavyWave.PriorityIconId.IsNone())
		|| (Unit == M_LastWaveTank.Tank.Get() && not M_LastWaveTank.MarkerId.IsNone())
		|| GetMarksRemainingPerGroup())
	{
		return;
	}
	const FName IconId(*FString::Printf(TEXT("SovietCounterattackLeft_%u_%d"), GetUniqueID(),
	                                    M_NextRemainingIconIndex++));
	Remaining.IconId = AddCustomMiniMapIcon(IconId, Settings->RemainingUnitIcon, SovietCounterattackMissionFilePrivate::GetUnitLocation(Unit),
	                                        FRotator::ZeroRotator, FMinimapIconTextPayload());
}

void USovietCounterattackMission::RefreshLiveObjective(const int32 AliveCount)
{
	if (not GetHasValidSettings())
	{
		return;
	}
	const bool bWaves = M_Phase == EPhase::Waves;
	const FText& Title = bWaves ? Settings->SurviveObjectiveTitle : Settings->RemainingObjectiveTitle;
	const FText& Body = bWaves ? Settings->SurviveObjectiveDescription : Settings->RemainingObjectiveDescription;
	const FText Count = FText::Format(Settings->LiveAttackerCountFormat, FText::AsNumber(AliveCount));
	const FText Description = Body.IsEmpty() ? Count : FText::Format(FText::FromString(TEXT("{0}\n{1}")), Body, Count);
	if (not Description.EqualTo(MissionWidgetState.MissionDescription) || not Title.EqualTo(MissionWidgetState.MissionTitle))
	{
		SetObjective(Title, Description);
	}
}

void USovietCounterattackMission::Remaining_Poll()
{
	if (M_Phase == EPhase::Waves)
	{
		RefreshLiveObjective(GetLivingSovietUnits().Num());
		return;
	}
	if (M_Phase != EPhase::KillRemaining)
	{
		return;
	}
	AFowManager* const FowManager = FRTS_Statics::GetFowManager(GetMissionManagerChecked());
	for (int32 Index = M_RemainingUnits.Num() - 1; Index >= 0; --Index)
	{
		const FSovietCounterattackRemainingUnit& Remaining = M_RemainingUnits[Index];
		if (RTSFunctionLibrary::RTSIsValidWeak(Remaining.Unit))
		{
			if (IsValid(FowManager) && not Remaining.IconId.IsNone())
			{
				FowManager->SetCustomMiniMapIconTransform(Remaining.IconId, SovietCounterattackMissionFilePrivate::GetUnitLocation(Remaining.Unit.Get()),
				                                          FRotator::ZeroRotator);
			}
			continue;
		}
		if (not Remaining.IconId.IsNone())
		{
			RemoveCustomMiniMapIcon(Remaining.IconId);
		}
		M_RemainingUnits.RemoveAt(Index);
	}
	const int32 Alive = M_RemainingUnits.Num();
	Remaining_RefreshObjective(Alive);
	if (Alive == 0 && GetUndeliveredUnitCount() == 0)
	{
		M_Phase = EPhase::Done;
		if (UWorld* const World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_RemainingPollTimer);
		}
		OnMissionComplete();
	}
}

void USovietCounterattackMission::Remaining_RefreshObjective(const int32 AliveCount)
{
	if (not IsValid(Settings))
	{
		return;
	}
	if (not Settings->LiveAttackerCountFormat.IsEmpty())
	{
		RefreshLiveObjective(AliveCount);
		return;
	}
	const int32 Undelivered = GetUndeliveredUnitCount();
	const FString Count = FRTSRichTextConverter::MakeRTSRich(FString::FromInt(AliveCount + Undelivered),
	                                                         ERTSRichText::Text_SubTitle);
	const FText Title = FText::FromString(Settings->RemainingObjectiveTitle.ToString() + TEXT(" ") + Count);
	if (Title.EqualTo(MissionWidgetState.MissionTitle))
	{
		return;
	}
	SetObjective(Title, Settings->RemainingObjectiveDescription);
}

// ------------------------------------------------------------------
// Queries
// ------------------------------------------------------------------

TArray<AActor*> USovietCounterattackMission::GetLivingSovietUnits() const
{
	TArray<AActor*> Living;
	for (const TWeakObjectPtr<AActor>& Unit : M_SpawnedUnits)
	{
		if (RTSFunctionLibrary::RTSIsValidWeak(Unit))
		{
			Living.Add(Unit.Get());
		}
	}
	return Living;
}

TArray<FVector> USovietCounterattackMission::GetLivingSovietUnitLocations() const
{
	TArray<FVector> Locations;
	for (const AActor* Unit : GetLivingSovietUnits())
	{
		Locations.Add(SovietCounterattackMissionFilePrivate::GetUnitLocation(Unit));
	}
	return Locations;
}

int32 USovietCounterattackMission::GetUndeliveredUnitCount() const
{
	int32 Count = M_AirQueue.Num();
	for (const FSovietCounterattackAirSlot& Slot : M_AirSlots)
	{
		Count += Slot.bResolved ? 0 : 1;
	}
	for (const FSovietCounterattackGroundGroup& Group : M_GroundGroups)
	{
		Count += Group.PendingSpawnKeys.Num();
	}
	for (const FPendingTrainRun& Run : M_TrainRuns)
	{
		Count += Run.Units.Num();
	}
	for (const FQueuedTrain& Queued : M_TrainQueue)
	{
		Count += Queued.Units.Num();
	}
	// The last wave's tank while it rides (or waits for) its train; once queued its spawn key counts above.
	if (not M_LastWaveTank.TankClass.IsNull() && not M_LastWaveTank.bSpawnQueued)
	{
		++Count;
	}
	return Count;
}

// ------------------------------------------------------------------
// Dig-in intro: Dig In field manual -> markers on the ridges -> camera tour -> prepare countdown
// ------------------------------------------------------------------

void USovietCounterattackMission::Intro_Start()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings))
	{
		return;
	}
	M_IntroStage = EIntroStage::Takeover;
	// Placed first so they already stand on the ridges while the field manual explains digging in.
	Intro_SpawnMarkers();
	Intro_RevealPositions();
	if (not Settings->DigInIntro.bShowDigInTakeover)
	{
		Intro_StartTour();
		return;
	}
	UInfoTakeoverSubsystem* const InfoTakeovers = World->GetSubsystem<UInfoTakeoverSubsystem>();
	if (InfoTakeovers == nullptr)
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no info takeover subsystem; "
			"the Dig In field manual is not shown.");
		Intro_StartTour();
		return;
	}
	// Bound before queueing: the subsystem can open and finish the request inside the queue call.
	bM_IntroTakeoverQueuing = true;
	bM_IntroTakeoverFinishedWhileQueuing = false;
	M_DigInTakeoverHandle = InfoTakeovers->OnTakeoverRequestFinished.AddUObject(
		this, &USovietCounterattackMission::Intro_OnTakeoverFinished);
	M_DigInTakeoverRequestId = InfoTakeovers->QueueDigInTakeover();
	bM_IntroTakeoverQueuing = false;
	if (M_DigInTakeoverRequestId == INDEX_NONE || bM_IntroTakeoverFinishedWhileQueuing)
	{
		Intro_UnbindTakeover();
		Intro_StartTour();
	}
}

void USovietCounterattackMission::Intro_OnTakeoverFinished(const int32 RequestId,
                                                           const EInfoTakeoverRequestResult Result)
{
	if (bM_IntroTakeoverQueuing)
	{
		bM_IntroTakeoverFinishedWhileQueuing = true;
		return;
	}
	if (RequestId != M_DigInTakeoverRequestId || M_IntroStage != EIntroStage::Takeover)
	{
		return;
	}
	Intro_UnbindTakeover();
	if (Result == EInfoTakeoverRequestResult::Cancelled)
	{
		// The world is ending.
		return;
	}
	Intro_StartTour();
}

void USovietCounterattackMission::Intro_UnbindTakeover()
{
	if (M_DigInTakeoverHandle.IsValid())
	{
		if (UWorld* const World = GetWorld())
		{
			if (UInfoTakeoverSubsystem* const InfoTakeovers = World->GetSubsystem<UInfoTakeoverSubsystem>())
			{
				InfoTakeovers->OnTakeoverRequestFinished.Remove(M_DigInTakeoverHandle);
			}
		}
	}
	M_DigInTakeoverHandle.Reset();
	M_DigInTakeoverRequestId = INDEX_NONE;
}

FVector USovietCounterattackMission::Intro_GetGroundLocation(const FVector& Location) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return Location;
	}
	using SovietCounterattackConstants::MarkerTraceHalfHeight;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SovietCounterattackDigInMarker), false);
	// World static only: a unit standing on the spot must not lift the marker onto its roof.
	const FCollisionObjectQueryParams ObjectParams(ECC_WorldStatic);
	const FVector Start(Location.X, Location.Y, Location.Z + MarkerTraceHalfHeight);
	const FVector End(Location.X, Location.Y, Location.Z - MarkerTraceHalfHeight);
	if (World->LineTraceSingleByObjectType(Hit, Start, End, ObjectParams, Params))
	{
		return Hit.ImpactPoint;
	}
	return Location;
}

void USovietCounterattackMission::Intro_SpawnMarkers()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings))
	{
		return;
	}
	Intro_RemoveMarkers();
	const FSovietCounterattackDigInIntroSettings& Intro = Settings->DigInIntro;
	UClass* const MarkerClass = Intro.MarkerClass.LoadSynchronous();
	const int32 Count = Intro.MarkerLocations.Num();
	// One slot per position, in MarkerLocations order (a slot stays empty when its marker could not spawn).
	M_DigInMarkers.SetNum(Count);
	M_DigInMarkerIconIds.Init(NAME_None, Count);
	M_DigInPositions.SetNum(Count);
	M_PositionHeld.Init(false, Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Location = Intro_GetGroundLocation(Intro.MarkerLocations[Index]);
		M_DigInPositions[Index] = Location;
		Positions_SetIcon(Index, true);
		if (MarkerClass == nullptr)
		{
			continue;
		}
		FVector ToFacing = Intro.MarkerFacingTarget - Location;
		ToFacing.Z = 0.f;
		const float Yaw = (ToFacing.IsNearlyZero() ? 0.f : ToFacing.Rotation().Yaw) + Intro.MarkerYawOffset;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* const Marker = World->SpawnActor<AActor>(MarkerClass, Location, FRotator(0.f, Yaw, 0.f), Params);
		if (not IsValid(Marker))
		{
			continue;
		}
		// The hint Blueprint gives itself a short life span on BeginPlay; these stay for the whole preparation.
		Marker->SetLifeSpan(0.f);
		M_DigInMarkers[Index] = Marker;
		Positions_SetMarkerText(Index, Intro.MarkerText);
	}
	if (MarkerClass == nullptr && Count > 0)
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no dig-in marker class (set "
			"DigInIntro.MarkerClass on the settings); only the minimap icons show the dig-in positions.");
	}
	if (Count > 0)
	{
		World->GetTimerManager().SetTimer(M_PositionPollTimer, this, &USovietCounterattackMission::Positions_Poll,
		                                  SovietCounterattackConstants::PositionPollSeconds, true);
	}
}

void USovietCounterattackMission::Positions_SetIcon(const int32 Index, const bool bShow)
{
	if (not M_DigInMarkerIconIds.IsValidIndex(Index) || not M_DigInPositions.IsValidIndex(Index)
		|| not IsValid(Settings))
	{
		return;
	}
	if (not bShow)
	{
		if (M_DigInMarkerIconIds[Index] != NAME_None)
		{
			RemoveCustomMiniMapIcon(M_DigInMarkerIconIds[Index]);
			M_DigInMarkerIconIds[Index] = NAME_None;
		}
		return;
	}
	if (M_DigInMarkerIconIds[Index] != NAME_None)
	{
		return;
	}
	const FName IconId(*FString::Printf(TEXT("SovietCounterattack_DigIn_%u_%d"), GetUniqueID(), Index));
	M_DigInMarkerIconIds[Index] = AddCustomMiniMapIcon(IconId, Settings->DigInIntro.MarkerMiniMapIcon,
	                                                   M_DigInPositions[Index], FRotator::ZeroRotator,
	                                                   FMinimapIconTextPayload());
}

void USovietCounterattackMission::Positions_SetMarkerText(const int32 Index, const FText& Text) const
{
	AActor* const Marker = M_DigInMarkers.IsValidIndex(Index) ? M_DigInMarkers[Index].Get() : nullptr;
	if (not IsValid(Marker) || Text.IsEmpty())
	{
		return;
	}
	if (UFunction* const SetTextEvent = Marker->FindFunction(SovietCounterattackConstants::MarkerSetTextEventName))
	{
		SovietCounterattackConstants::FMarkerSetTextParams TextParams{Text};
		Marker->ProcessEvent(SetTextEvent, &TextParams);
	}
}

void USovietCounterattackMission::Positions_SetHeld(const int32 Index, const bool bHeld)
{
	if (not M_PositionHeld.IsValidIndex(Index) || M_PositionHeld[Index] == bHeld || not IsValid(Settings))
	{
		return;
	}
	M_PositionHeld[Index] = bHeld;
	// Held: the ghost wall and arrow go; the text widget stays and says so.
	Positions_SetMarkerGhostVisible(Index, not bHeld);
	Positions_SetMarkerText(Index, bHeld ? Settings->DigInIntro.MarkerHeldText : Settings->DigInIntro.MarkerText);
	Positions_SetIcon(Index, not bHeld);
}

void USovietCounterattackMission::Positions_SetMarkerGhostVisible(const int32 Index, const bool bVisible) const
{
	AActor* const Marker = M_DigInMarkers.IsValidIndex(Index) ? M_DigInMarkers[Index].Get() : nullptr;
	if (not IsValid(Marker))
	{
		return;
	}
	TArray<UPrimitiveComponent*> Primitives;
	Marker->GetComponents<UPrimitiveComponent>(Primitives);
	for (UPrimitiveComponent* const Primitive : Primitives)
	{
		if (not Primitive->IsA<UWidgetComponent>())
		{
			Primitive->SetVisibility(bVisible, true);
		}
	}
}

int32 USovietCounterattackMission::Positions_FindHeldIndex(const ATankMaster* Tank) const
{
	if (not IsValid(Tank) || not IsValid(Settings) || not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(Tank)))
	{
		return INDEX_NONE;
	}
	const UDigInComponent* const DigIn = Tank->FindComponentByClass<UDigInComponent>();
	if (DigIn == nullptr || not DigIn->GetIsDugIn())
	{
		return INDEX_NONE;
	}
	// The closest position in range; two vehicles on one position still hold just that one.
	int32 Closest = INDEX_NONE;
	float ClosestDistanceSquared = FMath::Square(Settings->DigInIntro.PositionRadius);
	for (int32 Index = 0; Index < M_DigInPositions.Num(); ++Index)
	{
		const float DistanceSquared = FVector::DistSquared2D(Tank->GetActorLocation(), M_DigInPositions[Index]);
		if (DistanceSquared <= ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			Closest = Index;
		}
	}
	return Closest;
}

int32 USovietCounterattackMission::GetDigInPositionsHeld() const
{
	int32 Held = 0;
	for (const bool bHeld : M_PositionHeld)
	{
		Held += bHeld ? 1 : 0;
	}
	return Held;
}

#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission_Positions_Poll.inl"
void USovietCounterattackMission::Positions_RefreshObjective()
{
	if (not IsValid(Settings) || M_Phase != EPhase::Preparing)
	{
		return;
	}
	const FSovietCounterattackDigInIntroSettings& Intro = Settings->DigInIntro;
	// Once every position is held the counter has done its job and goes; it comes back if a position is lost again
	// before the waves (the player should know a position needs a vehicle).
	const bool bAllHeld = GetDigInPositionsHeld() >= M_DigInPositions.Num();
	if (not Intro.bEnabled || M_DigInPositions.IsEmpty() || Intro.PositionsObjectiveLine.IsEmpty() || bAllHeld)
	{
		SetObjective(Settings->PrepareObjectiveTitle, Settings->PrepareObjectiveDescription);
		return;
	}
	FFormatNamedArguments Args;
	Args.Add(TEXT("Held"), GetDigInPositionsHeld());
	Args.Add(TEXT("Total"), M_DigInPositions.Num());
	const FText Line = FText::Format(Intro.PositionsObjectiveLine, Args);
	SetObjective(Settings->PrepareObjectiveTitle,
	             FText::Format(FText::FromString(TEXT("{0}\n\n{1}")), Settings->PrepareObjectiveDescription, Line));
}

void USovietCounterattackMission::Positions_OnWavesStart()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PositionPollTimer);
	}
	if (not IsValid(Settings) || M_DigInPositions.IsEmpty() || bM_AllPositionsRewardPaid)
	{
		return;
	}
	if (GetDigInPositionsHeld() < M_DigInPositions.Num())
	{
		return;
	}
	bM_AllPositionsRewardPaid = true;
	const FSovietCounterattackDigInIntroSettings& Intro = Settings->DigInIntro;
	const auto PayReward = [&Intro](UPlayerResourceManager* const Resources)
	{
		if (not IsValid(Resources))
		{
			return;
		}
		for (const FSovietCounterattackResourceReward& Reward : Intro.AllPositionsHeldReward)
		{
			if (Reward.Amount > 0)
			{
				Resources->AddResource(Reward.Resource, Reward.Amount);
			}
		}
	};
	if (FRTSPlayers::HasMatchRoles())
	{
		PayReward(FRTSPlayerStates::GetResourceManagerOfPlayer(this, FRTSMatchSlots::Host));
		PayReward(FRTSPlayerStates::GetResourceManagerOfPlayer(this, FRTSMatchSlots::Guest));
	}
	else
	{
		PayReward(FRTS_Statics::GetPlayerResourceManager(this));
	}
	if (Intro.AllPositionsHeldLine != nullptr)
	{
		PlayPortrait(Intro.VoiceLinePortrait, Intro.AllPositionsHeldLine);
	}
	RTSFunctionLibrary::PrintString("Soviet counterattack: every dig-in position held; reward paid.");
}

void USovietCounterattackMission::Intro_RevealPositions()
{
	const FSovietCounterattackDigInIntroSettings& Intro = Settings->DigInIntro;
	if (Intro.RevealRadius <= 0.f)
	{
		return;
	}
	// World time: the paused takeover does not use any of it up. Covers the tour and the whole prepare countdown,
	// so the markers stay in sight until the waves come.
	float Seconds = Intro.TourSettings.ReturnSeconds + Intro.RevealSecondsAfterTour
		+ static_cast<float>(M_PrepareSeconds);
	for (const FMissionCameraTourShot& Shot : Intro.TourShots)
	{
		Seconds += Shot.Seconds;
	}
	for (const FVector& Location : Intro.MarkerLocations)
	{
		RevealAreaForSeconds(Location, Intro.RevealRadius, Seconds);
	}
}

void USovietCounterattackMission::Intro_RemoveMarkers()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PositionPollTimer);
	}
	for (const TWeakObjectPtr<AActor>& Marker : M_DigInMarkers)
	{
		if (Marker.IsValid())
		{
			Marker->Destroy();
		}
	}
	M_DigInMarkers.Empty();
	for (const FName& IconId : M_DigInMarkerIconIds)
	{
		if (IconId != NAME_None)
		{
			RemoveCustomMiniMapIcon(IconId);
		}
	}
	M_DigInMarkerIconIds.Empty();
}

TArray<AActor*> USovietCounterattackMission::GetDigInMarkers() const
{
	TArray<AActor*> Markers;
	for (const TWeakObjectPtr<AActor>& Marker : M_DigInMarkers)
	{
		if (Marker.IsValid())
		{
			Markers.Add(Marker.Get());
		}
	}
	return Markers;
}

void USovietCounterattackMission::Intro_StartTour()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings) || M_Phase != EPhase::Preparing)
	{
		return;
	}
	M_IntroStage = EIntroStage::Tour;
	const FSovietCounterattackDigInIntroSettings& Intro = Settings->DigInIntro;
	if (Intro.TourShots.IsEmpty())
	{
		Intro_Finish();
		return;
	}
	// A refused tour still reports through OnCameraTourFinishedNative next frame.
	PlayCameraTour(Intro.TourShots, Intro.TourSettings, SovietCounterattackConstants::DigInTourId);
	if (Intro.VoiceLine == nullptr)
	{
		return;
	}
	// The tour's takeover stops a portrait that is already playing, and the tour may wait for the screen: the line
	// starts VoiceLineDelaySeconds after the first shot is on screen.
	World->GetTimerManager().SetTimer(M_IntroVoiceLineTimer, this,
	                                  &USovietCounterattackMission::Intro_WaitForFirstTourShot,
	                                  SovietCounterattackConstants::IntroVoiceLinePollSeconds, true);
}

void USovietCounterattackMission::Intro_WaitForFirstTourShot()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings) || M_IntroStage != EIntroStage::Tour)
	{
		if (World != nullptr)
		{
			World->GetTimerManager().ClearTimer(M_IntroVoiceLineTimer);
		}
		return;
	}
	if (GetCameraTourShotIndex() < 0)
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_IntroVoiceLineTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (IsValid(Settings) && Settings->DigInIntro.VoiceLine != nullptr)
		{
			PlayPortrait(Settings->DigInIntro.VoiceLinePortrait, Settings->DigInIntro.VoiceLine);
		}
	}), FMath::Max(0.01f, Settings->DigInIntro.VoiceLineDelaySeconds), false);
}

void USovietCounterattackMission::OnCameraTourFinishedNative(const int32 ID, const bool bWasShown)
{
	Super::OnCameraTourFinishedNative(ID, bWasShown);
	if (ID != SovietCounterattackConstants::DigInTourId || M_IntroStage != EIntroStage::Tour)
	{
		return;
	}
	Intro_Finish();
}

void USovietCounterattackMission::Intro_Finish()
{
	M_IntroStage = EIntroStage::Done;
	Start_PrepareCountdown();
}

// ------------------------------------------------------------------
// First wave arrival cinematic
// ------------------------------------------------------------------

void USovietCounterattackMission::Arrival_Arm(const TArray<FEnemyPlacementUnit>& AirUnits, const bool bHasTrain)
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings) || M_ArrivalStage != EArrivalStage::NotStarted)
	{
		return;
	}
	const FSovietCounterattackArrivalCinematicSettings& Cinematic = Settings->ArrivalCinematic;
	const int32 PadCount = Settings->Spawns.LandingPadCenters.Num();
	if (not Cinematic.bEnabled || Cinematic.Sequence.IsNull() || AirUnits.IsEmpty() || PadCount <= 0
		|| not M_AirSlots.IsEmpty() || not M_AirQueue.IsEmpty())
	{
		// Nothing to film at the landing field (or another batch is still out): no cinematic.
		M_ArrivalStage = EArrivalStage::Over;
		Arrival_OnOver();
		return;
	}
	// The first batch flies the queue's first units, one per pad in order: film a pad that brings a vehicle.
	M_ArrivalPadIndex = 0;
	const int32 BatchSize = FMath::Min(PadCount, AirUnits.Num());
	for (int32 Index = 0; Index < BatchSize; ++Index)
	{
		if (AirUnits[Index].Kind == EEnemyPlacementUnitKind::Vehicle)
		{
			M_ArrivalPadIndex = Index;
			break;
		}
	}
	M_ArrivalPadGround = AirDrop_GetPadLocation(M_ArrivalPadIndex);
	M_ArrivalStage = EArrivalStage::Waiting;
	M_ArrivalWaitSeconds = 0.f;
	M_ArrivalClosingSpeed = 0.f;
	M_ArrivalLastPadDistance = -1.f;
	M_ArrivalResult = 0;
	bM_ArrivalUnitDelivered = false;
	bM_ArrivalTrainReleased = not bHasTrain;
	bM_HoldTrainForCinematic = bHasTrain && GetCanUseTrain();
	bM_ArrivalFilmsTrain = bM_HoldTrainForCinematic;
	if (not bM_HoldTrainForCinematic)
	{
		bM_ArrivalTrainReleased = true;
	}
	World->GetTimerManager().SetTimer(M_ArrivalPollTimer, this, &USovietCounterattackMission::Arrival_Poll,
	                                  SovietCounterattackConstants::ArrivalPollSeconds, true);
}

void USovietCounterattackMission::Arrival_Poll()
{
	using namespace SovietCounterattackConstants;
	if (M_ArrivalStage != EArrivalStage::Waiting || not IsValid(Settings))
	{
		return;
	}
	const FSovietCounterattackArrivalCinematicSettings& Cinematic = Settings->ArrivalCinematic;
	M_ArrivalWaitSeconds += ArrivalPollSeconds;
	if (M_ArrivalWaitSeconds > Cinematic.MaxWaitSeconds)
	{
		RTSFunctionLibrary::PrintString("Soviet counterattack: no landing field aircraft came near its pad in time; "
			"no arrival cinematic.");
		Arrival_Clear(true);
		return;
	}
	AAircraftMaster* const Aircraft = Arrival_FindAircraft();
	if (not IsValid(Aircraft))
	{
		return;
	}
	if (M_ArrivalAircraft.Get() != Aircraft)
	{
		M_ArrivalAircraft = Aircraft;
		M_ArrivalLastPadDistance = -1.f;
	}
	const float Distance = FVector::Dist2D(Aircraft->GetActorLocation(), M_ArrivalPadGround);
	if (M_ArrivalLastPadDistance >= 0.f)
	{
		const float Closing = (M_ArrivalLastPadDistance - Distance) / ArrivalPollSeconds;
		M_ArrivalClosingSpeed = FMath::Lerp(M_ArrivalClosingSpeed, Closing, ArrivalClosingSpeedBlend);
	}
	M_ArrivalLastPadDistance = Distance;
	float SecondsToPad = TNumericLimits<float>::Max();
	if (Distance <= ArrivalAtPadDistance)
	{
		SecondsToPad = 0.f;
	}
	else if (M_ArrivalClosingSpeed > ArrivalMinClosingSpeed)
	{
		SecondsToPad = Distance / M_ArrivalClosingSpeed;
	}
	const float TrainShot = bM_ArrivalFilmsTrain ? Cinematic.TrainShotSeconds : 0.f;
	if (not bM_ArrivalTrainReleased && SecondsToPad <= Cinematic.TrainPreRollSeconds + TrainShot
		+ Cinematic.DropLeadSeconds)
	{
		Arrival_ReleaseTrain();
	}
	if (SecondsToPad > TrainShot + Cinematic.DropLeadSeconds || GetIsCameraTourPlaying())
	{
		return;
	}
	if (not Arrival_StartCinematic())
	{
		Arrival_Clear(true);
	}
}

void USovietCounterattackMission::Arrival_ReleaseTrain()
{
	bM_ArrivalTrainReleased = true;
	if (not bM_HoldTrainForCinematic)
	{
		return;
	}
	bM_HoldTrainForCinematic = false;
	Train_StartNextIfIdle();
}

UMovieSceneSequencePlayer* USovietCounterattackMission::Arrival_GetPlayer() const
{
	return IsValid(M_ArrivalSequenceActor) ? M_ArrivalSequenceActor->GetSequencePlayer() : nullptr;
}

float USovietCounterattackMission::Arrival_GetSequenceSeconds() const
{
	const UMovieSceneSequencePlayer* const Player = Arrival_GetPlayer();
	return IsValid(Player) ? static_cast<float>(Player->GetCurrentTime().AsSeconds()) : 0.f;
}

void USovietCounterattackMission::Arrival_SetSequenceLength(const float Seconds) const
{
	if (UMovieSceneSequencePlayer* const Player = Arrival_GetPlayer())
	{
		Player->SetTimeRange(0.f, FMath::Max(0.1f, Seconds));
	}
}

AActor* USovietCounterattackMission::GetArrivalCinematicCamera() const
{
	return M_ArrivalCamera;
}

bool USovietCounterattackMission::Arrival_StartCinematic()
{
	using namespace SovietCounterattackConstants;
	UWorld* const World = GetWorld();
	ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	if (World == nullptr || not IsValid(Settings) || not IsValid(PlayerController))
	{
		return false;
	}
	const FSovietCounterattackArrivalCinematicSettings& Cinematic = Settings->ArrivalCinematic;
	ULevelSequence* const Sequence = Cinematic.Sequence.LoadSynchronous();
	if (Sequence == nullptr)
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the arrival cinematic's "
			"level sequence did not load; no cinematic.");
		return false;
	}

	ASovietCargoTrain* const Train = M_TrainRuns.IsEmpty() ? nullptr : M_TrainRuns[0].Train.Get();
	const bool bFilmTrain = IsValid(Train) && not Train->GetHasArrived() && Cinematic.TrainShotSeconds > 0.f;
	const float TrainShotSeconds = bFilmTrain ? Cinematic.TrainShotSeconds : 0.f;
	const float TotalSeconds = TrainShotSeconds + Cinematic.DropShotMaxSeconds;

	FMovieSceneSequencePlaybackSettings PlaybackSettings;
	// Pausing at the end reports OnFinished without an OnStop first, so the session sees a natural finish.
	PlaybackSettings.bPauseAtEnd = true;
	ALevelSequenceActor* SequenceActor = nullptr;
	ULevelSequencePlayer* const Player = ULevelSequencePlayer::CreateLevelSequencePlayer(
		World, Sequence, PlaybackSettings, SequenceActor);
	if (not IsValid(Player) || not IsValid(SequenceActor))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": could not create the arrival "
			"cinematic's sequence player.");
		return false;
	}
	M_ArrivalSequenceActor = SequenceActor;
	Player->SetTimeRange(0.f, TotalSeconds);

	if (not Arrival_SpawnCamera())
	{
		SequenceActor->Destroy();
		M_ArrivalSequenceActor = nullptr;
		return false;
	}
	if (bFilmTrain)
	{
		Arrival_SetupTrainShot(*Train, TrainShotSeconds);
	}
	else
	{
		M_ArrivalStage = EArrivalStage::DropShot;
	}
	M_ArrivalDropShotStart = TrainShotSeconds;
	bM_ArrivalHasLookAt = false;
	// The mission timer is not part of the HUD the takeover hides.
	if (M_TimerWidget.IsValid() && M_TimerWidget->IsVisible())
	{
		M_ArrivalTimerVisibility = M_TimerWidget->GetVisibility();
		M_TimerWidget->SetVisibility(ESlateVisibility::Collapsed);
		bM_ArrivalHidTimer = true;
	}
	RevealAreaForSeconds(M_ArrivalPadGround, Cinematic.RevealRadius, TotalSeconds + ArrivalRevealExtraSeconds);
	Arrival_TickCamera();

	bool bStarted = false;
	M_ArrivalSession = OnCinematicTakeOverWithSkipping(Player, Cinematic.bAllowSkipping, bStarted);
	if (not bStarted || not IsValid(M_ArrivalSession))
	{
		M_ArrivalSession = nullptr;
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": the arrival cinematic "
			"takeover did not start.");
		M_ArrivalCamera->Destroy();
		M_ArrivalCamera = nullptr;
		SequenceActor->Destroy();
		M_ArrivalSequenceActor = nullptr;
		return false;
	}
	M_ArrivalSession->OnCompletedWithResult.AddDynamic(this, &USovietCounterattackMission::Arrival_OnSessionCompleted);
	if (Cinematic.TimeDilation < 1.f)
	{
		M_ArrivalPreviousTimeDilation = UGameplayStatics::GetGlobalTimeDilation(World);
		UGameplayStatics::SetGlobalTimeDilation(World, Cinematic.TimeDilation);
		bM_ArrivalChangedTimeDilation = true;
	}
	World->GetTimerManager().ClearTimer(M_ArrivalPollTimer);
	PlayerController->SetViewTargetWithBlend(M_ArrivalCamera, 0.f);
	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &USovietCounterattackMission::Arrival_TickCamera));
	RTSFunctionLibrary::PrintString(FString::Printf(
		TEXT("Soviet counterattack: arrival cinematic started (train shot %s, pad %d)"),
		bFilmTrain ? TEXT("yes") : TEXT("no"), M_ArrivalPadIndex));
	return true;
}

bool USovietCounterattackMission::Arrival_SpawnCamera()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings))
	{
		return false;
	}
	FActorSpawnParameters CameraParams;
	CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CameraParams.ObjectFlags |= RF_Transient;
	M_ArrivalCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), M_ArrivalPadGround,
	                                                  FRotator::ZeroRotator, CameraParams);
	if (not IsValid(M_ArrivalCamera))
	{
		return false;
	}
	if (UCameraComponent* const CameraComponent = M_ArrivalCamera->GetCameraComponent())
	{
		CameraComponent->SetFieldOfView(Settings->ArrivalCinematic.FieldOfView);
		CameraComponent->SetConstraintAspectRatio(false);
	}
	return true;
}

FVector USovietCounterattackMission::Arrival_GetTrackDirectionAt(const FVector& Location) const
{
	const TArray<FVector>& Path = Settings->Train.PathPoints;
	FVector Direction = FVector::ForwardVector;
	float BestDistanceSquared = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
	{
		const FVector Closest = FMath::ClosestPointOnSegment(Location, Path[Index], Path[Index + 1]);
		const float DistanceSquared = FVector::DistSquared(Closest, Location);
		if (DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			Direction = (Path[Index + 1] - Path[Index]).GetSafeNormal2D();
		}
	}
	return Direction;
}

void USovietCounterattackMission::Arrival_SetupTrainShot(const ASovietCargoTrain& Train, const float TrainShotSeconds)
{
	const FSovietCounterattackArrivalCinematicSettings& Cinematic = Settings->ArrivalCinematic;
	// A fixed camera ahead of the front flatcar, beside the rails and high: the train rolls towards it.
	const TArray<FVector> Cargo = Train.GetCargoWorldLocations();
	const FVector Front = Cargo.IsEmpty() ? Train.GetActorLocation() : Cargo[0];
	const FVector Direction = Arrival_GetTrackDirectionAt(Front);
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal();
	M_ArrivalTrainCameraLocation = Front + Direction * Cinematic.TrainCameraAhead
		+ Right * Cinematic.TrainCameraSide + FVector(0.f, 0.f, Cinematic.TrainCameraHeight);
	M_ArrivalTrainDirection = Direction;
	M_ArrivalStage = EArrivalStage::TrainShot;
	RevealAreaForSeconds(Front + Direction * (Cinematic.TrainCameraAhead * 0.5f), Cinematic.RevealRadius,
	                     TrainShotSeconds + SovietCounterattackConstants::ArrivalRevealExtraSeconds);
}

void USovietCounterattackMission::Arrival_EnterDropShot()
{
	M_ArrivalStage = EArrivalStage::DropShot;
	bM_ArrivalHasLookAt = false;
}

void USovietCounterattackMission::Arrival_TickCamera()
{
	using namespace SovietCounterattackConstants;
	UWorld* const World = GetWorld();
	const bool bInShot = M_ArrivalStage == EArrivalStage::TrainShot || M_ArrivalStage == EArrivalStage::DropShot;
	if (World == nullptr || not bInShot || not IsValid(M_ArrivalCamera) || not IsValid(Settings))
	{
		return;
	}
	const FSovietCounterattackArrivalCinematicSettings& Cinematic = Settings->ArrivalCinematic;
	const float SequenceSeconds = Arrival_GetSequenceSeconds();
	if (M_ArrivalStage == EArrivalStage::TrainShot && SequenceSeconds >= M_ArrivalDropShotStart)
	{
		Arrival_EnterDropShot();
	}

	FVector CameraLocation;
	FVector LookAt;
	if (M_ArrivalStage == EArrivalStage::TrainShot)
	{
		ASovietCargoTrain* const Train = M_TrainRuns.IsEmpty() ? nullptr : M_TrainRuns[0].Train.Get();
		const TArray<FVector> Cargo = IsValid(Train) ? Train->GetCargoWorldLocations() : TArray<FVector>();
		CameraLocation = M_ArrivalTrainCameraLocation;
		LookAt = (Cargo.IsEmpty() ? (IsValid(Train) ? Train->GetActorLocation() : CameraLocation) : Cargo[0])
			+ M_ArrivalTrainDirection * Cinematic.TrainLookAhead + FVector(0.f, 0.f, ArrivalTrainLookLift);
	}
	else
	{
		const FVector Back = FRotator(0.f, Cinematic.DropCameraYaw, 0.f).Vector();
		CameraLocation = M_ArrivalPadGround - Back * Cinematic.DropCameraDistance
			+ FVector(0.f, 0.f, Cinematic.DropCameraHeight);
		// Re-picked every frame: the aircraft that ends up over the filmed pad is the one to watch, not one that led
		// the batch (aircraft take off staggered).
		M_ArrivalAircraft = Arrival_FindAircraft();
		const FVector PadLook = M_ArrivalPadGround + FVector(0.f, 0.f, ArrivalLookAtLift);
		FVector Desired = PadLook;
		if (M_ArrivalDeliveredUnit.IsValid())
		{
			// The vehicle is down: end on it.
			Desired = SovietCounterattackMissionFilePrivate::GetUnitLocation(M_ArrivalDeliveredUnit.Get()) + FVector(0.f, 0.f, ArrivalUnitLookLift);
		}
		else if (M_ArrivalAircraft.IsValid())
		{
			const FVector Offset = (M_ArrivalAircraft->GetActorLocation() - PadLook).GetClampedToMaxSize(
				ArrivalMaxLookOffset);
			Desired = PadLook + Offset * Cinematic.DropLookAtAircraftWeight;
		}
		Desired.Z = FMath::Min(Desired.Z, M_ArrivalPadGround.Z + Cinematic.DropLookAtMaxHeight);
		LookAt = bM_ArrivalHasLookAt
			         ? FMath::VInterpTo(M_ArrivalLookAt, Desired, World->GetDeltaSeconds(), ArrivalLookAtInterpSpeed)
			         : Desired;
		M_ArrivalLookAt = LookAt;
		bM_ArrivalHasLookAt = true;
	}
	M_ArrivalCamera->SetActorLocationAndRotation(CameraLocation, (LookAt - CameraLocation).Rotation());
	if (M_ArrivalSession != nullptr && not M_ArrivalSession->GetHasCompleted())
	{
		World->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateUObject(this, &USovietCounterattackMission::Arrival_TickCamera));
	}
}

void USovietCounterattackMission::Arrival_OnUnitDelivered(AActor* Unit)
{
	if (bM_ArrivalUnitDelivered || not IsValid(Settings))
	{
		return;
	}
	bM_ArrivalUnitDelivered = true;
	M_ArrivalDeliveredUnit = Unit;
	if (M_ArrivalStage == EArrivalStage::Waiting)
	{
		// Arrived sooner than the closing speed said: show it on the ground now rather than not at all.
		if (not Arrival_StartCinematic())
		{
			Arrival_Clear(true);
			return;
		}
	}
	if (M_ArrivalStage != EArrivalStage::TrainShot && M_ArrivalStage != EArrivalStage::DropShot)
	{
		return;
	}
	const float EndSeconds = FMath::Max(Arrival_GetSequenceSeconds(), M_ArrivalDropShotStart)
		+ Settings->ArrivalCinematic.SecondsAfterDelivery;
	Arrival_SetSequenceLength(EndSeconds);
}

void USovietCounterattackMission::Arrival_OnSessionCompleted(const EMissionCinematicTakeOverResult Result)
{
	M_ArrivalResult = static_cast<int32>(Result);
	RTSFunctionLibrary::PrintString(FString::Printf(TEXT("Soviet counterattack: arrival cinematic ended (%d)"),
	                                                M_ArrivalResult));
	Arrival_Clear(true);
}

void USovietCounterattackMission::Arrival_Clear(const bool bReleaseTrain)
{
	UWorld* const World = GetWorld();
	if (World != nullptr)
	{
		World->GetTimerManager().ClearTimer(M_ArrivalPollTimer);
	}
	if (M_ArrivalStage != EArrivalStage::NotStarted)
	{
		M_ArrivalStage = EArrivalStage::Over;
	}
	UMissionCinematicTakeOverSession* const Session = M_ArrivalSession;
	M_ArrivalSession = nullptr;
	if (IsValid(Session))
	{
		Session->OnCompletedWithResult.RemoveAll(this);
		if (not Session->GetHasCompleted())
		{
			Session->RequestCancel();
		}
	}
	if (IsValid(M_ArrivalCamera))
	{
		ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
		if (IsValid(PlayerController) && PlayerController->GetViewTarget() == M_ArrivalCamera)
		{
			PlayerController->SetViewTargetWithBlend(PlayerController->GetPawn(), 0.f);
		}
		M_ArrivalCamera->SetLifeSpan(SovietCounterattackConstants::ArrivalActorLifeSpan);
	}
	M_ArrivalCamera = nullptr;
	if (IsValid(M_ArrivalSequenceActor))
	{
		// The session may end inside this actor's player broadcast: let it go a moment later.
		M_ArrivalSequenceActor->SetLifeSpan(SovietCounterattackConstants::ArrivalActorLifeSpan);
	}
	M_ArrivalSequenceActor = nullptr;
	M_ArrivalAircraft.Reset();
	M_ArrivalDeliveredUnit.Reset();
	if (bM_ArrivalChangedTimeDilation && World != nullptr)
	{
		UGameplayStatics::SetGlobalTimeDilation(World, M_ArrivalPreviousTimeDilation);
	}
	bM_ArrivalChangedTimeDilation = false;
	if (bM_ArrivalHidTimer && M_TimerWidget.IsValid())
	{
		M_TimerWidget->SetVisibility(M_ArrivalTimerVisibility);
	}
	bM_ArrivalHidTimer = false;
	if (bReleaseTrain && bM_HoldTrainForCinematic)
	{
		bM_HoldTrainForCinematic = false;
		Train_StartNextIfIdle();
	}
	else if (not bReleaseTrain)
	{
		bM_HoldTrainForCinematic = false;
	}
	// bReleaseTrain = a real end (finished, skipped, timed out, failed to start); false = the mission is cleaned up.
	if (bReleaseTrain)
	{
		Arrival_OnOver();
	}
}

void USovietCounterattackMission::Arrival_OnOver()
{
	if (bM_ArrivalOverHandled || M_Phase == EPhase::Done)
	{
		return;
	}
	bM_ArrivalOverHandled = true;
	const bool bWasShown = M_ArrivalResult != 0;
	const bool bWasSkipped = M_ArrivalResult == static_cast<int32>(EMissionCinematicTakeOverResult::Skipped);
	BP_OnArrivalCinematicOver(bWasShown, bWasSkipped);
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings) || not Settings->BaseReinforcements.bEnabled)
	{
		return;
	}
	const float Delay = Settings->BaseReinforcements.DelayAfterCinematicSeconds;
	if (Delay <= 0.f)
	{
		DropBaseReinforcements();
		return;
	}
	World->GetTimerManager().SetTimer(M_BaseReinforcementsTimer, this,
	                                  &USovietCounterattackMission::DropBaseReinforcements, Delay, false);
}

#include "SovietCounterattackMission_Reinforcements.inl"
