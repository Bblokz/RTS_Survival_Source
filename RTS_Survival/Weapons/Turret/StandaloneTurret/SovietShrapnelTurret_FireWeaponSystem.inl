// Copyright (C) Bas Blokzijl - All rights reserved.

void UShrapnelWeaponState::FireWeaponSystem()
{
	if (auto* Roof = Cast<AEmbeddedShrapnelTurret>(GetOuter()); Roof && bM_ReplayingRound)
	{
		Roof->NetCopy_Launch(*this, ExplicitAimPoint);
		return;
	}
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (auto* Roof = Cast<AEmbeddedShrapnelTurret>(GetOuter()))
	{
		Roof->Launch(*this);
		return;
	}
	CastChecked<ASovietShrapnelTurret>(GetOuter())->Launch();
}
