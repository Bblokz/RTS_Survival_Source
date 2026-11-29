// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/RadiusComp/RadiusComp.h"
#include "BuildRadiusComp.generated.h"


/**
 * @brief The build radius of a nomadic building; registered with UPlayerBuildRadiusManager by the nomadic vehicle.
 * It draws no mesh of its own: the manager draws all build radii together as one merged zone decal.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UBuildRadiusComp : public URadiusComp
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UBuildRadiusComp();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
};
