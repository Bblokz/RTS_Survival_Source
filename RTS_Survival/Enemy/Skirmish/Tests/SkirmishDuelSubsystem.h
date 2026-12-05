#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishDuelSubsystem.generated.h"

struct FMapTestDamageReport;

/** @brief Runs the two-controller integration scenario when the small test map is launched with -SkirmishDuel. */
UCLASS()
class USkirmishDuelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	bool StartDuel();
	bool SpawnResourceSites(const FVector& Anchor);
	bool CheckSideObjectives(bool bLog) const;
	void RecordDamage(const FMapTestDamageReport& Damage);
	void Finish(bool bPassed);
	double M_StartedAt = 0;
	double M_FirstTick = 0;
	double M_LastStatusAt = 0;
	float M_PlayerThreeDamage = 0;
	float M_PlayerFourDamage = 0;
	bool bM_Finished = false;
#endif
};


