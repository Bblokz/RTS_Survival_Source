// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "W_SellConfirmDialog.generated.h"

class UBorder;
class UButton;
class UOverlay;
class UOverlaySlot;
class URichTextBlock;
class UTextBlock;
class UVerticalBox;
struct FRTSSellQuote;

/**
 * @brief "Are you sure you want to sell the Barracks?": the confirm the sell mode asks before it sells a base
 * building or one of its expansions. Opens beside the click, takes the clicks around it (a click beside the plate
 * cancels) and answers Enter and Esc. The sell mode keeps it current and closes it when the target goes.
 */
UCLASS()
class RTS_SURVIVAL_API UW_SellConfirmDialog : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Opens the question beside the click that asked it, never under the cursor (a double click must not
	 * land on Sell).
	 * @param Quote The sale to confirm; its name, refund and warnings are shown.
	 * @param AnchorViewportPixels The mouse in viewport pixels when the structure was clicked.
	 */
	void OpenDialog(const FRTSSellQuote& Quote, const FVector2D& AnchorViewportPixels);

	/** Shows the refund and warnings of a fresh quote of the same target (storage may have filled meanwhile). */
	void RefreshQuote(const FRTSSellQuote& Quote);

	void CloseDialog();

	bool GetIsOpen() const { return bM_IsOpen; }

	FSimpleDelegate OnConfirmed;
	FSimpleDelegate OnCancelled;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, const float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry,
	                                              const FPointerEvent& InMouseEvent) override;

private:
	UPROPERTY()
	TObjectPtr<UBorder> M_Plate;

	// Placed on open so the plate stands beside the clicked structure.
	UPROPERTY()
	TObjectPtr<UOverlaySlot> M_PlateSlot;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_QuestionText;

	UPROPERTY()
	TObjectPtr<URichTextBlock> M_RefundText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_DetailText;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_WarningsBox;

	UPROPERTY()
	TObjectPtr<UButton> M_SellButton;

	UPROPERTY()
	TObjectPtr<UButton> M_CancelButton;

	bool bM_IsOpen = false;
	float M_FadeAlpha = 0.f;
	// Real time of the open: clicks and keys right after it belong to the click that opened the question.
	double M_OpenedAtRealSeconds = 0.0;

	bool GetIsValidBuiltParts() const;
	bool GetIsPastInputGrace() const;
	void PlacePlateBesideAnchor(const FVector2D& AnchorViewportPixels);

	void BuildWidgetTree();
	UVerticalBox* BuildPlate(UOverlay& Root);
	void BuildBody(UVerticalBox& Content);
	void BuildButtons(UVerticalBox& Content);
	UButton* MakeDialogButton(const FText& KeyText, const FText& Label, const FLinearColor& LabelColor);
	void AddGroove(UVerticalBox& Content);
	void SetWarnings(const TArray<FText>& Warnings);

	UFUNCTION()
	void OnSellClicked();

	UFUNCTION()
	void OnCancelClicked();

	void Answer(const bool bConfirmed);
};
