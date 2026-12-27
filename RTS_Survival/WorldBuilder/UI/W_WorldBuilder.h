// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutosave.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderBrushSet.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderSoundImports.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "WorldBuilderUnitFilter.h"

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
class UTextureRenderTarget2D;
class UW_WorldBuilderCuttingRoom;
class UW_WorldBuilderTriggers;
class UWorldBuilderButton;
class UWorldBuilderMapMarks;
class UWorldBuilderMinimap;
class UWorldBuilderMirrorPreview;
class UWorldBuilderPictureButton;
class UWrapBox;
struct FWorldBuilderParts;
struct FWorldBuilderTriggerUse;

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

/** One line of a dialog that lets the user choose one of a few things. */
struct FWorldBuilderChoiceRow
{
	FText Name;
	FText About;
	UTexture2D* Picture = nullptr;
	bool bIsChosen = false;
	TFunction<void()> Choose;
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
	// Unset means on every kind of map.
	TFunction<bool()> GetIsShown;
};

/** What the window for units shows about the selected ones. */
struct FWorldBuilderUnitChoice
{
	int32 Count = 0;
	// Of one of them; the title when it is alone.
	FText Name;
	// None when they belong to several.
	EWorldBuilderOwner Owner = EWorldBuilderOwner::None;
	bool bHasAircraft = false;
	bool bIsAirborne = false;
};

/** The parts of the light panel that fold; only one is open, so the panel stays short. */
enum class EWorldBuilderLightSection : uint8
{
	None,
	Sun,
	Lamps,
	Clouds,
	Fog,
	Sounds
};

/** The line of a trigger that the player left to make something for it, such as a region or a film. */
struct FWorldBuilderTriggerReturn
{
	int32 TriggerId = INDEX_NONE;
	FWorldBuilderStatementPlace Place;
	// Of a calculation in that line.
	int32 Step = INDEX_NONE;
	EWorldBuilderField Field = EWorldBuilderField::Region;
	EWorldBuilderTool Tool = EWorldBuilderTool::Points;
	// What the field could name before; anything else is new.
	TArray<int32> Known;
	// What the player made last. Leaving the tool clears its selection, and mirroring adds copies that nobody chose.
	int32 Made = INDEX_NONE;
};

/** The check of the map that runs by itself. */
struct FWorldBuilderMapCheck
{
	EWorldBuilderCheckResult Result = EWorldBuilderCheckResult::Fine;
	// Of the history when the check last ran.
	TOptional<uint32> Revision;
	EWorldBuilderMapType Type = EWorldBuilderMapType::Skirmish;
	// Of the history when the player last changed something, and since when it is so.
	uint32 SeenRevision = 0;
	double SeenAt = 0.0;
	double NextAt = 0.0;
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
	bool GetIsDialogOpen() const;
	/** @return Whether the skirmish lobby is open, from which the player tests the map. */
	bool GetIsLobbyOpen() const { return M_Lobby.IsValid() && M_Lobby->IsInViewport(); }
	/** @return Whether a dialog or the skirmish lobby covers the builder. */
	bool GetIsInputTaken() const;
	/** @return Whether a text field has the keyboard. */
	bool GetIsTyping() const;
	void HandleEscape();
	bool Save();
	/** Checks and saves the map and opens the lobby from which it starts; says what is wrong when it cannot be played. */
	void TestPlay() { TestPlay(INDEX_NONE); }
	/** @param FirstTrigger Id of a trigger that runs at the start of the match, or INDEX_NONE. */
	void TestPlay(int32 FirstTrigger);
	/** Brings the widgets up to date; runs before each frame. The automatic tests call it when nothing is drawn. */
	void UpdateWidgets();
	void ShowCategory(EWorldBuilderCategory Category);
	/** Shows everything that the present tool places, sorted by name. */
	void ShowAllObjects();
	void ToggleCategoryList();
	/** Scrolls the panel of the tool; 0 shows its top and 1 its end. */
	void ScrollPanel(float Part);
	/** Shows the objects whose name contains the text, of all categories; an empty text shows the category again. */
	void SearchObjects(const FString& Text);
	void ToggleLeftColumn();
	/** Opens or closes the panel for the pathing, the grid and the layers. */
	void ToggleViewPanel();
	bool GetIsViewPanelOpen() const { return bM_IsViewOpen; }
	/** Makes the column wider for the lists of objects. @param Extra Rivet gaps more than usual; 0 is the usual width. */
	void SetColumnExtra(int32 Extra);
	/** Turns mirroring on or off; the first time it asks how to mirror. */
	void ToggleMirror();
	/** Takes everything but the captions off the screen while the camera flies along the intro, and puts it back. */
	void SetIsShowingShots(bool bIsShowing);
	void ShowShotCaption(const FWorldBuilderShot& Shot);
	/** Changes the kind of the map; asks first when the new kind does not use what the map has. */
	void ChooseMapType(EWorldBuilderMapType Type);
	/** Changes the enemy of the map, and says what else changed or did not. */
	void ChooseFaction(EWorldBuilderEnemyFaction Faction);
	/** @return Whether the toolbar shows the enemy tools. */
	bool GetHasEnemyTools() const;
	/** Moves the camera to a place, without the dialog or trigger screen over it. */
	void ShowPlace(const FVector2D& Place);
	/** Goes back to the tool from before the trigger screen. */
	void CloseTriggerScreen();
	/** @return The trigger screen, or null while it is closed. */
	UW_WorldBuilderTriggers* GetTriggerScreen() const;
	/** Goes to the tool that makes what a field of the chosen line names, with a button there that leads back to the line. */
	void MakeForTrigger(EWorldBuilderField Field);
	/** Opens a film with a button that leads back to the chosen line. */
	void EditFilmOfTrigger(int32 Number);
	/** Goes back to the line that MakeForTrigger or EditFilmOfTrigger left, and gives it what the player made last. */
	void ReturnToTrigger();
	bool GetHasTriggerReturn() const { return M_TriggerReturn.IsSet(); }
	/** Lets the camera show a film; WorldBuilderFilmList::Intro is the intro. */
	void PlayFilm(int32 Number);
	/** @return Whether the camera shows shots now, with nothing but their captions on the screen. */
	bool GetIsShowingShots() const { return not M_HiddenForShots.IsEmpty(); }
	/** Opens the trigger screen on a trigger, with only those in its list that use the same thing. */
	void ShowTriggerUser(int32 Id, const FWorldBuilderTriggerUse& Use);

	// For the trigger screen and the cutting room.
	/** @return The cutting room, or null while it is closed. */
	UW_WorldBuilderCuttingRoom* GetCuttingRoom() const { return M_CuttingRoom; }
	void ShowMessage(const FText& Text, bool bIsProblem = false);
	/** @param Name Of a button picture, without T_WB_. */
	UTexture2D* LoadIcon(const TCHAR* Name);
	/** @return The map from above, as the overview shows it. */
	UTextureRenderTarget2D* GetMapPicture() const;
	/** Small coloured buttons, five on a line. */
	void AddColorSwatches(UPanelWidget& Body, const TArray<FLinearColor>& Colors, const FLinearColor& Chosen,
	                      TFunction<void(const FLinearColor&)> Choose);
	/** The triggers that name something of the map, as buttons that open them. */
	void AddTriggerUsers(UPanelWidget& Body, EWorldBuilderField Field, int32 Key);
	/** The button that leads back to a line that MakeForTrigger or EditFilmOfTrigger left. */
	void AddTriggerReturn(UPanelWidget& Body);

	// Dialogs
	/** Ask to save first when the map has unsaved changes. */
	void AskNewMap();
	void AskOpenMap();
	void OpenNewMapDialog();
	/** Goes straight to the step of the new map dialog that asks for the enemy of a co-op map. */
	void ShowNewMapFaction(EWorldBuilderEnemyFaction Faction);
	/** Goes straight to the last step of the new map dialog. */
	void ShowNewMapDetails(EWorldBuilderMapType Type);
	void OpenLoadDialog();
	/**
	 * @brief Asks what to do with the recovery copy of a game that crashed; without one no dialog opens for it.
	 * @param bIsFirstMap Whether the dialog for a new map follows, unless the player restores a map.
	 * @return Whether the question is on the screen.
	 */
	bool OfferRecovery(bool bIsFirstMap);
	/** Saves what the brush scatters now under a name. */
	void KeepBrushSet(const FString& Name);
	void ForgetBrushSet(const FString& Name);
	void OpenCheckDialog();
	/** Explains the parts of the editor. @param Chapter Where to begin; without one it is that of the present tool. */
	void OpenTutorial(TOptional<int32> Chapter = {});
	/** @return What the check of the map found when it last ran by itself. */
	EWorldBuilderCheckResult GetCheckResult() const { return M_MapCheck.Result; }
	/** @return Whether the result belongs to the map as it is now. */
	bool GetIsCheckFresh() const;
	/** Puts the sign for what the check found on its button. */
	void ShowCheckBadge(UImage& Badge);
	/** Opens one part of the panel Light and Fog and closes the others. */
	void OpenLightSection(const EWorldBuilderLightSection Section) { M_LightSection = Section; }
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
	friend class UW_WorldBuilderCuttingRoom;

	void ShowSoundImportMessage(const FText& Message);
	void ClearSoundImportMessage();
	void AddSoundWindow(UWidget& Window);
	FWorldBuilderParts Parts() const;
	bool GetIsValidEditor() const;
	void BuildTree();
	void BuildToolbarFrame();
	void BuildLeftColumn();
	void BuildOverview(UVerticalBox& Body);
	void BuildStatusBar();
	void BuildMessagePlate();
	/** The arrow at the edge of the column that makes it wider. */
	void BuildColumnGrip();
	void TickColumnGrip();
	/** @return Whether the present tool has a list that gains from a wider column. */
	bool GetCanWiden() const;
	void FitColumn();
	/** The names, arrows and keys over the map, behind the panels. */
	void AddMapMarks();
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
	/**
	 * @param OutTip Receives the text of the tooltip when the caller changes it later.
	 * @param OutBadge Gives the button a small picture over its corner.
	 */
	void AddToolbarButton(UHorizontalBox& Row, const TCHAR* Icon, const FText& Tooltip, FWorldBuilderToolbarButton Rules,
	                      TFunction<void()> Action, UTextBlock** OutTip = nullptr, UImage** OutBadge = nullptr);
	/** Checks the map again some time after a change, for the sign on the button of the map check. */
	void TickCheck();
	void RefreshToolbar();
	void RefreshOverview();
	void RefreshStatusBar();
	void RefreshPoint();
	FText GetSelectionText() const;
	FText GetPlacingText() const;
	bool GetCanDelete() const;
	void Leave();
	void Mirror();
	void TurnMirrorOn();
	/** @return What the mirror button does with the present options. */
	TArray<FWorldBuilderIssue> FindIssues() const;
	void KeepCheckResult(const TArray<FWorldBuilderIssue>& Issues);
	void AddIssueHeading(UPanelWidget& List, bool bIsCritical);

	// Tool panels
	FString MakePanelKey() const;
	void RefreshPanel();
	/** @return Whether the left mouse button is held down on the panel. */
	bool GetIsPanelPressed() const;
	void BuildToolPanel(EWorldBuilderTool Tool);
	void BuildSculptPanel(UPanelWidget& Body);
	void BuildPaintPanel(UPanelWidget& Body);
	/** Brush or bucket, and how the chosen one paints. */
	void AddPaintOptions(UPanelWidget& Body);
	void BuildObjectsPanel(UPanelWidget& Body);
	/** @return The part of the catalog that the present tool places. */
	EWorldBuilderPalette GetPalette() const;
	EWorldBuilderCategory GetCategory() const;
	void RefillPalette();
	void AddUnitOptions(UPanelWidget& Body, const FWorldBuilderCatalogEntry* Chosen);
	void AddOwnerButtons(UPanelWidget& Body, EWorldBuilderOwner Chosen, TFunction<void(EWorldBuilderOwner)> Choose);
	void AddScatterOptions(UPanelWidget& Body);
	void AddClipboardButtons(UPanelWidget& Body);
	/** What a click on a picture does: it chooses the object, replaces the selection or, with Ctrl, changes the brush set. */
	void ClickPaletteTile(FName CatalogId);
	/** The pictures of what the brush scatters together; nothing for a single object. */
	void AddBrushSet(UPanelWidget& Body);
	void AddBrushSetName(UPanelWidget& Body);
	void AddKeptBrushSets(UPanelWidget& Body);
	const TArray<FWorldBuilderBrushSet>& GetBrushSets();
	/** @return The saved set with the same members as the brush has now, or null. */
	const FWorldBuilderBrushSet* FindKeptBrushSet();
	void SaveBrushSets(TArray<FWorldBuilderBrushSet>&& Sets);
	FString MakeBrushKey() const;
	/** Select alike and Replace. */
	void AddAlikeButtons(UPanelWidget& Body);
	/** Over the palette while the next picture replaces the selection. */
	void AddReplaceChoice(UPanelWidget& Body);
	UWorldBuilderButton* MakePasteButton();
	/** Adds tiles that FillPalette left for later, as many as fit into a frame. */
	void AddWaitingTiles();
	FWorldBuilderUnitChoice FindUnitChoice() const;
	void RefreshUnitWindow();
	void BuildUnitWindow(const FWorldBuilderUnitChoice& Choice);

	// View panel
	void AddViewButton();
	void RefreshViewPanel();
	void BuildViewPanel();
	/** Moves the panel aside while the window of a unit is open. */
	void PlaceViewPanel() const;
	void AddViewCheck(UPanelWidget& Body, const FText& Label, bool FWorldBuilderViewOptions::* Option, const FText& Tip);
	void AddGridSizes(UPanelWidget& Body);
	void AddLayerChecks(UPanelWidget& Body);

	void BuildStartsPanel(UPanelWidget& Body);
	void AddStartSwaps(UPanelWidget& Body);
	void BuildRoadsPanel(UPanelWidget& Body);
	void AddRoadKinds(UPanelWidget& Body);
	void AddRoadActions(UPanelWidget& Body);
	static FText GetRoadName(EWorldBuilderRoadKind Kind);
	void BuildLightPanel(UPanelWidget& Body);
	/** Opens the part of the panel that belongs to what was just selected on the map. */
	void OpenSectionOfSelection();
	/** @return Whether the section is open, so its content follows. */
	bool AddLightSection(UPanelWidget& Body, EWorldBuilderLightSection Section, const FText& Label);
	void AddSunSettings(UPanelWidget& Body);
	void AddLampSection(UPanelWidget& Body);
	void AddLampSettings(UPanelWidget& Body);
	void AddLampSliders(UPanelWidget& Body);
	void ChangeLamp(TFunctionRef<void(FWorldBuilderLamp&)> Change, bool bIsFinal = true);
	void AddSoundSection(UPanelWidget& Body);
	/** @param Toggle Changes whether the selected light or fog waits for a trigger. */
	void AddWaitCheck(UPanelWidget& Body, const FText& Label, const FText& Tip, bool bIsOn, TFunction<void()> Toggle);
	/** The light function: the shadows of clouds. */
	void AddCloudSection(UPanelWidget& Body);
	void AddCloudMasks(UPanelWidget& Body, const FWorldBuilderLightFunction& Function);
	void AddCloudLayer(UPanelWidget& Body, const FWorldBuilderCloudLayer& Layer, int32 Index);
	void ChangeClouds(TFunctionRef<void(FWorldBuilderLightFunction&)> Change, bool bIsFinal = true);
	FText GetLightHint() const;
	FString MakeLightKey() const;
	void BuildFogPanel(UPanelWidget& Body);
	/** The ready-made looks. */
	void AddFogKinds(UPanelWidget& Body);
	void AddFogSettings(UPanelWidget& Body);
	void AddFogColors(UPanelWidget& Body);
	void AddFogLook(UPanelWidget& Body);
	FText GetFogHint() const;
	FString MakeFogKey() const;
	void BuildMapPanel(UPanelWidget& Body);
	void AddMapTypeButtons(UPanelWidget& Body);
	void AskChangeToSkirmish();
	/** Asks who the enemy is before the map becomes a co-op map. */
	void AskCoopFaction();
	void AddFactionTiles(UPanelWidget& Body);
	void ApplyMapType(EWorldBuilderMapType Type);
	int32 CountEnemyBuildings() const;
	void BuildEnemyPanel(UPanelWidget& Body);
	void AddGroupList(UPanelWidget& Body);
	void AddGroupSettings(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	void AddGroupTiming(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	void AddGroupRepeats(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	void AddGroupDifficulty(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	/** Forces of a player on a co-op map: which of the two they belong to. */
	void AddGroupOwner(UPanelWidget& Body, const FWorldBuilderGroup& Group);
	/**
	 * @brief A button for every kind of force: those of the enemy side by side, and that of the player below them.
	 * @param Body Panel that gets them.
	 * @param Active The kind that is being placed, or Count for none.
	 * @param Action Called with the kind that was clicked.
	 */
	void AddForceTiles(UPanelWidget& Body, EWorldBuilderGroupType Active, TFunction<void(EWorldBuilderGroupType)> Action);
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
	/** Buttons for the kinds of units of one side. @return The one that is active. */
	EWorldBuilderUnitFilter AddUnitFilters(UPanelWidget& Body, bool bIsEnemy);
	void ChangeUnitCount(FName UnitId, int32 Delta);
	void BuildObjectivesPanel(UPanelWidget& Body);
	void AddObjectiveSettings(UPanelWidget& Body, const FWorldBuilderObjective& Objective, int32 Index);
	void AddObjectiveKinds(UPanelWidget& Body, EWorldBuilderObjectiveKind Chosen);
	/** The title and the description, each in a box of its own. */
	void AddObjectiveTexts(UPanelWidget& Body, const FWorldBuilderObjective& Objective, int32 Index);
	/** Which trigger decides the objective, or a new one. */
	void AddObjectiveTrigger(UPanelWidget& Body, int32 Index);
	void AddObjectiveTime(UPanelWidget& Body, const FWorldBuilderObjective& Objective);
	void AddObjectiveRegion(UPanelWidget& Body, int32 PointKey);
	/** What the players of a mission or co-op map start with and may train. */
	void AddPlayerRules(UPanelWidget& Body);
	void AddStartResource(UPanelWidget& Body, const FText& Label, int32 Least, int32 FWorldBuilderPlayerRules::* Amount);
	void EditPlayerRules(TFunctionRef<void(FWorldBuilderPlayerRules&)> Change, bool bIsFinal = true);
	void BuildEnemyAIPanel(UPanelWidget& Body);
	void AddEnemyAIStyle(UPanelWidget& Body, const FWorldBuilderEnemyAI& Enemy);
	void AddEnemyAINumbers(UPanelWidget& Body, const FWorldBuilderEnemyAI& Enemy);
	void EditObjectiveText(int32 Index, FString FWorldBuilderObjective::* Which, const FText& Text);
	/** Rules of the match that are not about one side. */
	void AddMatchRules(UPanelWidget& Body);
	/** Only seen while the trigger screen is away, to choose or look at something on the map. */
	void BuildTriggersPanel(UPanelWidget& Body);
	/** Opens and closes the trigger screen as the tool asks. */
	void RefreshTriggerScreen();
	void OpenTrigger(int32 Id);
	void LeaveTriggerLine(EWorldBuilderField Field);
	void StartFilmForTrigger();
	/** Chooses the line again; does nothing when the player did not leave one. */
	void FinishTriggerReturn();
	/** Remembers what the player has made for the line so far. */
	void NoteMadeForTrigger();
	/** With another tool the player is no longer making something for the trigger. */
	void ForgetTriggerReturn(EWorldBuilderTool Tool);
	/** Opens and closes the cutting room as the tool asks. */
	void RefreshCuttingRoom();
	void OpenCuttingRoom();
	void CloseCuttingRoom();
	/** What the buttons for these do depends on the tool. */
	void DeleteSelected();
	void DuplicateSelected();
	bool GetCanCopy() const;
	void EditEnemyAI(TFunctionRef<void(FWorldBuilderEnemyAI&)> Change, bool bIsFinal = true);
	/** @return Its type with a number, so the player can tell the groups of one type apart. */
	FText GetGroupName(int32 Key) const;
	void AddBrushSliders(UPanelWidget& Body, bool bWithStrength);
	void AddBrushShapes(UPanelWidget& Body);
	/** What the chosen way of shaping the ground needs besides the brush. */
	void AddSculptOptions(UPanelWidget& Body);
	void AddCategoryRow(UPanelWidget& Body);
	void AddCategoryList(UPanelWidget& Body);
	void AddPalette(UPanelWidget& Body);
	void FillPalette();
	void AddPaletteTile(const FWorldBuilderCatalogEntry& Entry);
	bool GetIsInPalette(const FWorldBuilderCatalogEntry& Entry) const;
	void AddPlacementOptions(UPanelWidget& Body, const FWorldBuilderCatalogEntry& Entry);
	void AddSelectionActions(UPanelWidget& Body);
	/** A card for every landscape: its picture, its name and below that the textures of its layers. */
	void AddLandscapeCards(UPanelWidget& Body, FName ChosenId, float PictureSize, TFunction<void(FName)> Choose);
	UWidget* MakeLayerPictures(const FWorldBuilderLandscapeTheme& Landscape, float Width, int32 Rows);
	void ChangeLandscape(FName LandscapeId);
	FText GetHintText() const;
	FText GetLayerName(FName Layer) const;
	UTexture2D* LoadPicture(const TSoftObjectPtr<UTexture2D>& Picture);
	UTexture2D* LoadKindIcon(EWorldBuilderMapType Type);
	static FText GetKindName(EWorldBuilderMapType Type);
	UTexture2D* LoadFactionIcon(EWorldBuilderEnemyFaction Faction);

	// Dialogs
	UVerticalBox* OpenDialog(const FText& Title, const FVector2D& Size);
	/** First step: the kind of map, because it decides which tools the builder shows. */
	void BuildMapTypeDialog();
	void AddMapTypeRow(UPanelWidget& Body, EWorldBuilderMapType Type, const FText& About);
	void AddChoiceRow(UPanelWidget& Body, const FWorldBuilderChoiceRow& Choice);
	/**
	 * @brief Second step of a co-op map: who the enemy is, because it decides which units the builder offers for it.
	 * @param bIsNewMap False when the open map becomes a co-op map.
	 */
	void BuildFactionDialog(bool bIsNewMap);
	/** Last step: name, size and landscape. */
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
	void HandleMapFull();
	/** Writes the recovery copy when it is time. */
	void TickAutosave();
	/** The changes of the map are on disk or not wanted any more. */
	void SettleChanges() const;
	void RestoreLeftCopy();
	void DiscardLeftCopy(bool bIsFirstMap);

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
	TObjectPtr<UWorldBuilderButton> M_ColumnGrip = nullptr;

	UPROPERTY()
	TObjectPtr<UWidget> M_UnitWindow = nullptr;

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
	TObjectPtr<UImage> M_CheckBadge = nullptr;

	FWorldBuilderMapCheck M_MapCheck;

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

	UPROPERTY()
	TObjectPtr<UW_WorldBuilderTriggers> M_TriggerScreen = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilderCuttingRoom> M_CuttingRoom = nullptr;

	FWorldBuilderSoundImports M_SoundImports;

	// What the cutting room covers, and how it was before.
	TArray<TPair<TWeakObjectPtr<UWidget>, ESlateVisibility>> M_HiddenForFilm;
	bool bM_HadFilmSelection = false;

	EWorldBuilderTool M_ToolBeforeTriggers = EWorldBuilderTool::Sculpt;
	TOptional<FWorldBuilderTriggerReturn> M_TriggerReturn;

	// In the new map dialog; it keeps its place while the dialog is built again.
	UPROPERTY()
	TObjectPtr<UScrollBox> M_LandscapeList = nullptr;

	// The skirmish lobby that Play opened; it removes itself.
	TWeakObjectPtr<UUserWidget> M_Lobby;

	// Loaded palette pictures, kept so that they do not unload between rebuilds.
	UPROPERTY()
	TMap<FSoftObjectPath, TObjectPtr<UTexture2D>> M_Pictures;

	FString M_PanelKey;
	// Keeps the palette's scroll position while the same list stays open.
	FString M_ScrollKey;
	FString M_UnitWindowKey;
	// The canvas owns the panel while it is open.
	TWeakObjectPtr<UWidget> M_ViewPanel;
	FString M_ViewPanelKey;
	bool bM_IsViewOpen = false;
	// The open category of each part of the catalog.
	TMap<EWorldBuilderPalette, EWorldBuilderCategory> M_Categories;
	bool bM_ShowsAll = false;
	EWorldBuilderLightSection M_LightSection = EWorldBuilderLightSection::Sun;
	// The light or fog that was selected when the light panel was last built.
	int32 M_LightSelection = INDEX_NONE;
	EWorldBuilderLampKind M_PlacedLamp = EWorldBuilderLampKind::StreetLamp;
	// Catalog ids whose tiles follow in the next frames.
	TArray<FName> M_TilesToAdd;
	float M_KeptScroll = 0.f;
	// In rivet gaps, so the frame of the column stays whole.
	int32 M_ColumnExtra = 0;
	bool bM_IsWidening = false;
	bool bM_IsCategoryListOpen = false;
	FWorldBuilderPlaceList M_PlaceList;
	FString M_Search;
	EWorldBuilderUnitFilter M_UnitFilter = EWorldBuilderUnitFilter::All;
	// In metres, as the status bar shows it.
	TOptional<FIntPoint> M_ShownPoint;
	float M_SteepAngle = 30.f;
	bool bM_NeedsRefresh = true;
	bool bM_IsDialogOpen = false;
	// What comes when the player closes the open dialog with Escape instead of one of its buttons.
	TFunction<void()> M_AfterEscape;
	double M_MessageUntil = 0.0;
	FText M_SoundImportMessage;
	// What the screen looked like before the intro took it.
	TArray<TPair<TWeakObjectPtr<UWidget>, ESlateVisibility>> M_HiddenForShots;
	TArray<TFunction<void()>> M_NextTick;
	FWorldBuilderAutosave M_Autosave;
	// Read from the file at the first use.
	TOptional<TArray<FWorldBuilderBrushSet>> M_BrushSets;
	uint32 M_BrushSetsRevision = 0;
	// In the field for the name of a new one.
	FString M_BrushSetName;

	// New map dialog
	EWorldBuilderMapType M_NewType = EWorldBuilderMapType::Skirmish;
	EWorldBuilderEnemyFaction M_NewFaction = EWorldBuilderEnemyFaction::Soviet;
	FString M_NewName;
	int32 M_NewComponents = WorldBuilderLimits::MediumMapComponents;
	FName M_NewLandscape;
};
