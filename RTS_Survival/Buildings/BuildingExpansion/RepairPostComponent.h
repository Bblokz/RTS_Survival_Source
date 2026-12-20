#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RepairPostComponent.generated.h"

class ASquadController;
class ASquadUnit;
class ABuildingExpansion;

/** @brief One independent job and casualty timer per scavenger. */
struct FRepairPostSlot
{
	TWeakObjectPtr<ASquadController> Squad;
	float NextSpawnTime = 0.f;
	bool bInitialized = false;
};

/**
 * @brief Add to a repair post expansion. Each worker uses the normal squad repair order and infantry death path.
 * @note Set WorkerSquad to the scavenger squad. Only its first soldier spawns for each slot.
 */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class URepairPostComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void DisbandCrew();
	float GetRepairRange() const { return RepairAggroRange; }
	TArray<ASquadUnit*> GetLivingWorkers() const;
	static const FName WorkerTag;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(EditDefaultsOnly, Category="Repair Post", meta=(ClampMin="0", Units="cm"))
	float RepairAggroRange = 3500.f;

	UPROPERTY(EditDefaultsOnly, Category="Repair Post", meta=(ClampMin="0", Units="s"))
	float RespawnSeconds = 15.f;

	UPROPERTY(EditDefaultsOnly, Category="Repair Post")
	TSubclassOf<ASquadController> WorkerSquad;

private:
	static constexpr int32 CrewSize = 3;
	FTimerHandle M_ServiceTimer;
	FRepairPostSlot M_Slots[CrewSize];

	void StartService();
	void ServiceCrew();
	void UpdateWorker(int32 Index, uint8 Player, const TArray<AActor*>& Jobs);
	void SpawnWorker(int32 Index, uint8 Player);
	FVector GetHome(int32 Index) const;
	bool CanRepair(AActor* Candidate, uint8 Player) const;
	TArray<AActor*> FindJobs(uint8 Player) const;
	static void RemoveWorker(ASquadController* Squad);
	static void InitializeWorker(ASquadController& Squad, uint8 Player);
};
