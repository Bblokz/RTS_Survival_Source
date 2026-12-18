// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEvInfantryDrive.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void RTSNetSmoke::TickEvInfantryDrive(UWorld* World, const bool bIsHost, const double NowSeconds)
{
	static const bool bEnabled = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveEvInfantry"));
	if (not bEnabled || not IsValid(World))
	{
		return;
	}
	// Package drive entry point.
}
#endif
