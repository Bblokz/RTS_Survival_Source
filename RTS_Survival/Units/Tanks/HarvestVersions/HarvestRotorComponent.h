// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HarvestRotorComponent.generated.h"

/**
 * @brief Turns one named mesh of its owner: without pause (the Thresher's drum) or one step per shot fired by the
 * owning turret (the Karusel's revolver). Purely visual.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UHarvestRotorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHarvestRotorComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/** @return True once the turret's rear plates were thinned by M_TurretRearArmorMlt. */
	bool GetHasThinnedRear() const { return bM_RearThinned; }

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Rotor")
	FName M_MeshName = NAME_None;

	// Turn in the mesh's own space, per second or per shot.
	UPROPERTY(EditDefaultsOnly, Category = "Rotor")
	FRotator M_Turn = FRotator::ZeroRotator;

	UPROPERTY(EditDefaultsOnly, Category = "Rotor")
	bool bM_OneStepPerShot = false;

	UPROPERTY()
	TWeakObjectPtr<USceneComponent> M_Mesh;

	// A drum hung behind the turret leaves its rear thinner; 1 keeps the armour as set up.
	UPROPERTY(EditDefaultsOnly, Category = "Rotor")
	float M_TurretRearArmorMlt = 1.f;
	bool bM_RearThinned = false;

	void ThinTurretRear();

	int32 M_LastRounds = INDEX_NONE;
	// Share of the current step still to turn.
	float M_StepLeft = 0.f;

	int32 GetRoundsLeft() const;
};
