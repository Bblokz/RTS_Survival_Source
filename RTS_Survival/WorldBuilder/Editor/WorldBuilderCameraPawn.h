// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"

#include "WorldBuilderCameraPawn.generated.h"

class UCameraComponent;

/**
 * @brief The builder's camera: it looks at a point on the ground from a distance, like the match camera but free to turn,
 * tilt and zoom far out. AWorldBuilderController moves it.
 */
UCLASS()
class AWorldBuilderCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	AWorldBuilderCameraPawn();

	/** @param Direction X is up on the screen, Y is right; moves faster when zoomed out. */
	void Move(const FVector2D& Direction, float DeltaSeconds);
	/** Moves the ground with the mouse. */
	void Drag(const FVector2D& GroundDelta);
	void Turn(float DeltaYaw, float DeltaPitch);
	/** @param Steps Mouse wheel steps, positive zooms in. */
	void Zoom(float Steps);
	void LookAt(const FVector2D& Position);
	/** @return Where the camera is going; the zoom may still be on its way there. */
	FWorldBuilderView GetView() const;
	/** Takes a view over at once. */
	void SetView(const FWorldBuilderView& View);
	/** Keeps the camera over the map and above its ground. */
	void SetLimits(float HalfExtentCm);
	/**
	 * @brief Moves the camera to its place; call every frame.
	 * @param GetGroundZ Ground height at a location, so hills never swallow the camera.
	 * @param DeltaSeconds Frame time.
	 */
	void UpdateView(TFunctionRef<float(const FVector&)> GetGroundZ, float DeltaSeconds);

	FVector2D GetFocus() const { return M_Focus; }
	float GetFocusZ() const { return M_FocusZ; }
	float GetYaw() const { return M_Yaw; }

private:
	UPROPERTY()
	TObjectPtr<UCameraComponent> M_Camera = nullptr;

	FVector2D M_Focus = FVector2D::ZeroVector;
	float M_FocusZ = 0.f;
	float M_HalfExtentCm = 50000.f;
	float M_Yaw = 0.f;
	float M_Pitch = -55.f;
	float M_Distance = 7000.f;
	float M_TargetDistance = 7000.f;
};
