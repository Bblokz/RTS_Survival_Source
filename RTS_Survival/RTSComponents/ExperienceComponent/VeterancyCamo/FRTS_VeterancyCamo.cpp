// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FRTS_VeterancyCamo.h"

#include "VeterancyCamoData.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Engine/StreamableManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VeterancyCamoConstants
{
	// Turrets are child actors and some carry child actors of their own (embedded MGs); deeper nesting is a loop.
	constexpr int32 MaxChildActorDepth = 4;
}

void FRTS_VeterancyCamo::ApplyForLevel(AActor* Vehicle, const int32 NewLevelIndex)
{
	if (not IsValid(Vehicle))
	{
		return;
	}
	const UVeterancyCamoData* const CamoData = GetCamoData();
	if (not IsValid(CamoData) || NewLevelIndex < CamoData->GetVeterancyLevelIndex())
	{
		return;
	}
	TArray<FPendingSlotSwap> Swaps;
	CollectSwapsOnActor(Vehicle, *CamoData, Swaps, 0);
	if (Swaps.IsEmpty())
	{
		return;
	}
	TArray<FSoftObjectPath> MaterialsToLoad;
	for (const FPendingSlotSwap& Swap : Swaps)
	{
		MaterialsToLoad.AddUnique(Swap.VeterancyMaterialPath);
	}
	// The swaps hold weak component pointers only, so a vehicle that dies before the load finishes is skipped.
	UAssetManager::GetStreamableManager().RequestAsyncLoad(
		MaterialsToLoad,
		FStreamableDelegate::CreateLambda([Swaps]()
		{
			ApplyLoadedSwaps(Swaps);
		}));
}

void FRTS_VeterancyCamo::ReapplyForCurrentLevel(AActor* Vehicle)
{
	if (not IsValid(Vehicle))
	{
		return;
	}
	const URTSExperienceComp* const ExperienceComponent = Vehicle->FindComponentByClass<URTSExperienceComp>();
	if (not IsValid(ExperienceComponent))
	{
		return;
	}
	ApplyForLevel(Vehicle, ExperienceComponent->GetCurrentLevel());
}

const UVeterancyCamoData* FRTS_VeterancyCamo::GetCamoData()
{
	const UVeterancyFXSettings* const Settings = UVeterancyFXSettings::Get();
	if (not IsValid(Settings) || Settings->M_VeterancyCamoData.IsNull())
	{
		return nullptr;
	}
	// A small asset of soft references; the camo textures themselves load per vehicle when it is promoted.
	const UVeterancyCamoData* const CamoData = Settings->M_VeterancyCamoData.LoadSynchronous();
	if (not IsValid(CamoData))
	{
		RTSFunctionLibrary::ReportError(TEXT("FRTS_VeterancyCamo: M_VeterancyCamoData in the Veterancy FX settings "
			"does not load: ") + Settings->M_VeterancyCamoData.ToString());
	}
	return CamoData;
}

void FRTS_VeterancyCamo::CollectSwapsOnActor(const AActor* Actor, const UVeterancyCamoData& CamoData,
                                             TArray<FPendingSlotSwap>& OutSwaps, const int32 Depth)
{
	if (not IsValid(Actor) || Depth > VeterancyCamoConstants::MaxChildActorDepth)
	{
		return;
	}
	TInlineComponentArray<UActorComponent*> Components(Actor);
	for (UActorComponent* const EachComponent : Components)
	{
		if (UMeshComponent* const MeshComponent = Cast<UMeshComponent>(EachComponent))
		{
			CollectSwapsOnComponent(MeshComponent, CamoData, OutSwaps);
			continue;
		}
		const UChildActorComponent* const ChildActorComponent = Cast<UChildActorComponent>(EachComponent);
		if (IsValid(ChildActorComponent))
		{
			CollectSwapsOnActor(ChildActorComponent->GetChildActor(), CamoData, OutSwaps, Depth + 1);
		}
	}
}

void FRTS_VeterancyCamo::CollectSwapsOnComponent(UMeshComponent* MeshComponent, const UVeterancyCamoData& CamoData,
                                                 TArray<FPendingSlotSwap>& OutSwaps)
{
	const int32 SlotCount = MeshComponent->GetNumMaterials();
	for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
	{
		const UMaterialInterface* Material = MeshComponent->GetMaterial(SlotIndex);
		// Dynamic instances made at runtime (damage, effects) keep their parameters; their parent says which camo.
		if (const UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(Material))
		{
			Material = Dynamic->Parent;
		}
		if (not IsValid(Material))
		{
			continue;
		}
		const FVeterancyCamoSwap* const Swap = CamoData.FindSwapForCamo(FSoftObjectPath(Material));
		if (Swap == nullptr)
		{
			continue;
		}
		const FSoftObjectPath VeterancyMaterialPath = GetVeterancyMaterialForComponent(*Swap, MeshComponent);
		if (VeterancyMaterialPath.IsNull())
		{
			continue;
		}
		OutSwaps.Add({MeshComponent, SlotIndex, VeterancyMaterialPath});
	}
}

FSoftObjectPath FRTS_VeterancyCamo::GetVeterancyMaterialForComponent(const FVeterancyCamoSwap& Swap,
                                                                     const UMeshComponent* MeshComponent)
{
	const UObject* MeshAsset = nullptr;
	if (const UStaticMeshComponent* const StaticMeshComponent = Cast<UStaticMeshComponent>(MeshComponent))
	{
		MeshAsset = StaticMeshComponent->GetStaticMesh();
	}
	else if (const USkinnedMeshComponent* const SkinnedMeshComponent = Cast<USkinnedMeshComponent>(MeshComponent))
	{
		MeshAsset = SkinnedMeshComponent->GetSkinnedAsset();
	}
	if (IsValid(MeshAsset))
	{
		const TSoftObjectPtr<UMaterialInterface>* const MarkedMaterial =
			Swap.MarkedMaterialPerMesh.Find(TSoftObjectPtr<UObject>(FSoftObjectPath(MeshAsset)));
		if (MarkedMaterial != nullptr && not MarkedMaterial->IsNull())
		{
			return MarkedMaterial->ToSoftObjectPath();
		}
	}
	return Swap.PlainVeterancyMaterial.ToSoftObjectPath();
}

void FRTS_VeterancyCamo::ApplyLoadedSwaps(const TArray<FPendingSlotSwap>& Swaps)
{
	for (const FPendingSlotSwap& Swap : Swaps)
	{
		ApplySwapToSlot(Swap);
	}
}

void FRTS_VeterancyCamo::ApplySwapToSlot(const FPendingSlotSwap& Swap)
{
	UMeshComponent* const MeshComponent = Swap.Component.Get();
	if (not IsValid(MeshComponent))
	{
		return;
	}
	UMaterialInterface* const VeterancyMaterial = Cast<UMaterialInterface>(Swap.VeterancyMaterialPath.ResolveObject());
	if (not IsValid(VeterancyMaterial))
	{
		RTSFunctionLibrary::ReportError(TEXT("FRTS_VeterancyCamo: veterancy material did not load: ")
			+ Swap.VeterancyMaterialPath.ToString());
		return;
	}
	UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(MeshComponent->GetMaterial(Swap.SlotIndex));
	if (not IsValid(Dynamic))
	{
		MeshComponent->SetMaterial(Swap.SlotIndex, VeterancyMaterial);
		return;
	}
	// Keep the dynamic instance (other systems hold it) and give it the veterancy camo's parameters on top.
	const UMaterialInstance* const VeterancyInstance = Cast<UMaterialInstance>(VeterancyMaterial);
	if (not IsValid(VeterancyInstance))
	{
		MeshComponent->SetMaterial(Swap.SlotIndex, VeterancyMaterial);
		return;
	}
	for (const FTextureParameterValue& Value : VeterancyInstance->TextureParameterValues)
	{
		Dynamic->SetTextureParameterValueByInfo(Value.ParameterInfo, Value.ParameterValue);
	}
	for (const FVectorParameterValue& Value : VeterancyInstance->VectorParameterValues)
	{
		Dynamic->SetVectorParameterValueByInfo(Value.ParameterInfo, Value.ParameterValue);
	}
	for (const FScalarParameterValue& Value : VeterancyInstance->ScalarParameterValues)
	{
		Dynamic->SetScalarParameterValueByInfo(Value.ParameterInfo, Value.ParameterValue);
	}
}
