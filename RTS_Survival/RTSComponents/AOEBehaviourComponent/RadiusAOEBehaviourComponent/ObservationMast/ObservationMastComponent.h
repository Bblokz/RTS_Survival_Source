// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AOEBehaviourComponent/RadiusAOEBehaviourComponent/RadiusAOEBehaviourComponent.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"

#include "ObservationMastComponent.generated.h"

class UAnimSequence;
class UFowComp;
class USkeletalMeshComponent;

UENUM(BlueprintType)
enum class EObservationMastState : uint8
{
	Lowered,
	Raising,
	Observing,
	Lowering
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnObservationMastStateChanged, EObservationMastState, NewState);

/**
 * @brief Animations and rules of an observation mast that works only while its vehicle stands still.
 */
USTRUCT(BlueprintType)
struct FObservationMastSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast")
	TObjectPtr<UAnimSequence> LoweredAnimation = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast")
	TObjectPtr<UAnimSequence> RaiseAnimation = nullptr;

	// Loops while the mast is up.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast")
	TObjectPtr<UAnimSequence> ScanAnimation = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast")
	TObjectPtr<UAnimSequence> LowerAnimation = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast", meta=(ClampMin="1.0"))
	float ObservingVisionMultiplier = 1.6f;

	// The vehicle has to stand still this long first, so the mast does not pump up and down between two short moves.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast", meta=(ClampMin="0.0"))
	float SecondsStillBeforeRaising = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast", meta=(ClampMin="0.0"))
	float StandingStillSpeed = 15.f;

	// Travel time of a direction that has no animation; with one, the length of the animation counts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast", meta=(ClampMin="0.1"))
	float TravelSecondsWithoutAnimation = 1.f;
};

/**
 * @brief Put on a vehicle with a mast or lift. While the vehicle stands still the mast goes up, the vehicle sees
 * farther and the behaviours of the AOE settings reach the friendly units in range; driving off ends all of it.
 * @note InitObservationMast: call in blueprint BeginPlay with the skeletal mesh component of the mast, or with none.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), BlueprintType)
class UObservationMastComponent : public URadiusAOEBehaviourComponent
{
	GENERATED_BODY()

public:
	/** @param MastMesh May be empty when the vehicle's Blueprint moves its parts itself with OnMastStateChanged. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Observation Mast")
	void InitObservationMast(USkeletalMeshComponent* MastMesh);

	UFUNCTION(BlueprintPure, Category="Observation Mast")
	bool GetIsObserving() const { return M_MastState == EObservationMastState::Observing; }

	UFUNCTION(BlueprintPure, Category="Observation Mast")
	EObservationMastState GetMastState() const { return M_MastState; }

	// E.g. for a spotter who kneels while his basket is down; also fires on the clients of a networked match.
	UPROPERTY(BlueprintAssignable, Category="Observation Mast")
	FOnObservationMastStateChanged OnMastStateChanged;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Nobody is a valid target while the mast is not up: the next sweep of the parent then removes the behaviours again.
	virtual bool IsValidTarget(AActor* ValidActor) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Observation Mast", meta=(AllowPrivateAccess="true"))
	FObservationMastSettings ObservationMastSettings;

private:
	// Null for a vehicle without an animated mast mesh.
	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_MastMesh;

	UPROPERTY()
	TWeakObjectPtr<UFowComp> M_FowComponent;
	bool GetIsValidFowComponent() const;

	EObservationMastState M_MastState = EObservationMastState::Lowered;
	FVehicleStandStill M_StandStill;

	FTimerHandle M_CheckMovementTimerHandle;
	FTimerHandle M_MastTravelTimerHandle;

	void CheckMovement();
	void SetMastState(EObservationMastState NewState);
	void StartRaising();
	void OnMastRaised();
	void StartLowering();
	void OnMastLowered();
	/** The dead vehicle neither sees nor helps, even while its wreck still plays its part. */
	void StopOnDeath();
	void StopTimers();
	void PlayMastAnimation(UAnimSequence* Animation, const bool bLoop) const;
	void StartMastTravelTimer(const UAnimSequence* TravelAnimation, void (UObservationMastComponent::*OnArrived)());
	void SetVisionMultiplier(const float Multiplier) const;
};
