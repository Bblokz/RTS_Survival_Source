// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignRules.h"
#include "RTS_Survival/WorldCampaign/EnemyTurn/WorldEnemyTurnPlanning.h"
#include "RTS_Survival/WorldCampaign/StrengthTypes/WorldStrengthTypes.h"
#include "WorldEnemyPersonality.generated.h"

/**
 * @brief How one enemy commander plays the campaign map. Every number bends a choice the enemy turn already makes,
 * so a new personality is data only: add an entry to UWorldEnemyPersonalitySettings.
 * The entry "Standard" leaves every choice as it was before personalities existed.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWorldEnemyPersonality
{
	GENERATED_BODY()

	/** Stable id, used in saves and to force a personality for a try-out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Personality")
	FName PersonalityId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Personality")
	FText DisplayName;

	/** One line for the designer: what this commander is like to play against. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Personality")
	FString DesignNote;

	// --- Budget: reaction against the freeze ---

	/** Added to the alert before the budget is split; above 0 reacts harder, below 0 feeds the freeze. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "-1", ClampMax = "1"))
	float ReactionShareBias = 0.f;

	/** Share of the budget that goes to reaction even when the player did nothing: the commander's initiative. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "0", ClampMax = "1"))
	float MinReactionShare = 0.f;

	/** Most of the budget this commander ever takes from the freeze. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "0", ClampMax = "1"))
	float MaxReactionShare = 1.f;

	// --- What it buys ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purchase", meta = (ClampMin = "0"))
	int32 MaxPiecesPerTurn = 3;

	/** Buys nothing until this many points are at hand, then spends in one wave; 0 spends every turn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purchase", meta = (ClampMin = "0"))
	int32 SaveUpUntilPoints = 0;

	/** Share of the pieces of a turn that may be divisions; the rest are supply convoys. 1 = divisions first. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purchase", meta = (ClampMin = "0", ClampMax = "1"))
	float DivisionShare = 1.f;

	/** How often each division type is picked; empty uses the types of the enemy turn settings evenly. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purchase")
	TMap<EWorldFieldDivisions, float> DivisionTypeWeights;

	// --- Where it sends them ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "1"))
	int32 MaxTargetsPerTurn = 2;

	/** Pull toward where the player last struck. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0"))
	float TargetWeightNearStrike = 1.f;

	/** Pull toward the player's HQ: the front the player pushes from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0"))
	float TargetWeightNearPlayerHQ = 0.f;

	/** Pull toward the newest freeze relay: guards the head of the chain. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0"))
	float TargetWeightNearChainHead = 0.f;

	/** Pull toward its own HQ: a commander that digs in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Targets", meta = (ClampMin = "0"))
	float TargetWeightNearEnemyHQ = 0.f;

	// --- Actions beyond reinforcing ---

	/**
	 * Share of the divisions of a turn that are sent to besiege a building of the player (a division standing at a
	 * build spot switches that building off) when the player has one. 0 never besieges.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions", meta = (ClampMin = "0", ClampMax = "1"))
	float SiegeShare = 0.f;
};

/**
 * @brief Where things are when the enemy picks its targets; plain data so the pick can be tested.
 */
struct RTS_SURVIVAL_API FWorldEnemyTargetContext
{
	TArray<FVector2D> StruckLocations;

	bool bHasPlayerHQ = false;
	FVector2D PlayerHQLocation = FVector2D::ZeroVector;

	bool bHasChainHead = false;
	FVector2D ChainHeadLocation = FVector2D::ZeroVector;

	bool bHasEnemyHQ = false;
	FVector2D EnemyHQLocation = FVector2D::ZeroVector;

	// Distance at which a pull has dropped to half; about the distance between two neighbouring places.
	float HalfPullDistance = 1000.f;
};

/**
 * @brief The choices a personality bends, as pure functions (tests: RTS.WorldCampaign.EnemyPersonality).
 * With the Standard personality every function gives what the enemy turn did before personalities existed.
 */
namespace WorldEnemyPersonalityRules
{
	/**
	 * @brief Splits the turn budget between reaction and the freeze for this commander.
	 * @param Numbers Campaign rule numbers with the budget.
	 * @param Alert The enemy's alert, 0..1.
	 * @param Personality The commander.
	 * @return Points for reaction and for the freeze; together the whole budget.
	 */
	RTS_SURVIVAL_API FWorldEnemyBudgetSplit SplitBudget(const FWorldCampaignRuleNumbers& Numbers, float Alert,
	                                                    const FWorldEnemyPersonality& Personality);

	/**
	 * @brief What this commander buys with the points at hand.
	 * @param AvailablePoints This turn's reaction points plus the bank.
	 * @param ConvoyCost Cost of one supply convoy.
	 * @param DivisionCost Cost of one division.
	 * @param Personality The commander.
	 * @return The purchase; nothing while the commander is still saving up.
	 */
	RTS_SURVIVAL_API FWorldEnemyReactionPurchase PlanPurchase(int32 AvailablePoints, int32 ConvoyCost,
	                                                          int32 DivisionCost,
	                                                          const FWorldEnemyPersonality& Personality);

	/**
	 * @brief Ranks the targets by this commander's pulls and returns the best ones.
	 * @param Context Where the player struck and where the HQs and the chain head are.
	 * @param Candidates Targets that can be reinforced.
	 * @param Personality The commander.
	 * @return Indices into Candidates, best first; ties broken by key so equal input gives equal output.
	 */
	RTS_SURVIVAL_API TArray<int32> SelectTargetIndices(const FWorldEnemyTargetContext& Context,
	                                                   const TArray<FWorldEnemyTurnPlace>& Candidates,
	                                                   const FWorldEnemyPersonality& Personality);

	/**
	 * @brief The piece types of a purchase: divisions by this commander's weights, then convoys.
	 * @param Purchase What was bought.
	 * @param AvailableDivisionTypes Types that can be spawned today; a weighted type missing here is skipped.
	 * @param Personality The commander.
	 * @param TurnSeed Seed of the enemy turn.
	 * @return One entry per piece; fewer when no division type can be spawned.
	 */
	RTS_SURVIVAL_API TArray<EWorldFieldDivisions> PlanPieceTypes(const FWorldEnemyReactionPurchase& Purchase,
	                                                             const TArray<EWorldFieldDivisions>& AvailableDivisionTypes,
	                                                             const FWorldEnemyPersonality& Personality,
	                                                             int32 TurnSeed);

	/** @return How many of the divisions of a turn go to besiege a player building; 0 without such a building. */
	RTS_SURVIVAL_API int32 GetSiegeDivisionCount(int32 DivisionCount, int32 PlayerBuildingCount,
	                                             const FWorldEnemyPersonality& Personality);

	/** @return Index of the personality a campaign seed plays against; INDEX_NONE for an empty list. */
	RTS_SURVIVAL_API int32 SelectPersonalityIndexForSeed(int32 CampaignSeed, int32 PersonalityCount);
}
