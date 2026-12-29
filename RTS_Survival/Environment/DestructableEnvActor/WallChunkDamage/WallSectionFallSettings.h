// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "WallSectionFallSettings.generated.h"

class URuinFallSettings;

/**
 * Parts of the wall that lose their hold come off as large pieces of the wall itself, with the dust and sounds of the ruins
 * that fall in sections (RuinSections/). Field mode only. Docs/Environment/WallChunkDamage.md "Sections that fall".
 */
USTRUCT(BlueprintType)
struct FWallSectionFallSettings
{
	GENERATED_BODY()

	// Dust, sounds and rubble. Empty: nothing falls as pieces and no wall comes down for a lost span (the old behaviour).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections")
	TObjectPtr<URuinFallSettings> Look;

	// Smaller parts only throw the wall's debris, m2 of wall.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections", meta=(ClampMin="0.1"))
	float MinArea = 1.2f;

	// Wall over an opening holds on until this much of it has lost its support, m2: damage adds up, then a whole section goes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections", meta=(ClampMin="0.1"))
	float MinSpanArea = 3.f;

	// Wall over an opening comes down inside the cone it cannot carry: height of that cone = half the opening / this.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections", meta=(ClampMin="0.05", ClampMax="1.0"))
	float SpanSpread = 0.5f;

	// A pier between two openings narrower than this carries nothing, cm.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections", meta=(ClampMin="0.0"))
	float MinPierWidth = 60.f;

	// About the size of one falling piece, m2.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections", meta=(ClampMin="0.3"))
	float PieceArea = 1.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections", meta=(ClampMin="1", ClampMax="16"))
	int32 MaxPieces = 14;

	// When the wall dies, this share of its height topples from the top; the rest goes the owner's own way (sinks).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|Sections", meta=(ClampMin="0.0", ClampMax="0.95"))
	float DeathFallShare = 0.4f;
};
