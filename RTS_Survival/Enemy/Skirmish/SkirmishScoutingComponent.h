#pragma once

#include "Components/ActorComponent.h"
#include "Templates/Function.h"
#include "SkirmishAttackPlan.h"
#include "SkirmishAttackJudgement.h"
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

/** What a group sent out of the pool was sent to do. */
enum class ESkirmishWaveJob : uint8
{
	// A wave or split group at a structure, or a search patrol.
	Assault,
	// Light vehicles sent at a harvester while the main wave goes.
	Raid
};

/**
 * A group sent out of the pool, followed until its units are back in the pool, dead or taken by another system, so it
 * can be called home when it loses its fight.
 */
struct FSkirmishTrackedWave
{
	TArray<TWeakObjectPtr<AActor>> Units;
	FString TargetName;
	FVector TargetLocation = FVector::ZeroVector;
	// Strength (SkirmishAttackJudgement values) of the units when they were sent.
	float StartValue = 0.f;
	double SentAt = 0.0;
	int32 StartUnits = 0;
	// Units that died while the wave was out; a wave that lost most of its units was beaten by its target.
	int32 UnitsLost = 0;
	ESkirmishWaveJob Job = ESkirmishWaveJob::Assault;
};

/** A unit this side holds out of its pool for one job: the raid reserve, or a stop at its repair post. */
struct FSkirmishHeldUnit
{
	TWeakObjectPtr<AActor> Unit;
	double HeldAt = 0.0;
};

/** A target that beat a wave: the next wave there must be stronger. */
struct FSkirmishRepelledTarget
{
	FVector Location = FVector::ZeroVector;
	float Value = 0.f;
	double At = 0.0;
};

/** A hostile unit a unit of this side saw; it counts against waves near where it was last seen. */
struct FSkirmishKnownHostileUnit
{
	FVector Location = FVector::ZeroVector;
	float Value = 0.f;
	double SeenAt = 0.0;
	bool bIsHarvester = false;
};

/** A wave that is too weak for what the side knows at its target and waits, for a bounded time, for more units. */
struct FSkirmishStrengthHold
{
	double HeldSince = 0.0;
	double NextLogTime = 0.0;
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
 * In a lobby match it also judges its waves (SkirmishAttackJudgement): a wave goes only when it is strong enough for what
 * the side knows at its target, comes home when it loses its fight, and light vehicles may raid a known harvester.
 * The judgement lives in SkirmishScoutingComponent_Judgement.cpp.
 */
UCLASS()
// No RTS_SURVIVAL_API: only this module uses it, and the module's DLL is at its export limit (LNK1189).
class USkirmishScoutingComponent : public UActorComponent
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

	// Attack judgement (lobby matches): waves called home, their units back in the pool since, waves that waited for
	// strength, held waves that went after all (strong enough or waited too long), and harvester raids.
	int32 GetRetreatCount() const { return M_RetreatCount; }
	// Squads sent home with the real retreat command (the rest of a beaten wave gets a plain move).
	int32 GetSquadRetreatOrders() const { return M_SquadRetreatOrders; }
	int32 GetRetreatedUnitsBackInPool() const { return M_RetreatedUnitsBackInPool; }
	int32 GetStrengthHoldCount() const { return M_StrengthHoldCount; }
	int32 GetHeldWavesSentCount() const { return M_HeldWavesSentCount; }
	int32 GetHoldTimeoutCount() const { return M_HoldTimeoutCount; }
	int32 GetRaidCount() const { return M_RaidCount; }
	// Units sent on raids that are no light vehicle; must stay 0.
	int32 GetRaidUnitsNotLight() const { return M_RaidUnitsNotLight; }
	// Units of the main wave left free when the last raid went (the main wave's minimum must still be there).
	int32 GetFreeUnitsLeftByLastRaid() const { return M_FreeUnitsLeftByLastRaid; }
	int32 GetMainMinimumAtLastRaid() const { return M_MainMinimumAtLastRaid; }
	const TArray<TWeakObjectPtr<AActor>>& GetRaidTargets() const { return M_RaidTargets; }
	/**
	 * @brief Least share of all training pressure the controller keeps on light tanks, so this side has light
	 * vehicles to raid with.
	 * @param Controller This component's owner.
	 * @return 0 when the side does not raid or already owns its raid detachment.
	 */
	float GetRaidTrainingShare(const ASkirmishEnemyController& Controller);
	int32 GetLastOwnRaidVehicleCount() const { return M_LastOwnRaidVehicleCount; }
	// Raid reserve: light vehicles held out of the main waves; raids that went with them.
	int32 GetRaidReserveCount() const { return M_RaidReserve.Num(); }
	int32 GetRaidsFromReserve() const { return M_RaidsFromReserve; }
	// A reserve raid takes nothing from the main wave, so its free units left need no check.
	bool GetLastRaidWasFromReserve() const { return bM_LastRaidFromReserve; }
	// Repair stops: damaged vehicles sent to the repair post, back in the pool repaired, and given up on.
	int32 GetUnitsSentToRepair() const { return M_UnitsSentToRepair; }
	int32 GetUnitsRepaired() const { return M_UnitsRepaired; }
	int32 GetRepairGiveUps() const { return M_RepairGiveUps; }
	int32 GetWaveVehiclesSentToRepairPost() const { return M_WaveVehiclesSentToRepairPost; }

	// Non-const pointer: the map is keyed on TWeakObjectPtr<AActor>.
	bool GetIsHarvesterKnown(AActor* Harvester) const
	{
		const FSkirmishKnownHostileUnit* const Known = M_KnownHostileUnits.Find(Harvester);
		return Known && Known->bIsHarvester;
	}

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FKnownStructure
	{
		FVector LastSeenLocation = FVector::ZeroVector;
		bool bCurrentlyVisible = false;
		// Strength of its weapons (SkirmishAttackJudgement::GetDefenseValue); 0 for a structure that cannot shoot.
		float DefenseValue = 0.f;
	};

	/** One known structure a wave could go at, with what the side knows around it. */
	struct FJudgedCandidate
	{
		AActor* Target = nullptr;
		const FKnownStructure* Observation = nullptr;
		double DistanceSquared = 0.0;
		float KnownEnemy = 0.f;
		float Repelled = 0.f;
		float RequiredValue = 0.f;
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

	// ---- Attack judgement (SkirmishScoutingComponent_Judgement.cpp) ----

	/** @return The side's judgement rule (personality, option, difficulty, lobby); logs it when it changes. */
	FSkirmishJudgementRule GetJudgementRule(const ASkirmishEnemyController& Controller);

	/**
	 * @brief Remembers the hostile units of one opponent that the side's units see, and forgets those that are not
	 * where they were last seen.
	 * @param UnitManager The game's unit lists.
	 * @param Opponent The hostile player.
	 * @param IsSeen Whether a location lies inside the side's vision now.
	 */
	void ObserveHostileUnits(const UGameUnitManager& UnitManager, int32 Opponent,
		TFunctionRef<bool(const FVector&)> IsSeen);

	/** @brief Drops remembered units that died, changed sides or were not seen for too long. */
	void ForgetStaleHostileUnits();

	/** @return Strength of the hostile units and defences the side knows within Radius of the location. */
	float GetKnownEnemyValueNear(const FVector& Location, double Radius) const;

	/** @return Decayed strength of the waves that targets near the location beat (the strongest one). */
	float GetRepelledValueNear(const FVector& Location) const;

	/**
	 * @brief Strength check before a wave at a structure: picks the nearest known structure the free units can beat,
	 * holds the wave when there is none, and lets it go with every free unit after the longest hold.
	 * @param Controller The attacking side.
	 * @param InOutTarget The nearest known structure; may be replaced by one the wave can beat.
	 * @param InOutObservation What the side knows of that structure; replaced along with it.
	 * @param OutUnitsNeeded Units the wave must take (0 = the personality's own group size).
	 * @param OutRequiredValue Strength the wave must bring (0 when nothing is known at the target).
	 * @return False when the wave holds.
	 */
	bool TryJudgeWave(const ASkirmishEnemyController& Controller, AActor*& InOutTarget,
		const FKnownStructure*& InOutObservation, int32& OutUnitsNeeded, float& OutRequiredValue);

	/** @return Every known structure with the strength a wave must bring there, nearest to Home first. */
	TArray<FJudgedCandidate> GatherJudgedCandidates(const FVector& Home, const FSkirmishJudgementRule& Rule) const;

	/**
	 * @brief Holds the wave at the nearest structure, or lets it go with every free unit once it waited too long.
	 * @return False when the wave holds.
	 */
	bool TryJudgeHeldWave(const ASkirmishEnemyController& Controller, const AActor& Target,
		const FKnownStructure& Observation, float FreeValue, int32 FreeUnits, const FSkirmishJudgementRule& Rule,
		int32& OutUnitsNeeded);

	/** @return Raid units that took the attack order; the others are back in the pool. */
	int32 OrderRaidGroup(const TArray<AActor*>& Group, UEnemyDirectControlComponent& DirectControl,
		TWeakObjectPtr<AActor> VisibleTarget, const FVector& TargetLocation, FString& OutRefusals);

	/** @brief Logs the hold (throttled) and counts a new one. */
	void NoteStrengthHold(const ASkirmishEnemyController& Controller, const AActor& Target, float KnownEnemy,
		float Repelled, float RequiredValue, float FreeValue, int32 FreeUnits);

	/** @brief Starts following a group that just took its orders. */
	void TrackWave(const TArray<AActor*>& Units, const FString& TargetName, const FVector& TargetLocation,
		ESkirmishWaveJob Job);

	/** @brief Prunes every tracked wave, calls home those that lost their fight and forgets those that are over. */
	void UpdateTrackedWaves(const ASkirmishEnemyController& Controller);

	/** @brief Drops units that are dead, back in the pool, on a repair retreat or taken by the base defence. */
	void PruneTrackedWave(const ASkirmishEnemyController& Controller, FSkirmishTrackedWave& InOutWave) const;

	/** @return True when the wave was called home (it is then over). */
	bool TryRetreatWave(const ASkirmishEnemyController& Controller, const FSkirmishTrackedWave& Wave,
		const FSkirmishJudgementRule& Rule);

	/**
	 * @brief Sends every unit of a beaten wave home on a plain move and queues its return to the pool behind it.
	 * @return Units that took the move (the others are back in the pool at once).
	 */
	int32 OrderWaveHome(const ASkirmishEnemyController& Controller, const FSkirmishTrackedWave& Wave);

	/** @brief Counts called-home units that reached the pool again; forgets dead ones. */
	void UpdateRetreatingUnits(const ASkirmishEnemyController& Controller);

	/** @brief Remembers that the target near the location beat a wave of this strength. */
	void RememberRepelled(const FVector& Location, float Value);

	/**
	 * @brief Rolls a harvester raid beside the main wave: two or three light vehicles at the known harvester they can
	 * beat, only when the free units left still make the main wave.
	 * @param Controller The attacking side.
	 * @param MainMinimumUnits The main wave's smallest group.
	 * @param MainRequiredValue Strength the main wave must bring.
	 * @return True when a raid went.
	 */
	bool TrySendRaid(const ASkirmishEnemyController& Controller, int32 MainMinimumUnits, float MainRequiredValue);

	/**
	 * @brief Rolls a raid between waves, and while a wave holds for strength, so raids do not wait for a wave to leave.
	 * No wave leaves now, so the raid only has to leave the next wave its group; the strength check holds that wave
	 * if the raid made it too weak.
	 * @param Controller The attacking side.
	 * @param MainMinimumUnits The next wave's smallest group.
	 */
	void TryRaidBetweenWaves(const ASkirmishEnemyController& Controller, int32 MainMinimumUnits);

	/** @return Whether waves should take light vehicles last: this side raids and knows a hostile harvester. */
	bool GetShouldKeepRaidersBack(const ASkirmishEnemyController& Controller);

	/** @return The known harvester nearest to the side's base whose guards the raid can beat, or null. */
	AActor* FindRaidTarget(const FVector& From, float RaidValue, const FSkirmishJudgementRule& Rule,
		FSkirmishKnownHostileUnit& OutKnown) const;

	/** @brief Throttled log of why a rolled raid did not go. */
	void LogRaidSkipped(const ASkirmishEnemyController& Controller, const TCHAR* Reason);

	/** @brief A wave went: ends a strength hold and counts it when the wave had waited. */
	void OnJudgedWaveSent();

	// ---- Held units (SkirmishScoutingComponent_HeldUnits.cpp) ----

	/** @brief Keeps the raid reserve filled and runs the repair stops; lobby matches only. */
	void UpdateHeldUnits(const ASkirmishEnemyController& Controller);

	/**
	 * @brief Takes free light vehicles out of the pool until the reserve holds a full raid, so main waves never take
	 * them; gives every one back when the side stops raiding.
	 */
	void UpdateRaidReserve(const ASkirmishEnemyController& Controller, UEnemyDirectControlComponent& DirectControl,
		bool bSideRaids, const AActor* RepairPost);

	/**
	 * @brief Drops (and logs) held units another system took: dead, back in the pool, on a damaged-vehicle retreat or
	 * defending the base.
	 * @param bReleaseDamaged Also hands damaged vehicles back to the pool, so the repair stops pick them up.
	 * @param ListName For the log.
	 */
	void PruneHeldUnits(const ASkirmishEnemyController& Controller, UEnemyDirectControlComponent& DirectControl,
		TArray<FSkirmishHeldUnit>& InOutHeld, bool bReleaseDamaged, const TCHAR* ListName) const;

	/** @return Why the held unit leaves its list, or null when it stays. */
	const TCHAR* GetHeldUnitDropReason(const ASkirmishEnemyController& Controller,
		const UEnemyDirectControlComponent& DirectControl, const FSkirmishHeldUnit& Held, bool bReleaseDamaged) const;

	/** @return Living reserve vehicles, at most one raid's worth. */
	TArray<AActor*> GetReserveRaiders() const;

	/** @brief Forgets reserve vehicles that just left on a raid. */
	void RemoveFromRaidReserve(const TArray<AActor*>& Units);

	/** @brief Hands repaired vehicles back to the pool, gives up on stuck ones and sends damaged pool vehicles in. */
	void UpdateRepairStops(const ASkirmishEnemyController& Controller, UEnemyDirectControlComponent& DirectControl,
		const AActor* RepairPost);

	void SendDamagedVehiclesToRepair(const ASkirmishEnemyController& Controller,
		UEnemyDirectControlComponent& DirectControl, const AActor& RepairPost);

	/** @return The side's standing repair post nearest its base, or null. */
	const AActor* FindRepairPost(const ASkirmishEnemyController& Controller);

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

	// ---- Attack judgement ----
	// Hostile units seen by this side's units; strength near a target or a wave is read from here, never from the
	// opponent's true positions.
	TMap<TWeakObjectPtr<AActor>, FSkirmishKnownHostileUnit> M_KnownHostileUnits;
	TArray<FSkirmishTrackedWave> M_TrackedWaves;
	TArray<FSkirmishRepelledTarget> M_RepelledTargets;
	// Units called home; each is counted once it is back in the pool.
	TArray<TWeakObjectPtr<AActor>> M_RetreatingUnits;
	TArray<TWeakObjectPtr<AActor>> M_RaidTargets;
	FSkirmishStrengthHold M_StrengthHold;
	// bEnabled false and RequiredStrengthRatio 0 = no rule logged yet.
	FSkirmishJudgementRule M_LoggedJudgementRule{false, 0.f};
	double M_NextRaidTime = 0.0;
	// Any raid roll (a wave's or one between waves) pushes this, so a wave's failed roll is not rolled again at once.
	double M_NextRaidRollTime = 0.0;
	double M_NextRaidSkipLogTime = 0.0;
	int32 M_RetreatCount = 0;
	int32 M_SquadRetreatOrders = 0;
	int32 M_LastOwnRaidVehicleCount = 0;
	int32 M_RetreatedUnitsBackInPool = 0;
	int32 M_StrengthHoldCount = 0;
	int32 M_HeldWavesSentCount = 0;
	int32 M_HoldTimeoutCount = 0;
	int32 M_RaidCount = 0;
	int32 M_RaidUnitsNotLight = 0;
	int32 M_FreeUnitsLeftByLastRaid = 0;
	int32 M_MainMinimumAtLastRaid = 0;
	// Map tests only (-SkirmishForceRaids): every wave rolls a raid, whatever the side's own chance.
	bool bM_ForceRaids = false;

	// ---- Held units ----
	// Light vehicles out of the pool, ready for the next raid; base defence and damaged-vehicle retreats can still
	// take them (they then leave the reserve).
	TArray<FSkirmishHeldUnit> M_RaidReserve;
	// Damaged vehicles parked at the repair post, out of the pool until repaired.
	TArray<FSkirmishHeldUnit> M_RepairStops;
	// Vehicles whose repair stop gave up (HeldAt = when); skipped until RepairRetryCooldownSeconds passed.
	TArray<FSkirmishHeldUnit> M_RepairGivenUp;
	TWeakObjectPtr<AActor> M_RepairPost;
	int32 M_RaidsFromReserve = 0;
	bool bM_LastRaidFromReserve = false;
	int32 M_UnitsSentToRepair = 0;
	int32 M_UnitsRepaired = 0;
	int32 M_RepairGiveUps = 0;
	// Damaged vehicles of beaten waves sent straight to the repair post instead of the HQ.
	int32 M_WaveVehiclesSentToRepairPost = 0;
};
