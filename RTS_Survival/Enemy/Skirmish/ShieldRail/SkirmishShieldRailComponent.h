// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"

#include "SkirmishShieldRailComponent.generated.h"

class ABuildingExpansion;
class ASkirmishEnemyController;
class UEnemyStrategicAIComponent;
struct FShieldRailBuilding;
struct FShieldRailSite;

/** @brief What a building of the build order needs from its place, besides fitting in the rail base. */
struct FSkirmishRailSiteRequest
{
	EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(0);
	// The deposits a refinery may serve; empty for all other buildings.
	TArray<FVector2D> Fields;
	double LargestFieldDistance = 0.0;
	// Places that are kept for something else, such as the slots of the defense lines.
	TArray<FShieldRailObstacle> ReservedAreas;
};

/**
 * @brief Lets a Soviet skirmish AI build its base on rails (Director of Shield, Rails): it finds places for the build
 * order's buildings on the rail base of its player, pays for the track, and repairs cuts. It uses AShieldRailBase the way a
 * player's build menu will. Does nothing unless the controller plays with rails.
 *
 * USkirmishConstructionComponent keeps deciding what is built and when, checks every place with its own rules, and falls back
 * to a place without rails when this finds none, so that a cramped map never stops the build order.
 */
UCLASS()
class USkirmishShieldRailComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** @return The component of a controller that plays with rails; null for every other one. */
	static USkirmishShieldRailComponent* FindActive(const AActor* Controller);

	/**
	 * @brief Starts the rail base where the HQ comes. Call before the HQ is spawned.
	 * @param Location On the ground.
	 * @param PreferredYaw Which way it would face without rails.
	 * @return Which way it has to face, so that its exit track is not blocked.
	 */
	double PlaceHeadquarters(const FVector& Location, double PreferredYaw);

	/** @return How a building of this type stands on its region; null when it is built without one. */
	const FShieldRailBuilding* FindBuilding(EBuildingExpansionType Type) const;

	/**
	 * @brief Finds a place in the rail base and keeps its plan for CommitPlan.
	 * @param Request What is built.
	 * @param GetIsUsable Checks a place for the building's actor with the rules of the skirmish planner.
	 * @return Where the building goes; unset when nothing fits or when it has to look further at a later time, see
	 * GetIsSearching. Then no plan is kept.
	 */
	TOptional<FTransform> FindSite(
		const FSkirmishRailSiteRequest& Request, TFunctionRef<bool(const FTransform&)> GetIsUsable);
	/** @return Whether the last search stopped halfway to not hold up the game; ask again at the next think. */
	bool GetIsSearching(const EBuildingExpansionType Type) const { return M_Search.bIsUnfinished && M_Search.Type == Type; }
	/** @return What the track of the kept plan costs; zero without one. */
	int32 GetPlanSurcharge(EBuildingExpansionType Type) const;
	bool GetHasPlan(const EBuildingExpansionType Type) const { return M_Plan.IsSet() && M_Plan->Type == Type; }
	void DropPlan() { M_Plan.Reset(); }
	/** Lays the region of the kept plan under a building that was just started, if that plan was for it. */
	void CommitPlan(ABuildingExpansion& Building);

	/** @return Whether something that is not part of the rail base would stand on a platform or on track. */
	bool GetIsSiteReserved(const FTransform& Site, const FVector2D& HalfExtent) const;

	/**
	 * @brief Works out how much sooner a building is done because a crane helps. Ask at every update of its construction.
	 * @param Building Under construction.
	 * @param Now World time.
	 * @return Seconds of extra work since the last time it was asked; zero for buildings outside the rail base.
	 */
	float TakeCraneSeconds(const ABuildingExpansion& Building, float Now);

	AShieldRailBase* GetBase() const { return M_Base; }
	int32 GetRepairCount() const { return M_RepairCount; }
	int32 GetRailBuildingCount() const { return M_RailBuildingCount; }
	int32 GetFallbackCount() const { return M_FallbackCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	struct FScoredSite
	{
		double Cost = 0.0;
		int32 Index = INDEX_NONE;
	};

	/** @brief A search that goes on over several thinks. */
	struct FSearch
	{
		EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(0);
		bool bIsUnfinished = false;
		// The search starts again when the base has grown.
		int32 RegionCount = 0;
		// Where no track could be planned.
		TArray<FTransform> RefusedSites;
	};

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailBase> M_Base;

	FSearch M_Search;

	TOptional<FShieldRailBuildingPlan> M_Plan;
	FTimerHandle M_ThinkTimer;
	// By section, when the AI first saw the cut.
	TMap<FShieldRailSectionId, double> M_CutSeenAt;
	// The building that TakeCraneSeconds was last asked about, and when.
	TWeakObjectPtr<const AActor> M_CraneBuilding;
	float M_CraneAskedAt = 0.f;
	double M_GunCarDoneAt = -1.0;
	int32 M_RepairCount = 0;
	int32 M_RailBuildingCount = 0;
	int32 M_FallbackCount = 0;
	// Until when no place is looked for again, by building: a search over a crowded map takes a while.
	TMap<EBuildingExpansionType, double> M_NextSearchAt;

	const ASkirmishEnemyController* GetController() const;
	/** Goes on with the search for a building, or starts one. */
	void ContinueSearch(EBuildingExpansionType Type);
	bool GetWasRefused(const FTransform& Site) const;
	void StartBase();
	void Think();
	/** Buys gun cars one at a time, with points that nothing else waits for. */
	void ThinkGunCars(UEnemyStrategicAIComponent& Economy);
	/** Buys the bays on the plate of the HQ, one at a time after barracks and factory, with points that nothing else waits for. */
	void ThinkBays(UEnemyStrategicAIComponent& Economy);
	bool GetHasBarracksAndFactory() const;
	/** Lays a passing track where cars met without one, beside the links to islands. */
	void ThinkPassing(UEnemyStrategicAIComponent& Economy);
	void ThinkRepairs(UEnemyStrategicAIComponent& Economy);
	bool TryRepair(const FShieldRailSectionId& Section, UEnemyStrategicAIComponent& Economy);

	/** @return A place's cost by what is known without planning track; unset when it cannot be used at all. */
	TOptional<double> GetSiteCost(const FShieldRailSite& Site, const FSkirmishRailSiteRequest& Request) const;
	TArray<FScoredSite> GetSitesByCost(
		const TArray<FShieldRailSite>& Sites, const FSkirmishRailSiteRequest& Request) const;
	TOptional<FTransform> KeepPlan(const FShieldRailBuildingPlan& Plan, int32 PlanCount, double StartSeconds);
};
