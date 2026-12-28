// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrackRunningGearData.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "SprungWheelAnimInstance.h"
#include "TrackLinkAnimInstance.h"
#include "TrackSuspensionComponent.h"

const UTrackRunningGearData* UTrackRunningGearData::FindOn(const USkeletalMesh* Mesh)
{
	const TArray<UAssetUserData*>* const UserData = IsValid(Mesh) ? Mesh->GetAssetUserDataArray() : nullptr;
	if (UserData == nullptr)
	{
		return nullptr;
	}
	for (const UAssetUserData* const Data : *UserData)
	{
		if (const UTrackRunningGearData* const RunningGear = Cast<UTrackRunningGearData>(Data))
		{
			return RunningGear;
		}
	}
	return nullptr;
}

void UTrackRunningGearData::SetupVehicle(AActor& Vehicle)
{
	TInlineComponentArray<USkeletalMeshComponent*> MeshComponents(&Vehicle);
	for (USkeletalMeshComponent* const MeshComponent : MeshComponents)
	{
		const UTrackRunningGearData* const RunningGear = IsValid(MeshComponent)
			? FindOn(MeshComponent->GetSkeletalMeshAsset())
			: nullptr;
		if (not RunningGear)
		{
			continue;
		}
		UClass* const AnimClass = RunningGear->Layout.GetIsWheeled()
			? USprungWheelAnimInstance::StaticClass()
			: UTrackLinkAnimInstance::StaticClass();
		const UAnimInstance* const AnimInstance = MeshComponent->GetAnimInstance();
		if (not AnimInstance || not AnimInstance->IsA(AnimClass))
		{
			MeshComponent->SetAnimInstanceClass(AnimClass);
		}
		if (not Vehicle.FindComponentByClass<UTrackSuspensionComponent>())
		{
			NewObject<UTrackSuspensionComponent>(&Vehicle, TEXT("TrackSuspension"))->RegisterComponent();
		}
		return;
	}
}
