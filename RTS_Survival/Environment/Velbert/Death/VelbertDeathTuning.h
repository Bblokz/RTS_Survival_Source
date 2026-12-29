// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "VelbertDeathTuning.generated.h"

class AWarsawGrainBloom;
class UMaterialInterface;

/** @brief All numbers of the fire baskets and their Purple Death. The rule itself: Docs/Environment/VelbertPurpleDeath.md. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UVelbertDeathTuning : public UDataAsset
{
	GENERATED_BODY()

public:
	// Knot and briars that stand up behind the front.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TSubclassOf<AWarsawGrainBloom> BloomClass;

	// Light in the vessels of the cover, and its own light in the shade. The growth's own look is 0.22 and 0.30.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0"))
	float CoverGlow = 0.02f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0"))
	float CoverShadeLight = 0.06f;

	// Brightness of the cover's own colour; its wet highlights stay. The growth's own look is 1.6. Plum-black by moonlight needs less.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0"))
	float CoverBrightness = 0.85f;

	// Skin that lies over all ground that hurts and sends harmless fingers past it. Empty: the growth keeps its own skin.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TObjectPtr<UMaterialInterface> CoverMaterial;

	// A full lie glows 100, the lit workshop 60: a basket has to outshine both.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Basket", meta = (ClampMin = "0"))
	int32 GlowWhenLit = 120;

	// Two flights and their salvo; then it is out and can be lit again.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Basket", meta = (ClampMin = "1"))
	float BurnSeconds = 220.f;

	// A salvo whose middle lies this close to the canister opens it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Basket", meta = (ClampMin = "0"))
	float SalvoRadiusCm = 3500.f;

	// From the torn canister to the first growth: the time to get out.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "0.1"))
	float WarnSeconds = 10.f;

	// Up to 18 m the ground plates are laid during the warning; a wider growth lays them in one frame.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "600"))
	float ReachCm = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "1"))
	float FrontCmPerSecond = 140.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "1"))
	float LifeSeconds = 120.f;

	// Direct hits of a Panzer IV.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fight", meta = (ClampMin = "1"))
	float BloomHits = 8.f;

	// Fire beats a plant. The same value as on Ger_Warschau.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fight", meta = (ClampMin = "1"))
	float FlameDamageFactor = 2.f;

	// Nobody fires at the growth by himself while an enemy of the player is this close to it; an order still counts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fight", meta = (ClampMin = "0"))
	float QuietRangeCm = 9500.f;
};
