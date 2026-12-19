// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "RTS_Survival/Behaviours/Derived/Suppression/InfantryKnockdown.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeSettings.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace BehSquadKnockedDownConstants
{
	// From the blast until the squad is up again: the fall, a moment lying, the stand-up.
	constexpr float KnockedDownSeconds = 3.2f;
	constexpr float GetUpSeconds = 1.5f;
	// Once up, the squad cannot be knocked down again this long, so steady HE fire cannot pin it for good.
	constexpr float RecoveryWindowSeconds = 2.f;
	// The crew escape plays its shock clips on this slot too.
	const FName KnockSlotName(TEXT("FullBody"));
	constexpr float FallBlendInSeconds = 0.08f;
	constexpr float FallBlendOutSeconds = 0.2f;
	constexpr float LyingBlendInSeconds = 0.2f;
	constexpr float LyingBlendOutSeconds = 0.25f;
	constexpr int32 LyingMaxLoops = 20;
	constexpr float StandUpBlendInSeconds = 0.25f;
	constexpr float StandUpBlendOutSeconds = 0.3f;
	constexpr float MinPhaseSeconds = 0.2f;
}

UBehSquadKnockedDown::UBehSquadKnockedDown()
{
	M_LifeTimeDuration = BehSquadKnockedDownConstants::KnockedDownSeconds;
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Knocked down", ERTSRichText::Text_BadTitle);
	M_DisplayText = "An explosion close by: the squad is thrown to the ground and can neither move nor fire. "
		"Orders wait until it is up.";
	AnimatedTextSettings.TextSettings.TextOnSubjects = FRTSRichTextConverter::MakeRTSRich(
		"Knocked down!", ERTSRichText::Text_Bad14);
}

float UBehSquadKnockedDown::GetKnockedDownSeconds()
{
	return BehSquadKnockedDownConstants::KnockedDownSeconds;
}

float UBehSquadKnockedDown::GetGetUpSeconds()
{
	return BehSquadKnockedDownConstants::GetUpSeconds;
}

float UBehSquadKnockedDown::GetRecoveryWindowSeconds()
{
	return BehSquadKnockedDownConstants::RecoveryWindowSeconds;
}

void UBehSquadKnockedDown::OnAdded(AActor* BehaviourOwner)
{
	M_AddedWorldSeconds = GetNowSeconds();
	Super::OnAdded(BehaviourOwner);
}

void UBehSquadKnockedDown::OnRefreshed(UBehaviour* RefreshingBehaviour)
{
	Super::OnRefreshed(RefreshingBehaviour);
	ReleaseKnockedSoldiers();
	M_AddedWorldSeconds = GetNowSeconds();
}

void UBehSquadKnockedDown::OnRemoved(AActor* BehaviourOwner)
{
	// First: the suppression's end would otherwise stand the thrown soldiers up a second time from the prone pose.
	ReleaseKnockedSoldiers();
	if (const ASquadController* Squad = Cast<ASquadController>(BehaviourOwner))
	{
		FInfantryKnockdown::StartRecoveryWindow(*Squad);
	}
	Super::OnRemoved(BehaviourOwner);
}

void UBehSquadKnockedDown::OnTick(const float DeltaTime)
{
	Super::OnTick(DeltaTime);
	const float NowSeconds = GetNowSeconds();
	for (FKnockedSoldier& Knocked : M_KnockedSoldiers)
	{
		AdvanceSoldier(Knocked, NowSeconds);
	}
}

void UBehSquadKnockedDown::KnockDownSoldier(ASquadUnit* Soldier, const FVector& Epicenter)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	using namespace BehSquadKnockedDownConstants;
	// A trench, an emplacement or a team weapon keeps its own pose. GetCanBeRunOver also leaves out machines (walkers,
	// which have no fall to play) and soldiers snapped onto a building's cover socket.
	if (not IsValid(Soldier) || not Soldier->IsUnitAlive() || Soldier->GetStaysInPlaceWhenSuppressed() ||
		not Soldier->GetCanBeRunOver())
	{
		return;
	}
	const bool bAlreadyKnocked = M_KnockedSoldiers.ContainsByPredicate([Soldier](const FKnockedSoldier& Knocked)
	{
		return Knocked.Soldier.Get() == Soldier;
	});
	USquadUnitAnimInstance* AnimInstance = Soldier->GetAnimBP_SquadUnit();
	if (bAlreadyKnocked || not IsValid(AnimInstance))
	{
		return;
	}
	// He falls away from the blast.
	const FVector AwayFromBlast = (Soldier->GetActorLocation() - Epicenter).GetSafeNormal2D();
	if (not AwayFromBlast.IsNearlyZero())
	{
		Soldier->SetActorRotation(FRotator(0.f, AwayFromBlast.Rotation().Yaw, 0.f));
	}
	// Prone underneath at once, so the suppression's own lie-down clip does not play under the fall.
	AnimInstance->EnterCover(ESquadIdleAnimationPose::ProneCover, true);

	FKnockedSoldier& Knocked = M_KnockedSoldiers.AddDefaulted_GetRef();
	Knocked.Soldier = Soldier;
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		Soldier->NetCopy_SetKnocked(true);
		FRTSNetEventNotes::NoteKnockdown(*Soldier, FRotator::CompressAxisToByte(Soldier->GetActorRotation().Yaw));
	}
	const float NowSeconds = GetNowSeconds();
	UAnimSequence* FallClip = LoadRandomClip(GetDefault<UCrewEscapeSettings>()->Clips.LandHard);
	if (IsValid(FallClip))
	{
		Knocked.Montage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
			FallClip, KnockSlotName, FallBlendInSeconds, FallBlendOutSeconds);
		Knocked.FallEndSeconds = NowSeconds + FallClip->GetPlayLength() - FallBlendOutSeconds;
	}
	else
	{
		Knocked.FallEndSeconds = NowSeconds;
	}
	// Posed now: a soldier off screen does not tick his animation, and the fall must not start a frame late.
	if (USkeletalMeshComponent* SoldierMesh = Soldier->GetMesh())
	{
		SoldierMesh->TickAnimation(0.f, false);
		SoldierMesh->RefreshBoneTransforms();
	}
}

float UBehSquadKnockedDown::GetNowSeconds() const
{
	const AActor* OwningActor = GetOwningActor();
	const UWorld* World = IsValid(OwningActor) ? OwningActor->GetWorld() : nullptr;
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

float UBehSquadKnockedDown::GetStandUpAtSeconds() const
{
	return M_AddedWorldSeconds + M_LifeTimeDuration -
		BehSquadKnockedDownConstants::GetUpSeconds;
}

void UBehSquadKnockedDown::AdvanceSoldier(FKnockedSoldier& Knocked, const float NowSeconds) const
{
	if (not Knocked.Soldier.IsValid() || not Knocked.Soldier->IsUnitAlive())
	{
		return;
	}
	if (Knocked.Phase != EKnockedPhase::StandingUp && NowSeconds >= GetStandUpAtSeconds())
	{
		BeginStandUp(Knocked, NowSeconds);
		return;
	}
	if (Knocked.Phase == EKnockedPhase::Falling && NowSeconds >= Knocked.FallEndSeconds)
	{
		BeginLying(Knocked);
	}
}

void UBehSquadKnockedDown::BeginLying(FKnockedSoldier& Knocked) const
{
	using namespace BehSquadKnockedDownConstants;
	Knocked.Phase = EKnockedPhase::Lying;
	USquadUnitAnimInstance* AnimInstance = Knocked.Soldier->GetAnimBP_SquadUnit();
	UAnimSequence* LyingClip = LoadRandomClip(GetDefault<UCrewEscapeSettings>()->Clips.ShockLying);
	if (not IsValid(AnimInstance) || not IsValid(LyingClip))
	{
		return;
	}
	Knocked.Montage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		LyingClip, KnockSlotName, LyingBlendInSeconds, LyingBlendOutSeconds, 1.f, LyingMaxLoops);
}

void UBehSquadKnockedDown::BeginStandUp(FKnockedSoldier& Knocked, const float NowSeconds) const
{
	using namespace BehSquadKnockedDownConstants;
	Knocked.Phase = EKnockedPhase::StandingUp;
	USquadUnitAnimInstance* AnimInstance = Knocked.Soldier->GetAnimBP_SquadUnit();
	if (not IsValid(AnimInstance))
	{
		return;
	}
	if (UAnimMontage* PreviousMontage = Knocked.Montage.Get())
	{
		AnimInstance->Montage_Stop(StandUpBlendInSeconds, PreviousMontage);
	}
	Knocked.Montage.Reset();
	UAnimSequence* StandUpClip = LoadRandomClip(GetDefault<UCrewEscapeSettings>()->Clips.ShockStandUp);
	if (not IsValid(StandUpClip))
	{
		return;
	}
	// Fitted to the time left, so he is up as the behaviour ends.
	const float SecondsLeft = M_AddedWorldSeconds + M_LifeTimeDuration - NowSeconds;
	const float PlayRate = StandUpClip->GetPlayLength() / FMath::Max(SecondsLeft, MinPhaseSeconds);
	Knocked.Montage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		StandUpClip, KnockSlotName, StandUpBlendInSeconds, StandUpBlendOutSeconds, PlayRate);
}

void UBehSquadKnockedDown::ReleaseKnockedSoldiers()
{
	for (const FKnockedSoldier& Knocked : M_KnockedSoldiers)
	{
		ASquadUnit* Soldier = Knocked.Soldier.Get();
		if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && IsValid(Soldier))
		{
			Soldier->NetCopy_SetKnocked(false);
		}
		USquadUnitAnimInstance* AnimInstance = IsValid(Soldier) ? Soldier->GetAnimBP_SquadUnit() : nullptr;
		if (not IsValid(AnimInstance) || not Soldier->IsUnitAlive())
		{
			continue;
		}
		// Ended early (the squad got an order the hold let through, or nothing ticked): he is up at once.
		if (Knocked.Phase != EKnockedPhase::StandingUp)
		{
			AnimInstance->StopSlotAnimation(BehSquadKnockedDownConstants::StandUpBlendOutSeconds,
			                                BehSquadKnockedDownConstants::KnockSlotName);
		}
		if (AnimInstance->GetIdleAnimationPose() == ESquadIdleAnimationPose::ProneCover)
		{
			// The stand-up clip already stood him up: no prone pose left for the suppression to stand up from.
			AnimInstance->CancelCoverAnimation();
		}
	}
	M_KnockedSoldiers.Reset();
}

UAnimSequence* UBehSquadKnockedDown::LoadRandomClip(const TArray<TSoftObjectPtr<UAnimSequence>>& Clips)
{
	if (Clips.IsEmpty())
	{
		return nullptr;
	}
	const int32 StartIndex = FMath::RandRange(0, Clips.Num() - 1);
	for (int32 Offset = 0; Offset < Clips.Num(); ++Offset)
	{
		if (UAnimSequence* Clip = Clips[(StartIndex + Offset) % Clips.Num()].LoadSynchronous())
		{
			return Clip;
		}
	}
	return nullptr;
}

void UBehSquadKnockedDown::NetCopy_Fall(ASquadUnit& Soldier, const uint8 Yaw, const bool bApplyPose)
{
	using namespace BehSquadKnockedDownConstants;
	auto* const Anim = Soldier.GetAnimBP_SquadUnit();
	if (not FRTSNetRole::GetIsConnectedClient(Soldier) || not IsValid(Anim) || not Soldier.IsUnitAlive())
	{
		return;
	}
	if (not bApplyPose)
	{
		return;
	}
	Soldier.SetActorRotation(FRotator(0, FRotator::DecompressAxisFromByte(Yaw), 0));
	if (Anim->GetIdleAnimationPose() != ESquadIdleAnimationPose::ProneCover)
	{
		Anim->EnterCover(ESquadIdleAnimationPose::ProneCover, true);
	}
	UAnimSequence* const Clip = LoadRandomClip(GetDefault<UCrewEscapeSettings>()->Clips.LandHard);
	if (IsValid(Clip))
	{
		Anim->PlaySlotAnimationAsDynamicMontage(Clip, KnockSlotName, FallBlendInSeconds, FallBlendOutSeconds);
	}
}
