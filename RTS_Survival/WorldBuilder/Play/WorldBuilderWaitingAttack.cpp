// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderWaitingAttack.h"

TArray<int32> FWorldBuilderWaitingAttack::Look(const TArray<bool>& IsReady, const double Seconds)
{
	TArray<int32> Ordered;
	if (IsReady.IsEmpty())
	{
		bM_IsOver = Seconds >= M_Units.GiveUpSeconds;
		return Ordered;
	}
	if (not M_EndSeconds.IsSet())
	{
		M_EndSeconds = Seconds + LastUnitSeconds;
	}
	bM_IsOver = Seconds >= M_EndSeconds.GetValue();
	M_ReadyLooks.SetNumZeroed(FMath::Max(IsReady.Num(), M_ReadyLooks.Num()));
	for (int32 Index = 0; Index < IsReady.Num(); ++Index)
	{
		int32& Looks = M_ReadyLooks[Index];
		if (Looks >= LooksUntilOrder)
		{
			continue;
		}
		// At the end those that never got ready still get the order: it is the last chance.
		Looks = bM_IsOver ? LooksUntilOrder : Looks + (IsReady[Index] ? 1 : 0);
		if (Looks >= LooksUntilOrder)
		{
			Ordered.Add(Index);
		}
	}
	return Ordered;
}
