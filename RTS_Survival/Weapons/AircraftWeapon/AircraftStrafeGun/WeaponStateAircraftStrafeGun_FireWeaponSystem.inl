// Copyright (C) Bas Blokzijl - All rights reserved.

void UWeaponStateAircraftStrafeGun::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (GetShouldUseRegularMultiTrace())
	{
		Super::FireWeaponSystem();
		return;
	}
	FStrafeGunAim Aim;
	if (not ComputeStrafeGunAim(Aim) || not ValidateAndCacheSockets())
	{
		Super::FireWeaponSystem();
		return;
	}
	FStrafeVolley Volley;
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		Volley.Seed = uint16(FMath::RandRange(0, int32(MAX_uint16)));
	}
	PlanVolley(Aim, Volley);
	if (not Aim.bReachesGround)
	{
		// The gun line ends in the air: tracers only, nothing to hit or draw.
		ResolveVolley(Volley, nullptr);
		return;
	}
	RequestGroundProbe(Volley);
}
