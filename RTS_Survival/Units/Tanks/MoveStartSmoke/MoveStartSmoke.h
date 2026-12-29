// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "MoveStartSmokeRules.h"
#include "MoveStartSmoke.generated.h"

class ATrackedTankMaster;
class FPrimitiveComponentId;
class UNiagaraComponent;
class UNiagaraSystem;

/** @brief Tune one pair of ground bursts per engine start in Project Settings under Game. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="RTS Move Start Smoke"))
class URTSMoveStartSmokeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URTSMoveStartSmokeSettings();

	UPROPERTY(Config, EditAnywhere, Category="Smoke")
	TSoftObjectPtr<UNiagaraSystem> System;

	UPROPERTY(Config, EditAnywhere, Category="Smoke", meta=(ClampMin="0.01"))
	float TrackedSize = 1.f;

	UPROPERTY(Config, EditAnywhere, Category="Smoke", meta=(ClampMin="0.01"))
	float WheeledSize = 0.65f;

	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0"))
	float MinimumWidthPixels = 24.f;

	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0", ClampMax="8"))
	int32 VehiclesPerFrame = MoveStartSmokeRules::MaxPerFrame;

	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0"))
	int32 MaxActiveVehicles = 48;
};

/** @brief Keep the pool lease until both puffs expire so a reused component can never inherit a fog decision. */
USTRUCT()
struct FMoveStartSmokeBurst
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ATrackedTankMaster> Vehicle;

	UPROPERTY()
	TWeakObjectPtr<UNiagaraComponent> Left;

	UPROPERTY()
	TWeakObjectPtr<UNiagaraComponent> Right;

	double StartSeconds = 0.;
	double OrderSeconds = 0.;
#if WITH_DEV_AUTOMATION_TESTS
	FTransform TestPose;
#endif
	bool bVisible = true;
};

/** @brief Play engine-start dust locally and include it in the controller's existing hidden primitive pass. */
UCLASS()
class UMoveStartSmoke : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static void TryStart(ATrackedTankMaster& Vehicle, float LateSeconds);
	void HideUnseen(TSet<FPrimitiveComponentId>& Hidden);
	virtual void Deinitialize() override;

#if WITH_DEV_AUTOMATION_TESTS
	// Observe accepted engine events without needing a renderer, a mesh or a Niagara asset.
	static inline TFunction<void(const ATrackedTankMaster&)> ObserveStart;
	static inline TOptional<FLinearColor> TestTint;
	double TestPeakSeconds = 0.;
	double TestStartSeconds = 0.;
	int32 TestPeakVehicles = 0;
	friend class UMoveStartSmokeMatchTest;
#endif

private:
	UPROPERTY(Transient)
	TArray<FMoveStartSmokeBurst> M_Bursts;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> M_System;

	TSharedPtr<struct FStreamableHandle> M_Load;
	bool bM_LoadAttempted = false;
	MoveStartSmokeRules::FBudget M_Budget;
	FTimerHandle M_Expiry;
	using FQueue = MoveStartSmokeRules::TStartQueue<TWeakObjectPtr<ATrackedTankMaster>>;
	FQueue M_Queue;
	FDelegateHandle M_Dispatch;
	TMap<TWeakObjectPtr<USkeletalMesh>, MoveStartSmokeRules::FPlacement> M_Placements;
	uint64 M_WorkFrame = MAX_uint64;
	double M_FrameSeconds = 0.;
	FMatrix M_ViewProjection = FMatrix::Identity;
	FVector2D M_ViewSize = FVector2D::ZeroVector;
	double M_FocalPixels = 0.;

	bool GetIsValidSystem(const URTSMoveStartSmokeSettings& Settings);
	void Start(ATrackedTankMaster& Vehicle, float LateSeconds);
	void BeginFrame();
	void RecordWork(double Begin);
	bool InCamera(const USkeletalMeshComponent& Mesh, float MinimumPixels, double& DistanceSquared) const;
	void Dispatch();
	bool Play(const FQueue::FRequest& Item, const URTSMoveStartSmokeSettings& Settings);
	void StopDispatch();
	void ExpireOldest();
};
