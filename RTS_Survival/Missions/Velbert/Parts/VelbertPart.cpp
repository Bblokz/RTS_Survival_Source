// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"

UVelbertPart::UVelbertPart()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UVelbertPart::JoinDirector(AVelbertDirector& Director)
{
	M_Director = &Director;
}

void UVelbertPart::BeginPart()
{
	OnBegin();
}

AVelbertDirector* UVelbertPart::GetDirector() const
{
	return M_Director.Get();
}
