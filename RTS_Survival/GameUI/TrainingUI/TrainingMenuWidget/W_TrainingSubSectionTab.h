// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "W_TrainingSubSectionTab.generated.h"

class UButton;
class UTextBlock;
class UTrainingMenuManager;

/**
 * @brief One tab above the training items; the training menu places up to three of them in a row and
 * the player clicks one to see the training items of that sub section.
 */
UCLASS(meta=(DisableNativeTick))
class UW_TrainingSubSectionTab : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitSubSectionTab(UTrainingMenuManager* TrainingMenuManager, const int32 SubSectionIndex);

	/**
	 * @param DisplayName The name of the sub section.
	 * @param QueuedCount How many units of this sub section are in the training queue; zero hides the count.
	 * @param bIsSelected Whether the training items of this sub section are the ones on screen.
	 */
	void UpdateSubSectionTab(const FText& DisplayName, const int32 QueuedCount, const bool bIsSelected);

	/** @brief Draws the tutorial's gold pulse on the tab while an option it asks for waits behind it. */
	void SetHiddenOptions(const TArray<FTrainingOption>& HiddenOptions) { M_HiddenOptions = HiddenOptions; }

protected:
	virtual void NativeOnInitialized() override;
	// True while the tutorial wants the player to press this widget's button.
	bool GetIsTutorialHighlighted() const;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	                          const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	                          int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	TObjectPtr<UButton> M_TabButton;

	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	TObjectPtr<UTextBlock> M_TabText;

	// Shows how many units of the sub section are queued; a tab without it only shows its name.
	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly)
	TObjectPtr<UTextBlock> M_TabCountText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sub Section Tab")
	FLinearColor SelectedButtonColor = FLinearColor(0.75f, 0.55f, 0.15f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sub Section Tab")
	FLinearColor UnselectedButtonColor = FLinearColor(0.12f, 0.12f, 0.12f, 0.85f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sub Section Tab")
	FLinearColor SelectedTextColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sub Section Tab")
	FLinearColor UnselectedTextColor = FLinearColor(0.65f, 0.65f, 0.65f, 1.0f);

private:
	UPROPERTY()
	TWeakObjectPtr<UTrainingMenuManager> M_TrainingMenuManager;
	bool GetIsValidTrainingMenuManager() const;

	int32 M_SubSectionIndex = INDEX_NONE;

	TArray<FTrainingOption> M_HiddenOptions;

	UFUNCTION()
	void OnTabClicked();
};
