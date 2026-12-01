// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GrenadeThrowPreview.generated.h"

class ASquadController;
class UInstancedStaticMeshComponent;
class ULineBatchComponent;
struct FBatchedLine;
enum class EGrenadeAbilityType : uint8;

/** One squad's part of the preview: the path it runs and where its throwers stand when they throw. */
struct FGrenadeThrowPreviewSquad
{
	TArray<FVector> PathPoints;
	TArray<FVector> ThrowerLocations;
};

/**
 * @brief Shows, while a grenade is aimed out of a squad's throw range, the dashed path the squad runs and a
 * soldier caught mid-throw on every spot it would throw from, turned to the target.
 * Owned by the aim ability actor: Setup once, Show whenever the plan changed, Hide when the aim ends.
 */
USTRUCT()
struct FGrenadeThrowPreview
{
	GENERATED_BODY()

	/**
	 * @brief Spawns the world-space actor that carries the throw poses and registers the path renderer. Neither can
	 * hang under the aim actor: that one is scaled to the grenade radius and turned to the cursor every frame.
	 * @param World World the preview is shown in.
	 */
	void Setup(UWorld& World);
	void Destroy();

	/**
	 * @brief Replaces what is shown with these squads' paths and throw spots.
	 * @param Squads Squads that have to walk before they can throw; may be empty, which hides the preview.
	 * @param TargetLocation Where the grenades land; every thrower faces it.
	 */
	void Show(const TArray<FGrenadeThrowPreviewSquad>& Squads, const FVector& TargetLocation);
	void Hide();

	bool GetIsVisible() const { return bM_IsVisible; }
	int32 GetShownThrowerCount() const { return bM_IsVisible ? M_ShownPoseCount : 0; }
	int32 GetShownDashCount() const;

	/**
	 * @brief Reads back where a shown thrower stands, for the preview's map test.
	 * @param ShownIndex Index below GetShownThrowerCount().
	 * @param OutTransform World transform of that thrower.
	 * @return False when there is no such shown thrower.
	 */
	bool TryGetShownThrowerTransform(int32 ShownIndex, FTransform& OutTransform) const;

private:
	UPROPERTY(Transient)
	TObjectPtr<AActor> M_PreviewActor = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> M_ThrowerPoses = nullptr;

	// Registered with the world rather than an actor; its lines stay until flushed, so it only redraws on change.
	UPROPERTY(Transient)
	TObjectPtr<ULineBatchComponent> M_PathLines = nullptr;

	// Instances of M_ThrowerPoses showing a thrower; the rest of its pool is parked.
	int32 M_ShownPoseCount = 0;

	// The pose mesh comes from a character that looks along its Y axis, like the move preview stances.
	float M_PoseYawOffsetDegrees = 0.f;
	bool bM_IsVisible = false;

	void SetupThrowerPoses(AActor& Owner);
	void SetupPathLines(UWorld& World);
	void ApplyPoseTransforms(const TArray<FTransform>& Transforms);
	void AddDashedPath(const TArray<FVector>& PathPoints, TArray<FBatchedLine>& OutLines) const;

	/**
	 * @brief Lays dashes along one straight piece of the path.
	 * @param SegmentStart Start of the piece, already lifted off the ground.
	 * @param SegmentEnd End of the piece.
	 * @param InOutPatternPosition Distance into the dash-and-gap pattern; carried on to the next piece.
	 * @param OutLines Receives the dashes.
	 */
	static void AddDashedSegment(const FVector& SegmentStart, const FVector& SegmentEnd, float& InOutPatternPosition,
	                             TArray<FBatchedLine>& OutLines);
	bool GetIsValidPathLines() const;
};

/** Works out what the grenade throw preview shows for a squad. */
namespace GrenadeThrowPreviewPlanning
{
	/**
	 * @brief Plans the walk and throw spots exactly as a throw order at this location would.
	 * @param Squad Squad to plan for.
	 * @param GrenadeType Grenade being aimed; the squad needs a component for it.
	 * @param TargetLocation Hovered landing spot.
	 * @param OutSquad Path and thrower spots.
	 * @return False when the squad throws from where it stands, or cannot throw at all: nothing to show.
	 */
	bool TryPlanSquad(ASquadController& Squad, EGrenadeAbilityType GrenadeType, const FVector& TargetLocation,
	                  FGrenadeThrowPreviewSquad& OutSquad);
}
