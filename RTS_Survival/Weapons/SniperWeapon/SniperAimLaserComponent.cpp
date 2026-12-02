// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SniperAimLaserComponent.h"

#include "WeaponStateSniper.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/RTSWeaponVFXSettings/RTSWeaponVFXSettings.h"

namespace SniperAimLaserStatics
{
	const FName ColorParameterName = TEXT("Color");
	const FName IntensityParameterName = TEXT("Intensity");

	// The beam and dot meshes are 100 units across and the beam 100 units tall.
	constexpr float LaserMeshUnitSize = 100.f;

	// Shorter than this the beam is not drawn (target right at the muzzle).
	constexpr float MinBeamLength = 1.f;

	// Draw the laser over the other translucency (dust, smoke) so it stays readable.
	constexpr int32 LaserTranslucencySortPriority = 10;
}

USniperAimLaserComponent::USniperAimLaserComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// After animation and attachment updates, so the beam starts at this frame's muzzle.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void USniperAimLaserComponent::InitAimLaser(UWeaponStateSniper* SniperWeapon)
{
	M_SniperWeapon = SniperWeapon;
	const URTSWeaponVFXSettings* VfxSettings = URTSWeaponVFXSettings::Get();
	if (not IsValid(VfxSettings))
	{
		return;
	}
	const FSniperAimLaserSettings& Settings = VfxSettings->SniperAimLaser;
	UStaticMesh* BeamMesh = Settings.BeamMesh.LoadSynchronous();
	UStaticMesh* DotMesh = Settings.DotMesh.LoadSynchronous();
	UMaterialInterface* LaserMaterial = Settings.LaserMaterial.LoadSynchronous();
	if (not IsValid(BeamMesh) || not IsValid(DotMesh) || not IsValid(LaserMaterial))
	{
		RTSFunctionLibrary::ReportError(
			"Sniper aim laser: beam mesh, dot mesh or material is missing; see Project Settings > RTS Weapon VFX."
			"\n Weapon actor: " + (IsValid(GetOwner()) ? GetOwner()->GetName() : FString("None")));
		return;
	}
	M_LaserMaterial = UMaterialInstanceDynamic::Create(LaserMaterial, this);
	M_LaserMaterial->SetVectorParameterValue(SniperAimLaserStatics::ColorParameterName, Settings.Color);
	M_LaserMaterial->SetScalarParameterValue(SniperAimLaserStatics::IntensityParameterName, Settings.Intensity);
	M_BeamMesh = CreateLaserMeshComponent(BeamMesh, TEXT("SniperAimLaserBeam"));
	M_DotMesh = CreateLaserMeshComponent(DotMesh, TEXT("SniperAimLaserDot"));
}

void USniperAimLaserComponent::WakeAimLaser()
{
	if (not IsComponentTickEnabled() && IsValid(M_BeamMesh))
	{
		SetComponentTickEnabled(true);
	}
}

void USniperAimLaserComponent::OnShotFired()
{
	if (const UWorld* World = GetWorld())
	{
		M_LastShotTime = World->GetTimeSeconds();
	}
	WakeAimLaser();
}

void USniperAimLaserComponent::HideAimLaser()
{
	SetLaserMeshesVisible(false);
	StopTicking();
}

void USniperAimLaserComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                             FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsValidSniperWeapon() || not M_SniperWeapon->GetIsEngagingTarget())
	{
		HideAimLaser();
		return;
	}
	if (GetIsCarrierHidden())
	{
		// Keep ticking: the soldier may step out of the fog while still aiming.
		SetLaserMeshesVisible(false);
		return;
	}
	FSniperAimLine AimLine;
	if (not M_SniperWeapon->ResolveAimLine(AimLine))
	{
		SetLaserMeshesVisible(false);
		return;
	}
	ShowAimLine(AimLine);
}

void USniperAimLaserComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideAimLaser();
	Super::EndPlay(EndPlayReason);
}

UStaticMeshComponent* USniperAimLaserComponent::CreateLaserMeshComponent(UStaticMesh* Mesh, const FName ComponentName)
{
	AActor* WeaponActor = GetOwner();
	if (not IsValid(WeaponActor))
	{
		return nullptr;
	}
	UStaticMeshComponent* LaserMesh = NewObject<UStaticMeshComponent>(
		WeaponActor, MakeUniqueObjectName(WeaponActor, UStaticMeshComponent::StaticClass(), ComponentName));
	// World-space: placed every tick between muzzle and hit, never moved along by the weapon.
	LaserMesh->SetUsingAbsoluteLocation(true);
	LaserMesh->SetUsingAbsoluteRotation(true);
	LaserMesh->SetUsingAbsoluteScale(true);
	// Nanite draws only opaque and masked materials; the laser is additive.
	LaserMesh->bDisallowNanite = true;
	LaserMesh->SetStaticMesh(Mesh);
	LaserMesh->SetMaterial(0, M_LaserMaterial);
	LaserMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LaserMesh->SetGenerateOverlapEvents(false);
	LaserMesh->SetCanEverAffectNavigation(false);
	LaserMesh->SetCastShadow(false);
	LaserMesh->SetReceivesDecals(false);
	LaserMesh->bAffectDistanceFieldLighting = false;
	LaserMesh->SetTranslucentSortPriority(SniperAimLaserStatics::LaserTranslucencySortPriority);
	LaserMesh->SetHiddenInGame(true);
	LaserMesh->RegisterComponent();
	return LaserMesh;
}

bool USniperAimLaserComponent::GetIsCarrierHidden() const
{
	const UMeshComponent* WeaponMesh = M_SniperWeapon.IsValid() ? M_SniperWeapon->GetWeaponMeshComponent() : nullptr;
	if (IsValid(WeaponMesh) && not WeaponMesh->IsVisible())
	{
		return true;
	}
	// Fog of war hides the soldier but not its weapon child actors, so walk up to the soldier.
	for (const AActor* Carrier = GetOwner(); IsValid(Carrier); Carrier = Carrier->GetAttachParentActor())
	{
		if (Carrier->IsHidden())
		{
			return true;
		}
	}
	return false;
}

void USniperAimLaserComponent::ShowAimLine(const FSniperAimLine& AimLine)
{
	using namespace SniperAimLaserStatics;
	const URTSWeaponVFXSettings* VfxSettings = URTSWeaponVFXSettings::Get();
	if (not IsValid(VfxSettings) || not IsValid(M_BeamMesh) || not IsValid(M_DotMesh))
	{
		return;
	}
	const FSniperAimLaserSettings& Settings = VfxSettings->SniperAimLaser;
	const FVector BeamVector = AimLine.End - AimLine.Start;
	const float BeamLength = BeamVector.Size();
	if (BeamLength < MinBeamLength)
	{
		SetLaserMeshesVisible(false);
		return;
	}
	const float BeamWidthScale = Settings.BeamWidth / LaserMeshUnitSize;
	M_BeamMesh->SetWorldLocationAndRotation(
		AimLine.Start + BeamVector * 0.5f,
		FRotationMatrix::MakeFromZ(BeamVector / BeamLength).Rotator());
	M_BeamMesh->SetWorldScale3D(FVector(BeamWidthScale, BeamWidthScale, BeamLength / LaserMeshUnitSize));

	const float DotDiameter = Settings.DotDiameter * (AimLine.bHitsInfantry ? Settings.DotOnInfantryMlt : 1.f);
	M_DotMesh->SetWorldLocation(AimLine.End);
	M_DotMesh->SetWorldScale3D(FVector(DotDiameter / LaserMeshUnitSize));

	UpdateLaserIntensity(Settings);
	M_BeamMesh->SetHiddenInGame(false);
	// Without a hit the shot flies on and the laser just fades out: no dot.
	M_DotMesh->SetHiddenInGame(not AimLine.bHitsSomething);
	bM_IsLaserVisible = true;
	bM_LastAimHitsInfantry = AimLine.bHitsInfantry;
}

void USniperAimLaserComponent::UpdateLaserIntensity(const FSniperAimLaserSettings& Settings)
{
	const UWorld* World = GetWorld();
	if (not IsValid(M_LaserMaterial) || not IsValid(World) || not M_SniperWeapon.IsValid())
	{
		return;
	}
	float Intensity = Settings.Intensity;
	if (M_SniperWeapon->GetIsReloading())
	{
		Intensity *= Settings.ReloadingIntensityMlt;
	}
	const float TimeSinceShot = World->GetTimeSeconds() - M_LastShotTime;
	if (TimeSinceShot < Settings.FlashDuration)
	{
		const float FlashAlpha = 1.f - TimeSinceShot / Settings.FlashDuration;
		Intensity *= FMath::Lerp(1.f, Settings.FlashIntensityMlt, FlashAlpha);
	}
	M_LaserMaterial->SetScalarParameterValue(SniperAimLaserStatics::IntensityParameterName, Intensity);
}

void USniperAimLaserComponent::SetLaserMeshesVisible(const bool bVisible)
{
	if (bM_IsLaserVisible == bVisible)
	{
		return;
	}
	bM_IsLaserVisible = bVisible;
	if (IsValid(M_BeamMesh))
	{
		M_BeamMesh->SetHiddenInGame(not bVisible);
	}
	if (IsValid(M_DotMesh))
	{
		M_DotMesh->SetHiddenInGame(not bVisible);
	}
}

void USniperAimLaserComponent::StopTicking()
{
	if (IsComponentTickEnabled())
	{
		SetComponentTickEnabled(false);
	}
}

bool USniperAimLaserComponent::GetIsValidSniperWeapon() const
{
	if (M_SniperWeapon.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_SniperWeapon",
		"GetIsValidSniperWeapon",
		this);
	return false;
}
