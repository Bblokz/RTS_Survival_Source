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
 * With -SkirmishDuelForge, the Soviet side plays the Director of Forge on the Tank Lover focus, and the duel only passes
 * once it has spawned a unit whose class is a Forge override and no unit of a Forge-overridden type as its base class.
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
	// -SkirmishDuelForge: sorts every unit of the Soviet side seen so far by its class.
	void RecordForgeSideUnits();
	// Fills the two class path sets below from the Forge overrides; false when the asset gives nothing to check.
	bool CollectForgeClassPaths();
	double M_LastForgeScanAt = 0;
	// Class paths of the Forge overrides, and of the base classes they replace.
	TSet<FString> M_ForgeClassPaths;
	TSet<FString> M_ReplacedBaseClassPaths;
	// Unit names, so a unit counts once however often it is seen.
	TSet<FString> M_SeenForgeUnits;
	TSet<FString> M_SeenReplacedBaseUnits;
	double M_StartedAt = 0;
	double M_FirstTick = 0;
	double M_LastStatusAt = 0;
	float M_PlayerThreeDamage = 0;
	float M_PlayerFourDamage = 0;
	bool bM_Finished = false;
#endif
};


