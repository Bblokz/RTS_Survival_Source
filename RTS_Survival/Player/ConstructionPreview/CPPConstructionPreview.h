// Copyright Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BuildingPreviewMode/PlayerBuildingPreviewMode.h"
#include "BxpConstructionData/BxpConstructionData.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "Components/BoxComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/WidgetComponent.h"
#include "ConstructionPreviewSounds/ConstructionPreviewSounds.h"
#include "NomadicPreviewAttachments/FNomadicPreviewAttachments.h"
#include "NomadicPreviewAttachments/FNomadicPreviewAttachmentState.h"
#include "NomadicPreviewAttachments/FNomadicPreviewBuildingMarkers.h"
#include "PlacementRangeRing/PlacementRangeRing.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionData/FieldConstructionData.h"
#include "RTS_Survival/RTSComponents/RadiusComp/RadiusComp.h"
#include "SocketConstructionWidget/WSocketConstructionWidget.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"


#include "CPPConstructionPreview.generated.h"

#ifndef RTS_WITH_SHIPPING_MAP_TESTS
#define RTS_WITH_SHIPPING_MAP_TESTS 0
#endif

class ABuildingGridOverlay;
struct FBxpConstructionData;
struct FPlacementPanelContent;
struct FPlacementPanelStatRow;
enum class EPlayerBuildingPreviewMode : uint8;
class AConstructionRadiusHelper;
class UW_PlacementPanel;
class UW_PreviewStats;
class UFieldConstructionAbilityComponent;

/** Why the construction preview refuses a click at its spot; the placement panel tells the player. */
enum class EConstructionPlacementIssue : uint8
{
	None,
	// The cursor is not over ground the preview can stand on (sky, outside the map).
	NoGroundUnderCursor,
	// The preview needs a build radius but the player has none.
	NoBuildRadius,
	OutsideBuildRadius,
	// The footprint overlaps a unit, building or other obstacle.
	Blocked,
	TooSteep,
	// Socket and origin expansions: there is no free spot on the host building to snap to.
	NoAttachPoint,
	// The unit that would build it has a rule of its own; M_BuilderRefusal says which.
	RefusedByBuilder
};
class RTS_SURVIVAL_API ACPPController;
// Forward declarations.
class AStaticPreviewMesh;
class AResourceUnloadStation;
class UInstancedStaticMeshComponent;

/**
 * @brief The second step of placing a rotatable preview: the first click fixed the spot, the mouse now aims the
 * preview's front (+X) and a second click confirms. Only ACPPConstructionPreview uses it.
 */
struct FConstructionPreviewRotateClickState
{
	bool bIsLocked = false;

	// Where the first click hit: the placement commits here, not where the confirming click aimed.
	FVector ClickedLocation = FVector::ZeroVector;

	// The ground under the cursor that the tick used at the first click; the placement checks keep running there.
	FVector AnchorCursorLocation = FVector::ZeroVector;

	// The mouse turns the preview only when its snapped yaw changes, so the rotate keys still work while it rests.
	bool bHasAppliedCursorYaw = false;
	float LastAppliedCursorYaw = 0.f;

	void Reset() { *this = FConstructionPreviewRotateClickState(); }
};

/**
 * @brief The construction preview of a building that is moved along a grid at the cursor location.
 * Start and stop the preview with StartBuildingPreview and StopBuildingPreview.
 * Needs to be initialized with InitConstructionPreview.
 * On the second click of building a static preview mesh is spawned which is saved at the constructor unit.
 */
UCLASS()
class RTS_SURVIVAL_API ACPPConstructionPreview : public AActorObjectsMaster
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	ACPPConstructionPreview(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Keep the selection overlay independent of placement markers.
	 * @param Station The selected harvester's unload station.
	 * @param ReservedBay The claimed bay, or INDEX_NONE to show the waiting queue.
	 * @param HarvesterLocation Current vehicle position for a claimed bay.
	 */
	void ShowHarvesterQueue(const AResourceUnloadStation& Station, int32 ReservedBay, const FVector& HarvesterLocation);
	void HideHarvesterQueue();

	EFieldConstructionType GetActiveFieldConstructionType()const;

	FVector GetBxpPreviewLocation(const FVector& ClickedLocation) const;

	FName GetBxpSocketName() const;

// Also in map tests: headless there is no cursor for the tick to snap a socket or origin BXP preview to.
#if RTS_WITH_SHIPPING_MAP_TESTS || RTS_WITH_MAP_TESTS
	bool ShippingTest_GetHasActivePreview() const;
	bool ShippingTest_PrimeBxpPlacementAtLocation(const FVector& InClickedLocation);
#endif

#if RTS_WITH_MAP_TESTS
	/**
	 * @brief Map tests: judges a field defense placement with this spot standing in for the cursor, exactly as the
	 * tick does; the field defense preview must be active.
	 * @param CursorLocation Ground location that stands in for the cursor.
	 * @param OutInclineDegrees The incline of the plane fitted through the footprint's ground samples.
	 * @return Whether a placement click there would be accepted.
	 */
	bool MapTest_EvaluateFieldDefensePlacement(const FVector& CursorLocation, float& OutInclineDegrees);

	/** @return Map tests: the world area of the last evaluated field defense footprint. */
	FBox2D MapTest_GetFieldDefenseFootprintArea() const { return M_FieldDefenseFootprintArea; }

	/** @return Map tests: world XY centres of the grid tiles of the last evaluated footprint. */
	TArray<FVector2D> MapTest_GetFootprintSquareCenters() const { return M_FootprintSquareCenters; }

	/** @return Map tests: centre-to-centre distance of the building grid tiles. */
	float MapTest_GetGridStep() const { return GetGridStep(); }

	/** Map tests: turns the active preview to this world yaw, as the rotate keys or the aiming click would. */
	void MapTest_SetPreviewYaw(const float Yaw);

	/** @return Map tests: the component that shows the active preview mesh. */
	UStaticMeshComponent* MapTest_GetPreviewMeshComponent() const { return PreviewMesh; }

	/**
	 * @brief Map tests: judges a nomadic conversion placement with this spot standing in for the cursor, exactly as
	 * the tick does; the nomadic preview must be active.
	 * @param CursorLocation Ground location that stands in for the cursor.
	 * @return Whether a placement click there would be accepted.
	 */
	bool MapTest_EvaluateNomadicPlacement(const FVector& CursorLocation);

	/**
	 * @brief Map tests: the tick uses this spot in place of the live cursor (headless there is none), so placement,
	 * markers and panel all run through the real tick path there.
	 * @param CursorLocation The ground spot that stands in for the cursor; unset returns to the live cursor.
	 */
	void MapTest_SetFixedCursorLocation(const TOptional<FVector>& CursorLocation)
	{
		M_MapTestFixedCursorLocation = CursorLocation;
	}

	/** @return Map tests: whether the last tick judged the active preview's spot placeable. */
	bool MapTest_GetIsValidBuildingLocation() const { return bM_IsValidBuildingLocation; }

	/** @return Map tests: the drop-off areas and training rectangle shown on a nomadic preview. */
	const FNomadicPreviewBuildingMarkers& MapTest_GetNomadicBuildingMarkers() const { return M_NomadicBuildingMarkers; }

	/** @return Map tests: whether the active preview must be placed inside a build radius. */
	bool MapTest_GetNeedsBuildRadius() const { return bM_NeedWithinBuildRadius; }

	/** @return Map tests: the range and yaw limit of the shown weapon range ring; without a weapon when none is shown. */
	const FLongestWeaponRange& MapTest_GetShownWeaponRange() const { return M_WeaponRangeRing.GetWeaponRange(); }

	/** @return Map tests: whether the radius pool draws a weapon range ring for the preview. */
	bool MapTest_GetIsWeaponRangeRingShown() const { return M_WeaponRangeRing.GetIsShown(*this); }
#endif

	/** @return If the building preview is overlapping with something. */
	bool GetIsBuildingPreviewBlocked() const;

	FBxpConstructionData GetBxpConstructionData() const { return BxpConstructionData; }

	AStaticPreviewMesh* CreateStaticMeshActor(const FRotator& Rotation, ANomadicVehicle* NomadicConstructing = nullptr) const;


	/**
	 * @brief Starts the static mesh preview of the building of the provided mesh.
	 * @param NewPreviewMesh The mesh that will be displayed.
	 * @param BuildRadii The build radii in which we can place the building.
	 * @param bNeedWithinBuildRadius Whether the building needs to be placed within a build radius note that if this is set
	 * to false the radii will be ignored.
	 * @param PreviewAttachments
	 * @note Do not call directly but use the CppController::StartBuildingPreview.
	 */
	void StartNomadicPreview(
		UStaticMesh* NewPreviewMesh, const TArray<URadiusComp*>& BuildRadii, const bool bNeedWithinBuildRadius = false,
		const
		FNomadicPreviewAttachments& PreviewAttachments = {});


	// pre bxp construction data is valid.
	/**
	 * @brief Sets the active preview mode depending on the type of provided building expansion.
	 * @param NewPreviewMesh What mesh to use for preview (gets dymaic materials for construction applied).
	 * @param bNeedWithinBuildRadius Whether the preview mesh needs to be placed within a building radius. Note that
	 * if the mode is set to snap to sockets or origin then no radius checks are preformed.
	 * @param HostLocation 
	 * @param ConstructionData 
	 */
	void StartBxpPreview(UStaticMesh* NewPreviewMesh, const bool bNeedWithinBuildRadius = false, const FVector&
		                     HostLocation = {}, const FBxpConstructionData& ConstructionData = FBxpConstructionData());

	void StartFieldConstructionPreview(UStaticMesh* FieldPreviewMesh,
	                                   const FFieldConstructionData ConstructionData, const TArray<URadiusComp*>& BuildRadii,
	                                   UFieldConstructionAbilityComponent* Builder = nullptr);

	/**
	 * @brief Starts planning a field defense from a trainer: unlike other previews the whole grid aligned footprint
	 * is checked for overlaps and for the incline of the ground under it.
	 * @param FieldDefensePreviewMesh The mesh that shows the defense.
	 * @param Footprint The area the defense needs, in world units on the building grid.
	 * @param BuildRadii The radii the defense has to be placed in.
	 * @note Do not call directly but use ACPPController::StartFieldDefensePlacement.
	 */
	void StartFieldDefensePreview(
		UStaticMesh* FieldDefensePreviewMesh,
		const FBuildingFootprint& Footprint,
		const TArray<URadiusComp*>& BuildRadii);

	/**
	 * @brief Rings the active preview with the range of the expansion's longest weapon until the preview ends or is
	 * replaced. Call it right after starting the preview: the preview itself only knows a mesh.
	 * @param BxpType The expansion being placed; an unarmed one shows no ring.
	 */
	void ShowWeaponRangeOfExpansion(const EBuildingExpansionType BxpType);

	/**
	 * @brief Leaves a static preview at the planned spot that keeps the checked footprint blocked until the
	 * defense replaces it, and moves the player's units out of that footprint.
	 * @return Null when there is no field defense preview or the static preview could not be spawned.
	 */
	AStaticPreviewMesh* CreateFieldDefenseStaticPreview() const;

	/** @return The grid snapped spot of the field defense preview: the spot whose footprint was checked. */
	FVector GetFieldDefensePlacementLocation() const { return GetActorLocation(); }


	inline UStaticMesh* GetPreviewMesh() const { return PreviewMesh->GetStaticMesh(); }

	/** @return The see-through material of planned buildings; the host shows its network players' plans with it too. */
	UMaterialInstance* GetStaticPreviewMaterial() const { return M_ConstructionPreviewMaterial; }

	/**
	 * @brief Stops the static mesh preview of the building by setting the preview mesh to nullptr.
	 * And letting the tick function know that there is no active preview.
	 */
	UFUNCTION(BlueprintCallable)
	void StopBuildingPreview(const bool bIsPlacedSuccessfully = false);

	/**
	 * @brief Rotates the building preview clockwise by m_RotationDegrees.
	 *
	 * This function updates the rotation of the preview mesh, rotating it clockwise around its up axis
	 * by the angle specified in m_RotationDegrees.
	 */
	UFUNCTION()
	void RotatePreviewClockwise() const;

	/**
	 * @brief Rotates the building preview counterclockwise by m_RotationDegrees.
	 *
	 * This function updates the rotation of the preview mesh, rotating it counterclockwise around its up axis
	 * by the angle specified in m_RotationDegrees.
	 */
	UFUNCTION()
	void RotatePreviewCounterclockwise() const;

	FRotator GetPreviewRotation() const;

	/** @return Whether the player may turn the active preview; snapped expansions take their host's facing. */
	bool GetIsRotationAllowed() const;

	/** @return Whether a first click fixed the spot and the mouse now turns the preview until a confirming click. */
	bool GetIsChoosingPlacementRotation() const { return M_RotateClickState.bIsLocked; }

	/**
	 * @brief First click on a rotatable preview: players expect to drop the building and then aim it with the mouse,
	 * so the preview stays on this spot until a second click confirms the facing.
	 * @param ClickedLocation Where the first click hit; the placement commits at this location.
	 */
	void LockPlacementLocationForRotation(const FVector& ClickedLocation);

	/** @return Where the first click hit; only meaningful while GetIsChoosingPlacementRotation. */
	FVector GetLockedPlacementClickLocation() const { return M_RotateClickState.ClickedLocation; }

	/** @brief The preview follows the cursor again; the facing chosen so far is kept. */
	void UnlockPlacementLocation();

	UStaticMeshSocket* GetBxpSocketSnappingSnappedToSocket() const { return M_SocketToSnapTo; }

	/**
	 * @return The screen-space panel that describes the placement; the field trench placement shows its own content in
	 * it as well. Null before InitConstructionPreview.
	 */
	UW_PlacementPanel* GetPlacementPanel() const { return M_PlacementPanel; }

protected:
	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TSubclassOf<AConstructionRadiusHelper> ExpansionRadiusHelperClass;
	/**
	 * Call in begin play.
	 * @param NewPlayerController The playercontroller.
	 * @param ConstructionMaterial The material to use for the preview mesh.
	 * @param PreviewStatsWidget The widget that shows building instructions and current stats of the construction placement.
	 * @param PreviewStatsWidgetComponent The widget component that shows the preview stats widget.
	 * @param NewPreviewSoundSettings
	 * @param InSocketWidgetClass
	 * @param InGridOverlayClass
	 */
	UFUNCTION(BlueprintCallable, Category="ReferenceCasts")
	void InitConstructionPreview(
		ACPPController* NewPlayerController,
		UMaterialInstance* ConstructionMaterial,
		UW_PreviewStats* PreviewStatsWidget,
		UWidgetComponent* PreviewStatsWidgetComponent,
		FConstructionPreviewSounds NewPreviewSoundSettings, TSubclassOf<UWSocketConstructionWidget> InSocketWidgetClass,
		TSubclassOf
		<ABuildingGridOverlay> InGridOverlayClass);

	UPROPERTY(BlueprintReadOnly, Category="Reference")
	ACPPController* PlayerController;

	/**
	 * Calculates the mouse position on the landscape and snaps it to the grid if there is an active preview.
	 * Displays the preview mesh at the cursor location with the valid or invalid material depending on the overlap.
	 * @param DeltaTime 
	 */
	virtual void Tick(float DeltaTime) override;

	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Name for the preview mesh component.
	static FName PreviewMeshComponentName;

	/** The static mesh on which the preview is placed. */
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Transient)
	TObjectPtr<UStaticMeshComponent> PreviewMesh;

	UPROPERTY(BlueprintReadOnly)
	FVector CursorWorldPosition;

	// Degrees to rotate the building preview
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Building Rotation")
	float RotationDegrees;

private:
	bool EnsureBxpPreviewRequestIsValid(
		const UStaticMesh* NewPreviewMesh,
		const bool bNeedWithinBuildRadius, const FVector& HostLocation,
		const FBxpConstructionData& ConstructionData) const;

	bool EnsureFieldConstructionRequestIsValid(
		const UStaticMesh* NewPreviewMesh,
		const FFieldConstructionData& ConstructionData) const;

	// Keeps track of the build radius that the nomadic building will provide once placed.
	FNomadicPreviewAttachmentState M_NomadicPreviewAttachmentState;

	// Where the nomadic building being placed takes harvester drop-offs and lets its trained units out.
	UPROPERTY()
	FNomadicPreviewBuildingMarkers M_NomadicBuildingMarkers;

	// Separate from the cursor markers so distant bays never affect placement panel bounds.
	UPROPERTY()
	FNomadicPreviewBuildingMarkers M_ExistingDropOffMarkers;

	// Independent of the all-sites placement overlay, including when placement starts or ends.
	UPROPERTY()
	FNomadicPreviewBuildingMarkers M_QueueMarker;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_QueueDots;

	// Avoid repeating landscape traces and instance uploads for stationary queues.
	TArray<FVector> M_QueuePath;
	bool bM_ShowingReservedBay = false;

	void CreateQueueDots();
	bool GetIsValidQueueDots() const;
	void ShowQueueBay(const AResourceUnloadStation& Station, int32 BayIndex);
	void DrawQueuePath();

	/**
	 * @brief Ground the dots and arrowhead so the FIFO direction stays visible on slopes.
	 * @param Start Current waiter position.
	 * @param Target Previous waiter or the bay pick point.
	 * @param Instances Receives world transforms for the shared rally material.
	 */
	void AppendQueueLink(const FVector& Start, const FVector& Target, TArray<FTransform>& Instances) const;
	FVector GetQueueGroundPoint(const FVector& Location) const;

	float M_DropOffRefreshRemaining = 0.f;
	void RefreshExistingDropOffMarkers();

#if RTS_WITH_MAP_TESTS
	// Map tests: stands in for the live cursor while set.
	TOptional<FVector> M_MapTestFixedCursorLocation;
#endif

	/** @brief Lays the drop-off labels flat and upright for the camera; they would read sideways once rotated. */
	/** @brief Keeps the nomadic markers on the ground under them and their labels upright for the camera. */
	void UpdateNomadicBuildingMarkers();

	// The tick used for nomadic building placement and free bxp building placement
	// Note that it is still possible to not have to place in building radii if bM_NeedWithinBuildRadius is false for
	// example when placing the Nomadic HQ building.
	bool TickRadiiBuildingPlacement(bool& bOutHasValidIncline);

	// The tick used for field construction placement where the slope angle is disregarded entirely.
	bool TickFieldConstructionPlacement(bool& bOutHasValidIncline);

	// The tick used for planning field defenses; checks overlaps and incline over the whole footprint.
	bool TickFieldDefensePlacement(bool& bOutHasValidIncline);

	// The footprint of the field defense being planned.
	FBuildingFootprint M_FieldDefenseFootprint;

	// World XY area of the grid tiles under the planned field defense; refreshed with the grid overlaps every tick
	// so that the incline check and the static preview's blocker cover exactly the tiles that were checked.
	FBox2D M_FieldDefenseFootprintArea;

	/**
	 * @brief Samples the ground over the field defense footprint and fits a plane through the samples.
	 * @return Whether the plane is flat enough and no sample lies too far above or below it (bumps, ditches).
	 * @post M_SlopeAngle holds the incline of the fitted plane for the preview stats.
	 */
	bool IsFieldDefenseInclineValid();

	/**
	 * @param SampleLocation2D Where on the footprint to sample.
	 * @param PlacementHeight The height of the preview; the trace runs well above and below it.
	 * @param OutGroundPoint The ground at the sample.
	 * @return Whether ground was found.
	 */
	bool TraceFieldDefenseGroundSample(
		const FVector2D& SampleLocation2D,
		const float PlacementHeight,
		FVector& OutGroundPoint) const;

	/** @return The footprint the grid overlay marks: none for nomadic previews (mesh projection is used). */
	FBuildingFootprint GetActiveGridFootprint() const;

	/** @param FootprintIndices The grid tiles under the field defense preview. */
	void UpdateFieldDefenseFootprintArea(const TArray<int32>& FootprintIndices);

	/** @return The distance between neighbouring grid tile centres, the step the preview snaps with. */
	float GetGridStep() const;

	// Snaps to the closest socket location, disregards slopes/inlcline.
	bool TickSocketBxpBuildingPlacement(bool& bOutHasValidIncline);

	// Snaps to the origin of the building, disregards slopes/incline.
	bool TickAtBuildingOriginBxpPlacement(bool& bOutHasValidIncline);

	UPROPERTY()
	TObjectPtr<AConstructionRadiusHelper> M_ExpansionRadiusHelper;

	bool GetIsValidExpansionRadiusHelper() const;

	/** @return The world mouse position snapped to the grid. */
	FVector GetGridSnapAdjusted(
		const FVector& MouseWorldPosition,
		const float ExtraHeight = 0) const;

	/** @return The Socket location of the one closest to the mouse position. */
	FVector GetSnapToClosestSocketLocation(
		const UStaticMeshComponent* SocketMeshComp,
		const TArray<UStaticMeshSocket*>& SocketList,
		const FVector& InMouseWorldPosition, bool& bOutValidPosition, UStaticMeshSocket*& OutSocket, FRotator&
		OutSocketRotation) const;

	/** @return Regardless of the mouse world position for this type of bxp we snap to the origin of the building. */
	FVector GetSnapToBuildingOriginLocation(
		const UStaticMeshComponent* SocketMeshComp,
		bool& bOutValidPosition) const;

	// Whether there is a preview active.
	EConstructionPreviewMode M_ActivePreviewStatus;
	bool GetHasActivePreview() const;


	/** @return Whether the overlay footprint overlaps with something. */
	bool IsOverlayFootprintOverlapping() const;
	/** @return Whether the footprint lies on the track of a rail base, where nothing can be built. */
	bool GetIsFootprintOnRails() const;

	// The Displayed building Material.
	// Safe non-owning reference using GC system.
	UPROPERTY()
	UMaterialInstance* M_ConstructionPreviewMaterial;

	bool bM_IsValidCursorLocation;

	bool bM_IsValidBuildingLocation;

	// The angle in degrees that the slope of the landscape has to the preview mesh.
	float M_SlopeAngle;

	// The old world-space stats widget that floated above the preview and covered it on the top-down camera. The
	// Blueprint still hands it over; it is kept hidden since the screen-space placement panel replaced it.
	UPROPERTY()
	UW_PreviewStats* M_PreviewStatsWidget;

	// Reference to the old stats widget as component; hidden for good in InitConstructionPreview.
	UPROPERTY()
	UWidgetComponent* M_PreviewStatsWidgetComponent;

	// Screen-space panel docked beside the preview's projected bounds, so it never covers the building.
	UPROPERTY()
	TObjectPtr<UW_PlacementPanel> M_PlacementPanel;

	// Why the last tick refused the spot; None when a click places the preview.
	EConstructionPlacementIssue M_PlacementIssue = EConstructionPlacementIssue::None;

	// The keys bound to rotating a preview as key cap texts; read from the input mappings when a preview starts.
	TArray<FText> M_RotateKeyTexts;

	void RefreshRotateKeyTexts();

	bool EnsureIsValidPreviewMesh() const;
	bool EnsureIsValidPreviewStaticMesh() const;
	bool GetIsValidPlacementPanel() const;
	bool GetIsValidPlayerController() const;

	void CreatePlacementPanel();

	/** @brief Shows the placement panel with this tick's verdict, numbers and keys, docked beside the preview. */
	void UpdatePlacementPanel(const float DeltaTime) const;

	FPlacementPanelContent MakePlacementPanelContent() const;
	FText GetPlacementPanelTitle() const;
	FText GetPlacementIssueText() const;
	void AddPlacementPanelStats(TArray<FPlacementPanelStatRow>& OutStats) const;
	bool GetDoesActivePreviewCheckIncline() const;

	/**
	 * @return The issue that refuses the spot, by what the player should fix first: radius, obstacles, then incline.
	 * None when all checks pass.
	 */
	EConstructionPlacementIssue GetPlacementIssue(const bool bIsWithinBuildRadii, const bool bIsOverlapping,
	                                              const bool bHasValidIncline) const;

	/** @brief Hides the socket marker the preview is snapped to; the expansion preview stands on that spot. */
	void UpdateSocketMarkerVisibility() const;

	// Flat arrow on the ground just past the preview's front (+X) edge, made of a shaft and a head under this root. It
	// is attached to the preview mesh so it turns with the rotate keys and shows which way the expansion will face.
	UPROPERTY()
	TObjectPtr<USceneComponent> M_FrontArrowRoot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_FrontArrowShaft;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_FrontArrowHead;

	/** @brief Constructor only: builds the arrow from engine basic shapes, hidden and without collision. */
	void CreateFrontArrowComponents();

	bool GetIsValidFrontArrow() const;

	/** @return Whether the active preview is an expansion the player turns, so its facing is theirs to choose. */
	bool GetDoesActivePreviewShowFrontArrow() const;

	/** @brief Puts the front arrow past the front edge of the new preview mesh, in the preview's hologram material. */
	void ShowFrontArrowForActivePreview() const;

	/** @brief Lays the shaft and the head flat along the arrow root's +X, the head's base on the shaft's tip. */
	void LayOutFrontArrowShapes() const;

	void HideFrontArrow() const;

	// Flat arrow from above the building origin to the cursor while a locked preview waits for its confirming click, so
	// the player sees the building follows the mouse. Floats over the roof and is world placed each tick (absolute
	// transform), unlike the front arrow.
	UPROPERTY()
	TObjectPtr<USceneComponent> M_AimArrowRoot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_AimArrowShaft;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_AimArrowHead;

	/** @brief Constructor only: builds the aim arrow from engine basic shapes, hidden and without collision. */
	void CreateAimArrowComponents();

	/** @brief Constructor only: hands the drop-off and training exit markers their materials and shapes. */
	void CreateNomadicBuildingMarkerAssets();

	bool GetIsValidAimArrow() const;

	/**
	 * @brief Stretches the aim arrow from the building origin to the cursor; hidden inside the rotate dead zone.
	 * @param LiveCursorLocation The ground under the cursor this tick.
	 */
	void UpdateAimArrowTowardsCursor(const FVector& LiveCursorLocation);

	/** @return World height just above the preview's top; the hologram is opaque, so lower parts would be hidden. */
	float GetAimArrowWorldHeight() const;

	/**
	 * @brief The arrow floats above the roof, so its tip goes where the camera's view ray to the cursor crosses that
	 * height: on screen the tip then sits under the mouse.
	 * @param LiveCursorLocation The ground under the cursor this tick.
	 * @param Height World height of the arrow.
	 * @return The tip location; straight above the cursor when the camera cannot be used.
	 */
	FVector GetCursorPointAtHeight(const FVector& LiveCursorLocation, const float Height) const;

	/** @brief Shows or hides the aim arrow; the front arrow takes the opposite state while its mode shows it. */
	void SetAimArrowVisible(const bool bVisible) const;

	/** @return The preview mesh bounds grown to hold the front arrow, so the placement panel docks clear of both. */
	FBox GetPreviewBoundsWithFrontArrow() const;

	/** @return Whether the location is within the build radius of the host location. */
	bool IsWithinBuildRadius(const FVector& Location) const;

	/**
	 * @brief Checks if the slope at a given location is within the allowed angle for building placement.
	 *
	 * This function performs a line trace at the specified location to determine the surface normal.
	 * It then calculates the angle between this normal and the world's up vector. If the angle is less than
	 * or equal to m_DegreesAllowedOnHill, the function returns true, indicating the slope is valid for building.
	 *
	 * @param Location The world location where the slope's validity is to be checked.
	 * @return bool True if the slope angle at the location is within the allowed limit, false otherwise.
	 *
	 * @note Attemps to trace from the preview mesh at the predetermined socket points ["FL", "FR", "RL", "RR"].
	 * If these are not found we revert back to the box extend of the preview mesh.
	 */
	bool IsSlopeValid(const FVector& Location);

	/**
	 * @brief Adds the box extent to the provided trace points.
	 * @param OutTracePoints The collection of trace points to add the box extent to.
	 * @param Location The pivot location.
	 * @param BoxExtent The box extend of the preview mesh.
	 */
	void AddBoxExtentToTracePoints(
		TArray<FVector>& OutTracePoints,
		const FVector& Location,
		const FVector& BoxExtent) const;

	// Pool to store dynamic material instances for each material slot.
	UPROPERTY()
	TArray<UMaterialInstanceDynamic*> M_DynamicMaterialPool;

	/**
	 * @brief Initializes the dynamic material pool with the provided base material.
	 * @param BaseMaterial The base material to use for the dynamic material instances.
	 */
	void InitializeDynamicMaterialPool(UMaterialInstance* BaseMaterial);

	/**
	 * @brief Updates the material of the preview mesh to the valid or invalid material.
	 * @param bIsValidLocation Whether the location is valid.
	 */
	void UpdatePreviewMaterial(const bool bIsValidLocation);

	/**
	 * @brief Sets the Cursor location.
	 * @param CursorLocation The to landscape snapped position of the cursor.
	 */
	void SetCursorPosition(const FVector& CursorLocation);

	/**
	 * @brief A placement is inside a build radius when any of its grid squares is, so the centre may stick out.
	 * @param PreviewLocation Used when there are no footprint squares (no grid overlay).
	 * @return Whether any footprint square (or the location) lies in a build radius; also updates the panel distance.
	 */
	bool GetisWithinBuildRadii(const FVector& PreviewLocation);

	/**
	 * @brief The distance the radius check uses: from the host to the nearest footprint square centre.
	 * @param PreviewLocation Fallback when there are no footprint squares.
	 * @param HostLocation The owner of the build radius.
	 * @return Ground (XY) distance in cm.
	 */
	float GetClosestFootprintDistanceToHost(const FVector& PreviewLocation, const FVector& HostLocation) const;

	/**
	 * @brief Setup the preview mesh for tick-move-preview-with-mouse and set up the preview stats widget.
	 * @param NewPreviewMesh The mesh to use for previewing.
	 * @param PreviewMode What type of building mode we are in.
	 * @param bPreviewUseCollision Whether the preview mesh will have collision enabled.
	 */
	void InitPreviewAndStatWidgetForConstruction(
		UStaticMesh* NewPreviewMesh,
		const EConstructionPreviewMode PreviewMode,
		const bool bPreviewUseCollision);

	void InitExpansionRadiusHelperForPlacement(const FVector& HostLocation, const float BxpBuildRadius) const;

	UPROPERTY()
	TArray<URadiusComp*> M_BuildRadii;

	UPROPERTY()
	float M_DistanceToClosestRadius;

	UPROPERTY()
	float M_MaXDistanceToClosestRadius;

	// Whether the building needs to be placed within a building radius, it is possible for this to be true but not radii
	// to be available in which case we need to prevent the building from being placed at all.
	UPROPERTY()
	bool bM_NeedWithinBuildRadius;

	// Contains all info for the construction of the current building expansion.
	UPROPERTY()
	FBxpConstructionData BxpConstructionData;

	UPROPERTY()
	FFieldConstructionData FieldConstructionData;

	// Ability of the unit that places the field construction; may refuse a spot for reasons of its own.
	UPROPERTY()
	TWeakObjectPtr<UFieldConstructionAbilityComponent> M_FieldConstructionBuilder;
	FText M_BuilderRefusal;
	/** @return Why the builder refuses this spot; before the front is aimed any direction that fits will do. */
	FText FindBuilderRefusal(const UFieldConstructionAbilityComponent& Builder) const;

	// The socket the bxp that uses socket snapping is currently snapped to.
	UPROPERTY()
	UStaticMeshSocket* M_SocketToSnapTo;

	UPROPERTY(Transient)
	FConstructionPreviewSounds M_PreviewSounds;

	// How far the longest weapon of the expansion being placed will reach.
	FPlacementRangeRing M_WeaponRangeRing;

	// Set by the first click on a rotatable preview; the tick then keeps the spot and lets the mouse aim the front.
	FConstructionPreviewRotateClickState M_RotateClickState;

	/**
	 * @brief Reads the cursor for this tick: free previews follow it, a locked preview stays on its spot and only
	 * turns towards it.
	 * @return Whether there is a placement location to check this tick.
	 */
	bool UpdateCursorPositionForTick();

	/**
	 * @brief Points the locked preview's front at the cursor in steps of the rotate keys; inside a small dead zone
	 * around the spot the facing is kept, so a click right after the first confirms the key rotation.
	 * @param LiveCursorLocation The ground under the cursor this tick.
	 */
	void TurnLockedPreviewTowardsCursor(const FVector& LiveCursorLocation);

	/** Widget class to use for socket indicators */
	UPROPERTY()
	TSubclassOf<UWSocketConstructionWidget> SocketWidgetClass;

	/** Height offset above each socket */
	float M_SocketWidgetHeight;

	/** Spawned widget‐components for each socket */
	UPROPERTY()
	TArray<UWidgetComponent*> SocketWidgetComponents;

	void CreateSocketWidgets();
	void DestroySocketWidgets();

	void CreateGridOverlay();

	UPROPERTY()
	TSubclassOf<ABuildingGridOverlay> M_GridOverlayClass;

	UPROPERTY()
	TObjectPtr<ABuildingGridOverlay> M_GridOverlay;

	void SetGridOverlayEnabled(const bool bEnabled) const;

	bool EnsureIsValidGridOverlay() const;
	void UpdateOverlayGridOverlaps();
	void UpdateFootprintSquareCenters(const TArray<int32>& FootprintIndices);

	// World XY centres of the grid squares under the preview, refreshed with the overlay each tick; the build radius
	// check passes when any of them is inside a radius.
	TArray<FVector2D> M_FootprintSquareCenters;

	float GetRotationDegrees() const;
};
