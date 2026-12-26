// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailMagazineWreck.generated.h"

class AShieldRailBase;
class UStaticMeshComponent;

/** @brief What is left of a sunken magazine: a burst bunker, until something is built there or its plate is gone. */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AShieldRailMagazineWreck : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailMagazineWreck();

	/**
	 * @brief The shells go off: three columns of fire straight up out of the shafts, damage close round them, and the wreck.
	 * @param Place Of the building.
	 */
	static AShieldRailMagazineWreck* BlowUp(AShieldRailBase& Base, int32 RegionId, const FTransform& Place);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Wreck")
	TObjectPtr<UStaticMeshComponent> M_Mesh;

	TWeakObjectPtr<AShieldRailBase> M_Base;
	FTimerHandle M_LookTimer;
	int32 M_RegionId = INDEX_NONE;

	void LookWhetherNeeded();
	/** One shaft after the other. */
	void BurstShaft(int32 Shaft) const;
};
