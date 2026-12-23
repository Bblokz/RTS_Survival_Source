// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Squads/Net/RTSNetSoldierState.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "Animation/AnimMontage.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace RTSNetSoldierDraw
{
	using FState = FRTSNetSoldierState;
	using EActivity = ERTSNetInfantryActivity;
	using EPose = ESquadIdleAnimationPose;
	constexpr uint32 ActivityAndExtra = 0x00fff000u;
	constexpr double RetrySeconds = 0.1;
	constexpr double ReloadTolerance = 0.15;
	constexpr double LateCoverSeconds = 0.02;
}

void FRTSNetSoldierPresentation::Restore(ASquadUnit& Puppet)
{
	Puppet.M_NetCombat = Target;
	Puppet.M_NetVisual.bDirty = true;
	NextAudit = 0;
	RTS_FIGHT_WRITE(&Puppet, Rebuild);
#if RTS_WITH_MAP_TESTS
	if (RTSNetFightPose::bTracing && Target.TraceKey)
	{
		RTSNetFightPose::Applied(Puppet, Target.TraceKey, Target.TraceStamp);
	}
#endif
	TransitionDeadline = RetryAfter = ReloadEnd = 0;
	TransitionExtra = 0;
	MontagePosition = 0;
	MontageInstance = INDEX_NONE;
	MontageAction = 0;
	bTickingCover = bPromotedVisibility = false;
	ReloadMontage.Reset();
	SeatParent.Reset();
	bStarted = false;
}

FRTSNetSoldierState FRTSNetSoldierPresentation::ReadLive(ASquadUnit& Puppet, USquadUnitAnimInstance& Anim) const
{
	using namespace RTSNetSoldierDraw;
	FState Live;
	Live.Pose = uint8(Anim.GetIdleAnimationPose());
	Live.Flags = uint8(Anim.GetAimPosition());
	Live.Flags |= Puppet.GetIsSuppressed() ? FState::Suppressed : 0;
	Live.Flags |= Puppet.bM_NetKnocked ? FState::Knocked : 0;
	if (Anim.bAimToTarget)
	{
		Live.Flags |= FState::Aim;
		Live.Yaw = FRotator::CompressAxisToByte(Anim.AimOffsetAngle);
	}
	const auto& Crew = Anim.M_TeamWeaponCrewAnimRuntime;
	if (SeatParent.Get() && Puppet.GetRootComponent()
		&& Puppet.GetRootComponent()->GetAttachParent() == SeatParent.Get())
	{
		Live.Activity = EActivity::Seated;
		Live.Extra = SeatIndex;
	}
	else if (Crew.bM_IsTransitionPlaying)
	{
		Live.Activity = EActivity::CrewLoop;
		Live.Extra = TransitionExtra;
	}
	else if (Puppet.M_NetVisual.bOnGun)
	{
		Live.Activity = EActivity::OnGun;
	}
	else if (Crew.bM_IsActive || Puppet.bM_NetThrowing || Anim.bM_MarchAnimationRequested
		|| Anim.M_ActiveParachuteMontage || Anim.GetMedicHealStance() != ESquadMedicHealStance::None
		|| Anim.IsAnyMontagePlaying() || Target.Activity == EActivity::Seated || SeatParent.Get())
	{
		Puppet.NetCopy_ReadActivity(Live);
	}
	if (Live.Activity == EActivity::None && Puppet.M_ScavengeEquipmentMesh && Target.Activity != EActivity::Scavenge)
	{
		Live.Activity = EActivity::Scavenge;
	}
	if (Live.Activity == EActivity::None && Puppet.M_NetVisual.ToolIndex != INDEX_NONE && Target.Activity != EActivity::Construct)
	{
		// The work animation ended by itself: the tool still has to leave the hands.
		Live.Activity = EActivity::Construct;
		Live.Extra = uint8(Puppet.M_NetVisual.ToolIndex);
	}
	if (Live.Activity == EActivity::Parachute && Target.Activity == EActivity::Parachute
		&& not Anim.Montage_IsPlaying(Anim.M_ActiveParachuteMontage))
	{
		Live.Activity = EActivity::None;
	}
	if (Crew.bM_IsReactPlaying && not Target.ReloadTicks)
	{
		Live.Flags |= FState::Reload;
	}
	if (Anim.IsAnyMontagePlaying() && FindReload(Anim))
	{
		Live.Flags |= FState::Reload;
	}
	const auto* const Weapon = Puppet.M_NetWeapon.Get();
	if (Weapon && Weapon->NetCopy_IsLoopFiring())
	{
		Live.Flags |= FState::Loop;
	}
	return Live;
}

UAnimMontage* FRTSNetSoldierPresentation::FindReload(const USquadUnitAnimInstance& Anim) const
{
	if (auto* const Tracked = ReloadMontage.Get())
	{
		if (Anim.Montage_IsPlaying(Tracked))
		{
			return Tracked;
		}
	}
	// A local weapon callback can start a reload before the state player sees one.
	auto* const Current = Anim.GetCurrentActiveMontage();
	const auto& Weapons = Anim.WeaponMontages;
	if (Current && (Current == Weapons.MontageReloadRifleStanding || Current == Weapons.MontageReloadRifleHip
		|| Current == Weapons.MontageReloadPistolStanding || Current == Anim.CoverAnimations.CoverReload
		|| Current == Anim.CoverAnimations.ProneCoverReload))
	{
		return Current;
	}
	return nullptr;
}

uint8 FRTSNetSoldierPresentation::CoverDestination(const USquadUnitAnimInstance& Anim)
{
	using namespace RTSNetSoldierDraw;
	using EAction = ESquadCoverAnimAction;
	const auto& Cover = Anim.M_CoverAnimRuntime;
	EPose Destination = Cover.M_IdlePose;
	switch (Cover.M_ActiveMontageAction)
	{
	case EAction::Exiting:
		Destination = EPose::Regular;
		break;
	case EAction::Returning:
		Destination = Cover.M_NextAction == EAction::Exiting ? EPose::Regular : Anim.GetProtectedStandingCoverPose();
		break;
	case EAction::Exposing:
		Destination = Anim.GetStandingPeekPose();
		break;
	default:
		break;
	}
	return uint8(Destination);
}

bool FRTSNetSoldierPresentation::ObserveTransition(const USquadUnitAnimInstance& Anim, const double Now)
{
	const auto& Cover = Anim.M_CoverAnimRuntime;
	const bool bTowardsOrder = CoverDestination(Anim) == Target.Pose;
	const auto* const Clip = Anim.GetActiveInstanceForMontage(Cover.M_ActiveMontage);
	const int32 Instance = Clip ? Clip->GetInstanceID() : INDEX_NONE;
	const float Position = Clip ? Clip->GetPosition() : 0.f;
	const bool bNewAction = TransitionDeadline == 0 || MontageAction != uint8(Cover.M_ActiveMontageAction);
	// A repeated start at zero is not progress. A chained return and exit have separate timelines.
	if (bNewAction)
	{
		MontagePosition = 0.f;
		MontageAction = uint8(Cover.M_ActiveMontageAction);
	}
	if (TransitionDeadline == 0 || (bTowardsOrder && Clip && Clip->IsPlaying() && Position > MontagePosition))
	{
		TransitionDeadline = Now + TransitionLimit;
	}
	MontagePosition = FMath::Max(MontagePosition, Position);
	MontageInstance = Instance;
	return bTowardsOrder;
}

void FRTSNetSoldierPresentation::CorrectPose(USquadUnitAnimInstance& Anim, const double Now, const bool bLate)
{
	using namespace RTSNetSoldierDraw;
	const bool bTimedOut = TransitionDeadline > 0 && Now >= TransitionDeadline;
	if (Anim.GetIsCoverTransitionMontageActive() && not bTimedOut)
	{
		return;
	}
	TransitionDeadline = 0;
	if (bTimedOut)
	{
		// Completing a return can immediately schedule its chained exit.
		Anim.ForceCompleteCoverTransition();
		Anim.ForceCompleteCoverTransition();
	}
	const EPose Wanted = EPose(Target.Pose);
	if (Anim.GetIdleAnimationPose() != Wanted)
	{
		Anim.NetCopy_SetPose(Wanted, bLate || bTimedOut || (Target.Flags & FState::Knocked));
	}
	if (Anim.GetIsCoverTransitionMontageActive())
	{
		ObserveTransition(Anim, Now);
		return;
	}
	Anim.NetCopy_SetStance(ESquadAimPosition(Target.Flags & FState::StanceMask));
}

void FRTSNetSoldierPresentation::CorrectReload(USquadUnitAnimInstance& Anim, const float Remaining)
{
	using namespace RTSNetSoldierDraw;
	const auto& Crew = Anim.M_TeamWeaponCrewAnimRuntime;
	if (Remaining <= 0.f)
	{
		Anim.M_CoverAnimRuntime.M_PendingCoverReloadEndWorldSeconds = -1.f;
		if (auto* const Montage = FindReload(Anim))
		{
			constexpr float BlendOutSeconds = 0.1f;
			Anim.Montage_Stop(BlendOutSeconds, Montage);
		}
		ReloadMontage.Reset();
		ReloadEnd = 0;
		return;
	}
	if (Target.HasCrewAssignment())
	{
		if (not Crew.bM_IsReactPlaying || not Crew.M_ActiveEntry.Montage || not Anim.Montage_IsPlaying(Crew.M_ActiveEntry.Montage))
		{
			Anim.OnTeamWeaponReloadStarted(Remaining);
		}
		ReloadMontage = Crew.M_ActiveEntry.Montage.Get();
	}
	else
	{
		ReloadMontage = Anim.GetIsInCoverReloadPosition() ? Anim.GetCoverReloadMontage()
			: Anim.WeaponMontages.GetReloadMontage(Anim.AimOffsets.M_AimOffsetType);
		if (ReloadMontage.Get() && not Anim.Montage_IsPlaying(ReloadMontage.Get()))
		{
			Anim.PlayReloadAnim(Remaining);
		}
	}
	ReloadEnd = Target.ReloadEnd();
	auto* const Montage = ReloadMontage.Get();
	if (not Montage || Montage->RateScale <= 0.f || not Anim.Montage_IsPlaying(Montage))
	{
		return;
	}
	// The host duration already includes the authored play multiplier.
	const float Left = Montage->GetPlayLength() - Anim.Montage_GetPosition(Montage);
	Anim.Montage_SetPlayRate(Montage, FMath::Max(Left, KINDA_SMALL_NUMBER) / (Remaining * Montage->RateScale));
}

void FRTSNetSoldierPresentation::Correct(ASquadUnit& Puppet, USquadUnitAnimInstance& Anim,
	const FRTSNetSoldierState& Live, const double Now)
{
	using namespace RTSNetSoldierDraw;
	const bool bReload = Target.ReloadTicks && Target.ReloadEnd() > Now;
	const bool bStopReact = not bReload && Anim.M_TeamWeaponCrewAnimRuntime.bM_IsReactPlaying;
	// A fresh activity update can start another FullBody montage. Let the active transition
	// finish first, even when the incoming order changes another field during the clip.
	const bool bProtectClip = Anim.GetIsCoverTransitionMontageActive() && Now < TransitionDeadline;
	const bool bCarrier = Puppet.bM_NetCarrierChanged &&
		(Target.Activity == EActivity::March || Target.Activity == EActivity::Seated);
	if (not bProtectClip && (Live.Activity != Target.Activity || Live.Extra != Target.Extra || bStopReact || bCarrier))
	{
		TransitionExtra = Target.Extra;
		Puppet.NetCopy_ApplyActivity(Live.Activity, Target);
		if (Target.Activity == EActivity::Seated)
		{
			Puppet.NetCopy_UpdateSeat();
			// Only cache an attachment that actually succeeded. A class or socket can still be loading.
			FState Attached;
			Puppet.NetCopy_ReadActivity(Attached);
			SeatParent.Reset();
			if (Attached.Activity == EActivity::Seated && Puppet.GetRootComponent())
			{
				SeatIndex = Attached.Extra;
				SeatParent = Puppet.GetRootComponent()->GetAttachParent();
			}
		}
		else
		{
			SeatParent.Reset();
		}
		Puppet.bM_NetCarrierChanged = false;
	}
	// Use the puppet's actual suppression query without starting a gameplay behaviour.
	// Prone, trench and crew poses are verified independently by the pose and activity fields.
	if ((Target.Flags ^ Live.Flags) & FState::Suppressed)
	{
		Puppet.M_SuppressionSources.Reset();
		if (Target.Flags & FState::Suppressed)
		{
			Puppet.M_SuppressionSources.Add(&Anim);
		}
	}
	Puppet.NetCopy_SetKnocked((Target.Flags & FState::Knocked) != 0);
	CorrectPose(Anim, Now, Now - Target.SampleSeconds > LateCoverSeconds);
	const float Angle = FRotator::NormalizeAxis(FRotator::DecompressAxisFromByte(Target.Yaw));
	if (Target.Flags & FState::Aim)
	{
		Anim.SetAimOffsetAngle(Angle);
	}
	else
	{
		Anim.StopAiming();
	}
	if (not Anim.GetIsCoverTransitionMontageActive() && (bReload || ReloadEnd > 0 || (Live.Flags & FState::Reload)))
	{
		CorrectReload(Anim, bReload ? float(Target.ReloadEnd() - Now) : 0.f);
	}
	if ((Target.Flags | Live.Flags) & FState::Loop)
	{
		if (UWeaponState* const Weapon = Puppet.NetCopy_WeaponState())
		{
			Puppet.M_NetWeapon = Weapon;
			RTS_FIGHT_WRITE(&Puppet, Loop);
			const FVector Direction = FRotator(0, Puppet.GetActorRotation().Yaw + Angle, 0).Vector();
			Weapon->NetCopy_SetLoopFiring((Target.Flags & FState::Loop) != 0,
				Puppet.GetActorLocation() + Direction * Weapon->GetRange());
		}
	}
}

void FRTSNetSoldierPresentation::Draw(ASquadUnit& Puppet, const double Now)
{
	auto& Visual = Puppet.M_NetVisual;
	auto* const Anim = Puppet.GetAnimBP_SquadUnit();
	if (not Anim || not Puppet.M_NetCombat.bReceived)
	{
		return;
	}
	const bool bRetry = RetryAfter > 0 && Now >= RetryAfter;
	const bool bReloadEnded = (LastRequest & FRTSNetSoldierState::Reload) && Target.ReloadEnd() <= Now;
	if (not Visual.bDirty && not Anim->bM_NetPoseDirty && not bTickingCover
		&& not bRetry && not bReloadEnded && Now < NextAudit)
	{
		return;
	}
	if (not IsValid(Anim) || not Puppet.GetIsHostDrivenPuppet() || not Puppet.IsUnitAlive())
	{
		Suspend(Puppet);
		return;
	}
	// A puppet created before negotiation can only reach this draw with an actual SoldierState.
	if (not Anim->bM_NetAnimClient && FRTSNetRole::GetIsConnectedClient(Puppet))
	{
		Anim->NetCopy_EnablePoseTracking();
	}
	if (Visual.Waiting(Puppet.M_NetCombat.StampMs, Now))
	{
		return;
	}
	if (Visual.bDirty || Now >= NextAudit)
	{
		Target = Puppet.M_NetCombat;
	}
	if (Now >= NextAudit)
	{
		constexpr double AuditSeconds = 0.5;
		constexpr uint32 Buckets = 61;
		const double Phase = double(Puppet.GetUniqueID() % Buckets) / Buckets;
		NextAudit = (FMath::FloorToDouble(Now / AuditSeconds - Phase) + 1. + Phase) * AuditSeconds;
	}
	if (Visual.bDirty)
	{
		RetryAfter = 0;
	}
	Visual.bDirty = false;
	Anim->bM_NetPoseDirty = false;
	Reconcile(Puppet, *Anim, Now);
#if RTS_WITH_MAP_TESTS
	if (RTSNetFightPose::bTracing)
	{
		RTSNetFightPose::Observe(Puppet);
	}
#endif
	if (bTickingCover || Anim->GetIsCoverTransitionMontageActive())
	{
		UpdateCoverTick(Puppet, Anim->GetIsCoverTransitionMontageActive(), Anim->GetIsTeamWeaponCrewAnimationActive());
	}
}

void FRTSNetSoldierPresentation::Suspend(ASquadUnit& Puppet)
{
	Puppet.M_NetVisual.bDirty = true;
	if (bTickingCover || bPromotedVisibility)
	{
		TransitionDeadline = 0;
		UpdateCoverTick(Puppet, false, false);
	}
}

void FRTSNetSoldierPresentation::UpdateCoverTick(ASquadUnit& Puppet, const bool bActive, const bool bCrewActive)
{
	using ETick = EVisibilityBasedAnimTickOption;
	auto* const Body = Puppet.GetMesh();
	if (bActive == bTickingCover && (not Body || Body->VisibilityBasedAnimTickOption != ETick::OnlyTickPoseWhenRendered))
	{
		return;
	}
	bTickingCover = bActive;
	auto* const Optimizer = Puppet.FindComponentByClass<URTSOptimizer>();
	if (Optimizer)
	{
		Optimizer->SetKeepMontagesTicking(bActive || bCrewActive);
	}
	if (not Body)
	{
		return;
	}
	// In view the optimizer restores the authored setting. Even an in-view mesh
	// can be occluded or have no renderer, so allow montage-only updates temporarily.
	if (bActive && Body->VisibilityBasedAnimTickOption == ETick::OnlyTickPoseWhenRendered)
	{
		Body->VisibilityBasedAnimTickOption = ETick::OnlyTickMontagesWhenNotRendered;
		bPromotedVisibility = true;
	}
	if (not bActive && bPromotedVisibility)
	{
		if (Body->VisibilityBasedAnimTickOption == ETick::OnlyTickMontagesWhenNotRendered
			&& (not Optimizer || Optimizer->GetIsInFOV() || Optimizer->GetCurrentOptimizationDistance() == ERTSOptimizationDistance::None))
		{
			Body->VisibilityBasedAnimTickOption = ETick::OnlyTickPoseWhenRendered;
		}
		bPromotedVisibility = false;
	}
}

void FRTSNetSoldierPresentation::Reconcile(ASquadUnit& Puppet, USquadUnitAnimInstance& Anim, const double Now)
{
	using namespace RTSNetSoldierDraw;
	FState Wanted = Target;
	// No retry loop while the facet or async asset is missing. Completion invalidates the body.
	if (Wanted.Activity == EActivity::Parachute
		&& (not Anim.M_ActiveParachuteMontage || not Anim.Montage_IsPlaying(Anim.M_ActiveParachuteMontage))
		&& (Puppet.M_NetVisual.bAttemptedDescent || not Cast<UAnimMontage>(Puppet.M_NetVisual.Parachute.ResolveObject())))
	{
		Wanted.Activity = EActivity::None;
	}
	if (Target.ReloadEnd() <= Now)
	{
		Wanted.Flags &= ~FState::Reload;
	}
	const uint32 Request = Wanted.Word();
	const bool bChanged = not bStarted || LastRequest != Request;
	const bool bTransition = Anim.GetIsCoverTransitionMontageActive();
	const bool bTowardsOrder = bTransition && ObserveTransition(Anim, Now);
	const bool bOverdue = TransitionDeadline > 0 && Now >= TransitionDeadline;
	const bool bCompleted = TransitionDeadline > 0 && not bTransition;
	if (not bChanged && not bOverdue && not bCompleted && Now < RetryAfter)
	{
		RTS_FIGHT_DECIDE(TEXT("RetryWait"));
		return;
	}
	FState Live = ReadLive(Puppet, Anim);
	if (bTowardsOrder && not bOverdue)
	{
		Live.Pose = Target.Pose;
		Live.Flags = (Live.Flags & ~FState::StanceMask) | (Target.Flags & FState::StanceMask);
	}
	// A completed pack/deploy is a terminal state, not a missing crew loop.
	if (Wanted.Activity == EActivity::CrewLoop && not Wanted.HasCrewAssignment()
		&& bStarted && (LastRequest & ActivityAndExtra) == (Request & ActivityAndExtra)
		&& TransitionExtra == Target.Extra && Live.Activity == EActivity::None)
	{
		Live.Activity = Wanted.Activity;
		Live.Extra = Wanted.Extra;
	}
	const bool bRetimed = (Wanted.Flags & FState::Reload) && FMath::Abs(Target.ReloadEnd() - ReloadEnd) > ReloadTolerance;
	const bool bCarrier = Puppet.bM_NetCarrierChanged &&
		(Wanted.Activity == EActivity::March || Wanted.Activity == EActivity::Seated);
	const bool bEqual = Live.Word() == Request && not bRetimed && not bCarrier;
	if (bEqual && not bOverdue && not (bChanged && (Wanted.Flags & FState::Loop)))
	{
		if (not bTransition)
		{
			TransitionDeadline = 0;
		}
		RTS_FIGHT_DECIDE(bTowardsOrder ? TEXT("TowardsOrder") : TEXT("Equal"));
		RetryAfter = 0;
		LastRequest = Request;
		bStarted = true;
		return;
	}
	if (bTransition && not bOverdue && not bChanged)
	{
		RTS_FIGHT_DECIDE(TEXT("WaitClip"));
		return;
	}
	RTS_FIGHT_DECIDE(bOverdue ? TEXT("Stalled") : bChanged ? TEXT("NewOrder") : TEXT("Repair"));
	Correct(Puppet, Anim, Live, Now);
	LastRequest = Request;
	bStarted = true;
	RetryAfter = Now + RetrySeconds;
}
