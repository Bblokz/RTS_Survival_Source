#include "SkirmishOutcomeTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Skirmish/SkirmishOutcomeSubsystem.h"
#include "RTS_Survival/Missions/MissionDebrief/W_MissionEnd.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace SkirmishOutcomeTest
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 SovietPlayer = 3;
	constexpr int32 StrikePlayer = 4;
	// The duel's flat combat field on RTS_ToCopySmall; the map's own player 2 holds the rest.
	const FVector FieldCenter(16796, -15808, 0);
	constexpr double AIOffsetX = 6500;
	const FVector HumanHQOffsets[] = {FVector(0, -9000, 0), FVector(0, 9000, 0), FVector(-12000, 0, 0),
	                                 FVector(12000, 0, 0), FVector(0, -5000, 0)};
	const TCHAR* const HumanHQPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	constexpr float KillDamage = 10000000.f;
	constexpr float TimeDilation = 2.f;

	// Real seconds (the game runs at TimeDilation).
	constexpr double StartDelay = 5;
	constexpr double ArmingLimit = 300;
	constexpr double HoldSeconds = 15;
	constexpr double KnockoutLimit = 40;
	constexpr double ChainLimit = 120;
	constexpr double QuietSeconds = 20;
	constexpr double EndLimit = 40;
	constexpr double AfterEndSeconds = 8;

	bool IsDefeatRun()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishOutcomeDefeat"));
	}

	const TCHAR* StageName(const int32 Stage)
	{
		static const TCHAR* Names[] = {TEXT("waiting"), TEXT("arming"), TEXT("holding"), TEXT("kill_soviet"),
		                               TEXT("soviet_chain"), TEXT("soviet_quiet"), TEXT("kill_strike"),
		                               TEXT("kill_human"), TEXT("after_end")};
		return Stage >= 0 && Stage < UE_ARRAY_COUNT(Names) ? Names[Stage] : TEXT("?");
	}
}
#endif

bool USkirmishOutcomeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishOutcome"));
#else
	return false;
#endif
}

TStatId USkirmishOutcomeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishOutcomeTestSubsystem, STATGROUP_Tickables);
}

void USkirmishOutcomeTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishOutcomeTest;
	if (bM_Finished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_FirstTick == 0)
	{
		M_FirstTick = Now;
	}
	if (Now - M_FirstTick < StartDelay)
	{
		return;
	}
	USkirmishOutcomeSubsystem* Outcome = GetOutcome();
	if (M_Stage == EStage::Waiting)
	{
		if (ACPPController* Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
			Player && Player->GetIsGameOnPause())
		{
			Player->PauseAndLockGame(false);
			Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
		if (not Outcome || not StartScenario())
		{
			Finish(false, TEXT("scenario setup failed"));
			return;
		}
		EnterStage(EStage::Arming, Now);
		return;
	}
	if (Now - M_LastStatusAt >= 10)
	{
		M_LastStatusAt = Now;
		LogStatus();
	}
	const double InStage = Now - M_StageStartedAt;
	const bool bAnyKnockout = Outcome->GetIsPlayerKnockedOut(HumanPlayer) || Outcome->GetIsPlayerKnockedOut(SovietPlayer)
		|| Outcome->GetIsPlayerKnockedOut(StrikePlayer);
	switch (M_Stage)
	{
	case EStage::Arming:
		if (bAnyKnockout)
		{
			Finish(false, TEXT("a player was knocked out while building up"));
			return;
		}
		if (Outcome->GetIsPlayerArmed(HumanPlayer) && Outcome->GetIsPlayerArmed(SovietPlayer)
			&& Outcome->GetIsPlayerArmed(StrikePlayer))
		{
			EnterStage(EStage::Holding, Now);
		}
		else if (InStage > ArmingLimit)
		{
			Finish(false, TEXT("not every player came to own production"));
		}
		return;
	case EStage::Holding:
		if (bAnyKnockout)
		{
			Finish(false, TEXT("a player was knocked out while holding production"));
			return;
		}
		if (InStage > HoldSeconds)
		{
			if (IsDefeatRun())
			{
				SetHumanHQInvulnerable(false);
				EnterStage(EStage::KillHuman, Now);
			}
			else
			{
				EnterStage(EStage::KillSoviet, Now);
			}
		}
		return;
	case EStage::KillSoviet:
		KillProductionOf(SovietPlayer);
		if (Outcome->GetIsPlayerKnockedOut(SovietPlayer))
		{
			if (Outcome->GetOutcome() != ESkirmishOutcome::Running)
			{
				Finish(false, TEXT("the match ended with an enemy still standing"));
				return;
			}
			if (HasControllerFor(SovietPlayer))
			{
				Finish(false, TEXT("the knocked-out Soviet controller still exists"));
				return;
			}
			EnterStage(EStage::SovietChain, Now);
		}
		else if (InStage > KnockoutLimit)
		{
			Finish(false, TEXT("the Soviet AI was not knocked out without production"));
		}
		return;
	case EStage::SovietChain:
		if (not Outcome->GetIsSelfDestructRunning(SovietPlayer)
			&& Outcome->GetLivingOwnedActors(SovietPlayer).Num() == 0)
		{
			EnterStage(EStage::SovietQuiet, Now);
		}
		else if (InStage > ChainLimit)
		{
			Finish(false, TEXT("the Soviet leftovers did not all self-destruct"));
		}
		return;
	case EStage::SovietQuiet:
		if (Outcome->GetLivingOwnedActors(SovietPlayer).Num() > 0 || Outcome->GetProductionAssets(SovietPlayer).Num() > 0)
		{
			Finish(false, TEXT("the knocked-out Soviet player got something new"));
			return;
		}
		if (Outcome->GetOutcome() != ESkirmishOutcome::Running)
		{
			Finish(false, TEXT("the match ended with an enemy still standing"));
			return;
		}
		if (InStage > QuietSeconds)
		{
			EnterStage(EStage::KillStrike, Now);
		}
		return;
	case EStage::KillStrike:
		KillProductionOf(StrikePlayer);
		if (Outcome->GetOutcome() == ESkirmishOutcome::Defeat)
		{
			Finish(false, TEXT("defeat instead of victory"));
			return;
		}
		if (Outcome->GetOutcome() == ESkirmishOutcome::Victory && Outcome->GetEndScreenRequestCount() > 0)
		{
			EnterStage(EStage::AfterEnd, Now);
		}
		else if (InStage > EndLimit)
		{
			Finish(false, TEXT("no victory after the last enemy lost its production"));
		}
		return;
	case EStage::KillHuman:
		KillProductionOf(HumanPlayer);
		if (Outcome->GetOutcome() == ESkirmishOutcome::Victory)
		{
			Finish(false, TEXT("victory instead of defeat"));
			return;
		}
		if (Outcome->GetOutcome() == ESkirmishOutcome::Defeat && Outcome->GetEndScreenRequestCount() > 0)
		{
			if (Outcome->GetIsPlayerKnockedOut(SovietPlayer))
			{
				Finish(false, TEXT("the ally was knocked out too, so the defeat proves nothing"));
				return;
			}
			EnterStage(EStage::AfterEnd, Now);
		}
		else if (InStage > EndLimit)
		{
			Finish(false, TEXT("no defeat after the human lost its production"));
		}
		return;
	case EStage::AfterEnd:
		if (Outcome->GetEndScreenRequestCount() != 1)
		{
			Finish(false, TEXT("the end screen was requested more than once"));
			return;
		}
		if (InStage > AfterEndSeconds)
		{
			const AMissionManager* Missions = FRTS_Statics::GetGameMissionManager(GetWorld());
			const UW_MissionEnd* EndWidget = IsValid(Missions) ? Missions->GetMissionEndWidget() : nullptr;
			if (not IsValid(EndWidget) || not EndWidget->IsInViewport())
			{
				Finish(false, TEXT("no end screen on screen"));
				return;
			}
			const bool bExpectVictory = not IsDefeatRun();
			if ((EndWidget->GetOutcome() == EMissionDebriefOutcome::Victory) != bExpectVictory)
			{
				Finish(false, TEXT("the end screen shows the wrong outcome"));
				return;
			}
			Finish(true, IsDefeatRun() ? TEXT("defeat while the ally stood") : TEXT("knockout, chain, one victory"));
		}
		return;
	default:
		return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
USkirmishOutcomeSubsystem* USkirmishOutcomeTestSubsystem::GetOutcome() const
{
	return GetWorld()->GetSubsystem<USkirmishOutcomeSubsystem>();
}

bool USkirmishOutcomeTestSubsystem::HasControllerFor(const int32 Player) const
{
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && not It->IsActorBeingDestroyed() && It->GetControlledPlayer() == Player)
		{
			return true;
		}
	}
	return false;
}

void USkirmishOutcomeTestSubsystem::EnterStage(const EStage Stage, const double Now)
{
	M_Stage = Stage;
	M_StageStartedAt = Now;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_OUTCOME_TEST stage=%s"),
	       SkirmishOutcomeTest::StageName(static_cast<int32>(Stage)));
	LogStatus();
}

void USkirmishOutcomeTestSubsystem::LogStatus() const
{
	using namespace SkirmishOutcomeTest;
	const USkirmishOutcomeSubsystem* Outcome = GetOutcome();
	if (not Outcome)
	{
		return;
	}
	for (const int32 Player : {HumanPlayer, SovietPlayer, StrikePlayer})
	{
		UE_LOG(LogTemp, Display,
		       TEXT("RTS_SKIRMISH_OUTCOME_TEST P%d armed=%d out=%d production=%d owned=%d chain=%d controller=%d"),
		       Player, Outcome->GetIsPlayerArmed(Player) ? 1 : 0, Outcome->GetIsPlayerKnockedOut(Player) ? 1 : 0,
		       Outcome->GetProductionAssets(Player).Num(), Outcome->GetLivingOwnedActors(Player).Num(),
		       Outcome->GetIsSelfDestructRunning(Player) ? 1 : 0, HasControllerFor(Player) ? 1 : 0);
	}
}

bool USkirmishOutcomeTestSubsystem::StartScenario()
{
	using namespace SkirmishOutcomeTest;
	if (URTSGameInstance* Instance = GetWorld()->GetGameInstance<URTSGameInstance>();
		Instance && not Instance->GetHasPlayerFaction())
	{
		Instance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
	}
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (not Player)
	{
		return false;
	}
	if (auto* Start = Player->FindComponentByClass<UPlayerStartGameControl>(); Start && Start->GetIsWaitingForPlayerToStart())
	{
		Start->PlayerStartedGame();
	}
	const bool bDefeatRun = IsDefeatRun();
	FRTSPlayers::SetPlayerTeam(HumanPlayer, 1);
	FRTSPlayers::SetPlayerTeam(SovietPlayer, bDefeatRun ? 1 : 3);
	FRTSPlayers::SetPlayerTeam(StrikePlayer, 4);
	if (not SpawnAIPlayer(SovietPlayer, false, FieldCenter - FVector(AIOffsetX, 0, 0))
		|| not SpawnAIPlayer(StrikePlayer, true, FieldCenter + FVector(AIOffsetX, 0, 0))
		|| not SpawnHumanHQ(FieldCenter))
	{
		return false;
	}
	TArray<FSkirmishOutcomePlayerSetup> Players;
	Players.Add({HumanPlayer, 1, true});
	Players.Add({SovietPlayer, bDefeatRun ? 1 : 3, false});
	Players.Add({StrikePlayer, 4, false});
	GetOutcome()->StartWatching(Players);
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TimeDilation);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_OUTCOME_TEST started run=%s"), bDefeatRun ? TEXT("defeat") : TEXT("victory"));
	return true;
}

bool USkirmishOutcomeTestSubsystem::SpawnAIPlayer(const int32 Player, const bool bStrikeDivision, const FVector& Anchor)
{
	FHitResult Hit;
	const FVector Trace(0, 0, 50000);
	if (not GetWorld()->LineTraceSingleByChannel(Hit, Anchor + Trace, Anchor - Trace, COLLISION_TRACE_LANDSCAPE)
		|| not SpawnResourceSites(Hit.ImpactPoint))
	{
		return false;
	}
	const FTransform Transform(FRotator::ZeroRotator, Hit.ImpactPoint);
	auto* Controller = GetWorld()->SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not Controller)
	{
		return false;
	}
	Controller->ConfigureSkirmishPlayer(Player, bStrikeDivision, ESkirmishPersonality::Defensive,
	                                    ESkirmishBuildFocus::Normal);
	Controller->FinishSpawning(Transform);
	return true;
}

bool USkirmishOutcomeTestSubsystem::SpawnResourceSites(const FVector& Anchor) const
{
	const TCHAR* Paths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Paths); ++Index)
	{
		const FVector Site = Anchor + FVector(Index == 0 ? -800 : 800, -3200, 0);
		FHitResult Hit;
		const FVector Height(0, 0, 5000);
		UClass* Resource = LoadClass<AActor>(nullptr, Paths[Index]);
		if (not Resource
			|| not GetWorld()->LineTraceSingleByChannel(Hit, Site + Height, Site - Height, COLLISION_TRACE_LANDSCAPE)
			|| not GetWorld()->SpawnActor<AActor>(Resource, Hit.ImpactPoint, FRotator::ZeroRotator))
		{
			return false;
		}
	}
	return true;
}

bool USkirmishOutcomeTestSubsystem::SpawnHumanHQ(const FVector& Center)
{
	using namespace SkirmishOutcomeTest;
	UWorld& World = *GetWorld();
	UClass* HQClass = LoadClass<ANomadicVehicle>(nullptr, HumanHQPath);
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(HQClass) || not IsValid(Navigation))
	{
		return false;
	}
	for (const FVector& Offset : HumanHQOffsets)
	{
		const FVector Position = Center + Offset;
		const FVector Trace(0, 0, 50000);
		FHitResult Hit;
		FNavLocation Projected;
		if (not World.LineTraceSingleByChannel(Hit, Position + Trace, Position - Trace, COLLISION_TRACE_LANDSCAPE)
			|| not Navigation->ProjectPointToNavigation(Hit.ImpactPoint, Projected, FVector(500, 500, 1000)))
		{
			continue;
		}
		const FTransform SpawnTransform(FRotator::ZeroRotator, Hit.ImpactPoint);
		ANomadicVehicle* HQ = World.SpawnActorDeferred<ANomadicVehicle>(
			HQClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(HQ))
		{
			return false;
		}
		// Protected Blueprint setting; set through reflection like a level-placed, already unpacked HQ.
		if (const FBoolProperty* StartAsBuilding = FindFProperty<FBoolProperty>(
			ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding")))
		{
			StartAsBuilding->SetPropertyValue_InContainer(HQ, true);
		}
		HQ->FinishSpawning(SpawnTransform);
		M_HumanHQ = HQ;
		// The map's own player 2 artillery would shell the HQ before the scenario gets to it.
		SetHumanHQInvulnerable(true);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_OUTCOME_TEST human_hq=%s"), *Hit.ImpactPoint.ToCompactString());
		return true;
	}
	return false;
}

void USkirmishOutcomeTestSubsystem::SetHumanHQInvulnerable(const bool bInvulnerable) const
{
	const FBoolProperty* Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(),
	                                                                 TEXT("bIsInvulnerable"));
	ANomadicVehicle* HQ = M_HumanHQ.Get();
	UHealthComponent* Health = IsValid(HQ) ? HQ->GetHealthComponent() : nullptr;
	if (Invulnerable && IsValid(Health))
	{
		Invulnerable->SetPropertyValue_InContainer(Health, bInvulnerable);
	}
}

void USkirmishOutcomeTestSubsystem::KillProductionOf(const int32 Player) const
{
	for (AActor* Actor : GetOutcome()->GetProductionAssets(Player))
	{
		FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(
			ERTSDamageType::Kinetic, Actor->GetActorLocation());
		Actor->TakeDamage(SkirmishOutcomeTest::KillDamage, DamageEvent, nullptr, nullptr);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_OUTCOME_TEST killed P%d %s"), Player, *Actor->GetName());
	}
}

void USkirmishOutcomeTestSubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	LogStatus();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_OUTCOME_TEST RESULT %s reason=%s"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
