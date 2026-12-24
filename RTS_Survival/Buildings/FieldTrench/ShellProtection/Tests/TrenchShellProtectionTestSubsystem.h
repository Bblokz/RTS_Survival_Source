// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "TrenchShellProtectionTestSubsystem.generated.h"

class ARTSFieldTrench;
class ASquadController;
class ASquadUnit;

enum class ETrenchShellProtectionTestStep : uint8
{
	StartGame,
	WaitSquad,
	WaitCover,
	WaitShieldedShell,
	WaitOpenShell,
	WaitUnprotectedSplash,
	Done
};

/**
 * @brief -TrenchShellProtectionTest: a Mosin squad mans a German trench on RTS_ToCopySmall. Compares the computed earth
 * bank with the bank in the kit meshes, asks FTrenchBlastShield about bursts on every side of a soldier, then has
 * player 2 fire real 105 mm HE shells into the bank in front of him: one with the walls shielding, one without, and
 * the same splash as an explosion that ignores trench walls. Logs RTS_TRENCH_SHELL_TEST lines and quits with
 * RTS_TRENCH_SHELL_TEST RESULT PASS|FAIL. Compiles to nothing without RTS_WITH_MAP_TESTS.
 */
UCLASS()
class UTrenchShellProtectionTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

#if RTS_WITH_MAP_TESTS

private:
	ETrenchShellProtectionTestStep M_Step = ETrenchShellProtectionTestStep::StartGame;
	double M_StartRealSeconds = -1.0;
	float M_StepStartSeconds = 0.f;
	float M_NextOrderSeconds = 0.f;
	int32 M_Passed = 0;
	int32 M_Failed = 0;

	FVector M_Arena = FVector::ZeroVector;
	TWeakObjectPtr<ARTSFieldTrench> M_Trench;
	TWeakObjectPtr<ASquadController> M_Squad;
	// The soldier the shells are fired at; he holds a spot on a long side of the trench.
	TWeakObjectPtr<ASquadUnit> M_Target;
	FVector M_BurstLocation = FVector::ZeroVector;
	float M_HealthLostShielded = 0.f;
	float M_HealthLostOpen = 0.f;

	void TickStep(float SecondsInStep);
	void SetUp();
	bool TrySpawnTrench();
	void OrderSquadIntoTrench();
	ASquadUnit* FindTarget() const;
	void CheckBankShapes();
	void CheckBankShape(int32 KitIndex, int32 PieceIndex);
	void CheckShield(ASquadUnit& Soldier);
	void CheckBankEntry(const ASquadUnit& Soldier);
	void FireShell(bool bWallsShield);
	void OnShieldedShellLanded();
	void OnOpenShellLanded();
	void OnUnprotectedSplash();
	float TakeHealthLost() const;
	bool GetIsSquadSuppressed() const;

	void EnterStep(ETrenchShellProtectionTestStep Step);
	void Check(bool bCondition, const FString& Name, const FString& Detail);
	void Finish(const FString& Reason);
	float GetGameSeconds() const;

#endif
};
