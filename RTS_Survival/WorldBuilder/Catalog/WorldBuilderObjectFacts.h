// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * @brief What a player wants to know of an object before placing it, as bits of FWorldBuilderCatalogEntry::ObjectFacts.
 * Tools/WorldBuilder/wb_catalog_facts.py reads them from the Blueprints and uses the same numbers.
 */
enum class EWorldBuilderObjectFact : uint8
{
	None = 0,
	Destructible = 1 << 0,
	CrushedByLight = 1 << 1,
	CrushedByMedium = 1 << 2,
	CrushedByHeavy = 1 << 3,
	GivesCover = 1 << 4,
	SoundLoops = 1 << 5,
	SoundWhenDestroyed = 1 << 6,
	// The last bit of ObjectFacts.
	SoundWhenCrushed = 1 << 7
};
ENUM_CLASS_FLAGS(EWorldBuilderObjectFact);

namespace WorldBuilderObjectFacts
{
	/** Destructible, one tank and cover. */
	inline constexpr int32 MaxBadges = 3;
	/** Continuous, and destroyed or crushed. */
	inline constexpr int32 MaxSoundBadges = 2;

	/**
	 * @brief Everything that a class of tanks crushes is also crushed by the heavier classes.
	 * @return The bit of the lightest class that crushes the object, or None.
	 */
	EWorldBuilderObjectFact GetLightestCrusher(EWorldBuilderObjectFact Facts);
	/** @return The names of the icons for LoadIcon, from left to right; one tank stands for all classes that crush it. */
	TArray<const TCHAR*, TInlineAllocator<MaxBadges>> GetBadgeIcons(EWorldBuilderObjectFact Facts);
	/** @return As GetBadgeIcons, for the sounds; one icon stands for destroyed and crushed. */
	TArray<const TCHAR*, TInlineAllocator<MaxSoundBadges>> GetSoundIcons(EWorldBuilderObjectFact Facts);
	bool GetHasSound(EWorldBuilderObjectFact Facts);
	/** @return Whether a player who searches for this wants every object with a sound, such as "sound" or "audio". */
	bool GetIsSoundSearch(const FString& Search);
	/** @return The facts in words, one on each line; empty without facts. */
	FText GetText(EWorldBuilderObjectFact Facts);
}
