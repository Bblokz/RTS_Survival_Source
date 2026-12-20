// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "Engine/World.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateLaser.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSoldierPresentationTest, "RTS.Net.Events.SoldierPresentation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSoldierPresentationTest::RunTest(const FString&)
{
	using EPose = ESquadIdleAnimationPose;
	using EActivity = ERTSNetInfantryActivity;
	using FState = FRTSNetSoldierState;
	// Distinct real full-body clips provide a skeleton, slot arbitration and montage instances.
	// No animation Blueprint or gameplay controller is required in this preview world.
	const auto Clip = [](const int32 Index)
	{
		const FString Path = FString::Printf(TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/DeathAnimations/Death_Standing_Montage_%d.Death_Standing_Montage_%d"), Index, Index);
		return LoadObject<UAnimMontage>(nullptr, *Path);
	};
	UAnimMontage* const Work = Clip(1);
	UAnimMontage* const Fire = Clip(2);
	UAnimMontage* const Reload = Clip(3);
	if (not TestTrue(TEXT("infantry montage fixtures"), Work && Fire && Reload && Work->GetSkeleton()))
	{
		return false;
	}
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("preview world"), World))
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* const Soldier = World->SpawnActor<ASquadUnit>(Params);
	if (not TestNotNull(TEXT("puppet"), Soldier))
	{
		World->DestroyWorld(false);
		return false;
	}
	auto* const Anim = NewObject<USquadUnitAnimInstance>(Soldier->GetMesh());
	// NewObject leaves bUninitialized set. InitializeAnimation clears it and reads
	// the (empty) preview mesh, so install the fixture skeleton after initialization.
	Anim->InitializeAnimation();
	Anim->CurrentSkeleton = Work->GetSkeleton();
	Anim->bM_NetAnimClient = true;
	Anim->WeaponMontages.RifleBurstFireMontage = Fire;
	Anim->WeaponMontages.RifleSingleFireMontage = Fire;
	Anim->WeaponMontages.MontageReloadRifleStanding = Reload;
	Anim->CoverAnimations.StandingRight.ExitCoverMontage = Work;
	Anim->CoverAnimations.StandingLeft.ExitCoverMontage = Work;
	Anim->MedicHealAnimations.StandingHealAnimations.Reset();
	Anim->MedicHealAnimations.CrouchHealAnimations.Reset();
	Soldier->SetIsHostDrivenPuppet(true);
	Soldier->AnimBp_SquadUnit = Anim;
	FRTSNetSoldierPresentation View;
	auto& Order = View.Target;
	Order.bReceived = true;
	double Now = 1.;
	const auto Check = [&](const TCHAR* Label)
	{
		Soldier->M_NetCombat = Order;
		View.Reconcile(*Soldier, *Anim, Now);
		Now += FRTSNetSoldierPresentation::TransitionLimit;
		View.Reconcile(*Soldier, *Anim, Now);
		TestEqual(Label, View.ReadLive(*Soldier, *Anim).Word(), Order.Word());
		Now += 1.;
	};
	const auto Cover = [&](const EPose Pose)
	{
		Anim->SetMovementStateWithSpeed(0.f);
		Anim->EnterCover(Pose, true);
	};

	// A send should start the matching clip while the live pose is still protected.
	{
		auto& Runtime = Anim->M_CoverAnimRuntime;
		TGuardValue<EPose> ProtectedPose(Runtime.M_IdlePose, EPose::StandingCoverLeft);
		TGuardValue<ESquadCoverAnimAction> Exposing(Runtime.M_ActiveMontageAction, ESquadCoverAnimAction::Exposing);
		TestEqual(TEXT("send peek at clip start"), View.CoverDestination(*Anim), uint8(EPose::StandingPeekLeft));
		Runtime.M_ActiveMontageAction = ESquadCoverAnimAction::Returning;
		TestEqual(TEXT("send return at clip start"), View.CoverDestination(*Anim), uint8(EPose::StandingCoverLeft));
		TGuardValue<ESquadCoverAnimAction> Chain(Runtime.M_NextAction, ESquadCoverAnimAction::Exiting);
		TestEqual(TEXT("chained exit"), View.CoverDestination(*Anim), uint8(EPose::Regular));
	}

	const auto TestDirtyDraw = [&]()
	{
		FRTSNetSoldierPresentation Preview;
		Preview.Target.bReceived = true;
		Preview.Restore(*Soldier);
		Preview.Draw(*Soldier, Now);
		Anim->bAimToTarget = true;
		Preview.Draw(*Soldier, Now);
		TestTrue(TEXT("clean draw skips live read"), Anim->bAimToTarget);
		Preview.Draw(*Soldier, Now + 0.51);
		TestFalse(TEXT("audit repairs missed writer"), Anim->bAimToTarget);
		Preview.Draw(*Soldier, Now + 1.);
		Anim->SetAimOffsetAngle(45.f);
		Preview.Draw(*Soldier, Now + 1.);
		TestFalse(TEXT("aim writer wakes same frame"), Anim->bAimToTarget);
		Soldier->M_NetCombat.Activity = EActivity::Parachute;
		Soldier->M_NetVisual.bDirty = true;
		Preview.Draw(*Soldier, Now + 2.);
		TestTrue(TEXT("missing descent waits for facet without polling"), Preview.RetryAfter == 0.);
		Now += 3.;
	};
	const auto TestLookOrdering = [&]()
	{
		FRTSNetSoldierPresentation Preview;
		Preview.Target.bReceived = true;
		Preview.Target.StampMs = 100;
		Preview.Restore(*Soldier);
		Preview.Draw(*Soldier, Now);
		auto& Visual = Soldier->M_NetVisual;
		TestTrue(TEXT("newer fall owns pose"), Visual.BeginLook(200, Now));
		Cover(EPose::ProneCover);
		Preview.Draw(*Soldier, Now);
		TestTrue(TEXT("regular cannot undo fall in same draw"), Anim->GetIdleAnimationPose() == EPose::ProneCover);
		TestFalse(TEXT("late throw cannot replace fall"), Visual.BeginLook(199, Now));
		Soldier->M_NetCombat.StampMs = 150;
		Preview.Draw(*Soldier, Now + 0.1);
		TestTrue(TEXT("intermediate state waits"), Anim->GetIdleAnimationPose() == EPose::ProneCover);
		Soldier->M_NetCombat.StampMs = 200;
		Soldier->M_NetCombat.Pose = uint8(EPose::ProneCover);
		Soldier->M_NetCombat.Flags = uint8(Anim->GetAimPosition()) | FState::Knocked;
		Preview.Draw(*Soldier, Now + 0.2);
		TestTrue(TEXT("matching stamp releases hold"), Soldier->bM_NetKnocked);
		Visual.BeginLook(300, Now + 0.3);
		Anim->CancelCoverAnimation();
		Preview.Draw(*Soldier, Now + 0.4);
		TestTrue(TEXT("throw cancellation protected"), Anim->GetIdleAnimationPose() == EPose::Regular);
		Preview.Draw(*Soldier, Now + 1.);
		TestTrue(TEXT("lost follow-up bounded"), Anim->GetIdleAnimationPose() == EPose::ProneCover);
		Anim->CancelCoverAnimation();
		Soldier->NetCopy_SetKnocked(false);
		View.Restore(*Soldier);
		Now += 2.;
	};
	const auto CoverWriters = [&]()
	{
		Cover(EPose::StandingCoverRight);
		Order.SampleSeconds = Now;
		Soldier->M_NetCombat = Order;
		using ETick = EVisibilityBasedAnimTickOption;
		Soldier->GetMesh()->VisibilityBasedAnimTickOption = ETick::OnlyTickPoseWhenRendered;
		View.Draw(*Soldier, Now);
		TestTrue(TEXT("offscreen exit can tick"), Soldier->GetMesh()->VisibilityBasedAnimTickOption
			== ETick::OnlyTickMontagesWhenNotRendered);
		TestTrue(TEXT("exit clip gets time to play"), Anim->GetIsCoverTransitionMontageActive());
		const double Deadline = View.TransitionDeadline;
		View.Reconcile(*Soldier, *Anim, Now + 0.2);
		TestTrue(TEXT("repeated draws preserve exit"), Deadline == View.TransitionDeadline && Anim->Montage_IsPlaying(Work));
		// The preview world does not tick the mesh. Advance the same instance beyond
		// both the stall limit and the 1.33 s standing exit in the live fight.
		const int32 OriginalClip = View.MontageInstance;
		constexpr double Step = 0.25;
		for (int32 Index = 1; Index <= 6; ++Index)
		{
			Now += Step;
			Anim->Montage_SetPosition(Work, float(Step * Index));
			// A temporary full-body order arrives during the exit, then is superseded.
			Anim->AimPositionMontages.Shovelling = Fire;
			Order.Activity = Index == 3 ? EActivity::Shovel : EActivity::None;
			Soldier->M_NetCombat = Order;
			Soldier->NetCopy_WakePose();
			View.Draw(*Soldier, Now);
			TestFalse(TEXT("new activity cannot steal the exit slot"), Anim->Montage_IsPlaying(Fire));
			TestTrue(TEXT("real exit progress renews the deadline"), View.TransitionDeadline > Deadline
				&& View.TransitionDeadline > Now && Anim->Montage_IsPlaying(Work)
				&& OriginalClip != INDEX_NONE && View.MontageInstance == OriginalClip);
			TestTrue(TEXT("advancing exit keeps its position"), View.MontagePosition > 0.f);
		}
		Anim->AimPositionMontages.Shovelling = nullptr;
		const double LastProgressDeadline = View.TransitionDeadline;
		View.Reconcile(*Soldier, *Anim, Now);
		TestEqual(TEXT("frozen exit cannot renew its deadline"), View.TransitionDeadline, LastProgressDeadline);
		Check(TEXT("stationary stalled exit reaches Regular"));
		View.Draw(*Soldier, Now);
		TestTrue(TEXT("restores normal mesh ticking"), Soldier->GetMesh()->VisibilityBasedAnimTickOption
			== ETick::OnlyTickPoseWhenRendered);
		Cover(EPose::StandingCoverLeft);
		Anim->ExitCover();
		Anim->Montage_Stop(0.f, Work);
		Anim->OnCoverMontageEnded(Work, true);
		Check(TEXT("interrupted exit"));
		Cover(EPose::StandingCoverRight);
		Anim->ExitCover();
		Order.Pose = uint8(EPose::StandingCoverLeft);
		View.Reconcile(*Soldier, *Anim, Now);
		const double WrongDeadline = View.TransitionDeadline;
		Anim->Montage_SetPosition(Work, 0.1f);
		View.Reconcile(*Soldier, *Anim, Now + 0.2);
		TestTrue(TEXT("conflicting clip cannot renew the deadline"), View.TransitionDeadline == WrongDeadline);
		Check(TEXT("wrong transition reaches new order"));
		Order.Pose = uint8(EPose::Regular);
		Cover(EPose::StandingCoverRight);
		Anim->M_CoverAnimRuntime.M_Action = ESquadCoverAnimAction::Exposing;
		Anim->AnimNotify_Cover_AimReady();
		Anim->M_CoverAnimRuntime.M_Action = ESquadCoverAnimAction::Returning;
		Anim->AnimNotify_Cover_BackInCover();
		Check(TEXT("late back-in-cover notify"));
		Order.Pose = uint8(EPose::StandingCoverLeft);
		Check(TEXT("enter left"));
		Anim->CancelCoverAnimation();
		Check(TEXT("full body cancellation restores left"));
		Anim->AimPositionMontages.GrenadePullAndThrow = Fire;
		Anim->PlayGrenadeThrowMontage(1.f);
		Check(TEXT("grenade full body interruption restores left"));
		Anim->StopAllMontages();
		Check(TEXT("stop all restores left"));
	};
	const auto StanceAndAimWriters = [&]()
	{
		Order.Pose = uint8(EPose::Regular);
		Order.Flags = uint8(ESquadAimPosition::Crouch);
		Check(TEXT("cover exit restoring standing cannot erase crouch"));
		Anim->SetMovementStateWithSpeed(200.f);
		Anim->SetMovementStateWithSpeed(0.f);
		Anim->NetCopy_SetStance(ESquadAimPosition::Standing);
		Check(TEXT("walk start and stop"));
		Order.Flags = FState::Aim;
		Order.Yaw = 32;
		Anim->StopAiming();
		Check(TEXT("aim lost"));
		Anim->SetAimOffsetAngle(-90.f);
		Check(TEXT("wrong yaw"));
		Order.Flags = Order.Yaw = 0;
		Soldier->NetCopy_SetThrowing(true);
		Soldier->NetCopy_SetKnocked(true);
		Check(TEXT("throw and knock recovery"));
		Anim->SetMedicHeal(ESquadMedicHealStance::Standing);
		Check(TEXT("medic stop"));
		Order.Activity = EActivity::MedicCrouch;
		Anim->StopAllMontages();
		Check(TEXT("medic restore"));
		Order.Activity = EActivity::None;
		Check(TEXT("medic end"));
		Order.Flags = FState::Suppressed;
		Soldier->M_NetCombat = Order;
		TestFalse(TEXT("received suppression is not live before correction"),
			(View.ReadLive(*Soldier, *Anim).Flags & FState::Suppressed) != 0);
		Check(TEXT("suppression presentation enabled"));
		Order.Flags = 0;
		Check(TEXT("suppression presentation cleared"));
	};
	const auto CrewWriters = [&]()
	{
		Order.Activity = EActivity::CrewLoop;
		Order.Extra = 1;
		Check(TEXT("gunner armed"));
		Anim->M_TeamWeaponCrewAnimRuntime.bM_IsLoopPlaying = true;
		Anim->OnTeamWeaponCrewLoopMontageEnded(Work, true);
		Check(TEXT("lost FullBody slot"));
		Anim->StopTeamWeaponCrewAnimation();
		Check(TEXT("disarmed crew"));
		Anim->M_TeamWeaponCrewAnimRuntime.bM_IsTransitionPlaying = true;
		Anim->M_TeamWeaponCrewAnimRuntime.M_ActiveTransitionMontage = Work;
		Anim->OnTeamWeaponCrewTransitionMontageEnded(Work, false);
		Check(TEXT("deploy completion"));
		Order.Extra = 0x82;
		Check(TEXT("role and side changed while active"));
		Anim->StopTeamWeaponCrewAnimation();
		auto& Loader = Anim->TeamWeaponCrewMontages.Loader.Base;
		Loader.Montage = Reload;
		Loader.bReactToWeaponFire = true;
		Order.Flags = FState::Reload;
		Order.ReloadTicks = 30;
		Order.SampleSeconds = Now;
		Check(TEXT("crew reload"));
		TestTrue(TEXT("crew react clip running"), Anim->Montage_IsPlaying(Reload));
		Anim->Montage_SetPosition(Reload, 0.25f);
		Anim->Montage_Stop(0.f, Reload);
		Anim->OnTeamWeaponCrewReactBlendingOut(Reload, false);
		Check(TEXT("crew react interrupted"));
		Order.Activity = EActivity::None;
		Order.Flags = Order.Extra = Order.ReloadTicks = 0;
		Check(TEXT("crew cancelled"));
	};
	const auto ActivityAndReloadWriters = [&]()
	{
		Anim->MarchMontage = Work;
		TestTrue(TEXT("march starts"), Anim->StartMarchAnimation());
		Anim->Speed = 2.f * Anim->MarchMontageNaturalSpeed;
		Anim->UpdateMarchPlayRate();
		Order.Activity = EActivity::March;
		TestTrue(TEXT("jog preserves march request"), Anim->bM_MarchAnimationRequested
			&& not Anim->GetIsMarchAnimationPlaying() && View.ReadLive(*Soldier, *Anim).Activity == EActivity::March);
		View.Reconcile(*Soldier, *Anim, Now);
		TestTrue(TEXT("no repeated jog correction"), View.RetryAfter == 0);
		Anim->Speed = 0.f;
		Order.Activity = EActivity::None;
		Check(TEXT("march stopped"));
		Anim->StartParachuteDescentAnimation(Work);
		TestTrue(TEXT("descent starts"), Anim->Montage_IsPlaying(Work));
		Check(TEXT("descent stopped"));
		Anim->AimPositionMontages.Shovelling = Work;
		Anim->PlayShovellingMontage();
		Check(TEXT("shovel stopped"));
		Anim->AimPositionMontages.Shovelling = nullptr;
		Anim->AimPositionMontages.Welding = Work;
		Anim->PlayWeldingMontage();
		Check(TEXT("weld stopped"));
		Soldier->M_ScavengeEquipmentMesh = NewObject<UStaticMeshComponent>(Soldier);
		Anim->PlayWeldingMontage();
		Check(TEXT("scavenge stopped"));
		TestNull(TEXT("equipment cleared"), Soldier->M_ScavengeEquipmentMesh.Get());
		Anim->AimPositionMontages.Welding = nullptr;
		Anim->PlayReloadAnim(1.f);
		Check(TEXT("unexpected local reload cancelled"));
		Order.Flags = FState::Reload;
		Order.ReloadTicks = 30;
		Order.SampleSeconds = Now;
		Check(TEXT("reload started"));
		TestTrue(TEXT("weapon reload clip running"), Anim->Montage_IsPlaying(Reload));
		Anim->Montage_SetPosition(Reload, 0.25f);
		Anim->PlayBurstAnim();
		Anim->PlaySingleFireAnim();
		TestTrue(TEXT("replay took the slot"), Anim->Montage_IsPlaying(Fire) && not Anim->Montage_IsPlaying(Reload));
		Check(TEXT("replayed fire interrupted reload"));
		const double End = View.ReloadEnd;
		TestTrue(TEXT("repair keeps original deadline"), FMath::IsNearlyEqual(End, Order.ReloadEnd()));
		Now = End + 0.1;
		View.Reconcile(*Soldier, *Anim, Now);
		TestFalse(TEXT("expired reload never restarts"), Anim->Montage_IsPlaying(Reload));
		Order.Flags = Order.ReloadTicks = 0;
	};
	const auto WeaponWriters = [&]()
	{
		auto* const Laser = NewObject<UWeaponStateLaser>(Soldier);
		Laser->World = World;
		Laser->bM_NetClient = true;
		Soldier->M_NetWeapon = Laser;
		Laser->NetCopy_SetLoopFiring(true, FVector::ZeroVector);
		Check(TEXT("replayed loop stopped"));
		Order.Flags = FState::Loop;
		Check(TEXT("lost loop restored"));
		Laser->NetCopy_SetLoopFiring(false, FVector::ZeroVector);
		Check(TEXT("loop after late cancellation"));
		Order.Flags = 0;
		Check(TEXT("loop ended"));
	};
	const auto RosterWriters = [&]()
	{
		Order.Pose = uint8(EPose::StandingCoverRight);
		auto* const Replacement = World->SpawnActor<ASquadUnit>(Params);
		if (TestNotNull(TEXT("rebuilt slot"), Replacement))
		{
			// A soldier changing from Seated to on foot must detach even with no movement sample.
			Soldier->AttachToComponent(Replacement->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
			View.SeatParent = Replacement->GetRootComponent();
			TestTrue(TEXT("seat established"), View.ReadLive(*Soldier, *Anim).Activity == EActivity::Seated);
			Check(TEXT("seat released"));
			TestNull(TEXT("seat no longer attached"), Soldier->GetAttachParentActor());
			auto* const Fresh = NewObject<USquadUnitAnimInstance>(Replacement->GetMesh());
			Fresh->InitializeAnimation();
			Fresh->CurrentSkeleton = Work->GetSkeleton();
			Replacement->AnimBp_SquadUnit = Fresh;
			Replacement->SetIsHostDrivenPuppet(true);
			View.TransitionDeadline = Now + 1.;
			View.Restore(*Replacement);
			TestTrue(TEXT("new instance has no inherited transition"), View.TransitionDeadline == 0);
			View.Draw(*Replacement, Now);
			TestEqual(TEXT("replacement inherits persistent pose"), View.ReadLive(*Replacement, *Fresh).Word(), Order.Word());
			FRTSNetClientSquads Squads;
			const FRTSNetSquadSlotId Slot{3, 2};
			Squads.M_ResetPoses.Add(Slot.ToUnitId().Value, FRTSNetClientSquads::FResetPose{0, Order});
			FRTSNetRosterChange Change;
			Change.Kind = FRTSNetRosterChange::EKind::SlotAdded;
			Change.SquadId = Slot.SquadId;
			Change.Slot = Slot.Slot;
			Change.ClassIndex = 0;
			Squads.ApplyRosterChange(Change);
			auto& Row = Squads.M_Table.GetSoldier(0);
			TestEqual(TEXT("roster reset retained the order"), Row.Presentation.Target.Word(), Order.Word());
			Row.Presentation.Restore(*Replacement);
			Row.Puppet = Replacement;
			Row.bIsHidden = true;
			Fresh->CancelCoverAnimation();
			Squads.DrawPresentation(Now);
			TestTrue(TEXT("hidden puppet stays dormant"), Fresh->GetIdleAnimationPose() == EPose::Regular);
			Row.bIsHidden = false;
			Squads.DrawPresentation(Now);
			TestTrue(TEXT("stationary reveal restores pose"), Fresh->GetIdleAnimationPose() == EPose::StandingCoverRight);
			Squads.ExpectDeath(Slot.ToUnitId().Value);
			FRTSNetDeathLedger Ledger;
			Squads.RemovePuppet(Slot, &Ledger);
			Squads.M_Table.RemoveSoldier(Slot);
			Fresh->StopAllMontages();
			Squads.DrawPresentation(Now + 1.);
			TestTrue(TEXT("retained body stays out of pose repair"), Ledger.IsSoldierDeathBody(*Replacement)
				&& Fresh->GetIdleAnimationPose() == EPose::Regular);
		}
	};

	TestDirtyDraw();
	TestLookOrdering();
	CoverWriters();
	StanceAndAimWriters();
	CrewWriters();
	ActivityAndReloadWriters();
	WeaponWriters();
	RosterWriters();
	World->DestroyWorld(false);
	return true;
}
#endif
