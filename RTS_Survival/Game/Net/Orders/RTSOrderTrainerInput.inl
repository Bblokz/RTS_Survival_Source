void UTrainingMenuManager::HoldOrCancelOption(const FTrainingWidgetState& TrainingItem) const
{
	if (TrainingItem.ItemID.IsNone())
	{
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
