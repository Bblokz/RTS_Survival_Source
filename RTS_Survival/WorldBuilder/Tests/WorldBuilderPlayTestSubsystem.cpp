// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlayTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/Missions/MissionDebrief/MissionDebriefTypes.h"
#include "RTS_Survival/Missions/MissionDebrief/W_MissionEnd.h"
#include "RTS_Survival/Missions/TrainingRestriction/MissionTrainingRestrictionSubsystem.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderPlaySubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderRegionMarks.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderPlayTest, Log, All);

namespace WorldBuilderPlayTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RTSWorldBuilderPlayTest");
	const TCHAR* const MissionSwitch = TEXT("RTSWorldBuilderMission");
	const TCHAR* const LoseSwitch = TEXT("RTSWorldBuilderLose");

	bool GetMustLose() { return FParse::Param(FCommandLine::Get(), LoseSwitch); }

	bool GetIsMissionTest() { return FParse::Param(FCommandLine::Get(), MissionSwitch); }

	FString GetTestMapName() { return GetIsMissionTest() ? TEXT("WB automatic mission") : TEXT("WB automatic test"); }

	constexpr double StartDelay = 3.0;
	constexpr double MatchSeconds = 90.0;
	constexpr double BasePictureSeconds = 15.0;
	constexpr double ExitDelay = 3.0;
	// Holding a region takes half a minute, and the victory waits a few seconds after that.
	constexpr double VictorySeconds = 60.0;
	constexpr double DefeatSeconds = 15.0;
	constexpr double VisitorLiftCm = 100.0;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 AIPlayer = 2;
	constexpr double BesideBaseCm = 4500.0;
	constexpr double PathToleranceCm = 300.0;
	constexpr double MarchedCm = 1500.0;
}

bool UWorldBuilderPlayTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), WorldBuilderPlayTestPrivate::TestSwitch);
}

TStatId UWorldBuilderPlayTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderPlayTestSubsystem, STATGROUP_Tickables);
}

void UWorldBuilderPlayTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Details)
{
	M_FailedChecks += bCondition ? 0 : 1;
	UE_LOG(LogRTSWorldBuilderPlayTest, Display, TEXT("RTS_WORLDBUILDER_PLAY_TEST check %s %s | %s"),
	       bCondition ? TEXT("ok") : TEXT("FAILED"), *Name, *Details);
}

void UWorldBuilderPlayTestSubsystem::Tick(const float DeltaTime)
{
	using namespace WorldBuilderPlayTestPrivate;
	const double Now = FPlatformTime::Seconds();
	if (M_ExitSeconds > 0.0 && Now > M_ExitSeconds)
	{
		FPlatformMisc::RequestExit(false);
		return;
	}
	if (bM_IsFinished || not GetWorld()->HasBegunPlay())
	{
		return;
	}
	M_FirstTickSeconds = M_FirstTickSeconds > 0.0 ? M_FirstTickSeconds : Now;
	if (Now - M_FirstTickSeconds < StartDelay)
	{
		return;
	}
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		Launch();
		return;
	}
	StartGame();
	if (not bM_ChecksStarted)
	{
		BeginMatchChecks();
		return;
	}
	if (GetIsMissionTest())
	{
		KeepPlayerAlive();
	}
	if (M_TargetsDestroyedSeconds > 0.0)
	{
		if (not GetMustLose())
		{
			VisitRegions();
		}
		if (Now - M_TargetsDestroyedSeconds > (GetMustLose() ? DefeatSeconds : VictorySeconds))
		{
			CheckEnd();
		}
		return;
	}
	if (GetIsMissionTest())
	{
		WatchMarches();
		WatchTriggers();
	}
	if (not bM_HasPictureOfBase && Now - M_MatchStartSeconds > BasePictureSeconds)
	{
		bM_HasPictureOfBase = true;
		CheckView();
		TakePicture(TEXT("match_base"));
	}
	// Match time: on a busy PC the match runs slower than the clock, and the air drop would not have landed yet.
	M_MatchSeconds += DeltaTime;
	if (M_MatchSeconds > MatchSeconds)
	{
		FinishMatchChecks();
	}
}

void UWorldBuilderPlayTestSubsystem::Launch()
{
	bM_IsFinished = true;
	const TArray<USkirmishMapDefinition*> Maps = USkirmishLauncher::GetSkirmishMaps();
	USkirmishMapDefinition* const* const Found = Maps.FindByPredicate([](const USkirmishMapDefinition* Map)
	{
		return Map->IsA<UWorldBuilderMapDefinition>()
			&& Map->DisplayName.ToString() == WorldBuilderPlayTestPrivate::GetTestMapName();
	});
	URTSGameInstance* const GameInstance = GetWorld()->GetGameInstance<URTSGameInstance>();
	Check(Found && IsValid(GameInstance), TEXT("lobby_lists_the_custom_map"), FString::FromInt(Maps.Num()));
	if (not Found || not IsValid(GameInstance))
	{
		Finish();
		return;
	}
	FSkirmishMatchSetup Setup = (*Found)->MakeDefaultSetup();
	for (FSkirmishSlotSetup& Slot : Setup.Slots)
	{
		Slot.AIFaction = ESkirmishAIFaction::Soviet;
	}
	if (not GameInstance->GetHasPlayerFaction())
	{
		GameInstance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
	}
	GameInstance->SetSkirmishMatchSetup(Setup);
	UGameplayStatics::OpenLevel(this, FName(*Setup.MapPackageName));
}

void UWorldBuilderPlayTestSubsystem::StartGame() const
{
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	UPlayerStartGameControl* const StartControl = IsValid(Player)
		                                              ? Player->FindComponentByClass<UPlayerStartGameControl>()
		                                              : nullptr;
	if (IsValid(StartControl) && StartControl->GetIsWaitingForPlayerToStart())
	{
		StartControl->PlayerStartedGame();
	}
	// Without a mouse the camera would drift off the base.
	if (UPlayerCameraController* const Camera = IsValid(Player) ? Player->FindComponentByClass<UPlayerCameraController>() : nullptr)
	{
		Camera->SetIsEdgeScrollSuppressed(true);
	}
}

void UWorldBuilderPlayTestSubsystem::BeginMatchChecks()
{
	bM_ChecksStarted = true;
	M_MatchStartSeconds = FPlatformTime::Seconds();
	CheckObjects();
	CheckGround();
	CheckNavmesh();
	CheckView();
	M_AIActorsAtStart = WorldBuilderTestChecks::CountActorsOfPlayer(*GetWorld(), WorldBuilderPlayTestPrivate::AIPlayer);
	TakePicture(TEXT("match_start"));
}

TSharedPtr<FWorldBuilderDocument> UWorldBuilderPlayTestSubsystem::LoadTestMap() const
{
	return WorldBuilderTestChecks::LoadMapNamed(WorldBuilderPlayTestPrivate::GetTestMapName());
}

void UWorldBuilderPlayTestSubsystem::CheckObjects()
{
	const UWorldBuilderPlaySubsystem* const Play = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>();
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	const TArray<TWeakObjectPtr<AActor>>& Actors = Play->GetObjectActors();
	const bool bIsComplete = Document.IsValid() && Document->Objects.Num() > 0 && Actors.Num() == Document->Objects.Num();
	Check(bIsComplete, TEXT("objects_spawned"), FString::FromInt(Actors.Num()));
	const FString Missing = bIsComplete ? WorldBuilderTestChecks::ListMissingObjects(*Document, Actors) : FString();
	Check(Missing.IsEmpty(), TEXT("objects_are_visible"), Missing);
}

void UWorldBuilderPlayTestSubsystem::CheckGround()
{
	const UWorldBuilderTerrain* const Terrain = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetTerrain();
	Check(IsValid(Terrain), TEXT("terrain_applied"));
	if (not IsValid(Terrain))
	{
		return;
	}
	const WorldBuilderTestChecks::FGroundResult Ground = WorldBuilderTestChecks::MeasureGround(*GetWorld(), *Terrain);
	Check(Ground.GetIsGood(), TEXT("ground_collides"), Ground.ToString());
	constexpr double SculptedCm = 500.0;
	const double HighestCm = Terrain->GetWorldBounds().Max.Z;
	Check(HighestCm > SculptedCm, TEXT("ground_is_sculpted"), FString::SanitizeFloat(HighestCm));
}

void UWorldBuilderPlayTestSubsystem::CheckView()
{
	const UWorldBuilderTerrain* const Terrain = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetTerrain();
	if (not IsValid(Terrain))
	{
		return;
	}
	const WorldBuilderTestChecks::FViewResult View = WorldBuilderTestChecks::MeasureView(*GetWorld(), *Terrain);
	Check(View.GetIsGood(), TEXT("player_sees_the_battlefield"), View.Details);
}

void UWorldBuilderPlayTestSubsystem::CheckNavmesh()
{
	using namespace WorldBuilderPlayTestPrivate;
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	// From the map itself: on a mission map the lobby's enemy has the player's start.
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	const bool bHasStarts = Document.IsValid() && Document->Header.Starts.Num() > 1;
	Check(bHasStarts && IsValid(Navigation), TEXT("starts_and_navigation"));
	if (not bHasStarts || not IsValid(Navigation))
	{
		return;
	}
	const UWorldBuilderTerrain* const Terrain = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetTerrain();
	const auto GetGround = [&Document, Terrain](const int32 Index)
	{
		const FVector Flat(Document->Header.Starts[Index].Position, 0.0);
		return FVector(Flat.X, Flat.Y, Terrain->GetGroundZ(Flat));
	};
	const FVector Human = GetGround(HumanPlayer - 1);
	const FVector AI = GetGround(AIPlayer - 1);
	// Units leave their base on the side of the enemy; the headquarters itself stands on the start.
	const FVector Towards = (AI - Human).GetSafeNormal2D() * BesideBaseCm;
	for (ANavigationData* NavData : Navigation->NavDataSet)
	{
		CheckPath(*Navigation, *NavData, Human + Towards, AI - Towards);
	}
}

void UWorldBuilderPlayTestSubsystem::CheckPath(UNavigationSystemV1& Navigation, const ANavigationData& NavData,
                                               const FVector& From, const FVector& To)
{
	const FVector Extent(1500.0, 1500.0, 500.0);
	FNavLocation Start;
	FNavLocation End;
	const bool bHasStart = Navigation.ProjectPointToNavigation(From, Start, Extent, &NavData);
	const bool bHasEnd = Navigation.ProjectPointToNavigation(To, End, Extent, &NavData);
	const FPathFindingQuery Query(this, NavData, Start.Location, End.Location);
	const FPathFindingResult Result = Navigation.FindPathSync(Query);
	const bool bHasPath = Result.IsSuccessful() && Result.Path.IsValid();
	// Units search a long way in stages, because one search has a limit.
	const bool bIsStaged = bHasPath && FRTSNavigationHelpers::ContinueSearchLimitedPath(Navigation, Query, *Result.Path);
	const double RestCm = bHasPath ? FVector::Dist2D(Result.Path->GetEndLocation(), End.Location) : 0.0;
	const bool bArrives = bHasStart && bHasEnd && bHasPath && RestCm < WorldBuilderPlayTestPrivate::PathToleranceCm;
	Check(bArrives, TEXT("path_between_starts"),
	      FString::Printf(TEXT("%s start=%d end=%d path=%d staged=%d partial=%d length=%.0f rest=%.0f"), *NavData.GetName(),
	                      bHasStart, bHasEnd, bHasPath, bIsStaged, bHasPath && Result.Path->IsPartial(),
	                      bHasPath ? Result.Path->GetLength() : 0.0, RestCm));
}

void UWorldBuilderPlayTestSubsystem::FinishMatchChecks()
{
	const int32 Now = WorldBuilderTestChecks::CountActorsOfPlayer(*GetWorld(), WorldBuilderPlayTestPrivate::AIPlayer);
	Check(Now > M_AIActorsAtStart && Now > 0, TEXT("ai_builds"), FString::Printf(TEXT("%d -> %d actors"), M_AIActorsAtStart, Now));
	Check(not GetWorld()->IsPaused(), TEXT("match_runs"));
	CheckNavmesh();
	CheckView();
	TakePicture(TEXT("match_later"));
	if (WorldBuilderPlayTestPrivate::GetIsMissionTest())
	{
		CheckForces();
		CheckPlayerRules();
		CheckTriggers();
		DestroyTargets();
		return;
	}
	Finish();
}

void UWorldBuilderPlayTestSubsystem::CheckForces()
{
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	Check(Mission->GetIsMissionRunning() && Mission->GetHasStartedObjectives(), TEXT("objectives_started"));
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	const TArray<int32> Left = Mission->GetObjectivesLeft();
	for (int32 Index = 0; Index < Left.Num(); ++Index)
	{
		// Only surviving is done without the player.
		const bool bMustBeDone = Document->Mission.Objectives[Index].Kind == EWorldBuilderObjectiveKind::Survive;
		Check((Left[Index] == FWorldBuilderObjectiveProgress::Done) == bMustBeDone, TEXT("objective_waits_for_the_player"),
		      FString::Printf(TEXT("%d: %d left"), Index, Left[Index]));
	}
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	FString WithoutClass;
	for (const FWorldBuilderUnitEntry& Unit : UWorldBuilderCatalog::Get()->Units)
	{
		const bool bCanSpawn = IsValid(Spawner) && Spawner->GetHasClassForTrainingOption(Unit.Unit.ToTrainingOption());
		WithoutClass += bCanSpawn ? FString() : Unit.Id.ToString() + TEXT(" ");
	}
	Check(WithoutClass.IsEmpty(), TEXT("every_enemy_unit_can_spawn"), WithoutClass);
	Check(not Document->Mission.Points.IsEmpty(), TEXT("mission_has_points"));
	for (const FWorldBuilderGroup& Group : Document->Mission.Groups)
	{
		CheckForce(Group);
	}
}

void UWorldBuilderPlayTestSubsystem::CheckForce(const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderPlayTestPrivate;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const int32 Arrived = Mission->CountArrived(Group.Key);
	const URTSGameInstance* const GameInstance = GetWorld()->GetGameInstance<URTSGameInstance>();
	if (not Group.GetComesAt(GameInstance->GetSelectedGameDifficulty().DifficultyLevel))
	{
		Check(Arrived == 0, TEXT("force_stays_away_at_this_difficulty"), FString::FromInt(Arrived));
		return;
	}
	const int32 Expected = Group.GetUnitCount() * (Group.GetHasTiming() ? Group.Repeats : 1);
	Check(Arrived >= Expected, TEXT("force_arrived"),
	      FString::Printf(TEXT("type %d: %d of %d"), static_cast<int32>(Group.Type), Arrived, Expected));
	if (not Group.GetHasRoute())
	{
		return;
	}
	const double FarthestCm = M_FarthestCm.FindRef(Group.Key);
	Check(FarthestCm > MarchedCm, TEXT("force_marches"),
	      FString::Printf(TEXT("type %d: up to %.0f cm from its place"), static_cast<int32>(Group.Type), FarthestCm));
}

void UWorldBuilderPlayTestSubsystem::WatchMarches()
{
	if (not M_WatchedMap.IsValid())
	{
		M_WatchedMap = LoadTestMap();
		return;
	}
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	for (const FWorldBuilderGroup& Group : M_WatchedMap->Mission.Groups)
	{
		double& FarthestCm = M_FarthestCm.FindOrAdd(Group.Key);
		for (AActor* const Unit : Mission->GetActors(Group.Key))
		{
			ASquadController* const Squad = Cast<ASquadController>(Unit);
			const FVector Location = IsValid(Squad) ? Squad->GetSquadLocation() : Unit->GetActorLocation();
			FarthestCm = FMath::Max(FarthestCm, FVector2D::Distance(FVector2D(Location), Group.Position));
		}
	}
}

void UWorldBuilderPlayTestSubsystem::DestroyTargets()
{
	M_TargetsDestroyedSeconds = FPlatformTime::Seconds();
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	int32 Destroyed = 0;
	const EWorldBuilderObjectiveKind Kind = WorldBuilderPlayTestPrivate::GetMustLose() ? EWorldBuilderObjectiveKind::Protect
	                                                                                  : EWorldBuilderObjectiveKind::Destroy;
	for (const FWorldBuilderObjective& Objective : Document->Mission.Objectives)
	{
		if (Objective.Kind != Kind)
		{
			continue;
		}
		for (const int32 Key : Objective.Targets)
		{
			for (AActor* const Target : Mission->GetActors(Key))
			{
				WorldBuilderTestChecks::DestroyUnit(*Target);
				++Destroyed;
			}
		}
	}
	Check(Destroyed > 0, TEXT("targets_found"), FString::FromInt(Destroyed));
}

void UWorldBuilderPlayTestSubsystem::CheckPlayerRules()
{
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	const FWorldBuilderMission& Map = Document->Mission;
	const UPlayerResourceManager* const Wallet = FRTS_Statics::GetPlayerResourceManager(this);
	const int32 Radixite = IsValid(Wallet) ? Wallet->GetResourceAmount(ERTSResourceType::Resource_Radixite) : 0;
	const int32 Metal = IsValid(Wallet) ? Wallet->GetResourceAmount(ERTSResourceType::Resource_Metal) : 0;
	Check(Radixite >= Map.PlayerRules.Radixite && Metal >= Map.PlayerRules.Metal, TEXT("starting_resources"),
	      FString::Printf(TEXT("%d Radixite, %d metal"), Radixite, Metal));
	const UMissionTrainingRestrictionSubsystem* const Training = GetWorld()->GetSubsystem<UMissionTrainingRestrictionSubsystem>();
	const auto GetCanTrain = [Training](const ETankSubtype Tank)
	{
		return Training->GetIsOptionAllowed(FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Tank)));
	};
	Check(GetCanTrain(ETankSubtype::Tank_PzIII_J) && not GetCanTrain(ETankSubtype::Tank_Tiger), TEXT("heavy_tanks_are_blocked"));
	TSet<int32> Asked;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const TArray<int32> Left = Mission->GetObjectivesLeft();
	for (int32 Index = 0; Index < Map.Objectives.Num(); ++Index)
	{
		const FWorldBuilderObjective& Objective = Map.Objectives[Index];
		const bool bIsWaiting = Left.IsValidIndex(Index) && Left[Index] == FWorldBuilderObjectiveProgress::Waiting;
		if (Objective.GetNeedsRegion() && not bIsWaiting)
		{
			Asked.Add(Objective.PointKey);
		}
		const TArray<AActor*> Targets = Objective.Targets.IsEmpty() ? TArray<AActor*>() : Mission->GetActors(Objective.Targets[0]);
		if (Objective.Kind == EWorldBuilderObjectiveKind::Protect)
		{
			Check(Targets.Num() == 1 && FRTSPlayers::GetOwningPlayerOfActor(Targets[0]) == WorldBuilderPlayTestPrivate::HumanPlayer,
			      TEXT("protected_building_is_the_players"));
		}
	}
	const TActorIterator<AWorldBuilderRegionMarks> Marks(GetWorld());
	const int32 Icons = Marks ? Marks->GetIconCount() : 0;
	Check(Icons == Asked.Num() && Icons > 0, TEXT("regions_are_on_the_minimap"), FString::FromInt(Icons));
}

void UWorldBuilderPlayTestSubsystem::WatchTriggers()
{
	if (not M_WatchedMap.IsValid() || M_WatchedMap->Mission.Triggers.IsEmpty())
	{
		return;
	}
	const FWorldBuilderTrigger& First = M_WatchedMap->Mission.Triggers[0];
	if (not bM_HasSeenMessage
		&& WorldBuilderTestChecks::GetIsEndOf(WorldBuilderTestChecks::GetShownMessage(*GetWorld()), First.Message))
	{
		bM_HasSeenMessage = true;
		TakePicture(TEXT("trigger_message"));
	}
	const FWorldBuilderPoint* const Revealed = M_WatchedMap->Mission.FindRegion(First.RevealedKey);
	for (TActorIterator<AGlobalAbilityVisionBubble> Bubble(GetWorld()); Bubble && Revealed; ++Bubble)
	{
		bM_HasSeenReveal |= Revealed->GetContains(FVector2D(Bubble->GetActorLocation()));
	}
}

void UWorldBuilderPlayTestSubsystem::CheckTriggers()
{
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	const TArray<FWorldBuilderTrigger>& Triggers = Document->Mission.Triggers;
	if (Triggers.IsEmpty())
	{
		Check(false, TEXT("mission_has_triggers"));
		return;
	}
	const uint32 Happened = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>()->GetHappenedTriggers();
	for (int32 Index = 0; Index < Triggers.Num(); ++Index)
	{
		// The first ones wait for the time and for the objective to survive; the others wait for the player.
		const bool bMustHappen = Triggers[Index].Cause == EWorldBuilderTriggerCause::Time
			|| Triggers[Index].Cause == EWorldBuilderTriggerCause::ObjectiveDone;
		Check(((Happened >> Index) & 1u) == (bMustHappen ? 1u : 0u), TEXT("trigger_happens_in_time"), FString::FromInt(Index));
	}
	Check(bM_HasSeenMessage, TEXT("trigger_shows_its_message"), Triggers[0].Message);
	Check(bM_HasSeenReveal, TEXT("trigger_reveals_its_region"));
	const UPlayerResourceManager* const Wallet = FRTS_Statics::GetPlayerResourceManager(this);
	const int32 Radixite = IsValid(Wallet) ? Wallet->GetResourceAmount(ERTSResourceType::Resource_Radixite) : 0;
	const int32 Storage = IsValid(Wallet) ? Wallet->GetResourceStorage(ERTSResourceType::Resource_Radixite) : 0;
	const int32 Expected = FMath::Min(Storage, Document->Mission.PlayerRules.Radixite + Triggers[0].Radixite);
	Check(Radixite >= Expected && Expected > Document->Mission.PlayerRules.Radixite, TEXT("trigger_gives_resources"),
	      FString::Printf(TEXT("%d of %d, storage %d"), Radixite, Expected, Storage));
}

void UWorldBuilderPlayTestSubsystem::KeepPlayerAlive()
{
	// Nobody defends the base in this test, and the enemy waves would decide how the match ends.
	constexpr float SturdyHealth = 1.0e7f;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	TArray<AActor*> Kept = {EnemyMissionPlayers::LivingHQ(this, WorldBuilderPlayTestPrivate::HumanPlayer)};
	const bool bKeepsBuildings = M_WatchedMap.IsValid() && not WorldBuilderPlayTestPrivate::GetMustLose();
	for (int32 Index = 0; bKeepsBuildings && Index < M_WatchedMap->Mission.Objectives.Num(); ++Index)
	{
		const FWorldBuilderObjective& Objective = M_WatchedMap->Mission.Objectives[Index];
		if (Objective.Kind == EWorldBuilderObjectiveKind::Protect && not Objective.Targets.IsEmpty())
		{
			Kept.Append(Mission->GetActors(Objective.Targets[0]));
		}
	}
	for (const AActor* const Unit : Kept)
	{
		UHealthComponent* const Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Health->GetMaxHealth() < SturdyHealth)
		{
			Health->SetMaxHealth(SturdyHealth);
		}
	}
}

void UWorldBuilderPlayTestSubsystem::VisitRegions()
{
	using namespace WorldBuilderPlayTestPrivate;
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(this);
	const UWorldBuilderTerrain* const Terrain = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetTerrain();
	if (not M_WatchedMap.IsValid() || not IsValid(Units) || not IsValid(Terrain))
	{
		return;
	}
	if (not M_Visitor.IsValid())
	{
		const TArray<ASquadUnit*> Soldiers = Units->GetSquadUnitsOfPlayer(HumanPlayer);
		const TArray<ATankMaster*> Vehicles = Units->GetPlayerTanks(HumanPlayer);
		M_Visitor = Soldiers.IsEmpty() ? (Vehicles.IsEmpty() ? nullptr : static_cast<AActor*>(Vehicles.Last())) : Soldiers[0];
		Check(M_Visitor.IsValid(), TEXT("player_has_a_unit"), M_Visitor.IsValid() ? M_Visitor->GetName() : FString());
	}
	const TArray<int32> Left = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>()->GetObjectivesLeft();
	for (int32 Index = 0; Index < Left.Num() && M_Visitor.IsValid(); ++Index)
	{
		const FWorldBuilderPoint* const Region = M_WatchedMap->Mission.FindRegion(M_WatchedMap->Mission.Objectives[Index].PointKey);
		if (not Region || Left[Index] == FWorldBuilderObjectiveProgress::Done)
		{
			continue;
		}
		if (not Region->GetContains(FVector2D(M_Visitor->GetActorLocation())))
		{
			const FVector Ground(Region->Position, Terrain->GetGroundZ(FVector(Region->Position, 0.0)) + VisitorLiftCm);
			M_Visitor->SetActorLocation(Ground, false, nullptr, ETeleportType::TeleportPhysics);
		}
		return;
	}
}

void UWorldBuilderPlayTestSubsystem::CheckEnd()
{
	const bool bMustLose = WorldBuilderPlayTestPrivate::GetMustLose();
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const int32 Expected = LoadTestMap()->Mission.Objectives.Num();
	const FString Details = FString::JoinBy(Mission->GetObjectivesLeft(), TEXT(" "), [](const int32 Each) { return FString::FromInt(Each); });
	Check(bMustLose ? Mission->GetObjectivesLeft().Contains(FWorldBuilderObjectiveProgress::Lost)
		      : Mission->GetCompletedObjectives() == Expected,
	      bMustLose ? TEXT("protected_building_is_lost") : TEXT("objectives_completed"), Details);
	const uint32 AllTriggers = (1u << LoadTestMap()->Mission.Triggers.Num()) - 1u;
	Check(bMustLose || Mission->GetHappenedTriggers() == AllTriggers, TEXT("every_trigger_happened"),
	      FString::Printf(TEXT("%x of %x"), Mission->GetHappenedTriggers(), AllTriggers));
	const EMissionDebriefOutcome Outcome = bMustLose ? EMissionDebriefOutcome::Defeat : EMissionDebriefOutcome::Victory;
	int32 EndScreens = 0;
	int32 RightScreens = 0;
	for (TObjectIterator<UW_MissionEnd> It; It; ++It)
	{
		const bool bIsShown = It->GetWorld() == GetWorld() && It->IsInViewport();
		EndScreens += bIsShown ? 1 : 0;
		RightScreens += bIsShown && It->GetOutcome() == Outcome ? 1 : 0;
	}
	Check(EndScreens == 1 && RightScreens == 1, bMustLose ? TEXT("defeat_screen") : TEXT("victory_screen"),
	      FString::Printf(TEXT("%d shown, %d with the right end"), EndScreens, RightScreens));
	TakePicture(bMustLose ? TEXT("defeat") : TEXT("victory"));
	Finish();
}

void UWorldBuilderPlayTestSubsystem::TakePicture(const FString& Name) const
{
	WorldBuilderTestChecks::TakePicture(Name);
}

void UWorldBuilderPlayTestSubsystem::Finish()
{
	bM_IsFinished = true;
	UE_LOG(LogRTSWorldBuilderPlayTest, Display, TEXT("RTS_WORLDBUILDER_PLAY_TEST RESULT %s failed_checks=%d"),
	       M_FailedChecks == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedChecks);
	M_ExitSeconds = FPlatformTime::Seconds() + WorldBuilderPlayTestPrivate::ExitDelay;
}

#else

bool UWorldBuilderPlayTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UWorldBuilderPlayTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UWorldBuilderPlayTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderPlayTestSubsystem, STATGROUP_Tickables);
}

#endif
