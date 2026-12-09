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
	// A pit stood on the slot at some time: only then can the slot be waiting to come free again.
	bool bHadPit = false;
	// When the slot was first seen without a living pit and not yet free again; negative while its pit lives.
	// Mutable: the planner's const queries note it.
	mutable double PitSeenDeadSeconds = -1.0;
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
	float DugMetres = 0.f;
	float NextDigTime = 0.f;
	float NextReplanTime = 0.f;
	// A site whose threats give no approach is reported once, not on every think.
	bool bHasReportedNoApproach = false;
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
	/** @return The yaw (degrees) where the approach from the threat crosses the radius; unset when it never does. */
	TOptional<float> FindApproachYaw(const FSkirmishDefenseSite& Site, const FVector& Threat, TArray<FVector>& OutRoad) const;
	/** @return Whether a line was added on this side of the approach. */
	bool TryAddLine(FSkirmishDefenseSite& Site, float ApproachYaw, float Side, const FKeepOut& KeepOut) const;
	bool GetIsPitZoneUsable(const FSkirmishDefenseSite& Site, const FVector2D& PitCentre, const FKeepOut& KeepOut) const;
	void TryDigNextLine(FSkirmishDefenseSite& Site, const FKeepOut& KeepOut, float Now);
	FSocketPose GetTrenchPortPose(EBuildingExpansionType Type, UClass* PitClass) const;

	TArray<FSkirmishDefenseSite> M_Sites;
	// Read once per pit class from its mesh: where its TrenchPort_ socket is, in the pit's own frame.
	mutable TMap<TWeakObjectPtr<UClass>, FSocketPose> M_SocketPoses;
	TArray<TWeakObjectPtr<ABuildingExpansion>> M_OwnBuildings;
	FTimerHandle M_ThinkTimer;
	float M_FirstThinkTime = -1.f;
};
