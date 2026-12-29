// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPaths.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "ShieldRailPlacementComponent.generated.h"

class ACPPController;
class AShieldRailGhost;
class AShieldRailMarkers;
class AShieldRailOutline;
class AShieldRailWheelReachDecal;
class UTrainerComponent;
class UW_PlacementPanel;
struct FShieldRailPlacementInfo;
struct FShieldRailSite;

UENUM()
enum class EShieldRailPlacementMode : uint8
{
	Idle,
	// A plate, with or without a building, follows the mouse.
	Plate,
	// Track runs through the points that were clicked, to the mouse.
	Track,
	// A passing bay or a siding beside the track that the mouse is near.
	Passing
};

/**
 * @brief Lets the player place what the Depot menu of a Shield rail base sells: a building with its plate, an empty plate, or
 * track. What is shown, with the track that comes with it, is what the click builds, and it is paid on that click.
 * Near a plate of the base it snaps to the place that fits; anywhere else it becomes an island with a link of its own.
 * Lives on the player controller, which routes the clicks and keys of its preview mode here.
 */
UCLASS(ClassGroup = (Custom))
class UShieldRailPlacementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailPlacementComponent();

	/**
	 * @brief Starts to place a menu entry.
	 * @param Trainer The HQ it was picked from; placing stops when it can no longer train.
	 * @param Type A building of the base, the empty plate or track.
	 * @param Costs Its price without track.
	 * @return False when the player has no rail base yet, or the entry is nothing to place.
	 */
	bool StartPlacement(
		UTrainerComponent* Trainer, EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs);
	/** @return True when something was bought and placing is over. */
	bool OnPrimaryClick(const FVector& ClickedLocation);
	/** @return Whether a click took back a point of the track; without one it ends the placement. */
	bool TryTakeBackPoint();
	void Rotate(bool bIsClockwise);
	void ShowNextRoute();
	void CancelPlacement();

	/** @brief Stops a bay of the HQ that is still going up and gives back all that was paid. @return Whether there was one. */
	bool CancelBay(EBuildingExpansionType Type) const;

	bool GetIsPlacing() const { return M_Mode != EShieldRailPlacementMode::Idle; }

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

#if RTS_WITH_MAP_TESTS
	/** @brief Places at this point instead of the mouse; unset to follow the mouse again. */
	void MapTest_SetCursorOverride(const TOptional<FVector>& Cursor) { M_MapTestCursor = Cursor; }
	const FShieldRailBuildingPlan& MapTest_GetPlatePlan() const { return M_PlatePlan; }
	const FShieldRailTrackPlan& MapTest_GetTrackPlan() const { return M_TrackPlan; }
	/** @return Whether a plate or track at this point would be allowed; the preview stays there. */
	bool MapTest_GetFitsAt(const FVector& Cursor);
	bool MapTest_GetIsIsland() const { return bM_IsIsland; }
	const AShieldRailMarkers* MapTest_GetMarkers() const { return M_Markers; }
	const AShieldRailWheelReachDecal* MapTest_GetReach() const { return M_Reach; }
#endif

protected:
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<AShieldRailBase> M_Base;

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailGhost> M_Ghost;

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailMarkers> M_Markers;

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailOutline> M_Outline;

	// Only while track is laid by hand.
	UPROPERTY(Transient)
	TObjectPtr<AShieldRailWheelReachDecal> M_Reach;

	// The preview of a building that can come here: the material of the rail preview in green.
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> M_AllowedMaterial;

	TWeakObjectPtr<UTrainerComponent> M_Trainer;
	EShieldRailPlacementMode M_Mode = EShieldRailPlacementMode::Idle;
	EBuildingExpansionType M_Type = static_cast<EBuildingExpansionType>(0);
	TMap<ERTSResourceType, int32> M_ItemCosts;

	FVector M_Mouse = FVector::ZeroVector;
	bool bM_HasMouse = false;
	double M_YawDegrees = 0.0;
	bool bM_IsFlipped = false;
	int32 M_RouteIndex = 0;
	// Other routes are only looked for once the player asks; that is slow.
	bool bM_WantsRoutes = false;
	TArray<FVector2D> M_Points;

	FShieldRailBuildingPlan M_PlatePlan;
	// Where the plate would come, also when it cannot.
	FShieldRailRegion M_PlateRegion;
	FTransform M_PlateSite;
	FShieldRailTrackPlan M_TrackPlan;
	int32 M_TrackRevision = INDEX_NONE;
	bool bM_HasPlan = false;
	bool bM_IsPlanOld = true;
	bool bM_IsIsland = false;
	FVector M_PlannedMouse = FVector::ZeroVector;
	// The track of the base at the last plan: laid, cut and repaired track asks for a new one.
	int32 M_PlannedTravelRevision = INDEX_NONE;
	double M_NextPlanSeconds = 0.0;

#if RTS_WITH_MAP_TESTS
	TOptional<FVector> M_MapTestCursor;
#endif

	ACPPController* GetPlayerController() const;
	bool GetIsValidBase() const;
	UW_PlacementPanel* GetPlacementPanel() const;

	void UpdateMouse();
	void UpdatePlan();
	void MakePlan();
	void MakePlatePlan();
	void MakeTrackPlan();
	void MakePassingPlan();
	/** @return Whether track is placed, by hand or as a passing track, and not a plate. */
	bool GetIsPlacingTrack() const;
	const FShieldRailBuilding* GetDesign() const;
	/** @return The place beside a plate that the mouse is near; the turn of the building the player wants goes first. */
	TOptional<FShieldRailSite> FindSnappedSite(const FShieldRailBuilding& Design) const;
	/** @return The points of the track, the mouse last; the mouse lands on the open end it is near. */
	TArray<FVector2D> GetTrackPoints() const;

	/** @brief A gun car has no place to pick: it comes out of the hall at once. */
	void BuyGunCar(
		const AShieldRailBase& Base, EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs) const;

	/** @brief Neither has a drop-off cart: it finds its own first stop. */
	/** A bay of the HQ has one place, and goes there. */
	void BuyBay(AShieldRailBase& Base, EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs) const;
	/** Starts a wagon in the roundhouse of a trainer, or gives its train an order. */
	void OrderInRoundhouse(const UTrainerComponent* Trainer, EBuildingExpansionType Type) const;
	void BuyCart(const AShieldRailBase& Base, const TMap<ERTSResourceType, int32>& Costs) const;
	void BuyWheelCart(const AShieldRailBase& Base, const TMap<ERTSResourceType, int32>& Costs) const;
	void BuyShellCart(AShieldRailBase& Base, const TMap<ERTSResourceType, int32>& Costs) const;

	void SpawnHelpers();
	void DestroyHelpers();
	void UpdateGhost() const;
	/** @brief Draws the plate or track in red while it cannot come there. */
	void UpdateOutline() const;
	/** @brief Marks where a bucket wheel cart can dig from the track as it will be, and from the track there is without a plan. */
	void UpdateReach() const;
	void UpdatePanel(float DeltaTime) const;
	FShieldRailPlacementInfo MakeInfo() const;
	TMap<ERTSResourceType, int32> GetTotalCosts() const;
	bool GetCanPay() const;

	bool BuyPlate();
	bool ClickTrack();
	bool BuyPassing();
	bool BuyTrack();
	/** @return Whether neither end of the track is joined to the base; nothing could drive on it. */
	bool GetIsTrackLoose() const;
	/** @return What the panel stays clear of: the plate, or the last piece of the track that is drawn. */
	FBox GetPreviewBounds() const;
	UMaterialInterface* GetRefusedMaterial() const;
	/** @brief Takes the money, or tells the player what is missing. */
	bool TryPay(const TMap<ERTSResourceType, int32>& Costs) const;
	void Refund(const TMap<ERTSResourceType, int32>& Costs) const;
	void ShowRefusal(EShieldRailRefusal Refusal) const;
};
