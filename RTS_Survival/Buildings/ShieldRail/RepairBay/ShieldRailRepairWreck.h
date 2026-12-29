// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailRepairWreck.generated.h"

class UStaticMeshComponent;

/** @brief What is left of a destroyed repair bay, for a while or until something is built there. It blocks nothing. */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AShieldRailRepairWreck : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailRepairWreck();

	/** @brief An explosion, fire and the wreck. @param Place Of the building. */
	static AShieldRailRepairWreck* BlowUp(UWorld& World, const FTransform& Place);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Wreck")
	TObjectPtr<UStaticMeshComponent> M_Mesh;

	FTimerHandle M_LookTimer;

	void Burn() const;
	void LookWhetherNeeded();
};
