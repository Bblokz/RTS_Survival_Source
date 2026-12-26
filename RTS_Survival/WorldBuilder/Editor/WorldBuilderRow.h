// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderCatalogEntry;

/** How things of one kind stand in a row. */
struct FWorldBuilderRowKind
{
	// The footprint around the pivot, at the size at which it is placed.
	FBox2D Foot = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
	// The turn that the player chose.
	float Yaw = 0.f;
	// Whether each one starts where the one before it ends and turns along with the line, like walls and fences.
	bool bIsJoined = false;
	// Joined ones only: whether they also lean with the slope from one end to the other.
	bool bLeans = false;
	// The room between two that are not joined, as a share of their size.
	float SpacingShare = 1.f;
};

struct FWorldBuilderRowPiece
{
	FVector2D Position = FVector2D::ZeroVector;
	float Yaw = 0.f;
	float Pitch = 0.f;
	float Roll = 0.f;
	float LiftCm = 0.f;
};

/** Places things along the line that the player draws with the mouse button held. */
namespace WorldBuilderRows
{
	using FGetGroundZ = TFunctionRef<double(const FVector2D& Position)>;

	/** @param Bounds Of the model at scale 1. */
	FWorldBuilderRowKind Describe(const FWorldBuilderCatalogEntry& Entry, const FBox& Bounds, float Scale, float Yaw);
	/**
	 * @brief Adds the next point of the mouse to the line. Going back along the line shortens it.
	 * @param Path Starts with the place where the mouse button went down.
	 */
	void Extend(TArray<FVector2D>& Path, const FVector2D& Point, const FWorldBuilderRowKind& Kind);
	/**
	 * @brief The first piece stays where the line starts, and every piece keeps its place while the line gets longer.
	 * @param Start The free end of something of this kind where the row goes on; without it the first piece is in the middle
	 * of the first click.
	 */
	TArray<FWorldBuilderRowPiece> Lay(const TArray<FVector2D>& Path, const FWorldBuilderRowKind& Kind,
	                                  const TOptional<FVector2D>& Start, int32 MaxPieces, FGetGroundZ GetGroundZ);
	/**
	 * @param LeanDegrees How much it leans from one end to the other; then it reaches less far over the ground.
	 * @return Both ends of one that stands somewhere; empty for a kind that is not joined.
	 */
	TArray<FVector2D> GetEnds(const FWorldBuilderRowKind& Kind, const FVector2D& Position, float Yaw, float LeanDegrees = 0.f);
	/** @return Pitch or roll: the one that lifts an end. */
	float GetLean(const FWorldBuilderRowKind& Kind, float Pitch, float Roll);
	double GetLengthCm(const FWorldBuilderRowKind& Kind);
}
