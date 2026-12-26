// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"

UWarsawPart::UWarsawPart()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWarsawPart::JoinDirector(AWarsawDirector& Director)
{
	M_Director = &Director;
}

void UWarsawPart::BeginPart()
{
	OnBegin();
}

AWarsawDirector* UWarsawPart::GetDirector() const
{
	return M_Director.Get();
}
