// Copyright (C) Bas Blokzijl - All rights reserved.

void USquadUnitAnimInstance::LogMissingCoverAnimationAssets(
	const ESquadIdleAnimationPose CoverPose) const
{
	// For prone cover without its own clips this is the crouch set the unit falls back to.
	const FSquadUnitCrouchCoverAnimationSet* FireInPlaceSet = FindFireInPlaceCoverAnimationSet(CoverPose);
	const bool bIsCrouchCover = FireInPlaceSet != nullptr;
	const FSquadUnitStandingCoverAnimationSet* StandingAnimationSet = GetStandingCoverAnimationSet();
	const UAnimSequence* ProtectedIdlePose = bIsCrouchCover
		? FireInPlaceSet->ProtectedIdlePose
		: StandingAnimationSet == nullptr ? nullptr : StandingAnimationSet->ProtectedIdlePose;
	const FSquadUnitCoverAimAssets* AimAssets = bIsCrouchCover
		? &FireInPlaceSet->AimAssets
		: StandingAnimationSet == nullptr ? nullptr : &StandingAnimationSet->PeekAimAssets;

	if (not IsValid(ProtectedIdlePose) && not IsValid(ResolveCoverIdlePose()))
	{
		UE_LOG(
			LogRTSSquadUnitCoverAnimation,
			Warning,
			TEXT("Cover pose %s has no protected idle animation configured on %s."),
			*UEnum::GetValueAsString(CoverPose),
			*GetClass()->GetName());
	}
	// A unit behind cover loops this clip for as long as it hides.
	constexpr float MaximumIdlePoseRootTravel = 10.0f;
	const float IdlePoseRootTravel = IsValid(ProtectedIdlePose)
		? SquadUnitCoverAnimLogStatics::GetLargestRootTravel(*ProtectedIdlePose)
		: 0.0f;
	if (IdlePoseRootTravel > MaximumIdlePoseRootTravel)
	{
		RTSFunctionLibrary::ReportError(
			"Cover ProtectedIdlePose " + ProtectedIdlePose->GetName() + " for " +
			UEnum::GetValueAsString(CoverPose) + " on " + GetClass()->GetName() + " moves its root by " +
			FString::SanitizeFloat(FMath::RoundToFloat(IdlePoseRootTravel)) +
			" cm. It is a transition clip, not a pose: the unit will step in and out of its cover in a loop. "
			"Assign a clip that stays in place.");
	}
	// The trench set's assets are optional: it falls back to the crouch clip and the regular standing aim.
	if (GetIsTrenchPose(CoverPose))
	{
		return;
	}
	if (AimAssets == nullptr || not IsValid(AimAssets->AimOffset))
	{
		UE_LOG(
			LogRTSSquadUnitCoverAnimation,
			Warning,
			TEXT("Cover pose %s has no aim offset configured on %s."),
			*UEnum::GetValueAsString(CoverPose),
			*GetClass()->GetName());
	}
	if (AimAssets == nullptr || not IsValid(AimAssets->BaseSequence))
	{
		UE_LOG(
			LogRTSSquadUnitCoverAnimation,
			Warning,
			TEXT("Cover pose %s has no aim base sequence configured on %s."),
			*UEnum::GetValueAsString(CoverPose),
			*GetClass()->GetName());
	}
}

void USquadUnitAnimInstance::LogCoverAimAssetSetup() const
{
	using SquadUnitCoverAnimLogStatics::LogAimAssetSetup;
	LogAimAssetSetup(
		TEXT("cover_crouch"),
		CoverAnimations.Crouch.AimAssets.AimOffset,
		CoverAnimations.Crouch.AimAssets.BaseSequence);
	LogAimAssetSetup(
		TEXT("cover_prone"),
		CoverAnimations.Prone.AimAssets.AimOffset,
		CoverAnimations.Prone.AimAssets.BaseSequence);
	LogAimAssetSetup(
		TEXT("cover_standing_left"),
		CoverAnimations.StandingLeft.PeekAimAssets.AimOffset,
		CoverAnimations.StandingLeft.PeekAimAssets.BaseSequence);
	LogAimAssetSetup(
		TEXT("cover_standing_right"),
		CoverAnimations.StandingRight.PeekAimAssets.AimOffset,
		CoverAnimations.StandingRight.PeekAimAssets.BaseSequence);
	LogAimAssetSetup(TEXT("regular_rifle"), AimOffsets.RifleAimOffset, AimOffsets.RifleAimOffsetSequence);
	LogAimAssetSetup(
		TEXT("regular_rifle_crouch"),
		AimOffsets.RifleCrouchAimOffset,
		AimOffsets.RifleCrouchAimOffsetSequence);
	LogAimAssetSetup(TEXT("regular_hip_crouch"), AimOffsets.HipCrouchAimOffset, AimOffsets.HipCrouchAimOffsetSequence);
	UE_LOG(
		LogRTSSquadUnitCoverAnimation,
		Verbose,
		TEXT("RTS_COVER_AIM_ASSETS role=cover_idle crouch=%s standing_left=%s standing_right=%s"),
		*SquadUnitCoverAnimLogStatics::DescribeSequenceAdditiveSetup(CoverAnimations.Crouch.ProtectedIdlePose),
		*SquadUnitCoverAnimLogStatics::DescribeSequenceAdditiveSetup(CoverAnimations.StandingLeft.ProtectedIdlePose),
		*SquadUnitCoverAnimLogStatics::DescribeSequenceAdditiveSetup(CoverAnimations.StandingRight.ProtectedIdlePose));
}
