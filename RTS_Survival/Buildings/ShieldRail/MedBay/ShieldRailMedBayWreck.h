// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailMedBayWreck.generated.h"

class UStaticMeshComponent;

/** @brief Burnt ribs of a med bay. Nobody is held up by them, and they are gone after a while or when a new bay goes up there. */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AShieldRailMedBayWreck : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailMedBayWreck();

	/** @param Place Of the building. */
	static AShieldRailMedBayWreck* Leave(UWorld& World, const FTransform& Place);

private:
	UPROPERTY(VisibleAnywhere, Category = "Wreck")
	TObjectPtr<UStaticMeshComponent> M_Mesh;

	FTimerHandle M_LookTimer;

	void Burn() const;
	void LookWhetherBuiltOver();
};
