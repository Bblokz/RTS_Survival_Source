// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Input/Reply.h"
#include "SelectedUnitWidgetState/SelectedUnitsWidgetState.h"
#include "W_SelectedUnit.generated.h"

class USlateBrushAsset;
class UButtonWidgetStyle;
class UImage;
class UButton;
class UW_SelectionPanel;

/**
 * @brief A tile representing one unit in the two-row selection panel.
 * @note SetupSelectedUnitWidget: called by the row to populate visuals/state.
 */
UCLASS(meta=(DisableNativeTick))
class UW_SelectedUnit : public UUserWidget
{
	GENERATED_BODY()

public:
	void BindTacticalSelection(const FSelectedUnitsWidgetState* State);
	void SetupSelectedUnitWidget(const FSelectedUnitsWidgetState& WidgetState);

	/** @brief Panel sets this at construction time. */
	void InitSelectionPanelOwner(UW_SelectionPanel* InOwner);

	/** @brief The most recent state assigned via SetupSelectedUnitWidget (cached for click handling). */
	const FSelectedUnitsWidgetState& GetCurrentState() const { return M_CurrentWidgetState; }

	virtual FReply NativeOnMouseButtonDoubleClick(
		const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent
	) override;

protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	UButton* SelectedUnitButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	UImage* SelectedUnitImage;

	UFUNCTION(BlueprintImplementableEvent)
	void BP_SetupSelectedUnitWidget(const FSelectedUnitsWidgetState& WidgetState);
	
	/** @brief Bound from BP to the button's OnClicked. */
	UFUNCTION(BlueprintCallable)
	void OnClickedSelectedUnit();

	/** @brief Called from BP when the visual is updated; keeps our cached copy in sync. */
	UFUNCTION(BlueprintCallable)
	void CacheSelectedUnitState(const FSelectedUnitsWidgetState& NewState);

	// This widget represents the primary selected unit.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	FButtonStyle M_PrimaryUnitBtnStyle;
	// This widget is not the primary selected unit but has the same type.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	FButtonStyle M_PrimaryTypeBtnStyle;
	// This widget is a selected unit of not the same type as the primary selected unit.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	FButtonStyle M_NotPrimary;

	UFUNCTION(BlueprintCallable)
	void SetImage(USlateBrushAsset* ImageBrushAsset);

private:
	bool GetIsValidSelectionPanelOwner() const;

	/** Not owned here; panel lives in the widget tree. */
	UPROPERTY()
	TWeakObjectPtr<UW_SelectionPanel> M_SelectionPanelOwner;

	UPROPERTY()
	FSelectedUnitsWidgetState M_CurrentWidgetState;

	float M_LastSelectedUnitClickTimeSeconds = -100.0f;

};
