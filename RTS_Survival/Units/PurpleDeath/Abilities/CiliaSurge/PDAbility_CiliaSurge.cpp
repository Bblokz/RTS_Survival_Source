// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_CiliaSurge.h"

#include "AIController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDBurster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"

namespace PDAbilityCiliaSurgeStatics
{
	// Balance. The Burster drives 34 km/h and turns 80 degrees a second (PDUnitNumbers::Burster).
	constexpr float SurgeSeconds = 3.f;
	// 61 km/h: about 50 m in one sprint.
	constexpr float SpeedMultiplier = 1.8f;
	// 16 degrees a second: at sprint speed a circle of about 60 m radius.
	constexpr float TurnShare = 0.2f;
	constexpr int32 CooldownSeconds = 25;

	constexpr float CheckSeconds = 0.1f;
	// The tank writes its speed from its data 1 s after it begins play, which would overwrite a raised speed.
	constexpr float MinAgeSeconds = 2.f;
	// Cm/s within which the speed counts as untouched since the sprint raised it.
	constexpr float SameSpeedTolerance = 0.1f;

	// Asset paths of the looks; empty until the art exists (see WIRING.md).
	const TCHAR* const TrailEffectPath = TEXT("");
	const TCHAR* const SurgeSoundPath = TEXT("");

	const FName BodyName(TEXT("TrackMesh"));
	const FName TrailSocketName(TEXT("PD_CiliaSurge"));
	// Behind and a little above the middle of the creature, for a mesh without the socket.
	const FVector TrailFallbackOffset(-150.f, 0.f, 40.f);

	const FPDAbilityRegistrar GRegisterPDCiliaSurge(
		[](const AActor& Actor) { return Actor.IsA<APDBurster>(); },
		[]() -> UClass* { return UPDAbility_CiliaSurge::StaticClass(); });
}

UPDAbility_CiliaSurge::UPDAbility_CiliaSurge()
{
	M_TrailEffect = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(FString(PDAbilityCiliaSurgeStatics::TrailEffectPath)));
	M_SurgeSound = TSoftObjectPtr<USoundBase>(
		FSoftObjectPath(FString(PDAbilityCiliaSurgeStatics::SurgeSoundPath)));
}

FText UPDAbility_CiliaSurge::GetDisplayName() const
{
	return NSLOCTEXT("PurpleDeath", "CiliaSurgeName", "Cilia Surge");
}

FText UPDAbility_CiliaSurge::GetDescription() const
{
	return FText::Format(
		NSLOCTEXT("PurpleDeath", "CiliaSurgeDescription",
		          "Sprints for {0} seconds. It can barely turn while it does."),
		FText::AsNumber(FMath::RoundToInt32(GetSurgeSeconds())));
}

int32 UPDAbility_CiliaSurge::GetCooldownSeconds() const
{
	return PDAbilityCiliaSurgeStatics::CooldownSeconds;
}

float UPDAbility_CiliaSurge::GetSurgeSeconds()
{
	return PDAbilityCiliaSurgeStatics::SurgeSeconds;
}

float UPDAbility_CiliaSurge::GetSpeedMultiplier()
{
	return PDAbilityCiliaSurgeStatics::SpeedMultiplier;
}

float UPDAbility_CiliaSurge::GetTurnShare()
{
	return PDAbilityCiliaSurgeStatics::TurnShare;
}

float UPDAbility_CiliaSurge::GetSurgeSpeed(const float Speed)
{
	return Speed * PDAbilityCiliaSurgeStatics::SpeedMultiplier;
}

float UPDAbility_CiliaSurge::GetRestoredSpeed(const float CurrentSpeed, const float SpeedBefore)
{
	const bool bIsUntouched = FMath::IsNearlyEqual(CurrentSpeed, GetSurgeSpeed(SpeedBefore),
	                                               PDAbilityCiliaSurgeStatics::SameSpeedTolerance);
	return bIsUntouched ? SpeedBefore : CurrentSpeed / PDAbilityCiliaSurgeStatics::SpeedMultiplier;
}

bool UPDAbility_CiliaSurge::GetHasSurgeEnded(const float SecondsRunning, const bool bOwnerCanGoOn)
{
	// The seconds are a sum of timer steps, which falls a hair short.
	return not bOwnerCanGoOn
		|| SecondsRunning >= PDAbilityCiliaSurgeStatics::SurgeSeconds - KINDA_SMALL_NUMBER;
}

bool UPDAbility_CiliaSurge::CanActivate(const FVector& /*Point*/, const AActor* /*Target*/) const
{
	const AActor* const Owner = GetOwner();
	return not GetIsAbilityActive() && GetOwnerCanSprint()
		&& Owner->GetGameTimeSinceCreation() >= PDAbilityCiliaSurgeStatics::MinAgeSeconds
		&& IsValid(GetOwnerPathFollower());
}

ATankMaster* UPDAbility_CiliaSurge::GetOwnerTank() const
{
	return Cast<ATankMaster>(GetOwner());
}

UTrackPathFollowingComponent* UPDAbility_CiliaSurge::GetOwnerPathFollower() const
{
	const APawn* const Pawn = Cast<APawn>(GetOwner());
	const AAIController* const Controller = IsValid(Pawn) ? Cast<AAIController>(Pawn->GetController()) : nullptr;
	return IsValid(Controller)
		       ? Cast<UTrackPathFollowingComponent>(Controller->GetPathFollowingComponent())
		       : nullptr;
}

bool UPDAbility_CiliaSurge::GetOwnerCanSprint() const
{
	ATankMaster* const Tank = GetOwnerTank();
	if (not IsValid(Tank) || not Tank->IsUnitAlive() || not Tank->GetIsOnGround() || Tank->GetIsSwallowed())
	{
		return false;
	}
	const APDBurster* const Burster = Cast<APDBurster>(Tank);
	return not IsValid(Burster) || not Burster->GetIsSwelling();
}

bool UPDAbility_CiliaSurge::DoAbility(const FVector& /*Point*/, AActor* /*Target*/)
{
	UWorld* const World = GetWorld();
	ATankMaster* const Tank = GetOwnerTank();
	UTrackPathFollowingComponent* const PathFollower = GetOwnerPathFollower();
	// Raising a raised speed could never be taken back exactly.
	if (GetIsAbilityActive() || World == nullptr || not IsValid(Tank) || not IsValid(PathFollower)
		|| PathFollower->BP_GetDesiredSpeed() <= 0.f)
	{
		return false;
	}
	M_RaisedPathFollower = PathFollower;
	M_SpeedBefore = PathFollower->BP_GetDesiredSpeed();
	M_SecondsRunning = 0.f;
	PathFollower->SetDesiredSpeed(GetSurgeSpeed(M_SpeedBefore), ESpeedUnits::CentimetersPerSecond);
	// Only the turning is held back. Growth, roots and the swelling keep their own entries; the smallest share wins.
	constexpr float FullTravel = 1.f;
	Tank->SetMobilityRestriction(this, FullTravel, GetTurnShare());
	SetAbilityActive(true);
	StartLooks();
	World->GetTimerManager().SetTimer(M_SurgeTimer, this, &UPDAbility_CiliaSurge::UpdateSurge,
	                                  PDAbilityCiliaSurgeStatics::CheckSeconds, true);
	return true;
}

void UPDAbility_CiliaSurge::UpdateSurge()
{
	M_SecondsRunning += PDAbilityCiliaSurgeStatics::CheckSeconds;
	if (GetHasSurgeEnded(M_SecondsRunning, GetOwnerCanSprint()))
	{
		StopAbility();
	}
}

void UPDAbility_CiliaSurge::OnDeactivated()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SurgeTimer);
	}
	RestoreSpeed();
	if (ATankMaster* const Tank = GetOwnerTank(); IsValid(Tank))
	{
		Tank->ClearMobilityRestriction(this);
	}
	StopLooks();
}

void UPDAbility_CiliaSurge::RestoreSpeed()
{
	UTrackPathFollowingComponent* const PathFollower = M_RaisedPathFollower.Get();
	M_RaisedPathFollower.Reset();
	if (not IsValid(PathFollower))
	{
		return;
	}
	PathFollower->SetDesiredSpeed(GetRestoredSpeed(PathFollower->BP_GetDesiredSpeed(), M_SpeedBefore),
	                              ESpeedUnits::CentimetersPerSecond);
}

void UPDAbility_CiliaSurge::StartLooks()
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	if (USoundBase* const Sound = M_SurgeSound.IsNull() ? nullptr : M_SurgeSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Owner->GetActorLocation());
	}
	UNiagaraSystem* const Effect = M_TrailEffect.IsNull() ? nullptr : M_TrailEffect.LoadSynchronous();
	if (not IsValid(Effect))
	{
		return;
	}
	USceneComponent* AttachTo = Owner->GetRootComponent();
	FName Socket = NAME_None;
	FVector Offset = PDAbilityCiliaSurgeStatics::TrailFallbackOffset;
	for (USkeletalMeshComponent* const Mesh : TInlineComponentArray<USkeletalMeshComponent*>(Owner))
	{
		if (Mesh->GetFName() == PDAbilityCiliaSurgeStatics::BodyName
			&& Mesh->DoesSocketExist(PDAbilityCiliaSurgeStatics::TrailSocketName))
		{
			AttachTo = Mesh;
			Socket = PDAbilityCiliaSurgeStatics::TrailSocketName;
			Offset = FVector::ZeroVector;
		}
	}
	constexpr bool bAutoDestroy = true;
	M_Trail = UNiagaraFunctionLibrary::SpawnSystemAttached(
		Effect, AttachTo, Socket, Offset, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, bAutoDestroy);
}

void UPDAbility_CiliaSurge::StopLooks()
{
	if (UNiagaraComponent* const Trail = M_Trail.Get())
	{
		// The particles already out fade by themselves.
		Trail->Deactivate();
	}
	M_Trail.Reset();
}
