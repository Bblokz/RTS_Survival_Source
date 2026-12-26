// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailPaths.h"
#include "ShieldRailTypes.h"
#include "ShieldRailPassing.h"

class UShieldRailSettings;
struct FShieldRailBaseResult;

/** @brief A platform of the base with the height of its top. */
struct FShieldRailPlatform
{
	FShieldRailRegion Region;
	double TopHeight = 0.0;
};

/** @brief One repairable section of a track. */
struct FShieldRailSectionId
{
	int32 TrackId = INDEX_NONE;
	int32 SectionIndex = INDEX_NONE;

	bool operator==(const FShieldRailSectionId& Other) const = default;
	friend uint32 GetTypeHash(const FShieldRailSectionId& Id)
	{
		return HashCombine(::GetTypeHash(Id.TrackId), ::GetTypeHash(Id.SectionIndex));
	}
};

/** @brief A cut that its owner can have repaired. */
struct FShieldRailCut
{
	FShieldRailSectionId Section;
	FVector Location = FVector::ZeroVector;
	double SecondsSinceHit = 0.0;
	bool bIsBeingRepaired = false;
};

/** @brief A region that is tried: everything a preview needs, and what a purchase puts in place. */
struct FShieldRailPurchase
{
	EShieldRailRefusal Refusal = EShieldRailRefusal::None;
	FShieldRailPlatform Platform;
	FShieldRailNetwork Network;
	double NewTrackLength = 0.0;
	int32 LoopSideCount = 0;
	// How many ways its link can go, as far as was looked; zero without a link.
	int32 RouteCount = 0;
	// Of the base it was planned on; a base that changed since needs a new plan.
	int32 Revision = INDEX_NONE;

	bool GetIsAllowed() const { return Refusal == EShieldRailRefusal::None; }
};

/** @brief What the buyer wants of a region's link. */
struct FShieldRailPlanOptions
{
	int32 RouteIndex = 0;
	// One is quick, for while the mouse moves.
	int32 WantedRouteCount = 1;
	// In centimetres; zero is without a limit.
	double LargestNewTrackLength = 0.0;
};

/** @brief A region that would be taken away, with the track that serves it alone. */
struct FShieldRailRemoval
{
	bool bIsPossible = false;
	int32 RegionId = INDEX_NONE;
	FShieldRailNetwork Network;
	// Regions that would lose their last route to the HQ.
	TArray<int32> CutOffRegions;
	int32 Revision = INDEX_NONE;
};

/** @brief An explosion near track. */
struct FShieldRailBlast
{
	FVector2D Location = FVector2D::ZeroVector;
	double Radius = 0.0;
	double Damage = 0.0;
};

/** @brief What changed while time passed or something hit the track. */
struct FShieldRailChanges
{
	TArray<FShieldRailSectionId> Cut;
	TArray<FShieldRailSectionId> Repaired;
	bool bHasLaidTrack = false;

	bool GetHasAny() const { return bHasLaidTrack || not Cut.IsEmpty() || not Repaired.IsEmpty(); }
};

/**
 * @brief The rail base of one player as plain data: platforms, track, damage and repairs, and which regions have supply.
 * It knows nothing about the world, the AI or prices being paid, so that the AI, a player and the tests all use it alike.
 */
class FShieldRailBaseState
{
public:
	const TArray<FShieldRailPlatform>& GetPlatforms() const { return M_Platforms; }
	const FShieldRailNetwork& GetNetwork() const { return M_Network; }
	const FShieldRailPlatform* FindPlatform(int32 RegionId) const;
	const FShieldRailPlatform* FindHQ() const;
	TArray<FShieldRailRegion> GetRegions() const;
	/** Counts up with every change of the platforms or the course of the track, but not with cuts. */
	int32 GetRevision() const { return M_Revision; }
	/** Counts up whenever a car may have to take another way: new track, cuts and repairs. */
	int32 GetTravelRevision() const { return M_TravelRevision; }
	int32 GetNextRegionId() const { return M_NextRegionId; }

	/** Starts the base over with the HQ alone. */
	void SetHeadquarters(const FShieldRailPlatform& Platform);

	/**
	 * @brief Tries a region without changing anything.
	 * @param Platform The new platform, with GetNextRegionId as its id.
	 * @param Terrain Ground and blocked areas; the platforms are added here.
	 * @param Options Which way its link goes and how long it may be.
	 */
	FShieldRailPurchase PlanRegion(
		const FShieldRailPlatform& Platform, const FShieldRailTerrain& Terrain,
		const FShieldRailPlanOptions& Options = FShieldRailPlanOptions()) const;
	/** @return False when the base changed since the plan was made. */
	bool Commit(const FShieldRailPurchase& Purchase);
	/**
	 * @brief Takes a region away with the track that served it alone.
	 * @return False, with nothing changed, for the HQ and when another region would lose its route.
	 */
	bool RemoveRegion(int32 RegionId, const FShieldRailTerrain& Terrain);
	/** @brief Works out what is left without a region; nothing changes. Never possible for the HQ. */
	FShieldRailRemoval PlanRemoval(int32 RegionId, const FShieldRailTerrain& Terrain) const;
	/** @return False when the base changed since the plan was made. Regions that it cuts off stay, without supply. */
	bool CommitRemoval(const FShieldRailRemoval& Removal);
	/** @return How many routes without shared track a region has to the HQ: none, one, or two for two and more. */
	int32 GetRouteCount(int32 RegionId) const;
	/** @return The region at a point; none beside the platforms. */
	int32 FindRegionAt(const FVector2D& Point) const;
	/** @brief Tries track that a player drags; TrackPlan.Network is what CommitTrack puts in place. */
	FShieldRailTrackPlan PlanTrack(
		const TArray<FVector2D>& Points, const FShieldRailTerrain& Terrain, double SnapDistance) const;
	/** Plans a passing bay or a siding; put it in place with CommitTrack. */
	FShieldRailTrackPlan PlanPassing(
		const FShieldRailPassingRequest& Request, const FShieldRailTerrain& Terrain) const;
	bool CommitTrack(const FShieldRailTrackPlan& TrackPlan, int32 PlanRevision);

	/** @return The ground with the tops of the platforms, which track set in them lies on. */
	FShieldRailTerrain GetTerrainWithPlatforms(
		const FShieldRailTerrain& Terrain, const FShieldRailPlatform* ExtraPlatform = nullptr) const;

	/**
	 * @brief The HQ is gone: the track round it goes with it for good. Without an HQ nothing has supply and nothing can be
	 * repaired or joined any more.
	 * @param Reach How far from the edge of its platform track is destroyed; the exit goes as a whole.
	 */
	FShieldRailChanges LoseHeadquarters(double Reach);
	bool GetIsHQLost() const { return bM_IsHQLost; }

	/** Lays queued track and finishes repairs. */
	FShieldRailChanges Advance(double Seconds, const UShieldRailSettings& Settings);
	FShieldRailChanges ApplyBlast(const FShieldRailBlast& Blast, const UShieldRailSettings& Settings);

	TArray<FShieldRailCut> GetCuts() const;
	/** @return Whether the repair started; not while it is under fire, or when it is not cut. */
	bool StartRepair(const FShieldRailSectionId& Section, const UShieldRailSettings& Settings);
	/** @return The cut nearest to a point within a reach, for a click. */
	TOptional<FShieldRailSectionId> FindCutNear(const FVector2D& Point, double Reach) const;
	/** @return The cuts that have to be repaired to give a region supply again, the fewest that do; empty when it has it. */
	TArray<FShieldRailSectionId> GetCutsOnRouteToHQ(int32 RegionId) const;

	bool GetHasSupply(int32 RegionId, const UShieldRailSettings& Settings) const;
	double GetBuiltTrackLength() const;
	/** @return Whether a box lies on a platform or on track, built or planned. */
	bool GetIsReserved(const FShieldRailObstacle& Area, double Clearance) const;
	FVector GetSectionLocation(const FShieldRailSectionId& Section) const;

	/** Puts a copy of another machine's base in place. */
	void Restore(TArray<FShieldRailPlatform> Platforms, FShieldRailNetwork Network);

private:
	struct FSectionDamage
	{
		double Damage = 0.0;
		double SecondsSinceHit = 0.0;
		// Below zero while nobody repairs it.
		double RepairSecondsLeft = -1.0;
	};

	TArray<FShieldRailPlatform> M_Platforms;
	FShieldRailNetwork M_Network;
	TMap<FShieldRailSectionId, FSectionDamage> M_Damage;
	// Track of the network that still has to be laid, in order.
	TArray<int32> M_TrackQueue;
	double M_LaidLength = 0.0;
	int32 M_NextRegionId = 1;
	int32 M_Revision = 0;
	int32 M_TravelRevision = 0;
	bool bM_IsHQLost = false;

	void SetNetwork(const FShieldRailNetwork& Network);
	/** @return Whether a gun would be without the track for its ammunition car: a new one, or one that has it now. */
	/** @return Whether no car could drive into the dead end of the new region, with all of the track built. */
	bool GetIsOutOfReach(const FShieldRailRegion& Region, const FShieldRailNetwork& Changed) const;
	bool GetLosesSpur(const TArray<FShieldRailRegion>& Regions, const FShieldRailNetwork& Changed) const;
	/** Cuts made since a plan would be undone by its copy of the track. */
	void SetNetworkKeepingCuts(const FShieldRailNetwork& Network);
	bool GetIsCut(const FShieldRailSectionId& Section) const;
	bool GetHasCutAtRegion(int32 RegionId) const;
	bool LayTrack(double Metres);
	void HitTrack(const FShieldRailTrack& Track, const FShieldRailBlast& Blast, const UShieldRailSettings& Settings,
	              TArray<FShieldRailSectionId>& OutCut);
};
