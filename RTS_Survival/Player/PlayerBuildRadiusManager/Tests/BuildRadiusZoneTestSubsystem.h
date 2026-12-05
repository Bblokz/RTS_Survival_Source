// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BuildRadiusZoneTestSubsystem.generated.h"

class ABuildRadiusZoneDecal;
class ACPPController;
class ANomadicVehicle;
class UBuildRadiusComp;
class UPlayerBuildRadiusManager;

UENUM()
enum class EBuildRadiusZoneTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	ShowingMerged,
	ShowingOneDisabled,
	ShowingBarrier,
	Hidden,
	Done
};

/**
 * @brief Headless check of the merged build zone, created only with -BuildRadiusZoneValidate.
 * Spawns a cluster of overlapping build radii (one fully covered, one crossing four others), shows the zone, disables
 * one radius, shows the larger barrier (trench / wire) zone, hides it, and screenshots each step to -BuildRadiusZoneCapture=<dir>. Logs RTS_BUILD_RADIUS_ZONE RESULT.
 */
UCLASS()
class RTS_SURVIVAL_API UBuildRadiusZoneTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(float DeltaTime) override;
	// The map boots paused behind the start-game widget; the test must tick to unpause it.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	// Real (wall clock) start of the test; a hung run fails after BuildRadiusZoneTestPrivate::TimeoutRealSeconds.
	double M_TestStartRealSeconds = -1.0;
	EBuildRadiusZoneTestPhase M_Phase = EBuildRadiusZoneTestPhase::Inactive;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;
	bool bM_IsExitPending = false;
	// Each showing phase runs its checks once, a moment after it starts.
	bool bM_HasCheckedPhase = false;
	FString M_CaptureDirectory;
	FVector M_ClusterCenter = FVector::ZeroVector;
	// The circle count the zone showed with every test radius enabled; the disabled step must show one fewer.
	int32 M_MergedCircleCount = 0;
	// The regular zone's largest radius and border colour; the barrier step must scale the one and change the other.
	float M_RegularLargestRadius = 0.f;
	FLinearColor M_RegularLineColor = FLinearColor::Black;

	// Captures waiting for their time: due world seconds and file name.
	TArray<TPair<float, FString>> M_PendingCaptures;

	UPROPERTY()
	TArray<TObjectPtr<UBuildRadiusComp>> M_TestRadii;

	void TickWaitingForStart();
	void TickShowingMerged();
	void TickShowingOneDisabled();
	void TickShowingBarrier();
	void CheckRegularStyleRestored();
	void TickHidden();
	void TickExitPending();

	void EnterPhase(EBuildRadiusZoneTestPhase NewPhase);
	float GetPhaseSeconds() const;
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void Finish();

	ANomadicVehicle* FindPlayerHQ() const;
	void FrameClusterWithCamera() const;
	void SpawnTestRadii(const FVector2D& ClusterCenter);
	UBuildRadiusComp* SpawnTestRadius(const FVector2D& Offset, float Radius, UStaticMesh* RadiusMesh);
	FVector TraceGround(const FVector2D& Location) const;

	void ScheduleCapture(const FString& MomentName, float DelaySeconds);
	void TakeDueCapture();
	void HoldCameraStill() const;

	ACPPController* GetController() const;
	UPlayerBuildRadiusManager* GetBuildRadiusManager() const;
	ABuildRadiusZoneDecal* FindZoneDecal() const;
	bool GetIsZoneVisible() const;
	int32 GetZoneCircleCount() const;
	FLinearColor GetZoneVectorParameter(const TCHAR* ParameterName) const;
};
