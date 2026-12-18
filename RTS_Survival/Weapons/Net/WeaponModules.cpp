// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"

uint32 UArmorCalculation::GetModuleChangeCounter() const
{
	// Damage revision misses repairs. Per-slot revisions cover both.
	uint32 Changes = M_InstalledModuleCount;
	for (const FVehicleModule& Module : M_Modules)
	{
		Changes += Module.Revision;
	}
	return Changes;
}

int32 UArmorCalculation::NetCopy_ReadModules(const TArrayView<uint8> Out) const
{
	if (M_InstalledModuleCount == 0 || Out.Num() <= M_InstalledModuleCount)
	{
		return 0;
	}
	constexpr int32 HealthMask = 63;
	int32 Count = 0;
	for (const FVehicleModule& Module : M_Modules)
	{
		if (not Module.bInstalled)
		{
			continue;
		}
		if (++Count >= Out.Num())
		{
			return 0;
		}
		const float Fraction = Module.MaxHp > 0 ? Module.CurrentHp / Module.MaxHp : 0.f;
		Out[Count] = uint8(Module.State) | (FMath::Clamp(FMath::RoundToInt(Fraction * HealthMask), 0, HealthMask) << 2);
	}
	Out[0] = uint8(Count);
	return Count + 1;
}
