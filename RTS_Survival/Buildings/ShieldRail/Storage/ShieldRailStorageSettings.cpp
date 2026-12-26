// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailStorageSettings.h"

#include "Engine/StaticMesh.h"

namespace ShieldRailStorageSettingsPrivate
{
	const TCHAR* const OwnFolder = TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Storage/");
	const TCHAR* const CraneFolder =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/UnloadCrane/");

	TSoftObjectPtr<UStaticMesh> GetMesh(const TCHAR* Folder, const TCHAR* Name)
	{
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), Folder, Name, Name)));
	}
}

UShieldRailStorageSettings::UShieldRailStorageSettings()
{
	using namespace ShieldRailStorageSettingsPrivate;
	Bins = GetMesh(OwnFolder, TEXT("SM_RailStore_Bins"));
	Gantry = GetMesh(OwnFolder, TEXT("SM_RailStore_Gantry"));
	RadixitePile = GetMesh(OwnFolder, TEXT("SM_RailStore_Radixite"));
	MetalPile = GetMesh(OwnFolder, TEXT("SM_RailStore_Metal"));
	PartsPile = GetMesh(OwnFolder, TEXT("SM_RailStore_Parts"));
	PartsCrate = GetMesh(OwnFolder, TEXT("SM_RailStore_Crate"));
	TrolleyBody = GetMesh(CraneFolder, TEXT("SM_HQUnload_TrolleyBody"));
	Rope = GetMesh(CraneFolder, TEXT("SM_HQUnload_Rope"));
	GrabHead = GetMesh(CraneFolder, TEXT("SM_HQUnload_GrabHead"));
	Jaw = GetMesh(CraneFolder, TEXT("SM_HQUnload_Jaw"));
	Crystal = GetMesh(CraneFolder, TEXT("SM_HQUnload_Crystal"));
	Ingot = GetMesh(CraneFolder, TEXT("SM_HQUnload_Ingot"));
}

TArray<FSoftObjectPath> UShieldRailStorageSettings::GetAssets() const
{
	return {
		Bins.ToSoftObjectPath(), Gantry.ToSoftObjectPath(), RadixitePile.ToSoftObjectPath(), MetalPile.ToSoftObjectPath(),
		PartsPile.ToSoftObjectPath(), PartsCrate.ToSoftObjectPath(), TrolleyBody.ToSoftObjectPath(), Rope.ToSoftObjectPath(),
		GrabHead.ToSoftObjectPath(), Jaw.ToSoftObjectPath(), Crystal.ToSoftObjectPath(), Ingot.ToSoftObjectPath()
	};
}

int32 UShieldRailStorageSettings::GetExtraStorage(const ERTSResourceType Resource) const
{
	switch (Resource)
	{
	case ERTSResourceType::Resource_Radixite:
		return ExtraRadixite;
	case ERTSResourceType::Resource_Metal:
		return ExtraMetal;
	case ERTSResourceType::Resource_VehicleParts:
		return ExtraVehicleParts;
	default:
		return 0;
	}
}
