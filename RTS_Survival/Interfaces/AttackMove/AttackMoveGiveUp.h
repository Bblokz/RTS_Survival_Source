// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;

/** @brief What an attack move sees of its fight at one look. */
struct FAttackMoveLook
{
	// Hull and shield together: damage to a shield is progress too.
	float TargetHealth = 0.f;
	float SlowestReloadSeconds = 0.f;
	// False while a gun packs or unpacks; that time proves nothing.
	bool bCanFight = true;
	bool bIsInReach = true;
	// Middle and top of the target are both covered. Never set for weapons that fire over what stands in the way.
	bool bIsLineBlocked = false;
};

/**
 * @brief Decides when an attack move leaves a target: when the target has lost no health for a while. Without it a unit
 * stands for ever before an enemy behind a wall, or before armour that its weapon cannot go through.
 * Holds no world, so tests can play every case; FAttackMoveSight makes the looks.
 */
class RTS_SURVIVAL_API FAttackMoveGiveUp
{
public:
	static constexpr float BlockedSeconds = 4.f;
	static constexpr float UselessSeconds = 12.f;
	static constexpr float ReloadsBeforeUseless = 3.f;

	/** For a new order of the player: he may want exactly the target that the unit has left. */
	void ForgetAll();
	void BeginFight(const AActor* Target);

	/** @return Whether the unit must leave the target now; it is then remembered. */
	bool GetMustLeave(const FAttackMoveLook& Look, float SecondsSinceLastLook);

	/**
	 * @brief Keeps the unit from stopping again for a target that it has left. Once a wall has held up the order, nobody
	 * behind a wall stops it again: the next soldier there would hold it up just as long, and pull it off its way.
	 * @param UnitPlace Not used any more: another place alone does not open the line.
	 * @param GetIsLineClear Only asked when the answer counts, because it costs traces.
	 */
	bool GetIsLeftAlone(const AActor& Target, const FVector& UnitPlace, TFunctionRef<bool()> GetIsLineClear);

private:
	struct FLeftTarget
	{
		TWeakObjectPtr<const AActor> Target;
		// It stood in the open and in reach, and still nothing went through: no other place will change that.
		bool bIsUseless = false;
	};

	void Leave(const FAttackMoveLook& Look, bool bIsUseless);

	TArray<FLeftTarget> M_LeftTargets;
	TWeakObjectPtr<const AActor> M_Target;
	float M_LowestHealth = 0.f;
	float M_BlockedSeconds = 0.f;
	float M_InReachSeconds = 0.f;
	float M_OutOfReachSeconds = 0.f;
	bool bM_HasLooked = false;
	bool bM_HasLeftBehindWall = false;
};
