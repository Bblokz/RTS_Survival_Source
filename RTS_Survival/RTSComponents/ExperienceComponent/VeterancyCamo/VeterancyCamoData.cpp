// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VeterancyCamoData.h"

const FVeterancyCamoSwap* UVeterancyCamoData::FindSwapForCamo(const FSoftObjectPath& CamoMaterialPath) const
{
	for (const FVeterancyCamoSwap& Swap : M_Swaps)
	{
		if (Swap.CamoMaterial.ToSoftObjectPath() == CamoMaterialPath)
		{
			return &Swap;
		}
	}
	return nullptr;
}
