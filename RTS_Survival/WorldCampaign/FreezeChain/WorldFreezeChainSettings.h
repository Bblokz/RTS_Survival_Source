// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WorldFreezeChainSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;

/**
 * @brief Numbers and looks of the freeze relay chain on the campaign map.
 * Project Settings > Game > World Campaign Freeze Chain, or [/Script/RTS_Survival.WorldFreezeChainSettings] in
 * DefaultGame.ini. Rules: WorldFreezeChainRules; design: WorldMapCampaignDesign.md, "Freeze relay chain".
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "World Campaign Freeze Chain"))
class RTS_SURVIVAL_API UWorldFreezeChainSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWorldFreezeChainSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	static const UWorldFreezeChainSettings* Get() { return GetDefault<UWorldFreezeChainSettings>(); }

	/** Off = no relays, no frost, no strike in missions; the freeze is a bare number again. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Chain")
	bool bEnableFreezeChain;

	/** Freeze points the enemy pays to rebuild a destroyed relay; about this many turns of freeze are won. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Chain", meta = (ClampMin = "0"))
	int32 RelayRebuildCost;

	/** A place this close to a frozen road lies in frozen ground: its mission gets the freeze strike. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Chain", meta = (ClampMin = "0"))
	float FrozenCorridorHalfWidth;

	// --- Strike in missions ---

	/** Strikes the Soviets get in a mission on frozen ground, before the freeze stages add more. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Mission Strike", meta = (ClampMin = "0"))
	int32 BaseStrikesOnFrozenGround;

	/** One more strike for every this many finished freeze stages; 0 adds none. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Mission Strike", meta = (ClampMin = "0"))
	int32 FreezeStagesPerExtraStrike;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Mission Strike", meta = (ClampMin = "0"))
	int32 MaxStrikesPerMission;

	// --- Look on the map ---

	/** The relay piece; without it the relays are not drawn, the frost still is. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Look")
	TSoftObjectPtr<UStaticMesh> RelayMesh;

	/** Shown in place of a relay the player destroyed, until it is rebuilt. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Look")
	TSoftObjectPtr<UStaticMesh> RelayWreckMesh;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0.01"))
	float RelayScale;

	/** A relay stands this far beside the road, halfway between two places. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0"))
	float RelaySideOffset;

	/** Frozen ground along a road; without it no frost is drawn. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Look")
	TSoftObjectPtr<UMaterialInterface> FrostRoadMaterial;

	/** Width of the frozen band drawn along a road. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "1"))
	float FrostRoadWidth;

	/** Height of the frost above the ground: over the country fill (6), under the road (8). */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Look")
	float FrostRoadZOffset;

	/** @return Strikes for a mission on frozen ground at this freeze stage. */
	int32 GetStrikeCountOnFrozenGround(int32 FreezeStage) const;
};
