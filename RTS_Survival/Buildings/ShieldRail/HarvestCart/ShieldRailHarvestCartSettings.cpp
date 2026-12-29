// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHarvestCartSettings.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

namespace ShieldRailHarvestCartSettingsPrivate
{
	TSoftObjectPtr<UStaticMesh> GetMesh(const TCHAR* Folder, const TCHAR* Name)
	{
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/%s/%s.%s"), Folder, Name, Name)));
	}

	TSoftObjectPtr<UStaticMesh> GetOwnMesh(const TCHAR* Name)
	{
		return GetMesh(TEXT("HarvestCart"), Name);
	}
}

UShieldRailHarvestCartSettings::UShieldRailHarvestCartSettings()
{
	using namespace ShieldRailHarvestCartSettingsPrivate;
	Car.Chassis = GetOwnMesh(TEXT("SM_RailWheel_Body"));
	// The small gun of the drop-off cart, on the roof of the machine house.
	Car.Turret = TSoftClassPtr<AStandaloneTurret>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusAutoTurret/"
			"BP_StandaloneTurret_RusAuto.BP_StandaloneTurret_RusAuto_C")));
	Car.TurretScale = 0.24f;
	Car.TurretOffset = FVector(-95.0, 55.0, 392.0);
	Car.Speed = 1000.f;
	House = GetOwnMesh(TEXT("SM_RailWheel_House"));
	BoomRoot = GetOwnMesh(TEXT("SM_RailWheel_BoomRoot"));
	BoomMid = GetOwnMesh(TEXT("SM_RailWheel_BoomMid"));
	BoomTip = GetOwnMesh(TEXT("SM_RailWheel_BoomTip"));
	Wheel = GetOwnMesh(TEXT("SM_RailWheel_Wheel"));
	Belt = GetOwnMesh(TEXT("SM_RailWheel_Belt"));
	Stay = GetOwnMesh(TEXT("SM_RailWheel_Rope"));
	JackBeam = GetOwnMesh(TEXT("SM_RailWheel_JackBeam"));
	JackFoot = GetOwnMesh(TEXT("SM_RailWheel_JackFoot"));
	Pile = GetMesh(TEXT("DropOff"), TEXT("SM_RailCart_Radixite"));
	Lump = GetMesh(TEXT("DropOff"), TEXT("SM_RailDrop_GrabLoad"));
	ReachMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/HarvestCart/M_RailWheel_Reach.M_RailWheel_Reach")));
}

TArray<FSoftObjectPath> UShieldRailHarvestCartSettings::GetAssets() const
{
	return {
		Car.Chassis.ToSoftObjectPath(), Car.Turret.ToSoftObjectPath(), House.ToSoftObjectPath(),
		BoomRoot.ToSoftObjectPath(), BoomMid.ToSoftObjectPath(), BoomTip.ToSoftObjectPath(), Wheel.ToSoftObjectPath(),
		Belt.ToSoftObjectPath(), Stay.ToSoftObjectPath(), JackBeam.ToSoftObjectPath(), JackFoot.ToSoftObjectPath(),
		Pile.ToSoftObjectPath(), Lump.ToSoftObjectPath(), ReachMaterial.ToSoftObjectPath()
	};
}
