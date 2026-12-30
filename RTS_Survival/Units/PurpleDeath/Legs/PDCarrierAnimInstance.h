// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/ChassisAnimationBase/ChassisAnimInstance.h"
#include "PDCarrierAnimInstance.generated.h"

struct FAnimInstanceProxy;

/**
 * @brief Set as the anim class of the Carrier, without an Animation Blueprint. It reads the speed of its owner
 * (AActor::GetVelocity): the bag pumps, the body leans into its acceleration and the six arms swing behind it.
 * Nothing in the game waits for its pose, so it may stop when nobody sees it.
 */
UCLASS(Blueprintable, BlueprintType)
class RTS_SURVIVAL_API UPDCarrierAnimInstance : public UChassisAnimInstance
{
	GENERATED_BODY()

public:
	/** @param Num The claws 1 to Num close round a Crawler, the others stand open. May be called every frame. */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Carrier")
	void SetNumCarried(int32 Num);

	/**
	 * @brief The bag goes slack and tips over while the owner lowers the root to the ground in 1.6 seconds. Half a second
	 * later the bag lies on the ground at the height of the root, with the arms curled up round it.
	 * @param Push Where the last hit pushed it, in the world; the bag falls that way. Zero lets it fall forward.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Carrier")
	void StartDeath(FVector Push);

	UFUNCTION(BlueprintPure, Category = "Purple Death|Carrier")
	bool GetIsDead() const;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeInitializeAnimation() override;
};
