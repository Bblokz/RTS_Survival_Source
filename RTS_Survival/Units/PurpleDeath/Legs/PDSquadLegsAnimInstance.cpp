// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDSquadLegsAnimInstance.h"

#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PDLegsAnimProxy.h"
#include "PDLegsData.h"
#include "PDStandInMontage.h"

namespace PDSquadLegsPrivate
{
	constexpr float FireMontageSeconds = 0.3f;
	constexpr float ActionMontageSeconds = 1.f;
	// A lunge the unit starts by itself on a shot.
	constexpr float ShotLungeSeconds = 0.8f;
	constexpr float ShotLungeDistance = 200.f;

	template <typename ClipType>
	void FillIn(ClipType& Clip, UAnimMontage* StandIn)
	{
		if (not Clip)
		{
			Clip = StandIn;
		}
	}

	template <typename ArrayType>
	void FillInList(ArrayType& Clips, UAnimMontage* StandIn)
	{
		if (Clips.IsEmpty())
		{
			Clips.Add(StandIn);
		}
	}
}

void UPDSquadLegsAnimInstance::PlayLunge(const FVector WorldTarget, const float Seconds)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().PlayLunge(WorldTarget, Seconds);
}

void UPDSquadLegsAnimInstance::SetBraced(const bool bBraced)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().SetBraced(bBraced);
}

bool UPDSquadLegsAnimInstance::GetIsBraceSettled() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetIsBraceSettled();
}

void UPDSquadLegsAnimInstance::PlayRecoil(const float Strength, const FVector WorldDirection)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().PlayRecoil(Strength, WorldDirection);
}

void UPDSquadLegsAnimInstance::StartDeath(const FVector WorldPush)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().StartDeath(GetSkelMeshComponent(), true, WorldPush);
}

float UPDSquadLegsAnimInstance::GetLungeHitFraction()
{
	return FPDLegsSolver::LungeHitFraction;
}

bool UPDSquadLegsAnimInstance::StartGrab(AActor* Target)
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().StartGrab(GetSkelMeshComponent(), Target);
}

void UPDSquadLegsAnimInstance::StopGrab(const bool bDead)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().StopGrab(GetSkelMeshComponent(), bDead, true);
}

float UPDSquadLegsAnimInstance::GetGrabFraction() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrab().GetFraction();
}

float UPDSquadLegsAnimInstance::GetGrabStingDepth() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrab().GetStingDepth();
}

bool UPDSquadLegsAnimInstance::GetIsOnGrabTarget() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrab().GetIsOnVehicle();
}

bool UPDSquadLegsAnimInstance::GetIsGrabbing() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetIsGrabbing();
}

FTransform UPDSquadLegsAnimInstance::GetGrabPlace() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrabSeat();
}

void UPDSquadLegsAnimInstance::SetCarriedWeight(const float Weight)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().SetCarriedWeight(Weight);
}

void UPDSquadLegsAnimInstance::PlayThrow(const FVector WorldDirection, const float Seconds)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().PlayThrow(WorldDirection, Seconds);
}

float UPDSquadLegsAnimInstance::GetThrowReleaseFraction()
{
	return FPDLegsThrow::ReleaseShare;
}

FAnimInstanceProxy* UPDSquadLegsAnimInstance::CreateAnimInstanceProxy()
{
	return new FPDLegsAnimProxy(this);
}

void UPDSquadLegsAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	GetProxyOnGameThread<FPDLegsAnimProxy>().InitLegs(GetSkelMeshComponent());
	GetProxyOnGameThread<FPDLegsAnimProxy>().SetMayHang(true);
	FillInMissingClips();
	OnMontageStarted.AddUniqueDynamic(this, &UPDSquadLegsAnimInstance::OnStandInMontageStarted);
}

void UPDSquadLegsAnimInstance::FillInMissingClips()
{
	using namespace PDSquadLegsPrivate;
	if (not CurrentSkeleton || M_DeathMontage)
	{
		return;
	}
	const USkeletalMeshComponent* const Mesh = GetSkelMeshComponent();
	const FPDLegsTuning Tuning = UPDLegsData::GetTuning(IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr);
	M_FireMontage = FPDStandInMontage::Make(*this, CurrentSkeleton, FireMontageSeconds);
	M_ActionMontage = FPDStandInMontage::Make(*this, CurrentSkeleton, ActionMontageSeconds);
	M_DeathMontage = FPDStandInMontage::Make(*this, CurrentSkeleton, Tuning.DeathSeconds);

	for (UAnimMontage** const Clip : {
		     &WeaponMontages.RifleSingleFireMontage, &WeaponMontages.RifleBurstFireMontage,
		     &WeaponMontages.RifleCrouchSingleFireMontage, &WeaponMontages.RifleCrouchBurstFireMontage,
		     &WeaponMontages.RifleProneSingleFireMontage, &WeaponMontages.RifleProneBurstFireMontage,
		     &WeaponMontages.HipFireSingleMontage, &WeaponMontages.HipFireBurstMontage,
		     &WeaponMontages.HipFireCrouchSingleMontage, &WeaponMontages.HipFireCrouchBurstMontage,
		     &WeaponMontages.HipFireProneSingleMontage, &WeaponMontages.HipFireProneBurstMontage})
	{
		FillIn(*Clip, M_FireMontage);
	}
	FillInList(WeaponMontages.PistolSingleFireMontages, M_FireMontage);
	FillInList(WeaponMontages.PistolCrouchSingleFireMontages, M_FireMontage);
	FillInList(WeaponMontages.PistolProneSingleFireMontages, M_FireMontage);
	for (UAnimMontage** const Clip : {
		     &WeaponMontages.MontageReloadRifleStanding, &WeaponMontages.MontageReloadRifleHip,
		     &WeaponMontages.MontageReloadPistolStanding, &WeaponMontages.SwitchToPistolMontage,
		     &WeaponMontages.SwitchToRifleMontage, &AimPositionMontages.StandingToCrouch,
		     &AimPositionMontages.HipToCrouch, &AimPositionMontages.CrouchToHip,
		     &AimPositionMontages.CrouchToStanding, &AimPositionMontages.CrouchToPistol,
		     &AimPositionMontages.PistolToCrouch, &AimPositionMontages.Welding,
		     &AimPositionMontages.GrenadePullAndThrow, &AimPositionMontages.Shovelling})
	{
		FillIn(*Clip, M_ActionMontage);
	}
	if (not MarchMontage)
	{
		MarchMontage = M_ActionMontage;
	}
	FillInList(DeathMontages.StandingDeathMontages, M_DeathMontage);
	FillInList(DeathMontages.CrouchedDeathMontages, M_DeathMontage);
}

void UPDSquadLegsAnimInstance::OnStandInMontageStarted(UAnimMontage* StartedMontage)
{
	if (StartedMontage == M_DeathMontage)
	{
		StartDeath();
		return;
	}
	if (StartedMontage == M_FireMontage)
	{
		LungeAtAimedTarget();
	}
}

void UPDSquadLegsAnimInstance::LungeAtAimedTarget()
{
	const USkeletalMeshComponent* const Mesh = GetSkelMeshComponent();
	FPDLegsSolver& Solver = GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver();
	// PlayLunge knows the target better than the aiming angle does.
	if (not IsValid(Mesh) || Solver.GetIsLunging())
	{
		return;
	}
	const FVector Direction = Mesh->GetComponentRotation().RotateVector(FRotator(0.f, AimOffsetAngle, 0.f).Vector());
	Solver.PlayLunge(Mesh->GetComponentLocation() + Direction * PDSquadLegsPrivate::ShotLungeDistance,
		PDSquadLegsPrivate::ShotLungeSeconds);
}
