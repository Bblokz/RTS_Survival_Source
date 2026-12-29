// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "PDSquadLegsAnimInstance.generated.h"

struct FAnimInstanceProxy;

/**
 * @brief Set as the anim class of a squad creature with procedural legs (Crawler), without an Animation Blueprint.
 * The squad unit's calls for clips get montages without a pose, so the unit's timing works: shooting makes the creature
 * lunge and dying makes it collapse, also on the machine of a co-op guest.
 */
UCLASS(Blueprintable, BlueprintType)
class RTS_SURVIVAL_API UPDSquadLegsAnimInstance : public USquadUnitAnimInstance
{
	GENERATED_BODY()

public:
	/**
	 * @brief Rears up and stabs, so the hit can be timed to land with the claws. A lunge that is already under way
	 * (the unit starts one by itself on every shot) is only aimed at the new target.
	 * @param WorldTarget Where the claws and the body stab at.
	 * @param Seconds Whole move; the stab lands at GetLungeHitFraction of it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void PlayLunge(FVector WorldTarget, float Seconds);

	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void SetBraced(bool bBraced);

	/** @return True once the claws stand wide and the body has sunk. */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	bool GetIsBraceSettled() const;

	/**
	 * @brief Lets a shot go through the body into the legs.
	 * @param Strength 1 is a normal shot of this creature.
	 * @param WorldDirection Where the shot pushes the body; zero pushes it straight back.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void PlayRecoil(float Strength, FVector WorldDirection = FVector::ZeroVector);

	/**
	 * @brief The legs give way on one side, and the creature topples and curls up, then sinks into the ground.
	 * @param WorldPush Where the last hit pushed it, so it falls that way. Zero lets it choose.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void StartDeath(FVector WorldPush = FVector::ZeroVector);

	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	static float GetLungeHitFraction();

	/**
	 * @brief Jumps onto a vehicle, hooks its claws round the hull and works its sting into the roof until StopGrab.
	 * The mesh does the jump by itself while the unit stands still. As soon as GetIsOnGrabTarget, put the unit at
	 * GetGrabPlace and attach it to the vehicle, so that its shapes and its health bar ride along.
	 * @param Target A vehicle with a hull that shells can hit, not much further away than the creature is long.
	 * @return False when it finds no hold there, or is already busy.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	bool StartGrab(AActor* Target);

	/**
	 * @brief Lets go. Alive and GetIsOnGrabTarget: first detach the unit and put it on free ground beside the vehicle, the
	 * creature then jumps to where the unit stands. Before that moment leave the unit where it is: it stays or jumps back.
	 * Dead: detach the unit and leave it in its place, the creature falls off the vehicle.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void StopGrab(bool bDead);

	/** @return 0 until the first claw holds, 1 once all have hooked in and the sting is through; 0 when it lets go. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	float GetGrabFraction() const;

	/** @return How deep the sting is in the roof, from 0 to 1. It pumps slowly, so damage can follow it. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	float GetGrabStingDepth() const;

	/** @return True from the landing on the vehicle until it jumps off or dies. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	bool GetIsOnGrabTarget() const;

	/** @return True from the crouch before the jump until it stands on the ground again. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	bool GetIsGrabbing() const;

	/** @return Where the mesh of the unit belongs while it sits on the vehicle. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	FTransform GetGrabPlace() const;

	/** @param Weight Of what it carries high on its back, from 0 to 1: the walk gets slower and sways. */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void SetCarriedWeight(float Weight);

	/**
	 * @brief Presses its body down, pumps its sac and lobs a pod. Brace it first. Start the tube at the same moment.
	 * @param WorldDirection Where the pod goes.
	 * @param Seconds The whole throw; the pod leaves at GetThrowReleaseFraction of it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void PlayThrow(FVector WorldDirection, float Seconds);

	UFUNCTION(BlueprintPure, Category = "Purple Death|Legs")
	static float GetThrowReleaseFraction();

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeInitializeAnimation() override;

private:
	// Stand-ins for the clips a soldier has. They hold no pose, only time.
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_FireMontage;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_ActionMontage;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_DeathMontage;

	UFUNCTION()
	void OnStandInMontageStarted(UAnimMontage* StartedMontage);

	void FillInMissingClips();
	void LungeAtAimedTarget();
};
