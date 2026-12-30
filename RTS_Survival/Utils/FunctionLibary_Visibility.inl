uint8 RTSFunctionLibrary::RTSGetVisibleToMask(const AActor* AliveActor, const int32 TargetOwner)
{
	if (AliveActor == nullptr || RTSVehicleFooting::GetIsUnderGround(*AliveActor))
	{
		return 0;
	}
	// Off in every game with one human player: one test of a flag, then the path below as it always was.
	if (UNLIKELY(FRTSHostVisibilityReads::GetIsEnabled()))
	{
		uint8 VisibleToMaskInGrid = 0;
		if (RTSTargetVisibility::TryGetVisibleToMaskInGrid(*AliveActor, TargetOwner, VisibleToMaskInGrid))
		{
			return VisibleToMaskInGrid;
		}
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		return EnemyMissionPlayers::Visibility(FRTSPlayers::CaptureRoles(), not AliveActor->IsHidden(),
			RTSTargetVisibility::GetIsVisibleToAIPlayers(*AliveActor, TargetOwner));
	}
	uint8 VisibleToMask = 0;
	if (not AliveActor->IsHidden())
	{
		VisibleToMask |= RTSPlayers::HumanPlayerBit;
	}
	if (RTSTargetVisibility::GetIsVisibleToAIPlayers(*AliveActor, TargetOwner))
	{
		VisibleToMask |= RTSPlayers::AIPlayersMask;
	}
	return VisibleToMask;
}
