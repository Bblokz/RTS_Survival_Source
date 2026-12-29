// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairSettings.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace ShieldRailRepairSettingsPrivate
{
	template <typename AssetType>
	TSoftObjectPtr<AssetType> Get(const FString& Folder, const FString& Name)
	{
		return TSoftObjectPtr<AssetType>(
			FSoftObjectPath(FString::Printf(TEXT("/Game/%s/%s.%s"), *Folder, *Name, *Name)));
	}

	TSoftObjectPtr<UStaticMesh> GetMesh(const TCHAR* Name)
	{
		return Get<UStaticMesh>(TEXT("RTS_Survival/Blueprints/Buildings/ShieldRail/RepairBay"),
		                        FString(TEXT("SM_RailRepair_")) + Name);
	}
}

UShieldRailRepairSettings::UShieldRailRepairSettings()
{
	using namespace ShieldRailRepairSettingsPrivate;
	const FString Equipment = TEXT("RTS_Survival/Blueprints/Squads/SquadUnits/Ger/Equipment");
	Base = GetMesh(TEXT("Base"));
	Wreck = GetMesh(TEXT("Wreck"));
	Hoops = GetMesh(TEXT("Hoops"));
	Cradle = GetMesh(TEXT("Cradle"));
	Clamp = GetMesh(TEXT("Clamp"));
	Roller = GetMesh(TEXT("Roller"));
	Stand = GetMesh(TEXT("Stand"));
	Creeper = GetMesh(TEXT("Creeper"));
	Beacon = GetMesh(TEXT("Beacon"));
	Sparks = Get<UNiagaraSystem>(Equipment, TEXT("NS_Sparks_Welding"));
	WeldPoint = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	WeldGlow = Get<UMaterialInterface>(TEXT("RTS_Survival/Blueprints/Buildings/ShieldRail/Materials"), TEXT("MI_ShieldRail_Lamp_Amber"));
	WeldSound = Get<USoundBase>(Equipment + TEXT("/SoundFX"), TEXT("S_Welding"));
	RollSound = Get<USoundBase>(TEXT("RTS_Survival/Sounds/Crane"), TEXT("S_CraneMontage"));
	ClampSound = Get<USoundBase>(TEXT("IndustrialAmbientSound/Cues/Mechanisms"), TEXT("Machine_Switch_3_Cue"));
	Attenuation = Get<USoundAttenuation>(TEXT("RTS_Survival/Sounds/Settings/Attachments"), TEXT("Att_Attachments"));
}

TArray<FSoftObjectPath> UShieldRailRepairSettings::GetAssets() const
{
	return {
		Base.ToSoftObjectPath(), Wreck.ToSoftObjectPath(), Hoops.ToSoftObjectPath(), Cradle.ToSoftObjectPath(),
		Clamp.ToSoftObjectPath(), Roller.ToSoftObjectPath(), Stand.ToSoftObjectPath(), Creeper.ToSoftObjectPath(),
		Beacon.ToSoftObjectPath(), Sparks.ToSoftObjectPath(), WeldSound.ToSoftObjectPath(), RollSound.ToSoftObjectPath(),
		WeldPoint.ToSoftObjectPath(), WeldGlow.ToSoftObjectPath(), ClampSound.ToSoftObjectPath(), Attenuation.ToSoftObjectPath()
	};
}
