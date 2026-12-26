// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawStandIn.h"
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

AWarsawStandIn::AWarsawStandIn()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Block = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Block"));
	SetRootComponent(M_Block);
	M_Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Block->SetCanEverAffectNavigation(false);
}

void AWarsawStandIn::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	M_State = State;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW standin tag=%s state=%d instant=%d"),
	       Tags.IsEmpty() ? TEXT("none") : *Tags[0].ToString(), State, bInstant ? 1 : 0);
}

int32 AWarsawStandIn::GetWarsawState_Implementation() const
{
	return M_State;
}
