// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMagazineSettings.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

namespace ShieldRailMagazineSettingsPrivate
{
	FSoftObjectPath GetPath(const FString& Name)
	{
		return FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Magazine/%s.%s"), *Name, *Name));
	}

	TSoftObjectPtr<UStaticMesh> GetMesh(const TCHAR* Name)
	{
		return TSoftObjectPtr<UStaticMesh>(GetPath(FString(TEXT("SM_RailMag_")) + Name));
	}

	TSoftObjectPtr<UMaterialInterface> GetMaterial(const TCHAR* Name)
	{
		return TSoftObjectPtr<UMaterialInterface>(GetPath(FString(TEXT("MI_RailMag_")) + Name));
	}
}

UShieldRailMagazineSettings::UShieldRailMagazineSettings()
{
	using namespace ShieldRailMagazineSettingsPrivate;
	CartCar.Chassis = TSoftObjectPtr<UStaticMesh>(GetPath(TEXT("SM_ShieldRail_AmmoCart")));
	CartCar.Speed = 600.f;
	Shells = {
		{GetMesh(TEXT("Tray_AP")), GetMaterial(TEXT("Kind_AP")), GetMaterial(TEXT("Lamp_AP"))},
		{GetMesh(TEXT("Tray_HE")), GetMaterial(TEXT("Kind_HE")), GetMaterial(TEXT("Lamp_HE"))},
		{GetMesh(TEXT("Tray_RAD")), GetMaterial(TEXT("Kind_RAD")), GetMaterial(TEXT("Lamp_RAD"))}
	};
	LampOff = GetMaterial(TEXT("Lamp_Off"));
	Closed = GetMesh(TEXT("Closed"));
	Bunker = GetMesh(TEXT("Bunker"));
	Wreck = GetMesh(TEXT("Wreck"));
	WellLeaf = GetMesh(TEXT("WellLeaf"));
	PitLeaf = GetMesh(TEXT("PitLeaf"));
	Lift = GetMesh(TEXT("Lift"));
	MastLow = GetMesh(TEXT("MastLow"));
	MastHigh = GetMesh(TEXT("MastHigh"));
	Jib = GetMesh(TEXT("Jib"));
	Trolley = GetMesh(TEXT("Trolley"));
	Rope = GetMesh(TEXT("Rope"));
	Spreader = GetMesh(TEXT("Spreader"));
	KindLamp = GetMesh(TEXT("Lamp"));
	Beacon = GetMesh(TEXT("Beacon"));
	RadixiteFire.RadiusCm = 350.f;
	RadixiteFire.DurationSeconds = 8.f;
	RadixiteFire.DamagePerSecond = 18.f;
	RadixiteFire.FlameColorMlt = FVector(1.0, 0.25, 0.2);
}

TArray<FSoftObjectPath> UShieldRailMagazineSettings::GetAssets() const
{
	TArray<FSoftObjectPath> Assets = {
		CartCar.Chassis.ToSoftObjectPath(), LampOff.ToSoftObjectPath(), Closed.ToSoftObjectPath(), Bunker.ToSoftObjectPath(),
		Wreck.ToSoftObjectPath(), WellLeaf.ToSoftObjectPath(), PitLeaf.ToSoftObjectPath(), Lift.ToSoftObjectPath(),
		MastLow.ToSoftObjectPath(), MastHigh.ToSoftObjectPath(), Jib.ToSoftObjectPath(), Trolley.ToSoftObjectPath(),
		Rope.ToSoftObjectPath(), Spreader.ToSoftObjectPath(), KindLamp.ToSoftObjectPath(), Beacon.ToSoftObjectPath()
	};
	for (const FShieldRailShellLook& Shell : Shells)
	{
		Assets.Append({Shell.Tray.ToSoftObjectPath(), Shell.Paint.ToSoftObjectPath(), Shell.Lamp.ToSoftObjectPath()});
	}
	return Assets;
}
