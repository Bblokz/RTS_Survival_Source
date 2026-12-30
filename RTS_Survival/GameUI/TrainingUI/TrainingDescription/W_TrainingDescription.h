// Copyright Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/TrainingItemState/TrainingWidgetState.h"
#include "SideDescriptionSlide.h"

#include "W_TrainingDescription.generated.h"

class UCanvasPanel;
class UCanvasPanelSlot;
class UImage;
class UPlayerResourceManager;
class URichTextBlock;
class UW_CostDisplay;
class UW_TacticalIconRows;
class UW_UnitDescriptionPanel;
class UTrainingMenuManager;
class UMainGameUI;


/**
 * Displays text and cost of the training option hovered.
 * Slides out beside the training menu, above the ActionUI, which stays visible. Do not use
 * SetTrainingDescriptionVisiblity but use UMainGameUI::SetBottomUIPanel to regulate which widget will be displayed.
 */

UCLASS()
class UW_TrainingDescription : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Sets the visibility of the training description widget.
	 * @param bVisible Determines if the widget is visible.
	 * @param TrainingWidgetState The training option to display.
	 */
	void SetTrainingDescriptionVisibility(const bool bVisible,
	                                      const FTrainingWidgetState& TrainingWidgetState = FTrainingWidgetState());

	/**
	 * @brief Takes the description out of the bottom panel and puts it between the training menu and the action UI; it
	 * grows upward from there. For locked options it moves left to leave the requirement panel visible.
	 * @param HudCanvas The main canvas, which holds the training menu.
	 * @param ActionBar The plate of the action UI, which the description stays above.
	 * @param TrainingBuildingColumn The left edge of the training menu.
	 * @param RequirementPanel Shows why an option is locked.
	 */
	void PlaceBesideTrainingMenu(UCanvasPanel* HudCanvas, const UWidget* ActionBar, const UWidget* TrainingBuildingColumn,
	                             const UWidget* RequirementPanel);

	void SetTrainingMenuManager(UTrainingMenuManager* TrainingMenuManager);
	void SetResourceManager(TWeakObjectPtr<UPlayerResourceManager> PlayerResourceManager);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** @brief Sets up the description widget of the training option.
	 * @note Do not call, only called by OnUpdateForWidgetState*/
	UFUNCTION(BlueprintImplementableEvent, NotBlueprintable, Category="DisplayTrainingDescription")
	void OnShowTrainingDescription(const FTrainingWidgetState& TrainingOption);

	UFUNCTION(BlueprintCallable, Category="Time")
	FText GetTrainingTimeDisplay(const FTrainingOption TrainingOption, const float TimeToTrain) const;


	UPROPERTY(meta=(BindWidget, AllowPrivateAccess = "true"))
	UW_CostDisplay* CostDisplay;

	// Weapons, stats, abilities and effects. The text of DT_TrainingOptions only shows for what it knows nothing about.
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UW_UnitDescriptionPanel> DescriptionPanel;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UW_TacticalIconRows> TacticalIconRows;

	private:
	UPROPERTY(Transient)
	TObjectPtr<UTrainingMenuManager> M_TrainingMenuManager;

	bool GetIsValidTrainingMenuManager() const;
	bool GetIsValidCostDisplay()const;

	void UpdateCostDisplayForTrainingOption(const FTrainingOption& TrainingOption) const;

	/**
	 * @brief Fills the RichDropOff text block (under the title) for buildings that take harvester cargo and collapses
	 * it for every other option. Found by name, so widgets without the block skip the line.
	 */
	void UpdateDropOffLineForTrainingOption(const FTrainingOption& TrainingOption) const;

	/**
	 * @return The rich text naming the building's drop-off bays and the resources they take, e.g.
	 * "1x Drop-off (Radixite)" in the radixite colour; empty when the option is not a drop-off building.
	 */
	static FText GetDropOffLineText(const FTrainingOption& TrainingOption);

	/**
	 * @brief Updates the description to match the state. Also updates the cost.
	 * @param TrainingWidgetState Defines the UI state of the training option.
	 * @post The CostWidget is updated to match the cost of the training option.
	 * @post The description text is updated in blueprints.
	 */
	void OnUpdateForWidgetState(const FTrainingWidgetState& TrainingWidgetState);

	/** @brief Fills the description panel, or shows the Blueprint's text when the panel has nothing to show. */
	void UpdateDescriptionPanel(const FTrainingOption& TrainingOption) const;

	// The option of the current hover; None while closed. An update during a hover must not restart the weapons.
	FTrainingOption M_HoveredOption;

	FSideDescriptionSlide M_Slide;
	void ApplySlide();

	// Where the right edge of the description goes, from the right edge of the screen.
	struct FSidePlacement
	{
		bool bIsPlaced = false;
		float RightEdge = 0.f;
		float RightEdgeBesideRequirement = 0.f;
	};

	FSidePlacement M_SidePlacement;
	void MoveBesideOpenPanels(const bool bIsRequirementShown) const;

	

	UPROPERTY()
	TWeakObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;
	bool GetIsValidPlayerResourceManager() const;

};
