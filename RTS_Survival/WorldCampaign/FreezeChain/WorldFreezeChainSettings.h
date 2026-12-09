// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "WorldFreezeChainSettings.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;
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

	// --- Relay attack ---

	/** Squads that guard a relay when the player attacks it; they hold around the mortar. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Relay Attack")
	TArray<ESquadSubtype> RelayGarrisonSquads;

	/** Vehicles that guard a relay when the player attacks it. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Relay Attack")
	TArray<ETankSubtype> RelayGarrisonVehicles;

	/** Radius of the sphere around a relay on the map that takes the player's click. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Relay Attack", meta = (ClampMin = "1"))
	float RelayClickRadius;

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

	// --- Relays firing on the map (visual only) ---

	/** Off = the relays stand silent on the map; no rule changes. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	bool bShowRelayFire;

	/** Every this many seconds the working relays in sight fire a volley; 0 = only after an enemy turn. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0"))
	float RelayIdleVolleySeconds;

	/** Wait between two relays of one volley, the relay at the engine first. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0"))
	float RelayShotStaggerSeconds;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0.1"))
	float RelayShotFlightSeconds;

	/** Peak of the shell's arc as a share of the distance it flies. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0"))
	float RelayShotArcHeightFactor;

	/** Where the shell lands between the relay (0) and the next place toward the player's HQ (1). */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0", ClampMax = "1"))
	float RelayShotRoadAlpha;

	/** Moves the muzzle from the top middle of the relay piece, in the piece's own axes (X = its front). */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	FVector RelayMuzzleOffset;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	TSoftObjectPtr<UStaticMesh> RelayShellMesh;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0.01"))
	float RelayShellScale;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	TSoftObjectPtr<UNiagaraSystem> RelayMuzzleEffect;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0.001"))
	float RelayMuzzleEffectScale;

	/** The game's shell trail; takes the colour and width below. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	TSoftObjectPtr<UNiagaraSystem> RelayTrailEffect;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0.001"))
	float RelayTrailEffectScale;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0"))
	float RelayTrailWidth;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	FLinearColor RelayTrailColor;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	TSoftObjectPtr<UNiagaraSystem> RelayImpactEffect;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire", meta = (ClampMin = "0.001"))
	float RelayImpactEffectScale;

	/** Heard once per volley. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	TSoftObjectPtr<USoundBase> RelayLaunchSound;

	/** Heard once per volley. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Fire")
	TSoftObjectPtr<USoundBase> RelayImpactSound;

	/** @return Strikes for a mission on frozen ground at this freeze stage. */
	int32 GetStrikeCountOnFrozenGround(int32 FreezeStage) const;
};
