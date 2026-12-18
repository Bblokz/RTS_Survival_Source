#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishDefenseLineTestSubsystem.generated.h"

class ARTSFieldTrench;
class ASkirmishEnemyController;
class ASquadController;

#if RTS_WITH_MAP_TESTS
/** -SkirmishTrenchMan: where the manning check stands, the units it spawned and the defence counts it started from. */
struct FSkirmishTrenchManTestState
{
	uint8 Phase = 0;
	double PhaseStartGameTime = 0.0;
	TWeakObjectPtr<ASquadController> Attacker;
	TWeakObjectPtr<ASquadController> Defender;
	TWeakObjectPtr<ARTSFieldTrench> Trench;
	FVector BaseCentre = FVector::ZeroVector;
	// The middle of the picked line, or its trench gun when one stands on the AI's lines.
	FVector TrenchCentre = FVector::ZeroVector;
	// When the defender first sat in the trench; it must still sit there HoldCheckSeconds later.
	double FirstMannedGameTime = -1.0;
	// From the base centre out through the trench: the attacker of the manning phase stands this way.
	FVector Outward = FVector::ForwardVector;
	int32 TrenchOrdersBefore = 0;
	int32 FallbacksBefore = 0;
	int32 GunSpotsBefore = 0;
	bool bTrenchHadGun = false;
	// The defender was one of the defence's trench holders at some point of the trench phase.
	bool bDefenderWasHolder = false;
	// Where the phase's attacker was put: the AI's tanks may run it over (crushing ignores invulnerability).
	FVector AttackerSpot = FVector::ZeroVector;
	int32 AttackerRespawns = 0;
	double LastStatusLogGameTime = -1.0e9;
};
#endif

/**
 * @brief -SkirmishTrench on RTS_ToCopySmall: a Soviet skirmish AI facing a hostile human digs defense lines across
 * its approach, keeps them off its buildings, and builds at least one pit on a line, joined to the trench dug first.
 * With -SkirmishTrenchCrane the AI plays Defensive (crane right after its refinery) and must also dig an outer line
 * planned for its standing construction crane and have the crane queue finish a bunker.
 * With -SkirmishTrenchMan the AI then defends with its lines: against an attacker no trench spot reaches its infantry
 * attack-moves, and against one in front of a dug line an AI squad takes the trench, trench guns first.
 */
UCLASS()
class USkirmishDefenseLineTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	UPROPERTY()
	TWeakObjectPtr<ASkirmishEnemyController> M_Controller;
#if RTS_WITH_MAP_TESTS
	bool StartScenario();
	/** @return Whether every objective holds; logs the counts when asked, and the failure of a hard limit at once. */
	bool CheckObjectives(bool bLog);
	void Finish(bool bPassed, const FString& Reason);

	// ---- -SkirmishTrenchMan: SkirmishDefenseLineTestSubsystem_Manning.cpp ----
	/**
	 * @param bLinesDone Whether the trench objectives hold; the manning phases start once they do.
	 * @param OutReason Why the run ends.
	 * @return 1 passed, -1 failed, 0 still running.
	 */
	int32 UpdateTrenchManning(bool bLinesDone, FString& OutReason);
	void StartManningPhase(uint8 Phase);
	bool TryPickTrenchForManning();
	void SpawnFarAttacker();
	int32 CheckFarAttacker(FString& OutReason);
	void SpawnTrenchAttacker();
	int32 CheckTrenchManned(FString& OutReason);
	/** @return True when an own trench spot (only trench guns with bGunsOnly) faces the location within the defender's
	 * longest weapon range. */
	bool GetHasTrenchSpotReaching(const FVector& Location, bool bGunsOnly) const;
	/** Kills the human units the map placed (not the HQ, not this test's attacker): only the test's attacker may
	 * threaten the base, or the defence answers the map's own fight instead. */
	void RemoveMapHostiles();
	ASquadController* SpawnSquad(const TCHAR* ClassPath, const FVector& Wanted, const FVector& Facing, int32 Player);
	void SetSquadInvulnerable(ASquadController* Squad, bool bInvulnerable) const;
	void KillSquad(ASquadController* Squad) const;
	/** Kills the AI squads crewing the trench guns that reach the attacker's spot; @return How many. */
	int32 FreeGunsReachingAttacker() const;
	/** Kills the player's combat vehicles (not its nomadic trucks); @return How many. */
	int32 KillCombatVehiclesOf(int32 Player) const;
	FSkirmishTrenchManTestState M_Man;

	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_NextObjectiveCheck = 0.0;
	double M_LastStatusTime = 0.0;
	bool bM_Finished = false;
	// A hard limit broke (too much trench, a trench in a building); the scenario fails on the next tick.
	FString M_HardFailure;
	// A crane stood at some point: the trench cap is the crane's from then on, also after the crane is gone.
	bool bM_SawCrane = false;
#endif
};
