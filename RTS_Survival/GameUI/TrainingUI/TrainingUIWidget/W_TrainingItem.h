// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/TrainingItemState/TrainingWidgetState.h"
#include "W_TrainingItem.generated.h"

class UBorder;
class UImage;
class UScaleBox;
class USlateBrushAsset;
class UTexture2D;
class UW_CoolDownItem;
class UTrainingMenuManager;

/**
 * @brief The hold / shortage marker the training item builds over its own content at runtime, so the Blueprint
 * layout needs no change: a veil that dims the icon and a plate with a label that scales down to fit the tile.
 */
USTRUCT()
struct FTrainingItemQueueStatusWidgets
{
	GENERATED_BODY()

	// Dims the icon while the option is on hold; clear while it is short of resources.
	UPROPERTY()
	TObjectPtr<UImage> Veil = nullptr;

	// Dark plate behind the label; centred for a hold, along the top for a shortage.
	UPROPERTY()
	TObjectPtr<UBorder> Plate = nullptr;

	// Shrinks the label when it is wider than the tile, so it never clips.
	UPROPERTY()
	TObjectPtr<UScaleBox> LabelScaleBox = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Label = nullptr;

	// Set once the widgets were built and wrapped around the item's content.
	bool bIsBuilt = false;
};


/**
 * @brief Displays a training queue item and keeps its cooldown clock synced with queue state.
 */
UCLASS(meta=(DisableNativeTick))
class UW_TrainingItem : public UUserWidget
{
	GENERATED_BODY()

public:
	UW_TrainingItem(const FObjectInitializer& ObjectInitializer);

	void InitW_TrainingItem(UTrainingMenuManager* TrainingUIManager, int32 IndexInScrollBar);

	/**
	 * @brief Propagates the training item state to the blueprint widget.
	 */
	void UpdateTrainingItem(const FTrainingWidgetState& TrainingItemState);
	void SetTrainingButtonRenderOpacity(const float NewRenderOpacity);

	/**
	 * @brief Called when the trainer finished an item and the count needs to be adjusted.
	 * @param NewCount The count to display on this widget.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "TrainingItem")
	void OnUpdateCountItem(const int NewCount);

	/**
	 * @brief Starts the cooldown clock from the active training queue state.
	 * @param SecondsLeft Seconds left for the active queue item, to a fraction of a second.
	 * @param TotalTrainingTime Total training duration used by the cooldown material.
	 * @param bIsPaused Whether the clock should initialize paused.
	 */
	void StartClock(
		const float SecondsLeft,
		const int32 TotalTrainingTime,
		const bool bIsPaused = false);

	/**
	 * @brief Stops the cooldown clock and restores the item icon to ready state.
	 */
	void StopClock();

	/**
	 * @brief Sets the cooldown clock to a paused state.
	 * @param bPause If true, pauses the clock; if false, resumes it from the same visual progress.
	*/
	void SetClockPaused(const bool bPause);

	/**
	 * @brief Shows at once that this option is on hold, or which resource stalls it, without a full menu refresh.
	 * @param NewQueueStatus The status to show.
	 * @param ShortResource The missing resource for QS_ShortOfResources; ignored otherwise.
	 */
	void SetQueueStatus(const ETrainingItemQueueStatus NewQueueStatus, const ERTSResourceType ShortResource);

	FTrainingWidgetState GetTrainingItemState() const { return M_TrainingItemState; }

	/** @return The seconds left the cooldown clock shows right now (paused clocks included); 0 without a clock. */
	float GetClockSecondsLeftShown() const;

protected:
	virtual void NativeOnInitialized() override;
	// True while the tutorial wants the player to press this widget's button.
	bool GetIsTutorialHighlighted() const;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	                          const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	                          int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TrainingItem")
	void OnClickedTrainingItem(const bool bIsLeftClick);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TrainingItem")
	void OnHoverTrainingItem(const bool bIsHovering);
	
	// Called after OnUpdateTrainingItem in the blueprint has loaded the slate brush asset from the
	// data table.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TrainingItem")
	void OnObtainedSlateBrushFromTrainingTable(USlateBrushAsset* SlateBrushAsset);
	

	/**
	 * @brief Updates the widget with the provided state.
	 * @param TrainingItemState The state to update the widget with.
	 * @post Propagates state to blueprint.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "TrainingItem")
	void OnUpdateTrainingItem(const FTrainingWidgetState& TrainingItemState);

	// The size box that is the parent of all elements in this widget.
	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	USizeBox* M_TrainingItemSizeBox;

	// The button of this widget that is underneath the size box in the hierarchy.
	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	UButton* M_TrainingItemButton;
	
	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	UW_CoolDownItem* M_CoolDownItem;


private:
	UPROPERTY()
	UTrainingMenuManager* M_TrainingUIManager;

	// The index of the training item in the training item scrollbar.
	UPROPERTY()
	int32 M_Index;

	UPROPERTY()
	FTrainingWidgetState M_TrainingItemState;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> M_CooldownIconTexture;

	UPROPERTY(Transient)
	FTrainingItemQueueStatusWidgets M_QueueStatusWidgets;

	/** @return Whether the marker widgets exist; builds them over the size box content the first time (at init). */
	bool EnsureQueueStatusWidgets();
	void ApplyQueueStatus();
	void ApplyOnHoldLook();
	void ApplyWaitingLook();
	// ON HOLD and WAITING: an amber label on a plate across the middle of the icon.
	void ApplyMiddlePlateLook(const FText& LabelText, const FLinearColor& VeilColor);
	void ApplyShortOfResourcesLook(const ERTSResourceType ShortResource);
	static FText GetShortResourceLabel(const ERTSResourceType ShortResource);

	float M_ClockSecondsLeft = 0.f;
	int32 M_ClockTotalTrainingTime = 0;
	bool bM_HasActiveClockState = false;
	bool bM_IsClockPaused = false;

	void ResetCachedCooldownState();
	void ResetCooldownItemForMissingBrush();
	void ApplyCooldownItemFromCachedState();
	UTexture2D* GetIconTextureFromSlateBrushAsset(USlateBrushAsset* SlateBrushAsset) const;
	bool GetIsValidCoolDownItem() const;
	bool GetIsValidTrainingUIManager() const;
};
