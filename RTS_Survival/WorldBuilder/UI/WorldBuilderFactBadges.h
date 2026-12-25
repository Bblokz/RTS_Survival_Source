// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderObjectFacts.h"

class UTexture2D;
class UWidget;
struct FWorldBuilderParts;

/** The small signs on the pictures of the Objects panel. */
namespace WorldBuilderFactBadges
{
	/**
	 * @param LoadIcon Loads an icon of the builder by its name.
	 * @return The badges for the lower edge of a picture, the sounds in a row of their own, or null when there is nothing to show.
	 */
	UWidget* Make(const FWorldBuilderParts& Parts, EWorldBuilderObjectFact Facts, TFunctionRef<UTexture2D*(const TCHAR*)> LoadIcon);
	/** @return The name of the object with its facts under it. */
	FText GetTip(const FText& ObjectName, EWorldBuilderObjectFact Facts);
}
