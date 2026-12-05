// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GrenadeCancelTestSubsystem.generated.h"

class ACPPController;
class ASquadController;
class UGrenadeComponent;

UENUM()
enum class EGrenadeCancelTestPhase : uint8
{
	Inactive,
	WaitingForGameStart,
	WaitingForSquad,
	WalkingThenCancelButton,
	AfterCancelButton,
	WalkingThenMoveOrder,
	AfterMoveOrder,
	ThrowingInRange,
	Done
};

/**
 * @brief Orders a player squad's grenade out of range and cancels the walk, once with the cancel button and once with
 * a move order; after each cancel the card must show one ready grenade button and the squad must be able to throw.
 * Ends with a real in-range throw. Started with -GrenadeCancelValidate; logs RTS_GRENADE_CANCEL_TEST. Not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UGrenadeCancelTestSubsystem : public UTickableWorldSubsystem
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
	virtual bool IsTickableInEditor() const override { return false; }

private:
	EGrenadeCancelTestPhase M_Phase = EGrenadeCancelTestPhase::Inactive;
	float M_PhaseStartGameSeconds = 0.f;
	double M_PhaseStartRealSeconds = 0.0;
	int32 M_FailedCheckCount = 0;
	bool bM_IsSuppressingErrorDialogs = false;
	FVector M_TestLocation = FVector::ZeroVector;

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_Squad;

	void EnterPhase(EGrenadeCancelTestPhase NewPhase);
	float GetGameSecondsInPhase() const;
	void Check(bool bCondition, const TCHAR* Description, const FString& Details = FString());
	void Finish();

	void TickWaitingForGameStart();
	void TickWaitingForSquad();
	void TickWalkingThenCancel(bool bCancelWithMoveOrder);
	void TickAfterCancel(EGrenadeCancelTestPhase NextPhase, const TCHAR* CancelName);
	void TickThrowingInRange();

	UGrenadeComponent* GetGrenadeComponent() const;
	/** @return True when the out-of-range order was accepted and the squad set off. */
	bool OrderThrowOutOfRange();
	void LogCard(const TCHAR* Moment) const;
	void CheckReadyToThrow(const TCHAR* CancelName);
};
