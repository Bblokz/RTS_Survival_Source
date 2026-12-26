// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmHandles.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmLibrary.h"
#include "WorldBuilderRowWindow.h"

#include "W_WorldBuilderCuttingRoom.generated.h"

class AWorldBuilderController;
class UAudioComponent;
class UBorder;
class UCanvasPanel;
class UHorizontalBox;
class UProgressBar;
class USizeBox;
class UScrollBox;
class UVerticalBox;
class UW_WorldBuilder;
class UW_WorldBuilderFilmTitles;
class UW_WorldBuilderSoundWindow;
class UWorldBuilderFileDrop;
class UWorldBuilderButton;
class UWorldBuilderEditor;
class UWorldBuilderField;
class UWorldBuilderFilmMap;
class UWorldBuilderFilmPreview;
class UWorldBuilderPictureButton;
class UWorldBuilderPictureFrame;
class UWorldBuilderShotPictures;
class UWorldBuilderSlider;
class UWorldBuilderSoundList;
class UWorldBuilderTextArea;
class UWorldBuilderTimeline;
struct FWorldBuilderDocument;
struct FWorldBuilderParts;
struct FWorldBuilderSoundImportLine;
struct FWorldBuilderSoundWindowResult;

/** The parts of the cutting room that change while it is open. */
USTRUCT()
struct FWorldBuilderCuttingRoomWidgets
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWorldBuilderPictureFrame> Frame = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilderFilmTitles> Titles = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTimeline> Timeline = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderFilmMap> Map = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> ListCount = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderField> Search = nullptr;

	// In the order of EWorldBuilderFilmTrack.
	UPROPERTY()
	TArray<TObjectPtr<UWorldBuilderPictureButton>> Tracks;

	UPROPERTY()
	TObjectPtr<UScrollBox> List = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderPictureButton> Mine = nullptr;

	UPROPERTY()
	TObjectPtr<UVerticalBox> MineFooter = nullptr;

	UPROPERTY()
	TObjectPtr<USizeBox> DropPlate = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> SoundBytes = nullptr;

	UPROPERTY()
	TObjectPtr<UProgressBar> SoundUsage = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> SettingsNote = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> Settings = nullptr;

	// Of the settings of a title: it gets the keyboard when the title is new.
	UPROPERTY()
	TObjectPtr<UWorldBuilderTextArea> TitleText = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> ShotCount = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> FilmName = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderButton> FilmButton = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderPictureButton> Arrow = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderPictureButton> Blade = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderPictureButton> Magnet = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderPictureButton> Play = nullptr;

	UPROPERTY()
	TObjectPtr<UImage> PlayPicture = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Time = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> WholeTime = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderSlider> Zoom = nullptr;

	UPROPERTY()
	TObjectPtr<UWidget> Popup = nullptr;

	// Follows the mouse with the name of what is dragged.
	UPROPERTY()
	TObjectPtr<UBorder> DragPlate = nullptr;
};

/** A line of the list that is on the screen. */
struct FWorldBuilderLibraryLine
{
	TWeakObjectPtr<UWorldBuilderButton> Button;
	int32 Item = INDEX_NONE;
};

/** A line of the list that the mouse holds. */
struct FWorldBuilderLibraryDrag
{
	int32 Item = INDEX_NONE;
	FVector2D PressedAt = FVector2D::ZeroVector;
	bool bHasBegun = false;
};

/** One line of a small menu. */
struct FWorldBuilderFilmChoice
{
	FText Name;
	TFunction<void()> Action;
	bool bIsChosen = false;
	bool bCanClick = true;
};

/**
 * @brief The cutting room, the screen of the Films tool: a list with a search at the left, the game itself in the middle, a small map
 * and the settings at the right, and the timeline below. It lies between the toolbar and the status bar of UW_WorldBuilder and changes
 * the map only through FWorldBuilderFilmEditor. Docs/WorldBuilder/CuttingRoom.md describes it.
 */
UCLASS()
class UW_WorldBuilderCuttingRoom : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call right after creating the widget. */
	void InitScreen(UW_WorldBuilder& Builder, AWorldBuilderController& Controller, UWorldBuilderEditor& Editor);
	/** Brings the widgets up to date; runs before each frame. The automatic tests call it when nothing is drawn. */
	void UpdateWidgets();
	/** Moves the playhead of a film that plays, and the camera with it. The controller calls it every frame. */
	void TickFilm(float DeltaSeconds);

	bool GetIsPlaying() const { return bM_IsPlaying; }
	void TogglePlay();
	/** Stops a sound of the list that is heard; otherwise plays or stops the film. */
	void PressSpace();
	void StopPlaying();
	/** Plays a sound of the list that is shown, or stops it. @return Whether it is heard now. */
	bool ListenToSound(const FString& SoundId);
	bool GetIsListening() const { return M_HeardItem != INDEX_NONE; }
	/** Holds the film while a dialog is open. */
	void Pause();
	/** Ends sounds, titles and light, and gives the game the whole screen, for as long as something else needs it. */
	void Suspend();

	/** @return Whether the mouse is on the picture, so that it may move the camera. */
	bool GetIsMouseOnPicture() const;
	/** The left button in the picture: takes hold of a camera or an effect there. */
	void PressPicture(const FVector2D& Ground, bool bOnlyEnd);
	void HoldPicture(const FVector2D& Ground);
	void ReleasePicture();

	/** Closes a menu, ends a drag or lets go of what is chosen. */
	void HandleEscape();
	/** Adds a shot that starts and ends with what the picture shows. */
	void AddShotFromView();
	void AddFlag();
	/** Gives the start or the end of the chosen shot what the picture shows. */
	void TakeView(bool bForEnd);
	/** Adds a cut at the playhead: to the chosen piece, or else to the shot there. */
	void SplitAtPlayhead();
	void DeleteSelected();
	void DuplicateSelected();
	void JumpToEdge(bool bForward);
	void JumpTo(float Seconds);
	void JumpToStart() { JumpTo(0.f); }
	void JumpToEnd();
	void SetTool(EWorldBuilderFilmTool Tool);
	void ToggleMagnet();
	/** @return Whether the mouse drags something in the list, on the timeline or on the small map. */
	bool GetIsDragging() const;
	bool GetHasSelection() const;
	/** Shows the film on the whole screen. */
	void PlayFullScreen();

	// The list.
	void SearchLibrary(const FString& Text);
	/** @param Track Unset for all of them. */
	void ShowTrack(const TOptional<EWorldBuilderFilmTrack>& Track);
	void ShowMine();
	/**
	 * @brief Starts a batch for the current map and film.
	 * @param FilePaths Local files or folders selected by the player.
	 * @param PiecesAt Where the batch lands in the film, or unset for the library alone.
	 * @param Track A sound row, or unset to guess.
	 */
	void ImportFiles(const TArray<FString>& FilePaths, const TOptional<float>& PiecesAt, const TOptional<EWorldBuilderFilmTrack>& Track);
	bool GetIsImporting() const;
	bool SelectOwnSound(const FString& Id);
	bool OpenSoundWindow(const FString& Id);
	UW_WorldBuilderSoundWindow* GetSoundWindow() const { return M_SoundWindow; }
	/** @return Whether these files can be dropped here. */
	bool HoverFiles(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition);
	void LeaveFiles();
	/** @return Whether the sound window takes this key. */
	bool HandleSoundWindowKey(const FKey& Key, bool bIsRepeat = false);

	const TArray<FWorldBuilderLibraryItem>& GetLibrary() const { return M_Library; }
	/** @return What the search found, as places in the library. */
	const TArray<int32>& GetFound() const { return M_Found; }
	/** @param Seconds Where on the timeline. @return Whether there was room. */
	bool AddLibraryItem(int32 Item, float Seconds);
	/** Opens the list of films. */
	void OpenFilmList();
	void ClosePopup();
	bool GetIsPopupOpen() const { return IsValid(M_Widgets.Popup); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	FWorldBuilderParts Parts() const;
	FWorldBuilderFilmEditor& Film() const;
	const FWorldBuilderMission& Mission() const;
	bool GetIsReady() const;
	UTexture2D* LoadIcon(const TCHAR* Name) const;
	/** Clicks change widgets in the next frame, never inside the clicked button's own event. */
	void RunNextTick(TFunction<void()> Action) { M_NextTick.Add(MoveTemp(Action)); }

	// Layout: W_WorldBuilderCuttingRoom_Layout.cpp.
	void BuildTree();
	/** A steel frame. @param Header What stands in its first line. @return The column below it. */
	UVerticalBox* AddPanel(const FAnchors& Anchors, const FMargin& Offsets, UWidget& Header, const FMargin& Inside);
	UWidget* MakeBand(const FText& Caption, UTextBlock*& OutNote) const;
	void BuildLibraryPanel();
	void BuildMapPanel();
	void BuildDock();
	void AddDockTools(UHorizontalBox& Row);
	void AddDockPlayer(UHorizontalBox& Row);
	void AddDockZoom(UHorizontalBox& Row);
	void AddDockGap(UHorizontalBox& Row, float Width) const;
	UWorldBuilderPictureButton* AddDockButton(UHorizontalBox& Row, const TCHAR* Icon, const FText& Tip, TFunction<void()> Action,
	                                          TObjectPtr<UImage>* OutPicture = nullptr) const;
	void RefreshDock();

	// The list: W_WorldBuilderCuttingRoom_Library.cpp.
	void MakeLibrary();
	void RefillList();
	void AddLibraryLine(int32 Item);
	UWidget* MakeListenButton(int32 Item);
	void ClickLibraryLine(int32 Item);
	/** Plays a sound of the list, or stops it. */
	void Listen(int32 Item);
	void StopListening();
	void UpdateListening();
	void UpdateDrag();
	void BeginDrag();
	void FollowDrag(const FVector2D& Mouse);
	void DropDrag(const FVector2D& Mouse);
	void StopDrag();

	// Imports and their settings: W_WorldBuilderCuttingRoom_OwnSounds.cpp.
	void BindFileDrop(UWorldBuilderFileDrop& Drop);
	bool GetIsInRoom(const FVector2D& ScreenPosition) const;
	bool GetCanDropFiles(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition) const;
	void DropFiles(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition);
	TOptional<EWorldBuilderFilmTrack> FindDropTrack(const FVector2D& ScreenPosition) const;
	void ChooseSoundFiles();
	void BuildMineTab(UHorizontalBox& Tabs);
	void BuildMineFooter(UVerticalBox& Body);
	UWidget* MakeDropPlate();
	void RefreshMine();
	void UpdateOwnSounds();
	void FindLibraryItems();
	void AddImportLines();
	void AddImportLine(const FWorldBuilderSoundImportLine& Line);
	void DismissImportLine(int64 Key);
	void ClearOwnSoundSelection();
	void RemoveOwnSound();
	const FWorldBuilderOwnSound* FindOwnSound(const FString& Id) const;
	const FWorldBuilderOwnSound* GetSelectedOwnSound() const;
	void BuildOwnSoundSettings(UPanelWidget& Body, const FWorldBuilderOwnSound& Sound);
	void AddOwnSoundTracks(UPanelWidget& Body, const FWorldBuilderOwnSound& Sound);
	void AddOwnSoundActions(UPanelWidget& Body, const FWorldBuilderOwnSound& Sound);
	void BindSoundWindow(UW_WorldBuilderSoundWindow& Window);
	void UpdateSoundWindow();
	void CancelSoundWindow();
	void CloseSoundWindow();
	void AcceptSoundWindow(const FWorldBuilderSoundWindowResult& Result);
	bool GetIsEditingSoundInMap() const;

	// Menus: W_WorldBuilderCuttingRoom_Popup.cpp.
	/** @param Place Of the upper left corner in this widget. */
	void OpenChoices(const FVector2D& Place, float Width, const TArray<FWorldBuilderFilmChoice>& Choices);
	void OpenMenu(const FVector2D& ScreenPosition);
	void OpenPresetList(const UWidget& Below);
	/** @return The place in this widget below another one. */
	FVector2D FindPlaceBelow(const UWidget& Other) const;
	void OpenFilm(int32 Number);

	// Settings: W_WorldBuilderCuttingRoom_Settings.cpp.
	FString MakeSettingsKey() const;
	void RefreshSettings();
	bool GetIsUsingSettings() const;
	void BuildFilmSettings(UPanelWidget& Body);
	void BuildShotSettings(UPanelWidget& Body, const FWorldBuilderShot& Shot);
	void AddShotViewSettings(UPanelWidget& Body, const FWorldBuilderView& View);
	void BuildMarkerSettings(UPanelWidget& Body, const FWorldBuilderFilmMarker& Marker);
	void BuildClipSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip);
	void BuildTitleSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip);
	void BuildSoundSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip);
	void BuildEffectSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip);
	void AddLightSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip);
	void AddFades(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip);
	void AddClipSlider(UPanelWidget& Body, const FText& Label, const FVector2f& Range, float FWorldBuilderFilmClip::* Value,
	                   TFunction<FText(float)> Format, float Step);
	void AddMarkerColors(UPanelWidget& Body, const FWorldBuilderFilmMarker& Marker);
	/** Changes a view of the chosen shot, and shows it. */
	void EditView(TFunctionRef<void(FWorldBuilderView&)> Change, bool bIsFinal);
	/** Goes to the chosen piece when the playhead is elsewhere, so that the picture shows what changes. */
	void ShowClip();

	// The picture.
	void ShowView(const FWorldBuilderView& View);
	void FollowFilm();
	void ShowHandle(const FWorldBuilderFilmHandle& Handle);
	void UpdatePicture();
	double GetHalfExtentCm() const;

	UPROPERTY()
	FRTSSteelSkin M_Skin;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Canvas = nullptr;

	UPROPERTY()
	FWorldBuilderCuttingRoomWidgets M_Widgets;

	TWeakObjectPtr<UW_WorldBuilder> M_Builder;
	TWeakObjectPtr<AWorldBuilderController> M_Controller;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderFilmPreview> M_Preview = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderShotPictures> M_ShotPictures = nullptr;

	// The sound of the list that the player listens to.
	UPROPERTY()
	TObjectPtr<UAudioComponent> M_Listening = nullptr;

	TArray<TFunction<void()>> M_NextTick;

	TArray<FWorldBuilderLibraryItem> M_Library;
	TArray<int32> M_Found;
	TArray<FWorldBuilderLibraryLine> M_Lines;
	FWorldBuilderRowWindow M_Rows;
	TOptional<EWorldBuilderFilmTrack> M_Track;
	FString M_Search;
	int32 M_ChosenItem = INDEX_NONE;
	int32 M_HeardItem = INDEX_NONE;
	double M_LastClickSeconds = 0.0;
	FWorldBuilderLibraryDrag M_Drag;
	bool bM_NeedsList = true;

	bool bM_ShowsMine = false;
	bool bM_FilesOverPlate = false;
	bool bM_FilesOverTimeline = false;
	bool bM_ChoosingSoundFiles = false;
	bool bM_RevealOwnSound = false;
	bool bM_UsesCompactDropPlate = false;
	int32 M_VisibleImportLines = 0;
	int64 M_LastSoundBytes = INDEX_NONE;
	FString M_ChosenSoundId;
	FString M_SettingsSoundId;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilderSoundWindow> M_SoundWindow = nullptr;

	FString M_WindowSoundId;
	// A reload can keep the map id while the window still holds a copy of the old sound.
	const FWorldBuilderDocument* M_WindowDocument = nullptr;
	FGuid M_WindowDocumentId;
	bool bM_CancelsSoundWindow = false;

	// What the buttons over the timeline show now.
	FString M_DockLook;
	FString M_SettingsKey;
	FWorldBuilderFilmItem M_SettingsItem;
	// Which view of the chosen shot the sliders change.
	bool bM_EditsEnd = false;
	bool bM_FocusesTitle = false;
	bool bM_IsFollowingZoom = false;

	bool bM_IsPlaying = false;
	// The picture shows the film at the playhead, until the player moves the camera.
	bool bM_FollowsFilm = false;
	float M_ShownSeconds = 0.f;
	FWorldBuilderView M_ShownView;

	// What the mouse holds in the picture, and from there to the cursor.
	TOptional<FWorldBuilderFilmHandle> M_Held;
	FVector2D M_HeldOffset = FVector2D::ZeroVector;
	FVector2D M_HeldFrom = FVector2D::ZeroVector;
	bool bM_HasMovedHeld = false;
};
