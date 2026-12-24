// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "EnemyAceTestSubsystem.generated.h"

class ACPPController;
class AEnemyAceEncounter;
class ATankMaster;
class UEnemyAceTestSetupSubsystem;
class UTextureRenderTarget2D;
class ASceneCapture2D;

/**
 * @brief -EnemyAceValidate on RTS_ToCopySmall plays two meetings with the enemy ace. In the first she shoots a player tank
 * (kill ring), is hurt and must reach her exit; in the second she is destroyed on the way. Writes
 * Saved/EnemyAceTest/results.txt, plus screenshots when the run renders, and quits. Runner: Tools/EnemyAce.
 */
UCLASS()
class UEnemyAceTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(const float DeltaTime) override;
	// The controller pauses mission maps at start; the test unpauses it.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	enum class EStep : uint8
	{
		WaitingForStart,
		WaitingForFirstAce,
		WaitingForKill,
		LookingAtRing,
		WaitingForBreakOff,
		WaitingForEscape,
		CheckingAfterEscape,
		WaitingForSecondAce,
		SecondRun,
		CheckingAfterKill,
		// The console command as the owner uses it, with the player's own tanks.
		PlayerTry,
		PlayerFight,
		Finished
	};

	EStep M_Step = EStep::WaitingForStart;
	double M_StepStartSeconds = 0.0;
	FVector M_RunStart = FVector::ZeroVector;
	int32 M_Failed = 0;
	int32 M_EscapedEvents = 0;
	int32 M_KilledEvents = 0;
	TArray<FString> M_Lines;

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController = nullptr;

	UPROPERTY()
	TWeakObjectPtr<AEnemyAceEncounter> M_Encounter = nullptr;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Victim = nullptr;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Observer = nullptr;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> M_CloseUp = nullptr;

	UPROPERTY()
	TWeakObjectPtr<ASceneCapture2D> M_CloseUpCamera = nullptr;

	void EnterStep(const EStep NextStep);
	double GetSecondsInStep() const;
	void TickSteps();
	void Check(const bool bCondition, const FString& Name, const FString& Detail);
	void Finish();

	// ----- Steps -----
	void TickWaitingForStart();
	bool StartMeeting(const float RunDistance);
	void TickWaitingForFirstAce();
	void TickWaitingForKill();
	void TickLookingAtRing();
	void CheckKillRing();
	void TickWaitingForBreakOff();
	void CheckRearguardOrders();
	void TickWaitingForEscape();
	void TickCheckingAfterEscape();
	void TickWaitingForSecondAce();
	void TickSecondRun();
	void TickCheckingAfterKill();
	void StartPlayerTry();
	void TickPlayerTry();
	void TickPlayerFight();
	int32 GetLivingPlayerTanks() const;

	// ----- Helpers -----
	UEnemyAceTestSetupSubsystem* GetSetup() const;
	ATankMaster* GetAceTank() const;
	void SetAceHealthRatio(const float HealthRatio) const;
	bool GetIsUnderDirectControl(const AActor* Unit) const;
	void KeepEscortSilent() const;
	// A player tank next to her that never fires and never dies, so the fog shows her on the pictures.
	void SpawnObserver();
	void KeepObserverHarmless() const;
	void StartBarrelCloseUp();
	void FollowAceWithCameras() const;
	void SaveBarrelCloseUp() const;
	void LookAt(const FVector& Location) const;
	void TakePicture(const FString& Name) const;

	UFUNCTION()
	void OnAceEscaped(AEnemyAceEncounter* Encounter);

	UFUNCTION()
	void OnAceKilled(AEnemyAceEncounter* Encounter);
};
