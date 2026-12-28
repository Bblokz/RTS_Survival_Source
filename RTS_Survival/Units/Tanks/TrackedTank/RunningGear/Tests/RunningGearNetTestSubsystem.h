// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RunningGearNetTestSubsystem.generated.h"

class ACameraActor;
class ATrackedTankMaster;

/** How well the running gear of one tank lies on the ground at one moment. */
struct FRunningGearGroundFit
{
	// Distance (cm) between the track under a road wheel as it is drawn and the ground there, averaged over the wheels.
	double MeanGap = 0.0;
	double WorstGap = 0.0;
	// Road wheels that are as high or as low as they go.
	int32 NumWheelsAtStop = 0;
	int32 NumWheels = 0;
};

/**
 * @brief Compares how live tracks lie on the ground on the host and on a guest: add -RunningGearNetTest
 * -RGUnit=/Game/Path/BP.BP_C [-RGCount=N] [-RGX=X -RGY=Y] to both games of run_net_smoke.ps1, which starts and ends them.
 * On a guest that draws, -RGShots follows one tank after the other from the side and takes pictures.
 * The host spawns the tanks once a guest is there and drives them up and down; both log RTS_RUNNING_GEAR net lines.
 * Not part of a shipping build.
 */
UCLASS()
class URunningGearNetTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	TArray<TWeakObjectPtr<ATrackedTankMaster>> M_Tanks;
	TArray<FVector> M_Homes;
	double M_GuestReadySeconds = -1.0;
	double M_NextOrderSeconds = 0.0;
	double M_NextSampleSeconds = 0.0;
	int32 M_NumLegs = 0;
	TWeakObjectPtr<ACameraActor> M_Camera;
	double M_NextShotSeconds = 0.0;
	int32 M_NumShots = 0;
	bool bM_HasDumpedStats = false;

	void TickHost(UWorld& World, double NowSeconds);
	void SpawnTanks(UWorld& World);
	void OrderTanks(UWorld& World);
	void TickGuest(UWorld& World, double NowSeconds);
	void LogTanks(UWorld& World, bool bIsHost) const;
	static bool TryGetGround(const UWorld& World, const FVector& Location, FHitResult& OutGround);
	static FRunningGearGroundFit MeasureGroundFit(const UWorld& World, const ATrackedTankMaster& Tank);
};
