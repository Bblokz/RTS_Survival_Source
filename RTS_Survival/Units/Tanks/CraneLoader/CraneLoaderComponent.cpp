// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/CraneLoader/CraneLoaderComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace CraneLoaderConstants
{
	// The drill is only moved by hand when it is this far from the reload; smaller drift is not worth a visible jump.
	constexpr float MaxDriftSeconds = 0.25f;
}

UCraneLoaderComponent::UCraneLoaderComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCraneLoaderComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Turret = Cast<ACPPTurretsMaster>(GetOwner());
	BeginPlay_FindCrane();
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not GetIsValidTurret() || not GetIsValidCrane() || not GetIsValidLoadAnimation())
	{
		return;
	}
	constexpr bool bLoops = false;
	M_Crane->PlayAnimation(M_LoadAnimation, bLoops);
	M_Crane->SetPlayRate(0.f);
	World->GetTimerManager().SetTimer(M_CheckTimer, this, &UCraneLoaderComponent::UpdateCrane,
	                                  M_CheckIntervalSeconds, true);
}

void UCraneLoaderComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UCraneLoaderComponent::BeginPlay_FindCrane()
{
	TInlineComponentArray<USkeletalMeshComponent*> SkeletalMeshes(GetOwner());
	for (USkeletalMeshComponent* const SkeletalMesh : SkeletalMeshes)
	{
		if (IsValid(SkeletalMesh) && SkeletalMesh->GetFName() == M_CraneComponentName)
		{
			M_Crane = SkeletalMesh;
			return;
		}
	}
}

bool UCraneLoaderComponent::GetIsValidCrane() const
{
	if (M_Crane.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Crane", "GetIsValidCrane", GetOwner());
	return false;
}

bool UCraneLoaderComponent::GetIsValidTurret() const
{
	if (M_Turret.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Turret", "GetIsValidTurret", GetOwner());
	return false;
}

bool UCraneLoaderComponent::GetIsValidLoadAnimation() const
{
	if (IsValid(M_LoadAnimation))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_LoadAnimation", "GetIsValidLoadAnimation", GetOwner());
	return false;
}

bool UCraneLoaderComponent::GetIsVehicleMoving() const
{
	const ATankMaster* const Vehicle = Cast<ATankMaster>(M_Turret->GetParentActor());
	return IsValid(Vehicle) && Vehicle->GetVelocity().SizeSquared2D() > FMath::Square(M_MaxLoadingSpeed);
}

UWeaponState* UCraneLoaderComponent::GetLoadedWeapon() const
{
	const TArray<UWeaponState*> Weapons = M_Turret->GetWeapons();
	return Weapons.IsValidIndex(M_WeaponIndex) ? Weapons[M_WeaponIndex] : nullptr;
}

void UCraneLoaderComponent::UpdateCrane()
{
	if (not GetIsValidTurret() || not GetIsValidCrane())
	{
		return;
	}
	UWeaponState* const Weapon = GetLoadedWeapon();
	// The turret Blueprint may set up its weapon after this component began play.
	if (not IsValid(Weapon))
	{
		return;
	}
	bM_IsHeldByMovement = Weapon->GetIsReloading() && GetIsVehicleMoving();
	Weapon->SetReloadPaused(bM_IsHeldByMovement);
	const float Progress = Weapon->GetReloadProgress();
	const float SecondsLeft = Weapon->GetReloadSecondsLeft();
	// A connected client knows the progress but runs no reload timer of its own.
	ShowDrill(Progress, SecondsLeft > 0.f ? SecondsLeft : (1.f - Progress) * Weapon->GetRawWeaponData().ReloadSpeed);
}

void UCraneLoaderComponent::ShowDrill(const float Progress, const float RemainingSeconds)
{
	const float Length = M_LoadAnimation->GetPlayLength();
	const float Position = Progress * Length;
	const bool bRuns = Progress > 0.f && not bM_IsHeldByMovement && RemainingSeconds > KINDA_SMALL_NUMBER;
	if (bRuns && not M_Crane->IsPlaying())
	{
		// An animation that reached its end stops playing, so every reload starts it again.
		constexpr bool bLoops = false;
		M_Crane->Play(bLoops);
	}
	// The rate makes the drill end with the reload; the position corrects drift, a hold and an instant reload.
	M_Crane->SetPlayRate(bRuns ? (Length - Position) / RemainingSeconds : 0.f);
	if (not bRuns || FMath::Abs(M_Crane->GetPosition() - Position) > CraneLoaderConstants::MaxDriftSeconds)
	{
		constexpr bool bFireNotifies = false;
		M_Crane->SetPosition(Position, bFireNotifies);
	}
}
