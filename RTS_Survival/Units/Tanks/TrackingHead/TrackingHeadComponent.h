// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TrackingHeadComponent.generated.h"

class UAttachedRockets;
class USceneComponent;

/**
 * @brief Turns the sight and dish on a guided missile carrier towards the salvo's target while the missiles fly, and
 * back to the front afterwards. Looks only: UAttachedRockets does the homing, and reports the launches on the clients'
 * copies too. Add it to the vehicle Blueprint and tag the head mesh.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UTrackingHeadComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTrackingHeadComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/** @return Yaw of the head relative to the vehicle; tests read it. */
	float GetHeadYaw() const { return M_HeadYaw; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Component tag of the head mesh. Yaw 0 looks over the bonnet.
	UPROPERTY(EditDefaultsOnly, Category = "Tracking Head")
	FName M_HeadTag = TEXT("TrackingHead");

	UPROPERTY(EditDefaultsOnly, Category = "Tracking Head", meta = (ClampMin = "1.0", Units = "Degrees"))
	float M_DegreesPerSecond = 110.f;

	// Keeps looking at the target this long after the last missile left: about the flight time at full range.
	UPROPERTY(EditDefaultsOnly, Category = "Tracking Head", meta = (ClampMin = "0.0", Units = "Seconds"))
	float M_KeepTrackingSeconds = 4.f;

	UPROPERTY()
	TObjectPtr<USceneComponent> M_Head = nullptr;
	bool GetIsValidHead() const;

	UPROPERTY()
	TObjectPtr<UAttachedRockets> M_Rockets = nullptr;
	bool GetIsValidRockets() const;

	// The target may die while missiles fly; the head then keeps looking at the place where it stood.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Target;

	FVector M_LastTargetLocation = FVector::ZeroVector;
	float M_HeadYaw = 0.f;
	float M_KeepTrackingTimeLeft = 0.f;

	void OnMissileLaunched(AActor* HomingTarget);
	float UpdateWantedYaw();
};
