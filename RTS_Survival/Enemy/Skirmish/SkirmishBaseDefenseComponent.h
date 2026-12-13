#pragma once

#include "Components/ActorComponent.h"
#include "SkirmishBaseDefenseComponent.generated.h"

class ASkirmishEnemyController;
class UEnemyDirectControlComponent;
class UGameUnitManager;

/** The hostile ground units standing near a skirmish side's buildings at one moment. */
struct FSkirmishBaseThreat
{
	// The hostile unit closest to one of the side's buildings: where the defenders go.
	FVector Location = FVector::ZeroVector;
	FString NearestHostileName;
	int32 HostileCount = 0;
};

/**
 * @brief Lives on ASkirmishEnemyController and makes the side defend its base: while hostile ground units stand near
 * one of its buildings, every combat unit of the side near the base attack-moves at them, whatever it was doing.
 * Defenders rejoin the side's pool by themselves when their order ends; USkirmishScoutingComponent sends no waves or
 * scouts while GetIsHoldingUnitsHome is true.
 */
UCLASS()
class RTS_SURVIVAL_API USkirmishBaseDefenseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	bool GetIsBaseUnderAttack() const { return bM_IsBaseUnderAttack; }

	/**
	 * @brief Whether waves, scouts and supply capturers must stay home for the defence.
	 * @return True during an alert, except in the release periods of a siege that outlasts the hold; false without one.
	 */
	bool GetIsHoldingUnitsHome() const;

	/**
	 * @brief Lets another order system see that the defence took over a unit it was using.
	 * @param Unit The unit to ask about.
	 * @param WorldTime World time the caller gave the unit its own order.
	 * @return True when this component gave the unit a defend order at or after that time.
	 */
	bool GetWasOrderedToDefendSince(const AActor* Unit, double WorldTime) const;
	// Times the base went on alert, and defend orders given in total.
	int32 GetAlertCount() const { return M_AlertCount; }
	int32 GetDefenseOrderCount() const { return M_DefenseOrderCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateDefense();

	/** @return The side's buildings (expansions and deployed trucks) and its base anchor. */
	TArray<FVector> GetBaseAnchors(const UGameUnitManager& UnitManager, const ASkirmishEnemyController& Controller) const;

	/**
	 * @param UnitManager Source of the hostile units.
	 * @param Player The defending side.
	 * @param BaseAnchors The side's buildings.
	 * @param OutThreat Receives the hostile ground units near those buildings.
	 * @return False when no hostile ground unit stands near the base.
	 */
	bool TryFindThreat(const UGameUnitManager& UnitManager, int32 Player, const TArray<FVector>& BaseAnchors,
		FSkirmishBaseThreat& OutThreat) const;

	void StartOrKeepAlert(int32 Player, const FSkirmishBaseThreat& Threat);
	void EndAlertWhenQuiet(int32 Player);

	/**
	 * @brief Sends the side's combat units near the base at the threat; skips those already fighting or on their way.
	 * @param UnitManager Source of the side's units.
	 * @param Controller The defending side.
	 * @param BaseAnchors The side's buildings.
	 * @param Threat Where the hostile units are.
	 */
	void OrderDefenders(const UGameUnitManager& UnitManager, const ASkirmishEnemyController& Controller,
		const TArray<FVector>& BaseAnchors, const FSkirmishBaseThreat& Threat);

	/** @return True for a unit near the base that is neither fighting nor already answering this alert. */
	bool GetShouldOrderDefender(AActor& Unit, const TArray<FVector>& BaseAnchors, const FSkirmishBaseThreat& Threat) const;

	/** @return True when the unit took the defend order; it then leaves the pool until that order ends. */
	bool TryOrderDefender(AActor& Unit, UEnemyDirectControlComponent& DirectControl, const FSkirmishBaseThreat& Threat);

	FTimerHandle M_UpdateTimer;
	// Units ordered during the running alert; one that still carries out its order is not ordered again.
	TSet<TWeakObjectPtr<AActor>> M_Defenders;
	// World time of each unit's latest defend order. Kept past the alert; dead units are dropped when an alert ends.
	TMap<TWeakObjectPtr<const AActor>, double> M_DefendOrderTimes;
	double M_AlertStartedAt = 0.0;
	double M_LastThreatSeenAt = 0.0;
	int32 M_AlertCount = 0;
	int32 M_DefenseOrderCount = 0;
	int32 M_OrdersThisAlert = 0;
	bool bM_IsBaseUnderAttack = false;
};
