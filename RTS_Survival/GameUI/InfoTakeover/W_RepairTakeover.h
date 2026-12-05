// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "W_ClipInfoTakeover.h"

#include "W_RepairTakeover.generated.h"

/**
 * @brief The field manual on repairing vehicles with Scavengers: the steps with the Repair command button on the left,
 * a looping clip of two Scavenger squads repairing a damaged Panther on the right. Opened by
 * UInfoTakeoverSubsystem::QueueRepairTakeover from the Show Repair Takeover node (the Intro mission, after the
 * Scavengers parachute in beside the player's tanks).
 * @note Fill M_Style in the Blueprint child's class defaults (WBP_RepairTakeover copies the Dig In one).
 */
UCLASS()
class RTS_SURVIVAL_API UW_RepairTakeover : public UW_ClipInfoTakeover
{
	GENERATED_BODY()

public:
	UW_RepairTakeover(const FObjectInitializer& ObjectInitializer);

	/** Sets the texts and builds the body; call before OpenTakeover. */
	void SetupRepair();

	static FText GetRepairTitle();

	/** @return The steps in plain paragraphs, for the archive entry. */
	static FText GetRepairSummary();

protected:
	virtual TArray<FClipTakeoverFact> MakeFacts() const override;
	virtual FText GetClipCaption() const override;
	virtual bool GetShowsFactsLeftOfClip() const override { return true; }

	// The Repair button of the Scavengers' command card (Buttons_DataTableb's IdRepair row), shown beside the first
	// step so the player knows which button to look for.
	UPROPERTY(EditDefaultsOnly, Category = "Repair")
	TSoftObjectPtr<UTexture2D> M_RepairButtonIcon;
};
