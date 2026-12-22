bool UFieldTrenchPlacementComponent::OnPrimaryClick(const FVector& ClickedLocation)
{
	using namespace FieldTrenchPlacementPrivate;
	ACPPController* PlayerController = GetPlayerController();
	if (not GetIsPlacing() || not IsValid(PlayerController))
	{
		return true;
	}
	if (M_Phase == EFieldTrenchPlacementPhase::Hovering)
	{
		return BeginDrawing(ClickedLocation, *PlayerController);
	}
	if (not IsValid(M_PreviewTrench))
	{
		return true;
	}
	UpdateDrawing();
	if (M_PlannedPieces.IsEmpty())
	{
		// Nothing of it lies where the player may build.
		PlayerController->DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	// The trench claims the anchor its plan starts at.
	FRTSPlayerCommand StartTrenchCommand;
	StartTrenchCommand.Type = ERTSPlayerCommandType::StartFieldTrench;
	if (FRTSPlayers::HasMatchRoles())
	{
		auto* const Producer = M_Trainer.Get();
		if (not IsValid(Producer))
		{
			return false;
		}
		StartTrenchCommand.SubObject.LocalObjectPointer = Producer;
		StartTrenchCommand.SubObject.Owner.Actor = Producer->GetOwner();
		for (const FVector2D& Anchor : M_LastPlanPath)
		{
			StartTrenchCommand.OrderPath.Emplace(Anchor, M_StartHeight);
		}
		FRTSPlayerCommandResult Pending;
		FRTSPlayerCommandRouter::Submit(*PlayerController, StartTrenchCommand, Pending);
		return false;
	}
	StartTrenchCommand.Target.Actor = M_PreviewTrench.Get();
	StartTrenchCommand.OwningPlayer = PlayerOwnedTeam;
	StartTrenchCommand.ResourceCosts = M_CostPerPiece;
	FRTSPlayerCommandResult StartTrenchResult;
	FRTSPlayerCommandRouter::Submit(*PlayerController, StartTrenchCommand, StartTrenchResult);
	M_LastConfirmedTrench = M_PreviewTrench;
	// Handed over: the trench digs itself from here on and must outlive the placement.
	M_PreviewTrench = nullptr;
	if (PlayerController->GetIsGameOnPause() && PlayerController->GetIsShiftPressed())
	{
		// Keep the trainer, cost and radii. The confirmed actor owns the old plan.
		M_Phase = EFieldTrenchPlacementPhase::Hovering;
		M_LastPlanPath.Reset();
		M_PlannedPieces.Reset();
		M_EndAnchor.Reset();
		UpdateHover();
		return false;
	}
	ResetPlacement();
	return true;
}
