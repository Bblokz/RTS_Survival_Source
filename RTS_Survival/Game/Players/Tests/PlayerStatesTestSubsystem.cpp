// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerStatesTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSPlayerStatesTest, Log, All);

namespace PlayerStatesTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("PlayerStatesValidate");
	// Real seconds the controller and its components get to finish their start-up.
	constexpr double SettleRealSeconds = 5.0;
	constexpr double TimeoutRealSeconds = 240.0;
	constexpr int32 ExitFrames = 30;
	constexpr int32 SecondHumanSlot = 2;
	// Owner values that reach gameplay code and must never get player state in a single-player game.
	constexpr int32 OwnersWithoutState[] = {0, 2, 3, 4, 5, 222, INDEX_NONE};
}

bool UPlayerStatesTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), PlayerStatesTestPrivate::ValidateSwitch);
}

TStatId UPlayerStatesTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlayerStatesTestSubsystem, STATGROUP_Tickables);
}

void UPlayerStatesTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_HasRequestedExit)
	{
		return;
	}
	if (bM_HasRun)
	{
		if (--M_ExitFramesLeft <= 0)
		{
			bM_HasRequestedExit = true;
			FPlatformMisc::RequestExit(false, PlayerStatesTestPrivate::ValidateSwitch);
		}
		return;
	}
	const double NowRealSeconds = FPlatformTime::Seconds();
	if (M_FirstTickRealSeconds <= 0.0)
	{
		M_FirstTickRealSeconds = NowRealSeconds;
	}
	const double WaitedRealSeconds = NowRealSeconds - M_FirstTickRealSeconds;
	const bool bIsControllerReady = IsValid(FRTS_Statics::GetPlayerResourceManager(this))
		&& IsValid(FRTS_Statics::GetPlayerTechManager(this));
	const bool bHasTimedOut = WaitedRealSeconds > PlayerStatesTestPrivate::TimeoutRealSeconds;
	if (not bHasTimedOut && (not bIsControllerReady || WaitedRealSeconds < PlayerStatesTestPrivate::SettleRealSeconds))
	{
		return;
	}
	Check(bIsControllerReady, TEXT("first_controller_and_managers_ready"));
	if (bIsControllerReady)
	{
		RunChecks();
	}
	Finish();
}

void UPlayerStatesTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedChecks;
		UE_LOG(LogRTSPlayerStatesTest, Display, TEXT("RTS_PLAYER_STATES_TEST CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}
	++M_FailedChecks;
	UE_LOG(LogRTSPlayerStatesTest, Error, TEXT("RTS_PLAYER_STATES_TEST CHECK FAIL %s %s"), *Description, *Details);
}

void UPlayerStatesTestSubsystem::RunChecks()
{
	const UWorld* World = GetWorld();
	const bool bHasSlotTable = IsValid(World) && IsValid(World->GetSubsystem<URTSPlayerStatesSubsystem>());
	Check(bHasSlotTable, TEXT("slot_table_exists"));
	if (not bHasSlotTable)
	{
		return;
	}
	CheckPlayerOneIsTheFirstController();
	CheckOwnersWithoutState();
	CheckRegisteredSlot();
	CheckRemoteViews();
	// Registering and unregistering must leave the single-player picture as it was.
	CheckPlayerOneIsTheFirstController();
	CheckOwnersWithoutState();
}

void UPlayerStatesTestSubsystem::CheckPlayerOneIsTheFirstController()
{
	const int32 PlayerOne = RTSPlayers::HumanPlayer;
	ACPPController* FirstController = FRTS_Statics::GetRTSController(this);
	const URTSPlayerStatesSubsystem* SlotTable = GetWorld()->GetSubsystem<URTSPlayerStatesSubsystem>();

	Check(FRTSPlayerStates::GetLocalPlayer(this) == PlayerOne, TEXT("local_player_is_player_one"));
	Check(FRTSPlayerStates::IsLocalPlayer(this, PlayerOne), TEXT("player_one_is_local"));
	Check(FRTSPlayerStates::HasPlayerState(this, PlayerOne), TEXT("player_one_has_state"));
	Check(FRTSPlayerStates::GetControllerOfPlayer(this, PlayerOne) == FirstController,
	      TEXT("player_one_controller_is_first_controller"));
	Check(FRTSPlayerStates::GetResourceManagerOfPlayer(this, PlayerOne) == FRTS_Statics::GetPlayerResourceManager(this),
	      TEXT("player_one_resources_are_first_controllers"));
	Check(FRTSPlayerStates::GetTechManagerOfPlayer(this, PlayerOne) == FRTS_Statics::GetPlayerTechManager(this),
	      TEXT("player_one_technologies_are_first_controllers"));
	Check(SlotTable->GetPlayerOfController(FirstController) == PlayerOne, TEXT("first_controller_is_player_one"));
}

void UPlayerStatesTestSubsystem::CheckOwnersWithoutState()
{
	for (const int32 Owner : PlayerStatesTestPrivate::OwnersWithoutState)
	{
		const bool bHasNothing = not FRTSPlayerStates::HasPlayerState(this, Owner)
			&& not FRTSPlayerStates::IsLocalPlayer(this, Owner)
			&& FRTSPlayerStates::GetControllerOfPlayer(this, Owner) == nullptr
			&& FRTSPlayerStates::GetResourceManagerOfPlayer(this, Owner) == nullptr
			&& FRTSPlayerStates::GetTechManagerOfPlayer(this, Owner) == nullptr;
		Check(bHasNothing, TEXT("owner_has_no_player_state"), FString::Printf(TEXT("owner=%d"), Owner));
	}
}

void UPlayerStatesTestSubsystem::CheckRegisteredSlot()
{
	const int32 SecondSlot = PlayerStatesTestPrivate::SecondHumanSlot;
	ACPPController* FirstController = FRTS_Statics::GetRTSController(this);
	URTSPlayerStatesSubsystem* SlotTable = GetWorld()->GetSubsystem<URTSPlayerStatesSubsystem>();

	Check(not SlotTable->RegisterPlayerController(0, FirstController), TEXT("neutral_owner_cannot_register"));
	Check(not SlotTable->RegisterPlayerController(RTSPlayers::MaxPlayers + 1, FirstController),
	      TEXT("slot_past_the_last_cannot_register"));
	Check(not SlotTable->RegisterPlayerController(SecondSlot, nullptr), TEXT("no_controller_cannot_register"));
	Check(not FRTSPlayerStates::HasPlayerState(this, SecondSlot), TEXT("refused_registrations_stored_nothing"));

	// No second controller exists in a single-player world; the first one stands in to prove the slot is looked up.
	Check(SlotTable->RegisterPlayerController(SecondSlot, FirstController), TEXT("second_slot_registered"));
	Check(FRTSPlayerStates::HasPlayerState(this, SecondSlot), TEXT("registered_slot_has_state"));
	Check(FRTSPlayerStates::GetControllerOfPlayer(this, SecondSlot) == FirstController,
	      TEXT("registered_slot_gets_its_controller"));
	Check(FRTSPlayerStates::GetResourceManagerOfPlayer(this, SecondSlot) == FirstController->GetPlayerResourceManager(),
	      TEXT("registered_slot_gets_its_resources"));
	Check(FRTSPlayerStates::GetTechManagerOfPlayer(this, SecondSlot) == FirstController->GetPlayerTechManager(),
	      TEXT("registered_slot_gets_its_technologies"));
	Check(not FRTSPlayerStates::IsLocalPlayer(this, SecondSlot), TEXT("registered_slot_is_not_the_local_viewer"));
	Check(not FRTSPlayerStates::HasPlayerState(this, SecondSlot + 1), TEXT("next_slot_still_has_no_state"));

	SlotTable->UnregisterPlayer(SecondSlot);
	Check(not FRTSPlayerStates::HasPlayerState(this, SecondSlot), TEXT("unregistered_slot_has_no_state"));

	Check(SlotTable->RegisterPlayerController(RTSPlayers::HumanPlayer, FirstController),
	      TEXT("player_one_can_register"));
	Check(SlotTable->GetPlayerOfController(FirstController) == RTSPlayers::HumanPlayer,
	      TEXT("registered_player_one_found_by_controller"));
	SlotTable->UnregisterPlayer(RTSPlayers::HumanPlayer);
}

void UPlayerStatesTestSubsystem::CheckRemoteViews()
{
	URTSPlayerViewsSubsystem* PlayerViews = GetWorld()->GetSubsystem<URTSPlayerViewsSubsystem>();
	Check(IsValid(PlayerViews), TEXT("views_subsystem_exists"));
	const ACPPController* FirstController = FRTS_Statics::GetRTSController(this);
	if (not IsValid(PlayerViews) || not IsValid(FirstController))
	{
		return;
	}
	const int32 SecondSlot = PlayerStatesTestPrivate::SecondHumanSlot;
	const int32 LocalOnlyViews = PlayerViews->RefreshLocalViewAndGetViews(FirstController).NumViews;
	Check(LocalOnlyViews == 1, TEXT("single_player_has_one_view"), FString::Printf(TEXT("views=%d"), LocalOnlyViews));
	Check(PlayerViews->GetNumRemoteViews() == 0, TEXT("single_player_has_no_remote_view"));

	// A camera far from the map looking along +X with a 45 degree half angle.
	FRTSPlayerView RemoteView;
	RemoteView.Location = FVector(1000000.0, 1000000.0, 5000.0);
	RemoteView.Forward = FVector::ForwardVector;
	RemoteView.CosHalfFov = FMath::Cos(FMath::DegreesToRadians(45.f));
	const FVector InFront = RemoteView.Location + FVector(3000.0, 500.0, 0.0);
	// Further behind than the distance within which a unit counts as seen in any direction.
	const FVector Behind = RemoteView.Location - FVector(6000.0, 0.0, 0.0);
	const FVector CloseBehind = RemoteView.Location - FVector(3000.0, 0.0, 0.0);
	// 48 degrees off the forward: outside half the screen's width, inside its corners.
	const FVector AtCorner = RemoteView.Location + FVector(9000.0, 10000.0, 0.0);

	Check(not PlayerViews->GetIsInAnyRemoteView(InFront), TEXT("nothing_is_in_a_remote_view_without_one"));
	Check(not PlayerViews->SetRemotePlayerView(0, RemoteView), TEXT("neutral_owner_has_no_view"));
	Check(PlayerViews->SetRemotePlayerView(SecondSlot, RemoteView), TEXT("remote_view_stored"));
	Check(PlayerViews->SetRemotePlayerView(SecondSlot, RemoteView) && PlayerViews->GetNumRemoteViews() == 1,
	      TEXT("second_report_replaces_the_first"));
	Check(PlayerViews->GetIsInAnyRemoteView(InFront), TEXT("location_in_front_is_in_the_remote_view"));
	Check(not PlayerViews->GetIsInAnyRemoteView(Behind), TEXT("location_behind_is_not_in_the_remote_view"));
	Check(PlayerViews->GetIsInAnyRemoteView(CloseBehind), TEXT("location_close_behind_is_in_the_remote_view"));
	Check(PlayerViews->GetIsInAnyRemoteView(AtCorner), TEXT("location_at_a_screen_corner_is_in_the_remote_view"));
	const FRTSPlayerViewList& BothViews = PlayerViews->RefreshLocalViewAndGetViews(FirstController);
	Check(BothViews.NumViews == 2, TEXT("view_list_holds_local_and_remote"),
	      FString::Printf(TEXT("views=%d"), BothViews.NumViews));
	Check(BothViews.NumViews == 2 && BothViews.Views[1].Location.Equals(RemoteView.Location),
	      TEXT("remote_view_follows_the_local_one"));

	PlayerViews->ClearRemotePlayerView(SecondSlot);
	PlayerViews->ClearRemotePlayerView(SecondSlot);
	Check(PlayerViews->GetNumRemoteViews() == 0, TEXT("cleared_remote_view_is_gone"));
	Check(PlayerViews->RefreshLocalViewAndGetViews(FirstController).NumViews == 1,
	      TEXT("view_list_is_back_to_the_local_view"));
}

void UPlayerStatesTestSubsystem::Finish()
{
	UE_LOG(LogRTSPlayerStatesTest, Display, TEXT("RTS_PLAYER_STATES_TEST RESULT %s passed=%d failed=%d"),
	       M_FailedChecks == 0 && M_PassedChecks > 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedChecks, M_FailedChecks);
	M_ExitFramesLeft = PlayerStatesTestPrivate::ExitFrames;
	bM_HasRun = true;
}
