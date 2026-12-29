// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsData.h"

#include "Engine/SkeletalMesh.h"

FPDLegsTuning UPDLegsData::GetTuning(const USkeletalMesh* Mesh)
{
	const TArray<UAssetUserData*>* const UserData = IsValid(Mesh) ? Mesh->GetAssetUserDataArray() : nullptr;
	if (UserData == nullptr)
	{
		return FPDLegsTuning();
	}
	for (const UAssetUserData* const Data : *UserData)
	{
		if (const UPDLegsData* const LegsData = Cast<UPDLegsData>(Data))
		{
			return LegsData->Tuning;
		}
	}
	return FPDLegsTuning();
}
