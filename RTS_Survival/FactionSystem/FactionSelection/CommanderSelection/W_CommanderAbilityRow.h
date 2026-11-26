// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CommanderSelectionData.h"
#include "CommanderSelectionLook.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionStyle.h"

#include "W_CommanderAbilityRow.generated.h"

class UBorder;
class UButton;
class UDataTable;
class UHorizontalBox;
class UImage;
class UOverlay;
class URichTextBlock;
class UTextBlock;
class UW_CommanderSelectionMenu;

/**
 * @brief One slot of the shown commander's kit on the commander selection screen: icon, title, steel tier tag and
 * description on a worn steel plate. The whole row is one button: hovering lights the plate with a cream outline and
 * the PREVIEW lamp, clicking opens the ability preview in the desert. Created by UW_CommanderSelectionMenu, which
 * calls SetupRow right after creating it.
 */
UCLASS()
class RTS_SURVIVAL_API UW_CommanderAbilityRow : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Fills the row; an ability without a template shows a question mark and a grey tier tag, and has no
	 * preview.
	 * @param Menu Receives the click.
	 * @param SlotIndex Index of the slot in the shown commander's kit; also picks the row's plate variant.
	 * @param Style Fonts and the icon well of the selection screens.
	 * @param Look The worn row plates, tier tags and lamp.
	 * @param RichTextStyle The <Style> tags the ability descriptions use; may be null.
	 * @param AbilitySlot The slot to show.
	 */
	void SetupRow(UW_CommanderSelectionMenu* Menu, const int32 SlotIndex, const FUnitVariantSelectionStyle& Style,
	              const FCommanderSelectionLook& Look, UDataTable* RichTextStyle,
	              const FCommanderSelectionAbilitySlot& AbilitySlot);

	/** The button of the row; the PIE drivers broadcast its click. */
	UButton* GetRowButton() const { return M_RowButton; }

	/** How far the hover look has faded in (0 idle, 1 fully lit); the test checks the row lights up. */
	float GetHoverAmount() const { return M_HoverRamp; }

	/** True when the row draws a baked worn plate rather than the dark fallback; the test checks every row has one. */
	bool GetHasWornPlate() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY()
	TWeakObjectPtr<UW_CommanderSelectionMenu> M_Menu;

	int32 M_SlotIndex = INDEX_NONE;
	bool bM_CanPreview = false;

	UPROPERTY()
	TObjectPtr<UButton> M_RowButton;

	UPROPERTY()
	TObjectPtr<UBorder> M_IconWell;

	UPROPERTY()
	TObjectPtr<UImage> M_Icon;

	// Shown in the well instead of the icon while the ability has no template.
	UPROPERTY()
	TObjectPtr<UTextBlock> M_MissingIconText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_TitleText;

	UPROPERTY()
	TObjectPtr<UBorder> M_TierBadge;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_TierText;

	UPROPERTY()
	TObjectPtr<URichTextBlock> M_DescriptionText;

	// Lamp and "PREVIEW" in the row's bottom right corner; they fade in while the row is hovered.
	UPROPERTY()
	TObjectPtr<UHorizontalBox> M_PreviewHint;

	UPROPERTY()
	TObjectPtr<UImage> M_PreviewLamp;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_PreviewHintText;

	float M_HoverRamp = 0.f;
	float M_SentHintOpacity = -1.f;

	void BuildWidgetTree();
	void BuildIconWell(UHorizontalBox* RowBox);
	void BuildTexts(UHorizontalBox* RowBox);
	UWidget* BuildTierBadge();
	UWidget* BuildPreviewHint();
	void ApplyIcon(const FCommanderSelectionAbilitySlot& AbilitySlot);
	void ApplyTexts(const FUnitVariantSelectionStyle& Style, UDataTable* RichTextStyle,
	                const FCommanderSelectionAbilitySlot& AbilitySlot);
	void ApplyTierBadge(const FUnitVariantSelectionStyle& Style, const FCommanderSelectionLook& Look,
	                    const FCommanderSelectionAbilitySlot& AbilitySlot);
	void ApplyPreviewHint(const FUnitVariantSelectionStyle& Style, const FCommanderSelectionLook& Look);
	void TickHover(const float DeltaSeconds);

	UFUNCTION()
	void OnRowClicked();

	bool GetIsValidDescriptionText() const;
};
