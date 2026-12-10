#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishDefenseLineTestSubsystem.generated.h"

class ASkirmishEnemyController;

/**
 * @brief -SkirmishTrench on RTS_ToCopySmall: a Soviet skirmish AI facing a hostile human digs defense lines across
 * its approach, keeps them off its buildings, and builds at least one pit on a line, joined to the trench dug first.
 * With -SkirmishTrenchCrane the AI plays Defensive (crane right after its refinery) and must also dig an outer line
 * planned for its standing construction crane and have the crane queue finish a bunker.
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
