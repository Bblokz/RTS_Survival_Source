// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GrenadeThrowPreviewTestSubsystem.generated.h"

class ACPPController;
class APlayerAimAbility;
class ASceneCapture2D;
class ASquadController;
class UTextureRenderTarget2D;

UENUM()
enum class EGrenadeThrowPreviewTestPhase : uint8
{
	Inactive,
	WaitingForGameStart,
	WaitingForSquad,
	AimingInRange,
	AimingOutOfRange,
	Done
};

/**
 * @brief Aims a player squad's grenade in and out of its throw range through the aim ability actor and checks the
 * throw preview: nothing extra in range; out of range a dashed path and the throwers on their throw spots, facing
 * the target, without the squad being ordered anywhere. Started with -GrenadeThrowPreviewValidate (pictures with
 * -GrenadeThrowPreviewDir=<folder>); logs RTS_GRENADE_PREVIEW_TEST. Not in a shipping build.
 */
UCLASS()
class RTS_SURVIVAL_API UGrenadeThrowPreviewTestSubsystem : public UTickableWorldSubsystem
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
	EGrenadeThrowPreviewTestPhase M_Phase = EGrenadeThrowPreviewTestPhase::Inactive;
	float M_PhaseStartGameSeconds = 0.f;
	double M_PhaseStartRealSeconds = 0.0;
	int32 M_FailedCheckCount = 0;
	bool bM_IsSuppressingErrorDialogs = false;
	FString M_OutputDirectory;
	FVector M_TestLocation = FVector::ZeroVector;
	FVector M_SquadLocationAtAim = FVector::ZeroVector;
	FVector M_OutOfRangeTarget = FVector::ZeroVector;

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_Squad;

	UPROPERTY()
	TWeakObjectPtr<APlayerAimAbility> M_AimAbility;

	UPROPERTY()
	TWeakObjectPtr<ASceneCapture2D> M_Capture;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> M_RenderTarget = nullptr;

	void EnterPhase(EGrenadeThrowPreviewTestPhase NewPhase);
	float GetGameSecondsInPhase() const;
	void Check(bool bCondition, const TCHAR* Description, const FString& Details = FString());
	void Finish();

	void TickWaitingForGameStart();
	void TickWaitingForSquad();
	void TickAimingInRange();
	void TickAimingOutOfRange();

	bool StartGrenadeAim();
	void CheckOutOfRangePreview();
	void LogPlannedPath();
	void SpawnReferenceStance(const FTransform& ThrowerTransform);
	void SavePicture(const FVector& LookAt, const FString& Label);
	void SaveClosePicture(const FVector& LookAt, const FString& Label);
};
