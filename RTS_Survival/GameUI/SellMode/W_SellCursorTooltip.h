// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "W_SellCursorTooltip.generated.h"

class UBorder;
class UHorizontalBox;
class UImage;
class URichTextBlock;
class USizeBox;
class UTextBlock;
class UVerticalBox;
struct FRTSSellQuote;

/** One key hint of the sell tooltip: the key caps pressed together and what they do. */
struct FSellTooltipKeyHint
{
	TArray<FText> Keys;
	FText Action;
};

/**
 * @brief The small plate that follows the cursor while the sell mode is active: what the hovered structure sells
 * for, what the sale costs on top (storage, training) or why it cannot be sold, and the mouse buttons that act.
 * Builds its own tree from the HUD's plates (SellModeUIStyle); never takes a click.
 */
UCLASS()
class RTS_SURVIVAL_API UW_SellCursorTooltip : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Shown when the cursor is over nothing that can be sold: the mode is on and what it does. */
	void ShowIdle();

	/** @param Quote The hovered player structure; sellable or refused. */
	void ShowQuote(const FRTSSellQuote& Quote);

	void HideTooltip();

	/**
	 * @brief Puts the plate beside the cursor, flipped to the other side near a viewport edge.
	 * @param MouseViewportPixels The mouse in viewport pixels (APlayerController::GetMousePosition).
	 */
	void PositionAtCursor(const FVector2D& MouseViewportPixels);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, const float InDeltaTime) override;

private:
	UPROPERTY()
	TObjectPtr<UTextBlock> M_TitleText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_NameText;

	UPROPERTY()
	TObjectPtr<UImage> M_RefundGroove;

	UPROPERTY()
	TObjectPtr<URichTextBlock> M_RefundText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_DetailText;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_WarningsBox;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_HintsBox;

	// The plate's width limits; the idle badge drops the minimum so it stays a small tag at the cursor.
	UPROPERTY()
	TObjectPtr<USizeBox> M_RootSize;

	// Hidden on the idle badge, which has no name or refund above its hint.
	UPROPERTY()
	TObjectPtr<UImage> M_HintsGroove;

	bool bM_IsShown = false;

	bool GetIsValidBuiltParts() const;
	void SetIdleLayout(const bool bIdle) const;
	float M_FadeAlpha = 0.f;
	// Key of the hints row now built, so it is only rebuilt when the hints change.
	FString M_HintsSignature;
	// Same for the warning lines: the tooltip is refreshed every frame while it follows the cursor.
	FString M_WarningsSignature;

	void BuildWidgetTree();
	UVerticalBox* BuildPlate();
	void BuildHeader(UVerticalBox& Content);
	void BuildRefund(UVerticalBox& Content);
	UImage* AddGroove(UVerticalBox& Content);

	void ShowTooltip();
	void SetRefundVisible(const bool bVisible) const;
	void SetWarnings(const TArray<FText>& Warnings);
	void SetKeyHints(const TArray<FSellTooltipKeyHint>& KeyHints);
	UHorizontalBox* MakeKeyHint(const FSellTooltipKeyHint& KeyHint);
	UBorder* MakeKeyCap(const FText& KeyText);

	FVector2D GetViewportSlateSize() const;
};
