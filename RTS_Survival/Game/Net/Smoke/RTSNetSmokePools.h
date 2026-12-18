// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

class AActor;
class UWorld;

namespace RTSNetSmoke
{
	void TickPools(UWorld* World, bool bHost, double NowSeconds);
	const AActor* GetClientDrivePool(const UWorld& World);
}
