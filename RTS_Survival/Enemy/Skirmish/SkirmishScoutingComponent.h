#pragma once

#include "Components/ActorComponent.h"
#include "Templates/Function.h"
#include "SkirmishAttackPlan.h"
#include "SkirmishScoutingComponent.generated.h"

class ASkirmishEnemyController;
class UEnemyDirectControlComponent;
class UGameUnitManager;
enum class ESkirmishOrderResult : uint8;

/** Units per attack and the minimum gap after it; the personality's tempo, grown when saved waves go together. */
struct FSkirmishAttackTiming
{
	int32 Minimum = 1;
	int32 Maximum = 1;
	double Cooldown = 0.0;
};

/**
 * Wave saving, for every personality alike: now and then (never at the first attack) a side holds its next waves and
 * sends them as one group of WavesToSave waves. Its rule per personality lives in SkirmishScoutingComponent.cpp.
 */
struct FSkirmishAttackMassing
{
	int32 WavesToSave = 0;
	int32 WavesHeld = 0;
	// When the saved group started waiting for enough idle units; past a grace time it goes with a normal group.
	double ReleaseSince = 0.0;
	bool bActive = false;
	bool bReleasing = false;
};

/** One group of a split attack while it gathers outside the enemy base. */
struct FSkirmishStagedProng
{
	TArray<TWeakObjectPtr<AActor>> Units;
	TWeakObjectPtr<AActor> Target;
	FVector TargetLocation = FVector::ZeroVector;
	FVector StagingLocation = FVector::ZeroVector;
};

/**
 * A split attack between its staging order and the moment its groups go in. Its units are out of the side's pool
 * and carry no return order until they launch: every way out of a prong hands the unit back to the pool.
 */
struct FSkirmishStagedAttack
{
	TArray<FSkirmishStagedProng> Prongs;
	double StartedAt = 0.0;
	bool bActive = false;
};

/** What became of a wave that was offered to the split attack rule. */
enum class ESkirmishSplitSend : uint8
{
	NotSplit,
	Held,
	Sent
};

/**
 * @brief Gives a skirmish side its own exploration orders and memory of hostile structures seen by its units.
 * Attacks go at the nearest known hostile structure. In a lobby match a side that knows none sends search patrols
 * (attack-moving groups at its attack tempo) and its scout to the enemy start positions first, then explores; and a
 * wave may go as a split attack: groups that gather on different sides of the enemy base and go in together.
 */
UCLASS()
class RTS_SURVIVAL_API USkirmishScoutingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	int32 GetScoutMoveCount() const { return M_ScoutMoveCount; }
	int32 GetObservedHostileBaseCount() const { return M_KnownStructures.Num(); }
	int32 GetAttackOrderCount() const { return M_AttackOrderCount; }
	int32 GetSearchPatrolCount() const { return M_SearchPatrolCount; }
	int32 GetMassedAttackCount() const { return M_MassedAttackCount; }
	// Split attacks sent to gather, and those whose groups then went in.
	int32 GetSplitAttackCount() const { return M_SplitAttackCount; }
	int32 GetSplitAssaultCount() const { return M_SplitAssaultCount; }
	// The most different structures the groups of one split attack were sent at.
	int32 GetLargestSplitAssaultTargetCount() const { return M_LargestSplitAssaultTargetCount; }
	bool GetIsStagingSplitAttack() const { return M_StagedAttack.bActive; }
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

	// A place an enemy base may stand (a start position); checked once a unit of this side has seen it.
	struct FSearchSpot
	{
		FVector Location = FVector::ZeroVector;
		double CheckedAt = 0.0;
		bool bChecked = false;
	};

	void UpdateScouting();

	/**
	 * @brief One attack opportunity: wave saving, then a split attack, a normal attack or a search patrol.
	 * @param Controller The attacking side.
	 * @param NearestTarget The known hostile structure nearest to the side's base, or null.
	 * @param Observation What the side knows of that structure, or null.
	 */
	void TrySendWave(const ASkirmishEnemyController& Controller, AActor* NearestTarget,
		const FKnownStructure* Observation);

	/**
	 * @brief Offers a wave to the split rule: it may go as a split attack, wait for more units, or be left to go as
	 * a normal attack.
	 * @param Controller The attacking side.
	 * @param NearestTarget The structure a normal attack would go at; its owner's base is the one that gets split.
	 * @param Timing The wave's group size and cooldown (grown for a saved wave).
	 * @param UnmassedMinimum The personality's own smallest group, before wave saving grew it.
	 * @return Sent when the groups are on their way to gather, Held when the wave waits, else NotSplit.
	 */
	ESkirmishSplitSend TrySendSplitAttack(const ASkirmishEnemyController& Controller, const AActor& NearestTarget,
		const FSkirmishAttackTiming& Timing, int32 UnmassedMinimum);

	/**
	 * @brief Takes the units of a split attack from the pool and sends each group to its gathering point.
	 * @param Controller The attacking side.
	 * @param Structures The target player's known structures.
	 * @param Locations Their last seen locations, same order.
	 * @param TargetIndices The structures that get a group, main target first.
	 * @param Timing The wave's group size and cooldown.
	 * @param UnitsPerProng Units every group needs at least.
	 * @return False when nothing was sent; every unit taken is then back in the pool.
	 */
	bool DispatchSplitAttack(const ASkirmishEnemyController& Controller, const TArray<AActor*>& Structures,
		const TArray<FVector>& Locations, const TArray<int32>& TargetIndices, const FSkirmishAttackTiming& Timing,
		int32 UnitsPerProng);

	/**
	 * @brief Divides a group over the picked structures and finds every group's gathering point.
	 * @param Controller The attacking side.
	 * @param Group Units taken from the pool.
	 * @param Structures The target player's known structures.
	 * @param Locations Their last seen locations, same order.
	 * @param TargetIndices The structures that get a group, main target first.
	 * @param OutAttack Receives the prongs.
	 * @return False when a group has no gathering point its units can reach.
	 */
	bool TryPlanProngs(const ASkirmishEnemyController& Controller, const TArray<AActor*>& Group,
		const TArray<AActor*>& Structures, const TArray<FVector>& Locations, const TArray<int32>& TargetIndices,
		FSkirmishStagedAttack& OutAttack) const;

	/** @return Units on their way to gather; a unit that refused is back in the pool and out of its prong. */
	int32 OrderProngsToStage(FSkirmishStagedAttack& InOutAttack, UEnemyDirectControlComponent& DirectControl,
		FString& OutRefusals) const;

	/** @brief Advances the gathering split attack: drops lost units and launches when StepStaging says so. */
	void UpdateStagedAttack(const ASkirmishEnemyController& Controller);

	/** @brief Drops dead units and those another system took (base defence) or handed back to the pool. */
	void PruneStagedUnits(const ASkirmishEnemyController& Controller, const UEnemyDirectControlComponent& DirectControl);

	/** @return True when every unit of the group arrived or stopped; sets the flag when one of them is fighting. */
	bool GetIsStagedProngReady(const FSkirmishStagedProng& Prong, bool& bInOutAnyInContact) const;

	/** @brief Sends every gathered group at its structure and hands its units back to the pool behind that order. */
	void LaunchStagedAttack(const ASkirmishEnemyController& Controller, const TCHAR* Reason);

	/**
	 * @brief Sends one group in. A group whose structure is gone goes at the nearest one still known; without any
	 * its units return to the pool.
	 * @param Prong The group; its Target is updated to the structure it was sent at (null when none).
	 * @param DirectControl The side's pool.
	 * @param OutRefusals Gets " unit:reason" appended per unit that did not take the order.
	 * @return How many units took the attack order.
	 */
	int32 LaunchProng(FSkirmishStagedProng& Prong, UEnemyDirectControlComponent& DirectControl, FString& OutRefusals);

	/** @return The side's split rule (personality, picked option, difficulty); logs it when it changes. */
	FSkirmishAttackSplitRule GetSplitRule(const ASkirmishEnemyController& Controller);

	void GetKnownStructuresOfPlayer(int32 Player, TArray<AActor*>& OutStructures, TArray<FVector>& OutLocations) const;
	void ObserveStructures(const UGameUnitManager& UnitManager, int32 Player);
	uint8 GetKnownHostilePlayersMask() const;
	void DispatchScout(const ASkirmishEnemyController& Controller);
	/** @return True when at least one unit got the attack order. */
	bool DispatchAttack(const ASkirmishEnemyController& Controller, AActor& Target,
		const FKnownStructure& Observation, const FSkirmishAttackTiming& Timing);
	bool TryIssueScoutMove(AActor& Scout);
	/**
	 * @brief Sends a free unit at the target while it is in sight, else on an attack-move to where it was last seen.
	 * @param Unit A unit taken from the pool.
	 * @param VisibleTarget The structure when this side sees it now, else null.
	 * @param LastSeenLocation Where the structure (or search spot) lies.
	 * @param ProjectionExtent Half size of the navmesh search box around that location.
	 * @return Issued, or why the unit did not take the order.
	 */
	ESkirmishOrderResult TryIssueAttackOrder(AActor& Unit, AActor* VisibleTarget, const FVector& LastSeenLocation,
		double ProjectionExtent) const;

	/**
	 * @brief Orders every unit of a group taken from the pool and hands each back: behind its order, or at once
	 * when it refused.
	 * @param Group Units taken from the pool.
	 * @param DirectControl The side's pool.
	 * @param VisibleTarget The structure when it is in sight, else null.
	 * @param Location The target's last seen location, or the patrol destination.
	 * @param ProjectionExtent Half size of the navmesh search box around the location.
	 * @param OutRefusals Gets " unit:reason" appended per unit that did not take the order.
	 * @return How many units took the order.
	 */
	int32 OrderGroup(const TArray<AActor*>& Group, UEnemyDirectControlComponent& DirectControl,
		TWeakObjectPtr<AActor> VisibleTarget, const FVector& Location, double ProjectionExtent,
		FString& OutRefusals) const;

	/** @return The known hostile structure nearest to From (OutStructure receives its actor), or null. */
	const FKnownStructure* FindNearestKnownStructure(const FVector& From, AActor*& OutStructure) const;

	/** @return True when the pool has a normal group's worth of free units; else logs the wait (throttled). */
	bool GetHasAttackGroupReady(const ASkirmishEnemyController& Controller, int32 MinimumUnits, const TCHAR* Kind);

	/** @brief Search spots exist only in a lobby match, where the map's start positions are known. */
	void InitSearchSpots(const ASkirmishEnemyController& Controller);
	void MarkSeenSearchSpots(TFunctionRef<bool(const FVector&)> IsSeen);

	/**
	 * @param From Where the searcher stands.
	 * @param OutLocation Receives the nearest unchecked spot (a checked one counts again after a while).
	 * @return False when every spot was checked recently, or there are none.
	 */
	bool TryGetSearchSpot(const FVector& From, FVector& OutLocation) const;

	/**
	 * @brief Sends an attack-moving group when no hostile structure is known, so a side never just waits at home.
	 * Goes to a search spot, else to an exploration point.
	 * @param Controller The side sending the patrol.
	 * @param Timing Group size and the gap before the next attack.
	 * @return True when at least one unit got the order.
	 */
	bool DispatchSearchPatrol(const ASkirmishEnemyController& Controller, const FSkirmishAttackTiming& Timing);

	/**
	 * @brief Lets a lobby-match side save waves: may hold this wave, or grow Timing to the saved group on release.
	 * @param Controller The attacking side (its personality picks the rule).
	 * @param InOutTiming The personality's group size; grown when the saved waves go.
	 * @return False when this wave is held (the next attack time is already moved on).
	 */
	bool TryApplyWaveSaving(const ASkirmishEnemyController& Controller, FSkirmishAttackTiming& InOutTiming);
	void OnWaveSent(const ASkirmishEnemyController& Controller, const FSkirmishAttackTiming& Timing);

	/**
	 * @param Unit The unit whose ground navigation and location are used.
	 * @param Radius How far from the unit to look.
	 * @param MinimumDistance Points closer than this to the unit or a recent destination are not taken.
	 * @param OutPoint Receives a reachable point on the landscape, far from recent destinations.
	 * @return False when no such point was found.
	 */
	bool TryPickExplorationPoint(AActor& Unit, float Radius, double MinimumDistance, FVector& OutPoint) const;
	void RememberDestination(const FVector& Destination);

	/** @brief Throttled log of why an attack or search patrol could not go out. */
	void LogAttackWait(const ASkirmishEnemyController& Controller, const UEnemyDirectControlComponent& DirectControl,
		const TCHAR* Kind, int32 UnitsNeeded);

	FTimerHandle M_UpdateTimer;
	TMap<TWeakObjectPtr<AActor>, FKnownStructure> M_KnownStructures;
	TWeakObjectPtr<AActor> M_ActiveScout;
	TArray<FVector> M_RecentScoutDestinations;
	TArray<FSearchSpot> M_SearchSpots;
	FSkirmishAttackMassing M_Massing;
	FSkirmishSplitHold M_SplitHold;
	FSkirmishStagedAttack M_StagedAttack;
	// MaxProngs 0 = no rule logged yet (a real rule has at least 1).
	FSkirmishAttackSplitRule M_LoggedSplitRule{0, 0.f};
	double M_NextAttackTime = 0.0;
	double M_NextWaitLogTime = 0.0;
	int32 M_ScoutMoveCount = 0;
	int32 M_AttackOrderCount = 0;
	int32 M_SearchPatrolCount = 0;
	// Waves (attacks and search patrols) that went out; wave saving never starts before the first one.
	int32 M_WavesSent = 0;
	int32 M_MassedAttackCount = 0;
	int32 M_SplitAttackCount = 0;
	int32 M_SplitAssaultCount = 0;
	int32 M_LargestSplitAssaultTargetCount = 0;
	uint8 M_AttackTargetPlayers = 0;
	// Search patrols and wave saving run only in a lobby match (USkirmishMatchSubsystem); tests on placed
	// controllers keep their old behaviour.
	bool bM_SearchSpotsInitialised = false;
	bool bM_IsLobbyMatch = false;
	// Map tests only (-SkirmishForceSplitAttacks): every wave that can be split is, whatever the side's own rule.
	bool bM_ForceSplitAttacks = false;
};
