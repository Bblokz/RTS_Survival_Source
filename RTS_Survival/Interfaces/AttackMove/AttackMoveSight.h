// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "AttackMoveGiveUp.h"
#include "Subsystems/WorldSubsystem.h"
#include "AttackMoveSight.generated.h"

/**
 * @brief Whether attack moves leave targets that they cannot hurt. On in every world; only a test or a developer command
 * switches it off. Only the host reads it, because only the host runs orders.
 */
UCLASS()
class RTS_SURVIVAL_API UAttackMoveRule : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static bool GetIsOn(const UWorld* World);
	void SetIsOn(const bool bIsOn) { bM_IsOn = bIsOn; }

private:
	bool bM_IsOn = true;
};

/** @brief Looks at the world for FAttackMoveGiveUp. */
struct FAttackMoveSight
{
	/** @param bCanFight Whether the unit is ready to fight at all; its command interface knows. */
	static FAttackMoveLook Look(const AActor& Unit, const AActor& Target, bool bCanFight);
	/** @return Whether at least one gun of the unit sees the target, or another enemy in front of it. */
	static bool GetIsLineClear(const AActor& Unit, const AActor& Target);
	static FVector GetPlace(const AActor& Unit);
};
