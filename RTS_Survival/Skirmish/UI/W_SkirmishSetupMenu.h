// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"

#include "W_SkirmishSetupMenu.generated.h"

class UCanvasPanel;
class UMaterialInterface;
class UHorizontalBox;
class UTextBlock;
class UVerticalBox;
class USkirmishMapDefinition;
class USurvivalUiStyleAsset;
class UW_SkirmishSetupMenu;
struct FSurvivalUiStyle;

/**
 * @brief What a lobby button does when clicked.
 * The Set* actions are also the dropdown kinds: a dropdown field opens with Delta = its Set* action, and each option
 * applies that action with Delta = the option's value.
 */
enum class ESkirmishSetupAction : uint8
{
	SelectMap,
	SelectSlot,
	OpenDropdown,
	CloseDropdown,
	SetOccupant,
	SetTeam,
	SetStart,
	SetFaction,
	SetPersonality,
	SetFocus,
	ClickStartMarker,
	Back,
	Continue
};

/** @brief One entry of a lobby dropdown; the description fills the box beside the list. */
struct FSkirmishDropdownOption
{
	int32 Value = 0;
	FText Name;
	FText Description;
};

/** @brief Which dropdown is open or about to open; its popup is built a frame after the click. */
struct FSkirmishLobbyDropdownState
{
	ESkirmishSetupAction Kind = ESkirmishSetupAction::SetOccupant;
	int32 SlotIndex = INDEX_NONE;
	bool bM_PendingOpen = false;
	bool bM_PendingClose = false;
	// Frames waited for the clicked field to have a size, so the popup never lands at the corner.
	int32 M_WaitedFrames = 0;

	bool GetIsActive() const { return SlotIndex != INDEX_NONE; }
};

/** @brief The Frontstahl dropdown slices (the escape menu's settings combo boxes); null falls back to rounded boxes. */
USTRUCT()
struct FSkirmishLobbyComboMaterials
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Normal = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Hovered = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Pressed = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Arrow = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Menu = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> RowHovered = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> RowSelected = nullptr;
};

/** @brief A lobby button that tells the menu what it stands for (built in code, so no Blueprint bindings). */
UCLASS()
class RTS_SURVIVAL_API USkirmishSetupButton : public UButton
{
	GENERATED_BODY()

public:
	USkirmishSetupButton(const FObjectInitializer& ObjectInitializer);

	void InitSetupButton(UW_SkirmishSetupMenu* Menu, ESkirmishSetupAction Action, int32 Index, int32 Delta);

private:
	UFUNCTION()
	void HandleClicked();

	// Dropdown options update the description box while hovered.
	UFUNCTION()
	void HandleHovered();

	TWeakObjectPtr<UW_SkirmishSetupMenu> M_Menu;
	ESkirmishSetupAction M_Action = ESkirmishSetupAction::Back;
	int32 M_Index = INDEX_NONE;
	int32 M_Delta = 0;
};

/**
 * @brief The skirmish lobby: map list, a top-down preview with clickable start markers, a player table with one line
 * per start position (you, AI or closed; side, personality, build focus, team, start as Frontstahl dropdowns), BACK
 * and CONTINUE. Personality, build focus and side dropdowns show a description box for the hovered option.
 * Rows follow the map's player count, so 1v1v1, 1v1v1v1 and team games need only a map with more start positions.
 * Built in code, styled by DA_SurvivalUiStyle (Frontstahl) with holo-glass panels: Frontstahl rims round smoked glass
 * over a background blur, a cyan projection of the map and pinging start markers (Source/Tools/SkirmishLobby/
 * skirmish_glass_assets.py builds the materials). Small labels use Roboto (readable at 720p).
 * @note InitSetupMenu: called by USkirmishLauncher::OpenSkirmishSetup right after AddToViewport.
 */
UCLASS()
class RTS_SURVIVAL_API UW_SkirmishSetupMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitSetupMenu(const TArray<USkirmishMapDefinition*>& Maps, const FSkirmishMatchSetup& StartSetup);

	/** @brief Called by the lobby buttons; changes the setup and rebuilds the view on the next tick. */
	void HandleAction(ESkirmishSetupAction Action, int32 Index, int32 Delta);

	/** @brief Called by hovered lobby buttons; a hovered dropdown option shows its description. */
	void HandleHover(ESkirmishSetupAction Action, int32 Index, int32 Delta);

	const FSkirmishMatchSetup& GetSetup() const { return M_Setup; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	UPROPERTY()
	TObjectPtr<USurvivalUiStyleAsset> M_StyleAsset = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<USkirmishMapDefinition>> M_Maps;

	// Holo-glass materials (Frontstahl slices with a glass plate); null falls back to plain rounded boxes.
	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_GlassPanel = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_GlassHeader = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_GlassMapFrame = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_GlassRow = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_GlassRowSelected = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_GlassCard = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_GlassCardSelected = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_HoloMap = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_HoloPing = nullptr;

	UPROPERTY()
	FSkirmishLobbyComboMaterials M_ComboMaterials;

	UPROPERTY()
	FSkirmishMatchSetup M_Setup;

	int32 M_SelectedSlot = 0;
	bool bM_NeedsRefresh = false;

	// Containers rebuilt by Refresh.
	UPROPERTY()
	TObjectPtr<UTextBlock> M_MatchLabel = nullptr;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_MapList = nullptr;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_PreviewCanvas = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_MapTitle = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_MapDescription = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_MapCountText = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_PreviewCountText = nullptr;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_Rows = nullptr;

	// The root canvas; the open dropdown's click catcher and popup are added to it above everything else.
	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Root = nullptr;

	// Dropdown fields of the current rows by MakeDropdownKey; the popup is placed under the clicked one.
	UPROPERTY()
	TMap<int32, TObjectPtr<UWidget>> M_DropdownFields;

	UPROPERTY()
	TObjectPtr<UWidget> M_DropdownCatcher = nullptr;

	UPROPERTY()
	TObjectPtr<UWidget> M_DropdownPopup = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_DropdownTitle = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_DropdownBody = nullptr;

	FSkirmishLobbyDropdownState M_Dropdown;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_ErrorText = nullptr;

	UPROPERTY()
	TObjectPtr<USkirmishSetupButton> M_ContinueButton = nullptr;

	const FSurvivalUiStyle* GetStyle() const;
	const USkirmishMapDefinition* GetSelectedMap() const;
	int32 GetSelectedMapIndex() const;

	void LoadGlassMaterials();
	void BuildTree();
	UWidget* BuildHeader();
	UWidget* BuildMapColumn();
	UWidget* BuildPreviewColumn();
	UWidget* BuildPlayersColumn();
	UWidget* BuildFooter();

	void Refresh();
	void RefreshMapList();
	void RefreshPreview();
	void RefreshRows();
	void RefreshFooter();

	UWidget* BuildStartMarker(int32 StartPosition, const FVector2D& PreviewSize);

	// Player table.
	UWidget* BuildColumnCaptions();
	/** @brief One table line; the row is a button (selects the player for marker clicks) holding the cells. */
	UWidget* BuildSlotRow(int32 SlotIndex);
	FButtonStyle MakeRowStyle(int32 SlotIndex);
	UWidget* BuildSlotDot(int32 SlotIndex);
	void AddSlotCells(UHorizontalBox* Line, int32 SlotIndex);
	void AddCell(UHorizontalBox* Line, UWidget* Content, float Width);
	/**
	 * @brief A Frontstahl combo field; clicking it opens the dropdown of this kind for the slot.
	 * @param Kind The Set* action the dropdown's options apply.
	 * @param Value Text of the current value.
	 */
	UWidget* BuildDropdownField(ESkirmishSetupAction Kind, int32 SlotIndex, const FText& Value);
	/** @brief A cell that cannot change here ("You", or "-" for closed slots and fixed choices). */
	UWidget* BuildFixedCell(const FText& Value, bool bBright);

	// Dropdowns.
	static int32 MakeDropdownKey(ESkirmishSetupAction Kind, int32 SlotIndex);
	static const TCHAR* GetDropdownKindName(ESkirmishSetupAction Kind);
	static bool GetIsDropdownKind(ESkirmishSetupAction Action);
	void GetDropdownOptions(ESkirmishSetupAction Kind, int32 SlotIndex, TArray<FSkirmishDropdownOption>& OutOptions) const;
	int32 GetDropdownValue(ESkirmishSetupAction Kind, int32 SlotIndex) const;
	/** @brief Builds the open dropdown's popup under its field. @return False while the field has no size yet. */
	bool TryBuildDropdownPopup();
	UWidget* BuildDropdownCatcher();
	UWidget* BuildDropdownList(const TArray<FSkirmishDropdownOption>& Options, int32 Current, float MinWidth);
	UWidget* BuildDropdownDescription();
	/** @brief Keeps the popup inside the screen: below the field, or above it when there is no room below. */
	void PlaceDropdownPopup(UWidget* Popup, const FVector2D& FieldTopLeft, const FVector2D& FieldBottomRight);
	void ShowDropdownDescription(int32 Value);
	void OpenDropdown(ESkirmishSetupAction Kind, int32 SlotIndex);
	/** @brief Opens, waits for or closes the dropdown popup; never inside a button's own click. */
	void TickDropdown();
	void CloseDropdown();
	void ApplyDropdownChoice(ESkirmishSetupAction Kind, int32 SlotIndex, int32 Value);

	UWidget* BuildTextButton(const FText& Label, ESkirmishSetupAction Action, bool bConfirm,
	                         USkirmishSetupButton** OutButton = nullptr);

	/**
	 * @brief A brush for a glass slice material: size and tiling as the Frontstahl slice shader expects.
	 * @param Glow Coloured light from the left edge (team colour); alpha 0 for none.
	 * @param SheenOffset Phase of the sheen sweep, so panels do not flash together; below 0 keeps the material's.
	 * @param bHover Turns on the slice shader's hover light sweep.
	 */
	FSlateBrush MakeGlassBrush(UMaterialInterface* Material, const FLinearColor& Glow = FLinearColor::Transparent,
	                           float SheenOffset = -1.f, bool bHover = false);
	/** @brief Content on a glass panel over a background blur. */
	UWidget* WrapInGlass(UWidget* Content, UMaterialInterface* Material, const FMargin& GlassPadding, float SheenOffset);
	/** @brief The caption band of a Frontstahl panel: caption next to the cyan tick, a count on the right. */
	UWidget* BuildSectionHeader(const FText& Caption, UTextBlock*& OutCaption, UTextBlock*& OutCount);

	UTextBlock* MakeText(const FText& Text, int32 Size, const FSlateColor& Color, bool bBold = true,
	                     bool bHeading = false);

	// Setup changes.
	void SelectMap(int32 MapIndex);
	void SetOccupant(int32 SlotIndex, ESkirmishSlotOccupant Occupant);
	void SetTeam(int32 SlotIndex, int32 Team);
	void SetStart(int32 SlotIndex, int32 StartPosition);
	void ClickStartMarker(int32 StartPosition);
	/** @brief Puts a slot on a start position; a slot that held it takes the slot's old position (swap). */
	void AssignStart(int32 SlotIndex, int32 StartPosition);
	void TryContinue();
	void CloseMenu();

	FText GetStartName(int32 StartPosition) const;
	FText GetSlotName(int32 SlotIndex) const;
	/** @return The slot whose start position this is, or INDEX_NONE (random slots hold none). */
	int32 GetSlotOnStart(int32 StartPosition) const;
};
