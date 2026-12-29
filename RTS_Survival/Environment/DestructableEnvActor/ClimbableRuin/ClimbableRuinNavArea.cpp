// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ClimbableRuinNavArea.h"

#include "NavAreas/NavArea_Default.h"
#include "NavAreas/NavArea_Null.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallGate/WallGateNavigation.h"

UNavAreaMeta_ClimbableRuinInterior::UNavAreaMeta_ClimbableRuinInterior(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The order of SupportedAgents in DefaultEngine.ini: Character, LightTank, MediumTank, HeavyTank.
	Agent0Area = UNavArea_Default::StaticClass();
	Agent1Area = UNavArea_Null::StaticClass();
	Agent2Area = UNavArea_Null::StaticClass();
	Agent3Area = UNavArea_BreachableWallHeavyOnly::StaticClass();
}
