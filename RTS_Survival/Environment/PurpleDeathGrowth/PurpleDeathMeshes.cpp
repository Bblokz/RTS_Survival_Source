// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathMeshes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace PurpleDeathMeshes
{
	const TCHAR* const ContentFolder = TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/");
	const TCHAR* const BallPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	constexpr float BallRadius = 50.f;

	template <typename AssetType>
	AssetType* LoadQuiet(const TCHAR* SubFolder, const TCHAR* Name)
	{
		const FString Package = FString(ContentFolder) + SubFolder + Name;
		if (not FPackageName::DoesPackageExist(Package))
		{
			return nullptr;
		}
		return LoadObject<AssetType>(nullptr, *(Package + TEXT(".") + Name));
	}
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
