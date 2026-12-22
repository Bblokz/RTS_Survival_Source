// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

class AWorldBuilderObjectStage;
class UWorldBuilderCatalog;
class UWorldBuilderTerrain;
struct FWorldBuilderEdit;
struct FWorldBuilderPointer;

/** What a click does while the enemy tool is open. */
enum class EWorldBuilderEnemyClick : uint8
{
	Select,
	PlaceGroup,
	AddRoutePoint
};

/**
 * @brief The points, enemy and objective tools of the builder: selects, places and changes points, groups, routes and
 * objectives. Part of UWorldBuilderEditor, which gives it the mouse and puts its edits into the undo history.
 */
class FWorldBuilderMissionEditor
{
public:
	/** @param AddEdit Receives each finished change; the document already has it. */
	void Begin(FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, TFunction<void(FWorldBuilderEdit&&)> AddEdit);

	// Mouse
	void PressEnemy(const FVector2D& Ground);
	void HoldEnemy(const FVector2D& Ground);
	void ReleaseEnemy();
	/** Takes hold of the point under the cursor, or places a new one. */
	void PressPoint(const FVector2D& Ground);
	void HoldPoint(const FVector2D& Ground);
	void ReleasePoint();
	/** Adds what is under the cursor to the selected objective, or takes it out again. */
	void PressObjective(const FVector2D& Ground, const FWorldBuilderObject* ObjectUnderCursor);
	/** Right click. @return False when there was nothing left to cancel. */
	bool Cancel();

	// Actions
	void StartPlacing(EWorldBuilderGroupType Type);
	void StartRoute();
	void SelectGroup(int32 Key);
	void SelectPoint(int32 Key);
	/** Everything that was tied to the point stays where it is. */
	void DeleteSelectedPoint();
	void RenameSelectedPoint(const FString& Name, bool bIsFinal);
	/** Places a force at a point and selects it; one with a route goes on with adding stops. */
	void PlaceGroupAtPoint(EWorldBuilderGroupType Type, int32 PointKey);
	/**
	 * @brief Ties a place of the selected group to a point.
	 * @param Stop Index in the route, or INDEX_NONE for where the group appears.
	 * @param PointKey The point, or INDEX_NONE to give the place its own position again.
	 */
	void SetPlace(int32 Stop, int32 PointKey);
	void AddStopAtPoint(int32 PointKey);
	void RemoveStop(int32 Stop);
	/** Swaps a stop with the one before it. */
	void MoveStopUp(int32 Stop);
	void SelectObjective(int32 Index);
	/** Deletes the selected stop of the route, or else the selected group. */
	void DeleteSelected();
	void DeleteSelectedGroup();
	void RotateSelected(float DeltaYaw);
	void ClearSelection();
	void AddObjective();
	void RemoveObjective(int32 Index);
	/**
	 * @brief Changes the mission.
	 * @param Change Receives the mission of the document.
	 * @param bIsFinal False while the player still drags a slider or types; the undo step follows with the final value.
	 */
	void Edit(const FText& Label, TFunctionRef<void(FWorldBuilderMission&)> Change, bool bIsFinal = true);
	void EditSelectedGroup(const FText& Label, TFunctionRef<void(FWorldBuilderGroup&)> Change, bool bIsFinal = true);
	/** Closes a change that is still waiting for its final value. */
	void FinishEdit();
	/** Call after undo and redo: what was selected may be gone. */
	void CheckSelection();

	void DrawGroups(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const;
	void DrawPoints(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const;
	/** Marks the point that a click at this place would use. */
	void DrawSnap(const FVector2D& Ground, AWorldBuilderObjectStage& Stage) const;
	void DrawObjectiveTargets(AWorldBuilderObjectStage& Stage) const;

	// State
	EWorldBuilderEnemyClick GetClick() const { return M_Click; }
	EWorldBuilderGroupType GetPlacedType() const { return M_PlacedType; }
	int32 GetSelectedKey() const { return M_SelectedKey; }
	const FWorldBuilderGroup* GetSelectedGroup() const;
	int32 GetSelectedObjective() const { return M_SelectedObjective; }
	int32 GetSelectedPointKey() const { return M_SelectedPointKey; }
	const FWorldBuilderPoint* GetSelectedPoint() const;

	static const FLinearColor& GetColor(EWorldBuilderGroupType Type);
	static const FLinearColor& GetPointColor();
	// Height above the ground at which the screen writes the name of a point.
	static constexpr double PointHeightCm = 700.0;

private:
	int32 FindGroupNear(const FVector2D& Ground) const;
	int32 FindPointNear(const FVector2D& Ground, double RadiusCm) const;
	/** @return The point near a place, or the place itself inside the map. */
	FWorldBuilderStop SnapToPoint(const FVector2D& Ground) const;
	void PlaceGroup(const FWorldBuilderStop& Place, EWorldBuilderGroupType Type, bool bWithRoute);
	void AddStop(const FWorldBuilderStop& Stop);
	FVector2D ClampToMap(const FVector2D& Position) const;
	void DrawGroup(const FWorldBuilderGroup& Group, AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const;
	/** A line that follows the ground. */
	static void DrawGroundLine(const FVector2D& From, const FVector2D& To, const FLinearColor& Color, float WidthCm,
	                           AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain);

	// Owned by the editor, which outlives this.
	FWorldBuilderDocument* M_Document = nullptr;
	TWeakObjectPtr<const UWorldBuilderCatalog> M_Catalog;
	TFunction<void(FWorldBuilderEdit&&)> M_AddEdit;

	EWorldBuilderEnemyClick M_Click = EWorldBuilderEnemyClick::Select;
	EWorldBuilderGroupType M_PlacedType = EWorldBuilderGroupType::Guard;
	int32 M_SelectedKey = INDEX_NONE;
	// Stop in the route of the selected group that the player clicked; none means the group itself.
	int32 M_SelectedStop = INDEX_NONE;
	int32 M_SelectedPointKey = INDEX_NONE;
	int32 M_SelectedObjective = INDEX_NONE;
	bool bM_IsDragging = false;
	// A click alone must not move anything, or pull it to a point.
	bool bM_HasMoved = false;
	FVector2D M_PressGround = FVector2D::ZeroVector;
	// From the cursor to what it holds.
	FVector2D M_DragOffset = FVector2D::ZeroVector;

	FText M_PendingLabel;
	TOptional<FWorldBuilderMission> M_PendingBefore;
};
