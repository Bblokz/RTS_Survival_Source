// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderObjectCounts.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderGroundOverlay.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderFill.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"
#include "UObject/Object.h"
#include "WorldBuilderFogEditor.h"
#include "WorldBuilderGizmo.h"
#include "WorldBuilderHistory.h"
#include "WorldBuilderLampEditor.h"
#include "WorldBuilderMirror.h"
#include "WorldBuilderMissionEditor.h"
#include "WorldBuilderPathingWorker.h"
#include "WorldBuilderRoadEditor.h"
#include "WorldBuilderRow.h"
#include "WorldBuilderViewOptions.h"

#include "WorldBuilderEditor.generated.h"

class AWorldBuilderFogSheets;
class AWorldBuilderLampLights;
class AWorldBuilderObjectStage;
class AWorldBuilderRoadMeshes;
class FWorldBuilderScatterSpacing;
class UWorldBuilderCatalog;
class UWorldBuilderTerrain;
enum class EWorldBuilderPalette : uint8;
struct FWorldBuilderCatalogEntry;

UENUM(BlueprintType)
enum class EWorldBuilderTool : uint8
{
	Sculpt,
	Paint,
	Objects,
	Starts,
	Light,
	Map,
	// Only on mission and co-op maps.
	Points,
	Enemy,
	Objectives,
	EnemyAI,
	Triggers,
	// On every kind of map.
	Roads,
	// Not on skirmish maps.
	Intro,
	// On every kind of map; like Objects, they place things of the catalog.
	Units,
	Doodads
};

namespace WorldBuilderTools
{
	/** @return The tools for this kind of map. */
	TConstArrayView<EWorldBuilderTool> Get(EWorldBuilderMapType Type);
	/** @return Which part of the catalog a tool places; unset for a tool that places none of it. */
	TOptional<EWorldBuilderPalette> GetPalette(EWorldBuilderTool Tool);
	/** @return The tool that places this part of the catalog. */
	EWorldBuilderTool GetTool(EWorldBuilderPalette Palette);
}

/** Everything the player sets in the tool panels. Sizes are in metres. */
struct FWorldBuilderToolSettings
{
	EWorldBuilderTool Tool = EWorldBuilderTool::Sculpt;
	EWorldBuilderSculptMode SculptMode = EWorldBuilderSculptMode::Raise;
	EWorldBuilderBrushShape Shape = EWorldBuilderBrushShape::Circle;
	float RadiusM = 15.f;
	float Falloff = 0.6f;
	float Strength = 0.4f;
	float CliffHeightM = 5.f;
	int32 PaintLayer = 0;
	// A click fills the ground up to the slopes around it, instead of painting with the brush.
	bool bFillsArea = false;
	float FillEdgeDegrees = WorldBuilderFill::DefaultEdgeDegrees;

	// Catalog object that the next click places; none means that clicks select.
	FName PlaceId;
	bool bScatter = false;
	// What the brush scatters together; only counts while PlaceId is one of them.
	TArray<FName> BrushSet;
	// Objects per 100 square metres.
	float ScatterDensity = 1.f;
	bool bRandomYaw = false;
	bool bRandomScale = false;
	float PlaceYaw = 0.f;
	float PlaceScale = 1.f;
	// Only used for buildings and units.
	EWorldBuilderOwner PlaceOwner = EWorldBuilderOwner::Player1;
	bool bPlaceAirborne = false;
};

/** Where the mouse points and which keys are held, for one frame. */
struct FWorldBuilderPointer
{
	// False while the mouse is outside the window; then only the start of the ray counts.
	bool bHasRay = true;
	bool bIsOnGround = false;
	FVector Ground = FVector::ZeroVector;
	FVector RayStart = FVector::ZeroVector;
	FVector RayDirection = FVector::DownVector;
	bool bShift = false;
	bool bCtrl = false;
	// The second press of a double click.
	bool bIsDoubleClick = false;
	// Held, nothing snaps to the grid.
	bool bAlt = false;
	// The mouse in pixels, and where other places are on the screen; unset when nobody looks at the map.
	FVector2D Screen = FVector2D::ZeroVector;
	FVector2D ScreenSize = FVector2D::ZeroVector;
	FWorldBuilderGizmo::FProject Project;
};

/** The box that the player draws around objects, in pixels. */
struct FWorldBuilderMarquee
{
	FVector2D From = FVector2D::ZeroVector;
	FVector2D To = FVector2D::ZeroVector;

	FBox2D GetBox() const { return FBox2D(FVector2D::Min(From, To), FVector2D::Max(From, To)); }
	bool GetIsLargerThan(const double Pixels) const { return (To - From).GetAbsMax() > Pixels; }
};

/**
 * @brief The world builder without its input and widgets: the controller hands it the mouse, the widget changes its
 * settings and calls its actions. Call Begin once the template level has started.
 */
UCLASS()
class UWorldBuilderEditor : public UObject
{
	GENERATED_BODY()

public:
	bool Begin(UWorld& World, const TSharedRef<FWorldBuilderDocument>& Document, FString& OutError);
	bool GetIsReady() const;

	// Mouse
	void PressPrimary(const FWorldBuilderPointer& Pointer);
	void HoldPrimary(const FWorldBuilderPointer& Pointer, float DeltaSeconds);
	void ReleasePrimary(const FWorldBuilderPointer& Pointer);
	/** @return Whether a mouse stroke is changing the map right now. */
	bool GetIsInStroke() const { return M_Stroke != EStroke::None; }
	/** @return Whether a slider is held or a text is typed somewhere, so that the value may not stay. */
	bool GetIsChanging() const;
	/** Ends a stroke whose mouse button can no longer be followed, for example because a dialog opened. */
	void StopStroke();
	/** Right click: stops placing first, then clears the selection. */
	void Cancel();
	/**
	 * @brief While the key is held, what is selected turns to the mouse, grows with it or follows it.
	 * @return False when the key has nothing to do now.
	 */
	bool PressKey(EWorldBuilderGizmoMode Mode, const FWorldBuilderPointer& Pointer);
	void HoldKey(const FWorldBuilderPointer& Pointer);
	void ReleaseKey();
	bool GetIsHoldingKey() const { return M_Stroke == EStroke::Key; }
	/** Draws the brush ring, selection and start markers; call every frame. */
	void DrawGuides(const FWorldBuilderPointer& Pointer);
	/** Shows the map without any guides, as a match does. */
	void HideGuides();

	// Actions
	void Undo();
	void Redo();
	void DeleteSelection();
	void DuplicateSelection();
	/** Remembers the selected objects for Paste; with the light tool the selected light or fog. */
	void CopySelection();
	/** Copies what is selected and takes it off the map. */
	void CutSelection();
	/** @return Whether CopySelection has something to copy. */
	bool GetCanCopy() const;
	bool GetHasCopied() const { return not M_CopiedObjects.IsEmpty() || GetHasCopiedLight(); }
	/** @return Whether a light or a square of fog was copied last. */
	bool GetHasCopiedLight() const { return M_CopiedFog.IsSet() || M_CopiedLamp.IsSet(); }
	/** Places what was copied last around a point and selects it, with the tool that it belongs to. */
	void Paste(const FVector2D& Center);
	void RotateSelection(float DeltaYaw);
	void ScaleSelection(float Factor);
	void LiftSelection(float DeltaCm);
	/** Takes away the tilt, the stretch and the lift of what is selected. */
	void ResetSelectionShape();
	/** @return Whether something selected is tilted, stretched or lifted. */
	bool GetHasSelectionShape() const;
	void SelectAll();
	/** Clicks place this object from now on, and a brush scatters only this one; None chooses nothing. */
	void ChooseObject(FName CatalogId);
	/** Adds an object to what the brush scatters, or takes it out. */
	void ToggleBrushMember(FName CatalogId);
	/** The brush scatters these together, as far as this map can have them. */
	void ChooseBrushMembers(const TArray<FName>& Members);
	/** @return What the brush scatters; empty while it does not scatter. */
	TArray<FName> GetBrushMembers() const;
	/** Adds everything on the map that is the same as something selected; units also need the same owner. */
	void SelectAlike();
	/** The next picture that the player clicks in a palette replaces what is selected; Cancel stops it. */
	void StartReplacing();
	bool GetIsReplacing() const;
	/** Turns the selected objects into another one, at the same places and as one undo step. They stay selected. */
	void ReplaceSelection(FName CatalogId);
	/** Paints everything steeper than an angle with a layer. */
	void PaintSteepGround(int32 Layer, float MinSlopeDegrees);
	void FillWithLayer(int32 Layer);
	void FlattenAll();
	/** Makes the ground under the selected road flat across and even along it. */
	void LevelRoad();
	/**
	 * @brief Copies one part of the map onto the others, as the mirror options say.
	 * @return Why nothing changed, for the player; empty when the map is mirrored.
	 */
	FText Mirror();
	/** @return Why the mirror options do not fit this map; empty when they do. */
	FText FindMirrorProblem() const;
	const FWorldBuilderMirrorOptions& GetMirrorOptions() const { return M_MirrorOptions; }
	/** @return Middle of an object's footprint from its pivot, at scale 1. */
	FVector2D GetObjectMiddle(FName CatalogId) const;
	void SetMirrorOptions(const FWorldBuilderMirrorOptions& Options) { M_MirrorOptions = Options; }
	/** Like SetMirrorOptions, for a choice of the player. */
	void ChooseMirrorOptions(const FWorldBuilderMirrorOptions& Options);
	/** @return Whether the player has set how to mirror this map. */
	bool GetHasChosenMirror() const { return bM_HasChosenMirror; }
	/** @return Whether every change is copied onto the other sides by itself. */
	bool GetIsMirrorOn() const { return bM_IsMirrorOn; }
	/**
	 * @brief Turning it on also mirrors the map as it is.
	 * @return Why it stays off, for the player; empty when it worked.
	 */
	FText SetIsMirrorOn(bool bIsOn);
	/** Lets two start positions change places. */
	void SwapStarts(int32 First, int32 Second);
	/** Changes whom the selected units and buildings belong to. */
	void SetSelectionOwner(EWorldBuilderOwner Owner);
	void SetSelectionAirborne(bool bIsAirborne);
	/** Takes the bucket of the paint tool, or puts it down. */
	void ToggleBucket();
	void SetLighting(const FWorldBuilderLighting& Lighting, bool bIsFinalValue);
	/** Makes one step of undo of a slider that still moves. */
	void FinishLighting();
	/** @return The light as the panel shows it; that of the landscape while the player changed nothing. */
	FWorldBuilderLighting GetShownLighting() const;
	/** Changes one part of the shown light, which gives the map its own. */
	void ChangeLighting(TFunctionRef<void(FWorldBuilderLighting&)> Change, bool bIsFinalValue);
	/** The shadows of clouds; its numbers are brought back into their limits. */
	void SetLightFunction(const FWorldBuilderLightFunction& Function, bool bIsFinalValue);
	/** The background sounds that a match on the map starts with. */
	void SetAmbience(EWorldBuilderAmbience Ambience);
	void StartPlacingLamp(EWorldBuilderLampKind Kind);
	void SetIsPlacingFog(bool bIsPlacing);
	/** Deletes nothing: what the new kind does not use stays in the file. */
	void SetMapType(EWorldBuilderMapType Type);
	/** Copies the terrain into the document, so it can be saved or carried to another level. */
	void SyncDocument();
	/** @return The map as it is at this moment; unlike SyncDocument it ends nothing that the player is doing. */
	FWorldBuilderDocument CopyDocument();
	void MarkSaved();

	// State
	FWorldBuilderToolSettings& GetSettings() { return M_Settings; }
	/** @return Whether the tool selects and places catalog objects: Objects, Units, and Decals and doodads. */
	bool GetIsObjectTool() const;
	/** @return Whether the next click places an object, so clicks do not select. */
	bool GetIsPlacing() const;
	/** @return Whether a click fills an area with paint. */
	bool GetIsBucket() const;
	/** @return Whether clicks set the ends of a ramp. */
	bool GetIsRampTool() const;
	/** @return The ends of the ramp that are set; the next click after the second one lays it. */
	const TArray<FVector>& GetRampPoints() const { return M_RampPoints; }
	/** @return The box that is being drawn around objects, in pixels. */
	TOptional<FBox2D> GetMarquee() const;
	const FWorldBuilderGizmo& GetGizmo() const { return M_Gizmo; }
	/** @return The mouse as the guides were last drawn for it. */
	const FWorldBuilderPointer& GetPointer() const { return M_Pointer; }
	/** Call after changing the settings, so the object at the cursor follows them. */
	void ApplySettings();
	const FWorldBuilderDocument* GetDocument() const { return M_Document.Get(); }
	FWorldBuilderDocument* GetMutableDocument() { return M_Document.Get(); }
	const UWorldBuilderTerrain* GetTerrain() const { return M_Terrain; }
	const UWorldBuilderCatalog* GetCatalog() const { return M_Catalog; }
	const AWorldBuilderObjectStage* GetStage() const { return M_Stage; }
	/** @return Distance from an object's pivot to its farthest side, at scale 1. */
	float GetObjectRadius(FName CatalogId) const;
	/** @return The ground that an object covers. */
	FWorldBuilderFoot GetObjectFoot(FName CatalogId) const;
	const FWorldBuilderHistory& GetHistory() const { return M_History; }
	/** @return How many objects and doodads are on the map; only counted again after a change. */
	const FWorldBuilderObjectCounts& GetCounts() const;
	/** The enemy forces and objectives; its changes become undo steps of this editor. */
	FWorldBuilderMissionEditor& GetMission() { return M_Mission; }
	const FWorldBuilderMissionEditor& GetMission() const { return M_Mission; }
	FWorldBuilderRoadEditor& GetRoads() { return M_Roads; }
	const FWorldBuilderRoadEditor& GetRoads() const { return M_Roads; }
	const AWorldBuilderRoadMeshes* GetRoadMeshes() const { return M_RoadMeshes; }
	FWorldBuilderFogEditor& GetFog() { return M_Fog; }
	const FWorldBuilderFogEditor& GetFog() const { return M_Fog; }
	const AWorldBuilderFogSheets* GetFogSheets() const { return M_FogSheets; }
	FWorldBuilderLampEditor& GetLamps() { return M_Lamps; }
	const FWorldBuilderLampEditor& GetLamps() const { return M_Lamps; }
	const AWorldBuilderLampLights* GetLampLights() const { return M_LampLights; }
	const FWorldBuilderDefaultLight& GetDefaultLight() const { return M_DefaultLight; }
	const TSet<int32>& GetSelection() const { return M_Selection; }
	/** @return The object that the player placed last, not its mirrored copy. Undo can have taken it away again. */
	int32 GetLastPlacedKey() const { return M_LastPlacedKey; }
	int32 GetSelectedStart() const { return M_SelectedStart; }
	bool GetHasUnsavedChanges() const { return bM_HasUnsavedChanges; }
	/** @return A number that grows with every change of the map, also of its name and description. */
	uint32 GetChangeCount() const { return M_ChangeCount; }
	void MarkChanged();

	// How the player looks at the map: its layers, the grid and the pathing. None of it is saved or undone.
	const FWorldBuilderViewOptions& GetView() const { return M_View; }
	/** Changes the view; what is hidden by it is not selected any more. Does nothing during a stroke. */
	void ChangeView(TFunctionRef<void(FWorldBuilderViewOptions&)> Change);
	/** For when the player chooses a tool or something in its panel: the things that it works on are not hidden then. */
	void ShowLayersFor(EWorldBuilderTool Tool) { ShowLayers(WorldBuilderLayers::GetOfTool(Tool)); }
	bool GetIsShown(EWorldBuilderLayer Layer) const { return M_View.GetIsShown(Layer); }
	/** @return Whether the layer of an object is shown; hidden objects cannot be selected. */
	bool GetIsObjectShown(const FWorldBuilderObject& Object) const;
	/** Shows hidden layers as long as it is on, for the picture of a saved map. */
	void SetShowsEverything(bool bShowsEverything);
	const FWorldBuilderGroundOverlay& GetOverlay() const { return M_Overlay; }
	const FWorldBuilderPathingWorker& GetPathing() const { return M_Pathing; }
	/** Brings the pathing up to date now, instead of a moment after the last change. */
	void UpdatePathing();
	/** @return Where the next click places the chosen object: on the grid when that is on. */
	FVector2D GetPlacePosition(const FWorldBuilderPointer& Pointer) const;

	// The document, history or selection changed; the widget redraws its texts and buttons.
	FSimpleMulticastDelegate OnChanged;
	/** Objects were refused because the map holds the most it can. */
	FSimpleMulticastDelegate OnMapFull;

	/** Something the player should know about what a click did; the second value tells whether it is a problem. */
	TMulticastDelegate<void(const FText&, bool)> OnNotice;

	/** @return The colour of whoever begins at a start position. */
	FLinearColor GetStartColor(int32 Start) const;

	static constexpr int32 RampPointCount = 2;

private:
	enum class EStroke : uint8
	{
		None,
		Terrain,
		Scatter,
		MoveObjects,
		MoveStart,
		MovePoint,
		MoveEnemy,
		MoveRoad,
		// Fog or a placed light.
		MoveFog,
		Gizmo,
		Key,
		Row,
		Marquee
	};

	bool GetIsValidTerrain() const;
	bool GetIsValidStage() const;
	bool GetIsValidRoadMeshes() const;
	bool GetIsValidFogSheets() const;
	void ShowRoads() const;
	void ShowFog() const;
	/** Adds a change that is still going on in a tool to the undo history. */
	void FinishToolEdits();
	void ClearOtherSelection();
	void LoadTerrainFromDocument();
	void ApplyLighting() const;

	void BeginTerrainStroke(const FWorldBuilderPointer& Pointer);
	void HoldTerrainStroke(const FWorldBuilderPointer& Pointer, float DeltaSeconds);
	void EndTerrainStroke(const FWorldBuilderPointer& Pointer);
	FWorldBuilderBrushStamp MakeStamp(const FWorldBuilderPointer& Pointer, float DeltaSeconds) const;
	bool GetIsCliffBrush() const;
	void ShowTerrainChange(const FIntRect& Rect, bool bHeights, bool bWeights);
	/** Runs a change of the whole terrain as one undo step. */
	void EditTerrain(const FText& Label, TFunctionRef<void(FWorldBuilderTerrainData&)> Change);

	void PressRamp(const FWorldBuilderPointer& Pointer);
	void LayRamp();
	void DrawRamp(const FWorldBuilderPointer& Pointer) const;
	void PressBucket(const FWorldBuilderPointer& Pointer);

	void PressObjects(const FWorldBuilderPointer& Pointer);
	/** Selects what is under the mouse and starts to move it, or starts a marquee on empty ground. */
	void PickObjects(const FWorldBuilderPointer& Pointer);
	/** @return Whether the present tool places objects of this kind, and they are not hidden. */
	bool GetIsOfTool(const FWorldBuilderObject& Object) const;
	void ShowToolOf(const FWorldBuilderObject& Object);
	/** Selects what is under the mouse and the same things on the screen. @return False when nothing is under the mouse. */
	bool SelectAlikeOnScreen(const FWorldBuilderPointer& Pointer);
	/** @return The objects that an objective or trigger names and that can be a target; none on a skirmish map. */
	TSet<int32> ListNamedTargets() const;
	/** Any change of the map also ends the choice of a replacement. */
	void NoteChange();
	/** @return The middle of an object on the map. */
	TOptional<FVector> FindObjectCenter(const FWorldBuilderObject& Object) const;
	void RememberSelection();
	void BeginMarquee(const FWorldBuilderPointer& Pointer);
	void EndMarquee(const FWorldBuilderPointer& Pointer);
	/** @return Whether the mouse took a handle of the gizmo. */
	bool GrabGizmo(const FWorldBuilderPointer& Pointer);
	void HoldGizmo(const FWorldBuilderPointer& Pointer);
	void UpdateGizmo(const FWorldBuilderPointer& Pointer);
	TOptional<FWorldBuilderGizmoPose> FindGizmoPose() const;
	TOptional<FWorldBuilderGizmoPose> FindStartPose() const;
	void SetPoseOfObject(const FWorldBuilderObject& Object, FWorldBuilderGizmoPose& Pose) const;
	/** Remembers the selected objects or the selected start, before a handle or key changes them. */
	void BeginShapeStroke(EStroke Stroke, const FWorldBuilderPointer& Pointer);
	void EndShapeStroke();
	/** Changes the selected objects from what they were at the start of the stroke. */
	void ShapeObjects(TFunctionRef<void(const FWorldBuilderObject& Before, FWorldBuilderObject& Object)> Change);
	void MoveSelected(const FVector& Move);
	void TurnSelected(EWorldBuilderAxis Axis, double Degrees);
	void StretchSelected(EWorldBuilderAxis Axis, double Factor);
	void ScaleSelected(double Factor);
	/** @param bInSteps Whether the angle goes in steps. */
	void TurnToMouse(const FVector2D& Ground, bool bInSteps);
	/** @return The middle of what the stroke changes, as it was at its start. */
	FVector2D GetMiddleBefore() const;
	/** @return Whether a stroke was stopped and the map is as it was before it. */
	bool CancelStroke();

	/** Starts a row of objects; without moving the mouse it stays one. */
	void BeginRow(const FWorldBuilderCatalogEntry& Entry, const FWorldBuilderPointer& Pointer);
	void HoldRow(const FWorldBuilderPointer& Pointer);
	void ShowRow();
	/** @param Room How many more fit on the map. @return The pieces of the row that can stand on the map. */
	TArray<FWorldBuilderRowPiece> LayRow(int32 Room);
	void EndRow();
	/** @return The free end of an object of this kind near the start of the row. */
	TOptional<FVector2D> FindRowStart(const FWorldBuilderCatalogEntry& Entry) const;
	void PlaceObject(FName CatalogId, const FVector2D& Position);
	/** Part of a stroke, like PlaceObject; the object is a copy of the one on the map. */
	void EraseObject(const FWorldBuilderObject& Object);
	/** @return Whether something stands too near for a new object of the brush. */
	bool GetIsCrowded(FName CatalogId, const FVector2D& Position, const FWorldBuilderScatterSpacing& Spacing) const;
	void Scatter(const FWorldBuilderPointer& Pointer, bool bErase);
	void EraseUnderBrush(const FVector2D& Center);
	void HoldMoveObjects(const FWorldBuilderPointer& Pointer);
	void EndObjectStroke();
	FWorldBuilderObject MakeObject(const FWorldBuilderCatalogEntry& Entry, const FVector2D& Position) const;
	/** Changes every selected object and records it as one undo step. */
	void EditSelection(const FText& Label, TFunctionRef<void(FWorldBuilderObject&)> Change);
	/** Adds copies of the objects as one undo step and selects them. */
	void AddCopies(const FText& Label, const TArray<FWorldBuilderObject>& Objects, const FVector2D& Offset);

	void PressStarts(const FWorldBuilderPointer& Pointer);
	void PressMission(const FWorldBuilderPointer& Pointer);
	void PressRoads(const FWorldBuilderPointer& Pointer);
	void PressFog(const FWorldBuilderPointer& Pointer);
	void DrawFog(const FWorldBuilderPointer& Pointer) const;

	// The light tool: these choose between the placed lights and the fog.
	bool GetIsValidLampLights() const;
	void BeginLight(UWorld& World);
	void ShowLamps() const;
	void ShowLightFunction() const;
	void FinishLightFunction();
	void PressLight(const FWorldBuilderPointer& Pointer);
	void HoldLight(const FWorldBuilderPointer& Pointer);
	void ReleaseLight();
	void CancelLight();
	void RotateLight(float DeltaYaw);
	void DeleteLight();
	void DuplicateLight();
	void CopyLight();
	/** @return False when objects were copied last. */
	bool PasteLight(const FVector2D& Place);
	void ShowLightEdit(const FWorldBuilderEdit& Edit);
	void DrawLight(const FWorldBuilderPointer& Pointer) const;

	void HoldMoveStart(const FWorldBuilderPointer& Pointer);
	void EndStartStroke();
	void EditStarts(const FText& Label, TFunctionRef<void(TArray<FWorldBuilderStart>&)> Change);
	int32 FindStartNear(const FVector& Ground) const;

	/** @param bMayMirror Whether the change also goes to the other sides while mirroring is on. */
	void AddEdit(FWorldBuilderEdit&& Edit, bool bMayMirror = true);
	/** @return The steps that copy a change onto the other sides; the map already has them. */
	TArray<FWorldBuilderEdit> MirrorEdit(const FWorldBuilderEdit& Edit);
	void MirrorTerrainEdit(const FWorldBuilderEdit& Edit, TArray<FWorldBuilderEdit>& OutCopies);
	void MirrorContentEdit(const FWorldBuilderEdit& Edit, TArray<FWorldBuilderEdit>& OutCopies);
	void DrawMirrorLines() const;
	/** The ring of the brush, where the present tool has one. */
	void DrawBrush(const FWorldBuilderPointer& Pointer) const;
	/** The edge of the brush for the ground: a circle, or a square when the player chose that shape. */
	void DrawBrushOutline(const FVector2D& Center, float RadiusCm, const FLinearColor& Color, float WidthCm) const;
	void ShowEdit(const FWorldBuilderEdit& Edit, bool bIsUndo = false);
	void SyncGhost(const FWorldBuilderPointer& Pointer);
	void DrawStarts() const;
	/** Forces, points, roads and what the mission tools point at. */
	void DrawContentGuides(const FWorldBuilderPointer& Pointer) const;
	FVector2D ClampToMap(const FVector2D& Position) const;
	/** @return The move that all remembered objects can make together without one of them leaving the map. */
	FVector2D LimitMove(const FVector2D& Move) const;
	/** @return The same for a move that ends on the grid: at the edge it stops at the last line. */
	FVector2D LimitSnapped(const FVector2D& Move, double GridCm) const;
	/** @return The step that brings a box of the ground back into the map. */
	FVector2D FindStepInside(const FBox2D& Box) const;

	void ApplyView();
	void DeselectHidden();
	void ShowLayers(const TArray<EWorldBuilderLayer>& Layers);
	/** The things of a tool appear when the player chooses it. */
	void ShowLayersOfTool();
	/** @return False when the click only made hidden things appear, so nothing is placed blindly. */
	bool ShowLayersForPress();
	void TickPathing();
	FWorldBuilderPathingInput MakePathingInput() const;
	/** @return Distance between the lines that the mouse snaps to; zero when it does not. */
	double GetSnapSize(const FWorldBuilderPointer& Pointer) const;
	/** @return Where an object must stand to have its middle on a crossing of the grid. */
	FVector2D SnapObject(const FWorldBuilderObject& Object, double SizeCm) const;
	/**
	 * @brief Changes a move of what the stroke remembers, so that the thing that is held ends on the grid.
	 * @param bNorth Whether it moves to the north and south; the move to a side without this stays as it is.
	 */
	FVector2D SnapMove(const FVector2D& Move, double SizeCm, bool bNorth = true, bool bEast = true) const;
	/** @return Middle of what is held, before the stroke; of a group the object nearest to its middle. */
	TOptional<FVector2D> FindHeldMiddle() const;
	FVector2D SnapStart(const FVector2D& Position, double SizeCm) const;
	/** @return The step that brings a group that moved by this much onto the grid. */
	FVector2D FindStepToGrid(const TArray<FWorldBuilderObject>& Objects, const FVector2D& Offset) const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderObjectStage> M_Stage = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderRoadMeshes> M_RoadMeshes = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderFogSheets> M_FogSheets = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderLampLights> M_LampLights = nullptr;

	UPROPERTY()
	TObjectPtr<const UWorldBuilderCatalog> M_Catalog = nullptr;

	TSharedPtr<FWorldBuilderDocument> M_Document;
	FWorldBuilderToolSettings M_Settings;
	FWorldBuilderMirrorOptions M_MirrorOptions;
	bool bM_HasChosenMirror = false;
	bool bM_IsMirrorOn = false;
	FWorldBuilderHistory M_History;
	mutable FWorldBuilderObjectCounts M_Counts;
	// The map that they are of.
	mutable int32 M_CountedObjects = INDEX_NONE;
	mutable uint32 M_CountedAt = MAX_uint32;
	FWorldBuilderMissionEditor M_Mission;
	FWorldBuilderRoadEditor M_Roads;
	FWorldBuilderFogEditor M_Fog;
	FWorldBuilderLampEditor M_Lamps;
	TSet<int32> M_Selection;
	// What was copied last; only one of the three holds something.
	TArray<FWorldBuilderObject> M_CopiedObjects;
	TOptional<FWorldBuilderFog> M_CopiedFog;
	TOptional<FWorldBuilderLamp> M_CopiedLamp;
	int32 M_SelectedStart = INDEX_NONE;
	int32 M_LastPlacedKey = INDEX_NONE;
	bool bM_HasUnsavedChanges = false;
	uint32 M_ChangeCount = 0;
	bool bM_IsReplacing = false;

	EStroke M_Stroke = EStroke::None;
	// The tool as it was when the stroke began; switching tools does not change a running stroke.
	FWorldBuilderToolSettings M_StrokeSettings;
	FWorldBuilderTerrainData M_TerrainBefore;
	FIntRect M_StrokeRect;
	FVector M_StrokeStart = FVector::ZeroVector;
	// Not when the mouse was over the sky when the button went down.
	bool bM_HasStrokeStart = false;
	// In terrain vertices; unset at the start of a stroke.
	TOptional<FVector2D> M_PreviousStamp;
	FVector2D M_LastScatter = FVector2D::ZeroVector;
	TArray<FVector> M_RampPoints;
	FWorldBuilderMarquee M_Marquee;
	FWorldBuilderGizmo M_Gizmo;
	// The key that shapes the selection does nothing until the mouse moves.
	FVector2D M_KeyScreen = FVector2D::ZeroVector;
	bool bM_HasKeyMoved = false;
	// The key may be pressed over a panel; the turn of a group begins where the mouse first touches the ground.
	bool bM_HasKeyGround = false;
	// Whether a handle or key changes a start position, not objects.
	bool bM_IsShapingStart = false;
	// The row that is being placed: the line of the mouse, and the objects on it.
	TArray<FVector2D> M_RowPath;
	TArray<int32> M_RowKeys;
	FWorldBuilderRowKind M_RowKind;
	TOptional<FVector2D> M_RowStart;
	int32 M_RowSeed = 0;
	bool bM_IsRowCut = false;
	FWorldBuilderPointer M_Pointer;
	// Objects as they were when the stroke began; unset for the ones it created.
	TMap<int32, TOptional<FWorldBuilderObject>> M_ObjectsBefore;
	TArray<FWorldBuilderStart> M_StartsBefore;
	TOptional<FWorldBuilderLighting> M_LightingBefore;
	TOptional<FWorldBuilderLightFunction> M_LightFunctionBefore;

	FWorldBuilderDefaultLight M_DefaultLight;

	FWorldBuilderViewOptions M_View;
	bool bM_ShowsEverything = false;
	// The tool whose layers were last shown because the player chose it.
	EWorldBuilderTool M_ToolOfView = EWorldBuilderTool::Sculpt;
	FWorldBuilderGroundOverlay M_Overlay;
	FWorldBuilderPathingWorker M_Pathing;
	// The change count of the map when the pathing was last found to be old.
	uint32 M_PathingChange = 0;
	// The object that the mouse took hold of; none when a handle or key moves the selection.
	int32 M_HeldObject = INDEX_NONE;
	// A row that starts on the grid: how far the mouse was from there, and the size of the grid.
	FVector2D M_RowOffset = FVector2D::ZeroVector;
	double M_RowGridCm = 0.0;
};
