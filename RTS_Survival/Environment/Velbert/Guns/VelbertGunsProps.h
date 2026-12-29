// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

/** @brief What the bunker, the observation post and the gun places of Velbert share. */
struct FVelbertGunsProps
{
	/** @brief Constructor only: a small lamp without shadows, dark until SetLampLit. */
	static UPointLightComponent* CreateLamp(AActor& Owner, USceneComponent* Root, const FName& Name);

	static void SetLampLit(UPointLightComponent* Lamp, const bool bIsLit);

	/** @brief Shows a part of the look; a hidden part also stops no shot. */
	static void ShowPart(UStaticMeshComponent* Mesh, const bool bIsShown);
};
