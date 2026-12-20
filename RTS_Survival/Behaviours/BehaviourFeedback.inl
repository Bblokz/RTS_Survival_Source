bool UBehaviourComp::ShowAnimatedFeedback(const FBehaviourCompAnimatedFeedbackState& State)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		return FRTSNetFeedback::Behaviour(GetOwner(), State.Behaviour.Get());
	}
	if (State.DisplaySettings.IsType<FBehaviourIconSettings>())
	{
		return ShowAnimatedIconForOwner(State.DisplaySettings.Get<FBehaviourIconSettings>());
	}
	return ShowAnimatedTextForOwner(State.DisplaySettings.Get<FBehaviourTextSettings>());
}

bool UBehaviourComp::ShowAnimatedTextForOwner(const FBehaviourTextSettings& TextSettings)
{
	AActor* Owner = GetOwner();
	if (not IsValid(Owner) || not EnsureAnimatedTextWidgetPoolManager())
	{
		return false;
	}
	return M_AnimatedTextWidgetPoolManager->ShowAnimatedTextAttachedToActor(
		TextSettings.TextOnSubjects, Owner, TextSettings.TextOffset, TextSettings.bAutoWrap,
		TextSettings.InWrapAt, TextSettings.InJustification, TextSettings.InSettings);
}

bool UBehaviourComp::ShowAnimatedIconForOwner(const FBehaviourIconSettings& IconSettings)
{
	if (IconSettings.IconType == ERTSVerticalAnimatedIcon::None)
	{
		return false;
	}
	AActor* Owner = GetOwner();
	if (not IsValid(Owner) || not EnsureAnimatedIconWidgetPoolManager())
	{
		return false;
	}
	if (IconSettings.bOverrideAnimationSettings)
	{
		return M_AnimatedIconWidgetPoolManager->ShowAnimatedIconAttachedToActorWithSettings(
			IconSettings.IconType, Owner, IconSettings.LocalOffset, IconSettings.AnimationSettings);
	}
	return M_AnimatedIconWidgetPoolManager->ShowAnimatedIconAttachedToActor(
		IconSettings.IconType, Owner, IconSettings.LocalOffset);
}
