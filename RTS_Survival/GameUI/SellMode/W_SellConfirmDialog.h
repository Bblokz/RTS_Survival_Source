// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "W_SellConfirmDialog.generated.h"

class UBorder;
class UButton;
class UOverlay;
class URichTextBlock;
class UTextBlock;
class UVerticalBox;
struct FRTSSellQuote;

/**
 * @brief "Are you sure you want to sell the Barracks?": the confirm the sell mode asks before it sells a base
 * building or one of its expansions. Dims the screen, takes the clicks around it (a click beside the plate cancels)
 * and answers Enter and Esc. The sell mode keeps it current while it is open and closes it when the target goes.
 */
UCLASS()
class RTS_SURVIVAL_API UW_SellConfirmDialog : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @param Quote The sale to confirm; its name, refund and warnings are shown. */
	void OpenDialog(const FRTSSellQuote& Quote);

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

private:
	UPROPERTY()
	TObjectPtr<UBorder> M_Plate;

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
