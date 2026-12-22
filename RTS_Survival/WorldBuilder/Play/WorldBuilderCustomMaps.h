// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "WorldBuilderCustomMaps.generated.h"

class UUserWidget;
struct FWorldBuilderMapHeader;

/** A custom map as the skirmish lobby sees it: made in memory from the header of the map file. */
UCLASS(Transient)
class UWorldBuilderMapDefinition : public USkirmishMapDefinition
{
	GENERATED_BODY()

public:
	FGuid MapId;
	// Save time of the file that the picture was made from.
	FDateTime SavedAt;
	// Skirmish, mission or co-op.
	EWorldBuilderMapType Type = EWorldBuilderMapType::Skirmish;

	virtual bool GetUsesSkirmishAI() const override { return Type == EWorldBuilderMapType::Skirmish; }

	// Keeps the preview picture loaded; the lobby only holds a soft reference.
	UPROPERTY()
	TObjectPtr<UTexture2D> PreviewTexture = nullptr;
};

/**
 * @brief Lists the player's custom maps in the skirmish lobby. USkirmishLauncher::GetSkirmishMaps appends them after the
 * maps of the game; the definitions live here because a started match refers to its map until it ends.
 */
UCLASS()
class UWorldBuilderCustomMaps : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Adds every saved map that passed the builder's map check. */
	static void AppendSkirmishMaps(TArray<USkirmishMapDefinition*>& Maps);

	/** Opens the skirmish lobby on top of the running level with this map chosen; null when that failed. */
	static UUserWidget* OpenLobby(const UObject* WorldContextObject, const FGuid& MapId);

	/** Fills the lobby's entry of a map from its file header; null when its landscape is unknown. */
	UWorldBuilderMapDefinition* UpdateDefinition(const FWorldBuilderMapHeader& Header);

private:
	static void FillStartPositions(const FWorldBuilderMapHeader& Header, UWorldBuilderMapDefinition& Definition);

	UPROPERTY()
	TMap<FGuid, TObjectPtr<UWorldBuilderMapDefinition>> M_Definitions;
};
