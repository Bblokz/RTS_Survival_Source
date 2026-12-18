// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"

void UWeaponStateAircraftStrafeGun::NetCopy_Volley(const FVector& Aim, const int16 Ground, const uint16 Seed,
                                                  const float Late)
{
	ExplicitAimPoint = Aim;
	FStrafeGunAim Solution;
	if (not bM_NetClient || not ComputeStrafeGunAim(Solution) || not ValidateAndCacheSockets())
	{
		return;
	}
	Solution.AimCentre = Aim;
	NetCopy_PlayLaunch(Solution.GunLineDirection);
	FStrafeVolley Volley;
	Volley.Seed = Seed;
	PlanVolley(Solution, Volley);
	Volley.LaunchTime -= Late;
	FStrafeGroundPlane Plane;
	Plane.Point = Aim;
	Plane.Point.Z = Ground;
	ResolveVolley(Volley, Ground == MIN_int16 ? nullptr : &Plane);
}
