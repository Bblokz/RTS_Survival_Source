#pragma once

#include "CoreMinimal.h"
#include "Engine/DamageEvents.h"
#include "RTS_Survival/Physics/RTSSurfaceSubtypes.h"
#include "BombSettings.generated.h"

USTRUCT(BlueprintType)
struct FBombFXSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	USoundAttenuation* M_LaunchAttenuation = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	USoundConcurrency* M_LaunchConcurrency = nullptr;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	USoundCue* LaunchSound = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	USoundAttenuation* M_ImpactAttenuation = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	USoundConcurrency* M_ImpactConcurrency = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FVector M_ImpactScale = FVector::OneVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FVector M_BombScale = FVector::OneVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData> M_ImpactVfx;

	// These hang under the wings and fly straight at the target during the attack dive, instead of being dropped at the
	// pull-out: BombStartingSpeed is their flight speed.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rockets")
	bool bM_IsRocket = false;

	// Flame and smoke on the tail; the smoke stays behind when the rocket is gone.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rockets")
	TArray<TObjectPtr<class UNiagaraSystem>> M_RocketTrails;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rockets")
	FVector M_RocketTrailScale = FVector::OneVector;

	/** Turns the trails to blow out of the tail: the flames of the rocket effects point down when they are not turned. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (EditCondition = "bM_IsRocket"))
	FRotator M_RocketTrailRotation = FRotator(-90.f, 0.f, 0.f);
	
	UPROPERTY()
	FPointDamageEvent M_DamageEvent;

	UPROPERTY()
	TSubclassOf<UDamageType> M_DamageType;
};
