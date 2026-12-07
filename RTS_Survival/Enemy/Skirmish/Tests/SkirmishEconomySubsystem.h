#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishEconomySubsystem.generated.h"

class ASkirmishEnemyController;

/** @brief Exercises construction, expansion, and natural Soviet refinery income with -SkirmishEconomy; the Soviet
 * construction crane's defense queue with -SkirmishCrane; the Strike Division supply crane with -SkirmishStrikeCrane. */
UCLASS()
class USkirmishEconomySubsystem : public UTickableWorldSubsystem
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
	bool TryFindFixtureLocations();
	bool SpawnResourcePair(const FVector& Site) const;
	bool CheckObjectives(bool bLog) const;
	// -SkirmishCrane: a standing construction crane runs its own defense queue and animates while it builds.
	bool CheckCraneObjectives(const ASkirmishEnemyController& Controller, bool bLog) const;
	// -SkirmishStrikeCrane: the Strike Division's supply crane stands, works its rig and finishes its own pits.
	bool CheckStrikeCraneObjectives(const ASkirmishEnemyController& Controller, bool bLog) const;
	// Sampled while checking: the rig is seen out of its idle pose at least once.
	mutable bool bM_SawStrikeCraneWork = false;
	void Finish(bool bPassed, const TCHAR* Reason);

	FVector M_BaseAnchor = FVector::ZeroVector;
	FVector M_HomeField = FVector::ZeroVector;
	FVector M_ExpansionField = FVector::ZeroVector;
	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_NextObjectiveCheck = 0.0;
	double M_LastStatusTime = 0.0;
	bool bM_Finished = false;
#endif
};

