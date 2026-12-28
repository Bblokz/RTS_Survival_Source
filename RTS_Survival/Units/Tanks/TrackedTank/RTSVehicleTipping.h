// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"

/** What keeps vehicles off each other's roofs and off their sides; RTS.VehicleTipping switches it for comparisons. */
namespace RTSVehicleTipping
{
	// A unit put down inside another vehicle moves to a free place.
	inline constexpr int32 SpawnApart = 1;
	// A vehicle on its side is turned back up instead of standing upright from one frame to the next.
	inline constexpr int32 RightSmoothly = 2;

	inline bool GetHasFix(const int32 Fix)
	{
		static TAutoConsoleVariable<int32> CVar(
			TEXT("RTS.VehicleTipping"), SpawnApart | RightSmoothly, TEXT("1 spawn apart, 2 turn upright smoothly; 0 = as before."));
		return (CVar.GetValueOnGameThread() & Fix) != 0;
	}
}
