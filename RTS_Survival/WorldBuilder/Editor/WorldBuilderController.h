// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WorldBuilderEditor.h"

#include "WorldBuilderController.generated.h"

class AWorldBuilderCameraPawn;
class UW_WorldBuilder;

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

	/** Gives the keyboard back to the camera after a text field was used. */
	void FocusGame();

protected:
	virtual void BeginPlay() override;

private:
	void BeginPlay_InitEditor();
	void BeginPlay_InitWidget();
	bool GetIsValidEditor() const;
	bool GetIsControlDown() const;
	bool GetIsShiftDown() const;
	FWorldBuilderPointer ReadPointer() const;
	/** While a dialog or the lobby is open, only Escape works here. */
	void TickDialog();
	void TickCamera(const FWorldBuilderPointer& Pointer, bool bIsTyping, float DeltaTime);
	void TickCameraMouse(const FWorldBuilderPointer& Pointer);
	void TickMouseTools(const FWorldBuilderPointer& Pointer, float DeltaTime);
	void TickKeys();
	void TickControlKeys();
	/** @return Whether a key was used; the dialog it may have opened takes the input from then on. */
	bool TickFileKeys();

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilder> M_Widget = nullptr;

	FWorldBuilderPointer M_LastPointer;
	FVector2D M_LastMouse = FVector2D::ZeroVector;
	// Right mouse button: a short click cancels, a drag moves the map.
	double M_RightDragPixels = 0.0;
	bool bM_IsPrimaryDown = false;
	// Whether the button went down on the map; a press on a panel must not turn, drag or cancel anything.
	bool bM_IsRightOnMap = false;
	bool bM_IsMiddleOnMap = false;
};
