// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "W_ClipInfoTakeover.h"

#include "W_CapturableBunkersTakeover.generated.h"

/**
 * @brief The field manual on capturing abandoned buildings and vehicles with infantry: a looping clip of a squad
 * entering the abandoned Flak 88 bunker (Berlin), the capture progress bar running and the bunker manned, next to the
 * owner's three steps (enter, progress bar, control). Opened by UInfoTakeoverSubsystem::QueueCapturableBunkersTakeover
 * from the Show Capturable Bunkers Takeover node.
 * @note Fill M_Style in the Blueprint child's class defaults (WBP_CapturableBunkersTakeover copies the Dig In one).
 */
UCLASS()
class RTS_SURVIVAL_API UW_CapturableBunkersTakeover : public UW_ClipInfoTakeover
{
	GENERATED_BODY()

public:
	UW_CapturableBunkersTakeover(const FObjectInitializer& ObjectInitializer);

	/** Sets the texts and builds the body; call before OpenTakeover. */
	void SetupCapturableBunkers();

	static FText GetCapturableBunkersTitle();

	/** @return The three steps in plain paragraphs, for the archive entry. */
	static FText GetCapturableBunkersSummary();

protected:
	virtual TArray<FClipTakeoverFact> MakeFacts() const override;
	virtual FText GetClipCaption() const override;
};
