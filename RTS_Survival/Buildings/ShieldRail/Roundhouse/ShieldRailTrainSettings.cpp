// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainSettings.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "ShieldRailTrain.h"

namespace ShieldRailTrainSettingsPrivate
{
	TSoftObjectPtr<UStaticMesh> GetMesh(const FString& Name)
	{
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Roundhouse/Meshes/%s.%s"), *Name, *Name)));
	}

	TSoftObjectPtr<UMaterialInterface> GetPaint(const FString& Name)
	{
		return TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Roundhouse/Materials/%s.%s"), *Name, *Name)));
	}

	/** @param Turret Below Blueprints. */
	FShieldRailWagonDesign MakeDesign(const FString& Name, const FString& Turret, const TArray<FVector>& Mounts)
	{
		FShieldRailWagonDesign Design;
		Design.Hull = GetMesh(TEXT("SM_ShieldTrain_") + Name);
		Design.BurntHull = GetMesh(TEXT("SM_ShieldTrain_") + Name + TEXT("_Burnt"));
		Design.Turret = TSoftClassPtr<ACPPTurretsMaster>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Blueprints/%s.%s_C"), *Turret, *FPaths::GetCleanFilename(Turret))));
		Design.Mounts = Mounts;
		return Design;
	}
}

UShieldRailTrainSettings::UShieldRailTrainSettings()
{
	using namespace ShieldRailTrainSettingsPrivate;
	TrainClass = TSoftClassPtr<AShieldRailTrain>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Roundhouse/BP_ShieldRailTrain.BP_ShieldRailTrain_C")));
	Bogie = GetMesh(TEXT("SM_ShieldTrain_Bogie"));
	Table = GetMesh(TEXT("SM_Roundhouse_Table"));
	Rim = GetMesh(TEXT("SM_Roundhouse_Rim"));
	DoorPanel = GetMesh(TEXT("SM_Roundhouse_DoorPanel"));
	WagonSmoke = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Large."
			"NS_DestructionSmoke_Large")));
	// The rings of build_train.py.
	Motor = MakeDesign(TEXT("Motor"), TEXT("Turrets/Russian/Medium/T34Turrets/Rus_Turret_T34_85"), {FVector(0.0, 0.0, 342.0)});
	Motor.Health = 2000.f;
	Motor.TurretPaint = GetPaint(TEXT("MI_ShieldTrain_GunMotor"));
	Rocket = MakeDesign(TEXT("Rocket"), TEXT("GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/BM13/Rus_EmbTurret_BM13"),
	                    {FVector(0.0, 0.0, 312.0)});
	Rocket.TurretPaint = GetPaint(TEXT("MI_ShieldTrain_GunRocket"));
	Flak = MakeDesign(TEXT("Flak"), TEXT("Turrets/Russian/Medium/T34Turrets/T34AA/Rus_Turret_T34AA"),
	                  {FVector(200.0, 0.0, 210.0), FVector(-200.0, 0.0, 210.0)});
	Flak.TurretPaint = GetPaint(TEXT("MI_ShieldTrain_GunFlak"));
	Troop = MakeDesign(TEXT("Troop"),
	                   TEXT("GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/BTR152A/Rus_Turret_BTR152A_ZPTU2"),
	                   {FVector(0.0, 0.0, 372.0)});
	Troop.Health = 2000.f;
	Troop.TurretPaint = GetPaint(TEXT("MI_ShieldTrain_GunTroop"));
	Troop.bShowGunStand = true;
}

const FShieldRailWagonDesign& UShieldRailTrainSettings::GetDesign(const EShieldRailWagonKind Kind) const
{
	switch (Kind)
	{
	case EShieldRailWagonKind::Rocket:
		return Rocket;
	case EShieldRailWagonKind::Flak:
		return Flak;
	case EShieldRailWagonKind::Troop:
		return Troop;
	default:
		return Motor;
	}
}

TArray<FSoftObjectPath> UShieldRailTrainSettings::GetAssets() const
{
	TArray<FSoftObjectPath> Assets = {
		TrainClass.ToSoftObjectPath(), Bogie.ToSoftObjectPath(), Table.ToSoftObjectPath(), DoorPanel.ToSoftObjectPath(),
		WagonSmoke.ToSoftObjectPath(), Rim.ToSoftObjectPath()
	};
	for (const FShieldRailWagonDesign* Design : {&Motor, &Rocket, &Flak, &Troop})
	{
		Assets.Append({
			Design->Hull.ToSoftObjectPath(), Design->BurntHull.ToSoftObjectPath(), Design->Turret.ToSoftObjectPath()
		});
		if (not Design->TurretPaint.IsNull())
		{
			Assets.Add(Design->TurretPaint.ToSoftObjectPath());
		}
	}
	return Assets;
}
