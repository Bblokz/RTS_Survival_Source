#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "TimerManager.h"
#include "StrikeDivisionSkirmishComponent.generated.h"

class ABuildingExpansion;
class ANomadicVehicle;
class ASkirmishEnemyController;
class UGameResourceManager;
class UResourceComponent;
class UEnemyStrategicAIComponent;


UCLASS()
class RTS_SURVIVAL_API UStrikeDivisionSkirmishComponent : public UActorComponent
{
	GENERATED_BODY()

public:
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
	bool GetIsCraneQueueBusy() const { return CraneDefenseSlot.Building.IsValid(); }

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
	int32 CraneDefenseCount = 0;
	double DefenseStartedAt = 0.0;
	double NextExpansionReviewAt = 0.0;
	FProductionOrder BuildingOrder;
	FProductionOrder TrainingOrder;
	void AdvanceOrder(FProductionOrder& Order, bool bBuilding);

	float BuildingPointRemainder = 16.f;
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
