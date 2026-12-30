// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDHeartBeatComponent.h"
#include "PDHeartComponent.generated.h"

class UStaticMeshComponent;

/**
 * @brief Makes a building the Living Heart, starting building of the Purple Death (BP_PD_Heart): it beats, shows its eggs
 * and dies as a heart. The building around it is a plain building expansion; its numbers come from PDBaseData.
 * Growth, recharging of eggs, hatching and delivery are not in it: they use SetEggCount, PlayHardBeat, OnHeartBeat and
 * the sockets Egg_1 to Egg_3 and Bowl of the mesh.
 * @note Every mesh with beat data needs the tag PDBeat; those with the tag PDEgg are the eggs, in order of their names.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDHeartComponent : public UPDHeartBeatComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxEggs = 3;
	static const FName BeatTag;
	static const FName EggTag;

	/** @brief Shows that many eggs in the cups, 0 to 3, filled from the first cup on. Only a look: it hatches nothing. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Heart")
	void SetEggCount(int32 NewEggCount);

	UFUNCTION(BlueprintPure, Category = "PurpleDeath|Heart")
	int32 GetEggCount() const { return M_EggCount; }

	/** @brief Finds the meshes of the owner; BeginPlay does it. */
	void FindMeshes();

	const TArray<TObjectPtr<UStaticMeshComponent>>& GetEggs() const { return M_Eggs; }
	bool GetHasHusk() const { return not HuskClass.IsNull(); }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// What stays behind when it has sunk; it has the shape in which the sinking ends.
	UPROPERTY(EditDefaultsOnly, Category = "Heart")
	TSoftClassPtr<AActor> HuskClass;

	UPROPERTY(EditAnywhere, Category = "Heart", meta = (ClampMin = "0", ClampMax = "3"))
	int32 EggsAtStart = MaxEggs;

private:
	int32 M_EggCount = MaxEggs;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_Eggs;

	void StartDeathWithOwner();
	void LeaveHusk();
};
