#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishMapSmokeSubsystem.generated.h"

class ADestructibleSplineActor;
class ARecastNavMesh;
class UNavigationSystemV1;

/**
 * @brief Smoke test for an authored skirmish map, run with -game -SkirmishMapSmoke on that map: checks the pipeline nav
 * boxes, that an infantry route (breachable area excluded) still links the two starts through the pipeline gaps, and
 * that every placed skirmish AI builds a base. Logs RTS_SKIRMISH_MAP lines (route corners included) and exits 0 on PASS.
 */
UCLASS()
class USkirmishMapSmokeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	bool StartMatch() const;
	bool CheckPipelineNav() const;
	bool CheckRoutes() const;
	int32 CountPipeCrossings(const TArray<FVector>& Points) const;
	// Routes given with -SkirmishRoutes=name:x1,y1,x2,y2;... are logged with their corners for the map tools.
	void LogExtraRoutes(UNavigationSystemV1& NavSystem, ARecastNavMesh& NavMesh) const;
	int32 LogAIProgress() const;
	void Finish(bool bPassed);

	double M_FirstTick = 0;
	double M_StartedAt = 0;
	double M_LastStatusAt = 0;
	bool bM_NavChecked = false;
	bool bM_NavPassed = false;
	bool bM_Finished = false;
#endif
};
