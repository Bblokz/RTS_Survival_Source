// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Use the Blueprint's supplied weights so changing pool variants needs no C++ data changes. */
struct FRadixitePoolRolls
{
	static int32 PickMesh(const TArray<float>& Weights, const FRandomStream& Stream)
	{
		float Total = 0.f;
		for (const float Weight : Weights)
		{
			Total += FMath::Max(Weight, 0.f);
		}
		if (Total <= 0.f)
		{
			return INDEX_NONE;
		}
		const float Target = Stream.FRandRange(0.f, Total);
		float Cumulative = 0.f;
		for (int32 Index = 0; Index < Weights.Num(); ++Index)
		{
			Cumulative += FMath::Max(Weights[Index], 0.f);
			if (Target <= Cumulative)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}
};
