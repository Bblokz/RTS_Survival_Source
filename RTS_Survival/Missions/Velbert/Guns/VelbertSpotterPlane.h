// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "VelbertSpotterPlane.generated.h"

class UAudioComponent;
class USCS_Node;
class USkeletalMeshComponent;

/**
 * @brief The picture of an aircraft: a copy of the meshes, the turning propeller and the engine sound of its Blueprint.
 * No unit: nothing can select, hit or order it. Its owner moves it.
 */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AVelbertSpotterPlane : public AActor
{
	GENERATED_BODY()

public:
	AVelbertSpotterPlane();

	/** @param Cms Speed for the propeller and the engine sound. */
	void CopyLook(UClass& AircraftClass, float Cms);
	/** @brief Shows or hides the plane, with its sound. */
	void SetIsFlying(bool bIsFlying);

private:
	/** @return The copy of one component; an empty one for everything that is no visible mesh. */
	USceneComponent* CopyPart(const USceneComponent& Template);
	void TurnPropeller(USkeletalMeshComponent& Mesh, float Cms);
	void CopySound(const USkeletalMeshComponent& Mesh, float Cms);

	UPROPERTY()
	TObjectPtr<UAudioComponent> M_Engine = nullptr;
	bool bM_IsFlying = false;
};
