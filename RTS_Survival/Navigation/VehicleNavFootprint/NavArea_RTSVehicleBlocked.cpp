// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "NavArea_RTSVehicleBlocked.h"

#include "NavAreas/NavArea_Null.h"
#include "NavAreas/NavArea_Obstacle.h"

namespace RTSVehicleBlockedAreaPrivate
{
	// The infantry navmesh (Character) has radius 35; the lightest vehicle navmesh (LightTank) 120.
	constexpr float MaxInfantryAgentRadius = 80.f;
}

UNavArea_RTSVehicleBlocked::UNavArea_RTSVehicleBlocked(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DrawColor = FColor(160, 20, 20);
}

TSubclassOf<UNavAreaBase> UNavArea_RTSVehicleBlocked::PickAreaClassForAgent(
	const AActor& Actor,
	const FNavAgentProperties& NavAgent) const
{
	if (GetIsVehicleNavAgent(NavAgent))
	{
		return UNavArea_Null::StaticClass();
	}
	return UNavArea_Obstacle::StaticClass();
}

bool UNavArea_RTSVehicleBlocked::GetIsVehicleNavAgent(const FNavAgentProperties& NavAgent)
{
	return NavAgent.AgentRadius > RTSVehicleBlockedAreaPrivate::MaxInfantryAgentRadius;
}
