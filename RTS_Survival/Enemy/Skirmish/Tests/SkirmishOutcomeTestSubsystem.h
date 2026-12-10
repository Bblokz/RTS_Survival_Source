#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishOutcomeTestSubsystem.generated.h"

class ANomadicVehicle;
class USkirmishOutcomeSubsystem;

/**
 * @brief Skirmish win/loss scenario on the small test map, launched with -SkirmishOutcome.
 * A deployed human HQ (player 1), a Soviet AI (player 3) and a Strike Division AI (player 4) are judged by
 * USkirmishOutcomeSubsystem. Checks: nobody is knocked out while the AIs build up; killing the Soviet production knocks
 * it out, removes its controller, its leftovers self-destruct and nothing is rebuilt; killing the Strike Division
 * production then ends the match in exactly one victory.
 * With -SkirmishOutcomeDefeat too, the Soviet AI is the human's ally: killing the human HQ gives one defeat while the
 * ally still stands.
 */
UCLASS()
class USkirmishOutcomeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	enum class EStage : uint8
	{
		Waiting,
		Arming,
		Holding,
		KillSoviet,
		SovietChain,
		SovietQuiet,
		KillStrike,
		KillHuman,
		AfterEnd
	};

	bool StartScenario();
	bool SpawnAIPlayer(int32 Player, bool bStrikeDivision, const FVector& Anchor);
	bool SpawnResourceSites(const FVector& Anchor) const;
	bool SpawnHumanHQ(const FVector& Center);
	void SetHumanHQInvulnerable(bool bInvulnerable) const;
	void KillProductionOf(int32 Player) const;
	void EnterStage(EStage Stage, double Now);
	void LogStatus() const;
	void Finish(bool bPassed, const TCHAR* Reason);
	USkirmishOutcomeSubsystem* GetOutcome() const;
	bool HasControllerFor(int32 Player) const;

	EStage M_Stage = EStage::Waiting;
	double M_FirstTick = 0.0;
	double M_StageStartedAt = 0.0;
	double M_LastStatusAt = 0.0;
	TWeakObjectPtr<ANomadicVehicle> M_HumanHQ;
	bool bM_Finished = false;
#endif
};
