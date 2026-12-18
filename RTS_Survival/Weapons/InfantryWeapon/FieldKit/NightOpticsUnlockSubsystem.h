// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "NightOpticsUnlockSubsystem.generated.h"

class ABuildingExpansion;
class ASquadController;

/**
 * @brief Unlocks the Soviet night optics (weapons with EFieldKitMeshUnlock::OwnerResearchCenter) without research:
 * a player gets them for good once one of its Research Centers is built, and missions can switch them on for a whole
 * enemy player or for chosen squads. Weapons ask it in AInfantryWeaponMaster::GetShouldShowFieldKitMesh.
 */
UCLASS()
class UNightOpticsUnlockSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** @brief Called by every expansion that finishes construction; a built Research Center unlocks its owner. */
	static void NotifyExpansionBuilt(ABuildingExpansion* BuildingExpansion);

	/**
	 * @brief Mission switch: every soldier of this player shows the night optic on the guns that have one, from now
	 * on and for the rest of the match.
	 * @param WorldContextObject Any object in the mission's world.
	 * @param Player The owning player, as on the units' RTS component.
	 */
	UFUNCTION(BlueprintCallable, Category="Field Kit|Night Optics", meta=(WorldContext="WorldContextObject"))
	static void UnlockNightOpticsForPlayer(const UObject* WorldContextObject, int32 Player);

	/**
	 * @brief Mission switch for one squad: its soldiers, and any reinforcing them later, show the night optic.
	 * @param Squad The squad to equip; ignored when invalid.
	 */
	UFUNCTION(BlueprintCallable, Category="Field Kit|Night Optics")
	static void UnlockNightOpticsForSquad(ASquadController* Squad);

	/** @return True when this squad, or the player owning it, has the night optics unlocked. */
	static bool GetIsNightOpticsUnlockedForSquad(const ASquadController* Squad);

	bool GetIsPlayerUnlocked(const int32 Player) const { return M_UnlockedPlayers.Contains(Player); }

private:
	static UNightOpticsUnlockSubsystem* GetSubsystem(const UObject* WorldContextObject);

	void UnlockPlayer(int32 Player);
	void RefreshWeaponsOfPlayer(int32 Player) const;
	static void RefreshWeaponsOfSquad(ASquadController* Squad);

	// Latched: losing the Research Center later does not take the optics away again, like a researched kit.
	TSet<int32> M_UnlockedPlayers;

	// Weak: a squad switched on by a mission may die; its entry then never matches again.
	TSet<TWeakObjectPtr<const ASquadController>> M_UnlockedSquads;
};
