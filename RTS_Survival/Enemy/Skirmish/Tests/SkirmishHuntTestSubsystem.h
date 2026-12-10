#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishHuntTestSubsystem.generated.h"

class ASkirmishEnemyController;

/**
 * @brief Lobby-path skirmish check, launched with -SkirmishHunt on a skirmish map (default SK_Domruine,
 * -SkirmishHuntMap=<short name> for another). It stores a 1v1 setup against an Aggressive Soviet AI and reloads the
 * map, so USkirmishMatchSubsystem spawns the AI from the placed template as a real match does.
 * Checks: the AI controller stands at its own start; the AI then goes looking for the human (search patrol or attack)
 * and one of its units reaches the human start.
 */
UCLASS()
class USkirmishHuntTestSubsystem : public UTickableWorldSubsystem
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
	void CheckHunt(double Now);
	ASkirmishEnemyController* FindAIController() const;
	double GetNearestAIUnitDistance() const;
	void LogStatus() const;
	void Finish(bool bPassed, const TCHAR* Reason);

	double M_FirstTick = 0.0;
	double M_MatchStartedAt = 0.0;
	double M_LastStatusAt = 0.0;
	FVector M_HumanStart = FVector::ZeroVector;
	bool bM_MatchChecksStarted = false;
	bool bM_Finished = false;
#endif
};
