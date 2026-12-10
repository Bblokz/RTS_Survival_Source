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
	void CheckReact(double Now);
	void UpdateIntruders();
	void SpawnIntruders();
	void UpdateDefenderContact();
	void UpdateWatchedValues();
	bool GetHasPassed() const;
	FString DescribeMissing() const;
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
	int32 M_SupplyPointCount = 0;
	int32 M_LargestPool = 0;
	int32 M_AlertsBeforeIntruders = 0;
	bool bM_MatchChecksStarted = false;
	bool bM_HumanStartReached = false;
	bool bM_IntrudersSpawned = false;
	bool bM_IntrudersRemoved = false;
	bool bM_DefenderReachedIntruders = false;
	bool bM_AlertRaisedForIntruders = false;
	bool bM_AlertCleared = false;
	bool bM_Finished = false;
#endif
};
