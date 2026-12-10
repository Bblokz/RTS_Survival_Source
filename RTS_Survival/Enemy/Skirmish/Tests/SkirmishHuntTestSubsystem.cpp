#include "SkirmishHuntTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace SkirmishHuntTest
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 AIPlayer = 2;
	const TCHAR* const DefaultMap = TEXT("SK_Domruine");
	constexpr float TimeDilation = 3.f;
	// An AI controller further than this from its start was spawned in the wrong place.
	constexpr double ControllerTolerance = 200.0;
	// An AI unit this close to the human start has found it.
	constexpr double ReachedHumanStart = 6000.0;

	// Real seconds (the game runs at TimeDilation).
	constexpr double StartDelay = 5;
	constexpr double HuntLimit = 420;
	constexpr double StatusInterval = 15;

	/** -SkirmishHuntMinSeconds=N: a pass waits until the match has run N real seconds (to watch later systems). */
	double GetMinimumSeconds()
	{
		double Seconds = 0.0;
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishHuntMinSeconds="), Seconds);
		return Seconds;
	}

	FString GetMapShortName()
	{
		FString MapName;
		return FParse::Value(FCommandLine::Get(), TEXT("SkirmishHuntMap="), MapName) ? MapName : FString(DefaultMap);
	}
}
#endif

bool USkirmishHuntTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishHunt"));
#else
	return false;
#endif
}

TStatId USkirmishHuntTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishHuntTestSubsystem, STATGROUP_Tickables);
}

void USkirmishHuntTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishHuntTest;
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
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		// First world: the map was opened directly. Store the lobby setup and load the map again.
		LaunchLobbySetup();
		return;
	}
	if (not bM_MatchChecksStarted)
	{
		StartMatchChecks();
		return;
	}
	CheckHunt(Now);
#endif
}

#if RTS_WITH_MAP_TESTS
void USkirmishHuntTestSubsystem::LaunchLobbySetup()
{
	using namespace SkirmishHuntTest;
	bM_Finished = true;
	const FString MapShortName = GetMapShortName();
	const TArray<USkirmishMapDefinition*> Maps = USkirmishLauncher::GetSkirmishMaps();
	USkirmishMapDefinition* const* Found = Maps.FindByPredicate(
		[&MapShortName](const USkirmishMapDefinition* Definition)
		{
			return FPackageName::GetShortName(Definition->Map.ToSoftObjectPath().GetLongPackageName())
				.Equals(MapShortName, ESearchCase::IgnoreCase);
		});
	URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (not Found || not IsValid(GameInstance))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HUNT_TEST RESULT FAIL reason=no map definition for %s"), *MapShortName);
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return;
	}
	FSkirmishMatchSetup Setup = (*Found)->MakeDefaultSetup();
	for (FSkirmishSlotSetup& Slot : Setup.Slots)
	{
		if (Slot.Occupant == ESkirmishSlotOccupant::AI)
		{
			Slot.AIFaction = ESkirmishAIFaction::Soviet;
			Slot.Personality = ESkirmishPersonality::Aggressive;
			Slot.BuildFocus = ESkirmishBuildFocus::Normal;
		}
	}
	GameInstance->SetSkirmishMatchSetup(Setup);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HUNT_TEST launching %s through the lobby setup"), *Setup.MapPackageName);
	UGameplayStatics::OpenLevel(this, FName(*Setup.MapPackageName));
}

void USkirmishHuntTestSubsystem::StartMatchChecks()
{
	using namespace SkirmishHuntTest;
	bM_MatchChecksStarted = true;
	M_MatchStartedAt = FPlatformTime::Seconds();
	if (ACPPController* const Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
		Player && Player->GetIsGameOnPause())
	{
		Player->PauseAndLockGame(false);
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TimeDilation);
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	FVector AIStart = FVector::ZeroVector;
	const ASkirmishEnemyController* const Controller = FindAIController();
	if (not Match->TryGetPlayerStartLocation(HumanPlayer, M_HumanStart)
		|| not Match->TryGetPlayerStartLocation(AIPlayer, AIStart) || not IsValid(Controller))
	{
		Finish(false, TEXT("no AI controller or start positions"));
		return;
	}
	const double Offset = FVector::Dist2D(Controller->GetActorLocation(), AIStart);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HUNT_TEST controller=(%.0f,%.0f) start=(%.0f,%.0f) offset=%.0f human=(%.0f,%.0f)"),
	       Controller->GetActorLocation().X, Controller->GetActorLocation().Y, AIStart.X, AIStart.Y, Offset,
	       M_HumanStart.X, M_HumanStart.Y);
	if (Offset > ControllerTolerance)
	{
		Finish(false, TEXT("the AI controller does not stand at its start"));
		return;
	}
	// Units find their side's AI through the registry; a match controller missing there never gets its units back.
	if (FRTS_Statics::GetEnemyControllerForPlayer(this, AIPlayer) != Controller)
	{
		Finish(false, TEXT("the match AI controller is not the registered controller of its player"));
	}
}

void USkirmishHuntTestSubsystem::CheckHunt(const double Now)
{
	using namespace SkirmishHuntTest;
	if (Now - M_LastStatusAt >= StatusInterval)
	{
		M_LastStatusAt = Now;
		LogStatus();
	}
	const ASkirmishEnemyController* const Controller = FindAIController();
	const USkirmishScoutingComponent* const Scouting = IsValid(Controller)
		                                                   ? Controller->FindComponentByClass<USkirmishScoutingComponent>()
		                                                   : nullptr;
	if (not IsValid(Scouting))
	{
		Finish(false, TEXT("the AI controller or its scouting component is gone"));
		return;
	}
	const bool bWentHunting = Scouting->GetSearchPatrolCount() + Scouting->GetAttackOrderCount() > 0;
	if (bWentHunting && GetNearestAIUnitDistance() <= ReachedHumanStart
		&& Now - M_MatchStartedAt >= GetMinimumSeconds())
	{
		Finish(true, TEXT("the AI sent units and one reached the human start"));
		return;
	}
	if (Now - M_MatchStartedAt > HuntLimit)
	{
		Finish(false, bWentHunting ? TEXT("the AI sent units but none reached the human start")
			                          : TEXT("the AI never sent a search patrol or an attack"));
	}
}

ASkirmishEnemyController* USkirmishHuntTestSubsystem::FindAIController() const
{
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		if (It->GetControlledPlayer() == SkirmishHuntTest::AIPlayer)
		{
			return *It;
		}
	}
	return nullptr;
}

double USkirmishHuntTestSubsystem::GetNearestAIUnitDistance() const
{
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(GetWorld());
	double Nearest = TNumericLimits<double>::Max();
	if (not IsValid(UnitManager))
	{
		return Nearest;
	}
	for (const ASquadUnit* Soldier : UnitManager->GetSquadUnitsOfPlayerView(SkirmishHuntTest::AIPlayer))
	{
		if (IsValid(Soldier))
		{
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Soldier->GetActorLocation(), M_HumanStart));
		}
	}
	for (const ATankMaster* Tank : UnitManager->GetTanksOfPlayerView(SkirmishHuntTest::AIPlayer))
	{
		if (IsValid(Tank))
		{
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Tank->GetActorLocation(), M_HumanStart));
		}
	}
	return Nearest;
}

void USkirmishHuntTestSubsystem::LogStatus() const
{
	const ASkirmishEnemyController* const Controller = FindAIController();
	const USkirmishScoutingComponent* const Scouting = IsValid(Controller)
		                                                   ? Controller->FindComponentByClass<USkirmishScoutingComponent>()
		                                                   : nullptr;
	const double Nearest = GetNearestAIUnitDistance();
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_HUNT_TEST status t=%.0fs scouts=%d patrols=%d attacks=%d massed=%d known=%d nearest_m=%.0f"),
	       FPlatformTime::Seconds() - M_MatchStartedAt, Scouting ? Scouting->GetScoutMoveCount() : -1,
	       Scouting ? Scouting->GetSearchPatrolCount() : -1, Scouting ? Scouting->GetAttackOrderCount() : -1,
	       Scouting ? Scouting->GetMassedAttackCount() : -1,
	       Scouting ? Scouting->GetObservedHostileBaseCount() : -1,
	       Nearest < TNumericLimits<double>::Max() ? Nearest / 100.0 : -1.0);
}

void USkirmishHuntTestSubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	LogStatus();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HUNT_TEST RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
