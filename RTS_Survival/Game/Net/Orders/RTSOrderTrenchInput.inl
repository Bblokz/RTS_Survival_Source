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
	if (FRTSPlayers::HasMatchRoles())
	{
		// The preview stays until the host's receipt.
		SendTrenchOrders(*PlayerController);
		return false;
	}
	// In the order of the drag: behind a crossing the trench joins what the part before it leaves of the crossed one.
	const TArray<FFieldTrenchCrossingLeg> Legs = MoveTemp(M_CrossingLegs);
	M_CrossingLegs.Reset();
#if RTS_WITH_MAP_TESTS
	M_LastConfirmedLegs.Reset();
#endif
	for (const FFieldTrenchCrossingLeg& Leg : Legs)
	{
		if (ARTSFieldTrench* JunctionPreview = Leg.JunctionPreview.Get())
		{
			JunctionPreview->Destroy();
		}
		if (ARTSFieldTrench* LegTrench = Leg.Preview.Get())
		{
			ConfirmTrench(*PlayerController, *LegTrench);
		}
#if RTS_WITH_MAP_TESTS
		M_LastConfirmedLegs.Add(Leg.Preview);
#endif
	}
	ConfirmTrench(*PlayerController, *M_PreviewTrench);
	M_LastConfirmedTrench = M_PreviewTrench;
	// Handed over: the trench digs itself from here on and must outlive the placement.
	M_PreviewTrench = nullptr;
	if (PlayerController->GetIsGameOnPause() && PlayerController->GetIsShiftPressed())
	{
		// Keep the trainer, cost and radii. The confirmed actor owns the old plan.
		M_Phase = EFieldTrenchPlacementPhase::Hovering;
		M_LastPlanPath.Reset();
		M_PlannedPieces.Reset();
		M_EndJoin.Reset();
		UpdateHover();
		return false;
	}
	ResetPlacement();
	return true;
}

void UFieldTrenchPlacementComponent::ConfirmTrench(ACPPController& PlayerController, ARTSFieldTrench& Trench) const
{
	// The trench claims the anchor its plan starts at.
	FRTSPlayerCommand StartTrenchCommand;
	StartTrenchCommand.Type = ERTSPlayerCommandType::StartFieldTrench;
	StartTrenchCommand.Target.Actor = &Trench;
	StartTrenchCommand.OwningPlayer = FieldTrenchPlacementPrivate::PlayerOwnedTeam;
	StartTrenchCommand.ResourceCosts = M_CostPerPiece;
	FRTSPlayerCommandResult StartTrenchResult;
	FRTSPlayerCommandRouter::Submit(PlayerController, StartTrenchCommand, StartTrenchResult);
}

bool UFieldTrenchPlacementComponent::SendTrenchOrders(ACPPController& PlayerController)
{
	UTrainerComponent* const Producer = M_Trainer.Get();
	if (not IsValid(Producer))
	{
		return false;
	}
	const auto GetPathOnGround = [](const TArray<FVector2D>& Path, const float Height)
	{
		TArray<FVector> GroundPath;
		for (const FVector2D& Point : Path)
		{
			GroundPath.Emplace(Point, Height);
		}
		return GroundPath;
	};
	TArray<TArray<FVector>> Paths;
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		Paths.Add(GetPathOnGround(Leg.PlanPath, Leg.StartHeight));
	}
	Paths.Add(GetPathOnGround(M_LastPlanPath, M_StartHeight));
	const uint32 OrderId = SendTrenchOrder(PlayerController, *Producer, Paths[0]).PendingId;
	if (OrderId == 0)
	{
		// Such as a second click while the first is not answered yet; what waits for that one stays.
		return false;
	}
	Paths.RemoveAt(0);
	M_WaitingPaths = MoveTemp(Paths);
	M_WaitingTrainer = Producer;
	M_WaitingOrderId = OrderId;
	if (not M_OrderReceiptHandle.IsValid())
	{
		M_OrderReceiptHandle = FRTSOrderFeedback::Notice.AddUObject(this, &UFieldTrenchPlacementComponent::OnOrderReceipt);
	}
	return true;
}

FRTSPlayerCommandResult UFieldTrenchPlacementComponent::SendTrenchOrder(
	ACPPController& PlayerController,
	UTrainerComponent& Producer,
	const TArray<FVector>& Path)
{
	FRTSPlayerCommand StartTrenchCommand;
	StartTrenchCommand.Type = ERTSPlayerCommandType::StartFieldTrench;
	StartTrenchCommand.SubObject.LocalObjectPointer = &Producer;
	StartTrenchCommand.SubObject.Owner.Actor = Producer.GetOwner();
	StartTrenchCommand.OrderPath = Path;
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(PlayerController, StartTrenchCommand, Result);
	return Result;
}

void UFieldTrenchPlacementComponent::OnOrderReceipt(
	UWorld& World,
	const FRTSOrderIntent& Intent,
	const FRTSOrderReceipt& Receipt)
{
	if (&World != GetWorld() || Receipt.Id != M_WaitingOrderId || M_WaitingPaths.IsEmpty())
	{
		return;
	}
	// Each is sent once: sending an order gives a notice as well.
	const TArray<TArray<FVector>> Paths = MoveTemp(M_WaitingPaths);
	M_WaitingPaths.Reset();
	M_WaitingOrderId = 0;
	ACPPController* PlayerController = GetPlayerController();
	UTrainerComponent* const Producer = M_WaitingTrainer.Get();
	if (not Receipt.Accepted || not IsValid(PlayerController) || not IsValid(Producer))
	{
		// Without the first part there is nothing to join; the player was told why it was refused.
		return;
	}
	for (const TArray<FVector>& Path : Paths)
	{
		const bool bIsOtherPlacementWaiting = FRTSOrderSession::HasPendingPlacement(*PlayerController);
		SendTrenchOrder(*PlayerController, *Producer, Path);
		if (not bIsOtherPlacementWaiting)
		{
			// The player may have opened another placement since the click; the receipt of this part must not close it.
			FRTSOrderSession::DetachPreview(*PlayerController);
		}
	}
}
