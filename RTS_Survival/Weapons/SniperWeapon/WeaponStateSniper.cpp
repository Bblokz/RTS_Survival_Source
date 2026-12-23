// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/SniperWeapon/WeaponStateSniper.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Weapons/Net/WeaponCues.h"

#include "RTS_Survival/Weapons/SniperWeapon/SniperAimLaserComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"

namespace WeaponStateSniperStatics
{
	// Far above any soldier's health and damage reduction: one hit kills, yet the damage still runs the regular chain.
	constexpr float LethalInfantryDamage = 1000000.f;

	// The owner asks to fire every 0.3 s while it engages; a missed request or two hides the laser.
	constexpr float EngageHeartbeatWindow = 0.5f;

	// Without a hit the visible laser fades out a little beyond the aim point instead of running the full trace.
	constexpr float NoHitLaserLengthMlt = 1.25f;

	// How often the host repeats an unchanged aim, and how far the target must move to be told sooner.
	constexpr float AimNoteSeconds = 0.6f;
	constexpr double AimNoteMoveCm = 15.0;
}

bool UWeaponStateSniper::GetIsSniperWeaponName(const EWeaponName WeaponName)
{
	switch (WeaponName)
	{
	case EWeaponName::Kar_Sniper:
	case EWeaponName::Mosin_Snip:
		return true;
	default:
		return false;
	}
}

void UWeaponStateSniper::InitSniperAimLaser()
{
	if (not IsValid(World) || not World->IsGameWorld())
	{
		// Editor previews of the weapon Blueprint need no laser.
		return;
	}
	AActor* WeaponActor = IsValid(MeshComponent) ? MeshComponent->GetOwner() : nullptr;
	if (not IsValid(WeaponActor))
	{
		ReportErrorForWeapon("Sniper weapon has no weapon actor to carry its aim laser.");
		return;
	}
	// Unique name: a Blueprint that sets its weapon up again must not collide with the earlier laser.
	const FName LaserName = MakeUniqueObjectName(
		WeaponActor, USniperAimLaserComponent::StaticClass(), TEXT("SniperAimLaser"));
	USniperAimLaserComponent* AimLaser = NewObject<USniperAimLaserComponent>(
		WeaponActor, USniperAimLaserComponent::StaticClass(), LaserName);
	AimLaser->RegisterComponent();
	AimLaser->InitAimLaser(this);
	M_AimLaser = AimLaser;
}

bool UWeaponStateSniper::GetIsEngagingTarget() const
{
	if (not IsValid(World) || M_LastFireRequestTime < 0.f || not WeaponOwner.GetObject())
	{
		return false;
	}
	if (World->GetTimeSeconds() - M_LastFireRequestTime > WeaponStateSniperStatics::EngageHeartbeatWindow)
	{
		return false;
	}
	// A ground target has no actor; an actor target that died ends the laser at once, before the owner retargets.
	AActor* TargetActor = WeaponOwner->GetTargetActor(WeaponIndex);
	return TargetActor == nullptr || RTSFunctionLibrary::RTSIsValid(TargetActor);
}

bool UWeaponStateSniper::ResolveAimLine(FSniperAimLine& OutAimLine) const
{
	if (not IsValid(World))
	{
		return false;
	}
	FVector TraceEnd;
	if (not GetShotTraceEndpoints(OutAimLine.Start, TraceEnd))
	{
		return false;
	}

	FCollisionQueryParams AimParams(FName(TEXT("SniperAimLaser")), false, nullptr);
	AppendIgnoredActorsToQuery(AimParams);
	FHitResult AimHit;
	OutAimLine.bHitsSomething = World->LineTraceSingleByChannel(
		AimHit, OutAimLine.Start, TraceEnd, TraceChannel, AimParams);
	if (OutAimLine.bHitsSomething)
	{
		OutAimLine.End = AimHit.ImpactPoint;
		OutAimLine.bHitsInfantry = GetHitInfantry(AimHit) != nullptr;
		return true;
	}

	OutAimLine.bHitsInfantry = false;
	const FVector AimPoint = WeaponOwner->GetTargetLocation(WeaponIndex);
	const float VisibleLength = FVector::Dist(OutAimLine.Start, AimPoint) *
		WeaponStateSniperStatics::NoHitLaserLengthMlt;
	OutAimLine.End = OutAimLine.Start + (TraceEnd - OutAimLine.Start).GetSafeNormal() * VisibleLength;
	return true;
}

void UWeaponStateSniper::FireWeaponSystem()
{
	if (not bM_ReplayingRound && FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	FVector LaunchLocation;
	FVector TraceEnd;
	if (not GetShotTraceEndpoints(LaunchLocation, TraceEnd))
	{
		return;
	}
	FireAccurateTrace(LaunchLocation, TraceEnd);
	if (GetIsValidAimLaser())
	{
		M_AimLaser->OnShotFired();
	}
}

void UWeaponStateSniper::OnAsyncTraceHitValidActor(const FHitResult& TraceHit, FVector& OutEndLocation,
                                                   const FRotator& ImpactRotation,
                                                   const ERTSSurfaceType SurfaceTypeHit)
{
	ASquadUnit* HitInfantry = GetHitInfantry(TraceHit);
	if (HitInfantry == nullptr)
	{
		// Vehicles, buildings and the rest take the rifle's regular small arms damage.
		Super::OnAsyncTraceHitValidActor(TraceHit, OutEndLocation, ImpactRotation, SurfaceTypeHit);
		return;
	}
	OutEndLocation = TraceHit.ImpactPoint;
	KillHitInfantry(HitInfantry, TraceHit, ImpactRotation, SurfaceTypeHit);
}

void UWeaponStateSniper::OnFireRequested()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (IsValid(World))
	{
		M_LastFireRequestTime = World->GetTimeSeconds();
	}
	if (GetIsValidAimLaser())
	{
		M_AimLaser->WakeAimLaser();
	}
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		NoteAim();
	}
}

void UWeaponStateSniper::NoteAim()
{
	if (not IsValid(WeaponOwner.GetObject()))
	{
		return;
	}
	const FVector AimPoint = WeaponOwner->GetTargetLocation(WeaponIndex);
	const float Now = World->GetTimeSeconds();
	const bool bIsRecent = M_LastAimNoteTime >= 0.f && Now - M_LastAimNoteTime < WeaponStateSniperStatics::AimNoteSeconds;
	if (bIsRecent && AimPoint.Equals(M_LastAimNotePoint, WeaponStateSniperStatics::AimNoteMoveCm))
	{
		return;
	}
	M_LastAimNoteTime = Now;
	M_LastAimNotePoint = AimPoint;
	constexpr int32 NoDuration = 0;
	FRTSWeaponCues::Note(*this, ERTSNetCue::SniperAim, NoDuration, AimPoint);
}

void UWeaponStateSniper::NetCopy_Aim(const FVector& AimPoint)
{
	if (not IsValid(World) || not GetIsValidAimLaser())
	{
		return;
	}
	ExplicitAimPoint = AimPoint;
	// The host repeats its aim less often than its own heartbeat, so this one lasts longer.
	M_LastFireRequestTime = World->GetTimeSeconds() + WeaponStateSniperStatics::AimNoteSeconds;
	M_AimLaser->WakeAimLaser();
}

void UWeaponStateSniper::OnDisableWeapon()
{
	Super::OnDisableWeapon();
	M_LastFireRequestTime = -1.f;
	if (M_AimLaser.IsValid())
	{
		M_AimLaser->HideAimLaser();
	}
}

bool UWeaponStateSniper::GetShotTraceEndpoints(FVector& OutStart, FVector& OutEnd) const
{
	if (not IsValid(MeshComponent) || not WeaponOwner.GetObject())
	{
		return false;
	}
	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	OutStart = LaunchAndForward.Key;

	// Aim from the muzzle, not from the weapon actor the owner's fire direction is computed from.
	const FVector Target = bM_NetClient ? ExplicitAimPoint : WeaponOwner->GetTargetLocation(WeaponIndex);
	FVector ShotDirection = (Target - OutStart).GetSafeNormal();
	if (ShotDirection.IsNearlyZero())
	{
		ShotDirection = LaunchAndForward.Value;
	}
	const float TraceLength = WeaponData.Range *
		DeveloperSettings::GameBalance::Ranges::TraceSimulationRangeMlt *
		GetFlightRangeMltForCurrentTarget();
	OutEnd = OutStart + ShotDirection * TraceLength;
	return true;
}

void UWeaponStateSniper::FireAccurateTrace(const FVector& LaunchLocation, const FVector& TraceEnd)
{
	if (not bM_ReplayingRound && FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not IsValid(World))
	{
		return;
	}
	const float ProjectileLaunchTime = World->GetTimeSeconds();

	// Same query as the aim laser, but async and with physical materials for the impact effect.
	FCollisionQueryParams TraceParams(FName(TEXT("SniperFireTrace")), false, nullptr);
	TraceParams.bReturnPhysicalMaterial = true;
	AppendIgnoredActorsToQuery(TraceParams);

	FTraceDelegate TraceDelegate;
	const TWeakObjectPtr<UWeaponStateSniper> WeakThis(this);
	TraceDelegate.BindLambda(
		[WeakThis, ProjectileLaunchTime, LaunchLocation, TraceEnd](const FTraceHandle& TraceHandle,
		                                                           FTraceDatum& TraceDatum)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->OnAsyncTraceComplete(TraceDatum, ProjectileLaunchTime, LaunchLocation, TraceEnd);
		});
	World->AsyncLineTraceByChannel(
		EAsyncTraceType::Single,
		LaunchLocation,
		TraceEnd,
		TraceChannel,
		TraceParams,
		FCollisionResponseParams::DefaultResponseParam,
		&TraceDelegate);
}

ASquadUnit* UWeaponStateSniper::GetHitInfantry(const FHitResult& Hit)
{
	AActor* HitActor = Hit.GetActor();
	if (not IsValid(HitActor))
	{
		return nullptr;
	}
	ASquadUnit* Infantry = Cast<ASquadUnit>(HitActor);
	if (Infantry == nullptr)
	{
		// The rifle or helmet of a soldier is a child actor of that soldier.
		AActor* ParentActor = HitActor->GetParentActor();
		Infantry = Cast<ASquadUnit>(IsValid(ParentActor) ? ParentActor : HitActor->GetAttachParentActor());
	}
	if (Infantry == nullptr || not RTSFunctionLibrary::RTSIsValid(Infantry))
	{
		return nullptr;
	}
	return Infantry;
}

void UWeaponStateSniper::KillHitInfantry(ASquadUnit* Infantry, const FHitResult& TraceHit,
                                         const FRotator& ImpactRotation, const ERTSSurfaceType SurfaceTypeHit)
{
	if (not bM_NetClient && FluxDamageHitActor_DidActorDie(Infantry, WeaponStateSniperStatics::LethalInfantryDamage))
	{
		OnActorKilled(Infantry);
	}
	CreateTraceImpact(TraceHit.ImpactPoint, SurfaceTypeHit, TraceHit.ImpactNormal, ImpactRotation);
}

bool UWeaponStateSniper::GetIsValidAimLaser() const
{
	if (M_AimLaser.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_AimLaser",
		"GetIsValidAimLaser",
		this);
	return false;
}
