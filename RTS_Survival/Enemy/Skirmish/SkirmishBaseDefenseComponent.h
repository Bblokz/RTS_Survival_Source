#pragma once

#include "Components/ActorComponent.h"
#include "SkirmishBaseDefenseComponent.generated.h"

class ASkirmishEnemyController;
class ASquadController;
class UEnemyDirectControlComponent;
class UGameUnitManager;
enum class ERTSAggroBehaviour : uint8;
struct FSquadUnitPlannedDestination;

/** The hostile ground units standing near a skirmish side's buildings at one moment. */
struct FSkirmishBaseThreat
{
	// The hostile unit closest to one of the side's buildings: where the defenders go.
	FVector Location = FVector::ZeroVector;
	FString NearestHostileName;
	int32 HostileCount = 0;
};

/** A squad the defence sent into the side's own trench; it stays out of the pool while it holds there. */
struct FSkirmishTrenchHolder
{
	TWeakObjectPtr<ASquadController> Squad;
	// The squad's stance before its cover-and-hold order set hold position; given back when the squad is released.
	ERTSAggroBehaviour StanceBefore;
	// World time of the trench order; the squad gets time to walk in before its spots are judged.
	double OrderedAt = 0.0;
	// The trench points its soldiers were sent to; no other squad is sent there while it holds.
	TArray<int64> PointIds;
	// The log line on whether its soldiers reserved their points is written once, on the update after the order.
	bool bReservationLogged = false;
};

/** Trench orders the defence gave, for tests and logs. */
struct FSkirmishTrenchDefenseCounts
{
	int32 TrenchOrders = 0;
	int32 SpotsAssigned = 0;
	int32 EmplacementSpotsAssigned = 0;
	// Squads that looked for a trench spot and found none in range and facing the attacker: they attack-moved.
	int32 NoSpotFallbacks = 0;
	int32 Releases = 0;
};

/**
 * @brief Lives on ASkirmishEnemyController and makes the side defend its base: while hostile ground units stand near
 * one of its buildings, every combat unit of the side near the base attack-moves at them, whatever it was doing.
 * Defenders rejoin the side's pool by themselves when their order ends; USkirmishScoutingComponent sends no waves or
 * scouts while GetIsHoldingUnitsHome is true. Infantry squads first look for free spots in the side's own trenches
 * that face the attacker within weapon range (trench guns first) and hold there until the hold period ends.
 */
UCLASS()
class USkirmishBaseDefenseComponent : public UActorComponent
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
	const FSkirmishTrenchDefenseCounts& GetTrenchCounts() const { return M_TrenchCounts; }
	int32 GetTrenchHolderCount() const { return M_TrenchHolders.Num(); }
	bool GetIsTrenchHolder(const AActor* Unit) const;
	/** @return The trench points the holder's soldiers were sent to; empty when the unit holds no trench. */
	TArray<int64> GetTrenchHolderPointIds(const AActor* Unit) const;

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

	/**
	 * @brief Sends a squad into the own trench, else attack-moves the unit at the threat.
	 * @param Unit Combat unit near the base.
	 * @param DirectControl The side's pool.
	 * @param Threat Where the hostile units are.
	 * @param Player The defending side.
	 * @param InOutClaimedPoints Trench points given to other squads in this update.
	 * @return True when the unit took a defend order; it then leaves the pool until that order ends.
	 */
	bool TryOrderDefender(AActor& Unit, UEnemyDirectControlComponent& DirectControl, const FSkirmishBaseThreat& Threat,
		int32 Player, TSet<int64>& InOutClaimedPoints);

	/** @return The side's pool, or nullptr when the owner is no skirmish controller. */
	UEnemyDirectControlComponent* GetDirectControl() const;

	// ---- Trench manning: SkirmishBaseDefenseComponent_Trenches.cpp ----

	/**
	 * @brief Sends each soldier of the squad to a free spot of the side's own trench that faces the threat within his
	 * weapon range, unmanned trench guns first, and has the squad hold there.
	 * @param Squad Infantry squad near the base, not fighting.
	 * @param DirectControl The side's pool; the squad leaves it while it holds.
	 * @param Threat Where the hostile units are.
	 * @param Player The defending side.
	 * @param InOutClaimedPoints Trench points other holders were sent to; receives this squad's points.
	 * @return False when no spot qualifies or the squad refused the move; the caller then attack-moves it.
	 */
	bool TryOrderSquadIntoTrench(ASquadController& Squad, UEnemyDirectControlComponent& DirectControl,
		const FSkirmishBaseThreat& Threat, int32 Player, TSet<int64>& InOutClaimedPoints);

	/**
	 * @brief Keeps a trench holder where it is while one of its soldiers still holds, or walks to, a spot that faces
	 * the current threat within range; otherwise lets it go so the defence orders it again.
	 * @return True when the unit is a trench holder that stays put this update.
	 */
	bool GetKeepsHoldingTrench(AActor& Unit, const FSkirmishBaseThreat& Threat);

	/**
	 * @brief Sends the squad on the planned move to its spots and sets it to hold there.
	 * @return False when the squad refused the move; it is back in the pool then.
	 */
	bool TrySendSquadToSpots(ASquadController& Squad, UEnemyDirectControlComponent& DirectControl,
		TArray<FSquadUnitPlannedDestination>&& Destinations, const FVector& ThreatLocation, bool& bOutHoldOrder);

	/** Takes the squad out of the pool as a trench holder sent to these points. */
	void AddTrenchHolder(ASquadController& Squad, UEnemyDirectControlComponent& DirectControl,
		ERTSAggroBehaviour StanceBefore, TArray<int64>&& PointIds);

	/** Logs once, on the update after the order, how many of the holder's points its soldiers reserved. */
	void LogTrenchReservationOnce(FSkirmishTrenchHolder& Holder, int32 Player) const;

	/** @return Every point the running trench holders were sent to. */
	TSet<int64> GetHeldTrenchPoints() const;

	/** Gives every trench holder its stance back and returns it to the pool. */
	void ReleaseTrenchHolders(const TCHAR* Reason);
	void ReleaseTrenchHolderAt(int32 HolderIndex, UEnemyDirectControlComponent* DirectControl);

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
	// Squads holding the own trench for the running hold period; released when it ends or the alert clears.
	TArray<FSkirmishTrenchHolder> M_TrenchHolders;
	// Squads that left the trench with not one soldier on a spot (they cannot take cover there): they attack-move for
	// the rest of the alert instead of being sent to the trench again on every update.
	TSet<TWeakObjectPtr<ASquadController>> M_TrenchRefusedSquads;
	FSkirmishTrenchDefenseCounts M_TrenchCounts;
	bool bM_IsBaseUnderAttack = false;
};
