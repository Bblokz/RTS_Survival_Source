// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RTS_Survival/Camera/Settings/RTSCameraDeveloperSettings.h"
#include "RTS_Survival/Types/MovePlayerCameraTypes.h"
#include "PlayerCameraController.generated.h"

class USpringArmComponent;
class ACameraPawn;
class AActor;
class UPrimitiveComponent;

UENUM(BlueprintType)
enum class ECameraBoundaryAxisSpace : uint8
{
	World = 0,
	ActorLocal = 1
};

UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ECameraBoundaryBlockedSides : uint8
{
	None = 0 UMETA(Hidden),
	PositiveX = 1 << 0,
	NegativeX = 1 << 1,
	PositiveY = 1 << 2,
	NegativeY = 1 << 3
};
ENUM_CLASS_FLAGS(ECameraBoundaryBlockedSides);

USTRUCT(BlueprintType)
struct FCameraBoundaryRegistrationParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PlayableBounds")
	FName M_BoundaryId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PlayableBounds")
	TObjectPtr<AActor> M_BoundaryActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PlayableBounds")
	bool bM_UseActorBoundsAsBoundary = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PlayableBounds")
	ECameraBoundaryAxisSpace M_AxisSpaceForBlockedSides = ECameraBoundaryAxisSpace::World;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PlayableBounds", meta = (Bitmask, BitmaskEnum = "/Script/RTS_Survival.ECameraBoundaryBlockedSides"))
	int32 M_BlockedSideFlags = 0;
};

USTRUCT()
struct FPlayerCameraBoundaryPlaneConstraint
{
	GENERATED_BODY()

	FVector M_PlaneOrigin = FVector::ZeroVector;
	FVector M_PlaneNormal = FVector::ForwardVector;
	bool bM_AllowPositiveSide = false;
	bool bM_HasSpanLimit = false;
	FVector M_SpanAxis = FVector::RightVector;
	float M_SpanAxisMin = 0.0f;
	float M_SpanAxisMax = 0.0f;
};

USTRUCT()
struct FPlayerCameraBoundarySubmissionCache
{
	GENERATED_BODY()

	FName M_BoundaryId = NAME_None;
	TArray<FPlayerCameraBoundaryPlaneConstraint> M_CachedPlaneConstraints = {};
};

/**
 * @brief Terrain-follow state of the camera pivot: the pivot keeps the height above the landscape it had at the
 * player start, so zooming in works the same in a valley as on a ridge.
 */
// Which ground a camera ground query reads.
enum class EPlayerCameraGroundQuery : uint8
{
	// The landscape or a ground structure right under the location.
	UnderLocation,
	// Also the ramps around ground structures, so the camera climbs onto them instead of jumping up their edges.
	WithStructureRamps
};

/**
 * @brief A placed viaduct or bridge piece the camera rides over, with its top heights spread into a ramp around it.
 * Built once per piece; the camera reads its ramp heights instead of tracing the piece around it every frame.
 */
struct FPlayerCameraGroundStructure
{
	TWeakObjectPtr<UPrimitiveComponent> M_Component;
	// World XY of the grid's first cell; the grid covers the piece's bounds plus the ramp's run-out.
	FVector2D M_GridOrigin = FVector2D::ZeroVector;
	float M_CellSize = 100.f;
	int32 M_CellCountX = 0;
	int32 M_CellCountY = 0;
	// Per ramp slope (1, 2, 4, 8, 16), then per cell row by row: the highest of (piece top minus slope times distance
	// to it). Steep slopes let a resting camera come down beside the piece; gentle ones lift a panning camera early.
	TArray<float> M_RampHeights;
};

USTRUCT()
struct FPlayerCameraTerrainFollowState
{
	GENERATED_BODY()

	// Set once the pivot's height above the ground at the player start is known.
	bool bM_HasHeightAboveGround = false;

	// Pivot height above the landscape, measured once at the player start.
	float M_HeightAboveGround = 0.f;

	// Pivot height at the player start: the height scripted camera tours were authored against.
	float M_ReferencePawnHeight = 0.f;

	// Pivot XY last frame; a jump larger than a pan (minimap click, scripted move) snaps the height instead of gliding.
	FVector2D M_LastPawnXY = FVector2D::ZeroVector;

	// Placed meshes from the camera settings' ground mesh list (viaducts, bridges) that count as ground for the camera
	// only; their collision stays off the Landscape channel. Gathered once, at the first terrain follow frame.
	TArray<FPlayerCameraGroundStructure> M_GroundStructures;
	bool bM_HasGatheredGroundStructures = false;

	// Smoothed horizontal pivot speed; the faster the pan, the earlier (gentler ramp) the camera climbs onto a structure.
	float M_SmoothedPanSpeed = 0.f;
	// Ramp slope the camera floor reads this frame, from M_SmoothedPanSpeed and the structure rise speed setting.
	float M_StructureRampSlope = 1.f;

	// How far the spring arm's camera lag still holds the camera below the pivot's terrain follow climbs (or above
	// its descents). The socket offset adds it back, so only panning lags and the camera keeps its ground clearance.
	float M_TerrainFollowCameraLag = 0.f;
	// The spring arm's own socket offset, before the lag correction is added to it.
	FVector M_BaseSocketOffset = FVector::ZeroVector;
	bool bM_HasBaseSocketOffset = false;
};

/**
 * @brief Handles runtime camera movement requests and applies movement constraints for the local player.
 */
UCLASS()
class RTS_SURVIVAL_API UPlayerCameraController : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerCameraController();

	UFUNCTION(BlueprintPure, Category = "Camera")
	bool IsCameraLocked() const { return bM_IsCameraLocked; }

	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetIsCameraLocked(const bool bIsLocked) { bM_IsCameraLocked = bIsLocked; }
	
	inline void SetIsPlayerInTechTreeOrArchive(const bool bIsInTechTreeOrArchive) { bM_IsPlayerInTechTreeOrArchive = bIsInTechTreeOrArchive; }

	UFUNCTION(BlueprintCallable, Category = "Camera")
	void ZoomIn();

	UFUNCTION(BlueprintCallable, Category = "Camera")
	void ZoomOut();

	/**
	 * @brief Maximum pitch in degrees the player may tilt the camera towards the horizon.
	 * Comes from the camera settings that were cached once when the game started.
	 */
	UFUNCTION(BlueprintPure, Category = "Camera")
	float GetCameraPitchLimit() const { return M_CachedCameraSettings.M_CameraPitchLimit; }

	/**
	 * @brief Base camera pan speed before the player's pan speed multiplier is applied.
	 * Comes from the camera settings that were cached once when the game started.
	 */
	UFUNCTION(BlueprintPure, Category = "Camera")
	float GetCameraPanSpeed() const { return M_CachedCameraSettings.M_CameraPanSpeed; }

	/**
	 * @brief Sets the live movement speed modifier used by edge scroll and keyboard camera movement.
	 * Starts at the value configured in the camera settings and is overwritten by input handling.
	 */
	void SetModifierCameraMovementSpeed(const float NewModifierSpeed) { M_ModifierCameraMovementSpeed = NewModifierSpeed; }

	/** @return The zoom, pitch and speed tuning this session runs with. */
	const FRTSCameraTuningSettings& GetCameraSettings() const { return M_CachedCameraSettings; }

	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetCameraMovementDisabled(const bool bIsDisabled) { bM_IsCameraMovementDisabled = bIsDisabled; }

	/**
	 * While the player drags on the minimap (near the screen edge), the drag alone moves the camera; while the
	 * cursor rests on the minimap's zoom controls, the camera stays put.
	 */
	void SetIsEdgeScrollSuppressed(const bool bIsSuppressed) { bM_IsEdgeScrollSuppressed = bIsSuppressed; }
	bool GetIsEdgeScrollSuppressed() const { return bM_IsEdgeScrollSuppressed; }

	void SetCameraMovementSpeedMultiplier(float NewMultiplier);

	UFUNCTION(BlueprintCallable, Category = "ReferencesCasts")
	void InitPlayerCameraController(ACameraPawn* NewCameraRef, USpringArmComponent* NewSpringarmRef);

	/**
	 * @brief Sets the playable-area bounds used to block camera movement beyond the map.
	 * @param NewPlayableAreaCenter World-space center of the playable area.
	 * @param NewPlayableAreaExtent Half-size of the playable square in Unreal units.
	 */
	void SetPlayableAreaBounds(const FVector& NewPlayableAreaCenter, float NewPlayableAreaExtent);

	/**
	 * @brief Registers an additional cached boundary that is evaluated together with FOW limits.
	 * @param BoundaryRegistrationParams Defines the boundary actor, ID and blocked-side settings.
	 * @return True if cached boundary constraints were generated and stored successfully.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|PlayableBounds")
	bool RegisterAdditionalCameraBoundary(const FCameraBoundaryRegistrationParams& BoundaryRegistrationParams);

	UFUNCTION(BlueprintCallable, Category = "Camera|PlayableBounds")
	bool RemoveAdditionalCameraBoundaryById(FName BoundaryId);

	UFUNCTION(BlueprintCallable, Category = "Camera|PlayableBounds")
	void RemoveAllAdditionalCameraBounds();

	void ResetCameraToBaseZoomLevel() const;
	void SetCustomCameraZoomLevel(const float NewZoomLevel) const;

	/**
	 * @brief Moves the camera when the mouse hits the corners of the viewport.
	 * Uses edgeScrollSpeed x and y to determine how fast the camera moves.
	 * @param DeltaTime
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void EdgeScroll(const float DeltaTime);

	/**
	 * @brief Moves the camera either forward left, forward right, backward left or backward right
	 * depending on the input.
	 * @param bOnForward: if the camera should be moved forward or backward.
	 * @param AxisX: input axis value, used in direction calculation.
	 * @param bOnRight: if the camera should move to the right or to the left.
	 * @param AxisY: input axis value, used in direction calculation.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void ForwardRightMovement(bool bOnForward, float AxisX, bool bOnRight, float AxisY);

	// Resets the camera to start-off pan position.
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void PanReset();

	/**
	 * @brief Moves the camera over time based on the provided FMovePlayerCamera struct.
	 * If a move is already in progress, it is queued.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void MoveCameraOverTime(const FMovePlayerCamera& NewMove);

	/** @return False when there is no camera pawn (menu maps). */
	bool GetCameraPawnPose(FVector& OutLocation, FRotator& OutRotation) const;

	// True while a MoveCameraOverTime move runs or waits in the queue; it places the pawn every frame until done.
	bool GetIsMovingOverTime() const { return bM_IsCameraMoving || M_CameraMoveQueue.Num() > 0; }

	/**
	 * @brief Scripted camera shots (mission location intros) place the pawn every frame while player input is locked.
	 * The move keeps to the camera bounds, so it stops at a boundary instead of leaving the playable area.
	 */
	void ApplyScriptedCameraPose(const FVector& Location, const FRotator& Rotation);

	/**
	 * @brief Like ApplyScriptedCameraPose, but also places the pivot at Location.Z.
	 * Camera tours use it to frame shots from the height they were authored at, wherever the player was looking.
	 */
	void ApplyScriptedCameraPoseWithHeight(const FVector& Location, const FRotator& Rotation);

	/**
	 * @brief The pivot follows the landscape height; scripted shots were authored with it at the player start height.
	 * @return The pivot height at the player start, or the current pivot height before that is known.
	 */
	float GetReferenceCameraPawnHeight() const;

	/** @return False until the pivot's height above the landscape at the player start has been measured. */
	bool GetTerrainFollowHeightAboveGround(float& OutHeightAboveGround) const;

	/** @return The placed viaduct and bridge pieces the camera rides over as ground (empty before the first frame). */
	TArray<UPrimitiveComponent*> GetTerrainFollowGroundStructures() const;

	bool GetIsCameraMovementDisabled() const { return bM_IsCameraMovementDisabled; }

	/**
	 * @brief Reads what a scripted shot needs to aim the camera at a ground point.
	 * @param OutArmLength Current spring arm length (zoom).
	 * @param OutArmRelativeRotation Spring arm rotation relative to the camera pawn (its fixed RTS tilt).
	 * @return False when there is no camera pawn or spring arm.
	 */
	bool GetScriptedCameraArmState(float& OutArmLength, FRotator& OutArmRelativeRotation) const;

	/** Scripted shots (mission camera tours) set the zoom while player input is locked; no zoom limits apply. */
	void ApplyScriptedCameraArmLength(const float ArmLength) const;


	virtual void BeginPlay() override;
	virtual void PostInitProperties() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

private:
	/**
	 * @brief Copies the active (gameplay or cinematic) camera limits from the developer settings.
	 * Called once on BeginPlay so no settings lookup happens on the zoom hot path.
	 */
	void CacheCameraSettings();

	bool GetIsLockedOrDisabled() const;

	// Zoom, pitch and speed tuning resolved once at game start; defaults match the gameplay settings.
	FRTSCameraTuningSettings M_CachedCameraSettings = FRTSCameraTuningSettings();

	// Live movement speed modifier, seeded from the cached settings and changed by input handling.
	float M_ModifierCameraMovementSpeed = FRTSCameraTuningSettings().M_DefaultModifierCameraMovementSpeed;
	// References
	UPROPERTY()
	ACameraPawn* M_PlayerCamera;

	UPROPERTY()
	USpringArmComponent* M_SpringArmComponent;

	// Edge scroll speeds.
	float EdgeScrollSpeedX;
	float EdgeScrollSpeedY;
	float M_EdgeScrollAccelX;
	float M_EdgeScrollAccelY;
	float M_CameraMovementSpeedMultiplier;

	bool bM_IsCameraMovementDisabled;
	bool bM_IsEdgeScrollSuppressed = false;
	bool bM_IsPlayerInTechTreeOrArchive;
	float M_BaseCameraZoomLevel;

	UPROPERTY()
	TArray<FMovePlayerCamera> M_CameraMoveQueue;
	bool bM_IsCameraMoving = false;
	UPROPERTY()
	FMovePlayerCamera M_CurrentMove;
	FVector M_MoveStartLocation;
	float M_MoveStartTime = 0.0f;
	float M_MoveDuration = 0.0f;
	FTimerHandle M_MoveCameraTimerHandle;

	// Callback when the current move is complete.
	void OnCameraMoveComplete();

	bool GetIsValidCameraPawn() const;
	bool GetIsValidSpringArmComponent() const;

	void GetViewportSizeAndMouse(
		float& OutScreenX,
		float& OutScreenY,
		float& OutMouseX,
		float& OutMouseY,
		bool& bOutIsMouseInViewport) const;

	bool GetCanMoveCameraByWorldDelta(const FVector& WorldDelta) const;
	bool GetCanMoveCameraToLocation(const FVector& TargetCameraLocation) const;
	bool GetAreAllPlaneConstraintsSatisfied(
		const FVector& TargetCameraLocation,
		const TArray<FPlayerCameraBoundaryPlaneConstraint>& PlaneConstraints) const;
	bool GetIsBoundaryIdValidForRegistration(const FName& BoundaryId, const FString& CallingFunctionName) const;
	bool GetCanBuildBoundaryFromActor(const AActor* BoundaryActor, const FString& CallingFunctionName) const;
	bool GetHasSideFlag(const int32 BlockedSideFlags, const ECameraBoundaryBlockedSides SideFlag) const;
	bool GetHasAnyBlockedSideFlags(const int32 BlockedSideFlags) const;
	void SetFowBoundaryConstraints(const FVector& NewPlayableAreaCenter, const float NewPlayableAreaExtent);
	void AddPlaneConstraint(
		const FVector& PlaneOrigin,
		const FVector& PlaneNormal,
		const bool bAllowPositiveSide,
		TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const;
	/**
	 * @brief Builds a directional boundary from a specific boundary face and limits it to the opposite-axis span.
	 * This keeps blocked movement local to the actor bounds instead of creating a global half-plane.
	 * @param PlaneAxisValue Plane position on the plane-normal axis.
	 * @param PlaneNormal Axis that determines the blocked side.
	 * @param bAllowPositiveSide True when movement is allowed on the positive side of the plane.
	 * @param SpanAxis Axis used to clamp where this boundary is active.
	 * @param SpanAxisMin Lower span limit on SpanAxis.
	 * @param SpanAxisMax Upper span limit on SpanAxis.
	 * @param OutConstraints Output array receiving the generated constraint.
	 */
	void AddDirectionalSideConstraintWithSpan(
		const float PlaneAxisValue,
		const FVector& PlaneNormal,
		const bool bAllowPositiveSide,
		const FVector& SpanAxis,
		const float SpanAxisMin,
		const float SpanAxisMax,
		TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const;
	void AddBoxBoundaryConstraints(const FBox& WorldSpaceBox, TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const;
	/**
	 * @brief Calculates boundary-face positions and span limits from actor bounds in the selected axis space.
	 * This allows side flags to block from the actor boundary face instead of from actor origin.
	 * @param BoundaryActor Actor whose component bounds define the boundary area.
	 * @param AxisSpaceForBlockedSides Chooses world or actor-local axes for side evaluation.
	 * @param OutAxisX Returned X axis used for side checks.
	 * @param OutAxisY Returned Y axis used for span checks.
	 * @param OutMinX Returned minimum projection on OutAxisX.
	 * @param OutMaxX Returned maximum projection on OutAxisX.
	 * @param OutMinY Returned minimum projection on OutAxisY.
	 * @param OutMaxY Returned maximum projection on OutAxisY.
	 * @return True when valid axes and bounds were available to build directional constraints.
	 */
	bool TryGetBoundaryAxisExtents(
		const AActor* BoundaryActor,
		const ECameraBoundaryAxisSpace AxisSpaceForBlockedSides,
		FVector& OutAxisX,
		FVector& OutAxisY,
		float& OutMinX,
		float& OutMaxX,
		float& OutMinY,
		float& OutMaxY) const;
	/**
	 * @brief Converts blocked-side settings into cached plane constraints so side rules are evaluated cheaply at runtime.
	 * @param BoundaryActor Source actor that provides origin and optional local axis directions.
	 * @param AxisSpaceForBlockedSides Chooses whether blocked side checks use world or actor-local axes.
	 * @param BlockedSideFlags Bitmask of blocked sides that should become plane constraints.
	 * @param OutConstraints Output array receiving generated constraints.
	 */
	void AddDirectionalSideConstraints(
		const AActor* BoundaryActor,
		const ECameraBoundaryAxisSpace AxisSpaceForBlockedSides,
		const int32 BlockedSideFlags,
		TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const;
	void RebuildCachedAdditionalPlaneConstraints();
	void TryMoveCameraByWorldDelta(const FVector& WorldDelta) const;
	void TryMoveCameraToLocation(const FVector& TargetCameraLocation) const;
	void TryMoveCameraToLocationWithHeight(const FVector& TargetCameraLocation) const;

	/**
	 * @brief Raises or lowers the camera pivot with the landscape under it, the way aircraft follow terrain.
	 * Paused while the camera is locked or disabled, so scripted shots keep the height they computed with.
	 * @return How far it moved the pivot up (positive) or down this frame.
	 */
	float Tick_FollowTerrainHeight(const float DeltaTime);

	/**
	 * @brief Spring arm camera lag would trail the camera behind each terrain follow height change and into the slope
	 * or structure ahead; this adds the trailing height back through the socket offset, so only panning lags.
	 * @param DeltaTime Frame time, the same the spring arm lags with this frame.
	 * @param FollowHeightChange How far terrain follow moved the pivot up or down this frame.
	 */
	void Tick_CancelTerrainFollowCameraLag(const float DeltaTime, const float FollowHeightChange);

	/**
	 * @brief Mirrors USpringArmComponent's location lag (substeps included) for a height gap alone.
	 * @return The part of the gap the lag still holds back after this frame.
	 */
	float GetSpringArmLagAfterFrame(const float HeightGap, const float DeltaTime) const;

	FVector GetBaseSocketOffset() const;

	// Measures the pivot's height above the ground once, at the first frame the ground under it is found.
	bool TryCaptureHeightAboveGround();

	/**
	 * @brief Pivot heights that keep the pivot at its height above ground and the camera (hanging behind the pivot on
	 * the spring arm) clear of the ground under it.
	 * @param PawnLocation Current pivot location.
	 * @param GroundHeightUnderPawn Ground height under the pivot (landscape or ground structure).
	 * @param OutTargetHeight Height the pivot glides towards.
	 * @param OutMinHeight Lowest pivot height that keeps the pivot on and the camera clear of the ground; no glide goes lower.
	 */
	void GetTerrainFollowHeights(const FVector& PawnLocation, const float GroundHeightUnderPawn,
	                             float& OutTargetHeight, float& OutMinHeight) const;

	/**
	 * @brief Spring arm lag trails the camera behind the pivot while panning, over other ground than its rest spot.
	 * @param CameraHeightAbovePawn The camera's height above the pivot at rest.
	 * @return Lowest pivot height that keeps the trailing camera clear; the lowest float without a camera or ground.
	 */
	float GetPawnHeightToClearTrailingCamera(const float CameraHeightAbovePawn) const;

	/**
	 * @brief Traces the landscape channel straight down, skipping movable blockers.
	 * @param Location XY to trace at; the trace spans far above and below it.
	 * @param OutGroundHeight Landscape height when found.
	 * @return False when there is no static ground under the location (off the landscape, menu maps).
	 */
	bool TraceLandscapeGroundHeight(const FVector& Location, float& OutGroundHeight) const;

	/**
	 * @brief The ground the camera follows: the landscape, or a ground structure (viaduct, bridge) on top of it.
	 * @param Location XY to trace at.
	 * @param Query Whether the ramps around ground structures count too (for the camera, not the pivot).
	 * @param OutGroundHeight The highest of them when found.
	 * @return False when neither the landscape nor a structure is under the location.
	 */
	bool TraceCameraGroundHeight(const FVector& Location, const EPlayerCameraGroundQuery Query,
	                             float& OutGroundHeight) const;

	/**
	 * @brief Highest ground structure (or structure ramp) at the location, see TraceCameraGroundHeight.
	 * @return False when no ground structure or ramp covers the location.
	 */
	bool TraceGroundStructureHeight(const FVector& Location, const EPlayerCameraGroundQuery Query,
	                                float& OutStructureHeight) const;

	// Finds the placed components that use the camera settings' ground meshes.
	void GatherGroundStructures();
	void UpdateStructureRampSlope(const float DeltaTime, const FVector2D& PawnXY, const bool bHasJumped);
	void AddGroundStructuresOfActor(AActor& Actor, const TSet<FSoftObjectPath>& GroundMeshPaths);

	UPROPERTY()
	FPlayerCameraTerrainFollowState M_TerrainFollow;

	bool bM_IsCameraLocked = false;
	bool bM_HasFowPlayableAreaBounds = false;
	// Cached constraints generated from the FOW map center/extent.
	UPROPERTY()
	TArray<FPlayerCameraBoundaryPlaneConstraint> M_FowPlaneConstraints = {};

	// Flattened constraints from all additional submissions, rebuilt only when registrations change.
	UPROPERTY()
	TArray<FPlayerCameraBoundaryPlaneConstraint> M_CachedAdditionalPlaneConstraints = {};

	UPROPERTY()
	TArray<FPlayerCameraBoundarySubmissionCache> M_AdditionalBoundarySubmissionCaches = {};
};
