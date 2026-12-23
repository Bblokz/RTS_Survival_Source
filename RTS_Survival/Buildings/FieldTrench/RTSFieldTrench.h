// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/TrenchModificationTypes.h"
#include "RTS_Survival/Buildings/FieldTrench/SideJoin/FieldTrenchSideJoin.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverSocketSource.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/InsufficientResourceText/InsufficientResourceText.h"

#include "RTSFieldTrench.generated.h"

class ARTSTrenchModification;
class UFieldTrenchAnchorComponent;
class UPrimitiveComponent;
struct FTrenchModificationSlot;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;
struct FRTSNetLinePiece;

UENUM()
enum class EFieldTrenchPieceState : uint8
{
	// Laid out by the player; shown as a ghost until its turn to be dug comes and it is paid for.
	Planned,
	// Paid for; rises out of the ground while it is dug.
	Digging,
	// Finished; its cargo sockets are trench cover.
	Built
};

USTRUCT()
struct FFieldTrenchPieceRuntime
{
	GENERATED_BODY()

	UPROPERTY()
	FFieldTrenchPiecePlacement Placement;

	// The placement laid onto the ground: on the ground under the piece origin, tilted with the slope.
	UPROPERTY()
	FTransform GroundTransform = FTransform::Identity;

	// How far the piece leans from upright to lie on the ground, in degrees.
	UPROPERTY()
	float SlopeDegrees = 0.0f;

	// How far the ground under the piece strays from it, in centimetres: a long piece on a curved slope floats
	// at one spot and sinks at another.
	UPROPERTY()
	float GroundGapCm = 0.0f;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Component;

	// Invisible vehicle ramp over the piece's earth bank and bag walls (<mesh>_Ramp), attached to Component so it
	// follows the piece while it is dug; physics only, see FRTS_CollisionSetup::SetupVehicleRampCollision.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RampComponent;

	UPROPERTY()
	EFieldTrenchPieceState State = EFieldTrenchPieceState::Planned;

	// 0 when digging starts, 1 when the piece is built.
	UPROPERTY()
	float DigProgress = 0.0f;

	// The player paid for this piece when its digging started; only such pieces are refunded when sold. Caps the
	// trench puts down itself (sales, a lost anchor, a trench end let go) are free.
	UPROPERTY()
	bool bWasPaidFor = false;

	// Channels of other pieces that run through the earth bank of this one, which is left open there.
	TArray<FFieldTrenchSegment> ChannelsInBank;
	// What the banks around this piece were last cut for; not planned means they were.
	EFieldTrenchPieceState BankCutState = EFieldTrenchPieceState::Planned;
	FFieldTrenchPiecePlacement BankCutPlacement;

	// The trench position set onto this piece (an MG 42 on its post and the like); at most one, gone with the piece.
	UPROPERTY()
	TObjectPtr<ARTSTrenchModification> Modification;
};

/**
 * @brief What one end of a trench is joined to: an anchor, or the side of a trench until that trench opened it and
 * gave the trench an anchor on the new branch.
 */
struct FFieldTrenchEndJoin
{
	FFieldTrenchAnchorHandle Anchor;
	FFieldTrenchSideJoin SideJoin;
	// The trench's piece on the anchor; the anchor shows its neck once this piece is dug.
	TWeakObjectPtr<UStaticMeshComponent> Piece;
	// Where that piece meets the anchor, pointing into the trench; true from when the join is claimed.
	FFieldTrenchOpenPort Port;
	// The actor that is joined; the ground is looked for through it, also after the anchor was lost.
	TWeakObjectPtr<AActor> GroundIgnoredActor;
	bool bHasClaimedAnchor = false;
};

/**
 * @brief What selling one piece of a trench does to the trench (ARTSFieldTrench::PlanPieceSale): the trench closes
 * itself where the sold piece joined the rest, so every stretch that is left ends in a cap.
 */
struct FFieldTrenchPieceSale
{
	// The piece that is sold: the one the player picked, or for an end cap the piece the cap closes.
	int32 SoldPieceIndex = INDEX_NONE;
	// Every piece that goes, the sold piece first: also the end caps that would close nothing once it is gone.
	TArray<int32> RemovedPieceIndices;
	// The caps put down, built, on the ports of the pieces the sold piece was joined to.
	TArray<FFieldTrenchPiecePlacement> NewCaps;
	// The trench's own end anchors whose end goes; a trench that continues there caps its own end.
	TArray<int32> RetiredEndAnchors;
	// Nothing but caps would be left: the whole trench goes.
	bool bRemovesWholeTrench = false;
	// The removed pieces the player paid for when they were dug; each is refunded.
	int32 RefundedPieceCount = 0;

	int32 GetRemovedPieceCount() const { return RemovedPieceIndices.Num(); }
};

/**
 * @brief A trench the player dragged out at runtime: one actor holding a chain of field trench kit pieces, each
 * its own static mesh component laid onto the ground. Pieces are dug one after another from the start of the
 * trench; every piece is paid for, at one price per piece, when its digging starts, and digging waits while the
 * player cannot pay.
 * Built pieces give trench cover: the cargo sockets of their meshes are handed to the cover finder through
 * IRTSCoverSocketSource, so soldiers are placed on the sockets (on the trench floor, level with its planks) the same
 * way they are in a hand-placed BP_TrenchMaster trench.
 * Once the human confirms it, every end cap is a trench anchor (M_EndAnchors): a new trench laid from or onto it
 * continues this one, and the cap goes while that trench is there. A new trench may also join its side: the straights
 * there make room for a Tee whose branch is one more end anchor (OpenSideForJoin).
 * @note PieceCollisionTemplate holds the collision every piece copies; its C++ defaults are BP_CargoTrench's.
 */
UCLASS()
class RTS_SURVIVAL_API ARTSFieldTrench : public AActor, public IRTSCoverSocketSource
{
	GENERATED_BODY()

public:
	ARTSFieldTrench();

	/**
	 * @brief Shows a plan as ghosts while the player lays the trench out; nothing is paid or dug yet. Pieces that
	 * stay the same keep their component, so a plan can be replaced every frame.
	 * @param Pieces Pieces in world space; they are laid onto the ground under them.
	 */
	void SetPlannedPieces(const TArray<FFieldTrenchPiecePlacement>& Pieces);

	/** @brief Colours the ghosts as a plan that can be built or one that cannot. */
	void SetPlanIsValid(const bool bIsValid);

	/**
	 * @brief Starts digging the planned pieces in order; replaces the plan first when pieces are given.
	 * @param Pieces The pieces to dig; empty digs the plan that is shown.
	 * @param OwningPlayer The player that pays for the digging.
	 * @param CostPerPiece What one piece of trench costs; empty digs for free.
	 */
	void StartConstruction(
		const TArray<FFieldTrenchPiecePlacement>& Pieces,
		const int32 OwningPlayer,
		const TMap<ERTSResourceType, int32>& CostPerPiece);

	/**
	 * @brief Adds a finished piece at once, without paying; for trenches set up by script and for tests.
	 * @return Index of the new piece.
	 */
	int32 AddBuiltPiece(const FFieldTrenchPiecePlacement& Placement);

	/** @brief Removes a piece, built or not; its cover goes with it. */
	void RemovePiece(const int32 PieceIndex);

	/** @brief Stops digging; pieces that are not built yet are removed and the one being dug is refunded. */
	void CancelUnbuiltPieces();

	/**
	 * @brief Works out what selling a piece does, without changing anything: the piece goes, caps that would close
	 * nothing go with it, every piece it was joined to gets a cap on that port, and a trench continuing one of this
	 * trench's ends there caps its own end. Only a finished trench of the human can be sold from.
	 * @param PieceIndex The piece the player picked; an end cap sells the piece it closes.
	 * @param OutSale What the sale takes away and puts down.
	 * @return False when the piece cannot be sold (no such piece, not the human's trench, still being dug).
	 */
	bool PlanPieceSale(const int32 PieceIndex, FFieldTrenchPieceSale& OutSale) const;

	/**
	 * @brief Sells a piece as PlanPieceSale says: the trench closes itself around the gap and the cover of the pieces
	 * that go is withdrawn; soldiers on the other pieces keep theirs. Pays nothing; RTSSellRules pays the refund.
	 * @return Whether the piece was sold. The trench destroys itself when nothing but caps would be left.
	 */
	bool SellPiece(const int32 PieceIndex);

	/** @return Index of the piece whose mesh or vehicle ramp this is; INDEX_NONE for any other component. */
	int32 FindPieceIndexOfComponent(const UPrimitiveComponent* Component) const;

	/**
	 * @brief Whether a trench position may be set onto a piece: only onto a built piece of the player's own runtime
	 * trench that is no end cap and has no position yet.
	 * @return Why not; None when it may.
	 */
	ETrenchModificationRefusal GetModificationRefusal(const int32 PieceIndex, const int32 Player) const;

	/**
	 * @brief GetModificationRefusal for one spot of the piece: also refuses a spot whose post would stand against
	 * the post of a neighbouring piece's position.
	 * @param Slot A spot of that piece, from FindNearestModificationSlot.
	 * @return Why not; None when a position may be set there.
	 */
	ETrenchModificationRefusal GetModificationRefusalAtSlot(
		const int32 PieceIndex,
		const int32 Player,
		const FTrenchModificationSlot& Slot) const;

	/**
	 * @brief Finds the spot of this trench nearest to a location whose gun looks toward that location's side of the
	 * trench: the cursor on the far side turns the position round 180 degrees. Falls back to a spot looking the
	 * other way only where none looks toward it.
	 * @param Location Anywhere near the trench, such as the ground under the cursor.
	 * @param MaxDistance Spots whose post stands further from the location than this (across the ground) are not found.
	 * @param OutPieceIndex The piece the spot belongs to.
	 * @param OutSlot Where a position at that spot stands.
	 * @return The distance to the spot's post across the ground; negative when none is within reach.
	 */
	float FindNearestModificationSlot(
		const FVector& Location,
		const float MaxDistance,
		int32& OutPieceIndex,
		FTrenchModificationSlot& OutSlot) const;

	/**
	 * @brief Sets a trench position onto a piece, for the trench's player and without paying; whoever asks pays.
	 * @param PieceIndex A piece GetModificationRefusal allows.
	 * @param Type A trench position type, see TrenchModifications::FindDefinition.
	 * @param NearLocation The position stands at the piece's cover socket nearest to this spot.
	 * @return The position; null when the piece takes none.
	 */
	ARTSTrenchModification* AddModification(
		const int32 PieceIndex,
		const EBuildingExpansionType Type,
		const FVector& NearLocation);

	/**
	 * @brief Whether AddModification would set a position onto the piece, for whoever pays before setting it.
	 * @param NearLocation As for AddModification.
	 */
	bool GetCanAddModification(const int32 PieceIndex, const FVector& NearLocation) const;

	/** @brief Takes the trench position off a piece; its soldier holds the cover socket on as plain cover. */
	void RemoveModification(const int32 PieceIndex);

	/** @return The trench position on a piece; null when it has none. */
	ARTSTrenchModification* GetModificationOfPiece(const int32 PieceIndex) const;
	int32 GetModificationCount() const;

	/** @return Whether a piece is still planned or being dug. */
	bool GetHasUnbuiltPieces() const { return FindPieceToDig() != INDEX_NONE; }

	/** @return The player the trench was confirmed for; INDEX_NONE for plans and trenches set up by script. */
	int32 GetOwningPlayer() const { return M_OwningPlayer; }

	/** @return What one piece cost when it was dug; empty for a trench dug for free. */
	const TMap<ERTSResourceType, int32>& GetCostPerPiece() const { return M_CostPerPiece; }

	int32 GetPieceCount() const { return M_Pieces.Num(); }
	EFieldTrenchKit GetKit() const { return Kit; }

	/**
	 * @brief Picks the kit the pieces are made of; pieces that already exist take its meshes at once.
	 * The runtime trench is the C++ class for every kit, so the placement sets this right after spawning it.
	 */
	void SetKit(const EFieldTrenchKit NewKit);

	/**
	 * @brief Hides the pieces that are planned but not dug yet, for a trench whose plan the player must not see,
	 * such as one the enemy AI digs; a piece shows once its digging starts. Off for the player's own trench.
	 */
	void SetHidePlannedPieces(const bool bHide) { bM_HidePlannedPieces = bHide; }

	void SetDigSecondsPerMetre(const float SecondsPerMetre) { DigSecondsPerMetre = FMath::Max(0.0f, SecondsPerMetre); }
	int32 GetBuiltPieceCount() const;
	bool GetIsWaitingForResources() const { return bM_IsWaitingForResources; }
	const TArray<FFieldTrenchPieceRuntime>& GetPieces() const { return M_Pieces; }

	// ----------------------------- Networked match: the copy a client shows (RTSFieldTrenchNetCopy.cpp) ---------
	/** @brief Host: the pieces as a client's copy has to show them. Reads only. @return The hide-planned setting. */
	bool NetCopy_ReadPieces(TArray<FRTSNetLinePiece>& OutPieces) const;
	/**
	 * @brief Client, on a host-driven copy only: shows the pieces the host told, where the host put them on the
	 * ground. Nothing is paid and no cover is made. Its ends are offered and its ports taken, for the look of a joined
	 * building and for the snapping of the next trench; the host decides again what a new trench joins.
	 */
	void NetCopy_ShowPieces(const TArray<FRTSNetLinePiece>& Pieces, EFieldTrenchKit HostKit, bool bHidePlanned, int32 OwningPlayer);
	/** @brief Client: every trench copy takes the ports it lies on, after a building or an end offered new ones. */
	static void NetCopy_ClaimPortsOfAll(const UWorld* World);
	/** @brief Client copy: lets the piece that is being dug rise. @return Whether a piece is still rising. */
	bool NetCopy_Advance(float DeltaSeconds);
	bool NetCopy_LinkPosition(int32 PieceIndex, ARTSTrenchModification& Position);
	void NetCopy_UnlinkPosition(const ARTSTrenchModification& Position);

	/** @return The steepest lean of any piece that is not built yet, in degrees. */
	float GetSteepestPlannedSlopeDegrees() const;

	/**
	 * @brief Plans a trench along a dragged path on the ground of this world: with the longest straights that
	 * still lie on the ground, so a trench over uneven ground is made of shorter pieces.
	 * @param DragPath Ground points the cursor passed, see FieldTrenchLayout::PlanAlongPath.
	 * @param MaximumLengthCm The trench is not planned longer than this.
	 * @param GroundHeight Roughly the height of the ground along the path; the ground is looked for around it.
	 * @return The pieces, with this height; empty for a drag that is too short.
	 */
	TArray<FFieldTrenchPiecePlacement> PlanOnGround(
		const TArray<FVector2D>& DragPath,
		const float MaximumLengthCm,
		const float GroundHeight) const;

	/**
	 * @brief Plans a trench along a dragged path, see above.
	 * @param Options With a start port the trench is joined to it and gets no start cap.
	 */
	TArray<FFieldTrenchPiecePlacement> PlanOnGround(
		const TArray<FVector2D>& DragPath,
		const float MaximumLengthCm,
		const float GroundHeight,
		const FFieldTrenchPlanOptions& Options) const;

	/**
	 * @brief Plans a trench along a dragged path, see above.
	 * @param OutOpenEnd Receives the open end of the trench before its end cap, see FieldTrenchLayout::PlanAlongPath.
	 */
	TArray<FFieldTrenchPiecePlacement> PlanOnGround(
		const TArray<FVector2D>& DragPath,
		const float MaximumLengthCm,
		const float GroundHeight,
		const FFieldTrenchPlanOptions& Options,
		FFieldTrenchOpenPort& OutOpenEnd) const;

	/**
	 * @brief The trench starts at this anchor: its first planned piece lies on the anchor's port. The anchor is
	 * claimed when construction starts; while the trench is only laid out it is just used to find the ground,
	 * which near the anchor lies under its owner's walls. An unset handle starts the trench with a cap.
	 */
	void SetStartAnchor(const FFieldTrenchAnchorHandle& Anchor);
	const FFieldTrenchAnchorHandle& GetStartAnchor() const { return M_StartJoin.Anchor; }

	/**
	 * @brief The trench also ends at an anchor: its last planned piece lies on the anchor's port. Claimed together with
	 * the start, but what the anchor belongs to stays closed there until the trench is dug up to it.
	 */
	void SetEndAnchor(const FFieldTrenchAnchorHandle& Anchor);
	const FFieldTrenchAnchorHandle& GetEndAnchor() const { return M_EndJoin.Anchor; }

	/**
	 * @brief Lets the trench start at an anchor that came after it, such as a pit the enemy AI built with its
	 * TrenchPort_ socket on the trench's start cap: the cap goes and the trench claims the anchor, as if it had been
	 * laid from there. When the anchor's owner goes, the trench closes its start with a cap again.
	 * @return False when the trench already starts at an anchor, no built End cap of it lies on the anchor's port
	 * facing the same way, or the anchor is taken.
	 */
	bool TryJoinStartToAnchor(const FFieldTrenchAnchorHandle& Anchor);

	// ----------------------------- Joins at the side of a trench (RTSFieldTrenchSideJoin.cpp) -------------------
	/**
	 * @brief Finds where this trench can open its side for a trench of its own player; changes nothing. Pieces that are
	 * being dug or carry a trench position stay as they are.
	 * @param Location Where the other trench meets this one, such as the ground under the mouse.
	 * @param TowardsLocation The junction branches to the side of this trench that this lies on.
	 * @param MaximumDistanceCm The middle of the junction lies no further from Location than this.
	 * @param OtherJoin The join of the joining trench's other end; when that opens this trench too, the junction is found
	 * in this trench as it is after that.
	 * @return Unset when there is no room for a junction within reach.
	 */
	FFieldTrenchSideJoin FindSideJoin(const FVector2D& Location, const FVector2D& TowardsLocation,
	                                  const float MaximumDistanceCm,
	                                  const FFieldTrenchSideJoin& OtherJoin = FFieldTrenchSideJoin()) const;
	/** @param EarlierJoins Joins that open this or other trenches before this one, in that order. */
	FFieldTrenchSideJoin FindSideJoin(const FVector2D& Location, const FVector2D& TowardsLocation,
	                                  const float MaximumDistanceCm,
	                                  TConstArrayView<FFieldTrenchSideJoin> EarlierJoins) const;

	/**
	 * @param OtherJoin See FindSideJoin.
	 * @return The side join whose branch port lies at this point; unset when there is no room for it (any more).
	 */
	FFieldTrenchSideJoin FindSideJoinAtBranchPort(const FVector2D& BranchPortLocation,
	                                              const FFieldTrenchSideJoin& OtherJoin = FFieldTrenchSideJoin()) const;
	/** @param EarlierJoins See FindSideJoin. */
	FFieldTrenchSideJoin FindSideJoinAtBranchPort(const FVector2D& BranchPortLocation,
	                                              TConstArrayView<FFieldTrenchSideJoin> EarlierJoins) const;

	/**
	 * @brief The trench starts at the side of another one: its first planned piece lies on the join's branch port. The
	 * other trench only opens its side when construction starts; an unset join leaves the start as it is.
	 */
	void SetStartSideJoin(const FFieldTrenchSideJoin& SideJoin);
	const FFieldTrenchSideJoin& GetStartSideJoin() const { return M_StartJoin.SideJoin; }

	/** @brief The trench also ends at the side of a trench: its last planned piece lies on the join's branch port. */
	void SetEndSideJoin(const FFieldTrenchSideJoin& SideJoin);
	const FFieldTrenchSideJoin& GetEndSideJoin() const { return M_EndJoin.SideJoin; }

	/**
	 * @brief Puts the junction of FindSideJoinAtBranchPort into this trench and offers its branch as an end anchor, for
	 * a trench that claims it at once: while the anchor is claimed the branch is open, let go it gets a cap.
	 * @param bIsClosedUntilJoined The joining trench gets here last: the branch has its cap until then.
	 * @return The branch's anchor; unset when the trench offers no ends or has no room for the junction any more.
	 */
	FFieldTrenchAnchorHandle OpenSideForJoin(const FVector2D& BranchPortLocation, const bool bIsClosedUntilJoined);

	/**
	 * @brief An anchor this trench starts or ends at is gone, with its owner; the trench closes that end with a cap.
	 * @param AnchorPort The anchor's port: where the trench's piece joined it. Tells which end is lost.
	 * @param AnchorHeight The height of the anchor.
	 */
	virtual void OnJoinedAnchorLost(const FFieldTrenchOpenPort& AnchorPort, const float AnchorHeight);

	// IRTSCoverSocketSource
	virtual void GetUsableCoverSockets(TArray<FRTSActorCoverSocket>& OutCoverSockets) const override;
	// A soldier placed on the socket behind a trench position becomes its crew.
	virtual void OnSoldierCoverSocketChanged(ASquadUnit* SquadUnit, const bool bIsOnSocket) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	// Which faction's kit meshes the pieces use; all kits share the layout, so only the look changes.
	// Set on a Blueprint child (BP_SovFieldTrenchSpline) or per placed trench; a spline trench rebuilds when it changes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Field Trench")
	EFieldTrenchKit Kit = EFieldTrenchKit::German;

	// Its collision settings are copied onto every piece; it has no mesh itself.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Field Trench")
	TObjectPtr<UStaticMeshComponent> PieceCollisionTemplate;

	// Shown on every slot of a piece that is planned but not dug yet; its "PlacementOkay" parameter turns it red.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field Trench")
	TSoftObjectPtr<UMaterialInterface> PlannedPieceMaterial;

	// The earth bank's material with room for the channels of other trenches (FieldTrenchBankCut).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field Trench")
	TSoftObjectPtr<UMaterialInterface> BankCutMaterial;

	// Seconds of digging per metre of trench.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field Trench", meta = (ClampMin = "0.0"))
	float DigSecondsPerMetre = 1.0f;

	// How deep a piece starts below its place when digging begins; it rises to the ground as it is dug. Deeper than the
	// kit's tallest piece (walls ~128-148 cm since 2026-11-10), so a piece starts out of sight.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field Trench", meta = (ClampMin = "0.0"))
	float DigStartDepth = 150.0f;

	// How often a trench that waits for resources checks again whether the player can pay.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field Trench", meta = (ClampMin = "0.1"))
	float ResourceRetrySeconds = 0.5f;

	/**
	 * @brief Removes every piece at once, also the ones whose component the engine already destroyed when it
	 * reran the construction script.
	 */
	void ClearAllPieces();

	// Pieces made while this is set are construction script components: the engine destroys them before it
	// reruns the construction script, saves them with the level and greys them out in the details panel.
	// Set by trenches that rebuild themselves in OnConstruction, such as ARTSFieldTrenchSpline.
	bool bM_CreatePiecesAsConstructionScriptComponents = false;

	// Looking for the ground ignores these as well, such as the walls and trenches a trench is joined to.
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AActor>> M_ExtraGroundIgnoredActors;

private:
	UPROPERTY()
	TArray<FFieldTrenchPieceRuntime> M_Pieces;

	UPROPERTY()
	TMap<ERTSResourceType, int32> M_CostPerPiece;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_PlannedMaterial;

	FFieldTrenchEndJoin M_StartJoin;
	FFieldTrenchEndJoin M_EndJoin;
	bool bM_HidePlannedPieces = false;

	void SetJoinAnchor(FFieldTrenchEndJoin& Join, const FFieldTrenchAnchorHandle& Anchor);
	void SetJoinSide(FFieldTrenchEndJoin& Join, const FFieldTrenchSideJoin& SideJoin);
	/** @brief Claims what both ends are joined to; an end whose anchor or side is taken meanwhile gets a cap. */
	void ClaimJoins();
	/**
	 * @param JoinPiece The trench's piece on the join.
	 * @param bIsClosedUntilJoined The trench is dug towards this join and gets there last.
	 */
	void ClaimJoin(FFieldTrenchEndJoin& Join, UStaticMeshComponent* JoinPiece, const bool bIsClosedUntilJoined);
	void ReleaseJoin(FFieldTrenchEndJoin& Join);
	/** @return The join whose piece lies on this port; null when the trench is not joined there. */
	FFieldTrenchEndJoin* FindJoinAtPort(const FFieldTrenchOpenPort& Port);
	/** @brief Shows the neck of an anchor once the trench's piece on it is dug. */
	void ShowJoinOfBuiltPiece(const FFieldTrenchEndJoin& Join, const FFieldTrenchPieceRuntime& Piece) const;

	// The open ends of the human's trench, offered to the trenches laid after it; made on StartConstruction.
	UPROPERTY()
	TObjectPtr<UFieldTrenchAnchorComponent> M_EndAnchors;

	// The cap that closes each end anchor while no trench continues there, by anchor index.
	UPROPERTY()
	TArray<FFieldTrenchPiecePlacement> M_EndAnchorCaps;

	// Client copy only: the ports this trench lies on. Empty everywhere else.
	TArray<FFieldTrenchAnchorHandle> M_NetCopyPorts;
	/** @return Whether other ends are offered than before, so that joined trenches have to take theirs again. */
	bool NetCopy_OfferEnds();
	void NetCopy_ClaimPorts();
	void NetCopy_ReleasePorts();

	// Client copy only: seconds the rise of each piece takes, as the host told. Empty everywhere else.
	TArray<float> M_NetCopyRiseSeconds;

	int32 M_OwningPlayer = INDEX_NONE;
	float M_TimeUntilResourceRetry = 0.0f;
	bool bM_IsWaitingForResources = false;
	bool bM_CoverRefreshScheduled = false;
	bool bM_BankCutsScheduled = false;
	// Pieces taken away since the banks were last looked at.
	TArray<FFieldTrenchPiecePlacement> M_PiecesGoneFromBanks;

	// Shows the human which resource stalls the digging, at the piece that waits to be paid for.
	FInsufficientResourceText M_InsufficientResourceText;

	UStaticMeshComponent* CreatePieceComponent(const EFieldTrenchPiece Piece);
	/**
	 * @brief Lets the human's weapons shoot through a trench the human dug, so its soldiers fire out of it and its
	 * tanks fire across it; AI weapons still hit it. Does nothing for AI or unowned trenches (plans, script trenches).
	 */
	void ApplyHumanOwnerWeaponPassThrough(UStaticMeshComponent& PieceComponent) const;
	UStaticMeshComponent* CreateRampComponent(UStaticMeshComponent& PieceComponent, const EFieldTrenchPiece Piece);
	// Gives the piece its mesh and ramp components, made new or switched to another piece's meshes.
	void EnsurePieceComponents(FFieldTrenchPieceRuntime& Piece, const EFieldTrenchPiece PieceType);
	// Registers a piece or ramp component as an instance or a construction script component.
	void RegisterPieceComponent(UStaticMeshComponent& Component);
	void DestroyPieceComponents(const FFieldTrenchPieceRuntime& Piece) const;
	/**
	 * @brief Looks through one piece for a cover socket nearer to a spot than the nearest found so far.
	 * @param InOutNearestDistance The nearest so far across the ground; lowered when this piece has a nearer socket.
	 * @return That nearer socket; None when the piece has none.
	 */
	FName FindNearestCoverSocketOfPiece(
		const int32 PieceIndex,
		const FVector& Location,
		float& InOutNearestDistance) const;
	/**
	 * @brief FindNearestModificationSlot over every cover socket of the trench.
	 * @param bOnlyFacingLocation Skips the spots whose gun would look away from the location.
	 */
	float FindNearestModificationSlotOnSide(
		const FVector& Location,
		const float MaxDistance,
		const bool bOnlyFacingLocation,
		int32& OutPieceIndex,
		FTrenchModificationSlot& OutSlot) const;
	/** @return Where a position stands at one cover socket of a piece: on the centreline beside the socket. */
	FTrenchModificationSlot MakeModificationSlot(const UStaticMeshComponent& PieceComponent, const FName SocketName) const;
	/**
	 * @brief The spot of a piece a position near a location would stand at, when the trench's own player may set one.
	 * @return False when the piece takes no position there.
	 */
	bool TryFindFreeModificationSlot(
		const int32 PieceIndex,
		const FVector& NearLocation,
		FTrenchModificationSlot& OutSlot) const;
	/** @brief Adds the cover sockets of one built piece; a trench position keeps the spots around its post free. */
	void AppendCoverSocketsOfPiece(
		const FFieldTrenchPieceRuntime& Piece,
		TArray<FRTSActorCoverSocket>& OutCoverSockets) const;
	void SetPieceMesh(UStaticMeshComponent& PieceComponent, const EFieldTrenchPiece Piece) const;
	void SetRampMesh(UStaticMeshComponent& RampComponent, const EFieldTrenchPiece Piece) const;
	// Lays the piece onto the ground: its origin on the ground, its length and width along the slope.
	void FitPieceToGround(FFieldTrenchPieceRuntime& Piece) const;
	// Straights whose ground strays further from them than this are replaced by shorter ones.
	UPROPERTY(EditDefaultsOnly, Category = "Field Trench", meta = (ClampMin = "0.0", Units = "cm"))
	float MaximumGroundGap = 20.0f;
	bool TryTraceGround(const FVector2D& GroundPoint, const float AroundHeight, FVector& OutGround) const;
	UMaterialInterface* GetPlannedMaterial();
	void ShowPieceState(FFieldTrenchPieceRuntime& Piece);
	void ShowPieceMaterials(const FFieldTrenchPieceRuntime& Piece);

	/** @return Index of the first piece that is not built, or INDEX_NONE when the trench is finished. */
	int32 FindPieceToDig() const;
	void TickDigging(const float DeltaSeconds);
	bool TryPayForPiece() const;
	void ShowInsufficientResourcesText(const FFieldTrenchPieceRuntime& Piece);
	void RefundPiece() const;
	void OnPieceBuilt(FFieldTrenchPieceRuntime& Piece);
	/**
	 * @brief Lets the trench at the side join open its side, and joins this trench to the branch.
	 * @return False when it cannot any more; the join then has no anchor.
	 */
	bool TryOpenJoinedSide(FFieldTrenchEndJoin& Join, const bool bIsClosedUntilJoined);
	FFieldTrenchSideJoin MakeSideJoin(TOptional<FFieldTrenchSideJoinPlan>&& Plan) const;
	TArray<FFieldTrenchSideJoinPiece> GetSideJoinPieces(TConstArrayView<FFieldTrenchSideJoin> EarlierJoins) const;
	/** @brief Swaps the pieces of the plan; what was dug stays dug and what was paid for stays paid for. */
	void ReplacePiecesForSideJoin(const FFieldTrenchSideJoinPlan& Plan);

	/** @brief Offers every end cap as an anchor; only the human's trenches, so the AI never chains its own. */
	void OfferEndCapsAsAnchors();
	/** @brief Offers the end the cap closes as an anchor to the trenches laid later. */
	void OfferEndCapAsAnchor(const FFieldTrenchPieceRuntime& CapPiece);
	bool GetIsValidEndAnchors() const;
	/** @brief A trench claimed or let go of one of this trench's ends: the cap there goes, or comes back. */
	void OnEndAnchorChanged(const int32 AnchorIndex);
	/** @return Index of the End piece put down as this cap; INDEX_NONE when it is not there. */
	int32 FindEndCapPiece(const FFieldTrenchPiecePlacement& Cap) const;
	/** @return Index of the end anchor this cap offers; INDEX_NONE when it offers none or that end is retired. */
	int32 FindEndAnchorOfCap(const FFieldTrenchPiecePlacement& Cap) const;
	/** @return The piece a pick sells: the piece itself, or for an end cap the piece it closes. */
	int32 ResolveSoldPieceIndex(const int32 PickedIndex) const;
	/** @brief What the sale does where one port of the sold piece was: a new cap, a cap that goes, or an end let go. */
	void PlanSaleAtPort(const FFieldTrenchOpenPort& SoldPort, FFieldTrenchPieceSale& InOutSale) const;
	/** @return The end anchor at this spot that another trench continues from; INDEX_NONE for none. */
	int32 FindOccupiedEndAnchorAt(const FVector2D& PortLocation) const;
	/** @return Index of a piece, other than the ones excluded, with a port joined to this port; INDEX_NONE for none. */
	int32 FindPieceJoinedToPort(const FFieldTrenchOpenPort& Port, const TArray<int32>& ExcludedPieces,
	                            FFieldTrenchOpenPort& OutJoinedPort) const;

	// Pieces often finish or go in the same frame; the cover finder reads the trench once at the next tick.
	void ScheduleCoverRefresh();
	void RefreshCover();

	/** @brief Has the banks looked at again once a piece is dug, replaced or gone. */
	void ScheduleBankCutsFor(FFieldTrenchPieceRuntime& Piece);
	/** @brief The same for a piece that was just taken away; its neighbours are found from where it was. */
	void ScheduleBankCutsWithout(const FFieldTrenchPieceRuntime& RemovedPiece);
	void ScheduleBankCuts();
	/** @brief Keeps the earth banks of this trench and of the ones near it out of each other's channels. */
	void RefreshBankCuts();
	/** @param NearbyPieces Built pieces of all trenches near this one, its own included. */
	void CutOwnBanks(const TArray<FFieldTrenchPiecePlacement>& NearbyPieces);
	void AppendBuiltPieces(TArray<FFieldTrenchPiecePlacement>& OutPieces) const;
	bool GetIsAnyPieceNear(const TArray<FFieldTrenchPiecePlacement>& Pieces) const;
};
