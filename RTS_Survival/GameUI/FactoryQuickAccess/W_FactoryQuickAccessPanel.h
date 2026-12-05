// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateTypes.h"
#include "W_FactoryQuickAccessPanel.generated.h"

class UTrainingMenuManager;
class UW_FactoryQuickAccessButton;
class UVerticalBox;
class UWrapBox;

/**
 * @brief Small panel under the minimap and resource panel with one button per expanded training building (HQ,
 * barracks, mechanical depot, light forge...), so the player reaches them while a unit without a training menu is
 * selected. It sits where the training menu opens and slides out from under the minimap panel like it; buttons of
 * building types the player has not expanded are hidden, and with none expanded the whole panel stays closed.
 * Builds its own widget tree, so it is placed in the HUD as is; UMainGameUI says when it is wanted.
 */
UCLASS()
class RTS_SURVIVAL_API UW_FactoryQuickAccessPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Makes one button per quick navigation building of the training layout; call once the HUD is set up. */
	void InitFactoryQuickAccessPanel(UTrainingMenuManager* TrainingMenuManager);

	/**
	 * @brief The panel opens when it is wanted and the player has an expanded training building.
	 * @param bIsWanted False while the training menu or a hover description takes the panel's place.
	 * @param bAnimate False to open or close at once, e.g. when the training menu slides into the same spot.
	 */
	void SetIsWanted(const bool bIsWanted, const bool bAnimate);

	bool GetShowsWhileNothingSelected() const { return bM_ShowWhileNothingSelected; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// The plate behind the panel; the training menu's plate, so the panel reads as its collapsed form.
	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Look",
		meta = (AllowedClasses = "/Script/Engine.MaterialInterface,/Script/Engine.Texture2D"))
	TObjectPtr<UObject> M_PanelPlate;

	// Plate art of the buttons in normal, hovered and pressed state; the training menu's quick navigation art.
	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Look",
		meta = (AllowedClasses = "/Script/Engine.MaterialInterface,/Script/Engine.Texture2D"))
	TObjectPtr<UObject> M_ButtonNormal;

	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Look",
		meta = (AllowedClasses = "/Script/Engine.MaterialInterface,/Script/Engine.Texture2D"))
	TObjectPtr<UObject> M_ButtonHovered;

	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Look",
		meta = (AllowedClasses = "/Script/Engine.MaterialInterface,/Script/Engine.Texture2D"))
	TObjectPtr<UObject> M_ButtonPressed;

	// Width of the panel in UI units; the minimap panel and training menu are 316 wide.
	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Layout", meta = (ClampMin = "60.0"))
	float M_PanelWidth = 316.f;

	// Space between the plate's edge and the buttons. The top part includes the strip that is tucked under the
	// minimap panel's rim.
	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Layout")
	FMargin M_PanelPadding = FMargin(22.f, 22.f, 14.f, 16.f);

	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Layout", meta = (ClampMin = "16.0"))
	float M_ButtonSize = 40.f;

	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Layout", meta = (ClampMin = "0.0"))
	float M_ButtonGap = 5.f;

	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Layout")
	FText M_HeaderText = NSLOCTEXT("FactoryQuickAccess", "Header", "BASE");

	// Also show the panel while nothing is selected, so the buildings are always one click away.
	UPROPERTY(EditAnywhere, Category = "Factory Quick Access|Behaviour")
	bool bM_ShowWhileNothingSelected = true;

private:
	UPROPERTY()
	TWeakObjectPtr<UTrainingMenuManager> M_TrainingMenuManager;
	bool GetIsValidTrainingMenuManager() const;

	UPROPERTY()
	TObjectPtr<UWrapBox> M_ButtonBox;
	bool GetIsValidButtonBox() const;

	UPROPERTY()
	TArray<TObjectPtr<UW_FactoryQuickAccessButton>> M_Buttons;

	FTimerHandle M_RefreshTimerHandle;

	// Open and close state; OpenAlpha runs from 0 (closed, collapsed) to 1 (fully attached under the minimap).
	struct FFactoryQuickAccessOpenState
	{
		bool bIsWanted = false;
		bool bHasAvailableBuilding = false;
		bool bIsOpen = false;
		float OpenAlpha = 0.f;
		bool bHasIdleTransform = true;
	};

	FFactoryQuickAccessOpenState M_OpenState;

	void BuildWidgetTree();
	void BuildHeaderRow(UVerticalBox& Layout);
	FButtonStyle MakeButtonStyle() const;
	FSlateBrush MakeSliceBrush(UObject* Resource, const FVector2D& SliceSize) const;
	void LoadMissingLookAssets();

	// Timer callback: refreshes the buttons and opens or closes the panel to match.
	UFUNCTION()
	void RefreshButtons();

	// Updates every button's count, training progress and visibility, and whether any building is available.
	void RefreshButtonStates();

	/** @return Whether this button's building type has just been expanded. */
	bool RefreshButton(UW_FactoryQuickAccessButton& Button) const;

	void UpdateOpenState(const bool bAnimate);
	void Open(const bool bAnimate);
	void Close(const bool bAnimate);
	void PlayButtonsAppearAnimation();
	void ApplyOpenAlpha();
};
