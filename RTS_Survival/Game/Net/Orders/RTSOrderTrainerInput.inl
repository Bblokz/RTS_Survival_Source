void UTrainingMenuManager::HoldOrCancelOption(const FTrainingWidgetState& TrainingItem) const
{
	if (TrainingItem.ItemID.IsNone())
	{
		return;
	}
	const EBuildingExpansionType BuildingType = static_cast<EBuildingExpansionType>(TrainingItem.ItemID.SubtypeValue);
	const bool bIsBay = TrainingItem.ItemID.UnitType == EAllUnitType::UNType_BuildingExpansion &&
		ShieldRailDepot::GetItem(BuildingType) == EShieldRailDepotItem::HQBay;
	if (bIsBay)
	{
		// It goes up beside the queue.
		const ACPPController* Controller = M_MainGameUI->GetPlayerController();
		const UShieldRailPlacementComponent* Placement = IsValid(Controller) ? Controller->GetShieldRailPlacement() : nullptr;
		if (IsValid(Placement) && Placement->CancelBay(BuildingType))
		{
			PlayAnnouncerTrainingSound(EAnnouncerVoiceLineType::Cancelled);
		}
		return;
	}
	if (M_PrimarySelectedTrainer->GetIsOptionOnHold(TrainingItem.ItemID))
	{
		RemoveLastOptionFromQueue(TrainingItem.ItemID);
		if (not FRTSPlayers::HasMatchRoles())
		{
			PlayAnnouncerTrainingSound(EAnnouncerVoiceLineType::Cancelled);
		}
		return;
	}
	constexpr bool bHold = true;
	FRTSPlayerCommand HoldCommand;
	HoldCommand.Type = ERTSPlayerCommandType::TrainerSetOptionOnHold;
	HoldCommand.TrainingOption = TrainingItem.ItemID;
	HoldCommand.SetFlag(RTSPlayerCommandFlags::Enable, bHold);
	if (TrainingMenuPlayerCommands::SubmitToTrainer(M_MainGameUI, M_PrimarySelectedTrainer, HoldCommand))
	{
		PlayAnnouncerTrainingSound(EAnnouncerVoiceLineType::OnHold);
	}
}
