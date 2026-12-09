// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ColdMortarLaunchShell.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"
#include "RTS_Survival/Weapons/ImpactVfxAuthoring/ImpactVfxSpriteScale.h"
#include "Sound/SoundBase.h"

AColdMortarLaunchShell::AColdMortarLaunchShell()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	M_ShellMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShellMesh"));
	M_ShellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_ShellMesh->SetGenerateOverlapEvents(false);
	M_ShellMesh->SetCanEverAffectNavigation(false);
	SetRootComponent(M_ShellMesh);
}

void AColdMortarLaunchShell::Launch(const FVector& MuzzleLocation, const FVector& LaunchDirection)
{
	const UFreezeStrikeSettings* const Settings = GetDefault<UFreezeStrikeSettings>();
	M_MuzzleLocation = MuzzleLocation;
	M_LaunchDirection = LaunchDirection.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const float ClimbSeconds = FMath::Max(Settings->MortarShellClimbSeconds, UE_KINDA_SMALL_NUMBER);
	// The strike's own shell appears at this height above its target: the climb ends where that fall begins.
	M_ClimbSpeed = Settings->ShellFallStartHeight / ClimbSeconds;
	M_ClimbedSeconds = 0.f;

	Launch_ShowMuzzleBurst();
	Launch_SetupShell();
	SetLifeSpan(ClimbSeconds);
	SetActorTickEnabled(true);
}

void AColdMortarLaunchShell::Launch_ShowMuzzleBurst() const
{
	const UFreezeStrikeSettings* const Settings = GetDefault<UFreezeStrikeSettings>();
	USoundBase* const LaunchSound = Settings->MortarLaunchSound.LoadSynchronous();
	if (IsValid(LaunchSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, M_MuzzleLocation);
	}

	UNiagaraSystem* const LaunchEffect = Settings->MortarLaunchEffect.LoadSynchronous();
	if (not IsValid(LaunchEffect))
	{
		return;
	}
	const FVector EffectScale(Settings->MortarLaunchEffectScale);
	UNiagaraComponent* const EffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this, LaunchEffect, M_MuzzleLocation, M_LaunchDirection.Rotation(), EffectScale);
	if (IsValid(EffectComponent))
	{
		// Component scale does not reach sprite sizes; the game's impact effects read this parameter for them.
		ImpactVfxSpriteScale::ApplyImpactScale(*EffectComponent, EffectScale);
	}
}

void AColdMortarLaunchShell::Launch_SetupShell()
{
	const UFreezeStrikeSettings* const Settings = GetDefault<UFreezeStrikeSettings>();
	// The same shell that falls on the target, turned so its nose leads the climb.
	const FQuat ShellRotation = FQuat(M_LaunchDirection.Rotation()) * FQuat(Settings->ShellRotation);
	SetActorLocationAndRotation(M_MuzzleLocation, ShellRotation);
	M_ShellMesh->SetStaticMesh(Settings->ShellMesh.LoadSynchronous());
	M_ShellMesh->SetWorldScale3D(FVector(Settings->ShellScale));
	M_ShellMesh->SetCastShadow(false);

	UNiagaraSystem* const TrailEffect = Settings->ShellTrailEffect.LoadSynchronous();
	if (not IsValid(TrailEffect))
	{
		return;
	}
	M_Trail = UNiagaraFunctionLibrary::SpawnSystemAttached(
		TrailEffect, M_ShellMesh, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::SnapToTarget, true);
	if (IsValid(M_Trail))
	{
		M_Trail->SetWorldScale3D(FVector(Settings->ShellTrailScale));
	}
}

void AColdMortarLaunchShell::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	M_ClimbedSeconds += DeltaSeconds;
	SetActorLocation(M_MuzzleLocation + M_LaunchDirection * (M_ClimbSpeed * M_ClimbedSeconds));
}
