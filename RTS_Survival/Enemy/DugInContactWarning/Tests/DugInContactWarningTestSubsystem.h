// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DugInContactWarningTestSubsystem.generated.h"

class ACPPController;
class ATrackedTankMaster;

enum class EDugInContactTestStep : uint8
{
	WaitingForGameStart,
	SettlingBeforeDigIn,
	WaitingForDigIn,
	WaitingForContact,
	CheckingRelease,
	Done
};

/**
 * @brief Map test for UDugInContactWarningSubsystem, started with -DugInContactValidate (spot: -DugInContactAt=X,Y).
 * Digs in two enemy SU-85s and a player tank, checks enemy-on-enemy damage stays silent, drives a player tank into the
 * first SU-85's sight and waits for the one-time warning, then checks the second SU-85 no longer reports. Logs
 * RTS_DUGINCONTACT lines and quits.
 */
UCLASS()
class RTS_SURVIVAL_API UDugInContactWarningTestSubsystem : public UTickableWorldSubsystem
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

private:
	bool bM_IsActive = false;
	bool bM_IsFinished = false;
	bool bM_IsSuppressingErrorDialogs = false;
	EDugInContactTestStep M_Step = EDugInContactTestStep::WaitingForGameStart;
	double M_StartRealSeconds = 0.0;
	float M_StepStartGameSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	FVector M_Centre = FVector::ZeroVector;

	TWeakObjectPtr<ACPPController> M_PlayerController;
	TWeakObjectPtr<ATrackedTankMaster> M_FirstSu85;
	TWeakObjectPtr<ATrackedTankMaster> M_SecondSu85;
	TWeakObjectPtr<ATrackedTankMaster> M_PlayerDugInTank;
	TWeakObjectPtr<ATrackedTankMaster> M_PlayerAttacker;

	float GetGameSeconds() const;
	float GetSecondsInStep() const;
	void EnterStep(EDugInContactTestStep NewStep);
	void Check(bool bCondition, const TCHAR* Description, const FString& Details);
	void Finish(const TCHAR* Reason);
	ATrackedTankMaster* SpawnTank(const TCHAR* ClassPath, const FVector& Location, float Yaw, uint8 OwningPlayer,
	                              const TCHAR* Label) const;
	static bool GetIsTankDugIn(const ATrackedTankMaster* Tank);

	void TickWaitingForGameStart(double RealSeconds);
	void TickSettlingBeforeDigIn();
	void TickWaitingForDigIn();
	void CheckSilentBeforeContact();
	void SpawnPlayerAttacker();
	void TickWaitingForContact();
	void TickCheckingRelease();
};
