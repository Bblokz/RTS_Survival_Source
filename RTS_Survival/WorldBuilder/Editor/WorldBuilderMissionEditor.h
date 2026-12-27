// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "WorldBuilderFilmEditor.h"
#include "WorldBuilderTriggerEditor.h"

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
 * @brief The points, enemy, objective and trigger tools of the builder: selects, places and changes points, groups,
 * routes, objectives and triggers. Part of UWorldBuilderEditor, which gives it the mouse and puts its edits into the undo history.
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
	/** Takes hold of the point or the edge of a region under the cursor, or places a new point. */
	void PressPoint(const FVector2D& Ground);
	void HoldPoint(const FVector2D& Ground);
	void ReleasePoint();
	/** Adds what is under the cursor to the selected objective, or takes it out again; or chooses its region. */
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
	/** What the next click on the ground places with the points tool. */
	void SetPlacedShape(EWorldBuilderRegionShape Shape) { M_PlacedShape = Shape; }
	/** Makes the selected point a region or a plain point. */
	void SetSelectedShape(EWorldBuilderRegionShape Shape);
	/** @param HalfSize To the north and to the east; a circle uses the first. */
	void SetSelectedSize(const FVector2D& HalfSize, bool bIsFinal);
	/** Places a force at a point and selects it; one of the enemy with a route goes on with adding stops. */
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
	/** Changes what the selected objective asks for, and drops what does not fit the new kind. */
	void SetObjectiveKind(EWorldBuilderObjectiveKind Kind);
	void SetObjectiveRegion(int32 PointKey);
	void SetObjectiveMinutes(float Minutes, bool bIsFinal);
	void RemoveObjective(int32 Index);
	void SelectShot(int32 Index);
	/** Opens a film (WorldBuilderFilmList) without choosing one of its shots; new shots go to its end. */
	void OpenFilm(int32 Number);
	/** Opens a film that has no shots yet. @return Its number, or INDEX_NONE when the map has no room for one more. */
	int32 StartFilm();
	/** Adds a shot that starts and ends with this view to the open film, behind the selected one, and selects it. */
	void AddShot(const FWorldBuilderView& View);
	void RemoveShot(int32 Index);
	/** Swaps a shot with the one before it and keeps it selected. */
	void MoveShotUp(int32 Index);
	/** @return The shot that comes before this one in the intro or in the same flight, or INDEX_NONE. */
	int32 FindShotBefore(int32 Index) const;
	void EditShot(const FText& Label, TFunctionRef<void(FWorldBuilderShot&)> Change, bool bIsFinal = true);
	/**
	 * @brief Changes the mission.
	 * @param Change Receives the mission of the document.
	 * @param bIsFinal False while the player still drags a slider or types; the undo step follows with the final value.
	 */
	void Edit(const FText& Label, TFunctionRef<void(FWorldBuilderMission&)> Change, bool bIsFinal = true);
	void EditSelectedGroup(const FText& Label, TFunctionRef<void(FWorldBuilderGroup&)> Change, bool bIsFinal = true);
	/**
	 * @brief Changes who the enemy is; its forces get the units of that faction in the same step of undo.
	 * @return How many kinds of unit had to change.
	 */
	int32 SetEnemyFaction(EWorldBuilderEnemyFaction Faction);
	/** Closes a change that is still waiting for its final value. */
	void FinishEdit();
	/**
	 * @brief Call after undo and redo: what was selected may be gone or have another place.
	 * @param Before The mission as it was until then, so that the selection stays on the same shot, line, piece or objective.
	 */
	void CheckSelection(const FWorldBuilderMission* Before = nullptr);
	/** @return The mission as it was when the player took hold of the slider that makes this change, or null. */
	const FWorldBuilderMission* FindBegin(const FText& Label) const;
	/** @return Whether a slider is held or a text is typed, so that the map has a value that is not final. */
	bool GetIsChanging() const { return M_PendingBefore.IsSet(); }

	void DrawGroups(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const;
	void DrawPoints(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const;
	/** Marks the point that a click at this place would use. */
	void DrawSnap(const FVector2D& Ground, AWorldBuilderObjectStage& Stage) const;
	/** The targets or the region of the selected objective. */
	void DrawObjective(AWorldBuilderObjectStage& Stage) const;
	/** Where the shots of the open film look, and the way each of them goes. */
	void DrawShots(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const;

	// State
	EWorldBuilderEnemyClick GetClick() const { return M_Click; }
	EWorldBuilderGroupType GetPlacedType() const { return M_PlacedType; }
	EWorldBuilderRegionShape GetPlacedShape() const { return M_PlacedShape; }
	int32 GetSelectedKey() const { return M_SelectedKey; }
	const FWorldBuilderGroup* GetSelectedGroup() const;
	int32 GetSelectedObjective() const { return M_SelectedObjective; }
	const FWorldBuilderObjective* GetObjective() const;
	/** @param SizeCm Distance between the lines that places snap to; zero when they do not. A point nearby comes first. */
	void SetGridSize(const double SizeCm) { M_GridSizeCm = SizeCm; }
	/** The commands of the trigger screen. */
	FWorldBuilderTriggerEditor& GetTriggers() { return M_Triggers; }
	const FWorldBuilderTriggerEditor& GetTriggers() const { return M_Triggers; }
	/** The commands of the cutting room. */
	FWorldBuilderFilmEditor& GetFilms() { return M_Films; }
	const FWorldBuilderFilmEditor& GetFilms() const { return M_Films; }
	int32 GetSelectedShot() const { return M_SelectedShot; }
	/** @return The number of the film to which new shots go. */
	int32 GetOpenFilm() const { return M_OpenFilm; }
	const FWorldBuilderShot* GetShot() const;
	int32 GetSelectedPointKey() const { return M_SelectedPointKey; }
	const FWorldBuilderPoint* GetSelectedPoint() const;

	static const FLinearColor& GetColor(EWorldBuilderGroupType Type);
	static const FLinearColor& GetPointColor();
	// Height above the ground at which the screen writes the name of a point.
	static constexpr double PointHeightCm = 700.0;

private:
	// Finds what is under the cursor the same way.
	friend class FWorldBuilderTriggerEditor;
	friend class FWorldBuilderFilmEditor;

	/** Chooses the first shot of the open film from this place of the list on, or else the last one before it. */
	void SelectShotNear(int32 Index);
	int32 FindGroupNear(const FVector2D& Ground) const;
	/** @return The nearest one of those that fit, or INDEX_NONE. */
	int32 FindGroupNear(const FVector2D& Ground, TFunctionRef<bool(const FWorldBuilderGroup&)> GetFits) const;
	int32 FindPointNear(const FVector2D& Ground, double RadiusCm) const;
	/** @return Key of a region whose edge is near the place, or INDEX_NONE. */
	int32 FindRegionEdgeNear(const FVector2D& Ground) const;
	void PlacePoint(const FVector2D& Ground);
	/** Pulls the held edge of the selected region to the cursor. */
	void FollowSelection(const FWorldBuilderMission& Before);
	void ResizeRegion(const FVector2D& Ground);
	void EditSelectedPoint(const FText& Label, TFunctionRef<void(FWorldBuilderPoint&)> Change, bool bIsFinal = true);
	void EditObjective(const FText& Label, TFunctionRef<void(FWorldBuilderObjective&)> Change, bool bIsFinal = true);
	/** @return Key of what a click would add to the selected objective, or INDEX_NONE. */
	int32 FindTarget(const FVector2D& Ground, const FWorldBuilderObject* ObjectUnderCursor) const;
	void ToggleTarget(int32 Key);
	/** @return The point near a place, or the place itself inside the map. */
	FWorldBuilderStop SnapToPoint(const FVector2D& Ground) const;
	void PlaceGroup(const FWorldBuilderStop& Place, EWorldBuilderGroupType Type, bool bWithRoute);
	void AddStop(const FWorldBuilderStop& Stop);
	/** Remembers the route and the selected stop of the selected force as they are now. */
	void NoteStop(const FWorldBuilderGroup& Group);
	/** After undo and redo: selects the stop where it stands in the route now, or lets the force go when that is not sure. */
	void FollowStop(const FWorldBuilderGroup& Group);
	FVector2D ClampToMap(const FVector2D& Position) const;
	/** @return The place inside the map, on the grid when things snap to it. */
	FVector2D SnapToGrid(const FVector2D& Position) const;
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
	EWorldBuilderRegionShape M_PlacedShape = EWorldBuilderRegionShape::None;
	int32 M_SelectedKey = INDEX_NONE;
	// Stop in the route of the selected group that the player clicked; none means the group itself.
	int32 M_SelectedStop = INDEX_NONE;
	// The route and the stop itself when that was chosen or the force last changed.
	int32 M_SelectedRouteLength = 0;
	FWorldBuilderStop M_KnownStop;
	int32 M_SelectedPointKey = INDEX_NONE;
	int32 M_SelectedObjective = INDEX_NONE;
	FWorldBuilderTriggerEditor M_Triggers;
	FWorldBuilderFilmEditor M_Films;
	int32 M_SelectedShot = INDEX_NONE;
	// The film of the selected shot, or the one that the player opened.
	int32 M_OpenFilm = 0;
	bool bM_IsDragging = false;
	// Which sides of the selected region the mouse holds: the one to the north or south, and the one to the east or west.
	bool bM_HoldsNorthEdge = false;
	bool bM_HoldsEastEdge = false;
	// A click alone must not move anything, or pull it to a point.
	bool bM_HasMoved = false;
	FVector2D M_PressGround = FVector2D::ZeroVector;
	// From the cursor to what it holds.
	// From the cursor to the middle of what is held; for the edge of a region, how much larger the region is.
	FVector2D M_DragOffset = FVector2D::ZeroVector;
	double M_GridSizeCm = 0.0;

	FText M_PendingLabel;
	TOptional<FWorldBuilderMission> M_PendingBefore;
	// Changes with several labels went into the one step of undo that is still open.
	bool bM_IsPendingMixed = false;
};
