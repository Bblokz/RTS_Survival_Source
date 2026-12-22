// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"

#include "W_WorldBuilder.generated.h"

class AWorldBuilderController;
class UCanvasPanel;
class UImage;
class UHorizontalBox;
class UPanelWidget;
class UScrollBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UWorldBuilderButton;
class UWorldBuilderMinimap;
class UWorldBuilderMirrorPreview;
class UWorldBuilderPictureButton;
class UWrapBox;
struct FWorldBuilderParts;

/** The part of the left column that every tool shares: minimap, kind of map, facts and selection. */
USTRUCT()
struct FWorldBuilderOverview
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWorldBuilderMinimap> Minimap = nullptr;

	UPROPERTY()
	TObjectPtr<UImage> KindPicture = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> KindName = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Landscape = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Size = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Starts = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Selection = nullptr;
};

/** The bar at the bottom of the screen and the message plate over it. */
USTRUCT()
struct FWorldBuilderStatus
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWidget> Bar = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Point = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Tool = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Count = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Placing = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Hint = nullptr;

	UPROPERTY()
	TObjectPtr<UWidget> MessagePlate = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Message = nullptr;
};

/** A button of the toolbar with the rules that decide how it looks. */
struct FWorldBuilderToolbarButton
{
	TWeakObjectPtr<UWorldBuilderPictureButton> Button;
	// Unset means never active, or always enabled.
	TFunction<bool()> GetIsActive;
	TFunction<bool()> GetIsEnabled;
};

/** Which list of points is open in the enemy panel. */
struct FWorldBuilderPlaceList
{
	// INDEX_NONE stands for the place where the force appears, 0 and up for the stops of its route.
	static constexpr int32 Closed = -2;
	static constexpr int32 NewStop = -3;

	int32 GroupKey = INDEX_NONE;
	int32 Open = Closed;
};

/**
 * @brief The builder's screen: picture buttons on top, a column with the minimap and the chosen tool on the left, a status
 * bar below, and the dialogs. Built in code from the steel parts of the lobbies; it changes the map only through
 * UWorldBuilderEditor. The layout is described in Docs/WorldBuilder/UILayout.md.
 */
UCLASS()
class UW_WorldBuilder : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call right after creating the widget. */
	void InitBuilder(AWorldBuilderController& Controller, UWorldBuilderEditor& Editor);

	/** @return Whether the mouse is on the toolbar or a panel, so it must not touch the map. */
	bool GetIsMouseOverPanel() const;
	bool GetIsDialogOpen() const { return bM_IsDialogOpen; }
	/** @return Whether a dialog or the skirmish lobby covers the builder. */
	bool GetIsInputTaken() const;
	/** @return Whether a text field has the keyboard. */
	bool GetIsTyping() const;
	void HandleEscape();
	bool Save();
	void ShowCategory(EWorldBuilderCategory Category);
	void ToggleCategoryList();
	/** Scrolls the panel of the tool; 0 shows its top and 1 its end. */
	void ScrollPanel(float Part);
	/** Shows the objects whose name contains the text, of all categories; an empty text shows the category again. */
	void SearchObjects(const FString& Text);
	void ToggleLeftColumn();
	/** Changes the kind of the map; asks first when the new kind does not use what the map has. */
	void ChooseMapType(EWorldBuilderMapType Type);
	/** @return Whether the toolbar shows the enemy tools. */
	bool GetHasEnemyTools() const;

	// Dialogs
	/** Ask to save first when the map has unsaved changes. */
	void AskNewMap();
	void AskOpenMap();
	void OpenNewMapDialog();
	/** Goes straight to the second step of the new map dialog. */
	void ShowNewMapDetails(EWorldBuilderMapType Type);
	void OpenLoadDialog();
	void OpenCheckDialog();
	void OpenMirrorDialog();
	/** Opens or closes the list of points for a stop of the selected force; see FWorldBuilderPlaceList. */
	void TogglePlaceList(int32 Place);
	void CloseDialog();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	/** A text field keeps Escape for itself, so the dialog around it takes the key first. */
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override;

private:
	FWorldBuilderParts Parts() const;
	bool GetIsValidEditor() const;
	void BuildTree();
	void BuildToolbarFrame();
	void BuildLeftColumn();
	void BuildOverview(UVerticalBox& Body);
	void BuildStatusBar();
	void BuildMessagePlate();
	void HandleEditorChanged();
	void RunNextTick(TFunction<void()> Action);

	// Toolbar
	/** Builds the row once; RefreshToolbar only changes how its buttons look, so an open tooltip stays. */
	void BuildToolbar();
	void AddFileButtons();
	void AddEditButtons();
	void AddToolButtons();
	void AddLeaveButtons();
	void AddMapName();
	void AddToolbarDivider(UHorizontalBox& Row);
	/** @param OutTip Receives the text of the tooltip when the caller changes it later. */
	void AddToolbarButton(UHorizontalBox& Row, const TCHAR* Icon, const FText& Tooltip, FWorldBuilderToolbarButton Rules,
	                      TFunction<void()> Action, UTextBlock** OutTip = nullptr);
	void RefreshToolbar();
	void RefreshOverview();
	void RefreshStatusBar();
	void RefreshPoint();
	FText GetSelectionText() const;
	FText GetPlacingText() const;
	bool GetCanDelete() const;
	void Leave();
	void TestPlay();
	void Mirror();
	/** @return What the mirror button does with the present options. */
	FText DescribeMirror() const;
	TArray<FWorldBuilderIssue> FindIssues() const;
	void ShowMessage(const FText& Text, bool bIsProblem = false);

	// Tool panels
	FString MakePanelKey() const;
	void RefreshPanel();
	/** @return Whether the left mouse button is held down on the panel. */
	bool GetIsPanelPressed() const;
	void BuildToolPanel(EWorldBuilderTool Tool);
	void BuildSculptPanel(UPanelWidget& Body);
	void BuildPaintPanel(UPanelWidget& Body);
	void BuildObjectsPanel(UPanelWidget& Body);
	void BuildStartsPanel(UPanelWidget& Body);
	void BuildLightPanel(UPanelWidget& Body);
	void BuildMapPanel(UPanelWidget& Body);
	void AddMapTypeButtons(UPanelWidget& Body);
	void AskChangeToSkirmish();
	void ApplyMapType(EWorldBuilderMapType Type);
	int32 CountEnemyBuildings() const;
	void BuildEnemyPanel(UPanelWidget& Body);
	void AddGroupList(UPanelWidget& Body);
	void AddGroupSettings(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	void AddGroupTiming(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	void AddGroupDifficulty(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	/** Where the force appears and the stops of its route, each with a choice of points. */
	void AddGroupPlaces(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	/** @param Stop Index in the route, or INDEX_NONE for where the force appears. */
	void AddPlaceRow(UPanelWidget& Body, const FText& Label, int32 Stop, int32 PointKey);
	void AddPlaceChoice(UPanelWidget& Body, int32 Stop, int32 PointKey);
	void ChoosePlace(int32 Stop, int32 PointKey);
	void BuildPointsPanel(UPanelWidget& Body);
	/** What the next click places: a point, a circle or a box. */
	void AddPlacedShapes(UPanelWidget& Body);
	void AddPointSettings(UPanelWidget& Body, const FWorldBuilderPoint& Point);
	/** Point, circle or box for the selected point, and how large it is. */
	void AddRegionSettings(UPanelWidget& Body, const FWorldBuilderPoint& Point);
	void AddNewForceTiles(UPanelWidget& Body, int32 PointKey);
	/** Puts the names of points and enemy forces on the map, behind the panels. */
	void AddMapNames();
	void AddPointUsers(UPanelWidget& Body, int32 PointKey);
	void AddPointButtons(UPanelWidget& Body, int32 ChosenKey, TFunction<void(int32)> Choose, bool bOnlyRegions = false);
	void PlaceGroupAtPoint(EWorldBuilderGroupType Type, int32 PointKey);
	void ShowEnemyGroup(int32 Key);
	/** @return The name of a point, or words for a place without one. */
	FText GetPointName(int32 Key) const;
	void AddGroupUnits(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	void ChangeUnitCount(FName UnitId, int32 Delta);
	void BuildObjectivesPanel(UPanelWidget& Body);
	void AddObjectiveSettings(UPanelWidget& Body, const FWorldBuilderObjective& Objective, int32 Index);
	void AddObjectiveTime(UPanelWidget& Body, const FWorldBuilderObjective& Objective);
	void AddObjectiveRegion(UPanelWidget& Body, int32 PointKey);
	/** What the players of a mission or co-op map start with and may train. */
	void AddPlayerRules(UPanelWidget& Body);
	void AddStartResource(UPanelWidget& Body, const FText& Label, int32 Least, int32 FWorldBuilderPlayerRules::* Amount);
	void EditPlayerRules(TFunctionRef<void(FWorldBuilderPlayerRules&)> Change, bool bIsFinal = true);
	void BuildEnemyAIPanel(UPanelWidget& Body);
	void AddEnemyAIStyle(UPanelWidget& Body, const FWorldBuilderEnemyAI& Enemy);
	void AddEnemyAINumbers(UPanelWidget& Body, const FWorldBuilderEnemyAI& Enemy);
	void EditObjectiveTitle(int32 Index, const FText& Text);
	void BuildTriggersPanel(UPanelWidget& Body);
	void AddTriggerCause(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger);
	void AddTriggerMessage(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger);
	/** Who says the message: a portrait with its name, and buttons for the one before and after. */
	void AddSpeakerRow(UPanelWidget& Body, ERTSPortraitTypes Speaker);
	void AddTriggerForces(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger);
	void AddTriggerObjective(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger);
	void AddTriggerReveal(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger);
	void AddTriggerResources(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger);
	/** The regions of the map as buttons, or a note when there are none. */
	void AddRegionChoice(UPanelWidget& Body, int32 ChosenKey, TFunction<void(int32)> Choose);
	/** The objectives of the map as buttons that set a field of the selected trigger; a second click clears it. */
	void AddObjectiveChoice(UPanelWidget& Body, int32 Chosen, int32 FWorldBuilderTrigger::* Field);
	void EditTrigger(TFunctionRef<void(FWorldBuilderTrigger&)> Change, bool bIsFinal = true);
	/** @return What a trigger waits for, for the list. */
	FText GetTriggerName(const FWorldBuilderTrigger& Trigger) const;
	/** @return The name of an enemy building or force. */
	FText GetTargetName(int32 Key) const;
	void EditEnemyAI(TFunctionRef<void(FWorldBuilderEnemyAI&)> Change, bool bIsFinal = true);
	/** @return Its type with a number, so the player can tell the groups of one type apart. */
	FText GetGroupName(int32 Key) const;
	void AddBrushSliders(UPanelWidget& Body, bool bWithStrength);
	void AddCategoryRow(UPanelWidget& Body);
	void AddCategoryList(UPanelWidget& Body);
	void AddPalette(UPanelWidget& Body);
	void FillPalette();
	void AddPaletteTile(const FWorldBuilderCatalogEntry& Entry);
	bool GetIsInPalette(const FWorldBuilderCatalogEntry& Entry) const;
	void AddPlacementOptions(UPanelWidget& Body, const FWorldBuilderCatalogEntry& Entry);
	void AddSelectionActions(UPanelWidget& Body);
	void AddLandscapeTiles(UPanelWidget& Body, FName ChosenId, float PictureSize, int32 NameLines,
	                       TFunction<void(FName)> Choose);
	void ChangeLandscape(FName LandscapeId);
	FText GetHintText() const;
	FText GetLayerName(FName Layer) const;
	UTexture2D* LoadPicture(const TSoftObjectPtr<UTexture2D>& Picture);
	/** @param Name Of a button picture, without T_WB_. */
	UTexture2D* LoadIcon(const TCHAR* Name);
	UTexture2D* LoadKindIcon(EWorldBuilderMapType Type);
	static FText GetKindName(EWorldBuilderMapType Type);

	// Dialogs
	UVerticalBox* OpenDialog(const FText& Title, const FVector2D& Size);
	/** First step: the kind of map, because it decides which tools the builder shows. */
	void BuildMapTypeDialog();
	void AddMapTypeRow(UPanelWidget& Body, EWorldBuilderMapType Type, const FText& About);
	/** Second step: name, size and landscape. */
	void BuildNewMapDialog();
	void CreateNewMap();
	void BuildMirrorDialog();
	void AddMirrorSource(UHorizontalBox& Row, const FWorldBuilderMirrorOptions& Options);
	void AddMirrorResult(UHorizontalBox& Row, const FWorldBuilderMirrorOptions& Options);
	void AddMirrorChecks(UHorizontalBox& Row, const FWorldBuilderMirrorOptions& Options);
	UWorldBuilderMirrorPreview* MakeMirrorPreview(const FWorldBuilderMirrorOptions& Options, bool bShowResult);
	/** Changes the mirror options and shows the dialog with them. */
	void ChangeMirror(TFunctionRef<void(FWorldBuilderMirrorOptions&)> Change);
	void BuildLoadDialog();
	void AddMapRow(UPanelWidget& Parent, const struct FWorldBuilderMapFile& Map);
	/** Asks to save first when the map has unsaved changes, then runs the action. */
	void RunAfterSaveQuestion(TFunction<void()> Action);
	void AskDelete(const FGuid& Id, const FText& Name);
	void OpenMap(const FString& FilePath);
	void ShowPlace(const FVector2D& Place);
	void HandleMapFull();

	UPROPERTY()
	FRTSSteelSkin M_Skin;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	TWeakObjectPtr<AWorldBuilderController> M_Controller;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Canvas = nullptr;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> M_Toolbar = nullptr;

	UPROPERTY()
	TObjectPtr<UWidget> M_ToolbarFrame = nullptr;

	UPROPERTY()
	TObjectPtr<UWidget> M_PanelFrame = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> M_PanelBody = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_PanelTitle = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_PanelNote = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_MapName = nullptr;

	// Holds the divider, the points and the enemy tools; hidden on skirmish maps.
	UPROPERTY()
	TObjectPtr<UHorizontalBox> M_EnemyTools = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_PlayTip = nullptr;

	UPROPERTY()
	FWorldBuilderOverview M_Overview;

	UPROPERTY()
	FWorldBuilderStatus M_Status;

	// The object tiles; typing in the search field refills only these.
	UPROPERTY()
	TObjectPtr<UWrapBox> M_PaletteTiles = nullptr;

	TArray<FWorldBuilderToolbarButton> M_ToolbarButtons;

	UPROPERTY()
	TObjectPtr<UWidget> M_Dialog = nullptr;

	// The skirmish lobby that Play opened; it removes itself.
	TWeakObjectPtr<UUserWidget> M_Lobby;

	// Loaded palette pictures, kept so that they do not unload between rebuilds.
	UPROPERTY()
	TMap<FSoftObjectPath, TObjectPtr<UTexture2D>> M_Pictures;

	FString M_PanelKey;
	// Keeps the palette's scroll position while the same list stays open.
	FString M_ScrollKey;
	EWorldBuilderCategory M_Category = EWorldBuilderCategory::Resources;
	bool bM_IsCategoryListOpen = false;
	FWorldBuilderPlaceList M_PlaceList;
	FString M_Search;
	// In metres, as the status bar shows it.
	TOptional<FIntPoint> M_ShownPoint;
	float M_SteepAngle = 30.f;
	bool bM_NeedsRefresh = true;
	bool bM_IsDialogOpen = false;
	double M_MessageUntil = 0.0;
	TArray<TFunction<void()>> M_NextTick;

	// New map dialog
	EWorldBuilderMapType M_NewType = EWorldBuilderMapType::Skirmish;
	FString M_NewName;
	int32 M_NewComponents = WorldBuilderLimits::MediumMapComponents;
	FName M_NewLandscape;
};
