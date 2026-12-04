// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ResourceDepletionTestSubsystem.generated.h"

class ACameraActor;
class ACPPResourceMaster;
class UResourceDepletionComponent;

UENUM()
enum class EResourceDepletionTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	// Every field class is spawned; the depletion components build their chunk order on their first tick.
	WaitingForInit,
	// Ten percent of each field per step, in harvester-sized cuts.
	Draining,
	// Every field was harvested empty: the stumps must have flown.
	WaitingAfterEmpty,
	WaitingForDestroy,
	// Rendered runs (-ResourceDepletionShots=<folder>): one picture per showcase class, then back to draining.
	Shooting
};

/** One spawned resource class and what the drain saw of it. */
struct FResourceDepletionTestField
{
	TWeakObjectPtr<ACPPResourceMaster> Field;
	TWeakObjectPtr<UResourceDepletionComponent> Depletion;
	FString ClassName;
	int32 LastHiddenChunks = 0;
	bool bExpectDestroyed = true;
};

/**
 * @brief Map test of UResourceDepletionComponent, started with -ResourceDepletionValidate (RTS_ToCopySmall).
 * Spawns every radixite and metal resource Blueprint, drains each in 10% steps of harvester-sized cuts and checks the
 * broken chunk share follows the harvested share, only grows and keeps the stump; then empties them: the stump must
 * fly, no geometry collection may collapse, and the owner must go (the crater stays). Logs RTS_DEPLETION_TEST lines.
 * With -ResourceDepletionShots=<folder> (rendered, no -nullrhi) it also pictures showcase classes at 0/50/90%.
 */
UCLASS()
class RTS_SURVIVAL_API UResourceDepletionTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The map starts paused, waiting for the player to start; the test starts and unpauses it from Tick.
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	void TickWaitingForStart();
	void TickWaitingForInit();
	void TickDraining();
	void TickWaitingAfterEmpty();
	void TickWaitingForDestroy();
	void TickShooting();
	/** @brief Starts the pictures at this harvested percentage when -ResourceDepletionShots is given, else drains on. */
	void QueueShotsOrDrain(int32 HarvestedPercent);
	void AimShotCamera(const FResourceDepletionTestField& TestField);
	void TickExitPending();

	void SpawnEveryFieldClass();
	void CheckInitialState(FResourceDepletionTestField& TestField);
	/** @brief Harvests the field down to (1 - HarvestedShare) of its amount and checks the chunks that broke. */
	void DrainStep(FResourceDepletionTestField& TestField, float HarvestedShare);
	void EmptyField(const FResourceDepletionTestField& TestField) const;
	void CheckCollapsed(const FResourceDepletionTestField& TestField);

	void StartGameAndUnpause() const;
	float GetPhaseSeconds() const;
	void EnterPhase(EResourceDepletionTestPhase NewPhase);
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void Finish();

	EResourceDepletionTestPhase M_Phase = EResourceDepletionTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	TArray<FResourceDepletionTestField> M_Fields;
	int32 M_StepIndex = 0;
	// Showcase fields still to picture at M_ShotPercent; M_ShotFrame counts the frames on the current one.
	TArray<int32> M_ShotQueue;
	FString M_ShotFolder;
	int32 M_ShotPercent = 0;
	int32 M_ShotFrame = 0;
	TWeakObjectPtr<ACameraActor> M_ShotCamera;
	int32 M_FailedCheckCount = 0;
	bool bM_IsExitPending = false;
	int32 M_ExitFramesLeft = 0;
};
