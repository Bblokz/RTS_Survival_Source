// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "W_FactoryQuickAccessButton.generated.h"

class UButton;
class UImage;
class UOverlay;
class UProgressBar;
class UTextBlock;
class UTrainingMenuManager;

/**
 * @brief One building type in the factory quick access panel; made and placed by UW_FactoryQuickAccessPanel, which
 * calls InitFactoryButton once and UpdateBuildingState on every refresh. A click selects the player's first building
 * of the type (its training menu opens); a right click moves the camera to the next one without selecting it.
 */
UCLASS()
class RTS_SURVIVAL_API UW_FactoryQuickAccessButton : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Builds the button's widgets; call before the button is added to a panel.
	 * @param TrainingMenuManager Finds and selects the buildings of this type.
	 * @param Building The building type this button stands for.
	 * @param IconBrush The building's icon; null shows the building's initials instead.
	 * @param ButtonStyle The plate art of the button, shared with the training menu's quick navigation buttons.
	 * @param ButtonSize Edge length of the square button in UI units.
	 */
	void InitFactoryButton(UTrainingMenuManager* TrainingMenuManager, const ENomadicSubtype Building,
	                       const FSlateBrush* IconBrush, const FButtonStyle& ButtonStyle, const float ButtonSize);

	/**
	 * @param BuildingCount How many expanded buildings of this type the player has; 0 collapses the button.
	 * @param bIsTraining Whether any of them is training.
	 * @param TrainingProgress Progress (0-1) of the furthest training among them; ignored when not training.
	 */
	void UpdateBuildingState(const int32 BuildingCount, const bool bIsTraining, const float TrainingProgress);

	/**
	 * @brief Pops the button in: it grows from small to full size while fading in.
	 * @param DelaySeconds Wait before the pop starts, so a row of buttons appears one after the other.
	 * @param bFlash Also pulses a gold glow over the button, used when a building of this type was just expanded.
	 */
	void PlayAppearAnimation(const float DelaySeconds, const bool bFlash);

	bool GetIsAvailable() const { return M_BuildingCount > 0; }
	ENomadicSubtype GetBuilding() const { return M_Building; }

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
	UPROPERTY()
	TWeakObjectPtr<UTrainingMenuManager> M_TrainingMenuManager;
	bool GetIsValidTrainingMenuManager() const;

	UPROPERTY()
	TObjectPtr<UButton> M_Button;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_CountText;
	bool GetIsValidCountText() const;

	// Thin strip along the bottom of the button that fills while one of the buildings trains.
	UPROPERTY()
	TObjectPtr<UProgressBar> M_TrainingProgressBar;
	bool GetIsValidTrainingProgressBar() const;

	// Gold glow over the whole button; its opacity follows M_AnimationState.FlashAlpha.
	UPROPERTY()
	TObjectPtr<UImage> M_FlashImage;
	bool GetIsValidFlashImage() const;

	ENomadicSubtype M_Building = ENomadicSubtype::Nomadic_None;
	int32 M_BuildingCount = 0;

	// The building count the tooltip text was made for; INDEX_NONE until the first update.
	int32 M_TooltipBuildingCount = INDEX_NONE;

	// Position in the building list for the next right click, so repeated right clicks visit every building.
	int32 M_CameraCycleIndex = 0;

	// The appear, hover and flash animations; the render transform goes back to identity once all are done.
	struct FFactoryButtonAnimationState
	{
		float AppearDelayRemaining = 0.f;
		float AppearElapsed = 0.f;
		bool bIsAppearing = false;
		float HoverAlpha = 0.f;
		bool bIsHovered = false;
		float FlashElapsed = 0.f;
		bool bIsFlashing = false;
		bool bHasIdleTransform = true;
	};

	FFactoryButtonAnimationState M_AnimationState;

	void BuildWidgetTree(const FSlateBrush* IconBrush, const FButtonStyle& ButtonStyle, const float ButtonSize);
	void BuildIcon(UOverlay& Overlay, const FSlateBrush* IconBrush);
	void BuildTrainingProgressBar(UOverlay& Overlay);
	void BuildCountText(UOverlay& Overlay);
	void BuildFlashImage(UOverlay& Overlay);

	void TickAppearAnimation(const float DeltaTime, float& OutScale, float& OutOpacity);
	void TickHoverAnimation(const float DeltaTime);
	void TickFlashAnimation(const float DeltaTime);
	void ApplyAnimatedTransform(const float AppearScale, const float AppearOpacity);

	void UpdateTooltip();

	UFUNCTION()
	void OnButtonClicked();

	void FocusCameraOnNextBuilding();

	static FString GetBuildingInitials(const FString& BuildingDisplayName);
};
