// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/WorldSubsystem.h"
#include "TrainingLayoutTypes.h"
#include "TrainingLayoutSubsystem.generated.h"

class UTrainingLayoutDataAsset;

/**
 * @brief Trainer components ask this for their sub sections and the training menu asks it for the quick
 * navigation buttons. It applies the player's sub faction and unit cards to the training layout data asset.
 */
UCLASS()
class UTrainingLayoutSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	bool BuildForSeat(uint8 Owner, ENomadicSubtype Building, TArray<FTrainingSubSectionState>& Output);
	static UTrainingLayoutSubsystem* Get(const UObject* WorldContextObject);

	/**
	 * @brief Builds what a building of the player can train right now; slots of units the player has not
	 * unlocked stay in place as empty slots so that the other units keep their position.
	 * @param Building The trainer building to build the sub sections for.
	 * @param OutSubSections The sub sections in tab order, with their flat option indices filled in.
	 * @return False when the layout has nothing for this building; the caller then keeps its own options.
	 */
	bool BuildSubSectionsForBuilding(const ENomadicSubtype Building, TArray<FTrainingSubSectionState>& OutSubSections);

	/** @return Whether the layout has tabs; every one of them is filled in with its flat option indices. */
	bool BuildSubSectionsOfLayout(
		const FTrainingLayoutBuilding& Layout, TArray<FTrainingSubSectionState>& OutSubSections);

	/**
	 * @brief The queue of a field defense builder (the supply crane) offers what the player's HQ offers in its tabs that
	 * hold only field defenses (Field Defenses and Barriers), so it follows layout edits and never offers a crane.
	 * @param OutSubSections Those tabs in HQ order, with their flat option indices filled in.
	 * @return False when the HQ layout has no such tab.
	 */
	bool BuildFieldDefenseSubSectionsOfHeadquarters(TArray<FTrainingSubSectionState>& OutSubSections);

	const TArray<FTrainingQuickNavEntry>& GetQuickNavEntries();

	/**
	 * @param QuickNavEntry The quick navigation entry to find the icon of.
	 * @param OutIconBrush The brush to show on the quick navigation button.
	 * @return False when neither the entry nor the training options table has an icon for the building.
	 */
	bool GetQuickNavIconBrush(const FTrainingQuickNavEntry& QuickNavEntry, FSlateBrush& OutIconBrush);

private:
	int32 M_LayoutOwner = INDEX_NONE;
	UPROPERTY()
	TObjectPtr<const UTrainingLayoutDataAsset> M_TrainingLayout;

	// Null when the layout could not be loaded; an error is reported once.
	const UTrainingLayoutDataAsset* GetTrainingLayout();

	// The training options of the training cards in the player profile. Only loaded when the layout does
	// not unlock everything, as reading the profile goes to disk.
	TSet<FTrainingOption> M_OptionsUnlockedByCards;
	bool bM_HasLoadedCardUnlocks = false;

	void LoadCardUnlocksIfNeeded();
	bool GetIsOptionUnlocked(const FTrainingOption& Option, const bool bBuildingRequiresUnitCards);

	bool GetIconBrushFromTrainingOptionTable(const FTrainingOption& Option, FSlateBrush& OutIconBrush);

	// The layout of the building for the player's sub faction; null when there is none or it has no sub sections.
	const FTrainingLayoutBuilding* FindPlayerBuildingLayout(const ENomadicSubtype Building);

	// Appends the tab with the options the player has unlocked; locked slots stay as empty slots.
	void AddSubSectionState(const FTrainingLayoutSubSection& LayoutSubSection, const bool bRequiresUnitCards,
	                        TArray<FTrainingSubSectionState>& InOutSubSections);

	/** @return Whether the tab has at least one option and every option in it is a field defense. */
	static bool GetHoldsOnlyFieldDefenses(const FTrainingLayoutSubSection& LayoutSubSection);
};
