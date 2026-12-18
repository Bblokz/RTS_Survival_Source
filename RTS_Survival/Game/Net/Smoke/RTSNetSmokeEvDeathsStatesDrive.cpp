// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEvDeathsStatesDrive.h"
#include "RTS_Survival/Units/Tanks/Net/Tests/RTSNetVehicleScenarios.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void RTSNetSmoke::TickEvDeathsStatesDrive(UWorld* World, const bool bIsHost, const double NowSeconds)
{
	static const bool bEnabled = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveEvDeathsStates"));
	if (not bEnabled || not IsValid(World))
	{
		return;
	}
#if WITH_DEV_AUTOMATION_TESTS
	if (bIsHost)
	{
		RTSNetVehicleScenarios::TickHost(*World, NowSeconds);
	}
#endif
}
#endif
