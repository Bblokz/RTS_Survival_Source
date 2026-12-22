// Copyright (c) Bas Blokzijl. All rights reserved.
#include "EmplacedDShK.h"

#include "RTS_Survival/Weapons/BulletStream/BulletStreamComponent.h"

void UEmplacedDShK::SetupPresentation(FInitWeaponStatTrace& Parameters)
{
	UMeshComponent* Mesh = Parameters.MeshComponent;
	if (not IsValid(Mesh) || not IsValid(Mesh->GetWorld()) || Mesh->GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UBulletStreamComponent* Emitter = NewObject<UBulletStreamComponent>(Mesh->GetOwner());
	Emitter->SetupAttachment(Mesh, Parameters.FireSocketName);
	Emitter->Configure(Parameters.WeaponVFX, Parameters.BurstCooldown, EBulletStreamStyle::EmplacedDShK);
	Emitter->RegisterComponent();
	M_Emitter = Emitter;

	// Suppress the old recorded burst and Niagara flash, retaining the casing and impact settings.
	Parameters.WeaponVFX.LaunchSound = nullptr;
	Parameters.WeaponVFX.LaunchEffectSettings.LaunchEffect = nullptr;
}

void UEmplacedDShK::FireTracerProjectile(const FVector& LaunchLocation, const FVector& EndLocation,
                                         const float ProjectileLaunchTime) const
{
	if (GetIsWeaponHiddenInGame())
	{
		return;
	}
	if (UBulletStreamComponent* Emitter = M_Emitter.Get())
	{
		Emitter->Emit(LaunchLocation, EndLocation, false);
	}
}
