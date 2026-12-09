#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "SkirmishConstructionComponent.generated.h"

class ABuildingExpansion;
class ASkirmishEnemyController;
class UEnemyStrategicAIComponent;
enum class ESkirmishBuildFocus : uint8;
enum class ESkirmishPersonality : uint8;

namespace SkirmishConstruction
{
	extern const FName ExpansionTruckTag;
	extern const FName OutpostTag;
	TArray<EBuildingExpansionType> MakeBuildOrder(ESkirmishBuildFocus Focus, ESkirmishPersonality Personality);
}

/** One construction queue of the Soviet skirmish AI: the structure it raises and the staged build time. */
struct FSkirmishConstructionSlot
{
	TWeakObjectPtr<ABuildingExpansion> Building;
	float StartTime = 0.f;
	float Duration = 0.f;
	// The defense line slot the structure stands on; (INDEX_NONE, INDEX_NONE) for any other site.
	FIntPoint DefenseLineSlot = FIntPoint(INDEX_NONE, INDEX_NONE);

	bool GetIsBusy() const { return Duration > 0.f; }
	void Reset() { *this = FSkirmishConstructionSlot(); }
};

/**
 * @brief Builds and rebuilds the Soviet base for one skirmish controller using its construction budget.
 * A standing construction crane opens a second queue that only builds defenses, next to the base queue; the base queue
 * spends first, so the crane never starves the next base building.
 * Pits go on the free slots of the defense lines first (USkirmishDefenseLineComponent), joined to their trench; other
 * buildings keep off the lines and their slots.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API USkirmishConstructionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	int32 GetConstructedBuildingCount() const { return M_ConstructedBuildingCount; }
	// Defenses finished by the crane's queue.
	int32 GetCraneDefenseCount() const { return M_CraneDefenseCount; }
	bool GetIsCraneQueueBusy() const { return M_CraneSlot.GetIsBusy(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	void Think();
	void UpdateExpansion(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now);
	void DeployExpansionOutpost(const ASkirmishEnemyController& Controller, AActor& Truck, float Now);
	void AdvanceExpansionTruck(const ASkirmishEnemyController& Controller, AActor& Truck, float Now);

	struct FExpansionJourney
	{
		TWeakObjectPtr<AActor> Truck;
		FTransform Site;
		FVector Field = FVector::ZeroVector;
		float StartedAt = 0.f;
	};
	FExpansionJourney M_Expansion;
	FSkirmishConstructionSlot M_OutpostSlot;
	float M_NextExpansionReview = 0.f;

	/** @return Whether the slot's structure finished standing this think. */
	bool UpdateConstructionSlot(FSkirmishConstructionSlot& Slot, float Now, int32 Player);

	/** @return Building points the base queue saves for its next structure (0 when it started one or wants none). */
	int32 TryStartNextBuilding(ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now);

	/**
	 * @brief Lets a standing construction crane start one more defense in its own queue.
	 * @param ReservedPoints What the base queue saves for; the crane only spends above it.
	 */
	void TryStartCraneDefense(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
	                          float Now, int32 ReservedPoints);
	void SetCraneWorking(const bool bWorking);

	EBuildingExpansionType ChooseNextBuilding(const ASkirmishEnemyController& Controller) const;
	bool TryStartBuilding(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
	                      EBuildingExpansionType Type, float Now, FSkirmishConstructionSlot& Slot);
	/** @param OutDefenseLineSlot Set when the site is a defense line slot (USkirmishDefenseLineComponent). */
	TOptional<FTransform> FindPlacement(const ASkirmishEnemyController& Controller, EBuildingExpansionType Type,
	                                    FIntPoint& OutDefenseLineSlot) const;

	UPROPERTY(EditAnywhere, Category="Skirmish Construction", meta=(ClampMin="0"))
	int32 M_StartingBuildingPoints = 32;

	UPROPERTY(EditAnywhere, Category="Skirmish Construction", meta=(ClampMin="0"))
	float M_BuildingPointsPerMinute = 18.f;

	FSkirmishConstructionSlot M_BaseSlot;
	// Defenses only; open while a construction crane stands.
	FSkirmishConstructionSlot M_CraneSlot;
	// The crane that animates while the crane queue builds.
	TWeakObjectPtr<ABuildingExpansion> M_WorkingCrane;

	FTimerHandle M_ThinkTimer;
	float M_PreviousThinkTime = 0.f;
	float M_PassivePointRemainder = 0.f;
	int32 M_ConstructedBuildingCount = 0;
	int32 M_CraneDefenseCount = 0;
	TMap<EBuildingExpansionType, float> M_NextPlacementAttempt;
};
