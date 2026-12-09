#pragma once

#include "CoreMinimal.h"

#include "FNomadicPreviewAttachments.h"

#include "FNomadicPreviewBuildingMarkers.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

/** The components that draw one harvester drop-off area: a purple outline with a label inside. */
USTRUCT()
struct FNomadicPreviewDropOffAreaVisual
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	// Four flat bars: +X, -X, +Y and -Y side of the area.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Edges;

	// A see-through purple plate inside the outline: the white label reads on it on any ground.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Fill;

	UPROPERTY()
	TObjectPtr<UTextRenderComponent> Label;

	// The area's size, so the label can be fitted inside whichever way the camera looks.
	FVector2D Size = FVector2D::ZeroVector;
};

/**
 * @brief Owned by the construction preview: shows a nomadic building's harvester drop-off areas (purple outlines with
 * "DROP-OFF") and the way trained units leave it (blue arrow), attached to the preview mesh so they turn with it.
 * @note Components are created on first use (runtime), from the assets passed to SetAssets.
 */
USTRUCT()
struct FNomadicPreviewBuildingMarkers
{
	GENERATED_BODY()

	/** @brief Constructor only: keeps the marker assets so the cook includes them. */
	void SetAssets(UMaterialInterface* InColorMaterial, UMaterialInterface* InTextMaterial, UStaticMesh* InCubeMesh,
	               UStaticMesh* InConeMesh);

	/**
	 * @brief Shows the drop-off areas and the training exit of the building being placed.
	 * @param Owner The preview actor that owns the components.
	 * @param AttachParent The preview mesh; markers are in its (the building mesh's) frame.
	 * @param Attachments What to show; empty areas and an unset exit show nothing.
	 */
	void Show(AActor& Owner, USceneComponent& AttachParent, const FNomadicPreviewAttachments& Attachments);

	void Hide();

	/** @brief Turns the labels flat on the ground so they read upright for the camera, fitted inside their area. */
	void FaceLabelsToCamera(const FRotator& CameraRotation);

	/**
	 * @brief Sets each shown marker's height to the ground under it, so markers far from the pivot do not sink into a
	 * slope. Markers keep their last height where TraceGround finds no ground.
	 * @param TraceGround (ground XY, height to trace around, out ground point) -> whether ground was hit.
	 */
	void FollowGround(const TFunctionRef<bool(const FVector2D&, float, FVector&)> TraceGround);

	/** @return Whether any marker is shown. */
	bool GetIsShowingMarkers() const { return M_ShownAreaCount > 0 || bM_IsShowingExitArrow; }

	/** @brief Fills the roots of the shown drop-off areas (in area order) and the exit arrow root (null if hidden). */
	void GetShownMarkerRoots(TArray<const USceneComponent*>& OutAreaRoots,
	                         const USceneComponent*& OutExitArrowRoot) const;

	/** @brief Grows the bounds by the shown markers, so the placement panel docks clear of them. */
	void AddShownMarkerBounds(FBox& InOutBounds) const;

private:
	static void PlaceRootOnGround(USceneComponent& Root,
	                              const TFunctionRef<bool(const FVector2D&, float, FVector&)> TraceGround);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_ColorMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_TextMaterial;

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_ConeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_DropOffMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_DropOffFillMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_TrainingExitMaterial;

	// Grows to the most areas a building had; unused ones are hidden.
	UPROPERTY()
	TArray<FNomadicPreviewDropOffAreaVisual> M_AreaVisuals;

	int32 M_ShownAreaCount = 0;

	UPROPERTY()
	TObjectPtr<USceneComponent> M_ExitArrowRoot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ExitArrowShaft;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ExitArrowHead;

	bool bM_IsShowingExitArrow = false;

	bool EnsureMaterials(AActor& Owner);
	bool GetHasValidAssets() const;

	UStaticMeshComponent* CreateShapeComponent(AActor& Owner, USceneComponent& Parent, UStaticMesh* Mesh,
	                                           UMaterialInterface* Material) const;
	USceneComponent* CreateRootComponent(AActor& Owner, USceneComponent& AttachParent) const;

	void AddAreaVisual(AActor& Owner, USceneComponent& AttachParent);
	void ShowArea(FNomadicPreviewDropOffAreaVisual& Visual, const FNomadicPreviewDropOffArea& Area) const;

	bool EnsureExitArrow(AActor& Owner, USceneComponent& AttachParent);
	void ShowExitArrow(const FNomadicPreviewTrainingExit& Exit);
};
