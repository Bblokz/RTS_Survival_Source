// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertStartAt.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"

AVelbertStartAt::AVelbertStartAt()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsEditorOnlyActor = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetCanBeDamaged(false);
}

TArray<FName> AVelbertStartAt::GetCheckpointNames() const
{
	static const TCHAR* const Path =
		TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/DA_Velbert_Checkpoints.DA_Velbert_Checkpoints");
	TArray<FName> Names = {NAME_None};
	if (const UVelbertCheckpoints* const Asset = LoadObject<UVelbertCheckpoints>(nullptr, Path))
	{
		for (const FVelbertCheckpoint& Row : Asset->Checkpoints)
		{
			Names.Add(Row.Name);
		}
	}
	return Names;
}
