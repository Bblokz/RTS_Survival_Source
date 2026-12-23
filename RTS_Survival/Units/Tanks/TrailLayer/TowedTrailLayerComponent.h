// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TowedTrailLayerComponent.generated.h"

class ATankMaster;
class USceneComponent;

/** One moving part of the rig: a mesh component of the vehicle Blueprint and its two poses. */
USTRUCT(BlueprintType)
struct FTrailRigPart
{
	GENERATED_BODY()

	// Name of the component in the vehicle Blueprint.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer")
	FName ComponentName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer")
	FRotator StowedRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer")
	FRotator DeployedRotation = FRotator::ZeroRotator;

	// Rolls about its own Y axis while deployed, as a wheel of this radius would; 0 does not roll.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer", meta = (ClampMin = "0.0"))
	float RollRadiusCm = 0.f;

	UPROPERTY(Transient)
	TWeakObjectPtr<USceneComponent> M_Component;
};

/**
 * @brief Rear equipment that unfolds, drops something at even distances while the vehicle drives forward, and folds back.
 * Started and stopped by UBehTrailLayer, the timed behaviour behind the command-card ability.
 * @note Ticks only while the rig is moving or laying. The host decides what is dropped; clients only see the rig move.
 */
UCLASS(Abstract, ClassGroup = (Custom))
class RTS_SURVIVAL_API UTowedTrailLayerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTowedTrailLayerComponent();

	void StartLaying();
	void StopLaying();

	bool GetIsLaying() const { return bM_IsLaying; }
	bool GetIsLoadUsedUp() const { return M_DropsMade >= MaxDropsPerUse; }
	int32 GetDropsMade() const { return M_DropsMade; }
	// 0 stowed, 1 deployed.
	float GetDeployAlpha() const { return M_DeployAlpha; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	virtual void OnLayingStarted() {}
	virtual void OnLayingStopped() {}

	/**
	 * @brief Places one item of the trail.
	 * @param GroundTransform Point on the ground behind the vehicle, yawed with it.
	 * @param OwningPlayer Player the vehicle belongs to.
	 * @return False when nothing was placed; it then does not count as a drop.
	 */
	virtual bool DropAt(const FTransform& GroundTransform, uint8 OwningPlayer);

	ATankMaster* GetTank() const { return M_Tank.Get(); }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer")
	TArray<FTrailRigPart> RigParts;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer", meta = (ClampMin = "0.05"))
	float DeploySeconds = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer", meta = (ClampMin = "10.0"))
	float DropSpacingCm = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer", meta = (ClampMin = "1"))
	int32 MaxDropsPerUse = 6;

	// Distance behind the vehicle's origin at which items land.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trail Layer", meta = (ClampMin = "0.0"))
	float DropDistanceBehindCm = 400.f;

private:
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Tank;

	bool bM_IsLaying = false;
	int32 M_DropsMade = 0;
	float M_DeployAlpha = 0.f;
	float M_DistanceSinceDropCm = 0.f;
	FVector M_LastLocation = FVector::ZeroVector;

	bool GetIsValidTank() const;
	void BeginPlay_FindRigParts();
	void UpdateDeployAlpha(float DeltaTime);
	/** @return Distance driven forward since the last tick; 0 while standing or reversing. */
	float ConsumeForwardDistance();
	void PoseRig(float ForwardDistanceCm);
	void LayAlongDistance(float ForwardDistanceCm);
	bool TryGetDropTransform(FTransform& OutGroundTransform) const;
	float GetMaxPlausibleStepCm() const;
};
