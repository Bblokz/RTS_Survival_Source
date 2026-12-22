// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SkirmishSetupTypes.h"

#include "SkirmishMapDefinition.generated.h"

class ASkirmishEnemyController;
class UTexture2D;

/**
 * @brief One skirmish map as the skirmish lobby offers it: the level, its preview picture and its start positions.
 * Lives in the map's own data folder (per-map data asset rule). The number of start positions is the number of
 * players the map takes (capped at RTSPlayers::MaxPlayers); the lobby offers teams once a map has three or more.
 * List it in DA_SkirmishMaps to show it in the lobby.
 */
UCLASS(BlueprintType)
class USkirmishMapDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	TSoftObjectPtr<UWorld> Map;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish", meta = (MultiLine = true))
	FText Description;

	// Top-down picture of the map, north up. Start markers are drawn on it from PreviewWorldBounds.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish|Preview")
	TSoftObjectPtr<UTexture2D> PreviewImage;

	// World X/Y the preview picture covers: Min = (south X, west Y), Max = (north X, east Y). +X is up in the picture.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish|Preview")
	FVector2D PreviewWorldMin = FVector2D(-33000.0, -33000.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish|Preview")
	FVector2D PreviewWorldMax = FVector2D(33000.0, 33000.0);

	// One per player the map takes; the order is the lobby's default order (slot 1 starts at position 1).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	TArray<FSkirmishStartPosition> StartPositions;

	// Class spawned for every AI player; empty = the class of a controller placed on the map, else the C++ class.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	TSoftClassPtr<ASkirmishEnemyController> AIControllerClass;

	/**
	 * @return Whether the lobby's AI players play here and the skirmish rules decide the match. False on maps that bring
	 * their own enemy and their own victory (mission maps of the world builder).
	 */
	virtual bool GetUsesSkirmishAI() const { return true; }

	/** @return Players the map takes: its start positions, at most RTSPlayers::MaxPlayers. */
	UFUNCTION(BlueprintPure, Category = "Skirmish")
	int32 GetMaxPlayers() const;

	/** @return True once the map takes three or more players (teams make sense). */
	UFUNCTION(BlueprintPure, Category = "Skirmish")
	bool GetSupportsTeams() const { return GetMaxPlayers() > 2; }

	/**
	 * @brief Where a world location lies on the preview picture.
	 * @return 0..1 from the left (west) and from the top (north) edge.
	 */
	UFUNCTION(BlueprintPure, Category = "Skirmish|Preview")
	FVector2D WorldToPreviewUV(const FVector& WorldLocation) const;

	/** @return The default lobby: you on position 1, AI opponents (Soviet, Balanced) on the others, no teams. */
	FSkirmishMatchSetup MakeDefaultSetup() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/** @brief The maps the skirmish lobby lists, in order. One asset: /Game/RTS_Survival/Skirmish/DA_SkirmishMaps. */
UCLASS(BlueprintType)
class USkirmishMapCatalog : public UDataAsset
{
	GENERATED_BODY()

public:
	// Hard references so the cooker packs every listed definition (and through it the soft-referenced level).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skirmish")
	TArray<TObjectPtr<USkirmishMapDefinition>> Maps;
};
