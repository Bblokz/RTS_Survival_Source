#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "TimerManager.h"
#include "StrikeDivisionSkirmishComponent.generated.h"

class ABuildingExpansion;
class ANomadicVehicle;
class ARTSFieldTrench;
class ASkirmishEnemyController;
class UGameResourceManager;
class UResourceComponent;
class UEnemyStrategicAIComponent;


UCLASS()
class RTS_SURVIVAL_API UStrikeDivisionSkirmishComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// The building points the Strike Division has at its first think.
	static constexpr int32 StartingBuildingPoints = 16;

	int32 GetProducedUnitCount() const { return ProducedUnitCount; }
	int32 GetMilitaryProducerCount() const { return DeployedMilitaryProducerCount; }
	int32 GetDeployedBuildingCount() const { return DeployedBuildingCount; }
	int32 GetExpansionCount() const { return ExpansionCount; }
	int32 GetManagedHarvesterCount() const { return ManagedHarvesterCount; }
	int32 GetHarvestTrainingPoints() const { return TrainingPointsFromStock; }
	int32 GetHarvestBuildingPoints() const { return BuildingPointsFromStock; }
	int32 GetTrainingPoints() const;
	int32 GetBuildingPoints() const;
	/** @return The supply crane once it stands (built and alive), else null. */
	ABuildingExpansion* GetStandingCrane() const;
	int32 GetCraneDefenseCount() const { return CraneDefenseCount; }
	/** @return The German fire trenches this side dug in front of its HQ; their positions are set by the trench component. */
	const TArray<TWeakObjectPtr<ARTSFieldTrench>>& GetTrenchLines() const { return TrenchLines; }
	bool GetIsCraneQueueBusy() const { return CraneDefenseSlot.Building.IsValid(); }
	/**
	 * @brief Where a truck was sent to unpack, for tests and logs.
	 * @param Truck The truck.
	 * @param OutDestination The site it was sent to.
	 * @return False when the truck holds no deployment order.
	 */
	bool GetDeploymentDestination(const ANomadicVehicle* Truck, FVector& OutDestination) const;
	/** @return The building order and the training order in flight, for logs. */
	FString DescribeOrders() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	void Think();
	void CollectStock(const UGameResourceManager& Resources);
	void ManageHarvesters(const UGameResourceManager* Resources);
	void PlanBuilding(const TArray<ANomadicVehicle*>& Nomads, const UGameResourceManager* Resources);
	bool TryOrderAdditionalDropOff(ANomadicVehicle& HQ, const TArray<ANomadicVehicle*>& Nomads,
		const UGameResourceManager* Resources);
	void PlanDefense(const TArray<ANomadicVehicle*>& Nomads);
	// The supply crane: built once the Gamma Facility stands; while it stands it runs a second defense queue
	// (like the player's crane), for every build focus.
	void PlanCrane(const TArray<ANomadicVehicle*>& Nomads);
	void PlanCraneDefense(const TArray<ANomadicVehicle*>& Nomads);
	void SetCraneWorking(bool bWorking) const;
	// A short German fire trench on the HQ's side that faces the enemy, dug by the controller's trench component
	// (which checks ground, buildings and spacing) and paid in building points; then MG 42 and Panzerschreck
	// positions onto the trenches that stand, one per think at most.
	void PlanTrenches(const TArray<ANomadicVehicle*>& Nomads);
	// The line's own gates (a military building stands, points to spare); says in the log what it waits for.
	bool GetCanStartTrenchLine();
	// One log line per change of reason, so a match log shows why no trench line was dug.
	void LogTrenchLineWait(FName WaitsFor);
	/** @return The way from the HQ to the nearest hostile base truck, else to the nearest hostile AI's start; zero while there is none. */
	FVector2D FindThreatDirection(const FVector& From) const;
	bool GetIsTrenchSiteKeptOut(const FVector& Point, const TArray<ANomadicVehicle*>& Nomads) const;

	struct FStandaloneSlot
	{
		TWeakObjectPtr<ABuildingExpansion> Building;
		double StartedAt = 0.0;
		double Duration = 0.0;
	};
	/** @return Whether the slot's structure finished this think (the slot is then empty). */
	bool UpdateStandaloneSlot(FStandaloneSlot& Slot, double Now) const;
	/**
	 * @brief Spends the points and spawns a field-defense style structure (built in place, no truck) on a ring around
	 * Origin, clear of the nomads, the defenses and the crane. Refunds when nothing could start.
	 * @return The structure being built, or null.
	 */
	ABuildingExpansion* TryStartStandalone(const TCHAR* ClassPath, const FVector& Origin, float Radius,
		int32 SampleCount, float NomadClearance, float BuildingClearance, int32 PointCost,
		const TArray<ANomadicVehicle*>& Nomads);
	bool GetIsNearStandalone(const FVector& Location, float Clearance) const;
	/**
	 * @brief Whether a building site found on the navmesh lies on the landscape itself with its whole footprint.
	 * @param Site The navmesh point the building would be centred on.
	 * @param Clearance The building's footprint radius.
	 * @return False for navmesh on top of props and for sites that reach past the map border.
	 */
	bool GetIsSiteOnLandscape(const FVector& Site, float Clearance) const;
	void PlanTraining(const TArray<ANomadicVehicle*>& Nomads, const UGameResourceManager* Resources);
	bool TryFindDeploymentSite(const ANomadicVehicle& Truck, const TArray<ANomadicVehicle*>& Nomads,
		const UGameResourceManager* Resources, FVector& OutLocation, UResourceComponent*& OutExpansionField, bool bAllowLocalSite = true) const;
	bool TrySpawn(const FTrainingOption& Option, ANomadicVehicle* Producer, int32 Cost, bool bBuilding);
	void FinishSpawn(int32 Request, const FTrainingOption& Option, AActor* Unit);
	ASkirmishEnemyController* GetController() const;
	UEnemyStrategicAIComponent* GetStrategy() const;
	void AddPoints(int32 Points, bool bBuilding);

	FTimerHandle ThinkTimer;
	struct FDeploymentOrder
	{
		FVector Destination;
		double RetryAt;
		TWeakObjectPtr<UResourceComponent> ExpansionField;
	};

	TMap<TWeakObjectPtr<ANomadicVehicle>, FDeploymentOrder> Deployments;
	TSet<TWeakObjectPtr<ANomadicVehicle>> DeployedBuildings;
	TSet<TWeakObjectPtr<AActor>> CombatUnits;

	struct FProductionOrder
	{
		FTrainingOption Option;
		TWeakObjectPtr<ANomadicVehicle> Producer;
		int32 Cost = 0;
		double ReadyAt = 0.0;
		int32 Request = INDEX_NONE;
		bool bNeedsProducer = false;
	};

	TWeakObjectPtr<ABuildingExpansion> ActiveDefense;
	TArray<TWeakObjectPtr<ABuildingExpansion>> Defenses;
	TWeakObjectPtr<ABuildingExpansion> Crane;
	FStandaloneSlot CraneSlot;
	FStandaloneSlot CraneDefenseSlot;
	TArray<TWeakObjectPtr<ABuildingExpansion>> CraneDefenses;
	TArray<TWeakObjectPtr<ARTSFieldTrench>> TrenchLines;
	double NextTrenchAt = 0.0;
	FName TrenchLineWaitsFor;
	int32 TrenchSitesTried = 0;
	int32 CraneDefenseCount = 0;
	double DefenseStartedAt = 0.0;
	double NextExpansionReviewAt = 0.0;
	FProductionOrder BuildingOrder;
	FProductionOrder TrainingOrder;
	void AdvanceOrder(FProductionOrder& Order, bool bBuilding);

	float BuildingPointRemainder = StartingBuildingPoints;
	float LastThinkTime = 0.f;
	int32 NextRequest = 0;
	int32 ProducedUnitCount = 0;
	int32 DeployedBuildingCount = 0;
	int32 DeployedMilitaryProducerCount = 0;
	int32 ExpansionCount = 0;
	int32 TrainingPointsFromStock = 0;
	int32 BuildingPointsFromStock = 0;
	int32 ManagedHarvesterCount = 0;
	bool bHadHQ = false;
};
