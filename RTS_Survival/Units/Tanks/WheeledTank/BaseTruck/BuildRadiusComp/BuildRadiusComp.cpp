// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "BuildRadiusComp.h"


UBuildRadiusComp::UBuildRadiusComp()
{
	PrimaryComponentTick.bCanEverTick = false;
	// UPlayerBuildRadiusManager draws every build radius in one zone decal (ABuildRadiusZoneDecal).
	SetDrawsRadiusMesh(false);
}


void UBuildRadiusComp::BeginPlay()
{
	Super::BeginPlay();
}
