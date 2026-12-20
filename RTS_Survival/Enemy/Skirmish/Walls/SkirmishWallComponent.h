#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SkirmishWallLayout.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishWallComponent.generated.h"

class ABuildingExpansion;
class ANomadicVehicle;
class ASkirmishEnemyController;
class UEnemyStrategicAIComponent;

class AStandaloneTurret;

/** @brief A purchasable wall upgrade. Costs use the same quarter points as the supporting walls. */
USTRUCT()
struct FSkirmishWallTurretOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	TSoftClassPtr<AStandaloneTurret> TurretClass;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 CostUnits = 8;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	float BuildSeconds = 10.f;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	float Weight = 1.f;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 MinimumBuildings = 2;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	float Scale = 0.4f;
};

/**
 * @brief A wall gun platform (building expansion) the AI can raise on a standing wall straight instead of a turret:
 * it attaches to the wall at PlatformMount and plays its construction (a VAT build) over BuildSeconds. Costs use the
 * same quarter points as the walls. The platform's own turrets (53-K, mortar, DShKs) engage once it is built.
 */
USTRUCT()
struct FSkirmishWallPlatformOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	TSoftClassPtr<ABuildingExpansion> PlatformClass;

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	int32 CostUnits = 24;

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	float BuildSeconds = 30.f;

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	float Weight = 0.5f;

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	int32 MinimumBuildings = 5;
};

/** @brief Wall-local mounts, strategic priorities and difficulty limits for Soviet fortifications. */
USTRUCT()
struct FSkirmishWallTurretSettings
{
	GENERATED_BODY()

	FSkirmishWallTurretSettings();

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	TArray<FSkirmishWallTurretOption> Options;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	TSoftObjectPtr<UMaterialInterface> FootingMaterial;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	TSoftObjectPtr<UStaticMesh> FootingMesh;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	FVector StraightMount = FVector(182., -590., 725.);

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	FVector CornerMount = FVector(110., 590., 731.);

	// Wall gun platforms; only plain straights (no flag) carry one. Their option index follows the turret options.
	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	TArray<FSkirmishWallPlatformOption> Platforms;

	// Wall-local origin of a platform: the straight's footprint centre on the ground (its meshes are modelled there).
	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	FVector PlatformMount = FVector(130., -590., 0.);

	// Mid-game upgrade: once every gun slot of a ring is taken, the AI sells a wall turret on a plain straight and raises
	// a platform there when it has the points for one plus UpgradeSparePoints. Not before UpgradeStartSeconds of game
	// time, at most one per UpgradeIntervalSeconds, never while the base is under attack or on a side attacked within
	// ThreatMemorySeconds, and no more than MaxUpgradedPlatforms platforms standing at once (all rings).
	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	float UpgradeStartSeconds = 420.f;

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	float UpgradeIntervalSeconds = 90.f;

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	int32 UpgradeSparePoints = 4;

	UPROPERTY(EditAnywhere, Category="Wall Platforms")
	int32 MaxUpgradedPlatforms = 3;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	bool bAllowFlagStraights = true;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 NewToRTSPiecesPerTurret = 8;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 NormalPiecesPerTurret = 5;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 HardPiecesPerTurret = 3;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 BrutalPiecesPerTurret = 2;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 IronmanPiecesPerTurret = 2;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	float RetrySeconds = 30.f;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	float ThreatMemorySeconds = 120.f;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	float NearbyDistance = 2100.f;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 GiantGateScore = 100;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 FrontScore = 75;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 CornerScore = 60;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 RecentAttackScore = 50;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 GateScore = 40;

	UPROPERTY(EditAnywhere, Category="Wall Turrets")
	int32 NearbyPenalty = 80;
};

/** @brief Upgrade state travels with a retained wall, even if its ring changes shape. */
struct FSkirmishWallMount
{
	TWeakObjectPtr<USceneComponent> Anchor;
	TWeakObjectPtr<AStandaloneTurret> Turret;
	int32 Option = INDEX_NONE;
	int32 PaidUnits = 0;
	float ReadyTime = 0.f;
	float RetryTime = 0.f;
	float LastWallHealth = 0.f;
	float LastTurretHealth = 0.f;
	bool bInstalled = false;
	bool bReplacing = false;
	TWeakObjectPtr<UStaticMeshComponent> Footing;
	// A wall gun platform instead of a turret (Option >= the turret option count): spawned when bought, built over
	// its build time, then bInstalled.
	TWeakObjectPtr<ABuildingExpansion> Platform;
	float StartTime = 0.f;
};

namespace SkirmishWalls
{
	/** Carried by every wall piece the skirmish AI raised: the planners leave these out of the base they contain. */
	extern const FName WallPieceTag;
}

enum class ESkirmishWallPieceStatus : uint8
{
	// In the plan; waits for points and a free build slot.
	Planned,
	Building,
	Standing,
	// Something stands where the piece goes (or no ground): left open, looked at again later.
	Blocked
};

/** One piece of the ring as the AI sees it: the plan and, once started, its actor. */
struct FSkirmishWallPieceState
{
	FSkirmishWallPiecePlan Plan;
	FSkirmishWallMount Mount;
	// A building expansion for the walls; an AWallGate for the gates, spawned once its build time is over (a wrecked
	// gate stays here until its replacement starts and clears it).
	TWeakObjectPtr<AActor> Actor;
	ESkirmishWallPieceStatus Status = ESkirmishWallPieceStatus::Planned;
	float StartTime = 0.f;
	float Duration = 0.f;
	// Not tried again before this game time (blocked, or lost in a fight).
	float RetryTime = 0.f;
	// What blocked it last; for the logs and the tests.
	FString Blocker;
	// A gate: whether it has opened for a unit yet (logged once, SKIRMISH_WALL_GATE_OPENED, for the tests).
	bool bGateSeenOpen = false;
};

/** What the rings have done over the match; read by the tests. */
struct FSkirmishWallStats
{
	int32 TurretsStarted = 0;
	int32 TurretsInstalled = 0;
	int32 TurretsLost = 0;
	int32 TurretsSold = 0;
	int32 PlatformsStarted = 0;
	int32 PlatformsBuilt = 0;
	int32 Plans = 0;
	int32 PiecesStarted = 0;
	int32 PiecesFinished = 0;
	int32 PiecesSold = 0;
	int32 SidesMoved = 0;
};

/** One ring the AI keeps: its plan, its pieces and the ground it stands on. */
struct FSkirmishWallRingState
{
	FSkirmishWallRing Ring;
	// Game time of the last damage on each outward side.
	TMap<int32, float> LastAttack;
	TArray<FSkirmishWallPieceState> Pieces;
	// The height the whole ring stands at, so the walkway runs level from piece to piece.
	TOptional<float> GroundZ;
	// Cells added to move pieces off blocked ground; capped for the match (see ImproveOutline).
	int32 BlockedCellsAdded = 0;
	// Game time of the next look at blocked pieces (ReviewBlockedRings).
	float NextBlockedReviewTime = 0.f;
	bool bHasRing = false;
	// For the logs and the pictures: base, keep, annex0, annex1, ...
	FString Name;
};

/** What the walls must enclose, world XY: one box per base building (its exit lane in it) and the core seed. */
struct FSkirmishWallFootprints
{
	TArray<FBox2D> Buildings;
	// Home, the deployed HQ and the keep: the group of buildings around it is the base the base ring encloses.
	FBox2D CoreSeed = FBox2D(ForceInit);
};

/** Where a harvester's way from a drop-off inside the ring to a radixite or metal field crosses the ring. */
struct FSkirmishWallHarvestCrossing
{
	// The outward grid direction where the way leaves (0 +X, 1 +Y, 2 -X, 3 -Y); for the logs.
	int32 Side = INDEX_NONE;
	// World XY on the inner face line.
	FVector2D Point = FVector2D::ZeroVector;
};

/** Site checks already made while planning, by the piece's place: the same place is probed once per plan. */
struct FSkirmishWallSiteCache
{
	TMap<FIntVector, bool> Buildable;
	TMap<FIntVector, double> GateCost;
	// For the ring as it stands while its gates are chosen; found again whenever a side moves.
	TArray<FSkirmishWallHarvestCrossing> HarvestCrossings;
};

/**
 * @brief Raises closed rings of Soviet walkable walls for a skirmish AI: a keep around its HQ (a gate toward every
 * side), planned as soon as the HQ stands so the base planner keeps buildings off its line; a base ring close around
 * the group of buildings at home once the base stands (the giant gate toward the enemy); and an annex ring around each
 * group of buildings standing apart, so one outlier does not stretch the base ring. Each ring is a stepped outline of
 * wall-long cells round its buildings (SkirmishWallLayout): it steps in where they stand back and moves out locally
 * where they grow past it (pieces that no longer fit are sold); an annex that the base ring comes close to is sold and
 * the base ring takes its buildings in. Gates open by themselves for the AI's units; they go toward the enemy, the
 * other directions and the harvested fields, where the ground and the lanes through them are clear.
 * Lives on ASkirmishEnemyController next to USkirmishConstructionComponent, from whose building points it pays, after
 * the base queue's savings. The geometry is SkirmishWallLayout; Docs/EnemyAI/SkirmishAI.md describes the rules.
 */
UCLASS(ClassGroup=(Skirmish))
class USkirmishWallComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USkirmishWallComponent();

	// Recurring wave slots are permanent exits like a factory's training lane.
	void ReserveCoopMuster(const FBox2D& Area);


	const FSkirmishWallRingState& GetBaseRing() const { return M_Base; }
	const FSkirmishWallRingState& GetKeepRing() const { return M_Keep; }
	const TArray<FSkirmishWallRingState>& GetAnnexRings() const { return M_Annexes; }
	const FSkirmishWallStats& GetStats() const { return M_Stats; }

	/**
	 * @return Whether a building footprint (oriented box) comes within Margin of a planned or standing piece of either
	 * ring, so the base planner keeps buildings off the wall lines.
	 */
	bool GetIsNearWallLine(const FTransform& Site, const FVector2D& HalfExtent, double Margin) const;

	/** @brief Tests: moves every wall of the base ring that looks out toward Side out by whole cells, as if the base had
	 * grown past it. */
	void DebugPushSide(int32 Side, int32 Steps);

#if RTS_WITH_MAP_TESTS
	/** @brief Keep the tested support in the plan while the AI replaces it at the same coordinates. */
	void HoldLayoutForTurretTest()
	{
		M_NextReplanTime = TNumericLimits<float>::Max();
	}
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, Category="Skirmish|Walls")
	FSkirmishWallTurretSettings M_Turrets;

	void UpdateTurrets(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now);
	void UpdateMount(FSkirmishWallRingState& Ring, FSkirmishWallPieceState& Piece, float Now);
	void RemoveMount(FSkirmishWallPieceState& Piece, UEnemyStrategicAIComponent* RefundTo);
	bool InstallTurret(FSkirmishWallPieceState& Piece, int32 Player);
	// Wall gun platforms (SkirmishWallPlatforms.cpp).
	bool GetIsPlatformOption(int32 Option) const;
	const FSkirmishWallPlatformOption* GetPlatformOption(int32 Option) const;
	bool GetCanCarryPlatform(const FSkirmishWallPieceState& Piece) const;
	/** @return Whether the platform was spawned on the wall and its construction started. */
	bool StartPlatform(FSkirmishWallPieceState& Piece, int32 Player, float Now);
	/** @brief Plays the platform's construction along its build time; finishes it when the time is up. */
	void UpdatePlatformConstruction(FSkirmishWallPieceState& Piece, float Now);
	/** @return Whether the platform option Choice was paid for, spawned on the piece's wall and started. */
	bool BuyPlatform(FSkirmishWallPieceState& Piece, int32 Choice, int32 Player, UEnemyStrategicAIComponent& Economy, float Now);
	/**
	 * @brief Mid-game upgrade once the rings have no free gun slot: sells the best-placed wall turret on a plain
	 * straight and raises a wall gun platform in its place (FSkirmishWallTurretSettings::UpgradeStartSeconds and on).
	 * @return Whether a turret was replaced by a platform.
	 */
	bool TryUpgradeToPlatform(const TArray<FSkirmishWallRingState*>& Rings, const ASkirmishEnemyController& Controller,
	                          UEnemyStrategicAIComponent& Economy, float Now);
	/** @brief The wall was sold (bSold) or lost: the platform on it goes with it. */
	static void RemovePlatform(FSkirmishWallMount& Mount, bool bSold);
	/** @return Highest priority mount on a sufficiently complete ring, or nullptr at its difficulty limit. */
	FSkirmishWallPieceState* FindMount(FSkirmishWallRingState& Ring, int32 Density, float Now) const;
	void TryBuyTurret(FSkirmishWallPieceState& Piece, const ASkirmishEnemyController& Controller,
	                  UEnemyStrategicAIComponent& Economy, float Now);
	void Think();
	void ThinkBaseRing(const ASkirmishEnemyController& Controller);
	void ThinkKeepRing(const ASkirmishEnemyController& Controller);

	/**
	 * @brief Adds to the keep's box every own building that stands where the keep's wall would go (a refinery set
	 * down beside the HQ before it deployed), so the keep goes round it instead of leaving a hole there.
	 */
	void AddBuildingsOnKeepLine(const ASkirmishEnemyController& Controller, FSkirmishWallContain& InOutContain) const;
	int32 GetConstructedBuildingCount(const ASkirmishEnemyController& Controller) const;

	/** @return The keep, the base ring and the annexes, in build order. */
	TArray<FSkirmishWallRingState*> GetAllRings();
	TArray<const FSkirmishWallRingState*> GetAllRings() const;

	/**
	 * @brief What the rings must contain: the AI's base buildings with the lanes their units leave by, and the core seed
	 * (home, the HQ, the keep).
	 * @return False when there is no base building yet.
	 */
	bool CollectFootprints(const ASkirmishEnemyController& Controller, FSkirmishWallFootprints& OutFootprints) const;

	/**
	 * @brief Groups the buildings that stand close together; the group at the core seed is the base, the others get
	 * annexes. A group whose annex would stand closer to the base ring than M_RingSpacing joins the base, and
	 * annexes that would crowd each other become one.
	 * @param OutCore What the base ring encloses.
	 * @param OutAnnexes What each annex encloses, largest first, at most M_MaxAnnexes.
	 */
	void SplitCoreAndAnnexes(const ASkirmishEnemyController& Controller, const FSkirmishWallFootprints& Footprints,
	                         FSkirmishWallContain& OutCore, TArray<FSkirmishWallContain>& OutAnnexes) const;

	/** @return Whether an annex that would crowd the base ring was moved into the core (the base ring then grows). */
	bool AbsorbCrowdingAnnex(const ASkirmishEnemyController& Controller, FSkirmishWallContain& InOutCore,
	                         TArray<FSkirmishWallContain>& InOutAnnexes) const;

	/** @return Whether two annexes that would crowd each other were made one. */
	bool MergeCrowdedAnnexPair(const ASkirmishEnemyController& Controller, const FSkirmishWallContain& Core,
	                           TArray<FSkirmishWallContain>& InOutAnnexes) const;

	/** @return The bounds of the base ring's inner faces once it encloses Core: as it stands grown, or as planned. */
	FBox2D GetPlannedBaseRect(const ASkirmishEnemyController& Controller, const FSkirmishWallContain& Core) const;

	/** @return The bounds of the inner faces of the annex around Contain: the existing annex there grown, or a new one. */
	FBox2D GetPlannedAnnexRect(const FSkirmishWallContain& Contain, const FVector2D& BaseCentre) const;

	/** @return The existing annex whose inner rectangle meets the box (with the annex margin), or INDEX_NONE. */
	int32 FindAnnexFor(const FBox2D& Box) const;

	/** @brief Plans, grows and sells the annexes so there is one around each box (once the base ring stands planned). */
	void ThinkAnnexRings(const TArray<FSkirmishWallContain>& AnnexGroups);

	/** @return The AI's deployed HQ nomadic near its home, or null while it is packed up or gone. */
	const AActor* FindDeployedHQ(const ASkirmishEnemyController& Controller) const;
	FVector2D GetEnemyDirection(const ASkirmishEnemyController& Controller) const;

	/**
	 * @brief Plans a ring around the boxes and its pieces, then settles gates and walls on open ground.
	 * @param State The ring to plan (base, keep or annex).
	 * @param FrontDirection World direction the front faces: toward the enemy, or for an annex its field or the base
	 * ring.
	 * @param Contain What it must enclose.
	 * @param Style Base ring, keep or annex.
	 * @param Margin Clear ground inside the inner face.
	 * @return How much of the planned ring stands on blocked ground, weighted (a gate counts more than a straight).
	 */
	int32 PlanFirstRing(FSkirmishWallRingState& State, const FVector2D& FrontDirection, const FSkirmishWallContain& Contain,
	                    ESkirmishWallRingStyle Style, float Margin);
	void GrowRingIfNeeded(FSkirmishWallRingState& State, const FSkirmishWallContain& Contain, float Margin);
	void ClearRing(FSkirmishWallRingState& State, const TCHAR* Reason);

	/**
	 * @brief Settles the ring: puts its unbuilt gates where the ground and the lanes through them are clear, then moves
	 * blocked walls out one cell while that leaves less on blocked ground and sells nothing already started (up to a
	 * cap of cells per ring in the match; a move that frees nothing is undone).
	 * @return How much of the ring is left on blocked ground, weighted as CountBlockedPieces.
	 */
	int32 ImproveOutline(FSkirmishWallRingState& State);

	/** @return Whether the box's buildings were given up for an annex before and have not spread since. */
	bool GetIsSkippedAnnex(const FBox2D& Box) const;

	/**
	 * @return How much of the ring's current layout stands on blocked ground, weighted: a gate counts as several
	 * straights, the giant gate as many more.
	 */
	int32 CountBlockedPieces(FSkirmishWallRingState& State, FSkirmishWallSiteCache& Cache);

	/** @return Whether the piece can stand where it is planned (ResolveSite), remembered in the cache. */
	bool GetIsSiteBuildable(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Plan, FSkirmishWallSiteCache& Cache);

	/**
	 * @brief Cuts each straight that cannot stand into halves, and a half that cannot either into quarters, so the
	 * clear ground of the slot is walled and only the part on the crater, crystal or ruin stays open.
	 * @param Layout The ring's layout of whole pieces.
	 * @return The layout with blocked straights replaced by their parts (a slot with no clear part keeps its straight).
	 */
	TArray<FSkirmishWallPiecePlan> SplitBlockedStraights(FSkirmishWallRingState& State, const TArray<FSkirmishWallPiecePlan>& Layout,
	                                                     FSkirmishWallSiteCache& Cache);

	/** @brief Adds the parts of one blocked straight's slot (see SplitBlockedStraights); false if none can stand. */
	bool AddStraightParts(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Straight, FSkirmishWallSiteCache& Cache,
	                      TArray<FSkirmishWallPiecePlan>& OutLayout);

	/**
	 * @brief Adds the cells outside a blocked wall piece (up to WallBlockedMoveDepth deep, the first that helps) if that
	 * leaves less blocked and sells at most WallMaxSoldForBlockedMove started pieces, else leaves the ring as it was.
	 * @param Edge The blocked piece's plan (its lattice edge).
	 * @param InOutBlocked The blocked weight before; the weight after a move.
	 * @return Whether cells were added.
	 */
	bool TryAddCellForBlocked(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Edge, FSkirmishWallSiteCache& Cache,
	                          int32& InOutBlocked);

	/** @return How many pieces that are being built or stand the layout leaves out (they would be sold). */
	static int32 CountDroppedStartedPieces(const FSkirmishWallRingState& State, const TArray<FSkirmishWallPiecePlan>& Layout);

	/** @brief Every ring with a blocked piece is settled again now and then (ImproveOutline): its walls move out. */
	void ReviewBlockedRings(float Now);

	/**
	 * @brief Picks where the ring's gates stand. Started gates stay. Each other gate goes to the open slot nearest the
	 * point it is wanted at (where the way toward the enemy, the other directions or a harvested field leaves the ring),
	 * weighed against blocked ground and blocked lanes; never over a started wall piece, never next to another gate.
	 */
	void ChooseGates(FSkirmishWallRingState& State, FSkirmishWallSiteCache& Cache);

	/** @return The points the ring's gates are wanted at, the giant gate first (see ChooseGates). */
	TArray<TPair<FVector2D, bool>> GetGateTargets(const FSkirmishWallRingState& State,
	                                              const TArray<FSkirmishWallHarvestCrossing>& Crossings) const;

	/**
	 * @return Where the ways from the drop-offs inside the ring (refinery, HQ; else its middle) to the radixite and
	 * metal fields near it leave it: a gate there gives the harvesters a short way out.
	 */
	TArray<FSkirmishWallHarvestCrossing> FindHarvestCrossings(const FSkirmishWallRingState& State) const;

	/** @return World XY of every radixite and metal field on the map that still holds resources. */
	TArray<FVector2D> GetHarvestFieldPoints() const;

	/**
	 * @return The way a new annex's front gate faces: toward the nearest harvested field just outside it, else toward
	 * the base ring.
	 * @param Box The annex's buildings, world XY.
	 */
	FVector2D GetAnnexFrontDirection(const FBox2D& Box) const;

	/** @return The cost of a gate standing here: blocked ground and blocked lanes, from the cache when probed before. */
	double GetGateSiteCost(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Gate, FSkirmishWallSiteCache& Cache);

	/** @brief Replaces the plan: keeps pieces that stay put, sells the ones that leave, adds the new ones. */
	void ApplyLayout(FSkirmishWallRingState& State, const TArray<FSkirmishWallPiecePlan>& Layout);
	void SellPiece(FSkirmishWallPieceState& Piece, const TCHAR* Reason);
	void UpdateSales();
	void UpdateConstruction(FSkirmishWallRingState& State, float Now);

	/** @brief Logs each standing gate the first time it opens for a unit (SKIRMISH_WALL_GATE_OPENED). */
	static void NoteGateOpenings(FSkirmishWallRingState& State);

	/** @brief Puts up a gate whose build time is over (gates have no construction stage): for the AI's player, its
	 * units let through. */
	void FinishGate(FSkirmishWallRingState& State, FSkirmishWallPieceState& Piece, float Now);

	/** @brief Starts what the points and free build slots allow: the keep's pieces before the base ring's. */
	void StartPlannedPieces(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now);

	/** @return Whether the ring's pieces may be built yet (its building count reached). */
	bool GetMayBuild(const FSkirmishWallRingState& State, const ASkirmishEnemyController& Controller) const;
	bool TryStartPiece(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
	                   FSkirmishWallRingState& State, FSkirmishWallPieceState& Piece, float Now);

	/**
	 * @brief Pays for a gate and starts its build time; FinishGate puts it up. Clears the wreck of a gate lost there.
	 * @param Units Its cost in wall units (quarter points).
	 * @param Seconds Its build time.
	 * @return Whether the points were there.
	 */
	bool StartGate(FSkirmishWallRingState& State, FSkirmishWallPieceState& Piece, UEnemyStrategicAIComponent& Economy,
	               int32 Units, float Seconds, float Now);

	/** @return The building points still to spend on a piece of this many wall units after the wall credit. */
	int32 GetPointsNeededFor(int32 Units) const;

	/** @return Whether the piece was paid: whole points spent as needed, the change kept as wall credit. */
	bool TrySpendWallUnits(UEnemyStrategicAIComponent& Economy, int32 Units);

	/** @brief Gives wall units back: whole points return to the AI's pool, the rest stays as wall credit. */
	void RefundWallUnits(UEnemyStrategicAIComponent* Economy, int32 Units);

	/**
	 * @brief Finds the ground the piece stands on and what stands in its way.
	 * @param State The piece's ring.
	 * @param Piece The planned piece.
	 * @param OutGroundZ Height to stand the piece at: the ring's common height where the ground allows.
	 * @param OutBlocker Set to what blocks it.
	 * @return Whether the piece can be built.
	 */
	bool ResolveSite(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Piece, float& OutGroundZ,
	                 FString& OutBlocker);

	/** @return False where a sample finds no ground; else the lowest and highest ground under the piece. */
	bool SampleGround(const FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Piece, float& OutLowest,
	                  float& OutHighest) const;

	/** @brief Picks the height a ring stands at from the ground under all its pieces. */
	void SetRingGroundZ(FSkirmishWallRingState& State, const TArray<FSkirmishWallPiecePlan>& Layout);

	/** @return Whether a pit, bunker, prop or deposit stands in the piece's footprint; OutBlocker names it. */
	bool FindBlockingActor(const FSkirmishWallPiecePlan& Piece, float GroundZ, FString& OutBlocker) const;

	/** @return Whether a building, prop, ruin or deposit too big to give way stands in the box; OutBlocker names it. */
	bool FindBlockerInBox(const FSkirmishWallBox& Box, float GroundZ, FString& OutBlocker) const;

	/**
	 * @return Whether a large map mesh without collision (a ruin heap, a facade drawn as instances) stands in the box,
	 * which the overlap probe cannot see; OutBlocker names it.
	 */
	bool FindVisualBlockerInBox(const FSkirmishWallBox& Box, float GroundZ, FString& OutBlocker) const;

	/**
	 * @return Whether a crater, radixite pool or deposit lies under the box (with a clearance). Those are hollows and low
	 * mounds the overlap probe passes over, and small crystals would give way: a wall must never clip into them.
	 */
	bool FindKeepOutInBox(const FSkirmishWallBox& Box, FString& OutBlocker) const;

	/**
	 * @brief Gathers once the world boxes of the map's large meshes without collision around home (static map), and
	 * the keep-out zones (craters, radixite pools, deposits).
	 */
	void CacheVisualBlockers();

	/** @brief Adds the ground under a crater, pool or deposit (its visible meshes from above) to M_KeepOutZones. */
	void AddKeepOutZone(const AActor& Actor);

	/** @brief Reads the playable square (the FOW manager's map, as the camera bounds use it) into M_PlayableArea. */
	void CachePlayableArea();

	/** @return Whether a corner of the box lies outside the playable square; OutBlocker names the reason. */
	bool FindOutsidePlayableArea(const FSkirmishWallBox& Box, FString& OutBlocker) const;

	struct FWallVisualBlocker
	{
		FBox Bounds;
		FString Name;
	};
	TArray<FWallVisualBlocker> M_VisualBlockers;

	// Ground no wall piece may cover, at any height: one box per visible mesh of a crater, pool or deposit, seen from
	// above. Cached once per match: craters made later and depleted deposits are not updated.
	struct FWallKeepOutZone
	{
		FVector2D Centre = FVector2D::ZeroVector;
		FVector2D HalfExtent = FVector2D::ZeroVector;
		FString Name;
	};
	TArray<FWallKeepOutZone> M_KeepOutZones;
	TOptional<FBox2D> M_CoopMuster;
	bool bM_HasCachedVisualBlockers = false;

	// The square the camera and the fog of war cover: no wall piece stands past it. Unset on a map without a FOW
	// manager, where nothing limits the walls.
	TOptional<FBox2D> M_PlayableArea;

	void LogPlan(const FSkirmishWallRingState& State, const TCHAR* Reason) const;

	// The outer ring around all base buildings, and the annexes around groups apart from it. Off: the AI walls only the
	// keep around its HQ (the outer ring looked untidy and left long gaps).
	UPROPERTY(EditAnywhere, Category="Skirmish Walls")
	bool bM_BuildBaseRing = false;

	// Base buildings the construction component finished before the base ring is planned.
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	int32 M_MinBuildingsBeforeRing = 4;

	// Base buildings finished before the keep's pieces are built (its plan stands from the start to reserve the ground).
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	int32 M_MinBuildingsBeforeKeep = 2;

	// Clear ground between the outermost building (or exit lane) and the base ring's inner face.
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	float M_InnerMargin = 800.f;

	// Clear ground between the buildings an annex encloses and its inner face.
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	float M_AnnexMargin = 800.f;

	// Buildings closer together than this (footprint to footprint) stand in one group, inside one ring.
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	float M_GroupJoinGap = 3000.f;

	// Two rings keep at least this much between their inner faces (room for both walls and a lane); an annex that
	// would come closer to the base ring joins it, two annexes that would become one.
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	float M_RingSpacing = 1500.f;

	// Groups of buildings apart from the base that get their own ring; the largest first.
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	int32 M_MaxAnnexes = 4;

	// Clear ground between the HQ (and the lane its units leave by) and the keep's inner face.
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="0"))
	float M_KeepMargin = 900.f;

	// Pieces under construction at the same time, all rings together (raised from 3 on the owner's ask, 2026-12-13).
	UPROPERTY(EditAnywhere, Category="Skirmish Walls", meta=(ClampMin="1"))
	int32 M_ParallelPieces = 6;

	// Wall units (quarter building points) paid but not yet used: one point pays for two straights, so the change
	// waits here for the next piece. Below one point after every purchase or refund.
	int32 M_WallCredit = 0;

	FSkirmishWallRingState M_Base;
	FSkirmishWallRingState M_Keep;
	TArray<FSkirmishWallRingState> M_Annexes;
	// Numbers the annexes for their names; never reused in a match.
	int32 M_NextAnnexId = 0;
	// Building groups whose annex would have stood too much on blocked ground (canal, ruins): left open.
	TArray<FBox2D> M_SkippedAnnexBoxes;
	// Pieces sold off the plan that still hold a squad: they go once it is out.
	TArray<FSkirmishWallPieceState> M_Selling;
	FSkirmishWallStats M_Stats;
	FTimerHandle M_ThinkTimer;
	float M_NextReplanTime = 0.f;
	// Game time of the next look for a turret to upgrade to a wall gun platform (TryUpgradeToPlatform).
	float M_NextPlatformUpgradeTime = 0.f;
};
