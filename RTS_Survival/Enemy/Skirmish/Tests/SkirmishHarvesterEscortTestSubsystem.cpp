// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishHarvesterEscortTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Skirmish/HarvesterEscort/SkirmishHarvesterEscortComponent.h"
#include "RTS_Survival/Enemy/Skirmish/HarvesterEscort/SkirmishHarvesterEscortData.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#endif

bool USkirmishHarvesterEscortTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishHarvesterEscort"));
#else
	return false;
#endif
}

TStatId USkirmishHarvesterEscortTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishHarvesterEscortTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishHarvesterEscortFixture
{
	constexpr int32 SovietPlayer = 3;
	constexpr int32 TestTeam = 1;
	constexpr int32 HarvesterSpawnId = 1;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 30.0;
	// Real seconds per phase; the game runs TimeDilation times faster.
	constexpr double PhaseTimeout = 150.0;
	constexpr double StatusInterval = 15.0;
	constexpr float TimeDilation = 3.f;
	// Game seconds: the replacement escort comes this long after the first one is killed.
	constexpr float TestRedropDelay = 5.f;
	// Game seconds the harvester drives towards one route point before the next is ordered anyway.
	constexpr double RoutePointGameSeconds = 45.0;
	// Game seconds the harvester stands at a route point before the escort's distance counts as settled.
	constexpr double SettleGameSeconds = 14.0;
	constexpr float ArrivedDistance = 500.f;
	// Settled escorts stand within this many follow distances of their harvester.
	constexpr float SettledFollowFactor = 2.4f;
	// While driving the escort may trail by up to the leash plus this.
	constexpr float FollowLeashMargin = 1500.f;
	constexpr float KillDamage = 10000000.f;
	const FVector BaseLocation(12796, -15808, 0);
	const FVector HarvesterOffset(-2500, 2500, 0);
	const TArray<FVector> RouteOffsets = {FVector(-6500, 2500, 0), FVector(-6500, 7000, 0), FVector(-2000, 7000, 0)};

	bool TryLocateGround(const UWorld& World, const FVector& Position, FVector& Ground)
	{
		const FVector VerticalTrace(0, 0, 50000);
		FHitResult Hit;
		if (not World.LineTraceSingleByChannel(Hit, Position + VerticalTrace, Position - VerticalTrace,
		                                     COLLISION_TRACE_LANDSCAPE))
		{
			return false;
		}
		Ground = Hit.ImpactPoint;
		return true;
	}

	bool TryProject(const UWorld& World, const FVector& Point, FVector& OutPoint)
	{
		const UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Projected;
		if (not IsValid(NavSystem) || not NavSystem->ProjectPointToNavigation(Point, Projected, FVector(800, 800, 2000)))
		{
			return false;
		}
		OutPoint = Projected.Location;
		return true;
	}

	void UnpauseGame(ACPPController& Player)
	{
		if (UPlayerStartGameControl* Start = Player.FindComponentByClass<UPlayerStartGameControl>();
			IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
		}
		if (Player.GetIsGameOnPause())
		{
			Player.PauseAndLockGame(false);
			Player.PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}
}
#endif

void USkirmishHarvesterEscortTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishHarvesterEscortFixture;
	if (bM_Finished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_FirstTickTime == 0.0)
	{
		M_FirstTickTime = Now;
	}
	if (Now - M_FirstTickTime < ReadinessDelay)
	{
		return;
	}
	if (M_ScenarioStartTime == 0.0)
	{
		if (not GetWorld()->GetMapName().EndsWith(TEXT("RTS_ToCopySmall")))
		{
			Finish(false, TEXT("requires_RTS_ToCopySmall"));
			return;
		}
		if (not IsValid(GetWorld()->GetFirstPlayerController()) || not IsValid(FRTS_Statics::GetAsyncSpawner(this)))
		{
			if (Now - M_FirstTickTime > StartTimeout)
			{
				Finish(false, TEXT("player_controller_or_spawner_unavailable"));
			}
			return;
		}
		if (not StartScenario())
		{
			Finish(false, TEXT("fixture_setup_failed"));
			return;
		}
		M_ScenarioStartTime = Now;
		SetPhase(EPhase::WaitHarvester, Now);
	}
	if (Now - M_PhaseStartTime > PhaseTimeout)
	{
		Finish(false, TEXT("phase_timeout"));
		return;
	}
	switch (M_Phase)
	{
	case EPhase::WaitHarvester:
		TickWaitHarvester(Now);
		break;
	case EPhase::WaitEscort:
		TickWaitEscort(Now);
		break;
	case EPhase::Follow:
		TickFollow(Now);
		break;
	case EPhase::WaitReplacement:
		TickWaitReplacement(Now);
		break;
	case EPhase::WaitRelease:
		TickWaitRelease(Now);
		break;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishHarvesterEscortTestSubsystem::StartScenario()
{
	using namespace SkirmishHarvesterEscortFixture;
	UWorld& World = *GetWorld();
	ACPPController* Player = Cast<ACPPController>(World.GetFirstPlayerController());
	if (not IsValid(Player) || not TryLocateGround(World, BaseLocation, M_BaseAnchor))
	{
		return false;
	}
	UnpauseGame(*Player);
	// No combat: every player on one team.
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, TestTeam);
	}
	const FTransform Transform(FRotator::ZeroRotator, M_BaseAnchor);
	ASkirmishEnemyController* Controller = World.SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		return false;
	}
	Controller->ConfigureSkirmishPlayer(SovietPlayer, false, ESkirmishPersonality::Balanced,
	                                    ESkirmishBuildFocus::Normal);
	Controller->FinishSpawning(Transform);
	M_Controller = Controller;
	USkirmishHarvesterEscortComponent* Escorts = GetEscortComponent();
	if (not IsValid(Escorts) || not IsValid(Escorts->GetEscortData()))
	{
		UE_LOG(LogTemp, Error, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT no escort component or data asset"));
		return false;
	}
	Escorts->SetTestRedropDelay(TestRedropDelay);
	if (not CheckSpawnerRows())
	{
		return false;
	}
	EnemyPlacement::TryGetGameDifficulty(this, M_Difficulty);
	for (const FVector& Offset : RouteOffsets)
	{
		FVector Point;
		if (not TryProject(World, M_BaseAnchor + Offset, Point))
		{
			UE_LOG(LogTemp, Error, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT route point off the navmesh %s"),
			       *(M_BaseAnchor + Offset).ToCompactString());
			return false;
		}
		M_Route.Add(Point);
	}
	FVector HarvesterSpot;
	if (not TryProject(World, M_BaseAnchor + HarvesterOffset, HarvesterSpot))
	{
		return false;
	}
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FTrainingOption Option(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_Harvester));
	TWeakObjectPtr<USkirmishHarvesterEscortTestSubsystem> WeakThis(this);
	const bool bStarted = Spawner->AsyncSpawnOptionAtLocation(Option, HarvesterSpot, this, HarvesterSpawnId,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_Harvester = SpawnedActor;
			}
		}, FRotator::ZeroRotator, SovietPlayer);
	if (not bStarted)
	{
		return false;
	}
	UGameplayStatics::SetGlobalTimeDilation(&World, TimeDilation);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT fixture P%d base=%s difficulty=%s"), SovietPlayer,
	       *M_BaseAnchor.ToCompactString(), *UEnum::GetValueAsString(M_Difficulty));
	return true;
}

bool USkirmishHarvesterEscortTestSubsystem::CheckSpawnerRows() const
{
	const USkirmishHarvesterEscortComponent* Escorts = GetEscortComponent();
	const USkirmishHarvesterEscortData* Data = IsValid(Escorts) ? Escorts->GetEscortData() : nullptr;
	const ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Data) || not IsValid(Spawner))
	{
		return false;
	}
	bool bAllRows = true;
	for (const ERTSGameDifficulty Difficulty : {ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal,
	                                            ERTSGameDifficulty::Hard, ERTSGameDifficulty::Brutal,
	                                            ERTSGameDifficulty::Ironman})
	{
		const TArray<ETankSubtype>& Options = Data->GetVehicleOptionsForDifficulty(Difficulty);
		if (Options.IsEmpty())
		{
			UE_LOG(LogTemp, Error, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT empty list %s"),
			       *UEnum::GetValueAsString(Difficulty));
			bAllRows = false;
		}
		for (const ETankSubtype Subtype : Options)
		{
			const bool bHasRow = Spawner->GetHasClassForTrainingOption(
				FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype)));
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT row difficulty=%s vehicle=%s spawnable=%d"),
			       *UEnum::GetValueAsString(Difficulty), *UEnum::GetValueAsString(Subtype), bHasRow);
			bAllRows &= bHasRow;
		}
	}
	return bAllRows;
}

USkirmishHarvesterEscortComponent* USkirmishHarvesterEscortTestSubsystem::GetEscortComponent() const
{
	const ASkirmishEnemyController* Controller = M_Controller.Get();
	return IsValid(Controller) ? Controller->FindComponentByClass<USkirmishHarvesterEscortComponent>() : nullptr;
}

bool USkirmishHarvesterEscortTestSubsystem::GetIsEscortVehicleAllowed(const AActor& Escort) const
{
	const USkirmishHarvesterEscortComponent* Escorts = GetEscortComponent();
	const URTSComponent* RTSComponent = Escort.FindComponentByClass<URTSComponent>();
	if (not IsValid(Escorts) || not IsValid(RTSComponent) || RTSComponent->GetUnitType() != EAllUnitType::UNType_Tank)
	{
		return false;
	}
	const ETankSubtype Subtype = static_cast<ETankSubtype>(RTSComponent->GetUnitSubType());
	return Escorts->GetEscortData()->GetVehicleOptionsForDifficulty(M_Difficulty).Contains(Subtype);
}

void USkirmishHarvesterEscortTestSubsystem::SetPhase(const EPhase Phase, const double Now)
{
	M_Phase = Phase;
	M_PhaseStartTime = Now;
}

void USkirmishHarvesterEscortTestSubsystem::TickWaitHarvester(const double Now)
{
	if (M_Harvester.IsValid())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT harvester %s"), *M_Harvester->GetName());
		SetPhase(EPhase::WaitEscort, Now);
	}
}

void USkirmishHarvesterEscortTestSubsystem::TickWaitEscort(const double Now)
{
	using namespace SkirmishHarvesterEscortFixture;
	const USkirmishHarvesterEscortComponent* Escorts = GetEscortComponent();
	AActor* Escort = Escorts->GetEscortOfHarvester(M_Harvester.Get());
	if (Now >= M_NextStatusTime)
	{
		M_NextStatusTime = Now + StatusInterval;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT waiting pairs=%d drops=%d delivered=%d"),
		       Escorts->GetPairs().Num(), Escorts->GetDropsStarted(), Escorts->GetEscortsDelivered());
	}
	if (not IsValid(Escort))
	{
		return;
	}
	M_FirstEscort = Escort;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT escort %s drops=%d tagged=%d distance=%.0f"),
	       *Escort->GetName(), Escorts->GetDropsStarted(), Escort->ActorHasTag(SkirmishHarvesterEscort::EscortTag),
	       FVector::Dist2D(Escort->GetActorLocation(), M_Harvester->GetActorLocation()));
	if (Escorts->GetDropsStarted() != 1)
	{
		Finish(false, TEXT("more_than_one_drop_for_one_harvester"));
		return;
	}
	if (not GetIsEscortVehicleAllowed(*Escort))
	{
		Finish(false, TEXT("escort_vehicle_not_in_difficulty_list"));
		return;
	}
	if (not Escort->ActorHasTag(SkirmishHarvesterEscort::EscortTag)
		|| not FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(Escort))
	{
		Finish(false, TEXT("escort_not_excluded_from_ai_pools"));
		return;
	}
	SetPhase(EPhase::Follow, Now);
	M_RouteIndex = 0;
	OrderHarvesterToRoutePoint(0);
}

void USkirmishHarvesterEscortTestSubsystem::OrderHarvesterToRoutePoint(const int32 Index)
{
	ICommands* Commands = Cast<ICommands>(M_Harvester.Get());
	if (Commands == nullptr || not M_Route.IsValidIndex(Index))
	{
		return;
	}
	Commands->MoveToLocation(M_Route[Index], true, FRotator::ZeroRotator);
	M_RoutePointOrderedTime = GetWorld()->GetTimeSeconds();
	M_SettledSamples = 0;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT route point %d %s"), Index,
	       *M_Route[Index].ToCompactString());
}

void USkirmishHarvesterEscortTestSubsystem::TickFollow(const double Now)
{
	using namespace SkirmishHarvesterEscortFixture;
	AActor* Harvester = M_Harvester.Get();
	AActor* Escort = M_FirstEscort.Get();
	if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Harvester) || not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Escort))
	{
		Finish(false, TEXT("unit_lost_during_follow"));
		return;
	}
	const USkirmishHarvesterEscortData* Data = GetEscortComponent()->GetEscortData();
	const float Distance = FVector::Dist2D(Escort->GetActorLocation(), Harvester->GetActorLocation());
	M_MaxFollowDistance = FMath::Max(M_MaxFollowDistance, Distance);
	const double GameNow = GetWorld()->GetTimeSeconds();
	const bool bArrived = FVector::Dist2D(Harvester->GetActorLocation(), M_Route[M_RouteIndex]) < ArrivedDistance;
	const bool bGaveUp = GameNow - M_RoutePointOrderedTime > RoutePointGameSeconds;
	if (not bArrived && not bGaveUp)
	{
		return;
	}
	if (bArrived && M_SettledSamples == 0)
	{
		// Restart the clock at arrival; the escort settles from here.
		M_RoutePointOrderedTime = GameNow - RoutePointGameSeconds;
	}
	++M_SettledSamples;
	if (GameNow - M_RoutePointOrderedTime < RoutePointGameSeconds + SettleGameSeconds)
	{
		return;
	}
	M_MaxSettledDistance = FMath::Max(M_MaxSettledDistance, Distance);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT settled point=%d arrived=%d distance=%.0f maxFollow=%.0f"),
	       M_RouteIndex, bArrived, Distance, M_MaxFollowDistance);
	if (M_RouteIndex + 1 < M_Route.Num())
	{
		++M_RouteIndex;
		OrderHarvesterToRoutePoint(M_RouteIndex);
		return;
	}
	if (M_MaxSettledDistance > Data->FollowDistanceCm * SettledFollowFactor)
	{
		Finish(false, TEXT("escort_did_not_stay_beside_harvester"));
		return;
	}
	if (M_MaxFollowDistance > Data->LeashDistanceCm + FollowLeashMargin)
	{
		Finish(false, TEXT("escort_trailed_beyond_leash"));
		return;
	}
	Kill(Escort);
	SetPhase(EPhase::WaitReplacement, Now);
}

void USkirmishHarvesterEscortTestSubsystem::TickWaitReplacement(const double Now)
{
	const USkirmishHarvesterEscortComponent* Escorts = GetEscortComponent();
	AActor* Escort = Escorts->GetEscortOfHarvester(M_Harvester.Get());
	if (not IsValid(Escort) || Escort == M_FirstEscort.Get())
	{
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT replacement %s drops=%d"), *Escort->GetName(),
	       Escorts->GetDropsStarted());
	if (Escorts->GetDropsStarted() != 2 || not GetIsEscortVehicleAllowed(*Escort))
	{
		Finish(false, TEXT("replacement_drop_wrong"));
		return;
	}
	M_LastEscort = Escort;
	Kill(M_Harvester.Get());
	SetPhase(EPhase::WaitRelease, Now);
}

void USkirmishHarvesterEscortTestSubsystem::TickWaitRelease(const double Now)
{
	const USkirmishHarvesterEscortComponent* Escorts = GetEscortComponent();
	AActor* Escort = M_LastEscort.Get();
	if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Escort))
	{
		Finish(false, TEXT("released_escort_died"));
		return;
	}
	if (Escorts->GetEscortsReleased() < 1)
	{
		return;
	}
	if (Escort->ActorHasTag(SkirmishHarvesterEscort::EscortTag) || not Escorts->GetPairs().IsEmpty())
	{
		Finish(false, TEXT("escort_kept_its_tag_or_pair"));
		return;
	}
	Finish(true, TEXT("ok"));
}

void USkirmishHarvesterEscortTestSubsystem::Kill(AActor* Actor) const
{
	using namespace SkirmishHarvesterEscortFixture;
	if (not IsValid(Actor))
	{
		return;
	}
	FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(
		ERTSDamageType::Kinetic, Actor->GetActorLocation());
	Actor->TakeDamage(KillDamage, DamageEvent, nullptr, GetWorld()->GetFirstPlayerController());
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT killed %s"), *Actor->GetName());
}

void USkirmishHarvesterEscortTestSubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	const USkirmishHarvesterEscortComponent* Escorts = GetEscortComponent();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT summary drops=%d delivered=%d released=%d "
		       "maxFollow=%.0f maxSettled=%.0f"), Escorts ? Escorts->GetDropsStarted() : -1,
	       Escorts ? Escorts->GetEscortsDelivered() : -1, Escorts ? Escorts->GetEscortsReleased() : -1,
	       M_MaxFollowDistance, M_MaxSettledDistance);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HARVESTER_ESCORT RESULT %s reason=%s"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
