#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishDuelSubsystem.generated.h"

class ARTSFieldTrench;
struct FMapTestDamageReport;

/**
 * @brief Runs the two-controller integration scenario when the small test map is launched with -SkirmishDuel.
 * With -SkirmishDuelStrikeTrench too, the Strike Division gets building points to spare and the duel only passes
 * once it has dug its own trench line and set a position onto it.
 */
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
	// Positions on the trench lines the Strike Division dug itself; bLog writes lines, positions and manned ones.
	int32 CountStrikeTrenchPositions(bool bLog) const;
	void CountPositionsOfLine(const ARTSFieldTrench& Line, int32& OutPositions, int32& OutManned) const;
	double M_StartedAt = 0;
	double M_FirstTick = 0;
	double M_LastStatusAt = 0;
	float M_PlayerThreeDamage = 0;
	float M_PlayerFourDamage = 0;
	bool bM_Finished = false;
#endif
};


