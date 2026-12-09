// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SoakBotSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDevice.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/BuildingExpansion/WidgetBxpOptionState/BxpOptionData.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TutorialOvertakeWidget/W_TutorialOvertake.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/MissionDebrief/W_MissionEnd.h"
#include "RTS_Survival/Missions/Tests/MissionMapTestLibrary.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTSMapTests/MemorySoak/MemoryLogSubsystem.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSoak, Log, All);

namespace SoakBotPrivate
{
	const TCHAR* const SoakSwitch = TEXT("RTSSoak");
	constexpr uint8 HumanPlayer = 1;
	constexpr float DecisionIntervalSeconds = 2.f;
	constexpr float SummaryIntervalRealSeconds = 300.f;
	constexpr float StartDelayGameSeconds = 15.f;
	// The mission end screen stays this long before the map is reloaded, as a player reading the debrief would.
	constexpr float MissionEndReadRealSeconds = 10.f;
	constexpr float DeployRingMinCm = 1800.f;
	constexpr float DeployRingMaxCm = 5500.f;
	constexpr int32 DeploySpotsPerTruck = 4;
	constexpr float TruckRetrySeconds = 20.f;
	constexpr float TruckDriveTimeoutSeconds = 90.f;
	// A conversion montage that never finishes (offscreen run) is fast-forwarded after this long.
	constexpr float StalledConversionSeconds = 25.f;
	constexpr float BxpIntervalSeconds = 25.f;
	constexpr float BxpLoadTimeoutSeconds = 30.f;
	constexpr int32 BxpSpotsToTry = 6;
	constexpr float BxpFreeRingFractionMin = 0.35f;
	constexpr float BxpFreeRingFractionMax = 0.75f;
	constexpr float BlockedOptionSeconds = 90.f;
	constexpr float TraceHalfHeightCm = 100000.f;
	const TArray<ERTSResourceType> ResourcesToTopUp = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal, ERTSResourceType::Resource_VehicleParts,
		ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo, ERTSResourceType::Resource_Intel,
		ERTSResourceType::Blueprint_Weapon, ERTSResourceType::Blueprint_Vehicle, ERTSResourceType::Blueprint_Energy,
		ERTSResourceType::Blueprint_Construction,
	};
	const TArray<ERTSResourceType> HarvestTypes = {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal};
	// The resources whose income the summary counts (what harvesters bring in).
	const TArray<ERTSResourceType> IncomeResources = {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal};
	const FName NormalDifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	const FName TutorialContinueFunctionName(TEXT("OnClickedContinue"));

	/** Settings from the command line; read once per process. */
	struct FSoakSettings
	{
		float RunMinutes = 180.f;
		float ReloadMinutes = 0.f;
		int32 Seed = 1337;
		int32 MaxArmy = 40;
		int32 WaveSize = 10;
		float WaveIntervalSeconds = 150.f;
		int32 TargetHarvesters = 5;
		int32 MaxBuildings = 14;
		int32 MaxPerBuildingType = 2;
		// Below this amount of a resource for ResourceStallSeconds, the bot tops resources up (fields deplete).
		int32 ResourceFloor = 400;
		float ResourceStallSeconds = 180.f;
		int32 TopUpAmount = 6000;
		// Global time dilation once the game started: compressed runs get more spawns, deaths and reloads per hour.
		float Speed = 1.f;
		// Difficulty button the bot clicks in the picker: NewToRTS, Normal, Hard, Brutal or Ironman.
		FString Difficulty = TEXT("Normal");
		// Army units the bot trains: mixed, infantry, armor or air (economy units are always trained).
		FString TrainProfile = TEXT("mixed");
		// Empty, or Personality:BuildFocus[:strike] to add a base-building skirmish AI as player 3.
		FString Skirmish;
	};

	/** What the bot did over the whole process, across map reloads. */
	struct FSoakTotals
	{
		double RunStartRealSeconds = -1.0;
		double LastActivityRealSeconds = 0.0;
		int32 TrainClicks = 0;
		int32 TruckTrainClicks = 0;
		int32 HarvesterTrainClicks = 0;
		int32 TruckDeployOrders = 0;
		int32 DeployRejected = 0;
		int32 ConversionsFastForwarded = 0;
		int32 BxpsStarted = 0;
		int32 BxpsPlaced = 0;
		int32 BxpsCancelled = 0;
		int32 HarvestersStarted = 0;
		int32 AttackWaves = 0;
		int32 UnitsLost = 0;
		int32 TopUps = 0;
		int32 Reloads = 0;
		int32 MissionEnds = 0;
		int64 Income = 0;
		int32 SkirmishSpawns = 0;
		bool bHasFinished = false;
	};

	FSoakSettings GSettings;
	FSoakTotals GTotals;
	bool bGHasReadSettings = false;
	// Last seen amounts of the income resources, to add up what came in between decisions.
	TMap<ERTSResourceType, int32> GLastIncomeAmounts;

	void MarkActivity()
	{
		GTotals.LastActivityRealSeconds = FPlatformTime::Seconds();
	}

	bool GetIsAlive(const AActor* Actor)
	{
		return IsValid(Actor) && not Actor->IsActorBeingDestroyed();
	}

	ENomadicSubtype GetNomadicSubtype(const AActor& Actor)
	{
		const URTSComponent* RTSComponent = Actor.FindComponentByClass<URTSComponent>();
		return IsValid(RTSComponent) ? RTSComponent->GetSubtypeAsNomadicSubtype() : ENomadicSubtype::Nomadic_None;
	}

	bool GetIsHarvesterOption(const FTrainingOption& Option)
	{
		return Option.UnitType == EAllUnitType::UNType_Harvester || Option.GetTrainingName().Contains(TEXT("Harvester"));
	}

	/** @return Whether the training profile (-RTSSoakTrain) lets the bot train this army option. */
	bool GetIsInTrainingProfile(const FTrainingOption& Option)
	{
		const FString& Profile = GSettings.TrainProfile;
		if (Profile == TEXT("infantry"))
		{
			return Option.UnitType == EAllUnitType::UNType_Squad;
		}
		if (Profile == TEXT("armor"))
		{
			return Option.UnitType == EAllUnitType::UNType_Tank;
		}
		if (Profile == TEXT("air"))
		{
			return Option.UnitType == EAllUnitType::UNType_Aircraft;
		}
		return true;
	}

	/**
	 * The buildings a training profile cannot do without, in build order: the air profile needs the communication
	 * center (the airbase's requirement) and the airbase, which random truck picks rarely reach before a reload.
	 */
	TArray<ENomadicSubtype> GetProfileKeyBuildings()
	{
		if (GSettings.TrainProfile == TEXT("air"))
		{
			return {ENomadicSubtype::Nomadic_GerCommunicationCenter, ENomadicSubtype::Nomadic_GerAirbase};
		}
		return {};
	}

	/** The skirmish AI the bot adds as an extra enemy (-RTSSoakSkirmish=Personality:BuildFocus[:strike]). */
	struct FSoakSkirmishSetup
	{
		ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;
		ESkirmishBuildFocus BuildFocus = ESkirmishBuildFocus::Normal;
		bool bIsStrikeDivision = false;
	};

	bool TryParseSkirmishSetup(const FString& Text, FSoakSkirmishSetup& OutSetup)
	{
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(":"));
		if (Parts.Num() < 2)
		{
			return false;
		}
		const int64 Personality = StaticEnum<ESkirmishPersonality>()->GetValueByNameString(Parts[0]);
		const int64 BuildFocus = StaticEnum<ESkirmishBuildFocus>()->GetValueByNameString(Parts[1]);
		if (Personality == INDEX_NONE || BuildFocus == INDEX_NONE)
		{
			return false;
		}
		OutSetup.Personality = static_cast<ESkirmishPersonality>(Personality);
		OutSetup.BuildFocus = static_cast<ESkirmishBuildFocus>(BuildFocus);
		OutSetup.bIsStrikeDivision = Parts.Num() > 2 && Parts[2] == TEXT("strike");
		return true;
	}

	bool GetIsBuildingInProgress(const ENomadStatus Status)
	{
		return Status == ENomadStatus::CreatingBuildingRotating || Status == ENomadStatus::CreatingBuildingTruckAnim
			|| Status == ENomadStatus::CreatingBuildingMeshAnim;
	}

	TScriptInterface<IBuildingExpansionOwner> MakeOwnerInterface(ANomadicVehicle& Nomadic)
	{
		TScriptInterface<IBuildingExpansionOwner> Owner;
		Owner.SetObject(&Nomadic);
		Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(&Nomadic));
		return Owner;
	}

	bool GetIsSkippedBxpType(const EBuildingExpansionType Type)
	{
		// Trenches and wire are dragged out from the trainer menu, not built as an owner's expansion; trench
		// positions are set onto a trench piece.
		return Type == EBuildingExpansionType::BXT_Invalid || Type == EBuildingExpansionType::BTX_GerFieldTrench
			|| Type == EBuildingExpansionType::BTX_GerBarbedWireLine || Type == EBuildingExpansionType::BTX_GerHedgehogLine
			|| Global_GetIsTrenchModificationBxpType(Type);
	}

	int32 FindFreeBxpSlot(const ANomadicVehicle& Owner)
	{
		return Owner.GetBuildingExpansions().IndexOfByPredicate([](const FBuildingExpansionItem& Item)
		{
			return Item.Expansion == nullptr && Item.ExpansionStatus == EBuildingExpansionStatus::BXS_UnlockedButNotBuild;
		});
	}

	void ReadSettingsOnce()
	{
		if (bGHasReadSettings)
		{
			return;
		}
		bGHasReadSettings = true;
		const TCHAR* CommandLine = FCommandLine::Get();
		FParse::Value(CommandLine, TEXT("RTSSoakMinutes="), GSettings.RunMinutes);
		FParse::Value(CommandLine, TEXT("RTSSoakReloadMinutes="), GSettings.ReloadMinutes);
		FParse::Value(CommandLine, TEXT("RTSSoakSeed="), GSettings.Seed);
		FParse::Value(CommandLine, TEXT("RTSSoakMaxArmy="), GSettings.MaxArmy);
		FParse::Value(CommandLine, TEXT("RTSSoakWaveSize="), GSettings.WaveSize);
		FParse::Value(CommandLine, TEXT("RTSSoakWaveSeconds="), GSettings.WaveIntervalSeconds);
		FParse::Value(CommandLine, TEXT("RTSSoakHarvesters="), GSettings.TargetHarvesters);
		FParse::Value(CommandLine, TEXT("RTSSoakMaxBuildings="), GSettings.MaxBuildings);
		FParse::Value(CommandLine, TEXT("RTSSoakMaxPerBuilding="), GSettings.MaxPerBuildingType);
		FParse::Value(CommandLine, TEXT("RTSSoakResourceFloor="), GSettings.ResourceFloor);
		FParse::Value(CommandLine, TEXT("RTSSoakResourceStallSeconds="), GSettings.ResourceStallSeconds);
		FParse::Value(CommandLine, TEXT("RTSSoakTopUp="), GSettings.TopUpAmount);
		FParse::Value(CommandLine, TEXT("RTSSoakSpeed="), GSettings.Speed);
		FParse::Value(CommandLine, TEXT("RTSSoakDifficulty="), GSettings.Difficulty);
		FParse::Value(CommandLine, TEXT("RTSSoakTrain="), GSettings.TrainProfile);
		FParse::Value(CommandLine, TEXT("RTSSoakSkirmish="), GSettings.Skirmish);
		GSettings.Speed = FMath::Clamp(GSettings.Speed, 0.25f, 16.f);
		GTotals.RunStartRealSeconds = FPlatformTime::Seconds();
		GTotals.LastActivityRealSeconds = GTotals.RunStartRealSeconds;
		UE_LOG(LogRTSSoak, Display,
		       TEXT("RTS_SOAK BEGIN minutes=%.0f reload_minutes=%.0f seed=%d max_army=%d wave=%d every %.0fs harvesters=%d max_buildings=%d resource_floor=%d speed=%.2f difficulty=%s train=%s skirmish=%s"),
		       GSettings.RunMinutes, GSettings.ReloadMinutes, GSettings.Seed, GSettings.MaxArmy, GSettings.WaveSize,
		       GSettings.WaveIntervalSeconds, GSettings.TargetHarvesters, GSettings.MaxBuildings,
		       GSettings.ResourceFloor, GSettings.Speed, *GSettings.Difficulty, *GSettings.TrainProfile,
		       GSettings.Skirmish.IsEmpty() ? TEXT("none") : *GSettings.Skirmish);
	}

	double GetRealSecondsRun()
	{
		return FPlatformTime::Seconds() - GTotals.RunStartRealSeconds;
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Flow
// ------------------------------------------------------------------------------------------------------------------

bool USoakBotSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), SoakBotPrivate::SoakSwitch);
}

void USoakBotSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	SoakBotPrivate::ReadSettingsOnce();
	ReadCommandLine();
	M_WorldStartRealSeconds = FPlatformTime::Seconds();
	SoakBotPrivate::GLastIncomeAmounts.Reset();
	// The first wave waits one interval: the opening (arrival, camera tour) plays out as it would for a player.
	M_Army.NextAttackGameSeconds = SoakBotPrivate::GSettings.WaveIntervalSeconds;
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK world_begin map=%s reloads=%d real=%.0fs"), *InWorld.GetMapName(),
	       SoakBotPrivate::GTotals.Reloads, SoakBotPrivate::GetRealSecondsRun());
}

void USoakBotSubsystem::ReadCommandLine()
{
	// Each world gets its own stream from the seed and the reload count, so a reload does not replay the last map.
	M_Random.Initialize(SoakBotPrivate::GSettings.Seed + SoakBotPrivate::GTotals.Reloads);
}

TStatId USoakBotSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USoakBotSubsystem, STATGROUP_Tickables);
}

double USoakBotSubsystem::GetGameSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}

ACPPController* USoakBotSubsystem::GetController() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? Cast<ACPPController>(World->GetFirstPlayerController()) : nullptr;
}

void USoakBotSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (SoakBotPrivate::GTotals.bHasFinished || bM_IsReloading || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (TickRunEnd() || TickMissionEndOrReload())
	{
		return;
	}
	if (not bM_HasStartedGame)
	{
		bM_HasStartedGame = TickStartGame();
		return;
	}
	DismissDifficultyPicker();
	ContinueTutorialOvertakes();
	KeepGameUnpaused();
	ApplyGameSpeed();
	TickSampleAfterLoad();
	if (FPlatformTime::Seconds() - SoakBotPrivate::GTotals.RunStartRealSeconds >= M_NextSummaryRealSeconds)
	{
		M_NextSummaryRealSeconds = SoakBotPrivate::GetRealSecondsRun() + SoakBotPrivate::SummaryIntervalRealSeconds;
		LogSummary(TEXT("summary"));
	}
	if (GetGameSeconds() < SoakBotPrivate::StartDelayGameSeconds || GetGameSeconds() < M_NextDecisionGameSeconds)
	{
		return;
	}
	M_NextDecisionGameSeconds = GetGameSeconds() + SoakBotPrivate::DecisionIntervalSeconds;
	Decide();
}

void USoakBotSubsystem::TickSampleAfterLoad()
{
	// Once the map has settled after a reload, a full GC shows whether the previous world was released. The sample
	// is taken at the same game time after every load, so the reload-to-reload rows compare like with like at any
	// soak speed.
	constexpr double SettleGameSeconds = 90.0;
	if (bM_HasSampledAfterLoad || SoakBotPrivate::GTotals.Reloads == 0 || GetGameSeconds() < SettleGameSeconds)
	{
		return;
	}
	bM_HasSampledAfterLoad = true;
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	UMemoryLogSubsystem* MemoryLog = IsValid(GameInstance) ? GameInstance->GetSubsystem<UMemoryLogSubsystem>() : nullptr;
	if (IsValid(MemoryLog))
	{
		MemoryLog->ForceFullGCSample(TEXT("after_reload"));
	}
}

bool USoakBotSubsystem::TickStartGame()
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller) || not IsValid(Controller->GetMainMenuUI()))
	{
		return false;
	}
	// The map boots paused behind the start widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK game_started"));
	return true;
}

void USoakBotSubsystem::DismissDifficultyPicker() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		// -RTSSoakDifficulty picks the button; an unknown name falls back to Normal.
		const FName ChosenButtonName(*(TEXT("M_") + SoakBotPrivate::GSettings.Difficulty + TEXT("DifficultyButton")));
		UButton* DifficultyButton = Cast<UButton>(Picker->WidgetTree->FindWidget(ChosenButtonName));
		if (not IsValid(DifficultyButton))
		{
			DifficultyButton = Cast<UButton>(Picker->WidgetTree->FindWidget(SoakBotPrivate::NormalDifficultyButtonName));
		}
		if (IsValid(DifficultyButton))
		{
			DifficultyButton->OnClicked.Broadcast();
		}
	}
}

void USoakBotSubsystem::ContinueTutorialOvertakes() const
{
	TArray<UUserWidget*> Overtakes;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Overtakes, UW_TutorialOvertake::StaticClass(), false);
	for (UUserWidget* const Overtake : Overtakes)
	{
		if (not IsValid(Overtake) || not Overtake->IsInViewport())
		{
			continue;
		}
		// The Continue button's handler, called through reflection as the button does from Blueprint.
		UFunction* const ContinueFunction = Overtake->FindFunction(SoakBotPrivate::TutorialContinueFunctionName);
		if (ContinueFunction != nullptr)
		{
			Overtake->ProcessEvent(ContinueFunction, nullptr);
		}
	}
}

void USoakBotSubsystem::ApplyGameSpeed() const
{
	const float Speed = SoakBotPrivate::GSettings.Speed;
	const AWorldSettings* WorldSettings = GetWorld()->GetWorldSettings();
	// Re-applied every tick: pause menus, cinematics or abilities may reset the dilation.
	if (FMath::IsNearlyEqual(Speed, 1.f) || not IsValid(WorldSettings)
		|| FMath::IsNearlyEqual(WorldSettings->TimeDilation, Speed))
	{
		return;
	}
	UGameplayStatics::SetGlobalTimeDilation(this, Speed);
}

void USoakBotSubsystem::KeepGameUnpaused() const
{
	ACPPController* Controller = GetController();
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

bool USoakBotSubsystem::TickMissionEndOrReload()
{
	using namespace SoakBotPrivate;
	const double RealNow = FPlatformTime::Seconds();
	if (GSettings.ReloadMinutes > 0.f && RealNow - M_WorldStartRealSeconds >= GSettings.ReloadMinutes * 60.f)
	{
		ReloadMap(TEXT("interval"));
		return true;
	}
	TArray<UUserWidget*> MissionEndWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), MissionEndWidgets, UW_MissionEnd::StaticClass(), false);
	const UW_MissionEnd* ShownMissionEnd = nullptr;
	for (const UUserWidget* Widget : MissionEndWidgets)
	{
		const UW_MissionEnd* MissionEnd = Cast<UW_MissionEnd>(Widget);
		if (IsValid(MissionEnd) && MissionEnd->IsInViewport())
		{
			ShownMissionEnd = MissionEnd;
		}
	}
	if (ShownMissionEnd == nullptr)
	{
		return false;
	}
	if (M_MissionEndSeenRealSeconds < 0.0)
	{
		M_MissionEndSeenRealSeconds = RealNow;
		GTotals.MissionEnds++;
		const bool bIsVictory = ShownMissionEnd->GetOutcome() == EMissionDebriefOutcome::Victory;
		UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK mission_ended outcome=%s game=%.0fs"),
		       bIsVictory ? TEXT("victory") : TEXT("defeat"), GetGameSeconds());
	}
	if (RealNow - M_MissionEndSeenRealSeconds >= MissionEndReadRealSeconds)
	{
		ReloadMap(TEXT("mission_end"));
	}
	return true;
}

void USoakBotSubsystem::ReloadMap(const FString& Reason)
{
	using namespace SoakBotPrivate;
	bM_IsReloading = true;
	GTotals.Reloads++;
	MarkActivity();
	LogSummary(TEXT("reload ") + Reason);
	if (ACPPController* Controller = GetController())
	{
		// The end screen pauses the game; a paused world must not carry over into the level change.
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK reloading %s (%s), reload %d"), *LevelName, *Reason, GTotals.Reloads);
	// The same call as the escape menu's Restart Level.
	UGameplayStatics::OpenLevel(this, FName(*LevelName));
}

bool USoakBotSubsystem::TickRunEnd()
{
	using namespace SoakBotPrivate;
	if (GetRealSecondsRun() < GSettings.RunMinutes * 60.f)
	{
		return false;
	}
	GTotals.bHasFinished = true;
	LogSummary(TEXT("final"));
	TArray<FString> Missing;
	if (GTotals.TrainClicks == 0) { Missing.Add(TEXT("training")); }
	if (GTotals.HarvesterTrainClicks + GTotals.HarvestersStarted == 0) { Missing.Add(TEXT("harvesters")); }
	if (GTotals.TruckDeployOrders == 0) { Missing.Add(TEXT("truck_deploys")); }
	if (GTotals.BxpsPlaced == 0) { Missing.Add(TEXT("bxps")); }
	if (GTotals.AttackWaves == 0) { Missing.Add(TEXT("attacks")); }
	constexpr double MaxIdleRealSeconds = 900.0;
	const double IdleSeconds = FPlatformTime::Seconds() - GTotals.LastActivityRealSeconds;
	if (IdleSeconds > MaxIdleRealSeconds) { Missing.Add(FString::Printf(TEXT("idle_for_%.0fs"), IdleSeconds)); }
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK RESULT %s minutes=%.1f missing=[%s]"),
	       Missing.IsEmpty() ? TEXT("PASS") : TEXT("FAIL"), GetRealSecondsRun() / 60.0,
	       *FString::Join(Missing, TEXT(",")));
	FPlatformMisc::RequestExit(false, TEXT("RTSSoak"));
	return true;
}

void USoakBotSubsystem::LogSummary(const FString& Tag) const
{
	using namespace SoakBotPrivate;
	UE_LOG(LogRTSSoak, Display,
	       TEXT("RTS_SOAK %s real=%.0fs map_game=%.0fs army=%d harvesters=%d buildings=%d train_clicks=%d (trucks %d, harvesters %d) deploy_orders=%d deploy_rejected=%d fast_forwarded=%d bxps=%d/%d cancelled=%d harvest_starts=%d income=%lld waves=%d lost=%d top_ups=%d mission_ends=%d reloads=%d skirmish_spawns=%d"),
	       *Tag, GetRealSecondsRun(), GetGameSeconds(), GetArmyUnits().Num(), GetHarvesters().Num(),
	       GetPlayerNomadics().Num(), GTotals.TrainClicks, GTotals.TruckTrainClicks, GTotals.HarvesterTrainClicks,
	       GTotals.TruckDeployOrders, GTotals.DeployRejected, GTotals.ConversionsFastForwarded, GTotals.BxpsPlaced,
	       GTotals.BxpsStarted, GTotals.BxpsCancelled, GTotals.HarvestersStarted, GTotals.Income, GTotals.AttackWaves,
	       GTotals.UnitsLost, GTotals.TopUps, GTotals.MissionEnds, GTotals.Reloads, GTotals.SkirmishSpawns);
}

void USoakBotSubsystem::Decide()
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller) || not IsValid(FRTS_Statics::GetGameUnitManager(this)))
	{
		return;
	}
	TrySpawnSkirmishOpponent();
	TickResourceFloor();
	TrackArmyLosses();
	StartHarvestersWithoutOrders();
	FastForwardStalledDeploys();
	// A placement holds the controller's building mode; a training click selects another building and would end it,
	// so the player finishes the placement first.
	if (M_PlacementStep == ESoakPlacementStep::Idle)
	{
		TrainAtIdleTrainers();
	}
	// Nomadic and BXP placement share the controller's single preview: one at a time.
	if (M_PlacementStep == ESoakPlacementStep::Idle)
	{
		DeployIdleTrucks();
	}
	if (M_PlacementStep == ESoakPlacementStep::Idle && GetGameSeconds() >= M_NextBxpGameSeconds)
	{
		TryStartBxp();
	}
	else if (M_PlacementStep != ESoakPlacementStep::Idle)
	{
		TickBxpPlacement();
	}
	TickAttackWave();
}

// ------------------------------------------------------------------------------------------------------------------
// Queries
// ------------------------------------------------------------------------------------------------------------------

TArray<ANomadicVehicle*> USoakBotSubsystem::GetPlayerNomadics() const
{
	TArray<ANomadicVehicle*> Nomadics;
	const UGameUnitManager* Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return Nomadics;
	}
	for (ATankMaster* Tank : Manager->GetTanksOfPlayerView(SoakBotPrivate::HumanPlayer))
	{
		ANomadicVehicle* Nomadic = Cast<ANomadicVehicle>(Tank);
		if (SoakBotPrivate::GetIsAlive(Nomadic))
		{
			Nomadics.Add(Nomadic);
		}
	}
	return Nomadics;
}

TArray<ATankMaster*> USoakBotSubsystem::GetHarvesters() const
{
	TArray<ATankMaster*> Harvesters;
	const UGameUnitManager* Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return Harvesters;
	}
	for (ATankMaster* Tank : Manager->GetTanksOfPlayerView(SoakBotPrivate::HumanPlayer))
	{
		if (SoakBotPrivate::GetIsAlive(Tank) && not Tank->IsA<ANomadicVehicle>() && Tank->GetHasHarvesterComponent())
		{
			Harvesters.Add(Tank);
		}
	}
	return Harvesters;
}

TArray<AActor*> USoakBotSubsystem::GetArmyUnits() const
{
	using namespace SoakBotPrivate;
	TArray<AActor*> Army;
	UGameUnitManager* Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return Army;
	}
	for (ATankMaster* Tank : Manager->GetTanksOfPlayerView(HumanPlayer))
	{
		if (GetIsAlive(Tank) && not Tank->IsA<ANomadicVehicle>() && not Tank->GetHasHarvesterComponent())
		{
			Army.Add(Tank);
		}
	}
	for (AAircraftMaster* Aircraft : Manager->ShippingTest_GetAircraftOfPlayer(HumanPlayer))
	{
		if (GetIsAlive(Aircraft))
		{
			Army.Add(Aircraft);
		}
	}
	for (ASquadUnit* Soldier : Manager->GetSquadUnitsOfPlayerView(HumanPlayer))
	{
		if (not GetIsAlive(Soldier))
		{
			continue;
		}
		ASquadController* Squad = Soldier->GetSquadControllerChecked();
		if (GetIsAlive(Squad))
		{
			Army.AddUnique(Squad);
		}
	}
	return Army;
}

int32 USoakBotSubsystem::CountNomadicsOfSubtype(const ENomadicSubtype Subtype) const
{
	int32 Count = 0;
	for (const ANomadicVehicle* Nomadic : GetPlayerNomadics())
	{
		Count += SoakBotPrivate::GetNomadicSubtype(*Nomadic) == Subtype ? 1 : 0;
	}
	return Count;
}

bool USoakBotSubsystem::GetGroundLocation(const FVector2D& Point, FVector& OutGround) const
{
	UWorld* World = GetWorld();
	const ANomadicVehicle* HQ = IsValid(GetController()) ? GetController()->GetPlayerHq() : nullptr;
	const float ReferenceZ = IsValid(HQ) ? HQ->GetActorLocation().Z : 0.f;
	FHitResult Hit;
	const FVector Start(Point, ReferenceZ + SoakBotPrivate::TraceHalfHeightCm);
	const FVector End(Point, ReferenceZ - SoakBotPrivate::TraceHalfHeightCm);
	if (not IsValid(World) || not World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility))
	{
		return false;
	}
	OutGround = Hit.Location;
	return true;
}

// ------------------------------------------------------------------------------------------------------------------
// Skirmish opponent
// ------------------------------------------------------------------------------------------------------------------

void USoakBotSubsystem::TrySpawnSkirmishOpponent()
{
	using namespace SoakBotPrivate;
	if (bM_HasTriedSkirmish || GSettings.Skirmish.IsEmpty())
	{
		return;
	}
	bM_HasTriedSkirmish = true;
	FSoakSkirmishSetup Setup;
	FVector Anchor;
	if (not TryParseSkirmishSetup(GSettings.Skirmish, Setup) || not TryFindSkirmishAnchor(Anchor))
	{
		UE_LOG(LogRTSSoak, Warning, TEXT("RTS_SOAK skirmish_failed setup=%s (bad setup or no free ground)"),
		       *GSettings.Skirmish);
		return;
	}
	SpawnSkirmishResources(Anchor);
	// Player 3: the map keeps its own enemy (player 2); the skirmish AI builds a base and attacks next to it.
	constexpr int32 SkirmishPlayer = 3;
	const FTransform Transform(FRotator::ZeroRotator, Anchor);
	ASkirmishEnemyController* Controller = GetWorld()->SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		return;
	}
	Controller->ConfigureSkirmishPlayer(SkirmishPlayer, Setup.bIsStrikeDivision, Setup.Personality, Setup.BuildFocus);
	Controller->FinishSpawning(Transform);
	GTotals.SkirmishSpawns++;
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK skirmish_spawned player=%d setup=%s at %s"), SkirmishPlayer,
	       *GSettings.Skirmish, *Anchor.ToCompactString());
}

bool USoakBotSubsystem::TryFindSkirmishAnchor(FVector& OutAnchor)
{
	const ANomadicVehicle* HQ = IsValid(GetController()) ? GetController()->GetPlayerHq() : nullptr;
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(HQ) || not IsValid(NavigationSystem))
	{
		return false;
	}
	// Far enough that the base is not built on top of the player's, close enough that the two meet.
	constexpr float MinDistanceCm = 14000.f;
	constexpr float MaxDistanceCm = 24000.f;
	constexpr int32 Attempts = 40;
	const FVector NavExtent(300.f, 300.f, 800.f);
	const FVector HqLocation = HQ->GetActorLocation();
	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		const float Angle = M_Random.FRandRange(0.f, 2.f * PI);
		const float Distance = M_Random.FRandRange(MinDistanceCm, MaxDistanceCm);
		const FVector2D Point(HqLocation.X + Distance * FMath::Cos(Angle), HqLocation.Y + Distance * FMath::Sin(Angle));
		FVector Ground;
		FNavLocation NavLocation;
		if (GetGroundLocation(Point, Ground) && NavigationSystem->ProjectPointToNavigation(Ground, NavLocation, NavExtent))
		{
			OutAnchor = NavLocation.Location;
			return true;
		}
	}
	return false;
}

void USoakBotSubsystem::SpawnSkirmishResources(const FVector& Anchor) const
{
	// The skirmish economy needs fields near its base, as in the skirmish duel test.
	const TCHAR* const ResourcePaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	const FVector Offsets[] = {FVector(-800.f, -3200.f, 0.f), FVector(800.f, -3200.f, 0.f)};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ResourcePaths); ++Index)
	{
		UClass* ResourceClass = LoadClass<AActor>(nullptr, ResourcePaths[Index]);
		FVector Ground;
		const FVector Site = Anchor + Offsets[Index];
		if (IsValid(ResourceClass) && GetGroundLocation(FVector2D(Site), Ground))
		{
			GetWorld()->SpawnActor<AActor>(ResourceClass, Ground, FRotator::ZeroRotator);
		}
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Economy
// ------------------------------------------------------------------------------------------------------------------

void USoakBotSubsystem::TickResourceFloor()
{
	using namespace SoakBotPrivate;
	UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(ResourceManager))
	{
		return;
	}
	for (const ERTSResourceType Resource : IncomeResources)
	{
		const int32 Amount = ResourceManager->GetResourceAmount(Resource);
		const int32* LastAmount = GLastIncomeAmounts.Find(Resource);
		if (LastAmount != nullptr && Amount > *LastAmount)
		{
			GTotals.Income += Amount - *LastAmount;
		}
		GLastIncomeAmounts.Add(Resource, Amount);
	}
	if (GSettings.ResourceFloor <= 0)
	{
		return;
	}
	bool bIsAnyLow = false;
	for (const ERTSResourceType Resource : IncomeResources)
	{
		bIsAnyLow |= ResourceManager->GetResourceAmount(Resource) < GSettings.ResourceFloor;
	}
	if (not bIsAnyLow)
	{
		M_LowResourcesSinceGameSeconds = -1.0;
		return;
	}
	if (M_LowResourcesSinceGameSeconds < 0.0)
	{
		M_LowResourcesSinceGameSeconds = GetGameSeconds();
		return;
	}
	if (GetGameSeconds() - M_LowResourcesSinceGameSeconds < GSettings.ResourceStallSeconds)
	{
		return;
	}
	M_LowResourcesSinceGameSeconds = -1.0;
	TopUpResources(*ResourceManager);
}

void USoakBotSubsystem::TopUpResources(UPlayerResourceManager& ResourceManager) const
{
	using namespace SoakBotPrivate;
	for (const ERTSResourceType Resource : ResourcesToTopUp)
	{
		ResourceManager.CheatAddStorage(Resource, GSettings.TopUpAmount);
	}
	for (const ERTSResourceType Resource : IncomeResources)
	{
		// The top-up is not income.
		GLastIncomeAmounts.Add(Resource, ResourceManager.GetResourceAmount(Resource));
	}
	GTotals.TopUps++;
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK top_up %d of each resource (top-up %d)"), GSettings.TopUpAmount,
	       GTotals.TopUps);
}

void USoakBotSubsystem::StartHarvestersWithoutOrders()
{
	using namespace SoakBotPrivate;
	for (ATankMaster* Tank : GetHarvesters())
	{
		UHarvester* Harvester = Tank->FindComponentByClass<UHarvester>();
		if (not IsValid(Harvester) || Harvester->GetIsHarvestingAutonomously())
		{
			continue;
		}
		TArray<ERTSResourceType> Harvestable;
		for (const ERTSResourceType Resource : HarvestTypes)
		{
			if (Harvester->GetCanHarvestResource(Resource))
			{
				Harvestable.Add(Resource);
			}
		}
		if (Harvestable.IsEmpty())
		{
			continue;
		}
		Harvester->StartAutonomousHarvest(Harvestable[M_Random.RandRange(0, Harvestable.Num() - 1)]);
		GTotals.HarvestersStarted++;
		MarkActivity();
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Base: trucks
// ------------------------------------------------------------------------------------------------------------------

void USoakBotSubsystem::DeployIdleTrucks()
{
	using namespace SoakBotPrivate;
	const ACPPController* Controller = GetController();
	for (ANomadicVehicle* Nomadic : GetPlayerNomadics())
	{
		if (not Nomadic->GetIsInTruckMode())
		{
			continue;
		}
		FSoakTruckState& TruckState = M_Trucks.FindOrAdd(Nomadic);
		const bool bIsDriving = TruckState.OrderedGameSeconds >= 0.0
			&& GetGameSeconds() - TruckState.OrderedGameSeconds < TruckDriveTimeoutSeconds;
		if (bIsDriving || GetGameSeconds() < TruckState.NextAttemptGameSeconds)
		{
			continue;
		}
		if (TryDeployTruck(*Nomadic))
		{
			TruckState.OrderedGameSeconds = GetGameSeconds();
			TruckState.FailedAttempts = 0;
			// One placement per decision: the next truck waits for the next one.
			return;
		}
		TruckState.OrderedGameSeconds = -1.0;
		TruckState.FailedAttempts++;
		TruckState.NextAttemptGameSeconds = GetGameSeconds() + TruckRetrySeconds;
	}
}

bool USoakBotSubsystem::TryDeployTruck(ANomadicVehicle& Truck)
{
	using namespace SoakBotPrivate;
	constexpr int32 Ordered = 1;
	constexpr int32 BuildRadiusFlag = 10;
	for (int32 Attempt = 0; Attempt < DeploySpotsPerTruck; ++Attempt)
	{
		FVector Spot;
		if (not TryGetDeploySpot(Spot))
		{
			continue;
		}
		const int32 Result = UMissionMapTestLibrary::MapTest_ConvertNomadicAt(&Truck, Spot) % BuildRadiusFlag;
		if (Result == Ordered)
		{
			GTotals.TruckDeployOrders++;
			MarkActivity();
			UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK deploy_ordered %s at %s"), *Truck.GetName(), *Spot.ToString());
			return true;
		}
		GTotals.DeployRejected++;
	}
	return false;
}

bool USoakBotSubsystem::TryGetDeploySpot(FVector& OutSpot)
{
	using namespace SoakBotPrivate;
	// Around a random deployed building, so the base grows outwards inside its build radius.
	TArray<ANomadicVehicle*> Buildings;
	for (ANomadicVehicle* Nomadic : GetPlayerNomadics())
	{
		if (Nomadic->GetNomadicStatus() == ENomadStatus::Building)
		{
			Buildings.Add(Nomadic);
		}
	}
	if (Buildings.IsEmpty())
	{
		return false;
	}
	const ANomadicVehicle* Anchor = Buildings[M_Random.RandRange(0, Buildings.Num() - 1)];
	const float Angle = M_Random.FRandRange(0.f, 2.f * PI);
	const float Distance = M_Random.FRandRange(DeployRingMinCm, DeployRingMaxCm);
	const FVector2D Point = FVector2D(Anchor->GetActorLocation()) + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle))
		* Distance;
	return GetGroundLocation(Point, OutSpot);
}

void USoakBotSubsystem::FastForwardStalledDeploys()
{
	using namespace SoakBotPrivate;
	for (ANomadicVehicle* Nomadic : GetPlayerNomadics())
	{
		FSoakTruckState* TruckState = M_Trucks.Find(Nomadic);
		if (TruckState == nullptr || TruckState->OrderedGameSeconds < 0.0)
		{
			continue;
		}
		const ENomadStatus Status = Nomadic->GetNomadicStatus();
		if (Status == ENomadStatus::Building)
		{
			TruckState->OrderedGameSeconds = -1.0;
			continue;
		}
		const bool bIsStalled = GetIsBuildingInProgress(Status)
			&& GetGameSeconds() - TruckState->OrderedGameSeconds > StalledConversionSeconds + TruckDriveTimeoutSeconds;
		if (bIsStalled && Nomadic->ShippingTest_ForceFinishConversionToBuilding())
		{
			GTotals.ConversionsFastForwarded++;
			TruckState->OrderedGameSeconds = -1.0;
		}
	}
	// Forget trucks that died or were deployed long ago.
	for (auto Iterator = M_Trucks.CreateIterator(); Iterator; ++Iterator)
	{
		if (not Iterator->Key.IsValid())
		{
			Iterator.RemoveCurrent();
		}
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Base: expansions
// ------------------------------------------------------------------------------------------------------------------

void USoakBotSubsystem::TryStartBxp()
{
	using namespace SoakBotPrivate;
	M_NextBxpGameSeconds = GetGameSeconds() + BxpIntervalSeconds;
	TArray<TPair<ANomadicVehicle*, EBuildingExpansionType>> Candidates;
	for (ANomadicVehicle* Nomadic : GetPlayerNomadics())
	{
		if (Nomadic->GetNomadicStatus() != ENomadStatus::Building || not Nomadic->IsBuildingAbleToExpand()
			|| FindFreeBxpSlot(*Nomadic) == INDEX_NONE)
		{
			continue;
		}
		for (const FBxpOptionData& Option : Nomadic->GetUnlockedBuildingExpansionTypes())
		{
			if (not GetIsSkippedBxpType(Option.ExpansionType))
			{
				Candidates.Add({Nomadic, Option.ExpansionType});
			}
		}
	}
	if (Candidates.IsEmpty())
	{
		return;
	}
	const TPair<ANomadicVehicle*, EBuildingExpansionType>& Pick = Candidates[M_Random.RandRange(0, Candidates.Num() - 1)];
	if (not UMissionMapTestLibrary::MapTest_StartBxpPlacement(Pick.Key, Pick.Value))
	{
		return;
	}
	GTotals.BxpsStarted++;
	MarkActivity();
	M_BxpPlacement.Owner = Pick.Key;
	M_BxpPlacement.ExpansionType = Pick.Value;
	M_BxpPlacement.StepStartGameSeconds = GetGameSeconds();
	M_BxpPlacement.SpotsTried = 0;
	M_PlacementStep = ESoakPlacementStep::WaitForBxpLoad;
}

void USoakBotSubsystem::TickBxpPlacement()
{
	using namespace SoakBotPrivate;
	if (not M_BxpPlacement.Owner.IsValid())
	{
		// The building died while its expansion was being placed (it happens in real games): cancel the open
		// placement like a player would, which exercises the controller's dead-owner path.
		UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK bxp_owner_lost type=%d step=%d"),
		       static_cast<int32>(M_BxpPlacement.ExpansionType), static_cast<int32>(M_PlacementStep));
		CancelBxpPlacement();
		return;
	}
	if (M_PlacementStep == ESoakPlacementStep::WaitForBxpLoad)
	{
		if (UMissionMapTestLibrary::MapTest_IsBxpWaitingForPlacement(this))
		{
			M_PlacementStep = ESoakPlacementStep::PlaceBxp;
			return;
		}
		// The load runs in real time, so the game-time timeout is scaled by the soak speed.
		if ((GetGameSeconds() - M_BxpPlacement.StepStartGameSeconds) / GSettings.Speed > BxpLoadTimeoutSeconds)
		{
			CancelBxpPlacement();
		}
		return;
	}
	FVector ClickLocation;
	if (TryGetBxpClickLocation(ClickLocation)
		&& UMissionMapTestLibrary::MapTest_PlaceLoadedBxp(this, ClickLocation))
	{
		GTotals.BxpsPlaced++;
		MarkActivity();
		UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK bxp_placed type=%d on %s"),
		       static_cast<int32>(M_BxpPlacement.ExpansionType), *M_BxpPlacement.Owner->GetName());
		M_PlacementStep = ESoakPlacementStep::Idle;
		return;
	}
	if (++M_BxpPlacement.SpotsTried >= BxpSpotsToTry)
	{
		const UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(this);
		UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK bxp_place_failed waiting=%d radixite=%d metal=%d parts=%d"),
		       UMissionMapTestLibrary::MapTest_IsBxpWaitingForPlacement(this) ? 1 : 0,
		       IsValid(ResourceManager) ? ResourceManager->GetResourceAmount(ERTSResourceType::Resource_Radixite) : -1,
		       IsValid(ResourceManager) ? ResourceManager->GetResourceAmount(ERTSResourceType::Resource_Metal) : -1,
		       IsValid(ResourceManager) ? ResourceManager->GetResourceAmount(ERTSResourceType::Resource_VehicleParts) : -1);
		CancelBxpPlacement();
	}
}

bool USoakBotSubsystem::TryGetBxpClickLocation(FVector& OutClickLocation) const
{
	using namespace SoakBotPrivate;
	ANomadicVehicle* Owner = M_BxpPlacement.Owner.Get();
	if (not IsValid(Owner))
	{
		return false;
	}
	const FBxpOptionData* Option = nullptr;
	const TArray<FBxpOptionData> Options = Owner->GetUnlockedBuildingExpansionTypes();
	Option = Options.FindByPredicate([this](const FBxpOptionData& Candidate)
	{
		return Candidate.ExpansionType == M_BxpPlacement.ExpansionType;
	});
	UStaticMeshComponent* AttachMesh = Owner->GetAttachToMeshComponent();
	const EBxpConstructionType ConstructionType = Option != nullptr
		                                              ? Option->BxpConstructionRules.ConstructionType
		                                              : EBxpConstructionType::Free;
	if (ConstructionType == EBxpConstructionType::AtBuildingOrigin && IsValid(AttachMesh))
	{
		OutClickLocation = AttachMesh->GetComponentLocation();
		return true;
	}
	if (ConstructionType == EBxpConstructionType::Socket && IsValid(AttachMesh))
	{
		const FName SocketName = Option->BxpConstructionRules.SocketName;
		if (not SocketName.IsNone() && AttachMesh->DoesSocketExist(SocketName))
		{
			OutClickLocation = AttachMesh->GetSocketLocation(SocketName);
			return true;
		}
		const TArray<UStaticMeshSocket*> FreeSockets = Owner->GetFreeSocketList(FindFreeBxpSlot(*Owner));
		if (FreeSockets.IsEmpty() || FreeSockets[0] == nullptr)
		{
			return false;
		}
		const int32 SocketIndex = M_BxpPlacement.SpotsTried % FreeSockets.Num();
		if (FreeSockets[SocketIndex] == nullptr)
		{
			return false;
		}
		OutClickLocation = AttachMesh->GetSocketLocation(FreeSockets[SocketIndex]->SocketName);
		return true;
	}
	// Free placement: a golden-angle spiral through the owner's expansion range, one spot per attempt.
	const float Angle = (M_BxpPlacement.SpotsTried * 137.5f) * PI / 180.f;
	const float Fraction = FMath::Lerp(BxpFreeRingFractionMin, BxpFreeRingFractionMax,
	                                   (M_BxpPlacement.SpotsTried % 3) / 2.f);
	const FVector2D Point = FVector2D(Owner->GetBxpOwnerLocation())
		+ FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Owner->GetBxpExpansionRange() * Fraction;
	return GetGroundLocation(Point, OutClickLocation);
}

void USoakBotSubsystem::CancelBxpPlacement()
{
	using namespace SoakBotPrivate;
	ACPPController* Controller = GetController();
	ANomadicVehicle* Owner = M_BxpPlacement.Owner.Get();
	if (IsValid(Controller))
	{
		// A destroyed owner still leaves the controller's placement open; cancel it like a player would.
		const TScriptInterface<IBuildingExpansionOwner> OwnerInterface = IsValid(Owner)
			                                                                 ? MakeOwnerInterface(*Owner)
			                                                                 : TScriptInterface<
				                                                                 IBuildingExpansionOwner>();
		Controller->OnClickedCancelBxpPlacement(OwnerInterface, false, M_BxpPlacement.ExpansionType);
	}
	GTotals.BxpsCancelled++;
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK bxp_cancelled type=%d step=%d"),
	       static_cast<int32>(M_BxpPlacement.ExpansionType), static_cast<int32>(M_PlacementStep));
	M_PlacementStep = ESoakPlacementStep::Idle;
}

// ------------------------------------------------------------------------------------------------------------------
// Training
// ------------------------------------------------------------------------------------------------------------------

void USoakBotSubsystem::TrainAtIdleTrainers()
{
	for (ANomadicVehicle* Nomadic : GetPlayerNomadics())
	{
		if (Nomadic->GetNomadicStatus() != ENomadStatus::Building)
		{
			continue;
		}
		UTrainerComponent* Trainer = Nomadic->GetTrainerComponent();
		if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain() || not Trainer->GetIsQueueEmpty())
		{
			continue;
		}
		TryTrainAt(*Nomadic, *Trainer);
	}
}

bool USoakBotSubsystem::GetWantsOption(const FTrainingOption& Option) const
{
	using namespace SoakBotPrivate;
	if (Option.IsNone() || Option.UnitType == EAllUnitType::UNType_BuildingExpansion)
	{
		return false;
	}
	if (const double* BlockedUntil = M_BlockedOptionsUntil.Find(Option))
	{
		if (GetGameSeconds() < *BlockedUntil)
		{
			return false;
		}
	}
	if (Option.UnitType == EAllUnitType::UNType_Nomadic)
	{
		const ENomadicSubtype Subtype = static_cast<ENomadicSubtype>(Option.SubtypeValue);
		const int32 PerTypeCap = Subtype == ENomadicSubtype::Nomadic_GerHq ? 1 : GSettings.MaxPerBuildingType;
		return GetPlayerNomadics().Num() < GSettings.MaxBuildings && CountNomadicsOfSubtype(Subtype) < PerTypeCap;
	}
	if (GetIsHarvesterOption(Option))
	{
		return GetHarvesters().Num() < GSettings.TargetHarvesters;
	}
	return GetIsInTrainingProfile(Option) && GetArmyUnits().Num() < GSettings.MaxArmy;
}

bool USoakBotSubsystem::TryTrainAt(ANomadicVehicle& Building, UTrainerComponent& Trainer)
{
	using namespace SoakBotPrivate;
	UTrainingMenuManager* MenuManager = FRTS_Statics::GetTrainingMenuManager(this);
	if (not IsValid(MenuManager))
	{
		return false;
	}
	TArray<FTrainingOption> Wanted;
	TArray<FTrainingOption> WantedEconomy;
	for (const FTrainingOption& Option : Trainer.GetTrainingOptions())
	{
		if (not GetWantsOption(Option))
		{
			continue;
		}
		const bool bIsEconomy = Option.UnitType == EAllUnitType::UNType_Nomadic || GetIsHarvesterOption(Option);
		(bIsEconomy ? WantedEconomy : Wanted).Add(Option);
	}
	// Economy first half of the time: a real player expands while the army grows.
	constexpr float EconomyFirstChance = 0.5f;
	const bool bPickEconomy = not WantedEconomy.IsEmpty() && (Wanted.IsEmpty() || M_Random.FRand() < EconomyFirstChance);
	const TArray<FTrainingOption>& Pool = bPickEconomy ? WantedEconomy : Wanted;
	if (Pool.IsEmpty())
	{
		return false;
	}
	FTrainingOption Option = Pool[M_Random.RandRange(0, Pool.Num() - 1)];
	if (bPickEconomy)
	{
		// The profile's key buildings go first, in order, while the player has none of them yet.
		for (const ENomadicSubtype KeyBuilding : GetProfileKeyBuildings())
		{
			const FTrainingOption KeyOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(KeyBuilding));
			if (WantedEconomy.Contains(KeyOption) && CountNomadicsOfSubtype(KeyBuilding) == 0)
			{
				Option = KeyOption;
				break;
			}
		}
	}
	bool bLockedByMission = false;
	if (not MenuManager->MapTest_ClickTrainingOption(&Trainer, Option, bLockedByMission))
	{
		M_BlockedOptionsUntil.Add(Option, GetGameSeconds() + BlockedOptionSeconds);
		return false;
	}
	GTotals.TrainClicks++;
	GTotals.TruckTrainClicks += Option.UnitType == EAllUnitType::UNType_Nomadic ? 1 : 0;
	GTotals.HarvesterTrainClicks += GetIsHarvesterOption(Option) ? 1 : 0;
	MarkActivity();
	UE_LOG(LogRTSSoak, Verbose, TEXT("RTS_SOAK train %s at %s"), *Option.GetTrainingName(), *Building.GetName());
	return true;
}

// ------------------------------------------------------------------------------------------------------------------
// Army
// ------------------------------------------------------------------------------------------------------------------

void USoakBotSubsystem::TrackArmyLosses()
{
	using namespace SoakBotPrivate;
	for (auto Iterator = M_Army.KnownUnits.CreateIterator(); Iterator; ++Iterator)
	{
		if (not GetIsAlive(Iterator->Get()))
		{
			GTotals.UnitsLost++;
			Iterator.RemoveCurrent();
		}
	}
	for (AActor* Unit : GetArmyUnits())
	{
		M_Army.KnownUnits.Add(Unit);
	}
}

AActor* USoakBotSubsystem::PickAttackTarget() const
{
	using namespace SoakBotPrivate;
	UGameUnitManager* Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return nullptr;
	}
	const uint8 HostileMask = FRTSPlayers::GetHostileMask(HumanPlayer);
	TArray<AActor*> Targets;
	for (ATankMaster* Tank : Manager->GetTanksOfPlayers(HostileMask))
	{
		if (GetIsAlive(Tank))
		{
			Targets.Add(Tank);
		}
	}
	for (ASquadUnit* Soldier : Manager->GetSquadUnitsOfPlayers(HostileMask))
	{
		if (GetIsAlive(Soldier))
		{
			Targets.Add(Soldier);
		}
	}
	if (Targets.IsEmpty())
	{
		return nullptr;
	}
	// Every other wave pushes to any enemy on the map, into its defences, so units keep dying and being rebuilt;
	// the others clear the nearest enemies around the base, like a player securing its side first.
	const bool bIsDeepPush = SoakBotPrivate::GTotals.AttackWaves % 2 == 1;
	if (bIsDeepPush)
	{
		return Targets[M_Random.RandRange(0, Targets.Num() - 1)];
	}
	const ANomadicVehicle* HQ = IsValid(GetController()) ? GetController()->GetPlayerHq() : nullptr;
	if (IsValid(HQ))
	{
		const FVector HQLocation = HQ->GetActorLocation();
		Targets.Sort([&HQLocation](const AActor& Left, const AActor& Right)
		{
			return FVector::DistSquared2D(Left.GetActorLocation(), HQLocation)
				< FVector::DistSquared2D(Right.GetActorLocation(), HQLocation);
		});
	}
	constexpr int32 NearestTargetsToPickFrom = 5;
	const int32 PickRange = FMath::Min(NearestTargetsToPickFrom, Targets.Num());
	return Targets[M_Random.RandRange(0, PickRange - 1)];
}

void USoakBotSubsystem::TickAttackWave()
{
	using namespace SoakBotPrivate;
	if (GetGameSeconds() < M_Army.NextAttackGameSeconds)
	{
		return;
	}
	const TArray<AActor*> Army = GetArmyUnits();
	if (Army.Num() < GSettings.WaveSize)
	{
		return;
	}
	M_Army.NextAttackGameSeconds = GetGameSeconds() + GSettings.WaveIntervalSeconds;
	const AActor* Target = PickAttackTarget();
	if (not IsValid(Target))
	{
		return;
	}
	const FVector TargetLocation = Target->GetActorLocation();
	int32 Ordered = 0;
	for (AActor* Unit : Army)
	{
		ICommands* Commands = Cast<ICommands>(Unit);
		if (Commands == nullptr)
		{
			continue;
		}
		const FVector Offset(M_Random.FRandRange(-800.f, 800.f), M_Random.FRandRange(-800.f, 800.f), 0.f);
		const ECommandQueueError Error = Commands->AttackMoveToLocation(TargetLocation + Offset, true,
		                                                                FRotator::ZeroRotator);
		Ordered += Error == ECommandQueueError::NoError ? 1 : 0;
	}
	GTotals.AttackWaves++;
	MarkActivity();
	UE_LOG(LogRTSSoak, Display, TEXT("RTS_SOAK attack_wave %d units=%d/%d target=%s at %s"), GTotals.AttackWaves,
	       Ordered, Army.Num(), *Target->GetName(), *TargetLocation.ToString());
}

#else

bool USoakBotSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void USoakBotSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void USoakBotSubsystem::Tick(const float DeltaTime)
{
}

TStatId USoakBotSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USoakBotSubsystem, STATGROUP_Tickables);
}

#endif
