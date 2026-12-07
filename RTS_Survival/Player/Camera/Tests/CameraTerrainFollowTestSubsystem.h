// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CameraTerrainFollowTestSubsystem.generated.h"

class ACameraPawn;
class UPlayerCameraController;

UENUM()
enum class ECameraTerrainFollowTestStage : uint8
{
	WaitingForStart,
	RidgeAtMinZoom,
	Valley,
	PanBackToRidge,
	StructureCrossing,
	LockedCamera,
	ExitPending,
	Finished
};

/**
 * @brief Headless check of the camera's terrain follow: launch a map with -CameraTerrainFollowValidate (-game).
 * It moves the camera between the start and the lowest ground nearby, then along the tallest ground structure
 * (viaduct, bridge) from the camera settings when the map has one, and logs RTS_CAMERA_FOLLOW_TEST PASS/FAIL lines.
 */
UCLASS()
class RTS_SURVIVAL_API UCameraTerrainFollowTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void LogInfo(const FString& Text) const;
	void EnterStage(const ECameraTerrainFollowTestStage NewStage);
	void Finish();
	float GetNow() const;
	float GetStageSeconds() const;

	UPlayerCameraController* GetCameraController() const;
	ACameraPawn* GetCameraPawn() const;
	bool StartGameAndGetIsReady() const;
	// The ground the camera should follow: the landscape or a ground structure on it, whichever is higher.
	bool TraceGround(const FVector2D& LocationXY, float& OutGroundHeight) const;
	bool TraceLandscapeOnly(const FVector2D& LocationXY, float& OutGroundHeight) const;
	float GetCameraHeightAboveGround() const;
	FVector GetCameraLocation() const;
	void MovePawnTo(const FVector2D& LocationXY) const;

	/**
	 * @brief Samples the landscape around the start for the lowest point; that is the "valley" the camera visits.
	 * @return False when no ground lower than the start was found (flat map: the test still runs, with less meaning).
	 */
	bool FindValleyLocation();

	// Each run turns and zooms the camera, then visits the valley and pans back up to the start.
	void BeginRun(const int32 RunIndex);
	FString GetRunLabel() const;
	void TrackPanHeightStep(const float PawnHeight, const float DeltaTime);
	void ResetPanTracking(const float PawnHeight);

	// Structure crossing: pan at min zoom over the tallest ground structure both ways, then stop on top of it.
	void TickStructureCrossing(const float DeltaTime);
	void BeginStructureCrossing();
	void TickStructureSettleAtStart();
	/** @return True once the pan reached its end. */
	bool TickStructurePan(const float DeltaTime, const FVector2D& FromXY, const FVector2D& ToXY);
	void TickStructureForwardPan(const float DeltaTime);
	void CheckStructurePans();
	void TickStructureCentre();
	// Standing still in the gap beside the structure, the camera must come down to its normal height (no ramp).
	bool FindBesideStructureLocation();
	void TickStructureBeside();

	/**
	 * @brief Mission cinematics lock the camera (terrain follow pauses then, by design); the run waits and restarts.
	 * @return True while the test must wait for the mission to hand the camera back.
	 */
	bool GetIsWaitingForMissionCamera();

	void TickWaitingForStart();
	void TickRidgeAtMinZoom();
	void TickValley();
	void TickPanBackToRidge(const float DeltaTime);
	void TickLockedCamera();

	ECameraTerrainFollowTestStage M_Stage = ECameraTerrainFollowTestStage::WaitingForStart;
	float M_BootSeconds = -1.f;
	float M_StageStartSeconds = 0.f;
	int32 M_StageStep = 0;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	int32 M_ExitFramesLeft = 0;

	FVector2D M_StartXY = FVector2D::ZeroVector;
	float M_StartPawnHeight = 0.f;
	float M_StartGroundHeight = 0.f;
	float M_HeightAboveGround = 0.f;
	FVector2D M_ValleyXY = FVector2D::ZeroVector;
	float M_ValleyGroundHeight = 0.f;
	float M_RidgeCameraHeightAboveGround = 0.f;
	FRotator M_StartRotation = FRotator::ZeroRotator;
	FRotator M_RunRotation = FRotator::ZeroRotator;
	int32 M_RunIndex = 0;
	bool bM_IsWaitingForMissionCamera = false;
	int32 M_RunRestartCount = 0;

	// Pan back from the valley: how far along it is, the largest one-frame height step and the lowest camera clearance.
	float M_PanAlpha = 0.f;
	float M_PanLastPawnHeight = 0.f;
	float M_PanMaxHeightStep = 0.f;
	float M_PanMinCameraClearance = TNumericLimits<float>::Max();
	float M_PanMaxHeightSpeed = 0.f;
	// Up-down-up within a few frames means the height correction fights itself instead of following the ground.
	float M_PanLastSignificantStep = 0.f;
	int32 M_PanFramesSinceReversal = 0;
	int32 M_PanOscillationCount = 0;
	float M_LockedPawnHeight = 0.f;

	// The crossing line over the tallest ground structure: both ends lie past the structure, the centre on top of it.
	FVector2D M_CrossStartXY = FVector2D::ZeroVector;
	FVector2D M_CrossEndXY = FVector2D::ZeroVector;
	FVector2D M_CrossCentreXY = FVector2D::ZeroVector;
	float M_CrossForwardMaxHeightStep = 0.f;
	FVector2D M_CrossAlongXY = FVector2D::ZeroVector;
	FVector2D M_BesideXY = FVector2D::ZeroVector;
};
