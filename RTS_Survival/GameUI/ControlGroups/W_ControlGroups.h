// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "W_ControlGroups.generated.h"

class UHorizontalBox;
class UTextBlock;
class UW_ControlGroupImage;

/**
 * @brief The control group bar: the ten control group slots, the four quick select slots (F1-F4) in a row above them
 * and the match timer below the bar.
 * M_QuickSelectRow and M_MatchTimeText are optional bindings; the row's slots follow the order of EUnitQuickSelect.
 */
UCLASS(meta=(DisableNativeTick))
class UW_ControlGroups : public UUserWidget
{
	GENERATED_BODY()


public:
	UW_ControlGroups(const FObjectInitializer& ObjectInitializer);

	// Shows 05:09 below an hour and 1:05:09 from there on.
	static FText GetMatchTimeText(const int32 TotalSeconds);

	/**
	 * @brief Shows the group's most frequent unit and size on its slot; an empty group clears the slot.
	 * @param GroupIndex Control group index (0 = key 1).
	 * @param TrainingOption Most frequent unit of the group, None when the group is empty.
	 * @param UnitCount Number of units in the group.
	 */
	void UpdateMostFrequentUnitInGroup(const int32 GroupIndex, const FTrainingOption TrainingOption, const int32 UnitCount);

	// The group's hotkey just selected it: its slot flashes.
	void OnControlGroupRecalled(const int32 GroupIndex);


protected:
	/**
	 * @brief Registers the control group widget list and initializes their hotkey bindings.
	 * @param ControlGroupWidgets Control group widget list in slot order.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Init")
	void InitControlGroups(TArray<UW_ControlGroupImage*> ControlGroupWidgets);

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly)
	TObjectPtr<UHorizontalBox> M_QuickSelectRow;

	// Time since the player started the match; stands still while the game is paused.
	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly)
	TObjectPtr<UTextBlock> M_MatchTimeText;

	// Units whose icons the quick select slots show, in the order of EUnitQuickSelect.
	UPROPERTY(EditDefaultsOnly, Category = "ControlGroup|QuickSelect")
	TArray<FTrainingOption> M_QuickSelectIconUnits;

private:
	void InitQuickSelectSlots(ULocalPlayer* OwningLocalPlayer);

	UFUNCTION()
	void RefreshBar();

	void RefreshMatchTime();
	bool GetIsMatchRunning() const;

	UPROPERTY()
	TArray<TObjectPtr<UW_ControlGroupImage>> M_QuickSelectWidgets;

	FTimerHandle M_RefreshTimerHandle;

	// World time at which the player started the match.
	double M_MatchStartWorldSeconds = 0.0;

	// Whole seconds the timer shows; the text only changes with them.
	int32 M_ShownMatchSeconds = INDEX_NONE;

	UPROPERTY()
	TArray<TObjectPtr<UW_ControlGroupImage>> M_ControlGroupWidgets;
};
