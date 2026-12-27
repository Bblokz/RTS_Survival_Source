// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"

class AWorldBuilderObjectStage;
struct FWorldBuilderDocument;
struct FWorldBuilderEdit;

/** Where the mouse is for the lights: their bulbs hang in the air, so the ground alone is not enough. */
struct FWorldBuilderLampMouse
{
	FVector RayStart = FVector::ZeroVector;
	FVector RayDirection = FVector::DownVector;
	// Unset over the sky.
	TOptional<FVector2D> Ground;
};

/**
 * @brief The placed lights of the light tool. UWorldBuilderEditor hands it the mouse and shows the changes. A click places a
 * light after StartPlacing; otherwise it selects one by its bulb or its foot, which can then be dragged. The ring where a
 * selected spot meets the ground can be dragged too, to aim it.
 */
class FWorldBuilderLampEditor
{
public:
	using FGetGroundZ = TFunction<double(const FVector2D&)>;

	/**
	 * @param AddEdit Takes finished changes into the undo history.
	 * @param ShowLamps Runs after every change of the lights, also in the middle of a drag.
	 */
	void Begin(FWorldBuilderDocument& Document, FGetGroundZ GetGroundZ, TFunction<void(FWorldBuilderEdit&&)> AddEdit,
	           TFunction<void()> ShowLamps);

	// Mouse
	/**
	 * @param bPlacesMore Goes on placing after this light.
	 * @return Whether the click was for a light; the selection is gone when it was not.
	 */
	bool Press(const FWorldBuilderLampMouse& Mouse, bool bPlacesMore);
	void Hold(const FVector2D& Ground);
	void Release();
	/** Stops placing first, then clears the selection. */
	void Cancel();

	// Actions
	void StartPlacing(EWorldBuilderLampKind Kind);
	void StopPlacing();
	void Select(int32 Key);
	void DeleteSelected();
	/** Puts a copy beside the selected light and selects it. */
	void DuplicateSelected();
	/**
	 * @brief Puts a copy of a light on the map and selects it.
	 * @param Copied Its key is not used, so the light may be gone from the map.
	 * @return False when the map is full.
	 */
	bool Paste(const FWorldBuilderLamp& Copied, const FVector2D& Position);
	/** Turns the selected spot, or the next one while placing. */
	void RotateSelected(float DeltaYaw);
	/**
	 * @brief Changes the selected light, or the next one while placing.
	 * @param Change Its result is brought back into the limits.
	 * @param bIsFinal False while a slider moves; the whole move becomes one undo step.
	 */
	void ChangeShown(TFunctionRef<void(FWorldBuilderLamp&)> Change, bool bIsFinal);
	void FinishEdit();
	/** @return Whether a slider is held, so that the value may not stay. */
	bool GetIsChanging() const { return M_PendingBefore.IsSet(); }
	/** Call after undo and redo: the selection can be gone. */
	void CheckSelection();

	const FWorldBuilderLamp* GetSelected() const;
	/** @return The light that the panel shows: the selected one, or the next one. */
	const FWorldBuilderLamp& GetShown() const { return M_Next; }
	bool GetIsPlacing() const { return bM_IsPlacing; }
	bool GetIsDragging() const { return bM_IsDragging; }
	bool GetIsFull() const;

	/** Draws the bulbs of all lights and what the selected one reaches, or the next light at the cursor. */
	void Draw(const TOptional<FVector2D>& Cursor, AWorldBuilderObjectStage& Stage) const;

private:
	FWorldBuilderLamp* FindSelected();
	void Edit(const FText& Label, TFunctionRef<void()> Change, bool bIsFinal);
	void Place(const FVector2D& Ground);
	void AddCopy(const FText& Label, const FWorldBuilderLamp& Lamp, const FVector2D& Position);
	void Pick(const FWorldBuilderLampMouse& Mouse);
	/** @return How far the mouse is from the bulb, as a share of what still counts as a hit. */
	double GetBulbShare(const FWorldBuilderLamp& Lamp, const FWorldBuilderLampMouse& Mouse) const;
	const FWorldBuilderLamp* FindUnderMouse(const FWorldBuilderLampMouse& Mouse) const;
	FVector2D ClampToMap(const FVector2D& Position) const;
	FVector GetBulb(const FWorldBuilderLamp& Lamp) const;
	/** @return Where the middle of a spot meets the ground as it is, or the place below its end. */
	FVector2D FindAim(const FWorldBuilderLamp& Lamp) const;
	void DrawBulb(const FWorldBuilderLamp& Lamp, const FLinearColor& Color, float WidthCm, AWorldBuilderObjectStage& Stage) const;
	void DrawReach(const FWorldBuilderLamp& Lamp, AWorldBuilderObjectStage& Stage) const;

	FWorldBuilderDocument* M_Document = nullptr;
	FGetGroundZ M_GetGroundZ;
	TFunction<void(FWorldBuilderEdit&&)> M_AddEdit;
	TFunction<void()> M_ShowLamps;

	// The next light; it looks like the last one that was selected.
	FWorldBuilderLamp M_Next;
	int32 M_SelectedKey = INDEX_NONE;
	bool bM_IsPlacing = false;

	bool bM_IsDragging = false;
	bool bM_HasMoved = false;
	// The ring of the spot is held instead of the light.
	bool bM_IsAiming = false;
	TOptional<FVector2D> M_PressGround;
	FWorldBuilderLamp M_DragStart;

	// The lights before a change that still goes on.
	TOptional<TArray<FWorldBuilderLamp>> M_PendingBefore;
	FText M_PendingLabel;
};
