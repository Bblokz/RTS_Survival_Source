// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/SideJoin/FieldTrenchSideJoin.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "FieldTrenchPlacementComponent.generated.h"

class ACPPController;
class ARTSFieldTrench;
class URadiusComp;
class UTrainerComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UW_PlacementPanel;
struct FFieldTrenchPathCrossing;
struct FFieldTrenchPieceRuntime;
struct FPlacementPanelContent;
struct FRTSOrderIntent;
struct FRTSOrderReceipt;
struct FRTSPlayerCommandResult;

/** @brief A sphere over a trench anchor the trench can join, shown while the player lays a trench out. */
struct FFieldTrenchAnchorMarker
{
	// Where the sphere floats: above the anchor's port.
	FVector Location = FVector::ZeroVector;
	// The trench shown is joined to this anchor; its sphere is larger.
	bool bIsJoined = false;

	bool operator==(const FFieldTrenchAnchorMarker& Other) const
	{
		return Location.Equals(Other.Location) && bIsJoined == Other.bIsJoined;
	}
};

/** @brief What the trench being laid out joins: a trench anchor, or the side of another trench of the player. */
struct FFieldTrenchJoinTarget
{
	// At most one of the two is set.
	FFieldTrenchAnchorHandle Anchor;
	FFieldTrenchSideJoin Side;

	bool IsSet() const { return Anchor.IsSet() || Side.IsSet(); }
	void Reset() { *this = FFieldTrenchJoinTarget(); }
	bool operator==(const FFieldTrenchJoinTarget& Other) const { return Anchor == Other.Anchor && Side == Other.Side; }

	/** @return The port the trench's first piece goes on; unset when nothing is joined. */
	TOptional<FFieldTrenchOpenPort> GetPort() const;
	/** @return Where that port is on the ground, or the fallback when nothing is joined. */
	FVector GetLocationOr(const FVector& Fallback) const;
};

/** @brief The last search for a second join, kept so that it is only made again when the mouse or a trench changed. */
struct FFieldTrenchLinkSearch
{
	TArray<FVector2D> DragPath;
	FFieldTrenchJoinTarget StartJoin;
	// What the mouse is near.
	FFieldTrenchJoinTarget NearJoin;
	// What the trench reaches there: the same, or a junction a little further along that trench; unset for neither.
	FFieldTrenchJoinTarget ReachedJoin;
};

/**
 * @brief The part of a drag up to a trench of the player that it went straight through. It is a trench of its own that
 * ends at the near side of the crossed trench; the drag goes on as the next trench, from the far side. Both are
 * confirmed by the same click.
 */
struct FFieldTrenchCrossingLeg
{
	TWeakObjectPtr<ARTSFieldTrench> Preview;
	// The junction where this part starts, when that is at the side of a trench.
	TWeakObjectPtr<ARTSFieldTrench> JunctionPreview;

	// What a click builds.
	TArray<FVector2D> PlanPath;
	TArray<FFieldTrenchPiecePlacement> Pieces;
	// In the order they are opened. One of them is the near side of the crossing.
	FFieldTrenchJoinTarget PlanJoin;
	FFieldTrenchJoinTarget EndJoin;
	// Where the branch of the crossing meets the crossed trench, and which way this part lies from there.
	FVector2D CrossingCentre = FVector2D::ZeroVector;
	FVector2D OutOfTrench = FVector2D::ZeroVector;
	TWeakObjectPtr<ARTSFieldTrench> CrossedTrench;

	// To go on drawing this part when the mouse comes back over the crossed trench.
	TArray<FVector2D> DragPath;
	FFieldTrenchJoinTarget StartJoin;
	FVector2D ClickedJunctionCentre = FVector2D::ZeroVector;
	float StartHeight = 0.0f;
	bool bStartsOnAnchor = false;
};

UENUM()
enum class EFieldTrenchPlacementPhase : uint8
{
	// No trench is being laid out.
	Idle,
	// A short trench follows the mouse and shows where a first click would start it.
	Hovering,
	// The start is set; the trench runs from it to the mouse.
	Drawing
};

/**
 * @brief Lets the player lay out a field trench picked in the HQ's training menu: before the first click a short
 * trench follows the mouse, the first click sets where the trench starts, the trench then follows the mouse, and
 * the second click ends it with an end cap and hands it over to be dug. The trench shown is never shorter than
 * MinimumShownLength, and what is shown is what the confirming click builds. The trench is drawn as ghosts while it follows the mouse and is only laid where the player
 * may build. Nothing is paid here: the trench pays for each piece when its digging starts.
 * A trench joins the player's trench anchors (UFieldTrenchAnchorComponent), such as the sockets at the back of
 * a pit or the capped ends of the player's other trenches: a first click near a free anchor starts the trench on it, and moving the
 * mouse near one ends the trench there. Joined at one end, it is planned from the anchor out, so the pieces fit the
 * anchor exactly and its free end gets the cap; joined at both ends, it links the two (FieldTrenchClosing). Where the
 * pieces cannot reach the second one the trench ends in a cap as before. A light blue sphere floats over every anchor
 * the trench can join, from before the first click on, and a larger one over the anchor it is joined to.
 * It also joins the side of the player's other trenches: near one, a Tee is shown in that trench (or a Cross where it has
 * a Tee already) and the trench is planned from its branch; confirming puts the junction in. Whichever is nearer, an
 * anchor or a side, is joined.
 * A drag straight through a trench of the player crosses it (FieldTrenchPlacementCrossing.cpp): what was drawn up to it
 * stays as a trench of its own, a Cross is shown in the crossed trench and the drag goes on from its other side.
 * Lives on the player controller, which routes the clicks of its field trench preview mode here.
 */
UCLASS(ClassGroup = (Custom))
class UFieldTrenchPlacementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFieldTrenchPlacementComponent();

	/**
	 * @brief Starts laying out a trench; the next primary click sets its start.
	 * @param Trainer The HQ the trench was picked from; placing stops when it can no longer train.
	 * @param CostPerPiece What the player pays per piece of trench while it is dug.
	 * @param BuildRadii The trench is only laid inside these; none allows it anywhere.
	 */
	void StartPlacement(
		UTrainerComponent* Trainer,
		const TMap<ERTSResourceType, int32>& CostPerPiece,
		const TArray<URadiusComp*>& BuildRadii);

	/**
	 * @brief Sets the start of the trench, or confirms where it ends.
	 * @param ClickedLocation The ground under the cursor.
	 * @return True when the trench was confirmed and placing is over.
	 */
	bool OnPrimaryClick(const FVector& ClickedLocation);

	/** @brief Stops placing; a trench that was not confirmed yet is removed. A confirmed trench is kept. */
	void CancelPlacement();

	bool GetIsPlacing() const { return M_Phase != EFieldTrenchPlacementPhase::Idle; }
	// The start of the trench is set and the trench follows the mouse.
	bool GetIsDrawing() const;
	const UTrainerComponent* GetTrainer() const { return M_Trainer.Get(); }

#if RTS_WITH_MAP_TESTS
	/** @brief Makes the trench follow this point instead of the mouse; unset to follow the mouse again. */
	void MapTest_SetCursorOverride(const TOptional<FVector>& CursorLocation) { M_MapTestCursorOverride = CursorLocation; }
	const TArray<FFieldTrenchPiecePlacement>& MapTest_GetPlannedPieces() const { return M_PlannedPieces; }
	ARTSFieldTrench* MapTest_GetLastConfirmedTrench() const { return M_LastConfirmedTrench.Get(); }
	// The parts before each trench the drag crosses, and those of the last confirmed drag.
	const TArray<FFieldTrenchCrossingLeg>& MapTest_GetCrossingLegs() const { return M_CrossingLegs; }
	const TArray<TWeakObjectPtr<ARTSFieldTrench>>& MapTest_GetLastConfirmedLegs() const { return M_LastConfirmedLegs; }
	ARTSFieldTrench* MapTest_GetPreviewTrench() const { return M_PreviewTrench.Get(); }
	const FFieldTrenchAnchorHandle& MapTest_GetPlanAnchor() const { return M_LastPlanJoin.Anchor; }
	const FFieldTrenchSideJoin& MapTest_GetPlanSideJoin() const { return M_LastPlanJoin.Side; }
	// What the shown plan ends at as well, when it links two joins.
	const FFieldTrenchJoinTarget& MapTest_GetPlanEndJoin() const { return M_LastPlanEndJoin; }
	double MapTest_GetSlowestLinkSearchSeconds() const { return M_SlowestLinkSearchSeconds; }
	double MapTest_GetSlowestCrossingSeconds() const { return M_SlowestCrossingSeconds; }
	// For the part being drawn; the parts before the crossings are taken off.
	float MapTest_GetLengthLeftCm() const { return GetLengthLeftCm(); }
	ARTSFieldTrench* MapTest_GetEndJunctionPreview() const { return M_EndJunctionPreview.Get(); }
	const TArray<FVector2D>& MapTest_GetLastPlanPath() const { return M_LastPlanPath; }
	ARTSFieldTrench* MapTest_GetJunctionPreview() const { return M_JunctionPreview.Get(); }
	const TArray<FFieldTrenchAnchorMarker>& MapTest_GetAnchorMarkers() const { return M_ShownAnchorMarkers; }
	int32 MapTest_GetVisibleAnchorMarkerCount() const;
#endif

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// The trench actor; a Blueprint child may change the ghost material, dig speed or collision of the pieces.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench")
	TSoftClassPtr<ARTSFieldTrench> TrenchClass;

	// The longest trench one drag lays out.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "500.0", Units = "cm"))
	float MaximumTrenchLength = 6000.0f;

	// The mouse path is recorded in steps of this length; the trench follows the recorded path.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "10.0", Units = "cm"))
	float PathPointSpacing = 50.0f;

	// A click or the mouse this close to a free trench anchor joins the trench to it.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "0.0", Units = "cm"))
	float AnchorSnapRadius = 350.0f;

	// A trench joined to an anchor at its end lets go of it once the mouse is this far from it; more than the
	// snap radius, so the plan does not flip back and forth at its edge. The drag this near the anchor is also
	// replaced by a curve out of it.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "0.0", Units = "cm"))
	float AnchorReleaseRadius = 500.0f;

	// A click or the mouse this close to the middle of a trench of the player joins its side; little more than half the
	// trench is wide, so a trench can still be laid beside another.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "0.0", Units = "cm"))
	float SideJoinSnapRadius = 300.0f;

	// A trench joined to a side at its end lets go of it once the mouse is this far from the trench.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "0.0", Units = "cm"))
	float SideJoinReleaseRadius = 400.0f;

	// The trench shown before the first click, and while the mouse is still close to the start, is this long, so
	// the player always sees what a click builds. More than the shortest straight (125 cm), or nothing is planned.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "130.0", Units = "cm"))
	float MinimumShownLength = 150.0f;

	// The trench stops where a piece would have to lean further than this to lie on the ground.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "0.0", ClampMax = "45.0", Units = "deg"))
	float MaximumSlope = 15.0f;

	// The sphere over an anchor; the engine's sphere is 100 cm across.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench|Anchor Markers")
	TObjectPtr<UStaticMesh> AnchorMarkerMesh;

	// Unlit material of the sphere; gets AnchorMarkerColor as its Color parameter.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench|Anchor Markers")
	TSoftObjectPtr<UMaterialInterface> AnchorMarkerMaterial;

	// Light blue, so the sphere stands out from the green trench ghosts and health bars.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench|Anchor Markers")
	FLinearColor AnchorMarkerColor = FLinearColor(0.12f, 0.6f, 1.0f, 1.0f);

	// How wide the sphere over an anchor the trench can join is.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench|Anchor Markers", meta = (ClampMin = "1.0", Units = "cm"))
	float AnchorMarkerDiameter = 100.0f;

	// How wide the sphere over the anchor the trench is joined to is.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench|Anchor Markers", meta = (ClampMin = "1.0", Units = "cm"))
	float JoinedAnchorMarkerDiameter = 150.0f;

	// How high over the anchor's port the sphere floats, so trench walls and the pit's sandbags do not hide it.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench|Anchor Markers", meta = (Units = "cm"))
	float AnchorMarkerHeight = 170.0f;

private:
	friend struct FRTSPlacementValidator;
	TWeakObjectPtr<UTrainerComponent> M_Trainer;
	TArray<TWeakObjectPtr<URadiusComp>> M_BuildRadii;

	UPROPERTY()
	TMap<ERTSResourceType, int32> M_CostPerPiece;

	// Shows the trench while it follows the mouse; becomes the real trench on the confirming click.
	UPROPERTY()
	TObjectPtr<ARTSFieldTrench> M_PreviewTrench;

	TWeakObjectPtr<ARTSFieldTrench> M_LastConfirmedTrench;

	// Ground points the mouse passed since the trench was started.
	TArray<FVector2D> M_DragPath;
	// The path the shown plan was made for; the plan is only made again when the path changed.
	TArray<FVector2D> M_LastPlanPath;
	TArray<FFieldTrenchPiecePlacement> M_PlannedPieces;
	// What the first click was on.
	FFieldTrenchJoinTarget M_StartJoin;
	// The middle of the junction the first click was on; the junction shown may lie a little further along.
	FVector2D M_ClickedJunctionCentre = FVector2D::ZeroVector;
	// What the trench joins at the mouse. With a free start the trench is planned from it.
	FFieldTrenchJoinTarget M_EndJoin;
	// What the shown plan starts at.
	FFieldTrenchJoinTarget M_LastPlanJoin;
	// What the shown plan ends at as well; unset when it is joined at one end or none.
	FFieldTrenchJoinTarget M_LastPlanEndJoin;
	FFieldTrenchLinkSearch M_LinkSearch;

	// The parts of the drag before each trench it crossed; everything else here is about the part after the last one.
	TArray<FFieldTrenchCrossingLeg> M_CrossingLegs;
	// Where this part of the drag goes through a trench that has no room for a Cross; not tried on every move.
	TArray<FVector2D> M_BlockedCrossings;
	// In a match: the paths behind the first crossing, sent once the host has laid the part before it.
	TArray<TArray<FVector>> M_WaitingPaths;
	TWeakObjectPtr<UTrainerComponent> M_WaitingTrainer;
	uint32 M_WaitingOrderId = 0;
	FDelegateHandle M_OrderReceiptHandle;
#if RTS_WITH_MAP_TESTS
	TArray<TWeakObjectPtr<ARTSFieldTrench>> M_LastConfirmedLegs;
	double M_SlowestCrossingSeconds = 0.0;
#endif
#if RTS_WITH_MAP_TESTS
	double M_SlowestLinkSearchSeconds = 0.0;
#endif

	// Shows the junction the joined trench would get; spawned with the first side join and gone when placing ends.
	UPROPERTY()
	TObjectPtr<ARTSFieldTrench> M_JunctionPreview;

	// The same for the trench that is joined at the other end of a link.
	UPROPERTY()
	TObjectPtr<ARTSFieldTrench> M_EndJunctionPreview;

	float M_StartHeight = 0.0f;
	// Which way a trench shorter than MinimumShownLength is laid: screen right before the first click, then the
	// last way the mouse went from the start, so the short trench does not flip when the mouse returns to it.
	FVector2D M_ShortTrenchDirection = FVector2D(1.0f, 0.0f);
	EFieldTrenchPlacementPhase M_Phase = EFieldTrenchPlacementPhase::Idle;

	// Holds the anchor spheres; spawned with the first sphere and kept until the component ends.
	UPROPERTY()
	TObjectPtr<AActor> M_AnchorMarkerHost;

	// One per sphere shown at once; spheres not needed are hidden, not removed.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_AnchorMarkerComponents;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_AnchorMarkerMaterial;

	// The spheres shown now; the components are only touched when these change.
	TArray<FFieldTrenchAnchorMarker> M_ShownAnchorMarkers;

#if RTS_WITH_MAP_TESTS
	TOptional<FVector> M_MapTestCursorOverride;
#endif

	ACPPController* GetPlayerController() const;
	bool TryGetCursorGround(FVector& OutGround) const;
	bool GetIsWithinBuildRadii(const FVector& Location) const;
	bool GetHasRadiiConstraint() const { return not M_BuildRadii.IsEmpty(); }

	/**
	 * @brief Spawns the trench that shows the plan, if there is none yet.
	 * @return Whether there is one.
	 */
	bool EnsurePreviewTrench(const FVector& SpawnLocation);
	/** @return A trench of the player's kit that shows ghosts; null when it cannot be spawned. */
	ARTSFieldTrench* SpawnGhostTrench(const FVector& SpawnLocation) const;

	/**
	 * @brief The first click: the trench starts at the anchor it snaps to, or where the player clicked.
	 * @return What OnPrimaryClick returns.
	 */
	bool BeginDrawing(const FVector& ClickedLocation, ACPPController& PlayerController);

	/** @brief Shows the short trench a click at the mouse would start: on the anchor it snaps to, or at the mouse. */
	void UpdateHover();

	/** @brief Records the mouse and plans the trench along the recorded path up to where the mouse is now. */
	void UpdateDrawing();

	/**
	 * @brief Plans the trench along the path and shows it; red when nothing of it can be built.
	 * @param PlanPath Ground points from the start of the trench to the mouse.
	 * @param PlanJoin What the trench is planned from; unset starts it with a cap.
	 * @param EndJoin What the trench ends at as well; only for a plan join at the start of the path.
	 * @param bIsJoinedAtEnd The plan join is at the end of the path: the trench is planned from there back to the start.
	 */
	void ShowPlan(TArray<FVector2D> PlanPath, const FFieldTrenchJoinTarget& PlanJoin,
	              const FFieldTrenchJoinTarget& EndJoin, const bool bIsJoinedAtEnd);

	// ----------------------------- Joined at both ends (FieldTrenchPlacementLink.cpp) -------------------
	/**
	 * @brief Finds what the trench can end at near the mouse, for a trench that starts on a join.
	 * @param NearJoin What the mouse is near.
	 * @return NearJoin, or a junction further along the same trench when the pieces only fit there; unset when they
	 * reach neither, or the ground between is too steep or outside the build radii.
	 */
	FFieldTrenchJoinTarget FindReachableEndJoin(const TArray<FVector2D>& DragPath, const FFieldTrenchJoinTarget& NearJoin);
	/** @return What NearJoin was found to be reached as; every candidate is planned on the ground. */
	FFieldTrenchJoinTarget SearchReachableEndJoin(const TArray<FVector2D>& DragPath, const FFieldTrenchJoinTarget& NearJoin);
	bool GetCanLinkTo(const TArray<FVector2D>& DragPath, const FFieldTrenchJoinTarget& EndJoin);
	/** @return The side join itself first, then those along the same trench, the likeliest to fit first. */
	TArray<FFieldTrenchSideJoin> GetJoinsAlongSide(const FFieldTrenchSideJoin& SideJoin) const;
	/**
	 * @brief Adds the junction the trench can have at a place, unless it is among the joins already.
	 * @param Centre Where the branch should meet the middle of the trench.
	 * @param BranchHeading From there towards where the branch should go.
	 */
	void AddJoinAt(const ARTSFieldTrench& JoinedTrench, const FVector2D& Centre, const FVector2D& BranchHeading,
	               TArray<FFieldTrenchSideJoin>& InOutJoins) const;
	/** @brief Ends the path on the port of what is joined there; the drag by the port is where the player hunted for it. */
	void EndPathOnJoin(TArray<FVector2D>& InOutPlanPath, FFieldTrenchPlanOptions& InOutOptions,
	                   const FFieldTrenchJoinTarget& EndJoin) const;
	void SetPreviewJoins(const FFieldTrenchJoinTarget& PlanJoin, const FFieldTrenchJoinTarget& EndJoin) const;

	// ----------------------------- Crossing a trench in one drag (FieldTrenchPlacementCrossing.cpp) -------------------
	/**
	 * @brief Where the drag has gone through a trench of the player and well past it, the part up to it is kept as it is
	 * and the drag goes on from the far side.
	 * @param InOutPlanPath The drag up to the mouse; becomes what is left of it behind the crossing.
	 * @return Whether a trench was crossed; the rest of the drag may cross another one.
	 */
	bool TryCrossTrench(TArray<FVector2D>& InOutPlanPath);
	/** @brief Lays the part of the drag before the crossing onto a junction near it and starts the next part. */
	bool TryCrossTrenchAt(const FFieldTrenchPathCrossing& Crossing, TArray<FVector2D>& InOutPlanPath);
	/** @return Whether the part of the drag before the crossing can be laid onto this junction; it is shown then. */
	bool TryEndLegOn(const TArray<FVector2D>& LegPath, const FFieldTrenchSideJoin& NearSide);
	/** @brief Keeps the trench shown now as the part before a crossing; the next part starts on the far side. */
	void StartNextLeg(const FFieldTrenchSideJoin& NearSide, const FFieldTrenchSideJoin& FarSide, const int32 FirstPointAfter,
	                  TArray<FVector2D>& InOutPlanPath);
	/** @brief Takes back every crossing the mouse came back over. */
	void UndoCrossings(const FVector2D& Cursor);
	/** @brief Takes back the last crossing: the part before it follows the mouse again. */
	void UndoLastCrossing();
	/**
	 * @brief Makes the joins of the kept parts again: pieces of the crossed trenches may have been dug or sold since. A
	 * crossing that is no longer possible is taken back.
	 */
	void RefreshCrossings();
	static bool TryRefreshLeg(FFieldTrenchCrossingLeg& Leg, TArray<FFieldTrenchSideJoin>& InOutEarlierJoins);
	/** @brief Removes the ghosts of the parts before the crossings. */
	void DropCrossingLegs();
	TArray<FFieldTrenchPathCrossing> FindCrossings(const TArray<FVector2D>& Path) const;
	/** @return The sides of trenches the kept parts of the drag open, in that order, and then this one. */
	TArray<FFieldTrenchSideJoin> GetSideJoinsBefore(const FFieldTrenchSideJoin& OtherJoin) const;
	bool GetIsAnchorOfLeg(const FFieldTrenchAnchorHandle& Anchor) const;
	/** @return How long the part being drawn may still be: one drag lays out no more than MaximumTrenchLength. */
	float GetLengthLeftCm() const;

	// ----------------------------- Confirming (RTSOrderTrenchInput.inl) -------------------
	/** @brief Starts the digging of one laid out trench, in a standalone game. */
	void ConfirmTrench(ACPPController& PlayerController, ARTSFieldTrench& Trench) const;
	/**
	 * @brief Sends the laid out trenches to the host of a match. Those behind a crossing join what the one before it
	 * leaves, and a confirmed preview takes one order at a time, so they wait for its receipt.
	 * @return False when nothing could be sent.
	 */
	bool SendTrenchOrders(ACPPController& PlayerController);
	/** @return The order's result; its pending id is zero when it could not be sent. */
	static FRTSPlayerCommandResult SendTrenchOrder(ACPPController& PlayerController, UTrainerComponent& Producer,
	                                               const TArray<FVector>& Path);
	void OnOrderReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Receipt);

	/**
	 * @brief Starts the path on the port of what is joined and drops points behind the anchor, where the mouse over its
	 * owner would turn the trench back into it, then leads it out of the anchor in one curve the bends can follow
	 * (FieldTrenchLayout::LeadPathOutOfPort). Without a join the path is left as it is.
	 */
	void StartPathOnJoin(TArray<FVector2D>& InOutPlanPath, FFieldTrenchPlanOptions& InOutOptions,
	                     const FFieldTrenchJoinTarget& PlanJoin, const bool bIsJoinedAtEnd) const;

	/** @brief Replaces a path that stays within MinimumShownLength of its start by a straight that long. */
	void ExtendToMinimumShownLength(TArray<FVector2D>& InOutPlanPath, const FFieldTrenchPlanOptions& Options);

	/** @return Right on the screen, on the ground; the way a trench is laid before the mouse showed one. */
	FVector2D GetScreenRightDirection() const;

	/**
	 * @param Location Where the click or the mouse is.
	 * @param TowardsLocation A side join opens to the side of the other trench that this lies on.
	 * @param CurrentJoin What is joined so far; kept a little longer than it takes to join it.
	 * @param OtherJoin What the other end of the trench is joined to; not found again.
	 * @return The nearer of the free anchor and the trench side the trench joins there; unset for neither.
	 */
	FFieldTrenchJoinTarget FindJoinNear(const FVector2D& Location, const FVector2D& TowardsLocation,
	                                    const FFieldTrenchJoinTarget& CurrentJoin,
	                                    const FFieldTrenchJoinTarget& OtherJoin = FFieldTrenchJoinTarget()) const;
	FFieldTrenchSideJoin FindSideJoinNear(const FVector2D& Location, const FVector2D& TowardsLocation,
	                                      const float MaximumDistance, const FFieldTrenchSideJoin& OtherJoin) const;

	/** @return Where a drag that ends at the mouse came from, for the side of a trench it joins there. */
	FVector2D GetDragOrigin(const TArray<FVector2D>& PlanPath) const;

	/**
	 * @brief Keeps the join of the first click true while the trench is laid out: lets go of an anchor or a side that is
	 * gone, turns a side join to the other side of the trench once the mouse is there, and slants its branch for a
	 * drag that leaves slanted.
	 */
	void UpdateStartJoin(const FVector2D& Cursor);

	/** @return The point the branch at the start should turn to: where the drag left the trench it starts on. */
	FVector2D GetStartHeadingPoint(const FFieldTrenchSideJoinPlan& ShownPlan, const FVector2D& Cursor) const;

	/**
	 * @brief Shows the junction of a side join in the joined trench; an unset join shows none.
	 * @param InOutPreview The ghost that shows it: M_JunctionPreview or M_EndJunctionPreview.
	 */
	void ShowJunction(const FFieldTrenchSideJoin& SideJoin, const bool bIsPlanValid,
	                  TObjectPtr<ARTSFieldTrench>& InOutPreview) const;
	static void DestroyJunctionPreview(TObjectPtr<ARTSFieldTrench>& InOutPreview);

	/**
	 * @param Location Where the click or the mouse is.
	 * @param CurrentAnchor The anchor joined so far; kept while the location is within the release radius.
	 * @param OtherAnchor The anchor the other end of the trench is on; not found again.
	 * @return The free anchor of the player the trench joins there; unset for none.
	 */
	FFieldTrenchAnchorHandle FindAnchorNear(const FVector2D& Location,
	                                        const FFieldTrenchAnchorHandle& CurrentAnchor,
	                                        const FFieldTrenchAnchorHandle& OtherAnchor) const;
	static bool GetIsAnchorFree(const FFieldTrenchAnchorHandle& Anchor);

	/**
	 * @brief Shows a sphere over the anchors the trench is joined to and over every free anchor, inside the build
	 * radii, the trench could still join.
	 */
	void UpdateAnchorMarkers();
	void AddJoinedMarker(const FFieldTrenchJoinTarget& Join, TArray<FFieldTrenchAnchorMarker>& OutMarkers) const;
	FFieldTrenchAnchorMarker MakeAnchorMarker(const FVector& GroundLocation, const bool bIsJoined) const;
	void ShowAnchorMarkers(const TArray<FFieldTrenchAnchorMarker>& Markers);
	void HideAnchorMarkers();

	/** @return The sphere component at this index, made when there is none yet; null when it cannot be made. */
	UStaticMeshComponent* GetOrCreateAnchorMarkerComponent(const int32 MarkerIndex);
	bool EnsureAnchorMarkerHost();
	UMaterialInterface* GetAnchorMarkerMaterial();

	/**
	 * @brief Plans the trench along the path and shortens it until every piece lies where the player may build.
	 * @return The pieces that fit.
	 */
	TArray<FFieldTrenchPiecePlacement> PlanBuildableTrench(const TArray<FVector2D>& DragPath,
	                                                       const FFieldTrenchPlanOptions& Options);
	bool GetArePiecesBuildable(const TArray<FFieldTrenchPiecePlacement>& Pieces);
	bool GetIsPieceBuildable(const FFieldTrenchPieceRuntime& Piece) const;
	void ResetPlacement();

	/** @return The construction preview's screen-space placement panel, which the trench borrows while laid out. */
	UW_PlacementPanel* GetPlacementPanel() const;

	/** @brief Shows what a click does now, the trench's length and cost and the keys, docked beside the trench. */
	void UpdatePlacementPanel(const float DeltaTime) const;
	FPlacementPanelContent MakePlacementPanelContent() const;
	FText MakeStatusText() const;
	FText MakeJoinText() const;
	static FText MakeJunctionText(EFieldTrenchPiece Junction);
	float GetPlannedLengthCm() const;
	FText MakeCostText() const;
	void HidePlacementPanel() const;
};
