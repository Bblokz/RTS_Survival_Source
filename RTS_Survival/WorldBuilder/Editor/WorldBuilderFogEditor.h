// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"

class AWorldBuilderObjectStage;
struct FWorldBuilderDocument;
struct FWorldBuilderEdit;

/**
 * @brief The local fog of the light tool. UWorldBuilderEditor hands it the mouse and shows the changes. A click places a
 * square after SetIsPlacing; otherwise it selects one, which can then be dragged by its middle, sides and corners.
 */
class FWorldBuilderFogEditor
{
public:
	/**
	 * @param AddEdit Takes finished changes into the undo history.
	 * @param ShowFog Runs after every change of the fog, also in the middle of a drag.
	 */
	void Begin(FWorldBuilderDocument& Document, TFunction<void(FWorldBuilderEdit&&)> AddEdit, TFunction<void()> ShowFog);

	// Mouse
	/** @param bPlacesMore Goes on placing after this square. */
	void Press(const FVector2D& Ground, bool bPlacesMore);
	void Hold(const FVector2D& Ground);
	void Release();
	/** Stops placing first, then clears the selection. */
	void Cancel();

	// Actions
	void SetIsPlacing(bool bIsPlacing);
	void Select(int32 Key);
	void DeleteSelected();
	/** Puts a copy beside the selected square and selects it. */
	void DuplicateSelected();
	/**
	 * @brief Puts a copy of a square on the map and selects it.
	 * @param Copied Its key is not used, so the square may be gone from the map.
	 * @return False when the map is full.
	 */
	bool Paste(const FWorldBuilderFog& Copied, const FVector2D& Position);
	/** Turns the selected square, or the next one while placing. */
	void RotateSelected(float DeltaYaw);
	/** The look of the selected square, and of the next one. */
	void SetLook(const FWorldBuilderFogLook& Look, bool bIsFinal);
	/**
	 * @brief Changes the selected square from the panel.
	 * @param Change Its result is brought back into the limits.
	 * @param bIsFinal False while a slider moves; the whole move becomes one undo step.
	 */
	void ChangeSelected(TFunctionRef<void(FWorldBuilderFog&)> Change, bool bIsFinal);
	void FinishEdit();
	/** @return Whether a slider is held, so that the value may not stay. */
	bool GetIsChanging() const { return M_PendingBefore.IsSet(); }
	/** Call after undo and redo: the selection can be gone. */
	void CheckSelection();

	const FWorldBuilderFog* GetSelected() const;
	/** @return The look that the panel shows: that of the selected square, or of the next one. */
	const FWorldBuilderFogLook& GetLook() const { return M_Next.Look; }
	bool GetIsPlacing() const { return bM_IsPlacing; }
	bool GetIsFull() const;

	/** Draws the frames of all squares and what can be dragged on the selected one, or the next square at the cursor. */
	void Draw(const TOptional<FVector2D>& Cursor, AWorldBuilderObjectStage& Stage) const;

private:
	FWorldBuilderFog* FindSelected();
	void Edit(const FText& Label, TFunctionRef<void()> Change, bool bIsFinal);
	void Place(const FVector2D& Ground);
	void AddCopy(const FText& Label, const FWorldBuilderFog& Square, const FVector2D& Position);
	void Pick(const FVector2D& Ground);
	FVector2D ClampToMap(const FVector2D& Position) const;
	static double GetReach(const FWorldBuilderFog& Square);
	static void DrawSelected(const FWorldBuilderFog& Square, AWorldBuilderObjectStage& Stage);

	FWorldBuilderDocument* M_Document = nullptr;
	TFunction<void(FWorldBuilderEdit&&)> M_AddEdit;
	TFunction<void()> M_ShowFog;

	// Size, direction and look of the next square; those of the last one that was selected.
	FWorldBuilderFog M_Next;
	int32 M_SelectedKey = INDEX_NONE;
	bool bM_IsPlacing = false;

	bool bM_IsDragging = false;
	bool bM_HasMoved = false;
	FVector2D M_PressGround = FVector2D::ZeroVector;
	// The square when the drag began, and which side or corner is held; none moves the whole square.
	FWorldBuilderFog M_DragStart;
	FIntPoint M_Handle = FIntPoint::ZeroValue;

	// The squares before a change that still goes on.
	TOptional<TArray<FWorldBuilderFog>> M_PendingBefore;
	FText M_PendingLabel;
};
