// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WorldBuilderCameraViews.h"
#include "WorldBuilderEditor.h"

#include "WorldBuilderController.generated.h"

class AWorldBuilderCameraPawn;
class UW_WorldBuilder;
class UW_WorldBuilderCuttingRoom;
class UW_WorldBuilderFilmTitles;
class UWorldBuilderFilmPreview;
class UWorldBuilderSession;

/**
 * @brief Turns mouse and keys into builder actions and camera movement. AWorldBuilderGameMode uses it; the map comes from
 * UWorldBuilderSession (a new map when the level was opened directly).
 */
UCLASS()
class AWorldBuilderController : public APlayerController
{
	GENERATED_BODY()

public:
	AWorldBuilderController();

	UWorldBuilderEditor* GetEditor() const { return M_Editor; }
	UW_WorldBuilder* GetBuilderWidget() const { return M_Widget; }
	virtual void PlayerTick(float DeltaTime) override;

	/** @return Whether the mouse is on the ground of the map; a panel or dialog under it hides the ground. */
	bool GetGroundUnderMouse(FVector& OutGround) const;

	FWorldBuilderView GetCameraView() const;
	void SetCameraView(const FWorldBuilderView& View);
	/** Keeps the present view of the map under one of the keys F1 to F4. */
	void KeepCameraView(int32 Slot);
	/** Moves the camera to a view that was kept. */
	void ShowKeptCameraView(int32 Slot);
	/** Flies the camera along shots of the intro, without the panels, and then back to where it was. */
	void ShowShots(const TArray<FWorldBuilderShot>& Shots);
	/** The same for a film of the map, with its titles, sounds and light. */
	void ShowFilm(int32 Number);
	/**
	 * @brief Puts the camera where a film has it.
	 * @param bIsAtOnce Whether it may not glide there over the hills, as after a cut.
	 * @param Shake How far it is pushed aside, as parts of its distance.
	 */
	void ShowFilmView(const FWorldBuilderView& View, bool bIsAtOnce, const FVector2D& Shake, float DeltaTime);
	/** @return Whether the mouse is over the ground now, no matter what lies over it. */
	bool FindGroundAtMouse(FVector& OutGround) const;
	bool GetIsShowingShots() const { return not M_ShownShots.IsEmpty(); }

	/** Gives the keyboard back to the camera after a text field was used. */
	void FocusGame();

	/** For the pictures of the automatic test: the mouse is taken to be here, in pixels. Unset, the real one counts. */
	void SetTestMouse(const TOptional<FVector2D>& Pixels) { M_TestMouse = Pixels; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** The window was closed without a question: the builder offers these changes when it is opened again. */
	void KeepUnsavedChanges(UWorldBuilderSession& Session) const;

private:
	void OpenMap();
	void OpenMap_InitEditor();
	void OpenMap_InitWidget();
	bool GetIsValidEditor() const;
	bool GetIsControlDown() const;
	bool GetIsShiftDown() const;
	/** Outside a Shipping build the engine uses F1 to F4 for its view modes. */
	void BeginPlay_FreeViewKeys() const;
	FWorldBuilderPointer ReadPointer() const;
	/** While a dialog or the lobby is open, only Escape works here. */
	void TickDialog();
	/** Drops the mouse button that was held, for when something else takes the input. */
	void DropMouse();
	/** Any click, Space or Escape stops the shots. */
	void TickShownShots(float DeltaTime);
	void StopShownShots();
	void TickShownFilm(float DeltaTime);
	void EndShownFilm();
	void TickCuttingRoom(UW_WorldBuilderCuttingRoom& Room, float DeltaTime);
	/** The cameras in the picture can be dragged. */
	void TickPictureMouse(UW_WorldBuilderCuttingRoom& Room, const FWorldBuilderPointer& Pointer);
	void TickFilmKeys(UW_WorldBuilderCuttingRoom& Room);
	void TickFilmControlKeys(UW_WorldBuilderCuttingRoom& Room);
	void TickCamera(const FWorldBuilderPointer& Pointer, bool bIsTyping, float DeltaTime);
	void TickCameraMouse(const FWorldBuilderPointer& Pointer);
	void TickMouseTools(const FWorldBuilderPointer& Pointer, float DeltaTime);
	/** Call for every press of the left button on the map. @return Whether it follows another one at the same place. */
	bool TakeDoubleClick(const FVector2D& Screen);
	void TickKeys();
	void TickControlKeys();
	void TickViewKeys();
	void TickCameraKeys();
	void TickToolKeys();
	/** R, S and G shape what is selected for as long as they are held. */
	void TickHeldKey(const FWorldBuilderPointer& Pointer, bool bIsTyping);
	/** @return Whether a key was used; the dialog it may have opened takes the input from then on. */
	bool TickFileKeys();

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilder> M_Widget = nullptr;

	// Empty unless the camera flies along them right now.
	TArray<FWorldBuilderShot> M_ShownShots;
	int32 M_ShownShot = INDEX_NONE;
	float M_ShownSeconds = 0.f;
	FWorldBuilderView M_ViewBeforeShots;

	// Only while a whole film is shown, not for shots alone.
	UPROPERTY()
	TObjectPtr<UWorldBuilderFilmPreview> M_FilmPreview = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilderFilmTitles> M_FilmTitles = nullptr;

	FWorldBuilderCameraFlight M_Flight;

	FWorldBuilderPointer M_LastPointer;
	TOptional<FVector2D> M_TestMouse;
	FVector2D M_LastMouse = FVector2D::ZeroVector;
	// Right mouse button: a short click cancels, a drag moves the map.
	double M_RightDragPixels = 0.0;
	bool bM_IsPrimaryDown = false;
	double M_LastPressSeconds = 0.0;
	FVector2D M_LastPressScreen = FVector2D::ZeroVector;
	// The key that shapes the selection right now.
	TOptional<FKey> M_HeldKey;
	// Whether the button went down on the map; a press on a panel must not turn, drag or cancel anything.
	bool bM_IsRightOnMap = false;
	bool bM_IsMiddleOnMap = false;
	// A press in the picture of the cutting room.
	bool bM_IsHoldingPicture = false;
};
