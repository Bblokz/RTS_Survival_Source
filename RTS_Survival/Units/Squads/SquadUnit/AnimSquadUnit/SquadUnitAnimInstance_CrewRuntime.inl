// Copyright (C) Bas Blokzijl - All rights reserved.

namespace SquadUnitTeamWeaponCrewAnimStatics
{
	void SetNetworkCrewTick(const UAnimInstance& Anim, const bool bActive)
	{
		if (not FRTSPlayerStates::NetworkWorlds)
		{
			return;
		}
		auto* const Owner = Anim.GetOwningActor();
		if (not IsValid(Owner) || not FRTSNetRole::GetIsNetworkedMatch(Owner->GetWorld()))
		{
			return;
		}
		// Crew reload and transition clocks must not depend on either player's camera.
		if (auto* const Optimizer = Owner->FindComponentByClass<URTSOptimizer>())
		{
			Optimizer->SetKeepMontagesTicking(bActive);
		}
	}
}

void USquadUnitAnimInstance::ClearTeamWeaponCrewAnimationRuntime(const bool bStopPlayingMontages)
{
	M_TeamWeaponCrewLoopMontageEndedDelegate.Unbind();
	M_TeamWeaponCrewReactBlendingOutDelegate.Unbind();
	M_TeamWeaponCrewTransitionMontageEndedDelegate.Unbind();

	if (bStopPlayingMontages)
	{
		UAnimMontage* TransitionMontage = M_TeamWeaponCrewAnimRuntime.M_ActiveTransitionMontage;
		if (M_TeamWeaponCrewAnimRuntime.bM_IsTransitionPlaying && IsValid(TransitionMontage) &&
			Montage_IsPlaying(TransitionMontage))
		{
			Montage_Stop(SquadUnitTeamWeaponCrewAnimStatics::CrewMontageBlendOutTime, TransitionMontage);
		}
		UAnimMontage* LoopMontage = M_TeamWeaponCrewAnimRuntime.M_ActiveLoopMontage;
		if (IsValid(LoopMontage) && Montage_IsPlaying(LoopMontage))
		{
			Montage_Stop(SquadUnitTeamWeaponCrewAnimStatics::CrewMontageBlendOutTime, LoopMontage);
		}
		UAnimMontage* ReactMontage = M_TeamWeaponCrewAnimRuntime.M_ActiveEntry.Montage;
		if (M_TeamWeaponCrewAnimRuntime.bM_IsReactPlaying && IsValid(ReactMontage) && Montage_IsPlaying(ReactMontage))
		{
			Montage_Stop(SquadUnitTeamWeaponCrewAnimStatics::CrewMontageBlendOutTime, ReactMontage);
		}
	}

	// A stopped clip's prop windows close an update later; no shell or binoculars may outlive the crew animation.
	UTeamWeaponCrewPropComponent::DestroyAllOnActor(GetOwningActor());
	if (FRTSPlayerStates::NetworkWorlds && M_TeamWeaponCrewAnimRuntime.bM_IsActive)
	{
		SquadUnitTeamWeaponCrewAnimStatics::SetNetworkCrewTick(*this, bM_NetAnimClient && GetIsCoverTransitionMontageActive());
	}
	RTS_SOLDIER_ANIM_DIRTY();
	M_TeamWeaponCrewAnimRuntime.Reset();
}
