// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

/** An object before and after an edit; an unset side means that it did not exist then. */
struct FWorldBuilderObjectChange
{
	TOptional<FWorldBuilderObject> Before;
	TOptional<FWorldBuilderObject> After;
};

struct FWorldBuilderLayerChange
{
	int32 Layer = INDEX_NONE;
	TArray<uint8> Before;
	TArray<uint8> After;
};

/** One step of undo; only the parts that changed are filled. */
struct FWorldBuilderEdit
{
	// Undone and redone together with the edit before it: a mirrored change belongs to the change itself.
	bool bFollowsPrevious = false;
	// Made while mirroring was on; before any other step the sides of the map may have differed.
	bool bIsWhileMirroring = false;

	bool GetIsEmpty() const;
	int64 GetMemoryBytes() const;

	FText Label;
	// Vertices that the terrain arrays below cover, row by row.
	FIntRect TerrainRect;
	TArray<float> HeightsBefore;
	TArray<float> HeightsAfter;
	TArray<FWorldBuilderLayerChange> Layers;
	TArray<FWorldBuilderObjectChange> Objects;
	TOptional<TArray<FWorldBuilderStart>> StartsBefore;
	TOptional<TArray<FWorldBuilderStart>> StartsAfter;
	TOptional<FWorldBuilderLighting> LightingBefore;
	TOptional<FWorldBuilderLighting> LightingAfter;
	TOptional<FWorldBuilderMission> MissionBefore;
	TOptional<FWorldBuilderMission> MissionAfter;
	TOptional<TArray<FWorldBuilderRoad>> RoadsBefore;
	TOptional<TArray<FWorldBuilderRoad>> RoadsAfter;
	TOptional<TArray<FWorldBuilderFog>> FogBefore;
	TOptional<TArray<FWorldBuilderFog>> FogAfter;
	TOptional<TArray<FWorldBuilderLamp>> LampsBefore;
	TOptional<TArray<FWorldBuilderLamp>> LampsAfter;
	TOptional<FWorldBuilderLightFunction> LightFunctionBefore;
	TOptional<FWorldBuilderLightFunction> LightFunctionAfter;
	TOptional<EWorldBuilderAmbience> AmbienceBefore;
	TOptional<EWorldBuilderAmbience> AmbienceAfter;
};

/**
 * @brief Undo and redo of the world builder. Add an edit after the document already has it; Undo and Redo change the
 * document and return the edit, so the caller can refresh exactly those parts on screen.
 */
class FWorldBuilderHistory
{
public:
	void Add(FWorldBuilderEdit&& Edit);
	const FWorldBuilderEdit* Undo(FWorldBuilderDocument& Document, FWorldBuilderTerrainData& Terrain);
	const FWorldBuilderEdit* Redo(FWorldBuilderDocument& Document, FWorldBuilderTerrainData& Terrain);
	void Reset();

	bool GetCanUndo() const { return M_Position > 0; }
	bool GetCanRedo() const { return M_Position < M_Edits.Num(); }
	int32 GetUndoCount() const { return M_Position; }
	/** @return Whether the edit that Redo would bring back belongs to the one before it. */
	bool GetDoesNextFollow() const { return GetCanRedo() && M_Edits[M_Position].bFollowsPrevious; }
	/** @return A number that changes with every edit, undo and redo; the undo count stays the same once old edits drop out. */
	uint32 GetRevision() const { return M_Revision; }

	/**
	 * @brief Collects what a finished terrain stroke changed.
	 * @param Before Terrain at the start of the stroke.
	 * @param After Terrain now.
	 * @param Rect Vertices that the stroke may have changed.
	 * @param OutEdit Receives the heights and the layers that really differ.
	 */
	static void RecordTerrain(const FWorldBuilderTerrainData& Before, const FWorldBuilderTerrainData& After,
	                          const FIntRect& Rect, FWorldBuilderEdit& OutEdit);

private:
	static void Apply(const FWorldBuilderEdit& Edit, bool bForward, FWorldBuilderDocument& Document,
	                  FWorldBuilderTerrainData& Terrain);
	/** @return How many edits at the front belong together. */
	int32 GetFirstStepLength() const;
	/** Drops whole steps, so that undo never takes back only a part of one. */
	void DropOldEdits();

	TArray<FWorldBuilderEdit> M_Edits;
	// Edits before this index are in the document, the others were undone.
	int32 M_Position = 0;
	int64 M_MemoryBytes = 0;
	uint32 M_Revision = 0;
};
