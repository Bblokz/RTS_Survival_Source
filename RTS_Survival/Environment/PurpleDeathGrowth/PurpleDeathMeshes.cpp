// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathMeshes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "PurpleDeathGrowthSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathMeshes, Log, All);

namespace PurpleDeathMeshes
{
	void WarnOnce(const FString& Path)
	{
		static TSet<FString> Told;
		if (not Told.Contains(Path))
		{
			Told.Add(Path);
			UE_LOG(LogPurpleDeathMeshes, Warning, TEXT("PD_MISSING %s"), *Path);
		}
	}

	const TCHAR* const ContentFolder = TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/");
	const TCHAR* const BallPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	constexpr float BallRadius = 50.f;

	template <typename AssetType>
	AssetType* LoadQuiet(const TCHAR* SubFolder, const TCHAR* Name)
	{
		// The name may have a folder in front of it, the object in the package has not.
		const FString Package = FString(ContentFolder) + SubFolder + Name;
		const FString Path = Package + TEXT(".") + FPackageName::GetShortName(Package);
		if (AssetType* const Loaded = FindObject<AssetType>(nullptr, *Path))
		{
			return Loaded;
		}
		AssetType* const Found = FPackageName::DoesPackageExist(Package) ? LoadObject<AssetType>(nullptr, *Path) : nullptr;
		if (Found == nullptr)
		{
			WarnOnce(Path);
		}
		return Found;
	}

	const TCHAR* const DangerLooks[] = {
		TEXT("Meshes/SM_PD_GroundTile"), TEXT("Meshes/SM_PD_VeinFan_A"), TEXT("Meshes/SM_PD_VeinFan_B"),
		TEXT("Meshes/SM_PD_Pustules_A"), TEXT("Meshes/SM_PD_Pustules_B"), TEXT("Meshes/SM_PD_Tendril"),
		TEXT("Meshes/SM_PD_Skirt_A"), TEXT("Meshes/SM_PD_Skirt_B"),
		TEXT("Materials/M_PD_GroundWet"), TEXT("Materials/M_PD_DetailWet"),
		TEXT("Meshes/SM_PD_HeartBody"), TEXT("Meshes/SM_PD_HeartHusk"), TEXT("Meshes/SM_PD_HeartCore"),
		TEXT("Meshes/SM_PD_HeartShell"), TEXT("Meshes/SM_PD_ArterySegment"), TEXT("Meshes/SM_PD_ArterySegment_B"),
		TEXT("Meshes/SM_PD_ArteryWeakSpot"), TEXT("Meshes/SM_PD_ArteryStump"),
		TEXT("Meshes/SM_PD_NestBud"), TEXT("Meshes/SM_PD_NestBody"), TEXT("Meshes/SM_PD_NestFlap"), TEXT("Meshes/SM_PD_NestHusk"),
		TEXT("Meshes/SM_PD_Lancet_A"), TEXT("Meshes/SM_PD_Lancet_B"), TEXT("Meshes/SM_PD_Lancet_C"), TEXT("Meshes/SM_PD_Tusk"),
		TEXT("Meshes/SM_PD_Scythe"), TEXT("Meshes/SM_PD_ScytheStump"), TEXT("Meshes/SM_PD_Quill"), TEXT("Meshes/SM_PD_QuillStump"),
		TEXT("Meshes/SM_PD_Needle"), TEXT("Meshes/SM_PD_NeedleStuck"), TEXT("Meshes/SM_PD_Bulge_S"), TEXT("Meshes/SM_PD_Bulge_L"),
		TEXT("Meshes/SM_PD_RootCord"), TEXT("Meshes/SM_PD_RootCord_B"), TEXT("Meshes/SM_PD_RootKnot"), TEXT("Meshes/SM_PD_Boil"),
		TEXT("Materials/M_PD_RubbleCoat"),
		TEXT("Materials/Organisms/MI_PD_NestBudWet"), TEXT("Materials/Organisms/MI_PD_NestBodyWet"),
		TEXT("Materials/Organisms/MI_PD_NestFlapWet"), TEXT("Materials/Organisms/MI_PD_NestHuskWet"),
		TEXT("Materials/Organisms/MI_PD_BoilWet"), TEXT("Materials/Organisms/MI_PD_HeartBodyWet"),
		TEXT("Materials/Organisms/MI_PD_HeartCoreWet"), TEXT("Materials/Organisms/MI_PD_HeartShellWet"),
		TEXT("Materials/Organisms/MI_PD_HeartHuskWet"), TEXT("Materials/Organisms/MI_PD_ArterySegmentWet"),
		TEXT("Materials/Organisms/MI_PD_ArterySegment_BWet"), TEXT("Materials/Organisms/MI_PD_ArteryWeakSpotWet"),
		TEXT("Materials/Organisms/MI_PD_ArteryStumpWet"),
	};
}

TSharedPtr<FStreamableHandle> FPurpleDeathMeshes::LoadDangerLooks(FStreamableDelegate WhenLoaded)
{
	TArray<FSoftObjectPath> Paths;
	const bool bWearsWetBodies = UPurpleDeathGrowthSettings::Get().bWearsWetBodies;
	for (const TCHAR* const Name : PurpleDeathMeshes::DangerLooks)
	{
		const FString Package = FString(PurpleDeathMeshes::ContentFolder) + Name;
		const FString Path = Package + TEXT(".") + FPackageName::GetShortName(Package);
		if (FString(Name).StartsWith(TEXT("Materials/Organisms/")) && not bWearsWetBodies)
		{
			continue;
		}
		if (not FPackageName::DoesPackageExist(Package))
		{
			PurpleDeathMeshes::WarnOnce(Path);
			continue;
		}
		Paths.Add(FSoftObjectPath(Path));
	}
	return Paths.IsEmpty() ? nullptr : UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths), MoveTemp(WhenLoaded));
}

UStaticMesh* FPurpleDeathMeshes::Find(const TCHAR* Name)
{
	return PurpleDeathMeshes::LoadQuiet<UStaticMesh>(TEXT("Meshes/"), Name);
}

UMaterialInterface* FPurpleDeathMeshes::FindMaterial(const TCHAR* Name)
{
	return PurpleDeathMeshes::LoadQuiet<UMaterialInterface>(TEXT("Materials/"), Name);
}

bool FPurpleDeathMeshes::Apply(UStaticMeshComponent& Component, const TCHAR* Name, const FVector& HalfSize)
{
	if (UStaticMesh* const Mesh = Find(Name))
	{
		(void)Component.SetStaticMesh(Mesh);
		Component.SetRelativeScale3D(FVector::OneVector);
		return true;
	}
	(void)Component.SetStaticMesh(LoadObject<UStaticMesh>(nullptr, PurpleDeathMeshes::BallPath));
	Component.SetRelativeScale3D(HalfSize / PurpleDeathMeshes::BallRadius);
	if (UMaterialInterface* const Material = FindMaterial(TEXT("M_PD_Placeholder")))
	{
		Component.SetMaterial(0, Material);
	}
	return false;
}
