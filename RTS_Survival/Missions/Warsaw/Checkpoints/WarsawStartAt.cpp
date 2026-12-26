// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawStartAt.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"

AWarsawStartAt::AWarsawStartAt()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsEditorOnlyActor = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetCanBeDamaged(false);
}

TArray<FName> AWarsawStartAt::GetCheckpointNames() const
{
	static const TCHAR* const Path =
		TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/DA_Warschau_Checkpoints.DA_Warschau_Checkpoints");
	TArray<FName> Names = {NAME_None};
	if (const UWarsawCheckpoints* const Asset = LoadObject<UWarsawCheckpoints>(nullptr, Path))
	{
		for (const FWarsawCheckpoint& Row : Asset->Checkpoints)
		{
			Names.Add(Row.Name);
		}
	}
	return Names;
}
