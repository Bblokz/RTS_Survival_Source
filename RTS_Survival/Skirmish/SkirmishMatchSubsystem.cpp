// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishMatchSubsystem.h"

#include "EngineUtils.h"
// The enemy controller headers are not self-contained: these engine types must come first when this file compiles alone.
#include "AI/Navigation/NavigationTypes.h"
#include "Engine/World.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.h"
#include "SkirmishMapDefinition.h"
#include "SkirmishOutcomeSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishMatch, Log, All);

namespace SkirmishMatchConstants
{
	constexpr double GroundTraceHalfHeight = 60000.0;
	// Lift of the AI base anchor above the ground, as the map tools place the controllers.
	constexpr double ControllerLift = 50.0;
	// Player start actors stand a little above the ground, as the map tools place them.
	constexpr double PlayerStartLift = 100.0;
	// How far a spawned AI controller may stand from its start before the spawn is reported as wrong.
	constexpr double ControllerPlacementTolerance = 100.0;
}

namespace
{
	/**
	 * @brief A placed controller took its player's slot in the controller registry when it initialised its components,
	 * long before BeginPlay. The match controllers register inside FinishSpawning and are refused while a slot is
	 * taken, so the placed ones must give theirs up before any match controller spawns.
	 * @param World The match world.
	 * @param PlacedControllers The controllers the map placed; they stay valid as spawn templates.
	 */
	void ReleasePlacedControllerSlots(const UWorld& World, const TArray<ASkirmishEnemyController*>& PlacedControllers)
	{
		UEnemyControllerSubsystem* const ControllerRegistry = World.GetSubsystem<UEnemyControllerSubsystem>();
		if (not IsValid(ControllerRegistry))
		{
			RTSFunctionLibrary::ReportError(TEXT("Skirmish match: no enemy controller registry to free the placed controllers' slots."));
			return;
		}
		for (const ASkirmishEnemyController* PlacedController : PlacedControllers)
		{
			ControllerRegistry->ClearEnemyController(PlacedController);
		}
	}

	/** Units find their side's AI through the registry: a match controller missing there commands nothing. */
	void ReportIfControllerNotRegistered(const UWorld& World, const ASkirmishEnemyController& Controller, const int32 Player)
	{
		const UEnemyControllerSubsystem* const ControllerRegistry = World.GetSubsystem<UEnemyControllerSubsystem>();
		if (IsValid(ControllerRegistry) && ControllerRegistry->GetEnemyControllerForPlayer(Player) == &Controller)
		{
			return;
		}
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("Skirmish match: the AI controller of player %d (%s) is not the registered controller of that player; its units cannot report back to it."),
			Player, *Controller.GetName()));
	}
}

bool USkirmishMatchSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

const FSkirmishMatchSetup* USkirmishMatchSubsystem::GetSetupForThisWorld() const
{
	const UWorld* World = GetWorld();
	const URTSGameInstance* GameInstance = World ? World->GetGameInstance<URTSGameInstance>() : nullptr;
	// Two people can play on the same map; that match has a setup of its own.
	const bool bIsForTwo = World && World->URL.HasOption(TEXT("RTSCoop"));
	if (not GameInstance || bIsForTwo || not GameInstance->GetHasActiveSkirmishMatch())
	{
		return nullptr;
	}
	const FSkirmishMatchSetup& Setup = GameInstance->GetSkirmishMatchSetup();
	const FString WorldShortName = FPackageName::GetShortName(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()));
	return WorldShortName.Equals(FPackageName::GetShortName(Setup.MapPackageName), ESearchCase::IgnoreCase)
		       ? &Setup
		       : nullptr;
}

void USkirmishMatchSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (const FSkirmishMatchSetup* Setup = GetSetupForThisWorld())
	{
		ApplySetup(*Setup);
	}
}

void USkirmishMatchSubsystem::ApplySetup(const FSkirmishMatchSetup& Setup)
{
	M_Map = Setup.MapDefinition.LoadSynchronous();
	if (not IsValid(M_Map))
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish match: the setup's map definition did not load."));
		return;
	}
	FText Error;
	if (not Setup.Resolve(M_Map->StartPositions.Num(), M_Players, Error))
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish match: setup does not resolve: ") + Error.ToString());
		return;
	}
	bM_IsApplied = true;
	ApplyTeams();
	MoveHumanStart();
	if (M_Map->GetUsesSkirmishAI())
	{
		StartSkirmishAI();
	}
	UE_LOG(LogSkirmishMatch, Display, TEXT("RTS_SKIRMISH_MATCH applied map=%s match=%s players=%d"),
	       *GetNameSafe(M_Map), *FSkirmishMatchSetup::GetMatchLabel(M_Players).ToString(), M_Players.Num());
}

void USkirmishMatchSubsystem::ShareStarts(USkirmishMapDefinition& Map, const TArray<FSkirmishResolvedPlayer>& Players)
{
	const bool bIsComplete = Players.Num() > 0 && not Players.ContainsByPredicate([&Map](const FSkirmishResolvedPlayer& Player)
	{
		return not Map.StartPositions.IsValidIndex(Player.StartPosition);
	});
	if (bM_IsApplied || not bIsComplete)
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish match: the shared starts do not fit this match."));
		return;
	}
	M_Map = &Map;
	M_Players = Players;
	M_HumanStartLocation = GetGroundLocation(Players[0].StartPosition);
	bM_IsApplied = true;
}

bool USkirmishMatchSubsystem::StartSharedAI()
{
	if (not bM_IsApplied || not IsValid(M_Map))
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish match: the AI players have no shared starts."));
		return false;
	}
	ReplaceAIControllers();
	const UEnemyControllerSubsystem* const Registry = GetWorld()->GetSubsystem<UEnemyControllerSubsystem>();
	return not M_Players.ContainsByPredicate([Registry](const FSkirmishResolvedPlayer& Player)
	{
		return not Player.bIsHuman
			&& (not IsValid(Registry) || not IsValid(Registry->GetEnemyControllerForPlayer(Player.Player)));
	});
}

void USkirmishMatchSubsystem::StartSkirmishAI()
{
	ReplaceAIControllers();
	if (USkirmishOutcomeSubsystem* Outcome = GetWorld()->GetSubsystem<USkirmishOutcomeSubsystem>())
	{
		Outcome->StartWatchingResolvedPlayers(M_Players);
	}
}

void USkirmishMatchSubsystem::ApplyTeams() const
{
	for (const FSkirmishResolvedPlayer& Player : M_Players)
	{
		FRTSPlayers::SetPlayerTeam(Player.Player, Player.RelationTeam);
	}
}

TArray<FVector> USkirmishMatchSubsystem::GetStartLocationsToSearch(const int32 Player) const
{
	TArray<FVector> Locations;
	if (not bM_IsApplied || not IsValid(M_Map))
	{
		return Locations;
	}
	const FSkirmishResolvedPlayer* Searcher = M_Players.FindByPredicate([Player](const FSkirmishResolvedPlayer& Each)
	{
		return Each.Player == Player;
	});
	for (int32 StartPosition = 0; StartPosition < M_Map->GetMaxPlayers(); ++StartPosition)
	{
		const FSkirmishResolvedPlayer* Owner = M_Players.FindByPredicate(
			[StartPosition](const FSkirmishResolvedPlayer& Each)
			{
				return Each.StartPosition == StartPosition;
			});
		const bool bOwnOrAllied = Owner && Searcher && Owner->RelationTeam == Searcher->RelationTeam;
		if (not bOwnOrAllied)
		{
			Locations.Add(GetGroundLocation(StartPosition));
		}
	}
	return Locations;
}

bool USkirmishMatchSubsystem::TryGetPlayerStartLocation(const int32 Player, FVector& OutLocation) const
{
	if (not bM_IsApplied || not IsValid(M_Map))
	{
		return false;
	}
	const FSkirmishResolvedPlayer* Found = M_Players.FindByPredicate([Player](const FSkirmishResolvedPlayer& Each)
	{
		return Each.Player == Player;
	});
	if (not Found || not M_Map->StartPositions.IsValidIndex(Found->StartPosition))
	{
		return false;
	}
	OutLocation = GetGroundLocation(Found->StartPosition);
	return true;
}

FVector USkirmishMatchSubsystem::GetGroundLocation(const int32 StartPosition) const
{
	const FVector Authored = M_Map->StartPositions[StartPosition].Location;
	FHitResult Hit;
	const FVector Up(0.0, 0.0, SkirmishMatchConstants::GroundTraceHalfHeight);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Authored + Up, Authored - Up, COLLISION_TRACE_LANDSCAPE))
	{
		return Hit.ImpactPoint;
	}
	return Authored;
}

void USkirmishMatchSubsystem::MoveHumanStart()
{
	const FSkirmishResolvedPlayer* Human = M_Players.FindByPredicate([](const FSkirmishResolvedPlayer& Player)
	{
		return Player.bIsHuman;
	});
	if (not Human)
	{
		return;
	}
	const FSkirmishStartPosition& Start = M_Map->StartPositions[Human->StartPosition];
	M_HumanStartLocation = GetGroundLocation(Human->StartPosition);
	M_HumanMiniMapDirection = Start.MiniMapDirection;
	// Off-map audio and tests read the player start; the camera pawn already spawned at the old one, but the
	// controller focuses the camera on the spawn center (TryGetHumanStart) when it initializes.
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		// Player starts are static; they only move once made movable.
		if (USceneComponent* Root = It->GetRootComponent())
		{
			Root->SetMobility(EComponentMobility::Movable);
		}
		It->SetActorLocation(M_HumanStartLocation + FVector(0.0, 0.0, SkirmishMatchConstants::PlayerStartLift),
		                     false, nullptr, ETeleportType::TeleportPhysics);
		It->SetActorRotation(FRotator(0.0, Start.Yaw, 0.0));
	}
	UE_LOG(LogSkirmishMatch, Display, TEXT("RTS_SKIRMISH_MATCH human player=1 start=%d at=(%.0f,%.0f,%.0f) team=%d"),
	       Human->StartPosition, M_HumanStartLocation.X, M_HumanStartLocation.Y, M_HumanStartLocation.Z,
	       Human->RelationTeam);
}

UClass* USkirmishMatchSubsystem::ChooseAIControllerClass(const TArray<ASkirmishEnemyController*>& PlacedControllers) const
{
	if (UClass* FromDefinition = M_Map->AIControllerClass.LoadSynchronous())
	{
		return FromDefinition;
	}
	for (const ASkirmishEnemyController* Placed : PlacedControllers)
	{
		if (IsValid(Placed))
		{
			return Placed->GetClass();
		}
	}
	return ASkirmishEnemyController::StaticClass();
}

void USkirmishMatchSubsystem::ReplaceAIControllers()
{
	TArray<ASkirmishEnemyController*> Placed;
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		Placed.Add(*It);
	}
	UClass* ControllerClass = ChooseAIControllerClass(Placed);
	// A placed controller of that class is the spawn template: what the map set on it (training, mission settings,
	// and its decision tree when it keeps an authored one) carries over to every AI of the match. Otherwise each AI
	// builds its decision tree from its personality.
	ASkirmishEnemyController* const* TemplatePtr = Placed.FindByPredicate(
		[ControllerClass](const ASkirmishEnemyController* Controller)
	{
		return IsValid(Controller) && Controller->GetClass() == ControllerClass;
	});
	ASkirmishEnemyController* Template = TemplatePtr ? *TemplatePtr : nullptr;
	ReleasePlacedControllerSlots(*GetWorld(), Placed);
	for (const FSkirmishResolvedPlayer& Player : M_Players)
	{
		if (Player.bIsHuman)
		{
			continue;
		}
		const FSkirmishStartPosition& Start = M_Map->StartPositions[Player.StartPosition];
		const FVector Location = GetGroundLocation(Player.StartPosition) +
			FVector(0.0, 0.0, SkirmishMatchConstants::ControllerLift);
		const FTransform Transform(FRotator(0.0, Start.Yaw, 0.0), Location);
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.Template = Template;
		SpawnParameters.bDeferConstruction = true;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// A template's root keeps the placed controller's world transform as its relative transform, and the engine
		// multiplies that with the spawn transform: an AI starting opposite its placed controller (yaw 180) landed
		// at the map centre and built its base there. The spawn transform must replace the template's.
		SpawnParameters.TransformScaleMethod = ESpawnActorScaleMethod::OverrideRootScale;
		ASkirmishEnemyController* Controller = GetWorld()->SpawnActor<ASkirmishEnemyController>(
			ControllerClass, Transform, SpawnParameters);
		if (not IsValid(Controller))
		{
			RTSFunctionLibrary::ReportError(FString::Printf(
				TEXT("Skirmish match: could not spawn the AI controller for player %d."), Player.Player));
			continue;
		}
		Controller->ConfigureSkirmishPlayer(Player.Player, Player.bStrikeDivision, Player.Personality, Player.BuildFocus,
		                                    Player.EnemyDirector, Player.bUsesShieldRails);
		// Before FinishSpawning: BeginPlay runs inside it and the base planners read the actor location there.
		Controller->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
		Controller->FinishSpawning(Transform, false, nullptr, ESpawnActorScaleMethod::OverrideRootScale);
		ReportIfControllerNotRegistered(*GetWorld(), *Controller, Player.Player);
		const FVector Actual = Controller->GetActorLocation();
		if (FVector::Dist(Actual, Location) > SkirmishMatchConstants::ControllerPlacementTolerance)
		{
			RTSFunctionLibrary::ReportError(FString::Printf(
				TEXT("Skirmish match: AI player %d controller stands at (%.0f,%.0f,%.0f), not at its start (%.0f,%.0f,%.0f)."),
				Player.Player, Actual.X, Actual.Y, Actual.Z, Location.X, Location.Y, Location.Z));
		}
		UE_LOG(LogSkirmishMatch, Display,
		       TEXT("RTS_SKIRMISH_MATCH ai player=%d start=%d at=(%.0f,%.0f,%.0f) actual=(%.0f,%.0f,%.0f) yaw=%.0f template=%s team=%d strike=%d director=%s personality=%s focus=%s class=%s"),
		       Player.Player, Player.StartPosition, Location.X, Location.Y, Location.Z, Actual.X, Actual.Y, Actual.Z,
		       Start.Yaw, Template ? *Template->GetActorLocation().ToCompactString() : TEXT("none"), Player.RelationTeam,
		       Player.bStrikeDivision ? 1 : 0,
		       *StaticEnum<EEnemyDirector>()->GetNameStringByValue(static_cast<int64>(Player.EnemyDirector)),
		       *StaticEnum<ESkirmishPersonality>()->GetNameStringByValue(static_cast<int64>(Player.Personality)),
		       *StaticEnum<ESkirmishBuildFocus>()->GetNameStringByValue(static_cast<int64>(Player.BuildFocus)),
		       *ControllerClass->GetName());
	}
	// The placed controllers gave up their registry slots above and have not begun play; the template is no longer
	// needed once every AI has spawned.
	for (ASkirmishEnemyController* Controller : Placed)
	{
		UE_LOG(LogSkirmishMatch, Display, TEXT("RTS_SKIRMISH_MATCH removed placed controller %s (player %d)%s"),
		       *Controller->GetName(), Controller->GetControlledPlayer(),
		       Controller == Template ? TEXT(" after using it as the spawn template") : TEXT(""));
		Controller->Destroy();
	}
}

bool USkirmishMatchSubsystem::TryGetHumanStart(const UObject* WorldContextObject, FVector& InOutLocation,
                                               EMiniMapStartDirection& InOutDirection)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const USkirmishMatchSubsystem* Subsystem = World ? World->GetSubsystem<USkirmishMatchSubsystem>() : nullptr;
	if (not Subsystem || not Subsystem->bM_IsApplied)
	{
		return false;
	}
	InOutLocation = Subsystem->M_HumanStartLocation;
	if (Subsystem->M_HumanMiniMapDirection != EMiniMapStartDirection::None)
	{
		InOutDirection = Subsystem->M_HumanMiniMapDirection;
	}
	return true;
}
