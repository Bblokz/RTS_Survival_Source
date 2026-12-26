// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityComponent.h"

#include "RTS_Survival/Units/Tanks/VehicleOrderHold.h"
#include "RaisedGunMountComponent.generated.h"

class AAssaultTank;
class ACPPTurretsMaster;
class UFowComp;
class USceneComponent;

/** A part that swings between its pose in the Blueprint (stowed) and a raised pose: a stabiliser leg, a slot cover. */
USTRUCT(BlueprintType)
struct FRaisedMountSwingPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ComponentName = NAME_None;

	// Relative to the part's parent, like the pose it has in the Blueprint.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FTransform RaisedTransform;

	// Part of the raise, 0 to 1, in which this part moves.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector2D MoveWindow = FVector2D(0.0, 1.0);
};

/** The two-stage scissor under the platform. Each stage is a pair of crossing arms modelled flat along X. */
USTRUCT(BlueprintType)
struct FRaisedMountScissor
{
	GENERATED_BODY()

	// Per stage, bottom up: one arm and the arm that crosses it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FName> ArmComponentNames;

	// Height of the lowest pivots above the vehicle's origin.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float BaseHeightCm = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float FoldedHeightCm = 3.f;

	// Distance between the end pivots of one arm.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1"))
	float ArmLengthCm = 125.f;
};

/** Runtime of the raise; the phase runs from 0 (stowed) to 1 (raised). */
USTRUCT()
struct FRaisedMountState
{
	GENERATED_BODY()

	float Phase = 0.f;
	float SlewYaw = 0.f;
	float TargetSlewYaw = 0.f;
	float LeanPitch = 0.f;
	bool bIsVisionRaised = false;
	float SecondsWithoutEnemy = 0.f;
};

/** A component that is lifted with the platform, with the pose it has in the Blueprint. */
USTRUCT()
struct FRaisedMountLiftedPart
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Component = nullptr;

	FTransform StowedTransform;
	bool bSlews = true;
};

/** A swinging part that was found on the owner. */
USTRUCT()
struct FRaisedMountResolvedSwing
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Component = nullptr;

	FTransform StowedTransform;
	FTransform RaisedTransform;
	FVector2D MoveWindow = FVector2D(0.0, 1.0);
};

/**
 * @brief Mode ability of an assault gun whose gun rises on a scissor boom (the SU-76 "Stork"), to fire over walls.
 * Add it to an AAssaultTank Blueprint, name the parts it moves and list a range behaviour in the mode settings.
 * The hull is anchored while the gun is up; a move order lowers the gun first and drives off once it is stowed.
 */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URaisedGunMountComponent : public UModeAbilityComponent
{
	GENERATED_BODY()

public:
	URaisedGunMountComponent();

	/** @return Whether the gun rests in the hull, so the vehicle may drive. */
	bool GetIsStowed() const { return M_State.Phase <= 0.f && not GetIsModeActive(); }
	bool GetIsFullyRaised() const { return M_State.Phase >= 1.f; }
	/** @return How far the raise is: 0 stowed, 1 raised; tests read it. */
	float GetRaisePhase() const { return M_State.Phase; }
	float GetSlewYaw() const { return M_State.SlewYaw; }

	/**
	 * @brief Turns the raised platform instead of the anchored hull when the target is outside the gun's own traverse.
	 * @param Degrees Turn from the platform's present yaw.
	 * @return False while the gun is not up yet, so the turret asks again.
	 */
	bool TurnPlatform(float Degrees);

	/**
	 * @brief Called by the tank when an order that drives or turns the hull starts.
	 * @return True when the gun is still up: the order is put on hold, the gun comes down and the order starts again.
	 */
	bool LowerBeforeHullMoves();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnModeActivated() override;
	virtual void OnModeDeactivated() override;

private:
	// Components that ride the platform and turn with it: tub, gun shield and turret.
	UPROPERTY(EditDefaultsOnly, Category = "Mount")
	TArray<FName> M_PlatformComponentNames;

	// Components that are lifted but do not turn: the carriage under the slewing ring.
	UPROPERTY(EditDefaultsOnly, Category = "Mount")
	TArray<FName> M_CarriageComponentNames;

	UPROPERTY(EditDefaultsOnly, Category = "Mount")
	TArray<FRaisedMountSwingPart> M_SwingParts;

	UPROPERTY(EditDefaultsOnly, Category = "Mount")
	FRaisedMountScissor M_Scissor;

	// Axis the platform turns and leans around, in the hull's space with the gun stowed.
	UPROPERTY(EditDefaultsOnly, Category = "Mount")
	FVector M_PlatformPivot = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Mount", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_LiftHeightCm = 220.f;

	// Part of the raise in which the platform goes up: after the legs are down, before the slot closes.
	UPROPERTY(EditDefaultsOnly, Category = "Mount")
	FVector2D M_LiftWindow = FVector2D(0.32, 0.92);

	// TUNABLE, untested balance numbers.
	UPROPERTY(EditDefaultsOnly, Category = "Mount|Balance", meta = (ClampMin = "0.1", Units = "Seconds"))
	float M_RaiseSeconds = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "Mount|Balance", meta = (ClampMin = "1"))
	float M_RaisedVisionMultiplier = 1.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Mount|Balance", meta = (ClampMin = "1"))
	float M_SlewDegreesPerSecond = 24.f;

	// The gun itself points no lower than this; the platform leans forward for the rest.
	UPROPERTY(EditDefaultsOnly, Category = "Mount|Lean")
	float M_LowestGunPitch = -5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Mount|Lean", meta = (ClampMin = "0"))
	float M_MaxLeanDegrees = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Mount|Lean", meta = (ClampMin = "0"))
	float M_LeanDegreesPerSecond = 12.f;

	// An AI owner raises the gun when it stands idle with an enemy this many weapon ranges away or closer.
	UPROPERTY(EditDefaultsOnly, Category = "Mount|AI", meta = (ClampMin = "0"))
	float M_AIEngageRangeFactor = 1.2f;

	// An AI owner lowers the gun again after this long without such an enemy.
	UPROPERTY(EditDefaultsOnly, Category = "Mount|AI", meta = (ClampMin = "0", Units = "Seconds"))
	float M_AILowerDelaySeconds = 12.f;

	UPROPERTY()
	FRaisedMountState M_State;
	FVehicleOrderHold M_OrderHold;

	UPROPERTY()
	TArray<FRaisedMountLiftedPart> M_LiftedParts;

	UPROPERTY()
	TArray<FRaisedMountResolvedSwing> M_ResolvedSwings;

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> M_ScissorArms;

	UPROPERTY()
	TWeakObjectPtr<AAssaultTank> M_Tank;
	bool GetIsValidTank() const;

	UPROPERTY()
	TWeakObjectPtr<UFowComp> M_FowComponent;
	bool GetIsValidFowComponent() const;

	FTimerHandle M_AITimer;

	void BeginPlay_FindOwnerParts();
	void BeginPlay_StartAITimer();
	USceneComponent* FindPart(FName ComponentName) const;
	void AddLiftedPart(FName ComponentName, bool bSlews);

	void TickPhase(float DeltaTime);
	void TickSlewAndLean(float DeltaTime);
	float GetWantedLean() const;
	void ApplyPose() const;
	void ApplyScissorPose(float LiftAlpha) const;
	void OnStowed();
	void SetVisionRaised(bool bRaised);
	void SetHoldingOrders(bool bHold);

	void AICheck();
	bool GetIsEnemyInReach() const;
};
