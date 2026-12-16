// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

// ---------------------------------------------------------------------------------------------------------------
// 1. click_select: a left click on a player unit selects exactly that unit
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_ClickSelect()
{
	AActor* Tank = M_FirstTank.Get();
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(Tank, HitLocation, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	if (not LeftClick())
	{
		FailCaseSetup(TEXT("the controller has no PrimaryClick function"));
		return;
	}
	FString SelectionDetails;
	const bool bOnlyTankSelected = GetIsSelectionExactly({Tank}, SelectionDetails);
	Check(bOnlyTankSelected, TEXT("click_select_selects_only_the_clicked_unit"), SelectionDetails);
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 2. move_order: a right click on open ground moves the selected unit there
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_MoveOrder()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (M_Step == 2)
	{
		if (GetStepRealSeconds() >= StepSettleRealSeconds)
		{
			MoveOrder_IssueAndCheck(*Tank);
		}
		return;
	}
	const float Distance = FVector::Dist2D(Tank->GetActorLocation(), M_OrderLocation);
	const bool bIsNearer = Distance <= M_OrderStartDistance - MoveProgressCm;
	if (not bIsNearer && GetStepGameSeconds() < MoveProgressTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsNearer, TEXT("move_order_unit_gets_nearer_the_target"),
	      FString::Printf(TEXT("start_distance=%.0f distance=%.0f"), M_OrderStartDistance, Distance));
	FinishCase();
}

void UPlayerInputTestSubsystem::MoveOrder_IssueAndCheck(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	FVector Spot;
	FString Reason = TEXT("no free ground spot on the unit field");
	if (not PickGroundSpotAwayFromUnits(0, Spot) || not PointCursorAt(Spot, nullptr, M_OrderLocation, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	if (not RightClick())
	{
		FailCaseSetup(TEXT("the controller has no SecondaryClickStart/SecondaryClick functions"));
		return;
	}
	CheckMoveOrderOfUnit(Tank, M_OrderLocation, MoveDestinationToleranceCm, TEXT("move_order"));
	M_OrderStartDistance = FVector::Dist2D(Tank.GetActorLocation(), M_OrderLocation);
	AdvanceStep();
}

void UPlayerInputTestSubsystem::CheckMoveOrderOfUnit(AActor& Unit, const FVector& ClickedLocation,
                                                     const float ToleranceCm, const FString& CheckName)
{
	ICommands* Commands = Cast<ICommands>(&Unit);
	TArray<FQueueCommand> QueuedCommands;
	const bool bQueueRead = PlayerInputTestPrivate::ReadQueuedCommands(&Unit, QueuedCommands);
	const EAbilityID ActiveCommand = Commands != nullptr ? Commands->GetActiveCommandID() : EAbilityID::IdNoAbility;
	Check(ActiveCommand == EAbilityID::IdMove, CheckName + TEXT("_active_command_is_move"),
	      Unit.GetName() + TEXT(" active=") + UEnum::GetValueAsString(ActiveCommand));
	const bool bOneMove = bQueueRead && QueuedCommands.Num() == 1
		&& QueuedCommands[0].CommandType == EAbilityID::IdMove;
	const float DestinationError = bOneMove
		                               ? FVector::Dist2D(QueuedCommands[0].TargetLocation, ClickedLocation)
		                               : -1.f;
	Check(bOneMove && DestinationError <= ToleranceCm, CheckName + TEXT("_destination_is_the_clicked_ground"),
	      FString::Printf(TEXT("%s queue_read=%d queued=%d destination_error=%.0f tolerance=%.0f"), *Unit.GetName(),
	                      bQueueRead ? 1 : 0, QueuedCommands.Num(), DestinationError, ToleranceCm));
}

// ---------------------------------------------------------------------------------------------------------------
// 3. attack_order: a right click on an enemy unit orders an attack on it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_AttackOrder()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		M_Enemy = SpawnTank(EnemyTankPath, M_UnitField + EnemyOffset, EnemyPlayer);
		if (not M_Enemy.IsValid())
		{
			FailCaseSetup(TEXT("the enemy tank could not be spawned"));
			return;
		}
		MakeInvulnerable(M_Enemy.Get());
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() < UnitSettleRealSeconds)
	{
		return;
	}
	if (not M_Enemy.IsValid())
	{
		FailCaseSetup(TEXT("the enemy tank did not survive until the click"));
		return;
	}
	AttackOrder_IssueAndCheck(*Tank, *M_Enemy.Get());
}

void UPlayerInputTestSubsystem::AttackOrder_IssueAndCheck(AActor& Tank, AActor& Enemy)
{
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Enemy, HitLocation, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	if (not RightClick())
	{
		FailCaseSetup(TEXT("the controller has no SecondaryClickStart/SecondaryClick functions"));
		return;
	}
	ICommands* Commands = Cast<ICommands>(&Tank);
	const EAbilityID ActiveCommand = Commands != nullptr ? Commands->GetActiveCommandID() : EAbilityID::IdNoAbility;
	const AActor* Target = Commands != nullptr ? Commands->GetActiveCommandTargetActor() : nullptr;
	Check(ActiveCommand == EAbilityID::IdAttack, TEXT("attack_order_active_command_is_attack"),
	      TEXT("active=") + UEnum::GetValueAsString(ActiveCommand));
	Check(IsValid(Target) && PlayerInputTestPrivate::GetIsActorPartOf(Target, &Enemy),
	      TEXT("attack_order_targets_the_clicked_enemy"),
	      FString::Printf(TEXT("target=%s enemy=%s"), *GetNameSafe(Target), *Enemy.GetName()));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 4. shift_queue: with shift held, two right clicks queue two moves in order
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_ShiftQueue()
{
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() >= PlayerInputTestPrivate::StepSettleRealSeconds)
	{
		ShiftQueue_IssueAndCheck(*Tank);
	}
}

void UPlayerInputTestSubsystem::ShiftQueue_IssueAndCheck(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	FVector FirstSpot;
	FVector SecondSpot;
	FVector FirstHit;
	FVector SecondHit;
	FString Reason = TEXT("no two free ground spots on the unit field");
	if (not PickGroundSpotAwayFromUnits(0, FirstSpot) || not PickGroundSpotAwayFromUnits(1, SecondSpot)
		|| not SetModifierHeld(ShiftHeldProperty, true))
	{
		FailCaseSetup(Reason + TEXT(" or no bIsHoldingShift flag on the controller"));
		return;
	}
	// The setup failure path releases shift again: FinishCase leads to the next case's input reset.
	const bool bClicked = PointCursorAt(FirstSpot, nullptr, FirstHit, Reason) && RightClick()
		&& PointCursorAt(SecondSpot, nullptr, SecondHit, Reason) && RightClick();
	(void)SetModifierHeld(ShiftHeldProperty, false);
	if (not bClicked)
	{
		FailCaseSetup(Reason);
		return;
	}
	TArray<FQueueCommand> QueuedCommands;
	const bool bQueueRead = ReadQueuedCommands(&Tank, QueuedCommands);
	const bool bTwoMoves = bQueueRead && QueuedCommands.Num() == 2
		&& QueuedCommands[0].CommandType == EAbilityID::IdMove && QueuedCommands[1].CommandType == EAbilityID::IdMove;
	const float FirstError = bTwoMoves ? FVector::Dist2D(QueuedCommands[0].TargetLocation, FirstHit) : -1.f;
	const float SecondError = bTwoMoves ? FVector::Dist2D(QueuedCommands[1].TargetLocation, SecondHit) : -1.f;
	Check(bTwoMoves, TEXT("shift_queue_holds_two_moves"),
	      FString::Printf(TEXT("queue_read=%d queued=%d"), bQueueRead ? 1 : 0, QueuedCommands.Num()));
	Check(bTwoMoves && FirstError <= MoveDestinationToleranceCm && SecondError <= MoveDestinationToleranceCm,
	      TEXT("shift_queue_moves_are_in_click_order"),
	      FString::Printf(TEXT("first_error=%.0f second_error=%.0f"), FirstError, SecondError));
	const ACPPController* Controller = GetController();
	Check(IsValid(Controller) && not Controller->GetIsShiftPressed(), TEXT("shift_queue_shift_released_after"));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 5. stop: the Stop action button hotkey empties the queue
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Stop()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	if (M_Step > 2)
	{
		Stop_PressAndCheck(*Tank);
		return;
	}
	// Something to stop: a move that is still running when the hotkey is pressed.
	FVector Spot;
	FVector HitLocation;
	FString Reason = TEXT("no free ground spot on the unit field");
	ICommands* Commands = Cast<ICommands>(Tank);
	if (not PickGroundSpotAwayFromUnits(0, Spot) || not PointCursorAt(Spot, nullptr, HitLocation, Reason)
		|| not RightClick() || Commands == nullptr || Commands->GetActiveCommandID() != EAbilityID::IdMove)
	{
		FailCaseSetup(Reason + TEXT(" (or the right click gave no move to stop)"));
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Stop_PressAndCheck(AActor& Tank)
{
	const int32 StopButtonIndex = FindAbilityIndex(&Tank, EAbilityID::IdStop);
	if (StopButtonIndex == INDEX_NONE)
	{
		FailCaseSetup(TEXT("the tank's command card has no Stop ability"));
		return;
	}
	if (not CallControllerFunctionWithIndex(PlayerInputTestPrivate::ActionButtonShortCutFunction, StopButtonIndex))
	{
		FailCaseSetup(TEXT("the controller has no OnActionButtonShortCut(int32) function"));
		return;
	}
	FString OrderDetails;
	const bool bWithoutOrders = GetIsUnitWithoutOrders(&Tank, OrderDetails);
	Check(bWithoutOrders, TEXT("stop_hotkey_leaves_unit_idle_with_empty_queue"), OrderDetails);
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 6. ability_arm_cancel: an armed ability is cancelled by right click and by Escape, and issued by a left click
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_AbilityArmCancel()
{
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		if (not AbilityArmCancel_FindAbility(*Tank))
		{
			FailCaseSetup(TEXT("the tank's command card has no ability that waits for a target click"
				" (rotate towards, reverse move or patrol)"));
			return;
		}
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() < PlayerInputTestPrivate::StepSettleRealSeconds)
	{
		return;
	}
	if (M_Step == 2)
	{
		AbilityArmCancel_RightClickCancels(*Tank);
		return;
	}
	if (M_Step == 3)
	{
		AbilityArmCancel_EscapeCancels(*Tank);
		return;
	}
	AbilityArmCancel_ClickIssues(*Tank);
}

bool UPlayerInputTestSubsystem::AbilityArmCancel_FindAbility(AActor& Tank)
{
	// Each of these arms on its button and gives a command of its own id on the next left click.
	static constexpr EAbilityID ArmedAbilities[] = {
		EAbilityID::IdRotateTowards, EAbilityID::IdReverseMove, EAbilityID::IdPatrol
	};
	for (const EAbilityID Ability : ArmedAbilities)
	{
		const int32 ButtonIndex = FindAbilityIndex(&Tank, Ability);
		if (ButtonIndex != INDEX_NONE)
		{
			M_ArmedAbility = Ability;
			M_ArmedAbilityIndex = ButtonIndex;
			return true;
		}
	}
	return false;
}

void UPlayerInputTestSubsystem::AbilityArmCancel_RightClickCancels(AActor& Tank)
{
	ACPPController* Controller = GetController();
	FVector Spot;
	FVector HitLocation;
	FString Reason = TEXT("no free ground spot beside the tank");
	// What a click on the action button does.
	Controller->ActivateActionButton(M_ArmedAbilityIndex);
	if (not PickGroundSpotBesideUnit(Tank, Spot) || not PointCursorAt(Spot, nullptr, HitLocation, Reason)
		|| not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	FString OrderDetails;
	// Unarmed, this right click would have been a move order.
	Check(GetIsUnitWithoutOrders(&Tank, OrderDetails), TEXT("ability_arm_cancel_right_click_gives_no_order"),
	      OrderDetails);
	// Still armed, this left click would issue the ability.
	(void)LeftClick();
	Check(GetIsUnitWithoutOrders(&Tank, OrderDetails), TEXT("ability_arm_cancel_right_click_disarms"), OrderDetails);
	AdvanceStep();
}

void UPlayerInputTestSubsystem::AbilityArmCancel_EscapeCancels(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	ACPPController* Controller = GetController();
	FVector Spot;
	FVector HitLocation;
	FString Reason = TEXT("no free ground spot beside the tank");
	if (not PickGroundSpotBesideUnit(Tank, Spot) || not PointCursorAt(Spot, nullptr, HitLocation, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	Controller->ActivateActionButton(M_ArmedAbilityIndex);
	if (not CallControllerFunction(EscapeFunction))
	{
		FailCaseSetup(TEXT("the controller has no OnHitEscape function"));
		return;
	}
	// Escape with nothing armed opens the escape menu, which pauses the game.
	const bool bMenuOpened = Controller->GetIsGameOnPause();
	Check(not bMenuOpened, TEXT("ability_arm_cancel_escape_opens_no_menu"));
	(void)LeftClick();
	FString OrderDetails;
	Check(GetIsUnitWithoutOrders(&Tank, OrderDetails), TEXT("ability_arm_cancel_escape_disarms"), OrderDetails);
	AdvanceStep();
}

void UPlayerInputTestSubsystem::AbilityArmCancel_ClickIssues(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	ACPPController* Controller = GetController();
	if (Controller->GetIsGameOnPause())
	{
		// The escape step left the menu open; a second Escape closes it (ignored on the frame after the first).
		(void)CallControllerFunction(EscapeFunction);
		return;
	}
	FVector Spot;
	FVector HitLocation;
	FString Reason = TEXT("no free ground spot beside the tank");
	if (not PickGroundSpotBesideUnit(Tank, Spot) || not PointCursorAt(Spot, nullptr, HitLocation, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	Controller->ActivateActionButton(M_ArmedAbilityIndex);
	(void)LeftClick();
	ICommands* Commands = Cast<ICommands>(&Tank);
	const bool bIssued = Commands != nullptr && Commands->GetHasCommandInQueue(M_ArmedAbility);
	Check(bIssued, TEXT("ability_arm_cancel_left_click_issues_the_ability"),
	      FString::Printf(TEXT("ability=%s active=%s"), *UEnum::GetValueAsString(M_ArmedAbility),
	                      Commands != nullptr ? *UEnum::GetValueAsString(Commands->GetActiveCommandID()) : TEXT("?")));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 7. control_group: control + group key assigns the selection, the group key alone brings it back
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_ControlGroup()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	FString SelectionDetails;
	const bool bAssigned = GetIsSelectionExactly({Tank}, SelectionDetails)
		&& SetModifierHeld(ControlHeldProperty, true)
		&& CallControllerFunctionWithIndex(UseControlGroupFunction, ControlGroupIndex);
	(void)SetModifierHeld(ControlHeldProperty, false);
	if (not bAssigned)
	{
		FailCaseSetup(TEXT("the tank could not be selected and assigned with control + UseControlGroup: ")
			+ SelectionDetails);
		return;
	}
	ClearSelection();
	Check(GetIsSelectionExactly({}, SelectionDetails), TEXT("control_group_selection_cleared_before_recall"),
	      SelectionDetails);
	(void)CallControllerFunctionWithIndex(UseControlGroupFunction, ControlGroupIndex);
	Check(GetIsSelectionExactly({Tank}, SelectionDetails), TEXT("control_group_recall_restores_the_selection"),
	      SelectionDetails);
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 8. multi_select_move: one right click moves every unit of a marquee selection
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_MultiSelectMove()
{
	AActor* FirstTank = M_FirstTank.Get();
	AActor* SecondTank = M_SecondTank.Get();
	ACPPController* Controller = GetController();
	ASelectablePawnMaster* FirstPawn = Cast<ASelectablePawnMaster>(FirstTank);
	ASelectablePawnMaster* SecondPawn = Cast<ASelectablePawnMaster>(SecondTank);
	if (not IsValid(FirstPawn) || not IsValid(SecondPawn))
	{
		FailCaseSetup(TEXT("the two player tanks are not both alive"));
		return;
	}
	if (M_Step == 1)
	{
		// What releasing a selection box around both tanks does.
		Controller->SelectUnitsFromMarquee(TArray<ASquadUnit*>(), TArray<ASelectableActorObjectsMaster*>(),
		                                   {FirstPawn, SecondPawn});
		FString SelectionDetails;
		if (not GetIsSelectionExactly({FirstTank, SecondTank}, SelectionDetails))
		{
			FailCaseSetup(TEXT("the marquee did not select both tanks: ") + SelectionDetails);
			return;
		}
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() >= PlayerInputTestPrivate::StepSettleRealSeconds)
	{
		MultiSelectMove_IssueAndCheck(*FirstTank, *SecondTank);
	}
}

void UPlayerInputTestSubsystem::MultiSelectMove_IssueAndCheck(AActor& FirstTank, AActor& SecondTank)
{
	using namespace PlayerInputTestPrivate;
	FVector Spot;
	FVector HitLocation;
	FString Reason = TEXT("no free ground spot on the unit field");
	if (not PickGroundSpotAwayFromUnits(0, Spot) || not PointCursorAt(Spot, nullptr, HitLocation, Reason)
		|| not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	CheckMoveOrderOfUnit(FirstTank, HitLocation, FormationDestinationToleranceCm, TEXT("multi_select_move_first_unit"));
	CheckMoveOrderOfUnit(SecondTank, HitLocation, FormationDestinationToleranceCm,
	                     TEXT("multi_select_move_second_unit"));
	FinishCase();
}

#endif
