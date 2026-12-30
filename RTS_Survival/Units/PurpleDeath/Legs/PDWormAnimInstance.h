// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// ChassisAnimInstance.h uses timers without including them.
#include "TimerManager.h"
#include "PDWormDriver.h"
#include "RTS_Survival/Units/Tanks/ChassisAnimationBase/ChassisAnimInstance.h"
#include "PDWormAnimInstance.generated.h"

struct FAnimInstanceProxy;
struct FPDWormHole;

/**
 * @brief Set as the anim class of the mesh of a worm that goes in humps (Burrower, Reclaimer), without an Animation
 * Blueprint. Hand it to InitTrackedTank like any chassis anim instance.
 * The body follows the way of its head through the ground; the unit only moves its actor along the surface.
 */
UCLASS(Blueprintable, BlueprintType)
class RTS_SURVIVAL_API UPDWormAnimInstance : public UChassisAnimInstance
{
	GENERATED_BODY()

public:
	/** @param bShown False keeps the whole body under the ground while it crawls, true lets its humps come out. */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	void SetShown(bool bShown);

	/**
	 * @brief Breaks out of the ground in front of the unit, raises its head and sways. Let the unit stand still: when it
	 * goes on, the worm dives and follows it.
	 * @param WorldLook What it looks at.
	 * @return False when it cannot: a worm that only drills, dead, or busy.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	bool Surface(FVector WorldLook);

	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	void LookAt(FVector WorldLook);

	/**
	 * @brief Draws back and strikes with its open mouth; the hit lands at GetStrikeHitFraction of the time.
	 * @return False when it is not raised, or still striking.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	bool Strike(FVector WorldTarget, float Seconds);

	/**
	 * @brief Only for a corkscrew: bores its head into the target and keeps turning there. Call it again to go on.
	 * @return False for any other worm, or a dead one.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	bool Drill(FVector WorldTarget, float Seconds);

	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	static float GetStrikeHitFraction();

	/** Arches over and goes back into the ground head first. */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	void Dive();

	/**
	 * @brief Holds something in its mouth and crawls backwards, its tail towards where the unit goes.
	 * Move the thing along with the unit, and tell MoveDragged where it is every frame.
	 * @return False when it is not raised.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	bool StartDrag(FVector WorldBite);

	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	void MoveDragged(FVector WorldBite);

	/** Lets it go and stands raised again. */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	void StopDrag();

	/**
	 * @brief Climbs onto a vehicle, winds itself round the turret and stabs at the roof until StopCoil.
	 * Put the unit on the vehicle and attach it once GetIsCoiled, so that its shapes and health bar ride along.
	 * @param Target A vehicle with a hull that shells can hit.
	 * @return False when it finds no hold there or is busy.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	bool StartCoil(AActor* Target);

	/** Unwinds and crawls to its unit. First detach the unit and put it on free ground. */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	void StopCoil();

	/** @return 0 before it reaches the vehicle, 1 when it is wound round it, less again while it leaves. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	float GetCoilFraction() const;

	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	bool GetIsCoiled() const;

	/** @return How far the stylet is pushed out, from 0 to 1. Damage can follow it. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	float GetStyletDepth() const;

	/** @return True when it stands out of the ground and can strike. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	bool GetIsRaised() const;

	/** @return True when it only follows its unit. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	bool GetIsCrawling() const;

	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	FVector GetMouthPlace() const;

	/** @return Where the head begins; the mouth is its other end. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	FVector GetNeckPlace() const;

	/** @return Where the body goes through the ground now, for soil and dust. */
	UFUNCTION(BlueprintPure, Category = "Purple Death|Worm")
	TArray<FVector> GetHolePlaces() const;

	/** @return The same with direction, thickness and speed. */
	const TArray<FPDWormHole>& GetHoles() const;

	/**
	 * @brief Rears, falls limp and lies where it fell, also from a vehicle. Leave the unit in its place.
	 * @param bSinksAway True lets it sink into the ground after some seconds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Worm")
	void StartDeath(bool bSinksAway = false);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeInitializeAnimation() override;

	EPDWormWay M_Way = EPDWormWay::Humps;
};

/** For a long worm that winds over the ground (Lasher). */
UCLASS(Blueprintable, BlueprintType)
class RTS_SURVIVAL_API UPDWormSnakeAnimInstance : public UPDWormAnimInstance
{
	GENERATED_BODY()

public:
	UPDWormSnakeAnimInstance() { M_Way = EPDWormWay::Snake; }
};

/** For a worm that is a corkscrew and drills forward (Root Runner). It cannot raise its head. */
UCLASS(Blueprintable, BlueprintType)
class RTS_SURVIVAL_API UPDWormScrewAnimInstance : public UPDWormAnimInstance
{
	GENERATED_BODY()

public:
	UPDWormScrewAnimInstance() { M_Way = EPDWormWay::Screw; }
};
