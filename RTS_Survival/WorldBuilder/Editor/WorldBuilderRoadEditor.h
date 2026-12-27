// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"

class AWorldBuilderObjectStage;
class UWorldBuilderTerrain;
struct FWorldBuilderDocument;
struct FWorldBuilderEdit;

/**
 * @brief The road tool of the world builder. Clicks lay a road point by point; UWorldBuilderEditor hands it the mouse and
 * shows the changes. While an end of a road is selected the next click goes on from there.
 */
class FWorldBuilderRoadEditor
{
public:
	/**
	 * @param AddEdit Takes finished changes into the undo history.
	 * @param ShowRoads Runs after every change of the roads, also in the middle of a drag.
	 */
	void Begin(FWorldBuilderDocument& Document, TFunction<void(FWorldBuilderEdit&&)> AddEdit, TFunction<void()> ShowRoads);

	// Mouse
	/** @param bStartsNew Starts a new road here, also on top of another road. */
	void Press(const FVector2D& Ground, bool bStartsNew);
	void Hold(const FVector2D& Ground);
	void Release();
	/** Ends the road that is being laid and clears the selection. */
	void Cancel();

	// Actions
	/** Deletes the selected point, or the road when no point is selected or too few are left. */
	void DeleteSelected();
	void DeleteRoad();
	void SelectRoad(int32 Key);
	/** The kind of the selected road, or of the next one; the road takes the usual width of that kind. */
	void SetKind(EWorldBuilderRoadKind Kind);
	/** @param bIsFinal False while a slider moves; the whole move becomes one undo step. */
	void SetWidth(float WidthCm, bool bIsFinal);
	void FinishEdit();
	/** @return Whether a slider is held or a text is typed, so that the value may not stay. */
	bool GetIsChanging() const { return M_PendingBefore.IsSet(); }
	/** Call after undo and redo: the selection can be gone. */
	void CheckSelection();

	const FWorldBuilderRoad* GetSelectedRoad() const;
	int32 GetSelectedPoint() const { return M_SelectedPoint; }
	/** @return Whether the next click on open ground adds a point to a road. */
	bool GetIsLaying() const;
	/** @return Whether the last click was refused because the map or the road is full. */
	bool GetIsFull() const { return bM_IsFull; }
	EWorldBuilderRoadKind GetKind() const { return M_Kind; }
	float GetWidth() const { return M_WidthCm; }

	/** Draws the points of the selected road, and where the next click goes on. */
	void Draw(const TOptional<FVector2D>& Cursor, AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const;

private:
	FWorldBuilderRoad* FindSelectedRoad();
	/** Leaves out points that lie on each other, and takes back a change that leaves a road without length. */
	void TidyPending();
	/** Remembers which point is the last one, for CheckSelection. Call after each change of the points. */
	void NoteLastPoint();
	void Edit(const FText& Label, TFunctionRef<void()> Change, bool bIsFinal);
	bool TrySelectPoint(const FVector2D& Ground);
	/** Adds a point where the selected road was clicked between two of its points. */
	bool TryInsertPoint(const FVector2D& Ground);
	void Extend(const FVector2D& Ground);
	void StartRoad(const FVector2D& Ground);
	/** @return The road under a place, without the selected one; INDEX_NONE when there is none. */
	int32 FindRoadNear(const FVector2D& Ground, FVector2D& OutPosition) const;
	/** Puts a new end of a road in the middle of the road that it runs into. */
	FVector2D SnapToRoad(const FVector2D& Ground) const;
	FVector2D ClampToMap(const FVector2D& Position) const;

	FWorldBuilderDocument* M_Document = nullptr;
	TFunction<void(FWorldBuilderEdit&&)> M_AddEdit;
	TFunction<void()> M_ShowRoads;

	EWorldBuilderRoadKind M_Kind = EWorldBuilderRoadKind::Asphalt;
	float M_WidthCm = 900.f;
	int32 M_SelectedKey = INDEX_NONE;
	int32 M_SelectedPoint = INDEX_NONE;
	int32 M_LastPoint = INDEX_NONE;
	// The first click of a new road; a road needs two points before it is on the map.
	TOptional<FVector2D> M_FirstPoint;
	bool bM_IsFull = false;

	bool bM_IsDragging = false;
	bool bM_HasMoved = false;
	FVector2D M_PressGround = FVector2D::ZeroVector;
	FVector2D M_DragOffset = FVector2D::ZeroVector;

	// The roads before a change that still goes on.
	TOptional<TArray<FWorldBuilderRoad>> M_PendingBefore;
	FText M_PendingLabel;
};
