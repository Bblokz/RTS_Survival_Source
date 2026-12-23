// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AircraftJetExhaustComponent.generated.h"

class AAircraftMaster;
class UNiagaraComponent;
class UNiagaraSystem;

/**
 * @brief Gives a jet its burning exhausts: add it to the aircraft Blueprint, set the effect and the right nozzle. The
 * left nozzle mirrors it. The exhausts burn from take-off to landing and go out when the aircraft is shot down.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UAircraftJetExhaustComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAircraftJetExhaustComponent();

	const TArray<TObjectPtr<UNiagaraComponent>>& GetExhausts() const { return M_Exhausts; }
	bool GetAreExhaustsBurning() const { return bM_AreBurning; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	// The plume leaves along the effect's local Z.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jet Exhaust")
	TObjectPtr<UNiagaraSystem> ExhaustSystem = nullptr;

	// Centre of the right nozzle in the space of the aircraft's skeletal mesh, in its reference pose (cm).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jet Exhaust")
	FVector Nozzle = FVector::ZeroVector;

	// Bone the airframe is skinned to, so the exhausts bank and dive with it. None = the skeletal mesh itself.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jet Exhaust")
	FName AttachBoneName = NAME_None;

private:
	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> M_Aircraft;

	UPROPERTY()
	TArray<TObjectPtr<UNiagaraComponent>> M_Exhausts;

	bool bM_AreBurning = false;

	void CreateExhaust(class USkeletalMeshComponent& AircraftMesh, const FVector& NozzleLocation);
	bool GetShouldBurn() const;
};
