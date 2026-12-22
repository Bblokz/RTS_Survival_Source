// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"
#include "UObject/Object.h"
#include "WorldBuilderHistory.h"
#include "WorldBuilderMirror.h"
#include "WorldBuilderMissionEditor.h"

#include "WorldBuilderEditor.generated.h"

class AWorldBuilderObjectStage;
class UWorldBuilderCatalog;
class UWorldBuilderTerrain;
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
	Triggers
};

namespace WorldBuilderTools
{
	/** @return The tools for this kind of map, in the order of the toolbar and the number keys. */
	TConstArrayView<EWorldBuilderTool> Get(EWorldBuilderMapType Type);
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
	int32 PaintLayer = 0;

	// Catalog object that the next click places; none means that clicks select.
	FName PlaceId;
	bool bScatter = false;
	// Objects per 100 square metres.
	float ScatterDensity = 1.f;
	bool bRandomYaw = false;
	bool bRandomScale = false;
	float PlaceYaw = 0.f;
	float PlaceScale = 1.f;
};

/** Where the mouse points and which keys are held, for one frame. */
struct FWorldBuilderPointer
{
	bool bIsOnGround = false;
	FVector Ground = FVector::ZeroVector;
	FVector RayStart = FVector::ZeroVector;
	FVector RayDirection = FVector::DownVector;
	bool bShift = false;
	bool bCtrl = false;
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
	/** Ends a stroke whose mouse button can no longer be followed, for example because a dialog opened. */
	void StopStroke();
	/** Right click: stops placing first, then clears the selection. */
	void Cancel();
	/** Draws the brush ring, selection and start markers; call every frame. */
	void DrawGuides(const FWorldBuilderPointer& Pointer);

	// Actions
	void Undo();
	void Redo();
	void DeleteSelection();
	void DuplicateSelection();
	/** Remembers the selected objects for PasteObjects. */
	void CopySelection();
	/** Places the remembered objects around a point and selects them. */
	void PasteObjects(const FVector2D& Center);
	void RotateSelection(float DeltaYaw);
	void ScaleSelection(float Factor);
	void LiftSelection(float DeltaCm);
	void SelectAll();
	/** Paints everything steeper than an angle with a layer. */
	void PaintSteepGround(int32 Layer, float MinSlopeDegrees);
	void FillWithLayer(int32 Layer);
	void FlattenAll();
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
	void SetLighting(const FWorldBuilderLighting& Lighting, bool bIsFinalValue);
	/** Deletes nothing: what the new kind does not use stays in the file. */
	void SetMapType(EWorldBuilderMapType Type);
	/** Copies the terrain into the document, so it can be saved or carried to another level. */
	void SyncDocument();
	void MarkSaved();

	// State
	FWorldBuilderToolSettings& GetSettings() { return M_Settings; }
	/** Call after changing the settings, so the object at the cursor follows them. */
	void ApplySettings();
	const FWorldBuilderDocument* GetDocument() const { return M_Document.Get(); }
	FWorldBuilderDocument* GetMutableDocument() { return M_Document.Get(); }
	const UWorldBuilderTerrain* GetTerrain() const { return M_Terrain; }
	const UWorldBuilderCatalog* GetCatalog() const { return M_Catalog; }
	const AWorldBuilderObjectStage* GetStage() const { return M_Stage; }
	/** @return Distance from an object's pivot to its farthest side, at scale 1. */
	float GetObjectRadius(FName CatalogId) const;
	const FWorldBuilderHistory& GetHistory() const { return M_History; }
	/** The enemy forces and objectives; its changes become undo steps of this editor. */
	FWorldBuilderMissionEditor& GetMission() { return M_Mission; }
	const FWorldBuilderMissionEditor& GetMission() const { return M_Mission; }
	const TSet<int32>& GetSelection() const { return M_Selection; }
	int32 GetSelectedStart() const { return M_SelectedStart; }
	bool GetHasUnsavedChanges() const { return bM_HasUnsavedChanges; }
	void MarkChanged();

	// The document, history or selection changed; the widget redraws its texts and buttons.
	FSimpleMulticastDelegate OnChanged;
	/** Objects were refused because the map holds the most it can. */
	FSimpleMulticastDelegate OnMapFull;

	static const TArray<FLinearColor>& GetStartColors();

private:
	enum class EStroke : uint8
	{
		None,
		Terrain,
		Scatter,
		MoveObjects,
		MoveStart,
		MovePoint,
		MoveEnemy
	};

	bool GetIsValidTerrain() const;
	bool GetIsValidStage() const;
	void ClearOtherSelection();
	void LoadTerrainFromDocument();
	void ApplyLighting() const;

	void BeginTerrainStroke(const FWorldBuilderPointer& Pointer);
	void HoldTerrainStroke(const FWorldBuilderPointer& Pointer, float DeltaSeconds);
	void EndTerrainStroke(const FWorldBuilderPointer& Pointer);
	FWorldBuilderBrushStamp MakeStamp(const FWorldBuilderPointer& Pointer, float DeltaSeconds) const;
	void ShowTerrainChange(const FIntRect& Rect, bool bHeights, bool bWeights);
	/** Runs a change of the whole terrain as one undo step. */
	void EditTerrain(const FText& Label, TFunctionRef<void(FWorldBuilderTerrainData&)> Change);

	void PressObjects(const FWorldBuilderPointer& Pointer);
	void PlaceObject(const FVector2D& Position);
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
	void HoldMoveStart(const FWorldBuilderPointer& Pointer);
	void EditStarts(const FText& Label, TFunctionRef<void(TArray<FWorldBuilderStart>&)> Change);
	int32 FindStartNear(const FVector& Ground) const;

	void AddEdit(FWorldBuilderEdit&& Edit);
	void ShowEdit(const FWorldBuilderEdit& Edit);
	void SyncGhost(const FWorldBuilderPointer& Pointer);
	void DrawStarts() const;
	FVector2D ClampToMap(const FVector2D& Position) const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderObjectStage> M_Stage = nullptr;

	UPROPERTY()
	TObjectPtr<const UWorldBuilderCatalog> M_Catalog = nullptr;

	TSharedPtr<FWorldBuilderDocument> M_Document;
	FWorldBuilderToolSettings M_Settings;
	FWorldBuilderMirrorOptions M_MirrorOptions;
	FWorldBuilderHistory M_History;
	FWorldBuilderMissionEditor M_Mission;
	TSet<int32> M_Selection;
	TArray<FWorldBuilderObject> M_CopiedObjects;
	int32 M_SelectedStart = INDEX_NONE;
	bool bM_HasUnsavedChanges = false;

	EStroke M_Stroke = EStroke::None;
	// The tool as it was when the stroke began; switching tools does not change a running stroke.
	FWorldBuilderToolSettings M_StrokeSettings;
	FWorldBuilderTerrainData M_TerrainBefore;
	FIntRect M_StrokeRect;
	FVector M_StrokeStart = FVector::ZeroVector;
	FVector2D M_LastScatter = FVector2D::ZeroVector;
	// Objects as they were when the stroke began; unset for the ones it created.
	TMap<int32, TOptional<FWorldBuilderObject>> M_ObjectsBefore;
	TArray<FWorldBuilderStart> M_StartsBefore;
	TOptional<FWorldBuilderLighting> M_LightingBefore;

	FWorldBuilderDefaultLight M_DefaultLight;
};
