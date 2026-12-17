// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HostVisibilityReadsValidateSubsystem.h"

#include "HostVisibilityReadsValidatePrivate.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilityReads.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Game/Players/Visibility/RTSVisibilityGrid.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Player/Tests/PlayerInput/PlayerInputTestPrivate.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHostVisReadsTest, Log, All);

#if RTS_WITH_MAP_TESTS

bool UHostVisibilityReadsValidateSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), HostVisibilityReadsValidatePrivate::ValidateSwitch);
}

void UHostVisibilityReadsValidateSubsystem::Tick(const float DeltaTime)
{
	if (M_Stage == EHostVisibilityReadsValidateStage::Finished)
	{
		return;
	}
	if (M_Stage == EHostVisibilityReadsValidateStage::ExitPending)
	{
		TickExitPending();
		return;
	}
	KeepGameRunning();
	switch (M_Stage)
	{
	case EHostVisibilityReadsValidateStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EHostVisibilityReadsValidateStage::WaitingForSources:
		TickWaitingForSources();
		return;
	case EHostVisibilityReadsValidateStage::WaitingForRebuildAfterRestart:
		TickWaitingForRebuildAfterRestart();
		return;
	case EHostVisibilityReadsValidateStage::WaitingForMove:
		TickWaitingForMove();
		return;
	default:
		return;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Bookkeeping
// ---------------------------------------------------------------------------------------------------------------

void UHostVisibilityReadsValidateSubsystem::Check(const bool bCondition, const FString& Description,
                                                  const FString& Details)
{
	if (bCondition)
	{
		++M_PassedChecks;
		UE_LOG(LogRTSHostVisReadsTest, Display, TEXT("RTS_HOST_VIS_READS_TEST CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}
	++M_FailedChecks;
	UE_LOG(LogRTSHostVisReadsTest, Error, TEXT("RTS_HOST_VIS_READS_TEST CHECK FAIL %s %s"), *Description, *Details);
}

void UHostVisibilityReadsValidateSubsystem::FailSetup(const FString& Reason, const FString& Details)
{
	++M_FailedChecks;
	UE_LOG(LogRTSHostVisReadsTest, Error, TEXT("RTS_HOST_VIS_READS_TEST SETUP FAIL %s %s"), *Reason, *Details);
}

void UHostVisibilityReadsValidateSubsystem::LogNote(const FString& Text) const
{
	UE_LOG(LogRTSHostVisReadsTest, Display, TEXT("RTS_HOST_VIS_READS_TEST NOTE %s"), *Text);
}

void UHostVisibilityReadsValidateSubsystem::EnterStage(const EHostVisibilityReadsValidateStage NewStage)
{
	M_Stage = NewStage;
	M_StageStartRealSeconds = FPlatformTime::Seconds();
}

void UHostVisibilityReadsValidateSubsystem::Finish()
{
	// Whatever a failed check left behind: the world ends as a game with one human player.
	SetSecondSlotIsHuman(false);
	UE_LOG(LogRTSHostVisReadsTest, Display, TEXT("RTS_HOST_VIS_READS_TEST RESULT %s passed=%d failed=%d"),
	       M_FailedChecks == 0 && M_PassedChecks > 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedChecks, M_FailedChecks);
	M_ExitFramesLeft = HostVisibilityReadsValidatePrivate::ExitFrames;
	M_Stage = EHostVisibilityReadsValidateStage::ExitPending;
}

void UHostVisibilityReadsValidateSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	M_Stage = EHostVisibilityReadsValidateStage::Finished;
	FPlatformMisc::RequestExit(false, HostVisibilityReadsValidatePrivate::ValidateSwitch);
}

bool UHostVisibilityReadsValidateSubsystem::KeepGameRunning() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

void UHostVisibilityReadsValidateSubsystem::SetSecondSlotIsHuman(const bool bIsHuman) const
{
	const UWorld* World = GetWorld();
	URTSHostVisibilitySubsystem* Grid = IsValid(World) ? World->GetSubsystem<URTSHostVisibilitySubsystem>() : nullptr;
	if (IsValid(Grid))
	{
		Grid->SetIsHumanPlayer(HostVisibilityReadsValidatePrivate::SecondHuman, bIsHuman);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Stages
// ---------------------------------------------------------------------------------------------------------------

void UHostVisibilityReadsValidateSubsystem::TickWaitingForStart()
{
	using namespace HostVisibilityReadsValidatePrivate;
	if (M_StageStartRealSeconds <= 0.0)
	{
		M_StageStartRealSeconds = FPlatformTime::Seconds();
	}
	if (FPlatformTime::Seconds() - M_StageStartRealSeconds > StartTimeoutRealSeconds)
	{
		Check(false, TEXT("game_started"), TEXT("no running game with a player controller in time"));
		Finish();
		return;
	}
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not IsValid(FRTS_Statics::GetRTSController(this))
		|| World->GetTimeSeconds() < StartDelayGameSeconds)
	{
		return;
	}
	const bool bIsGridActive = URTSHostVisibilitySubsystem::GetIfActive(this) != nullptr;
	Check(bIsGridActive, TEXT("grid_active"), TEXT("the validate switch turns the host visibility grid on"));
	Check(not FRTSHostVisibilityReads::GetIsEnabled()
	      && FRTSHostVisibilityReads::GetHumanPlayersMask() == RTSPlayers::HumanPlayerBit,
	      TEXT("reads_off_with_one_human"), TEXT("an active grid alone changes no reader"));
	const AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	if (not bIsGridActive || not IsValid(FowManager))
	{
		FailSetup(TEXT("no_grid_or_fog_manager"), TEXT("the grid needs the map's fog manager for its sources and size"));
		Finish();
		return;
	}
	Check(FRTSPlayers::AreHostile(SecondHuman, AIPlayer) && FRTSPlayers::AreHostile(PlayerOne, AIPlayer),
	      TEXT("ai_player_hostile_to_both_humans"), FString::Printf(
		      TEXT("hostile_mask_of_ai=%d"), FRTSPlayers::GetHostileMask(AIPlayer)));
	Check(not FRTSPlayers::AreAllied(PlayerOne, SecondHuman), TEXT("humans_not_allied_by_default"),
	      FString::Printf(TEXT("friendly_mask_of_second_human=%d"), FRTSPlayers::GetFriendlyMask(SecondHuman)));
	if (not SpawnTanks(*FowManager))
	{
		Finish();
		return;
	}
	EnterStage(EHostVisibilityReadsValidateStage::WaitingForSources);
}

bool UHostVisibilityReadsValidateSubsystem::SpawnTanks(const AFowManager& FowManager)
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	if (Grid == nullptr)
	{
		FailSetup(TEXT("grid_lost_before_spawn"));
		return false;
	}
	// Ground spots no vision circle of the map covers, as far as the map's own units joined the fog yet.
	const FVector MapCenter = FowManager.GetActorLocation();
	const float MapExtent = FowManager.GetMapExtent();
	TArray<FVector> FreeSpots;
	for (const float FractionX : SpotFractions)
	{
		for (const float FractionY : SpotFractions)
		{
			FVector Ground;
			const FVector Spot = MapCenter + FVector(FractionX * MapExtent, FractionY * MapExtent, 0.f);
			if (GlobalAbilityHelpers::TryFindGroundLocation(this, Spot, Ground)
				&& GetExpectedSight(FowManager, *Grid, To2D(Ground), RTSPlayers::AllPlayersMask)
				== EExpectedSight::Unseen)
			{
				FreeSpots.Add(Ground);
			}
		}
	}
	constexpr int32 SpotsNeeded = 2;
	if (FreeSpots.Num() < SpotsNeeded)
	{
		FailSetup(TEXT("no_free_ground_spots"), FString::Printf(TEXT("free_of_sources=%d"), FreeSpots.Num()));
		return false;
	}
	// The two free spots furthest apart: the second human's tank and the AI tank must not see each other.
	FVector HumanSpot = FreeSpots[0];
	FVector AISpot = FreeSpots[1];
	for (const FVector& EachSpot : FreeSpots)
	{
		for (const FVector& OtherSpot : FreeSpots)
		{
			if (FVector::DistSquared2D(EachSpot, OtherSpot) > FVector::DistSquared2D(HumanSpot, AISpot))
			{
				HumanSpot = EachSpot;
				AISpot = OtherSpot;
			}
		}
	}
	FVector PlayerOneSpot;
	if (not TryFindGroundNextTo(this, AISpot, PlayerOneSpot))
	{
		FailSetup(TEXT("no_ground_next_to_ai_tank"));
		return false;
	}
	UWorld* World = GetWorld();
	M_HumanTank = SpawnTank(World, PlayerInputTestPrivate::EnemyTankPath, HumanSpot, SecondHuman);
	M_AITank = SpawnTank(World, PlayerInputTestPrivate::EnemyTankPath, AISpot, AIPlayer);
	M_PlayerOneTank = SpawnTank(World, PlayerInputTestPrivate::PlayerTankPath, PlayerOneSpot, PlayerOne);
	if (not M_HumanTank.IsValid() || not M_AITank.IsValid() || not M_PlayerOneTank.IsValid())
	{
		FailSetup(TEXT("tank_spawn_failed"), FString::Printf(
			          TEXT("second_human_tank=%d ai_tank=%d player_one_tank=%d"), M_HumanTank.IsValid() ? 1 : 0,
			          M_AITank.IsValid() ? 1 : 0, M_PlayerOneTank.IsValid() ? 1 : 0));
		return false;
	}
	// The tanks fight each other and the map's own units; none may die before the last check.
	PlayerInputTestPrivate::MakeInvulnerable(M_HumanTank.Get());
	PlayerInputTestPrivate::MakeInvulnerable(M_AITank.Get());
	PlayerInputTestPrivate::MakeInvulnerable(M_PlayerOneTank.Get());
	const int32 HumanTankOwner = FRTSPlayers::GetOwningPlayerOfActor(M_HumanTank.Get());
	const int32 AITankOwner = FRTSPlayers::GetOwningPlayerOfActor(M_AITank.Get());
	const int32 PlayerOneTankOwner = FRTSPlayers::GetOwningPlayerOfActor(M_PlayerOneTank.Get());
	Check(HumanTankOwner == SecondHuman && AITankOwner == AIPlayer && PlayerOneTankOwner == PlayerOne,
	      TEXT("tank_owners"), FString::Printf(
		      TEXT("second_human_tank=%d ai_tank=%d player_one_tank=%d"), HumanTankOwner, AITankOwner,
		      PlayerOneTankOwner));
	LogNote(FString::Printf(
		TEXT("spawned second human tank at %s, ai tank at %s (%.0f cm apart), player one tank at %s"),
		*HumanSpot.ToCompactString(), *AISpot.ToCompactString(), FVector::Dist2D(HumanSpot, AISpot),
		*PlayerOneSpot.ToCompactString()));
	return true;
}

void UHostVisibilityReadsValidateSubsystem::TickWaitingForSources()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	const AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	const bool bHumanJoined = GetParticipatingFowComp(FowManager, M_HumanTank.Get()) != nullptr;
	const bool bAIJoined = GetParticipatingFowComp(FowManager, M_AITank.Get()) != nullptr;
	const bool bPlayerOneJoined = GetParticipatingFowComp(FowManager, M_PlayerOneTank.Get()) != nullptr;
	if (FPlatformTime::Seconds() - M_StageStartRealSeconds > SourcesTimeoutRealSeconds || Grid == nullptr)
	{
		// Without a renderer the fog manager can lose its Niagara components and with them its participants.
		FailSetup(TEXT("tank_fog_sources_not_registered"), FString::Printf(
			          TEXT("second_human_joined=%d ai_joined=%d player_one_joined=%d grid_rebuilds=%d"),
			          bHumanJoined ? 1 : 0, bAIJoined ? 1 : 0, bPlayerOneJoined ? 1 : 0,
			          Grid != nullptr ? Grid->GetRebuildCount() : 0));
		Finish();
		return;
	}
	if (not bHumanJoined || not bAIJoined || not bPlayerOneJoined)
	{
		M_RebuildCountAtChange = INDEX_NONE;
		return;
	}
	if (M_RebuildCountAtChange == INDEX_NONE)
	{
		M_RebuildCountAtChange = Grid->GetRebuildCount();
		return;
	}
	if (Grid->GetRebuildCount() < M_RebuildCountAtChange + RebuildsToFollow)
	{
		return;
	}
	RunFarChecks();
	if (M_Stage != EHostVisibilityReadsValidateStage::WaitingForSources)
	{
		return;
	}
	RunRestartChecks();
	EnterStage(EHostVisibilityReadsValidateStage::WaitingForRebuildAfterRestart);
}

void UHostVisibilityReadsValidateSubsystem::TickWaitingForRebuildAfterRestart()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	if (Grid == nullptr || FPlatformTime::Seconds() - M_StageStartRealSeconds > ChangeTimeoutRealSeconds)
	{
		FailSetup(TEXT("restart_not_followed_up"), TEXT("the grid did not rebuild after its restart"));
		Finish();
		return;
	}
	if (Grid->GetRebuildCount() < M_RebuildCountAtChange + RebuildsToFollow)
	{
		return;
	}
	RunAfterRestartChecks();
	if (not MoveAITankNextToHumanTank())
	{
		Finish();
		return;
	}
	EnterStage(EHostVisibilityReadsValidateStage::WaitingForMove);
}

void UHostVisibilityReadsValidateSubsystem::TickWaitingForMove()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	if (Grid == nullptr || FPlatformTime::Seconds() - M_StageStartRealSeconds > ChangeTimeoutRealSeconds)
	{
		FailSetup(TEXT("move_not_followed_up"), TEXT("the grid stopped rebuilding"));
		Finish();
		return;
	}
	if (Grid->GetRebuildCount() < M_RebuildCountAtChange + RebuildsToFollow)
	{
		return;
	}
	RunNearChecks();
	RunBodyContactChecks();
	RunRegistrationChecks();
	Finish();
}

#else

bool UHostVisibilityReadsValidateSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UHostVisibilityReadsValidateSubsystem::Tick(const float DeltaTime)
{
}

void UHostVisibilityReadsValidateSubsystem::Check(const bool bCondition, const FString& Description,
                                                  const FString& Details)
{
}

void UHostVisibilityReadsValidateSubsystem::FailSetup(const FString& Reason, const FString& Details)
{
}

void UHostVisibilityReadsValidateSubsystem::LogNote(const FString& Text) const
{
}

void UHostVisibilityReadsValidateSubsystem::EnterStage(const EHostVisibilityReadsValidateStage NewStage)
{
}

void UHostVisibilityReadsValidateSubsystem::Finish()
{
}

void UHostVisibilityReadsValidateSubsystem::TickExitPending()
{
}

bool UHostVisibilityReadsValidateSubsystem::KeepGameRunning() const
{
	return false;
}

void UHostVisibilityReadsValidateSubsystem::SetSecondSlotIsHuman(const bool bIsHuman) const
{
}

void UHostVisibilityReadsValidateSubsystem::TickWaitingForStart()
{
}

bool UHostVisibilityReadsValidateSubsystem::SpawnTanks(const AFowManager& FowManager)
{
	return false;
}

void UHostVisibilityReadsValidateSubsystem::TickWaitingForSources()
{
}

void UHostVisibilityReadsValidateSubsystem::TickWaitingForRebuildAfterRestart()
{
}

void UHostVisibilityReadsValidateSubsystem::TickWaitingForMove()
{
}

void UHostVisibilityReadsValidateSubsystem::CheckTanksMatchRuleWithoutGrid(const TCHAR* Name)
{
}

void UHostVisibilityReadsValidateSubsystem::RunFarChecks()
{
}

void UHostVisibilityReadsValidateSubsystem::RunFarChecksWithSecondHuman(AActor& HumanTank, AActor& AITank,
                                                                        AActor& PlayerOneTank)
{
}

void UHostVisibilityReadsValidateSubsystem::RunSharedTeamChecks(AActor& AITank, AActor& PlayerOneTank)
{
}

void UHostVisibilityReadsValidateSubsystem::RunOffMapChecks(AActor& AITank, const AFowManager& FowManager)
{
}

void UHostVisibilityReadsValidateSubsystem::RunUnsetOwnerChecks(AActor& HumanTank, AActor& PlayerOneTank)
{
}

void UHostVisibilityReadsValidateSubsystem::RunRestartChecks()
{
}

void UHostVisibilityReadsValidateSubsystem::RunAfterRestartChecks()
{
}

void UHostVisibilityReadsValidateSubsystem::RunAlliedAIChecks(AActor& HumanTank, const AFowManager& FowManager)
{
}

bool UHostVisibilityReadsValidateSubsystem::MoveAITankNextToHumanTank()
{
	return false;
}

void UHostVisibilityReadsValidateSubsystem::RunNearChecks()
{
}

void UHostVisibilityReadsValidateSubsystem::RunBodyContactChecks()
{
}

void UHostVisibilityReadsValidateSubsystem::RunRegistrationChecks()
{
}

#endif

TStatId UHostVisibilityReadsValidateSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHostVisibilityReadsValidateSubsystem, STATGROUP_Tickables);
}
