// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailDropOffSettings.h"

#include "Engine/StaticMesh.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

namespace ShieldRailDropOffSettingsPrivate
{
	TSoftObjectPtr<UStaticMesh> GetMesh(const TCHAR* Name)
	{
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/DropOff/%s.%s"), Name, Name)));
	}
}

UShieldRailDropOffSettings::UShieldRailDropOffSettings()
{
	using ShieldRailDropOffSettingsPrivate::GetMesh;
	CartCar.Chassis = GetMesh(TEXT("SM_RailCart_Body"));
	// It guards itself with the small gun of the crane car.
	CartCar.Turret = TSoftClassPtr<AStandaloneTurret>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusAutoTurret/"
			"BP_StandaloneTurret_RusAuto.BP_StandaloneTurret_RusAuto_C")));
	CartCar.TurretScale = 0.3f;
	CartCar.TurretOffset = FVector(404.0, 0.0, 234.0);
	CartCar.Speed = 1000.f;
	CartPortal = GetMesh(TEXT("SM_RailCart_Portal"));
	CartBeam = GetMesh(TEXT("SM_RailCart_Beam"));
	CartWeight = GetMesh(TEXT("SM_RailCart_Weight"));
	CartRadixitePile = GetMesh(TEXT("SM_RailCart_Radixite"));
	CartMetalPile = GetMesh(TEXT("SM_RailCart_Metal"));
	GrabLoad = GetMesh(TEXT("SM_RailDrop_GrabLoad"));
	LampRadixite = GetMesh(TEXT("SM_RailDrop_LampRadixite"));
	LampMetal = GetMesh(TEXT("SM_RailDrop_LampMetal"));
	YardPortal = GetMesh(TEXT("SM_RailYard_Portal"));
	YardGirder = GetMesh(TEXT("SM_RailYard_Girder"));
	YardGirderLong = GetMesh(TEXT("SM_RailYard_GirderLong"));
	YardCrabBig = GetMesh(TEXT("SM_RailYard_CrabBig"));
	YardCrabSmall = GetMesh(TEXT("SM_RailYard_CrabSmall"));
	YardClamHead = GetMesh(TEXT("SM_RailYard_ClamHead"));
	YardClamShell = GetMesh(TEXT("SM_RailYard_ClamShell"));
	YardPile = GetMesh(TEXT("SM_RailYard_Radixite"));
}

TArray<FSoftObjectPath> UShieldRailDropOffSettings::GetAssets() const
{
	return {
		CartCar.Chassis.ToSoftObjectPath(), CartCar.Turret.ToSoftObjectPath(), CartPortal.ToSoftObjectPath(),
		CartBeam.ToSoftObjectPath(), CartWeight.ToSoftObjectPath(), CartRadixitePile.ToSoftObjectPath(),
		CartMetalPile.ToSoftObjectPath(), GrabLoad.ToSoftObjectPath(), LampRadixite.ToSoftObjectPath(),
		LampMetal.ToSoftObjectPath(), YardPortal.ToSoftObjectPath(), YardGirder.ToSoftObjectPath(),
		YardGirderLong.ToSoftObjectPath(), YardCrabBig.ToSoftObjectPath(), YardCrabSmall.ToSoftObjectPath(),
		YardClamHead.ToSoftObjectPath(), YardClamShell.ToSoftObjectPath(), YardPile.ToSoftObjectPath()
	};
}
