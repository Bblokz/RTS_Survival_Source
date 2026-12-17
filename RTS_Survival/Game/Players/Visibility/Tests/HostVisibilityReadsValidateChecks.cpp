// Copyright (C) Bas Blokzijl - All rights reserved.

// The checks of the -HostVisibilityReadsValidate test; HostVisibilityReadsValidateSubsystem.cpp runs its stages.

#include "HostVisibilityReadsValidateSubsystem.h"

#include "HostVisibilityReadsValidatePrivate.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilityReads.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

#if RTS_WITH_MAP_TESTS

void UHostVisibilityReadsValidateSubsystem::CheckTanksMatchRuleWithoutGrid(const TCHAR* Name)
{
	using namespace HostVisibilityReadsValidatePrivate;
	struct FTankOfOwner
	{
		AActor* Tank;
		int32 Owner;
		const TCHAR* TankName;
	};
	const FTankOfOwner Tanks[] = {
		{M_HumanTank.Get(), SecondHuman, TEXT("second_human_tank")},
		{M_AITank.Get(), AIPlayer, TEXT("ai_tank")},
		{M_PlayerOneTank.Get(), PlayerOne, TEXT("player_one_tank")}
	};
	for (const FTankOfOwner& EachTank : Tanks)
	{
		if (not IsValid(EachTank.Tank))
		{
			FailSetup(FString::Printf(TEXT("%s_%s_lost"), Name, EachTank.TankName));
			continue;
		}
		bool bAllViewersMatch = true;
		FString Details = FString::Printf(TEXT("hidden=%d"), EachTank.Tank->IsHidden() ? 1 : 0);
		for (int32 Viewer = RTSPlayers::HumanPlayer; Viewer <= RTSPlayers::MaxPlayers; ++Viewer)
		{
			const bool bExpected = GetIsVisibleWithoutGrid(*EachTank.Tank, EachTank.Owner, Viewer);
			const bool bIsVisible = RTSFunctionLibrary::RTSIsVisibleTarget(EachTank.Tank, Viewer);
			const bool bIsVisibleOfOwner = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(
				EachTank.Tank, EachTank.Owner, Viewer);
			bAllViewersMatch = bAllViewersMatch && bIsVisible == bExpected && bIsVisibleOfOwner == bExpected;
			Details += FString::Printf(TEXT(" viewer%d=%d/%d/expected%d"), Viewer, bIsVisible ? 1 : 0,
			                           bIsVisibleOfOwner ? 1 : 0, bExpected ? 1 : 0);
		}
		const uint8 ExpectedMask = GetVisibleToMaskWithoutGrid(*EachTank.Tank, EachTank.Owner);
		const uint8 Mask = RTSFunctionLibrary::RTSGetVisibleToMask(EachTank.Tank, EachTank.Owner);
		Details += FString::Printf(TEXT(" mask=%d expected_mask=%d"), Mask, ExpectedMask);
		Check(bAllViewersMatch && Mask == ExpectedMask,
		      FString::Printf(TEXT("%s_%s_matches_rule_without_grid"), Name, EachTank.TankName), Details);
	}
}

void UHostVisibilityReadsValidateSubsystem::RunFarChecks()
{
	using namespace HostVisibilityReadsValidatePrivate;
	AActor* HumanTank = M_HumanTank.Get();
	AActor* AITank = M_AITank.Get();
	AActor* PlayerOneTank = M_PlayerOneTank.Get();
	if (not IsValid(HumanTank) || not IsValid(AITank) || not IsValid(PlayerOneTank))
	{
		FailSetup(TEXT("tank_lost_before_far_checks"));
		Finish();
		return;
	}
	// Control: the grid is active and filled, the reads are off. Every answer is the one a game with one human
	// player gets.
	Check(not FRTSHostVisibilityReads::GetIsEnabled(), TEXT("control_reads_off"));
	CheckTanksMatchRuleWithoutGrid(TEXT("control"));
	const bool bControlAITankSeenBySecondSlot = RTSFunctionLibrary::RTSIsVisibleTarget(AITank, SecondHuman);
	const uint8 ControlAITankMask = RTSFunctionLibrary::RTSGetVisibleToMask(AITank, AIPlayer);

	SetSecondSlotIsHuman(true);
	Check(FRTSHostVisibilityReads::GetIsEnabled() && FRTSHostVisibilityReads::GetIsHumanViewer(PlayerOne)
	      && FRTSHostVisibilityReads::GetIsHumanViewer(SecondHuman)
	      && not FRTSHostVisibilityReads::GetIsHumanViewer(AIPlayer),
	      TEXT("reads_on_with_second_human"), FString::Printf(
		      TEXT("human_players_mask=%d"), FRTSHostVisibilityReads::GetHumanPlayersMask()));
	LogNote(FString::Printf(TEXT("before the second human: ai tank seen by slot 2=%d mask=%d"),
	                        bControlAITankSeenBySecondSlot ? 1 : 0, ControlAITankMask));
	RunFarChecksWithSecondHuman(*HumanTank, *AITank, *PlayerOneTank);
}

void UHostVisibilityReadsValidateSubsystem::RunFarChecksWithSecondHuman(AActor& HumanTank, AActor& AITank,
                                                                        AActor& PlayerOneTank)
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	const AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	if (Grid == nullptr || not IsValid(FowManager))
	{
		FailSetup(TEXT("grid_lost_before_far_checks"));
		Finish();
		return;
	}
	const FVector2D AITankLocation = To2D(AITank.GetActorLocation());
	const FVector2D HumanTankLocation = To2D(HumanTank.GetActorLocation());
	const uint8 HumanPlayersMask = FRTSHostVisibilityReads::GetHumanPlayersMask();
	const uint8 AIViewerBits = static_cast<uint8>(RTSPlayers::AllPlayersMask & ~HumanPlayersMask);

	// The AI tank outside the second human's vision.
	const EExpectedSight SecondHumanSight = GetExpectedSight(
		*FowManager, *Grid, AITankLocation, FRTSPlayers::GetFriendlyMask(SecondHuman));
	const uint8 AITankMask = RTSFunctionLibrary::RTSGetVisibleToMask(&AITank, AIPlayer);
	if (SecondHumanSight != EExpectedSight::Unseen)
	{
		FailSetup(TEXT("ai_tank_not_outside_second_human_vision"), GetSightName(SecondHumanSight));
	}
	else
	{
		const bool bIsSeen = RTSFunctionLibrary::RTSIsVisibleTarget(&AITank, SecondHuman);
		const bool bIsSeenOfOwner = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(&AITank, AIPlayer, SecondHuman);
		Check(not bIsSeen && not bIsSeenOfOwner, TEXT("ai_tank_outside_unseen_by_second_human"),
		      FString::Printf(TEXT("visible=%d visible_of_owner=%d"), bIsSeen ? 1 : 0, bIsSeenOfOwner ? 1 : 0));
		Check(not GetHasBit(AITankMask, SecondHuman), TEXT("ai_tank_outside_mask_without_second_human_bit"),
		      FString::Printf(TEXT("mask=%d"), AITankMask));
		RunOffMapChecks(AITank, *FowManager);
	}

	// Player 1's tank stands next to the AI tank: player 1 sees it through the grid, player 2 does not borrow that.
	const EExpectedSight PlayerOneSight = GetExpectedSight(
		*FowManager, *Grid, AITankLocation, FRTSPlayers::GetPlayerBit(PlayerOne));
	if (PlayerOneSight != EExpectedSight::Seen)
	{
		FailSetup(TEXT("player_one_tank_not_next_to_ai_tank"), GetSightName(PlayerOneSight));
	}
	else
	{
		Check(RTSFunctionLibrary::RTSIsVisibleTarget(&AITank, PlayerOne) && GetHasBit(AITankMask, PlayerOne),
		      TEXT("ai_tank_seen_by_player_one_through_grid"), FString::Printf(
			      TEXT("mask=%d hidden=%d"), AITankMask, AITank.IsHidden() ? 1 : 0));
		if (SecondHumanSight == EExpectedSight::Unseen)
		{
			RunSharedTeamChecks(AITank, PlayerOneTank);
		}
	}

	Check(RTSFunctionLibrary::RTSIsVisibleTarget(&HumanTank, SecondHuman), TEXT("own_tank_seen_by_second_human"),
	      FString::Printf(TEXT("hidden=%d"), HumanTank.IsHidden() ? 1 : 0));

	// The AI players keep judging player 1's units by the enemy-vision tag.
	const bool bPlayerOneTankSeenByAI = RTSFunctionLibrary::RTSIsVisibleTarget(&PlayerOneTank, AIPlayer);
	const bool bPlayerOneTankSeenByAIWithoutGrid = GetIsVisibleWithoutGrid(PlayerOneTank, PlayerOne, AIPlayer);
	const uint8 PlayerOneTankMask = RTSFunctionLibrary::RTSGetVisibleToMask(&PlayerOneTank, PlayerOne);
	Check(bPlayerOneTankSeenByAI == bPlayerOneTankSeenByAIWithoutGrid
	      && GetHasBit(PlayerOneTankMask, AIPlayer) == bPlayerOneTankSeenByAIWithoutGrid,
	      TEXT("player_one_tank_judged_by_ai_as_without_grid"), FString::Printf(
		      TEXT("visible=%d without_grid=%d mask=%d"), bPlayerOneTankSeenByAI ? 1 : 0,
		      bPlayerOneTankSeenByAIWithoutGrid ? 1 : 0, PlayerOneTankMask));

	RunUnsetOwnerChecks(HumanTank, PlayerOneTank);

	// The second human's tank outside every vision circle of an AI player.
	const EExpectedSight AISight = GetExpectedSight(*FowManager, *Grid, HumanTankLocation, AIViewerBits);
	if (AISight != EExpectedSight::Unseen)
	{
		FailSetup(TEXT("second_human_tank_not_outside_ai_vision"), GetSightName(AISight));
		return;
	}
	const uint8 HumanTankMask = RTSFunctionLibrary::RTSGetVisibleToMask(&HumanTank, SecondHuman);
	Check(not RTSFunctionLibrary::RTSIsVisibleTarget(&HumanTank, AIPlayer) && not GetHasBit(HumanTankMask, AIPlayer),
	      TEXT("second_human_tank_outside_unseen_by_ai"), FString::Printf(
		      TEXT("mask=%d hidden=%d"), HumanTankMask, HumanTank.IsHidden() ? 1 : 0));
}

void UHostVisibilityReadsValidateSubsystem::RunSharedTeamChecks(AActor& AITank, AActor& PlayerOneTank)
{
	using namespace HostVisibilityReadsValidatePrivate;
	const int32 TeamOfSecondHuman = FRTSPlayers::GetPlayerTeam(SecondHuman);
	FRTSPlayers::SetPlayerTeam(SecondHuman, FRTSPlayers::GetPlayerTeam(PlayerOne));
	Check(FRTSPlayers::AreAllied(PlayerOne, SecondHuman) && FRTSPlayers::AreHostile(SecondHuman, AIPlayer),
	      TEXT("humans_allied_on_one_team"), FString::Printf(
		      TEXT("friendly_mask_of_second_human=%d"), FRTSPlayers::GetFriendlyMask(SecondHuman)));
	const uint8 MaskWhileAllied = RTSFunctionLibrary::RTSGetVisibleToMask(&AITank, AIPlayer);
	Check(RTSFunctionLibrary::RTSIsVisibleTarget(&AITank, SecondHuman)
	      && RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(&AITank, AIPlayer, SecondHuman)
	      && GetHasBit(MaskWhileAllied, SecondHuman),
	      TEXT("ai_tank_seen_by_second_human_through_ally_vision"), FString::Printf(
		      TEXT("mask=%d"), MaskWhileAllied));
	Check(RTSFunctionLibrary::RTSIsVisibleTarget(&PlayerOneTank, SecondHuman),
	      TEXT("ally_tank_seen_by_second_human"));

	FRTSPlayers::SetPlayerTeam(SecondHuman, TeamOfSecondHuman);
	const uint8 MaskAfterSplit = RTSFunctionLibrary::RTSGetVisibleToMask(&AITank, AIPlayer);
	Check(not FRTSPlayers::AreAllied(PlayerOne, SecondHuman)
	      && not RTSFunctionLibrary::RTSIsVisibleTarget(&AITank, SecondHuman)
	      && not GetHasBit(MaskAfterSplit, SecondHuman),
	      TEXT("ai_tank_unseen_by_second_human_after_team_split"), FString::Printf(TEXT("mask=%d"), MaskAfterSplit));
}

bool UHostVisibilityReadsValidateSubsystem::MoveAITankNextToHumanTank()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	AActor* HumanTank = M_HumanTank.Get();
	AActor* AITank = M_AITank.Get();
	if (Grid == nullptr || not IsValid(HumanTank) || not IsValid(AITank))
	{
		FailSetup(TEXT("tank_lost_before_move"));
		return false;
	}
	FVector NewSpot;
	if (not TryFindGroundNextTo(this, HumanTank->GetActorLocation(), NewSpot))
	{
		FailSetup(TEXT("no_ground_next_to_second_human_tank"));
		return false;
	}
	AITank->SetActorLocation(NewSpot + FVector::UpVector * TankSpawnLiftCm, false, nullptr,
	                         ETeleportType::TeleportPhysics);
	M_RebuildCountAtChange = Grid->GetRebuildCount();
	LogNote(FString::Printf(TEXT("moved the ai tank next to the second human tank, to %s"),
	                        *NewSpot.ToCompactString()));
	return true;
}

void UHostVisibilityReadsValidateSubsystem::RunNearChecks()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	const AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	AActor* HumanTank = M_HumanTank.Get();
	AActor* AITank = M_AITank.Get();
	if (Grid == nullptr || not IsValid(FowManager) || not IsValid(HumanTank) || not IsValid(AITank))
	{
		FailSetup(TEXT("tank_or_grid_lost_before_near_checks"));
		return;
	}
	Check(FRTSHostVisibilityReads::GetIsEnabled(), TEXT("reads_still_on_for_near_checks"));
	const uint8 HumanPlayersMask = FRTSHostVisibilityReads::GetHumanPlayersMask();
	const uint8 AIViewerBits = static_cast<uint8>(RTSPlayers::AllPlayersMask & ~HumanPlayersMask);

	const EExpectedSight SecondHumanSight = GetExpectedSight(
		*FowManager, *Grid, To2D(AITank->GetActorLocation()), FRTSPlayers::GetFriendlyMask(SecondHuman));
	if (SecondHumanSight != EExpectedSight::Seen)
	{
		FailSetup(TEXT("ai_tank_not_inside_second_human_vision"), GetSightName(SecondHumanSight));
	}
	else
	{
		const uint8 AITankMask = RTSFunctionLibrary::RTSGetVisibleToMask(AITank, AIPlayer);
		const bool bIsSeen = RTSFunctionLibrary::RTSIsVisibleTarget(AITank, SecondHuman);
		const bool bIsSeenOfOwner = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(AITank, AIPlayer, SecondHuman);
		Check(bIsSeen && bIsSeenOfOwner, TEXT("ai_tank_inside_seen_by_second_human"), FString::Printf(
			      TEXT("visible=%d visible_of_owner=%d hidden=%d"), bIsSeen ? 1 : 0, bIsSeenOfOwner ? 1 : 0,
			      AITank->IsHidden() ? 1 : 0));
		Check(GetHasBit(AITankMask, SecondHuman), TEXT("ai_tank_inside_mask_with_second_human_bit"),
		      FString::Printf(TEXT("mask=%d"), AITankMask));
	}

	// The second human's tank now stands inside the AI tank's vision: the AI players see it through the grid.
	const EExpectedSight AISight = GetExpectedSight(
		*FowManager, *Grid, To2D(HumanTank->GetActorLocation()), AIViewerBits);
	if (AISight != EExpectedSight::Seen)
	{
		FailSetup(TEXT("second_human_tank_not_inside_ai_vision"), GetSightName(AISight));
		return;
	}
	const uint8 HumanTankMask = RTSFunctionLibrary::RTSGetVisibleToMask(HumanTank, SecondHuman);
	Check(RTSFunctionLibrary::RTSIsVisibleTarget(HumanTank, AIPlayer) && GetHasBit(HumanTankMask, AIPlayer),
	      TEXT("second_human_tank_inside_seen_by_ai"), FString::Printf(
		      TEXT("mask=%d hidden=%d"), HumanTankMask, HumanTank->IsHidden() ? 1 : 0));
	RunAlliedAIChecks(*HumanTank, *FowManager);
}

void UHostVisibilityReadsValidateSubsystem::RunOffMapChecks(AActor& AITank, const AFowManager& FowManager)
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	if (Grid == nullptr)
	{
		FailSetup(TEXT("grid_lost_before_off_map_checks"));
		return;
	}
	// Out and back within this call: the tank gets no tick outside the map and the grid keeps its picture.
	const FVector InsideLocation = AITank.GetActorLocation();
	const FVector OffMapLocation(FowManager.GetActorLocation().X + FowManager.GetMapExtent() * OffMapExtentFactor,
	                             InsideLocation.Y, InsideLocation.Z);
	AITank.SetActorLocation(OffMapLocation, false, nullptr, ETeleportType::TeleportPhysics);
	uint8 GridMaskOffMap = 0;
	const bool bHasGridAnswerOffMap = Grid->TryGetMaskAtLocation(AITank.GetActorLocation(), GridMaskOffMap);
	bool bAllViewersMatch = true;
	FString Details = FString::Printf(TEXT("at=%s hidden=%d"), *AITank.GetActorLocation().ToCompactString(),
	                                  AITank.IsHidden() ? 1 : 0);
	for (int32 Viewer = RTSPlayers::HumanPlayer; Viewer <= RTSPlayers::MaxPlayers; ++Viewer)
	{
		const bool bExpected = GetIsVisibleWithoutGrid(AITank, AIPlayer, Viewer);
		const bool bIsVisible = RTSFunctionLibrary::RTSIsVisibleTarget(&AITank, Viewer);
		const bool bIsVisibleOfOwner = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(&AITank, AIPlayer, Viewer);
		bAllViewersMatch = bAllViewersMatch && bIsVisible == bExpected && bIsVisibleOfOwner == bExpected;
		Details += FString::Printf(TEXT(" viewer%d=%d/%d/expected%d"), Viewer, bIsVisible ? 1 : 0,
		                           bIsVisibleOfOwner ? 1 : 0, bExpected ? 1 : 0);
	}
	const uint8 ExpectedMaskOffMap = GetVisibleToMaskWithoutGrid(AITank, AIPlayer);
	const uint8 MaskOffMap = RTSFunctionLibrary::RTSGetVisibleToMask(&AITank, AIPlayer);
	Details += FString::Printf(TEXT(" mask=%d expected_mask=%d"), MaskOffMap, ExpectedMaskOffMap);
	AITank.SetActorLocation(InsideLocation, false, nullptr, ETeleportType::TeleportPhysics);

	Check(FRTSHostVisibilityReads::GetIsEnabled() && not bHasGridAnswerOffMap, TEXT("off_map_spot_without_grid_answer"),
	      FString::Printf(TEXT("has_answer=%d"), bHasGridAnswerOffMap ? 1 : 0));
	Check(bAllViewersMatch && MaskOffMap == ExpectedMaskOffMap, TEXT("ai_tank_off_map_matches_rule_without_grid"),
	      Details);
	// Back on its spot outside the second human's vision the grid decides again.
	const bool bIsSeen = RTSFunctionLibrary::RTSIsVisibleTarget(&AITank, SecondHuman);
	const bool bIsSeenOfOwner = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(&AITank, AIPlayer, SecondHuman);
	const uint8 MaskBackInside = RTSFunctionLibrary::RTSGetVisibleToMask(&AITank, AIPlayer);
	Check(not bIsSeen && not bIsSeenOfOwner && not GetHasBit(MaskBackInside, SecondHuman),
	      TEXT("ai_tank_back_inside_unseen_by_second_human"), FString::Printf(
		      TEXT("visible=%d visible_of_owner=%d mask=%d"), bIsSeen ? 1 : 0, bIsSeenOfOwner ? 1 : 0,
		      MaskBackInside));
}

void UHostVisibilityReadsValidateSubsystem::RunUnsetOwnerChecks(AActor& HumanTank, AActor& PlayerOneTank)
{
	using namespace HostVisibilityReadsValidatePrivate;
	// Only the owner handed to the readers differs: both tanks keep their own.
	AActor* const Tanks[] = {&HumanTank, &PlayerOneTank};
	bool bAllMatch = true;
	FString Details;
	for (AActor* EachTank : Tanks)
	{
		for (int32 Viewer = RTSPlayers::HumanPlayer; Viewer <= RTSPlayers::MaxPlayers; ++Viewer)
		{
			const bool bAsUnset = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(EachTank, UnsetOwner, Viewer);
			const bool bAsFirstAI = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(
				EachTank, RTSPlayers::FirstAIPlayer, Viewer);
			bAllMatch = bAllMatch && bAsUnset == bAsFirstAI;
			Details += FString::Printf(TEXT(" viewer%d=%d/%d"), Viewer, bAsUnset ? 1 : 0, bAsFirstAI ? 1 : 0);
		}
		const uint8 MaskAsUnset = RTSFunctionLibrary::RTSGetVisibleToMask(EachTank, UnsetOwner);
		const uint8 MaskAsFirstAI = RTSFunctionLibrary::RTSGetVisibleToMask(EachTank, RTSPlayers::FirstAIPlayer);
		bAllMatch = bAllMatch && MaskAsUnset == MaskAsFirstAI;
		Details += FString::Printf(TEXT(" mask=%d/%d;"), MaskAsUnset, MaskAsFirstAI);
	}
	Check(FRTSHostVisibilityReads::GetIsEnabled() && bAllMatch, TEXT("unset_owner_judged_as_first_ai_player"),
	      Details);
}

void UHostVisibilityReadsValidateSubsystem::RunRestartChecks()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const UWorld* World = GetWorld();
	URTSHostVisibilitySubsystem* Grid = IsValid(World) ? World->GetSubsystem<URTSHostVisibilitySubsystem>() : nullptr;
	AActor* HumanTank = M_HumanTank.Get();
	if (not IsValid(Grid) || not Grid->GetIsActive() || not IsValid(HumanTank))
	{
		FailSetup(TEXT("grid_or_tank_lost_before_restart"));
		return;
	}
	uint8 MaskAtHumanTank = 0;
	Check(Grid->GetHasPicture() && Grid->GetIsReadByGameplay()
	      && Grid->TryGetMaskAtLocation(HumanTank->GetActorLocation(), MaskAtHumanTank),
	      TEXT("grid_has_picture_before_restart"), FString::Printf(TEXT("mask_at_second_human_tank=%d"),
	                                                               MaskAtHumanTank));
	Grid->RestartGrid();
	// The rebuild timer started again: no rebuild can run before this call returns.
	const bool bHasAnswer = Grid->TryGetMaskAtLocation(HumanTank->GetActorLocation(), MaskAtHumanTank);
	Check(Grid->GetIsActive() && FRTSHostVisibilityReads::GetIsEnabled() && Grid->GetIsReadByGameplay()
	      && not Grid->GetHasPicture() && not bHasAnswer, TEXT("restarted_grid_without_picture"), FString::Printf(
		      TEXT("active=%d has_picture=%d has_answer=%d"), Grid->GetIsActive() ? 1 : 0,
		      Grid->GetHasPicture() ? 1 : 0, bHasAnswer ? 1 : 0));
	// The reads are on and the grid has nothing to say yet: every answer is the one without a grid.
	CheckTanksMatchRuleWithoutGrid(TEXT("restarted"));
	M_RebuildCountAtChange = Grid->GetRebuildCount();
}

void UHostVisibilityReadsValidateSubsystem::RunAfterRestartChecks()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	const AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	AActor* AITank = M_AITank.Get();
	if (Grid == nullptr || not IsValid(FowManager) || not IsValid(AITank))
	{
		FailSetup(TEXT("tank_or_grid_lost_before_after_restart_checks"));
		return;
	}
	Check(Grid->GetHasPicture() && FRTSHostVisibilityReads::GetIsEnabled(), TEXT("grid_has_picture_after_rebuild"),
	      FString::Printf(TEXT("rebuilds=%d"), Grid->GetRebuildCount()));
	const EExpectedSight SecondHumanSight = GetExpectedSight(
		*FowManager, *Grid, To2D(AITank->GetActorLocation()), FRTSPlayers::GetFriendlyMask(SecondHuman));
	if (SecondHumanSight != EExpectedSight::Unseen)
	{
		FailSetup(TEXT("ai_tank_not_outside_second_human_vision_after_restart"), GetSightName(SecondHumanSight));
		return;
	}
	const bool bIsSeen = RTSFunctionLibrary::RTSIsVisibleTarget(AITank, SecondHuman);
	const uint8 AITankMask = RTSFunctionLibrary::RTSGetVisibleToMask(AITank, AIPlayer);
	Check(not bIsSeen && not GetHasBit(AITankMask, SecondHuman),
	      TEXT("ai_tank_outside_unseen_by_second_human_after_restart"), FString::Printf(
		      TEXT("visible=%d mask=%d"), bIsSeen ? 1 : 0, AITankMask));
}

void UHostVisibilityReadsValidateSubsystem::RunAlliedAIChecks(AActor& HumanTank, const AFowManager& FowManager)
{
	using namespace HostVisibilityReadsValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	if (Grid == nullptr)
	{
		FailSetup(TEXT("grid_lost_before_allied_ai_checks"));
		return;
	}
	const int32 TeamOfAIPlayer = FRTSPlayers::GetPlayerTeam(AIPlayer);
	FRTSPlayers::SetPlayerTeam(AIPlayer, FRTSPlayers::GetPlayerTeam(SecondHuman));
	const uint8 HostileAIBits = static_cast<uint8>(
		RTSPlayers::AllPlayersMask & ~FRTSHostVisibilityReads::GetHumanPlayersMask()
		& FRTSPlayers::GetHostileMask(SecondHuman));
	Check(FRTSPlayers::AreAllied(SecondHuman, AIPlayer) && FRTSPlayers::AreHostile(SecondHuman, HostileAIPlayer)
	      && HostileAIBits == FRTSPlayers::GetPlayerBit(HostileAIPlayer),
	      TEXT("ai_player_allied_to_second_human"), FString::Printf(TEXT("hostile_ai_bits=%d"), HostileAIBits));
	// The tank stands in the vision of its AI ally only: no AI player that fights the second human sees the spot.
	const EExpectedSight HostileAISight = GetExpectedSight(
		FowManager, *Grid, To2D(HumanTank.GetActorLocation()), HostileAIBits);
	if (HostileAISight != EExpectedSight::Unseen)
	{
		FailSetup(TEXT("second_human_tank_not_outside_hostile_ai_vision"), GetSightName(HostileAISight));
	}
	else
	{
		const uint8 MaskWhileAllied = RTSFunctionLibrary::RTSGetVisibleToMask(&HumanTank, SecondHuman);
		const bool bSeenByHostileAI = RTSFunctionLibrary::RTSIsVisibleTarget(&HumanTank, HostileAIPlayer);
		const bool bSeenByHostileAIOfOwner = RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(
			&HumanTank, SecondHuman, HostileAIPlayer);
		Check(not bSeenByHostileAI && not bSeenByHostileAIOfOwner && not GetHasBit(MaskWhileAllied, HostileAIPlayer),
		      TEXT("second_human_tank_unseen_by_hostile_ai_through_allied_ai_vision"), FString::Printf(
			      TEXT("visible=%d visible_of_owner=%d mask=%d"), bSeenByHostileAI ? 1 : 0,
			      bSeenByHostileAIOfOwner ? 1 : 0, MaskWhileAllied));
		// The AI players share one answer; the ally gets it too, as an AI ally of player 1 does for player 1's units.
		const bool bSeenByAlliedAI = RTSFunctionLibrary::RTSIsVisibleTarget(&HumanTank, AIPlayer);
		Check(bSeenByAlliedAI == bSeenByHostileAI
		      && GetHasBit(MaskWhileAllied, AIPlayer) == GetHasBit(MaskWhileAllied, HostileAIPlayer),
		      TEXT("allied_ai_gets_shared_ai_answer"), FString::Printf(
			      TEXT("visible=%d mask=%d"), bSeenByAlliedAI ? 1 : 0, MaskWhileAllied));
	}

	FRTSPlayers::SetPlayerTeam(AIPlayer, TeamOfAIPlayer);
	const uint8 MaskAfterSplit = RTSFunctionLibrary::RTSGetVisibleToMask(&HumanTank, SecondHuman);
	Check(FRTSPlayers::AreHostile(SecondHuman, AIPlayer)
	      && RTSFunctionLibrary::RTSIsVisibleTarget(&HumanTank, AIPlayer) && GetHasBit(MaskAfterSplit, AIPlayer),
	      TEXT("second_human_tank_seen_by_ai_after_team_split"), FString::Printf(TEXT("mask=%d"), MaskAfterSplit));
}

void UHostVisibilityReadsValidateSubsystem::RunBodyContactChecks()
{
	using namespace HostVisibilityReadsValidatePrivate;
	using DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog;
	UWorld* World = GetWorld();
	AActor* Body = IsValid(World) ? World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity) : nullptr;
	if (not IsValid(Body))
	{
		FailSetup(TEXT("body_contact_probe_not_spawned"));
		SetSecondSlotIsHuman(false);
		return;
	}
	Check(FRTSHostVisibilityReads::GetIsEnabled() && not FRTSHostVisibilityReads::GetIsHiddenFromBodyContact(*Body),
	      TEXT("shown_body_in_reach_with_second_human"));
	// Hidden the way the fog of player 1 hides a unit: hidden, collision on, marked.
	Body->SetActorHiddenInGame(true);
	Body->Tags.AddUnique(TagUnitHiddenByFog);
	Check(not FRTSHostVisibilityReads::GetIsHiddenFromBodyContact(*Body)
	      && not FRTSHostVisibilityReads::GetIsHiddenForNonFogReason(*Body),
	      TEXT("fog_hidden_body_in_reach_with_second_human"));
	Body->SetActorEnableCollision(false);
	Check(FRTSHostVisibilityReads::GetIsHiddenFromBodyContact(*Body),
	      TEXT("hidden_body_without_collision_out_of_reach_with_second_human"));
	Body->SetActorEnableCollision(true);
	Body->Tags.Remove(TagUnitHiddenByFog);
	Check(FRTSHostVisibilityReads::GetIsHiddenFromBodyContact(*Body)
	      && FRTSHostVisibilityReads::GetIsHiddenForNonFogReason(*Body),
	      TEXT("otherwise_hidden_body_out_of_reach_with_second_human"));

	// Back to one human player: hidden is hidden, whatever hides the body.
	Body->Tags.AddUnique(TagUnitHiddenByFog);
	SetSecondSlotIsHuman(false);
	Check(not FRTSHostVisibilityReads::GetIsEnabled()
	      && FRTSHostVisibilityReads::GetHumanPlayersMask() == RTSPlayers::HumanPlayerBit,
	      TEXT("reads_off_after_second_human_left"));
	Check(FRTSHostVisibilityReads::GetIsHiddenFromBodyContact(*Body),
	      TEXT("fog_hidden_body_out_of_reach_with_one_human"));
	Body->SetActorHiddenInGame(false);
	Check(not FRTSHostVisibilityReads::GetIsHiddenFromBodyContact(*Body), TEXT("shown_body_in_reach_with_one_human"));
	Body->Destroy();
	Check(URTSHostVisibilitySubsystem::GetIfActive(this) != nullptr, TEXT("grid_stays_on_for_its_switch"));
	CheckTanksMatchRuleWithoutGrid(TEXT("after"));
}

void UHostVisibilityReadsValidateSubsystem::RunRegistrationChecks()
{
	using namespace HostVisibilityReadsValidatePrivate;
	const UWorld* World = GetWorld();
	URTSPlayerStatesSubsystem* SlotTable = IsValid(World) ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr;
	ACPPController* FirstController = FRTS_Statics::GetRTSController(this);
	if (not IsValid(SlotTable) || not IsValid(FirstController))
	{
		FailSetup(TEXT("no_slot_table_or_controller"));
		return;
	}
	// The way a second person joins: a controller registered for the slot. The test has one controller only.
	const bool bRegistered = SlotTable->RegisterPlayerController(SecondHuman, FirstController);
	Check(bRegistered && FRTSHostVisibilityReads::GetIsEnabled()
	      && FRTSHostVisibilityReads::GetIsHumanViewer(SecondHuman),
	      TEXT("registering_second_controller_turns_reads_on"), FString::Printf(
		      TEXT("human_players_mask=%d"), FRTSHostVisibilityReads::GetHumanPlayersMask()));
	SlotTable->UnregisterPlayer(SecondHuman);
	Check(not FRTSHostVisibilityReads::GetIsEnabled()
	      && FRTSHostVisibilityReads::GetHumanPlayersMask() == RTSPlayers::HumanPlayerBit,
	      TEXT("unregistering_second_controller_turns_reads_off"), FString::Printf(
		      TEXT("human_players_mask=%d"), FRTSHostVisibilityReads::GetHumanPlayersMask()));
}

#endif
