// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetSwitcher.h"
#include "RTS_Survival/GameUI/BottomCenterUI/BuildingUISettings/BuildingUISettings.h"
#include "RTS_Survival/GameUI/BottomCenterUI/ChildPanels/W_BottomCenter_ChildPanel.h"
#include "RTS_Survival/Player/GameUI_Utils/AGameUIController.h"
#include "W_BuildingUI_ItemPanel.generated.h"

class UW_ItemBuildingExpansion;
class UW_HotKey;
enum class EActionUINomadicButton : uint8;
class UW_BottomCenterUI;
class ACPPController;
class UButton;
/**
 * @brief Panel used by the bottom-center UI to expose nomadic building controls and their shortcut labels.
 */
UCLASS(meta=(DisableNativeTick))
class UW_BuildingUI_ItemPanel : public UW_BottomCenter_ChildPanel
{
	GENERATED_BODY()

public:
	/**
	 * @post The CancelBuilding button is shown instead of the construct building button.
	 */
	void ShowCancelBuilding() const;

	/**
	 * @post The construct building button is shown.
	 */
	void ShowConstructBuilding() const;

	/**
	 * The convert to vehicle button is shown.
	 */
	void ShowConvertToVehicle() const;

	/**
	 * @post The CancelBuilding button is shown instead of the construct building button.
	 */
	void ShowCancelVehicleConversion() const;

	void DetermineNomadicButton(const EActionUINomadicButton NomadicButtonState,
	                            ENomadicSubtype NomadicSubtype);
	
	void SimulateClickNomadicExpandButton();
	void SimulateClickBuildingExpansion(const int32 Index);

	/**
	 * @brief Hotkey entry point: clicks the bxp item only when the player could click it with the mouse.
	 * @param Index Zero-based bxp item slot (IA_BuildingExpansion1 = 0).
	 * @return True when the item was clicked.
	 */
	bool TryActivateBuildingExpansionFromHotkey(const int32 Index) const;


	TArray<UW_ItemBuildingExpansion*> GetBxpItems() const;

protected:
	// Controls the UI for converting to building, truck or cancelling those actions.
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	UWidgetSwitcher* WS_CreateCancelBuilding;

	UFUNCTION(BlueprintCallable)
	void InitArray(TArray<UW_ItemBuildingExpansion*> Items);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_SetNomadicButtonStyleForType(const ENomadicSubtype NomadicSubtype);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	UButton* CreateBuildingButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	UButton* CancelBuildingButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	UButton* ConvertToVehicleButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	UButton* CancelVehicleConversionButton;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	FBuildingUISettings BuildingUISettings;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void OnClickedCancelBuildingButton();

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void OnClickedCreateBuildingButton();

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void OnClickedConvertToVehicleButton();

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void OnClickedCancelVehicleConversionButton();

	virtual void NativeConstruct() override;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UW_HotKey> M_Hotkey_NomadicExpansion = nullptr;

private:
	bool GetIsValidCreateBuildingButton() const;
	bool GetIsValidCancelBuildingButton() const;
	bool GetIsValidConvertToVehicleButton() const;
	bool GetIsValidCancelVehicleConversionButton() const;
	bool GetIsValidNomadicExpansionHotkey() const;

	UPROPERTY()
	TArray<UW_ItemBuildingExpansion*> M_BxpItems;
	
	EActionUINomadicButton M_LastBuildingButtonState;
};
