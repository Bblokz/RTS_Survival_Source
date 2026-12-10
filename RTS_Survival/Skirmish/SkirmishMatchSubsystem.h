// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SkirmishSetupTypes.h"
#include "RTS_Survival/GameUI/MiniMap/MiniMapStartDirection/MiniMapStartDirection.h"

#include "SkirmishMatchSubsystem.generated.h"

class ASkirmishEnemyController;
class USkirmishMapDefinition;

/**
 * @brief Applies the skirmish lobby's setup when its map loads, before any actor's BeginPlay:
 * - teams (after URTSPlayerRelationsSubsystem reset the world to free for all),
 * - the human start: player start actors move there and ACPPController::InitPlayerController uses it as spawn center,
 * - one ASkirmishEnemyController per AI player at its start position; controllers placed on the map are removed.
 * - USkirmishOutcomeSubsystem starts judging the players (knockouts, victory and defeat).
 * Without an active setup for this map (PIE, tests, a map opened directly) it does nothing and the placed
 * controllers play as authored.
 */
UCLASS()
class RTS_SURVIVAL_API USkirmishMatchSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/**
	 * @brief The human's start when a skirmish setup runs on this world.
	 * @param WorldContextObject Any object of the world.
	 * @param InOutLocation Receives the human start position's ground location; unchanged without a setup.
	 * @param InOutDirection Receives the position's minimap direction when it names one.
	 * @return True when a setup runs here.
	 */
	static bool TryGetHumanStart(const UObject* WorldContextObject, FVector& InOutLocation,
	                             EMiniMapStartDirection& InOutDirection);

	bool GetIsSkirmishMatchRunning() const { return bM_IsApplied; }
	const TArray<FSkirmishResolvedPlayer>& GetResolvedPlayers() const { return M_Players; }

	/**
	 * @brief Where a side should look for enemy bases: like a player who knows the map, it skips its own start and
	 * its allies' starts but not which of the other starts are taken.
	 * @param Player The searching player.
	 * @return Ground locations of every start that is not the player's or an ally's; empty without a running setup.
	 */
	TArray<FVector> GetStartLocationsToSearch(int32 Player) const;

	/** @return The ground location of the player's start; false without a running setup or for an unknown player. */
	bool TryGetPlayerStartLocation(int32 Player, FVector& OutLocation) const;

private:
	UPROPERTY()
	TObjectPtr<USkirmishMapDefinition> M_Map = nullptr;

	TArray<FSkirmishResolvedPlayer> M_Players;
	FVector M_HumanStartLocation = FVector::ZeroVector;
	EMiniMapStartDirection M_HumanMiniMapDirection = EMiniMapStartDirection::None;
	bool bM_IsApplied = false;

	/** @return The active setup when it belongs to this world's level. */
	const FSkirmishMatchSetup* GetSetupForThisWorld() const;

	void ApplySetup(const FSkirmishMatchSetup& Setup);
	void ApplyTeams() const;
	void MoveHumanStart();
	void ReplaceAIControllers();
	UClass* ChooseAIControllerClass(const TArray<ASkirmishEnemyController*>& PlacedControllers) const;

	/** @return The start position on the ground (landscape trace; the authored height when nothing is hit). */
	FVector GetGroundLocation(int32 StartPosition) const;
};
