// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisRepair.h"
#include "CoopParisStrike.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "UObject/Object.h"

#include "CoopParisGifts.generated.h"

class AGlobalAbilityVisionBubble;
class UCoopParisData;
class UGlobalAbilitiesManager;
struct FCoopParisMap;

/**
 * @brief What the crowns give while the players hold them: sight from the Tower, an artillery strike per player from
 * the Arc, healing and repairs at Les Invalides. Runs on both PCs; only the host changes units and allows strikes.
 */
UCLASS(Transient)
class UCoopParisGifts : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * @brief Prepares all three gifts, switched off.
	 * @param Map Places of the match.
	 * @param Data Numbers and classes; its strike classes are already loaded.
	 * @param LocalPlayer Seat of this PC, 1 or 2.
	 */
	void Start(const FCoopParisMap& Map, const UCoopParisData& Data, uint8 LocalPlayer);

	/**
	 * @brief Call every frame on both PCs.
	 * @param CountedCrowns Crowns that count for the players; a lost or swallowed one ends its gift at once.
	 * @param Now Simulation milliseconds.
	 */
	void Step(uint8 CountedCrowns, int64 Now);

	void Stop();

	/** @return Whether a strike of this player finished charging since the last call; the first charge does not count. */
	bool TakeStrikeRecharged(uint8 Player);

private:
	void ShowTowerSight(bool bIsHeld);
	void AllowStrikes(bool bIsHeld);
	void RepairUnits(bool bIsHeld, int64 Now);

	/** @return The abilities of a player as this PC knows them; the guest knows only its own. */
	UGlobalAbilitiesManager* GetAbilities(uint8 Player) const;

	// Host only. The net layer shows its circle to the guest as well, also after a rejoin.
	UPROPERTY()
	TObjectPtr<AGlobalAbilityVisionBubble> M_TowerSight = nullptr;

	FVector M_TowerLocation = FVector::ZeroVector;
	float M_TowerSightCm = 0.f;
	FCoopParisRepair M_Repair;
	int64 M_NextRepairAt = 0;
	FCoopParisRecharge M_Recharge[2];
	uint8 M_LocalPlayer = 0;
	bool bM_IsHost = false;
	bool bM_IsRunning = false;
};
