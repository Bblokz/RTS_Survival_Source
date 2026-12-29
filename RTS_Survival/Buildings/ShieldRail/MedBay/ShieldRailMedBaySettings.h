// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ShieldRailMedBaySettings.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;

/**
 * @brief The med bay "Folding hood" of a Shield rail HQ. First values that the owner has not looked at yet.
 * Project Settings > RTS Shield Rail Med Bay.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Med Bay"))
class RTS_SURVIVAL_API UShieldRailMedBaySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailMedBaySettings();

	/** @return Every asset of the bay, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;

	// For every soldier, once the hood is down.
	UPROPERTY(Config, EditAnywhere, Category = "Healing (unreviewed)", meta = (ClampMin = "0.1"))
	float HealPerSecondPerSoldier = 12.f;

	// Hurt squads that stand still this near go in by themselves. 0 turns that off.
	UPROPERTY(Config, EditAnywhere, Category = "Healing (unreviewed)", meta = (ClampMin = "0"))
	float SearchMetres = 16.f;

	// By themselves only with a soldier below this share of his health.
	UPROPERTY(Config, EditAnywhere, Category = "Healing (unreviewed)", meta = (ClampMin = "0", ClampMax = "1"))
	float SearchHealthShare = 0.9f;

	// A squad that is not on its places after so long is given up.
	UPROPERTY(Config, EditAnywhere, Category = "Healing (unreviewed)", meta = (ClampMin = "5"))
	float LongestWalkSeconds = 60.f;

	UPROPERTY(Config, EditAnywhere, Category = "Wreck (unreviewed)", meta = (ClampMin = "0"))
	float WreckSeconds = 30.f;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Base;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Rib;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Bow;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Rope;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Glow;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Lamp;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Signal;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TArray<TSoftObjectPtr<UStaticMesh>> Medics;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Wreck;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> Canvas;

	// The canvas with the lamps on behind it.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> CanvasLit;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> GlowOn;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> GlowOff;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> LampOn;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> LampOff;

	// On the hinges: free, and at work.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> SignalFree;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> SignalWork;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UNiagaraSystem> Smoke;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<USoundBase> HoodSound;
};
