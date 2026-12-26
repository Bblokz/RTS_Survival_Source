// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

#include "WorldBuilderShownTimer.generated.h"

/** A timer of the triggers as the players see it; the host of a co-op match sends these to both PCs. */
USTRUCT()
struct FWorldBuilderShownTimer
{
	GENERATED_BODY()

	// FWorldBuilderVariable::Id.
	UPROPERTY()
	int32 Id = INDEX_NONE;

	// With the values of variables in it.
	UPROPERTY()
	FString Title;

	// What the clock says: left or passed.
	UPROPERTY()
	int32 Seconds = 0;

	/** Strings are equal without looking at capitals, but the players see the difference. */
	bool operator==(const FWorldBuilderShownTimer& Other) const
	{
		return Id == Other.Id && Seconds == Other.Seconds && Title.Equals(Other.Title, ESearchCase::CaseSensitive);
	}
};
