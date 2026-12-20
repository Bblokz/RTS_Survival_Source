// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MiniMapControlsTestSubsystem.generated.h"

class ACPPController;
class AFowManager;
class APawn;
class UW_MiniMap;

UENUM()
enum class EMiniMapControlsTestStage : uint8
{
	WaitingForStart,
	WaitingForTank,
	Rotation,
	CameraDrag,
	RightClickOrder,
	Zoom,
	TacticalMap,
	ExitPending,
	Finished
};

/**
 * @brief Headless check of the minimap controls; runs only with -MiniMapControlsValidate (a game world, -RenderOffscreen).
 * Turns the camera and checks the map turns with it, then drags and right-clicks the minimap with Slate mouse events.
 * Logs RTS_MINIMAP_TEST PASS/FAIL lines and a SUMMARY, then exits.
 */
UCLASS()
class UMiniMapControlsTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EMiniMapControlsTestStage M_Stage = EMiniMapControlsTestStage::WaitingForStart;
	float M_StageSeconds = 0.f;
	int32 M_StageStep = 0;
	float M_StepSeconds = 0.f;
	float M_BootSeconds = -1.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	int32 M_ExitFramesLeft = 0;

	UPROPERTY()
	TWeakObjectPtr<APawn> M_Tank;

	bool bM_HasRequestedTank = false;
	FVector M_OrderTarget = FVector::ZeroVector;
	float M_TankDistanceBeforeOrder = 0.f;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void LogInfo(const FString& Text) const;
	float GetNow() const;
	float GetStepElapsed() const;
	void EnterStage(const EMiniMapControlsTestStage NewStage);
	void AdvanceStep();
	void Finish();

	ACPPController* GetPlayerController() const;
	UW_MiniMap* GetMiniMap() const;
	AFowManager* GetFowManager() const;
	APawn* GetCameraPawn() const;
	bool StartGameAndGetIsReady() const;

	void TickWaitingForStart();
	void TickWaitingForTank();
	void RequestTank();

	void TickRotation();
	void SetCameraYaw(const float YawDegrees) const;

	/**
	 * @brief Checks the turned map at one camera yaw: its angle, the camera frame's top edge pointing screen right,
	 * the map inside its frame and a world point surviving world -> screen -> map UV.
	 * @param YawDegrees The camera pawn yaw the step set.
	 */
	void CheckRotationAtYaw(const float YawDegrees);
	void CheckTurnedMap(const UW_MiniMap& MiniMap, const FString& Label);
	void CheckCameraFrameIsUpright(const UW_MiniMap& MiniMap, const FString& Label);
	void CheckMapInsideFrame(const UW_MiniMap& MiniMap, const FString& Label);

	/** Round map: points just inside the circle's rim all lie on the map (the glass is never empty). */
	void CheckRoundMapFull(const UW_MiniMap& MiniMap, const FString& Label);

	/** Round map zoomed in: the camera's spot sits in the circle's centre (unless held back by the map edge). */
	void CheckZoomCentredOnCamera(const UW_MiniMap& MiniMap, const FString& Label);
	// The pointer turns from the 1x tick to the MaxZoom tick in step with the zoom, and the knob's material shows it.
	void CheckDialAngleFollowsZoom(const UW_MiniMap& MiniMap);
	void CheckWorldPointRoundTrip(const UW_MiniMap& MiniMap, const AFowManager& FowManager, const FString& Label);

	void TickCameraDrag();
	void TickRightClickOrder();
	void TickZoom();
	void TickTacticalMap();
	bool GetMapCircleOnScreen(const UW_MiniMap& MiniMap, FVector2D& OutCentre, float& OutRadius) const;
	// The camera controller's edge-scroll switch, which the minimap turns off over its zoom controls.
	bool GetIsCameraEdgeScrollSuppressed() const;
	static bool GetWidgetCentreOnScreen(const class UWidget* Widget, FVector2D& OutScreenPosition);
	static void SendMouseWheel(const FVector2D& ScreenPosition, const float WheelDelta);
	static void SendKey(const FKey& Key, const bool bIsDown);
	float M_ZoomBeforeStep = 1.f;
	FVector2D M_DialScreenPosition = FVector2D::ZeroVector;
	UW_MiniMap* FindTacticalMap() const;

	/**
	 * @brief Right-clicks the ground at Offset from the tank on the given map with Slate events.
	 * @return Whether the target was on the map and the clicks were sent.
	 */
	bool RightClickTankTarget(const UW_MiniMap& MiniMap, const FVector& Offset);

	/** The order ring shows "Move" at the last right-clicked target. */
	void CheckMapOrderShownAtTarget(const FString& Label);

	/**
	 * @brief Where a minimap UV is on screen right now (desktop space, as Slate pointer events use).
	 * @return False while the map image has no size.
	 */
	bool GetScreenPositionOfMapUV(const UW_MiniMap& MiniMap, const FVector2D& UV, FVector2D& OutScreenPosition) const;
	bool GetFrameCornerScreenPosition(const UW_MiniMap& MiniMap, FVector2D& OutScreenPosition) const;
	FVector GetWorldFromMapUV(const AFowManager& FowManager, const FVector2D& UV) const;
	bool GetIsTankSelected() const;

	static void SendMouseMove(const FVector2D& ScreenPosition);
	static void SendMouseButton(const FVector2D& ScreenPosition, const FKey& Button, const bool bIsDown);
	static void RequestShot(const FString& ShotName);
};
