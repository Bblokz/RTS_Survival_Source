// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldFreezeRelayVolley.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Weapons/ImpactVfxAuthoring/ImpactVfxSpriteScale.h"
#include "RTS_Survival/WorldCampaign/BatteryFire/WorldBatteryFireRules.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainSettings.h"
#include "Sound/SoundBase.h"

namespace WorldFreezeRelayVolleyConstants
{
	// User parameters of the game's shell trail (see AProjectile).
	const FName TrailShellColorParameterName = TEXT("ShellColor");
	const FName TrailShellWidthParameterName = TEXT("ShellWidth");
	// A small step along the arc, to read the shell's direction of flight.
	constexpr float DirectionSampleAlpha = 0.01f;
	// Impacts sit a little above the frost band so they are not buried in it.
	constexpr float ImpactHeightAboveMap = 10.f;
}

AWorldFreezeRelayVolley::AWorldFreezeRelayVolley()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("VolleyRoot")));
}

void AWorldFreezeRelayVolley::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (FWorldFreezeRelayShot& Shot : M_Shots)
	{
		RemoveShotVisuals(Shot);
	}
	M_Shots.Reset();
	Super::EndPlay(EndPlayReason);
}

void AWorldFreezeRelayVolley::QueueShot(const FVector& MuzzleLocation, const FVector& ImpactLocation,
                                        const float DelaySeconds, const bool bPlaysSound)
{
	FWorldFreezeRelayShot Shot;
	Shot.MuzzleLocation = MuzzleLocation;
	Shot.ImpactLocation = ImpactLocation;
	Shot.SecondsUntilLaunch = FMath::Max(0.f, DelaySeconds);
	Shot.bPlaysSound = bPlaysSound;
	M_Shots.Add(Shot);
	SetActorTickEnabled(true);
}

void AWorldFreezeRelayVolley::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorldFreezeChainSettings* const Settings = UWorldFreezeChainSettings::Get();
	// Nothing in the loop adds or removes shots; the landed ones go afterwards.
	for (int32 ShotIndex = 0; ShotIndex < M_Shots.Num(); ++ShotIndex)
	{
		UpdateShot(M_Shots[ShotIndex], DeltaSeconds, *Settings);
	}

	M_Shots.RemoveAll([](const FWorldFreezeRelayShot& Shot) { return Shot.bHasLanded; });
	if (M_Shots.Num() == 0)
	{
		SetActorTickEnabled(false);
	}
}

void AWorldFreezeRelayVolley::UpdateShot(FWorldFreezeRelayShot& Shot, const float DeltaSeconds,
                                         const UWorldFreezeChainSettings& Settings)
{
	if (Shot.bHasLanded)
	{
		return;
	}

	if (not Shot.bHasLaunched)
	{
		Shot.SecondsUntilLaunch -= DeltaSeconds;
		if (Shot.SecondsUntilLaunch > 0.f)
		{
			return;
		}
		LaunchShot(Shot, Settings);
		return;
	}

	Shot.FlightSeconds += DeltaSeconds;
	const float Alpha = Shot.FlightSeconds / FMath::Max(Settings.RelayShotFlightSeconds, KINDA_SMALL_NUMBER);
	if (Alpha >= 1.f)
	{
		LandShot(Shot, Settings);
		return;
	}

	if (not IsValid(Shot.Carrier))
	{
		return;
	}

	const FVector ShellLocation = WorldBatteryFireRules::GetShellLocation(
		Shot.MuzzleLocation, Shot.ImpactLocation, Alpha, Settings.RelayShotArcHeightFactor);
	const FVector AheadLocation = WorldBatteryFireRules::GetShellLocation(
		Shot.MuzzleLocation, Shot.ImpactLocation, Alpha + WorldFreezeRelayVolleyConstants::DirectionSampleAlpha,
		Settings.RelayShotArcHeightFactor);
	Shot.Carrier->SetWorldLocationAndRotation(ShellLocation, (AheadLocation - ShellLocation).Rotation());
}

void AWorldFreezeRelayVolley::LaunchShot(FWorldFreezeRelayShot& Shot, const UWorldFreezeChainSettings& Settings)
{
	Shot.bHasLaunched = true;
	const FVector FirstStep = WorldBatteryFireRules::GetShellLocation(
		Shot.MuzzleLocation, Shot.ImpactLocation, WorldFreezeRelayVolleyConstants::DirectionSampleAlpha,
		Settings.RelayShotArcHeightFactor);
	const FRotator LaunchRotation = (FirstStep - Shot.MuzzleLocation).Rotation();
	SpawnEffect(Settings.RelayMuzzleEffect.LoadSynchronous(), Shot.MuzzleLocation, LaunchRotation,
	            Settings.RelayMuzzleEffectScale);
	USoundBase* const LaunchSound = Shot.bPlaysSound ? Settings.RelayLaunchSound.LoadSynchronous() : nullptr;
	if (IsValid(LaunchSound))
	{
		UGameplayStatics::PlaySound2D(this, LaunchSound);
	}

	// Not attached to anything: the carrier flies in world space.
	Shot.Carrier = NewObject<UStaticMeshComponent>(this);
	Shot.Carrier->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shot.Carrier->SetGenerateOverlapEvents(false);
	Shot.Carrier->SetCastShadow(false);
	Shot.Carrier->SetStaticMesh(Settings.RelayShellMesh.LoadSynchronous());
	Shot.Carrier->RegisterComponent();
	Shot.Carrier->SetWorldScale3D(FVector(Settings.RelayShellScale));
	Shot.Carrier->SetWorldLocationAndRotation(Shot.MuzzleLocation, LaunchRotation);
	LaunchShot_SpawnTrail(Shot, Settings);
}

void AWorldFreezeRelayVolley::LaunchShot_SpawnTrail(FWorldFreezeRelayShot& Shot,
                                                    const UWorldFreezeChainSettings& Settings) const
{
	UNiagaraSystem* const TrailEffect = Settings.RelayTrailEffect.LoadSynchronous();
	if (not IsValid(TrailEffect) || not IsValid(Shot.Carrier))
	{
		return;
	}

	Shot.Trail = UNiagaraFunctionLibrary::SpawnSystemAttached(
		TrailEffect, Shot.Carrier, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::SnapToTarget, true);
	if (not IsValid(Shot.Trail))
	{
		return;
	}

	Shot.Trail->SetWorldScale3D(FVector(Settings.RelayTrailEffectScale));
	Shot.Trail->SetColorParameter(WorldFreezeRelayVolleyConstants::TrailShellColorParameterName,
	                              Settings.RelayTrailColor);
	Shot.Trail->SetFloatParameter(WorldFreezeRelayVolleyConstants::TrailShellWidthParameterName,
	                              Settings.RelayTrailWidth);
}

void AWorldFreezeRelayVolley::LandShot(FWorldFreezeRelayShot& Shot, const UWorldFreezeChainSettings& Settings) const
{
	Shot.bHasLanded = true;
	RemoveShotVisuals(Shot);
	const FVector ImpactLocation = Shot.ImpactLocation
		+ FVector(0.f, 0.f, WorldFreezeRelayVolleyConstants::ImpactHeightAboveMap);
	SpawnEffect(Settings.RelayImpactEffect.LoadSynchronous(), ImpactLocation, FRotator::ZeroRotator,
	            Settings.RelayImpactEffectScale);
	USoundBase* const ImpactSound = Shot.bPlaysSound ? Settings.RelayImpactSound.LoadSynchronous() : nullptr;
	if (IsValid(ImpactSound))
	{
		UGameplayStatics::PlaySound2D(this, ImpactSound);
	}
}

void AWorldFreezeRelayVolley::RemoveShotVisuals(FWorldFreezeRelayShot& Shot) const
{
	if (IsValid(Shot.Trail))
	{
		// Left behind in the air so the trail fades out; it destroys itself when it is done.
		Shot.Trail->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Shot.Trail->Deactivate();
	}
	Shot.Trail = nullptr;

	if (IsValid(Shot.Carrier))
	{
		Shot.Carrier->DestroyComponent();
	}
	Shot.Carrier = nullptr;
}

void AWorldFreezeRelayVolley::SpawnEffect(UNiagaraSystem* Effect, const FVector& Location, const FRotator& Rotation,
                                          const float Scale) const
{
	if (not IsValid(Effect))
	{
		return;
	}

	UNiagaraComponent* const EffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this, Effect, Location, Rotation, FVector(Scale));
	if (IsValid(EffectComponent))
	{
		// Component scale does not reach sprite sizes; the game's impact effects read this parameter for them.
		ImpactVfxSpriteScale::ApplyImpactScale(*EffectComponent, FVector(Scale));
	}
}
