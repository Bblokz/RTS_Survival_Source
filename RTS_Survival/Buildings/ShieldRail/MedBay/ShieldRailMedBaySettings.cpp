// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedBaySettings.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

namespace ShieldRailMedBaySettingsPrivate
{
	template <typename AssetType>
	TSoftObjectPtr<AssetType> GetAsset(const TCHAR* Folder, const TCHAR* Name)
	{
		return TSoftObjectPtr<AssetType>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/%s/%s.%s"), Folder, Name, Name)));
	}

	template <typename AssetType>
	TSoftObjectPtr<AssetType> GetOwn(const TCHAR* Name)
	{
		return GetAsset<AssetType>(TEXT("Blueprints/Buildings/ShieldRail/MedBay"), Name);
	}

	TSoftObjectPtr<UMaterialInterface> GetKitLamp(const TCHAR* Name)
	{
		return GetAsset<UMaterialInterface>(TEXT("Blueprints/Buildings/ShieldRail/Materials"), Name);
	}
}

UShieldRailMedBaySettings::UShieldRailMedBaySettings()
{
	using namespace ShieldRailMedBaySettingsPrivate;
	Base = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Base"));
	Rib = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Rib"));
	Bow = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Bow"));
	Rope = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Rope"));
	Glow = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Glow"));
	Lamp = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Lamp"));
	Signal = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Signal"));
	Medics = {GetOwn<UStaticMesh>(TEXT("SM_RailMed_Medic_A")), GetOwn<UStaticMesh>(TEXT("SM_RailMed_Medic_B"))};
	Wreck = GetOwn<UStaticMesh>(TEXT("SM_RailMed_Wreck"));
	Canvas = GetOwn<UMaterialInterface>(TEXT("MI_RailMed_Linen"));
	CanvasLit = GetOwn<UMaterialInterface>(TEXT("MI_RailMed_LinenLit"));
	GlowOn = GetOwn<UMaterialInterface>(TEXT("MI_RailMed_Glow"));
	GlowOff = GetOwn<UMaterialInterface>(TEXT("MI_RailMed_GlowLow"));
	LampOn = GetOwn<UMaterialInterface>(TEXT("MI_RailMed_Warm"));
	LampOff = GetOwn<UMaterialInterface>(TEXT("MI_RailMed_WarmOff"));
	SignalFree = GetKitLamp(TEXT("MI_ShieldRail_Lamp_Green"));
	SignalWork = GetKitLamp(TEXT("MI_ShieldRail_Lamp_Amber"));
	Smoke = GetAsset<UNiagaraSystem>(
		TEXT("Blueprints/Environment/DestructableEnvActor/Effects"), TEXT("NS_DestructionSmoke"));
	HoodSound = GetAsset<USoundBase>(TEXT("Sounds/Construction"), TEXT("ConstructionCanvas"));
}

TArray<FSoftObjectPath> UShieldRailMedBaySettings::GetAssets() const
{
	TArray<FSoftObjectPath> Assets = {
		Base.ToSoftObjectPath(), Rib.ToSoftObjectPath(), Bow.ToSoftObjectPath(), Rope.ToSoftObjectPath(), Glow.ToSoftObjectPath(),
		Lamp.ToSoftObjectPath(), Signal.ToSoftObjectPath(), Wreck.ToSoftObjectPath(), Canvas.ToSoftObjectPath(),
		CanvasLit.ToSoftObjectPath(), GlowOn.ToSoftObjectPath(), GlowOff.ToSoftObjectPath(), LampOn.ToSoftObjectPath(),
		LampOff.ToSoftObjectPath(), SignalFree.ToSoftObjectPath(), SignalWork.ToSoftObjectPath(), Smoke.ToSoftObjectPath(),
		HoodSound.ToSoftObjectPath()
	};
	for (const TSoftObjectPtr<UStaticMesh>& Medic : Medics)
	{
		Assets.Add(Medic.ToSoftObjectPath());
	}
	return Assets;
}
