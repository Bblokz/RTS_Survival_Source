// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief The road of a grain truck. Both ends are first put on the navmesh of the vehicles; beside it no search begins. */
namespace WarsawTruckWay
{
	/** @return Whether the goal can be reached; OutWay starts at From. */
	RTS_SURVIVAL_API bool Find(const UWorld* World, const FVector& From, const FVector& Goal, TArray<FVector>& OutWay);
}
