// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Turret/TurretAnimInstance/MillstoneMortarAnimInstance.h"

#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

void UMillstoneMortarAnimInstance::NativeUpdateAnimation(const float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (M_ShownPitch < 0.f)
	{
		M_ShownPitch = RestPitchDegrees;
	}
	const float WantedPitch = GetIsReadyToFire() ? FiringPitchDegrees : RestPitchDegrees;
	M_ShownPitch = FMath::FInterpConstantTo(M_ShownPitch, WantedPitch, DeltaSeconds, ElevationDegreesPerSecond);
	// The base class added the muzzle jump of the fire kick to the aim pitch; keep only the jump.
	const float MuzzleJump = CradlePitchRotation.Pitch - Pitch;
	CradlePitchRotation = FRotator(M_ShownPitch + MuzzleJump, 0.f, 0.f);
}

bool UMillstoneMortarAnimInstance::GetIsReadyToFire() const
{
	// No turret in the animation editor's preview.
	ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(GetOwningActor());
	if (not IsValid(Turret) || not Turret->GetHasTargetOrGroundOrder())
	{
		return false;
	}
	const TArray<UWeaponState*> Weapons = Turret->GetWeapons();
	return not Weapons.IsEmpty() && IsValid(Weapons[0]) && not Weapons[0]->GetIsReloading();
}
