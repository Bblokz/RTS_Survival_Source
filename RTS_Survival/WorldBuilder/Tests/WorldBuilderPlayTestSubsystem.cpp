// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlayTestSubsystem.h"

#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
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
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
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
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderIntro.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderPlaySubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderRegionMarks.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderOwnedUnitChecks.h"
#include "WorldBuilderTestChecks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderEditorTestPlaces.h"
#include "WorldBuilderTriggerTestParts.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderPlayTest, Log, All);

namespace WorldBuilderPlayTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RTSWorldBuilderPlayTest");
	const TCHAR* const MissionSwitch = TEXT("RTSWorldBuilderMission");
	const TCHAR* const LoseSwitch = TEXT("RTSWorldBuilderLose");

	const TCHAR* const LoseHQSwitch = TEXT("RTSWorldBuilderLoseHQ");

	bool GetMustLoseHQ() { return FParse::Param(FCommandLine::Get(), LoseHQSwitch); }

	const TCHAR* const LoseHeldSwitch = TEXT("RTSWorldBuilderLoseHeld");

	/** @return Whether the headquarters must be lost while a trigger holds the camera. */
	bool GetMustLoseHeld() { return FParse::Param(FCommandLine::Get(), LoseHeldSwitch); }

	bool GetMustLose() { return FParse::Param(FCommandLine::Get(), LoseSwitch) || GetMustLoseHQ() || GetMustLoseHeld(); }

	bool GetIsMissionTest() { return FParse::Param(FCommandLine::Get(), MissionSwitch); }

	FString GetTestMapName() { return GetIsMissionTest() ? TEXT("WB automatic mission") : TEXT("WB automatic test"); }

	constexpr double StartDelay = 3.0;
	constexpr double MatchSeconds = 90.0;
	constexpr double BasePictureSeconds = 15.0;
	constexpr double ExitDelay = 3.0;
	// Holding a region takes half a minute, and the victory waits a few seconds after that.
	constexpr double VictorySeconds = 60.0;
	constexpr double DefeatSeconds = 15.0;
	constexpr double LastProtectedSeconds = 4.0;
	constexpr double VisitorLiftCm = 100.0;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 AIPlayer = 2;
	constexpr double BesideBaseCm = 4500.0;
	constexpr double PathToleranceCm = 300.0;
	constexpr double MarchedCm = 1500.0;

	bool GetIsFieldTest(const FWorldBuilderTrigger& Trigger) { return Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::FieldTestName); }

	bool GetCanTrain(const UWorld& World, const EAllUnitType Type, const uint8 Subtype)
	{
		const UMissionTrainingRestrictionSubsystem* const Training = World.GetSubsystem<UMissionTrainingRestrictionSubsystem>();
		return IsValid(Training) && Training->GetIsOptionAllowed(FTrainingOption(Type, Subtype));
	}

	bool GetCanTrainPlanes(const UWorld& World)
	{
		return GetCanTrain(World, EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Bf109));
	}

	/** What these wait for, the play test does itself (WatchAtmosphere). */
	bool GetIsAtmosphereTest(const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::AtmosphereTestName);
	}

	/** What one of these waits for, the play test does itself (WatchFilms). */
	bool GetIsFilmTest(const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::FilmTestName);
	}

	/** Some triggers wait for the time, the objective to survive or an enemy; the others wait for the player. */
	/** @return Whether an event of the trigger comes again and again by itself; without a maximum every trigger may run again. */
	bool GetComesBack(const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.GetCanRunAgain() && Trigger.Events.ContainsByPredicate([](const FWorldBuilderStatement& Event)
		{
			return Event.Kind == EWorldBuilderStatementKind::EveryMinutes;
		});
	}

	/** @return Whether the number of runs is one that the trigger can have before the test has done anything. */
	bool GetIsRightCount(const FWorldBuilderTrigger& Trigger, const bool bMustHappen, const int32 Runs)
	{
		if (GetComesBack(Trigger))
		{
			return Runs > 1;
		}
		return bMustHappen && Trigger.GetCanRunAgain() ? Runs > 0 : Runs == (bMustHappen ? 1 : 0);
	}

	bool GetHappensWithoutPlayer(const FWorldBuilderTrigger& Trigger)
	{
		using EKind = EWorldBuilderStatementKind;
		const bool bIsTest = GetIsFieldTest(Trigger) || GetIsAtmosphereTest(Trigger) || GetIsFilmTest(Trigger)
			|| Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::PlaceTestName)
			|| Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::ValueTestName)
			|| Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::FlowTestName)
			|| Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::OrderTestName)
			|| Trigger.Name.StartsWith(WorldBuilderEditorTestPlaces::EventTestName);
		return Trigger.bIsForObjective || bIsTest || Trigger.Events.ContainsByPredicate([](const FWorldBuilderStatement& Event)
		{
			const bool bIsAboutRegion = Event.Kind == EKind::UnitsEnter || Event.Kind == EKind::UnitsLeave;
			return Event.Kind == EKind::TimePassed || Event.Kind == EKind::ObjectiveCompleted || Event.Kind == EKind::VariableReaches
				|| (bIsAboutRegion && Event.Side == EWorldBuilderTriggerSide::Enemy);
		});
	}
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
	WorldBuilderTestChecks::StartGame(*GetWorld());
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
		if (M_LastProtected.IsValid() && Now - M_TargetsDestroyedSeconds > LastProtectedSeconds)
		{
			DestroyLastProtected();
		}
		if (Now - M_TargetsDestroyedSeconds > (GetMustLose() ? DefeatSeconds : VictorySeconds))
		{
			CheckEnd();
		}
		return;
	}
	if (GetIsMissionTest() && WatchIntro())
	{
		// The picture of the base would show the intro.
		M_MatchStartSeconds = Now;
		return;
	}
	if (GetMustLoseHeld())
	{
		LoseHQWhileHeld();
		return;
	}
	if (GetIsMissionTest())
	{
		WatchMarches();
		WatchTriggers();
		DoDeeds();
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
	const int32 Roads = Play->GetRoadMeshes() ? Play->GetRoadMeshes()->GetShownCount() : 0;
	Check(Document.IsValid() && Roads == Document->Roads.Num(), TEXT("roads_are_visible"), FString::FromInt(Roads));
	// The test map has fog, so none at all is a failure too.
	const int32 Fog = Play->GetFogSheets() ? Play->GetFogSheets()->GetShownCount() : 0;
	Check(Document.IsValid() && Fog > 0 && Fog == WorldBuilderTestChecks::CountFogAtStart(*Document), TEXT("fog_is_visible"),
	      FString::FromInt(Fog));
	const int32 Lamps = Play->GetLampLights() ? Play->GetLampLights()->GetShownCount() : 0;
	Check(Document.IsValid() && Lamps > 0 && Lamps == WorldBuilderTestChecks::CountLampsAtStart(*Document), TEXT("lamps_are_visible"),
	      FString::FromInt(Lamps));
	const FString Clouds = WorldBuilderTestChecks::GetSunClouds(*GetWorld());
	Check(Clouds == TEXT("M_WB_CloudMasks"), TEXT("sun_has_the_light_function"), Clouds);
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
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	constexpr bool bMayBeFought = true;
	const FString Wrong = Document.IsValid()
		                      ? WorldBuilderOwnedUnitChecks::CheckMatch(*GetWorld(), *Document, bMayBeFought)
		                      : TEXT("no map file");
	Check(Wrong.IsEmpty(), TEXT("placed_units_are_right"), Wrong);
	CheckNavmesh();
	CheckView();
	TakePicture(TEXT("match_later"));
	if (WorldBuilderPlayTestPrivate::GetIsMissionTest())
	{
		CheckForces();
		CheckPlayerRules();
		CheckTriggers();
		CheckIntro();
		if (WorldBuilderPlayTestPrivate::GetMustLose())
		{
			DestroyProtectedForce();
			return;
		}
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
		// The trigger of the last kind completes its objective as soon as the one to survive is done.
		const bool bMustBeDone = Document->Mission.Objectives[Index].Kind == EWorldBuilderObjectiveKind::Survive
			|| Document->Mission.Objectives[Index].Kind == EWorldBuilderObjectiveKind::ByTrigger;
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
	for (const AActor* const Unit : Mission->GetActors(Group.Key))
	{
		const bool bIsOwn = FRTSPlayers::GetOwningPlayerOfActor(Unit) == HumanPlayer;
		Check(bIsOwn == Group.GetIsOwn(), TEXT("force_has_the_right_owner"), GetNameSafe(Unit));
	}
	if (not Group.GetHasRoute() || Group.Route.IsEmpty())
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
	for (const FWorldBuilderObjective& Objective : Document->Mission.Objectives)
	{
		if (Objective.Kind != EWorldBuilderObjectiveKind::Destroy)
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

void UWorldBuilderPlayTestSubsystem::DestroyProtectedForce()
{
	M_TargetsDestroyedSeconds = FPlatformTime::Seconds();
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	const FWorldBuilderGroup* const Force = Document->Mission.Groups.FindByPredicate([&Document](const FWorldBuilderGroup& Group)
	{
		return Group.GetIsOwn() && Document->Mission.GetIsProtected(Group.Key);
	});
	TArray<AActor*> Units = Force ? Mission->GetActors(Force->Key) : TArray<AActor*>();
	Check(Units.Num() > 1, TEXT("protected_force_found"), FString::FromInt(Units.Num()));
	if (Units.IsEmpty())
	{
		return;
	}
	M_LastProtected = Units.Pop();
	for (AActor* const Unit : Units)
	{
		WorldBuilderTestChecks::DestroyUnit(*Unit);
	}
}

void UWorldBuilderPlayTestSubsystem::DestroyLastProtected()
{
	const TArray<int32> Left = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>()->GetObjectivesLeft();
	Check(not Left.Contains(FWorldBuilderObjectiveProgress::Lost), TEXT("force_with_one_unit_is_not_lost"));
	WorldBuilderTestChecks::DestroyUnit(*M_LastProtected);
	M_LastProtected.Reset();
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
			const int32 LeftToProtect = Left.IsValidIndex(Index) ? Left[Index] : INDEX_NONE;
			Check(LeftToProtect == Objective.Targets.Num(), TEXT("everything_to_protect_stands"), FString::FromInt(LeftToProtect));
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
	const FString Words = WorldBuilderTriggerTestParts::FindAction(First, EWorldBuilderStatementKind::ShowMessage).Text;
	if (not bM_HasSeenMessage && WorldBuilderTestChecks::GetIsEndOf(WorldBuilderTestChecks::GetShownMessage(*GetWorld()), Words))
	{
		bM_HasSeenMessage = true;
		TakePicture(TEXT("trigger_message"));
	}
	const UPlayerPortraitManager* const Portraits = FRTS_Statics::GetPlayerPortraitManager(GetWorld());
	const UW_Portrait* const Portrait = IsValid(Portraits) && Portraits->GetIsPortraitPlaying() ? Portraits->GetActivePortraitWidget() : nullptr;
	if (not bM_HasSeenMessage && IsValid(Portrait) && WorldBuilderTestChecks::GetIsEndOf(Portrait->GetShownSubtitleText(), Words))
	{
		M_MessageOpacity = FMath::Max(M_MessageOpacity, Portrait->GetRenderOpacity());
		M_MessageSeen = FString::Printf(TEXT("seen at %.2f, on the HUD %d"), M_MessageOpacity, Portrait == Portraits->GetHudPortraitWidget());
	}
	for (const FWorldBuilderTrigger& Trigger : M_WatchedMap->Mission.Triggers)
	{
		const FString Counted = WorldBuilderTriggerTestParts::FindAction(Trigger, EWorldBuilderStatementKind::ShowMessage).Text;
		const bool bHasVariable = not WorldBuilderVariableTexts::ListIds(Counted).IsEmpty();
		bM_HasSeenVariable |= bHasVariable && WorldBuilderTestChecks::GetIsEndOf(
			WorldBuilderTestChecks::GetShownMessage(*GetWorld()),
			WorldBuilderVariableTexts::Fill(Counted, {FString::FromInt(WorldBuilderEditorTestPlaces::TrapPoints)}));
	}
	WatchFieldTest();
	WatchAtmosphere();
	WatchFilms();
	WatchPlaces();
	const FWorldBuilderPoint* const Revealed = M_WatchedMap->Mission.FindRegion(
		WorldBuilderTriggerTestParts::FindAction(First, EWorldBuilderStatementKind::RevealRegion).PointKey);
	for (TActorIterator<AGlobalAbilityVisionBubble> Bubble(GetWorld()); Bubble && Revealed; ++Bubble)
	{
		bM_HasSeenReveal |= Revealed->GetContains(FVector2D(Bubble->GetActorLocation()));
	}
}

bool UWorldBuilderPlayTestSubsystem::WatchIntro()
{
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	constexpr int32 Intro = 0;
	const bool bHasIntro = M_WatchedMap.IsValid() && not WorldBuilderShots::ListFlight(M_WatchedMap->Mission.Shots, Intro).IsEmpty();
	if (not bHasIntro || Mission->GetHasStartedObjectives())
	{
		return false;
	}
	bM_HasIntroWaited &= Mission->CountHappenedTriggers() == 0 && Mission->GetObjectivesLeft().IsEmpty();
	for (const FWorldBuilderGroup& Group : M_WatchedMap->Mission.Groups)
	{
		const bool bStands = WorldBuilderTriggers::GetStandsAtStart(M_WatchedMap->Mission, Group);
		bM_HasIntroWaited &= bStands || Mission->GetActors(Group.Key).IsEmpty();
	}
	bM_HasSeenFilmLight |= GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetMapLook().GetHasFilmLighting();
	bM_HasHeardOwnSound = bM_HasHeardOwnSound || (M_WatchedMap.IsValid()
			&& WorldBuilderTestChecks::GetPlaysOwnSound(*GetWorld(), M_WatchedMap->Mission));
	const int32 Shot = Mission->GetIntroShot();
	if (Shot == INDEX_NONE)
	{
		return true;
	}
	// A moment later the camera has come over from the last shot, and the caption has faded in.
	constexpr double SettleSeconds = 2.5;
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Shot != M_WatchedShot)
	{
		M_WatchedShot = Shot;
		M_WatchedShotSeconds = Now;
	}
	if (Now - M_WatchedShotSeconds > SettleSeconds && not M_SeenShots.Contains(Shot))
	{
		M_SeenShots.Add(Shot);
		const UWorldBuilderTerrain* const Terrain = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetTerrain();
		const TArray<FWorldBuilderShot> Shots = WorldBuilderShots::ListFlight(M_WatchedMap->Mission.Shots, Intro);
		CheckIntroView(WorldBuilderIntro::MakeTour(Shots, [Terrain](const FVector2D& Place)
		{
			return Terrain->GetGroundZ(FVector(Place, 0.0));
		})[Shot], Shot);
		TakePicture(FString::Printf(TEXT("intro_shot_%d"), Shot + 1));
		LoseHQDuringIntro();
	}
	return true;
}

void UWorldBuilderPlayTestSubsystem::CheckIntroView(const FMissionCameraTourShot& Shot, const int32 Index)
{
	constexpr double SideToleranceCm = 200.0;
	constexpr double DistanceTolerance = 0.03;
	constexpr double RayCm = 100000.0;
	const APlayerCameraManager* const Camera = GetWorld()->GetFirstPlayerController()->PlayerCameraManager;
	const FVector Eye = Camera->GetCameraLocation();
	FVector Seen;
	FVector Focus;
	FMath::SegmentDistToSegmentSafe(Eye, Eye + Camera->GetCameraRotation().Vector() * RayCm, Shot.FocusStart,
	                                Shot.FocusEnd + FVector::ForwardVector, Seen, Focus);
	const double Distance = FVector::Distance(Eye, Focus);
	const double Nearest = FMath::Min(Shot.ArmLengthStart, Shot.ArmLengthEnd) * (1.0 - DistanceTolerance);
	const double Farthest = FMath::Max(Shot.ArmLengthStart, Shot.ArmLengthEnd) * (1.0 + DistanceTolerance);
	Check(FVector::Distance(Seen, Focus) < SideToleranceCm && Distance > Nearest && Distance < Farthest, TEXT("intro_view_is_the_authors"),
	      FString::Printf(TEXT("shot %d: %.0f cm away (%.0f to %.0f), %.0f cm beside it"), Index + 1, Distance, Nearest, Farthest,
	                      FVector::Distance(Seen, Focus)));
}

void UWorldBuilderPlayTestSubsystem::LoseHQDuringIntro()
{
	if (not WorldBuilderPlayTestPrivate::GetMustLoseHQ() || M_TargetsDestroyedSeconds > 0.0)
	{
		return;
	}
	M_TargetsDestroyedSeconds = FPlatformTime::Seconds();
	AActor* const HQ = EnemyMissionPlayers::LivingHQ(this, WorldBuilderPlayTestPrivate::HumanPlayer);
	Check(IsValid(HQ), TEXT("headquarters_found"));
	if (IsValid(HQ))
	{
		WorldBuilderTestChecks::DestroyUnit(*HQ);
	}
}

void UWorldBuilderPlayTestSubsystem::LoseHQWhileHeld()
{
	// The intro and the film of the test map have the screen first.
	constexpr double LongestWaitSeconds = 45.0;
	// Longer than the test, so only the loss can end it.
	constexpr float HoldSeconds = 60.f;
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	FWorldBuilderPlayerScreen& Screen = Mission->GetScreen();
	const bool bIsFilm = Screen.GetIsHoldingView();
	if (Mission->GetHasPlayedIntro() && not bIsFilm)
	{
		Screen.HoldView(*GetWorld(), HoldSeconds);
	}
	const bool bIsHeldByTest = Screen.GetIsHoldingView() && not bIsFilm;
	if (not bIsHeldByTest && FPlatformTime::Seconds() - M_MatchStartSeconds < LongestWaitSeconds)
	{
		return;
	}
	M_TargetsDestroyedSeconds = FPlatformTime::Seconds();
	Check(Screen.GetIsHoldingView(), TEXT("camera_is_held"));
	AActor* const HQ = EnemyMissionPlayers::LivingHQ(this, WorldBuilderPlayTestPrivate::HumanPlayer);
	Check(IsValid(HQ), TEXT("headquarters_found"));
	if (IsValid(HQ))
	{
		WorldBuilderTestChecks::DestroyUnit(*HQ);
	}
}

void UWorldBuilderPlayTestSubsystem::CheckIntro()
{
	const TSharedPtr<FWorldBuilderDocument> Document = LoadTestMap();
	constexpr int32 Intro = 0;
	const int32 Shots = WorldBuilderShots::ListFlight(Document->Mission.Shots, Intro).Num();
	Check(Shots > 0 && M_SeenShots.Num() == Shots, TEXT("intro_shows_every_shot"), FString::Printf(TEXT("%d of %d"), M_SeenShots.Num(), Shots));
	Check(bM_HasIntroWaited && GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>()->GetHasPlayedIntro(),
	      TEXT("mission_waits_for_the_intro"));
	Check(bM_HasSeenFilmLight, TEXT("intro_changes_the_light"));
	Check(bM_HasHeardOwnSound, TEXT("intro_plays_an_imported_sound"));
	constexpr bool bOnlyOwn = true;
	const int32 StillHeard = WorldBuilderTestChecks::CountSoundsInMixer(*GetWorld(), bOnlyOwn).Get(0);
	Check(StillHeard == 0, TEXT("sounds_end_with_the_intro"), FString::FromInt(StillHeard));
	Check(not GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetMapLook().GetHasFilmLighting(), TEXT("light_comes_back_after_the_intro"));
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
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	for (int32 Index = 0; Index < Triggers.Num(); ++Index)
	{
		const bool bMustHappen = WorldBuilderPlayTestPrivate::GetHappensWithoutPlayer(Triggers[Index]);
		const int32 Runs = Mission->CountTriggerRuns(Index);
		Check(WorldBuilderPlayTestPrivate::GetIsRightCount(Triggers[Index], bMustHappen, Runs), TEXT("trigger_happens_in_time"), FString::Printf(TEXT("%d ran %d times"), Index, Runs));
	}
	CheckTrap(*Document);
	CheckFieldTest(*Document);
	CheckAtmosphere(*Document);
	CheckFilms(*Document);
	CheckPlaces(*Document);
	CheckValues(*Document);
	CheckFlow(*Document);
	CheckOrders(*Document);
	CheckEvents(*Document);
	CheckNothingSkipped(*Document);
	Check(bM_HasSeenMessage, TEXT("trigger_shows_its_message"), M_MessageSeen);
	Check(bM_HasSeenReveal, TEXT("trigger_reveals_its_region"));
	const FWorldBuilderPlayerRules& Rules = Document->Mission.PlayerRules;
	const int32 Gift = WorldBuilderTriggerTestParts::FindAction(Triggers[0], EWorldBuilderStatementKind::GiveResource).Amount;
	CheckGift(ERTSResourceType::Resource_Radixite, Rules.Radixite, Gift);
	const int32 Repeating = Triggers.IndexOfByPredicate(&WorldBuilderPlayTestPrivate::GetComesBack);
	Check(Repeating != INDEX_NONE, TEXT("mission_has_a_trigger_that_repeats"));
	if (Repeating != INDEX_NONE)
	{
		// The latest run may still wait before its gift.
		const int32 Gifts = Mission->CountTriggerRuns(Repeating) - 1;
		const int32 Each = WorldBuilderTriggerTestParts::FindAction(Triggers[Repeating], EWorldBuilderStatementKind::GiveResource).Amount;
		CheckGift(ERTSResourceType::Resource_VehicleParts, Rules.VehicleParts, Gifts * Each);
	}
}

void UWorldBuilderPlayTestSubsystem::CheckTrap(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderEditorTestPlaces;
	Check(WorldBuilderVariables::Find(Document.Mission.Variables, TrapVariable) != nullptr, TEXT("mission_has_a_variable"));
	// Only right when the If took its Then, the trap destroyed what came in, and the region was empty after that.
	const int32 Points = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>()->GetVariable(TrapVariable);
	Check(Points == TrapPoints, TEXT("trap_destroys_the_unit_that_set_it_off"), FString::Printf(TEXT("%d of %d"), Points, TrapPoints));
	Check(bM_HasSeenVariable, TEXT("message_shows_the_variable"));
}

void UWorldBuilderPlayTestSubsystem::WatchFieldTest()
{
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const TArray<FWorldBuilderTrigger>& Triggers = M_WatchedMap->Mission.Triggers;
	const int32 Orders = Triggers.IndexOfByPredicate(WorldBuilderPlayTestPrivate::GetIsFieldTest);
	if (Orders == INDEX_NONE || Mission->CountTriggerRuns(Orders) == 0)
	{
		return;
	}
	bM_HasSeenCountdown |= Mission->GetScreen().GetHasCountdown();
	bM_HasSeenBlockedPlanes |= not WorldBuilderPlayTestPrivate::GetCanTrainPlanes(*GetWorld());
	const int32 Planes = Triggers.IndexOfByPredicate([](const FWorldBuilderTrigger& Each)
	{
		return WorldBuilderPlayTestPrivate::GetIsFieldTest(Each) && Each.Name.EndsWith(WorldBuilderEditorTestPlaces::PlanesTestName);
	});
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(GetWorld());
	if (bM_WereDownInDropZone || Planes == INDEX_NONE || Mission->CountTriggerRuns(Planes) == 0 || not IsValid(Units))
	{
		return;
	}
	constexpr double DropZoneCm = 3000.0;
	bM_WereDownInDropZone = Units->GetSquadUnitsOfPlayer(WorldBuilderPlayTestPrivate::HumanPlayer).ContainsByPredicate([](ASquadUnit* const Soldier)
	{
		return WorldBuilderUnitRules::GetIsOnMap(Soldier)
			&& FVector2D::Distance(FVector2D(Soldier->GetActorLocation()), WorldBuilderEditorTestPlaces::DropPlace) < DropZoneCm;
	});
}

void UWorldBuilderPlayTestSubsystem::CheckFieldTest(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderEditorTestPlaces;
	using namespace WorldBuilderPlayTestPrivate;
	constexpr double DigRadiusCm = 1500.0;
	constexpr double GiftRadiusCm = 6000.0;
	Check(Document.Mission.Triggers.ContainsByPredicate(GetIsFieldTest), TEXT("mission_has_a_field_test"));
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const int32 Points = Mission->GetVariable(FieldVariable);
	Check((Points & PointsForStrike) != 0, TEXT("strike_hits_and_health_is_measured"), FString::FromInt(Points));
	Check((Points & PointsForRetreat) != 0, TEXT("units_retreat"), FString::FromInt(Points));
	Check((Points & PointsForPit) != 0, TEXT("dug_in_units_follow_orders"), FString::FromInt(Points));
	Check((Points & PointsForPlanes) != 0, TEXT("units_are_flown_in"), FString::FromInt(Points));
	Check(bM_WereDownInDropZone.Get(false), TEXT("flown_in_units_count_when_they_are_down"));
	Check((Points & PointsForUnits) != 0, TEXT("units_are_counted"), FString::FromInt(Points));
	Check(bM_HasSeenCountdown && not Mission->GetScreen().GetHasCountdown(), TEXT("countdown_comes_and_goes"));
	const bool bCanTrainGuns = GetCanTrain(*GetWorld(), EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PaK38));
	Check(bM_HasSeenBlockedPlanes && GetCanTrainPlanes(*GetWorld()) && not bCanTrainGuns, TEXT("units_are_blocked_and_allowed"));
	const auto GetIsNear = [](const AActor& Actor, const FVector2D& Place, const double RadiusCm)
	{
		return FRTSPlayers::GetOwningPlayerOfActor(&Actor) == HumanPlayer
			&& FVector2D::Distance(FVector2D(Actor.GetActorLocation()), Place) < RadiusCm;
	};
	int32 DugIn = 0;
	for (TActorIterator<ATankMaster> Tank(GetWorld()); Tank; ++Tank)
	{
		const UDigInComponent* const Digger = Tank->FindComponentByClass<UDigInComponent>();
		DugIn += IsValid(Digger) && Digger->GetIsDiggingInOrDugIn() && GetIsNear(**Tank, DigPlace, DigRadiusCm) ? 1 : 0;
	}
	Check(DugIn == 1, TEXT("unit_digs_in"), FString::FromInt(DugIn));
	int32 Gifts = 0;
	for (TActorIterator<ANomadicVehicle> Truck(GetWorld()); Truck; ++Truck)
	{
		Gifts += GetIsNear(**Truck, GiftPlace, GiftRadiusCm) ? 1 : 0;
	}
	Check(Gifts == 1, TEXT("building_is_delivered"), FString::FromInt(Gifts));
}

void UWorldBuilderPlayTestSubsystem::CheckGift(const ERTSResourceType Resource, const int32 AtStart, const int32 Gift)
{
	const UPlayerResourceManager* const Wallet = FRTS_Statics::GetPlayerResourceManager(this);
	const int32 Amount = IsValid(Wallet) ? Wallet->GetResourceAmount(Resource) : 0;
	const int32 Storage = IsValid(Wallet) ? Wallet->GetResourceStorage(Resource) : 0;
	const int32 Expected = FMath::Min(Storage, AtStart + Gift);
	Check(Amount >= Expected && Expected > AtStart, TEXT("trigger_gives_resources"),
	      FString::Printf(TEXT("%d of %d, storage %d"), Amount, Expected, Storage));
}

void UWorldBuilderPlayTestSubsystem::KeepPlayerAlive()
{
	// Nobody defends the base in this test, and the enemy waves would decide how the match ends.
	constexpr float SturdyHealth = 1.0e7f;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	TArray<AActor*> Kept = {EnemyMissionPlayers::LivingHQ(this, WorldBuilderPlayTestPrivate::HumanPlayer)};
	for (int32 Index = 0; M_WatchedMap.IsValid() && Index < M_WatchedMap->Mission.Objectives.Num(); ++Index)
	{
		const FWorldBuilderObjective& Objective = M_WatchedMap->Mission.Objectives[Index];
		for (const int32 Key : Objective.Kind == EWorldBuilderObjectiveKind::Protect ? Objective.Targets : TArray<int32>())
		{
			Kept.Append(Mission->GetActors(Key));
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

void UWorldBuilderPlayTestSubsystem::CheckObjectivesAtEnd()
{
	const bool bMustLose = WorldBuilderPlayTestPrivate::GetMustLose();
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const int32 Expected = LoadTestMap()->Mission.Objectives.Num();
	const FString Details = FString::JoinBy(Mission->GetObjectivesLeft(), TEXT(" "), [](const int32 Each) { return FString::FromInt(Each); });
	Check(bMustLose ? Mission->GetObjectivesLeft().Contains(FWorldBuilderObjectiveProgress::Lost)
		      : Mission->GetCompletedObjectives() == Expected,
	      bMustLose ? TEXT("protected_force_is_lost") : TEXT("objectives_completed"), Details);
	const int32 AllTriggers = LoadTestMap()->Mission.Triggers.Num();
	Check(bMustLose || Mission->CountHappenedTriggers() == AllTriggers, TEXT("every_trigger_happened"),
	      FString::Printf(TEXT("%d of %d"), Mission->CountHappenedTriggers(), AllTriggers));
}

void UWorldBuilderPlayTestSubsystem::CheckEnd()
{
	const bool bMustLose = WorldBuilderPlayTestPrivate::GetMustLose();
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (WorldBuilderPlayTestPrivate::GetMustLoseHeld())
	{
		Check(not Mission->GetScreen().GetIsHoldingView() && GetWorld()->IsPaused(), TEXT("defeat_ends_the_hold_and_pauses"));
	}
	else if (WorldBuilderPlayTestPrivate::GetMustLoseHQ())
	{
		Check(Mission->GetIntroShot() == INDEX_NONE && GetWorld()->IsPaused(), TEXT("defeat_ends_the_intro_and_pauses"));
	}
	else
	{
		CheckObjectivesAtEnd();
	}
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
	if (WorldBuilderPlayTestPrivate::GetIsMissionTest())
	{
		CheckEndWords();
	}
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
