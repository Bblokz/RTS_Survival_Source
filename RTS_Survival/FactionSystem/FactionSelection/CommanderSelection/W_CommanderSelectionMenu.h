// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CommanderSelectionData.h"
#include "CommanderSelectionLook.h"
#include "RTS_Survival/FactionSystem/FactionSelection/MenuLayout/MenuDesignFrame.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionStyle.h"

#include "W_CommanderSelectionMenu.generated.h"

class AFactionPlayerController;
class UBorder;
class UButton;
class UCanvasPanel;
class UCanvasPanelSlot;
class UDataTable;
class UGlobalAbilitySetDataAsset;
class UImage;
class UOverlay;
class UScrollBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UW_CommanderAbilityRow;
class UW_CommanderSelectionEntry;
struct FStreamableHandle;

/**
 * @brief Shown by AFactionPlayerController after the faction (and unit variant) choice: lists the commanders with
 * their portrait and seven-ability kit and hands the chosen commander back on Confirm. Builds its own widget tree
 * from the baked worn-steel art (FCommanderSelectionLook); a Blueprint child only fills M_Style, of which the screen
 * still uses the fonts and the icon well.
 */
UCLASS()
class RTS_SURVIVAL_API UW_CommanderSelectionMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Fills the screen and selects the current commander, or the first one when none was chosen yet.
	 * @param FactionPlayerController Receives Confirm and Back.
	 * @param CurrentCommander The game instance's commander; NoCommander selects the first in the list.
	 */
	void InitCommanderSelection(AFactionPlayerController* FactionPlayerController,
	                            const ERTSCommander CurrentCommander);

	void HandleCommanderEntryClicked(const int32 EntryIndex);

	/** Shows a commander without confirming it; false when the commander is not in the list. */
	UFUNCTION(BlueprintCallable, Category = "Commander Selection")
	bool SelectCommander(const ERTSCommander Commander);

	UFUNCTION(BlueprintPure, Category = "Commander Selection")
	ERTSCommander GetSelectedCommander() const;

	/** Same as the Confirm button: hands the selected commander to the faction player controller. */
	UFUNCTION(BlueprintCallable, Category = "Commander Selection")
	void ConfirmSelection();

	UFUNCTION(BlueprintPure, Category = "Commander Selection")
	int32 GetCommanderCount() const { return M_Commanders.Num(); }

	/** A kit row was clicked: opens the ability preview for that slot of the shown commander. */
	void HandleAbilityRowClicked(const int32 SlotIndex);

	/** Same as clicking the kit row; false when the slot has no previewable ability. */
	UFUNCTION(BlueprintCallable, Category = "Commander Selection")
	bool PreviewAbilitySlot(const int32 SlotIndex);

	/** The kit row of the shown commander for that slot; null when there is none. */
	UW_CommanderAbilityRow* GetAbilityRow(const int32 SlotIndex) const;

	const FUnitVariantSelectionStyle& GetSelectionStyle() const { return M_Style; }
	const FCommanderSelectionLook& GetLook() const { return M_Look; }
	UDataTable* GetAbilityRichTextStyle() const { return M_RichTextStyle; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	// Up/Down pick the commander, Enter or Space confirms, Escape goes back; the gamepad d-pad, A, Start and B too.
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// The variant selection screen's skin; copy the class defaults of its Blueprint child. The commander screen takes
	// its fonts, the ability icon well and the rich text style from it; the plates come from M_Look.
	UPROPERTY(EditDefaultsOnly, Category = "Commander Selection")
	FUnitVariantSelectionStyle M_Style;

private:
	// Worn steel plates, rows, buttons and tier tags baked by Source/Tools/CommanderSelectionUI.
	UPROPERTY()
	FCommanderSelectionLook M_Look;

	UPROPERTY()
	TWeakObjectPtr<AFactionPlayerController> M_FactionPlayerController;

	// Holds the 1920x1080 layout; on screens narrower than 16:9 it fits the width and the columns centre vertically.
	UPROPERTY()
	FMenuDesignFrame M_DesignFrame;

	// Keeps the ability templates, and so the icons the ability rows show, loaded.
	UPROPERTY()
	TObjectPtr<UGlobalAbilitySetDataAsset> M_AbilityDataAsset;

	UPROPERTY()
	TObjectPtr<UDataTable> M_RichTextStyle;

	UPROPERTY()
	TArray<FCommanderSelectionEntryData> M_Commanders;

	// Index matches M_Commanders; null until loaded or when the commander has no portrait.
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> M_LoadedPortraits;

	TSharedPtr<FStreamableHandle> M_PortraitLoadHandle;

	int32 M_SelectedIndex = INDEX_NONE;

	UPROPERTY()
	TArray<TObjectPtr<UW_CommanderSelectionEntry>> M_Entries;

	UPROPERTY()
	TObjectPtr<UImage> M_EdgeShadeLeft;

	UPROPERTY()
	TObjectPtr<UImage> M_EdgeShadeRight;

	UPROPERTY()
	TObjectPtr<UBorder> M_HeaderPlate;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_TitleText;

	UPROPERTY()
	TObjectPtr<UBorder> M_CommanderPanel;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_CommanderPanelTitle;

	UPROPERTY()
	TObjectPtr<UScrollBox> M_CommanderList;

	UPROPERTY()
	TObjectPtr<UBorder> M_KitPanel;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_KitPanelTitle;

	// "CLICK TO PREVIEW" at the right of the kit panel's header.
	UPROPERTY()
	TObjectPtr<UTextBlock> M_KitPanelHint;

	UPROPERTY()
	TObjectPtr<UScrollBox> M_AbilityScrollBox;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_AbilityColumn;

	UPROPERTY()
	TObjectPtr<UImage> M_PortraitFrame;

	// Dark inner edge over the portrait so the render sinks into the frame.
	UPROPERTY()
	TObjectPtr<UImage> M_PortraitShade;

	UPROPERTY()
	TObjectPtr<UImage> M_PortraitImage;

	// Shown in the frame while the commander has no (loaded) portrait.
	UPROPERTY()
	TObjectPtr<UTextBlock> M_PortraitPendingText;

	UPROPERTY()
	TObjectPtr<UBorder> M_NamePlate;

	UPROPERTY()
	TObjectPtr<UBorder> M_DescriptionPlate;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_CommanderNameText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_CommanderDescriptionText;

	UPROPERTY()
	TObjectPtr<UButton> M_BackButton;

	UPROPERTY()
	TObjectPtr<UButton> M_ConfirmButton;

	void BuildLook();
	void BuildWidgetTree();
	void BuildEdgeShades(UCanvasPanel* RootCanvas);
	void BuildHeader(UCanvasPanel* RootCanvas);
	void BuildCommanderPanel(UCanvasPanel* RootCanvas);
	void BuildKitPanel(UCanvasPanel* RootCanvas);
	void BuildPortrait(UCanvasPanel* RootCanvas);
	void BuildDescription(UCanvasPanel* RootCanvas);
	void BuildButtons(UCanvasPanel* RootCanvas);

	/**
	 * @brief A side column: fixed size panel plate with a title in its header strip.
	 * @param RootCanvas The screen canvas the column goes on.
	 * @param PanelSize Drawn size the panel instance was made for.
	 * @param OutPanelSlot Receives the canvas slot, so the caller anchors the column.
	 * @param OutTitleText Receives the title text block (left of the strip).
	 * @param OutPanelPlate Receives the plate, so ApplyStyle can set its brush.
	 * @return The overlay to put the body in, under the header strip.
	 */
	UOverlay* BuildSidePanel(UCanvasPanel* RootCanvas, const FVector2D& PanelSize, UCanvasPanelSlot*& OutPanelSlot,
	                         TObjectPtr<UTextBlock>& OutTitleText, TObjectPtr<UBorder>& OutPanelPlate);

	void ApplyStyle();
	void ApplyTextStyle();
	void LoadAbilityData();
	void PopulateEntries();
	void LoadPortraits();
	void HandlePortraitsLoaded();

	void SelectEntry(const int32 EntryIndex);
	void RefreshPortrait();
	void RebuildAbilityRows();

	/** @return True when the key was one of the screen's navigation keys. */
	bool HandleNavigationKey(const FKey& Key);
	void SelectAdjacentEntry(const int32 Step);

	UFUNCTION()
	void OnConfirmClicked();

	UFUNCTION()
	void OnBackClicked();

	bool GetIsValidFactionPlayerController() const;
	bool GetIsValidAbilityColumn() const;
	bool GetIsValidPortraitImage() const;
};
