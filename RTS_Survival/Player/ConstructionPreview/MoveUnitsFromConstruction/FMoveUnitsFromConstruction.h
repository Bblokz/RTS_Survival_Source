// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "FMoveUnitsFromConstruction.generated.h"

class ANomadicVehicle;
class ASquadController;
class URTSComponent;

/**
 * @brief Moves player units away from a construction preview if they overlap its bounds.
 * Why: avoid units being trapped in a freshly placed building while keeping code reusable + testable.
 */
USTRUCT()
struct FMoveUnitsFromConstruction
{
	GENERATED_BODY()

public:
	/**
	 * @brief Scan the preview actor bounds and order overlapping player-1 units to move away.
	 * @param WorldContextObject Any UObject with a world (for projection).
	 * @param PreviewActor The preview actor that contains the visual mesh.
	 * @param FinishedMoveRotation Units will adopt this final rotation upon arriving.
	 * @param NomadicToIgnore
	 */
	static void MoveOverlappingUnitsForPlayer1AwayFromConstruction(
		const UObject* WorldContextObject,
		const AActor* PreviewActor,
		const FRotator& FinishedMoveRotation, ANomadicVehicle* NomadicToIgnore);
	
	static void MoveOverlappingUnitsForPlayer1AwayFromConstruction(
		const UObject* WorldContextObject,
		const AActor* PreviewActor,
		const FRotator& FinishedMoveRotation);

	/**
	 * @brief Orders the player-1 units within a world box away from it; for constructions without a preview actor,
	 * such as a barbed wire piece about to be strung.
	 * @param WorldContextObject Any UObject with a world (for projection).
	 * @param BoundsWS The box in world space.
	 * @param FinishedMoveRotation Units will adopt this final rotation upon arriving.
	 */
	static void MoveOverlappingUnitsForPlayer1AwayFromBounds(
		const UObject* WorldContextObject,
		const FBox& BoundsWS,
		const FRotator& FinishedMoveRotation);

	/**
	 * @brief Orders the units of the construction's owner that overlap the preview actor's bounds to move away.
	 * A construction only gives orders to units of its own owner; units of other players are left alone.
	 * @param WorldContextObject Any UObject with a world (for projection).
	 * @param PreviewActor The preview actor that contains the visual mesh.
	 * @param FinishedMoveRotation Units will adopt this final rotation upon arriving.
	 * @param OwningPlayer The owner of the construction; the neutral owner and INDEX_NONE order nobody.
	 * @param NomadicToIgnore The truck that builds here, if any; it is never ordered away.
	 */
	static void MoveOverlappingUnitsOfPlayerAwayFromConstruction(
		const UObject* WorldContextObject,
		const AActor* PreviewActor,
		const FRotator& FinishedMoveRotation,
		const int32 OwningPlayer,
		const ANomadicVehicle* NomadicToIgnore = nullptr);

	/**
	 * @brief Orders the units of the construction's owner within a world box away from it; for constructions
	 * without a preview actor, such as a barbed wire piece about to be strung.
	 * @param WorldContextObject Any UObject with a world (for projection).
	 * @param BoundsWS The box in world space.
	 * @param FinishedMoveRotation Units will adopt this final rotation upon arriving.
	 * @param OwningPlayer The owner of the construction; the neutral owner and INDEX_NONE order nobody.
	 */
	static void MoveOverlappingUnitsOfPlayerAwayFromBounds(
		const UObject* WorldContextObject,
		const FBox& BoundsWS,
		const FRotator& FinishedMoveRotation,
		const int32 OwningPlayer);

private:
	/**
	 * @brief Orders every unit of OwningPlayer inside the box away from it.
	 * @param PreviewActor Left out of the overlap query; may be null.
	 * @param ActorToIgnore Never ordered away; may be null.
	 */
	static void OrderUnitsOfPlayerOutOfBounds(
		const UObject* WorldContextObject,
		const AActor* PreviewActor,
		const FBox& BoundsWS,
		const FRotator& FinishedMoveRotation,
		const int32 OwningPlayer,
		const AActor* ActorToIgnore);

	/** @return World-space AABB of the preview. */
	static FBox GetWorldBoundsOfPreview(const AActor* PreviewActor);

	/** Gathers overlapping candidate actors using the object channels that hold the movable units of OwningPlayer. */
	static void GatherOverlappingMoveUnitActors(
		const UObject* WorldContextObject,
		const AActor* PreviewActor,
		const FBox& BoundsWS,
		const int32 OwningPlayer,
		TArray<AActor*>& OutActors);

	/** @return true if actor has an RTSComponent owned by OwningPlayer. */
	static bool IsMoveUnitOwnedByPlayer(const AActor* Actor, const int32 OwningPlayer);

	/** Tries a few random targets and issues a move command (queue reset). */
	static void IssueMoveOrderIfPossible(
		AActor* Actor,
		const UObject* WorldContextObject,
		const FBox& BoundsWS,
		const FRotator& FinishedMoveRotation, TArray<ASquadController*>& SquadControllers);

	/** Random 2D direction on X/Y plane. */
	static FVector2D RandomUnitDir2D();

	/**
	 * @brief Picks a random point OUTSIDE the AABB at a radial distance of [Min, Max] from the box surface.
	 * @param BoundsWS World-space AABB.
	 * @param MinDistFromBounds Minimum outward distance from the box surface.
	 * @param MaxDistFromBounds Maximum outward distance from the box surface.
	 * @param OutPointXZ Point with the same Z as Bounds center.
	 */
	static void PickRandomOutsidePointOnPlane(
		const FBox& BoundsWS,
		float MinDistFromBounds,
		float MaxDistFromBounds,
		FVector& OutPointXZ);

	/** Projects location using nav/terrain helpers; returns false if projection failed. */
	static bool TryProject(
		const UObject* WorldContextObject,
		const FVector& Original,
		FVector& OutProjected);

	static ASquadController* AttemptGetSquadControllerFromUnit(AActor* Unit);
};
