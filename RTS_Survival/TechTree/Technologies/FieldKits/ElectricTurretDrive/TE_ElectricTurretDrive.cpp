// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "TE_ElectricTurretDrive.h"

#include "RTS_Survival/Units/Tanks/TankMaster.h"

UTE_ElectricTurretDrive::UTE_ElectricTurretDrive()
{
	Technology = ETechnology::Tech_FieldKit_ElectricTurretDrive;
	// The owner's pick (2026-12-03); variants share their base's subtype. The Pz 38(t) R, Pz 38(t) Railgun and the
	// Sd.Kfz. 232/3 are left out because they were not named.
	TanksToApplyTo = {
		ETankSubtype::Tank_Pz38t,
		ETankSubtype::Tank_PzII_F,
		ETankSubtype::Tank_PzIII_J,
		ETankSubtype::Tank_PzIII_J_Commander,
		ETankSubtype::Tank_PzIII_AA,
		ETankSubtype::Tank_Puma,
		ETankSubtype::Tank_FlamePuma,
	};
}

void UTE_ElectricTurretDrive::ApplyOnTank_Internal(ATankMaster* Tank)
{
	if (not IsValid(Tank))
	{
		return;
	}

	Tank->SetFieldKitTraverseMultiplier(TraverseMultiplier);
}
