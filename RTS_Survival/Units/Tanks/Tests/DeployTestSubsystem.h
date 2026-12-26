// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DeployTestSubsystem.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogRTSDeployTest, Log, All);

class ACPPController;
class ASquadController;
class ATrackedTankMaster;
class UCargo;
class UDigInComponent;
class UFoldingWingRowComponent;

/**
 * @brief Shared frame of the map tests for vehicles that deploy something: starts the game, spawns the vehicle, counts
 * checks, logs one RESULT line and quits. A test names its switch and runs its steps in TickTest.
 * The vehicle comes from the command line (-DeployTestUnit=/Game/Path/BP.BP_C), the spot from -DeployTestAt=X,Y.
 */
UCLASS(Abstract)
class UDeployTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The game boots paused behind the start widget; the test has to tick to start it.
	virtual bool IsTickableWhenPaused() const override { return true; }

protected:
	/** @return Command line switch that starts the test, also its name in the log. */
	virtual const TCHAR* GetTestSwitch() const { return TEXT(""); }
	virtual void TickTest() {}

	ATrackedTankMaster* GetVehicle() const { return M_Vehicle.Get(); }
	const FVector& GetCentre() const { return M_Centre; }

	void Check(bool bCondition, const TCHAR* Description, const FString& Details = FString());
	void Finish(const TCHAR* Reason);

	int32 GetStep() const { return M_Step; }
	float GetSecondsInStep() const;
	void EnterNextStep();
	/**
	 * @brief Waits for a condition of the running step and goes on; reports a failure when it takes too long.
	 * @param bIsReached Whether the condition holds now.
	 * @param MaxSeconds Longest wait in game seconds.
	 * @param Description Name of the check.
	 * @return True in the tick in which the step ended.
	 */
	bool WaitFor(bool bIsReached, float MaxSeconds, const TCHAR* Description);

	void OrderVehicleAway();

private:
	TWeakObjectPtr<ACPPController> M_PlayerController;
	TWeakObjectPtr<ATrackedTankMaster> M_Vehicle;
	FVector M_Centre = FVector::ZeroVector;

	bool bM_IsSuppressingErrorDialogs = false;
	bool bM_IsFinished = false;
	bool bM_HasStarted = false;
	double M_StartRealSeconds = 0.0;
	float M_StepStartGameSeconds = 0.f;
	int32 M_Step = 0;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;

	void TickWaitingForGameStart(double RealSeconds);
};

/**
 * @brief -FoldingPartsValidate: digs the vehicle in, checks the row and the screen, knocks one plate off, drives off,
 * digs in again and destroys the vehicle; nothing may stay behind.
 */
UCLASS()
class UFoldingPartsTestSubsystem : public UDeployTestSubsystem
{
	GENERATED_BODY()

protected:
	virtual const TCHAR* GetTestSwitch() const override { return TEXT("FoldingPartsValidate"); }
	virtual void TickTest() override;

private:
	void TickAliveVehicle(UFoldingWingRowComponent& Row, const UDigInComponent& DigIn);
	void TickAfterDeath();
	void OrderDigIn();
	void CheckOpenScreen(UFoldingWingRowComponent& Row, const UDigInComponent& DigIn);
	void CheckFoldedIn(const UFoldingWingRowComponent& Row, const UDigInComponent& DigIn);
	void CheckDrivenOff();
	void KillWhileOpening(const UFoldingWingRowComponent& Row);
	void CheckNothingLeft();
	int32 CountLivingScreens() const;
	int32 CountCoverAnchors() const;
};

/** @brief -RollingShieldsValidate: puts the shields down, takes them up, puts them down again and loses the vehicle. */
UCLASS()
class URollingShieldsTestSubsystem : public UDeployTestSubsystem
{
	GENERATED_BODY()

protected:
	virtual const TCHAR* GetTestSwitch() const override { return TEXT("RollingShieldsValidate"); }
	virtual void TickTest() override;

private:
	void TickAfterDeath();
	void OrderShieldsDown();
	void CheckShieldsDown(int32 NumShieldsDown);
	void LoseVehicle(int32 NumShieldsDown);
	int32 CountStandingShields() const;
	int32 M_NumShieldsPlaced = 0;
};

/** @brief -ObservationMastValidate: the mast goes up while the vehicle stands, sees farther and comes down on a move. */
UCLASS()
class UObservationMastTestSubsystem : public UDeployTestSubsystem
{
	GENERATED_BODY()

protected:
	virtual const TCHAR* GetTestSwitch() const override { return TEXT("ObservationMastValidate"); }
	virtual void TickTest() override;
};

/**
 * @brief -HiddenCargoValidate: a squad (-DeployTestSquad=/Game/Path/BP.BP_C) enters the vehicle, is hidden as the
 * cargo's setting says, and is in sight again after leaving.
 */
UCLASS()
class UHiddenCargoTestSubsystem : public UDeployTestSubsystem
{
	GENERATED_BODY()

protected:
	virtual const TCHAR* GetTestSwitch() const override { return TEXT("HiddenCargoValidate"); }
	virtual void TickTest() override;

private:
	TWeakObjectPtr<ASquadController> M_Squad;

	void SpawnSquad();
	void OrderSquadIn();
	void CheckSquadInside(const UCargo& Cargo);
	void CheckSquadOutside();
	bool GetIsSquadInside() const;
	int32 CountHiddenSoldiers() const;
};
