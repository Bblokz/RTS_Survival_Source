void UAOEBehaviourComponent::ApplyAnimatedFeedbackForTargets(
	const TArray<UBehaviourComp*>& BehaviourComponentsInRange) const
{
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSNetFeedback::Area(*this, BehaviourComponentsInRange);
		return;
	}
	if (AOEBehaviourSettings.IconSettings.bUseIcons)
	{
		ApplyIconsForTargets(BehaviourComponentsInRange);
		return;
	}

	ApplyTextForTargets(BehaviourComponentsInRange);
}

void UAOEBehaviourComponent::ApplyTextForTargets(const TArray<UBehaviourComp*>& BehaviourComponentsInRange) const
{
	if (not AOEBehaviourSettings.TextSettings.bUseText)
	{
		return;
	}

	if (not GetIsValidAnimatedTextWidgetPoolManager())
	{
		return;
	}

	for (UBehaviourComp* BehaviourComponent : BehaviourComponentsInRange)
	{
		if (not IsValid(BehaviourComponent))
		{
			continue;
		}

		AActor* TargetActor = BehaviourComponent->GetOwner();
		if (not IsValid(TargetActor))
		{
			continue;
		}

		M_AnimatedTextWidgetPoolManager->ShowAnimatedTextAttachedToActor(
			AOEBehaviourSettings.TextSettings.TextOnSubjects,
			TargetActor,
			AOEBehaviourSettings.TextSettings.TextOffset,
			AOEBehaviourSettings.TextSettings.bAutoWrap,
			AOEBehaviourSettings.TextSettings.InWrapAt,
			AOEBehaviourSettings.TextSettings.InJustification,
			AOEBehaviourSettings.TextSettings.InSettings);
	}
}

void UAOEBehaviourComponent::ApplyIconsForTargets(
	const TArray<UBehaviourComp*>& BehaviourComponentsInRange) const
{
	const FBehaviourIconSettings& IconSettings = AOEBehaviourSettings.IconSettings;
	if (IconSettings.IconType == ERTSVerticalAnimatedIcon::None)
	{
		return;
	}

	if (not GetIsValidAnimatedIconWidgetPoolManager())
	{
		return;
	}

	for (UBehaviourComp* BehaviourComponent : BehaviourComponentsInRange)
	{
		ApplyIconForTarget(BehaviourComponent);
	}
}

void UAOEBehaviourComponent::ApplyIconForTarget(UBehaviourComp* BehaviourComponent) const
{
	if (not IsValid(BehaviourComponent))
	{
		return;
	}

	AActor* TargetActor = BehaviourComponent->GetOwner();
	if (not IsValid(TargetActor))
	{
		return;
	}

	const FBehaviourIconSettings& IconSettings = AOEBehaviourSettings.IconSettings;
	if (IconSettings.bOverrideAnimationSettings)
	{
		M_AnimatedIconWidgetPoolManager->ShowAnimatedIconAttachedToActorWithSettings(
			IconSettings.IconType,
			TargetActor,
			IconSettings.LocalOffset,
			IconSettings.AnimationSettings);
		return;
	}

	M_AnimatedIconWidgetPoolManager->ShowAnimatedIconAttachedToActor(
		IconSettings.IconType,
		TargetActor,
		IconSettings.LocalOffset);
}
