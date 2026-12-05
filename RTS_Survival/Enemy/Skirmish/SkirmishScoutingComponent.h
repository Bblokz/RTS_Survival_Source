#pragma once

#include "Components/ActorComponent.h"
#include "SkirmishScoutingComponent.generated.h"

class ASkirmishEnemyController;
class UGameUnitManager;

/** @brief Gives a skirmish side its own exploration orders and memory of hostile structures seen by its units. */
UCLASS()
class RTS_SURVIVAL_API USkirmishScoutingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	int32 GetScoutMoveCount() const { return M_ScoutMoveCount; }
	int32 GetObservedHostileBaseCount() const { return M_KnownStructures.Num(); }
	int32 GetAttackOrderCount() const { return M_AttackOrderCount; }
	bool HasOrderedAttackAgainstPlayer(int32 Player) const;
	TArray<FVector> GetKnownHostileStructureLocations() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FKnownStructure
	{
		FVector LastSeenLocation = FVector::ZeroVector;
		bool bCurrentlyVisible = false;
	};

	void UpdateScouting();
	void ObserveStructures(const UGameUnitManager& UnitManager, int32 Player);
	uint8 GetKnownHostilePlayersMask() const;
	void DispatchScout(const ASkirmishEnemyController& Controller);
	void DispatchAttack(const ASkirmishEnemyController& Controller, AActor& Target,
		const FKnownStructure& Observation);
	bool TryIssueScoutMove(AActor& Scout);
	bool TryIssueAttackOrder(AActor& Unit, AActor* VisibleTarget, const FVector& LastSeenLocation) const;

	FTimerHandle M_UpdateTimer;
	TMap<TWeakObjectPtr<AActor>, FKnownStructure> M_KnownStructures;
	TWeakObjectPtr<AActor> M_ActiveScout;
	TArray<FVector> M_RecentScoutDestinations;
	double M_NextAttackTime = 0.0;
	int32 M_ScoutMoveCount = 0;
	int32 M_AttackOrderCount = 0;
	uint8 M_AttackTargetPlayers = 0;
};

