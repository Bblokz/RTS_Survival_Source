// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailWorksWreck.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/** @brief Ruins of a Gun Works or a Guards House. In nobody's way, and gone after a while or when something is built there. */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AShieldRailWorksWreck : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailWorksWreck();

	/** @param Place Of the building. */
	static AShieldRailWorksWreck* Leave(UWorld& World, const FTransform& Place, UStaticMesh* Mesh);

private:
	UPROPERTY(VisibleAnywhere, Category = "Wreck")
	TObjectPtr<UStaticMeshComponent> M_Mesh;

	FTimerHandle M_LookTimer;

	void Burn() const;
	void LookWhetherBuiltOver();
};
