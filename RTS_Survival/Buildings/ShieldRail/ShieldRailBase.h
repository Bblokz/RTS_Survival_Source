// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailBaseState.h"

#include "ShieldRailBase.generated.h"

class AShieldRailBase;
class AShieldRailPlateActor;
class AShieldRailTrackActor;
class AShieldRailShed;
class FShieldRailGround;
class UShieldRailCartComponent;
class UShieldRailNetComponent;
class UShieldRailPathLinesComponent;
class UShieldRailPieceSet;
class UShieldRailSettings;
class UShieldRailTrafficComponent;
enum class EBuildingExpansionType : uint8;
enum class ERTSDamageType : uint8;
enum class ERTSResourceType : uint8;
struct FShieldRailBuilding;

/** @brief A building that stands, or stood, on a region. */
USTRUCT()
struct FShieldRailTenant
{
	GENERATED_BODY()

	int32 RegionId = INDEX_NONE;
	EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(0);
	FTransform Site = FTransform::Identity;
	TWeakObjectPtr<AActor> Building;
};

/** @brief A building with its region, tried at one place. */
struct FShieldRailBuildingPlan
{
	FShieldRailPurchase Purchase;
	EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(0);
	// For the building actor.
	FTransform Site = FTransform::Identity;
	// An empty region that the same kind of building stood on: nothing is bought but the building.
	bool bIsRebuild = false;

	bool GetIsAllowed() const { return bIsRebuild || Purchase.GetIsAllowed(); }
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnShieldRailBaseChanged, AShieldRailBase& /*Base*/);

/**
 * @brief The rail base of one player in the world, on the machine that runs the game: the AI and the player's build menu use
 * the same calls. The rules are in FShieldRailBaseState; this actor feeds it the map and shows what comes out.
 *
 * To place something: BeginPlanning once, PlanBuilding or PlanTrack for every place that is tried, then CommitBuilding with
 * the building that was spawned. Paying is up to the caller, with the costs below.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldRailBase : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailBase();

	static AShieldRailBase* FindForPlayer(const UWorld* World, int32 Player);
	static AShieldRailBase* FindOrSpawnForPlayer(UWorld& World, int32 Player);
	/** For the guest of a co-op match: a base that only shows what the host sends. */
	static AShieldRailBase* NetCopy_FindOrSpawnForPlayer(UWorld& World, int32 Player);
	void NetCopy_Show(TArray<FShieldRailPlatform> Platforms, FShieldRailNetwork Network);
	UShieldRailNetComponent* GetNet() const { return M_Net; }

	/**
	 * @brief Tells every rail base about an explosion that deals area damage. Called before the damage is worked out.
	 * @param Causer Who or what exploded.
	 * @param Epicentre Where.
	 * @param Radius How far it reaches.
	 * @param Damage Full damage, at the epicentre.
	 * @param DamageType Fire and radiation do not hurt track.
	 * @param AttackingPlayer INDEX_NONE when it is not known; then everybody's track is hurt.
	 */
	static void NotifyExplosion(
		const AActor& Causer, const FVector& Epicentre, float Radius, float Damage, ERTSDamageType DamageType,
		int32 AttackingPlayer);

	int32 GetOwningPlayer() const { return M_Player; }
	/** @return The cranes and gun cars of this base. */
	UShieldRailTrafficComponent* GetTraffic() const { return M_Traffic; }
	/** @return The drop-off carts of this base. */
	UShieldRailCartComponent* GetCarts() const { return M_Carts; }
	const FShieldRailBaseState& GetState() const { return M_State; }
	/** @return What stands on the HQ's platform; the cars come out of it. */
	const AShieldRailShed* GetShed() const { return M_Shed; }
	FOnShieldRailBaseChanged OnChanged;

	/**
	 * @brief Finds which way an HQ can face so that its exit track gets out. Needs a headquarters set at about that place.
	 * @param Location Where the HQ comes.
	 * @param PreferredYaw Taken when the ground on that side is free.
	 * @return One of the four sides, square to the preferred one.
	 */
	double FindExitYaw(const FVector& Location, double PreferredYaw);
	/** Starts the base with the place where the HQ stands. */
	void SetHeadquarters(const FVector& Location, double YawDegrees);
	bool GetHasHeadquarters() const { return M_State.FindHQ() != nullptr; }

	/**
	 * @brief Looks once at what stands on the map; every plan until the next call uses that.
	 * @param ExtraBlockedAreas What else has to stay free, such as places that are planned for something.
	 * @param IgnoredActors The building that is held for placement, for example.
	 * @param PointsOfInterest Places far from the base where something will be tried.
	 */
	void BeginPlanning(
		const TArray<FShieldRailObstacle>& ExtraBlockedAreas = {}, const TArray<const AActor*>& IgnoredActors = {},
		const TArray<FVector2D>& PointsOfInterest = {});
	/** @return Whether a region can lie there by ground and obstacles alone; much cheaper than a plan. */
	bool GetIsGroundFree(const FShieldRailRegion& Region) const;
	/** @return For the log: how many regions are blocked or too steep, and what blocks most of them. */
	FString DescribeRefusedGround(const TArray<FShieldRailRegion>& Regions) const;
	/** @return How much the ground under a region goes up and down. */
	double GetUnevenness(const FShieldRailRegion& Region) const;
	FShieldRailBuildingPlan PlanBuilding(
		const FShieldRailBuilding& Building, const FVector2D& ActorLocation, double ActorYawDegrees,
		const FShieldRailPlanOptions& Options = FShieldRailPlanOptions()) const;
	/** @brief Puts a plate without a building in place, planned with ShieldRailBuildings::GetEmptyPlate. */
	bool CommitPlate(const FShieldRailBuildingPlan& Plan);
	/** @return A plan for the empty region of a lost building of this kind; not allowed when there is none. */
	FShieldRailBuildingPlan PlanRebuild(EBuildingExpansionType Type) const;
	/** Puts the region and its track in place. The building may still be under construction. */
	bool CommitBuilding(const FShieldRailBuildingPlan& Plan, AActor& Building);
	FShieldRailTrackPlan PlanTrack(const TArray<FVector2D>& Points, double SnapDistance) const;
	/** Plans a passing bay or a siding, which CommitTrack puts in place. */
	FShieldRailTrackPlan PlanPassing(const FShieldRailPassingRequest& Request) const;
	bool CommitTrack(const FShieldRailTrackPlan& TrackPlan, int32 PlanRevision);

	/** Shows the base as it will be: the new platform and its track. A refused plan shows the base as it is. */
	void ShowBuildingPlan(const FShieldRailBuildingPlan& Plan);
	void ShowTrackPlan(const FShieldRailTrackPlan& TrackPlan);
	void HidePlan();

	// What new track costs, on top of the building.
	static int32 GetSurchargeInBuildingPoints(double NewTrackLength);
	/** @return For a player, by resource; empty when it is free. */
	static TMap<ERTSResourceType, int32> GetTrackCosts(double NewTrackLength, bool bIsHandLaid);

	/** @return Whether the repair started. Pay for it first, and only when GetCanRepair says so. */
	bool StartRepair(const FShieldRailSectionId& Section);
	bool GetCanRepair(const FShieldRailSectionId& Section) const;
	/** @return The cuts that have to be repaired to switch a region on again, without those already being repaired. */
	TArray<FShieldRailSectionId> GetRepairsOfRoute(int32 RegionId) const;
	/** @return The height of the ground as the last planning found it. */
	double GetGroundHeight(const FVector2D& Point) const { return M_Terrain.GetGroundHeight(Point); }
	FShieldRailRemoval PlanRemoval(int32 RegionId) const { return M_State.PlanRemoval(RegionId, M_Terrain); }
	/** Takes a platform away; its building has to be gone. A refund is up to the caller. */
	bool CommitRemoval(const FShieldRailRemoval& Removal);
	/** Takes an empty platform away; not while a building stands on it. A refund is up to the caller. */
	bool RemoveEmptyRegion(int32 RegionId);

	const TArray<FShieldRailTenant>& GetTenants() const { return M_Tenants; }
	const FShieldRailTenant* FindTenant(const AActor* Building) const;
	bool GetHasSupply(int32 RegionId) const;
	/** @return Whether a box on the ground lies on a platform or on track. */
	bool GetIsSiteReserved(const FTransform& Site, const FVector2D& HalfExtent, double Clearance) const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Rail base")
	TObjectPtr<UShieldRailTrafficComponent> M_Traffic;

	UPROPERTY(VisibleAnywhere, Category = "Rail base")
	TObjectPtr<UShieldRailCartComponent> M_Carts;

	UPROPERTY(VisibleAnywhere, Category = "Rail base")
	TObjectPtr<UShieldRailNetComponent> M_Net;

	UPROPERTY(VisibleAnywhere, Category = "Rail base")
	TObjectPtr<UShieldRailPathLinesComponent> M_PathLines;

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailTrackActor> M_TrackActor;

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailPlateActor> M_PlateActor;

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailShed> M_Shed;

	// Keeps the meshes loaded.
	UPROPERTY(Transient)
	TObjectPtr<UShieldRailPieceSet> M_PieceSet;

	UPROPERTY(Transient)
	TArray<FShieldRailTenant> M_Tenants;

	int32 M_Player = INDEX_NONE;
	FShieldRailBaseState M_State;
	TSharedPtr<FShieldRailGround> M_Ground;
	// As it was at the last BeginPlanning, without the platforms.
	FShieldRailTerrain M_Terrain;
	TArray<TWeakObjectPtr<const AActor>> M_IgnoredActors;
	mutable TSharedPtr<const FShieldRailWholeMap> M_WholeMap;
	mutable double M_WholeMapTime = 0.0;

	bool bM_IsPlanShown = false;

	/** @return How far the map goes and what stands on it; null on a map without fog of war. */
	TSharedPtr<const FShieldRailWholeMap> GetWholeMap() const;
	bool GetIsValidTrackActor() const;
	bool GetIsValidPlateActor() const;
	void SpawnViews();
	/** @param bCanKeepPlan Track was laid, cut or repaired: a shown plan stays until whoever shows it plans again. */
	void OnStateChanged(bool bCanKeepPlan = false);
	void ShowBase() const;
	void UpdateSupply();
	void ReportCuts(const FShieldRailChanges& Changes) const;
	/** Destroys the track round an HQ that was lost. */
	void CheckHeadquarters();
	/** @return Whether the ground there fits a level platform; sets the height of its top. */
	bool FindTopHeight(const FShieldRailRegion& Region, double& OutTopHeight) const;
};
