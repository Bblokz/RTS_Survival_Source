// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SchuerzenRackBonusSubsystem.generated.h"

class ATankMaster;
class UStaticMesh;

// One built Schuerzen rack and the building it stands on. Weak: a source that is gone counts as gone.
USTRUCT()
struct FSchuerzenRackBonusSource
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<const AActor> Source;

	UPROPERTY()
	TWeakObjectPtr<const AActor> Factory;
};

/**
 * @brief The Strike Division medium tank factory's Schuerzen rack (FBxpData::bTrainedTanksGetSchuerzen): while a rack
 * stands on a factory, every tank that factory trains comes out with add-on skirts.
 *
 * Reuses the add-on armour panel system (UAddOnArmorPanelsComponent): when the trainer spawns the tank (seconds before
 * the training completes, after its BeginPlay, at least a tick before its vehicle modules finalize), the tank's hull
 * mesh is swapped for its panel hull from GetPanelHullForHull and a panels component is added; the tank then installs
 * the add-on zones itself as any converted tank does. Only hulls with a built panel hull of the same body get skirts:
 * the rest train as before (logged). Tanks already trained keep their skirts when the rack goes.
 */
UCLASS()
class USchuerzenRackBonusSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief A built rack starts giving its factory's trained tanks skirts.
	 * @param Source The expansion; registering it twice is harmless.
	 * @param Factory The building the expansion stands on (its trainer).
	 */
	void RegisterBonusSource(const AActor* Source, const AActor* Factory);

	/** @brief The rack stops giving skirts (packed up, died, destroyed). */
	void UnregisterBonusSource(const AActor* Source);

	/**
	 * @brief Called by the trainer right after it spawned a trained unit at its training socket.
	 * @param TrainerOwner The training building.
	 * @param SpawnedUnit The trained unit; only tanks whose hull has a panel hull get skirts.
	 * @return True when the unit got skirts.
	 */
	bool OnUnitSpawnedAtTrainer(const AActor* TrainerOwner, AActor* SpawnedUnit);

	bool GetIsBonusActiveForFactory(const AActor* Factory) const;

	/** @return The add-on panel hull (RTS.AddOnArmor.BuildPanelHull) of the same body as Hull, or null. */
	static UStaticMesh* GetPanelHullForHull(const UStaticMesh* Hull);

	/** @return Whether a skirted body exists for this hull; loads nothing. */
	static bool GetHasPanelHull(const UStaticMesh* Hull);
	/** @return Whether the tank carries skirts of a rack, not panels of its own class. */
	static bool GetHasRackSkirts(const AActor& Tank);
	/**
	 * @brief Swaps in the skirted body; its zones install at module finalization, so call this before that.
	 * @return True when the tank got skirts.
	 */
	static bool InstallSkirts(ATankMaster& Tank);

	/** @return The number of tanks that got skirts in this world so far (tests). */
	int32 GetSkirtedTankCount() const { return M_SkirtedTankCount; }

private:
	UPROPERTY()
	TArray<FSchuerzenRackBonusSource> M_Sources;

	int32 M_SkirtedTankCount = 0;

	void RemoveStaleSources();
};
