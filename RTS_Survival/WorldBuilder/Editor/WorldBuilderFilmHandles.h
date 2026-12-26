// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmTimeline.h"

class FWorldBuilderFilmEditor;
struct FWorldBuilderMission;

/** What of the open film a place on the map belongs to. */
enum class EWorldBuilderFilmHandle : uint8
{
	// The start and the end of a shot whose camera stays where it is.
	Shot,
	ShotStart,
	ShotEnd,
	// An explosion or a fire.
	Effect
};

/** A place on the map that the player can drag. */
struct FWorldBuilderFilmHandle
{
	EWorldBuilderFilmHandle Kind = EWorldBuilderFilmHandle::Shot;
	// Of the shot or the piece.
	FWorldBuilderFilmItem Item;
	FVector2D Place = FVector2D::ZeroVector;

	bool operator==(const FWorldBuilderFilmHandle& Other) const = default;
};

/** The places of a film that can be dragged, on the small map and in the picture of the cutting room. */
namespace WorldBuilderFilmHandles
{
	/** @return Those of all shots, and of the explosions and fires; a chosen piece comes last, so that it is drawn over the others. */
	TArray<FWorldBuilderFilmHandle> List(const FWorldBuilderMission& Mission, int32 Film, const FWorldBuilderFilmItem& Selected);
	/** @return The nearest one within the radius, one of the chosen piece before any other; or nothing. */
	TOptional<FWorldBuilderFilmHandle> FindNear(const TArray<FWorldBuilderFilmHandle>& Handles, const FWorldBuilderFilmItem& Selected,
	                                            const FVector2D& Place, double Radius);
	/** @param bOnlyEnd Lets the camera of a still shot begin to move: its start stays. @return What the mouse then holds. */
	FWorldBuilderFilmHandle Grab(const FWorldBuilderFilmHandle& Handle, bool bOnlyEnd);
	/**
	 * @brief Moves the chosen piece; it has to be that of the handle.
	 * @param HalfExtentCm Of the map; the place stays inside.
	 * @param bIsFinal False while the mouse still moves; the last call makes the step of undo.
	 */
	void Move(FWorldBuilderFilmEditor& Film, const FWorldBuilderFilmHandle& Handle, const FVector2D& Place, double HalfExtentCm, bool bIsFinal);
}
