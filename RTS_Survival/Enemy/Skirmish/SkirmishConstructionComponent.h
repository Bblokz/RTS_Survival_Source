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
	TArray<EBuildingExpansionType> MakeBuildOrder(ESkirmishBuildFocus Focus, ESkirmishPersonality Personality);
}

/** @brief Builds and rebuilds the Soviet base for one skirmish controller using its construction budget. */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API USkirmishConstructionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	int32 GetConstructedBuildingCount() const { return M_ConstructedBuildingCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	void Think();
	void UpdateActiveConstruction(float Now, int32 Player);
	void TryStartNextBuilding(ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now);
	EBuildingExpansionType ChooseNextBuilding(const ASkirmishEnemyController& Controller) const;
	bool TryStartBuilding(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
	                      EBuildingExpansionType Type, float Now);
	TOptional<FTransform> FindPlacement(const ASkirmishEnemyController& Controller, EBuildingExpansionType Type) const;

	UPROPERTY(EditAnywhere, Category="Skirmish Construction", meta=(ClampMin="0"))
	int32 M_StartingBuildingPoints = 32;

	UPROPERTY(EditAnywhere, Category="Skirmish Construction", meta=(ClampMin="0"))
	float M_BuildingPointsPerMinute = 18.f;

	UPROPERTY(Transient)
	TWeakObjectPtr<ABuildingExpansion> M_ActiveBuilding;

	FTimerHandle M_ThinkTimer;
	float M_PreviousThinkTime = 0.f;
	float M_PassivePointRemainder = 0.f;
	float M_ConstructionStartTime = 0.f;
	float M_ConstructionDuration = 0.f;
	int32 M_ConstructedBuildingCount = 0;
	TMap<EBuildingExpansionType, float> M_NextPlacementAttempt;
};
