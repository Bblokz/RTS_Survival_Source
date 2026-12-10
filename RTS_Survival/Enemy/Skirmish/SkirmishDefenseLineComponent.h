#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "SkirmishDefenseLineComponent.generated.h"

class ABuildingExpansion;
class ARTSFieldTrench;
class ASkirmishEnemyController;
class UStaticMeshComponent;

/** One fire trench of a defense line; it starts at its pit slot, where a pit's TrenchPort_ socket goes later. */
struct FSkirmishDefenseLine
{
	// Ground-plane path: a spur straight in from the slot, then along the arc away from the approach.
	TArray<FVector2D> Path;
	// The way the line faces, out of the base; a pit on its slot must face about this way.
	FVector2D Outward = FVector2D::ZeroVector;
	// Where the slot's pit stands until the trench is laid and gives the exact spot; for reservations.
	FVector2D PlannedPitCentre = FVector2D::ZeroVector;
	TWeakObjectPtr<ARTSFieldTrench> Trench;
	TWeakObjectPtr<ABuildingExpansion> Pit;
	bool bDigAttempted = false;
	bool bPitJoined = false;
	// An outer line, planned because a construction crane stood.
	bool bCraneLine = false;
	// A pit stood on the slot at some time: only then can the slot be waiting to come free again.
	bool bHadPit = false;
	// When the slot was first seen without a living pit and not yet free again; negative while its pit lives.
	// Mutable: the planner's const queries note it.
	mutable double PitSeenDeadSeconds = -1.0;
};

/** The way an attack from a hostile start comes to a site: the attackers' own navmesh route, origin first. */
struct FSkirmishThreatRoute
{
	FVector Origin = FVector::ZeroVector;
	TArray<FVector> Points;
	// Shorter routes are the likelier attacks: 1 / length.
	float Weight = 0.f;
};

/** Where an attack route reaches a ring around a site, with the route itself. */
struct FSkirmishRouteEntry
{
	FVector Entry = FVector::ZeroVector;
	float Weight = 0.f;
	TArray<FVector> Points;
};

/** A base or expansion the AI fortifies, with its approaches and lines. */
struct FSkirmishDefenseSite
{
	FVector Centre = FVector::ZeroVector;
	bool bIsHome = false;
	bool bIsPlanned = false;
	float Radius = 0.f;
	// Yaws (degrees) where enemy approach paths cross the line radius; one line pair per approach.
	TArray<float> ApproachYaws;
	// The approach paths themselves: roads the lines leave open.
	TArray<TArray<FVector>> ApproachPaths;
	TArray<FSkirmishDefenseLine> Lines;
	// Approaches (by index into ApproachYaws) that already got their outer line pair from a standing crane.
	int32 CraneExtendedApproaches = 0;
	float DugMetres = 0.f;
	float NextDigTime = 0.f;
	float NextReplanTime = 0.f;
	// A site whose threats give no approach is reported once, not on every think.
	bool bHasReportedNoApproach = false;
	// Routes from every hostile start to the centre, heaviest first; traced from the first think on, refreshed.
	TArray<FSkirmishThreatRoute> Routes;
	float NextRouteTime = 0.f;
};

/** A free pit slot: where a pit of the asked type stands so its trench port meets the line's start cap. */
struct FSkirmishDefenseSlotSite
{
	FIntPoint SlotId = FIntPoint(INDEX_NONE, INDEX_NONE);
	FTransform Site;
	TWeakObjectPtr<ARTSFieldTrench> Trench;
};

/**
 * @brief Plans and digs the Soviet skirmish AI's defense lines and hands their pit slots to the construction planner.
 * Once a base's core (barracks, factory, refinery) or an expansion's refinery stands, the planner finds where enemies
 * would come in: navigation paths from the base towards known hostile structures and hostile start positions,
 * crossed with a ring outside the base's buildings. Each approach gets a pair of short fire trenches either side of
 * the road; each trench starts in a spur whose start cap is a pit slot. Lines keep clear of building footprints, exit
 * aprons, resource nodes, harvester lanes and the approach roads, and the base planner keeps its buildings off them.
 * The construction planner builds rear-port pits on free slots first, posed so the pit's TrenchPort_ socket lands on
 * the slot's start cap; once the pit stands, the trench takes the pit as its start anchor.
 * Lines and pits are capped per site, so the AI digs in without ringing its base in trench.
 * While a construction crane of the player stands, every site takes one more approach, each approach a second, outer
 * line pair further along the ring, and the trench cap grows (home 180 m, expansion 90 m); the crane's queue mans the
 * new slots. Trench already dug stays when the crane goes; no more is dug past the normal cap until a crane stands.
 */
UCLASS(ClassGroup=(Custom))
class RTS_SURVIVAL_API USkirmishDefenseLineComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/**
	 * @brief Lists the free slots a pit of this class can take: its TrenchPort_ socket on the slot's start cap and
	 * facing out of the base. Only the pose is worked out; the caller still checks the ground and clearance.
	 */
	void GetFreeSlotSites(EBuildingExpansionType Type, UClass* PitClass, TArray<FSkirmishDefenseSlotSite>& OutSlots) const;

	/**
	 * @brief Whether a pit of this class should wait instead of being built off the lines: a slot's pit just died and
	 * its wreck still holds the slot. A replacement queued in that moment went elsewhere and the line stayed empty.
	 * @param Type The pit's type.
	 * @param PitClass The pit's class; one without a trench port never waits.
	 * @return True for a short while after the death, until the wreck is gone and the slot is offered again.
	 */
	bool GetIsWaitingForDeadPitSlot(EBuildingExpansionType Type, UClass* PitClass) const;

	/**
	 * @return True for a short while after the pit on a line slot died: the next defense waits for that slot, so
	 * that no pit built elsewhere takes the room of the replacement.
	 */
	bool GetIsAnySlotComingFree() const;

	/** @brief The pit started on the slot; the slot is not offered again while it stands. */
	void ClaimSlot(const FIntPoint SlotId, ABuildingExpansion& Pit);

	/** @brief A finished pit on a slot takes over its line's trench start. */
	void OnDefenseFinished(ABuildingExpansion& Pit);

	/** @return Whether a building here would stand on a planned line, a trench or a pit slot. */
	bool GetIsSiteReserved(const FTransform& Site, const FVector2D& HalfExtent) const;

	/**
	 * @brief Where attacks on the site nearest the anchor come from, for defenses that face an approach.
	 * @param Anchor A base or outpost; only a site within the expansion separation counts.
	 * @return One point per approach, outside the line ring on the approach, most threatened first; empty while the
	 * site has no planned approach.
	 */
	TArray<FVector> GetApproachTargets(const FVector& Anchor) const;

	/**
	 * @brief Where the attack routes from hostile starts reach a ring around the site nearest the anchor.
	 * @param Anchor A base or outpost; only a site within the expansion separation counts.
	 * @param Radius The ring, from the site's centre.
	 * @return One entry per route, heaviest (shortest route) first; empty before routes are traced.
	 */
	TArray<FSkirmishRouteEntry> GetRouteEntries(const FVector& Anchor, float Radius) const;

	/** @return Whether a building here would stand on a known approach road, where the base's own units drive out. */
	bool GetIsOnApproachRoad(const FTransform& Site, const FVector2D& HalfExtent) const;

	/** @return Whether a finished construction crane of this player stood at the last think. */
	bool GetHasStandingCrane() const { return bM_HasStandingCrane; }

	const TArray<FSkirmishDefenseSite>& GetSites() const { return M_Sites; }
	int32 GetJoinedPitCount() const;
	float GetDugMetres() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	/** A building of this player as the lines see it: its footprint box and how much room it needs around it. */
	struct FBuildingFootprint
	{
		FTransform Transform;
		FBox2D LocalBox;
		float Clearance = 0.f;
		// Exit or dock side (+Y) kept clear this far beyond the box.
		float ApronLength = 0.f;
	};

	/** What the planner keeps trench off; a snapshot taken once per think. */
	struct FKeepOut
	{
		TArray<FBuildingFootprint> Buildings;
		TArray<FVector> ResourceNodes;
		// Refinery to resource node: harvesters drive these.
		TArray<TPair<FVector, FVector>> Lanes;
		TArray<TArray<FVector>> Roads;

		bool IsKeptOut(const FVector& Point) const;
	};

	struct FSocketPose
	{
		FVector2D Location = FVector2D::ZeroVector;
		float Yaw = 0.f;
		bool bIsValid = false;
	};

	void Think();
	bool GetCanPlan(const ASkirmishEnemyController& Controller) const;
	void UpdateSites(const ASkirmishEnemyController& Controller);
	bool GetIsSiteReady(const FSkirmishDefenseSite& Site) const;
	FKeepOut MakeKeepOut() const;
	void PlanApproaches(FSkirmishDefenseSite& Site, const ASkirmishEnemyController& Controller, const FKeepOut& KeepOut);
	float FindLineRadius(const FSkirmishDefenseSite& Site) const;
	TArray<FVector> GetThreatPoints(const ASkirmishEnemyController& Controller) const;
	/** @return The hostile starts (rival skirmish AIs, the human HQ): where attacks are launched from. */
	TArray<FVector> GetAttackOrigins(const ASkirmishEnemyController& Controller) const;
	void UpdateRoutes(FSkirmishDefenseSite& Site, const ASkirmishEnemyController& Controller);
	/** @return The yaw where the road (from the centre outward) crosses the line radius; trims the road to the ring. */
	TOptional<float> GetApproachYawOfRoad(const FSkirmishDefenseSite& Site, TArray<FVector>& InOutRoad) const;
	/** @return The yaw (degrees) where the approach from the threat crosses the radius; unset when it never does. */
	TOptional<float> FindApproachYaw(const FSkirmishDefenseSite& Site, const FVector& Threat, TArray<FVector>& OutRoad) const;
	/**
	 * @return Whether a line was added on this side of the approach.
	 * @param SlotLateralOffsets How far along the ring from the approach (cm) its slot may go, tried in order.
	 */
	bool TryAddLine(FSkirmishDefenseSite& Site, float ApproachYaw, float Side, const FKeepOut& KeepOut,
	                TConstArrayView<float> SlotLateralOffsets) const;
	/** @return Whether the path keeps clear of every planned line of every site. */
	bool GetIsPathClearOfLines(const TArray<FVector2D>& Path) const;
	/** @brief Gives every approach of the site without one its outer line pair; only while a crane stands. */
	void ExtendLinesForCrane(FSkirmishDefenseSite& Site, const FKeepOut& KeepOut);
	int32 GetMaxApproaches(const FSkirmishDefenseSite& Site) const;
	float GetMaxMetres(const FSkirmishDefenseSite& Site) const;
	bool GetIsPitZoneUsable(const FSkirmishDefenseSite& Site, const FVector2D& PitCentre, const FKeepOut& KeepOut) const;
	void TryDigNextLine(FSkirmishDefenseSite& Site, const FKeepOut& KeepOut, float Now);
	FSocketPose GetTrenchPortPose(EBuildingExpansionType Type, UClass* PitClass) const;

	TArray<FSkirmishDefenseSite> M_Sites;
	// Read once per pit class from its mesh: where its TrenchPort_ socket is, in the pit's own frame.
	mutable TMap<TWeakObjectPtr<UClass>, FSocketPose> M_SocketPoses;
	TArray<TWeakObjectPtr<ABuildingExpansion>> M_OwnBuildings;
	FTimerHandle M_ThinkTimer;
	float M_FirstThinkTime = -1.f;
	bool bM_HasStandingCrane = false;
};
