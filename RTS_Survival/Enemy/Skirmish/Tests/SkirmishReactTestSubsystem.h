#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishReactTestSubsystem.generated.h"

class ASkirmishEnemyController;

/**
 * @brief Lobby-path check of the skirmish AI's attack, base defence and supply capture, launched with -SkirmishReact
 * on a skirmish map (default SK_Domruine, -SkirmishReactMap=<short name> for another). Like -SkirmishHunt it stores a
 * 1v1 setup against an Aggressive Soviet AI and reloads the map, so the AI is spawned as in a real match.
 * Checks: the AI controller is the registered controller of its player; trained units reach its pool, it keeps
 * sending waves and one of its units reaches the human start (the human HQ is made invulnerable and told to deploy);
 * a human tank dropped beside its base raises an alert and gets defenders sent at it, and the alert ends once it is
 * gone; the AI raises its flag on a supply point (one is spawned when the map has none).
 * With -SkirmishReactSplit (run with -SkirmishForceSplitAttacks) the human also gets a deployed outpost away from the
 * HQ, and the AI must send one split attack whose groups gather and then go at two different structures.
 * With -SkirmishReactJudgement (run with -SkirmishForceRaids) only the attack judgement is checked: six invulnerable
 * human Panzer IVs guard the human HQ, and the AI must hold a wave for strength, send a held wave later, call a beaten
 * wave home and get those units back in its pool. A human harvester (invulnerable until raided) stands off the AI's
 * attack lane, and once the AI knows it five AI armoured cars join its pool; the AI must raid the harvester with light
 * vehicles only, leaving its main wave its minimum.
 */
UCLASS()
class USkirmishReactTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	void LaunchLobbySetup();
	void StartMatchChecks();
	void PrepareSupplyPoints(const FVector& AIStart);
	void ProtectAndDeployHumanHq();
	void UpdateHumanStartReached();
	void SpawnHumanOutpost();
	bool GetIsOutpostKnown(const ASkirmishEnemyController& Controller) const;
	void CheckReact(double Now);
	void UpdateIntruders();
	void SpawnIntruders();
	void UpdateDefenderContact();
	void UpdateWatchedValues();
	bool GetHasPassed() const;
	FString DescribeMissing() const;
	void UpdateJudgement();
	void SpawnRaidSetup();
	void SpawnRaiders();
	void SpawnDefenders();
	// Gives the AI a repair post if it has none yet, then damages one of its pool vehicles for a repair stop.
	void SetUpRepairStop();
	AActor* SpawnTestUnit(const TCHAR* ClassPath, const FVector& Wanted, const FVector& Facing, int32 Player,
		bool bInvulnerable) const;
	static void SetTestUnitInvulnerable(AActor* Unit, bool bInvulnerable);
	FString DescribeJudgementMissing() const;
	ASkirmishEnemyController* FindAIController() const;
	void LogStatus() const;
	void Finish(bool bPassed, const FString& Reason);

	double M_FirstTick = 0.0;
	double M_MatchStartedAt = 0.0;
	double M_LastStatusAt = 0.0;
	double M_IntrudersSpawnedAtGameTime = 0.0;
	FVector M_HumanStart = FVector::ZeroVector;
	FVector M_AIStart = FVector::ZeroVector;
	TArray<TWeakObjectPtr<AActor>> M_Intruders;
	TWeakObjectPtr<AActor> M_HumanOutpost;
	int32 M_SupplyPointCount = 0;
	int32 M_LargestPool = 0;
	int32 M_AlertsBeforeIntruders = 0;
	bool bM_MatchChecksStarted = false;
	bool bM_HumanHqProtected = false;
	bool bM_SplitMode = false;
	bool bM_OutpostSpawnTried = false;
	bool bM_HumanStartReached = false;
	bool bM_IntrudersSpawned = false;
	bool bM_IntrudersRemoved = false;
	bool bM_DefenderReachedIntruders = false;
	bool bM_AlertRaisedForIntruders = false;
	bool bM_AlertCleared = false;
	bool bM_Finished = false;
	// Judgement mode.
	TArray<TWeakObjectPtr<AActor>> M_Defenders;
	TWeakObjectPtr<AActor> M_RaidHarvester;
	int32 M_HarvesterSpawns = 0;
	bool bM_JudgementMode = false;
	bool bM_RaidersSpawned = false;
	bool bM_DefendersSpawned = false;
	bool bM_HarvesterRaided = false;
	bool bM_RepairPostTried = false;
	bool bM_RepairTankSpawned = false;
	TWeakObjectPtr<AActor> M_DamagedForRepair;
#endif
};
