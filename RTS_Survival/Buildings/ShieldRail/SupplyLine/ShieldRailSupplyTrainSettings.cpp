// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSupplyTrainSettings.h"

#include "Engine/StaticMesh.h"
#include "Sound/SoundBase.h"

namespace ShieldRailSupplyTrainSettingsPrivate
{
	template <typename AssetType>
	TSoftObjectPtr<AssetType> Get(const FString& Folder, const FString& Name)
	{
		return TSoftObjectPtr<AssetType>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/%s/%s.%s"), *Folder, *Name, *Name)));
	}

	FShieldRailSupplyWagonDesign MakeWagon(const FString& Name)
	{
		const FString Mesh = TEXT("SM_SupplyWagon_") + Name;
		return {Get<UStaticMesh>(TEXT("DishDrum"), Mesh), Get<UStaticMesh>(TEXT("DishDrum"), Mesh + TEXT("_Empty"))};
	}
}

UShieldRailSupplyTrainSettings::UShieldRailSupplyTrainSettings()
{
	using namespace ShieldRailSupplyTrainSettingsPrivate;
	Goods = {{ERTSResourceType::Resource_Radixite, 200}, {ERTSResourceType::Resource_Metal, 100}};
	Tunnel = Get<UStaticMesh>(TEXT("DishDrum"), TEXT("SM_SupplyTunnel"));
	Loco = Get<UStaticMesh>(TEXT("DishDrum"), TEXT("SM_SupplyLoco"));
	Bogie = Get<UStaticMesh>(TEXT("Roundhouse/Meshes"), TEXT("SM_ShieldTrain_Bogie"));
	Wagons = {MakeWagon(TEXT("Radixite")), MakeWagon(TEXT("Metal")), MakeWagon(TEXT("Crates"))};
	DriveSound = Get<USoundBase>(TEXT("DishDrum/Sounds"), TEXT("S_SupplyTrain_Loop"));
	Horn = Get<USoundBase>(TEXT("DishDrum/Sounds"), TEXT("S_SupplyTrain_Horn"));
}

TArray<FSoftObjectPath> UShieldRailSupplyTrainSettings::GetAssets() const
{
	TArray<FSoftObjectPath> Assets = {
		Tunnel.ToSoftObjectPath(), Loco.ToSoftObjectPath(), Bogie.ToSoftObjectPath(), DriveSound.ToSoftObjectPath(),
		Horn.ToSoftObjectPath()
	};
	for (const FShieldRailSupplyWagonDesign& Wagon : Wagons)
	{
		Assets.Append({Wagon.Full.ToSoftObjectPath(), Wagon.Empty.ToSoftObjectPath()});
	}
	return Assets;
}
