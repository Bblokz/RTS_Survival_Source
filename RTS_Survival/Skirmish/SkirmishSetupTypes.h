// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"

#include "SkirmishSetupTypes.generated.h"

class USkirmishMapDefinition;
enum class EMiniMapStartDirection : uint8;

/** @brief Who sits in a lobby slot. */
UENUM(BlueprintType)
enum class ESkirmishSlotOccupant : uint8
{
	// Nobody plays from this slot; its start position stays empty.
	Closed,
	// The one human player (always game player 1).
	Human,
	// A skirmish AI (ASkirmishEnemyController).
	AI
};

/** @brief The army an AI slot plays. */
UENUM(BlueprintType)
enum class ESkirmishAIFaction : uint8
{
	// Soviet base builder: construction yard, refineries, trench lines. Director of Shield: the base unit classes.
	Soviet,
	// The Soviet base builder under the Director of Forge: same AI, but every unit with a Forge override in the
	// enemy director unit overrides asset spawns as that Forge class.
	SovietForge,
	// German Strike Division: nomadic HQ and trucks that deploy into buildings.
	StrikeDivision,
	// Director of Shield with its base on rails: regions of concrete joined by track, no ring walls.
	SovietShieldRails,
	// Picked when the match starts. Keep last: the lobby lists and clamps the values up to this one.
	Random
};

/** @brief A place a player can start from on a skirmish map (its HQ goes here). */
USTRUCT(BlueprintType)
struct FSkirmishStartPosition
{
	GENERATED_BODY()

	// Shown in the lobby and on the preview marker tooltip ("South court").
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	FText DisplayName;

	// World location of the HQ; the AI controller and the human spawn center go here. Z is traced to the ground.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	FVector Location = FVector::ZeroVector;

	// Facing of the AI base anchor (0 = looks along +X, north on the skirmish maps).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	float Yaw = 0.f;

	// Minimap rotation for a human starting here; None keeps what the map's player start actor says.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	// (0 = EMiniMapStartDirection::None; the full enum header holds a static function, so it is not included here.)
	EMiniMapStartDirection MiniMapDirection = static_cast<EMiniMapStartDirection>(0);

	// Team the lobby proposes for this position on a team map (1 = A, 2 = B...); 0 = no team (free for all).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish", meta = (ClampMin = "0", ClampMax = "4"))
	int32 DefaultTeam = 0;
};

/** @brief One lobby row as the player set it up. */
USTRUCT(BlueprintType)
struct FSkirmishSlotSetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	ESkirmishSlotOccupant Occupant = ESkirmishSlotOccupant::Closed;

	// AI slots only.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	ESkirmishAIFaction AIFaction = ESkirmishAIFaction::Soviet;

	// The human slot only: a Shield rail base instead of a German army, which is picked on the next screen.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	bool bHumanUsesShieldRails = false;

	// AI slots only.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;

	// AI slots only.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	ESkirmishBuildFocus BuildFocus = ESkirmishBuildFocus::Normal;

	// 0 = no team (fights everyone); 1..MaxPlayers = team letter A, B, C, D. Slots sharing a team are allied.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	int32 Team = 0;

	// Index into the map definition's StartPositions; INDEX_NONE = random free position at match start.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	int32 StartPosition = INDEX_NONE;

	bool GetIsOccupied() const { return Occupant != ESkirmishSlotOccupant::Closed; }
};

/** @brief One player of a resolved match: game player number, start position and team all fixed. */
USTRUCT(BlueprintType)
struct FSkirmishResolvedPlayer
{
	GENERATED_BODY()

	// Game player number: 1 is the human, AI players count up from 2 in lobby order.
	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	int32 Player = INDEX_NONE;

	// Lobby row this player came from.
	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	int32 StartPosition = INDEX_NONE;

	// Relation team handed to FRTSPlayers::SetPlayerTeam (players without a lobby team get one of their own).
	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	int32 RelationTeam = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	bool bIsHuman = false;

	// AI only; Random is already rolled here.
	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	bool bStrikeDivision = false;

	// Soviet AI only (Shield for the Strike Division); Random is already rolled here.
	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	EEnemyDirector EnemyDirector = EEnemyDirector::DirectorOfShield;

	// Builds its base on rails: a Soviet AI, or the human.
	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	bool bUsesShieldRails = false;

	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;

	UPROPERTY(BlueprintReadOnly, Category = "Skirmish")
	ESkirmishBuildFocus BuildFocus = ESkirmishBuildFocus::Normal;
};

/**
 * @brief Everything the skirmish lobby decided: the map and one row per start position of that map. Kept on the game
 * instance while travelling through faction selection; USkirmishMatchSubsystem applies it when the map loads.
 * Written for any player count (1v1, 1v1v1, 1v1v1v1, 2v2, 1v2...): only the map definition limits the rows.
 */
USTRUCT(BlueprintType)
struct FSkirmishMatchSetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	TSoftObjectPtr<USkirmishMapDefinition> MapDefinition;

	// Long package name of the level, for matching the loaded world without loading the definition.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	FString MapPackageName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	TArray<FSkirmishSlotSetup> Slots;

	// Rolls random start positions and random AI factions; kept so a restart gives the same layout.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish")
	int32 RandomSeed = 0;

	/**
	 * @brief Checks the rows against a map and turns them into players.
	 * @param NumStartPositions Start positions the map has.
	 * @param OutPlayers The human first, then the AI players in lobby order.
	 * @param OutError Why the setup cannot start (shown in the lobby); empty on success.
	 * @return True when the match can start.
	 */
	bool Resolve(int32 NumStartPositions, TArray<FSkirmishResolvedPlayer>& OutPlayers, FText& OutError) const;

	/** @return "1v1", "1v1v1", "2v2", "1v2"...: the sides by size, the human's side first. Empty when unresolvable. */
	static FText GetMatchLabel(const TArray<FSkirmishResolvedPlayer>& Players);

	int32 GetOccupiedSlotCount() const;
	int32 GetHumanSlotIndex() const;
};

namespace SkirmishSetup
{
	// Relation teams for players without a lobby team start here, so they never collide with lobby teams 1..4.
	inline constexpr int32 SoloRelationTeamBase = 100;

	/** @return "A".."D" for lobby teams 1..4, "-" for no team. */
	RTS_SURVIVAL_API FText GetTeamName(int32 Team);
	RTS_SURVIVAL_API FText GetPersonalityName(ESkirmishPersonality Personality);
	RTS_SURVIVAL_API FText GetPersonalityDescription(ESkirmishPersonality Personality);
	RTS_SURVIVAL_API FText GetBuildFocusName(ESkirmishBuildFocus Focus);
	RTS_SURVIVAL_API FText GetBuildFocusDescription(ESkirmishBuildFocus Focus);
	RTS_SURVIVAL_API FText GetAIFactionName(ESkirmishAIFaction Faction);
	RTS_SURVIVAL_API FText GetAIFactionDescription(ESkirmishAIFaction Faction);
	RTS_SURVIVAL_API FText GetHumanSideName(bool bUsesShieldRails);
	RTS_SURVIVAL_API FText GetHumanSideDescription(bool bUsesShieldRails);
	/** @brief Sets the army of an AI player; rolls Random with the stream. */
	void ResolveAIFaction(ESkirmishAIFaction Faction, FRandomStream& Random, FSkirmishResolvedPlayer& OutPlayer);
	RTS_SURVIVAL_API FText GetOccupantName(ESkirmishSlotOccupant Occupant);
	/** Lobby colour of a row; the same colour marks its start position on the preview. */
	RTS_SURVIVAL_API FLinearColor GetSlotColor(int32 SlotIndex);
}
