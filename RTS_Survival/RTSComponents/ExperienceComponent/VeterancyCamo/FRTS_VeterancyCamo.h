// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInterface;
class UMeshComponent;
class UVeterancyCamoData;
struct FVeterancyCamoSwap;

/**
 * @brief Puts the veterancy camo on a vehicle once it reaches the veterancy level set in UVeterancyCamoData: every
 * material slot of the vehicle and its child actors (turrets) that wears a listed camo gets the veterancy material.
 * Called from ATrackedTankMaster::OnUnitLevelUp, ASquadController::OnUnitLevelUp (team weapon actor and each squad
 * unit; reinforcements on joining)
 * and ATeamWeaponController::AdoptAbandonedTeamWeapon; the materials load asynchronously, so a level-up never hitches.
 * Team colour lives in custom primitive data on the components and stays as it was.
 */
class FRTS_VeterancyCamo
{
public:
	/**
	 * @brief Swaps the vehicle to its veterancy camo when the new level reaches the camo level; calling it again later
	 * finds nothing left to swap.
	 * @param Vehicle The unit that levelled up.
	 * @param NewLevelIndex The experience component's new level index (0 = first veterancy level).
	 */
	static void ApplyForLevel(AActor* Vehicle, const int32 NewLevelIndex);

	/**
	 * @brief For code that puts a vehicle's cached materials back (stealth ending): those are the camo it had before,
	 * so a vehicle that reached the camo level meanwhile gets its veterancy camo again.
	 * @param Vehicle The unit whose materials were just restored; units without experience are ignored.
	 */
	static void ReapplyForCurrentLevel(AActor* Vehicle);

private:
	struct FPendingSlotSwap
	{
		TWeakObjectPtr<UMeshComponent> Component;
		int32 SlotIndex = INDEX_NONE;
		FSoftObjectPath VeterancyMaterialPath;
	};

	static const UVeterancyCamoData* GetCamoData();
	static void CollectSwapsOnActor(const AActor* Actor, const UVeterancyCamoData& CamoData,
	                                TArray<FPendingSlotSwap>& OutSwaps, const int32 Depth);
	static void CollectSwapsOnComponent(UMeshComponent* MeshComponent, const UVeterancyCamoData& CamoData,
	                                    TArray<FPendingSlotSwap>& OutSwaps);
	static FSoftObjectPath GetVeterancyMaterialForComponent(const FVeterancyCamoSwap& Swap,
	                                                        const UMeshComponent* MeshComponent);
	static void ApplyLoadedSwaps(const TArray<FPendingSlotSwap>& Swaps);
	static void ApplySwapToSlot(const FPendingSlotSwap& Swap);
};
