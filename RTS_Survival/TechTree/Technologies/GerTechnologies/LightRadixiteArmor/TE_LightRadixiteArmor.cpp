// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "TE_LightRadixiteArmor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetFittings.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/TechTree/Technologies/TechHelpers/RTSTechHelpers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace LightRadixiteArmorTechnologySettings
{
	constexpr float ArmorValueMultiplier = 1.15f;

	const TArray<EArmorPlate> ArmorPlatesToAdjust = {
		EArmorPlate::Plate_Front,
		EArmorPlate::Plate_SideLeft,
		EArmorPlate::Plate_SideRight,
		EArmorPlate::Turret_Front,
		EArmorPlate::Turret_Mantlet,
		EArmorPlate::Plate_FrontLowerGlacis,
		EArmorPlate::Plate_FrontUpperGlacis,
		EArmorPlate::Plate_SideLowerLeft,
		EArmorPlate::Plate_SideLowerRight
	};
}

UTE_LightRadixiteArmor::UTE_LightRadixiteArmor()
	: M_ArmorValueMultiplier(LightRadixiteArmorTechnologySettings::ArmorValueMultiplier)
{
	Technology = ETechnology::Tech_LightTank_RadixiteArmor;
}

TArray<ETankSubtype> UTE_LightRadixiteArmor::GetTanksToApplyTo_Internal() const
{
	TArray<ETankSubtype> CombinedSubtypes = TanksToApplyTo;
	for (const ETankSubtype TankSubtype : Panzer38TSubtypes)
	{
		CombinedSubtypes.AddUnique(TankSubtype);
	}
	for (const ETankSubtype TankSubtype : PanzerIISubtypes)
	{
		CombinedSubtypes.AddUnique(TankSubtype);
	}
	for (const ETankSubtype TankSubtype : Sdkfz140Subtypes)
	{
		CombinedSubtypes.AddUnique(TankSubtype);
	}
	return CombinedSubtypes;
}

void UTE_LightRadixiteArmor::ApplyOnTank_Internal(ATankMaster* Tank)
{
	if (not MountArmor(Tank))
	{
		return;
	}
	RTSTechHelpers::ApplyArmorValueMultiplierToMatchingPlates(
		Tank,
		LightRadixiteArmorTechnologySettings::ArmorPlatesToAdjust,
		M_ArmorValueMultiplier);

	if constexpr (DeveloperSettings::Debugging::GTechTree_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Applying light Radixite armor to " + Tank->GetName());
	}
}

UStaticMesh* UTE_LightRadixiteArmor::GetMeshToApply(const ETankSubtype TankSubtype) const
{
	if (Panzer38TSubtypes.Contains(TankSubtype))
	{
		return Panzer38TRadixiteMesh;
	}
	if (PanzerIISubtypes.Contains(TankSubtype))
	{
		return PanzerIIRadixiteMesh;
	}
	if (Sdkfz140Subtypes.Contains(TankSubtype))
	{
		return Sdkfz140RadixiteMesh;
	}
	return nullptr;
}

bool UTE_LightRadixiteArmor::MountArmor(ATankMaster* Tank) const
{
	if (not IsValid(Tank))
	{
		return false;
	}

	const URTSComponent* RTSComponent = Tank->GetRTSComponent();
	if (not IsValid(RTSComponent))
	{
		return false;
	}

	UStaticMesh* MeshToApply = GetMeshToApply(RTSComponent->GetSubtypeAsTankSubtype());
	if (not IsValid(MeshToApply))
	{
		RTSFunctionLibrary::ReportError("Failed to get radixite mesh to apply for " + Tank->GetName());
		return false;
	}

	UMeshComponent* TankMesh = Tank->GetTankMesh();
	if (not IsValid(TankMesh))
	{
		RTSFunctionLibrary::ReportError("Invalid or null TankMesh in " + Tank->GetName());
		return false;
	}

	UStaticMeshComponent* RadixiteArmorMeshComp = NewObject<UStaticMeshComponent>(Tank);
	if (not IsValid(RadixiteArmorMeshComp))
	{
		RTSFunctionLibrary::ReportError("Failed to create RadixiteArmorMeshComp for " + Tank->GetName());
		return false;
	}

	RadixiteArmorMeshComp->ComponentTags.Add(RTSNetFittings::ArmorTag);
	if (FRTSNetRole::GetIsConnectedClient(*Tank))
	{
		RadixiteArmorMeshComp->SetGenerateOverlapEvents(false);
		RadixiteArmorMeshComp->SetCanEverAffectNavigation(false);
	}
	RadixiteArmorMeshComp->SetStaticMesh(MeshToApply);
	RadixiteArmorMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RadixiteArmorMeshComp->AttachToComponent(TankMesh, FAttachmentTransformRules::KeepRelativeTransform);
	RadixiteArmorMeshComp->RegisterComponent();
	RadixiteArmorMeshComp->SetRelativeTransform(FTransform::Identity);
	return true;
}
